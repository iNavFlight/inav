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
#include <stdlib.h>
#include <string.h>

#include "platform.h"

#include "build/debug.h"
#include "build/build_config.h"

#include "common/axis.h"
#include "common/filter.h"
#include "common/maths.h"
#include "programming/global_variables.h"
#include "programming/logic_condition.h"

#include "config/config_reset.h"
#include "config/feature.h"
#include "config/parameter_group.h"
#include "config/parameter_group_ids.h"

#include "drivers/pwm_output.h"
#include "drivers/pwm_mapping.h"
#include "drivers/time.h"
#include "drivers/gimbal_common.h"
#include "drivers/headtracker_common.h"

#include "fc/config.h"
#include "fc/fc_core.h"
#include "fc/rc_controls.h"
#include "fc/rc_modes.h"
#include "fc/runtime_config.h"
#include "fc/control_profile.h"
#include "fc/settings.h"

#include "flight/imu.h"
#include "flight/mixer.h"
#include "flight/mixer_profile.h"
#include "flight/mixer_transition_logic.h"
#include "flight/pid.h"
#include "flight/servos.h"

#include "io/gps.h"

#include "rx/rx.h"

#include "sensors/gyro.h"

PG_REGISTER_WITH_RESET_TEMPLATE(servoConfig_t, servoConfig, PG_SERVO_CONFIG, 3);

PG_RESET_TEMPLATE(servoConfig_t, servoConfig,
    .servoCenterPulse = SETTING_SERVO_CENTER_PULSE_DEFAULT,
    .servoPwmRate = SETTING_SERVO_PWM_RATE_DEFAULT,             // Default for analog servos
    .servo_lowpass_freq = SETTING_SERVO_LPF_HZ_DEFAULT,         // Default servo update rate is 50Hz, everything above Nyquist frequency (25Hz) is going to fold and cause distortions
    .servo_protocol = SETTING_SERVO_PROTOCOL_DEFAULT,
    .flaperon_throw_offset = SETTING_FLAPERON_THROW_OFFSET_DEFAULT,
    .tri_unarmed_servo = SETTING_TRI_UNARMED_SERVO_DEFAULT,
    .servo_autotrim_rotation_limit = SETTING_SERVO_AUTOTRIM_ROTATION_LIMIT_DEFAULT
);


void Reset_servoMixers(servoMixer_t *instance)
{
    for (int i = 0; i < MAX_SERVO_RULES; i++){
        RESET_CONFIG(servoMixer_t, &instance[i],
            .targetChannel = 0,
            .inputSource = 0,
            .rate = 0,
            .speed = 0
#ifdef USE_PROGRAMMING_FRAMEWORK
            ,.conditionId = -1
#endif
        );
    }
}

PG_REGISTER_ARRAY_WITH_RESET_FN(servoParam_t, MAX_SUPPORTED_SERVOS, servoParams, PG_SERVO_PARAMS, 3);

void pgResetFn_servoParams(servoParam_t *instance)
{
    for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
        RESET_CONFIG(servoParam_t, &instance[i],
            .min = DEFAULT_SERVO_MIN,
            .max = DEFAULT_SERVO_MAX,
            .middle = DEFAULT_SERVO_MIDDLE,
            .rate = 100
        );
    }
}

int16_t servo[MAX_SUPPORTED_SERVOS];

static uint8_t servoRuleCount = 0;
static servoMixer_t currentServoMixer[MAX_SERVO_RULES];
#ifdef USE_AUTO_TRANSITION
static uint32_t targetTransitionServoPreviewCaptureMask = 0;
static int targetTransitionServoPreviewTargetProfileIndex = -1;
static mixerProfileATDirection_e targetTransitionServoPreviewDirection = MIXERAT_DIRECTION_NONE;
static int16_t targetTransitionServoPreviewCapturedOutput[MAX_SUPPORTED_SERVOS];
static int16_t vtolTransitionServoDebugPreHandoff[MAX_SUPPORTED_SERVOS];
static int16_t vtolTransitionServoDebugPostHandoff[MAX_SUPPORTED_SERVOS];
#endif
/*
//Was used to keep track of servo rules in all mixer_profile, In order to Apply mixer speed limit when rules turn off
static servoMixer_t currentServoMixer[MAX_SERVO_RULES*MAX_MIXER_PROFILE_COUNT];
static bool currentServoMixerActivative[MAX_SERVO_RULES*MAX_MIXER_PROFILE_COUNT]; // if true, the rule is used by current servo mixer
*/

static bool servoOutputEnabled;

static bool mixerUsesServos;
static uint8_t minServoIndex;
static uint8_t maxServoIndex;

static biquadFilter_t servoFilter[MAX_SUPPORTED_SERVOS];
static bool servoFilterIsSet;

static servoMetadata_t servoMetadata[MAX_SUPPORTED_SERVOS];
static rateLimitFilter_t servoSpeedLimitFilter[MAX_SERVO_RULES];
static bool carryOverServoSpeedLimitsOnNextLoad = true;

STATIC_FASTRAM pt1Filter_t rotRateFilter;
STATIC_FASTRAM pt1Filter_t targetRateFilter;

int16_t getFlaperonDirection(uint8_t servoPin)
{
    if (servoPin == SERVO_FLAPPERON_2) {
        return -1;
    } else {
        return 1;
    }
}

/*
 * Compute scaling factor for upper and lower servo throw
 */
void servoComputeScalingFactors(uint8_t servoIndex) {
    servoMetadata[servoIndex].scaleMax = (servoParams(servoIndex)->max - servoParams(servoIndex)->middle) / 500.0f;
    servoMetadata[servoIndex].scaleMin = (servoParams(servoIndex)->middle - servoParams(servoIndex)->min) / 500.0f;
}

void computeServoCount(void)
{
    static bool firstRun = true;
    if (!firstRun) {
        return;
    }
    minServoIndex = 255;
    maxServoIndex = 0;
    for (int j = 0; j < MAX_MIXER_PROFILE_COUNT; j++) {
        for (int i = 0; i < MAX_SERVO_RULES; i++) {
            // check if done
            if (mixerServoMixersByIndex(j)[i].rate == 0){
                break;
            }
            // The servo index range is used to index servo[]
            if (mixerServoMixersByIndex(j)[i].targetChannel >= MAX_SUPPORTED_SERVOS) {
                continue;
            }
            if (mixerServoMixersByIndex(j)[i].targetChannel < minServoIndex) {
                minServoIndex = mixerServoMixersByIndex(j)[i].targetChannel;
            }

            if (mixerServoMixersByIndex(j)[i].targetChannel > maxServoIndex) {
                maxServoIndex = mixerServoMixersByIndex(j)[i].targetChannel;
            }
            mixerUsesServos = true;
        }
    }
    firstRun = false;
}

