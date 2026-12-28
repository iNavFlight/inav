#include <gtest/gtest.h>
#include <cmath>
#include <limits>

extern "C" {
#include "navigation/navigation_vtol_heading_logic.h"
#include "navigation/navigation_vtol_departure.h"
#include "navigation/navigation_vtol_weathervane_control.h"
}

TEST(VtolWvCapture, OnlyEnabledWindAlignmentCapsThePostSwitchHeadingStep)
{
    for (bool enabled : {false, true}) {
        for (bool windAlignment : {false, true}) {
            const auto rate = vtolWvCaptureRateLimit(enabled, windAlignment, 5, 60);
            EXPECT_EQ(navVtolHeadingStep(35900, 9000, 35900, 100, rate),
                enabled && windAlignment ? 35950 : 50);
        }
    }
    EXPECT_EQ(vtolWvCaptureRateLimit(true, true, 10, 3), 3);
    EXPECT_EQ(vtolWvCaptureRateLimit(true, true, 10, 0), 0);
}

class VtolWvControl : public ::testing::Test {
protected:
    vtolWvControlState_t state = {};
    vtolWvControlInput_t in = {};
    uint32_t now = 0;
    void steadyWind(float north, float east)
    {
        in.desiredTiltDeg[0] = in.desiredTiltDeg[1] = 0;
        in.sample.valid = in.sample.fresh = true;
        in.sample.slope[0] = north / 981;
        in.sample.slope[1] = east / 981;
    }
    void SetUp() override
    {
        in.enabled = in.armed = in.vtolMc = in.estimatesValid = in.controlValid = true;
        in.owner = 1;
        in.rateLimit = 5;
        in.deadbandDeg = 1;
        in.desiredTiltDeg[0] = 6;
    }
    vtolWvControlOutput_t tick(unsigned dt = 10)
    {
        now += dt;
        return vtolWvControlUpdate(&state, &in, now);
    }
    vtolWvControlOutput_t run(unsigned ms = 1000, bool follow = false, unsigned dt = 10)
    {
        vtolWvControlOutput_t out = {};
        for (unsigned t = 0; t < ms; t += dt) {
            out = tick(dt);
            if (follow && out.ownsHeading) {
                in.yawCd = out.commandCd;
            }
        }
        return out;
    }
};

TEST_F(VtolWvControl, AltitudeOnlyNeverFollowsStickTiltOrConstantDrift)
{
    in.altitudeOnly = true;
    in.owner = NAV_VTOL_MIXERAT_MODE_ALTHOLD;
    in.sample.valid = in.sample.fresh = true;
    in.sample.velocity[1] = 90;
    EXPECT_FALSE(run(2000).ownsHeading);
    in.sample.acceleration[1] = -60;
    for (int i = 0; i < 80; i++) {
        in.sample.velocity[1] -= .6f;
        tick();
    }
    ASSERT_TRUE(state.vector.ready);
    EXPECT_GT(tick().rateDps, 0);
    in.pilotXy = true;
    EXPECT_FALSE(tick().ownsHeading);
    in.pilotXy = false;
    EXPECT_FALSE(tick().ownsHeading);
    in.pilotYaw = true;
    tick();
    in.pilotYaw = false;
    EXPECT_EQ(run().status, VTOL_WV_CONTROL_CANCELLED);
}

TEST_F(VtolWvControl, DriftObservesAccelerationNotCourseAndCannotTurnBeforeRecapture)
{
    in.captureStop = in.xyReleased = in.sample.valid = in.sample.fresh = true;
    in.sample.velocity[0] = 50;
    in.sample.acceleration[1] = -80;
    for (int i = 0; i < 60; i++) {
        in.sample.velocity[1] -= .8f;
        EXPECT_FALSE(tick().ownsHeading);
    }
    ASSERT_TRUE(state.vector.ready);
    EXPECT_NEAR(state.vector.directionCd, 9000, 1);
    vtolWvDrift_t drift = {};
    drift.measured = true;
    drift.directionCd = state.vector.directionCd;
    drift.measuredMs = now;
    in.xyReleased = false;
    in.sample.valid = false;
    run(1100);
    int32_t target = 0;
    EXPECT_TRUE(vtolWvRecaptureTarget(&state, &drift, now, 0, false, &target));
    EXPECT_EQ(target, 9000);
    EXPECT_FALSE(vtolWvRecaptureTarget(&state, &drift, now, 0, true, &target));
    EXPECT_FALSE(vtolWvRecaptureTarget(&state, &drift, now + 1000, 0, false, &target));
    state.vector.previousValid = true;
    state.vector.directionCd = 0;
    EXPECT_FALSE(vtolWvRecaptureTarget(&state, &drift, now, 0, false, &target));
}

TEST_F(VtolWvControl, DriftRejectsCommandedBrakingAndDisagreeingAcceleration)
{
    in.captureStop = in.xyReleased = in.sample.valid = in.sample.fresh = true;
    in.sample.velocity[0] = 110;
    in.sample.acceleration[0] = -100;
    in.sample.slope[0] = -100 / 981.f;
    for (int i = 0; i < 65; i++) {
        in.sample.velocity[0] -= 1;
        tick();
    }
    EXPECT_FALSE(state.vector.ready);
    in.sample.slope[0] = 0;
    in.sample.acceleration[0] = 100;
    for (int i = 0; i < 70; i++) {
        in.sample.velocity[0] -= 1;
        tick();
    }
    EXPECT_FALSE(state.vector.ready);
}

