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
#include "drivers/accgyro/accgyro_icm56686.h"
#include "drivers/accgyro/accgyro_mpu.h"
#include "drivers/accgyro/accgyro_lsm6dxx.h"
#include "drivers/bus.h"
#include "drivers/time.h"
#include "fc/config.h"
#include "rx/rx.h"
#include "sensors/acceleration.h"
#include "sensors/gyro.h"

#define LSM6DSK320X_CHIP_ID 0x75

void gff4Lsm6dSetSpeed(const busDevice_t *dev, busSpeed_e speed)
{
    if (speed < BUS_SPEED_STANDARD) {
        busSetSpeed(dev, speed);
        return;
    }

    // SPI1 runs from 84 MHz. Even STANDARD (/8) exceeds the ST limit of 10 MHz.
    SPI_Cmd(SPI1, DISABLE);
    SPI1->CR1 = (SPI1->CR1 & ~SPI_CR1_BR) | SPI_BaudRatePrescaler_16;
    SPI_Cmd(SPI1, ENABLE);
}

static accelerationSensor_e detectImu(void)
{
    // All three parts use the same SPI mode and CS. Check IDs before configuring U3.
    busDevice_t *dev = busDeviceInit(BUSTYPE_SPI, DEVHW_LSM6D, 0, OWNER_MPU);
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
        if (busRead(dev, ICM56686_RA_WHO_AM_I, &id) && id == ICM56686_WHO_AM_I_CONST) {
            current = ACC_ICM56686;
        } else if (busRead(dev, LSM6DXX_REG_WHO_AM_I, &id) && id == LSM6DSK320X_CHIP_ID) {
            current = ACC_LSM6DXX;
        } else if (busRead(dev, MPU_RA_WHO_AM_I, &id) && id == ICM42688P_WHO_AM_I_CONST) {
            current = ACC_ICM42605;
        }

        // Avoid discarding calibration after a single spurious read during power-up.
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
    accelerometerConfig_t *accConfig = accelerometerConfigMutable();
    // Leave an explicitly disabled accelerometer and unrelated drivers to INAV.
    if (accConfig->acc_hardware != ACC_AUTODETECT && accConfig->acc_hardware != ACC_ICM42605 &&
            accConfig->acc_hardware != ACC_ICM56686 && accConfig->acc_hardware != ACC_LSM6DXX) {
        return;
    }

    const accelerationSensor_e detected = detectImu();
    if (detected == ACC_NONE) {
        // sensorsAutodetect() saves NONE if AUTODETECT finds nothing, which the next boot
        // cannot tell apart from a user choice. A concrete driver in RAM prevents that.
        // If another sensor's autodetect saves this placeholder, the next successful
        // probe corrects it.
        if (accConfig->acc_hardware == ACC_AUTODETECT) {
            accConfig->acc_hardware = ACC_LSM6DXX;
        }
        return;
    }

    // INAV caches the accelerometer type and calibration across firmware updates.
    if (detected == accConfig->acc_hardware) {
        return;
    }

    if (accConfig->acc_hardware == ACC_AUTODETECT) {
        // Resolve AUTODETECT here so a later failed probe cannot save NONE over it.
        accConfig->acc_hardware = detected;
        savePreBootImuConfig();
        return;
    }

    gyroConfig_t *config = gyroConfigMutable();
    config->init_gyro_cal_enabled = true;
    config->gravity_cmss_cal = 0;
    accConfig->acc_hardware = detected;
    accConfig->acc_temp_correction = 0;
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        config->gyro_zero_cal[axis] = 0;
        accConfig->accZero.raw[axis] = 0;
        accConfig->accGain.raw[axis] = 4096;
    }
    accSetCalibrationValues();
    savePreBootImuConfig();
}
