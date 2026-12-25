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
#include <string.h>

#include "platform.h"

#include "build/debug.h"

#include "common/axis.h"
#include "common/filter.h"
#include "common/maths.h"
#include "common/utils.h"

#include "config/config_reset.h"
#include "config/feature.h"
#include "config/parameter_group.h"
#include "config/parameter_group_ids.h"
#include "config/config_reset.h"

#include "drivers/pwm_output.h"
#include "drivers/dshot/bidir_dshot.h"
#include "drivers/pwm_mapping.h"
#include "drivers/time.h"

#include "fc/config.h"
#include "fc/rc_controls.h"
#include "fc/rc_modes.h"
#include "fc/runtime_config.h"
#include "fc/control_profile.h"
#include "fc/settings.h"

#include "flight/failsafe.h"
#include "flight/imu.h"
#include "flight/mixer.h"
#include "flight/mixer_profile.h"
#include "flight/mixer_transition_logic.h"
#include "flight/pid.h"
#include "flight/servos.h"

#include "navigation/navigation.h"

#include "rx/rx.h"

#include "sensors/battery.h"

#define MAX_THROTTLE 2000
#define MAX_THROTTLE_ROVER 1850

FASTRAM int16_t motor[MAX_SUPPORTED_MOTORS];
FASTRAM int16_t motor_disarmed[MAX_SUPPORTED_MOTORS];
static float motorMixRange;
static float mixerScale = 1.0f;
static EXTENDED_FASTRAM motorMixer_t currentMixer[MAX_SUPPORTED_MOTORS];
static EXTENDED_FASTRAM uint8_t motorCount = 0;
EXTENDED_FASTRAM int mixerThrottleCommand;
static EXTENDED_FASTRAM int throttleIdleValue = 0;
static EXTENDED_FASTRAM int motorValueWhenStopped = 0;
static reversibleMotorsThrottleState_e reversibleMotorsThrottleState = MOTOR_DIRECTION_FORWARD;
static EXTENDED_FASTRAM int throttleDeadbandLow = 0;
static EXTENDED_FASTRAM int throttleDeadbandHigh = 0;
static EXTENDED_FASTRAM int throttleRangeMin = 0;
static EXTENDED_FASTRAM int throttleRangeMax = 0;
#ifdef USE_DSHOT_BIDIR
#define DYNAMIC_IDLE_HZ_LPF 150
// Decoded replies in the last 1 s window to start, and to keep going; fewer than DYNAMIC_IDLE_MIN_REPLIES is no link
#define DYNAMIC_IDLE_ENTER_PERCENT 80
#define DYNAMIC_IDLE_LEAVE_PERCENT 50
#define DYNAMIC_IDLE_MIN_REPLIES 100
static EXTENDED_FASTRAM bool dynamicIdleOn;
static EXTENDED_FASTRAM bool dynamicIdleWasOn;
static EXTENDED_FASTRAM bool dynamicIdleLinkOk;
static EXTENDED_FASTRAM bool dynamicIdleThrottleRaised;
static EXTENDED_FASTRAM float dynamicIdleI;
static EXTENDED_FASTRAM float dynamicIdleLastHz;
static EXTENDED_FASTRAM pt1Filter_t dynamicIdleHzLpf;

static inline bool isDynamicIdleOn(void)
{
    return dynamicIdleOn;
}
#else
static inline bool isDynamicIdleOn(void)
{
    return false;
}
#endif
static EXTENDED_FASTRAM int8_t motorYawMultiplier = 1;
static EXTENDED_FASTRAM float throttleRateLimit = 0.0f;

int motorZeroCommand = 0;

PG_REGISTER_WITH_RESET_TEMPLATE(reversibleMotorsConfig_t, reversibleMotorsConfig, PG_REVERSIBLE_MOTORS_CONFIG, 0);

PG_RESET_TEMPLATE(reversibleMotorsConfig_t, reversibleMotorsConfig,
    .deadband_low = SETTING_3D_DEADBAND_LOW_DEFAULT,
    .deadband_high = SETTING_3D_DEADBAND_HIGH_DEFAULT,
    .neutral = SETTING_3D_NEUTRAL_DEFAULT
);

PG_REGISTER_WITH_RESET_TEMPLATE(motorConfig_t, motorConfig, PG_MOTOR_CONFIG, 11);

PG_RESET_TEMPLATE(motorConfig_t, motorConfig,
    .motorPwmProtocol = SETTING_MOTOR_PWM_PROTOCOL_DEFAULT,
    .motorPwmRate = SETTING_MOTOR_PWM_RATE_DEFAULT,
    .mincommand = SETTING_MIN_COMMAND_DEFAULT,
    .motorPoleCount = SETTING_MOTOR_POLES_DEFAULT,            // Most brushless motors that we use are 14 poles
#ifdef USE_MOTOR_SRXL2
    .srxl2ReverseChannel = SETTING_ESC_SRXL2_REVERSE_CHANNEL_DEFAULT,
    .srxl2TelemetryRate = SETTING_ESC_SRXL2_TELEMETRY_RATE_DEFAULT,
    .srxl2Telemetry = SETTING_ESC_SRXL2_TELEMETRY_DEFAULT,
#endif
    .useDshotTelemetry = 0,                                   // must stay 0, see motorConfig_t
    .useDshotEdt = 0,                                         // must stay 0, see motorConfig_t
#ifdef USE_DSHOT_BIDIR
    .dynamicIdleMinRpm = SETTING_DYNAMIC_IDLE_MIN_RPM_DEFAULT,
    .dynamicIdlePGain = SETTING_DYNAMIC_IDLE_P_GAIN_DEFAULT,
    .dynamicIdleIGain = SETTING_DYNAMIC_IDLE_I_GAIN_DEFAULT,
    .dynamicIdleDGain = SETTING_DYNAMIC_IDLE_D_GAIN_DEFAULT,
    .dynamicIdleMaxIncrease = SETTING_DYNAMIC_IDLE_MAX_INCREASE_DEFAULT,
#else
    // As in settings.yaml: a zero saved here would stay if the target got USE_DSHOT_BIDIR later
    .dynamicIdlePGain = 50,
    .dynamicIdleIGain = 50,
    .dynamicIdleDGain = 50,
    .dynamicIdleMaxIncrease = 150,
#endif
);
PG_REGISTER_ARRAY_WITH_RESET_FN(timerOverride_t, HARDWARE_TIMER_DEFINITION_COUNT, timerOverrides, PG_TIMER_OVERRIDE_CONFIG, 0);

#define CRASH_OVER_AFTER_CRASH_FLIP_STICK_MIN 0.15f

void pgResetFn_timerOverrides(timerOverride_t *instance)
{
    for (int i = 0; i < HARDWARE_TIMER_DEFINITION_COUNT; ++i) {
        RESET_CONFIG(timerOverride_t, &instance[i], .outputMode = OUTPUT_MODE_AUTO);
    }
}

