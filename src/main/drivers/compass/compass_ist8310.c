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

#include <math.h>

#include "platform.h"

#ifdef USE_MAG_IST8310

#include "build/debug.h"

#include "common/axis.h"
#include "common/maths.h"
#include "common/utils.h"

#include "drivers/time.h"
#include "drivers/nvic.h"
#include "drivers/io.h"
#include "drivers/bus.h"
#include "drivers/light_led.h"

#include "drivers/sensor.h"
#include "drivers/compass/compass.h"

#include "drivers/compass/compass_ist8310.h"

#define IST8310_ADDRESS 0x0C

// Hardware descriptor
#if defined(MAG_I2C_BUS)
#endif

/* ist8310 Slave Address Select : default address 0x0C
 *        CAD1  |  CAD0   |  Address
 *    ------------------------------
 *         VSS   |   VSS  |  0CH
 *         VSS   |   VDD  |  0DH
 *         VDD   |   VSS  |  0EH
 *         VDD   |   VDD  |  0FH
 * if CAD1 and CAD0 are floating, I2C address will be 0EH
 *
 *
 * CTRL_REGA: Control Register 1
 * Read Write
 * Default value: 0x0A
 * 7:4  0   Reserved.
 * 3:0  DO2-DO0: Operating mode setting
 *        DO3  |  DO2 |  DO1 |  DO0 |   mode
 *    ------------------------------------------------------
 *         0   |   0  |  0   |  0   |   Stand-By mode
 *         0   |   0  |  0   |  1   |   Single measurement mode
 *                                       Others: Reserved
 *
 * CTRL_REGB: Control Register 2
 * Read Write
 * Default value: 0x0B
 * 7:4  0   Reserved.
 * 3    DREN : Data ready enable control:
 *      0: disable
 *      1: enable
 * 2    DRP: DRDY pin polarity control
 *      0: active low
 *      1: active high
 * 1    0   Reserved.
 * 0    SRST: Soft reset, perform Power On Reset (POR) routine
 *      0: no action
 *      1: start immediately POR routine
 *      This bit will be set to zero after POR routine
 */

#define IST8310_REG_STAT1 0x02
#define IST8310_DRDY_MASK 0x01
#define IST8310_REG_WHOAMI 0x00

// I2C Contorl Register
#define IST8310_REG_CNTRL1 0x0A
#define IST8310_REG_CNTRL2 0x0B
#define IST8310_REG_CNTRL3 0x0D
#define IST8310_REG_AVERAGE 0x41
#define IST8310_REG_PDCNTL 0x42

// Parameter
#define IST8310_ODR_SINGLE 0x01

// Device ID (ist8310 -> 0x10)
#define IST8310_CHIP_ID 0x10
#define IST8310_AVG_16  0x24
#define IST8310_PULSE_DURATION_NORMAL 0xC0
#define IST8310_RANGE_XY 16000  // mG, 1600 uT
#define IST8310_RANGE_Z  25000  // mG, 2500 uT

#define IST8310_CNTRL2_RESET 0x01
#define IST8310_CNTRL2_DRPOL 0x04
#define IST8310_CNTRL2_DRENA 0x08

#define IST8310_CNTRL3_16BIT 0x70   // X, Y and Z at 1320 LSB/G instead of 330

// Averaging, pulse duration and 16 bit: what a reset takes away
static const uint8_t ist8310SetupRegs[] = { IST8310_REG_AVERAGE, IST8310_REG_PDCNTL, IST8310_REG_CNTRL3 };

static uint8_t ist8310SetupValue(uint8_t step, uint8_t cntrl3)
{
    return step == 0 ? IST8310_AVG_16 : step == 1 ? IST8310_PULSE_DURATION_NORMAL : cntrl3 | IST8310_CNTRL3_16BIT;
}

static bool ist8310Init(magDev_t * mag)
{
    // A reboot without a power cycle leaves the chip as it was, and it may never measure again
    busWrite(mag->busDev, IST8310_REG_CNTRL2, IST8310_CNTRL2_RESET);
    delay(50);  // power-on reset routine: 50 ms max

    uint8_t cntrl3 = 0;
    busRead(mag->busDev, IST8310_REG_CNTRL3, &cntrl3);
    for (uint8_t step = 0; step < ARRAYLEN(ist8310SetupRegs); step++) {
        busWrite(mag->busDev, ist8310SetupRegs[step], ist8310SetupValue(step, cntrl3));
    }

    // Single measurement is the only mode the datasheet defines besides stand-by
    busWrite(mag->busDev, IST8310_REG_CNTRL1, IST8310_ODR_SINGLE);

    return true;
}

// Samples in a row without DRDY before the read is reported as failed: half a second at the 10 Hz task rate
#define IST8310_DRDY_MAX_MISSES 5
// A chip that stopped measuring is reset on the 3rd silent sample in a row, then every 10 while it stays silent
#define IST8310_RESET_AFTER_MISSES 3
#define IST8310_RESET_EVERY_MISSES 10

static int ist8310ToMilliGauss(const uint8_t *data, bool is16Bit)
{
    const int counts = (int16_t)(data[1] << 8 | data[0]);

    // A 16-bit count is a quarter of a 14-bit one (3 mG): rounded mG keep the stored calibrations valid
    return is16Bit ? (counts * 3 + (counts < 0 ? -2 : 2)) / 4 : counts * 3;
}

// STAT1 to CNTRL3 in one read: the data only change after a trigger, and CNTRL3 tells how they were measured
static uint8_t ist8310Buf[IST8310_REG_CNTRL3 - IST8310_REG_STAT1 + 1];
static uint8_t ist8310SetupWait;
static uint8_t ist8310SetupWrites;
static uint8_t ist8310DrdyMisses;
static uint8_t ist8310ResetWait;

