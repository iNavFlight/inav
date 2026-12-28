#include <gtest/gtest.h>
#include <cstring>

extern "C" {
#include "platform.h"
// Exercise both VTOL profiles on the 512 KiB test platform.
#undef MAX_MIXER_PROFILE_COUNT
#define MAX_MIXER_PROFILE_COUNT 2
#include "build/debug.h"
#include "config/parameter_group.h"
#include "config/parameter_group_ids.h"
#include "fc/config.h"
#include "fc/runtime_config.h"
#include "flight/mixer_profile.h"
#include "flight/mixer.h"
#include "flight/servos.h"
#include "flight/imu.h"
#include "flight/pid.h"
#include "navigation/navigation.h"
#include "navigation/navigation_vtol_weathervane_logic.h"
#define _Static_assert static_assert
#include "navigation/navigation_private.h"
#undef _Static_assert
#include "sensors/sensors.h"
#include "fc/rc_modes.h"
#include "fc/cli.h"
#include "drivers/time.h"

PG_REGISTER(systemConfig_t, systemConfig, PG_SYSTEM_CONFIG, 0);
void testResetMixerTransitionRuntime(void);

uint32_t armingFlags;
uint32_t stateFlags;
uint32_t flightModeFlags;
bool cliMode;
int32_t debug[DEBUG32_VALUE_COUNT];
uint8_t debugMode;
int16_t motor[MAX_SUPPORTED_MOTORS];
int16_t servo[MAX_SUPPORTED_SERVOS];
attitudeEulerAngles_t attitude;
navigationPosControl_t posControl;

static timeMs_t now;
static bool validAirspeed;
static float airspeed;
static bool rcTransition;
static bool rcProfile2;
static navigationFSMStateFlags_t testNavFlags;
static bool servoCarryover = true;
static bool carryoverAtLoad;

timeMs_t millis(void) { return now; }
bool hasUsableTransitionAirspeed(float *speed) { *speed = airspeed; return validAirspeed; }
bool areSensorsCalibrating(void) { return false; }
uint8_t getConfigMixerProfile(void) { return systemConfig()->current_mixer_profile_index; }
bool setConfigMixerProfile(uint8_t index) { systemConfigMutable()->current_mixer_profile_index = index; return true; }
bool setConfigProfile(uint8_t) { return true; }
void servosInit(void) { carryoverAtLoad = servoCarryover; }
void mixerInit(void) {}
void mixerUpdateStateFlags(void) { stateFlags = currentMixerConfig.platformType == PLATFORM_AIRPLANE ? AIRPLANE : MULTIROTOR; }
void pidInit(void) {}
bool pidInitFilters(void) { return true; }
void pidResetErrorAccumulators(void) {}
void schedulePidGainsUpdate(void) {}
void navigationUsePIDs(void) {}
void navigationReinitializeAltitudeHold(void) {}
uint8_t getMotorCount(void) { return 5; }
void servoMixerSetCarryoverOnNextLoad(bool enabled) { servoCarryover = enabled; }
int32_t servoMixerGetVtolTransitionDebug(uint8_t) { return 0; }
pidType_e pidIndexGetType(pidIndex_e) { return PID_TYPE_AUTO; }
bool isModeActivationConditionPresent(boxId_e mode) { return mode == BOXMIXERPROFILE; }
bool IS_RC_MODE_ACTIVE(boxId_e mode) { return mode == BOXMIXERPROFILE ? rcProfile2 : (mode == BOXMIXERTRANSITION && rcTransition); }
navigationFSMStateFlags_t navGetCurrentStateFlags(void) { return testNavFlags; }
}

class MixerTransitionOutputsTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        testResetMixerTransitionRuntime();
        now = 1000;
        armingFlags = 0;
        flightModeFlags = 0;
        debugMode = DEBUG_NONE;
        rcTransition = false;
        rcProfile2 = false;
        validAirspeed = false;
        testNavFlags = static_cast<navigationFSMStateFlags_t>(0);
        posControl = {};
        posControl.navState = NAV_STATE_IDLE;
        *systemConfigMutable() = {};
        mixerProfileAT = {};
        attitude = {};
        for (int i = 0; i < MAX_MIXER_PROFILE_COUNT; i++) {
            *mixerProfilesMutable(i) = {};
            auto *config = &mixerProfilesMutable(i)->mixer_config;
            config->platformType = i == 0 ? PLATFORM_AIRPLANE : PLATFORM_MULTIROTOR;
            config->automated_switch = true;
            config->manualVtolTransitionController = true;
            config->vtolTransitionDynamicMixer = true;
            config->vtolTransitionScaleRampTimeMs = 700;
            config->switchTransitionTimer = 7;
        }
        systemConfigMutable()->vtolTransitionMcAuthorityMinPercent = 40;
        systemConfigMutable()->vtolTransitionLiftMinPercent = 20;
        systemConfigMutable()->vtolTransitionFwAuthorityMinPercent = 20;
        mixerConfigInit();
        outputProfileUpdateTask(0);
        armingFlags = ARMED;
        std::fill(std::begin(motor), std::end(motor), 1500);
    }

    void tailSitter()
    {
        mixerProfilesMutable(1)->mixer_config.tailsitterOrientationOffset = true;
    }

    void sourceMc()
    {
        setConfigMixerProfile(1);
        mixerConfigInit();
        rcProfile2 = true;
    }

    void finishEarlyTailsitterCapture(bool always = true)
    {
        tailSitter();
        currentMixerConfig.vtolTransitionScaleRampTimeMs = 2000;
        systemConfigMutable()->vtolTransitionMcAuthorityMinPercent = 20;
        systemConfigMutable()->vtolAutotransitionAlways = always;
        rcProfile2 = always;
        rcTransition = !always;
        outputProfileUpdateTask(0);
        now += 700;
        outputProfileUpdateTask(0);
        ASSERT_EQ(MIXERAT_PHASE_TAILSITTER_TO_MC_CAPTURE, mixerProfileAT.phase);
        attitude.values.pitch = 450;
        now += 100;
        outputProfileUpdateTask(0);
        now += 300;
        mixerATUpdateOutputs();
        outputProfileUpdateTask(0);
        ASSERT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
        ASSERT_TRUE(mixerProfileAT.tailSitterAuthorityRecovering);
        ASSERT_NEAR(0.36f, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);
    }
};

