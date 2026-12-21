#include <cstring>
#include "gtest/gtest.h"

extern "C" {
#include "platform.h"
#include "fc/runtime_config.h"
#include "flight/imu.h"
#include "build/debug.h"
#include "msp/msp_protocol_v2_inav.h"
#define _Static_assert static_assert
#include "navigation/marker_guidance.h"
#undef _Static_assert
#include "navigation/navigation_vtol_mc_protection.h"
#include "navigation/navigation_vtol_heading_logic.h"
#include "navigation/navigation_vtol_weathervane_logic.h"
#include "navigation/navigation_vtol_weathervane_control.h"
#include "navigation/navigation_vtol_weathervane_context.h"

navConfig_t navConfig_System;
navigationPosControl_t posControl;
attitudeEulerAngles_t attitude;
uint32_t armingFlags;
uint32_t flightModeFlags;
uint32_t stateFlags;
bool isMixerTransitionMixing;

static timeMs_t nowMs;
static navigationFSMStateFlags_t currentFlags;
static bool recoveryActive;
static bool captureActive;
static bool transitionActive;
static bool outputsSettling;
static bool transitionCaptureActive;
static navVtolHeadingState_t retainedHeading;

timeMs_t millis(void) { return nowMs; }
bool areSensorsCalibrating(void) { return false; }
navigationFSMStateFlags_t navGetCurrentStateFlags(void) { return currentFlags; }
const navEstimatedPosVel_t *navGetCurrentActualPositionAndVelocity(void) { return &posControl.actualState.abs; }
bool navigationRTHAllowsLanding(void) { return true; }
bool navigationVtolMcProtectionGuidanceRecoveryActive(void) { return recoveryActive; }
bool navigationVtolMcProtectionPositionCaptureActive(void) { return captureActive; }
bool navigationVtolMcProtectionPositionCapturePending(uint32_t) { return captureActive; }
bool mixerATIsActive(void) { return transitionActive; }
bool mixerATOutputsAreSettling(void) { return outputsSettling; }
bool navigationVtolTransitionCaptureActive(void) { return transitionCaptureActive; }
void navigationAcceptMarkerHeading(int32_t headingCd)
{
    navVtolHeadingAcceptMarker(&retainedHeading,
        navVtolHeadingRetained(retainedHeading.owner, NAV_VTOL_MIXERAT_MODE_RTH,
            ARMING_FLAG(ARMED), STATE(MULTIROTOR), false, false), transitionCaptureActive, headingCd);
}
void navigationVtolMcProtectionResetLandingSettle(void) {}
void setDesiredPosition(const fpVector3_t *position, int32_t yaw, navSetWaypointFlags_t mask)
{
    if (mask & NAV_POS_UPDATE_XY) {
        posControl.desiredState.pos.x = position->x;
        posControl.desiredState.pos.y = position->y;
    }
    if (mask & NAV_POS_UPDATE_Z) {
        posControl.desiredState.pos.z = position->z;
    }
    if (mask & NAV_POS_UPDATE_HEADING) {
        posControl.desiredState.yaw = yaw;
    }
}
}

TEST(MarkerGuidanceProtocolTest, CommandDoesNotAliasUpstreamCompassOrEscCommands)
{
    EXPECT_EQ(0x2235, MSP2_INAV_SET_MARKER_GUIDANCE_TARGET);
    EXPECT_NE(MSP2_INAV_MAG_UNALIGNED, MSP2_INAV_SET_MARKER_GUIDANCE_TARGET);
    EXPECT_NE(MSP2_INAV_ESC_SRXL2_STATUS, MSP2_INAV_SET_MARKER_GUIDANCE_TARGET);
    EXPECT_NE(MSP2_INAV_ESC_SRXL2_CALIBRATE, MSP2_INAV_SET_MARKER_GUIDANCE_TARGET);
    EXPECT_NE(MSP2_INAV_SERIAL_PADS, MSP2_INAV_SET_MARKER_GUIDANCE_TARGET);
    EXPECT_NE(MSP2_INAV_SET_SERIAL_PAD, MSP2_INAV_SET_MARKER_GUIDANCE_TARGET);
}

class MarkerGuidanceRuntimeTest : public ::testing::Test {
protected:
    uint64_t captureTimeUs;
    vtolWeathervaneState_t weathervane = {};
    uint32_t weathervaneFlags = 0;
    vtolWvControlState_t activeWind = {};
    void SetUp() override
    {
        markerGuidanceReset();
        memset(&navConfig_System, 0, sizeof(navConfig_System));
        memset(&posControl, 0, sizeof(posControl));
        memset(&attitude, 0, sizeof(attitude));
        navConfig_System.general.marker_guidance_source = NAV_MARKER_GUIDANCE_SOURCE_MSP;
        navConfig_System.general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_PL;
        navConfig_System.general.marker_guidance_radius_cm = 5;
        navConfig_System.general.marker_guidance_max_offset_cm = 5000;
        navConfig_System.general.marker_guidance_max_target_age_ms = 500;
        navConfig_System.general.marker_guidance_lost_hold_time_ms = 1500;
        navConfig_System.general.marker_guidance_retry_min_alt_cm = 50;
        navConfig_System.general.marker_guidance_low_alt_lock_xy = true;
        armingFlags = ARMED;
        flightModeFlags = NAV_POSHOLD_MODE;
        stateFlags = MULTIROTOR;
        currentFlags = static_cast<navigationFSMStateFlags_t>(NAV_CTL_POS | NAV_CTL_ALT | NAV_CTL_YAW);
        posControl.navState = NAV_STATE_POSHOLD_3D_IN_PROGRESS;
        posControl.flags.estPosStatus = EST_TRUSTED;
        posControl.flags.estVelStatus = EST_TRUSTED;
        posControl.flags.estAltStatus = EST_TRUSTED;
        nowMs = 1000;
        captureTimeUs = 1000000;
        recoveryActive = false;
        captureActive = false;
        transitionActive = false;
        outputsSettling = false;
        transitionCaptureActive = false;
        retainedHeading = {};
        isMixerTransitionMixing = false;
        debugMode = DEBUG_NONE;
        weathervane = {};
        weathervaneFlags = 0;
        activeWind = {};
    }

    void tick(unsigned elapsed = 20)
    {
        nowMs += elapsed;
        markerGuidanceUpdate(currentFlags);
    }

    void sample(int north = 100, int east = 100, unsigned agl = 100, int yawErrorDeciDeg = 0)
    {
        markerGuidanceTargetUpdate_t pose = {};
        pose.offsetNorthCm = north - posControl.actualState.abs.pos.x;
        pose.offsetEastCm = east - posControl.actualState.abs.pos.y;
        pose.markerAglCm = agl;
        pose.yawErrorDeciDeg = yawErrorDeciDeg;
        pose.captureTimeUs = captureTimeUs;
        captureTimeUs += 100000;
        markerGuidanceMspResponse_t response = {};
        ASSERT_TRUE(markerGuidanceHandleMspTargetUpdate(&pose, &response));
        ASSERT_EQ(1, response.accepted);
        tick(100);
    }

    markerGuidanceMspResponse_t timedSample(uint64_t captureUs, unsigned ageMs = 0, int north = 100, int east = 100,
        int yawErrorDeciDeg = 0)
    {
        markerGuidanceTargetUpdate_t pose = {};
        pose.offsetNorthCm = north;
        pose.offsetEastCm = east;
        pose.markerAglCm = 100;
        pose.captureTimeUs = captureUs;
        pose.captureAgeMs = ageMs;
        pose.yawErrorDeciDeg = yawErrorDeciDeg;
        markerGuidanceMspResponse_t response = {};
        EXPECT_TRUE(markerGuidanceHandleMspTargetUpdate(&pose, &response));
        return response;
    }

    bool observedVelocityValid()
    {
        debugMode = DEBUG_MARKER_GUIDANCE;
        markerGuidanceUpdateDebug();
        return (debug[0] & (1U << 24)) != 0;
    }

    void acquire(unsigned agl = 100)
    {
        sample(100, 100, agl);
        sample(100, 100, agl);
        sample(100, 100, agl);
        ASSERT_TRUE(markerGuidanceOwnsPositionTarget());
        EXPECT_EQ(MARKER_GUIDANCE_AXIS_BOTH, markerGuidanceConsumePositionControllerRetargetAxes());
    }

    void selectLanding(bool mission = false)
    {
        flightModeFlags = mission ? NAV_WP_MODE : NAV_RTH_MODE;
        currentFlags = static_cast<navigationFSMStateFlags_t>(NAV_CTL_POS | NAV_CTL_ALT | NAV_CTL_YAW | NAV_CTL_LAND);
        posControl.navState = mission ? NAV_STATE_WAYPOINT_RTH_LAND : NAV_STATE_RTH_LANDING;
    }

    vtolWvControlOutput_t controlHeading(bool windEnabled = true, bool vector = false)
    {
        // Same order as applyMulticopterNavigationController: apply the live PL
        // target before active weathervaning observes ownership and recovery.
        if (currentFlags & NAV_CTL_YAW) {
            markerGuidanceApplyHeadingOverride(&posControl.desiredState.yaw);
        }
        vtolWvControlInput_t input = {};
        input.enabled = windEnabled;
        input.armed = ARMING_FLAG(ARMED);
        input.vtolMc = STATE(MULTIROTOR);
        input.owner = navVtolWeathervaneOwnerForState(posControl.navState, false);
        input.altitudeOnly = input.owner == NAV_VTOL_MIXERAT_MODE_ALTHOLD;
        input.transition = transitionActive || outputsSettling || isMixerTransitionMixing;
        input.captureStop = transitionCaptureActive;
        input.recovery = recoveryActive || captureActive;
        input.explicitHeading = markerGuidanceOwnsHeading();
        input.markerXy = markerGuidanceOwnsPositionTarget();
        input.pilotYaw = !FLIGHT_MODE(FAILSAFE_MODE) && posControl.flags.isAdjustingHeading;
        input.pilotXy = !FLIGHT_MODE(FAILSAFE_MODE) && posControl.flags.isAdjustingPosition;
        input.touchdown = STATE(LANDING_DETECTED) || (currentFlags & NAV_CTL_EMERG);
        input.yawCd = posControl.actualState.yaw;
        input.inheritedHeadingCd = posControl.desiredState.yaw;
        input.controlValid = (currentFlags & (NAV_CTL_POS | NAV_CTL_ALT | NAV_CTL_YAW)) ==
            (NAV_CTL_POS | NAV_CTL_ALT | NAV_CTL_YAW);
        if (input.altitudeOnly) {
            input.controlValid = FLIGHT_MODE(ANGLE_MODE) && !FLIGHT_MODE(HEADING_MODE) &&
                !FLIGHT_MODE(FAILSAFE_MODE) && !posControl.flags.forcedRTHActivated && (currentFlags & NAV_CTL_ALT);
        }
        input.estimatesValid = posControl.flags.estPosStatus == EST_TRUSTED &&
            posControl.flags.estVelStatus == EST_TRUSTED && posControl.flags.estAltStatus == EST_TRUSTED;
        input.desiredTiltDeg[0] = 6;
        if (vector) {
            input.sample.valid = input.sample.fresh = true;
            input.sample.slope[0] = -0.12f;
        }
        input.rateLimit = 5;
        input.deadbandDeg = 1;
        const auto output = vtolWvControlUpdate(&activeWind, &input, nowMs);
        if (output.ownsHeading) {
            posControl.desiredState.yaw = output.commandCd;
        }
        return output;
    }

