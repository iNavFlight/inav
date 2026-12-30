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

#include <platform.h>

#include "build/build_config.h"
#include "build/debug.h"

#include "common/axis.h"
#include "common/filter.h"
#include "common/maths.h"
#include "common/utils.h"
#include "common/fp_pid.h"

#include "config/parameter_group.h"
#include "config/parameter_group_ids.h"

#include "fc/config.h"
#include "fc/control_profile.h"
#include "fc/rc_controls.h"
#include "fc/rc_modes.h"
#include "fc/runtime_config.h"
#include "fc/settings.h"

#include "flight/pid.h"
#include "flight/imu.h"
#include "flight/mixer.h"
#include "flight/mixer_profile.h"
#include "flight/rpm_filter.h"
#include "flight/kalman.h"
#include "flight/smith_predictor.h"
#include "flight/adaptive_filter.h"

#include "io/gps.h"

#include "navigation/navigation.h"

#include "rx/rx.h"

#include "sensors/battery.h"
#include "sensors/sensors.h"
#include "sensors/gyro.h"
#include "sensors/acceleration.h"
#include "sensors/compass.h"
#include "sensors/pitotmeter.h"

#include "scheduler/scheduler.h"

#include "programming/logic_condition.h"

typedef struct {
    float aP;
    float aI;
    float aD;
    float aFF;
    timeMs_t targetOverThresholdTimeMs;
} fwPidAttenuation_t;

typedef struct {
    uint8_t axis;
    float kP;   // Proportional gain
    float kI;   // Integral gain
    float kD;   // Derivative gain
    float kFF;  // Feed-forward gain
    float kCD;  // Control Derivative
    float kT;   // Back-calculation tracking gain

    float gyroRate;
    float rateTarget;

    // Rate integrator
    float errorGyroIf;
    float errorGyroIfLimit;

    // Used for ANGLE filtering (PT1, we don't need super-sharpness here)
    pt1Filter_t angleFilterState;

    // Rate filtering
    rateLimitFilter_t axisAccelFilter;
    pt1Filter_t ptermLpfState;
    filter_t dtermLpfState;
    pt1Filter_t dtermLpf2State;         // Pre-differentiation LPF (BF-style: filter before diff to reduce noise amplification)
    float previousFilteredGyroRate;     // Stores filtered gyro for pre-diff architecture

    float stickPosition;

    float previousRateTarget;
    float previousRateGyro;

#ifdef USE_D_BOOST
    pt1Filter_t dBoostLpf;
    biquadFilter_t dBoostGyroLpf;
    float dBoostTargetAcceleration;
#endif
    filterApply3FnPtr ptermFilterApplyFn;
    bool itermLimitActive;
    bool itermFreezeActive;

    pt3Filter_t rateTargetFilter;

    smithPredictor_t smithPredictor;

    fwPidAttenuation_t attenuation;
    uint16_t pidSumLimit;
} pidState_t;

#ifdef USE_AUTO_TRANSITION
typedef struct {
    float kP;
    float kI;
    float kD;
    float kFF;
    float kCD;
    float kT;
    float gyroRate;
    float rateTarget;
    float errorGyroIf;
    float errorGyroIfLimit;
    pt1Filter_t angleFilterState;
    rateLimitFilter_t axisAccelFilter;
    pt1Filter_t ptermLpfState;
    filter_t dtermLpfState;
    float previousRateTarget;
    float previousRateGyro;
    pt3Filter_t rateTargetFilter;
#ifdef USE_D_BOOST
    pt1Filter_t dBoostLpf;
    biquadFilter_t dBoostGyroLpf;
    float dBoostTargetAcceleration;
#endif
    filterApply3FnPtr ptermFilterApplyFn;
#ifdef USE_SMITH_PREDICTOR
    smithPredictor_t smithPredictor;
#endif
    fwPidAttenuation_t attenuation;
} autoTransitionTargetPidState_t;
#endif

STATIC_FASTRAM bool pidFiltersConfigured = false;
static EXTENDED_FASTRAM float headingHoldCosZLimit;
static EXTENDED_FASTRAM int16_t headingHoldTarget;
static EXTENDED_FASTRAM pt1Filter_t headingHoldRateFilter;
static EXTENDED_FASTRAM pt1Filter_t fixedWingTpaFilter;

// Time constant of an I-term that opposes a big stick input while the lock holds it (see iTermLockApply)
#define FW_ITERM_LOCK_FADE_S        0.5f
// Rate target, as a fraction of the maximum rate, from which the lock counts a stick input as big
#define FW_ITERM_LOCK_BIG_STICK     0.2f

// Thrust PID Attenuation factor. 0.0f means fully attenuated, 1.0f no attenuation is applied
STATIC_FASTRAM bool pidGainsUpdateRequired= true;
FASTRAM int16_t axisPID[FLIGHT_DYNAMICS_INDEX_COUNT];
#ifdef USE_AUTO_TRANSITION
FASTRAM int16_t autoTransitionTargetAxisPID[FLIGHT_DYNAMICS_INDEX_COUNT];
#endif

#ifdef USE_BLACKBOX
int32_t axisPID_P[FLIGHT_DYNAMICS_INDEX_COUNT];
int32_t axisPID_I[FLIGHT_DYNAMICS_INDEX_COUNT];
int32_t axisPID_D[FLIGHT_DYNAMICS_INDEX_COUNT];
int32_t axisPID_F[FLIGHT_DYNAMICS_INDEX_COUNT];
int32_t axisPID_Setpoint[FLIGHT_DYNAMICS_INDEX_COUNT];
#endif

static EXTENDED_FASTRAM pidState_t pidState[FLIGHT_DYNAMICS_INDEX_COUNT];
#ifdef USE_AUTO_TRANSITION
static EXTENDED_FASTRAM autoTransitionTargetPidState_t autoTransitionTargetPidState[FLIGHT_DYNAMICS_INDEX_COUNT];
#endif
static EXTENDED_FASTRAM pt1Filter_t windupLpf[XYZ_AXIS_COUNT];
static EXTENDED_FASTRAM uint8_t itermRelax;
#ifdef USE_AUTO_TRANSITION
static EXTENDED_FASTRAM pt1Filter_t autoTransitionTargetHeadingHoldRateFilter;
static EXTENDED_FASTRAM pt1Filter_t autoTransitionTargetTpaFilter;
static EXTENDED_FASTRAM filterApplyFnPtr autoTransitionTargetDTermLpfFilterApplyFn;
static EXTENDED_FASTRAM uint8_t autoTransitionTargetYawLpfHz;
static EXTENDED_FASTRAM int8_t autoTransitionTargetControlProfileIndex = -1;
static EXTENDED_FASTRAM bool autoTransitionTargetFixedWing = false;
#endif

#ifdef USE_ANTIGRAVITY
static EXTENDED_FASTRAM pt1Filter_t antigravityThrottleLpf;
static EXTENDED_FASTRAM float antigravityThrottleHpf;
static EXTENDED_FASTRAM float antigravityGain;
static EXTENDED_FASTRAM float antigravityAccelerator;
#endif

#define D_BOOST_GYRO_LPF_HZ 80    // Biquad lowpass input cutoff to peak D around propwash frequencies
#define D_BOOST_LPF_HZ 7.0f       // PT1 lowpass cutoff to smooth the boost effect

#ifdef USE_D_BOOST
static EXTENDED_FASTRAM float dBoostMin;
static EXTENDED_FASTRAM float dBoostMax;
static EXTENDED_FASTRAM float dBoostMaxAtAlleceleration;
#endif

static EXTENDED_FASTRAM uint8_t yawLpfHz;
static EXTENDED_FASTRAM float motorItermWindupPoint;
static EXTENDED_FASTRAM float antiWindupScaler;
static EXTENDED_FASTRAM uint16_t dtermLpf2Hz;
#ifdef USE_ANTIGRAVITY
static EXTENDED_FASTRAM float iTermAntigravityGain;
#endif
static EXTENDED_FASTRAM uint8_t usedPidControllerType;

typedef void (*pidControllerFnPtr)(pidState_t *pidState, float dT, float dT_inv);
static EXTENDED_FASTRAM pidControllerFnPtr pidControllerApplyFn;
static EXTENDED_FASTRAM filterApplyFnPtr dTermLpfFilterApplyFn;
static EXTENDED_FASTRAM bool restartAngleHoldMode = true;
static EXTENDED_FASTRAM bool angleHoldIsLevel = false;
static EXTENDED_FASTRAM timeMs_t pidLoopNowMs;

#define FIXED_WING_LEVEL_TRIM_MAX_ANGLE 10.0f // Max angle auto trimming can demand
#define FIXED_WING_LEVEL_TRIM_DIVIDER 50.0f
#define FIXED_WING_LEVEL_TRIM_MULTIPLIER 1.0f / FIXED_WING_LEVEL_TRIM_DIVIDER
#define FIXED_WING_LEVEL_TRIM_CONTROLLER_LIMIT FIXED_WING_LEVEL_TRIM_DIVIDER * FIXED_WING_LEVEL_TRIM_MAX_ANGLE

static EXTENDED_FASTRAM float fixedWingLevelTrim;
static EXTENDED_FASTRAM pidController_t fixedWingLevelTrimController;

static void applyItermLimiting(pidState_t *pidState);
static float pidRcCommandToAngle(int16_t stick, int16_t maxInclination);
float pidRcCommandToRate(int16_t stick, uint8_t rate);
int16_t angleFreefloatDeadband(int16_t deadband, flight_dynamics_index_t axis);

PG_REGISTER_PROFILE_WITH_RESET_TEMPLATE(pidProfile_t, pidProfile, PG_PID_PROFILE, 12);

PG_RESET_TEMPLATE(pidProfile_t, pidProfile,
        .bank_mc = {
            .pid = {
                [PID_ROLL] =  { SETTING_MC_P_ROLL_DEFAULT, SETTING_MC_I_ROLL_DEFAULT, SETTING_MC_D_ROLL_DEFAULT, SETTING_MC_CD_ROLL_DEFAULT },
                [PID_PITCH] = { SETTING_MC_P_PITCH_DEFAULT, SETTING_MC_I_PITCH_DEFAULT, SETTING_MC_D_PITCH_DEFAULT, SETTING_MC_CD_PITCH_DEFAULT },
                [PID_YAW] =   { SETTING_MC_P_YAW_DEFAULT, SETTING_MC_I_YAW_DEFAULT, SETTING_MC_D_YAW_DEFAULT, SETTING_MC_CD_YAW_DEFAULT },
                [PID_LEVEL] = {
                    .P = SETTING_MC_P_LEVEL_DEFAULT,          // Self-level strength
                    .I = SETTING_MC_I_LEVEL_DEFAULT,          // Self-leveing low-pass frequency (0 - disabled)
                    .D = SETTING_MC_D_LEVEL_DEFAULT,          // 75% horizon strength
                    .FF = 0,
                },
                [PID_HEADING] = { SETTING_NAV_MC_HEADING_P_DEFAULT, 0, 0, 0 },
                [PID_POS_XY] = {
                    .P = SETTING_NAV_MC_POS_XY_P_DEFAULT,     // NAV_POS_XY_P * 100
                    .I = 0,
                    .D = 0,
                    .FF = 0,
                },
                [PID_VEL_XY] = {
                    .P = SETTING_NAV_MC_VEL_XY_P_DEFAULT,     // NAV_VEL_XY_P * 20
                    .I = SETTING_NAV_MC_VEL_XY_I_DEFAULT,     // NAV_VEL_XY_I * 100
                    .D = SETTING_NAV_MC_VEL_XY_D_DEFAULT,     // NAV_VEL_XY_D * 100
                    .FF = SETTING_NAV_MC_VEL_XY_FF_DEFAULT,   // NAV_VEL_XY_D * 100
                },
                [PID_POS_Z] = {
                    .P = SETTING_NAV_MC_POS_Z_P_DEFAULT,      // NAV_POS_Z_P * 100
                    .I = 0,                                   // not used
                    .D = 0,                                   // not used
                    .FF = 0,
                },
                [PID_VEL_Z] = {
                    .P = SETTING_NAV_MC_VEL_Z_P_DEFAULT,      // NAV_VEL_Z_P * 66.7
                    .I = SETTING_NAV_MC_VEL_Z_I_DEFAULT,      // NAV_VEL_Z_I * 20
                    .D = SETTING_NAV_MC_VEL_Z_D_DEFAULT,      // NAV_VEL_Z_D * 100
                    .FF = 0,
                },
                [PID_POS_HEADING] = {
                    .P = 0,
                    .I = 0,
                    .D = 0,
                    .FF = 0,
                },
                [PID_AUTO_SPEED] = {
                    .P = 0,
                    .I = 0,
                    .D = 0,
                    .FF = 0
                }
            }
        },

        .bank_fw = {
            .pid = {
                [PID_ROLL] =  { SETTING_FW_P_ROLL_DEFAULT, SETTING_FW_I_ROLL_DEFAULT, 0, SETTING_FW_FF_ROLL_DEFAULT },
                [PID_PITCH] =  { SETTING_FW_P_PITCH_DEFAULT, SETTING_FW_I_PITCH_DEFAULT, 0, SETTING_FW_FF_PITCH_DEFAULT },
                [PID_YAW] =  { SETTING_FW_P_YAW_DEFAULT, SETTING_FW_I_YAW_DEFAULT, 0, SETTING_FW_FF_YAW_DEFAULT },
                [PID_LEVEL] = {
                    .P = SETTING_FW_P_LEVEL_DEFAULT,          // Self-level strength
                    .I = SETTING_FW_I_LEVEL_DEFAULT,          // Self-leveing low-pass frequency (0 - disabled)
                    .D = SETTING_FW_D_LEVEL_DEFAULT,          // 75% horizon strength
                    .FF = 0,
                },
                [PID_HEADING] = { SETTING_NAV_FW_HEADING_P_DEFAULT, 0, 0, 0 },
                [PID_POS_Z] = {
                    .P = SETTING_NAV_FW_POS_Z_P_DEFAULT,      // FW_POS_Z_P * 100
                    .I = SETTING_NAV_FW_POS_Z_I_DEFAULT,      // FW_POS_Z_I * 100
                    .D = SETTING_NAV_FW_POS_Z_D_DEFAULT,      // FW_POS_Z_D * 200
                    .FF = SETTING_NAV_FW_POS_Z_FF_DEFAULT,    // FW_POS_Z_FF * 100
                },
                [PID_POS_XY] = {
                    .P = SETTING_NAV_FW_POS_XY_P_DEFAULT,     // FW_POS_XY_P * 100
                    .I = SETTING_NAV_FW_POS_XY_I_DEFAULT,     // FW_POS_XY_I * 100
                    .D = SETTING_NAV_FW_POS_XY_D_DEFAULT,     // FW_POS_XY_D * 100
                    .FF = 0,
                },
                [PID_POS_HEADING] = {
                    .P = SETTING_NAV_FW_POS_HDG_P_DEFAULT,
                    .I = SETTING_NAV_FW_POS_HDG_I_DEFAULT,
                    .D = SETTING_NAV_FW_POS_HDG_D_DEFAULT,
                    .FF = 0,
                },
                [PID_AUTO_SPEED] = {
                    .P = SETTING_NAV_FW_AUTO_SPEED_P_DEFAULT,
                    .I = SETTING_NAV_FW_AUTO_SPEED_I_DEFAULT,
                    .D = SETTING_NAV_FW_AUTO_SPEED_D_DEFAULT,
                    .FF = 0
                }
            }
        },

        .dterm_lpf_type = SETTING_DTERM_LPF_TYPE_DEFAULT,
        .dterm_lpf_hz = SETTING_DTERM_LPF_HZ_DEFAULT,
        .dterm_lpf2_hz = SETTING_DTERM_LPF2_HZ_DEFAULT,
        .yaw_lpf_hz = SETTING_YAW_LPF_HZ_DEFAULT,

        .itermWindupPointPercent = SETTING_ITERM_WINDUP_DEFAULT,

        .axisAccelerationLimitYaw = SETTING_RATE_ACCEL_LIMIT_YAW_DEFAULT,
        .axisAccelerationLimitRollPitch = SETTING_RATE_ACCEL_LIMIT_ROLL_PITCH_DEFAULT,

        .heading_hold_rate_limit = SETTING_HEADING_HOLD_RATE_LIMIT_DEFAULT,

        .max_angle_inclination[FD_ROLL] = SETTING_MAX_ANGLE_INCLINATION_RLL_DEFAULT,
        .max_angle_inclination[FD_PITCH] = SETTING_MAX_ANGLE_INCLINATION_PIT_DEFAULT,
        .pidItermLimitPercent = SETTING_PID_ITERM_LIMIT_PERCENT_DEFAULT,

        .fixedWingReferenceAirspeed = SETTING_FW_REFERENCE_AIRSPEED_DEFAULT,
        .fixedWingCoordinatedYawGain = SETTING_FW_TURN_ASSIST_YAW_GAIN_DEFAULT,
        .fixedWingCoordinatedPitchGain = SETTING_FW_TURN_ASSIST_PITCH_GAIN_DEFAULT,
        .fixedWingYawItermBankFreeze = SETTING_FW_YAW_ITERM_FREEZE_BANK_ANGLE_DEFAULT,

        .navVelXyDTermLpfHz = SETTING_NAV_MC_VEL_XY_DTERM_LPF_HZ_DEFAULT,
        .navVelXyDtermAttenuation = SETTING_NAV_MC_VEL_XY_DTERM_ATTENUATION_DEFAULT,
        .navVelXyDtermAttenuationStart = SETTING_NAV_MC_VEL_XY_DTERM_ATTENUATION_START_DEFAULT,
        .navVelXyDtermAttenuationEnd = SETTING_NAV_MC_VEL_XY_DTERM_ATTENUATION_END_DEFAULT,
        .iterm_relax_cutoff = SETTING_MC_ITERM_RELAX_CUTOFF_DEFAULT,
        .iterm_relax = SETTING_MC_ITERM_RELAX_DEFAULT,

#ifdef USE_D_BOOST
        .dBoostMin = SETTING_D_BOOST_MIN_DEFAULT,
        .dBoostMax = SETTING_D_BOOST_MAX_DEFAULT,
        .dBoostMaxAtAlleceleration = SETTING_D_BOOST_MAX_AT_ACCELERATION_DEFAULT,
        .dBoostGyroDeltaLpfHz = SETTING_D_BOOST_GYRO_DELTA_LPF_HZ_DEFAULT,
#endif

#ifdef USE_ANTIGRAVITY
        .antigravityGain = SETTING_ANTIGRAVITY_GAIN_DEFAULT,
        .antigravityAccelerator = SETTING_ANTIGRAVITY_ACCELERATOR_DEFAULT,
        .antigravityCutoff = SETTING_ANTIGRAVITY_CUTOFF_LPF_HZ_DEFAULT,
#endif

        .pidControllerType = SETTING_PID_TYPE_DEFAULT,
        .navFwPosHdgPidsumLimit = SETTING_NAV_FW_POS_HDG_PIDSUM_LIMIT_DEFAULT,
        .controlDerivativeLpfHz = SETTING_MC_CD_LPF_HZ_DEFAULT,

        .fixedWingLevelTrim = SETTING_FW_LEVEL_PITCH_TRIM_DEFAULT,
        .fixedWingLevelTrimGain = SETTING_FW_LEVEL_PITCH_GAIN_DEFAULT,

        .fwAltControlResponseFactor = SETTING_NAV_FW_ALT_CONTROL_RESPONSE_DEFAULT,
        .fwAltControlUsePos = SETTING_NAV_FW_ALT_USE_POSITION_DEFAULT,
#ifdef USE_SMITH_PREDICTOR
        .smithPredictorStrength = SETTING_SMITH_PREDICTOR_STRENGTH_DEFAULT,
        .smithPredictorDelay = SETTING_SMITH_PREDICTOR_DELAY_DEFAULT,
        .smithPredictorFilterHz = SETTING_SMITH_PREDICTOR_LPF_HZ_DEFAULT,
#endif
        .fwItermLockTimeMaxMs = SETTING_FW_ITERM_LOCK_TIME_MAX_MS_DEFAULT,
        .fwItermLockRateLimit = SETTING_FW_ITERM_LOCK_RATE_THRESHOLD_DEFAULT,
        .fwItermLockEngageThreshold = SETTING_FW_ITERM_LOCK_ENGAGE_THRESHOLD_DEFAULT,
);

