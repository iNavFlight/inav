/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * INAV is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with INAV.  If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * UM324xF I2C master driver (DesignWare APB I2C controller, synchronous/polled).
 *
 * Hardware constraints:
 * - Target address (TAR) can only be updated while IC_ENABLE == 0.
 * - TX and RX FIFOs are 4 entries deep; outstanding read commands are capped at
 *   I2C_FIFO_DEPTH so the RX FIFO never overflows.
 * - TX_ABRT (NACK / arbitration loss) flushes the TX FIFO until CLRTXABRT is read.
 * - UM324xF GPIO pads have no standalone open-drain output mode; in AF4 mode the
 *   I2C peripheral controls the open-drain drivers directly.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#if !defined(SOFT_I2C) && defined(USE_I2C)

#include "common/maths.h"
#include "common/utils.h"

#include "drivers/bus_i2c.h"
#include "drivers/io.h"
#include "drivers/io_impl.h"
#include "drivers/rcc.h"
#include "drivers/time.h"

#define UNSTICK_CLK_US      10
#define UNSTICK_CLK_STRETCH (500 / UNSTICK_CLK_US)

#define I2C_SDA_HOLD_NS     300
#define I2C_SPIKE_NS        50

#if defined(USE_I2C_PULLUP)
#define IOCFG_I2C IOCFG_AF_OD_UP
#else
#define IOCFG_I2C IOCFG_AF_OD
#endif

#define I2C_AF              4

#ifndef I2C1_SCL
#define I2C1_SCL PB8
#endif
#ifndef I2C1_SDA
#define I2C1_SDA PB9
#endif

#ifndef I2C2_SCL
#define I2C2_SCL PB10
#endif
#ifndef I2C2_SDA
#define I2C2_SDA PB11
#endif

#ifndef I2C3_SCL
#define I2C3_SCL PA8
#endif
#ifndef I2C3_SDA
#define I2C3_SDA PC9
#endif

static i2cDevice_t i2cHardwareMap[I2CDEV_COUNT] = {
    { .dev = I2C1, .scl = IO_TAG(I2C1_SCL), .sda = IO_TAG(I2C1_SDA), .rcc = RCC_APB1(I2C1), .speed = I2C_SPEED_400KHZ, .ev_irq = I2C1_IRQn, .er_irq = I2C1_IRQn, .af = I2C_AF },
    { .dev = I2C2, .scl = IO_TAG(I2C2_SCL), .sda = IO_TAG(I2C2_SDA), .rcc = RCC_APB1(I2C2), .speed = I2C_SPEED_400KHZ, .ev_irq = I2C2_IRQn, .er_irq = I2C2_IRQn, .af = I2C_AF },
    { .dev = I2C3, .scl = IO_TAG(I2C3_SCL), .sda = IO_TAG(I2C3_SDA), .rcc = RCC_APB1(I2C3), .speed = I2C_SPEED_400KHZ, .ev_irq = I2C3_IRQn, .er_irq = I2C3_IRQn, .af = I2C_AF },
};

static bool i2cInitialised[I2CDEV_COUNT];
static volatile uint16_t i2cErrorCount = 0;

static void i2cUnstick(IO_t scl, IO_t sda);

void i2cSetSpeed(uint8_t speed)
{
    for (unsigned int i = 0; i < ARRAYLEN(i2cHardwareMap); i++) {
        i2cHardwareMap[i].speed = speed;
    }
}

static uint32_t i2cSpeedHz(I2CSpeed speed)
{
    switch (speed) {
    case I2C_SPEED_100KHZ:
        return 100000;
    case I2C_SPEED_200KHZ:
        return 200000;
    case I2C_SPEED_800KHZ:
        return 800000;
    case I2C_SPEED_400KHZ:
    default:
        return 400000;
    }
}

static bool i2cDisableAndWait(I2C_TypeDef *I2Cx)
{
    LL_I2C_Disable(I2Cx);

    const timeUs_t startUs = micros();
    while (LL_I2C_IsEnabledStatus(I2Cx)) {
        if (cmpTimeUs(micros(), startUs) >= I2C_TIMEOUT) {
            return false;
        }
    }
    return true;
}

