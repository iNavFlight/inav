#include <gtest/gtest.h>
#include <cmath>
#include <limits>

extern "C" {
#include "navigation/navigation_vtol_heading_logic.h"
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