    void startActiveWind()
    {
        for (unsigned i = 0; i < 50; i++) {
            tick();
            controlHeading();
        }
        ASSERT_GT(activeWind.commandCd, 0);
        ASSERT_TRUE(activeWind.wasOwner);
    }

    navSystemStatus_State_e guidanceState()
    {
        return markerGuidanceOverrideNavStatusState(MW_NAV_STATE_LAND_IN_PROGRESS);
    }

    vtolWeathervaneOutput_t observeHeading(uint8_t session = 1, bool pilotYaw = false, uint16_t blockers = 0)
    {
        // Match navigation.c ordering: marker update, heading controller, then read-only observer.
        if (currentFlags & NAV_CTL_YAW) {
            markerGuidanceApplyHeadingOverride(&posControl.desiredState.yaw);
        }
        const auto desiredBefore = posControl.desiredState;
        const auto retainedBefore = retainedHeading;
        vtolWeathervaneInput_t input = {};
        input.session = session;
        input.pilotYawAccepted = pilotYaw;
        input.blockers = blockers;
        input.horizontalLimit = 75;
        input.yawRateLimit = 15;
        input.desiredTilt[0] = 60;
        const bool markerOwns = markerGuidanceOwnsHeading();
        if (markerOwns) {
            input.blockers |= VTOL_WV_BLOCK_HEADING_OWNER;
        }
        if (navigationVtolMcProtectionGuidanceRecoveryActive()) {
            input.blockers |= VTOL_WV_BLOCK_RECOVERY;
        }
        auto output = vtolWeathervaneUpdate(&weathervane, &input, nowMs);
        weathervaneFlags = vtolWeathervaneDebugFlags(&output, markerOwns ? VTOL_WV_STATUS_MARKER_HEADING : 0);
        EXPECT_EQ(posControl.desiredState.yaw, desiredBefore.yaw);
        EXPECT_FLOAT_EQ(posControl.desiredState.pos.x, desiredBefore.pos.x);
        EXPECT_FLOAT_EQ(posControl.desiredState.pos.y, desiredBefore.pos.y);
        EXPECT_EQ(retainedHeading.command, retainedBefore.command);
        EXPECT_EQ(retainedHeading.target, retainedBefore.target);
        return output;
    }
};

