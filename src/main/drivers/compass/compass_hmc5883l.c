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

#ifdef USE_MAG_HMC5883

#include "build/debug.h"

#include "common/axis.h"
#include "common/maths.h"

#include "drivers/time.h"
#include "drivers/nvic.h"
#include "drivers/io.h"
#include "drivers/bus.h"
#include "drivers/light_led.h"

#include "drivers/sensor.h"
#include "drivers/compass/compass.h"

#include "drivers/compass/compass_hmc5883l.h"

// HMC5883L, default address 0x1E

#define MAG_DATA_REGISTER       0x03
#define MAG_DATA_REGISTER_SPI   (0x03 | 0x40)
#define HMC58X3_R_CONFA         0x00
#define HMC58X3_R_CONFB         0x01
#define HMC58X3_R_MODE          0x02

#define HMC58X3_CONFA_VALUE     0x78    // 8 samples averaged, 75 Hz, normal measurement
#define HMC58X3_CONFB_VALUE     0x20    // gain 1.3 Ga
#define HMC58X3_MODE_CONTINUOUS 0x00
#define HMC58X3_OVERFLOW_MSB    0xF0    // -4096, outside the -2048..2047 of valid data

// A reset or brownout leaves it in single measurement mode: the data freezes but still looks valid
#define HMC58X3_CONFIG_REFRESH_INTERVAL 10

// Target of the non-blocking read, filled by the bus driver in the background
static uint8_t hmc5883Data[6];
static uint8_t samplesSinceConfig;
static bool confAWritten;

// The data first; every ten samples CRA and continuous mode follow, since a write restarts the measurement
static busReadStepResult_e hmc5883lReadStart(magDev_t * mag, bool firstStep)
{
    if (firstStep) {
        if (!busReadBufStart(mag->busDev, mag->busDev->busType == BUSTYPE_SPI ? MAG_DATA_REGISTER_SPI : MAG_DATA_REGISTER, hmc5883Data, sizeof(hmc5883Data))) {
            return BUS_READ_STEP_BUSY;
        }
        confAWritten = false;
        if (samplesSinceConfig < HMC58X3_CONFIG_REFRESH_INTERVAL - 1) {
            samplesSinceConfig++;
            return BUS_READ_STEP_LAST;
        }
        return BUS_READ_STEP_NEXT;
    }

    // CRB resets to the gain used here. A failed write ends the sample, and the next one tries again from CRA
    if (!busWriteStart(mag->busDev, confAWritten ? HMC58X3_R_MODE : HMC58X3_R_CONFA, confAWritten ? HMC58X3_MODE_CONTINUOUS : HMC58X3_CONFA_VALUE)) {
        return BUS_READ_STEP_BUSY;
    }
    if (confAWritten) {
        return BUS_READ_STEP_LAST;
    }
    confAWritten = true;
    return BUS_READ_STEP_NEXT;
}

static bool hmc5883lRead(magDev_t * mag)
{
    if (confAWritten) {
        samplesSinceConfig = 0;     // read() only runs once every transfer went through, the mode write included
    }

    mag->magADCRaw[X] = (int16_t)(hmc5883Data[0] << 8 | hmc5883Data[1]);
    mag->magADCRaw[Z] = (int16_t)(hmc5883Data[2] << 8 | hmc5883Data[3]);
    mag->magADCRaw[Y] = (int16_t)(hmc5883Data[4] << 8 | hmc5883Data[5]);

    return hmc5883Data[0] != HMC58X3_OVERFLOW_MSB && hmc5883Data[2] != HMC58X3_OVERFLOW_MSB && hmc5883Data[4] != HMC58X3_OVERFLOW_MSB;
}

static bool hmc5883lInit(magDev_t * mag)
{
    busWrite(mag->busDev, HMC58X3_R_CONFA, HMC58X3_CONFA_VALUE);
    delay(5);

    busWrite(mag->busDev, HMC58X3_R_CONFB, HMC58X3_CONFB_VALUE);
    delay(5);

    busWrite(mag->busDev, HMC58X3_R_MODE, HMC58X3_MODE_CONTINUOUS);
    delay(100);

    return true;
}

#define DETECTION_MAX_RETRY_COUNT   200
static bool deviceDetect(magDev_t * mag)
{
    for (int retryCount = 0; retryCount < DETECTION_MAX_RETRY_COUNT; retryCount++) {
        delay(10);

        uint8_t sig = 0;
        bool ack = busRead(mag->busDev, 0x0A, &sig);

        if (ack && sig == 'H') {
            return true;
        }
    }

    return false;
}

bool hmc5883lDetect(magDev_t * mag)
{
    mag->busDev = busDeviceInit(BUSTYPE_ANY, DEVHW_HMC5883, mag->magSensorToUse, OWNER_COMPASS);
    if (mag->busDev == NULL) {
        return false;
    }

    if (!deviceDetect(mag)) {
        busDeviceDeInit(mag->busDev);
        return false;
    }

    mag->init = hmc5883lInit;
    mag->readStart = hmc5883lReadStart;
    mag->read = hmc5883lRead;

    return true;
}
#endif