static uint32_t i2cCyclesFromNs(const I2C_TypeDef *I2Cx, uint32_t ns)
{
    return (uint32_t)(((uint64_t)LL_I2C_GetClockFreq(I2Cx) * ns + 999999999U) / 1000000000U);
}

static bool i2cHandleHardwareFailure(I2CDevice device)
{
    i2cErrorCount++;
    i2cInit(device);
    return false;
}

static bool i2cTransfer(I2CDevice device, uint8_t addr_, bool hasRegister, uint8_t reg_, uint8_t len_, uint8_t *data, bool reading)
{
    if (device == I2CINVALID || device >= I2CDEV_COUNT || !i2cInitialised[device]) {
        return false;
    }

    I2C_TypeDef *I2Cx = i2cHardwareMap[device].dev;

    const unsigned commands = (hasRegister ? 1U : 0U) + len_;
    if (commands == 0) {
        return false;
    }

    if (!i2cDisableAndWait(I2Cx)) {
        return i2cHandleHardwareFailure(device);
    }

    LL_I2C_SetTargetAddress(I2Cx, addr_);
    LL_I2C_ClearFlag_TX_ABRT(I2Cx);
    LL_I2C_ClearFlag_ALL(I2Cx);
    LL_I2C_Enable(I2Cx);

    unsigned queued = 0;
    unsigned received = 0;
    bool error = false;
    timeUs_t lastProgress = micros();

    while (true) {
        const uint32_t flags = LL_I2C_ReadRawFlags(I2Cx);

        if (flags & LL_I2C_ISR_TX_ABRT) {
            LL_I2C_ClearFlag_TX_ABRT(I2Cx);
            error = true;
            queued = commands;
        }

        while (LL_I2C_IsActiveFlag_RFNE(I2Cx)) {
            const uint8_t b = LL_I2C_ReceiveData8(I2Cx);
            if (reading && received < len_) {
                data[received] = b;
            }
            received++;
            lastProgress = micros();
        }

        while (queued < commands && LL_I2C_IsActiveFlag_TFNF(I2Cx)) {
            const bool last = queued == commands - 1U;
            uint32_t control = last ? LL_I2C_CONTROL_STOP : LL_I2C_CONTROL_NONE;

            if (hasRegister && queued == 0) {
                LL_I2C_TransmitData8(I2Cx, reg_, control);
            } else if (!reading) {
                LL_I2C_TransmitData8(I2Cx, data[queued - (hasRegister ? 1U : 0U)], control);
            } else {
                const unsigned readsQueued = queued - (hasRegister ? 1U : 0U);
                if (readsQueued - received >= I2C_FIFO_DEPTH) {
                    break;
                }
                if (hasRegister && queued == 1) {
                    control |= LL_I2C_CONTROL_RESTART;
                }
                LL_I2C_RequestReadData(I2Cx, control);
            }
            queued++;
            lastProgress = micros();
        }

        if (flags & LL_I2C_ISR_STOP_DET) {
            LL_I2C_ClearFlag_STOP_DET(I2Cx);
            while (reading && received < len_ && LL_I2C_IsActiveFlag_RFNE(I2Cx)) {
                data[received++] = LL_I2C_ReceiveData8(I2Cx);
            }
            if (queued < commands || (reading && received < len_)) {
                error = true;
            }
            break;
        }

        if (cmpTimeUs(micros(), lastProgress) >= I2C_TIMEOUT) {
            return i2cHandleHardwareFailure(device);
        }
    }

    if (error) {
        i2cErrorCount++;
        return false;
    }

    return true;
}

bool i2cWriteBuffer(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t len_, const uint8_t *data, bool allowRawAccess)
{
    const bool raw = (reg_ == 0xFF || len_ == 0) && allowRawAccess;
    return i2cTransfer(device, addr_, !raw, reg_, len_, CONST_CAST(uint8_t *, data), false);
}

bool i2cWrite(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t data, bool allowRawAccess)
{
    return i2cWriteBuffer(device, addr_, reg_, 1, &data, allowRawAccess);
}

bool i2cRead(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t len, uint8_t *buf, bool allowRawAccess)
{
    if (len == 0) {
        return false;
    }
    const bool raw = reg_ == 0xFF && allowRawAccess;
    return i2cTransfer(device, addr_, !raw, reg_, len, buf, true);
}