void servosInit(void)
{
    // give all servos a default command
    for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
        servo[i] = servoParams(i)->middle;
    }

    /*
     * load mixer
     */
    computeServoCount();
    loadCustomServoMixer();

    // If there are servo rules after all, update variables
    if (mixerUsesServos) {
        servoOutputEnabled = true;
    }

    for (uint8_t i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
        servoComputeScalingFactors(i);
    }

    // Initialise filters
    pt1FilterSetCutoff(&rotRateFilter, SERVO_AUTOTRIM_FILTER_CUTOFF);
    pt1FilterSetCutoff(&targetRateFilter, SERVO_AUTOTRIM_FILTER_CUTOFF);
}

int getServoCount(void)
{
    if (mixerUsesServos) {
        return 1 + maxServoIndex - minServoIndex;
    }
    else {
        return 0;
    }
}

bool servoMixerInputSupported(int inputSource)
{
#ifndef USE_34CHANNELS
    // servoMixer() fills these inputs only on 34-channel targets
    if (inputSource >= INPUT_RC_CH19 && inputSource <= INPUT_RC_CH34) {
        return false;
    }
#endif
    return inputSource >= 0 && inputSource < INPUT_SOURCE_COUNT;
}

bool servoMixerRulesValid(void)
{
    for (int profile = 0; profile < MAX_MIXER_PROFILE_COUNT; profile++) {
        const servoMixer_t *rules = mixerServoMixersByIndex(profile);
        for (int i = 0; i < MAX_SERVO_RULES && rules[i].rate != 0; i++) {
            if (rules[i].targetChannel >= MAX_SUPPORTED_SERVOS || !servoMixerInputSupported(rules[i].inputSource)) {
                return false;
            }
        }
    }
    return true;
}

void loadCustomServoMixer(void)
{

    //move the rate filter to new servo rules
    int movefilterCount = 0;
    static servoMixerSwitch_t servoMixerSwitchHelper[MAX_SERVO_RULES_SWITCH_CARRY]; // helper to keep track of servoSpeedLimitFilter of servo rules
    memset(servoMixerSwitchHelper, 0, sizeof(servoMixerSwitchHelper));
    // Profile hot-switches normally preserve speed-limited rule outputs so old
    // rules can decay smoothly. Direct switches can opt out for an immediate
    // target-profile response.
    if (carryOverServoSpeedLimitsOnNextLoad) {
        for (int i = 0; i < servoRuleCount; i++) {
            if (movefilterCount >= MAX_SERVO_RULES_SWITCH_CARRY) {
                break;
            }
            // carry helper rules too, they still hold the decaying output of an earlier switch
            if(currentServoMixer[i].speed != 0 && fabsf(servoSpeedLimitFilter[i].state) > 0.01f) {
                servoMixerSwitchHelper[movefilterCount].targetChannel = currentServoMixer[i].targetChannel;
                servoMixerSwitchHelper[movefilterCount].speed = currentServoMixer[i].speed;
                servoMixerSwitchHelper[movefilterCount].rate = currentServoMixer[i].rate;
                servoMixerSwitchHelper[movefilterCount].speedLimitFilterState = servoSpeedLimitFilter[i].state;
                movefilterCount++;
            }
        }
    }
    carryOverServoSpeedLimitsOnNextLoad = true;

    servoRuleCount = 0;
    memset(currentServoMixer, 0, sizeof(currentServoMixer));

    // load custom mixer into currentServoMixer
    for (int i = 0; i < MAX_SERVO_RULES; i++) {
        // check if done
        if (customServoMixers(i)->rate == 0){
            break;
        }
        // Arming is blocked while such a rule exists; see servoMixerRulesValid()
        if (customServoMixers(i)->targetChannel >= MAX_SUPPORTED_SERVOS || !servoMixerInputSupported(customServoMixers(i)->inputSource)) {
            continue;
        }
        currentServoMixer[servoRuleCount] = *customServoMixers(i);
        servoSpeedLimitFilter[servoRuleCount].state = 0;
        servoRuleCount++;
    }

    // add servo rules to handle the rate limit filter
    for (int i = 0; i < movefilterCount; i++) {
        if (servoRuleCount >= MAX_SERVO_RULES) {
            break; // prevent overflow
        }
        currentServoMixer[servoRuleCount].targetChannel = servoMixerSwitchHelper[i].targetChannel;
        currentServoMixer[servoRuleCount].speed = servoMixerSwitchHelper[i].speed;
        currentServoMixer[servoRuleCount].rate = servoMixerSwitchHelper[i].rate;
        currentServoMixer[servoRuleCount].inputSource = INPUT_MIXER_SWITCH_HELPER; // no input
        servoSpeedLimitFilter[servoRuleCount].state = servoMixerSwitchHelper[i].speedLimitFilterState;
        servoRuleCount++;
    }
}

void servoMixerSetCarryoverOnNextLoad(bool enabled)
{
    carryOverServoSpeedLimitsOnNextLoad = enabled;
}

static void filterServos(void)
{
    if (servoConfig()->servo_lowpass_freq) {
        // Initialize servo lowpass filter (servos are calculated at looptime rate)
        if (!servoFilterIsSet) {
            for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
                biquadFilterInitLPF(&servoFilter[i], servoConfig()->servo_lowpass_freq, getLooptime());
                biquadFilterReset(&servoFilter[i], servo[i]);
            }
            servoFilterIsSet = true;
        }

        for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
            // Apply servo lowpass filter and do sanity cheching
            servo[i] = (int16_t)lrintf(biquadFilterApply(&servoFilter[i], (float)servo[i]));
        }
    }

    for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
        servo[i] = constrain(servo[i], servoParams(i)->min, servoParams(i)->max);
    }
}

#ifdef USE_AUTO_TRANSITION
static bool isAutoTransitionTargetInputSource(const uint8_t inputSource)
{
    return inputSource >= INPUT_AUTOTRANSITION_TARGET_STABILIZED_ROLL &&
           inputSource <= INPUT_AUTOTRANSITION_TARGET_STABILIZED_YAW_MINUS;
}

static uint16_t packServoDebugOutput(int16_t output)
{
    return constrain(output - 900, 0, 0x7FF);
}

static uint32_t packVtolTransitionServoDebug(const uint8_t servoIndex)
{
    uint8_t flags = 0;

    if (vtolTransitionServoDebugPreHandoff[servoIndex] != vtolTransitionServoDebugPostHandoff[servoIndex]) {
        flags |= 1 << 0;
    }

    if ((mixerProfileAT.servoHandoffMask & (1U << servoIndex)) != 0) {
        flags |= 1 << 1;
    }

    if ((targetTransitionServoPreviewCaptureMask & (1U << servoIndex)) != 0) {
        flags |= 1 << 2;
    }

    return ((uint32_t)servoIndex & 0xFU) |
           ((uint32_t)packServoDebugOutput(vtolTransitionServoDebugPreHandoff[servoIndex]) << 4) |
           ((uint32_t)packServoDebugOutput(vtolTransitionServoDebugPostHandoff[servoIndex]) << 15) |
           ((uint32_t)flags << 26);
}

