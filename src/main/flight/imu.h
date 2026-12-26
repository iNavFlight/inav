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
#include "common/maths.h"
#include "common/vector.h"
#include "common/quaternion.h"
#include "common/time.h"
#include "config/parameter_group.h"

extern fpVector3_t imuMeasuredAccelBF;         // cm/s/s
extern fpVector3_t imuMeasuredRotationBF;       // rad/s
extern fpVector3_t HeadVecEFFiltered;

typedef union {
    int16_t raw[XYZ_AXIS_COUNT];
    struct {
        // absolute angle inclination in multiple of 0.1 degree    180 deg = 1800
        int16_t roll;       // +ve = Roll right
        int16_t pitch;      // +ve = Pitch down !
        int16_t yaw;        // +ve = Yaw right
    } values;
} attitudeEulerAngles_t;

extern fpQuaternion_t orientation;
extern attitudeEulerAngles_t attitude;
extern float rMat[3][3];

typedef struct imuConfig_s {
    uint16_t dcm_kp_acc;                    // DCM filter proportional gain ( x 10000) for accelerometer
    uint16_t dcm_ki_acc;                    // DCM filter integral gain ( x 10000) for accelerometer
    uint16_t dcm_kp_mag;                    // DCM filter proportional gain ( x 10000) for magnetometer and GPS heading
    uint16_t dcm_ki_mag;                    // DCM filter integral gain ( x 10000) for magnetometer and GPS heading
    uint8_t small_angle;
    uint8_t acc_ignore_rate;
    uint8_t acc_ignore_slope;
    uint8_t gps_yaw_windcomp;
    uint8_t inertia_comp_method;
    uint16_t gps_yaw_weight;
#ifdef USE_GSF_YAW
    uint8_t gsf_yaw;                        // heading from the GSF yaw estimator once it has settled
#endif
} imuConfig_t;

PG_DECLARE(imuConfig_t, imuConfig);

typedef struct imuRuntimeConfig_s {
    float dcm_kp_acc;
    float dcm_ki_acc;
    float dcm_kp_mag;
    float dcm_ki_mag;
    /* Precomputed anti-windup limit for imuMahonyAHRSupdate(): equals
     * DEGREES_TO_RADIANS(2) * (dcm_kp_acc + dcm_kp_mag) / 2.
     * Updated once by imuConfigure() whenever settings are saved, so the
     * hot PID path reads a single float instead of doing arithmetic. */
    float dcm_i_limit;
    uint8_t small_angle;
} imuRuntimeConfig_t;

typedef enum
{
    COMPMETHOD_VELNED = 0,
    COMPMETHOD_TURNRATE,
    COMPMETHOD_ADAPTIVE
} imu_inertia_comp_method_e;

void imuConfigure(void);

void imuSetMagneticDeclination(float declinationDeg);
float imuGetMagneticDeclination(void);   // rad, east positive, as the AHRS applies it
void imuUpdateAttitude(timeUs_t currentTimeUs);
void imuUpdateAccelerometer(void);
float calculateCosTiltAngle(void);
bool isImuReady(void);
bool isImuHeadingValid(void);
bool isYawZeroResetAllowed(void);

void imuTransformVectorBodyToEarth(fpVector3_t * v);
void imuTransformVectorEarthToBody(fpVector3_t * v);
// Magnitude along the physical airframe nose axis, independent of tailsitter MC/FW frame.
float imuGetAirframeForwardSpeed(const fpVector3_t *earthVelocity);

#ifdef USE_GSF_YAW
bool imuGetCompassHeading(float *heading);
#endif

void imuInit(void);

#if defined(SITL_BUILD)
void imuSetAttitudeRPY(int16_t roll, int16_t pitch, int16_t yaw);
#endif