TEST_F(VtolWvControl, MarkerTakeoverInvalidatesDriftAndDoesNotResurrectWindAfterLoss)
{
    in.captureStop = in.xyReleased = in.sample.valid = in.sample.fresh = true;
    in.sample.acceleration[1] = -70;
    for (int i = 0; i < 60; i++) {
        in.sample.velocity[1] -= .7f;
        tick();
    }
    ASSERT_TRUE(state.vector.ready);
    in.markerXy = true;
    EXPECT_FALSE(tick().ownsHeading);
    EXPECT_FALSE(state.vector.ready);
    EXPECT_FALSE(state.cancelled);
    in.xyReleased = in.captureStop = false;
    in.explicitHeading = true;
    EXPECT_FALSE(tick().ownsHeading);
    in.markerXy = in.explicitHeading = false;
    steadyWind(0, 150);
    EXPECT_EQ(run(1500).status, VTOL_WV_CONTROL_CANCELLED);
    in.explicitHeading = true;
    EXPECT_FALSE(tick().ownsHeading);
}

TEST(VtolDeparture, StopRecaptureAlignAndRetryAcrossNorth)
{
    vtolDeparture_t s = {};
    vtolDepartureInput_t in = {};
    in.trusted = in.windValid = true;
    in.rate = 5;
    in.yaw = 35900;
    in.windHeading = 100;
    vtolDepartureBegin(&s, in.yaw, 0);
    in.release = true;
    in.yaw = 33500;
    EXPECT_EQ(vtolDepartureUpdate(&s, &in, 1100), VTOL_DEPARTURE_STOP);
    EXPECT_EQ(s.command, 35900);
    in.release = false;
    in.yaw = 35900;
    EXPECT_EQ(vtolDepartureUpdate(&s, &in, 2010), VTOL_DEPARTURE_STOP);
    in.settled = true;
    EXPECT_EQ(vtolDepartureUpdate(&s, &in, 3100), VTOL_DEPARTURE_ALIGN);
    in.settled = false;
    for (uint32_t t = 3200; t <= 3600; t += 100) {
        EXPECT_EQ(vtolDepartureUpdate(&s, &in, t), VTOL_DEPARTURE_ALIGN);
        EXPECT_LE(abs(navVtolHeadingError(s.command, in.yaw)), 50);
        in.yaw = s.command;
    }
    EXPECT_EQ(s.command, 100);
    in.settled = true;
    EXPECT_EQ(vtolDepartureUpdate(&s, &in, 4700), VTOL_DEPARTURE_READY);
}

TEST(VtolDeparture, NoTurnWithoutTrustOrWhileRecoveringOrCancelled)
{
    for (int reason = 0; reason < 4; reason++) {
        vtolDeparture_t s = {};
        vtolDepartureInput_t in = {};
        in.trusted = in.windValid = in.settled = true;
        in.windHeading = 18000;
        in.rate = 5;
        vtolDepartureBegin(&s, 0, 0);
        EXPECT_EQ(vtolDepartureUpdate(&s, &in, 1100), VTOL_DEPARTURE_ALIGN);
        EXPECT_EQ(s.budgetMs, 81000U);
        in.settled = false;
        in.yaw = 800;
        in.trusted = reason != 0;
        in.unstable = reason == 1;
        in.recovery = reason == 2;
        in.cancelTurn = reason == 3;
        EXPECT_EQ(vtolDepartureUpdate(&s, &in, 1300), VTOL_DEPARTURE_STOP);
        EXPECT_EQ(s.command, in.yaw);
        EXPECT_FALSE(s.hasTarget);
        EXPECT_EQ(vtolDepartureUpdate(&s, &in, 81001), VTOL_DEPARTURE_FAILED);
    }
}

TEST(VtolDeparture, CalmAirAndWraparoundCannotTrapRetry)
{
    vtolDeparture_t s = {};
    vtolDepartureInput_t in = {};
    in.trusted = in.settled = true;
    in.rate = 5;
    vtolDepartureBegin(&s, 0, UINT32_MAX - 100);
    EXPECT_EQ(vtolDepartureUpdate(&s, &in, 1000), VTOL_DEPARTURE_STOP);
    EXPECT_EQ(vtolDepartureUpdate(&s, &in, 2000), VTOL_DEPARTURE_READY);
    vtolDepartureBegin(&s, 0, 0);
    in.windValid = true;
    in.windHeading = 18000;
    in.rate = 1;
    EXPECT_EQ(vtolDepartureUpdate(&s, &in, 1500), VTOL_DEPARTURE_ALIGN);
    EXPECT_EQ(s.budgetMs, 90000U);
    EXPECT_EQ(vtolDepartureUpdate(&s, &in, 90000), VTOL_DEPARTURE_FAILED);
}

TEST_F(VtolWvControl, TailwindInMcOnlyMissionCanTurnWithoutRollAndLocksSideAt180)
{
    in.owner = NAV_VTOL_MIXERAT_MODE_WAYPOINT;
    steadyWind(-120, 0);
    in.rateLimit = 90;
    EXPECT_EQ(run(1000).commandCd, 0);
    auto turn = tick();
    ASSERT_EQ(turn.status, VTOL_WV_CONTROL_VECTOR);
    EXPECT_FLOAT_EQ(turn.rateDps, -90);
    steadyWind(-120, 1);
    EXPECT_LT(run(600, true).rateDps, 0);
    run(1600, true);
    EXPECT_NEAR(in.yawCd, 18000, 1);
}