static int16_t vtolTransitionServoDebugActivity(const uint8_t servoIndex)
{
    const int16_t middle = servoParams(servoIndex)->middle;
    const int16_t preDelta = ABS(vtolTransitionServoDebugPreHandoff[servoIndex] - middle);
    const int16_t postDelta = ABS(vtolTransitionServoDebugPostHandoff[servoIndex] - middle);
    const int16_t handoffDelta = ABS(vtolTransitionServoDebugPostHandoff[servoIndex] - vtolTransitionServoDebugPreHandoff[servoIndex]);

    return MAX(MAX(preDelta, postDelta), handoffDelta);
}

int32_t servoMixerGetVtolTransitionDebug(const uint8_t slot)
{
    uint8_t bestIndex[2] = { 0, 0 };
    int16_t bestActivity[2] = { -1, -1 };

    for (uint8_t i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
        const int16_t activity = vtolTransitionServoDebugActivity(i);

        if (activity > bestActivity[0]) {
            bestActivity[1] = bestActivity[0];
            bestIndex[1] = bestIndex[0];
            bestActivity[0] = activity;
            bestIndex[0] = i;
        } else if (activity > bestActivity[1]) {
            bestActivity[1] = activity;
            bestIndex[1] = i;
        }
    }

    return (int32_t)packVtolTransitionServoDebug(bestIndex[slot > 0 ? 1 : 0]);
}

static bool isTransitionServoPreviewInputSource(const uint8_t inputSource)
{
    return inputSource == INPUT_MAX ||
           inputSource == INPUT_MIXER_TRANSITION;
}

static bool servoRuleConditionIsActive(const servoMixer_t *rule)
{
#ifdef USE_PROGRAMMING_FRAMEWORK
    return logicConditionGetValue(rule->conditionId);
#else
    UNUSED(rule);
    return true;
#endif
}

static bool servoProfileHasTargetInputSource(const servoMixer_t *rules, const uint8_t targetChannel, const uint8_t inputSource)
{
    for (int i = 0; i < MAX_SERVO_RULES; i++) {
        const servoMixer_t *rule = &rules[i];

        if (rule->rate == 0) {
            break;
        }

        if (rule->targetChannel == targetChannel &&
            rule->inputSource == inputSource &&
            servoRuleConditionIsActive(rule)) {
            return true;
        }
    }

    return false;
}

static void resetTargetTransitionServoPreviewCapture(void)
{
    targetTransitionServoPreviewCaptureMask = 0;
    targetTransitionServoPreviewTargetProfileIndex = -1;
    targetTransitionServoPreviewDirection = MIXERAT_DIRECTION_NONE;
    memset(targetTransitionServoPreviewCapturedOutput, 0, sizeof(targetTransitionServoPreviewCapturedOutput));
}

static void updateTargetTransitionServoPreviewSession(void)
{
    if (!isMixerTransitionMixing ||
        !mixerATIsActive() ||
        mixerProfileAT.tailSitterManualTransition ||
        mixerProfileAT.phase != MIXERAT_PHASE_TRANSITIONING ||
        nextMixerProfileIndex < 0 ||
        nextMixerProfileIndex >= MAX_MIXER_PROFILE_COUNT) {
        resetTargetTransitionServoPreviewCapture();
        return;
    }

    if (targetTransitionServoPreviewTargetProfileIndex != nextMixerProfileIndex ||
        targetTransitionServoPreviewDirection != mixerProfileAT.direction) {
        resetTargetTransitionServoPreviewCapture();
        targetTransitionServoPreviewTargetProfileIndex = nextMixerProfileIndex;
        targetTransitionServoPreviewDirection = mixerProfileAT.direction;
    }
}

static bool servoNeedsTargetTransitionPreview(const uint8_t targetChannel)
{
    if (!currentMixerConfig.vtolTransitionDynamicMixer ||
        mixerProfileAT.tailSitterManualTransition ||
        currentMixerConfig.vtolTransitionScaleRampTimeMs == 0 ||
        !isMixerTransitionMixing ||
        !mixerATIsActive() ||
        mixerProfileAT.phase != MIXERAT_PHASE_TRANSITIONING ||
        mixerProfileAT.hotSwitchDone ||
        mixerProfileAT.direction != MIXERAT_DIRECTION_TO_MC ||
        nextMixerProfileIndex < 0 ||
        nextMixerProfileIndex >= MAX_MIXER_PROFILE_COUNT ||
        !isMultirotorTypePlatform(mixerConfigByIndex(nextMixerProfileIndex)->platformType) ||
        targetChannel >= MAX_SUPPORTED_SERVOS) {
        return false;
    }

    const servoMixer_t *currentRules = mixerServoMixersByIndex(currentMixerProfileIndex);
    const servoMixer_t *targetRules = mixerServoMixersByIndex(nextMixerProfileIndex);

    return !servoProfileHasTargetInputSource(currentRules, targetChannel, INPUT_MIXER_TRANSITION) &&
           servoProfileHasTargetInputSource(targetRules, targetChannel, INPUT_MIXER_TRANSITION);
}

#endif

static int16_t applyServoOutputScaling(const uint8_t servoIndex, int32_t servoOutput)
{
    servoOutput = ((int32_t)servoParams(servoIndex)->rate * servoOutput) / 100L;

    if (servoOutput > 0) {
        servoOutput = (int16_t)(servoOutput * servoMetadata[servoIndex].scaleMax);
    } else {
        servoOutput = (int16_t)(servoOutput * servoMetadata[servoIndex].scaleMin);
    }

    servoOutput += servoParams(servoIndex)->middle;
    return constrain(servoOutput, servoParams(servoIndex)->min, servoParams(servoIndex)->max);
}

#ifdef USE_AUTO_TRANSITION
static bool getTargetTransitionServoPreviewOutput(const uint8_t targetChannel, const int16_t input[INPUT_SOURCE_COUNT], int16_t *output)
{
    if (nextMixerProfileIndex < 0 ||
        nextMixerProfileIndex >= MAX_MIXER_PROFILE_COUNT ||
        targetChannel >= MAX_SUPPORTED_SERVOS) {
        return false;
    }

    const servoMixer_t *targetRules = mixerServoMixersByIndex(nextMixerProfileIndex);
    bool hasPreviewRule = false;
    int32_t servoOutput = 0;

    for (int i = 0; i < MAX_SERVO_RULES; i++) {
        const servoMixer_t *rule = &targetRules[i];

        if (rule->rate == 0) {
            break;
        }

        if (rule->targetChannel != targetChannel ||
            !isTransitionServoPreviewInputSource(rule->inputSource) ||
            !servoRuleConditionIsActive(rule)) {
            continue;
        }

        hasPreviewRule = true;
        servoOutput += ((int32_t)input[rule->inputSource] * rule->rate) / 100;
    }

    if (!hasPreviewRule) {
        return false;
    }

    *output = applyServoOutputScaling(targetChannel, servoOutput);
    return true;
}

