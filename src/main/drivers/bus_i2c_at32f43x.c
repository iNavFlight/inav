/*
 * This file is part of Cleanflight.
 *
 * Cleanflight is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Cleanflight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Cleanflight.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdbool.h>
#include <stdint.h>

#include <platform.h>

#include "common/maths.h"
#include "build/debug.h"
#include "io_impl.h"
#include "drivers/io.h"
#include "drivers/time.h"
#include "rcc.h"
#include "drivers/bus_i2c.h"
#include "drivers/nvic.h"
#include "drivers/i2c_application.h"


#if !defined(SOFT_I2C) && defined(USE_I2C)

#define CLOCKSPEED 800000    // i2c clockspeed 400kHz default (conform specs), 800kHz  and  1200kHz (Betaflight default)

#define I2Cx_ADDRESS                     0x00
// Clock period in us during unstick transfer
#define UNSTICK_CLK_US 10
// Allow 500us for clock strech to complete during unstick
#define UNSTICK_CLK_STRETCH (500/UNSTICK_CLK_US)

static void i2cUnstick(IO_t scl, IO_t sda);

#if defined(USE_I2C_PULLUP)
#define IOCFG_I2C IOCFG_AF_OD_UP
#else
#define IOCFG_I2C IOCFG_AF_OD
#endif

#ifndef I2C1_SCL
#define I2C1_SCL PA9
#endif

#ifndef I2C1_SDA
#define I2C1_SDA PA10
#endif

#ifndef I2C2_SCL
#define I2C2_SCL PD12
#endif
#ifndef I2C2_SDA
#define I2C2_SDA PD13
#endif

#ifndef I2C3_SCL
#define I2C3_SCL PC0
#endif
#ifndef I2C3_SDA
#define I2C3_SDA PC1
#endif

//Define thi I2C hardware map
static i2cDevice_t i2cHardwareMap[I2CDEV_COUNT] = {
    { .dev = I2C1, .scl = IO_TAG(I2C1_SCL), .sda = IO_TAG(I2C1_SDA), .rcc = RCC_APB1(I2C1), .speed = I2C_SPEED_400KHZ, .ev_irq = I2C1_EVT_IRQn, .er_irq = I2C1_ERR_IRQn, .af = GPIO_MUX_4 },
    { .dev = I2C2, .scl = IO_TAG(I2C2_SCL), .sda = IO_TAG(I2C2_SDA), .rcc = RCC_APB1(I2C2), .speed = I2C_SPEED_400KHZ, .ev_irq = I2C2_EVT_IRQn, .er_irq = I2C2_ERR_IRQn, .af = GPIO_MUX_4 },
    { .dev = I2C3, .scl = IO_TAG(I2C3_SCL), .sda = IO_TAG(I2C3_SDA), .rcc = RCC_APB1(I2C3), .speed = I2C_SPEED_400KHZ, .ev_irq = I2C3_EVT_IRQn, .er_irq = I2C3_ERR_IRQn, .af = GPIO_MUX_4 },
};

static volatile uint16_t i2cErrorCount = 0;

// Note that I2C_TIMEOUT is in us, while the HAL
// functions expect the timeout to be in ticks.
// Since we're setting up the ticks a 1khz, each
// tick equals 1ms.
// AT32F4 i2c TIMEOUT USING loop times 
#define I2C_DEFAULT_TIMEOUT     (I2C_TIMEOUT*288 / 1000  )
//#define I2C_DEFAULT_TIMEOUT     (0xD80)

typedef struct {
    bool initialised;
    i2c_handle_type handle;

    // Interrupt driven transfer started by i2cReadStart() / i2cWriteStart(). The i2c_application layer finishes it
    // from the interrupt handlers: handle.status becomes I2C_END, or handle.error_code reports the failure.
    bool pending;
    uint8_t addr;               // 7-bit address of the current / last non-blocking transfer
    timeUs_t startUs;           // start time of the transfer, for the debug statistics
    volatile timeUs_t endUs;    // time of the STOPF interrupt that ended it
    uint16_t lastPcount;        // bytes left at the previous look, a change means the transfer moves
    uint32_t stuckUs;           // time looked at without progress, a long gap between looks counts as I2C_STUCK_LOOK_GAP_US
    timeUs_t lookUs;            // time of the previous look
    uint32_t heldUs;            // time starts were refused with the bus busy and nothing of ours in flight
    timeUs_t heldLookUs;        // time of the previous refused start
    uint8_t txByte;             // data of a non-blocking single byte write, must outlive the call
    // Register phase of a non-blocking register transfer, run by i2cEventIrq() ahead of the i2c_application handler
    volatile bool sendReg;      // regByte goes out at the first TDIS
    uint8_t regByte;
    uint8_t * volatile rxBuf;   // a read follows: at TDC after the register byte a repeated START switches to receive
    volatile uint8_t rxLen;     // length of that read, 0 when no read follows
    i2cAddrResults_t addrResults;   // outcome per slave address, survives i2cInit()
} i2cState_t;

static i2cState_t i2cState[I2CDEV_COUNT];

// Transfer statistics shown with debug_mode = I2C, shared by all buses
typedef struct {
    uint16_t    eventIrqs;      // interrupts during the current / last transfer
    uint16_t    errorIrqs;      // error interrupts / aborted transfers since boot
    uint16_t    lastTransferUs; // start to completion of the last non-blocking transfer
    uint16_t    startCallUs;    // time spent in the last i2cStartTransfer() call
} i2cDebugStats_t;

static i2cDebugStats_t i2cStats;

static void i2cDebugPublish(void)
{
    DEBUG_SET(DEBUG_I2C, 0, i2cStats.eventIrqs);
    DEBUG_SET(DEBUG_I2C, 1, i2cStats.errorIrqs);
    DEBUG_SET(DEBUG_I2C, 2, i2cStats.lastTransferUs);
    DEBUG_SET(DEBUG_I2C, 5, i2cErrorCount);
    DEBUG_SET(DEBUG_I2C, 7, i2cStats.startCallUs);
}

/*
 * The i2c_application library only puts the data phase of a register transfer in the interrupt, its *_memory_*_int()
 * functions busy-wait for the address and register byte. The register phase is done here instead, everything else is
 * left to the library handler.
 */
