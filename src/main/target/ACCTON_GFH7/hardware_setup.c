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

#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

#include "common/utils.h"
#include "drivers/accgyro/accgyro_mpu.h"
#include "drivers/accgyro/accgyro_lsm6dxx.h"
#include "drivers/bus.h"
#include "drivers/time.h"
#include "fc/config.h"
#include "rx/rx.h"
#include "sensors/acceleration.h"
#include "sensors/gyro.h"

#define LSM6DSK320X_CHIP_ID 0x75

static accelerationSensor_e detectImu(uint8_t tag)
{
    // Both descriptors for a socket use the same SPI mode, CS and bus. Only read IDs
    // here, leaving device setup and scratchpad allocation to the normal drivers.
    busDevice_t *dev = busDeviceInit(BUSTYPE_SPI, DEVHW_LSM6D, tag, OWNER_MPU);
    if (!dev) {
        return ACC_NONE;
    }

    busSetSpeed(dev, BUS_SPEED_INITIALIZATION);
    accelerationSensor_e previous = ACC_NONE;
    accelerationSensor_e detected = ACC_NONE;
    for (int attempt = 0; attempt < 10; attempt++) {
        delay(10);
        uint8_t id;
        accelerationSensor_e current = ACC_NONE;
        if (busRead(dev, LSM6DXX_REG_WHO_AM_I, &id) && id == LSM6DSK320X_CHIP_ID) {
            current = ACC_LSM6DXX;
        } else if (busRead(dev, MPU_RA_WHO_AM_I, &id) && id == ICM42688P_WHO_AM_I_CONST) {
            current = ACC_ICM42605;
        }

        // The first SPI transfer after power-up may be unreliable.
        if (current != ACC_NONE && current == previous) {
            detected = current;
            break;
        }
        previous = current;
    }
    busDeviceDeInit(dev);
    return detected;
}

static void savePreBootImuConfig(void)
{
    suspendRxSignal();
    writeEEPROM();
    resumeRxSignal();
}

void initialisePreBootHardware(void)
{
    const uint8_t preferred = gyroConfig()->gyro_to_use;
    uint8_t tag = preferred == 0 ? 0 : 1;
    accelerationSensor_e type = detectImu(tag);
    if (type == ACC_NONE) {
        tag = 1 - tag;
        type = detectImu(tag);
    }

    accelerometerConfig_t *accConfig = accelerometerConfigMutable();
    if (type == ACC_NONE) {
        // sensorsAutodetect() saves the detected accelerometer, including NONE,
        // whenever acc_hardware is still AUTODETECT. A boot with no IMU would
        // then store NONE, and the next boot could not tell that apart from a
        // user who set NONE on purpose. Keep a concrete driver in RAM so that
        // failed result is not written. Saved AUTODETECT is retried next boot
        // unless another sensor's autodetect save stores this placeholder, in
        // which case the next successful probe corrects the driver.
        if (accConfig->acc_hardware == ACC_AUTODETECT) {
            accConfig->acc_hardware = ACC_LSM6DXX;
        }
        return;
    }

    // INAV caches the accelerometer driver and one set of calibration values.
    // Relearn them only when the selected socket or its fitted part has changed.
    // ACC_NONE is a user choice, not a sign that the fitted part changed.
    const bool accDisabled = accConfig->acc_hardware == ACC_NONE;
    if (tag == preferred && (accDisabled || accConfig->acc_hardware == type)) {
        return;
    }

    if (tag == preferred && accConfig->acc_hardware == ACC_AUTODETECT) {
        // Resolve AUTODETECT here so a later failed accelerometer probe cannot
        // save NONE over a setting that should stay AUTODETECT.
        accConfig->acc_hardware = type;
        savePreBootImuConfig();
        return;
    }

    gyroConfig_t *config = gyroConfigMutable();
    config->gyro_to_use = tag;
    config->init_gyro_cal_enabled = true;
    config->gravity_cmss_cal = 0;
    if (!accDisabled) {
        accConfig->acc_hardware = type;
    }
    accConfig->acc_temp_correction = 0;
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        config->gyro_zero_cal[axis] = 0;
        accConfig->accZero.raw[axis] = 0;
        accConfig->accGain.raw[axis] = 4096;
    }
    accSetCalibrationValues();
    // sensorsAutodetect() only writes EEPROM for AUTODETECT. Persist the new
    // socket, driver and cleared calibration even when the accelerometer is NONE.
    savePreBootImuConfig();
}