TEST_F(VtolWvControl, ReversalInLongPosholdRequiresFreshEvidence)
{
    in.owner = NAV_VTOL_MIXERAT_MODE_POSHOLD;
    steadyWind(100, 0);
    EXPECT_EQ(run(2000).commandCd, 0);
    steadyWind(-100, 0);
    EXPECT_EQ(run(500).commandCd, 0);
    EXPECT_EQ(run(600).status, VTOL_WV_CONTROL_VECTOR);
    EXPECT_LE(fabsf(vtolWvError(run(5000).commandCd, in.yawCd)), 1500);
}

TEST_F(VtolWvControl, TailsitterUsesNearestWingPlaneAndDoesNotFlipAtTie)
{
    in.tailsitter = true;
    in.yawCd = 35000;
    steadyWind(100, 0);
    EXPECT_LT(run(1100).rateDps, 0);
    EXPECT_EQ(state.vectorTargetCd, 27000);
    state = {};
    in.yawCd = 0;
    steadyWind(100, 0);
    ASSERT_GT(run(1050).rateDps, 0);
    steadyWind(100, 5);
    EXPECT_GT(run(500).rateDps, 0);
    EXPECT_EQ(state.vectorTargetCd, 9000);
}

TEST_F(VtolWvControl, TwoWindowsMustAgreeAndGapCannotCompleteConfirmation)
{
    steadyWind(0, 100);
    run(510);
    EXPECT_TRUE(state.vector.previousValid);
    steadyWind(0, -100);
    EXPECT_EQ(run(500).rateDps, 0);
    EXPECT_FALSE(state.vector.ready);
    tick(300);
    EXPECT_EQ(run(600).rateDps, 0);
    EXPECT_LT(run(500).rateDps, 0);
    in.sample.yawRate = 70;
    EXPECT_EQ(tick().rateDps, 0);
    EXPECT_FALSE(state.vector.ready);
}

TEST_F(VtolWvControl, BrakingAndNavigationAccelerationAreNotAReversedWind)
{
    steadyWind(-200, 0);
    in.sample.acceleration[0] = -200;
    for (unsigned i = 0; i < 120; i++) {
        in.sample.velocity[0] = 120 - 2 * (int)i;
        EXPECT_EQ(tick().commandCd, 0);
    }
    in.sample.acceleration[0] = 0;
    in.sample.speedDemand = 500;
    EXPECT_EQ(run(2000).commandCd, 0);
    in.sample.speedDemand = 0;
    in.sample.acceleration[0] = -300;
    EXPECT_EQ(run(2000).commandCd, 0);
    EXPECT_FALSE(state.vector.ready);
}

TEST_F(VtolWvControl, StopObservesButNeverSteersAndConflictingFwWins)
{
    steadyWind(0, 100);
    in.captureStop = true;
    EXPECT_FALSE(run(1200).ownsHeading);
    int32_t target = 20000;
    EXPECT_FALSE(vtolWvCaptureTarget(&state, now, 0, true, &target));
    EXPECT_EQ(target, 20000);
    EXPECT_TRUE(vtolWvCaptureTarget(&state, now, 0, false, &target));
    EXPECT_EQ(target, 9000);
    target = 8400;
    EXPECT_TRUE(vtolWvCaptureTarget(&state, now, 0, true, &target));
    EXPECT_EQ(target, 9000);
    EXPECT_FALSE(vtolWvCaptureTarget(&state, now + 251, 0, false, &target));
    in.captureStop = false;
    in.captureAlign = true;
    EXPECT_FALSE(tick().ownsHeading);
    EXPECT_FALSE(state.vector.ready);
    in.captureAlign = false;
    EXPECT_EQ(run(500).commandCd, 0);
}

TEST_F(VtolWvControl, PilotYawAndExplicitHeadingCancelEvenAcrossInternalTransitions)
{
    for (auto block : {&in.pilotYaw, &in.explicitHeading}) {
        state = {};
        in.owner = NAV_VTOL_MIXERAT_MODE_WAYPOINT;
        steadyWind(0, 100);
        ASSERT_GT(run(1200).rateDps, 0);
        *block = true;
        EXPECT_FALSE(tick().ownsHeading);
        *block = false;
        in.transition = true;
        tick();
        in.transition = false;
        EXPECT_FALSE(run(2000).ownsHeading);
        in.owner = NAV_VTOL_MIXERAT_MODE_RTH;
        in.yawCd = 27000;
        EXPECT_EQ(tick().commandCd, 27000);
        EXPECT_FALSE(state.vector.ready);
        in.yawCd = 0;
    }
}

TEST_F(VtolWvControl, BailoutPilotPositionTransitionOrLostConfidenceDiscardTurn)
{
    for (auto block : {&in.pilotXy, &in.recovery, &in.transition, &in.touchdown, &in.estimatesValid,
                       &in.sample.valid, &in.armed, &in.vtolMc}) {
        state = {};
        steadyWind(0, 120);
        ASSERT_TRUE(run(1200).rateDps > 0);
        *block = !*block;
        EXPECT_EQ(tick().rateDps, 0);
        EXPECT_FALSE(state.vector.ready);
        EXPECT_FALSE(state.aligning);
        *block = !*block;
        EXPECT_EQ(run(500).rateDps, 0);
    }
}

TEST_F(VtolWvControl, StaleAndNonfiniteVectorIsNeverReused)
{
    now = UINT32_MAX - 100;
    steadyWind(0, 120);
    ASSERT_TRUE(run(1100).rateDps > 0);
    in.sample.fresh = false;
    EXPECT_EQ(run(300).rateDps, 0);
    in.sample.fresh = true;
    in.sample.acceleration[2] = NAN;
    EXPECT_EQ(run(2000).rateDps, 0);
    EXPECT_FALSE(state.vector.ready);
}