static void i2cEventIrq(I2CDevice device)
{
    i2cState_t * state = &i2cState[device];
    i2c_handle_type * handle = &state->handle;

    i2cStats.eventIrqs++;

    if (state->sendReg || state->rxLen) {
        if (i2c_flag_get(handle->i2cx, I2C_ACKFAIL_FLAG) != RESET) {
            // Address or register byte not acknowledged. The hardware sends the STOP, the library handler clears the
            // flag and ends the transfer at STOPF. It flags the error only while pcount is non-zero, which is no
            // longer the case once the register byte of a read is out
            handle->error_code = I2C_ERR_ACKFAIL;
            state->sendReg = false;
            state->rxLen = 0;
        }
        else if (state->sendReg && i2c_flag_get(handle->i2cx, I2C_TDIS_FLAG) != RESET) {
            i2c_data_send(handle->i2cx, state->regByte);
            handle->pcount--;
            handle->psize--;
            state->sendReg = false;
            return;
        }
        else if (state->rxLen && i2c_flag_get(handle->i2cx, I2C_TDC_FLAG) != RESET) {
            // Register byte is out, repeated START for the read. Setting START clears TDC
            handle->mode = I2C_INT_MA_RX;
            handle->pbuff = state->rxBuf;
            handle->pcount = state->rxLen;
            state->rxLen = 0;
            i2c_interrupt_enable(handle->i2cx, I2C_TD_INT, FALSE);
            i2c_interrupt_enable(handle->i2cx, I2C_RD_INT, TRUE);
            i2c_start_transfer(handle, state->addr << 1, I2C_GEN_START_READ);
            return;
        }
    }

    // STOPF ends every interrupt driven transfer, also a NACKed one
    const bool stop = (i2c_flag_get(handle->i2cx, I2C_STOPF_FLAG) != RESET);

    i2c_evt_irq_handler(handle);

    if (stop) {
        state->endUs = micros();
    }
}