void i2cInit(I2CDevice device)
{
    if (device == I2CINVALID || device >= I2CDEV_COUNT) {
        return;
    }

    i2cDevice_t *hardware = &i2cHardwareMap[device];
    I2C_TypeDef *I2Cx = hardware->dev;

    if (I2Cx == NULL) {
        return;
    }

    IO_t scl = IOGetByTag(hardware->scl);
    IO_t sda = IOGetByTag(hardware->sda);

    IOInit(scl, OWNER_I2C, RESOURCE_I2C_SCL, RESOURCE_INDEX(device));
    IOInit(sda, OWNER_I2C, RESOURCE_I2C_SDA, RESOURCE_INDEX(device));

    RCC_ClockCmd(hardware->rcc, ENABLE);
    RCC_ResetCmd(hardware->rcc, ENABLE);
    RCC_ResetCmd(hardware->rcc, DISABLE);

    i2cUnstick(scl, sda);

    IOConfigGPIOAF(scl, IOCFG_I2C, hardware->af);
    IOConfigGPIOAF(sda, IOCFG_I2C, hardware->af);

    i2cDisableAndWait(I2Cx);

    LL_I2C_InitTypeDef init;
    LL_I2C_StructInit(&init);
    init.PeripheralMode  = LL_I2C_MODE_MASTER;
    init.ClockSpeed      = MIN(i2cSpeedHz(hardware->speed), LL_I2C_MAX_SPEED_FREQ);
    init.AddressingMode  = LL_I2C_ADDRESSING_MODE_7BIT;
    init.GeneralCallAck  = LL_I2C_GENERAL_CALL_ACK_DISABLE;
    init.Restart         = LL_I2C_RESTART_ENABLE;
    init.SpikeLength     = MAX(1U, i2cCyclesFromNs(I2Cx, I2C_SPIKE_NS));
    init.SDATxHoldTime   = i2cCyclesFromNs(I2Cx, I2C_SDA_HOLD_NS);
    init.TxFIFOThreshold = LL_I2C_FIFO_THRESHOLD_1;
    init.RxFIFOThreshold = LL_I2C_FIFO_THRESHOLD_0;
    LL_I2C_Init(I2Cx, &init);

    LL_I2C_DisableIT(I2Cx, LL_I2C_IT_ALL);
    LL_I2C_ClearFlag_TX_ABRT(I2Cx);
    LL_I2C_ClearFlag_ALL(I2Cx);

    LL_I2C_Enable(I2Cx);

    i2cInitialised[device] = true;
}

uint16_t i2cGetErrorCounter(void)
{
    return i2cErrorCount;
}

static void i2cUnstickWaitStretch(IO_t scl)
{
    int timeout = UNSTICK_CLK_STRETCH;
    while (!IORead(scl) && timeout) {
        delayMicroseconds(UNSTICK_CLK_US);
        timeout--;
    }
}

static void i2cUnstick(IO_t scl, IO_t sda)
{
    // IOCFG_OUT_OD uses software open-drain on UM324xF (released = input with
    // pull-up, low = output driving 0) so bus recovery never drives push-pull
    // high against a slave holding SDA or SCL low.
    IOConfigGPIO(scl, IOCFG_OUT_OD);
    IOConfigGPIO(sda, IOCFG_OUT_OD);

    for (int i = 0; i < 9; i++) {
        i2cUnstickWaitStretch(scl);

        IOLo(scl);
        delayMicroseconds(UNSTICK_CLK_US / 2);
        IOHi(scl);
        delayMicroseconds(UNSTICK_CLK_US / 2);
    }
    i2cUnstickWaitStretch(scl);

    // Generate a STOP condition
    IOLo(scl);
    delayMicroseconds(UNSTICK_CLK_US / 2);
    IOLo(sda);
    delayMicroseconds(UNSTICK_CLK_US / 2);

    IOHi(scl);
    delayMicroseconds(UNSTICK_CLK_US / 2);
    IOHi(sda);
    delayMicroseconds(UNSTICK_CLK_US / 2);
}

bool i2cBusy(I2CDevice device, bool *error)
{
    UNUSED(device);
    if (error) {
        *error = false;
    }
    return false;
}

#endif