static float getTargetTransitionServoPreviewProgress(const int16_t transitionServoInput)
{
    return constrainf((500.0f - transitionServoInput) / 500.0f, 0.0f, 1.0f);
}

static bool getTargetTransitionServoPreviewMixedOutput(const uint8_t targetChannel, const int16_t input[INPUT_SOURCE_COUNT], const int16_t currentOutput, int16_t *output)
{
    if (!servoNeedsTargetTransitionPreview(targetChannel)) {
        return false;
    }

    const uint32_t targetMask = 1U << targetChannel;
    if ((targetTransitionServoPreviewCaptureMask & targetMask) == 0) {
        targetTransitionServoPreviewCapturedOutput[targetChannel] = currentOutput;
        targetTransitionServoPreviewCaptureMask |= targetMask;
    }

    int16_t targetOutput = 0;
    if (!getTargetTransitionServoPreviewOutput(targetChannel, input, &targetOutput)) {
        return false;
    }

    *output = mixerTransitionBlendCapturedServoOutput(
        targetTransitionServoPreviewCapturedOutput[targetChannel],
        targetOutput,
        getTargetTransitionServoPreviewProgress(input[INPUT_MIXER_TRANSITION]));
    return true;
}

#endif

static bool isStabilizedAxisInputSource(const uint8_t inputSource)
{
    switch (inputSource) {
    case INPUT_STABILIZED_ROLL:
    case INPUT_STABILIZED_PITCH:
    case INPUT_STABILIZED_YAW:
    case INPUT_STABILIZED_ROLL_PLUS:
    case INPUT_STABILIZED_ROLL_MINUS:
    case INPUT_STABILIZED_PITCH_PLUS:
    case INPUT_STABILIZED_PITCH_MINUS:
    case INPUT_STABILIZED_YAW_PLUS:
    case INPUT_STABILIZED_YAW_MINUS:
        return true;
    default:
        return false;
    }
}

#ifdef USE_AUTO_TRANSITION
static int getAutoTransitionServoProfileIndex(void)
{
    if (isMultirotorTypePlatform(currentMixerConfig.platformType)) {
        return currentMixerProfileIndex;
    }

    if (nextMixerProfileIndex >= 0 &&
        nextMixerProfileIndex < MAX_MIXER_PROFILE_COUNT &&
        isMultirotorTypePlatform(mixerConfigByIndex(nextMixerProfileIndex)->platformType)) {
        return nextMixerProfileIndex;
    }

    return -1;
}

static void collectAutoTransitionServoTargets(bool targets[MAX_SUPPORTED_SERVOS])
{
    memset(targets, 0, MAX_SUPPORTED_SERVOS * sizeof(targets[0]));

    const int profileIndex = getAutoTransitionServoProfileIndex();
    if (profileIndex < 0) {
        return;
    }

    for (int i = 0; i < MAX_SERVO_RULES; i++) {
        const servoMixer_t *rule = &mixerServoMixersByIndex(profileIndex)[i];

        if (rule->rate == 0) {
            break;
        }

        if (!isAutoTransitionTargetInputSource(rule->inputSource)) {
            continue;
        }

#ifdef USE_PROGRAMMING_FRAMEWORK
        if (!logicConditionGetValue(rule->conditionId)) {
            continue;
        }
#endif

        if (rule->targetChannel < MAX_SUPPORTED_SERVOS) {
            targets[rule->targetChannel] = true;
        }
    }
}
#endif

void writeServos(void)
{
    filterServos();

#if !defined(SITL_BUILD)
    int servoIndex = 0;
    bool zeroServoValue = false;

    /*
     * in case of tricopters, there might me a need to zero servo output when unarmed
     */
    if (currentMixerConfig.platformType == PLATFORM_TRICOPTER && !ARMING_FLAG(ARMED) && !servoConfig()->tri_unarmed_servo) {
        zeroServoValue = true;
    }

    for (int i = minServoIndex; i <= maxServoIndex; i++) {
        if (zeroServoValue) {
            pwmWriteServo(servoIndex++, 0);
        } else {
            pwmWriteServo(servoIndex++, servo[i]);
        }
    }
#endif
}

void servoMixer(float dT)
{
    int16_t input[INPUT_SOURCE_COUNT]; // Range [-500:+500]
#ifdef USE_AUTO_TRANSITION
    const bool autoTransitionInputsActive = isMixerTransitionMixing &&
                                            mixerATIsActive() &&
                                            !mixerProfileAT.tailSitterManualTransition &&
                                            mixerProfileAT.direction != MIXERAT_DIRECTION_NONE;
    const bool autoTransitionTargetPreviewActive = autoTransitionInputsActive &&
                                                   mixerProfileAT.direction == MIXERAT_DIRECTION_TO_FW;
    const bool scaleCurrentFwServoRules = autoTransitionInputsActive &&
                                          mixerProfileAT.direction == MIXERAT_DIRECTION_TO_MC &&
                                          !isMultirotorTypePlatform(currentMixerConfig.platformType);
    const float currentFwServoScale = currentMixerConfig.vtolTransitionDynamicMixer ? mixerATGetFwAuthorityScale() : 1.0f;
    bool autoTransitionServoTargets[MAX_SUPPORTED_SERVOS];

    if (scaleCurrentFwServoRules) {
        collectAutoTransitionServoTargets(autoTransitionServoTargets);
    } else {
        memset(autoTransitionServoTargets, 0, sizeof(autoTransitionServoTargets));
    }
#endif

    if (FLIGHT_MODE(MANUAL_MODE)) {
        input[INPUT_STABILIZED_ROLL] = getRcCommandOverride(rcCommand, FD_ROLL);
        input[INPUT_STABILIZED_PITCH] = getRcCommandOverride(rcCommand, FD_PITCH);
        input[INPUT_STABILIZED_YAW] = getRcCommandOverride(rcCommand, FD_YAW);
    } else {
        // Assisted modes (gyro only or gyro+acc according to AUX configuration in Gui
        input[INPUT_STABILIZED_ROLL] = axisPID[ROLL];
        input[INPUT_STABILIZED_PITCH] = axisPID[PITCH];
        input[INPUT_STABILIZED_YAW] = axisPID[YAW];

#ifdef USE_AUTO_TRANSITION
        const float tailSitterAuthority = mixerATGetTailSitterMcAuthorityScale();
        input[INPUT_STABILIZED_ROLL] *= tailSitterAuthority;
        input[INPUT_STABILIZED_PITCH] *= tailSitterAuthority;
        input[INPUT_STABILIZED_YAW] *= tailSitterAuthority;
#endif

        // Reverse yaw servo when inverted in 3D mode only for multirotor and tricopter
        if (feature(FEATURE_REVERSIBLE_MOTORS) && (rxGetChannelValue(THROTTLE) < PWM_RANGE_MIDDLE) &&
        (currentMixerConfig.platformType == PLATFORM_MULTIROTOR || currentMixerConfig.platformType == PLATFORM_TRICOPTER)) {
            input[INPUT_STABILIZED_YAW] *= -1;
        }
    }

#ifdef USE_AUTO_TRANSITION
    // These preview inputs are only for pre-switch FW servo handoff.
    // In FW->MC the same marked rules are used only as identifiers so the
    // currently active FW servo rules can fade out; they do not become MC
    // lift-motor stabilisation sources.
    input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_ROLL] = autoTransitionTargetPreviewActive ? getAutoTransitionTargetStabilizedInput(FD_ROLL) : 0;
    input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_PITCH] = autoTransitionTargetPreviewActive ? getAutoTransitionTargetStabilizedInput(FD_PITCH) : 0;
    input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_YAW] = autoTransitionTargetPreviewActive ? getAutoTransitionTargetStabilizedInput(FD_YAW) : 0;
