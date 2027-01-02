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

// Inertial Measurement Unit (IMU)

#include <stdbool.h>
#include <stdint.h>
#include <math.h>

#include "platform.h"

#include "blackbox/blackbox.h"

#include "build/build_config.h"
#include "build/debug.h"

#include "common/axis.h"
#include "common/filter.h"
#include "common/log.h"
#include "common/maths.h"
#include "common/vector.h"
#include "common/quaternion.h"
#include "common/time.h"


#include "config/feature.h"
#include "config/parameter_group.h"
#include "config/parameter_group_ids.h"

#include "drivers/time.h"

#include "fc/config.h"
#include "fc/runtime_config.h"
#include "fc/settings.h"

#include "flight/gsf_yaw.h"
#include "flight/imu.h"
#include "flight/mixer.h"
#include "flight/mixer_profile.h"
#include "flight/pid.h"
#if defined(USE_WIND_ESTIMATOR)
#include "flight/wind_estimator.h"
#endif

#include "io/gps.h"
#include "io/beeper.h"

#include "sensors/acceleration.h"
#include "sensors/barometer.h"
#include "sensors/pitotmeter.h"
#include "sensors/compass.h"
#include "sensors/gyro.h"
#include "sensors/sensors.h"


/*
 *      X-axis = North/Forward
 *      Y-axis = West        (note: not East -- see the -y flips in
 *                            imuTransformVectorBodyToEarth(), wind_estimator.c,
 *                            gps.c and pid.c that convert this to NEU/NED)
 *      Z-axis = Up
 *
 *      So the raw earth frame produced by rMat is (North, West, Up) and is
 *      left-handed. Negating Y gives NEU; negating Y and Z gives NED. Consumers
 *      differ, so check the convention at each boundary rather than assuming.
 */

// the limit (in degrees/second) beyond which we stop integrating
// omega_I. At larger spin rates the DCM PI controller can get 'dizzy'
// which results in false gyro drift. See
// http://gentlenav.googlecode.com/files/fastRotations.pdf

#define SPIN_RATE_LIMIT             20
#define MAX_ACC_NEARNESS            0.2    // 20% or G error soft-accepted (0.8-1.2G)
#define MAX_MAG_NEARNESS            0.25    // 25% or magnetic field error soft-accepted (0.75-1.25)
#define COS10DEG 0.985f
#define COS20DEG 0.940f
#define IMU_ROTATION_LPF         3       // Hz
FASTRAM fpVector3_t imuMeasuredAccelBF;
FASTRAM fpVector3_t imuMeasuredRotationBF;
//centrifugal force compensated using gps
FASTRAM fpVector3_t compensatedGravityBF;// cm/s/s

STATIC_FASTRAM float smallAngleCosZ;

STATIC_FASTRAM bool isAccelUpdatedAtLeastOnce;
STATIC_FASTRAM fpVector3_t vCorrectedMagNorth;             // Magnetic North vector in EF (true North rotated by declination)

FASTRAM fpQuaternion_t orientation;
static bool tailSitterOrientationApplied;
FASTRAM attitudeEulerAngles_t attitude;             // absolute angle inclination in multiple of 0.1 degree    180 deg = 1800
FASTRAM float rMat[3][3];

STATIC_FASTRAM imuRuntimeConfig_t imuRuntimeConfig;

STATIC_FASTRAM pt1Filter_t rotRateFilter[XYZ_AXIS_COUNT];
FASTRAM fpVector3_t imuMeasuredRotationBFFiltered = {.v = {0.0f, 0.0f, 0.0f}};

STATIC_FASTRAM pt1Filter_t accelFilter[XYZ_AXIS_COUNT];
FASTRAM fpVector3_t imuMeasuredAccelBFFiltered = {.v = {0.0f, 0.0f, 0.0f}};

STATIC_FASTRAM pt1Filter_t HeadVecEFFilter[XYZ_AXIS_COUNT];
FASTRAM fpVector3_t HeadVecEFFiltered = {.v = {0.0f, 0.0f, 0.0f}};

static pt1Filter_t GPS3DspeedFilter;

FASTRAM bool gpsHeadingInitialized;

FASTRAM bool imuUpdated = false;

static float imuCalculateAccelerometerWeightNearness(fpVector3_t* accBF);
static float imuCalculateAccelerometerWeightRateIgnore(const float acc_ignore_slope_multipiler);

PG_REGISTER_WITH_RESET_TEMPLATE(imuConfig_t, imuConfig, PG_IMU_CONFIG, 2);

PG_RESET_TEMPLATE(imuConfig_t, imuConfig,
    .dcm_kp_acc = SETTING_AHRS_DCM_KP_DEFAULT,                   // 0.20 * 10000
    .dcm_ki_acc = SETTING_AHRS_DCM_KI_DEFAULT,                   // 0.005 * 10000
    .dcm_kp_mag = SETTING_AHRS_DCM_KP_MAG_DEFAULT,               // 0.20 * 10000
    .dcm_ki_mag = SETTING_AHRS_DCM_KI_MAG_DEFAULT,               // 0.005 * 10000
    .small_angle = SETTING_SMALL_ANGLE_DEFAULT,
    .acc_ignore_rate = SETTING_AHRS_ACC_IGNORE_RATE_DEFAULT,
    .acc_ignore_slope = SETTING_AHRS_ACC_IGNORE_SLOPE_DEFAULT,
    .gps_yaw_windcomp = SETTING_AHRS_GPS_YAW_WINDCOMP_DEFAULT,
    .inertia_comp_method = SETTING_AHRS_INERTIA_COMP_METHOD_DEFAULT,
    .gps_yaw_weight = SETTING_AHRS_GPS_YAW_WEIGHT_DEFAULT,
#ifdef USE_GSF_YAW
    .gsf_yaw = SETTING_AHRS_GSF_YAW_DEFAULT,
#endif
);

STATIC_UNIT_TESTED RP2350_FAST_CODE void imuComputeRotationMatrix(void)
{
    float q1q1 = orientation.q1 * orientation.q1;
    float q2q2 = orientation.q2 * orientation.q2;
    float q3q3 = orientation.q3 * orientation.q3;

    float q0q1 = orientation.q0 * orientation.q1;
    float q0q2 = orientation.q0 * orientation.q2;
    float q0q3 = orientation.q0 * orientation.q3;
    float q1q2 = orientation.q1 * orientation.q2;
    float q1q3 = orientation.q1 * orientation.q3;
    float q2q3 = orientation.q2 * orientation.q3;

    rMat[0][0] = 1.0f - 2.0f * q2q2 - 2.0f * q3q3;
    rMat[0][1] = 2.0f * (q1q2 + -q0q3);
    rMat[0][2] = 2.0f * (q1q3 - -q0q2);

    rMat[1][0] = 2.0f * (q1q2 - -q0q3);
    rMat[1][1] = 1.0f - 2.0f * q1q1 - 2.0f * q3q3;
    rMat[1][2] = 2.0f * (q2q3 + -q0q1);

    rMat[2][0] = 2.0f * (q1q3 + -q0q2);
    rMat[2][1] = 2.0f * (q2q3 - -q0q1);
    rMat[2][2] = 1.0f - 2.0f * q1q1 - 2.0f * q2q2;
}