// Kick off a transfer whose register byte is sent by i2cEventIrq(). With rxLen != 0 a read of rxLen bytes into rxBuf
// follows, otherwise the len bytes of buf are written after the register byte. Nothing waits on the bus here
static void i2cStartRegisterTransfer(i2cState_t * state, uint8_t reg, uint8_t *buf, uint8_t len, bool reading)
{
    i2c_handle_type * handle = &state->handle;

    handle->status = 0;     // I2C_START, private to i2c_application.c like I2C_END
    handle->error_code = I2C_OK;
    handle->mode = I2C_INT_MA_TX;

    state->regByte = reg;
    state->sendReg = true;

    if (reading) {
        // Register byte alone with a software STOP, so TDC fires after it instead of a STOP going out
        state->rxBuf = buf;
        state->rxLen = len;
        handle->pbuff = NULL;
        handle->pcount = 1;
        handle->psize = 1;
        i2c_transmit_set(handle->i2cx, state->addr << 1, 1, I2C_SOFT_STOP_MODE, I2C_GEN_START_WRITE);
    }
    else {
        // Register byte and data in one transfer, the library handler sends the data from TDIS
        state->rxLen = 0;
        handle->pbuff = buf;
        handle->pcount = len + 1;
        i2c_start_transfer(handle, state->addr << 1, I2C_GEN_START_WRITE);
    }

    i2c_interrupt_enable(handle->i2cx, I2C_ERR_INT | I2C_TDC_INT | I2C_STOP_INT | I2C_ACKFIAL_INT | I2C_TD_INT, TRUE);
}

static void i2cErrorIrq(I2CDevice device)
{
    i2cStats.errorIrqs++;
    i2c_err_irq_handler(&i2cState[device].handle);
}

void i2cSetSpeed(I2CDevice device, uint8_t speed)
{
    i2cHardwareMap[device].speed = speed;
}

bool i2cIsInitialised(I2CDevice device)
{
    return i2cState[device].initialised;
}
 
//I2C1_ERR_IRQHandler
void I2C1_ERR_IRQHandler(void)
{
    i2cErrorIrq(I2CDEV_1);
}

void I2C1_EVT_IRQHandler(void)
{
    i2cEventIrq(I2CDEV_1);
}

void I2C2_ERR_IRQHandler(void)
{
    i2cErrorIrq(I2CDEV_2);
}

void I2C2_EVT_IRQHandler(void)
{
    i2cEventIrq(I2CDEV_2);
}

void I2C3_ERR_IRQHandler(void)
{
    i2cErrorIrq(I2CDEV_3);
}

void I2C3_EVT_IRQHandler(void)
{
    i2cEventIrq(I2CDEV_3);
}

static bool i2cHandleHardwareFailure(I2CDevice device)
{
    i2cErrorCount++;
    i2cInit(device);
    return false;
}

// A transfer is stuck when it made no progress for I2C_TIMEOUT while being looked at. A gap between two looks longer
// than I2C_STUCK_LOOK_GAP_US counts as that much only: a main loop that was busy elsewhere for a while (a settings save)
// does not make the transfer stuck, the interrupts carry it on however seldom somebody looks
#define I2C_STUCK_LOOK_GAP_US   1000

static bool i2cTransferStuck(i2cState_t * state)
{
    const timeUs_t now = micros();
    const uint16_t pcount = state->handle.pcount;

    if (pcount != state->lastPcount) {
        state->lastPcount = pcount;
        state->stuckUs = 0;
    }
    else {
        state->stuckUs += MIN((uint32_t)cmpTimeUs(now, state->lookUs), (uint32_t)I2C_STUCK_LOOK_GAP_US);
    }
    state->lookUs = now;

    return state->stuckUs >= I2C_TIMEOUT;
}