#endif

    input[INPUT_STABILIZED_ROLL_PLUS] = constrain(input[INPUT_STABILIZED_ROLL], 0, 1000);
    input[INPUT_STABILIZED_ROLL_MINUS] = constrain(input[INPUT_STABILIZED_ROLL], -1000, 0);
    input[INPUT_STABILIZED_PITCH_PLUS] = constrain(input[INPUT_STABILIZED_PITCH], 0, 1000);
    input[INPUT_STABILIZED_PITCH_MINUS] = constrain(input[INPUT_STABILIZED_PITCH], -1000, 0);
    input[INPUT_STABILIZED_YAW_PLUS] = constrain(input[INPUT_STABILIZED_YAW], 0, 1000);
    input[INPUT_STABILIZED_YAW_MINUS] = constrain(input[INPUT_STABILIZED_YAW], -1000, 0);
#ifdef USE_AUTO_TRANSITION
    input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_ROLL_PLUS] = constrain(input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_ROLL], 0, 1000);
    input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_ROLL_MINUS] = constrain(input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_ROLL], -1000, 0);
    input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_PITCH_PLUS] = constrain(input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_PITCH], 0, 1000);
    input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_PITCH_MINUS] = constrain(input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_PITCH], -1000, 0);
    input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_YAW_PLUS] = constrain(input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_YAW], 0, 1000);
    input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_YAW_MINUS] = constrain(input[INPUT_AUTOTRANSITION_TARGET_STABILIZED_YAW], -1000, 0);
#endif

    input[INPUT_FEATURE_FLAPS] = FLIGHT_MODE(FLAPERON) ? servoConfig()->flaperon_throw_offset : 0;

    input[INPUT_MAX] = 500;
#ifdef USE_PROGRAMMING_FRAMEWORK
    input[INPUT_GVAR_0] = constrain(gvGet(0), -1000, 1000);
    input[INPUT_GVAR_1] = constrain(gvGet(1), -1000, 1000);
    input[INPUT_GVAR_2] = constrain(gvGet(2), -1000, 1000);
    input[INPUT_GVAR_3] = constrain(gvGet(3), -1000, 1000);
    input[INPUT_GVAR_4] = constrain(gvGet(4), -1000, 1000);
    input[INPUT_GVAR_5] = constrain(gvGet(5), -1000, 1000);
    input[INPUT_GVAR_6] = constrain(gvGet(6), -1000, 1000);
    input[INPUT_GVAR_7] = constrain(gvGet(7), -1000, 1000);
#endif

    if (IS_RC_MODE_ACTIVE(BOXCAMSTAB)) {
        input[INPUT_GIMBAL_PITCH] = scaleRange(attitude.values.pitch, -900, 900, -500, +500);
        input[INPUT_GIMBAL_ROLL] = scaleRange(attitude.values.roll, -1800, 1800, -500, +500);
    } else {
        input[INPUT_GIMBAL_PITCH] = 0;
        input[INPUT_GIMBAL_ROLL] = 0;
    }

    input[INPUT_STABILIZED_THROTTLE] = mixerThrottleCommand - 1000 - 500;  // Since it derives from rcCommand or mincommand and must be [-500:+500]

    input[INPUT_MIXER_TRANSITION] = mixerATGetTransitionServoInput();
    input[INPUT_MIXER_SWITCH_HELPER] = 0; // no input, used to apply speed limit filter from previous servo rules
#ifdef USE_AUTO_TRANSITION
    updateTargetTransitionServoPreviewSession();
#endif

    // center the RC input value around the RC middle value
    // by subtracting the RC middle value from the RC input value, we get:
    // data - middle = input
    // 2000 - 1500 = +500
    // 1500 - 1500 = 0
    // 1000 - 1500 = -500
#define GET_RX_CHANNEL_INPUT(x) (rxGetChannelValue(x) - PWM_RANGE_MIDDLE)
    int16_t rcRollPitchYaw[3] = {
        GET_RX_CHANNEL_INPUT(ROLL),
        GET_RX_CHANNEL_INPUT(PITCH),
        GET_RX_CHANNEL_INPUT(YAW),
    };
    input[INPUT_RC_ROLL]     = getRcCommandOverride(rcRollPitchYaw, FD_ROLL);
    input[INPUT_RC_PITCH]    = getRcCommandOverride(rcRollPitchYaw, FD_PITCH);
    input[INPUT_RC_YAW]      = getRcCommandOverride(rcRollPitchYaw, FD_YAW);
    input[INPUT_RC_THROTTLE] = GET_RX_CHANNEL_INPUT(THROTTLE);
    input[INPUT_RC_CH5]      = GET_RX_CHANNEL_INPUT(AUX1);
    input[INPUT_RC_CH6]      = GET_RX_CHANNEL_INPUT(AUX2);
    input[INPUT_RC_CH7]      = GET_RX_CHANNEL_INPUT(AUX3);
    input[INPUT_RC_CH8]      = GET_RX_CHANNEL_INPUT(AUX4);
    input[INPUT_RC_CH9]      = GET_RX_CHANNEL_INPUT(AUX5);
    input[INPUT_RC_CH10]     = GET_RX_CHANNEL_INPUT(AUX6);
    input[INPUT_RC_CH11]     = GET_RX_CHANNEL_INPUT(AUX7);
    input[INPUT_RC_CH12]     = GET_RX_CHANNEL_INPUT(AUX8);
    input[INPUT_RC_CH13]     = GET_RX_CHANNEL_INPUT(AUX9);
    input[INPUT_RC_CH14]     = GET_RX_CHANNEL_INPUT(AUX10);
    input[INPUT_RC_CH15]     = GET_RX_CHANNEL_INPUT(AUX11);
    input[INPUT_RC_CH16]     = GET_RX_CHANNEL_INPUT(AUX12);
    input[INPUT_RC_CH17]     = GET_RX_CHANNEL_INPUT(AUX13);
    input[INPUT_RC_CH18]     = GET_RX_CHANNEL_INPUT(AUX14);