TEST_F(MixerTransitionOutputsTest, ManualRampUpdatesBetweenSlowOwnerTicksWithoutSwitching)
{
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    ASSERT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
    for (unsigned elapsed = 10; elapsed <= 800; elapsed += 10) {
        now = 1000 + elapsed;
        mixerATUpdateOutputs();
        EXPECT_NEAR(std::min(elapsed / 700.0f, 1.0f), mixerProfileAT.motorRampProgress, 0.00001f);
        EXPECT_EQ(0, currentMixerProfileIndex);
        EXPECT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
    }
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    EXPECT_EQ(1, currentMixerProfileIndex);
}

TEST_F(MixerTransitionOutputsTest, TailsitterCaptureUsesFwRampNotTargetMcRamp)
{
    tailSitter();
    mixerProfilesMutable(1)->mixer_config.vtolTransitionScaleRampTimeMs = 4000;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 700;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    ASSERT_EQ(MIXERAT_PHASE_TAILSITTER_TO_MC_CAPTURE, mixerProfileAT.phase);
    EXPECT_FLOAT_EQ(0.4f, mixerATGetTailSitterMcAuthorityScale());
    EXPECT_EQ(0, mixerProfileAT.postSwitchFadeMotorMask);
    attitude.values.pitch = 450;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 350;
    mixerATUpdateOutputs();
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    EXPECT_FLOAT_EQ(0.7f, mixerATGetTailSitterMcAuthorityScale());
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_TRUE(mixerProfileAT.tailSitterAuthorityRecovering);
    now += 350;
    mixerATUpdateOutputs();
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
}

TEST_F(MixerTransitionOutputsTest, EarlyCaptureLeavesOriginalAuthorityDeadlineAndNoTransitionMixing)
{
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    EXPECT_FALSE(isMixerTransitionMixing);
    EXPECT_FALSE(mixerATIsActive());
    EXPECT_TRUE(mixerATOutputsAreSettling());
    const timeMs_t hotSwitchTime = mixerProfileAT.tailSitterAuthorityStartTime;
    for (unsigned elapsed = 500; elapsed <= 2000; elapsed += 100) {
        now = hotSwitchTime + elapsed;
        mixerATUpdateOutputs();
        mixerATUpdateState(MIXERAT_REQUEST_NONE);
        outputProfileUpdateTask(0);
        EXPECT_EQ(1, currentMixerProfileIndex);
        EXPECT_FALSE(isMixerTransitionMixing);
        EXPECT_NEAR(0.2f + 0.8f * elapsed / 2000, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);
        EXPECT_NEAR(mixerATGetTailSitterMcAuthorityScale(), mixerProfileAT.mcAuthorityScale, 0.00001f);
    }
    EXPECT_FALSE(mixerATOutputsAreSettling());
}

TEST_F(MixerTransitionOutputsTest, RepeatedAbortAfterCaptureDoesNotRestartAuthorityRecovery)
{
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    const timeMs_t hotSwitchTime = mixerProfileAT.tailSitterAuthorityStartTime;
    for (unsigned elapsed = 500; elapsed <= 2000; elapsed += 100) {
        now = hotSwitchTime + elapsed;
        mixerATUpdateState(MIXERAT_REQUEST_ABORT);
        mixerATUpdateOutputs();
        EXPECT_EQ(1, currentMixerProfileIndex);
        EXPECT_EQ(hotSwitchTime, mixerProfileAT.tailSitterAuthorityStartTime);
        EXPECT_NEAR(0.2f + 0.8f * elapsed / 2000, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);
    }
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
}

TEST_F(MixerTransitionOutputsTest, FwSwitchDuringPostCaptureRecoveryDoesNotWaitOrJumpAuthority)
{
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    const float before = mixerATGetTailSitterMcAuthorityScale();
    rcProfile2 = false;
    outputProfileUpdateTask(0);
    EXPECT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
    EXPECT_FLOAT_EQ(before, mixerATGetTailSitterMcAuthorityScale());
    now += 700;
    outputProfileUpdateTask(0);
    EXPECT_EQ(0, currentMixerProfileIndex);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_FALSE(isMixerTransitionMixing);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
}

TEST_F(MixerTransitionOutputsTest, AbortReversalAfterCaptureRecoversFromCurrentScale)
{
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    rcProfile2 = false;
    outputProfileUpdateTask(0);
    now += 200;
    mixerATUpdateOutputs();
    const float before = mixerATGetTailSitterMcAuthorityScale();
    rcProfile2 = true;
    outputProfileUpdateTask(0);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_EQ(1, currentMixerProfileIndex);
    EXPECT_FLOAT_EQ(before, mixerATGetTailSitterMcAuthorityScale());
    now += 700;
    mixerATUpdateOutputs();
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
}

TEST_F(MixerTransitionOutputsTest, DirectFwSwitchAfterCaptureClearsRecoveryImmediately)
{
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    systemConfigMutable()->vtolAutotransitionAlways = false;
    rcProfile2 = false;
    outputProfileUpdateTask(0);
    EXPECT_EQ(0, currentMixerProfileIndex);
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
    EXPECT_FALSE(isMixerTransitionMixing);
}

TEST_F(MixerTransitionOutputsTest, FailsafeAfterCaptureDoesNotCancelOrRestartRecovery)
{
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    const timeMs_t hotSwitchTime = mixerProfileAT.tailSitterAuthorityStartTime;
    flightModeFlags = FAILSAFE_MODE;
    rcProfile2 = false;
    for (unsigned elapsed = 500; elapsed <= 2000; elapsed += 100) {
        now = hotSwitchTime + elapsed;
        mixerATUpdateOutputs();
        outputProfileUpdateTask(0);
        EXPECT_EQ(1, currentMixerProfileIndex);
        EXPECT_FALSE(isMixerTransitionMixing);
        EXPECT_NEAR(0.2f + 0.8f * elapsed / 2000, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);
    }
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
}