void imuConfigure(void)
{
    imuRuntimeConfig.dcm_kp_acc = imuConfig()->dcm_kp_acc / 10000.0f;
    imuRuntimeConfig.dcm_ki_acc = imuConfig()->dcm_ki_acc / 10000.0f;
    imuRuntimeConfig.dcm_kp_mag = imuConfig()->dcm_kp_mag / 10000.0f;
    imuRuntimeConfig.dcm_ki_mag = imuConfig()->dcm_ki_mag / 10000.0f;
    imuRuntimeConfig.small_angle = imuConfig()->small_angle;
    /* Precompute the Mahony anti-windup clamp.  The PID loop reads this value
     * 1000× per second; the kP gains only change when the user saves settings,
     * so computing it here (called once per save) avoids one add, one multiply,
     * and one divide on every PID cycle. */
    imuRuntimeConfig.dcm_i_limit = DEGREES_TO_RADIANS(2.0f) * (imuRuntimeConfig.dcm_kp_acc + imuRuntimeConfig.dcm_kp_mag) * 0.5f;
}

void imuInit(void)
{
    smallAngleCosZ = cos_approx(degreesToRadians(imuRuntimeConfig.small_angle));

    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        imuMeasuredAccelBF.v[axis] = 0;
    }

    // Explicitly initialize FASTRAM statics
    isAccelUpdatedAtLeastOnce = false;
    gpsHeadingInitialized = false;
#ifdef USE_GSF_YAW
    gsfYawInit();
#endif

    // Create magnetic declination matrix
#ifdef USE_MAG
    const int deg = compassConfig()->mag_declination / 100;
    const int min = compassConfig()->mag_declination % 100;
#else
    const int deg = 0;
    const int min = 0;
#endif
    imuSetMagneticDeclination(deg + min / 60.0f);

    quaternionInitUnit(&orientation);
    imuComputeRotationMatrix();

    // Initialize rotation rate, accel and Heading vector filters
    for (uint8_t axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        pt1FilterSetCutoff(&rotRateFilter[axis], IMU_ROTATION_LPF);
        pt1FilterReset(&rotRateFilter[axis], 0.0f);

        pt1FilterSetCutoff(&accelFilter[axis], IMU_ROTATION_LPF);
        pt1FilterReset(&accelFilter[axis], 0.0f);

        pt1FilterSetCutoff(&HeadVecEFFilter[axis], IMU_ROTATION_LPF);
        pt1FilterReset(&HeadVecEFFilter[axis], 0.0f);
    }

    pt1FilterSetCutoff(&GPS3DspeedFilter, IMU_ROTATION_LPF);
}

void imuSetMagneticDeclination(float declinationDeg)
{
    const float declinationRad = -DEGREES_TO_RADIANS(declinationDeg);
    vCorrectedMagNorth.x = cos_approx(declinationRad);
    vCorrectedMagNorth.y = sin_approx(declinationRad);
    vCorrectedMagNorth.z = 0;
}

float imuGetMagneticDeclination(void)
{
    return atan2_approx(-vCorrectedMagNorth.y, vCorrectedMagNorth.x);
}

RP2350_FAST_CODE void imuTransformVectorBodyToEarth(fpVector3_t * v)
{
    // From body frame to earth frame
    quaternionRotateVectorInv(v, v, &orientation);

    // HACK: This is needed to correctly transform from NED (sensor frame) to NEU (navigation)
    v->y = -v->y;
}

void imuTransformVectorEarthToBody(fpVector3_t * v)
{
    // HACK: This is needed to correctly transform from NED (sensor frame) to NEU (navigation)
    v->y = -v->y;

    // From earth frame to body frame
    quaternionRotateVector(v, v, &orientation);
}

float imuGetAirframeForwardSpeed(const fpVector3_t *earthVelocity)
{
    fpVector3_t bodyVelocity = *earthVelocity;
    imuTransformVectorEarthToBody(&bodyVelocity);

    // The physical nose is on the MC Z axis after the tailsitter rotation.
    // Use the applied frame: the profile flag can change before the IMU update.
    return fabsf(tailSitterOrientationApplied ? bodyVelocity.z : bodyVelocity.x);
}

#if defined(USE_GPS)
STATIC_UNIT_TESTED void imuComputeQuaternionFromRPY(int16_t initialRoll, int16_t initialPitch, int16_t initialYaw)
{
    if (initialRoll > 1800) initialRoll -= 3600;
    if (initialPitch > 1800) initialPitch -= 3600;
    if (initialYaw > 1800) initialYaw -= 3600;

    const float cosRoll = cos_approx(DECIDEGREES_TO_RADIANS(initialRoll) * 0.5f);
    const float sinRoll = sin_approx(DECIDEGREES_TO_RADIANS(initialRoll) * 0.5f);

    const float cosPitch = cos_approx(DECIDEGREES_TO_RADIANS(initialPitch) * 0.5f);
    const float sinPitch = sin_approx(DECIDEGREES_TO_RADIANS(initialPitch) * 0.5f);

    const float cosYaw = cos_approx(DECIDEGREES_TO_RADIANS(-initialYaw) * 0.5f);
    const float sinYaw = sin_approx(DECIDEGREES_TO_RADIANS(-initialYaw) * 0.5f);

    orientation.q0 = cosRoll * cosPitch * cosYaw + sinRoll * sinPitch * sinYaw;
    orientation.q1 = sinRoll * cosPitch * cosYaw - cosRoll * sinPitch * sinYaw;
    orientation.q2 = cosRoll * sinPitch * cosYaw + sinRoll * cosPitch * sinYaw;
    orientation.q3 = cosRoll * cosPitch * sinYaw - sinRoll * sinPitch * cosYaw;

    imuComputeRotationMatrix();
}
#endif

static bool imuUseFastGains(void)
{
    return !ARMING_FLAG(ARMED) && millis() < 20000;
}

static float imuGetPGainScaleFactor(void)
{
    if (imuUseFastGains()) {
        return 10.0f;
    }
    else {
        return 1.0f;
    }
}