bool pidInitFilters(void)
{
    const uint32_t refreshRate = getLooptime();

    if (refreshRate == 0) {
        return false;
    }

    for (int axis = 0; axis < 3; ++ axis) {
        initFilter(pidProfile()->dterm_lpf_type, &pidState[axis].dtermLpfState, pidProfile()->dterm_lpf_hz, refreshRate);
    }

    dtermLpf2Hz = pidProfile()->dterm_lpf2_hz;
    if (dtermLpf2Hz > 0) {
        for (int axis = 0; axis < 3; axis++) {
            const float currentGyroRate = pidState[axis].gyroRate;
            pt1FilterInit(&pidState[axis].dtermLpf2State, dtermLpf2Hz, US2S(refreshRate));
            pt1FilterReset(&pidState[axis].dtermLpf2State, currentGyroRate);
            pidState[axis].previousFilteredGyroRate = currentGyroRate;
        }
    }

    for (int i = 0; i < XYZ_AXIS_COUNT; i++) {
        pt1FilterInit(&windupLpf[i], pidProfile()->iterm_relax_cutoff, US2S(refreshRate));
    }

#ifdef USE_ANTIGRAVITY
    pt1FilterInit(&antigravityThrottleLpf, pidProfile()->antigravityCutoff, US2S(TASK_PERIOD_HZ(TASK_AUX_RATE_HZ)));
#endif

    pt1FilterSetCutoff(&pidState->ptermLpfState, yawLpfHz);
    pt1FilterSetCutoff(&pidState->angleFilterState, pidBank()->pid[PID_LEVEL].I);
    pt1FilterSetCutoff(&pidState->dBoostLpf, D_BOOST_LPF_HZ);
    pt1FilterSetCutoff(&headingHoldRateFilter, HEADING_HOLD_ERROR_LPF_FREQ);

#ifdef USE_D_BOOST
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        biquadFilterInitLPF(&pidState[axis].dBoostGyroLpf, pidProfile()->dBoostGyroDeltaLpfHz, getLooptime());
    }
#endif

    if (pidProfile()->controlDerivativeLpfHz) {
        for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
            pt3FilterInit(&pidState[axis].rateTargetFilter, pt3FilterGain(pidProfile()->controlDerivativeLpfHz, US2S(refreshRate)));
        }
    }

#ifdef USE_SMITH_PREDICTOR
    smithPredictorInit(
        &pidState[FD_ROLL].smithPredictor,
        pidProfile()->smithPredictorDelay,
        pidProfile()->smithPredictorStrength,
        pidProfile()->smithPredictorFilterHz,
        getLooptime()
    );
    smithPredictorInit(
        &pidState[FD_PITCH].smithPredictor,
        pidProfile()->smithPredictorDelay,
        pidProfile()->smithPredictorStrength,
        pidProfile()->smithPredictorFilterHz,
        getLooptime()
    );
    smithPredictorInit(
        &pidState[FD_YAW].smithPredictor,
        pidProfile()->smithPredictorDelay,
        pidProfile()->smithPredictorStrength,
        pidProfile()->smithPredictorFilterHz,
        getLooptime()
    );
#endif

    pidFiltersConfigured = true;

    return true;
}

void pidResetTPAFilter(void)
{
    if (usedPidControllerType == PID_TYPE_PIFF && currentControlProfile->throttle.fixedWingTauMs > 0) {
        pt1FilterInit(&fixedWingTpaFilter, 1.0f, HZ2S(TASK_AUX_RATE_HZ));
        pt1FilterSetTimeConstant(&fixedWingTpaFilter, MS2S(currentControlProfile->throttle.fixedWingTauMs));
        pt1FilterReset(&fixedWingTpaFilter, getThrottleIdleValue());
    }
}

void pidResetErrorAccumulators(void)
{
    // Reset R/P/Y integrator
    for (int axis = 0; axis < 3; axis++) {
        pidState[axis].errorGyroIf = 0.0f;
        pidState[axis].errorGyroIfLimit = 0.0f;
#ifdef USE_AUTO_TRANSITION
        autoTransitionTargetPidState[axis].errorGyroIf = 0.0f;
        autoTransitionTargetPidState[axis].errorGyroIfLimit = 0.0f;
        autoTransitionTargetAxisPID[axis] = 0;
#endif
    }
}

void pidReduceErrorAccumulators(int8_t delta, uint8_t axis)
{
    pidState[axis].errorGyroIf -= delta;
    pidState[axis].errorGyroIfLimit -= delta;
}

float getTotalRateTarget(void)
{
    return calc_length_pythagorean_3D(pidState[FD_ROLL].rateTarget, pidState[FD_PITCH].rateTarget, pidState[FD_YAW].rateTarget);
}

float getAxisIterm(uint8_t axis)
{
    return pidState[axis].errorGyroIf;
}

#ifdef USE_AUTO_TRANSITION
static void NOINLINE resetAutoTransitionTargetPidState(void)
{
    memset(autoTransitionTargetPidState, 0, sizeof(autoTransitionTargetPidState));
    memset(autoTransitionTargetAxisPID, 0, sizeof(autoTransitionTargetAxisPID));
    memset(&autoTransitionTargetHeadingHoldRateFilter, 0, sizeof(autoTransitionTargetHeadingHoldRateFilter));
    memset(&autoTransitionTargetTpaFilter, 0, sizeof(autoTransitionTargetTpaFilter));
    autoTransitionTargetControlProfileIndex = -1;
    autoTransitionTargetFixedWing = false;
    autoTransitionTargetDTermLpfFilterApplyFn = (filterApplyFnPtr)nullFilterApply;
    autoTransitionTargetYawLpfHz = 0;
}

static bool isAutoTransitionTargetPidActive(void)
{
    if (!(isMixerTransitionMixing &&
          mixerATIsActive() &&
          !mixerProfileAT.tailSitterManualTransition &&
          nextMixerProfileIndex >= 0 &&
          nextMixerProfileIndex < MAX_MIXER_PROFILE_COUNT)) {
        return false;
    }

    const flyingPlatformType_e targetPlatformType = mixerConfigByIndex(nextMixerProfileIndex)->platformType;

    return (mixerProfileAT.direction == MIXERAT_DIRECTION_TO_FW &&
            isMultirotorTypePlatform(currentMixerConfig.platformType) &&
            targetPlatformType == PLATFORM_AIRPLANE) ||
           (mixerProfileAT.direction == MIXERAT_DIRECTION_TO_MC &&
            currentMixerConfig.platformType == PLATFORM_AIRPLANE &&
            isMultirotorTypePlatform(targetPlatformType));
}

static bool isAutoTransitionTargetFixedWing(void)
{
    return nextMixerProfileIndex >= 0 &&
           nextMixerProfileIndex < MAX_MIXER_PROFILE_COUNT &&
           mixerConfigByIndex(nextMixerProfileIndex)->platformType == PLATFORM_AIRPLANE;
}

static uint8_t getAutoTransitionTargetControlProfileIndex(void)
{
    if (currentMixerConfig.controlProfileLinking &&
        nextMixerProfileIndex >= 0 &&
        nextMixerProfileIndex < MAX_CONTROL_PROFILE_COUNT &&
        nextMixerProfileIndex < MAX_PROFILE_COUNT) {
        return nextMixerProfileIndex;
    }

    return getConfigProfile();
}

static const controlConfig_t *getAutoTransitionTargetControlProfile(uint8_t profileIndex)
{
    if (currentMixerConfig.controlProfileLinking &&
        profileIndex < MAX_CONTROL_PROFILE_COUNT) {
        return controlProfiles(profileIndex);
    }

    return currentControlProfile;
}

static const pidProfile_t *getAutoTransitionTargetPidProfile(uint8_t profileIndex)
{
    if (currentMixerConfig.controlProfileLinking && profileIndex < MAX_PROFILE_COUNT) {
        const pgRegistry_t *pidProfileRegistry = pgFind(PG_PID_PROFILE);
        if (pidProfileRegistry) {
            return (const pidProfile_t *)(pidProfileRegistry->address + (pgSize(pidProfileRegistry) * profileIndex));
        }
    }

    return pidProfile();
}

static void initAutoTransitionTargetPidState(const uint8_t profileIndex, const controlConfig_t *controlProfile, const pidProfile_t *targetPidProfile, const bool targetIsFixedWing)
{
    const uint32_t refreshRate = getLooptime();
    const pidBank_t *targetPidBank = targetIsFixedWing ? &targetPidProfile->bank_fw : &targetPidProfile->bank_mc;

    resetAutoTransitionTargetPidState();

    autoTransitionTargetControlProfileIndex = profileIndex;
    autoTransitionTargetFixedWing = targetIsFixedWing;
    autoTransitionTargetYawLpfHz = targetPidProfile->yaw_lpf_hz;

    assignFilterApplyFn(targetPidProfile->dterm_lpf_type, targetPidProfile->dterm_lpf_hz, &autoTransitionTargetDTermLpfFilterApplyFn);

    if (controlProfile->throttle.fixedWingTauMs > 0) {
        pt1FilterInit(&autoTransitionTargetTpaFilter, 1.0f, HZ2S(TASK_AUX_RATE_HZ));
        pt1FilterSetTimeConstant(&autoTransitionTargetTpaFilter, MS2S(controlProfile->throttle.fixedWingTauMs));
        pt1FilterReset(&autoTransitionTargetTpaFilter, getThrottleIdleValue());
    }

    pt1FilterSetCutoff(&autoTransitionTargetHeadingHoldRateFilter, HEADING_HOLD_ERROR_LPF_FREQ);

    for (uint8_t axis = FD_ROLL; axis <= FD_YAW; axis++) {
#ifdef USE_D_BOOST
        autoTransitionTargetPidState[axis].dBoostTargetAcceleration = controlProfile->stabilized.rates[axis] * 10 * 10;
        pt1FilterSetCutoff(&autoTransitionTargetPidState[axis].dBoostLpf, D_BOOST_LPF_HZ);
#endif

        pt1FilterSetCutoff(&autoTransitionTargetPidState[axis].angleFilterState, targetPidBank->pid[PID_LEVEL].I);
        pt3FilterInit(&autoTransitionTargetPidState[axis].rateTargetFilter, pt3FilterGain(targetPidProfile->controlDerivativeLpfHz, US2S(refreshRate)));

        if (axis == FD_YAW && autoTransitionTargetYawLpfHz) {
            pt1FilterSetCutoff(&autoTransitionTargetPidState[axis].ptermLpfState, autoTransitionTargetYawLpfHz);
            autoTransitionTargetPidState[axis].ptermFilterApplyFn = (filterApply3FnPtr)pt1FilterApply3;
        } else {
            autoTransitionTargetPidState[axis].ptermFilterApplyFn = (filterApply3FnPtr)nullFilterApply3;
        }

        initFilter(targetPidProfile->dterm_lpf_type, &autoTransitionTargetPidState[axis].dtermLpfState, targetPidProfile->dterm_lpf_hz, refreshRate);

#ifdef USE_D_BOOST
        biquadFilterInitLPF(&autoTransitionTargetPidState[axis].dBoostGyroLpf, targetPidProfile->dBoostGyroDeltaLpfHz, refreshRate);
#endif

#ifdef USE_SMITH_PREDICTOR
        smithPredictorInit(
            &autoTransitionTargetPidState[axis].smithPredictor,
            targetPidProfile->smithPredictorDelay,
            targetPidProfile->smithPredictorStrength,
            targetPidProfile->smithPredictorFilterHz,
            refreshRate
        );
#endif
    }
}