TEST_F(MixerTransitionOutputsTest, DisarmAfterCaptureClearsRecoveryBeforeRearm)
{
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    armingFlags = 0;
    outputProfileUpdateTask(0);
    armingFlags = ARMED;
    outputProfileUpdateTask(0);
    EXPECT_EQ(1, currentMixerProfileIndex);
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
    EXPECT_FALSE(isMixerTransitionMixing);
}

TEST_F(MixerTransitionOutputsTest, HeldMiddleSwitchDoesNotReenterCaptureDuringRecovery)
{
    finishEarlyTailsitterCapture(false);
    ASSERT_FALSE(HasFatalFailure());
    now += 100;
    outputProfileUpdateTask(0);
    EXPECT_EQ(1, currentMixerProfileIndex);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_FALSE(isMixerTransitionMixing);
    EXPECT_TRUE(mixerProfileAT.tailSitterAuthorityRecovering);
    // An explicit return to the FW endpoint after completed capture remains direct.
    rcTransition = false;
    outputProfileUpdateTask(0);
    EXPECT_EQ(0, currentMixerProfileIndex);
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_FALSE(isMixerTransitionMixing);
}

TEST_F(MixerTransitionOutputsTest, DynamicOffFwReversalAfterCaptureKeepsContinuousAuthority)
{
    mixerProfilesMutable(1)->mixer_config.vtolTransitionDynamicMixer = false;
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    rcProfile2 = false;
    outputProfileUpdateTask(0);
    EXPECT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
    EXPECT_NEAR(0.36f, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);
    now += 100;
    mixerATUpdateOutputs();
    EXPECT_NEAR(0.392f, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);
    now += 600;
    outputProfileUpdateTask(0);
    EXPECT_EQ(0, currentMixerProfileIndex);
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
}

TEST_F(MixerTransitionOutputsTest, CaptureAndIndependentRecoverySurviveClockWrap)
{
    now = UINT32_MAX - 1000;
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    now += 1600;
    mixerATUpdateOutputs();
    outputProfileUpdateTask(0);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_EQ(1, currentMixerProfileIndex);
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
}

TEST_F(MixerTransitionOutputsTest, TransitionDebugReportsIndependentAuthorityRecovery)
{
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    debugMode = DEBUG_VTOL_TRANSITION;
    now += 100;
    mixerATUpdateOutputs();
    outputProfileUpdateTask(0);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, debug[0]);
    EXPECT_NE(0U, static_cast<uint32_t>(debug[2]) & (1U << 31));
    EXPECT_EQ(0U, static_cast<uint32_t>(debug[2]) & ((1U << 2) | (1U << 3)));
    EXPECT_EQ(400, debug[6] & 0xFFFF);
}

TEST_F(MixerTransitionOutputsTest, CompletedAuthorityDoesNotBypassPitchConfirmation)
{
    tailSitter();
    currentMixerConfig.vtolTransitionScaleRampTimeMs = 100;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 700;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 100;
    mixerATUpdateOutputs();
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
    EXPECT_EQ(MIXERAT_PHASE_TAILSITTER_TO_MC_CAPTURE, mixerProfileAT.phase);
    attitude.values.pitch = 450;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 300;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
}

TEST_F(MixerTransitionOutputsTest, NavigationHandbackDuringRecoveryStillRequiresMatchingSwitch)
{
    const navigationFSMStateFlags_t owners[] = {NAV_AUTO_RTH, NAV_AUTO_WP, NAV_CTL_LAND};
    const navigationFSMState_t states[] = {NAV_STATE_RTH_HEAD_HOME, NAV_STATE_WAYPOINT_IN_PROGRESS, NAV_STATE_RTH_LANDING};
    for (unsigned i = 0; i < 3; i++) {
        SCOPED_TRACE(i);
        SetUp();
        finishEarlyTailsitterCapture();
        ASSERT_FALSE(HasFatalFailure());
        const timeMs_t start = mixerProfileAT.tailSitterAuthorityStartTime;
        testNavFlags = owners[i];
        posControl.navState = states[i];
        rcProfile2 = false;
        now += 100;
        mixerATUpdateOutputs();
        outputProfileUpdateTask(0);
        EXPECT_EQ(1, currentMixerProfileIndex);
        EXPECT_FALSE(mixerATIsActive());
        EXPECT_EQ(start, mixerProfileAT.tailSitterAuthorityStartTime);
        EXPECT_NEAR(0.4f, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);

        testNavFlags = static_cast<navigationFSMStateFlags_t>(0);
        posControl.navState = NAV_STATE_IDLE;
        outputProfileUpdateTask(0);
        rcTransition = true;
        now += 100;
        mixerATUpdateOutputs();
        outputProfileUpdateTask(0);
        EXPECT_FALSE(mixerATIsActive());
        EXPECT_FALSE(isMixerTransitionMixing);
        EXPECT_EQ(1, currentMixerProfileIndex);
        EXPECT_NEAR(0.44f, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);

        rcTransition = false;
        rcProfile2 = true;
        outputProfileUpdateTask(0);
        EXPECT_FALSE(mixerATIsActive());
        rcProfile2 = false;
        outputProfileUpdateTask(0);
        EXPECT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
        EXPECT_EQ(MIXERAT_DIRECTION_TO_FW, mixerProfileAT.direction);
        EXPECT_NEAR(0.44f, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);
    }
}