TEST(VtolWvCapture, HigherRateOnlyForEnabledWindAlignment)
{
    EXPECT_EQ(navVtolHeadingStepLimited(0, 9000, 0, 100, vtolWvCaptureRateLimit(true, true, 90, 60)), 600);
    EXPECT_EQ(navVtolHeadingStepLimited(0, 9000, 0, 100, vtolWvCaptureRateLimit(true, true, 90, 100)), 900);
    EXPECT_EQ(navVtolHeadingStepLimited(900, 9000, 0, 100, 90), 900);
    EXPECT_EQ(navVtolHeadingStep(0, 9000, 0, 100, 90), 150);
}

TEST(VtolWvHeight, HomeFallbackNeedsValidReferenceAndExtraMargin)
{
    vtolWvHeightInput_t in = {};
    in.range = -1;
    in.aboveHome = 2500;
    EXPECT_EQ(VTOL_WV_HEIGHT_BLOCKED, vtolWvDriftHeight(&in));
    in.homeValid = true;
    EXPECT_EQ(VTOL_WV_HEIGHT_HOME, vtolWvDriftHeight(&in));
    in.landMax = 2500;
    EXPECT_EQ(VTOL_WV_HEIGHT_BLOCKED, vtolWvDriftHeight(&in));
    in.landMax = 1000;
    for (float height : {2000.f, 0.f, -500.f, NAN, INFINITY}) {
        in.aboveHome = height;
        EXPECT_EQ(VTOL_WV_HEIGHT_BLOCKED, vtolWvDriftHeight(&in));
    }
}

TEST(VtolWvHeight, LowReturnAndFaultVetoHomeEvenOutsideConfiguredRange)
{
    vtolWvHeightInput_t in = {};
    in.maxRange = 200;
    in.homeValid = true;
    in.aboveHome = 5000;
    for (int range : {0, 100, 500}) {
        in.range = range;
        EXPECT_EQ(VTOL_WV_HEIGHT_BLOCKED, vtolWvDriftHeight(&in));
    }
    in.landMin = 700;
    in.range = 650;
    EXPECT_EQ(VTOL_WV_HEIGHT_BLOCKED, vtolWvDriftHeight(&in));
    in.range = -1;
    in.rangeFault = true;
    EXPECT_EQ(VTOL_WV_HEIGHT_BLOCKED, vtolWvDriftHeight(&in));
}

TEST(VtolWvHeight, TrustedAglTakesPriorityAndCannotFallThroughWhenLow)
{
    vtolWvHeightInput_t in = {};
    in.aglTrusted = true;
    in.maxRange = 900;
    in.range = 700;
    in.agl = 650;
    EXPECT_EQ(VTOL_WV_HEIGHT_AGL, vtolWvDriftHeight(&in));
    in.homeValid = true;
    in.aboveHome = 5000;
    in.agl = 500;
    EXPECT_EQ(VTOL_WV_HEIGHT_BLOCKED, vtolWvDriftHeight(&in));
    in.agl = 650;
    in.range = -1;
    EXPECT_EQ(VTOL_WV_HEIGHT_BLOCKED, vtolWvDriftHeight(&in));
}

class VtolWvDrift : public ::testing::Test {
protected:
    vtolWvDrift_t state = {};
    vtolWvDriftInput_t in = {true, true, false, false, false, false, 0, 0, 50, 0, VTOL_WV_HEIGHT_AGL, 2000};
    uint32_t now = UINT32_MAX - 500;
    bool tick(unsigned dt = 10)
    {
        now += dt;
        return vtolWvDriftUpdate(&state, &in, now);
    }
    void trigger()
    {
        for (int i = 0; i < 100; i++) {
            ASSERT_FALSE(tick());
        }
        ASSERT_TRUE(tick());
    }
};

TEST_F(VtolWvDrift, TimeOrSingleSymptomsAloneNeverReleasePosition)
{
    for (int i = 0; i < 300; i++) {
        in.saturated = i < 150;
        in.yawErrorCd = i < 150 ? 0 : -2000;
        EXPECT_FALSE(tick());
    }
    in.saturated = true;
    in.speed = 120;
    for (int i = 0; i < 150; i++) {
        EXPECT_FALSE(tick());
    }
    in.speed = 50;
    trigger();
    for (int i = 0; i < 99; i++) {
        EXPECT_TRUE(tick());
    }
    EXPECT_FALSE(tick());
    for (int i = 0; i < 200; i++) {
        EXPECT_FALSE(tick());
    }
}

TEST_F(VtolWvDrift, AbortIsImmediateAndCannotRetryAfterInterruption)
{
    for (unsigned reason = 0; reason < 12; reason++) {
        state = {};
        const auto initial = in;
        trigger();
        switch (reason) {
            case 0: in.allowed = false; break;
            case 1: in.heightSource = VTOL_WV_HEIGHT_BLOCKED; break;
            case 2: in.north = 80; in.east = 60; break;
            case 3: in.speed = 150; break;
            case 4: in.verticalSpeed = -100; break;
            case 5: in.yawErrorCd = 1500; break;
            case 6: in.east = NAN; break;
            case 7: now += 300; break;
            case 8: in.zProtection = true; break;
            case 9: in.pilot = true; break;
            case 10: in.failsafe = true; break;
            case 11: in.restricted = true; break;
        }
        EXPECT_FALSE(tick());
        in = initial;
        for (int i = 0; i < 150; i++) {
            EXPECT_FALSE(tick());
        }
    }
}

