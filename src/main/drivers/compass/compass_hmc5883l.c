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
#define HMC58X3_DATA_OVERFLOW   (-4096)

// A reset or brownout leaves it in single measurement mode: the data freezes but still looks valid
#define HMC58X3_CONFIG_REFRESH_INTERVAL 10

static bool hmc5883lRead(magDev_t * mag)
{
    static uint8_t samplesSinceConfig = 0;
    uint8_t buf[6];
    bool ack;

    if (mag->busDev->busType == BUSTYPE_SPI) {
        ack = busReadBuf(mag->busDev, MAG_DATA_REGISTER_SPI, buf, 6);
    }
    else {
        ack = busReadBuf(mag->busDev, MAG_DATA_REGISTER, buf, 6);
    }

    // After the read: a write restarts the measurement, which is ready by the next sample
    if (++samplesSinceConfig >= HMC58X3_CONFIG_REFRESH_INTERVAL) {
        samplesSinceConfig = 0;
        // CRB resets to the gain used here; continuous mode only once CRA is back
        if (busWrite(mag->busDev, HMC58X3_R_CONFA, HMC58X3_CONFA_VALUE)) {
            busWrite(mag->busDev, HMC58X3_R_MODE, HMC58X3_MODE_CONTINUOUS);
        }
    }

    if (!ack) {
        mag->magADCRaw[X] = 0;
        mag->magADCRaw[Y] = 0;
        mag->magADCRaw[Z] = 0;
        return false;
    }

    mag->magADCRaw[X] = (int16_t)(buf[0] << 8 | buf[1]);
    mag->magADCRaw[Z] = (int16_t)(buf[2] << 8 | buf[3]);
    mag->magADCRaw[Y] = (int16_t)(buf[4] << 8 | buf[5]);

    // An overflowed axis reads -4096
    return mag->magADCRaw[X] != HMC58X3_DATA_OVERFLOW && mag->magADCRaw[Y] != HMC58X3_DATA_OVERFLOW
        && mag->magADCRaw[Z] != HMC58X3_DATA_OVERFLOW;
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
    mag->read = hmc5883lRead;

    return true;
}
#endif