TEST_F(MarkerGuidanceRuntimeTest, ActiveWindYieldsOnFirstAppliedMarkerAndStaysCancelledThroughLoss)
{
    for (unsigned context = 0; context < 3; context++) {
        SetUp();
        if (context) {
            selectLanding(context == 2);
        }
        startActiveWind();
        posControl.actualState.yaw = 9000;
        acquire();
        EXPECT_FALSE(markerGuidanceOwnsHeading()); // Refreshed at application, not the previous tick.
        for (unsigned lossMs : {0U, 600U, 2000U}) {
            tick(lossMs);
            const auto output = controlHeading();
            EXPECT_EQ(output.status, VTOL_WV_CONTROL_CANCELLED);
            EXPECT_FALSE(output.ownsHeading);
            EXPECT_TRUE(markerGuidanceOwnsHeading());
            EXPECT_EQ(posControl.desiredState.yaw, 9000);
            EXPECT_EQ(activeWind.filteredTiltDeg[0], 0);
        }
        sample(100, 100, 100, 400);
        EXPECT_FALSE(controlHeading().ownsHeading);
        EXPECT_EQ(posControl.desiredState.yaw, 13000);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, ActiveWindDoesNotResumeWhenPlReleasesHeadingOrEstimatesFail)
{
    for (unsigned reason = 0; reason < 3; reason++) {
        SetUp();
        selectLanding();
        startActiveWind();
        acquire();
        ASSERT_FALSE(controlHeading().ownsHeading);
        switch (reason) {
        case 0: navConfig_System.general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_OFF; break;
        case 1: flightModeFlags |= FAILSAFE_MODE; break;
        case 2: posControl.flags.estPosStatus = EST_NONE; break;
        }
        tick();
        posControl.desiredState.yaw = 17000; // Whatever the remaining navigation owner chose.
        EXPECT_EQ(controlHeading().status, VTOL_WV_CONTROL_CANCELLED);
        EXPECT_FALSE(markerGuidanceOwnsHeading());
        EXPECT_EQ(posControl.desiredState.yaw, 17000);
        posControl.flags.estPosStatus = EST_TRUSTED;
        tick();
        EXPECT_FALSE(controlHeading().ownsHeading);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, ActiveWindRespectsPlRecoveryHeadingAndFreshSampleAfterRecovery)
{
    selectLanding();
    startActiveWind();
    posControl.actualState.yaw = 9000;
    acquire();
    controlHeading();
    recoveryActive = true;
    posControl.actualState.yaw = 13000;
    tick();
    EXPECT_FALSE(controlHeading().ownsHeading);
    EXPECT_EQ(posControl.desiredState.yaw, 13000);
    sample(100, 100, 100, 400);
    recoveryActive = false;
    tick();
    EXPECT_FALSE(controlHeading().ownsHeading);
    EXPECT_EQ(posControl.desiredState.yaw, 13000);
    sample(100, 100, 100, 400);
    EXPECT_FALSE(controlHeading().ownsHeading);
    EXPECT_EQ(posControl.desiredState.yaw, 17000);
}

TEST_F(MarkerGuidanceRuntimeTest, ActiveWindPausesForGuidanceRecoveryBeforeFirstMarker)
{
    startActiveWind();
    recoveryActive = true;
    posControl.actualState.yaw = 13000;
    tick();
    EXPECT_EQ(controlHeading().status, VTOL_WV_CONTROL_RECOVERY);
    EXPECT_EQ(posControl.desiredState.yaw, 13000);
    EXPECT_EQ(activeWind.filteredTiltDeg[0], 0);
    sample();
    sample();
    sample();
    EXPECT_FALSE(markerGuidanceOwnsHeading());
    recoveryActive = false;
    tick();
    EXPECT_TRUE(controlHeading().ownsHeading);
    EXPECT_EQ(posControl.desiredState.yaw, 13000);
    sample(); // Only a new post-recovery pose may take over.
    EXPECT_EQ(controlHeading().status, VTOL_WV_CONTROL_CANCELLED);
    EXPECT_TRUE(markerGuidanceOwnsHeading());
}

TEST_F(MarkerGuidanceRuntimeTest, ActiveWindCannotFightYawOverrideOrNewMarkerAfterPilotRelease)
{
    for (bool duringRecovery : {false, true}) {
        SetUp();
        selectLanding();
        startActiveWind();
        acquire();
        controlHeading();
        recoveryActive = duringRecovery;
        posControl.flags.isAdjustingHeading = true;
        tick();
        posControl.actualState.yaw = posControl.desiredState.yaw = 17000;
        EXPECT_FALSE(controlHeading().ownsHeading);
        EXPECT_FALSE(markerGuidanceOwnsHeading());
        EXPECT_EQ(posControl.desiredState.yaw, 17000);
        recoveryActive = false;
        tick();
        posControl.flags.isAdjustingHeading = false;
        tick();
        EXPECT_FALSE(controlHeading().ownsHeading);
        EXPECT_FALSE(markerGuidanceOwnsHeading());
        sample(100, 100, 100, -400);
        EXPECT_FALSE(controlHeading().ownsHeading);
        EXPECT_TRUE(markerGuidanceOwnsHeading());
        EXPECT_EQ(posControl.desiredState.yaw, 13000);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, ActiveWindPositionAndAltitudeSticksLeaveMarkerYawPriority)
{
    for (bool altitude : {false, true}) {
        SetUp();
        startActiveWind();
        posControl.actualState.yaw = 9000;
        acquire();
        controlHeading();
        posControl.flags.isAdjustingAltitude = altitude;
        posControl.flags.isAdjustingPosition = !altitude;
        tick();
        EXPECT_FALSE(controlHeading().ownsHeading);
        EXPECT_TRUE(markerGuidanceOwnsHeading());
        EXPECT_EQ(posControl.desiredState.yaw, 9000);
        EXPECT_EQ(markerGuidanceOwnsPositionTarget(), altitude);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, DisabledActiveWindLeavesNormalPlHeadingAndPositionUnchanged)
{
    selectLanding();
    posControl.actualState.yaw = 9000;
    acquire();
    const auto position = posControl.desiredState.pos;
    for (unsigned lossMs : {0U, 600U, 2000U}) {
        tick(lossMs);
        EXPECT_FALSE(controlHeading(false).ownsHeading);
        EXPECT_FALSE(activeWind.initialized);
        EXPECT_TRUE(markerGuidanceOwnsHeading());
        EXPECT_EQ(posControl.desiredState.yaw, 9000);
        EXPECT_EQ(posControl.desiredState.pos.x, position.x);
        EXPECT_EQ(posControl.desiredState.pos.y, position.y);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, ActiveWindCaptureCannotReplayPreTransitionMarker)
{
    selectLanding(true);
    startActiveWind();
    acquire();
    controlHeading();
    transitionActive = true;
    tick();
    EXPECT_FALSE(controlHeading().ownsHeading);
    EXPECT_FALSE(markerGuidanceOwnsHeading());
    transitionActive = false;
    transitionCaptureActive = true;
    sample();
    EXPECT_FALSE(controlHeading().ownsHeading);
    EXPECT_FALSE(markerGuidanceOwnsHeading());
    transitionCaptureActive = false;
    posControl.actualState.yaw = posControl.desiredState.yaw = 20000;
    tick();
    EXPECT_FALSE(controlHeading().ownsHeading);
    EXPECT_FALSE(markerGuidanceOwnsHeading());
    EXPECT_EQ(posControl.desiredState.yaw, 20000);
    sample(100, 100, 100, -100);
    EXPECT_FALSE(controlHeading().ownsHeading);
    EXPECT_TRUE(markerGuidanceOwnsHeading());
    EXPECT_EQ(posControl.desiredState.yaw, 19000);
}

TEST_F(MarkerGuidanceRuntimeTest, ManualTransitionAndOutputRecoveryBlockPlUntilNewPose)
{
    for (bool landing : {false, true}) {
        for (unsigned phase = 0; phase < 4; phase++) {
            SetUp();
            if (landing) {
                selectLanding();
            }
            posControl.actualState.yaw = 9000;
            acquire();
            controlHeading();
            const auto savedFlags = currentFlags;
            switch (phase) {
            case 0: isMixerTransitionMixing = true; break;
            case 1: transitionActive = true; break;
            case 2: outputsSettling = true; break;
            case 3: currentFlags = static_cast<navigationFSMStateFlags_t>(currentFlags | NAV_MIXERAT); break;
            }
            int32_t heading = 17000;
            EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading)); // Also before the PL update.
            EXPECT_EQ(heading, 17000);
            tick();
            EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
            sample(100, 100, 100, 400);
            EXPECT_FALSE(controlHeading().ownsHeading);
            EXPECT_FALSE(markerGuidanceOwnsHeading());
            EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
            isMixerTransitionMixing = transitionActive = outputsSettling = false;
            currentFlags = savedFlags;
            tick();
            EXPECT_FALSE(controlHeading().ownsHeading);
            EXPECT_FALSE(markerGuidanceOwnsHeading());
            EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
            sample(100, 100, 100, 400);
            EXPECT_FALSE(controlHeading().ownsHeading);
            EXPECT_TRUE(markerGuidanceOwnsHeading());
            EXPECT_EQ(posControl.desiredState.yaw, 13000);
        }
    }
}

TEST_F(MarkerGuidanceRuntimeTest, ActiveWindModeExitClearsBothOwnersAndStartsAtCurrentHeading)
{
    selectLanding();
    startActiveWind();
    acquire();
    controlHeading();
    flightModeFlags = NAV_ALTHOLD_MODE;
    currentFlags = NAV_CTL_ALT;
    posControl.navState = NAV_STATE_ALTHOLD_IN_PROGRESS;
    tick();
    EXPECT_FALSE(controlHeading().ownsHeading);
    // ALTHOLD starts an independent observer, not a continuation of LAND.
    EXPECT_EQ(activeWind.owner, NAV_VTOL_MIXERAT_MODE_ALTHOLD);
    EXPECT_FALSE(activeWind.wasOwner);
    EXPECT_FALSE(activeWind.cancelled);
    EXPECT_FALSE(activeWind.vector.ready);
    EXPECT_EQ(activeWind.commandCd, 0);
    EXPECT_FALSE(markerGuidanceOwnsHeading());
    selectLanding();
    posControl.actualState.yaw = 27000;
    tick();
    EXPECT_TRUE(controlHeading().ownsHeading);
    EXPECT_EQ(posControl.desiredState.yaw, 27000);
    EXPECT_FALSE(markerGuidanceOwnsHeading());
    sample(100, 100, 100, -100);
    EXPECT_FALSE(controlHeading().ownsHeading);
    EXPECT_EQ(posControl.desiredState.yaw, 26000);
}

TEST_F(MarkerGuidanceRuntimeTest, ActiveWindDoesNotTreatUnconfirmedOrContainmentPoseAsHeadingOwner)
{
    startActiveWind();
    sample();
    EXPECT_TRUE(controlHeading().ownsHeading);
    EXPECT_FALSE(markerGuidanceOwnsHeading());
    navConfig_System.general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_CONTAINMENT;
    tick();
    sample();
    sample();
    EXPECT_TRUE(controlHeading().ownsHeading);
    EXPECT_FALSE(markerGuidanceOwnsHeading());
    EXPECT_FALSE(activeWind.cancelled);
}

TEST_F(MarkerGuidanceRuntimeTest, WeathervaneRespectsMarkerHeadingThroughLossFallbackAndReacquisition)
{
    for (unsigned context = 0; context < 3; context++) {
        SetUp();
        if (context) {
            selectLanding(context == 2);
        }
        posControl.actualState.yaw = 9000;
        acquire();
        EXPECT_FALSE(markerGuidanceOwnsHeading());
        for (unsigned lossMs : {0U, 600U, 2000U}) {
            tick(lossMs);
            const auto output = observeHeading();
            EXPECT_TRUE(output.blockers & VTOL_WV_BLOCK_HEADING_OWNER);
            EXPECT_TRUE(weathervaneFlags & VTOL_WV_STATUS_MARKER_HEADING);
            EXPECT_EQ(output.activeMs, 0);
            EXPECT_EQ(output.filtered[0], 0);
            EXPECT_TRUE(markerGuidanceOwnsHeading());
        }
        sample(100, 100, 100, 400);
        EXPECT_TRUE(observeHeading().blockers & VTOL_WV_BLOCK_HEADING_OWNER);
        int32_t heading = 0;
        ASSERT_TRUE(markerGuidanceGetHeadingTarget(&heading));
        EXPECT_EQ(13000, heading);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, WeathervaneDoesNotRestoreHeadingAfterPilotCancellationOrModeExit)
{
    acquire();
    EXPECT_TRUE(observeHeading().blockers & VTOL_WV_BLOCK_HEADING_OWNER);
    posControl.flags.isAdjustingHeading = true;
    tick();
    auto output = observeHeading(1, true);
    EXPECT_TRUE(output.blockers & VTOL_WV_BLOCK_PILOT);
    EXPECT_FALSE(weathervaneFlags & VTOL_WV_STATUS_MARKER_HEADING);
    posControl.flags.isAdjustingHeading = false;
    tick();
    EXPECT_TRUE(observeHeading().blockers & VTOL_WV_BLOCK_PILOT);
    sample(); // PL may reacquire, but cannot undo the diagnostic's pilot cancellation.
    output = observeHeading();
    EXPECT_TRUE(output.blockers & VTOL_WV_BLOCK_HEADING_OWNER);
    EXPECT_TRUE(output.blockers & VTOL_WV_BLOCK_PILOT);
    flightModeFlags = NAV_ALTHOLD_MODE;
    currentFlags = NAV_CTL_ALT;
    posControl.navState = NAV_STATE_ALTHOLD_IN_PROGRESS;
    tick();
    output = observeHeading(0);
    EXPECT_FALSE(weathervaneFlags & VTOL_WV_STATUS_MARKER_HEADING);
    EXPECT_FALSE(weathervane.pilotCancelled);
    EXPECT_TRUE(output.blockers & VTOL_WV_BLOCK_CONTEXT);
}

TEST_F(MarkerGuidanceRuntimeTest, WeathervaneRetainsRecoveryHeadingUntilNewPostRecoverySample)
{
    selectLanding();
    posControl.actualState.yaw = 9000;
    acquire();
    recoveryActive = true;
    posControl.actualState.yaw = 13000;
    tick();
    auto output = observeHeading(2, false, VTOL_WV_BLOCK_RECOVERY);
    EXPECT_TRUE(output.blockers & VTOL_WV_BLOCK_RECOVERY);
    EXPECT_TRUE(output.blockers & VTOL_WV_BLOCK_HEADING_OWNER);
    sample(100, 100, 100, 400); // A pose during recovery cannot become the released heading.
    recoveryActive = false;
    tick();
    EXPECT_TRUE(observeHeading(2).blockers & VTOL_WV_BLOCK_HEADING_OWNER);
    int32_t heading;
    ASSERT_TRUE(markerGuidanceGetHeadingTarget(&heading));
    EXPECT_EQ(13000, heading);
    sample(100, 100, 100, 400);
    EXPECT_TRUE(observeHeading(2).blockers & VTOL_WV_BLOCK_HEADING_OWNER);
    ASSERT_TRUE(markerGuidanceGetHeadingTarget(&heading));
    EXPECT_EQ(17000, heading);
}

TEST_F(MarkerGuidanceRuntimeTest, WeathervaneCaptureRequiresFreshPlReacquisitionWithoutOldFilter)
{
    acquire();
    transitionCaptureActive = true;
    tick();
    auto output = observeHeading(1, false, VTOL_WV_BLOCK_CAPTURE);
    EXPECT_TRUE(output.blockers & VTOL_WV_BLOCK_CAPTURE);
    EXPECT_FALSE(weathervaneFlags & VTOL_WV_STATUS_MARKER_HEADING);
    transitionCaptureActive = false;
    tick();
    output = observeHeading();
    EXPECT_FALSE(weathervaneFlags & VTOL_WV_STATUS_MARKER_HEADING);
    EXPECT_EQ(output.activeMs, 0);
    EXPECT_EQ(output.filtered[0], 0);
    sample();
    EXPECT_TRUE(observeHeading().blockers & VTOL_WV_BLOCK_HEADING_OWNER);
}

TEST_F(MarkerGuidanceRuntimeTest, WeathervanePlReleaseDoesNotLatchMarkerStatusOrReuseOldActivation)
{
    for (unsigned reason = 0; reason < 4; reason++) {
        SetUp();
        acquire();
        EXPECT_TRUE(observeHeading().blockers & VTOL_WV_BLOCK_HEADING_OWNER);
        switch (reason) {
        case 0: navConfig_System.general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_OFF; break;
        case 1: flightModeFlags |= FAILSAFE_MODE; break;
        case 2: armingFlags = 0; break;
        case 3: stateFlags = FIXED_WING_LEGACY; break;
        }
        tick();
        const auto output = observeHeading(reason < 2 ? 1 : 0);
        EXPECT_FALSE(weathervaneFlags & VTOL_WV_STATUS_MARKER_HEADING);
        EXPECT_EQ(output.activeMs, 0);
        EXPECT_EQ(output.filtered[0], 0);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, WeathervaneDoesNotClaimMarkerHeadingForContainmentOrUnconfirmedPose)
{
    sample();
    observeHeading();
    EXPECT_FALSE(weathervaneFlags & VTOL_WV_STATUS_MARKER_HEADING);
    navConfig_System.general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_CONTAINMENT;
    tick();
    sample();
    sample();
    EXPECT_EQ(observeHeading().blockers, VTOL_WV_BLOCK_ACTIVATION);
    EXPECT_FALSE(weathervaneFlags & VTOL_WV_STATUS_MARKER_HEADING);
}

TEST_F(MarkerGuidanceRuntimeTest, WeathervaneBlocksGuidanceRecoveryBeforeFirstMarker)
{
    recoveryActive = true;
    tick();
    EXPECT_EQ(observeHeading().blockers, VTOL_WV_BLOCK_RECOVERY);
    EXPECT_FALSE(weathervaneFlags & VTOL_WV_STATUS_MARKER_HEADING);
    sample();
    EXPECT_TRUE(observeHeading().blockers & VTOL_WV_BLOCK_RECOVERY);
    recoveryActive = false;
    tick();
    EXPECT_EQ(observeHeading().activeMs, 0);
}

TEST_F(MarkerGuidanceRuntimeTest, MarkerDebugDoesNotOverwriteWeathervaneChannels)
{
    acquire();
    ASSERT_NE(DEBUG_VTOL_WEATHERVANE, DEBUG_MARKER_GUIDANCE);
    debugMode = DEBUG_VTOL_WEATHERVANE;
    for (unsigned i = 0; i < DEBUG32_VALUE_COUNT; i++) {
        debug[i] = 123456 + i;
    }
    markerGuidanceUpdateDebug();
    for (unsigned i = 0; i < DEBUG32_VALUE_COUNT; i++) {
        EXPECT_EQ(debug[i], 123456 + i);
    }
    EXPECT_TRUE(observeHeading().blockers & VTOL_WV_BLOCK_HEADING_OWNER);
    EXPECT_TRUE(markerGuidanceOwnsHeading());
    debugMode = DEBUG_MARKER_GUIDANCE;
    markerGuidanceUpdateDebug();
    EXPECT_NE(debug[0], 123456);
    EXPECT_TRUE(observeHeading().blockers & VTOL_WV_BLOCK_HEADING_OWNER);
}

TEST_F(MarkerGuidanceRuntimeTest, LandingGateAndControllerUseMarkerHeadingInsteadOfWindOrHome)
{
    selectLanding();
    posControl.actualState.yaw = 20500;
    ASSERT_TRUE(navVtolHeadingStartMcRth(&retainedHeading, true, true, 20500, nowMs));
    for (int i = 0; i < 3; i++) {
        sample(100, 100, 100, -1150);
    }
    ASSERT_TRUE(markerGuidanceOwnsPositionTarget());
    int32_t landingHeading = 0; // SafeHome
    ASSERT_TRUE(markerGuidanceGetActiveLandingHeading(&landingHeading));
    EXPECT_EQ(9000, landingHeading);
    EXPECT_FALSE(markerGuidanceOwnsHeading()); // A query does not claim controller ownership.
    int32_t controllerHeading = retainedHeading.command;
    ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&controllerHeading));
    EXPECT_EQ(landingHeading, controllerHeading);
    EXPECT_EQ(9000, retainedHeading.command);
    EXPECT_FALSE(retainedHeading.windAlignment);
    EXPECT_FALSE(retainedHeading.followTarget);

    tick(2001); // Loss/fallback must not restore the pre-marker wind heading.
    ASSERT_TRUE(markerGuidanceGetActiveLandingHeading(&landingHeading));
    ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&controllerHeading));
    EXPECT_EQ(9000, landingHeading);
    EXPECT_EQ(9000, controllerHeading);
    navConfig_System.general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_OFF;
    tick();
    EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&controllerHeading));
    EXPECT_EQ(9000, navVtolHeadingSelect(&retainedHeading, true, 0));
}