TEST_F(VtolWvDrift, HeightSourceChangeRestartsQualificationAndEndsActiveRelease)
{
    for (int i = 0; i < 99; ++i) {
        ASSERT_FALSE(tick());
    }
    in.heightSource = VTOL_WV_HEIGHT_HOME;
    trigger();
    in.heightSource = VTOL_WV_HEIGHT_AGL;
    EXPECT_FALSE(tick());
    EXPECT_TRUE(state.spent);
}

TEST_F(VtolWvDrift, NoCreditFromTimeSpentInBailoutOrFailsafe)
{
    for (auto block : {&in.zProtection, &in.pilot, &in.failsafe, &in.restricted}) {
        state = {};
        for (int i = 0; i < 80; i++) {
            EXPECT_FALSE(tick());
        }
        *block = true;
        for (int i = 0; i < 150; i++) {
            EXPECT_FALSE(tick());
        }
        *block = false;
        trigger();
    }
}

TEST_F(VtolWvDrift, ShortInterruptionRequiresAFullNewConfirmation)
{
    for (unsigned reason = 0; reason < 4; reason++) {
        state = {};
        const auto initial = in;
        for (int i = 0; i < 99; i++) {
            ASSERT_FALSE(tick());
        }
        ASSERT_TRUE(state.pending);
        switch (reason) {
        case 0: in.allowed = false; break;
        case 1: in.saturated = false; break;
        case 2: in.zProtection = true; break;
        case 3: in.yawErrorCd = 1500; break;
        }
        ASSERT_FALSE(tick());
        EXPECT_FALSE(state.pending);
        in = initial;
        trigger();
    }
}

TEST_F(VtolWvControl, DisabledAndOrdinaryCoptersNeverOwnHeading)
{
    in.enabled = false;
    EXPECT_FALSE(run().ownsHeading);
    in.enabled = true;
    in.vtolMc = false;
    EXPECT_FALSE(run().ownsHeading);
    in.vtolMc = true;
    EXPECT_TRUE(run().ownsHeading);
}

TEST_F(VtolWvControl, McOnlyMissionUsesTiltWithoutWindHistoryOrConfirmationTimer)
{
    in.owner = 3;
    EXPECT_EQ(tick().status, VTOL_WV_CONTROL_HOLD);
    EXPECT_EQ(run(150).status, VTOL_WV_CONTROL_TURN);
    EXPECT_GT(state.commandCd, 0);
}

TEST_F(VtolWvControl, DeadbandIsRequestedTiltAndRateIsExcessDegreesPerSecond)
{
    in.desiredTiltDeg[0] = 1;
    EXPECT_EQ(run().commandCd, 0);
    in.desiredTiltDeg[0] = 3;
    EXPECT_NEAR(run(4000, true).rateDps, 2, .01);
    in.deadbandDeg = 2;
    EXPECT_NEAR(run(1000, true).rateDps, 1, .01);
}

TEST_F(VtolWvControl, RateLimitDoesNotChangePidOrRequireSmallNavigationCorrections)
{
    in.rateLimit = 2;
    in.desiredTiltDeg[0] = in.desiredTiltDeg[1] = 30;
    EXPECT_FLOAT_EQ(run(2000, true).rateDps, 2);
    // Deliberately no speed, acceleration or motor-saturation eligibility inputs.
    in.desiredTiltDeg[0] = 20;
    EXPECT_FLOAT_EQ(run(1000, true).rateDps, 2);
}

TEST_F(VtolWvControl, SignReversalNeverContinuesOldTurnAndRebuildsSmoothly)
{
    run(2000, true);
    const float command = state.commandCd;
    in.desiredTiltDeg[0] = -6;
    const auto out = tick();
    EXPECT_EQ(out.status, VTOL_WV_CONTROL_HOLD);
    EXPECT_FLOAT_EQ(state.commandCd, command);
    EXPECT_LT(state.filteredTiltDeg[0], 0);
    EXPECT_GT(state.filteredTiltDeg[0], -1);
    EXPECT_LT(run(500, true).rateDps, 0);
}

TEST_F(VtolWvControl, EnteringDeadbandImmediatelyStopsTargetAdvance)
{
    run();
    const float command = state.commandCd;
    in.desiredTiltDeg[0] = .5f;
    EXPECT_EQ(tick().status, VTOL_WV_CONTROL_HOLD);
    EXPECT_EQ(run().commandCd, lrintf(command));
    EXPECT_FLOAT_EQ(state.filteredTiltDeg[0], 0);
}

TEST_F(VtolWvControl, FourPlusOnePitchAloneDoesNotRequestYaw)
{
    in.desiredTiltDeg[0] = 0;
    in.desiredTiltDeg[1] = 20;
    EXPECT_EQ(run().commandCd, 0);
    EXPECT_EQ(run().status, VTOL_WV_CONTROL_HOLD);
}

TEST_F(VtolWvControl, SuccessiveWaypointsDoNotResetHeadingOrFiltering)
{
    in.owner = 3;
    run(1000, true);
    const float command = state.commandCd;
    for (unsigned waypoint = 0; waypoint < 4; waypoint++) {
        in.inheritedHeadingCd = waypoint * 8000;
        EXPECT_EQ(tick().status, VTOL_WV_CONTROL_TURN);
        EXPECT_GT(state.commandCd, command);
        EXPECT_GT(state.filteredTiltDeg[0], 4);
    }
}