TEST_F(MixerTransitionOutputsTest, RejectedRequestsAndDirectSwitchDoNotDiscardRecovery)
{
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    const timeMs_t start = mixerProfileAT.tailSitterAuthorityStartTime;
    for (const auto request : {MIXERAT_REQUEST_RTH, MIXERAT_REQUEST_MISSION_TO_FW, MIXERAT_REQUEST_NONE}) {
        now += 100;
        EXPECT_TRUE(mixerATUpdateState(request));
        EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
        EXPECT_EQ(1, currentMixerProfileIndex);
        EXPECT_TRUE(mixerProfileAT.tailSitterAuthorityRecovering);
        EXPECT_EQ(start, mixerProfileAT.tailSitterAuthorityStartTime);
        EXPECT_NEAR(0.2f + 0.8f * (now - start) / 2000, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);
    }
    const float authority = mixerATGetTailSitterMcAuthorityScale();
    EXPECT_FALSE(outputProfileDirectSwitchImmediate(-1));
    EXPECT_EQ(1, currentMixerProfileIndex);
    EXPECT_TRUE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_FLOAT_EQ(authority, mixerATGetTailSitterMcAuthorityScale());
}

TEST_F(MixerTransitionOutputsTest, NewCaptureDoesNotInheritPreviousRecoveryDeadline)
{
    mixerProfilesMutable(0)->mixer_config.vtolTransitionScaleRampTimeMs = 2000;
    finishEarlyTailsitterCapture();
    ASSERT_FALSE(HasFatalFailure());
    const timeMs_t oldDeadline = mixerProfileAT.tailSitterAuthorityStartTime + 2000;
    rcProfile2 = false;
    outputProfileUpdateTask(0);
    now += 700;
    outputProfileUpdateTask(0);
    ASSERT_EQ(0, currentMixerProfileIndex);
    rcProfile2 = true;
    outputProfileUpdateTask(0);
    now += 700;
    outputProfileUpdateTask(0);
    ASSERT_EQ(MIXERAT_PHASE_TAILSITTER_TO_MC_CAPTURE, mixerProfileAT.phase);
    ASSERT_EQ(1, currentMixerProfileIndex);
    EXPECT_FLOAT_EQ(0.2f, mixerATGetTailSitterMcAuthorityScale());
    const timeMs_t newStart = mixerProfileAT.tailSitterAuthorityStartTime;
    ASSERT_LT(now, oldDeadline);
    now += 100;
    outputProfileUpdateTask(0);
    now += 300;
    mixerATUpdateOutputs();
    outputProfileUpdateTask(0);
    ASSERT_GT(now, oldDeadline);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_TRUE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_NEAR(0.36f, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);
    now = newStart + 2000;
    mixerATUpdateOutputs();
    outputProfileUpdateTask(0);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
}

TEST_F(MixerTransitionOutputsTest, ImmediateEndpointReversalStartsInBothDirections)
{
    for (const bool tailsitter : {false, true}) {
        for (const bool toMc : {false, true}) {
            SCOPED_TRACE(::testing::Message() << "tailsitter=" << tailsitter << " toMc=" << toMc);
            SetUp();
            if (tailsitter) {
                tailSitter();
            }
            if (!toMc) {
                sourceMc();
            }
            systemConfigMutable()->vtolAutotransitionAlways = true;
            rcProfile2 = toMc;
            outputProfileUpdateTask(0);
            ASSERT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
            now += 700;
            outputProfileUpdateTask(0);
            if (tailsitter && toMc) {
                ASSERT_EQ(MIXERAT_PHASE_TAILSITTER_TO_MC_CAPTURE, mixerProfileAT.phase);
                attitude.values.pitch = 450;
                outputProfileUpdateTask(0);
                now += 300;
                outputProfileUpdateTask(0);
            }
            ASSERT_EQ(toMc ? 1 : 0, currentMixerProfileIndex);
            ASSERT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
            const float authority = mixerATGetTailSitterMcAuthorityScale();
            // Do not insert a task update to acknowledge the completed endpoint.
            rcProfile2 = !toMc;
            now += 1;
            outputProfileUpdateTask(0);
            EXPECT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
            EXPECT_EQ(toMc ? MIXERAT_DIRECTION_TO_FW : MIXERAT_DIRECTION_TO_MC, mixerProfileAT.direction);
            EXPECT_EQ(toMc ? 1 : 0, currentMixerProfileIndex);
            EXPECT_NEAR(authority, mixerATGetTailSitterMcAuthorityScale(), 0.002f);
            now += 700;
            outputProfileUpdateTask(0);
            EXPECT_EQ(toMc ? 0 : 1, currentMixerProfileIndex);
        }
    }
}

TEST_F(MixerTransitionOutputsTest, EndpointReversalWaitsForLiftPusherFadeInBothDirections)
{
    for (const bool toMc : {false, true}) {
        SCOPED_TRACE(toMc);
        SetUp();
        mixerProfilesMutable(0)->MotorMixers[0].throttle = 1.0f;
        mixerProfilesMutable(1)->MotorMixers[1].throttle = 1.0f;
        if (!toMc) {
            sourceMc();
        }
        systemConfigMutable()->vtolAutotransitionAlways = true;
        rcProfile2 = toMc;
        outputProfileUpdateTask(0);
        now += 700;
        outputProfileUpdateTask(0);
        ASSERT_EQ(MIXERAT_PHASE_POST_SWITCH_FADE, mixerProfileAT.phase);
        ASSERT_EQ(toMc ? 1 : 0, currentMixerProfileIndex);
        const timeMs_t fadeEnd = mixerProfileAT.postSwitchFadeStartTime + mixerProfileAT.postSwitchFadeDurationMs;
        rcProfile2 = !toMc;
        now = fadeEnd - 1;
        outputProfileUpdateTask(0);
        EXPECT_EQ(MIXERAT_PHASE_POST_SWITCH_FADE, mixerProfileAT.phase);
        EXPECT_EQ(toMc ? 1 : 0, currentMixerProfileIndex);
        now = fadeEnd;
        outputProfileUpdateTask(0);
        EXPECT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
        EXPECT_EQ(toMc ? MIXERAT_DIRECTION_TO_FW : MIXERAT_DIRECTION_TO_MC, mixerProfileAT.direction);
        EXPECT_EQ(toMc ? 1 : 0, currentMixerProfileIndex);
        EXPECT_FALSE(mixerProfileAT.aborted);
    }
}