static float calculateAutoTransitionTargetAirspeedTPAFactor(const pidProfile_t *targetPidProfile, const controlConfig_t *controlProfile)
{
    const float airspeed = constrainf(getAirspeedEstimate(), 100.0f, 20000.0f);
    const float referenceAirspeed = targetPidProfile->fixedWingReferenceAirspeed;
    float tpaFactor = powf(referenceAirspeed / airspeed, controlProfile->throttle.apa_pow / 100.0f);

    return constrainf(tpaFactor, 0.3f, 2.0f);
}

static float calculateAutoTransitionTargetAirspeedITermFactor(const pidProfile_t *targetPidProfile, const controlConfig_t *controlProfile)
{
    const float airspeed = constrainf(getAirspeedEstimate(), 100.0f, 20000.0f);
    const float referenceAirspeed = targetPidProfile->fixedWingReferenceAirspeed;
    const float apaPow = controlProfile->throttle.apa_pow;

    if (apaPow <= 100.0f) {
        return 1.0f;
    }

    return constrainf(powf(referenceAirspeed / airspeed, (apaPow / 100.0f) - 1.0f), 0.3f, 1.5f);
}

static uint16_t calculateAutoTransitionTargetTPAThrottle(const controlConfig_t *controlProfile)
{
    if (controlProfile->throttle.fixedWingTauMs > 0) {
        static const fpVector3_t vDown = { .v = { 0.0f, 0.0f, 1.0f } };
        fpVector3_t vForward = { .v = { HeadVecEFFiltered.x, -HeadVecEFFiltered.y, -HeadVecEFFiltered.z } };
        const float groundCos = vectorDotProduct(&vForward, &vDown);
        const int16_t throttleAdjustment = controlProfile->throttle.tpa_pitch_compensation * groundCos * 90.0f / 1.57079632679f;
        const uint16_t throttleAdjusted = rcCommand[THROTTLE] + constrain(throttleAdjustment, -1000, 1000);
        return pt1FilterApply(&autoTransitionTargetTpaFilter, constrain(throttleAdjusted, 1000, 2000));
    }

    return rcCommand[THROTTLE];
}

static float calculateAutoTransitionTargetTPAFactor(const controlConfig_t *controlProfile)
{
    const uint16_t throttle = calculateAutoTransitionTargetTPAThrottle(controlProfile);
    float tpaFactor;

    if (controlProfile->throttle.dynPID != 0 &&
        controlProfile->throttle.tpa_breakpoint > getThrottleIdleValue() &&
        !FLIGHT_MODE(AUTO_TUNE) &&
        ARMING_FLAG(ARMED)) {
        if (throttle > getThrottleIdleValue()) {
            tpaFactor = 0.5f + ((float)(controlProfile->throttle.tpa_breakpoint - getThrottleIdleValue()) / (throttle - getThrottleIdleValue()) / 2.0f);
        } else {
            tpaFactor = 2.0f;
        }

        tpaFactor = 1.0f + (tpaFactor - 1.0f) * (controlProfile->throttle.dynPID / 100.0f);
        tpaFactor = constrainf(tpaFactor, 0.3f, 2.0f);
    } else {
        tpaFactor = 1.0f;
    }

    return tpaFactor;
}

static float calculateAutoTransitionTargetMultirotorTPAFactor(const controlConfig_t *controlProfile)
{
    const uint16_t throttle = rcCommand[THROTTLE];

    if (controlProfile->throttle.dynPID == 0 || throttle < controlProfile->throttle.tpa_breakpoint) {
        return 1.0f;
    }

    if (throttle < getMaxThrottle()) {
        return (100 - (uint16_t)controlProfile->throttle.dynPID * (throttle - controlProfile->throttle.tpa_breakpoint) / (float)(getMaxThrottle() - controlProfile->throttle.tpa_breakpoint)) / 100.0f;
    }

    return (100 - constrain(controlProfile->throttle.dynPID, 0, 100)) / 100.0f;
}

static void updateAutoTransitionTargetPIDCoefficients(const controlConfig_t *controlProfile, const pidProfile_t *targetPidProfile, const bool targetIsFixedWing)
{
    float tpaFactor = 1.0f;
    float iTermFactor = 1.0f;
    const pidBank_t *targetPidBank = targetIsFixedWing ? &targetPidProfile->bank_fw : &targetPidProfile->bank_mc;

    if (targetIsFixedWing) {
        if (controlProfile->throttle.apa_pow > 0 && pitotIsValidForAirspeed(false)) {
            tpaFactor = calculateAutoTransitionTargetAirspeedTPAFactor(targetPidProfile, controlProfile);
            iTermFactor = calculateAutoTransitionTargetAirspeedITermFactor(targetPidProfile, controlProfile);
        } else {
            tpaFactor = calculateAutoTransitionTargetTPAFactor(controlProfile);
            iTermFactor = tpaFactor;
        }
    } else {
        tpaFactor = calculateAutoTransitionTargetMultirotorTPAFactor(controlProfile);
        iTermFactor = 1.0f;
    }

    for (uint8_t axis = FD_ROLL; axis <= FD_YAW; axis++) {
        const float axisTPA = (!targetIsFixedWing && axis == FD_YAW && !controlProfile->throttle.dynPID_on_YAW) ? 1.0f : tpaFactor;

        autoTransitionTargetPidState[axis].kP = targetPidBank->pid[axis].P / FP_PID_RATE_P_MULTIPLIER * axisTPA;
        autoTransitionTargetPidState[axis].kI = targetPidBank->pid[axis].I / FP_PID_RATE_I_MULTIPLIER * iTermFactor;
        autoTransitionTargetPidState[axis].kD = targetPidBank->pid[axis].D / FP_PID_RATE_D_MULTIPLIER * axisTPA;

        if (targetIsFixedWing) {
            autoTransitionTargetPidState[axis].kFF = targetPidBank->pid[axis].FF / FP_PID_RATE_FF_MULTIPLIER * tpaFactor;
            autoTransitionTargetPidState[axis].kCD = 0.0f;
            autoTransitionTargetPidState[axis].kT = 0.0f;
        } else {
            autoTransitionTargetPidState[axis].kFF = 0.0f;
            autoTransitionTargetPidState[axis].kCD = (targetPidBank->pid[axis].FF / FP_PID_RATE_D_FF_MULTIPLIER * axisTPA) / (getLooptime() * 0.000001f);
            if (targetPidBank->pid[axis].P != 0 && targetPidBank->pid[axis].I != 0) {
                autoTransitionTargetPidState[axis].kT = 2.0f / ((autoTransitionTargetPidState[axis].kP / autoTransitionTargetPidState[axis].kI) + (autoTransitionTargetPidState[axis].kD / autoTransitionTargetPidState[axis].kP));
            } else {
                autoTransitionTargetPidState[axis].kT = 0.0f;
            }
        }
    }
}

static float calcAutoTransitionTargetHorizonRateMagnitude(const pidProfile_t *targetPidProfile, const bool targetIsFixedWing)
{
    const int32_t stickPosAil = ABS(getRcStickDeflection(FD_ROLL));
    const int32_t stickPosEle = ABS(getRcStickDeflection(FD_PITCH));
    const float mostDeflectedStickPos = constrain(MAX(stickPosAil, stickPosEle), 0, 500) / 500.0f;
    const pidBank_t *targetPidBank = targetIsFixedWing ? &targetPidProfile->bank_fw : &targetPidProfile->bank_mc;
    const float modeTransitionStickPos = constrain(targetPidBank->pid[PID_LEVEL].D, 0, 100) / 100.0f;

    if (modeTransitionStickPos <= 0.0f) {
        return 1.0f;
    }

    if (mostDeflectedStickPos <= modeTransitionStickPos) {
        return mostDeflectedStickPos / modeTransitionStickPos;
    }

    return 1.0f;
}

static uint8_t getAutoTransitionTargetHeadingHoldState(const pidProfile_t *targetPidProfile)
{
    const float headingHoldCosLimit =
        cos_approx(DECIDEGREES_TO_RADIANS(targetPidProfile->max_angle_inclination[FD_ROLL])) *
        cos_approx(DECIDEGREES_TO_RADIANS(targetPidProfile->max_angle_inclination[FD_PITCH]));

    if (calculateCosTiltAngle() < headingHoldCosLimit) {
        return HEADING_HOLD_DISABLED;
    }

    const int navHeadingState = navigationGetHeadingControlState();
    if (navHeadingState != NAV_HEADING_CONTROL_NONE) {
        if (navHeadingState == NAV_HEADING_CONTROL_AUTO) {
            return HEADING_HOLD_ENABLED;
        }
    } else if (ABS(rcCommand[YAW]) == 0 && FLIGHT_MODE(HEADING_MODE)) {
        return HEADING_HOLD_ENABLED;
    }

    return HEADING_HOLD_UPDATE_HEADING;
}

static float pidAutoTransitionTargetHeadingHold(const pidProfile_t *targetPidProfile, const bool targetIsFixedWing, float dT)
{
    int16_t error = DECIDEGREES_TO_DEGREES(attitude.values.yaw) - headingHoldTarget;

    if (error > 180) {
        error -= 360;
    } else if (error < -180) {
        error += 360;
    }

    const pidBank_t *targetPidBank = targetIsFixedWing ? &targetPidProfile->bank_fw : &targetPidProfile->bank_mc;
    float headingHoldRate = error * targetPidBank->pid[PID_HEADING].P / 30.0f;
    headingHoldRate = constrainf(headingHoldRate, -targetPidProfile->heading_hold_rate_limit, targetPidProfile->heading_hold_rate_limit);
    headingHoldRate = pt1FilterApply3(&autoTransitionTargetHeadingHoldRateFilter, headingHoldRate, dT);

    return headingHoldRate;
}