// The bus is held when starts keep being refused as busy for I2C_TIMEOUT with no transfer of ours in flight: a slave
// holding a line, or a BUSYF flag that stayed set. Measured like a stuck transfer, a long gap between two refused starts
// counts as I2C_STUCK_LOOK_GAP_US only
static bool i2cBusHeld(i2cState_t * state)
{
    const timeUs_t now = micros();

    state->heldUs += MIN((uint32_t)cmpTimeUs(now, state->heldLookUs), (uint32_t)I2C_STUCK_LOOK_GAP_US);
    state->heldLookUs = now;

    if (state->heldUs < I2C_TIMEOUT) {
        return false;
    }

    state->heldUs = 0;
    return true;
}

// Pick up the outcome of a pending interrupt driven transfer and reset a stuck one
static void i2cPollPending(I2CDevice device)
{
    i2cState_t * state = &(i2cState[device]);

    if (!state->pending) {
        return;
    }

    // The end-of-transfer status is private to i2c_application.c, i2c_wait_end() with a zero timeout only probes it:
    // I2C_ERR_TIMEOUT means the transfer is still running, anything else means it finished. error_code alone is not
    // the end: after a NACK the library sets it from the interrupt and finishes with the STOP interrupt later, a new
    // start in between would have its status overwritten with I2C_END by that STOP. A transfer that never reaches the
    // end after an error interrupt is caught by the stuck check below
    if (i2c_wait_end(&state->handle, 0) != I2C_ERR_TIMEOUT) {
        i2cStats.lastTransferUs = state->endUs - state->startUs;
        if (state->handle.error_code != I2C_OK) {
            i2cErrorCount++;    // keep the "I2C Errors" count of status / MSP meaningful for non-blocking transfers
        }
        i2cAddrResultSet(&state->addrResults, state->addr, state->handle.error_code != I2C_OK);
        state->pending = false;
    }
    else if (i2cTransferStuck(state)) {
        // No progress within the timeout, the transfer is stuck - reset the peripheral
        i2cHandleHardwareFailure(device);
        state->handle.error_code = I2C_ERR_TIMEOUT;
        i2cAddrResultSet(&state->addrResults, state->addr, true);
    }
}

// Block until no interrupt driven transfer is in progress
static void i2cWaitForIdle(I2CDevice device)
{
    do {
        i2cPollPending(device);
    } while (i2cState[device].pending);
}

/*
 * Start an interrupt driven transfer. Only the peripheral registers are set up here, the whole transfer including the
 * slave and register address runs from the interrupt handlers.
 * Returns false if the bus is busy or the transfer could not be started. A NACK is reported by i2cBusy() like any other
 * failed transfer.
 */
static bool i2cStartTransfer(I2CDevice device, uint8_t addr_, uint8_t reg_, bool allowRawAccess, bool reading, uint8_t len, uint8_t *buf)
{
    if (device == I2CINVALID || device >= I2CDEV_COUNT)
        return false;

    i2cState_t * state = &(i2cState[device]);

    if (!state->initialised)
        return false;

    if (reading && len == 0)
        return false;

    i2cPollPending(device);
    if (state->pending)
        return false;

    const bool raw = (reg_ == 0xFF && allowRawAccess);

    if (!reading && len == 0 && raw)
        return false;   // nothing to send

    const timeUs_t callStartUs = micros();

    // Checked once instead of the library's busy-wait on BUSYF
    if (i2c_flag_get(state->handle.i2cx, I2C_BUSYF_FLAG) != RESET) {
        // Bus busy with nothing of ours in flight: the previous STOP may still be going out. A bus that stays busy is
        // held by a slave or a confused peripheral and only a reset clears it, the stuck check never sees it
        if (i2cBusHeld(state)) {
            i2cHandleHardwareFailure(device);
            i2cAddrResultSet(&state->addrResults, addr_, true);
        }
        return false;   // try again later
    }

    i2cStats.eventIrqs = 0;
    state->addr = addr_;    // the interrupt handler addresses the repeated START with it
    state->sendReg = false; // left over by a transfer that was aborted by a reset
    state->rxLen = 0;

    // With BUSYF clear the library *_int() calls below return at once, their own BUSYF wait does not loop
    if (reading && raw) {
        i2c_master_receive_int(&state->handle, addr_ << 1, buf, len, I2C_DEFAULT_TIMEOUT);
    }
    else if (!reading && len == 0) {
        // Register byte alone, sent as a plain one byte transfer
        state->txByte = reg_;
        i2c_master_transmit_int(&state->handle, addr_ << 1, &state->txByte, 1, I2C_DEFAULT_TIMEOUT);
    }
    else if (raw) {
        i2c_master_transmit_int(&state->handle, addr_ << 1, buf, len, I2C_DEFAULT_TIMEOUT);
    }
    else {
        i2cStartRegisterTransfer(state, reg_, buf, len, reading);
    }

    state->heldUs = 0;
    state->heldLookUs = callStartUs;
    state->startUs = callStartUs;
    state->lastPcount = state->handle.pcount;
    state->stuckUs = 0;
    state->lookUs = callStartUs;
    state->pending = true;

    i2cStats.startCallUs = micros() - callStartUs;
    i2cDebugPublish();

    return true;
}