TEST_F(MixerTransitionOutputsTest, EndpointReversalBeforeHotSwitchStillAbortsInBothDirections)
{
    for (const bool toMc : {false, true}) {
        SCOPED_TRACE(toMc);
        SetUp();
        tailSitter();
        if (!toMc) {
            sourceMc();
        }
        systemConfigMutable()->vtolAutotransitionAlways = true;
        rcProfile2 = toMc;
        outputProfileUpdateTask(0);
        now += 300;
        mixerATUpdateOutputs();
        const float authority = mixerATGetTailSitterMcAuthorityScale();
        rcProfile2 = !toMc;
        outputProfileUpdateTask(0);
        EXPECT_EQ(toMc ? 0 : 1, currentMixerProfileIndex);
        EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
        EXPECT_TRUE(mixerProfileAT.aborted);
        EXPECT_FALSE(isMixerTransitionMixing);
        EXPECT_FLOAT_EQ(authority, mixerATGetTailSitterMcAuthorityScale());
        now += 100;
        outputProfileUpdateTask(0);
        EXPECT_FALSE(mixerATIsActive());
        rcProfile2 = toMc;
        outputProfileUpdateTask(0);
        EXPECT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
    }
}

TEST_F(MixerTransitionOutputsTest, AlwaysOnHeldMiddleAfterCaptureDoesNotReverseToStaleEndpoint)
{
    systemConfigMutable()->vtolAutotransitionAlways = true;
    tailSitter();
    rcTransition = true;
    outputProfileUpdateTask(0);
    now += 700;
    outputProfileUpdateTask(0);
    attitude.values.pitch = 450;
    outputProfileUpdateTask(0);
    now += 300;
    outputProfileUpdateTask(0);
    ASSERT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    for (int tick = 0; tick < 10; tick++) {
        now += 100;
        mixerATUpdateOutputs();
        outputProfileUpdateTask(0);
        EXPECT_EQ(1, currentMixerProfileIndex);
        EXPECT_FALSE(mixerATIsActive());
        EXPECT_FALSE(isMixerTransitionMixing);
    }
    rcTransition = false;
    outputProfileUpdateTask(0);
    EXPECT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
    EXPECT_EQ(MIXERAT_DIRECTION_TO_FW, mixerProfileAT.direction);
}

TEST_F(MixerTransitionOutputsTest, ImmediateEndpointReversalCannotOverrideNavigationHandback)
{
    for (const bool toMc : {false, true}) {
        for (const auto owner : {NAV_AUTO_RTH, NAV_AUTO_WP}) {
            SCOPED_TRACE(::testing::Message() << "toMc=" << toMc << " owner=" << owner);
            SetUp();
            if (!toMc) {
                sourceMc();
            }
            systemConfigMutable()->vtolAutotransitionAlways = true;
            rcProfile2 = toMc;
            outputProfileUpdateTask(0);
            now += 700;
            outputProfileUpdateTask(0);
            ASSERT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
            ASSERT_EQ(toMc ? 1 : 0, currentMixerProfileIndex);
            testNavFlags = owner;
            posControl.navState = owner == NAV_AUTO_RTH ? NAV_STATE_RTH_HEAD_HOME : NAV_STATE_WAYPOINT_IN_PROGRESS;
            rcProfile2 = !toMc;
            outputProfileUpdateTask(0);
            EXPECT_FALSE(mixerATIsActive());
            testNavFlags = static_cast<navigationFSMStateFlags_t>(0);
            posControl.navState = NAV_STATE_IDLE;
            outputProfileUpdateTask(0);
            EXPECT_FALSE(mixerATIsActive());
            // Passing the matching profile bit through the middle is not an acknowledgement.
            rcTransition = true;
            rcProfile2 = toMc;
            outputProfileUpdateTask(0);
            EXPECT_FALSE(mixerATIsActive());
            EXPECT_FALSE(isMixerTransitionMixing);
            rcProfile2 = !toMc;
            rcTransition = false;
            outputProfileUpdateTask(0);
            EXPECT_FALSE(mixerATIsActive());
            EXPECT_EQ(toMc ? 1 : 0, currentMixerProfileIndex);
            rcProfile2 = toMc;
            outputProfileUpdateTask(0);
            rcProfile2 = !toMc;
            outputProfileUpdateTask(0);
            EXPECT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
            EXPECT_EQ(toMc ? MIXERAT_DIRECTION_TO_FW : MIXERAT_DIRECTION_TO_MC, mixerProfileAT.direction);
        }
    }
}

TEST_F(MixerTransitionOutputsTest, InterruptedPitchConfirmationDoesNotCompleteEarlyCapture)
{
    tailSitter();
    currentMixerConfig.vtolTransitionScaleRampTimeMs = 2000;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 700;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    attitude.values.pitch = 450;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 200;
    attitude.values.pitch = 551;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 100;
    attitude.values.pitch = 450;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 200;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    EXPECT_EQ(MIXERAT_PHASE_TAILSITTER_TO_MC_CAPTURE, mixerProfileAT.phase);
    now += 100;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_TRUE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_NEAR(0.58f, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);
}

TEST_F(MixerTransitionOutputsTest, CaptureReversalDoesNotJumpAuthority)
{
    tailSitter();
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 700;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 350;
    ASSERT_FLOAT_EQ(0.7f, mixerATGetTailSitterMcAuthorityScale());
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_FW);
    EXPECT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
    EXPECT_FLOAT_EQ(0.7f, mixerATGetTailSitterMcAuthorityScale());
}

TEST_F(MixerTransitionOutputsTest, CaptureReversalIntoDynamicOffFinishesPreviousRecovery)
{
    tailSitter();
    mixerProfilesMutable(1)->mixer_config.vtolTransitionDynamicMixer = false;
    mixerProfilesMutable(1)->mixer_config.vtolTransitionScaleRampTimeMs = 4000;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 700;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 350;
    ASSERT_FLOAT_EQ(0.7f, mixerATGetTailSitterMcAuthorityScale());
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_FW);
    EXPECT_FLOAT_EQ(0.7f, mixerATGetTailSitterMcAuthorityScale());
    now += 350;
    mixerATUpdateOutputs();
    EXPECT_FLOAT_EQ(0.85f, mixerATGetTailSitterMcAuthorityScale());
}