#ifdef USE_34CHANNELS
    input[INPUT_RC_CH19]     = GET_RX_CHANNEL_INPUT(AUX15);
    input[INPUT_RC_CH20]     = GET_RX_CHANNEL_INPUT(AUX16);
    input[INPUT_RC_CH21]     = GET_RX_CHANNEL_INPUT(AUX17);
    input[INPUT_RC_CH22]     = GET_RX_CHANNEL_INPUT(AUX18);
    input[INPUT_RC_CH23]     = GET_RX_CHANNEL_INPUT(AUX19);
    input[INPUT_RC_CH24]     = GET_RX_CHANNEL_INPUT(AUX20);
    input[INPUT_RC_CH25]     = GET_RX_CHANNEL_INPUT(AUX21);
    input[INPUT_RC_CH26]     = GET_RX_CHANNEL_INPUT(AUX22);
    input[INPUT_RC_CH27]     = GET_RX_CHANNEL_INPUT(AUX23);
    input[INPUT_RC_CH28]     = GET_RX_CHANNEL_INPUT(AUX24);
    input[INPUT_RC_CH29]     = GET_RX_CHANNEL_INPUT(AUX25);
    input[INPUT_RC_CH30]     = GET_RX_CHANNEL_INPUT(AUX26);
    input[INPUT_RC_CH31]     = GET_RX_CHANNEL_INPUT(AUX27);
    input[INPUT_RC_CH32]     = GET_RX_CHANNEL_INPUT(AUX28);
    input[INPUT_RC_CH33]     = GET_RX_CHANNEL_INPUT(AUX29);
    input[INPUT_RC_CH34]     = GET_RX_CHANNEL_INPUT(AUX30);
#endif
#undef GET_RX_CHANNEL_INPUT

#ifdef USE_HEADTRACKER
    headTrackerDevice_t *dev = headTrackerCommonDevice();
    if(dev && headTrackerCommonIsValid(dev) && !IS_RC_MODE_ACTIVE(BOXGIMBALCENTER)) {
        input[INPUT_HEADTRACKER_PAN] = headTrackerCommonGetPanPWM(dev) - PWM_RANGE_MIDDLE;
        input[INPUT_HEADTRACKER_TILT] = headTrackerCommonGetTiltPWM(dev) - PWM_RANGE_MIDDLE;
        input[INPUT_HEADTRACKER_ROLL] = headTrackerCommonGetRollPWM(dev) - PWM_RANGE_MIDDLE;
    } else {
        input[INPUT_HEADTRACKER_PAN] = 0;
        input[INPUT_HEADTRACKER_TILT] = 0;
        input[INPUT_HEADTRACKER_ROLL] = 0;
    }
#else
        input[INPUT_HEADTRACKER_PAN] = 0;
        input[INPUT_HEADTRACKER_TILT] = 0;
        input[INPUT_HEADTRACKER_ROLL] = 0;
#endif

#ifdef USE_SIMULATOR
	simulatorData.input[INPUT_STABILIZED_ROLL] = input[INPUT_STABILIZED_ROLL];
	simulatorData.input[INPUT_STABILIZED_PITCH] = input[INPUT_STABILIZED_PITCH];
	simulatorData.input[INPUT_STABILIZED_YAW] = input[INPUT_STABILIZED_YAW];
	simulatorData.input[INPUT_STABILIZED_THROTTLE] = input[INPUT_STABILIZED_THROTTLE];
#endif

    /*
     * When disarmed, force throttle inputs to minimum so the mixer pipeline
     * computes the correct safe servo position accounting for servo reversal
     * and negative mixer weights.
     */
    if (!ARMING_FLAG(ARMED)) {
        input[INPUT_STABILIZED_THROTTLE] = -500;
        input[INPUT_RC_THROTTLE] = -500;
    }

    for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
        servo[i] = 0;
    }

    // mix servos according to rules
    for (int i = 0; i < servoRuleCount; i++) {
        const uint8_t target = currentServoMixer[i].targetChannel;
        const uint8_t from = currentServoMixer[i].inputSource;

        int16_t inputRaw = input[from];

        /*
         * Check if conditions for a rule are met, not all conditions apply all the time
         */
    #ifdef USE_PROGRAMMING_FRAMEWORK
        if (!logicConditionGetValue(currentServoMixer[i].conditionId)) {
            inputRaw = 0;
        }
    #endif

#ifdef USE_AUTO_TRANSITION
        if (scaleCurrentFwServoRules &&
            autoTransitionServoTargets[target] &&
            isStabilizedAxisInputSource(from)) {
            inputRaw = lrintf(inputRaw * currentFwServoScale);
        }
#endif

        /*
         * Apply mixer speed limit. 1 [one] speed unit is defined as 10us/s:
         * 0 = no limiting
         * 1 = 10us/s -> full servo sweep (from 1000 to 2000) is performed in 100s
         * 10 = 100us/s -> full sweep (from 1000 to 2000)  is performed in 10s
         * 100 = 1000us/s -> full sweep in 1s
         */
        int16_t inputLimited = (int16_t) rateLimitFilterApply4(&servoSpeedLimitFilter[i], inputRaw, currentServoMixer[i].speed * 10, dT);

        servo[target] += ((int32_t)inputLimited * currentServoMixer[i].rate) / 100;
    }

    for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
        servo[i] = applyServoOutputScaling(i, servo[i]);

#ifdef USE_AUTO_TRANSITION
        vtolTransitionServoDebugPreHandoff[i] = servo[i];

        int16_t targetPreviewOutput = 0;
        if (getTargetTransitionServoPreviewMixedOutput(i, input, servo[i], &targetPreviewOutput)) {
            servo[i] = constrain(targetPreviewOutput, servoParams(i)->min, servoParams(i)->max);
        }

        int16_t handoffOutput = 0;
        if (mixerATGetServoHandoffOutput(i, servo[i], &handoffOutput)) {
            servo[i] = constrain(handoffOutput, servoParams(i)->min, servoParams(i)->max);
        }

        vtolTransitionServoDebugPostHandoff[i] = servo[i];
#endif
    }

}

#define SERVO_AUTOTRIM_TIMER_MS     2000