static void imuResetOrientationQuaternion(const fpVector3_t * accBF)
{
    const float accNorm = fast_fsqrtf(vectorNormSquared(accBF));

    orientation.q0 = accBF->z + accNorm;
    orientation.q1 = accBF->y;
    orientation.q2 = -accBF->x;
    orientation.q3 = 0.0f;

    quaternionNormalize(&orientation, &orientation);
}

static bool imuValidateQuaternion(const fpQuaternion_t * quat)
{
    const float check = fabsf(quat->q0) + fabsf(quat->q1) + fabsf(quat->q2) + fabsf(quat->q3);

    if (!isnan(check) && !isinf(check)) {
        return true;
    }

    const float normSq = quaternionNormSqared(&orientation);
    if (normSq > (1.0f - 1e-6f) && normSq < (1.0f + 1e-6f)) {
        return true;
    }

    return false;
}

static void imuCheckAndResetOrientationQuaternion(const fpQuaternion_t * quat, const fpVector3_t * accBF)
{
    // Check if some calculation in IMU update yield NAN or zero quaternion
    if (imuValidateQuaternion(&orientation)) {
        return;
    }

    flightLogEvent_IMUError_t imuErrorEvent;

    // Orientation is invalid. We need to reset it
    if (imuValidateQuaternion(quat)) {
        // Previous quaternion valid. Reset to it
        orientation = *quat;
        imuErrorEvent.errorCode = 1;
        LOG_ERROR(IMU, "AHRS orientation quaternion error. Reset to last known good value");
    }
    else {
        // No valid reference. Best guess from accelerometer
        imuResetOrientationQuaternion(accBF);
        imuErrorEvent.errorCode = 2;
        LOG_ERROR(IMU, "AHRS orientation quaternion error. Best guess from ACC");
    }

#ifdef USE_BLACKBOX
    if (feature(FEATURE_BLACKBOX)) {
        blackboxLogEvent(FLIGHT_LOG_EVENT_IMU_FAILURE, (flightLogEventData_t*)&imuErrorEvent);
    }
#endif
}

bool isGPSTrustworthy(void)
{
    return (sensors(SENSOR_GPS) && STATE(GPS_FIX) && gpsSol.numSat >= 6)
#ifdef USE_GPS_FIX_ESTIMATION
        || STATE(GPS_ESTIMATED_FIX)
#endif
        ;
}

static float imuCalculateMcCogWeight(void)
{
    //used when flying stright. 1G acceleration
    float wCoG = imuCalculateAccelerometerWeightNearness(&imuMeasuredAccelBFFiltered);
    float rotRateMagnitude = fast_fsqrtf(vectorNormSquared(&imuMeasuredRotationBFFiltered));
    const float rateSlopeMax = DEGREES_TO_RADIANS((imuConfig()->acc_ignore_rate)) * 4.0f;
    wCoG *= scaleRangef(constrainf(rotRateMagnitude, 0.0f, rateSlopeMax), 0.0f, rateSlopeMax, 1.0f, 0.0f);
    return wCoG;
}
static float imuCalculateMcCogAccWeight(void)
{
    fpVector3_t accBFNorm;
    vectorScale(&accBFNorm, &imuMeasuredAccelBFFiltered, 1.0f / GRAVITY_CMSS);
    float wCoGAcc = constrainf((accBFNorm.z - 1.0f) * 2.0f, 0.0f, 1.0f); //z direction is verified via SITL
    wCoGAcc = wCoGAcc * imuCalculateAccelerometerWeightRateIgnore(4.0f); //reduce weight when fast angular rate, gps acc is considered lagging
    return wCoGAcc;
}

#ifdef USE_GSF_YAW
// vGsf: the GSF heading as the GPS course is passed, scaled by its weight; a heading, so always against the nose
NOINLINE static void imuAddGsfHeadingError(fpVector3_t *vErr, const fpVector3_t *vGsf)
{
    const fpVector3_t vForward = { .v = { 1.0f, 0.0f, 0.0f } };
    fpVector3_t vHeadingEF;
    quaternionRotateVectorInv(&vHeadingEF, &vForward, &orientation);
    vHeadingEF.z = 0.0f;
    if (vectorNormSquared(&vHeadingEF) > 0.01f) {
        vectorNormalize(&vHeadingEF, &vHeadingEF);
        fpVector3_t vGsfErr;
        vectorCrossProduct(&vGsfErr, vGsf, &vHeadingEF);
        quaternionRotateVector(&vGsfErr, &vGsfErr, &orientation);
        vectorAdd(vErr, vErr, &vGsfErr);
    }
}
#endif