int getThrottleIdleValue(void)
{
    if (!throttleIdleValue) {
        throttleIdleValue = motorConfig()->mincommand + (((getMaxThrottle() - motorConfig()->mincommand) / 100.0f) * currentBatteryProfile->motor.throttleIdle);
    }

    return throttleIdleValue;
}

static void computeMotorCount(void)
{
    static bool firstRun = true;
    if (!firstRun) {
        return;
    }
    motorCount = 0;
    for (int i = 0; i < MAX_SUPPORTED_MOTORS; i++) {
        bool isMotorUsed = false;
        for(int j = 0; j< MAX_MIXER_PROFILE_COUNT; j++){
            if (mixerMotorMixersByIndex(j)[i].throttle != 0.0f) {
                isMotorUsed = true;
            }
        }
        // check if done
        if (!isMotorUsed) {
            break;
        }
        motorCount++;
    }
    firstRun = false;
}

bool ifMotorstopFeatureEnabled(void){
    return currentMixerConfig.motorstopOnLow;
}

uint8_t getMotorCount(void) {
    return motorCount;
}

float getMotorMixRange(void)
{
    return motorMixRange;
}

bool mixerIsOutputSaturated(void)
{
    return motorMixRange >= 1.0f;
}

void mixerUpdateStateFlags(void)
{
    DISABLE_STATE(FIXED_WING_LEGACY);
    DISABLE_STATE(MULTIROTOR);
    DISABLE_STATE(ROVER);
    DISABLE_STATE(BOAT);
    DISABLE_STATE(AIRPLANE);
    DISABLE_STATE(MOVE_FORWARD_ONLY);
    DISABLE_STATE(TAILSITTER);

    if (currentMixerConfig.platformType == PLATFORM_AIRPLANE) {
        ENABLE_STATE(FIXED_WING_LEGACY);
        ENABLE_STATE(AIRPLANE);
        ENABLE_STATE(ALTITUDE_CONTROL);
        ENABLE_STATE(MOVE_FORWARD_ONLY);
    } if (currentMixerConfig.platformType == PLATFORM_ROVER) {
        ENABLE_STATE(ROVER);
        ENABLE_STATE(FIXED_WING_LEGACY);
        ENABLE_STATE(MOVE_FORWARD_ONLY);
    } if (currentMixerConfig.platformType == PLATFORM_BOAT) {
        ENABLE_STATE(BOAT);
        ENABLE_STATE(FIXED_WING_LEGACY);
        ENABLE_STATE(MOVE_FORWARD_ONLY);
    } else if (currentMixerConfig.platformType == PLATFORM_MULTIROTOR) {
        ENABLE_STATE(MULTIROTOR);
        ENABLE_STATE(ALTITUDE_CONTROL);
    } else if (currentMixerConfig.platformType == PLATFORM_TRICOPTER) {
        ENABLE_STATE(MULTIROTOR);
        ENABLE_STATE(ALTITUDE_CONTROL);
    } else if (currentMixerConfig.platformType == PLATFORM_HELICOPTER) {
        ENABLE_STATE(MULTIROTOR);
        ENABLE_STATE(ALTITUDE_CONTROL);
    }

    if (currentMixerConfig.tailsitterOrientationOffset) {
        ENABLE_STATE(TAILSITTER);
    } else {
        DISABLE_STATE(TAILSITTER);
    }

    if (currentMixerConfig.hasFlaps) {
        ENABLE_STATE(FLAPERON_AVAILABLE);
    } else {
        DISABLE_STATE(FLAPERON_AVAILABLE);
    }
    if (
        currentMixerConfig.platformType == PLATFORM_BOAT ||
        currentMixerConfig.platformType == PLATFORM_ROVER ||
        navConfig()->fw.useFwNavYawControl
    ) {
        ENABLE_STATE(FW_HEADING_USE_YAW);
    } else {
        DISABLE_STATE(FW_HEADING_USE_YAW);
    }
}

void nullMotorRateLimiting(const float dT)
{
    UNUSED(dT);
}

void mixerInit(void)
{
    computeMotorCount();
    loadPrimaryMotorMixer();
    // in 3D mode, mixer gain has to be halved
    if (feature(FEATURE_REVERSIBLE_MOTORS)) {
        mixerScale = 0.5f;
    }

    throttleDeadbandLow = PWM_RANGE_MIDDLE - rcControlsConfig()->mid_throttle_deadband;
    throttleDeadbandHigh = PWM_RANGE_MIDDLE + rcControlsConfig()->mid_throttle_deadband;

    mixerResetDisarmedMotors();

    if (currentMixerConfig.motorDirectionInverted) {
        motorYawMultiplier = -1;
    } else {
        motorYawMultiplier = 1;
    }

    mixerUpdateThrottleRateLimit();
}

void mixerUpdateThrottleRateLimit(void)
{
    if (currentBatteryProfile->motor.throttleRateLimiter) {
        throttleRateLimit = (PWM_RANGE_MAX - PWM_RANGE_MIN) / MS2S(currentBatteryProfile->motor.throttleRateLimiter);
    } else {
        throttleRateLimit = 0.0f;
    }
}

#ifdef UNIT_TEST
float mixerGetThrottleRateLimit(void)
{
    return throttleRateLimit;
}
#endif

void mixerResetDisarmedMotors(void)
{
    getThrottleIdleValue();

    if (feature(FEATURE_REVERSIBLE_MOTORS)) {
        motorZeroCommand = reversibleMotorsConfig()->neutral;
        throttleRangeMin = throttleDeadbandHigh;
        throttleRangeMax = getMaxThrottle();
    } else {
        motorZeroCommand = motorConfig()->mincommand;
        throttleRangeMin = throttleIdleValue;
        throttleRangeMax = getMaxThrottle();
    }

    reversibleMotorsThrottleState = MOTOR_DIRECTION_FORWARD;

    if (ifMotorstopFeatureEnabled()) {
        motorValueWhenStopped = motorZeroCommand;
    } else {
        motorValueWhenStopped = throttleIdleValue;
    }

    // set disarmed motor values
    for (int i = 0; i < MAX_SUPPORTED_MOTORS; i++) {
        motor_disarmed[i] = motorZeroCommand;
    }
}

#ifdef USE_AUTO_TRANSITION
typedef struct autoTransitionMotorMixState_s {
    bool active;
    bool currentProfileIsMultirotor;
    bool targetProfileIsMultirotor;
    const motorMixer_t *targetMotorMixer;
    const mixerConfig_t *targetMixerConfig;
    int16_t targetInput[3];
} autoTransitionMotorMixState_t;

static uint16_t targetLiftMotorPreviewCaptureMask;
static int targetLiftMotorPreviewTargetProfileIndex = -1;
static mixerProfileATDirection_e targetLiftMotorPreviewDirection = MIXERAT_DIRECTION_NONE;
static int16_t targetLiftMotorPreviewCapturedOutput[MAX_SUPPORTED_MOTORS];