// A chip back at its defaults after a supply dip, or one without 16 bit, gets the setup's three writes first
static busReadStepResult_e ist8310ReadStart(magDev_t * mag, bool firstStep)
{
    if (firstStep) {
        if (!busReadBufStart(mag->busDev, IST8310_REG_STAT1, ist8310Buf, sizeof(ist8310Buf))) {
            return BUS_READ_STEP_BUSY;
        }
        // Also after a setup the bus failed: a chip that refuses a setup write still measures at 14 bit
        if (ist8310SetupWrites > 0) {
            ist8310SetupWait = 9;
        }
        ist8310SetupWrites = 0;
        return BUS_READ_STEP_NEXT;
    }

    // A chip that stopped measuring is reset in place of the trigger: the next sample, a period later, sets it up again
    if (ist8310SetupWrites == 0 && !(ist8310Buf[0] & IST8310_DRDY_MASK) &&
        ist8310DrdyMisses + 1 >= IST8310_RESET_AFTER_MISSES && ist8310ResetWait == 0) {
        if (!busWriteStart(mag->busDev, IST8310_REG_CNTRL2, IST8310_CNTRL2_RESET)) {
            return BUS_READ_STEP_BUSY;
        }
        ist8310ResetWait = IST8310_RESET_EVERY_MISSES;
        ist8310SetupWait = 0;
        return BUS_READ_STEP_LAST;
    }

    const uint8_t cntrl3 = ist8310Buf[IST8310_REG_CNTRL3 - IST8310_REG_STAT1];
    if ((cntrl3 & IST8310_CNTRL3_16BIT) != IST8310_CNTRL3_16BIT && ist8310SetupWait == 0 &&
        ist8310SetupWrites < ARRAYLEN(ist8310SetupRegs)) {
        if (!busWriteStart(mag->busDev, ist8310SetupRegs[ist8310SetupWrites], ist8310SetupValue(ist8310SetupWrites, cntrl3))) {
            return BUS_READ_STEP_BUSY;
        }
        ist8310SetupWrites++;
        return BUS_READ_STEP_NEXT;
    }

    // Also restarts a measurement that never completed: the task is far slower than its 6 ms
    if (!busWriteStart(mag->busDev, IST8310_REG_CNTRL1, IST8310_ODR_SINGLE)) {
        return BUS_READ_STEP_BUSY;
    }

    return BUS_READ_STEP_LAST;
}

static bool ist8310Read(magDev_t * mag)
{
    const uint8_t cntrl3 = ist8310Buf[IST8310_REG_CNTRL3 - IST8310_REG_STAT1];
    const bool is16Bit = (cntrl3 & IST8310_CNTRL3_16BIT) == IST8310_CNTRL3_16BIT;

    // A chip that takes no 16 bit is set up again every 10 samples, not on each
    if (is16Bit) {
        ist8310SetupWait = 0;
    } else if (ist8310SetupWait > 0) {
        ist8310SetupWait--;
    }

    // A chip that stopped measuring would otherwise look healthy with frozen values forever
    if (!(ist8310Buf[0] & IST8310_DRDY_MASK)) {
        if (ist8310DrdyMisses < IST8310_DRDY_MAX_MISSES) {
            ist8310DrdyMisses++;
        }
        if (ist8310ResetWait > 0) {
            ist8310ResetWait--;
        }
        return ist8310DrdyMisses < IST8310_DRDY_MAX_MISSES;    // keep the previous values for a few misses
    }
    ist8310DrdyMisses = 0;
    ist8310ResetWait = 0;

    const int x = ist8310ToMilliGauss(&ist8310Buf[1], is16Bit);
    const int y = ist8310ToMilliGauss(&ist8310Buf[3], is16Bit);
    const int z = ist8310ToMilliGauss(&ist8310Buf[5], is16Bit);

    // Past the measuring range a sample can only be corrupt, and one spoils a compass calibration
    const bool inRange = ABS(x) <= IST8310_RANGE_XY && ABS(y) <= IST8310_RANGE_XY && ABS(z) <= IST8310_RANGE_Z;

    if (inRange) {
        // Invert Y axis to convert from left to right coordinate system
        mag->magADCRaw[X] =  x;
        mag->magADCRaw[Y] = -y;
        mag->magADCRaw[Z] =  z;
    }

    return true;
}

#define DETECTION_MAX_RETRY_COUNT   5
static bool deviceDetect(magDev_t * mag)
{
    for (int retryCount = 0; retryCount < DETECTION_MAX_RETRY_COUNT; retryCount++) {
        delay(10);

        uint8_t sig = 0;
        bool ack = busRead(mag->busDev, IST8310_REG_WHOAMI, &sig);

        if (ack && sig == IST8310_CHIP_ID) {
            return true;
        }
    }

    return false;
}

bool ist8310Detect(magDev_t * mag)
{
    for (uint8_t index = 0; index < 2; ++index) {
        mag->busDev = busDeviceInit(BUSTYPE_ANY, DEVHW_IST8310_0 + index, mag->magSensorToUse, OWNER_COMPASS);
        if (mag->busDev == NULL) {
            continue;
        }

        if (deviceDetect(mag)) {
            mag->init = ist8310Init;
            mag->readStart = ist8310ReadStart;
            mag->read = ist8310Read;
            return true;
        } else {
            busDeviceDeInit(mag->busDev);
        }
    }

    return false;
}

#endif