TEST_F(MixerTransitionOutputsTest, TailsitterAbortFromManualSwitchRecoversWithoutStartingAnotherTransition)
{
    tailSitter();
    sourceMc();
    rcTransition = true;
    outputProfileUpdateTask(0);
    ASSERT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
    now += 350;
    mixerATUpdateOutputs();
    const float before = mixerATGetTailSitterMcAuthorityScale();
    ASSERT_LT(before, 1.0f);
    rcTransition = false;
    outputProfileUpdateTask(0);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_FLOAT_EQ(before, mixerATGetTailSitterMcAuthorityScale());
    now += 700;
    mixerATUpdateOutputs();
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
}

TEST_F(MixerTransitionOutputsTest, TailsitterDynamicOffKeepsFullAuthority)
{
    tailSitter();
    mixerProfilesMutable(0)->mixer_config.vtolTransitionDynamicMixer = false;
    mixerProfilesMutable(1)->mixer_config.vtolTransitionDynamicMixer = false;
    sourceMc();
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_FW);
    now += 350;
    mixerATUpdateOutputs();
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
    EXPECT_FLOAT_EQ(1.0f, mixerATGetPusherScale());
    EXPECT_FLOAT_EQ(1.0f, mixerATGetLiftScale());
}

TEST_F(MixerTransitionOutputsTest, AbortRecoversMcAuthorityButDirectSwitchClearsIt)
{
    tailSitter();
    sourceMc();
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_FW);
    now += 350;
    mixerATUpdateOutputs();
    const float before = mixerATGetTailSitterMcAuthorityScale();
    ASSERT_LT(before, 1.0f);
    mixerATUpdateState(MIXERAT_REQUEST_ABORT);
    EXPECT_FLOAT_EQ(before, mixerATGetTailSitterMcAuthorityScale());
    now += 350;
    mixerATUpdateOutputs();
    EXPECT_NEAR((before + 1.0f) / 2, mixerATGetTailSitterMcAuthorityScale(), 0.00001f);
    ASSERT_TRUE(outputProfileDirectSwitchImmediate(0));
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
    EXPECT_FALSE(carryoverAtLoad);
}

TEST_F(MixerTransitionOutputsTest, WeathervaneWaitsForActualPostAbortAuthorityRecovery)
{
    tailSitter();
    mixerProfilesMutable(1)->mixer_config.vtolTransitionScaleRampTimeMs = 4000;
    sourceMc();
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_FW);
    now += 350;
    mixerATUpdateOutputs();
    ASSERT_LT(mixerATGetTailSitterMcAuthorityScale(), 1.0f);
    mixerATUpdateState(MIXERAT_REQUEST_ABORT);
    ASSERT_FALSE(mixerATIsActive());
    ASSERT_TRUE(mixerATOutputsAreSettling());

    vtolWeathervaneState_t observer = {};
    vtolWeathervaneInput_t input = {};
    input.session = 1;
    input.desiredTilt[0] = 60;
    input.horizontalLimit = 75;
    input.yawRateLimit = 15;
    for (unsigned elapsed = 100; elapsed < 4000; elapsed += 100) {
        now += 100;
        mixerATUpdateOutputs();
        ASSERT_TRUE(mixerATOutputsAreSettling());
        input.blockers = mixerATOutputsAreSettling() ? VTOL_WV_BLOCK_TRANSITION : 0;
        const auto output = vtolWeathervaneUpdate(&observer, &input, now);
        EXPECT_EQ(output.blockers, VTOL_WV_BLOCK_TRANSITION);
        EXPECT_EQ(output.filtered[0], 0);
        EXPECT_EQ(output.activeMs, 0);
    }
    now += 100;
    mixerATUpdateOutputs();
    ASSERT_FALSE(mixerATOutputsAreSettling());
    input.blockers = 0;
    EXPECT_EQ(vtolWeathervaneUpdate(&observer, &input, now).activeMs, 0);
}

TEST_F(MixerTransitionOutputsTest, OutputSettlingQueryIncludesHandoffAndDoesNotMutateMixer)
{
    ASSERT_FALSE(mixerATOutputsAreSettling());
    mixerProfileAT.servoHandoffMask = 1;
    mixerProfileAT.servoHandoffDurationMs = 4000;
    mixerProfileAT.servoHandoffStartTime = now;
    mixerProfileAT_t before;
    std::memcpy(&before, &mixerProfileAT, sizeof(before));
    ASSERT_TRUE(mixerATOutputsAreSettling());
    EXPECT_EQ(std::memcmp(&before, &mixerProfileAT, sizeof(before)), 0);
    // Only the existing mixer owner expires handoff; querying diagnostics cannot advance it.
    now += 5000;
    EXPECT_TRUE(mixerATOutputsAreSettling());
    EXPECT_EQ(std::memcmp(&before, &mixerProfileAT, sizeof(before)), 0);
    mixerProfileAT.servoHandoffMask = 0;
    mixerProfileAT.postSwitchFadeMotorMask = 1;
    EXPECT_TRUE(mixerATOutputsAreSettling());
    mixerProfileAT.postSwitchFadeMotorMask = 0;
    isMixerTransitionMixing = true;
    EXPECT_TRUE(mixerATOutputsAreSettling());
    isMixerTransitionMixing = false;
    EXPECT_FALSE(mixerATOutputsAreSettling());
}

TEST_F(MixerTransitionOutputsTest, DirectSwitchClearsMotorFadeAndServoHandoff)
{
    mixerProfileAT.phase = MIXERAT_PHASE_POST_SWITCH_FADE;
    mixerProfileAT.hotSwitchDone = true;
    mixerProfileAT.postSwitchFadeMotorMask = 0x1f;
    mixerProfileAT.servoHandoffMask = 3;
    isMixerTransitionMixing = true;
    ASSERT_TRUE(outputProfileDirectSwitchImmediate(1));
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_EQ(0, mixerProfileAT.postSwitchFadeMotorMask);
    EXPECT_EQ(0, mixerProfileAT.servoHandoffMask);
    EXPECT_FALSE(carryoverAtLoad);
    EXPECT_TRUE(servoCarryover);
    EXPECT_FALSE(isMixerTransitionMixing);
}