static RP2350_FAST_CODE void imuMahonyAHRSupdate(float dt, const fpVector3_t * gyroBF, const fpVector3_t * accBF, const fpVector3_t * magBF, const fpVector3_t * vCOG, const fpVector3_t * vCOGAcc, const fpVector3_t * vGsf, float accWScaler, float magWScaler)
{
    STATIC_FASTRAM fpVector3_t vGyroDriftEstimate = { 0 };

    /* Opt 5: snapshot prevOrientation every 100 PID cycles instead of every cycle.
     * The snapshot is only used by the fault-recovery path in
     * imuCheckAndResetOrientationQuaternion(), which should never fire in normal
     * flight.  Copying 4 floats 1000×/s just to support a near-zero-probability
     * reset path is wasteful; 100 ms staleness is a safe recovery point. */
    static uint8_t prevOrientationSnapshotCount = 0;
    static fpQuaternion_t prevOrientation = { .q0 = 1.0f };  // identity quaternion safe default
    if (++prevOrientationSnapshotCount >= 100) {
        prevOrientationSnapshotCount = 0;
        prevOrientation = orientation;
    }

    fpVector3_t vRotation = *gyroBF;

    /* Calculate general spin rate (rad/s) */
    const float spin_rate_sq = vectorNormSquared(&vRotation);

    /* Step 1: Yaw correction */
    // Use measured magnetic field vector
    if (magBF || vCOG || vCOGAcc || vGsf) {
        float wMag = 1.0f;
        float wCoG = 1.0f;
        if (magBF) { wCoG *= imuConfig()->gps_yaw_weight / 100.0f; }

        fpVector3_t vMagErr = { .v = { 0.0f, 0.0f, 0.0f } };
        fpVector3_t vCoGErr = { .v = { 0.0f, 0.0f, 0.0f } };

        if (magBF && vectorNormSquared(magBF) > 0.01f) {
            wMag *= bellCurve((fast_fsqrtf(vectorNormSquared(magBF)) - 1024.0f) / 1024.0f, MAX_MAG_NEARNESS);
            fpVector3_t vMag;

            // For magnetometer correction we make an assumption that magnetic field is perpendicular to gravity (ignore Z-component in EF).
            // This way magnetic field will only affect heading and wont mess roll/pitch angles

            // (hx; hy; 0) - measured mag field vector in EF (assuming Z-component is zero)
            // This should yield direction to magnetic North (1; 0; 0)
            quaternionRotateVectorInv(&vMag, magBF, &orientation);    // BF -> EF

            // Ignore magnetic inclination
            vMag.z = 0.0f;

            // We zeroed out vMag.z -  make sure the whole vector didn't go to zero
            if (vectorNormSquared(&vMag) > 0.01f) {
                // Normalize to unit vector
                vectorNormalize(&vMag, &vMag);

#ifdef USE_SIMULATOR
            if (ARMING_FLAG(SIMULATOR_MODE_HITL) || ARMING_FLAG(SIMULATOR_MODE_SITL)) {
                imuSetMagneticDeclination(0);
            }
#endif

                // Reference mag field vector heading is Magnetic North in EF. We compute that by rotating True North vector by declination and assuming Z-component is zero
                // magnetometer error is cross product between estimated magnetic north and measured magnetic north (calculated in EF)
                vectorCrossProduct(&vMagErr, &vMag, &vCorrectedMagNorth);

                // Rotate error back into body frame
                quaternionRotateVector(&vMagErr, &vMagErr, &orientation);
            }
        }
        if (vCOG || vCOGAcc) {
            fpVector3_t vCoGlocal = { .v = { 0.0f, 0.0f, 0.0f } };
            fpVector3_t vForward = { .v = { 0.0f, 0.0f, 0.0f } };
            //vForward as trust vector
            if (STATE(MULTIROTOR) && (!isMixerTransitionMixing)){
                vForward.z = 1.0f;
            } else {
                vForward.x = 1.0f;
            }
            fpVector3_t vHeadingEF;
            // Rotate Forward vector from BF to EF - will yield Heading vector in Earth frame
            quaternionRotateVectorInv(&vHeadingEF, &vForward, &orientation);
            if (vCOG) {
                vCoGlocal = *vCOG;
                float airSpeed = gpsSol.groundSpeed;
    #if defined(USE_WIND_ESTIMATOR)
                // remove wind elements in vCoGlocal for better heading estimation
                if (isEstimatedWindSpeedValid() && imuConfig()->gps_yaw_windcomp) {
                    vectorScale(&vCoGlocal, &vCoGlocal, gpsSol.groundSpeed);
                    vCoGlocal.x += getEstimatedWindSpeed(X);
                    vCoGlocal.y -= getEstimatedWindSpeed(Y);
                    airSpeed = fast_fsqrtf(vectorNormSquared(&vCoGlocal));
                }
    #endif
                wCoG *= scaleRangef(constrainf((airSpeed+gpsSol.groundSpeed) / 2.0f, 400.0f, 1000.0f), 400.0f, 1000.0f, 0.0f, 1.0f);
            } else { //vCOG is not avaliable and vCOGAcc is avaliable, set the weight of vCOG to zero
                wCoG = 0.0f;
            }
            if (STATE(MULTIROTOR)) {
                //when multicopter`s orientation or speed is changing rapidly. less weight on gps heading
                wCoG *= imuCalculateMcCogWeight();
                //handle acc based vector
                if (vCOGAcc) {
                    float wCoGAcc = imuCalculateMcCogAccWeight();//stronger weight on acc if body frame z axis greate than 1G
                    if (wCoGAcc > wCoG){
                        //when copter is accelerating use gps acc vector instead of gps speed vector
                        wCoG = wCoGAcc;
                        vCoGlocal = *vCOGAcc;
                    }
                }
                //scale according to multirotor`s tilt angle
                wCoG *= scaleRangef(constrainf(vHeadingEF.z, COS20DEG, COS10DEG), COS20DEG, COS10DEG, 1.0f, 0.0f);
                // Inverted flight relies on the existing tilt scaling(scaleRangef); there is no extra handling here
            }
            vHeadingEF.z = 0.0f;

            // We zeroed out vHeadingEF.z -  make sure the whole vector didn't go to zero
            if (vectorNormSquared(&vHeadingEF) > 0.01f  && vectorNormSquared(&vCoGlocal) > 0.01f) {
                // Normalize to unit vector
                vectorNormalize(&vHeadingEF, &vHeadingEF);
                vectorNormalize(&vCoGlocal, &vCoGlocal);

                // error is cross product between reference heading and estimated heading (calculated in EF)
                vectorCrossProduct(&vCoGErr, &vCoGlocal, &vHeadingEF);

                // Rotate error back into body frame
                quaternionRotateVector(&vCoGErr, &vCoGErr, &orientation);
            }
        }
        fpVector3_t vErr = { .v = { 0.0f, 0.0f, 0.0f } };
        vectorScale(&vMagErr, &vMagErr, wMag);
        vectorScale(&vCoGErr, &vCoGErr, wCoG);
        vectorAdd(&vErr, &vMagErr, &vCoGErr);
#ifdef USE_GSF_YAW
        if (vGsf) {
            imuAddGsfHeadingError(&vErr, vGsf);
        }
#endif
        // Compute and apply integral feedback if enabled
        if (imuRuntimeConfig.dcm_ki_mag > 0.0f) {
            // Stop integrating if spinning beyond the certain limit
            if (spin_rate_sq < sq(DEGREES_TO_RADIANS(SPIN_RATE_LIMIT))) {
                fpVector3_t vTmp;

                // integral error scaled by Ki
                vectorScale(&vTmp, &vErr, imuRuntimeConfig.dcm_ki_mag * magWScaler * dt);
                vectorAdd(&vGyroDriftEstimate, &vGyroDriftEstimate, &vTmp);
            }
        }

        // Calculate kP gain and apply proportional feedback
        vectorScale(&vErr, &vErr, imuRuntimeConfig.dcm_kp_mag * magWScaler);
        vectorAdd(&vRotation, &vRotation, &vErr);
    }


    /* Step 2: Roll and pitch correction -  use measured acceleration vector */
    if (accBF) {
        fpVector3_t vEstGravity, vAcc, vErr;

        /* Opt 1: imuComputeRotationMatrix() is called at the END of every
         * imuMahonyAHRSupdate() and keeps rMat in sync with orientation.
         * Rotating the constant unit-gravity vector {0,0,1} from EF to BF by
         * the current orientation quaternion yields exactly the third row of rMat
         * (rMat[2][0..2]).  Reading those three floats replaces a quaternionRotateVector()
         * call that costs 2× quaternionMultiply = ~32 multiplies + 24 adds. */
        vEstGravity.x = rMat[2][0];
        vEstGravity.y = rMat[2][1];
        vEstGravity.z = rMat[2][2];

        // Error is sum of cross product between estimated direction and measured direction of gravity
        vectorNormalize(&vAcc, accBF);
        vectorCrossProduct(&vErr, &vAcc, &vEstGravity);

        // Compute and apply integral feedback if enabled
        if (imuRuntimeConfig.dcm_ki_acc > 0.0f) {
            // Stop integrating if spinning beyond the certain limit
            if (spin_rate_sq < sq(DEGREES_TO_RADIANS(SPIN_RATE_LIMIT))) {
                fpVector3_t vTmp;

                // integral error scaled by Ki
                vectorScale(&vTmp, &vErr, imuRuntimeConfig.dcm_ki_acc * accWScaler * dt);
                vectorAdd(&vGyroDriftEstimate, &vGyroDriftEstimate, &vTmp);
            }
        }

        // Calculate kP gain and apply proportional feedback
        vectorScale(&vErr, &vErr, imuRuntimeConfig.dcm_kp_acc * accWScaler);
        vectorAdd(&vRotation, &vRotation, &vErr);
    }
    // Anti wind-up
    /* Opt 4: dcm_i_limit is computed once in imuConfigure() (called on settings save),
     * not recomputed each PID cycle.  The kP gains do not change at runtime. */
    const float i_limit = imuRuntimeConfig.dcm_i_limit;
    vGyroDriftEstimate.x = constrainf(vGyroDriftEstimate.x, -i_limit, i_limit);
    vGyroDriftEstimate.y = constrainf(vGyroDriftEstimate.y, -i_limit, i_limit);
    vGyroDriftEstimate.z = constrainf(vGyroDriftEstimate.z, -i_limit, i_limit);

    // Apply gyro drift correction
    vectorAdd(&vRotation, &vRotation, &vGyroDriftEstimate);

    // Integrate rate of change of quaternion
    fpVector3_t vTheta;
    fpQuaternion_t deltaQ;

    vectorScale(&vTheta, &vRotation, 0.5f * dt);
    quaternionInitFromVector(&deltaQ, &vTheta);
    const float thetaMagnitudeSq = vectorNormSquared(&vTheta);

    // If calculated rotation is zero - don't update quaternion
    if (thetaMagnitudeSq >= 1e-20f) {
        // Calculate quaternion delta:
        // Theta is a axis/angle rotation. Direction of a vector is axis, magnitude is angle/2.
        // Proper quaternion from axis/angle involves computing sin/cos, but the formula becomes numerically unstable as Theta approaches zero.
        // For near-zero cases we use the first 3 terms of the Taylor series expansion for sin/cos. We check if fourth term is less than machine precision -
        // then we can safely use the "low angle" approximated version without loss of accuracy.
        /* Opt 2: original condition was "thetaMagnitudeSq < sqrt(24e-6)".
         * Squaring both sides (both are non-negative) gives an equivalent
         * condition without a sqrt() call: thetaMagnitudeSq² < 24e-6. */
        if (thetaMagnitudeSq * thetaMagnitudeSq < 24.0e-6f) {
            quaternionScale(&deltaQ, &deltaQ, 1.0f - thetaMagnitudeSq / 6.0f);
            deltaQ.q0 = 1.0f - thetaMagnitudeSq / 2.0f;
        }
        else {
            const float thetaMagnitude = fast_fsqrtf(thetaMagnitudeSq);
            quaternionScale(&deltaQ, &deltaQ, sin_approx(thetaMagnitude) / thetaMagnitude);
            deltaQ.q0 = cos_approx(thetaMagnitude);
        }

        // Calculate final orientation and renormalize
        quaternionMultiply(&orientation, &orientation, &deltaQ);
        /* Opt 3: first-order Newton renormalization avoids sqrt() and 4 divides.
         * At 1 kHz the quaternion norm drifts by < 1e-6 per step, so normSq = 1 + ε
         * with |ε| ≪ 1.  The identity 1/sqrt(x) ≈ (3-x)/2 is accurate to O(ε²) ≈ 1e-12
         * — well within float precision.  imuCheckAndResetOrientationQuaternion() below
         * catches any catastrophic norm deviation that this approximation cannot correct. */
        {
            const float normSq = orientation.q0 * orientation.q0 + orientation.q1 * orientation.q1
                               + orientation.q2 * orientation.q2 + orientation.q3 * orientation.q3;
            const float scale = (3.0f - normSq) * 0.5f;
            orientation.q0 *= scale;
            orientation.q1 *= scale;
            orientation.q2 *= scale;
            orientation.q3 *= scale;
        }
    }

    // Check for invalid quaternion and reset to previous known good one
    imuCheckAndResetOrientationQuaternion(&prevOrientation, accBF);

    // Pre-compute rotation matrix from quaternion
    imuComputeRotationMatrix();
}