bool i2cReadStart(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t len, uint8_t* buf, bool allowRawAccess)
{
    return i2cStartTransfer(device, addr_, reg_, allowRawAccess, true, len, buf);
}

bool i2cWriteBufferStart(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t len_, const uint8_t *data, bool allowRawAccess)
{
    // the platform API takes a non-const buffer, the data is only read
    return i2cStartTransfer(device, addr_, reg_, allowRawAccess, false, len_, (uint8_t *)data);
}

bool i2cWriteStart(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t data, bool allowRawAccess)
{
    if (device == I2CINVALID || device >= I2CDEV_COUNT)
        return false;

    i2cPollPending(device);
    if (i2cState[device].pending)
        return false;   // don't touch txByte while it may still be going out

    i2cState[device].txByte = data;
    return i2cStartTransfer(device, addr_, reg_, allowRawAccess, false, 1, &i2cState[device].txByte);
}

bool i2cBusy(I2CDevice device, uint8_t addr_, bool *error)
{
    if (device == I2CINVALID || device >= I2CDEV_COUNT) {
        if (error) {
            *error = true;
        }
        return false;
    }

    i2cState_t * state = &(i2cState[device]);

    i2cPollPending(device);

    // Only the owner of the transfer on the bus is pending, everybody else gets the outcome of their own last transfer
    const bool pending = state->pending && state->addr == addr_;

    if (error) {
        *error = !pending && i2cAddrResultFailed(&state->addrResults, addr_);
    }

    i2cDebugPublish();

    return pending;
}

bool i2cWriteBuffer(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t len_, const uint8_t *data, bool allowRawAccess)
{
    if (device == I2CINVALID)
        return false;

    i2cState_t * state = &(i2cState[device]);

    if (!state->initialised)
        return false;

    // Let a non-blocking transfer of another device finish first
    i2cWaitForIdle(device);

    i2c_status_type status;

    if ((reg_ == 0xFF || len_ == 0) && allowRawAccess) {
        status = i2c_master_transmit(&state->handle, addr_ << 1, CONST_CAST(uint8_t*, data), len_, I2C_DEFAULT_TIMEOUT);
        if(status !=  I2C_OK)
        {
          /* wait for the stop flag to be set  */
          i2c_wait_flag(&state->handle, I2C_STOPF_FLAG, I2C_EVENT_CHECK_NONE, I2C_DEFAULT_TIMEOUT);

          /* clear stop flag */
      	  i2c_flag_clear(state->handle.i2cx, I2C_STOPF_FLAG);
        }
    }
    else {
        status = i2c_memory_write(&state->handle,I2C_MEM_ADDR_WIDIH_8, addr_ << 1, reg_, CONST_CAST(uint8_t*, data), len_, I2C_DEFAULT_TIMEOUT);
        //status = i2c_memory_write_int(&state->handle,I2C_MEM_ADDR_WIDIH_8, addr_ << 1, reg_,  data, len_, I2C_DEFAULT_TIMEOUT);
        
        if(status !=  I2C_OK)
        {
          /* wait for the stop flag to be set  */
          i2c_wait_flag(&state->handle, I2C_STOPF_FLAG, I2C_EVENT_CHECK_NONE, I2C_DEFAULT_TIMEOUT);

          /* clear stop flag */
      	  i2c_flag_clear(state->handle.i2cx, I2C_STOPF_FLAG);
        }
    }

    if (status == I2C_ERR_STEP_1) {//BUSY
        return false;
    }

    if (status != I2C_OK)
        return i2cHandleHardwareFailure(device);

    return true;
}