TEST_F(MarkerGuidanceRuntimeTest, PrelandingMarkerXyStopsWindVectorBeforeYawLock)
{
    flightModeFlags = NAV_RTH_MODE;
    posControl.navState = NAV_STATE_RTH_LOITER_PRIOR_TO_LANDING;
    posControl.actualState.yaw = 9000;
    for (unsigned i = 0; i < 60; i++) {
        tick();
        controlHeading(true, true);
    }
    ASSERT_TRUE(activeWind.aligning);
    const int32_t before = posControl.desiredState.yaw;
    for (unsigned i = 0; i < 15; i++) {
        sample();
        const auto out = controlHeading(true, true);
        ASSERT_FALSE(markerGuidanceOwnsHeading());
        if (markerGuidanceOwnsPositionTarget()) {
            EXPECT_EQ(out.status, VTOL_WV_CONTROL_OBSERVING);
            EXPECT_TRUE(out.ownsHeading);
            EXPECT_FALSE(activeWind.aligning);
            EXPECT_FALSE(activeWind.vector.started);
            EXPECT_FALSE(activeWind.cancelled);
            EXPECT_EQ(activeWind.filteredTiltDeg[0], 0);
        }
    }
    ASSERT_TRUE(markerGuidanceOwnsPositionTarget());
    EXPECT_LE(abs(posControl.desiredState.yaw - before), 100); // At most two unconfirmed samples at 5 deg/s.
    posControl.actualState.abs.pos.x = posControl.actualState.abs.pos.y = 100;
    sample();
    ASSERT_EQ(controlHeading(true, true).status, VTOL_WV_CONTROL_CANCELLED);
    EXPECT_EQ(posControl.desiredState.yaw, 9000);
    tick(2001);
    EXPECT_FALSE(controlHeading(true, true).ownsHeading);
    sample(100, 100, 100, 400);
    EXPECT_FALSE(controlHeading(true, true).ownsHeading);
    EXPECT_TRUE(activeWind.cancelled);
    EXPECT_FALSE(activeWind.vector.started);
}

TEST_F(MarkerGuidanceRuntimeTest, PrelandingWaitsForXyBeforeTakingMarkerHeading)
{
    flightModeFlags = NAV_RTH_MODE;
    posControl.navState = NAV_STATE_RTH_LOITER_PRIOR_TO_LANDING;
    posControl.actualState.yaw = 9000;
    acquire();
    int32_t heading = 20500;
    EXPECT_FALSE(markerGuidanceGetActiveLandingHeading(&heading));
    EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));
    EXPECT_EQ(20500, heading);
    posControl.actualState.abs.pos.x = posControl.actualState.abs.pos.y = 100;
    sample();
    ASSERT_TRUE(markerGuidanceGetActiveLandingHeading(&heading));
    EXPECT_EQ(9000, heading);
    ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
    EXPECT_EQ(9000, heading);
}

TEST_F(MarkerGuidanceRuntimeTest, LandingGateUsesRecoveryHeadingUntilNewPostRecoveryPose)
{
    for (bool mission : {false, true}) {
        SetUp();
        selectLanding(mission);
        posControl.actualState.yaw = 9000;
        acquire();
        posControl.actualState.yaw = 13000;
        recoveryActive = true;
        int32_t heading = 20500;
        EXPECT_FALSE(markerGuidanceGetActiveLandingHeading(&heading)); // Before recovery update.
        tick();
        ASSERT_TRUE(markerGuidanceGetActiveLandingHeading(&heading));
        EXPECT_EQ(13000, heading);
        ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
        EXPECT_EQ(13000, heading);
        recoveryActive = false;
        tick();
        ASSERT_TRUE(markerGuidanceGetActiveLandingHeading(&heading));
        EXPECT_EQ(13000, heading);
        sample(100, 100, 100, -400);
        ASSERT_TRUE(markerGuidanceGetActiveLandingHeading(&heading));
        EXPECT_EQ(9000, heading);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, TransitionCaptureBlocksMissionLandingUntilNewPose)
{
    selectLanding(true);
    posControl.actualState.yaw = 9000;
    acquire();
    transitionCaptureActive = true;
    int32_t heading = 20500;
    EXPECT_FALSE(markerGuidanceGetActiveLandingHeading(&heading));
    tick(600); // Even a stale target must release XY and yaw to capture.
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    sample();
    EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));
    transitionCaptureActive = false;
    tick();
    EXPECT_FALSE(markerGuidanceGetActiveLandingHeading(&heading));
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    sample();
    EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
    ASSERT_TRUE(markerGuidanceGetActiveLandingHeading(&heading));
    EXPECT_EQ(9000, heading);
}

TEST_F(MarkerGuidanceRuntimeTest, HeadingQueryRejectsModeExitBeforeNextMarkerUpdate)
{
    for (int interruption = 0; interruption < 7; interruption++) {
        SetUp();
        selectLanding();
        posControl.actualState.yaw = 9000;
        acquire();
        switch (interruption) {
        case 0: armingFlags = 0; break;
        case 1: flightModeFlags |= FAILSAFE_MODE; break;
        case 2: stateFlags = AIRPLANE; break;
        case 3: navConfig_System.general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_OFF; break;
        case 4: posControl.flags.isAdjustingHeading = true; break;
        case 5: currentFlags = NAV_CTL_EMERG; posControl.navState = NAV_STATE_EMERGENCY_LANDING_IN_PROGRESS; break;
        case 6: currentFlags = static_cast<navigationFSMStateFlags_t>(NAV_CTL_POS | NAV_CTL_ALT | NAV_CTL_YAW);
                posControl.navState = NAV_STATE_POSHOLD_3D_IN_PROGRESS; flightModeFlags = NAV_POSHOLD_MODE; break;
        }
        int32_t heading = 20500;
        EXPECT_FALSE(markerGuidanceGetActiveLandingHeading(&heading));
        EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));
        EXPECT_EQ(20500, heading);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, LandingYawTakeoverRequiresNewPoseBeforeMarkerReturns)
{
    selectLanding();
    posControl.actualState.yaw = 9000;
    acquire();
    posControl.flags.isAdjustingHeading = true;
    tick();
    posControl.actualState.yaw = 13000;
    posControl.flags.isAdjustingHeading = false;
    tick();
    int32_t heading = 13000;
    EXPECT_FALSE(markerGuidanceGetActiveLandingHeading(&heading));
    EXPECT_EQ(13000, heading);
    sample(100, 100, 100, -400);
    ASSERT_TRUE(markerGuidanceGetActiveLandingHeading(&heading));
    EXPECT_EQ(9000, heading);
}

TEST_F(MarkerGuidanceRuntimeTest, PilotYawDuringRecoveryDoesNotRestoreOldRecoveryHeading)
{
    selectLanding();
    posControl.actualState.yaw = 9000;
    acquire();
    recoveryActive = true;
    posControl.actualState.yaw = 13000;
    tick();
    posControl.flags.isAdjustingHeading = true;
    posControl.actualState.yaw = 17000;
    tick();
    int32_t heading = 17000;
    EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));
    posControl.flags.isAdjustingHeading = false;
    tick();
    ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
    EXPECT_EQ(17000, heading);
    recoveryActive = false;
    tick();
    ASSERT_TRUE(markerGuidanceGetActiveLandingHeading(&heading));
    EXPECT_EQ(17000, heading);
}

TEST_F(MarkerGuidanceRuntimeTest, FirstPoseDuringRecoveryCannotAcquireYawAfterRecoveryEnds)
{
    selectLanding();
    recoveryActive = true;
    posControl.actualState.yaw = 9000;
    sample();
    sample();
    sample();
    recoveryActive = false;
    posControl.actualState.yaw = 17000;
    tick();
    int32_t heading = 17000;
    EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));
    EXPECT_EQ(17000, heading);
    sample();
    ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
    EXPECT_EQ(17000, heading);
}

TEST_F(MarkerGuidanceRuntimeTest, PositionCaptureAndBrakingBlockLatchedAndFreshMarkerYaw)
{
    for (bool braking : {false, true}) {
        SetUp();
        posControl.actualState.yaw = 9000;
        acquire();
        int32_t heading = 9000;
        ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
        captureActive = !braking;
        if (braking) {
            stateFlags |= NAV_CRUISE_BRAKING;
        }
        heading = 17000;
        EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));
        EXPECT_EQ(17000, heading);
        tick(600); // No fresh packet: the old latch must still be revoked.
        captureActive = false;
        stateFlags &= ~NAV_CRUISE_BRAKING;
        tick();
        EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));
        posControl.actualState.yaw = 17000;
        sample();
        ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
        EXPECT_EQ(17000, heading);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, PositionAndAltitudeSticksDoNotReleaseMarkerYawByThemselves)
{
    for (bool altitude : {false, true}) {
        SetUp();
        posControl.actualState.yaw = 9000;
        acquire();
        posControl.flags.isAdjustingAltitude = altitude;
        posControl.flags.isAdjustingPosition = !altitude;
        tick();
        int32_t heading = 17000;
        ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
        EXPECT_EQ(9000, heading);
        EXPECT_EQ(altitude, markerGuidanceOwnsPositionTarget());
    }
}

TEST_F(MarkerGuidanceRuntimeTest, PositionEstimateRecoveryRequiresNewHeadingSample)
{
    selectLanding();
    posControl.actualState.yaw = 9000;
    acquire();
    posControl.flags.estPosStatus = EST_NONE;
    tick();
    posControl.actualState.yaw = 17000;
    posControl.flags.estPosStatus = EST_TRUSTED;
    tick();
    int32_t heading = 17000;
    EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));
    sample();
    ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
    EXPECT_EQ(17000, heading);
}

TEST_F(MarkerGuidanceRuntimeTest, RecoveryEndingWhilePilotYawHeldCannotRestoreEitherOldHeading)
{
    selectLanding();
    posControl.actualState.yaw = 9000;
    acquire();
    recoveryActive = true;
    posControl.actualState.yaw = 13000;
    tick();
    posControl.flags.isAdjustingHeading = true;
    posControl.actualState.yaw = 17000;
    tick();
    recoveryActive = false;
    tick();
    posControl.flags.isAdjustingHeading = false;
    tick();
    int32_t heading = 17000;
    EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));
    EXPECT_EQ(17000, heading);
    sample();
    ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
    EXPECT_EQ(17000, heading);
}