typedef enum {
    AUTOTRIM_IDLE,
    AUTOTRIM_COLLECTING,
    AUTOTRIM_SAVE_PENDING,
    AUTOTRIM_DONE,
} servoAutotrimState_e;

/*
 * Differential (separate PLUS and MINUS rules) is trimmed with the mean weight of both directions. With the weight
 * of the current direction only, both ailerons would creep the same way every time the I-term changes sign.
 * Servos that deflect to one side only (e.g. spoilers) get 0, they have to keep their rest position. The same goes for
 * servos parked at an endpoint by fixed values without a condition (e.g. tilt servos in forward flight).
 */
static int getServoTrimRate(const uint8_t servoIndex, const uint8_t axis)
{
    bool hasAxisRule = false;
    int plusRate = 0;
    int minusRate = 0;
    int fixedRate = 0;

    for (int i = 0; i < servoRuleCount; i++) {
        if (currentServoMixer[i].targetChannel != servoIndex) {
            continue;
        }
        const uint8_t source = currentServoMixer[i].inputSource;
#ifdef USE_PROGRAMMING_FRAMEWORK
        if (!logicConditionGetValue(currentServoMixer[i].conditionId)) {
            continue;
        }
        if (source == INPUT_MAX && currentServoMixer[i].conditionId >= 0) {
            continue; // Camber, butterfly etc. do not park a servo
        }
#endif
        if (source == INPUT_MAX) {
            fixedRate += currentServoMixer[i].rate;
        }
        hasAxisRule |= source == axis;
        if (source == axis || source == INPUT_STABILIZED_ROLL_PLUS + 2 * axis) {
            plusRate += currentServoMixer[i].rate;
        }
        if (source == axis || source == INPUT_STABILIZED_ROLL_MINUS + 2 * axis) {
            minusRate += currentServoMixer[i].rate;
        }
    }

    const bool isParked = ABS(fixedRate * servoParams(servoIndex)->rate) >= 100 * 100;
    const bool isTrimSurface = !isParked && (hasAxisRule || plusRate * minusRate > 0);
    return isTrimSurface ? (plusRate + minusRate) / 2 : 0;
}

static int limitServoShift(const uint8_t servoIndex, const int shift)
{
    // An endpoint set outside of the output range (possible by MSP) must not force a shift
    return constrain(shift, MIN(SERVO_OUTPUT_MIN - servoParams(servoIndex)->min, 0), MAX(SERVO_OUTPUT_MAX - servoParams(servoIndex)->max, 0));
}

/*
 * The endpoints are the maximum throws, not the mechanical limits, so they move together with the midpoint.
 * The throws do not change, the scaling factors stay valid.
 */
static void shiftServo(const uint8_t servoIndex, const int shift)
{
    servoParam_t *param = servoParamsMutable(servoIndex);

    param->min += shift;
    param->middle += shift;
    param->max += shift;
}

/*
 * Servo positions of the last mixer run without the stabilized axes, e.g. with flaps or camber only
 */
static void getServoRestPositions(int16_t restPosition[MAX_SUPPORTED_SERVOS])
{
    int32_t restOutput[MAX_SUPPORTED_SERVOS] = { 0 };

    for (int i = 0; i < servoRuleCount; i++) {
        const uint8_t target = currentServoMixer[i].targetChannel;
        // MSP does not check the target
        if (target < MAX_SUPPORTED_SERVOS && !isStabilizedAxisInputSource(currentServoMixer[i].inputSource)) {
            restOutput[target] += (int32_t)servoSpeedLimitFilter[i].state * currentServoMixer[i].rate / 100;
        }
    }
    for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
        restPosition[i] = applyServoOutputScaling(i, restOutput[i]);
    }
}

void processServoAutotrimMode(void)
{
    static servoAutotrimState_e trimState = AUTOTRIM_IDLE;
    static timeMs_t trimStartedAt;

    static int16_t servoShift[MAX_SUPPORTED_SERVOS];
    static int16_t servoMiddleTrimmed[MAX_SUPPORTED_SERVOS];
    static int32_t servoTrimAccum[MAX_SUPPORTED_SERVOS];
    static int32_t servoTrimAccumCount;
    static uint32_t servoSaturatedMask;

    if (isFwAutoModeActive(BOXAUTOTRIM)) {
        switch (trimState) {
            case AUTOTRIM_IDLE:
                if (ARMING_FLAG(ARMED)) {
                    for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
                        servoTrimAccum[i] = 0;
                    }
                    servoTrimAccumCount = 0;
                    servoSaturatedMask = 0;
                    trimStartedAt = millis();
                    trimState = AUTOTRIM_COLLECTING;
                }
                else {
                    break;
                }
                // Fallthru

            case AUTOTRIM_COLLECTING:
                if (ARMING_FLAG(ARMED)) {
                    int16_t restPosition[MAX_SUPPORTED_SERVOS];
                    getServoRestPositions(restPosition);
                    for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
                        const servoParam_t *param = servoParams(i);
                        servoTrimAccum[i] += servo[i] - restPosition[i];
                        // The endpoint hides a part of the trim when another input takes the servo there
                        if (restPosition[i] != param->middle &&
                            (MIN(servo[i], restPosition[i]) <= param->min || MAX(servo[i], restPosition[i]) >= param->max)) {
                            servoSaturatedMask |= 1U << i;
                        }
                    }
                    servoTrimAccumCount++;

                    if ((millis() - trimStartedAt) > SERVO_AUTOTRIM_TIMER_MS) {
                        bool isShiftPossible = true;
                        for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
                            const bool isTrimSurface = getServoTrimRate(i, FD_ROLL) ||
                                                       getServoTrimRate(i, FD_PITCH) ||
                                                       getServoTrimRate(i, FD_YAW);
                            servoShift[i] = isTrimSurface ? servoTrimAccum[i] / servoTrimAccumCount : 0;
                            const int middle = servoParams(i)->middle + servoShift[i];
                            isShiftPossible &= limitServoShift(i, servoShift[i]) == servoShift[i] &&
                                               (!servoShift[i] || (middle >= SERVO_AUTOTRIM_CENTER_MIN && middle <= SERVO_AUTOTRIM_CENTER_MAX)) &&
                                               !(isTrimSurface && (servoSaturatedMask & (1U << i)));
                        }
                        if (!isShiftPossible) {
                            // Surfaces would jump if only a part of the trim was moved to the midpoints. Without the limit of the
                            // midpoint the endpoints could run into the mechanical stops over several trims.
                            trimState = AUTOTRIM_DONE;
                            break;
                        }
                        for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
                            shiftServo(i, servoShift[i]);
                            servoMiddleTrimmed[i] = servoParams(i)->middle;
                        }
                        trimState = AUTOTRIM_SAVE_PENDING;
                        pidResetErrorAccumulators(); //Reset Iterm since new midpoints override previously acumulated errors
                    }
                }
                else {
                    trimState = AUTOTRIM_IDLE;
                }
                break;

            case AUTOTRIM_SAVE_PENDING:
                // Wait for disarm and save to EEPROM
                if (!ARMING_FLAG(ARMED)) {
                    saveConfigAndNotify();
                    trimState = AUTOTRIM_DONE;
                }
                break;

            case AUTOTRIM_DONE:
                break;
        }
    }
    else {
        // We are deactivating servo trim - restore servo midpoints and endpoints, unless a new midpoint was set by MSP
        if (trimState == AUTOTRIM_SAVE_PENDING) {
            for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
                if (servoParams(i)->middle == servoMiddleTrimmed[i]) {
                    shiftServo(i, -servoShift[i]);
                }
            }
        }

        trimState = AUTOTRIM_IDLE;
    }
}