TEST_F(MixerTransitionOutputsTest, FailedDirectSwitchPreservesFade)
{
    mixerProfileAT.phase = MIXERAT_PHASE_POST_SWITCH_FADE;
    mixerProfileAT.postSwitchFadeMotorMask = 0x1f;
    mixerProfileAT.servoHandoffMask = 3;
    EXPECT_FALSE(outputProfileDirectSwitchImmediate(-1));
    EXPECT_EQ(MIXERAT_PHASE_POST_SWITCH_FADE, mixerProfileAT.phase);
    EXPECT_EQ(0x1f, mixerProfileAT.postSwitchFadeMotorMask);
    EXPECT_EQ(3, mixerProfileAT.servoHandoffMask);
    EXPECT_TRUE(servoCarryover);
}

TEST_F(MixerTransitionOutputsTest, AlwaysOnRequestsTransitionInsteadOfDirectSwitch)
{
    systemConfigMutable()->vtolAutotransitionAlways = true;
    rcProfile2 = true;
    outputProfileUpdateTask(0);
    ASSERT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
    EXPECT_EQ(0, currentMixerProfileIndex);
    now += 350;
    mixerATUpdateOutputs();
    EXPECT_FLOAT_EQ(0.5f, mixerProfileAT.motorRampProgress);
    now += 350;
    outputProfileUpdateTask(0);
    EXPECT_EQ(1, currentMixerProfileIndex);
}

TEST_F(MixerTransitionOutputsTest, DirectSwitchDoesNotStartARampInEitherDirection)
{
    for (const bool profile2 : {true, false}) {
        rcProfile2 = profile2;
        outputProfileUpdateTask(0);
        EXPECT_EQ(profile2 ? 1 : 0, currentMixerProfileIndex);
        EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
        EXPECT_EQ(0, mixerProfileAT.servoHandoffMask);
        EXPECT_EQ(0, mixerProfileAT.postSwitchFadeMotorMask);
        EXPECT_FALSE(carryoverAtLoad);
    }
}

TEST_F(MixerTransitionOutputsTest, NavigationHandbackStillRequiresMatchingSwitch)
{
    testNavFlags = NAV_AUTO_WP;
    rcProfile2 = true;
    outputProfileUpdateTask(0);
    EXPECT_EQ(0, currentMixerProfileIndex);
    testNavFlags = static_cast<navigationFSMStateFlags_t>(0);
    outputProfileUpdateTask(0);
    EXPECT_EQ(0, currentMixerProfileIndex);
    rcTransition = true;
    outputProfileUpdateTask(0);
    EXPECT_FALSE(mixerATIsActive());
    EXPECT_FALSE(isMixerTransitionMixing);
    rcTransition = false;
    rcProfile2 = false;
    outputProfileUpdateTask(0);
    rcProfile2 = true;
    outputProfileUpdateTask(0);
    EXPECT_EQ(1, currentMixerProfileIndex);
}

TEST_F(MixerTransitionOutputsTest, TailsitterRejectsZeroAuthorityAndAutonomousRequests)
{
    tailSitter();
    systemConfigMutable()->vtolTransitionMcAuthorityMinPercent = 0;
    EXPECT_FALSE(checkMixerATRequired(MIXERAT_REQUEST_MANUAL_TO_MC));
    systemConfigMutable()->vtolTransitionMcAuthorityMinPercent = 40;
    EXPECT_TRUE(checkMixerATRequired(MIXERAT_REQUEST_MANUAL_TO_MC));
    EXPECT_FALSE(checkMixerATRequired(MIXERAT_REQUEST_MISSION_TO_MC));
    EXPECT_FALSE(checkMixerATRequired(MIXERAT_REQUEST_LAND));
    sourceMc();
    EXPECT_FALSE(checkMixerATRequired(MIXERAT_REQUEST_MISSION_TO_FW));
    EXPECT_FALSE(checkMixerATRequired(MIXERAT_REQUEST_RTH));
}

TEST_F(MixerTransitionOutputsTest, TailsitterZeroRampDoesNotSkipAttitudeCapture)
{
    tailSitter();
    currentMixerConfig.vtolTransitionScaleRampTimeMs = 0;
    currentMixerConfig.switchTransitionTimer = 0;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    ASSERT_EQ(MIXERAT_PHASE_TAILSITTER_TO_MC_CAPTURE, mixerProfileAT.phase);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
    now += 10000;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    EXPECT_EQ(MIXERAT_PHASE_TAILSITTER_TO_MC_CAPTURE, mixerProfileAT.phase);
}

TEST_F(MixerTransitionOutputsTest, DisarmClearsTailsitterRecovery)
{
    tailSitter();
    sourceMc();
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_FW);
    now += 350;
    mixerATUpdateOutputs();
    mixerATUpdateState(MIXERAT_REQUEST_ABORT);
    ASSERT_TRUE(mixerProfileAT.tailSitterAuthorityRecovering);
    armingFlags = 0;
    outputProfileUpdateTask(0);
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
}

TEST_F(MixerTransitionOutputsTest, FastOutputSamplesDoNotBypassAirspeedConfirmation)
{
    sourceMc();
    systemConfigMutable()->vtolTransitionToFwMinAirspeed = 1000;
    validAirspeed = true;
    airspeed = 0;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_FW);
    // A brief spike cannot complete the switch, even with frequent output updates.
    for (unsigned elapsed = 1; elapsed <= 700; elapsed++) {
        now = 1000 + elapsed;
        airspeed = elapsed <= 20 ? 1200 : 500;
        mixerATUpdateOutputs();
        if (elapsed % 100 == 0) {
            mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_FW);
        }
        ASSERT_EQ(1, currentMixerProfileIndex);
    }
    airspeed = 1200;
    for (unsigned elapsed = 1; elapsed <= 400; elapsed++) {
        now++;
        mixerATUpdateOutputs();
    }
    EXPECT_EQ(1, currentMixerProfileIndex);
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_FW);
    EXPECT_EQ(0, currentMixerProfileIndex);
}