TEST_F(MarkerGuidanceRuntimeTest, TargetLossAndReacquisitionKeepHeadingOwnershipWithoutOldWindReplay)
{
    for (bool landing : {false, true}) {
        SetUp();
        if (landing) {
            selectLanding();
            navVtolHeadingStartMcRth(&retainedHeading, true, true, 20500, nowMs);
        }
        posControl.actualState.yaw = 9000;
        acquire();
        int32_t heading = 20500;
        ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
        EXPECT_EQ(9000, heading);
        tick(600);
        ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
        EXPECT_EQ(9000, heading);
        sample(100, 100, 100, 400);
        ASSERT_TRUE(markerGuidanceApplyHeadingOverride(&heading));
        EXPECT_EQ(13000, heading);
        if (landing) {
            EXPECT_EQ(13000, retainedHeading.command);
        }
    }
}

TEST_F(MarkerGuidanceRuntimeTest, OldPoshFlightModeFlagCannotOverrideNewRth)
{
    posControl.actualState.yaw = 9000;
    acquire();
    posControl.navState = NAV_STATE_RTH_HEAD_HOME;
    currentFlags = static_cast<navigationFSMStateFlags_t>(NAV_CTL_POS | NAV_CTL_ALT | NAV_CTL_YAW | NAV_AUTO_RTH);
    // switchNavigationFlightModes runs after the FSM, so NAV_POSHOLD_MODE can still be set.
    int32_t heading = 20500;
    EXPECT_FALSE(markerGuidanceGetHeadingTarget(&heading));
    EXPECT_EQ(20500, heading);
}

TEST_F(MarkerGuidanceRuntimeTest, NewNavigationProcedureCannotReplayPreviousLandingHeading)
{
    selectLanding();
    posControl.actualState.yaw = 9000;
    acquire();
    markerGuidanceReset(); // The navigation ownership boundary, before the next PL tick.
    posControl.actualState.yaw = 20500;
    tick();
    int32_t heading = 20500;
    EXPECT_FALSE(markerGuidanceGetActiveLandingHeading(&heading));
    EXPECT_EQ(20500, heading);
    sample();
    EXPECT_FALSE(markerGuidanceGetActiveLandingHeading(&heading));
    sample();
    sample();
    ASSERT_TRUE(markerGuidanceGetActiveLandingHeading(&heading));
    EXPECT_EQ(20500, heading);
}

TEST_F(MarkerGuidanceRuntimeTest, LocalVelocityRequiresActivePlOwnership)
{
    markerGuidanceVelocityObservation_t observation = {};
    EXPECT_FALSE(markerGuidanceUsesLocalVelocity());
    acquire();
    EXPECT_TRUE(markerGuidanceUsesLocalVelocity());
    EXPECT_FALSE(markerGuidanceGetVelocityObservation(&observation)); // Confirmation is not a velocity baseline.
    sample();
    ASSERT_TRUE(markerGuidanceGetVelocityObservation(&observation));
    EXPECT_FLOAT_EQ(100, observation.offset.x);
    EXPECT_EQ(1300000, observation.captureTimeUs);
    EXPECT_EQ(100, observation.captureAgeMs);
    posControl.flags.isAdjustingAltitude = true;
    posControl.flags.isAdjustingHeading = true;
    EXPECT_TRUE(markerGuidanceUsesLocalVelocity());
    EXPECT_TRUE(markerGuidanceGetVelocityObservation(&observation));
    posControl.flags.isAdjustingPosition = true;
    EXPECT_FALSE(markerGuidanceUsesLocalVelocity());
    EXPECT_FALSE(markerGuidanceGetVelocityObservation(&observation));
    posControl.flags.isAdjustingPosition = false;
    for (int interruption = 0; interruption < 8; ++interruption) {
        SetUp();
        acquire();
        sample();
        ASSERT_TRUE(markerGuidanceGetVelocityObservation(&observation));
        switch (interruption) {
        case 0: recoveryActive = true; break;
        case 1: captureActive = true; break;
        case 2: transitionActive = true; break;
        case 3: armingFlags = 0; break;
        case 4: stateFlags = AIRPLANE; break;
        case 5: flightModeFlags |= FAILSAFE_MODE; break;
        case 6: posControl.navState = NAV_STATE_WAYPOINT_IN_PROGRESS; flightModeFlags = NAV_WP_MODE; break;
        case 7: isMixerTransitionMixing = true; break;
        }
        EXPECT_FALSE(markerGuidanceUsesLocalVelocity()) << interruption;
        EXPECT_FALSE(markerGuidanceGetVelocityObservation(&observation)) << interruption;
    }
}

TEST_F(MarkerGuidanceRuntimeTest, LocalVelocityBlocksCaptureBeforeNextPlUpdate)
{
    for (unsigned context = 0; context < 3; context++) {
        for (unsigned phase = 0; phase < 3; phase++) {
            SCOPED_TRACE(::testing::Message() << "context=" << context << " phase=" << phase);
            SetUp();
            if (context) {
                selectLanding(context == 2);
            }
            acquire();
            sample();
            controlHeading();
            markerGuidanceVelocityObservation_t before = {};
            ASSERT_TRUE(markerGuidanceGetVelocityObservation(&before));
            const auto desiredBefore = posControl.desiredState;
            const auto savedFlags = currentFlags;
            switch (phase) {
            case 0: outputsSettling = true; break;
            case 1: transitionCaptureActive = true; break;
            case 2: currentFlags = static_cast<navigationFSMStateFlags_t>(currentFlags | NAV_MIXERAT); break;
            }
            // The estimator runs before markerGuidanceUpdate clears PL ownership.
            EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
            EXPECT_FALSE(markerGuidanceUsesLocalVelocity());
            markerGuidanceVelocityObservation_t observation = {};
            EXPECT_FALSE(markerGuidanceGetVelocityObservation(&observation));
            EXPECT_TRUE(markerGuidanceOwnsHeading()); // Queries must not change heading arbitration.
            EXPECT_EQ(desiredBefore.yaw, posControl.desiredState.yaw);
            EXPECT_FLOAT_EQ(desiredBefore.pos.x, posControl.desiredState.pos.x);
            EXPECT_FLOAT_EQ(desiredBefore.pos.y, posControl.desiredState.pos.y);

            outputsSettling = transitionCaptureActive = false;
            currentFlags = savedFlags;
            EXPECT_TRUE(markerGuidanceUsesLocalVelocity());
            ASSERT_TRUE(markerGuidanceGetVelocityObservation(&observation));
            EXPECT_EQ(before.sequence, observation.sequence);
            EXPECT_EQ(before.captureTimeUs, observation.captureTimeUs);
            EXPECT_EQ(before.captureAgeMs, observation.captureAgeMs);
            EXPECT_FLOAT_EQ(before.offset.x, observation.offset.x);
            EXPECT_FLOAT_EQ(before.offset.y, observation.offset.y);
        }
    }
}

TEST_F(MarkerGuidanceRuntimeTest, LocalVelocityResumesWithFreshPoseAfterCapture)
{
    for (unsigned context = 0; context < 3; context++) {
        for (unsigned phase = 0; phase < 3; phase++) {
            SCOPED_TRACE(::testing::Message() << "context=" << context << " phase=" << phase);
            SetUp();
            if (context) {
                selectLanding(context == 2);
            }
            acquire();
            sample();
            markerGuidanceVelocityObservation_t observation = {};
            ASSERT_TRUE(markerGuidanceGetVelocityObservation(&observation));
            const auto savedFlags = currentFlags;
            switch (phase) {
            case 0: outputsSettling = true; break;
            case 1: transitionCaptureActive = true; break;
            case 2: currentFlags = static_cast<navigationFSMStateFlags_t>(currentFlags | NAV_MIXERAT); break;
            }
            sample();
            EXPECT_FALSE(markerGuidanceUsesLocalVelocity());
            EXPECT_FALSE(markerGuidanceGetVelocityObservation(&observation));
            outputsSettling = transitionCaptureActive = false;
            currentFlags = savedFlags;
            tick();
            EXPECT_FALSE(markerGuidanceUsesLocalVelocity());
            EXPECT_FALSE(markerGuidanceGetVelocityObservation(&observation));
            sample();
            EXPECT_TRUE(markerGuidanceUsesLocalVelocity());
            sample();
            EXPECT_TRUE(markerGuidanceGetVelocityObservation(&observation));
            EXPECT_FALSE(controlHeading().ownsHeading);
            EXPECT_TRUE(markerGuidanceOwnsHeading());
        }
    }
}

TEST_F(MarkerGuidanceRuntimeTest, InconsistentCandidatesCannotKeepBlockingRthOrMissionLanding)
{
    for (unsigned context = 0; context < 3; context++) {
        SetUp();
        selectLanding(context == 2);
        if (!context) {
            posControl.navState = NAV_STATE_RTH_LOITER_PRIOR_TO_LANDING;
            currentFlags = static_cast<navigationFSMStateFlags_t>(currentFlags & ~NAV_CTL_LAND);
        }
        nowMs = UINT32_MAX - 500;
        unsigned holds = 0;
        for (int i = 0; i < 600; i++) {
            sample(i % 2 ? 100 : -100, 0);
            markerGuidanceLandControl_t control = {};
            markerGuidanceGetLandControl(&control, 50);
            const bool held = context ? control.mode == MARKER_GUIDANCE_LAND_CTRL_HOLD :
                !markerGuidanceRthPrelandingReady();
            if (i == 0) {
                ASSERT_TRUE(held);
            }
            holds += held;
        }
        EXPECT_LE(holds, 15U);
        EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
        acquire();
        EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
    }
}