static void resetTargetLiftMotorPreviewCapture(void)
{
    targetLiftMotorPreviewCaptureMask = 0;
    targetLiftMotorPreviewTargetProfileIndex = -1;
    targetLiftMotorPreviewDirection = MIXERAT_DIRECTION_NONE;
    memset(targetLiftMotorPreviewCapturedOutput, 0, sizeof(targetLiftMotorPreviewCapturedOutput));
}

// Keep transition-only session bookkeeping out of mixTable's F7 ITCM hot path.
static void NOINLINE updateTargetLiftMotorPreviewSession(const autoTransitionMotorMixState_t *state)
{
    if (!state->active ||
        mixerProfileAT.phase != MIXERAT_PHASE_TRANSITIONING ||
        mixerProfileAT.direction != MIXERAT_DIRECTION_TO_MC ||
        !currentMixerConfig.vtolTransitionDynamicMixer ||
        currentMixerConfig.vtolTransitionScaleRampTimeMs == 0 ||
        state->currentProfileIsMultirotor ||
        !state->targetProfileIsMultirotor ||
        nextMixerProfileIndex < 0 ||
        nextMixerProfileIndex >= MAX_MIXER_PROFILE_COUNT) {
        resetTargetLiftMotorPreviewCapture();
        return;
    }

    if (targetLiftMotorPreviewTargetProfileIndex != nextMixerProfileIndex ||
        targetLiftMotorPreviewDirection != mixerProfileAT.direction) {
        targetLiftMotorPreviewCaptureMask = 0;
        targetLiftMotorPreviewTargetProfileIndex = nextMixerProfileIndex;
        targetLiftMotorPreviewDirection = mixerProfileAT.direction;
        memset(targetLiftMotorPreviewCapturedOutput, 0, sizeof(targetLiftMotorPreviewCapturedOutput));
    }
}

static int16_t NOINLINE getTargetLiftMotorPreviewOutput(uint8_t motorIndex, int16_t currentOutput, int16_t targetOutput)
{
    const uint16_t motorMask = 1U << motorIndex;
    if (!(targetLiftMotorPreviewCaptureMask & motorMask)) {
        targetLiftMotorPreviewCapturedOutput[motorIndex] = currentOutput;
        targetLiftMotorPreviewCaptureMask |= motorMask;
    }

    return mixerTransitionBlendCapturedMotorOutput(
        targetLiftMotorPreviewCapturedOutput[motorIndex],
        targetOutput,
        mixerProfileAT.motorRampProgress);
}

static void NOINLINE prepareAutoTransitionMotorMixState(autoTransitionMotorMixState_t *state)
{
    if (!(isMixerTransitionMixing &&
          mixerATIsActive() &&
          !mixerProfileAT.tailSitterManualTransition &&
          mixerProfileAT.phase == MIXERAT_PHASE_TRANSITIONING &&
          mixerProfileAT.direction != MIXERAT_DIRECTION_NONE &&
          nextMixerProfileIndex >= 0 &&
          nextMixerProfileIndex < MAX_MIXER_PROFILE_COUNT)) {
        return;
    }

    state->active = true;
    state->currentProfileIsMultirotor = isMultirotorTypePlatform(currentMixerConfig.platformType);
    state->targetMotorMixer = mixerMotorMixersByIndex(nextMixerProfileIndex);
    state->targetMixerConfig = mixerConfigByIndex(nextMixerProfileIndex);
    state->targetProfileIsMultirotor = isMultirotorTypePlatform(state->targetMixerConfig->platformType);

    const float targetAuthorityScale = state->targetProfileIsMultirotor ?
        mixerATGetMcAuthorityScale() :
        mixerATGetFwAuthorityScale();

    if (!state->targetProfileIsMultirotor && FLIGHT_MODE(MANUAL_MODE)) {
        state->targetInput[ROLL] = rcCommand[ROLL];
        state->targetInput[PITCH] = rcCommand[PITCH];
        state->targetInput[YAW] = rcCommand[YAW];
    } else {
        state->targetInput[ROLL] = getAutoTransitionTargetAxisPID(FD_ROLL);
        state->targetInput[PITCH] = getAutoTransitionTargetAxisPID(FD_PITCH);
        state->targetInput[YAW] = getAutoTransitionTargetAxisPID(FD_YAW);
    }

    state->targetInput[ROLL] = state->targetInput[ROLL] * (state->targetMixerConfig->transition_PID_mmix_multiplier_roll / 1000.0f) * targetAuthorityScale;
    state->targetInput[PITCH] = state->targetInput[PITCH] * (state->targetMixerConfig->transition_PID_mmix_multiplier_pitch / 1000.0f) * targetAuthorityScale;
    state->targetInput[YAW] = state->targetInput[YAW] * (state->targetMixerConfig->transition_PID_mmix_multiplier_yaw / 1000.0f) * targetAuthorityScale;
}

// This path is only used while a transition is active. Keep it out of the
// always-running mixer body so constrained F7 targets retain ITCM headroom.
static int16_t NOINLINE getAutoTransitionRpyMix(
    uint8_t motorIndex,
    const int16_t input[3],
    const autoTransitionMotorMixState_t *state)
{
    const motorMixer_t *targetMixer = &state->targetMotorMixer[motorIndex];
    const bool currentMotorActive = currentMixer[motorIndex].throttle > 0.0f;
    const bool targetMotorActive = targetMixer->throttle > 0.0f;
    const float activeRpyMix = currentMotorActive ?
        (input[PITCH] * currentMixer[motorIndex].pitch +
        input[ROLL] * currentMixer[motorIndex].roll +
        -motorYawMultiplier * input[YAW] * currentMixer[motorIndex].yaw) :
        0;
    const float targetRpyMix = targetMotorActive ?
        (state->targetInput[PITCH] * targetMixer->pitch +
        state->targetInput[ROLL] * targetMixer->roll +
        -motorYawMultiplier * state->targetInput[YAW] * targetMixer->yaw) :
        0;
    float sharedRpyNormalizer = 1.0f;

    if (currentMotorActive && targetMotorActive) {
        const float activeAuthorityScale = state->currentProfileIsMultirotor ?
            mixerATGetMcAuthorityScale() :
            mixerATGetFwAuthorityScale();
        const float targetAuthorityScale = state->targetProfileIsMultirotor ?
            mixerATGetMcAuthorityScale() :
            mixerATGetFwAuthorityScale();
        const float authorityScaleSum = activeAuthorityScale + targetAuthorityScale;

        if (authorityScaleSum > 1.0f) {
            sharedRpyNormalizer = 1.0f / authorityScaleSum;
        }
    }

    return (activeRpyMix + targetRpyMix) * sharedRpyNormalizer * mixerScale;
}
#endif