bool i2cWrite(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t data, bool allowRawAccess)
{
    return i2cWriteBuffer(device, addr_, reg_, 1, &data, allowRawAccess);
}

bool i2cRead(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t len, uint8_t* buf, bool allowRawAccess)
{
    if (device == I2CINVALID)
        return false;

    i2cState_t * state = &(i2cState[device]);

    if (!state->initialised)
        return false;

    // Let a non-blocking transfer of another device finish first
    i2cWaitForIdle(device);

    i2c_status_type status;
    if (reg_ == 0xFF && allowRawAccess) { 
        status = i2c_master_receive(&state->handle, addr_ << 1,buf, len, I2C_DEFAULT_TIMEOUT);
        if(status !=  I2C_OK)
        {
          /* wait for the stop flag to be set  */
          i2c_wait_flag(&state->handle, I2C_STOPF_FLAG, I2C_EVENT_CHECK_NONE, I2C_DEFAULT_TIMEOUT);

          /* clear stop flag */
      	  i2c_flag_clear(state->handle.i2cx, I2C_STOPF_FLAG);
        }

    }
    else { 
        status = i2c_memory_read(&state->handle, I2C_MEM_ADDR_WIDIH_8,addr_ << 1, reg_, buf, len, I2C_DEFAULT_TIMEOUT);

        if(status !=  I2C_OK)
        {
          /* wait for the stop flag to be set  */
          i2c_wait_flag(&state->handle, I2C_STOPF_FLAG, I2C_EVENT_CHECK_NONE, I2C_DEFAULT_TIMEOUT);

          /* clear stop flag */
      	  i2c_flag_clear(state->handle.i2cx, I2C_STOPF_FLAG);
        }
        
    }

    if (status != I2C_OK)
        return i2cHandleHardwareFailure(device);

    return true;
}

/*
 * Compute SCLDEL, SDADEL, SCLH and SCLL for TIMINGR register according to reference manuals.
 */
static void i2cClockComputeRaw(uint32_t pclkFreq, int i2cFreqKhz, int presc, int dfcoeff,
                            uint8_t *scldel, uint8_t *sdadel, uint16_t *sclh, uint16_t *scll)
{
    // Values from I2C-SMBus specification
    uint16_t trmax;      // Rise time (max)
    uint16_t tfmax;      // Fall time (max)
    uint8_t tsuDATmin;   // SDA setup time (min)
    uint8_t thdDATmin;   // SDA hold time (min)
    uint16_t tHIGHmin;   // High period of SCL clock (min)
    uint16_t tLOWmin;    // Low period of SCL clock (min)

    // Silicon specific values, from datasheet
    uint8_t tAFmin = 50; // Analog filter delay (min)

    // Actual (estimated) values
    uint8_t tr = 100;   // Rise time
    uint8_t tf = 10;    // Fall time

    if (i2cFreqKhz > 400) {
        // Fm+ (Fast mode plus)
        trmax = 120;
        tfmax = 120;
        tsuDATmin = 50;
        thdDATmin = 0;
        tHIGHmin = 260;
        tLOWmin = 500;
    } else {
        // Fm (Fast mode)
        trmax = 300;
        tfmax = 300;
        tsuDATmin = 100;
        thdDATmin = 0;
        tHIGHmin = 600;
        tLOWmin = 1300;
    }

    // Convert pclkFreq into nsec
    float tI2cclk = 1000000000.0f / pclkFreq;

    // Convert target i2cFreq into cycle time (nsec)
    float tSCL = 1000000.0f / i2cFreqKhz;

    uint32_t SCLDELmin = (trmax + tsuDATmin) / ((presc + 1) * tI2cclk) - 1;
    uint32_t SDADELmin = (tfmax + thdDATmin - tAFmin - ((dfcoeff + 3) * tI2cclk)) / ((presc + 1) * tI2cclk);

    float tsync1 = tf + tAFmin + dfcoeff * tI2cclk + 2 * tI2cclk;
    float tsync2 = tr + tAFmin + dfcoeff * tI2cclk + 2 * tI2cclk;

    float tSCLH = tHIGHmin * tSCL / (tHIGHmin + tLOWmin) - tsync2;
    float tSCLL = tSCL - tSCLH - tsync1 - tsync2;

    uint32_t SCLH = tSCLH / ((presc + 1) * tI2cclk) - 1;
    uint32_t SCLL = tSCLL / ((presc + 1) * tI2cclk) - 1;

    while (tsync1 + tsync2 + ((SCLH + 1) + (SCLL + 1)) * ((presc + 1) * tI2cclk) < tSCL) {
        SCLH++;
    }

    *scldel = SCLDELmin;
    *sdadel = SDADELmin;
    *sclh = SCLH;
    *scll = SCLL;
}