TEST_F(MarkerGuidanceRuntimeTest, DelayedPoseAfterCaptureCannotTakeXyYawOrCancelWind)
{
    for (unsigned context = 0; context < 3; context++) {
        SetUp();
        if (context) selectLanding(context == 2);
        startActiveWind();
        transitionCaptureActive = true;
        for (unsigned i = 0; i < 4; i++) {
            timedSample(1000000 + i * 100000, 200);
            tick(100);
            controlHeading();
        }
        transitionCaptureActive = false;
        tick(10);
        const auto delayed = timedSample(1400000, 210, 100, 100, 500);
        EXPECT_FALSE(delayed.accepted);
        EXPECT_EQ(MARKER_GUIDANCE_REASON_STALE, delayed.reason);
        EXPECT_FALSE(delayed.usedNow);
        tick(10);
        controlHeading();
        EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
        EXPECT_FALSE(markerGuidanceOwnsHeading());
        EXPECT_FALSE(activeWind.cancelled);
        tick(200);
        timedSample(1700000, 120, 100, 100, 300);
        tick();
        EXPECT_FALSE(controlHeading().ownsHeading);
        EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
        EXPECT_TRUE(markerGuidanceOwnsHeading());
        EXPECT_EQ(3000, posControl.desiredState.yaw);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, PartialConfirmationCannotSpanCaptureOrRecovery)
{
    for (bool recovery : {false, true}) {
        SetUp();
        transitionCaptureActive = !recovery;
        recoveryActive = recovery;
        sample(105, 100);
        sample(105, 100);
        transitionCaptureActive = recoveryActive = false;
        sample();
        EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
        sample();
        EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
        sample();
        EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
    }
}

TEST_F(MarkerGuidanceRuntimeTest, MspBeforeNavCannotResumeCaptureOrBridgeVelocityAcrossIt)
{
    acquire();
    sample();
    markerGuidanceVelocityObservation_t observation = {};
    ASSERT_TRUE(markerGuidanceGetVelocityObservation(&observation));
    outputsSettling = true;
    tick(20);
    outputsSettling = false;
    EXPECT_EQ(MARKER_GUIDANCE_REASON_STALE, timedSample(1400000, 20).reason);
    tick(100);
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    ASSERT_TRUE(timedSample(1500000, 20).accepted);
    tick(100);
    EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
    EXPECT_FALSE(markerGuidanceGetVelocityObservation(&observation));
    ASSERT_TRUE(timedSample(1600000, 20).accepted);
    tick();
    EXPECT_TRUE(markerGuidanceGetVelocityObservation(&observation));
}

TEST_F(MarkerGuidanceRuntimeTest, ConfirmationBudgetSurvivesPrelandingToLandAndRearmsOnConfirmation)
{
    flightModeFlags = NAV_RTH_MODE;
    posControl.navState = NAV_STATE_RTH_LOITER_PRIOR_TO_LANDING;
    navConfig_System.general.marker_guidance_lost_hold_time_ms = 300;
    sample();
    ASSERT_FALSE(markerGuidanceRthPrelandingReady());
    sample(-100);
    sample();
    sample(-100);
    ASSERT_TRUE(markerGuidanceRthPrelandingReady());
    selectLanding();
    sample();
    markerGuidanceLandControl_t control = {};
    markerGuidanceGetLandControl(&control, 50);
    EXPECT_EQ(MARKER_GUIDANCE_LAND_CTRL_NONE, control.mode);
    sample(0, 0);
    sample(0, 0);
    sample(0, 0);
    ASSERT_TRUE(markerGuidanceOwnsPositionTarget());
    sample(-100);
    markerGuidanceGetLandControl(&control, 50);
    EXPECT_EQ(MARKER_GUIDANCE_LAND_CTRL_HOLD, control.mode);
}

TEST_F(MarkerGuidanceRuntimeTest, NoisyReplacementKeepsConfirmedTargetAndDoesNotBlockFallback)
{
    selectLanding(true);
    acquire();
    const auto confirmedPosition = posControl.desiredState.pos;
    markerGuidanceLandControl_t control = {};
    for (int i = 0; i < 80; ++i) {
        sample(i % 2 ? 300 : -300, 0);
        markerGuidanceGetLandControl(&control, 50);
    }
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_FALLBACK_NORMAL_LAND, guidanceState());
    EXPECT_NE(MARKER_GUIDANCE_LAND_CTRL_HOLD, control.mode);
    EXPECT_FLOAT_EQ(1.0f, control.descentScale);
    EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
    EXPECT_FLOAT_EQ(confirmedPosition.x, posControl.desiredState.pos.x);
    EXPECT_FLOAT_EQ(confirmedPosition.y, posControl.desiredState.pos.y);
    sample(0, 0);
    sample(0, 0);
    sample(0, 0);
    EXPECT_FLOAT_EQ(0, posControl.desiredState.pos.x);
    EXPECT_FLOAT_EQ(0, posControl.desiredState.pos.y);
}

TEST_F(MarkerGuidanceRuntimeTest, ContainmentDoesNotReportUseDuringRecovery)
{
    navConfig_System.general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_CONTAINMENT;
    recoveryActive = true;
    const auto blocked = timedSample(1000000);
    EXPECT_TRUE(blocked.accepted);
    EXPECT_FALSE(blocked.usedNow);
    recoveryActive = false;
    tick(100);
    EXPECT_TRUE(timedSample(1100000).usedNow);
}

TEST_F(MarkerGuidanceRuntimeTest, ContainmentRetainsReceiptBasedLifetime)
{
    navConfig_System.general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_CONTAINMENT;
    ASSERT_TRUE(timedSample(1000000, 450).accepted);
    tick(100);
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_POSHOLD_CORRECTION, guidanceState());
    EXPECT_FALSE(markerGuidanceOwnsHeading());
    tick(401);
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_TARGET_LOST_HOLD, guidanceState());
}

TEST_F(MarkerGuidanceRuntimeTest, DelayedPoseAfterPilotReleaseBlocksOnlyTheAffectedAxis)
{
    for (bool yaw : {false, true}) {
        SetUp();
        nowMs = UINT32_MAX - 350;
        acquire();
        posControl.flags.isAdjustingHeading = yaw;
        posControl.flags.isAdjustingPosition = !yaw;
        tick(60);
        controlHeading();
        posControl.flags.isAdjustingHeading = posControl.flags.isAdjustingPosition = false;
        tick(20);
        timedSample(1300000, 80, 100, 100, 400);
        tick();
        controlHeading();
        EXPECT_EQ(yaw, markerGuidanceOwnsPositionTarget());
        EXPECT_EQ(!yaw, markerGuidanceOwnsHeading());
        tick(100);
        timedSample(1450000, 50, 100, 100, 200);
        tick();
        controlHeading();
        EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
        EXPECT_TRUE(markerGuidanceOwnsHeading());
        EXPECT_EQ(2000, posControl.desiredState.yaw);
    }
}

TEST_F(MarkerGuidanceRuntimeTest, DelayedRecoveryFrameCannotRestartLandingCorrection)
{
    selectLanding();
    acquire();
    recoveryActive = true;
    posControl.actualState.yaw = 4500;
    tick(150);
    recoveryActive = false;
    tick(10);
    timedSample(1300000, 150, 100, 100, 600);
    tick();
    controlHeading();
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_TARGET_LOST_HOLD, guidanceState());
    EXPECT_EQ(4500, posControl.desiredState.yaw);
    tick(200);
    timedSample(1600000, 70, 100, 100, 300);
    tick();
    controlHeading();
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_LAND_CORRECTION, guidanceState());
    EXPECT_EQ(7500, posControl.desiredState.yaw);
}

TEST_F(MarkerGuidanceRuntimeTest, ConfirmedTargetAgeIncludesCaptureDelayNotNextCandidatesAge)
{
    selectLanding();
    nowMs = 50;
    for (int i = 0; i < 4; ++i) {
        ASSERT_TRUE(timedSample(1000000 + 100000 * i, 450).accepted);
        tick(50);
        if (i < 3) tick(50);
    }
    markerGuidanceVelocityObservation_t observation = {};
    EXPECT_TRUE(markerGuidanceGetVelocityObservation(&observation));
    EXPECT_EQ(500U, observation.captureAgeMs);
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_LAND_CORRECTION, guidanceState());
    tick(1);
    EXPECT_FALSE(markerGuidanceGetVelocityObservation(&observation));
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_TARGET_LOST_HOLD, guidanceState());
    timedSample(1750000, 51, -200, 200, 700);
    tick();
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_TARGET_LOST_HOLD, guidanceState());
    controlHeading();
    EXPECT_EQ(0, posControl.desiredState.yaw);
}

TEST_F(MarkerGuidanceRuntimeTest, VelocityObservationRejectsOldRejectedAndUnconfirmedFrames)
{
    markerGuidanceVelocityObservation_t observation = {};
    acquire();
    sample();
    ASSERT_TRUE(markerGuidanceGetVelocityObservation(&observation));
    tick(501);
    EXPECT_FALSE(markerGuidanceGetVelocityObservation(&observation));
    SetUp(); acquire(); sample();
    timedSample(0);
    EXPECT_FALSE(markerGuidanceGetVelocityObservation(&observation));
    SetUp(); acquire(); sample();
    sample(300, 100);
    EXPECT_FALSE(markerGuidanceGetVelocityObservation(&observation));
    EXPECT_FALSE(markerGuidanceGetVelocityObservation(nullptr));
}

TEST_F(MarkerGuidanceRuntimeTest, MarkerFusionDiagnosticsKeepRawVelocitySeparate)
{
    acquire();
    markerGuidanceEstimatorDebug_t value = {};
    value.markerVelocity = (fpVector2_t){42, -17};
    value.markerResidual = (fpVector2_t){9, -3};
    value.markerReason = MARKER_VELOCITY_SELECTED;
    value.markerReady = value.markerSelected = value.markerApplied = true;
    markerGuidanceSetEstimatorDebug(&value);
    debugMode = DEBUG_MARKER_GUIDANCE;
    nowMs = 1500; markerGuidanceUpdateDebug();
    EXPECT_TRUE(static_cast<uint32_t>(debug[6]) & (1U << 29));
    EXPECT_TRUE(static_cast<uint32_t>(debug[6]) & (1U << 30));
    EXPECT_TRUE(static_cast<uint32_t>(debug[6]) & (1U << 31));
    EXPECT_EQ(MARKER_VELOCITY_SELECTED, static_cast<uint32_t>(debug[0]) >> 25);
    markerGuidanceUpdateDebug();
    EXPECT_FALSE(static_cast<uint32_t>(debug[6]) & (1U << 31));
    nowMs = 1700; markerGuidanceUpdateDebug();
    EXPECT_EQ(42, static_cast<int16_t>(debug[5]));
    EXPECT_EQ(-17, static_cast<int16_t>(static_cast<uint32_t>(debug[5]) >> 16));
    EXPECT_EQ(9, static_cast<int16_t>(debug[6]));
}

TEST_F(MarkerGuidanceRuntimeTest, DebugPagesKeepOffsetsAndExposeIndependentVelocity)
{
    acquire();
    posControl.actualState.abs.pos.x = 5;
    posControl.actualState.abs.pos.y = -3;
    sample(); // Static target: received offset changes by -5,+3 over 100 ms.
    debugMode = DEBUG_MARKER_GUIDANCE;
    nowMs = 1400; // page 2
    markerGuidanceUpdateDebug();
    EXPECT_EQ(2, (debug[0] >> 8) & 0xff);
    EXPECT_EQ(95, static_cast<int16_t>(debug[4]));
    EXPECT_EQ(103, static_cast<int16_t>(debug[4] >> 16));
    EXPECT_EQ(50, static_cast<int16_t>(debug[5]));
    EXPECT_EQ(-30, static_cast<int16_t>(debug[5] >> 16));
    markerGuidanceEstimatorDebug_t status = {};
    status.reason = MARKER_ESTIMATOR_FLOW_SELECTED;
    status.applied = true;
    status.rangeCm = 200;
    status.flowAgeMs = 4;
    status.quality = 100;
    status.reliability = 90;
    status.gpsValid = true;
    status.flowHealthy = true;
    status.flowQualityValid = true;
    markerGuidanceSetEstimatorDebug(&status);
    status.applied = false;
    markerGuidanceSetEstimatorDebug(&status);
    nowMs = 1500; // page 3
    markerGuidanceUpdateDebug();
    EXPECT_EQ(200, debug[5] & 0xffff);
    EXPECT_EQ(4, (debug[5] >> 16) & 0xffff);
    EXPECT_TRUE(debug[6] & (1U << 24));
    EXPECT_TRUE(debug[6] & (1U << 25));
    EXPECT_TRUE(debug[6] & (1U << 26));
    EXPECT_TRUE(debug[6] & (1U << 27));
    EXPECT_TRUE(debug[6] & (1U << 28));
    EXPECT_EQ(100, (debug[6] >> 8) & 0xff);
    EXPECT_EQ(90, (debug[6] >> 16) & 0xff);
    status.flowAgeMs = UINT16_MAX;
    status.flowHealthy = false;
    status.flowQualityValid = false;
    markerGuidanceSetEstimatorDebug(&status);
    nowMs = 2100;
    markerGuidanceUpdateDebug();
    EXPECT_FALSE(debug[6] & (1U << 25)); // Marker velocity is stale, not zero speed.
    EXPECT_TRUE(debug[6] & (1U << 26));
    EXPECT_FALSE(debug[6] & (1U << 27));
    EXPECT_FALSE(debug[6] & (1U << 28));
    EXPECT_EQ(UINT16_MAX, (static_cast<uint32_t>(debug[5]) >> 16) & 0xffff);
}