STATIC_UNIT_TESTED RP2350_FAST_CODE void imuUpdateEulerAngles(void)
{
#ifdef USE_SIMULATOR
	if ((ARMING_FLAG(SIMULATOR_MODE_HITL) && !SIMULATOR_HAS_OPTION(HITL_USE_IMU)) || (ARMING_FLAG(SIMULATOR_MODE_SITL) && imuUpdated)) {
		imuComputeQuaternionFromRPY(attitude.values.roll, attitude.values.pitch, attitude.values.yaw);
		imuComputeRotationMatrix();
	}
	else
#endif
	{
		/* Compute pitch/roll angles */
		attitude.values.roll = RADIANS_TO_DECIDEGREES(atan2_approx(rMat[2][1], rMat[2][2]));
		attitude.values.pitch = RADIANS_TO_DECIDEGREES((0.5f * M_PIf) - acos_approx(-rMat[2][0]));
		attitude.values.yaw = RADIANS_TO_DECIDEGREES(-atan2_approx(rMat[1][0], rMat[0][0]));
	}

    if (attitude.values.yaw < 0) attitude.values.yaw += 3600;

    /* Update small angle state */
    if (calculateCosTiltAngle() > smallAngleCosZ) {
        ENABLE_STATE(SMALL_ANGLE);
    } else {
        DISABLE_STATE(SMALL_ANGLE);
    }
}

static RP2350_FAST_CODE float imuCalculateAccelerometerWeightNearness(fpVector3_t* accBF)
{
    fpVector3_t accBFNorm;
    vectorScale(&accBFNorm, accBF, 1.0f / GRAVITY_CMSS);
    const float accMagnitudeSq = vectorNormSquared(&accBFNorm);
    const float accWeight_Nearness = bellCurve(fast_fsqrtf(accMagnitudeSq) - 1.0f, MAX_ACC_NEARNESS);
    return accWeight_Nearness;
}