TEST_F(MixerTransitionOutputsTest, PostSwitchOutputUpdateDoesNotCompleteOwnerState)
{
    mixerProfileAT.phase = MIXERAT_PHASE_POST_SWITCH_FADE;
    mixerProfileAT.direction = MIXERAT_DIRECTION_TO_FW;
    mixerProfileAT.postSwitchFadeDurationMs = 700;
    mixerProfileAT.postSwitchFadeStartTime = now;
    mixerProfileAT.postSwitchFadeInitialScale = 0.4f;
    for (unsigned elapsed = 10; elapsed <= 800; elapsed += 10) {
        now = 1000 + elapsed;
        mixerATUpdateOutputs();
        EXPECT_NEAR(0.4f * (1 - std::min(elapsed / 700.0f, 1.0f)), mixerATGetLiftScale(), 0.00001f);
        EXPECT_EQ(MIXERAT_PHASE_POST_SWITCH_FADE, mixerProfileAT.phase);
    }
    mixerATUpdateState(MIXERAT_REQUEST_NONE);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
}

TEST_F(MixerTransitionOutputsTest, RepeatedAlwaysOnTailsitterTransitionsDoNotRetainAuthorityOrCapture)
{
    tailSitter();
    systemConfigMutable()->vtolAutotransitionAlways = true;
    for (int cycle = 0; cycle < 10; cycle++) {
        for (const bool toMc : {true, false}) {
            rcProfile2 = toMc;
            attitude.values.pitch = 450;
            outputProfileUpdateTask(0);
            ASSERT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
            for (unsigned elapsed = 10; elapsed <= 1500; elapsed += 10) {
                now += 10;
                mixerATUpdateOutputs();
                if (elapsed % 100 == 0) {
                    outputProfileUpdateTask(0);
                }
                EXPECT_GE(mixerATGetTailSitterMcAuthorityScale(), 0.4f);
                EXPECT_LE(mixerATGetTailSitterMcAuthorityScale(), 1.0f);
            }
            ASSERT_EQ(toMc ? 1 : 0, currentMixerProfileIndex);
            ASSERT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
            EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
            EXPECT_FALSE(isMixerTransitionMixing);
            EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
        }
    }
}

TEST_F(MixerTransitionOutputsTest, FailsafeDuringCaptureKeepsMcAndRecoversAuthority)
{
    tailSitter();
    systemConfigMutable()->vtolAutotransitionAlways = true;
    rcProfile2 = true;
    outputProfileUpdateTask(0);
    now += 700;
    outputProfileUpdateTask(0);
    ASSERT_EQ(MIXERAT_PHASE_TAILSITTER_TO_MC_CAPTURE, mixerProfileAT.phase);
    now += 100;
    const float before = mixerATGetTailSitterMcAuthorityScale();
    flightModeFlags = FAILSAFE_MODE;
    rcProfile2 = false;
    outputProfileUpdateTask(0);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
    EXPECT_EQ(1, currentMixerProfileIndex);
    EXPECT_FLOAT_EQ(before, mixerATGetTailSitterMcAuthorityScale());
    for (int tick = 0; tick < 8; tick++) {
        now += 100;
        mixerATUpdateOutputs();
        outputProfileUpdateTask(0);
        EXPECT_EQ(1, currentMixerProfileIndex);
        EXPECT_FALSE(isMixerTransitionMixing);
    }
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
    EXPECT_FALSE(mixerProfileAT.tailSitterAuthorityRecovering);
}

TEST_F(MixerTransitionOutputsTest, TimerRampAndOwnerSwitchSurviveClockWrap)
{
    now = UINT32_MAX - 349;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    for (unsigned elapsed = 10; elapsed <= 700; elapsed += 10) {
        now += 10;
        mixerATUpdateOutputs();
        EXPECT_NEAR(elapsed / 700.0f, mixerProfileAT.motorRampProgress, 0.00001f);
        EXPECT_EQ(0, currentMixerProfileIndex);
    }
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    EXPECT_EQ(1, currentMixerProfileIndex);
}

TEST_F(MixerTransitionOutputsTest, FullTailsitterAuthorityStillRequiresStableCaptureAttitude)
{
    tailSitter();
    systemConfigMutable()->vtolTransitionMcAuthorityMinPercent = 100;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 700;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    attitude.values.pitch = 450;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 200;
    attitude.values.pitch = 600;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 200;
    attitude.values.pitch = 450;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    now += 200;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    EXPECT_EQ(MIXERAT_PHASE_TAILSITTER_TO_MC_CAPTURE, mixerProfileAT.phase);
    EXPECT_FLOAT_EQ(1.0f, mixerATGetTailSitterMcAuthorityScale());
    now += 100;
    mixerATUpdateState(MIXERAT_REQUEST_MANUAL_TO_MC);
    EXPECT_EQ(MIXERAT_PHASE_IDLE, mixerProfileAT.phase);
}

TEST_F(MixerTransitionOutputsTest, AlwaysOnRthHandbackBlocksStaleSwitchAndMiddlePosition)
{
    systemConfigMutable()->vtolAutotransitionAlways = true;
    testNavFlags = NAV_AUTO_RTH;
    rcProfile2 = true;
    outputProfileUpdateTask(0);
    EXPECT_EQ(0, currentMixerProfileIndex);
    testNavFlags = static_cast<navigationFSMStateFlags_t>(0);
    rcTransition = true;
    outputProfileUpdateTask(0);
    EXPECT_FALSE(mixerATIsActive());
    EXPECT_FALSE(isMixerTransitionMixing);
    rcTransition = false;
    rcProfile2 = false;
    outputProfileUpdateTask(0);
    EXPECT_FALSE(mixerATIsActive());
    rcProfile2 = true;
    outputProfileUpdateTask(0);
    EXPECT_EQ(MIXERAT_PHASE_TRANSITIONING, mixerProfileAT.phase);
    EXPECT_EQ(0, currentMixerProfileIndex);
}