#if !defined(SITL_BUILD)
static uint16_t handleOutputScaling(
    int16_t input,          // Input value from the mixer
    int16_t stopThreshold,  // Threshold value to check if motor should be rotating or not
    int16_t onStopValue,    // Value sent to the ESC when min rotation is required - on motor_stop it is STOP command, without motor_stop it's a value that keeps rotation
    int16_t inputScaleMin,  // Input range - min value
    int16_t inputScaleMax,  // Input range - max value
    int16_t outputScaleMin, // Output range - min value
    int16_t outputScaleMax, // Output range - max value
    bool moveForward        // If motor should be rotating FORWARD or BACKWARD
)
{
    int16_t value;
    if ((moveForward && input < stopThreshold) || (!moveForward && input > stopThreshold)) {
        //Send motor stop command
        value = onStopValue;
    }
    else {
        //Scale input to protocol output values
        value = scaleRangef(input, inputScaleMin, inputScaleMax, outputScaleMin, outputScaleMax);
        value = constrain(value, outputScaleMin, outputScaleMax);
    }

    return value;
}
#endif
#ifdef USE_DSHOT
#ifdef USE_DSHOT_BIDIR
// Betaflight's dynamic idle; returns the raise of the low end as a fraction of the motor range
static float dynamicIdleIncrease(float minHz, float dT)
{
    // Before the throttle has passed the airmode threshold once since arming, no higher than the static idle
    if (rcCommand[THROTTLE] > rcControlsConfig()->airmodeThrottleThreshold) {
        dynamicIdleThrottleRaised = true;
    }
    const float maxIncrease = dynamicIdleThrottleRaised ? motorConfig()->dynamicIdleMaxIncrease * 0.001f : currentBatteryProfile->motor.throttleIdle * 0.01f;

    float error = motorConfig()->dynamicIdleMinRpm / 60.0f - minHz;
    // D on a smoothed copy of the speed, about 20 ms behind
    const float smoothedHz = dynamicIdleLastHz + 40.0f * dT * (minHz - dynamicIdleLastHz);
    const float d = (dynamicIdleLastHz - smoothedHz) * motorConfig()->dynamicIdleDGain * 0.0000003f / dT;
    dynamicIdleLastHz = smoothedHz;
    const float p = error * motorConfig()->dynamicIdlePGain * 0.00015f;
    // I rises fast and falls slowly
    error = MAX(-0.1f, error);
    dynamicIdleI = constrainf(dynamicIdleI + error * motorConfig()->dynamicIdleIGain * 0.01f * dT, 0.0f, maxIncrease);
    const float increase = constrainf(p + dynamicIdleI + d, 0.0f, maxIncrease);

    DEBUG_SET(DEBUG_DYN_IDLE, 0, MAX(-1000, lrintf(p * 10000)));
    DEBUG_SET(DEBUG_DYN_IDLE, 1, lrintf(dynamicIdleI * 10000));
    DEBUG_SET(DEBUG_DYN_IDLE, 2, lrintf(d * 10000));
    DEBUG_SET(DEBUG_DYN_IDLE, 3, lrintf(minHz * 10.0f));

    return increase;
}

// Out of line, mixTable() is FAST_CODE
static NOINLINE bool applyDynamicIdle(float dT)
{
    if (!motorConfig()->dynamicIdleMinRpm || !STATE(MULTIROTOR) || !isMotorProtocolDigital() || !dshotTelemetryIsActive()) {
        return false;
    }

    // The static idle unless most of every motor's replies decode
    const uint8_t minDecoded = dynamicIdleLinkOk ? DYNAMIC_IDLE_LEAVE_PERCENT : DYNAMIC_IDLE_ENTER_PERCENT;
    float minHz = 1e6f;
    for (int i = 0; i < motorCount; i++) {
        // A motor this profile keeps stopped, such as a VTOL pusher, would read 0 Hz
        if (currentMixer[i].throttle <= 0.0f) {
            continue;
        }
        const escFrameCounter_t *frames = escSensorFrameCounter(i);
        if (frames->lastWindowTotal < DYNAMIC_IDLE_MIN_REPLIES || frames->lastWindowSuccess < minDecoded) {
            dynamicIdleLinkOk = false;
            return false;
        }
        // A short run of lost replies reads 0 Hz, which the PID would take for a stopped motor and raise the idle
        // to its limit; the 1 s window above decides when the link is gone
        if (!dshotTelemetryIsFresh(i)) {
            continue;
        }
        minHz = MIN(minHz, dshotTelemetryGetFrequencyHz(i));
    }
    if (minHz == 1e6f) {
        return false;
    }
    dynamicIdleLinkOk = true;

    // Back after a pause (link, profile, override): smoothing and D start from the speed now, not from before it
    if (!dynamicIdleWasOn) {
        pt1FilterReset(&dynamicIdleHzLpf, minHz);
        dynamicIdleLastHz = minHz;
    }
    // dshotTelemetryGetFrequencyHz() is the raw last eRPM; Betaflight smooths each motor at 150 Hz before the minimum
    minHz = pt1FilterApply3(&dynamicIdleHzLpf, minHz, dT);

    // The throttle starts at the static idle: spread it over the range above the dynamic one, never below 1 %
    const int range = throttleRangeMax - motorConfig()->mincommand;
    const float throttle = MAX((mixerThrottleCommand - throttleIdleValue) / (float)(throttleRangeMax - throttleIdleValue), 0.01f);
    throttleRangeMin = MIN(motorConfig()->mincommand + 1 + lrintf(dynamicIdleIncrease(minHz, dT) * range), throttleRangeMax - 1);
    mixerThrottleCommand = throttleRangeMin + throttle * (throttleRangeMax - throttleRangeMin);
    return true;
}

// At low stick without airmode the mixer is skipped and the motors idle: the dynamic idle sets that idle too
static NOINLINE void applyDynamicIdleWhenStopped(float dT)
{
    if (getMotorStatus() != MOTOR_STOPPED_USER || motorValueWhenStopped != throttleIdleValue || feature(FEATURE_REVERSIBLE_MOTORS)) {
        return;
    }
    mixerThrottleCommand = throttleIdleValue;
    throttleRangeMax = getMaxThrottle();
    if (applyDynamicIdle(dT)) {
        dynamicIdleOn = true;
        for (int i = 0; i < motorCount; i++) {
            if (currentMixer[i].throttle > 0.0f) {
                motor[i] = lrintf(mixerThrottleCommand);
            }
        }
    }
}

static NOINLINE void dynamicIdleReset(void)
{
    dynamicIdleThrottleRaised = false;
    dynamicIdleLinkOk = false;
    dynamicIdleI = 0.0f;
    dynamicIdleLastHz = 0.0f;
    pt1FilterInit(&dynamicIdleHzLpf, DYNAMIC_IDLE_HZ_LPF, 0.0f);
}
#endif