static float computeAutoTransitionTargetPidLevelTarget(const pidProfile_t *targetPidProfile, const bool targetIsFixedWing, flight_dynamics_index_t axis)
{
    uint16_t maxBankAngle = targetPidProfile->max_angle_inclination[axis];
    if (!targetIsFixedWing &&
        navConfig()->general.flags.user_control_mode == NAV_GPS_ATTI &&
        isAdjustingPosition()) {
        maxBankAngle = DEGREES_TO_DECIDEGREES(navConfig()->mc.max_bank_angle);
    }

    float angleTarget;

#ifdef USE_PROGRAMMING_FRAMEWORK
    angleTarget = pidRcCommandToAngle(getRcCommandOverride(rcCommand, axis), maxBankAngle);
#else
    angleTarget = pidRcCommandToAngle(rcCommand[axis], maxBankAngle);
#endif

    if (targetIsFixedWing && axis == FD_PITCH) {
#ifdef USE_FW_AUTOLAND
        if (FLIGHT_MODE(ANGLE_MODE) && !navigationIsControllingThrottle() && !FLIGHT_MODE(NAV_FW_AUTOLAND)) {
#else
        if (FLIGHT_MODE(ANGLE_MODE) && !navigationIsControllingThrottle()) {
#endif
            angleTarget += scaleRange(
                MAX(0, currentBatteryProfile->nav.fw.cruise_throttle - rcCommand[THROTTLE]),
                0,
                currentBatteryProfile->nav.fw.cruise_throttle - PWM_RANGE_MIN,
                0,
                navConfig()->fw.minThrottleDownPitchAngle
            );
        }

        angleTarget -= DEGREES_TO_DECIDEGREES(targetPidProfile->fixedWingLevelTrim);
    }

    return angleTarget;
}

static void pidAutoTransitionTargetLevel(
    const float angleTarget,
    autoTransitionTargetPidState_t *pidState,
    const controlConfig_t *controlProfile,
    const pidProfile_t *targetPidProfile,
    const bool targetIsFixedWing,
    flight_dynamics_index_t axis,
    float horizonRateMagnitude,
    float dT)
{
    float angleErrorDeg = DECIDEGREES_TO_DEGREES(angleTarget - attitude.raw[axis]);
    const pidBank_t *targetPidBank = targetIsFixedWing ? &targetPidProfile->bank_fw : &targetPidProfile->bank_mc;

    if (targetIsFixedWing && FLIGHT_MODE(SOARING_MODE) && axis == FD_PITCH && calculateRollPitchCenterStatus() == CENTERED) {
        angleErrorDeg = DECIDEGREES_TO_DEGREES((float)angleFreefloatDeadband(DEGREES_TO_DECIDEGREES(navConfig()->fw.soaring_pitch_deadband), FD_PITCH));
        if (!angleErrorDeg) {
            pidState->errorGyroIf = 0.0f;
            pidState->errorGyroIfLimit = 0.0f;
        }
    }

    float angleRateTarget = constrainf(
        angleErrorDeg * (targetPidBank->pid[PID_LEVEL].P * FP_PID_LEVEL_P_MULTIPLIER),
        -controlProfile->stabilized.rates[axis] * 10.0f,
        controlProfile->stabilized.rates[axis] * 10.0f
    );

    if (targetPidBank->pid[PID_LEVEL].I) {
        angleRateTarget = pt1FilterApply3(&pidState->angleFilterState, angleRateTarget, dT);
    }

    if (FLIGHT_MODE(HORIZON_MODE)) {
        pidState->rateTarget = (1.0f - horizonRateMagnitude) * angleRateTarget + horizonRateMagnitude * pidState->rateTarget;
    } else {
        pidState->rateTarget = angleRateTarget;
    }
}

static void pidApplyAutoTransitionTargetSetpointRateLimiting(
    autoTransitionTargetPidState_t *pidState,
    const pidProfile_t *targetPidProfile,
    flight_dynamics_index_t axis,
    float dT)
{
    const uint32_t axisAccelLimit = (axis == FD_YAW) ? targetPidProfile->axisAccelerationLimitYaw : targetPidProfile->axisAccelerationLimitRollPitch;

    if (axisAccelLimit > AXIS_ACCEL_MIN_LIMIT) {
        pidState->rateTarget = rateLimitFilterApply4(&pidState->axisAccelFilter, pidState->rateTarget, (float)axisAccelLimit, dT);
    }
}

static void pidAutoTransitionTargetTurnAssistant(
    autoTransitionTargetPidState_t *pidState,
    const controlConfig_t *controlProfile,
    const pidProfile_t *targetPidProfile,
    const bool targetIsFixedWing,
    float bankAngleTarget,
    float pitchAngleTarget)
{
    fpVector3_t targetRates;
    targetRates.x = 0.0f;
    targetRates.y = 0.0f;

    if (targetIsFixedWing) {
        if (calculateCosTiltAngle() < 0.173648f) {
            return;
        }

#if defined(USE_PITOT)
        float airspeedForCoordinatedTurn = pitotIsValidForAirspeed(false) ? getAirspeedEstimate() : targetPidProfile->fixedWingReferenceAirspeed;
#else
        float airspeedForCoordinatedTurn = targetPidProfile->fixedWingReferenceAirspeed;
#endif

        airspeedForCoordinatedTurn = constrainf(airspeedForCoordinatedTurn, 300.0f, 6000.0f);
        bankAngleTarget = constrainf(bankAngleTarget, -DEGREES_TO_RADIANS(60), DEGREES_TO_RADIANS(60));

        const float turnRatePitchAdjustmentFactor = cos_approx(fabsf(pitchAngleTarget));
        const float coordinatedTurnRateEarthFrame = GRAVITY_CMSS * tan_approx(-bankAngleTarget) / airspeedForCoordinatedTurn * turnRatePitchAdjustmentFactor;

        targetRates.z = RADIANS_TO_DEGREES(coordinatedTurnRateEarthFrame);
    } else {
        targetRates.z = pidState[YAW].rateTarget;
    }

    imuTransformVectorEarthToBody(&targetRates);

    pidState[ROLL].rateTarget = constrainf(
        pidState[ROLL].rateTarget + targetRates.x,
        -controlProfile->stabilized.rates[ROLL] * 10.0f,
        controlProfile->stabilized.rates[ROLL] * 10.0f
    );
    pidState[PITCH].rateTarget = constrainf(
        pidState[PITCH].rateTarget + targetRates.y * targetPidProfile->fixedWingCoordinatedPitchGain,
        -controlProfile->stabilized.rates[PITCH] * 10.0f,
        controlProfile->stabilized.rates[PITCH] * 10.0f
    );

    if (targetIsFixedWing) {
        pidState[YAW].rateTarget = constrainf(
            pidState[YAW].rateTarget + targetRates.z * targetPidProfile->fixedWingCoordinatedYawGain,
            -controlProfile->stabilized.rates[YAW] * 10.0f,
            controlProfile->stabilized.rates[YAW] * 10.0f
        );
    } else {
        pidState[YAW].rateTarget = constrainf(
            targetRates.z,
            -controlProfile->stabilized.rates[YAW] * 10.0f,
            controlProfile->stabilized.rates[YAW] * 10.0f
        );
    }
}

static void updateAutoTransitionTargetRateTargets(const controlConfig_t *controlProfile, const pidProfile_t *targetPidProfile, const bool targetIsFixedWing, float dT)
{
    const uint8_t headingHoldState = getAutoTransitionTargetHeadingHoldState(targetPidProfile);

    for (uint8_t axis = FD_ROLL; axis <= FD_YAW; axis++) {
        float rateTarget;

        if (axis == FD_YAW && headingHoldState == HEADING_HOLD_ENABLED) {
            rateTarget = pidAutoTransitionTargetHeadingHold(targetPidProfile, targetIsFixedWing, dT);
        } else {
#ifdef USE_PROGRAMMING_FRAMEWORK
            rateTarget = pidRcCommandToRate(getRcCommandOverride(rcCommand, axis), controlProfile->stabilized.rates[axis]);
#else
            rateTarget = pidRcCommandToRate(rcCommand[axis], controlProfile->stabilized.rates[axis]);
#endif
        }

        autoTransitionTargetPidState[axis].rateTarget = constrainf(rateTarget, -GYRO_SATURATION_LIMIT, +GYRO_SATURATION_LIMIT);
    }

    const float horizonRateMagnitude = FLIGHT_MODE(HORIZON_MODE) ? calcAutoTransitionTargetHorizonRateMagnitude(targetPidProfile, targetIsFixedWing) : 0.0f;

    for (uint8_t axis = FD_ROLL; axis <= FD_PITCH; axis++) {
        if (FLIGHT_MODE(ANGLE_MODE) || FLIGHT_MODE(HORIZON_MODE) || FLIGHT_MODE(ANGLEHOLD_MODE) || isFlightAxisAngleOverrideActive(axis)) {
            float angleTarget = getFlightAxisAngleOverride(axis, computeAutoTransitionTargetPidLevelTarget(targetPidProfile, targetIsFixedWing, axis));

            if (STATE(TAILSITTER) && isMixerTransitionMixing && axis == FD_PITCH) {
                angleTarget += DEGREES_TO_DECIDEGREES(45);
            }

            // Preview the target profile angle controller using the current
            // transition stick command. Angle-hold target memory is not
            // duplicated here, so this remains a close preview rather than a
            // bit-for-bit copy of the post-switch controller state.
            pidAutoTransitionTargetLevel(angleTarget, &autoTransitionTargetPidState[axis], controlProfile, targetPidProfile, targetIsFixedWing, axis, horizonRateMagnitude, dT);
        }
    }

    if (FLIGHT_MODE(TURN_ASSISTANT) && (FLIGHT_MODE(ANGLE_MODE) || FLIGHT_MODE(HORIZON_MODE))) {
        const float bankAngleTarget = DECIDEGREES_TO_RADIANS(pidRcCommandToAngle(rcCommand[FD_ROLL], targetPidProfile->max_angle_inclination[FD_ROLL]));
        const float pitchAngleTarget = DECIDEGREES_TO_RADIANS(pidRcCommandToAngle(rcCommand[FD_PITCH], targetPidProfile->max_angle_inclination[FD_PITCH]));
        pidAutoTransitionTargetTurnAssistant(autoTransitionTargetPidState, controlProfile, targetPidProfile, targetIsFixedWing, bankAngleTarget, pitchAngleTarget);
    }

    for (uint8_t axis = FD_ROLL; axis <= FD_YAW; axis++) {
        pidApplyAutoTransitionTargetSetpointRateLimiting(&autoTransitionTargetPidState[axis], targetPidProfile, axis, dT);
    }
}

static float autoTransitionTargetPTermProcess(autoTransitionTargetPidState_t *pidState, flight_dynamics_index_t axis, float rateError, float dT)
{
    const float newPTerm = rateError * pidState->kP;
    UNUSED(axis);

    return pidState->ptermFilterApplyFn(&pidState->ptermLpfState, newPTerm, dT);
}

#ifdef USE_D_BOOST
static float applyAutoTransitionTargetDBoost(autoTransitionTargetPidState_t *pidState, const pidProfile_t *targetPidProfile, float currentRateTarget, float dT, float dT_inv)
{
    float dBoost = 1.0f;
    const float dBoostGyroDelta = (pidState->gyroRate - pidState->previousRateGyro) * dT_inv;
    const float dBoostGyroAcceleration = fabsf(biquadFilterApply(&pidState->dBoostGyroLpf, dBoostGyroDelta));
    const float dBoostRateAcceleration = fabsf((currentRateTarget - pidState->previousRateTarget) * dT_inv);

    if (dBoostGyroAcceleration >= dBoostRateAcceleration) {
        dBoost = scaleRangef(dBoostGyroAcceleration, 0.0f, targetPidProfile->dBoostMaxAtAlleceleration, 1.0f, targetPidProfile->dBoostMax);
    } else {
        dBoost = scaleRangef(dBoostRateAcceleration, 0.0f, pidState->dBoostTargetAcceleration, 1.0f, targetPidProfile->dBoostMin);
    }

    dBoost = pt1FilterApply3(&pidState->dBoostLpf, dBoost, dT);
    return constrainf(dBoost, targetPidProfile->dBoostMin, targetPidProfile->dBoostMax);
}
#else
static float applyAutoTransitionTargetDBoost(autoTransitionTargetPidState_t *pidState, const pidProfile_t *targetPidProfile, float currentRateTarget, float dT, float dT_inv)
{
    UNUSED(pidState);
    UNUSED(targetPidProfile);
    UNUSED(currentRateTarget);
    UNUSED(dT);
    UNUSED(dT_inv);
    return 1.0f;
}
#endif

static float autoTransitionTargetDTermProcess(autoTransitionTargetPidState_t *pidState, const pidProfile_t *targetPidProfile, float currentRateTarget, float dT, float dT_inv)
{
    if (pidState->kD == 0.0f) {
        return 0.0f;
    }

    float delta = pidState->previousRateGyro - pidState->gyroRate;
    delta = autoTransitionTargetDTermLpfFilterApplyFn((filter_t *)&pidState->dtermLpfState, delta);

    return delta * (pidState->kD * dT_inv) * applyAutoTransitionTargetDBoost(pidState, targetPidProfile, currentRateTarget, dT, dT_inv);
}

static void applyAutoTransitionTargetItermLock(autoTransitionTargetPidState_t *pidState, const controlConfig_t *controlProfile, const pidProfile_t *targetPidProfile, flight_dynamics_index_t axis, const float rateTarget, const float rateError)
{
    const float maxRate = controlProfile->stabilized.rates[axis] * 10.0f;
    const float dampingFactor = attenuation(rateTarget, maxRate * targetPidProfile->fwItermLockRateLimit / 100.0f);
    const bool errorThresholdReached = fabsf(rateError) > maxRate * targetPidProfile->fwItermLockEngageThreshold / 100.0f;

    if (fabsf(rateTarget) > maxRate * FW_ITERM_LOCK_BIG_STICK) {
        pidState->attenuation.targetOverThresholdTimeMs = pidLoopNowMs;
    }

    if (!errorThresholdReached) {
        pidState->attenuation.targetOverThresholdTimeMs = 0;
    }

    pidState->attenuation.aI = MIN(dampingFactor, (errorThresholdReached && (pidLoopNowMs - pidState->attenuation.targetOverThresholdTimeMs) < targetPidProfile->fwItermLockTimeMaxMs) ? 0.0f : 1.0f);
    pidState->attenuation.aP = dampingFactor;
    pidState->attenuation.aD = dampingFactor;
}

static bool checkAutoTransitionTargetItermLimitingActive(void)
{
    return STATE(ANTI_WINDUP);
}

static void applyAutoTransitionTargetItermLimiting(autoTransitionTargetPidState_t *pidState, const bool itermLimitActive)
{
    if (itermLimitActive) {
        pidState->errorGyroIf = constrainf(pidState->errorGyroIf, -pidState->errorGyroIfLimit, pidState->errorGyroIfLimit);
    } else {
        pidState->errorGyroIfLimit = fabsf(pidState->errorGyroIf);
    }
}

static bool checkAutoTransitionTargetItermFreezingActive(const pidProfile_t *targetPidProfile, flight_dynamics_index_t axis)
{
    if (targetPidProfile->fixedWingYawItermBankFreeze != 0 &&
        axis == FD_YAW) {
        const float bankAngle = DECIDEGREES_TO_DEGREES(attitude.values.roll);
        return fabsf(bankAngle) > targetPidProfile->fixedWingYawItermBankFreeze && !(FLIGHT_MODE(AUTO_TUNE) || FLIGHT_MODE(TURN_ASSISTANT));
    }

    return false;
}

static int16_t applyAutoTransitionTargetFixedWingRateController(autoTransitionTargetPidState_t *pidState, const controlConfig_t *controlProfile, const pidProfile_t *targetPidProfile, flight_dynamics_index_t axis, const bool itermLimitActive, const bool itermFreezeActive, float dT, float dT_inv)
{
    const float rateTarget = getFlightAxisRateOverride(axis, pidState->rateTarget);
    const float rateError = rateTarget - pidState->gyroRate;

    applyAutoTransitionTargetItermLock(pidState, controlProfile, targetPidProfile, axis, rateTarget, rateError);

    const float newPTerm = autoTransitionTargetPTermProcess(pidState, axis, rateError, dT) * pidState->attenuation.aP;
    const float newDTerm = autoTransitionTargetDTermProcess(pidState, targetPidProfile, rateTarget, dT, dT_inv) * pidState->attenuation.aD;
    const float newFFTerm = rateTarget * pidState->kFF;

    if (!itermFreezeActive) {
        pidState->errorGyroIf += rateError * pidState->kI * dT * pidState->attenuation.aI;
    }

    if (axis != FD_YAW && pidState->errorGyroIf * rateTarget < 0.0f
        && fabsf(rateTarget) > controlProfile->stabilized.rates[axis] * 10.0f * FW_ITERM_LOCK_BIG_STICK) {
        pidState->errorGyroIf *= 1.0f - MIN((1.0f - pidState->attenuation.aI) * dT / FW_ITERM_LOCK_FADE_S, 1.0f);
    }

    applyAutoTransitionTargetItermLimiting(pidState, itermLimitActive);

    const uint16_t limit = 500;

    if (targetPidProfile->pidItermLimitPercent != 0) {
        const float itermLimit = limit * targetPidProfile->pidItermLimitPercent * 0.01f;
        pidState->errorGyroIf = constrainf(pidState->errorGyroIf, -itermLimit, +itermLimit);
    }

    pidState->previousRateGyro = pidState->gyroRate;
    pidState->previousRateTarget = rateTarget;

    return constrainf(newPTerm + newFFTerm + pidState->errorGyroIf + newDTerm, -limit, +limit);
}

static int16_t applyAutoTransitionTargetMulticopterRateController(autoTransitionTargetPidState_t *pidState, const pidProfile_t *targetPidProfile, flight_dynamics_index_t axis, const bool itermLimitActive, float dT, float dT_inv)
{
    const float rateTarget = getFlightAxisRateOverride(axis, pidState->rateTarget);
    const float rateError = rateTarget - pidState->gyroRate;
    const float newPTerm = autoTransitionTargetPTermProcess(pidState, axis, rateError, dT);
    const float newDTerm = autoTransitionTargetDTermProcess(pidState, targetPidProfile, rateTarget, dT, dT_inv);

    const float rateTargetDelta = rateTarget - pidState->previousRateTarget;
    const float rateTargetDeltaFiltered = pt3FilterApply(&pidState->rateTargetFilter, rateTargetDelta);
    const float newCDTerm = rateTargetDeltaFiltered * pidState->kCD;

    const uint16_t limit = 500;
    const float newOutput = newPTerm + newDTerm + pidState->errorGyroIf + newCDTerm;
    const float newOutputLimited = constrainf(newOutput, -limit, +limit);

    /*
     * Keep this preview independent from the active controller state. Reusing
     * the global I-term relax filters here would make target-profile preview
     * change the current-profile controller history during transition.
     */
    pidState->errorGyroIf += (rateError * pidState->kI * antiWindupScaler * dT)
                             + ((newOutputLimited - newOutput) * pidState->kT * antiWindupScaler * dT);

    if (targetPidProfile->pidItermLimitPercent != 0) {
        const float itermLimit = limit * targetPidProfile->pidItermLimitPercent * 0.01f;
        pidState->errorGyroIf = constrainf(pidState->errorGyroIf, -itermLimit, +itermLimit);
    }

    applyAutoTransitionTargetItermLimiting(pidState, itermLimitActive);

    pidState->previousRateTarget = rateTarget;
    pidState->previousRateGyro = pidState->gyroRate;

    return newOutputLimited;
}

static void NOINLINE updateAutoTransitionTargetAxisPID(float dT)
{
    if (!pidFiltersConfigured || !isAutoTransitionTargetPidActive()) {
        // The preview state is large. Clear it once when preview ownership
        // ends instead of writing the whole buffer on every inactive PID loop.
        if (autoTransitionTargetControlProfileIndex >= 0) {
            resetAutoTransitionTargetPidState();
        }
        return;
    }

    const uint8_t profileIndex = getAutoTransitionTargetControlProfileIndex();
    const controlConfig_t *controlProfile = getAutoTransitionTargetControlProfile(profileIndex);
    const pidProfile_t *targetPidProfile = getAutoTransitionTargetPidProfile(profileIndex);
    const bool targetIsFixedWing = isAutoTransitionTargetFixedWing();

    if (autoTransitionTargetControlProfileIndex != profileIndex ||
        autoTransitionTargetFixedWing != targetIsFixedWing) {
        initAutoTransitionTargetPidState(profileIndex, controlProfile, targetPidProfile, targetIsFixedWing);
    }

    updateAutoTransitionTargetPIDCoefficients(controlProfile, targetPidProfile, targetIsFixedWing);
    updateAutoTransitionTargetRateTargets(controlProfile, targetPidProfile, targetIsFixedWing, dT);

    const float dT_inv = 1.0f / dT;
    const bool itermLimitActive = checkAutoTransitionTargetItermLimitingActive();

    for (uint8_t axis = FD_ROLL; axis <= FD_YAW; axis++) {
        autoTransitionTargetPidState[axis].gyroRate = gyro.gyroADCf[axis];

#ifdef USE_SMITH_PREDICTOR
        autoTransitionTargetPidState[axis].gyroRate = applySmithPredictor(axis, &autoTransitionTargetPidState[axis].smithPredictor, autoTransitionTargetPidState[axis].gyroRate);
#endif

        if (targetIsFixedWing) {
            const bool itermFreezeActive = checkAutoTransitionTargetItermFreezingActive(targetPidProfile, axis);
            autoTransitionTargetAxisPID[axis] = applyAutoTransitionTargetFixedWingRateController(&autoTransitionTargetPidState[axis], controlProfile, targetPidProfile, axis, itermLimitActive, itermFreezeActive, dT, dT_inv);
        } else {
            autoTransitionTargetAxisPID[axis] = applyAutoTransitionTargetMulticopterRateController(&autoTransitionTargetPidState[axis], targetPidProfile, axis, itermLimitActive, dT, dT_inv);
        }
    }
}

int16_t NOINLINE getAutoTransitionTargetAxisPID(flight_dynamics_index_t axis)
{
    if (!isAutoTransitionTargetPidActive()) {
        return 0;
    }

    return autoTransitionTargetAxisPID[axis];
}

int16_t getAutoTransitionTargetStabilizedInput(flight_dynamics_index_t axis)
{
    if (!(isMixerTransitionMixing &&
          mixerATIsActive() &&
          mixerProfileAT.direction != MIXERAT_DIRECTION_NONE)) {
        return 0;
    }

    const float scale = currentMixerConfig.vtolTransitionDynamicMixer ? mixerATGetFwAuthorityScale() : 1.0f;

    if (mixerProfileAT.direction == MIXERAT_DIRECTION_TO_FW) {
        if (FLIGHT_MODE(MANUAL_MODE)) {
            return lrintf(rcCommand[axis] * scale);
        }

        return lrintf(autoTransitionTargetAxisPID[axis] * scale);
    }

    // FW->MC does not preview multirotor lift stabilisation through these
    // inputs. Returning current FW axisPID here would incorrectly feed fixed-
    // wing controller output into rules that users may expect to represent MC
    // takeover.
    return 0;
}
#endif

static float FAST_CODE pidRcCommandToAngle(int16_t stick, int16_t maxInclination)
{
    stick = constrain(stick, -500, 500);
    return scaleRangef((float) stick, -500.0f, 500.0f, (float) -maxInclination, (float) maxInclination);
}

int16_t pidAngleToRcCommand(float angleDeciDegrees, int16_t maxInclination)
{
    angleDeciDegrees = constrainf(angleDeciDegrees, (float) -maxInclination, (float) maxInclination);
    return scaleRangef((float) angleDeciDegrees, (float) -maxInclination, (float) maxInclination, -500.0f, 500.0f);
}

/*
Map stick positions to desired rotatrion rate in given axis.
Rotation rate in dps at full stick deflection is defined by axis rate measured in dps/10
Rate 20 means 200dps at full stick deflection
*/
float pidRateToRcCommand(float rateDPS, uint8_t rate)
{
    const float maxRateDPS = rate * 10.0f;
    return scaleRangef(rateDPS, -maxRateDPS, maxRateDPS, -500.0f, 500.0f);
}

float FAST_CODE pidRcCommandToRate(int16_t stick, uint8_t rate)
{
    const float maxRateDPS = rate * 10.0f;
    return scaleRangef((float) stick, -500.0f, 500.0f, -maxRateDPS, maxRateDPS);
}

static float calculateFixedWingAirspeedTPAFactor(void){
    const float airspeed = constrainf(getAirspeedEstimate(), 100.0f, 20000.0f); // cm/s, clamped to 3.6-720 km/h
    const float referenceAirspeed = pidProfile()->fixedWingReferenceAirspeed; // in cm/s
    float tpaFactor= powf_approx(referenceAirspeed/airspeed, currentControlProfile->throttle.apa_pow/100.0f);
    tpaFactor= constrainf(tpaFactor, 0.3f, 2.0f);
    return tpaFactor;
}

// Calculate I-term scaling factor (less aggressive than P/D/FF)
static float calculateFixedWingAirspeedITermFactor(void){
    const float airspeed = constrainf(getAirspeedEstimate(), 100.0f, 20000.0f); // cm/s, clamped to 3.6-720 km/h
    const float referenceAirspeed = pidProfile()->fixedWingReferenceAirspeed; // in cm/s
    const float apa_pow = currentControlProfile->throttle.apa_pow;

    if (apa_pow <= 100.0f) {
        return 1.0f;
    }

    float iTermFactor = powf_approx(referenceAirspeed/airspeed, (apa_pow/100.0f) - 1.0f);
    iTermFactor = constrainf(iTermFactor, 0.3f, 1.5f);
    return iTermFactor;
}

static int16_t tpaPitchThrottleAdjustment(void)
{
    /* Applies correction to throttle input for throttle based tpa to compensate for speed decrease in climb or increase during descent.
     * +ve correction during descent, -ve correction during climb.
     * e.g. +ve correction during descent increases tpa throttle input attenuating PIDS for increased speed during descent */

    const uint8_t tpaPitchCompensationValue = currentControlProfile->throttle.tpa_pitch_compensation;
    int16_t tpaThrottleAdjustment = 0;

    if (tpaPitchCompensationValue) {
        tpaThrottleAdjustment = constrain(tpaPitchCompensationValue * RADIANS_TO_DEGREES(-HeadVecEFFiltered.z), -PWM_RANGE_MIN, PWM_RANGE_MIN);
    }

    return tpaThrottleAdjustment;
}

static void resetFixedWingTpaFilterToThrottle(uint16_t throttle)
{
    if (currentControlProfile->throttle.fixedWingTauMs > 0) {
        const uint16_t throttleIdleValue = getThrottleIdleValue();
        pt1FilterReset(&fixedWingTpaFilter, constrain(throttle + tpaPitchThrottleAdjustment(), throttleIdleValue + 1, getMaxThrottle()));
    }
}

static float calculateFixedWingTPAFactor(uint16_t throttle)
{
    const uint8_t dynamicPID = currentControlProfile->throttle.dynPID;
    const uint16_t tpaBreakpoint = currentControlProfile->throttle.tpa_breakpoint;
    const uint16_t throttleIdleValue = getThrottleIdleValue();
    float tpaFactor = 1.0f;

    // tpa_rate is amount of curve TPA applied to PIDs
    // tpa_breakpoint for fixed wing is cruise throttle value (value at which PIDs were tuned)
    if (ARMING_FLAG(ARMED) && !FLIGHT_MODE(AUTO_TUNE) && dynamicPID && tpaBreakpoint > throttleIdleValue) {
        // throttleIdleValue + 1 to avoid div zero
        uint16_t pitchThrottleSpeedFactor = constrain(throttle + tpaPitchThrottleAdjustment(), throttleIdleValue + 1, getMaxThrottle());

        if (currentControlProfile->throttle.fixedWingTauMs) {
            pitchThrottleSpeedFactor = pt1FilterApply(&fixedWingTpaFilter, pitchThrottleSpeedFactor);
        }

        // Calculate TPA according to throttle with compensation for pitch attitude
        tpaFactor = 0.5f + 0.5f * ((tpaBreakpoint - throttleIdleValue) / (float)(pitchThrottleSpeedFactor - throttleIdleValue));

        // Attenuate TPA curve according to configured amount
        tpaFactor = 1.0f + (tpaFactor - 1.0f) * (0.01f * dynamicPID);
        tpaFactor = constrainf(tpaFactor, 0.3f, 2.0f);
    }

    return tpaFactor;
}

static float calculateMultirotorTPAFactor(uint16_t throttle)
{
    const uint8_t dynamicPID = constrain(currentControlProfile->throttle.dynPID, 0, 100);
    const uint16_t tpaBreakpoint = currentControlProfile->throttle.tpa_breakpoint;
    float tpaFactor = 1.0f;

    // TPA should be updated only when TPA is actually set
    if (dynamicPID && throttle > tpaBreakpoint) {
        tpaFactor = 0.01f * (100.0f - (dynamicPID * (throttle - tpaBreakpoint) / (float)(getMaxThrottle() - tpaBreakpoint)));
    }

    return tpaFactor;
}

void schedulePidGainsUpdate(void)
{
    pidGainsUpdateRequired = true;
}

void updatePIDCoefficients(void)
{
    STATIC_FASTRAM float tpaFactorprev=-1.0f;
    STATIC_FASTRAM float iTermFactorprev=-1.0f;

#ifdef USE_ANTIGRAVITY
    if (usedPidControllerType == PID_TYPE_PID) {
        antigravityThrottleHpf = rcCommand[THROTTLE] - pt1FilterApply(&antigravityThrottleLpf, rcCommand[THROTTLE]);
        iTermAntigravityGain = scaleRangef(fabsf(antigravityThrottleHpf) * antigravityAccelerator, 0.0f, 1000.0f, 1.0f, antigravityGain);
    }
#endif

    /*
     * Compute stick position in range of [-1.0f : 1.0f] without deadband and expo
     */
    for (int axis = 0; axis < 3; axis++) {
        pidState[axis].stickPosition = constrain(rxGetChannelValue(axis) - PWM_RANGE_MIDDLE, -500, 500) / 500.0f;
    }

    STATIC_FASTRAM bool fixedWingApaActivePrev = false;

    float tpaFactor = 1.0f;
    float iTermFactor = 1.0f;  // Separate factor for I-term scaling
    if (usedPidControllerType == PID_TYPE_PIFF) { // Fixed wing TPA calculation
        if (currentControlProfile->throttle.apa_pow > 0 && pitotIsValidForAirspeed(false)) {
            tpaFactor = calculateFixedWingAirspeedTPAFactor();
            iTermFactor = calculateFixedWingAirspeedITermFactor();  // Less aggressive I-term scaling
            fixedWingApaActivePrev = true;
        } else {
            // The throttle TPA filter is not fed while APA is active, so restart it from the current throttle
            if (fixedWingApaActivePrev) {
                resetFixedWingTpaFilterToThrottle(rcCommand[THROTTLE]);
                fixedWingApaActivePrev = false;
            }
            tpaFactor = calculateFixedWingTPAFactor(rcCommand[THROTTLE]);
            iTermFactor = tpaFactor;  // Use same factor for throttle-based TPA
        }
    } else {
        tpaFactor = calculateMultirotorTPAFactor(rcCommand[THROTTLE]);
        iTermFactor = tpaFactor;  // Multirotor uses same factor
    }

    if (tpaFactor != tpaFactorprev || iTermFactor != iTermFactorprev) {
        pidGainsUpdateRequired = true;
    }
    tpaFactorprev = tpaFactor;
    iTermFactorprev = iTermFactor;

    // If nothing changed - don't waste time recalculating coefficients
    if (!pidGainsUpdateRequired) {
        return;
    }

    // PID coefficients can be update only with THROTTLE and TPA or inflight PID adjustments
    //TODO: Next step would be to update those only at THROTTLE or inflight adjustments change
    for (int axis = 0; axis < 3; axis++) {
        if (usedPidControllerType == PID_TYPE_PIFF) {
            // Airplanes - scale PIDs according to TPA (I-term scaled less aggressively)
            pidState[axis].kP  = pidBank()->pid[axis].P / FP_PID_RATE_P_MULTIPLIER  * tpaFactor;
            pidState[axis].kI  = pidBank()->pid[axis].I / FP_PID_RATE_I_MULTIPLIER  * iTermFactor;  // Less aggressive scaling
            pidState[axis].kD  = pidBank()->pid[axis].D / FP_PID_RATE_D_MULTIPLIER * tpaFactor;
            pidState[axis].kFF = pidBank()->pid[axis].FF / FP_PID_RATE_FF_MULTIPLIER * tpaFactor;
            pidState[axis].kCD = 0.0f;
            pidState[axis].kT  = 0.0f;
        }
        else {
            const float axisTPA = (axis == FD_YAW && (!currentControlProfile->throttle.dynPID_on_YAW)) ? 1.0f : tpaFactor;
            pidState[axis].kP  = pidBank()->pid[axis].P / FP_PID_RATE_P_MULTIPLIER * axisTPA;
            pidState[axis].kI  = pidBank()->pid[axis].I / FP_PID_RATE_I_MULTIPLIER;
            pidState[axis].kD  = pidBank()->pid[axis].D / FP_PID_RATE_D_MULTIPLIER * axisTPA;
            pidState[axis].kCD = (pidBank()->pid[axis].FF / FP_PID_RATE_D_FF_MULTIPLIER * axisTPA) / (getLooptime() * 0.000001f);
            pidState[axis].kFF = 0.0f;

            // Tracking anti-windup requires P/I/D to be all defined which is only true for MC
            if ((pidBank()->pid[axis].P != 0) && (pidBank()->pid[axis].I != 0) && (usedPidControllerType == PID_TYPE_PID)) {
                pidState[axis].kT = 2.0f / ((pidState[axis].kP / pidState[axis].kI) + (pidState[axis].kD / pidState[axis].kP));
            } else {
                pidState[axis].kT = 0;
            }
        }
    }

    pidGainsUpdateRequired = false;
}

static float calcHorizonRateMagnitude(void)
{
    // Figure out the raw stick positions
    const int32_t stickPosAil = ABS(getRcStickDeflection(FD_ROLL));
    const int32_t stickPosEle = ABS(getRcStickDeflection(FD_PITCH));
    const float mostDeflectedStickPos = constrain(MAX(stickPosAil, stickPosEle), 0, 500) / 500.0f;
    const float modeTransitionStickPos = constrain(pidBank()->pid[PID_LEVEL].D, 0, 100) / 100.0f;

    float horizonRateMagnitude;

    // Calculate transition point according to stick deflection
    if (mostDeflectedStickPos <= modeTransitionStickPos) {
        horizonRateMagnitude = mostDeflectedStickPos / modeTransitionStickPos;
    }
    else {
        horizonRateMagnitude = 1.0f;
    }

    return horizonRateMagnitude;
}

/* ANGLE freefloat deadband (degs).Angle error only starts to increase if atttiude outside deadband. */
int16_t angleFreefloatDeadband(int16_t deadband, flight_dynamics_index_t axis)
{
    int16_t levelDatum = axis == FD_PITCH ? attitude.raw[axis] + DEGREES_TO_DECIDEGREES(fixedWingLevelTrim) : attitude.raw[axis];
    if (ABS(levelDatum) > deadband) {
        return levelDatum > 0 ? deadband - levelDatum : -(levelDatum + deadband);
    } else {
        return 0;
    }
}

static float computePidLevelTarget(flight_dynamics_index_t axis) {
    // This is ROLL/PITCH, run ANGLE/HORIZON controllers

    // Limit max bank angle for multirotor during Nav mode Angle controlled position adjustment
    uint16_t maxBankAngle = STATE(MULTIROTOR) && navConfig()->general.flags.user_control_mode == NAV_GPS_ATTI && isAdjustingPosition() ?
                            DEGREES_TO_DECIDEGREES(navConfig()->mc.max_bank_angle) : pidProfile()->max_angle_inclination[axis];

#ifdef USE_PROGRAMMING_FRAMEWORK
    float angleTarget = pidRcCommandToAngle(getRcCommandOverride(rcCommand, axis), maxBankAngle);
#else
    float angleTarget = pidRcCommandToAngle(rcCommand[axis], maxBankAngle);
#endif

    if (STATE(AIRPLANE)) {
        // Automatically pitch down if the throttle is manually controlled and reduced below cruise throttle
#ifdef USE_FW_AUTOLAND
        if (axis == FD_PITCH && FLIGHT_MODE(ANGLE_MODE) && !navigationIsControllingThrottle() && !FLIGHT_MODE(NAV_FW_AUTOLAND)) {
#else
        if (axis == FD_PITCH && FLIGHT_MODE(ANGLE_MODE) && !navigationIsControllingThrottle()) {
#endif
            angleTarget += scaleRange(MAX(0, currentBatteryProfile->nav.fw.cruise_throttle - rcCommand[THROTTLE]), 0, currentBatteryProfile->nav.fw.cruise_throttle - PWM_RANGE_MIN, 0, navConfig()->fw.minThrottleDownPitchAngle);
        }

        //PITCH trim applied by a AutoLevel flight mode and manual pitch trimming
        if (axis == FD_PITCH) {
            DEBUG_SET(DEBUG_AUTOLEVEL, 0, angleTarget * 10);
            DEBUG_SET(DEBUG_AUTOLEVEL, 1, fixedWingLevelTrim * 10);
            DEBUG_SET(DEBUG_AUTOLEVEL, 2, getEstimatedActualVelocity(Z));

            /*
             * fixedWingLevelTrim has opposite sign to rcCommand.
             * Positive rcCommand means nose should point downwards
             * Negative rcCommand mean nose should point upwards
             * This is counter intuitive and a natural way suggests that + should mean UP
             * This is why fixedWingLevelTrim has opposite sign to rcCommand
             * Positive fixedWingLevelTrim means nose should point upwards
             * Negative fixedWingLevelTrim means nose should point downwards
             */
            angleTarget -= DEGREES_TO_DECIDEGREES(fixedWingLevelTrim);
            DEBUG_SET(DEBUG_AUTOLEVEL, 3, angleTarget * 10);
        }
    }

    return angleTarget;
}

static void pidLevel(const float angleTarget, pidState_t *pidState, flight_dynamics_index_t axis, float horizonRateMagnitude, float dT)
{
    float angleErrorDeg = DECIDEGREES_TO_DEGREES(angleTarget - attitude.raw[axis]);

    // Soaring mode deadband inactive if pitch/roll stick not centered to allow RC stick adjustment
    if (FLIGHT_MODE(SOARING_MODE) && axis == FD_PITCH && calculateRollPitchCenterStatus() == CENTERED) {
        angleErrorDeg = DECIDEGREES_TO_DEGREES((float)angleFreefloatDeadband(DEGREES_TO_DECIDEGREES(navConfig()->fw.soaring_pitch_deadband), FD_PITCH));
        if (!angleErrorDeg) {
            pidState->errorGyroIf = 0.0f;
            pidState->errorGyroIfLimit = 0.0f;
        }
    }

    float angleRateTarget = constrainf(angleErrorDeg * (pidBank()->pid[PID_LEVEL].P * FP_PID_LEVEL_P_MULTIPLIER), -currentControlProfile->stabilized.rates[axis] * 10.0f, currentControlProfile->stabilized.rates[axis] * 10.0f);

    // Apply simple LPF to angleRateTarget to make response less jerky
    // Ideas behind this:
    //  1) Attitude is updated at gyro rate, rateTarget for ANGLE mode is calculated from attitude
    //  2) If this rateTarget is passed directly into gyro-base PID controller this effectively doubles the rateError.
    //     D-term that is calculated from error tend to amplify this even more. Moreover, this tend to respond to every
    //     slightest change in attitude making self-leveling jittery
    //  3) Lowering LEVEL P can make the effects of (2) less visible, but this also slows down self-leveling.
    //  4) Human pilot response to attitude change in RATE mode is fairly slow and smooth, human pilot doesn't
    //     compensate for each slightest change
    //  5) (2) and (4) lead to a simple idea of adding a low-pass filter on rateTarget for ANGLE mode damping
    //     response to rapid attitude changes and smoothing out self-leveling reaction
    if (pidBank()->pid[PID_LEVEL].I) {
        // I8[PIDLEVEL] is filter cutoff frequency (Hz). Practical values of filtering frequency is 5-10 Hz
        angleRateTarget = pt1FilterApply3(&pidState->angleFilterState, angleRateTarget, dT);
    }

    // P[LEVEL] defines self-leveling strength (both for ANGLE and HORIZON modes)
    if (FLIGHT_MODE(HORIZON_MODE)) {
        pidState->rateTarget = (1.0f - horizonRateMagnitude) * angleRateTarget + horizonRateMagnitude * pidState->rateTarget;
    } else {
        pidState->rateTarget = angleRateTarget;
    }
}

/* Apply angular acceleration limit to rate target to limit extreme stick inputs to respect physical capabilities of the machine */
static void FAST_CODE pidApplySetpointRateLimiting(pidState_t *pidState, flight_dynamics_index_t axis, float dT)
{
    const uint32_t axisAccelLimit = (axis == FD_YAW) ? pidProfile()->axisAccelerationLimitYaw : pidProfile()->axisAccelerationLimitRollPitch;

    if (axisAccelLimit > AXIS_ACCEL_MIN_LIMIT) {
        pidState->rateTarget = rateLimitFilterApply4(&pidState->axisAccelFilter, pidState->rateTarget, (float)axisAccelLimit, dT);
    }
}

static float FAST_CODE pTermProcess(pidState_t *pidState, float rateError, float dT) {
    float newPTerm = rateError * pidState->kP;

    return pidState->ptermFilterApplyFn(&pidState->ptermLpfState, newPTerm, dT);
}

#ifdef USE_D_BOOST
static float FAST_CODE applyDBoost(pidState_t *pidState, float currentRateTarget, float dT, float dT_inv) {

    float dBoost = 1.0f;

    const float dBoostGyroDelta = (pidState->gyroRate - pidState->previousRateGyro) * dT_inv;
    const float dBoostGyroAcceleration = fabsf(biquadFilterApply(&pidState->dBoostGyroLpf, dBoostGyroDelta));
    const float dBoostRateAcceleration = fabsf((currentRateTarget - pidState->previousRateTarget) * dT_inv);

    if (dBoostGyroAcceleration >= dBoostRateAcceleration) {
        //Gyro is accelerating faster than setpoint, we want to smooth out
        dBoost = scaleRangef(dBoostGyroAcceleration, 0.0f, dBoostMaxAtAlleceleration, 1.0f, dBoostMax);
    } else {
        //Setpoint is accelerating, we want to boost response
        dBoost = scaleRangef(dBoostRateAcceleration, 0.0f, pidState->dBoostTargetAcceleration, 1.0f, dBoostMin);
    }

    dBoost = pt1FilterApply3(&pidState->dBoostLpf, dBoost, dT);
    dBoost = constrainf(dBoost, dBoostMin, dBoostMax);

    return dBoost;
}
#else
static float applyDBoost(pidState_t *pidState, float dT) {
    UNUSED(pidState);
    UNUSED(dT);
    return 1.0f;
}
#endif

static float FAST_CODE dTermProcess(pidState_t *pidState, float currentRateTarget, float dT, float dT_inv) {
    // Calculate new D-term
    float newDTerm = 0;
    if (pidState->kD != 0) {
        float delta;
        if (dtermLpf2Hz > 0) {
            // Filter gyro before differentiation so D-term does not amplify high-frequency noise.
            const float filteredGyro = pt1FilterApply(&pidState->dtermLpf2State, pidState->gyroRate);
            delta = pidState->previousFilteredGyroRate - filteredGyro;
            pidState->previousFilteredGyroRate = filteredGyro;
        } else {
            delta = pidState->previousRateGyro - pidState->gyroRate;
        }

        delta = dTermLpfFilterApplyFn((filter_t *) &pidState->dtermLpfState, delta);

        newDTerm = delta * (pidState->kD * dT_inv) * applyDBoost(pidState, currentRateTarget, dT, dT_inv);
    }
    return(newDTerm);
}

static void FAST_CODE applyItermLimiting(pidState_t *pidState) {
    if (pidState->itermLimitActive) {
        pidState->errorGyroIf = constrainf(pidState->errorGyroIf, -pidState->errorGyroIfLimit, pidState->errorGyroIfLimit);
    } else
    {
        pidState->errorGyroIfLimit = fabsf(pidState->errorGyroIf);
    }
}

static void nullRateController(pidState_t *pidState, float dT, float dT_inv) {
    UNUSED(pidState);
    UNUSED(dT);
    UNUSED(dT_inv);
}


/**
 * ITerm Lock is a mechanism that minimizes the effect of bounceback after a rapid stick input has ended
 * It is based on the idea, that during a high stick input stabilization (P, I and D) can be damped as craft's
 * behavior is driven by FF term.
 * On top of that, after stick is relased, it also locks Iterm to prevent it from accumulating error and unloading it after
 */
static void iTermLockApply(pidState_t *pidState, const float rateTarget, const float rateError) {
    const float maxRate = currentControlProfile->stabilized.rates[pidState->axis] * 10.0f;

    //Compute damping factor based on rate target and max rate scaled by fw_iterm_lock_rate_threshold
    const float dampingFactor = attenuation(rateTarget, maxRate * pidProfile()->fwItermLockRateLimit / 100.0f);

    //Check if error rate is above threshold. With default values, this is above 10% of max rate
    const bool errorThresholdReached = fabsf(rateError) > maxRate * pidProfile()->fwItermLockEngageThreshold / 100.0f;

    //When abs of rate target is above 20% of max rate, we start tracking time
    if (fabsf(rateTarget) > maxRate * FW_ITERM_LOCK_BIG_STICK) {
        pidState->attenuation.targetOverThresholdTimeMs = pidLoopNowMs;
    }

    //If error is below threshold, we no longer track time for lock mechanism
    if (!errorThresholdReached) {
        pidState->attenuation.targetOverThresholdTimeMs = 0;
    }

    /**
     * Iterm attenuation is a lower value of:
     * - dampingFactor
     * - for 500ms (fw_iterm_lock_time_max_ms) force 0 if error is above threshold
     */
    pidState->attenuation.aI = MIN(dampingFactor, (errorThresholdReached && (pidLoopNowMs - pidState->attenuation.targetOverThresholdTimeMs) < pidProfile()->fwItermLockTimeMaxMs) ? 0.0f : 1.0f);

    //P & D damping factors are always the same and based on current damping factor
    pidState->attenuation.aP = dampingFactor;
    pidState->attenuation.aD = dampingFactor;
}

static void NOINLINE pidApplyFixedWingRateController(pidState_t *pidState, float dT, float dT_inv)
{
    const float rateTarget = getFlightAxisRateOverride(pidState->axis, pidState->rateTarget);

    const float rateError = rateTarget - pidState->gyroRate;

    iTermLockApply(pidState, rateTarget, rateError);

    const float newPTerm = pTermProcess(pidState, rateError, dT) * pidState->attenuation.aP;
    const float newDTerm = dTermProcess(pidState, rateTarget, dT, dT_inv) * pidState->attenuation.aD;
    const float newFFTerm = rateTarget * pidState->kFF;

    /*
     * Integral should be updated only if axis Iterm is not frozen
     */
    if (!pidState->itermFreezeActive) {
        pidState->errorGyroIf += rateError * pidState->kI * dT * pidState->attenuation.aI;
    }

    // The lock holds the I-term at whatever it had when the stick went out. Built in a motion the pilot did not ask
    // for, it can stand against the stick and eat the feed-forward that is left: then it fades while the stick is out.
    // Only for the inputs the lock counts as big, so a small correction keeps the trim, and not on yaw, whose rate
    // target in a banked turn is the turn's and its I-term the rudder trim
    if (pidState->axis != FD_YAW && pidState->errorGyroIf * rateTarget < 0.0f
        && fabsf(rateTarget) > currentControlProfile->stabilized.rates[pidState->axis] * 10.0f * FW_ITERM_LOCK_BIG_STICK) {
        pidState->errorGyroIf *= 1.0f - MIN((1.0f - pidState->attenuation.aI) * dT / FW_ITERM_LOCK_FADE_S, 1.0f);
    }

    applyItermLimiting(pidState);

    const uint16_t limit = pidState->pidSumLimit;

    if (pidProfile()->pidItermLimitPercent != 0){
        float itermLimit = limit * pidProfile()->pidItermLimitPercent * 0.01f;
        pidState->errorGyroIf = constrainf(pidState->errorGyroIf, -itermLimit, +itermLimit);
    }

    axisPID[pidState->axis] = constrainf(newPTerm + newFFTerm + pidState->errorGyroIf + newDTerm, -limit, +limit);

    if (FLIGHT_MODE(SOARING_MODE) && pidState->axis == FD_PITCH && calculateRollPitchCenterStatus() == CENTERED) {
        if (!angleFreefloatDeadband(DEGREES_TO_DECIDEGREES(navConfig()->fw.soaring_pitch_deadband), FD_PITCH)) {
            axisPID[FD_PITCH] = 0;  // center pitch servo if pitch attitude within soaring mode deadband
        }
    }

#ifdef USE_AUTOTUNE_FIXED_WING
    if (FLIGHT_MODE(AUTO_TUNE) && !FLIGHT_MODE(MANUAL_MODE)) {
        autotuneFixedWingUpdate(pidState->axis, rateTarget, pidState->gyroRate, constrainf(newPTerm + newFFTerm, -limit, +limit));
    }
#endif

#ifdef USE_BLACKBOX
    axisPID_P[pidState->axis] = newPTerm;
    axisPID_I[pidState->axis] = pidState->errorGyroIf;
    axisPID_D[pidState->axis] = newDTerm;
    axisPID_F[pidState->axis] = newFFTerm;
    axisPID_Setpoint[pidState->axis] = rateTarget;
#endif

    pidState->previousRateGyro = pidState->gyroRate;

}

static float FAST_CODE applyItermRelax(const int axis, float currentPidSetpoint, float itermErrorRate)
{
    if (itermRelax) {
        if (axis < FD_YAW || itermRelax == ITERM_RELAX_RPY) {

            const float setpointLpf = pt1FilterApply(&windupLpf[axis], currentPidSetpoint);
            const float setpointHpf = fabsf(currentPidSetpoint - setpointLpf);

            const float itermRelaxFactor = MAX(0, 1 - setpointHpf / MC_ITERM_RELAX_SETPOINT_THRESHOLD);
            return itermErrorRate * itermRelaxFactor;
        }
    }

    return itermErrorRate;
}

static void FAST_CODE NOINLINE applyMulticopterRateOutput(pidState_t *pidState, float rateTarget, float newDTerm, float dT)
{
    const float rateError = rateTarget - pidState->gyroRate;
    const float newPTerm = pTermProcess(pidState, rateError, dT);

    const float rateTargetDelta = rateTarget - pidState->previousRateTarget;
    const float rateTargetDeltaFiltered = pt3FilterApply(&pidState->rateTargetFilter, rateTargetDelta);

    /*
     * Compute Control Derivative
     */
    const float newCDTerm = rateTargetDeltaFiltered * pidState->kCD;

    const uint16_t limit = pidState->pidSumLimit;

    const float newOutput = newPTerm + newDTerm + pidState->errorGyroIf + newCDTerm;
    const float newOutputLimited = constrainf(newOutput, -limit, +limit);

    float itermErrorRate = applyItermRelax(pidState->axis, rateTarget, rateError);

#ifdef USE_ANTIGRAVITY
    itermErrorRate *= iTermAntigravityGain;
#endif

    pidState->errorGyroIf += (itermErrorRate * pidState->kI * antiWindupScaler * dT)
                             + ((newOutputLimited - newOutput) * pidState->kT * antiWindupScaler * dT);

    if (pidProfile()->pidItermLimitPercent != 0){
        float itermLimit = limit * pidProfile()->pidItermLimitPercent * 0.01f;
        pidState->errorGyroIf = constrainf(pidState->errorGyroIf, -itermLimit, +itermLimit);
    }


    // Don't grow I-term if motors are at their limit
    applyItermLimiting(pidState);

    axisPID[pidState->axis] = newOutputLimited;

#ifdef USE_BLACKBOX
    axisPID_P[pidState->axis] = newPTerm;
    axisPID_I[pidState->axis] = pidState->errorGyroIf;
    axisPID_D[pidState->axis] = newDTerm;
    axisPID_F[pidState->axis] = newCDTerm;
    axisPID_Setpoint[pidState->axis] = rateTarget;
#endif

    pidState->previousRateTarget = rateTarget;
    pidState->previousRateGyro = pidState->gyroRate;
}

static void FAST_CODE pidApplyMulticopterRateController(pidState_t *pidState, float dT, float dT_inv)
{
    const float rateTarget = getFlightAxisRateOverride(pidState->axis, pidState->rateTarget);
    const float dTerm = dTermProcess(pidState, rateTarget, dT, dT_inv);
    applyMulticopterRateOutput(pidState, rateTarget, dTerm, dT);
}

void updateHeadingHoldTarget(int16_t heading)
{
    headingHoldTarget = heading;
}

void resetHeadingHoldTarget(int16_t heading)
{
    updateHeadingHoldTarget(heading);
    pt1FilterReset(&headingHoldRateFilter, 0.0f);
}

int16_t getHeadingHoldTarget(void) {
    return headingHoldTarget;
}

static uint8_t getHeadingHoldState(void)
{
    // Don't apply heading hold if overall tilt is greater than maximum angle inclination
    if (calculateCosTiltAngle() < headingHoldCosZLimit) {
        return HEADING_HOLD_DISABLED;
    }

    int navHeadingState = navigationGetHeadingControlState();
    // NAV will prevent MAG_MODE from activating, but require heading control
    if (navHeadingState != NAV_HEADING_CONTROL_NONE) {
        // Apply maghold only if heading control is in auto mode
        if (navHeadingState == NAV_HEADING_CONTROL_AUTO) {
            return HEADING_HOLD_ENABLED;
        }
    }
    else if (ABS(rcCommand[YAW]) == 0 && FLIGHT_MODE(HEADING_MODE)) {
        return HEADING_HOLD_ENABLED;
    }

    return HEADING_HOLD_UPDATE_HEADING;
}

/*
 * HEADING_HOLD P Controller returns desired rotation rate in dps to be fed to Rate controller
 */
float pidHeadingHold(float dT)
{
    float headingHoldRate;

    /* Convert absolute error into relative to current heading */
    int16_t error = DECIDEGREES_TO_DEGREES(attitude.values.yaw) - headingHoldTarget;

    /* Convert absolute error into relative to current heading */
    if (error > 180) {
        error -= 360;
    } else if (error < -180) {
        error += 360;
    }

    /*
        New MAG_HOLD controller work slightly different that previous one.
        Old one mapped error to rotation speed in following way:
            - on rate 0 it gave about 0.5dps for each degree of error
            - error 0 = rotation speed of 0dps
            - error 180 = rotation speed of 96 degrees per second
            - output
            - that gives about 2 seconds to correct any error, no matter how big. Of course, usually more because of inertia.
        That was making him quite "soft" for small changes and rapid for big ones that started to appear
        when INAV introduced real RTH and WAYPOINT that might require rapid heading changes.

        New approach uses modified principle:
            - manual yaw rate is not used. MAG_HOLD is decoupled from manual input settings
            - instead, mag_hold_rate_limit is used. It defines max rotation speed in dps that MAG_HOLD controller can require from RateController
            - computed rotation speed is capped at -mag_hold_rate_limit and mag_hold_rate_limit
            - Default mag_hold_rate_limit = 40dps and default MAG_HOLD P-gain is 40
            - With those values, maximum rotation speed will be required from Rate Controller when error is greater that 30 degrees
            - For smaller error, required rate will be proportional.
            - It uses LPF filter set at 2Hz to additionally smoothen out any rapid changes
            - That makes correction of smaller errors stronger, and those of big errors softer

        This make looks as very slow rotation rate, but please remember this is automatic mode.
        Manual override with YAW input when MAG_HOLD is enabled will still use "manual" rates, not MAG_HOLD rates.
        Highest possible correction is 180 degrees and it will take more less 4.5 seconds. It is even more than sufficient
        to run RTH or WAYPOINT missions. My favourite rate range here is 20dps - 30dps that gives nice and smooth turns.

        Correction for small errors is much faster now. For example, old contrioller for 2deg errors required 1dps (correction in 2 seconds).
        New controller for 2deg error requires 2,6dps. 4dps for 3deg and so on up until mag_hold_rate_limit is reached.
    */

    headingHoldRate = error * pidBank()->pid[PID_HEADING].P / 30.0f;
    headingHoldRate = constrainf(headingHoldRate, -pidProfile()->heading_hold_rate_limit, pidProfile()->heading_hold_rate_limit);
    headingHoldRate = pt1FilterApply3(&headingHoldRateFilter, headingHoldRate, dT);

    return headingHoldRate;
}

/*
 * TURN ASSISTANT mode is an assisted mode to do a Yaw rotation on a ground plane, allowing one-stick turn in RATE more
 * and keeping ROLL and PITCH attitude though the turn.
 */
static void NOINLINE pidTurnAssistant(pidState_t *pidState, float bankAngleTarget, float pitchAngleTarget)
{
    fpVector3_t targetRates;
    targetRates.x = 0.0f;
    targetRates.y = 0.0f;

    if (STATE(AIRPLANE)) {
        if (calculateCosTiltAngle() >= 0.173648f) {
            // Ideal banked turn follow the equations:
            //      forward_vel^2 / radius = Gravity * tan(roll_angle)
            //      yaw_rate = forward_vel / radius
            // If we solve for roll angle we get:
            //      tan(roll_angle) = forward_vel * yaw_rate / Gravity
            // If we solve for yaw rate we get:
            //      yaw_rate = tan(roll_angle) * Gravity / forward_vel

#if defined(USE_PITOT)
            float airspeedForCoordinatedTurn = pitotIsValidForAirspeed(false) ? getAirspeedEstimate() : pidProfile()->fixedWingReferenceAirspeed;
#else
            float airspeedForCoordinatedTurn = pidProfile()->fixedWingReferenceAirspeed;
#endif

            // Constrain to somewhat sane limits - 10km/h - 216km/h
            airspeedForCoordinatedTurn = constrainf(airspeedForCoordinatedTurn, 300.0f, 6000.0f);

            // Calculate rate of turn in Earth frame according to FAA's Pilot's Handbook of Aeronautical Knowledge
            bankAngleTarget = constrainf(bankAngleTarget, -DEGREES_TO_RADIANS(60), DEGREES_TO_RADIANS(60));
            float turnRatePitchAdjustmentFactor = cos_approx(fabsf(pitchAngleTarget));
            float coordinatedTurnRateEarthFrame = GRAVITY_CMSS * tan_approx(-bankAngleTarget) / airspeedForCoordinatedTurn * turnRatePitchAdjustmentFactor;

            targetRates.z = RADIANS_TO_DEGREES(coordinatedTurnRateEarthFrame);
        }
        else {
            // Don't allow coordinated turn calculation if airplane is in hard bank or steep climb/dive
            return;
        }
    }
    else {
        targetRates.z = pidState[YAW].rateTarget;
    }

    // Transform calculated rate offsets into body frame and apply
    imuTransformVectorEarthToBody(&targetRates);

    // Add in roll and pitch
    pidState[ROLL].rateTarget = constrainf(pidState[ROLL].rateTarget + targetRates.x, -currentControlProfile->stabilized.rates[ROLL] * 10.0f, currentControlProfile->stabilized.rates[ROLL] * 10.0f);
    pidState[PITCH].rateTarget = constrainf(pidState[PITCH].rateTarget + targetRates.y * pidProfile()->fixedWingCoordinatedPitchGain, -currentControlProfile->stabilized.rates[PITCH] * 10.0f, currentControlProfile->stabilized.rates[PITCH] * 10.0f);

    // Replace YAW on quads - add it in on airplanes
    if (STATE(AIRPLANE)) {
        pidState[YAW].rateTarget = constrainf(pidState[YAW].rateTarget + targetRates.z * pidProfile()->fixedWingCoordinatedYawGain, -currentControlProfile->stabilized.rates[YAW] * 10.0f, currentControlProfile->stabilized.rates[YAW] * 10.0f);
    }
    else {
        pidState[YAW].rateTarget = constrainf(targetRates.z, -currentControlProfile->stabilized.rates[YAW] * 10.0f, currentControlProfile->stabilized.rates[YAW] * 10.0f);
    }
}

static void pidApplyFpvCameraAngleMix(pidState_t *pidState, uint8_t fpvCameraAngle)
{
    static uint8_t lastFpvCamAngleDegrees = 0;
    static float cosCameraAngle = 1.0f;
    static float sinCameraAngle = 0.0f;

    if (lastFpvCamAngleDegrees != fpvCameraAngle) {
        lastFpvCamAngleDegrees = fpvCameraAngle;
        cosCameraAngle = cos_approx(DEGREES_TO_RADIANS(fpvCameraAngle));
        sinCameraAngle = sin_approx(DEGREES_TO_RADIANS(fpvCameraAngle));
    }

    // Rotate roll/yaw command from camera-frame coordinate system to body-frame coordinate system
    const float rollRate = pidState[ROLL].rateTarget;
    const float yawRate = pidState[YAW].rateTarget;
    pidState[ROLL].rateTarget = constrainf(rollRate * cosCameraAngle -  yawRate * sinCameraAngle, -GYRO_SATURATION_LIMIT, GYRO_SATURATION_LIMIT);
    pidState[YAW].rateTarget = constrainf(yawRate * cosCameraAngle + rollRate * sinCameraAngle, -GYRO_SATURATION_LIMIT, GYRO_SATURATION_LIMIT);
}

void FAST_CODE checkItermLimitingActive(pidState_t *pidState)
{
    bool shouldActivate = false;

    if (usedPidControllerType == PID_TYPE_PID) {
        shouldActivate = mixerIsOutputSaturated(); //just in case, since it is already managed by itermWindupPointPercent
    }

    pidState->itermLimitActive = STATE(ANTI_WINDUP) || shouldActivate;
}

void FAST_CODE checkItermFreezingActive(pidState_t *pidState, flight_dynamics_index_t axis)
{
    if (usedPidControllerType == PID_TYPE_PIFF && pidProfile()->fixedWingYawItermBankFreeze != 0 && axis == FD_YAW) {
        // Do not allow yaw I-term to grow when bank angle is too large
        float bankAngle = DECIDEGREES_TO_DEGREES(attitude.values.roll);
        if (fabsf(bankAngle) > pidProfile()->fixedWingYawItermBankFreeze && !(FLIGHT_MODE(AUTO_TUNE) || FLIGHT_MODE(TURN_ASSISTANT))) {
            pidState->itermFreezeActive = true;
        } else
        {
            pidState->itermFreezeActive = false;
        }
    } else
    {
        pidState->itermFreezeActive = false;
    }

}

bool isAngleHoldLevel(void)
{
    return angleHoldIsLevel;
}

void updateAngleHold(float *angleTarget, uint8_t axis)
{
    int8_t navAngleHoldAxis = navCheckActiveAngleHoldAxis();

    if (!restartAngleHoldMode) {     // set restart flag when anglehold is inactive
        restartAngleHoldMode = !FLIGHT_MODE(ANGLEHOLD_MODE) && navAngleHoldAxis == -1;
    }

    if ((FLIGHT_MODE(ANGLEHOLD_MODE) || axis == navAngleHoldAxis) && !isFlightAxisAngleOverrideActive(axis)) {
        /* angleHoldTarget stores attitude values using a zero datum when level.
         * This requires angleHoldTarget pitch to be corrected for fixedWingLevelTrim so it is 0
         * when the craft is level even though attitude pitch is non zero in this case.
         * angleTarget pitch is corrected back to fixedWingLevelTrim datum on return from function */

        static int16_t angleHoldTarget[2];

        if (restartAngleHoldMode) {      // set target attitude to current attitude on activation
            angleHoldTarget[FD_ROLL] = attitude.raw[FD_ROLL];
            angleHoldTarget[FD_PITCH] = attitude.raw[FD_PITCH] + DEGREES_TO_DECIDEGREES(fixedWingLevelTrim);
            restartAngleHoldMode = false;
        }

        // set flag indicating anglehold is level
        if (FLIGHT_MODE(ANGLEHOLD_MODE)) {
            angleHoldIsLevel = angleHoldTarget[FD_ROLL] == 0 && angleHoldTarget[FD_PITCH] == 0;
        } else {
            angleHoldIsLevel = angleHoldTarget[navAngleHoldAxis] == 0;
        }

        uint16_t bankLimit = pidProfile()->max_angle_inclination[axis];

        // use Nav bank angle limits if Nav active
        if (navAngleHoldAxis == FD_ROLL) {
            bankLimit = DEGREES_TO_DECIDEGREES(navConfig()->fw.max_bank_angle);
        } else if (navAngleHoldAxis == FD_PITCH) {
            bankLimit = DEGREES_TO_DECIDEGREES(navConfig()->fw.max_climb_angle);
        }

        int16_t levelTrim = axis == FD_PITCH ? DEGREES_TO_DECIDEGREES(fixedWingLevelTrim) : 0;
        if (calculateRollPitchCenterStatus() == CENTERED) {
            angleHoldTarget[axis] = ABS(angleHoldTarget[axis]) < 30 ? 0 : angleHoldTarget[axis];   // snap to level when within 3 degs of level
            *angleTarget = constrain(angleHoldTarget[axis] - levelTrim, -bankLimit, bankLimit);
        } else {
            *angleTarget = constrain(attitude.raw[axis] + *angleTarget + levelTrim, -bankLimit, bankLimit);
            angleHoldTarget[axis] = attitude.raw[axis] + levelTrim;
        }
    }
}

#ifdef USE_AUTO_TRANSITION
static float previewYawSum(const pidState_t *yaw, float target, float dTerm, float dT)
{
    pt1Filter_t pFilter = yaw->ptermLpfState;
    pt3Filter_t cdFilter = yaw->rateTargetFilter;
    const float p = yaw->ptermFilterApplyFn(&pFilter, (target - yaw->gyroRate) * yaw->kP, dT);
    const float cd = pt3FilterApply(&cdFilter, target - yaw->previousRateTarget) * yaw->kCD;
    return p + dTerm + yaw->errorGyroIf + cd;
}

static void NOINLINE limitVtolDepartureYaw(pidState_t *yaw, rateLimitFilter_t previousSlew, float dTerm, float dT)
{
    // ROLL and PITCH have already run this tick. Evaluate what the normal
    // controller would request without advancing P, CD or the integrator.
    const float full = previewYawSum(yaw, yaw->rateTarget, dTerm, dT);
    const int demand = constrainf(full, -yaw->pidSumLimit, yaw->pidSumLimit);
    const int room = mixerGetVtolYawLimit(demand);
    if (ABS(demand) <= room) {
        return;
    }

    // Removing automatic heading correction must still leave the rate loop
    // free to oppose rotation, even when that alone saturates the mixer.
    const uint32_t acceleration = pidProfile()->axisAccelerationLimitYaw;
    const float neutral = acceleration > AXIS_ACCEL_MIN_LIMIT ?
        rateLimitFilterApply4(&previousSlew, 0, acceleration, dT) : 0;
    const float base = previewYawSum(yaw, neutral, dTerm, dT);
    const int direction = SIGN(demand);
    const int limit = MAX(room, (int)(direction * base));
    if (ABS(demand) <= limit) {
        return;
    }

    // P and CD are affine in the rate target for fixed filter history. Stay
    // just inside the next integer since the mixer truncates the PID sum.
    const float boundary = direction * (limit + 0.999f);
    const float fraction = constrainf((boundary - base) / (full - base), 0.0f, 1.0f);
    yaw->rateTarget = neutral + fraction * (yaw->rateTarget - neutral);
    if (acceleration > AXIS_ACCEL_MIN_LIMIT) {
        yaw->axisAccelFilter.state = yaw->rateTarget;
    }
}
#endif

void FAST_CODE pidController(float dT)
{
    const float dT_inv = 1.0f / dT;
    pidLoopNowMs = millis();

    if (!pidFiltersConfigured) {
#ifdef USE_AUTO_TRANSITION
        if (autoTransitionTargetControlProfileIndex >= 0) {
            resetAutoTransitionTargetPidState();
        }
#endif
        return;
    }

    bool canUseFpvCameraMix = STATE(MULTIROTOR);
    uint8_t headingHoldState = getHeadingHoldState();

    // In case Yaw override is active, we engage the Heading Hold state
    if (isFlightAxisAngleOverrideActive(FD_YAW)) {
        headingHoldState = HEADING_HOLD_ENABLED;
        headingHoldTarget = DECIDEGREES_TO_DEGREES(getFlightAxisAngleOverride(FD_YAW, 0));
    }

    if (headingHoldState == HEADING_HOLD_UPDATE_HEADING) {
        updateHeadingHoldTarget(DECIDEGREES_TO_DEGREES(attitude.values.yaw));
    }

    for (int axis = 0; axis < 3; axis++) {
        pidState[axis].gyroRate = gyro.gyroADCf[axis];

        // Step 2: Read target
        float rateTarget;

        if (axis == FD_YAW && headingHoldState == HEADING_HOLD_ENABLED) {
            rateTarget = pidHeadingHold(dT);
        } else {
#ifdef USE_PROGRAMMING_FRAMEWORK
            rateTarget = pidRcCommandToRate(getRcCommandOverride(rcCommand, axis), currentControlProfile->stabilized.rates[axis]);
#else
            rateTarget = pidRcCommandToRate(rcCommand[axis], currentControlProfile->stabilized.rates[axis]);
#endif
        }

        // Limit desired rate to something gyro can measure reliably
        pidState[axis].rateTarget = constrainf(rateTarget, -GYRO_SATURATION_LIMIT, +GYRO_SATURATION_LIMIT);

#ifdef USE_ADAPTIVE_FILTER
        adaptiveFilterPushRate(axis, pidState[axis].rateTarget, currentControlProfile->stabilized.rates[axis]);
#endif

#ifdef USE_GYRO_KALMAN
        gyroKalmanUpdateSetpoint(axis, pidState[axis].rateTarget);
#endif

#ifdef USE_SMITH_PREDICTOR
        pidState[axis].gyroRate = applySmithPredictor(axis, &pidState[axis].smithPredictor, pidState[axis].gyroRate);
#endif
    }

    // Step 3: Run control for ANGLE_MODE, HORIZON_MODE and ANGLEHOLD_MODE
    const float horizonRateMagnitude = FLIGHT_MODE(HORIZON_MODE) ? calcHorizonRateMagnitude() : 0.0f;
    angleHoldIsLevel = false;

    for (uint8_t axis = FD_ROLL; axis <= FD_PITCH; axis++) {
        if (FLIGHT_MODE(ANGLE_MODE) || FLIGHT_MODE(HORIZON_MODE) || FLIGHT_MODE(ANGLEHOLD_MODE) || isFlightAxisAngleOverrideActive(axis)) {
            // If axis angle override, get the correct angle from Logic Conditions
            float angleTarget = getFlightAxisAngleOverride(axis, computePidLevelTarget(axis));

            //apply 45 deg offset for tailsitter when isMixerTransitionMixing is activated
            if (STATE(TAILSITTER) && isMixerTransitionMixing && axis == FD_PITCH){
                angleTarget += DEGREES_TO_DECIDEGREES(45);
            }

            if (STATE(AIRPLANE)) {  // update anglehold mode
                updateAngleHold(&angleTarget, axis);
            }

            // Apply the Level PID controller
            pidLevel(angleTarget, &pidState[axis], axis, horizonRateMagnitude, dT);
            canUseFpvCameraMix = false;     // FPVANGLEMIX is incompatible with ANGLE/HORIZON
        } else {
            restartAngleHoldMode = true;
        }
    }

    // Apply Turn Assistance
    if (FLIGHT_MODE(TURN_ASSISTANT) && (FLIGHT_MODE(ANGLE_MODE) || FLIGHT_MODE(HORIZON_MODE))) {
        float bankAngleTarget = DECIDEGREES_TO_RADIANS(pidRcCommandToAngle(rcCommand[FD_ROLL], pidProfile()->max_angle_inclination[FD_ROLL]));
        float pitchAngleTarget = DECIDEGREES_TO_RADIANS(pidRcCommandToAngle(rcCommand[FD_PITCH], pidProfile()->max_angle_inclination[FD_PITCH]));
        pidTurnAssistant(pidState, bankAngleTarget, pitchAngleTarget);
        canUseFpvCameraMix = false;     // FPVANGLEMIX is incompatible with TURN_ASSISTANT
    }

    // Apply FPV camera mix
    if (canUseFpvCameraMix && IS_RC_MODE_ACTIVE(BOXFPVANGLEMIX) && currentControlProfile->misc.fpvCamAngleDegrees && STATE(MULTIROTOR)) {
        pidApplyFpvCameraAngleMix(pidState, currentControlProfile->misc.fpvCamAngleDegrees);
    }

    // Prevent strong Iterm accumulation during stick inputs
    antiWindupScaler = constrainf((1.0f - getMotorMixRange()) * motorItermWindupPoint, 0.0f, 1.0f);

#ifdef USE_AUTO_TRANSITION
    const bool limitDepartureYaw = mixerProfileAT.phase == MIXERAT_PHASE_TRANSITIONING &&
        headingHoldState == HEADING_HOLD_ENABLED && pidControllerApplyFn == pidApplyMulticopterRateController &&
        navigationIsVtolDepartureHeadingActive() && !isFlightAxisAngleOverrideActive(FD_YAW) &&
        !isFlightAxisRateOverrideActive(FD_YAW) && !FLIGHT_MODE(TURN_ASSISTANT) && !STATE(TAILSITTER);
    const rateLimitFilter_t previousYawSlew = pidState[FD_YAW].axisAccelFilter;
#endif

    for (int axis = 0; axis < 3; axis++) {
        // Apply setpoint rate of change limits
        pidApplySetpointRateLimiting(&pidState[axis], axis, dT);

        // Step 4: Run gyro-driven control
        checkItermLimitingActive(&pidState[axis]);
        checkItermFreezingActive(&pidState[axis], axis);

#ifdef USE_AUTO_TRANSITION
        if (axis == FD_YAW && limitDepartureYaw) {
            // Include this tick's FW contribution on shared motors. Advance
            // gyro D and D boost only once and retain their full correction.
            updateAutoTransitionTargetAxisPID(dT);
            pidState_t *yaw = &pidState[FD_YAW];
            const float dTerm = dTermProcess(yaw, yaw->rateTarget, dT, dT_inv);
            limitVtolDepartureYaw(yaw, previousYawSlew, dTerm, dT);
            applyMulticopterRateOutput(yaw, yaw->rateTarget, dTerm, dT);
            continue;
        }
#endif
        pidControllerApplyFn(&pidState[axis], dT, dT_inv);
    }
#ifdef USE_AUTO_TRANSITION
    if (!limitDepartureYaw) {
        updateAutoTransitionTargetAxisPID(dT);
    }
#endif
}

pidType_e pidIndexGetType(pidIndex_e pidIndex)
{
    if (pidIndex == PID_ROLL || pidIndex == PID_PITCH || pidIndex == PID_YAW) {
        return usedPidControllerType;
    }
    if (STATE(AIRPLANE) || STATE(ROVER) || STATE(BOAT)) {
        if (pidIndex == PID_VEL_XY || pidIndex == PID_VEL_Z) {
            return PID_TYPE_NONE;
        }
    }
    // Common
    if (pidIndex == PID_SURFACE) {
        return PID_TYPE_NONE;
    }
    return PID_TYPE_PID;
}

void pidInit(void)
{
    // Calculate max overall tilt (max pitch + max roll combined) as a limit to heading hold
    headingHoldCosZLimit = cos_approx(DECIDEGREES_TO_RADIANS(pidProfile()->max_angle_inclination[FD_ROLL])) *
                           cos_approx(DECIDEGREES_TO_RADIANS(pidProfile()->max_angle_inclination[FD_PITCH]));

    pidGainsUpdateRequired = false;

    itermRelax = pidProfile()->iterm_relax;

    yawLpfHz = pidProfile()->yaw_lpf_hz;
    motorItermWindupPoint = 1.0f / (1.0f - (pidProfile()->itermWindupPointPercent / 100.0f));

#ifdef USE_D_BOOST
    dBoostMin = pidProfile()->dBoostMin;
    dBoostMax = pidProfile()->dBoostMax;
    dBoostMaxAtAlleceleration = pidProfile()->dBoostMaxAtAlleceleration;
#endif

#ifdef USE_ANTIGRAVITY
    antigravityGain = pidProfile()->antigravityGain;
    antigravityAccelerator = pidProfile()->antigravityAccelerator;
#endif

    for (uint8_t axis = FD_ROLL; axis <= FD_YAW; axis++) {

    #ifdef USE_D_BOOST
        // Rate * 10 * 10. First 10 is to convert stick to DPS. Second 10 is to convert target to acceleration.
        // We assume, max acceleration is when pilot deflects the stick fully in 100ms
        pidState[axis].dBoostTargetAcceleration = currentControlProfile->stabilized.rates[axis] * 10 * 10;
    #endif

        pidState[axis].axis = axis;
        pidState[axis].pidSumLimit = getPidSumLimit(axis);

        if (axis == FD_YAW && yawLpfHz) {
            pidState[axis].ptermFilterApplyFn = (filterApply3FnPtr) pt1FilterApply3;
        } else {
            pidState[axis].ptermFilterApplyFn = (filterApply3FnPtr) nullFilterApply3;
        }
    }

    if (pidProfile()->pidControllerType == PID_TYPE_AUTO) {
        if (
            currentMixerConfig.platformType == PLATFORM_AIRPLANE ||
            currentMixerConfig.platformType == PLATFORM_BOAT ||
            currentMixerConfig.platformType == PLATFORM_ROVER
        ) {
            usedPidControllerType = PID_TYPE_PIFF;
        } else {
            usedPidControllerType = PID_TYPE_PID;
        }
    } else {
        usedPidControllerType = pidProfile()->pidControllerType;
    }

    assignFilterApplyFn(pidProfile()->dterm_lpf_type, pidProfile()->dterm_lpf_hz, &dTermLpfFilterApplyFn);

    if (usedPidControllerType == PID_TYPE_PIFF) {
        pidControllerApplyFn = pidApplyFixedWingRateController;
    } else if (usedPidControllerType == PID_TYPE_PID) {
        pidControllerApplyFn = pidApplyMulticopterRateController;
    } else {
        pidControllerApplyFn = nullRateController;
    }

    pidResetTPAFilter();

    fixedWingLevelTrim = pidProfile()->fixedWingLevelTrim;

    navPidInit(
        &fixedWingLevelTrimController,
        0.0f,
        (float)pidProfile()->fixedWingLevelTrimGain / 200.0f,
        0.0f,
        0.0f,
        2.0f,
        0.0f
    );

#ifdef USE_AUTO_TRANSITION
    resetAutoTransitionTargetPidState();
#endif

}

const pidBank_t * pidBank(void) {
    return usedPidControllerType == PID_TYPE_PIFF ? &pidProfile()->bank_fw : &pidProfile()->bank_mc;
}

pidBank_t * pidBankMutable(void) {
    return usedPidControllerType == PID_TYPE_PIFF ? &pidProfileMutable()->bank_fw : &pidProfileMutable()->bank_mc;
}

bool isFixedWingLevelTrimActive(void)
{
    return isFwAutoModeActive(BOXAUTOLEVEL) && !areSticksDeflected() &&
           (FLIGHT_MODE(ANGLE_MODE) || FLIGHT_MODE(HORIZON_MODE)) &&
           !FLIGHT_MODE(SOARING_MODE) && !FLIGHT_MODE(MANUAL_MODE) &&
           !navigationIsControllingAltitude() && !(navCheckActiveAngleHoldAxis() == FD_PITCH && !angleHoldIsLevel);
}

void updateFixedWingLevelTrim(timeUs_t currentTimeUs)
{
    if (!STATE(AIRPLANE)) {
        return;
    }

    static bool previousArmingState = false;

    if (ARMING_FLAG(ARMED)) {
        if (!previousArmingState) {     // On every ARM reset the controller
            navPidReset(&fixedWingLevelTrimController);
        }
    } else if (previousArmingState) {   // On disarm update the default value
        pidProfileMutable()->fixedWingLevelTrim = constrainf(fixedWingLevelTrim, -FIXED_WING_LEVEL_TRIM_MAX_ANGLE, FIXED_WING_LEVEL_TRIM_MAX_ANGLE);
    }
    previousArmingState = ARMING_FLAG(ARMED);

    // return if not active or disarmed
    if (!isFwAutoModeActive(BOXAUTOLEVEL) || !ARMING_FLAG(ARMED)) {
        return;
    }

    static timeUs_t previousUpdateTimeUs;
    const float dT = US2S(currentTimeUs - previousUpdateTimeUs);
    previousUpdateTimeUs = currentTimeUs;

    /*
     * Prepare flags for the PID controller
     */
    pidControllerFlags_e flags = PID_LIMIT_INTEGRATOR;

    // Iterm should freeze when conditions for setting level trim aren't met or time since last expected update too long ago
    if (!isFixedWingLevelTrimActive() || (dT > 5.0f * US2S(TASK_PERIOD_HZ(TASK_AUX_RATE_HZ)))) {
        flags |= PID_FREEZE_INTEGRATOR;
    }

    const float output = navPidApply3(
        &fixedWingLevelTrimController,
        0,  //Setpoint is always 0 as we try to keep level flight
        getEstimatedActualVelocity(Z),
        dT,
        -FIXED_WING_LEVEL_TRIM_CONTROLLER_LIMIT,
        FIXED_WING_LEVEL_TRIM_CONTROLLER_LIMIT,
        flags,
        1.0f,
        1.0f
    );

    DEBUG_SET(DEBUG_AUTOLEVEL, 4, output);
    fixedWingLevelTrim = pidProfile()->fixedWingLevelTrim + (output * FIXED_WING_LEVEL_TRIM_MULTIPLIER);
}

float getFixedWingLevelTrim(void)
{
    return STATE(AIRPLANE) ? fixedWingLevelTrim : 0;
}

uint16_t getPidSumLimit(const flight_dynamics_index_t axis) {
    if (axis == FD_YAW) {
        return STATE(MULTIROTOR) ? 400 : 500;
    } else {
        return 500;
    }
}