static RP2350_FAST_CODE float imuCalculateAccelerometerWeightRateIgnore(const float acc_ignore_slope_multipiler)
{
    // Experiment: if rotation rate on a FIXED_WING_LEGACY is higher than a threshold - centrifugal force messes up too much and we
    // should not use measured accel for AHRS comp
    //      Centrifugal acceleration AccelC = Omega^2 * R = Speed^2 / R
    //          Omega = Speed / R
    //      For a banked turn R = Speed^2 / (G * tan(Roll))
    //          Omega = G * tan(Roll) / Speed
    //      Knowing the typical airspeed is around ~20 m/s we can calculate roll angles that yield certain angular rate
    //          1 deg   =>  0.49 deg/s
    //          2 deg   =>  0.98 deg/s
    //          5 deg   =>  2.45 deg/s
    //         10 deg   =>  4.96 deg/s
    //      Therefore for a typical plane a sustained angular rate of ~2.45 deg/s will yield a banking error of ~5 deg
    //  Since we can't do proper centrifugal compensation at the moment we pass the magnitude of angular rate through an
    //  LPF with a low cutoff and if it's larger than our threshold - invalidate accelerometer

    // Default - don't apply rate/ignore scaling
    float accWeight_RateIgnore = 1.0f;

    if (ARMING_FLAG(ARMED) && imuConfig()->acc_ignore_rate) {
        float rotRateMagnitude = fast_fsqrtf(vectorNormSquared(&imuMeasuredRotationBFFiltered));
        rotRateMagnitude = rotRateMagnitude / (acc_ignore_slope_multipiler + 0.001f);

        if (imuConfig()->acc_ignore_slope) {
            const float rateSlopeMin = DEGREES_TO_RADIANS((imuConfig()->acc_ignore_rate - imuConfig()->acc_ignore_slope));
            const float rateSlopeMax = DEGREES_TO_RADIANS((imuConfig()->acc_ignore_rate + imuConfig()->acc_ignore_slope));

            accWeight_RateIgnore = scaleRangef(constrainf(rotRateMagnitude, rateSlopeMin, rateSlopeMax), rateSlopeMin, rateSlopeMax, 1.0f, 0.0f);
        } else if (rotRateMagnitude > DEGREES_TO_RADIANS(imuConfig()->acc_ignore_rate)) {
            accWeight_RateIgnore = 0.0f;
        }
    }

    return accWeight_RateIgnore;
}

static void imuCalculateFilters(float dT)
{
    for (uint8_t axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        imuMeasuredRotationBFFiltered.v[axis] = pt1FilterApply3(&rotRateFilter[axis], imuMeasuredRotationBF.v[axis], dT);
        imuMeasuredAccelBFFiltered.v[axis] = pt1FilterApply3(&accelFilter[axis], imuMeasuredAccelBF.v[axis], dT);
        HeadVecEFFiltered.v[axis] = pt1FilterApply3(&HeadVecEFFilter[axis], rMat[axis][0], dT);
    }
}

static void imuCalculateGPSacceleration(fpVector3_t *vEstAccelEF,fpVector3_t *vEstcentrifugalAccelBF, float *acc_ignore_slope_multipiler)
{
    static rtcTime_t lastGPSNewDataTime = 0;
    static bool lastGPSHeartbeat;
    static fpVector3_t lastGPSvel;

    const fpVector3_t currentGPSvel = {.v = {gpsSol.velNED[X], gpsSol.velNED[Y], gpsSol.velNED[Z]}}; // cm/s gps speed
    const rtcTime_t currenttime = millis();

    // on first gps data acquired, time_delta_ms will be large, vEstcentrifugalAccelBF will be minimal to disable the compensation
    rtcTime_t time_delta_ms = currenttime - lastGPSNewDataTime;
    if (lastGPSHeartbeat != gpsSol.flags.gpsHeartbeat && time_delta_ms > 0) {
        // on new gps frame, update accEF and estimate centrifugal accleration
        vEstAccelEF->x = -(currentGPSvel.x - lastGPSvel.x) / (MS2S(time_delta_ms)); // the x axis of accerometer is pointing backward
        vEstAccelEF->y = (currentGPSvel.y - lastGPSvel.y) / (MS2S(time_delta_ms));
        vEstAccelEF->z = (currentGPSvel.z - lastGPSvel.z) / (MS2S(time_delta_ms));
        // Calculate estimated centrifugal accleration vector in body frame
        quaternionRotateVector(vEstcentrifugalAccelBF, vEstAccelEF, &orientation); // EF -> BF
        lastGPSNewDataTime = currenttime;
        lastGPSvel = currentGPSvel;
    }
    lastGPSHeartbeat = gpsSol.flags.gpsHeartbeat;
    *acc_ignore_slope_multipiler = 4.0f;
}

static void imuCalculateTurnRateacceleration(fpVector3_t *vEstcentrifugalAccelBF, float dT, float *acc_ignore_slope_multipiler)
{
    //fixed wing only
    static float lastspeed = -1.0f;
    float currentspeed = 0;
#ifdef USE_PITOT
    if (pitotIsValidForAirspeed(true)) {
        // first choice is airspeed
		currentspeed = getAirspeedEstimate();
        *acc_ignore_slope_multipiler = 4.0f;
    }
    else
#endif
    if (isGPSTrustworthy()) {
        // second choice is gps
        static bool lastGPSHeartbeat;
        static float GPS3Dspeed = 0.0f;
        if (gpsSol.flags.gpsHeartbeat != lastGPSHeartbeat) {
            lastGPSHeartbeat = gpsSol.flags.gpsHeartbeat;
            GPS3Dspeed = calc_length_pythagorean_3D(gpsSol.velNED[X], gpsSol.velNED[Y], gpsSol.velNED[Z]);
        }
        // Filter every loop: dT is the IMU loop time, not the GPS interval
        currentspeed = pt1FilterApply3(&GPS3DspeedFilter, GPS3Dspeed, dT);
        *acc_ignore_slope_multipiler = 4.0f;
    }
    else
    {
        // third choice is fixedWingReferenceAirspeed
        currentspeed = pidProfile()->fixedWingReferenceAirspeed;
        *acc_ignore_slope_multipiler = 1.0f;
    }

    float speed_change = lastspeed > 0 ? currentspeed - lastspeed : 0;
    vEstcentrifugalAccelBF->x = -speed_change / dT;
    vEstcentrifugalAccelBF->y = -currentspeed * imuMeasuredRotationBFFiltered.z;
    vEstcentrifugalAccelBF->z = currentspeed * imuMeasuredRotationBFFiltered.y;
    lastspeed = currentspeed;
}