TEST_F(VtolWvControl, MissionExitManualFlightThenRthStartsFromActualYaw)
{
    in.owner = 3;
    run();
    in.owner = 0;
    EXPECT_FALSE(tick().ownsHeading);
    in.yawCd = 27000;
    in.owner = 2;
    const auto out = tick();
    EXPECT_TRUE(out.ownsHeading);
    EXPECT_EQ(out.commandCd, 27000);
    EXPECT_EQ(out.rateDps, 0);
    EXPECT_EQ(state.filteredTiltDeg[0], 0);
}

TEST_F(VtolWvControl, PilotYawCancelsAcrossWaypointsAndIgnoredSwitchRequests)
{
    in.owner = 3;
    run();
    in.pilotYaw = true;
    EXPECT_FALSE(tick().ownsHeading);
    in.pilotYaw = false;
    for (int waypoint = 0; waypoint < 5; waypoint++) {
        EXPECT_EQ(run().status, VTOL_WV_CONTROL_CANCELLED);
    }
    in.owner = 1;
    EXPECT_TRUE(run().ownsHeading);
}

TEST_F(VtolWvControl, CancellationSurvivesTransitionAbortAndFwIntervalWithinSameMission)
{
    in.owner = 3;
    in.pilotYaw = true;
    tick();
    in.pilotYaw = false;
    in.transition = true;
    EXPECT_FALSE(run().ownsHeading);
    in.vtolMc = false;
    in.transition = false;
    EXPECT_FALSE(run().ownsHeading);
    in.vtolMc = true;
    EXPECT_EQ(run().status, VTOL_WV_CONTROL_CANCELLED);
}

TEST_F(VtolWvControl, ExplicitHeadingLossOrSetHeadClearDoesNotResumeTurn)
{
    in.owner = 3;
    run();
    in.explicitHeading = true;
    EXPECT_FALSE(tick().ownsHeading);
    in.explicitHeading = false;
    EXPECT_EQ(run().status, VTOL_WV_CONTROL_CANCELLED);
    in.owner = 0;
    tick();
    in.owner = 3;
    EXPECT_TRUE(run().ownsHeading);
}

TEST_F(VtolWvControl, XyPilotInputSuspendsAndRecapturesFromActualYaw)
{
    run();
    in.pilotXy = true;
    EXPECT_FALSE(tick().ownsHeading);
    in.yawCd = 1000;
    in.pilotXy = false;
    EXPECT_EQ(tick().commandCd, 1000);
    EXPECT_EQ(state.filteredTiltDeg[0], 0);
    EXPECT_EQ(run().status, VTOL_WV_CONTROL_TURN);
    EXPECT_FALSE(state.cancelled);
}

TEST_F(VtolWvControl, PilotXyReleaseDuringEstimateLossCannotRestoreOldHeading)
{
    run(2000, true);
    in.pilotXy = true;
    EXPECT_FALSE(tick().ownsHeading);
    in.estimatesValid = false;
    in.pilotXy = false;
    in.yawCd = 9000;
    EXPECT_FALSE(run().ownsHeading);
    in.recovery = true;
    EXPECT_FALSE(tick().ownsHeading);
    in.recovery = false;
    in.estimatesValid = true;
    const auto out = tick();
    EXPECT_TRUE(out.ownsHeading);
    EXPECT_EQ(out.commandCd, 9000);
    EXPECT_EQ(out.rateDps, 0);
}

TEST_F(VtolWvControl, HeadingControlLossCannotReclaimUntilAllEstimatesRecover)
{
    run(2000, true);
    in.controlValid = false;
    in.estimatesValid = false;
    EXPECT_FALSE(tick().ownsHeading);
    in.yawCd = 27000;
    in.controlValid = true;
    EXPECT_FALSE(run().ownsHeading);
    in.estimatesValid = true;
    const auto out = tick();
    EXPECT_TRUE(out.ownsHeading);
    EXPECT_EQ(out.commandCd, 27000);
    EXPECT_EQ(out.rateDps, 0);
}

TEST_F(VtolWvControl, CaptureDoesNotStoreBrakingTiltOrInjectNewRouteBearingOnExit)
{
    in.captureStop = true;
    in.desiredTiltDeg[0] = 20;
    EXPECT_FALSE(run().ownsHeading);
    EXPECT_EQ(state.filteredTiltDeg[0], 0);
    in.captureStop = false;
    in.captureAlign = true;
    in.inheritedHeadingCd = 500;
    EXPECT_FALSE(run().ownsHeading);
    in.captureAlign = false;
    in.inheritedHeadingCd = 18000; // RTH has already computed the next leg bearing.
    in.desiredTiltDeg[0] = 0;
    EXPECT_EQ(tick().commandCd, 500);
    EXPECT_EQ(run().commandCd, 500);
}

TEST_F(VtolWvControl, CaptureHandoffIsDiscardedAfterPilotInputOrEstimatorLoss)
{
    in.captureAlign = true;
    in.inheritedHeadingCd = 5000;
    run();
    in.captureAlign = false;
    in.pilotXy = true;
    EXPECT_FALSE(tick().ownsHeading);
    in.pilotXy = false;
    in.yawCd = 12000;
    EXPECT_EQ(tick().commandCd, 12000);
    in.captureAlign = true;
    run();
    in.captureAlign = false;
    in.estimatesValid = false;
    EXPECT_FALSE(tick().ownsHeading);
    in.estimatesValid = true;
    in.yawCd = 20000;
    EXPECT_EQ(tick().commandCd, 20000);
}