static uint32_t i2cClockTIMINGR(uint32_t pclkFreq, int i2cFreqKhz, int dfcoeff)
{
#define TIMINGR(presc, scldel, sdadel, sclh, scll) \
    ((presc << 28)|(scldel << 20)|(sdadel << 16)|(sclh << 8)|(scll << 0))

    uint8_t scldel;
    uint8_t sdadel;
    uint16_t sclh;
    uint16_t scll;

    for (int presc = 1; presc < 15; presc++) {
        i2cClockComputeRaw(pclkFreq, i2cFreqKhz, presc, dfcoeff, &scldel, &sdadel, &sclh, &scll);

        // If all fields are not overflowing, return TIMINGR.
        // Otherwise, increase prescaler and try again.
        if ((scldel < 16) && (sdadel < 16) && (sclh < 256) && (scll < 256)) {
            return TIMINGR(presc, scldel, sdadel, sclh, scll);
        }
    }
    return 0; // Shouldn't reach here
}

void i2cInit(I2CDevice device)
{
    i2cDevice_t * hardware = &(i2cHardwareMap[device]);
    i2cState_t * state = &(i2cState[device]);

    //I2C_HandleTypeDef * pHandle = &state->handle;
    i2c_handle_type * pHandle = &state->handle;

    if (hardware->dev == NULL)
        return;

    IO_t scl = IOGetByTag(hardware->scl);
    IO_t sda = IOGetByTag(hardware->sda);

    IOInit(scl, OWNER_I2C, RESOURCE_I2C_SCL, RESOURCE_INDEX(device));
    IOInit(sda, OWNER_I2C, RESOURCE_I2C_SDA, RESOURCE_INDEX(device));
    // Enable RCC
    RCC_ClockCmd(hardware->rcc, ENABLE);
    
    i2cUnstick(scl, sda);

    // Init pins
    // PB13 routes I2C3_SCL through AF7; its AF4 function is I2C3_SMBA.
    const uint8_t sclAf = (hardware->dev == I2C3 && hardware->scl == IO_TAG(PB13))
        ? GPIO_MUX_7 : hardware->af;
    IOConfigGPIOAF(scl, IOCFG_I2C, sclAf);
    IOConfigGPIOAF(sda, IOCFG_I2C, hardware->af);

    // Init I2C peripheral
    pHandle->i2cx = hardware->dev;
    i2c_reset(pHandle->i2cx);
    // Compute TIMINGR value based on peripheral clock for this device instance
    uint32_t i2cPclk; 
 
    #if defined(AT32F43x)  
        crm_clocks_freq_type clocks_struct;
        crm_clocks_freq_get(&clocks_struct);
        i2cPclk = clocks_struct.apb1_freq;   

    #else
        #error Unknown MCU type
    #endif
   
 
    // switch (hardware->speed) {
    //     case I2C_SPEED_400KHZ:
    //     default:
    //         i2c_init(pHandle->i2cx, 15, 0x10F03863);    // 400kHz, Rise 100ns, Fall 10ns  0x10C03863
    //         break;
 
    //     case I2C_SPEED_800KHZ:  
    //         i2c_init(pHandle->i2cx, 15, 0x00E03259);    // 800khz, Rise 40, Fall 4
    //         break;

    //     case I2C_SPEED_100KHZ:
    //         i2c_init(pHandle->i2cx, 15, 0x30E0AEAE);     // 100kHz, Rise 100ns, Fall 10ns 0x30607EE0 0x30607DDE
    //         break;
            
    //     case I2C_SPEED_200KHZ:
    //         i2c_init(pHandle->i2cx, 15, 0x10F078D6);      // 200kHz, Rise 100ns, Fall 10ns  0x10C078D6
    //         break;
    // }
 
  
 switch (hardware->speed) {
        case I2C_SPEED_400KHZ:
        default:
             i2c_init(pHandle->i2cx, 0x0f, i2cClockTIMINGR(i2cPclk, 400, 0));
            break;

        case I2C_SPEED_800KHZ:
             i2c_init(pHandle->i2cx, 0x0f, i2cClockTIMINGR(i2cPclk, 800, 0));
            break;

        case I2C_SPEED_1000KHZ:
            i2c_init(pHandle->i2cx, 0x0f, i2cClockTIMINGR(i2cPclk, 1000, 0));
            break;

        case I2C_SPEED_100KHZ:
            i2c_init(pHandle->i2cx, 0x0f, i2cClockTIMINGR(i2cPclk, 100, 0));
            break;

        case I2C_SPEED_200KHZ:
            i2c_init(pHandle->i2cx, 0x0f, i2cClockTIMINGR(i2cPclk, 200, 0));
            break;
    }

    i2c_own_address1_set(pHandle->i2cx, I2C_ADDRESS_MODE_7BIT, 0x0);
    //i2c_own_address2_enable(pHandle->i2cx, false); // enable or disable own address 2
    //i2c_own_address2_set(pHandle->i2cx, I2C_ADDRESS_MODE_7BIT, 0x0);
    //i2c_general_call_enable(pHandle->i2cx, false); // enable or disable general call mode
    //i2c_clock_stretch_enable(pHandle->i2cx, true); // enable or disable clock stretch
    
    nvic_irq_enable(hardware->er_irq,NVIC_PRIO_I2C_ER, 0);
    nvic_irq_enable(hardware->ev_irq, NVIC_PRIO_I2C_EV,0);

    i2c_enable(pHandle->i2cx, TRUE);

    state->pending = false;
    state->heldUs = 0;
    state->initialised = true;
}