static void applyTurtleModeToMotors(void) {

    if (ARMING_FLAG(ARMED)) {
        const float flipPowerFactor = ((float)currentBatteryProfile->motor.turtleModePowerFactor)/100.0f;
        const float stickDeflectionPitchAbs = ABS(((float) rcCommand[PITCH]) / 500.0f);
        const float stickDeflectionRollAbs = ABS(((float) rcCommand[ROLL]) / 500.0f);
        const float stickDeflectionYawAbs = ABS(((float) rcCommand[YAW]) / 500.0f);
        //deflection stick position

        const float stickDeflectionPitchExpo =
                flipPowerFactor * stickDeflectionPitchAbs + power3(stickDeflectionPitchAbs) * (1 - flipPowerFactor);
        const float stickDeflectionRollExpo =
                flipPowerFactor * stickDeflectionRollAbs + power3(stickDeflectionRollAbs) * (1 - flipPowerFactor);
        const float stickDeflectionYawExpo =
                flipPowerFactor * stickDeflectionYawAbs + power3(stickDeflectionYawAbs) * (1 - flipPowerFactor);

        float signPitch = rcCommand[PITCH] < 0 ? 1 : -1;
        float signRoll = rcCommand[ROLL] < 0 ? 1 : -1;
        float signYaw = (float)((rcCommand[YAW] < 0 ? 1 : -1) * (currentMixerConfig.motorDirectionInverted ? 1 : -1));

        float stickDeflectionLength = calc_length_pythagorean_2D(stickDeflectionPitchAbs, stickDeflectionRollAbs);
        float stickDeflectionExpoLength = calc_length_pythagorean_2D(stickDeflectionPitchExpo, stickDeflectionRollExpo);

        if (stickDeflectionYawAbs > MAX(stickDeflectionPitchAbs, stickDeflectionRollAbs)) {
            // If yaw is the dominant, disable pitch and roll
            stickDeflectionLength = stickDeflectionYawAbs;
            stickDeflectionExpoLength = stickDeflectionYawExpo;
            signRoll = 0;
            signPitch = 0;
        } else {
            // If pitch/roll dominant, disable yaw
            signYaw = 0;
        }

        const float cosPhi = (stickDeflectionLength > 0) ? (stickDeflectionPitchAbs + stickDeflectionRollAbs) /
                                                           (fast_fsqrtf(2.0f) * stickDeflectionLength) : 0;
        const float cosThreshold = fast_fsqrtf(3.0f) / 2.0f; // cos(PI/6.0f)

        if (cosPhi < cosThreshold) {
            // Enforce either roll or pitch exclusively, if not on diagonal
            if (stickDeflectionRollAbs > stickDeflectionPitchAbs) {
                signPitch = 0;
            } else {
                signRoll = 0;
            }
        }

        // Apply a reasonable amount of stick deadband
        const float crashFlipStickMinExpo =
                flipPowerFactor * CRASH_OVER_AFTER_CRASH_FLIP_STICK_MIN + power3(CRASH_OVER_AFTER_CRASH_FLIP_STICK_MIN) * (1 - flipPowerFactor);
        const float flipStickRange = 1.0f - crashFlipStickMinExpo;
        const float flipPower = MAX(0.0f, stickDeflectionExpoLength - crashFlipStickMinExpo) / flipStickRange;

        for (int i = 0; i < motorCount; ++i) {

            float motorOutputNormalised =
                    signPitch * currentMixer[i].pitch +
                    signRoll * currentMixer[i].roll +
                    signYaw * currentMixer[i].yaw;

            if (motorOutputNormalised < 0) {
                motorOutputNormalised = 0;
            }

            motorOutputNormalised = MIN(1.0f, flipPower * motorOutputNormalised);

            motor[i] = (int16_t)scaleRangef(motorOutputNormalised, 0, 1, motorConfig()->mincommand, getMaxThrottle());
        }
    } else {
        // Disarmed mode
        stopMotors();
    }
}
#endif

void FAST_CODE writeMotors(void)
{
#if !defined(SITL_BUILD)
    for (int i = 0; i < motorCount; i++) {
        uint16_t motorValue;
#ifdef USE_DSHOT
        if (isMotorProtocolDigital()) {
            // If we use DSHOT we need to convert motorValue to DSHOT ranges
            if (feature(FEATURE_REVERSIBLE_MOTORS)) {
                if (reversibleMotorsThrottleState == MOTOR_DIRECTION_FORWARD) {
                    motorValue = handleOutputScaling(
                        motor[i],
                        throttleRangeMin,
                        DSHOT_DISARM_COMMAND,
                        throttleRangeMin,
                        throttleRangeMax,
                        DSHOT_3D_DEADBAND_HIGH,
                        DSHOT_MAX_THROTTLE,
                        true
                    );
                } else {
                    motorValue = handleOutputScaling(
                        motor[i],
                        throttleRangeMax,
                        DSHOT_DISARM_COMMAND,
                        throttleRangeMin,
                        throttleRangeMax,
                        DSHOT_MIN_THROTTLE,
                        DSHOT_3D_DEADBAND_LOW,
                        false
                    );
                }
            }
            else {
                // While disarmed only the mixer stop value means motor off, so the
                // motor test can drive a motor below the configured idle. Armed,
                // the configured idle stays the threshold, except under dynamic
                // idle, whose low end can be below it.
                motorValue = handleOutputScaling(
                    motor[i],
                    (ARMING_FLAG(ARMED) && !isDynamicIdleOn()) ? throttleIdleValue : (motorZeroCommand + 1),
                    DSHOT_DISARM_COMMAND,
                    motorConfig()->mincommand,
                    getMaxThrottle(),
                    DSHOT_MIN_THROTTLE,
                    DSHOT_MAX_THROTTLE,
                    true
                );
            }
        }
        else
#endif
        {
            if (feature(FEATURE_REVERSIBLE_MOTORS)) {
                if (reversibleMotorsThrottleState == MOTOR_DIRECTION_FORWARD) {
                    motorValue = handleOutputScaling(
                        motor[i],
                        throttleRangeMin,
                        motor[i],
                        throttleRangeMin,
                        throttleRangeMax,
                        reversibleMotorsConfig()->deadband_high,
                        getMaxThrottle(),
                        true
                    );
                } else {
                    motorValue = handleOutputScaling(
                        motor[i],
                        throttleRangeMax,
                        motor[i],
                        throttleRangeMin,
                        throttleRangeMax,
                        motorConfig()->mincommand,
                        reversibleMotorsConfig()->deadband_low,
                        false
                    );
                }
            } else {
                motorValue = motor[i];
            }
        }

        pwmWriteMotor(i, motorValue);
    }
#endif
}

void writeAllMotors(int16_t mc)
{
    // Sends commands to all motors
    for (int i = 0; i < motorCount; i++) {
        motor[i] = mc;
    }
    writeMotors();
}

void stopMotors(void)
{
    writeAllMotors(feature(FEATURE_REVERSIBLE_MOTORS) ? reversibleMotorsConfig()->neutral : motorConfig()->mincommand);

    delay(50); // give the timers and ESCs a chance to react.
}

void stopPwmAllMotors(void)
{
#if !defined(SITL_BUILD)
    pwmShutdownPulsesForAllMotors(motorCount);
#endif

}