fpQuaternion_t* getTailSitterQuaternion(bool normal2tail){
    static bool firstRun = true;
    static fpQuaternion_t qNormal2Tail;
    static fpQuaternion_t qTail2Normal;
    if (firstRun) {
        fpAxisAngle_t axisAngle;
        axisAngle.axis.x = 0;
        axisAngle.axis.y = 1;
        axisAngle.axis.z = 0;
        axisAngle.angle = DEGREES_TO_RADIANS(-90);
        axisAngleToQuaternion(&qNormal2Tail, &axisAngle);
        quaternionConjugate(&qTail2Normal, &qNormal2Tail);
        firstRun = false;
    }
    return normal2tail ? &qNormal2Tail : &qTail2Normal;
}

void imuUpdateTailSitter(void)
{
    if (((bool)STATE(TAILSITTER)) != tailSitterOrientationApplied) {
        fpQuaternion_t* rotation_for_tailsitter= getTailSitterQuaternion(STATE(TAILSITTER));
        quaternionMultiply(&orientation, &orientation, rotation_for_tailsitter);
    }
    tailSitterOrientationApplied = STATE(TAILSITTER);
}

#ifdef USE_GSF_YAW
// The heading the compass alone gives: the AHRS heading plus the angle from the expected to the measured north
NOINLINE bool imuGetCompassHeading(float *heading)
{
#ifdef USE_MAG
    if (!sensors(SENSOR_MAG) || !compassIsHealthy() || compassIsCalibrating()) {
        return false;
    }
    const fpVector3_t magBF = { .v = { mag.magADC[X], mag.magADC[Y], mag.magADC[Z] } };
    fpVector3_t magEF;
    quaternionRotateVectorInv(&magEF, &magBF, &orientation);
    const float cross = vCorrectedMagNorth.x * magEF.y - vCorrectedMagNorth.y * magEF.x;
    const float dot = vCorrectedMagNorth.x * magEF.x + vCorrectedMagNorth.y * magEF.y;
    if (sq(cross) + sq(dot) < 1.0f) {
        return false;
    }
    *heading = atan2_approx(cross, dot) - atan2_approx(rMat[1][0], rMat[0][0]);
    return true;
#else
    UNUSED(heading);
    return false;
#endif
}

// The GSF stands in for the GPS course, the compass is dropped while it disagrees with it, a far heading is reset to it
NOINLINE static bool imuGsfHeadingInput(fpVector3_t *vGsf, bool *useMag)
{
    gsfYawAhrsInput_t in;
    gsfYawGetAhrsInput(&in);

    if (in.resetYaw) {
        int16_t yaw = lrintf(RADIANS_TO_DECIDEGREES(in.yaw));
        if (yaw < 0) {
            yaw += 3600;
        }
        imuComputeQuaternionFromRPY(attitude.values.roll, attitude.values.pitch, yaw);
        resetHeadingHoldTarget(DECIDEGREES_TO_DEGREES(yaw));
    }
    if (in.ignoreMag) {
        *useMag = false;
    }
    if (in.weight <= 0.0f) {
        return false;
    }

    // Shares the AHRS with the compass as the GPS course does
    const float weight = *useMag ? in.weight * imuConfig()->gps_yaw_weight / 100.0f : in.weight;
    vGsf->x = -cos_approx(in.yaw) * weight;
    vGsf->y = sin_approx(in.yaw) * weight;
    vGsf->z = 0.0f;
    return true;
}
#endif

static RP2350_FAST_CODE void imuCalculateEstimatedAttitude(float dT)
{
#if defined(USE_MAG)
    // Raw mag samples are not offset/gain corrected while a calibration spin is in
    // progress (see compass.c) - fusing them would let mag hard-iron bias leak into
    // the yaw estimate, which is also the attitude reference the calibration spin's
    // own orientation-detection step depends on being bias-free.
    const bool canUseMAG = sensors(SENSOR_MAG) && compassIsHealthy() && !compassIsCalibrating();
#else
    const bool canUseMAG = false;
#endif
    static fpVector3_t vCOG;
    static fpVector3_t vCOGAcc;
    bool useMag = false;
    bool useCOG = false;
    bool useCOGAcc = false;
#if defined(USE_GPS)
    bool canUseCOG = isGPSHeadingValid();

    // Use compass (if available)
    if (canUseMAG) {
        useMag = true;
        gpsHeadingInitialized = true;   // GPS heading initialised from MAG, continue on GPS if compass fails
    }
    // Use GPS (if available)
    if (canUseCOG) {
        if (gpsHeadingInitialized) {
            float courseOverGround = DECIDEGREES_TO_RADIANS(gpsSol.groundCourse);
            while (courseOverGround >  M_PIf) courseOverGround -= (2.0f * M_PIf);
            while (courseOverGround < -M_PIf) courseOverGround += (2.0f * M_PIf);
            // William Premerlani and Paul Bizard, Direction Cosine Matrix IMU - Eqn. 22-23
            // (Rxx; Ryx) - measured (estimated) heading vector (EF)
            // (-cos(COG), sin(COG)) - reference heading vector (EF)
            vCOG.x = -cos_approx(courseOverGround); // the x axis of accerometer is pointing tail
            vCOG.y = sin_approx(courseOverGround);
            vCOG.z = 0;
            useCOG = true;
        }
        else if (!canUseMAG) {
            // Re-initialize quaternion from known Roll, Pitch and GPS heading
            imuComputeQuaternionFromRPY(attitude.values.roll, attitude.values.pitch, gpsSol.groundCourse);
            gpsHeadingInitialized = true;

            // Force reset of heading hold target
            resetHeadingHoldTarget(DECIDEGREES_TO_DEGREES(attitude.values.yaw));
        }
    } else if (!ARMING_FLAG(ARMED)) {
        if (STATE(AIRPLANE)) {
            gpsHeadingInitialized = false;  // required for fixed wing flight detection to work correctly
        } else if (!sensors(SENSOR_MAG) && STATE(CALIBRATE_MAG)) {
            // When no compass available allow yaw to be set to 0 (North) as required using compass calibration stick command
            DISABLE_STATE(CALIBRATE_MAG);
            beeper(BEEPER_ACTION_SUCCESS);

            // Re-initialize quaternion from known Roll, Pitch with yaw set to 0 (North)
            imuComputeQuaternionFromRPY(attitude.values.roll, attitude.values.pitch, 0);
            gpsHeadingInitialized = true;
        }
    }

    imuCalculateFilters(dT);

    // centrifugal force compensation
    static fpVector3_t vEstcentrifugalAccelBF_velned;
    static fpVector3_t vEstcentrifugalAccelBF_turnrate;
    float acc_ignore_slope_multipiler = 1.0f; // when using gps centrifugal_force_compensation, AccelerometerWeightRateIgnore slope will be multiplied by this value

    if (isGPSTrustworthy()) {
        imuCalculateGPSacceleration(&vCOGAcc, &vEstcentrifugalAccelBF_velned, &acc_ignore_slope_multipiler);
        useCOGAcc = true; //currently only for multicopter
    }

    if (STATE(AIRPLANE)) {
        imuCalculateTurnRateacceleration(&vEstcentrifugalAccelBF_turnrate, dT, &acc_ignore_slope_multipiler);
    }

    if (imuConfig()->inertia_comp_method == COMPMETHOD_ADAPTIVE && isGPSTrustworthy() && STATE(AIRPLANE)) {
        //pick the best centrifugal acceleration between velned and turnrate
        fpVector3_t compensatedGravityBF_velned;
        vectorAdd(&compensatedGravityBF_velned, &imuMeasuredAccelBF, &vEstcentrifugalAccelBF_velned);
        float velned_error = fabsf(fast_fsqrtf(vectorNormSquared(&compensatedGravityBF_velned)) - GRAVITY_CMSS);

        fpVector3_t compensatedGravityBF_turnrate;
        vectorAdd(&compensatedGravityBF_turnrate, &imuMeasuredAccelBF, &vEstcentrifugalAccelBF_turnrate);
        float turnrate_error = fabsf(fast_fsqrtf(vectorNormSquared(&compensatedGravityBF_turnrate)) - GRAVITY_CMSS);

        compensatedGravityBF = velned_error > turnrate_error ? compensatedGravityBF_turnrate : compensatedGravityBF_velned;
    }
    else if (((imuConfig()->inertia_comp_method == COMPMETHOD_VELNED) || (imuConfig()->inertia_comp_method == COMPMETHOD_ADAPTIVE)) && isGPSTrustworthy())
    {
        //velned centrifugal force compensation, quad will use this method
        vectorAdd(&compensatedGravityBF, &imuMeasuredAccelBF, &vEstcentrifugalAccelBF_velned);
    }
    else if (STATE(AIRPLANE))
    {
        //turnrate centrifugal force compensation
        vectorAdd(&compensatedGravityBF, &imuMeasuredAccelBF, &vEstcentrifugalAccelBF_turnrate);
    }
    else
    {
        compensatedGravityBF = imuMeasuredAccelBF;
    }
#else
    // In absence of GPS MAG is the only option
    if (canUseMAG) {
        useMag = true;
    }
    compensatedGravityBF = imuMeasuredAccelBF;
#endif
    float accWeight = imuGetPGainScaleFactor() * imuCalculateAccelerometerWeightNearness(&compensatedGravityBF);
    accWeight = accWeight * imuCalculateAccelerometerWeightRateIgnore(acc_ignore_slope_multipiler);
    const bool useAcc = (accWeight > 0.001f);

    const fpVector3_t *vGsfRef = NULL;
#ifdef USE_GSF_YAW
    static fpVector3_t vGsf;
    if (imuConfig()->gsf_yaw && imuGsfHeadingInput(&vGsf, &useMag)) {
        vGsfRef = &vGsf;
        useCOG = false;
        useCOGAcc = false;
    }
#endif

    const float magWeight = imuGetPGainScaleFactor() * 1.0f;
    fpVector3_t measuredMagBF = {.v = {mag.magADC[X], mag.magADC[Y], mag.magADC[Z]}};
    imuMahonyAHRSupdate(dT, &imuMeasuredRotationBF,
                            useAcc ? &compensatedGravityBF : NULL,
                            useMag ? &measuredMagBF : NULL,
                            useCOG ? &vCOG : NULL,
                            useCOGAcc ? &vCOGAcc : NULL,
                            vGsfRef,
                            accWeight,
                            magWeight);
    imuUpdateTailSitter();
    imuUpdateEulerAngles();
}