TEST_F(VtolWvControl, TransitionAndOutputRecoveryEraseTiltWithoutSwitchingProfiles)
{
    run();
    in.transition = true;
    EXPECT_FALSE(tick().ownsHeading);
    EXPECT_EQ(state.filteredTiltDeg[0], 0);
    in.transition = false;
    in.yawCd = 1000;
    EXPECT_EQ(tick().commandCd, 1000);
    EXPECT_EQ(run().status, VTOL_WV_CONTROL_TURN);
}

TEST_F(VtolWvControl, ReverseTransitionBeforeAnotherWaypointCannotInheritOldCommand)
{
    in.owner = 3;
    run();
    in.transition = true;
    EXPECT_FALSE(tick().ownsHeading);
    in.vtolMc = false;
    tick();
    in.vtolMc = true;
    in.transition = false;
    in.yawCd = 20000;
    EXPECT_EQ(tick().commandCd, 20000);
    EXPECT_EQ(state.filteredTiltDeg[0], 0);
}

TEST_F(VtolWvControl, RecoveryFollowsActualYawWithoutAccumulatingTurn)
{
    run();
    in.recovery = true;
    for (float yaw : {35000.0f, 35500.0f, 100.0f, 900.0f}) {
        in.yawCd = yaw;
        const auto out = tick();
        EXPECT_TRUE(out.ownsHeading);
        EXPECT_EQ(out.commandCd, lrintf(yaw));
        EXPECT_EQ(out.status, VTOL_WV_CONTROL_RECOVERY);
        EXPECT_EQ(out.rateDps, 0);
    }
    in.captureStop = true;
    EXPECT_FALSE(tick().ownsHeading);
    in.captureStop = in.recovery = false;
    in.estimatesValid = false;
    tick();
    in.estimatesValid = true;
    EXPECT_EQ(tick().commandCd, 900);
    EXPECT_EQ(state.filteredTiltDeg[0], 0);
}

TEST_F(VtolWvControl, SensorLossHoldsHeadingAndRecoveryStartsWithFreshTilt)
{
    run();
    const auto command = lrintf(state.commandCd);
    in.inheritedHeadingCd = 18000;
    in.estimatesValid = false;
    EXPECT_EQ(run().commandCd, command);
    EXPECT_TRUE(tick().ownsHeading);
    in.controlValid = false;
    EXPECT_FALSE(tick().ownsHeading);
    in.controlValid = in.estimatesValid = true;
    EXPECT_EQ(tick().commandCd, 0);
    EXPECT_EQ(state.filteredTiltDeg[0], 0);
}

TEST_F(VtolWvControl, RthReactivationCannotReuseEarlierHeadingOrCancellation)
{
    in.owner = 2;
    run();
    in.pilotYaw = true;
    tick();
    in.owner = 0;
    tick();
    in.owner = 2;
    in.pilotYaw = false;
    in.yawCd = 18000;
    EXPECT_EQ(tick().commandCd, 18000);
    EXPECT_FALSE(state.cancelled);
}

TEST_F(VtolWvControl, DisarmTouchdownAndOwnerExitResetState)
{
    run();
    in.armed = false;
    EXPECT_FALSE(tick().ownsHeading);
    EXPECT_FALSE(state.initialized);
    in.armed = true;
    run();
    in.touchdown = true;
    EXPECT_FALSE(tick().ownsHeading);
    EXPECT_FALSE(state.initialized);
}

TEST_F(VtolWvControl, LeadBoundIsNotATotalTurnOrSectorLimit)
{
    run(10000);
    EXPECT_LE(state.commandCd, VTOL_WV_CONTROL_MAX_LEAD_CD);
    EXPECT_GE(state.commandCd, VTOL_WV_CONTROL_MAX_LEAD_CD - 5);
    run(20000, true);
    EXPECT_GT(state.commandCd, 9000);
}

TEST_F(VtolWvControl, ExternalYawDeflectionCannotIncreaseExistingExcessLeadButCanUnwindIt)
{
    run(10000);
    const float command = state.commandCd;
    in.yawCd = 35000;
    EXPECT_EQ(tick().status, VTOL_WV_CONTROL_HOLD);
    EXPECT_FLOAT_EQ(state.commandCd, command);
    in.desiredTiltDeg[0] = -6;
    EXPECT_LT(run().rateDps, 0);
    EXPECT_LT(state.commandCd, command);
}

TEST_F(VtolWvControl, TailsitterTurnsTowardNearestWingPlaneInAllFourQuadrants)
{
    in.tailsitter = true;
    for (float roll : {-6.f,6.f}) {
        for (float pitch : {-6.f,6.f}) {
            state = {};
            in.desiredTiltDeg[0] = roll;
            in.desiredTiltDeg[1] = pitch;
            const auto out = run();
            EXPECT_EQ(out.status, VTOL_WV_CONTROL_TURN);
            EXPECT_LT(out.rateDps * roll * pitch, 0);
        }
    }
}

TEST_F(VtolWvControl, TailsitterSidewindNeedsNoTurnAndFrontalFlowHasDeterministicChoice)
{
    in.tailsitter = true;
    in.desiredTiltDeg[1] = 0;
    EXPECT_EQ(run().commandCd, 0);
    state = {};
    in.desiredTiltDeg[0] = 0;
    in.desiredTiltDeg[1] = 6;
    EXPECT_LT(run().rateDps, 0);
    EXPECT_EQ(state.tailsitterSide, 1);
}