static int getReversibleMotorsThrottleDeadband(void)
{
    int directionValue;

    if (reversibleMotorsThrottleState == MOTOR_DIRECTION_BACKWARD) {
        directionValue = reversibleMotorsConfig()->deadband_low;
    } else {
        directionValue = reversibleMotorsConfig()->deadband_high;
    }

    return ifMotorstopFeatureEnabled() ? reversibleMotorsConfig()->neutral : directionValue;
}

void FAST_CODE mixTable(float dT)
{
    static float lastMixerThrottleCommand = 1000.0f;
#ifdef USE_DSHOT_BIDIR
    dynamicIdleWasOn = dynamicIdleOn;
    dynamicIdleOn = false;
#endif
#ifdef USE_DSHOT
    if (FLIGHT_MODE(TURTLE_MODE)) {
        applyTurtleModeToMotors();
        return;
    }
#endif
#ifdef USE_DEV_TOOLS
    bool isDisarmed = !ARMING_FLAG(ARMED) || systemConfig()->groundTestMode;
#else
    bool isDisarmed = !ARMING_FLAG(ARMED);
#endif
    bool motorStopIsActive = getMotorStatus() != MOTOR_RUNNING && !isDisarmed;
    if (isDisarmed || motorStopIsActive) {
        for (int i = 0; i < motorCount; i++) {
            motor[i] = isDisarmed ? motor_disarmed[i] : motorValueWhenStopped;
        }
#ifdef USE_DSHOT_BIDIR
        if (isDisarmed) {
            dynamicIdleReset();
        } else {
            applyDynamicIdleWhenStopped(dT);
        }
#endif
        mixerThrottleCommand = motor[0];
        lastMixerThrottleCommand = mixerThrottleCommand;
        return;
    }

    int16_t input[3];   // RPY, range [-500:+500]
    // Allow direct stick input to motors in passthrough mode on airplanes
    if (STATE(FIXED_WING_LEGACY) && FLIGHT_MODE(MANUAL_MODE)) {
        // Direct passthru from RX
        input[ROLL] = rcCommand[ROLL];
        input[PITCH] = rcCommand[PITCH];
        input[YAW] = rcCommand[YAW];
    }
    else {
        input[ROLL] = axisPID[ROLL];
        input[PITCH] = axisPID[PITCH];
        input[YAW] = axisPID[YAW];
        if (isMixerTransitionMixing) {
#ifdef USE_AUTO_TRANSITION
            const float activeAuthorityScale = mixerProfileAT.tailSitterManualTransition ? 1.0f :
                (isMultirotorTypePlatform(currentMixerConfig.platformType) ?
                    mixerATGetMcAuthorityScale() : mixerATGetFwAuthorityScale());
            input[ROLL] = input[ROLL] * (currentMixerConfig.transition_PID_mmix_multiplier_roll / 1000.0f) * activeAuthorityScale;
            input[PITCH] = input[PITCH] * (currentMixerConfig.transition_PID_mmix_multiplier_pitch / 1000.0f) * activeAuthorityScale;
            input[YAW] = input[YAW] * (currentMixerConfig.transition_PID_mmix_multiplier_yaw / 1000.0f) * activeAuthorityScale;
#else
            input[ROLL] = input[ROLL] * (currentMixerConfig.transition_PID_mmix_multiplier_roll / 1000.0f);
            input[PITCH] = input[PITCH] * (currentMixerConfig.transition_PID_mmix_multiplier_pitch / 1000.0f);
            input[YAW] = input[YAW] * (currentMixerConfig.transition_PID_mmix_multiplier_yaw / 1000.0f);
#endif
        }
#ifdef USE_AUTO_TRANSITION
        // Tailsitter authority also recovers after an abort, outside transition mixing.
        const float tailSitterAuthority = mixerATGetTailSitterMcAuthorityScale();
        input[ROLL] *= tailSitterAuthority;
        input[PITCH] *= tailSitterAuthority;
        input[YAW] *= tailSitterAuthority;
#endif
    }

#ifdef USE_AUTO_TRANSITION
    autoTransitionMotorMixState_t autoTransition = { 0 };

    if (isMixerTransitionMixing) {
        prepareAutoTransitionMotorMixState(&autoTransition);
    }
    updateTargetLiftMotorPreviewSession(&autoTransition);
#endif

    // Initial mixer concept by bdoiron74 reused and optimized for Air Mode
    int16_t rpyMix[MAX_SUPPORTED_MOTORS];
    int16_t rpyMixMax = 0; // assumption: symetrical about zero.
    int16_t rpyMixMin = 0;

    // motors for non-servo mixes
    for (int i = 0; i < motorCount; i++) {
#ifdef USE_AUTO_TRANSITION
        const bool currentMotorActive = currentMixer[i].throttle > 0.0f;
        rpyMix[i] = autoTransition.active ?
            getAutoTransitionRpyMix(i, input, &autoTransition) :
            (currentMotorActive ?
                (input[PITCH] * currentMixer[i].pitch +
                input[ROLL] * currentMixer[i].roll +
                -motorYawMultiplier * input[YAW] * currentMixer[i].yaw) * mixerScale :
                0);
#else
        rpyMix[i] =
            (input[PITCH] * currentMixer[i].pitch +
            input[ROLL] * currentMixer[i].roll +
            -motorYawMultiplier * input[YAW] * currentMixer[i].yaw) * mixerScale;
#endif

        if (rpyMix[i] > rpyMixMax) rpyMixMax = rpyMix[i];
        if (rpyMix[i] < rpyMixMin) rpyMixMin = rpyMix[i];
    }

    int16_t rpyMixRange = rpyMixMax - rpyMixMin;
    int16_t throttleRange;
    int16_t throttleMin, throttleMax;

    // Find min and max throttle based on condition.
#ifdef USE_PROGRAMMING_FRAMEWORK
    if (LOGIC_CONDITION_GLOBAL_FLAG(LOGIC_CONDITION_GLOBAL_FLAG_OVERRIDE_THROTTLE)) {
        throttleRangeMin = throttleIdleValue;
        throttleRangeMax = getMaxThrottle();
        mixerThrottleCommand = constrain(logicConditionValuesByType[LOGIC_CONDITION_OVERRIDE_THROTTLE], throttleRangeMin, throttleRangeMax);
    } else
#endif
    if (feature(FEATURE_REVERSIBLE_MOTORS)) {
        if (rcCommand[THROTTLE] >= (throttleDeadbandHigh) || STATE(SET_REVERSIBLE_MOTORS_FORWARD)) {
            /*
             * Throttle is above deadband, FORWARD direction
             */
            reversibleMotorsThrottleState = MOTOR_DIRECTION_FORWARD;
            throttleRangeMax = getMaxThrottle();
            throttleRangeMin = throttleDeadbandHigh;
            DISABLE_STATE(SET_REVERSIBLE_MOTORS_FORWARD);
        } else if (rcCommand[THROTTLE] <= throttleDeadbandLow) {
            /*
             * Throttle is below deadband, BACKWARD direction
             */
            reversibleMotorsThrottleState = MOTOR_DIRECTION_BACKWARD;
            throttleRangeMax = throttleDeadbandLow;
            throttleRangeMin = motorConfig()->mincommand;
        }

        motorValueWhenStopped = getReversibleMotorsThrottleDeadband();
        mixerThrottleCommand = constrain(rcCommand[THROTTLE], throttleRangeMin, throttleRangeMax);

#ifdef USE_DSHOT
        if(isMotorProtocolDigital() && reversibleMotorsThrottleState == MOTOR_DIRECTION_BACKWARD) {
            /*
             * We need to start the throttle output from stick input to start in the middle of the stick at the low and.
             * Without this, it's starting at the high side.
             */
            int throttleDistanceToMax = throttleRangeMax - rcCommand[THROTTLE];
            mixerThrottleCommand = throttleRangeMin + throttleDistanceToMax;
        }
#endif
    } else {
        mixerThrottleCommand = rcCommand[THROTTLE];
        throttleRangeMin = throttleIdleValue;
        throttleRangeMax = getMaxThrottle();
#ifdef USE_DSHOT_BIDIR
        dynamicIdleOn = applyDynamicIdle(dT);
#endif

        // Throttle scaling to limit max throttle when battery is full
#ifdef USE_PROGRAMMING_FRAMEWORK
        mixerThrottleCommand = ((mixerThrottleCommand - throttleRangeMin) * getThrottleScale(currentBatteryProfile->motor.throttleScale)) + throttleRangeMin;
#else
        mixerThrottleCommand = ((mixerThrottleCommand - throttleRangeMin) * currentBatteryProfile->motor.throttleScale) + throttleRangeMin;
#endif
        // Throttle compensation based on battery voltage
        if (feature(FEATURE_THR_VBAT_COMP) && isAmperageConfigured() && feature(FEATURE_VBAT)) {
            mixerThrottleCommand = MIN(throttleRangeMin + (mixerThrottleCommand - throttleRangeMin) * calculateThrottleCompensationFactor(), throttleRangeMax);
        }
    }

    throttleMin = throttleRangeMin;
    throttleMax = throttleRangeMax;
    throttleRange = throttleMax - throttleMin;

    // FW throttle rate limiter
    if (STATE(AIRPLANE) && throttleRateLimit) {
        const float deltaThrottle = mixerThrottleCommand - lastMixerThrottleCommand;
        const float throttleRate = deltaThrottle / dT;
        bool limitOutput = false;

        if (throttleRateLimit < 0.0f) {
            limitOutput = fabsf(throttleRate) > -throttleRateLimit;
        } else if (throttleRate > throttleRateLimit) {
            limitOutput = true;
        }

        if (limitOutput) {
            lastMixerThrottleCommand  += SIGN(throttleRate) * fabsf(throttleRateLimit) * dT;
            mixerThrottleCommand = lastMixerThrottleCommand;
        } else {
            lastMixerThrottleCommand = mixerThrottleCommand;
        }
    }

    #define THROTTLE_CLIPPING_FACTOR    0.33f
    motorMixRange = (float)rpyMixRange / (float)throttleRange;
    if (motorMixRange > 1.0f) {
        for (int i = 0; i < motorCount; i++) {
            rpyMix[i] /= motorMixRange;
        }

        // Allow some clipping on edges to soften correction response
        throttleMin = throttleMin + (throttleRange / 2) - (throttleRange * THROTTLE_CLIPPING_FACTOR / 2);
        throttleMax = throttleMin + (throttleRange / 2) + (throttleRange * THROTTLE_CLIPPING_FACTOR / 2);
    } else {
        throttleMin = MIN(throttleMin + (rpyMixRange / 2), throttleMin + (throttleRange / 2) - (throttleRange * THROTTLE_CLIPPING_FACTOR / 2));
        throttleMax = MAX(throttleMax - (rpyMixRange / 2), throttleMin + (throttleRange / 2) + (throttleRange * THROTTLE_CLIPPING_FACTOR / 2));
    }

    // Now add in the desired throttle, but keep in a range that doesn't clip adjusted
    // roll/pitch/yaw. This could move throttle down, but also up for those low throttle flips.
#ifdef USE_AUTO_TRANSITION
    const float transitionPusherScale = isMixerTransitionMixing ? mixerATGetPusherScale() : 1.0f;
#endif
    // FW emergency landing: no RPY on motors, differential thrust yaw must not lift one motor above the failsafe throttle
    const bool fwEmergencyLanding = STATE(AIRPLANE) && !isMixerTransitionMixing && navigationIsExecutingAnEmergencyLanding();

    for (int i = 0; i < motorCount; i++) {
        float motorThrottle = mixerThrottleCommand * currentMixer[i].throttle;
#ifdef USE_AUTO_TRANSITION
        const motorMixer_t *targetMixer = autoTransition.active ? &autoTransition.targetMotorMixer[i] : NULL;
        const bool currentMotorActive = currentMixer[i].throttle > 0.0f;
        const bool targetMotorActive = targetMixer && targetMixer->throttle > 0.0f;
        const bool sharedMotor = currentMotorActive && targetMotorActive;
        const bool currentMotorPlaceholder = currentMixer[i].throttle <= 0.0f && currentMixer[i].throttle > -1.05f;

        if (autoTransition.active && currentMotorActive) {
            if (mixerProfileAT.direction == MIXERAT_DIRECTION_TO_FW && autoTransition.currentProfileIsMultirotor) {
                if (sharedMotor && !autoTransition.targetProfileIsMultirotor) {
                    const float propulsionBlend = transitionPusherScale;
                    const float blendedThrottle = currentMixer[i].throttle * (1.0f - propulsionBlend) +
                        targetMixer->throttle * propulsionBlend;
                    motorThrottle = mixerThrottleCommand * blendedThrottle;
                } else {
                    motorThrottle *= mixerATGetLiftScale();
                }
            } else if (mixerProfileAT.direction == MIXERAT_DIRECTION_TO_MC && !autoTransition.currentProfileIsMultirotor) {
                if (sharedMotor && autoTransition.targetProfileIsMultirotor) {
                    const float mcBlend = 1.0f - transitionPusherScale;
                    const float blendedThrottle = currentMixer[i].throttle * transitionPusherScale +
                        targetMixer->throttle * mcBlend;
                    motorThrottle = mixerThrottleCommand * blendedThrottle;
                } else {
                    motorThrottle *= transitionPusherScale;
                }
            }
        }
#endif

        if (fwEmergencyLanding) {
            motor[i] = constrain(motorThrottle, throttleRangeMin, throttleRangeMax);
        } else {
            motor[i] = rpyMix[i] + constrain(motorThrottle, throttleMin, throttleMax);
        }

        if (failsafeIsActive()) {
            motor[i] = constrain(motor[i], motorConfig()->mincommand, getMaxThrottle());
        } else {
            motor[i] = constrain(motor[i], throttleRangeMin, throttleRangeMax);
        }

        //stop motors
        if (currentMixer[i].throttle <= 0.0f) {
            motor[i] = motorZeroCommand;
        }
#ifdef USE_AUTO_TRANSITION
        if (autoTransition.active &&
            mixerProfileAT.direction == MIXERAT_DIRECTION_TO_FW &&
            autoTransition.currentProfileIsMultirotor &&
            currentMotorPlaceholder &&
            targetMotorActive &&
            !autoTransition.targetProfileIsMultirotor) {
            // Smooth auto-transition pusher preview comes from the target FW
            // mixer rule. A zero current rule reserves the physical motor index.
            const float targetMotorThrottle = mixerThrottleCommand * targetMixer->throttle * transitionPusherScale;
            motor[i] = constrain(rpyMix[i] + constrain(targetMotorThrottle, throttleMin, throttleMax), throttleRangeMin, throttleRangeMax);
        } else if (autoTransition.active &&
            mixerProfileAT.direction == MIXERAT_DIRECTION_TO_MC &&
            !autoTransition.currentProfileIsMultirotor &&
            currentMotorPlaceholder &&
            targetMotorActive &&
            autoTransition.targetProfileIsMultirotor) {
            // Target MC lift preview uses the target MC mixer rule and target
            // MC PID preview. This avoids feeding active FW/PIFF PID into lift
            // motors while still allowing MC control to fade in before switch.
            const float targetMotorThrottle = mixerThrottleCommand * targetMixer->throttle * mixerATGetLiftScale();
            const int16_t targetMotorOutput = constrain(rpyMix[i] + constrain(targetMotorThrottle, throttleMin, throttleMax), throttleRangeMin, throttleRangeMax);
            motor[i] = getTargetLiftMotorPreviewOutput(i, motor[i], targetMotorOutput);
        }
#endif
        //spin stopped motors only in mixer transition mode
        if (isMixerTransitionMixing &&
#ifdef USE_AUTO_TRANSITION
            mixerProfileAT.phase != MIXERAT_PHASE_TAILSITTER_TO_MC_CAPTURE &&
#endif
            currentMixer[i].throttle <= -1.05f && currentMixer[i].throttle >= -2.0f &&
            !feature(FEATURE_REVERSIBLE_MOTORS)) {
#ifdef USE_AUTO_TRANSITION
            const float pusherTarget = -currentMixer[i].throttle * 1000.0f;
            const float pusherIdle = throttleRangeMin;
            motor[i] = pusherIdle + (pusherTarget - pusherIdle) * transitionPusherScale;
#else
            motor[i] = -currentMixer[i].throttle * 1000;
#endif
            motor[i] = constrain(motor[i], throttleRangeMin, throttleRangeMax);
        }
#ifdef USE_AUTO_TRANSITION
        int16_t postSwitchFadeOutput = 0;
        if (mixerProfileAT.phase == MIXERAT_PHASE_POST_SWITCH_FADE &&
            mixerATGetPostSwitchFadeMotorOutput(i, motorZeroCommand, motor[i], &postSwitchFadeOutput)) {
            motor[i] = constrain(postSwitchFadeOutput, motorZeroCommand, getMaxThrottle());
        }
#endif
    }
}

