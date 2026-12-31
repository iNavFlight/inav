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
#include "build/debug.h"

#include "common/axis.h"
#include "common/ellipsoid_fit.h"
#include "common/maths.h"
#include "common/utils.h"

#include "config/parameter_group.h"
#include "config/parameter_group_ids.h"

#include "drivers/compass/compass.h"
#include "drivers/compass/compass_ak8963.h"
#include "drivers/compass/compass_ak8975.h"
#include "drivers/compass/compass_fake.h"
#include "drivers/compass/compass_hmc5883l.h"
#include "drivers/compass/compass_mag3110.h"
#include "drivers/compass/compass_ist8310.h"
#include "drivers/compass/compass_ist8308.h"
#include "drivers/compass/compass_qmc5883l.h"
#include "drivers/compass/compass_qmc5883p.h"
#include "drivers/compass/compass_mpu9250.h"
#include "drivers/compass/compass_lis2mdl.h"
#include "drivers/compass/compass_lis3mdl.h"
#include "drivers/compass/compass_rm3100.h"
#include "drivers/compass/compass_vcm5883.h"
#include "drivers/compass/compass_mlx90393.h"
#include "drivers/compass/compass_msp.h"
#include "drivers/io.h"
#include "drivers/light_led.h"
#include "drivers/time.h"

#include "fc/config.h"
#include "fc/fc_core.h"
#include "fc/runtime_config.h"
#include "fc/settings.h"

#include "io/gps.h"
#include "io/beeper.h"

#include "flight/imu.h"

#include "navigation/navigation.h"

#include "sensors/boardalignment.h"
#include "sensors/compass.h"
#include "sensors/compass_calibration.h"
#include "sensors/compass_learn.h"
#include "sensors/compass_orientation.h"
#include "sensors/gyro.h"
#include "sensors/sensors.h"

mag_t mag;                   // mag access functions

#ifdef USE_MAG

PG_REGISTER_WITH_RESET_TEMPLATE(compassConfig_t, compassConfig, PG_COMPASS_CONFIG, 7);

PG_RESET_TEMPLATE(compassConfig_t, compassConfig,
    .mag_align = SETTING_ALIGN_MAG_DEFAULT,
    .mag_hardware = SETTING_MAG_HARDWARE_DEFAULT,
    .mag_declination = SETTING_MAG_DECLINATION_DEFAULT,
#ifdef USE_DUAL_MAG
    .mag_to_use = SETTING_MAG_TO_USE_DEFAULT,
#endif
    .magCalibrationTimeLimit = SETTING_MAG_CALIBRATION_TIME_DEFAULT,
    .rollDeciDegrees = SETTING_ALIGN_MAG_ROLL_DEFAULT,
    .pitchDeciDegrees = SETTING_ALIGN_MAG_PITCH_DEFAULT,
    .yawDeciDegrees = SETTING_ALIGN_MAG_YAW_DEFAULT,
    .magGain = {SETTING_MAGGAIN_X_DEFAULT, SETTING_MAGGAIN_Y_DEFAULT, SETTING_MAGGAIN_Z_DEFAULT},
#ifdef USE_MAG_LEARN
    .magLearn = SETTING_MAG_LEARN_DEFAULT,
#endif
#ifdef USE_MAG_GUIDED_CAL
    .magGainCross = {SETTING_MAGGAIN_XY_DEFAULT, SETTING_MAGGAIN_XZ_DEFAULT, SETTING_MAGGAIN_YZ_DEFAULT},
    .magCalibrationSides = SETTING_MAG_CALIBRATION_SIDES_DEFAULT,
#endif
);

static bool magUpdatedAtLeastOnce = false;
static timeUs_t calStartedAt = 0;

// Fewer samples than this: the aircraft barely moved and the fit is degenerate or close to it
#define MAG_CALIBRATION_MIN_SAMPLES 6