uint16_t i2cGetErrorCounter(void)
{
    return i2cErrorCount;
}

static void i2cUnstick(IO_t scl, IO_t sda)
{
    int i;

    IOHi(scl);
    IOHi(sda);

    IOConfigGPIO(scl, IOCFG_OUT_OD);
    IOConfigGPIO(sda, IOCFG_OUT_OD);

    // Analog Devices AN-686
    // We need 9 clock pulses + STOP condition
    for (i = 0; i < 9; i++) {
        // Wait for any clock stretching to finish
        int timeout = UNSTICK_CLK_STRETCH;
        while (!IORead(scl) && timeout) {
            delayMicroseconds(UNSTICK_CLK_US);
            timeout--;
        }

        // Pull low
        IOLo(scl); // Set bus low
        delayMicroseconds(UNSTICK_CLK_US/2);
        IOHi(scl); // Set bus high
        delayMicroseconds(UNSTICK_CLK_US/2);
    }

    // Generate a stop condition in case there was none
    IOLo(scl);
    delayMicroseconds(UNSTICK_CLK_US/2);
    IOLo(sda);
    delayMicroseconds(UNSTICK_CLK_US/2);

    IOHi(scl); // Set bus scl high
    delayMicroseconds(UNSTICK_CLK_US/2);
    IOHi(sda); // Set bus sda high
}


#endif