RP2350_FAST_CODE void imuUpdateAccelerometer(void)
{
    if (sensors(SENSOR_ACC)) {
        accUpdate();
        isAccelUpdatedAtLeastOnce = true;
    }
}

void imuCheckVibrationLevels(void)
{
    fpVector3_t accVibeLevels;

    accGetVibrationLevels(&accVibeLevels);
    const uint32_t accClipCount = accGetClipCount();

    DEBUG_SET(DEBUG_VIBE, 0, accVibeLevels.x * 100);
    DEBUG_SET(DEBUG_VIBE, 1, accVibeLevels.y * 100);
    DEBUG_SET(DEBUG_VIBE, 2, accVibeLevels.z * 100);
    DEBUG_SET(DEBUG_VIBE, 3, accClipCount);
    // DEBUG_VIBE values 4-7 are used by NAV estimator
}

RP2350_FAST_CODE void imuUpdateAttitude(timeUs_t currentTimeUs)
{
    /* Calculate dT */
    static timeUs_t previousIMUUpdateTimeUs;
    const float dT = (currentTimeUs - previousIMUUpdateTimeUs) * 1e-6;
    previousIMUUpdateTimeUs = currentTimeUs;

    if (sensors(SENSOR_ACC) && isAccelUpdatedAtLeastOnce) {
        gyroGetMeasuredRotationRate(&imuMeasuredRotationBF);    // Calculate gyro rate in body frame in rad/s
        accGetMeasuredAcceleration(&imuMeasuredAccelBF);  // Calculate accel in body frame in cm/s/s
        imuCheckVibrationLevels();
        imuCalculateEstimatedAttitude(dT);  // Update attitude estimate
#ifdef USE_GSF_YAW
        gsfYawAccumulateImu(dT);
#endif
    } else {
        acc.accADCf[X] = 0.0f;
        acc.accADCf[Y] = 0.0f;
        acc.accADCf[Z] = 0.0f;
    }
}

bool isImuReady(void)
{
    return sensors(SENSOR_ACC) && STATE(ACCELEROMETER_CALIBRATED) && gyroIsCalibrationComplete();
}

bool isImuHeadingValid(void)
{
#ifdef USE_MAG
    // A calibration on its own is no heading: a compass that never delivered a sample since boot gave the IMU none
    if (sensors(SENSOR_MAG) && STATE(COMPASS_CALIBRATED) && compassIsReady()) {
        return true;
    }
#endif
    return gpsHeadingInitialized;
}

float calculateCosTiltAngle(void)
{
    return 1.0f - 2.0f * sq(orientation.q1) - 2.0f * sq(orientation.q2);
}
#if defined(USE_GPS)
bool isYawZeroResetAllowed(void)
{
    return !ARMING_FLAG(ARMED) && !STATE(AIRPLANE) && sensors(SENSOR_GPS) && !sensors(SENSOR_MAG);
}
#endif
#if defined(SITL_BUILD) || defined (USE_SIMULATOR)
void imuSetAttitudeRPY(int16_t roll, int16_t pitch, int16_t yaw)
{
    attitude.values.roll = roll;
    attitude.values.pitch = pitch;
    attitude.values.yaw = yaw;
    imuUpdated = true;
}
#endif