bool compassDetect(magDev_t *dev, magSensor_e magHardwareToUse)
{
    magSensor_e magHardware = MAG_NONE;
    requestedSensors[SENSOR_INDEX_MAG] = magHardwareToUse;

    dev->magAlign.useExternal = false;
    dev->magAlign.onBoard = ALIGN_DEFAULT;

    switch (magHardwareToUse) {
    case MAG_AUTODETECT:
        FALLTHROUGH;

    case MAG_QMC5883:
#ifdef USE_MAG_QMC5883
        if (qmc5883Detect(dev)) {
            magHardware = MAG_QMC5883;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_QMC5883P:
#ifdef USE_MAG_QMC5883P
        if (qmc5883pDetect(dev)) {
            magHardware = MAG_QMC5883P;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_HMC5883:
#ifdef USE_MAG_HMC5883
        if (hmc5883lDetect(dev)) {
            magHardware = MAG_HMC5883;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_AK8975:
#ifdef USE_MAG_AK8975
        if (ak8975Detect(dev)) {
            magHardware = MAG_AK8975;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_AK8963:
#ifdef USE_MAG_AK8963
        if (ak8963Detect(dev)) {
            magHardware = MAG_AK8963;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_MAG3110:
#ifdef USE_MAG_MAG3110
        if (mag3110detect(dev)) {
            magHardware = MAG_MAG3110;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_IST8310:
#ifdef USE_MAG_IST8310
        if (ist8310Detect(dev)) {
            magHardware = MAG_IST8310;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_IST8308:
#ifdef USE_MAG_IST8308
        if (ist8308Detect(dev)) {
            magHardware = MAG_IST8308;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_MPU9250:
#ifdef USE_MAG_MPU9250
        if (mpu9250CompassDetect(dev)) {
            magHardware = MAG_MPU9250;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_LIS2MDL:
#ifdef USE_MAG_LIS2MDL
        if (lis2mdlDetect(dev)) {
            magHardware = MAG_LIS2MDL;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_LIS3MDL:
#ifdef USE_MAG_LIS3MDL
        if (lis3mdlDetect(dev)) {
            magHardware = MAG_LIS3MDL;
            break;
        }
#endif

        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_MSP:
#ifdef USE_MAG_MSP
        // Skip autodetection for MSP mag
        if (magHardwareToUse != MAG_AUTODETECT && mspMagDetect(dev)) {
            magHardware = MAG_MSP;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_RM3100:
#ifdef USE_MAG_RM3100
        if (rm3100MagDetect(dev)) {
            magHardware = MAG_RM3100;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_VCM5883:
#ifdef USE_MAG_VCM5883
        if (vcm5883Detect(dev)) {
            magHardware = MAG_VCM5883;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_MLX90393:
#ifdef USE_MAG_MLX90393
        if (mlx90393Detect(dev)) {
            magHardware = MAG_MLX90393;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_FAKE:
#ifdef USE_FAKE_MAG
        if (fakeMagDetect(dev)) {
            magHardware = MAG_FAKE;
            break;
        }
#endif
        /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
        if (magHardwareToUse != MAG_AUTODETECT) {
            break;
        }
        FALLTHROUGH;

    case MAG_NONE:
        magHardware = MAG_NONE;
        break;
    }

    if (magHardware == MAG_NONE) {
        sensorsClear(SENSOR_MAG);
        return false;
    }

    detectedSensors[SENSOR_INDEX_MAG] = magHardware;
    sensorsSet(SENSOR_MAG);
    return true;
}

// Rebuilds mag.dev.magAlign (useExternal / externalRotation / onBoard) from the
// current compassConfig(). Called at init, and again whenever alignment settings
// change at runtime (e.g. auto-detected orientation) so the cached rotation takes
// effect immediately instead of only after the next reboot.
static void compassRefreshAlignment(void)
{
    if (compassConfig()->rollDeciDegrees != 0 ||
        compassConfig()->pitchDeciDegrees != 0 ||
        compassConfig()->yawDeciDegrees != 0) {

        // Externally aligned compass
        mag.dev.magAlign.useExternal = true;

        fp_angles_t compassAngles = {
             .angles.roll = DECIDEGREES_TO_RADIANS(compassConfig()->rollDeciDegrees),
             .angles.pitch = DECIDEGREES_TO_RADIANS(compassConfig()->pitchDeciDegrees),
             .angles.yaw = DECIDEGREES_TO_RADIANS(compassConfig()->yawDeciDegrees),
        };
        rotationMatrixFromAngles(&mag.dev.magAlign.externalRotation, &compassAngles);
    } else {
        mag.dev.magAlign.useExternal = false;
        if (compassConfig()->mag_align != ALIGN_DEFAULT) {
            mag.dev.magAlign.onBoard = compassConfig()->mag_align;
        } else {
            mag.dev.magAlign.onBoard = CW270_DEG_FLIP;  // The most popular default is 270FLIP for external mags
        }
    }
}

bool compassInit(void)
{
#ifdef USE_DUAL_MAG
    mag.dev.magSensorToUse = compassConfig()->mag_to_use;
#else
    mag.dev.magSensorToUse = 0;
#endif

    if (!compassDetect(&mag.dev, compassConfig()->mag_hardware)) {
        return false;
    }
    // initialize and calibration. turn on led during mag calibration (calibration routine blinks it)
    LED1_ON;
    const bool ret = mag.dev.init(&mag.dev);
    LED1_OFF;

    if (!ret) {
        sensorsClear(SENSOR_MAG);
    }

    compassRefreshAlignment();

    return ret;
}

bool compassIsHealthy(void)
{
    return (mag.magADC[X] != 0) || (mag.magADC[Y] != 0) || (mag.magADC[Z] != 0);
}

bool compassIsReady(void)
{
#ifdef USE_SIMULATOR
    // The simulator writes magADC, and on a board without a compass compassUpdate() never runs
    if (ARMING_FLAG(SIMULATOR_MODE_HITL)) {
        return true;
    }
#endif
    return magUpdatedAtLeastOnce;
}

bool compassIsCalibrationComplete(void)
{
    // The guided calibration keeps the previous one in use until it succeeds: arming waits for it too
    return STATE(COMPASS_CALIBRATED) && !compassIsCalibrating();
}

bool compassIsCalibrating(void)
{
#ifdef USE_MAG_GUIDED_CAL
    if (magCalibrationIsActive()) {
        return true;
    }
#endif
    return calStartedAt != 0;
}

static void compassPushOrientationSample(void)
{
    const int16_t rawMagSample[3] = {
        (int16_t)mag.magADC[X], (int16_t)mag.magADC[Y], (int16_t)mag.magADC[Z]
    };
    compassOrientationBufferPush(rawMagSample, &orientation);
}

static void compassApplyDetectedOrientation(int16_t rollDD, int16_t pitchDD, int16_t yawDD)
{
    // rollDeciDegrees/pitchDeciDegrees/yawDeciDegrees == 0,0,0 means
    // "unconfigured, fall back to mag_align" (see align_mag_roll in
    // settings.yaml) - a detected identity rotation would be silently
    // discarded if written there. mag_align's ALIGN_DEFAULT(0) vs
    // CW0_DEG(1) encoding can represent "explicitly no rotation"
    // unambiguously, so route that one case through it instead.
    if (rollDD == 0 && pitchDD == 0 && yawDD == 0) {
        compassConfigMutable()->mag_align = CW0_DEG;
    } else {
        compassConfigMutable()->rollDeciDegrees = rollDD;
        compassConfigMutable()->pitchDeciDegrees = pitchDD;
        compassConfigMutable()->yawDeciDegrees = yawDD;
    }
    compassRefreshAlignment();
}

static void compassDetectOrientation(const float zero[XYZ_AXIS_COUNT])
{
    int16_t detectedRollDD, detectedPitchDD, detectedYawDD;
    float confidence = 0.0f;
    if (compassOrientationDetect(zero, compassConfig()->magGain, COMPASS_ORIENTATION_CONFIDENCE_MIN,
                                  &detectedRollDD, &detectedPitchDD, &detectedYawDD, &confidence)) {
        compassApplyDetectedOrientation(detectedRollDD, detectedPitchDD, detectedYawDD);
    }
    DEBUG_SET(DEBUG_MAG_CALIB, 0, lrintf(confidence * 100.0f));
}

#ifdef USE_MAG_LEARN
// The gain matrix G as xx, yy, zz, xy, xz, yz: maggain on the diagonal, maggain_xy/xz/yz off it (0 without them)
static void compassGainMatrix(int16_t g[6])
{
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        g[axis] = compassConfig()->magGain[axis];
#ifdef USE_MAG_GUIDED_CAL
        g[3 + axis] = compassConfig()->magGainCross[axis];
#else
        g[3 + axis] = 0;
#endif
    }
}
#endif

#ifdef USE_MAG_GUIDED_CAL
// calibrated = 1024 * inverse(G) * (raw - magzero), G the gain matrix: maggain on the diagonal, maggain_xy/xz/yz off it
static void compassApplyCalibration(void)
{
    const int16_t *gain = compassConfig()->magGain;
    const int16_t *cross = compassConfig()->magGainCross;
    const float g[6] = { gain[X], gain[Y], gain[Z], cross[0], cross[1], cross[2] };
    float scale[6];     // 1024 * inverse(G): xx, yy, zz, xy, xz, yz

    // Without cross terms the arithmetic stays the one of the 30 s calibration
    if ((cross[0] == 0 && cross[1] == 0 && cross[2] == 0) || symmetric3x3Inverse(g, 1024.0f, scale) == 0.0f) {
        for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
            mag.magADC[axis] = (mag.magADC[axis] - compassConfig()->magZero.raw[axis]) * 1024 / gain[axis];
        }
        return;
    }

    float d[XYZ_AXIS_COUNT];
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        d[axis] = mag.magADC[axis] - compassConfig()->magZero.raw[axis];
    }
    mag.magADC[X] = scale[0] * d[X] + scale[3] * d[Y] + scale[4] * d[Z];
    mag.magADC[Y] = scale[3] * d[X] + scale[1] * d[Y] + scale[5] * d[Z];
    mag.magADC[Z] = scale[4] * d[X] + scale[5] * d[Y] + scale[2] * d[Z];
}
#endif

#ifdef USE_MAG_LEARN
static void compassLearnEvaluate(void)
{
    int16_t gain[6];
    compassGainMatrix(gain);
    magLearnEvaluate(compassConfig()->magZero.raw, gain);
}

static void compassLearnUpdate(timeUs_t currentTimeUs)
{
    static bool learnArmed;
    static bool learnPending;
    static timeUs_t lastFitAt;

    // A calibration, or mag_learn turned off, while armed spoils what the flight collected up to then
    const bool canLearn = compassConfig()->magLearn && !compassIsCalibrating() && STATE(COMPASS_CALIBRATED);

    if (ARMING_FLAG(ARMED)) {
        if (!learnArmed || !canLearn) {
            magLearnReset();
            learnArmed = true;
            learnPending = false;
            lastFitAt = currentTimeUs;
        }
        if (!canLearn) {
            return;
        }
        if (isProbablyStillFlying() && !STATE(LANDING_DETECTED)) {
            magLearnStatus.flags = (magLearnStatus.flags & ~MAG_LEARN_PAUSED) | MAG_LEARN_COLLECTING;
            magLearnAddSample(mag.magADC, mag.dev.magADCRaw);
        } else {
            magLearnStatus.flags = (magLearnStatus.flags & ~MAG_LEARN_COLLECTING) | MAG_LEARN_PAUSED;
        }
        // Refit about once a second so the blackbox shows the estimate and the checks evolving
        if (cmpTimeUs(currentTimeUs, lastFitAt) >= 1000000) {
            lastFitAt = currentTimeUs;
            compassLearnEvaluate();
        }
    } else if (learnArmed) {
        learnArmed = false;
        learnPending = canLearn;
        magLearnStatus.flags &= ~(MAG_LEARN_COLLECTING | MAG_LEARN_PAUSED);
    } else if (learnPending) {
        // No heading step or flash write while an emergency rearm may follow, nor while the aircraft is carried away
        const timeUs_t sinceDisarm = currentTimeUs - getLastDisarmTimeUs();
        if (canLearn && (sinceDisarm < MS2US(EMERGENCY_INFLIGHT_REARM_TIME_WINDOW_MS) ||
                         (isProbablyStillFlying() && sinceDisarm < MS2US(MAG_LEARN_SAVE_TIMEOUT_MS)))) {
            return;
        }
        learnPending = false;
        if (!canLearn) {
            magLearnStatus.flags &= ~MAG_LEARN_SAVE_DUE;
            return;
        }
        if (isProbablyStillFlying()) {
            magLearnStatus.flags = (magLearnStatus.flags & ~MAG_LEARN_SAVE_DUE) | MAG_LEARN_DISARMED_FLYING;
            return;
        }
        compassLearnEvaluate();
        if (magLearnStatus.flags & MAG_LEARN_SAVE_DUE) {
            for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
                compassConfigMutable()->magZero.raw[axis] = constrain(compassConfig()->magZero.raw[axis] + magLearnStatus.delta[axis], INT16_MIN, INT16_MAX);
            }
            magLearnStatus.flags |= MAG_LEARN_SAVED;
            saveConfigAndNotify();
        }
    }
}
#endif

// Delay before looking at a non-blocking bus transfer again
#define COMPASS_READ_RETRY_US   1000

/*
 * Reads the magnetometer and processes the sample. Returns the delay until the next call: the regular period once
 * a sample was handled, a short retry while a non-blocking read is in progress.
 */
uint32_t compassUpdate(timeUs_t currentTimeUs)
{
#ifdef USE_SIMULATOR
    if (ARMING_FLAG(SIMULATOR_MODE_HITL)) {
        magUpdatedAtLeastOnce = true;
        return COMPASS_UPDATE_PERIOD_US;
    }
#endif
#ifndef USE_MAG_GUIDED_CAL
    static sensorCalibrationState_t calState;
    static int16_t magPrev[XYZ_AXIS_COUNT];
    static int magAxisDeviation[XYZ_AXIS_COUNT];
#endif
    static bool autoDetectOrientationThisSpin;

#if defined(SITL_BUILD)
    ENABLE_STATE(COMPASS_CALIBRATED);
#else
    // Check magZero; a calibration in progress counts as none, so arming and the heading don't trust it
    if (calStartedAt != 0 || (
        compassConfig()->magZero.raw[X] == 0 && compassConfig()->magZero.raw[Y] == 0 && compassConfig()->magZero.raw[Z] == 0 &&
        compassConfig()->magGain[X] == 1024 && compassConfig()->magGain[Y] == 1024 && compassConfig()->magGain[Z] == 1024
#ifdef USE_MAG_GUIDED_CAL
        && compassConfig()->magGainCross[0] == 0 && compassConfig()->magGainCross[1] == 0 && compassConfig()->magGainCross[2] == 0
#endif
    )) {
        DISABLE_STATE(COMPASS_CALIBRATED);
    }
    else {
        ENABLE_STATE(COMPASS_CALIBRATED);
    }
#endif

#ifdef USE_MAG_GUIDED_CAL
    // Before the read, so a compass that stops answering neither keeps a run going nor lets one survive an arming:
    // a logic condition can ask in flight, and an emergency rearm skips the arming block
    if (ARMING_FLAG(ARMED)) {
        DISABLE_STATE(CALIBRATE_MAG);
        magCalibrationCancel();
    }
    magCalibrationCheckTimeout(currentTimeUs);
#endif

    // Non-blocking drivers deliver a sample over one or more bus transfers spread across calls
    static bool transferPending = false;        // a transfer started by readStart() is on the bus
    static bool lastTransferStarted = false;    // the transfer in flight is the last one of the sample

    if (mag.dev.readStart) {
        bool busError = false;

        if (transferPending && mag.dev.busDev && busIsBusy(mag.dev.busDev, &busError) && !busError) {
            return COMPASS_READ_RETRY_US;       // still on the bus
        }

        if (busError) {
            transferPending = false;
            lastTransferStarted = false;
            mag.magADC[X] = 0;
            mag.magADC[Y] = 0;
            mag.magADC[Z] = 0;
            return COMPASS_UPDATE_PERIOD_US;
        }

        if (!lastTransferStarted) {
            const busReadStepResult_e result = mag.dev.readStart(&mag.dev, !transferPending);
            if (result != BUS_READ_STEP_BUSY) {
                transferPending = true;
                lastTransferStarted = (result == BUS_READ_STEP_LAST);
            }
            return COMPASS_READ_RETRY_US;       // wait for the transfer, or for the bus to free up
        }

        // The last transfer of the sample is complete, read() only parses it
        transferPending = false;
        lastTransferStarted = false;
    }

    if (!mag.dev.read(&mag.dev)) {
        mag.magADC[X] = 0;
        mag.magADC[Y] = 0;
        mag.magADC[Z] = 0;
        return COMPASS_UPDATE_PERIOD_US;
    }

    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        mag.magADC[axis] = mag.dev.magADCRaw[axis];  // int32_t copy to work with
        DEBUG_SET(DEBUG_MAG, axis, mag.dev.magADCRaw[axis]);
    }

#ifdef USE_MAG_GUIDED_CAL
    // Ignored while collecting (a logic condition held true asks on every pass), and without an accelerometer for the sides
    if (STATE(CALIBRATE_MAG)) {
        DISABLE_STATE(CALIBRATE_MAG);
        if (!magCalibrationIsActive() && sensors(SENSOR_ACC)) {
            autoDetectOrientationThisSpin = !STATE(COMPASS_CALIBRATED) && !STATE(ACCELEROMETER_CALIBRATED);
            if (autoDetectOrientationThisSpin) {
                compassOrientationBufferReset();
            }
            magCalibrationStart(compassConfig()->magCalibrationSides);
        }
    }

    const magCalUpdate_e calUpdate = magCalibrationUpdate(currentTimeUs, mag.dev.magADCRaw);
    if (autoDetectOrientationThisSpin && calUpdate != MAG_CAL_UPDATE_NONE) {
        compassPushOrientationSample();
        if (calUpdate == MAG_CAL_UPDATE_SAVED) {
            const float zero[XYZ_AXIS_COUNT] = {
                compassConfig()->magZero.raw[X], compassConfig()->magZero.raw[Y], compassConfig()->magZero.raw[Z]
            };
            compassDetectOrientation(zero);
        }
    }

    compassApplyCalibration();
#else
    if (STATE(CALIBRATE_MAG)) {
        calStartedAt = currentTimeUs;

        // The stored calibration stays until a valid result replaces it
        for (int axis = 0; axis < 3; axis++) {
            magPrev[axis] = 0;
            magAxisDeviation[axis] = 0;  // Gain is based on the biggest absolute deviation from the mag zero point. Gain computation starts at 0
        }

        beeper(BEEPER_ACTION_SUCCESS);

        sensorCalibrationResetState(&calState);
        DISABLE_STATE(CALIBRATE_MAG);

        autoDetectOrientationThisSpin = !STATE(COMPASS_CALIBRATED) && !STATE(ACCELEROMETER_CALIBRATED);
        if (autoDetectOrientationThisSpin) {
            compassOrientationBufferReset();
        }
    }

    if (calStartedAt != 0) {
        if ((currentTimeUs - calStartedAt) < (compassConfig()->magCalibrationTimeLimit * 1000000)) {
            LED0_TOGGLE;

            float diffMag = 0;
            float avgMag = 0;

            for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
                diffMag += (mag.magADC[axis] - magPrev[axis]) * (mag.magADC[axis] - magPrev[axis]);
                avgMag += (mag.magADC[axis] + magPrev[axis]) * (mag.magADC[axis] + magPrev[axis]) / 4.0f;

                // Find the biggest sample deviation together with sample' sign
                if (ABS(mag.magADC[axis]) > ABS(magAxisDeviation[axis])) {
                    magAxisDeviation[axis] = mag.magADC[axis];
                }

            }

            // sqrtf(diffMag / avgMag) is a rough approximation of tangent of angle between magADC and magPrev. tan(8 deg) = 0.14
            if ((avgMag > 0.01f) && ((diffMag / avgMag) > (0.14f * 0.14f))) {
                sensorCalibrationPushSampleForOffsetCalculation(&calState, mag.magADC);

                if (autoDetectOrientationThisSpin) {
                    compassPushOrientationSample();
                }

                for (int axis = 0; axis < 3; axis++) {
                    magPrev[axis] = mag.magADC[axis];
                }
            }
        } else {
            float magZerof[3];
            int16_t zero[XYZ_AXIS_COUNT];
            int16_t gain[XYZ_AXIS_COUNT];
            // Read before the solve, which overwrites the sums
            bool calibrationValid = calState.XtX[3][3] >= MAG_CALIBRATION_MIN_SAMPLES;
            sensorCalibrationSolveForOffset(&calState, magZerof);
            calStartedAt = 0;

            /*
             * Scale calibration
             * We use max absolute value of each axis as scale calibration with constant 1024 as base
             * It is dirty, but worth checking if this will solve the problem of changing mag vector when UAV is tilted
             */
            for (int axis = 0; calibrationValid && axis < XYZ_AXIS_COUNT; axis++) {
                // A degenerate fit gives NaN or offsets past int16 (both fail here), and a gain past int16 wraps negative
                calibrationValid = fabsf(magZerof[axis]) < INT16_MAX;
                if (calibrationValid) {
                    zero[axis] = lrintf(magZerof[axis]);
                    const int axisGain = ABS(magAxisDeviation[axis] - zero[axis]);
                    calibrationValid = axisGain > 0 && axisGain <= INT16_MAX;
                    gain[axis] = axisGain;
                }
            }

            if (!calibrationValid) {
                beeper(BEEPER_ACTION_FAIL);
            } else {
                for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
                    compassConfigMutable()->magZero.raw[axis] = zero[axis];
                    compassConfigMutable()->magGain[axis] = gain[axis];
                }

                if (autoDetectOrientationThisSpin) {
                    // magZerof (float, pre-rounding) rather than the already-rounded
                    // compassConfig()->magZero.raw is deliberate - the more precise
                    // value is available here, use it.
                    compassDetectOrientation(magZerof);
                }

                saveConfigAndNotify();
            }
        }
    }
    else {
        for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
            mag.magADC[axis] = (mag.magADC[axis] - compassConfig()->magZero.raw[axis]) * 1024 / compassConfig()->magGain[axis];
        }
    }

#endif

    // Snapshot before any alignment rotation is applied below, so the Configurator can
    // read a value unaffected by the current align_mag/align_board settings (needed by the
    // alignment wizard, which is trying to determine those settings in the first place).
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        mag.magADCUnaligned[axis] = mag.magADC[axis];
    }

    if (mag.dev.magAlign.useExternal) {
        const fpVector3_t v = {
            .x = mag.magADC[X],
            .y = mag.magADC[Y],
            .z = mag.magADC[Z],
         };

        fpVector3_t rotated;

        rotationMatrixRotateVector(&rotated, &v, &mag.dev.magAlign.externalRotation);
        applyTailSitterAlignment(&rotated);
         mag.magADC[X] = rotated.x;
         mag.magADC[Y] = rotated.y;
         mag.magADC[Z] = rotated.z;

    } else {
        // On-board compass
        applySensorAlignment(mag.magADC, mag.magADC, mag.dev.magAlign.onBoard);
        applyBoardAlignment(mag.magADC);
    }

#ifdef USE_MAG_LEARN
    compassLearnUpdate(currentTimeUs);
#endif

    magUpdatedAtLeastOnce = true;

    return COMPASS_UPDATE_PERIOD_US;
}

#endif