TEST_F(VtolWvControl, TailsitterSmallLateralNoiseDoesNotFlipSelectedSide)
{
    in.tailsitter = true;
    in.desiredTiltDeg[0] = -6;
    in.desiredTiltDeg[1] = 6;
    EXPECT_GT(run().rateDps, 0);
    for (int i=0;i<100;i++) {
        in.desiredTiltDeg[0] = i%2 ? .5f : -.5f;
        EXPECT_GE(tick().rateDps, 0);
        EXPECT_EQ(state.tailsitterSide, -1);
    }
}

TEST_F(VtolWvControl, TailsitterCaptureWindGeometryMatchesWingPlane)
{
    for (float wind : {0.f,4500.f,18000.f,35999.f}) {
        for (float reference : {0.f,9000.f,25000.f}) {
            const float target = vtolWvHeadingForWind(wind,reference,true);
            EXPECT_NEAR(fabsf(vtolWvError(target,wind)),9000,.1);
            EXPECT_LE(fabsf(vtolWvError(target,reference)),9000);
            EXPECT_NEAR(vtolWvHeadingForWind(wind,reference,false),wind,.1);
        }
    }
}

TEST_F(VtolWvControl, TailsitterSideChangeClearsOldPitchResponseBeforeTurningBack)
{
    in.tailsitter = true;
    in.desiredTiltDeg[1] = 6;
    EXPECT_LT(run().rateDps, 0);
    in.desiredTiltDeg[0] = -6;
    EXPECT_EQ(tick().rateDps, 0);
    EXPECT_EQ(state.tailsitterSide, -1);
    EXPECT_EQ(state.filteredTiltDeg[1], 0);
    EXPECT_GT(run().rateDps, 0);
}

TEST_F(VtolWvControl, IdealGeometryFeedbackApproachesNoseOrWingPlaneWithoutSectors)
{
    // Ideal tracking and a constant compensating-tilt vector test frame signs,
    // not airframe dynamics or the performance of a real wind estimator.
    constexpr float radians = 0.017453293f;
    for (bool tailsitter : {false,true}) {
        for (float wind : {0.f,45.f,90.f,135.f,180.f,225.f,270.f,315.f}) {
            state = {};
            in.tailsitter = tailsitter;
            in.yawCd = 0;
            for (int step = 0; step < 10000; step++) {
                const float relative = (wind - in.yawCd / 100) * radians;
                in.desiredTiltDeg[0] = 8 * std::sin(relative);
                in.desiredTiltDeg[1] = 8 * std::cos(relative);
                const auto out = tick();
                if (out.ownsHeading) {
                    in.yawCd = out.commandCd;
                }
            }
            const float error = std::fabs(vtolWvError(in.yawCd,wind * 100)) / 100;
            if (tailsitter) {
                EXPECT_NEAR(error,90,7.3) << wind;
            } else if (wind != 180) {
                EXPECT_LT(error,7.3) << wind;
            }
        }
    }
}

TEST_F(VtolWvControl, GeometryChangeClearsSideAndOldCommand)
{
    run();
    in.tailsitter = true;
    EXPECT_FALSE(tick().ownsHeading);
    in.yawCd = 18000;
    EXPECT_EQ(tick().commandCd,18000);
    EXPECT_EQ(state.tailsitterSide,0);
}

TEST_F(VtolWvControl, InvalidAnglesOrSettingsCannotPublishAnInvalidHeading)
{
    for (float *field : {&in.yawCd,&in.desiredTiltDeg[0],&in.desiredTiltDeg[1],&in.rateLimit,&in.deadbandDeg}) {
        const float saved = *field;
        for (float invalid : {std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}) {
            run();
            *field = invalid;
            const auto out = tick();
            EXPECT_NE(out.status,VTOL_WV_CONTROL_TURN);
            EXPECT_EQ(out.rateDps,0);
            EXPECT_EQ(state.filteredTiltDeg[0],0);
            if (field == &in.yawCd || field == &in.rateLimit || field == &in.deadbandDeg) {
                EXPECT_FALSE(out.ownsHeading);
            }
            *field = saved;
            EXPECT_EQ(tick().commandCd,0);
        }
    }
}

TEST_F(VtolWvControl, GapClockWrapAndDuplicateTimestampCannotAdvanceHeading)
{
    now = UINT32_MAX-100;
    run();
    const float before = state.commandCd;
    tick(0);
    EXPECT_FLOAT_EQ(state.commandCd,before);
    EXPECT_EQ(tick(251).commandCd,lrintf(before));
    EXPECT_EQ(tick().commandCd,0);
    EXPECT_EQ(state.filteredTiltDeg[0],0);
}

TEST_F(VtolWvControl, DuplicateTimestampStillProcessesManualAndTransitionPriority)
{
    run();
    in.transition = true;
    EXPECT_FALSE(tick(0).ownsHeading);
    in.transition = false;
    tick();
    in.pilotYaw = true;
    EXPECT_EQ(tick(0).status,VTOL_WV_CONTROL_CANCELLED);
}

TEST_F(VtolWvControl, SlewIsLoopRateIndependentAndWrapsThroughNorth)
{
    for (unsigned interval : {1U,10U,20U}) {
        state = {};
        in.yawCd = 35900;
        tick(0);
        const auto out = run(1000,false,interval);
        // Analytic step response of 6 degrees through a 0.5 s filter, minus
        // the one-degree deadband after its first crossing: about 2.45 degrees.
        EXPECT_NEAR(vtolWvError(out.commandCd,35900),245,5);
        EXPECT_GE(out.commandCd,0);
        EXPECT_LT(out.commandCd,36000);
    }
}
