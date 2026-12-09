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
#define HMC58X3_MODE_MASK       0x03
#define HMC58X3_DATA_OVERFLOW   (-4096)

// A reset or brownout leaves it in single measurement mode: the data freezes but still looks valid
#define HMC58X3_MODE_CHECK_INTERVAL 10
// A part whose mode never reads back as written keeps working as before instead of failing every sample
#define HMC58X3_MODE_FIXES_BEFORE_GIVING_UP 10

static void hmc5883lConfigure(magDev_t * mag)
{
    busWrite(mag->busDev, HMC58X3_R_CONFA, HMC58X3_CONFA_VALUE);
    busWrite(mag->busDev, HMC58X3_R_CONFB, HMC58X3_CONFB_VALUE);
    busWrite(mag->busDev, HMC58X3_R_MODE, HMC58X3_MODE_CONTINUOUS);
}

static bool hmc5883lRead(magDev_t * mag)
{
    static uint8_t samplesSinceModeCheck = 0;
    static uint8_t failedModeFixes = 0;
    uint8_t buf[6];
    bool ack;

    mag->magADCRaw[X] = 0;
    mag->magADCRaw[Y] = 0;
    mag->magADCRaw[Z] = 0;

    if (samplesSinceModeCheck >= HMC58X3_MODE_CHECK_INTERVAL && failedModeFixes < HMC58X3_MODE_FIXES_BEFORE_GIVING_UP) {
        uint8_t mode;
        if (!busRead(mag->busDev, HMC58X3_R_MODE, &mode)) {
            return false;
        }
        if ((mode & HMC58X3_MODE_MASK) != HMC58X3_MODE_CONTINUOUS) {
            failedModeFixes++;
            hmc5883lConfigure(mag);     // the next sample checks the mode again
            return false;
        }
        failedModeFixes = 0;
        samplesSinceModeCheck = 0;
    }

    if (mag->busDev->busType == BUSTYPE_SPI) {
        ack = busReadBuf(mag->busDev, MAG_DATA_REGISTER_SPI, buf, 6);
    }
    else {
        ack = busReadBuf(mag->busDev, MAG_DATA_REGISTER, buf, 6);
    }

    if (!ack) {
        return false;
    }
    if (samplesSinceModeCheck < HMC58X3_MODE_CHECK_INTERVAL) {
        samplesSinceModeCheck++;
    }

    const int16_t x = (int16_t)(buf[0] << 8 | buf[1]);
    const int16_t z = (int16_t)(buf[2] << 8 | buf[3]);
    const int16_t y = (int16_t)(buf[4] << 8 | buf[5]);

    if (x == HMC58X3_DATA_OVERFLOW || y == HMC58X3_DATA_OVERFLOW || z == HMC58X3_DATA_OVERFLOW) {
        return false;
    }

    mag->magADCRaw[X] = x;
    mag->magADCRaw[Y] = y;
    mag->magADCRaw[Z] = z;

    return true;
}

static bool hmc5883lInit(magDev_t * mag)
{
    busWrite(mag->busDev, HMC58X3_R_CONFA, HMC58X3_CONFA_VALUE);
    delay(5);

    busWrite(mag->busDev, HMC58X3_R_CONFB, HMC58X3_CONFB_VALUE);
    delay(5);

    busWrite(mag->busDev, HMC58X3_R_MODE, HMC58X3_MODE_CONTINUOUS);
    delay(100);

    // The read's mode check catches a lost mode write; failing here would drop the compass until reboot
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