TEST_F(MarkerGuidanceRuntimeTest, CaptureVelocityIgnoresArrivalJitterAndGpsVelocity)
{
    acquire(); // Last capture 1.2 s, received at FC 1200 ms.
    const float previousTargetNorth = posControl.desiredState.pos.x;
    nowMs = 1450;
    posControl.actualState.abs.pos.x = 10;
    posControl.actualState.abs.vel.x = -200;
    ASSERT_EQ(1, timedSample(1450000, 50, 90).accepted);
    EXPECT_TRUE(observedVelocityValid());
    nowMs = 1460; // page 2
    markerGuidanceUpdateDebug();
    EXPECT_EQ(40, static_cast<int16_t>(debug[5]));
    nowMs = 1790; // Only 340 ms later at FC, but 250 ms between captures.
    posControl.actualState.abs.pos.x = 20;
    ASSERT_EQ(1, timedSample(1700000, 140, 80).accepted);
    nowMs = 2000; // page 2
    markerGuidanceUpdateDebug();
    EXPECT_EQ(40, static_cast<int16_t>(debug[5]));
    EXPECT_FLOAT_EQ(-200, posControl.actualState.abs.vel.x); // Diagnostic only.
    EXPECT_FLOAT_EQ(previousTargetNorth, posControl.desiredState.pos.x);
    nowMs = 2200; // page 4: capture interval and age, not FC clock subtraction.
    markerGuidanceUpdateDebug();
    EXPECT_EQ(250000, debug[5]);
    EXPECT_EQ(550, debug[6]);
    nowMs = 2291;
    EXPECT_FALSE(observedVelocityValid());
}

TEST_F(MarkerGuidanceRuntimeTest, DuplicateFramesCannotConfirmOrRefreshTarget)
{
    ASSERT_EQ(1, timedSample(1000000).accepted);
    for (int i = 0; i < 5; ++i) {
        tick(100);
        const auto response = timedSample(1000000);
        EXPECT_EQ(0, response.accepted);
        EXPECT_EQ(MARKER_GUIDANCE_REASON_STALE, response.reason);
        EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    }
    SetUp();
    acquire();
    tick(250);
    ASSERT_EQ(0, timedSample(1200000).accepted);
    debugMode = DEBUG_MARKER_GUIDANCE;
    markerGuidanceUpdateDebug();
    EXPECT_EQ(350, debug[3]); // Still the original confirmed packet's receive time.
}

TEST_F(MarkerGuidanceRuntimeTest, InvalidTimingDoesNotReplaceTarget)
{
    acquire();
    const float previousTargetNorth = posControl.desiredState.pos.x;
    EXPECT_EQ(MARKER_GUIDANCE_REASON_INVALID_TARGET, timedSample(0).reason);
    EXPECT_EQ(MARKER_GUIDANCE_REASON_INVALID_TARGET, timedSample(1300000, UINT32_MAX).reason);
    EXPECT_EQ(MARKER_GUIDANCE_REASON_STALE, timedSample(1300000, 501).reason);
    EXPECT_EQ(MARKER_GUIDANCE_REASON_STALE, timedSample(1100000).reason);
    EXPECT_FLOAT_EQ(previousTargetNorth, posControl.desiredState.pos.x);
    EXPECT_FALSE(observedVelocityValid());
    ASSERT_EQ(1, timedSample(1300000).accepted);
    EXPECT_FALSE(observedVelocityValid()); // Re-seed after rejected timing.
    tick(100);
    ASSERT_EQ(1, timedSample(1400000).accepted);
    EXPECT_TRUE(observedVelocityValid());
}

TEST_F(MarkerGuidanceRuntimeTest, ProducerRestartAndSampleGapNeverCreateVelocitySpikes)
{
    acquire();
    EXPECT_EQ(0, timedSample(1000).accepted);
    tick(401); // Old accepted receive timestamp was 1200 ms.
    ASSERT_EQ(1, timedSample(1000).accepted);
    EXPECT_FALSE(observedVelocityValid());
    EXPECT_EQ(MARKER_CAPTURE_CLOCK_RESET, (debug[0] >> 16) & 0xff);
    tick(100);
    ASSERT_EQ(1, timedSample(101000).accepted);
    EXPECT_TRUE(observedVelocityValid());
    tick(100);
    ASSERT_EQ(1, timedSample(1001000).accepted); // Capture gap despite timely transport.
    EXPECT_FALSE(observedVelocityValid());
    tick(100);
    ASSERT_EQ(1, timedSample(1101000).accepted);
    EXPECT_TRUE(observedVelocityValid());
}

TEST_F(MarkerGuidanceRuntimeTest, PendingAndChangedTargetsResetVelocityBaseline)
{
    acquire();
    sample(100, 100);
    ASSERT_TRUE(observedVelocityValid());
    sample(300, 100);
    EXPECT_FALSE(observedVelocityValid());
    sample(300, 100);
    EXPECT_FALSE(observedVelocityValid());
    sample(300, 100);
    EXPECT_FALSE(observedVelocityValid());
    sample(300, 100);
    EXPECT_TRUE(observedVelocityValid());
}

TEST_F(MarkerGuidanceRuntimeTest, CaptureMetadataDoesNotChangeControlForFreshOrderedPackets)
{
    fpVector2_t referenceTargets[5] = {};
    for (int variant = 0; variant < 2; ++variant) {
        SetUp();
        acquire();
        for (int i = 0; i < 5; ++i) {
            posControl.actualState.abs.pos.x += 2;
            const uint64_t captureUs = variant ? UINT64_C(500000000000) + i * 250000 : 1300000 + i * 100000;
            const auto response = timedSample(captureUs, variant ? 120 : 0, 100 - posControl.actualState.abs.pos.x);
            EXPECT_EQ(1, response.accepted);
            tick(100);
            EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
            if (variant == 0) {
                referenceTargets[i] = { posControl.desiredState.pos.x, posControl.desiredState.pos.y };
            } else {
                EXPECT_FLOAT_EQ(referenceTargets[i].x, posControl.desiredState.pos.x);
                EXPECT_FLOAT_EQ(referenceTargets[i].y, posControl.desiredState.pos.y);
            }
            EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
        }
    }
}

TEST_F(MarkerGuidanceRuntimeTest, UntrustedLowAglDoesNotSkipLostHold)
{
    for (const bool mission : {false, true}) {
        for (const auto status : {EST_NONE, EST_USABLE}) {
            SetUp();
            selectLanding(mission);
            posControl.flags.estAglStatus = status;
            posControl.actualState.agl.pos.z = 40;
            acquire(95);
            tick(501);
            EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_TARGET_LOST_HOLD, guidanceState());
            markerGuidanceLandControl_t control = {};
            markerGuidanceGetLandControl(&control, 50);
            EXPECT_EQ(MARKER_GUIDANCE_LAND_CTRL_HOLD, control.mode);
            EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
            tick(1499);
            EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_TARGET_LOST_HOLD, guidanceState());
            tick(1);
            // retry_count=0 still falls back after the normal hold, not forever.
            EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_FALLBACK_NORMAL_LAND, guidanceState());
        }
    }
}

TEST_F(MarkerGuidanceRuntimeTest, TrustedLowAglStillSuppressesRetry)
{
    selectLanding();
    posControl.flags.estAglStatus = EST_TRUSTED;
    posControl.actualState.agl.pos.z = 50;
    acquire(95);
    tick(501);
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_FALLBACK_NORMAL_LAND, guidanceState());
}

TEST_F(MarkerGuidanceRuntimeTest, LowMarkerStillSuppressesRetryWithoutTrustedAgl)
{
    for (const auto status : {EST_NONE, EST_USABLE, EST_TRUSTED}) {
        SetUp();
        selectLanding();
        posControl.flags.estAglStatus = status;
        posControl.actualState.agl.pos.z = 200;
        acquire(50);
        tick(501);
        EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_FALLBACK_NORMAL_LAND, guidanceState());
    }
}

TEST_F(MarkerGuidanceRuntimeTest, NewHighMarkerClearsPreviousLowMarkerSuppression)
{
    selectLanding();
    posControl.flags.estAglStatus = EST_USABLE;
    posControl.actualState.agl.pos.z = 40;
    acquire(30);
    sample(100, 100, 95);
    tick(501);
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_TARGET_LOST_HOLD, guidanceState());
}

TEST_F(MarkerGuidanceRuntimeTest, ZeroThresholdDisablesLowAltitudeSuppression)
{
    selectLanding();
    navConfig_System.general.marker_guidance_retry_min_alt_cm = 0;
    posControl.flags.estAglStatus = EST_TRUSTED;
    posControl.actualState.agl.pos.z = 0;
    acquire(30);
    tick(501);
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_TARGET_LOST_HOLD, guidanceState());
}

TEST_F(MarkerGuidanceRuntimeTest, FreshMarkerReacquiresDuringUntrustedAglHold)
{
    selectLanding();
    posControl.flags.estAglStatus = EST_USABLE;
    posControl.actualState.agl.pos.z = 40;
    acquire(95);
    tick(501);
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_TARGET_LOST_HOLD, guidanceState());
    sample(100, 100, 95);
    EXPECT_EQ(MW_NAV_STATE_MARKER_GUIDANCE_LAND_CORRECTION, guidanceState());
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
}

TEST_F(MarkerGuidanceRuntimeTest, ContinuousCrossingsDoNotReconcileIntegrator)
{
    acquire();
    for (const int position : {100, 120, 100, 80, 100, 130, 100, 70}) {
        posControl.actualState.abs.pos.x = position;
        posControl.actualState.abs.pos.y = position;
        sample();
        EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
        EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
    }
}

TEST_F(MarkerGuidanceRuntimeTest, HeldMarkerCrossingsDoNotReconcileIntegrator)
{
    acquire(30);
    tick(501);
    for (const int position : {100, 120, 100, 80, 100, 130, 100, 70}) {
        posControl.actualState.abs.pos.x = position;
        posControl.actualState.abs.pos.y = position;
        tick();
        EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
        EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
    }
}

TEST_F(MarkerGuidanceRuntimeTest, ConfirmedReplacementStillReconciles)
{
    acquire();
    sample(-100, -100);
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
    sample(-100, -100);
    sample(-100, -100);
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_BOTH, markerGuidanceConsumePositionControllerRetargetAxes());
}

TEST_F(MarkerGuidanceRuntimeTest, BriefRetainedTargetLossDoesNotReconcileOnReturn)
{
    for (const bool landing : {false, true}) {
        SetUp();
        if (landing) {
            flightModeFlags = NAV_RTH_MODE;
            currentFlags = static_cast<navigationFSMStateFlags_t>(NAV_CTL_POS | NAV_CTL_ALT | NAV_CTL_YAW | NAV_CTL_LAND);
            posControl.navState = NAV_STATE_RTH_LANDING;
        }
        acquire(30);
        for (int gap = 0; gap < 3; ++gap) {
            tick(501);
            ASSERT_TRUE(markerGuidanceOwnsPositionTarget());
            ASSERT_GT(posControl.desiredState.pos.x, 90);
            sample(100, 100, 30);
            EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
        }
    }
}