int16_t getThrottlePercent(bool useScaled)
{
    int16_t thr = constrain(mixerThrottleCommand, PWM_RANGE_MIN, PWM_RANGE_MAX);

    if (useScaled) {
        // Under dynamic idle the command is spread over the range above its moving low end
        const int low = isDynamicIdleOn() ? throttleRangeMin : throttleIdleValue;
        thr = (thr - low) * 100 / (getMaxThrottle() - low);
    } else {
        thr = (rxGetChannelValue(THROTTLE) - PWM_RANGE_MIN) * 100 / (PWM_RANGE_MAX - PWM_RANGE_MIN);
    }
    // Below idle (disarmed, motor stop) it would go negative: MSP, iBus and MAVLink send it unsigned
    return MAX(thr, 0);
}

uint16_t setDesiredThrottle(uint16_t throttle, bool allowMotorStop)
{
    const uint16_t throttleIdleValue = getThrottleIdleValue();

    if (allowMotorStop && throttle < throttleIdleValue) {
        ENABLE_STATE(NAV_MOTOR_STOP_OR_IDLE);
        return throttle;
    }
    return constrain(throttle, throttleIdleValue, getMaxThrottle());
}

motorStatus_e getMotorStatus(void)
{
    if (STATE(NAV_MOTOR_STOP_OR_IDLE)) {
        return MOTOR_STOPPED_AUTO;
    }

    const bool fixedWingOrAirmodeNotActive = STATE(FIXED_WING_LEGACY) || !STATE(AIRMODE_ACTIVE);

    if (throttleStickIsLow() && fixedWingOrAirmodeNotActive && !isFixedwingAutoSpeedActive()) {
        if ((navConfig()->general.flags.nav_overrides_motor_stop == NOMS_OFF_ALWAYS) && failsafeIsActive()) {
            // If we are in failsafe and user was holding stick low before it was triggered and nav_overrides_motor_stop is set to OFF_ALWAYS
            // and either on a plane or on a quad with inactive airmode - stop motor
            return MOTOR_STOPPED_USER;

        } else if (!failsafeIsActive()) {
            // If user is holding stick low, we are not in failsafe and either on a plane or on a quad with inactive
            // airmode - we need to check if we are allowing navigation to override MOTOR_STOP

            switch (navConfig()->general.flags.nav_overrides_motor_stop) {
                case NOMS_ALL_NAV:
                    return navigationRequiresAutoThrottleMode() ? MOTOR_RUNNING : MOTOR_STOPPED_USER;

                case NOMS_AUTO_ONLY:
                    return navigationIsFlyingAutonomousMode() ? MOTOR_RUNNING : MOTOR_STOPPED_USER;

                case NOMS_OFF:
                default:
                    return MOTOR_STOPPED_USER;
            }
        }
    }

    return MOTOR_RUNNING;
}

void loadPrimaryMotorMixer(void) {
    for (int i = 0; i < MAX_SUPPORTED_MOTORS; i++) {
        currentMixer[i] = *primaryMotorMixer(i);
    }
}

bool areMotorsRunning(void)
{
    if (ARMING_FLAG(ARMED)) {
        return true;
    } else {
        for (int i = 0; i < motorCount; i++) {
            if (motor_disarmed[i] != motorZeroCommand) {
                return true;
            }
        }
    }

    return false;
}

bool areMotorsStopped(void)
{
    return motor[0] == motorZeroCommand;
}

uint16_t getMaxThrottle(void) {

    static uint16_t throttle = 0;

    if (throttle == 0) {
        if (STATE(ROVER) || STATE(BOAT)) {
            throttle = MAX_THROTTLE_ROVER;
        } else {
            throttle = MAX_THROTTLE;
        }
    }

    return throttle;
}