void processContinuousServoAutotrim(const float dT)
{
    static timeMs_t lastUpdateTimeMs;
    static servoAutotrimState_e trimState = AUTOTRIM_IDLE;
    static uint32_t servoMiddleUpdateCount;
    static float prevAxisIterm[2] = {0};  // Track previous I-term for rate-of-change calculation

    const float rotRateMagnitudeFiltered = pt1FilterApply3(&rotRateFilter, fast_fsqrtf(vectorNormSquared(&imuMeasuredRotationBF)), dT);
    const float targetRateMagnitudeFiltered = pt1FilterApply3(&targetRateFilter, getTotalRateTarget(), dT);

    if (ARMING_FLAG(ARMED)) {
        trimState = AUTOTRIM_COLLECTING;
        if ((millis() - lastUpdateTimeMs) > 500) {
            static float itermRateOfChange[2];
            for (int axis = FD_ROLL; axis <= FD_PITCH; axis++) {
                const float currentIterm = getAxisIterm(axis);
                itermRateOfChange[axis] = fabsf(currentIterm - prevAxisIterm[axis]) / 0.5f;
                prevAxisIterm[axis] = currentIterm;
            }

            const bool planeIsFlyingStraight = rotRateMagnitudeFiltered <= DEGREES_TO_RADIANS(servoConfig()->servo_autotrim_rotation_limit);
            const bool noRotationCommanded = targetRateMagnitudeFiltered <= servoConfig()->servo_autotrim_rotation_limit;
            const bool sticksAreCentered = !areSticksDeflected();
            const bool planeIsFlyingLevel = ABS(attitude.values.pitch + DEGREES_TO_DECIDEGREES(getFixedWingLevelTrim())) <= SERVO_AUTOTRIM_ATTITUDE_LIMIT
                                            && ABS(attitude.values.roll) <= SERVO_AUTOTRIM_ATTITUDE_LIMIT;
            if (
                planeIsFlyingStraight &&
                noRotationCommanded &&
                planeIsFlyingLevel &&
                sticksAreCentered &&
                !FLIGHT_MODE(MANUAL_MODE) &&
                isGPSHeadingValid() // TODO: proper flying detection
            ) {
                // Plane is flying straight and level: trim servos
                for (int axis = FD_ROLL; axis <= FD_PITCH; axis++) {
                    // For each stabilized axis, add 5 units of I-term to all associated servo midpoints
                    const float axisIterm = getAxisIterm(axis);
                    const bool itermIsStable = itermRateOfChange[axis] < SERVO_AUTOTRIM_ITERM_RATE_LIMIT;

                    if (fabsf(axisIterm) > SERVO_AUTOTRIM_UPDATE_SIZE && itermIsStable) {
                        const int8_t ItermUpdate = axisIterm > 0.0f ? SERVO_AUTOTRIM_UPDATE_SIZE : -SERVO_AUTOTRIM_UPDATE_SIZE;
                        bool isMiddleUpdated = false;
                        for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
                            const int16_t middle = servoParams(i)->middle;
                            if (middle < SERVO_AUTOTRIM_CENTER_MIN || middle > SERVO_AUTOTRIM_CENTER_MAX) {
                                continue; // Would jump to the limit in flight
                            }
                            // Convert axis I-term to servo PWM and add to midpoint
                            const float mixerRate = getServoTrimRate(i, axis) / 100.0f;
                            const float servoRate = servoParams(i)->rate / 100.0f;
                            const int16_t update = ItermUpdate * mixerRate * servoRate;
                            shiftServo(i, limitServoShift(i, constrain(middle + update, SERVO_AUTOTRIM_CENTER_MIN, SERVO_AUTOTRIM_CENTER_MAX) - middle));
                            isMiddleUpdated |= servoParams(i)->middle != middle;
                        }
                        if (isMiddleUpdated) {
                            pidReduceErrorAccumulators(ItermUpdate, axis);
                        }
                    }
                }
                servoMiddleUpdateCount++;
            }
            // Reset timer
            lastUpdateTimeMs = millis();
        }
    } else if (trimState == AUTOTRIM_COLLECTING) {
        // We have disarmed, save midpoints to EEPROM
        saveConfigAndNotify();
        trimState = AUTOTRIM_IDLE;
    }

    // Debug
    DEBUG_SET(DEBUG_AUTOTRIM, 0, servoParams(2)->middle);
    DEBUG_SET(DEBUG_AUTOTRIM, 2, servoParams(3)->middle);
    DEBUG_SET(DEBUG_AUTOTRIM, 4, servoParams(4)->middle);
    DEBUG_SET(DEBUG_AUTOTRIM, 6, servoParams(5)->middle);
    DEBUG_SET(DEBUG_AUTOTRIM, 1, servoMiddleUpdateCount);
    DEBUG_SET(DEBUG_AUTOTRIM, 3, MAX(RADIANS_TO_DEGREES(rotRateMagnitudeFiltered), targetRateMagnitudeFiltered));
    DEBUG_SET(DEBUG_AUTOTRIM, 5, axisPID_I[FD_ROLL]);
    DEBUG_SET(DEBUG_AUTOTRIM, 7, axisPID_I[FD_PITCH]);
}

void processServoAutotrim(const float dT) {
#ifdef USE_SIMULATOR
    if (ARMING_FLAG(SIMULATOR_MODE_HITL)) {
        return;
    }
#endif
    if(!STATE(AIRPLANE))
    {
        return;
    }
    if (feature(FEATURE_FW_AUTOTRIM)) {
        processContinuousServoAutotrim(dT);
    } else {
        processServoAutotrimMode();
    }
}

bool isServoOutputEnabled(void)
{
    return servoOutputEnabled;
}

void setServoOutputEnabled(bool flag)
{
    servoOutputEnabled = flag;
}

bool isMixerUsingServos(void)
{
    return mixerUsesServos;
}

uint8_t getMinServoIndex(void)
{
    return minServoIndex;
}