TEST_F(MarkerGuidanceRuntimeTest, ReturnAfterBrakingInPlaceStillReconciles)
{
    acquire(100);
    tick(501);
    ASSERT_FLOAT_EQ(0, posControl.desiredState.pos.x);
    sample();
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_BOTH, markerGuidanceConsumePositionControllerRetargetAxes());
}

TEST_F(MarkerGuidanceRuntimeTest, LandRetainsSameTargetAboveLowAltitudeCutoff)
{
    flightModeFlags = NAV_RTH_MODE;
    currentFlags = static_cast<navigationFSMStateFlags_t>(NAV_CTL_POS | NAV_CTL_ALT | NAV_CTL_YAW | NAV_CTL_LAND);
    posControl.navState = NAV_STATE_RTH_LANDING;
    acquire(100);
    tick(501);
    ASSERT_GT(posControl.desiredState.pos.x, 90);
    sample();
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
}

TEST_F(MarkerGuidanceRuntimeTest, RetryClimbStillReconcilesEvenWithRetainedXY)
{
    flightModeFlags = NAV_RTH_MODE;
    currentFlags = static_cast<navigationFSMStateFlags_t>(NAV_CTL_POS | NAV_CTL_ALT | NAV_CTL_YAW | NAV_CTL_LAND);
    posControl.navState = NAV_STATE_RTH_LANDING;
    navConfig_System.general.marker_guidance_retry_count = 1;
    navConfig_System.general.marker_guidance_retry_altitude_cm = 100;
    acquire(100);
    tick(501);
    tick(600);
    tick(1000);
    markerGuidanceLandControl_t control = {};
    markerGuidanceGetLandControl(&control, 50);
    ASSERT_EQ(MARKER_GUIDANCE_LAND_CTRL_CLIMB, control.mode);
    sample();
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_BOTH, markerGuidanceConsumePositionControllerRetargetAxes());
}

TEST_F(MarkerGuidanceRuntimeTest, RetainedTargetWindowHandlesClockWrap)
{
    nowMs = UINT32_MAX - 700;
    acquire(30);
    tick(501);
    sample(100, 100, 30);
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
}

TEST_F(MarkerGuidanceRuntimeTest, ReturnAfterHoldWindowStillReconciles)
{
    acquire(30);
    tick(501);
    tick(1500);
    sample(100, 100, 30);
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_BOTH, markerGuidanceConsumePositionControllerRetargetAxes());
}

TEST_F(MarkerGuidanceRuntimeTest, ReplacementDuringRetainedHoldStillReconciles)
{
    acquire(30);
    tick(501);
    sample(-100, -100, 30);
    sample(-100, -100, 30);
    sample(-100, -100, 30);
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_BOTH, markerGuidanceConsumePositionControllerRetargetAxes());
}

TEST_F(MarkerGuidanceRuntimeTest, PilotTakeoverAfterRetainedHoldStillReconciles)
{
    acquire(30);
    tick(501);
    posControl.flags.isAdjustingPosition = true;
    tick();
    posControl.flags.isAdjustingPosition = false;
    tick();
    sample(100, 100, 30);
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_BOTH, markerGuidanceConsumePositionControllerRetargetAxes());
}

TEST_F(MarkerGuidanceRuntimeTest, PoshAndLandUseSameBoundedPositionResponse)
{
    for (const bool landing : {false, true}) {
        SetUp();
        if (landing) {
            flightModeFlags = NAV_RTH_MODE;
            currentFlags = static_cast<navigationFSMStateFlags_t>(NAV_CTL_POS | NAV_CTL_ALT | NAV_CTL_YAW | NAV_CTL_LAND);
            posControl.navState = NAV_STATE_RTH_LANDING;
        }
        acquire();
        EXPECT_FLOAT_EQ(2, markerGuidanceGetPositionResponseScale());
        posControl.actualState.abs.pos.y = 100;
        posControl.actualState.abs.pos.x = 80;
        sample();
        EXPECT_FLOAT_EQ(1.5f, markerGuidanceGetPositionResponseScale());
        posControl.actualState.abs.pos.x = 90;
        sample();
        EXPECT_FLOAT_EQ(1, markerGuidanceGetPositionResponseScale());
        posControl.actualState.abs.pos.x = 100;
        sample();
        EXPECT_FLOAT_EQ(1, markerGuidanceGetPositionResponseScale());
    }
}

TEST_F(MarkerGuidanceRuntimeTest, PositionResponseDoesNotOverrideTakeoverOrRecovery)
{
    acquire();
    posControl.flags.isAdjustingAltitude = true;
    posControl.flags.isAdjustingHeading = true;
    EXPECT_FLOAT_EQ(2, markerGuidanceGetPositionResponseScale());
    posControl.flags.isAdjustingPosition = true;
    EXPECT_FLOAT_EQ(1, markerGuidanceGetPositionResponseScale());
    posControl.flags.isAdjustingPosition = false;
    recoveryActive = true;
    EXPECT_FLOAT_EQ(1, markerGuidanceGetPositionResponseScale());
    tick();
    recoveryActive = false;
    tick();
    EXPECT_FLOAT_EQ(1, markerGuidanceGetPositionResponseScale());
}

TEST_F(MarkerGuidanceRuntimeTest, PositionResponseDisabledOutsideUsablePl)
{
    for (int condition = 0; condition < 6; ++condition) {
        SetUp();
        acquire();
        switch (condition) {
        case 0: armingFlags = 0; break;
        case 1: flightModeFlags |= FAILSAFE_MODE; break;
        case 2: stateFlags = AIRPLANE; break;
        case 3: navConfig_System.general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_OFF; break;
        case 4: stateFlags |= LANDING_DETECTED; break;
        case 5: tick(501); break; // Ordinary POSH loss brakes in place.
        }
        EXPECT_FLOAT_EQ(1, markerGuidanceGetPositionResponseScale());
    }
}

TEST_F(MarkerGuidanceRuntimeTest, RecoveryCapturesCurrentPositionNotPreviouslyHeldMarker)
{
    acquire(30);
    tick(501);
    ASSERT_GT(posControl.desiredState.pos.x, 90);
    posControl.actualState.abs.pos.x = 40;
    posControl.actualState.abs.pos.y = 30;
    recoveryActive = true;
    tick();
    EXPECT_FLOAT_EQ(40, posControl.desiredState.pos.x);
    EXPECT_FLOAT_EQ(30, posControl.desiredState.pos.y);
    posControl.actualState.abs.pos.x = 50;
    tick();
    EXPECT_FLOAT_EQ(40, posControl.desiredState.pos.x);
}

TEST_F(MarkerGuidanceRuntimeTest, FirstAcquisitionWaitsForRecoveryAndNewPacket)
{
    recoveryActive = true;
    sample();
    sample();
    sample();
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    recoveryActive = false;
    tick();
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    sample();
    EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
}

TEST_F(MarkerGuidanceRuntimeTest, LandingCrossingsAlsoKeepIntegrator)
{
    flightModeFlags = NAV_RTH_MODE;
    currentFlags = static_cast<navigationFSMStateFlags_t>(NAV_CTL_POS | NAV_CTL_ALT | NAV_CTL_YAW | NAV_CTL_LAND);
    posControl.navState = NAV_STATE_RTH_LANDING;
    acquire(30);
    posControl.actualState.abs.pos.x = 100;
    sample(100, 100, 30);
    posControl.actualState.abs.pos.x = 130;
    sample(100, 100, 30);
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
    tick(501);
    posControl.actualState.abs.pos.x = 100;
    tick();
    posControl.actualState.abs.pos.x = 70;
    tick();
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
    fpVector3_t landingTarget = {};
    EXPECT_TRUE(markerGuidanceGetActiveLandingPositionTarget(&landingTarget));
    EXPECT_GT(landingTarget.x, 90);
}

TEST_F(MarkerGuidanceRuntimeTest, RecoveryExitRequiresNewSampleBeforePursuit)
{
    acquire();
    posControl.actualState.abs.pos.x = 40;
    recoveryActive = true;
    tick();
    sample();
    EXPECT_FLOAT_EQ(40, posControl.desiredState.pos.x);
    recoveryActive = false;
    tick();
    EXPECT_FLOAT_EQ(40, posControl.desiredState.pos.x);
    tick();
    EXPECT_FLOAT_EQ(40, posControl.desiredState.pos.x);
    sample();
    EXPECT_GT(posControl.desiredState.pos.x, 90);
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_BOTH, markerGuidanceConsumePositionControllerRetargetAxes());
}

TEST_F(MarkerGuidanceRuntimeTest, PilotPositionTakeoverWinsDuringRecovery)
{
    acquire();
    recoveryActive = true;
    tick();
    posControl.flags.isAdjustingPosition = true;
    posControl.desiredState.pos.x = -200;
    tick();
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    EXPECT_FLOAT_EQ(-200, posControl.desiredState.pos.x);
    posControl.flags.isAdjustingPosition = false;
    tick();
    sample();
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    recoveryActive = false;
    tick();
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    sample();
    EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
}

TEST_F(MarkerGuidanceRuntimeTest, AltitudeAndYawTakeoverDoNotReleaseXY)
{
    acquire();
    posControl.flags.isAdjustingAltitude = true;
    posControl.flags.isAdjustingHeading = true;
    tick();
    EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
    int32_t heading = 9000;
    EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));
    EXPECT_EQ(9000, heading);
    EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
}

TEST_F(MarkerGuidanceRuntimeTest, ModeExitPreservesNewNavigationTarget)
{
    acquire();
    posControl.navState = NAV_STATE_WAYPOINT_IN_PROGRESS;
    flightModeFlags = NAV_WP_MODE;
    posControl.desiredState.pos.x = -500;
    posControl.desiredState.pos.y = 700;
    tick();
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    EXPECT_FLOAT_EQ(-500, posControl.desiredState.pos.x);
    EXPECT_FLOAT_EQ(700, posControl.desiredState.pos.y);
}

TEST_F(MarkerGuidanceRuntimeTest, CaptureNeedsFreshSampleAfterRelease)
{
    captureActive = true;
    sample();
    sample();
    sample();
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    captureActive = false;
    tick();
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    sample();
    EXPECT_TRUE(markerGuidanceOwnsPositionTarget());
}

TEST_F(MarkerGuidanceRuntimeTest, EmergencyDisarmFailsafeAndFixedWingReleaseMarker)
{
    acquire();
    posControl.navState = NAV_STATE_EMERGENCY_LANDING_IN_PROGRESS;
    currentFlags = static_cast<navigationFSMStateFlags_t>(NAV_CTL_EMERG | NAV_CTL_HOLD | NAV_REQUIRE_ANGLE);
    tick();
    EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
    int32_t heading = 9000;
    EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));

    for (int condition = 0; condition < 4; ++condition) {
        SetUp();
        acquire();
        switch (condition) {
        case 0: armingFlags = 0; break;
        case 1: flightModeFlags |= FAILSAFE_MODE; break;
        case 2: stateFlags = AIRPLANE; break;
        case 3: navConfig_System.general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_OFF; break;
        }
        tick();
        EXPECT_FALSE(markerGuidanceOwnsPositionTarget());
        EXPECT_FALSE(markerGuidanceApplyHeadingOverride(&heading));
        EXPECT_EQ(MARKER_GUIDANCE_AXIS_NONE, markerGuidanceConsumePositionControllerRetargetAxes());
    }
}
