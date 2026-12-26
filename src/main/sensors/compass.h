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

#pragma once

#include "common/axis.h"
#include "common/time.h"

#include "config/parameter_group.h"

#include "drivers/compass/compass.h"

#include "sensors/sensors.h"

// Type of magnetometer used/detected
typedef enum {
    MAG_NONE = 0,
    MAG_AUTODETECT,
    MAG_HMC5883,
    MAG_AK8975,
    MAG_MAG3110,
    MAG_AK8963,
    MAG_IST8310,
    MAG_QMC5883,
    MAG_QMC5883P,
    MAG_MPU9250,
    MAG_IST8308,
    MAG_LIS3MDL,
    MAG_MSP,
    MAG_RM3100,
    MAG_VCM5883,
    MAG_MLX90393,
    MAG_LIS2MDL,
    MAG_FAKE,
    MAG_MAX = MAG_FAKE
} magSensor_e;

typedef struct mag_s {
    magDev_t dev;
    float magADC[XYZ_AXIS_COUNT];
    float magADCUnaligned[XYZ_AXIS_COUNT]; // calibrated (zero/gain), but not alignment-rotated
} mag_t;

extern mag_t mag;

#ifdef USE_MAG

typedef struct compassConfig_s {
    int16_t mag_declination;                // Get your magnetic declination from here : http://magnetic-declination.com/
                                            // For example, -6deg 37min, = -637 Japan, format is [sign]dddmm (degreesminutes) default is zero.
    sensor_align_e mag_align;               // on-board mag alignment. Ignored if externally aligned via *DeciDegrees.
    uint8_t mag_hardware;                   // Which mag hardware to use on boards with more than one device
    flightDynamicsTrims_t magZero;
    int16_t magGain[XYZ_AXIS_COUNT];
#ifdef USE_DUAL_MAG
    uint8_t mag_to_use;
#endif
    uint8_t magCalibrationTimeLimit;        // Time for compass calibration (seconds)
    int16_t rollDeciDegrees;                // Alignment for external mag on the roll (X) axis (0.1deg)
    int16_t pitchDeciDegrees;               // Alignment for external mag on the pitch (Y) axis (0.1deg)
    int16_t yawDeciDegrees;                 // Alignment for external mag on the yaw (Z) axis (0.1deg)
#ifdef USE_MAG_LEARN
    uint8_t magLearn;                       // Refit magZero from the samples of each flight, saved at disarm
#endif
#ifdef USE_MAG_GUIDED_CAL
    // At the end with zero defaults: a record stored before reads as no cross terms and all sides
    int16_t magGainCross[XYZ_AXIS_COUNT];   // off-diagonal terms of the gain matrix: xy, xz, yz
    uint8_t magCalibrationSides;            // one bit per side of the guided calibration, 0 for all six
#endif
} compassConfig_t;

PG_DECLARE(compassConfig_t, compassConfig);

// Regular sample rate of the compass task. compassUpdate() returns it after every sample, so it is the only place
// the rate can be set
#if defined(USE_MAG_MPU9250)
// fixme temporary solution for AK6983 via slave I2C on MPU9250
#define COMPASS_UPDATE_RATE_HZ      40
#else
#define COMPASS_UPDATE_RATE_HZ      10
#endif
#define COMPASS_UPDATE_PERIOD_US    (1000000 / COMPASS_UPDATE_RATE_HZ)

bool compassDetect(magDev_t *dev, magSensor_e magHardwareToUse);
bool compassInit(void);
uint32_t compassUpdate(timeUs_t currentTimeUs);
bool compassIsReady(void);
bool compassIsHealthy(void);
bool compassIsCalibrationComplete(void);
bool compassIsCalibrating(void);

#endif
