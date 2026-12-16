#include <gtest/gtest.h>
#include <limits>

extern "C" {
#include "navigation/navigation_vtol_heading_logic.h"
}

TEST(VtolPostSwitchHeading, McRthEntryRequiresArmedVtolNotOrdinaryMulticopter)
{
    for (bool armed : {false, true}) {
        for (bool mcState : {false, true}) {
            for (bool mcProfile : {false, true}) {
                for (bool airplaneProfile : {false, true}) {
                    navVtolHeadingState_t state = {};
                    const bool vtolMc = vtolMcProtectionDetectVtolMcMode(mcState, mcProfile, airplaneProfile);
                    const bool expected = armed && mcState && mcProfile && airplaneProfile;
                    EXPECT_EQ(navVtolHeadingStartMcRth(&state, armed, vtolMc, 20300, 50), expected);
                    EXPECT_EQ(state.owner, expected ? NAV_VTOL_MIXERAT_MODE_RTH : NAV_VTOL_MIXERAT_MODE_NONE);
                }
            }
        }
    }
}

TEST(VtolPostSwitchHeading, McRthReentryUsesCurrentHeadingAfterEveryExit)
{
    for (auto next : {NAV_VTOL_MIXERAT_MODE_NONE, NAV_VTOL_MIXERAT_MODE_POSHOLD,
            NAV_VTOL_MIXERAT_MODE_WAYPOINT, NAV_VTOL_MIXERAT_MODE_LAND, NAV_VTOL_MIXERAT_MODE_EMERGENCY_LANDING}) {
        navVtolHeadingState_t state = {};
        ASSERT_TRUE(navVtolHeadingStartMcRth(&state, true, true, 20500, 100));
        state.target = 21100;
        state.windAlignment = state.followTarget = state.landing = true;
        state.recovering = NAV_VTOL_HEADING_RECOVERY_ALIGN;
        state.yawFailure.stableSinceMs = 100;
        navVtolHeadingUpdateOwnership(&state, next, true, true, false, false, false);
        ASSERT_EQ(state.owner, NAV_VTOL_MIXERAT_MODE_NONE);
        ASSERT_TRUE(navVtolHeadingStartMcRth(&state, true, true, 7000, 900));
        EXPECT_EQ(state.command, 7000);
        EXPECT_EQ(state.target, 7000);
        EXPECT_EQ(state.lastUpdateMs, 900u);
        EXPECT_FALSE(state.windAlignment);
        EXPECT_FALSE(state.followTarget);
        EXPECT_FALSE(state.landing);
        EXPECT_EQ(state.recovering, NAV_VTOL_HEADING_RECOVERY_NONE);
        EXPECT_EQ(state.yawFailure.stableSinceMs, 0u);
        EXPECT_EQ(state.yawFailure.elapsedMs, 0u);
    }
}

TEST(VtolPostSwitchHeading, McRthInternalReinitializationDoesNotRecaptureHeading)
{
    navVtolHeadingState_t state = {};
    ASSERT_TRUE(navVtolHeadingStartMcRth(&state, true, true, 20500, 100));
    state.target = 21100;
    state.windAlignment = state.landing = true;
    state.recovering = NAV_VTOL_HEADING_RECOVERY_HOLD;
    navVtolHeadingUpdateOwnership(&state, NAV_VTOL_MIXERAT_MODE_RTH, true, true, false, false, false);
    EXPECT_FALSE(navVtolHeadingStartMcRth(&state, true, true, 9000, 500));
    EXPECT_EQ(state.command, 20500);
    EXPECT_EQ(state.target, 21100);
    EXPECT_EQ(state.lastUpdateMs, 100u);
    EXPECT_TRUE(state.windAlignment);
    EXPECT_TRUE(state.landing);
    EXPECT_EQ(state.recovering, NAV_VTOL_HEADING_RECOVERY_HOLD);
}

TEST(VtolPostSwitchHeading, McRthHomeAndSafehomeUseSameRetainedHeadingThroughLanding)
{
    navVtolHeadingState_t state = {};
    ASSERT_TRUE(navVtolHeadingStartMcRth(&state, true, true, 20500, 100));
    for (bool landing : {false, true}) {
        navVtolHeadingUpdateOwnership(&state, NAV_VTOL_MIXERAT_MODE_RTH, true, true, false, false, landing);
        const bool active = navVtolHeadingRetained(state.owner, NAV_VTOL_MIXERAT_MODE_RTH, true, true, false, false);
        for (int32_t homeHeading : {0, 12000, 35900}) {
            EXPECT_EQ(navVtolHeadingSelect(&state, active, homeHeading), 20500);
        }
    }
    // Leaving RTH immediately restores the normal heading command, even when it is north.
    navVtolHeadingUpdateOwnership(&state, NAV_VTOL_MIXERAT_MODE_NONE, true, true, false, false, false);
    const bool active = navVtolHeadingRetained(state.owner, NAV_VTOL_MIXERAT_MODE_RTH, true, true, false, false);
    for (int32_t homeHeading : {0, 12000, 35900}) {
        EXPECT_EQ(navVtolHeadingSelect(&state, active, homeHeading), homeHeading);
    }
}

TEST(VtolPostSwitchHeading, OrdinaryMcRthKeepsStoredHomeHeading)
{
    navVtolHeadingState_t state = {};
    ASSERT_FALSE(navVtolHeadingStartMcRth(&state, true,
        vtolMcProtectionDetectVtolMcMode(true, true, false), 20500, 100));
    for (bool landing : {false, true}) {
        navVtolHeadingUpdateOwnership(&state, NAV_VTOL_MIXERAT_MODE_RTH, true, true, false, false, landing);
        const bool active = navVtolHeadingRetained(state.owner, NAV_VTOL_MIXERAT_MODE_RTH, true, true, false, false);
        for (int32_t homeHeading : {0, 12000, 35900}) {
            EXPECT_EQ(navVtolHeadingSelect(&state, active, homeHeading), homeHeading);
        }
    }
}

TEST(VtolPostSwitchHeading, McRthPilotYawIsRetainedButDisarmAndTransitionReleaseIt)
{
    for (int exit = 0; exit < 3; exit++) {
        navVtolHeadingState_t state = {};
        ASSERT_TRUE(navVtolHeadingStartMcRth(&state, true, true, 20500, 100));
        navVtolHeadingPilotOverride(&state, 9000);
        EXPECT_EQ(navVtolHeadingSelect(&state, true, 0), 9000);
        navVtolHeadingUpdateOwnership(&state, NAV_VTOL_MIXERAT_MODE_RTH,
            exit != 0, exit != 1, exit == 2, false, false);
        EXPECT_EQ(state.owner, NAV_VTOL_MIXERAT_MODE_NONE);
        EXPECT_FALSE(navVtolHeadingRetained(state.owner, NAV_VTOL_MIXERAT_MODE_RTH, true, true, false, false));
        ASSERT_TRUE(navVtolHeadingStartMcRth(&state, true, true, 27000, 900));
        EXPECT_EQ(state.command, 27000);
    }
}

TEST(VtolPostSwitchHeading, UsesEstimatorValidityWithoutASecondAgeLimit)
{
    EXPECT_TRUE(navVtolWindHeadingUsable(true, 100, 0));
    EXPECT_TRUE(navVtolWindHeadingUsable(true, -500, 0));
    EXPECT_FALSE(navVtolWindHeadingUsable(false, 500, 0));
    EXPECT_FALSE(navVtolWindHeadingUsable(true, 20, 20));
    EXPECT_FALSE(navVtolWindHeadingUsable(true, NAN, 200));
    EXPECT_FALSE(navVtolWindHeadingUsable(true, 200, INFINITY));
    EXPECT_FALSE(navVtolWindHeadingUsable(true, std::numeric_limits<float>::max(), 200));
}

TEST(VtolPostSwitchHeading, MarkerHandoffCannotStealCaptureOrCreateHeadingOwnership)
{
    navVtolHeadingState_t state = {};
    EXPECT_FALSE(navVtolHeadingAcceptMarker(&state, false, false, 9000));
    EXPECT_EQ(state.owner, NAV_VTOL_MIXERAT_MODE_NONE);
    ASSERT_TRUE(navVtolHeadingStartMcRth(&state, true, true, 20500, 100));
    state.target = 21100;
    state.windAlignment = true;
    EXPECT_FALSE(navVtolHeadingAcceptMarker(&state, true, true, 9000));
    EXPECT_EQ(state.command, 20500);
    EXPECT_EQ(state.target, 21100);
    EXPECT_TRUE(state.windAlignment);
    ASSERT_TRUE(navVtolHeadingAcceptMarker(&state, true, false, 0)); // A real north-facing marker is valid.
    EXPECT_EQ(state.command, 0);
    EXPECT_EQ(state.target, 0);
    EXPECT_FALSE(state.windAlignment);
    navVtolHeadingUpdateOwnership(&state, NAV_VTOL_MIXERAT_MODE_NONE, true, true, false, false, false);
    ASSERT_TRUE(navVtolHeadingStartMcRth(&state, true, true, 27000, 900));
    EXPECT_EQ(state.command, 27000); // Neither wind nor marker heading resurrects after mode exit.
}

TEST(VtolPostSwitchHeading, RecoveryDoesNotTurnInsideRadiusOrDuringLanding)
{
    EXPECT_FALSE(navVtolHeadingRecoveryAllowed(true, false, false, true, 99, 100));
    EXPECT_FALSE(navVtolHeadingRecoveryAllowed(true, false, false, true, 100, 100));
    EXPECT_TRUE(navVtolHeadingRecoveryAllowed(true, false, false, true, 101, 100));
    // Final landing stays locked even if position subsequently drifts outside the radius.
    EXPECT_FALSE(navVtolHeadingRecoveryAllowed(true, false, true, true, 10000, 100));
    EXPECT_FALSE(navVtolHeadingRecoveryAllowed(true, true, false, true, 10000, 100));
    EXPECT_FALSE(navVtolHeadingRecoveryAllowed(false, false, false, true, 10000, 100));
    EXPECT_FALSE(navVtolHeadingRecoveryAllowed(true, false, false, false, 10000, 100));
}

TEST(VtolPostSwitchHeading, NormalFlightAndDisabledProtectionDoNotSelectFallback)
{
    EXPECT_FALSE(navVtolHeadingRecoveryRequired(true, true, false, false, false, 18000));
    EXPECT_FALSE(navVtolHeadingRecoveryRequired(true, false, true, true, false, 18000));
    EXPECT_TRUE(navVtolHeadingRecoveryRequired(true, true, true, false, false, 18000));
    EXPECT_TRUE(navVtolHeadingRecoveryRequired(true, true, false, true, false, -18000));
    EXPECT_FALSE(navVtolHeadingRecoveryRequired(true, true, true, true, false, 1500));
    EXPECT_FALSE(navVtolHeadingRecoveryRequired(true, true, true, true, false, -1500));
    EXPECT_FALSE(navVtolHeadingRecoveryRequired(false, true, true, true, true, 18000));
}

TEST(VtolPostSwitchHeading, SelectedFallbackAlignsToNextLegWithoutRequiringAnotherFailure)
{
    EXPECT_TRUE(navVtolHeadingRecoveryRequired(true, true, false, false, true, 9000));
    EXPECT_FALSE(navVtolHeadingRecoveryRequired(true, true, false, false, true, 1000));
    // Arrival/landing inhibition wins even after route-following was selected.
    EXPECT_FALSE(navVtolHeadingRecoveryRequired(false, true, true, true, true, 9000));
}

TEST(VtolPostSwitchHeading, BriefYawErrorDoesNotSelectFallback)
{
    vtolMcProtectionSettleState_t failure = {};
    const uint16_t confirmation = vtolMcProtectionSettleTimeMs(true);
    EXPECT_FALSE(vtolMcProtectionUpdateSettleState(&failure, true, confirmation, 100));
    EXPECT_FALSE(vtolMcProtectionUpdateSettleState(&failure, true, confirmation, 100 + confirmation - 1));
    EXPECT_FALSE(vtolMcProtectionUpdateSettleState(&failure, false, confirmation, 100 + confirmation));
    EXPECT_FALSE(vtolMcProtectionUpdateSettleState(&failure, true, confirmation, 2000));
    EXPECT_TRUE(vtolMcProtectionUpdateSettleState(&failure, true, confirmation, 2000 + confirmation));
}

TEST(VtolPostSwitchHeading, ScopeIsOneOwnedMcNavigationProcedure)
{
    for (auto owner : {NAV_VTOL_MIXERAT_MODE_RTH, NAV_VTOL_MIXERAT_MODE_WAYPOINT, NAV_VTOL_MIXERAT_MODE_LAND}) {
        EXPECT_TRUE(navVtolHeadingRetained(owner, owner, true, true, false, false));
        EXPECT_FALSE(navVtolHeadingRetained(owner, owner, false, true, false, false));
        EXPECT_FALSE(navVtolHeadingRetained(owner, owner, true, false, false, false));
        EXPECT_FALSE(navVtolHeadingRetained(owner, owner, true, true, true, false));
        EXPECT_FALSE(navVtolHeadingRetained(owner, owner, true, true, false, true));
        for (auto next : {NAV_VTOL_MIXERAT_MODE_NONE, NAV_VTOL_MIXERAT_MODE_RTH, NAV_VTOL_MIXERAT_MODE_WAYPOINT, NAV_VTOL_MIXERAT_MODE_LAND}) {
            EXPECT_EQ(navVtolHeadingRetained(owner, next, true, true, false, false), owner == next);
        }
    }
    // MC-only missions and manually selected MC have no captured-heading owner.
    EXPECT_FALSE(navVtolHeadingRetained(NAV_VTOL_MIXERAT_MODE_NONE,
        NAV_VTOL_MIXERAT_MODE_WAYPOINT, true, true, false, false));
}

TEST(VtolPostSwitchHeading, OwnershipChangesClearAllRecoveryState)
{
    const auto makeState = [] {
        navVtolHeadingState_t state = {};
        state.owner = NAV_VTOL_MIXERAT_MODE_WAYPOINT;
        state.command = 12000;
        state.target = 9000;
        state.lastUpdateMs = 100;
        state.windAlignment = state.followTarget = state.landing = true;
        state.recovering = NAV_VTOL_HEADING_RECOVERY_ALIGN;
        state.yawFailure.stableSinceMs = 99;
        return state;
    };
    for (auto next : {NAV_VTOL_MIXERAT_MODE_NONE, NAV_VTOL_MIXERAT_MODE_RTH,
            NAV_VTOL_MIXERAT_MODE_LAND, NAV_VTOL_MIXERAT_MODE_POSHOLD, NAV_VTOL_MIXERAT_MODE_EMERGENCY_LANDING}) {
        auto state = makeState();
        navVtolHeadingUpdateOwnership(&state, next, true, true, false, false, false);
        EXPECT_EQ(state.owner, NAV_VTOL_MIXERAT_MODE_NONE);
        EXPECT_FALSE(state.recovering);
        EXPECT_FALSE(state.followTarget);
        EXPECT_FALSE(state.landing);
        EXPECT_FALSE(state.windAlignment);
        EXPECT_EQ(state.target, 0);
        EXPECT_EQ(state.yawFailure.stableSinceMs, 0u);
        // Returning to the original mode cannot resurrect the old heading.
        navVtolHeadingUpdateOwnership(&state, NAV_VTOL_MIXERAT_MODE_WAYPOINT, true, true, false, false, false);
        EXPECT_EQ(state.owner, NAV_VTOL_MIXERAT_MODE_NONE);
    }
    for (int reason = 0; reason < 4; reason++) {
        auto state = makeState();
        navVtolHeadingUpdateOwnership(&state, state.owner, reason != 0, reason != 1, reason == 2, reason == 3, false);
        EXPECT_EQ(state.owner, NAV_VTOL_MIXERAT_MODE_NONE); // disarm, FW, new transition, SET_HEAD/POI
        EXPECT_FALSE(state.recovering);
    }
}

TEST(VtolPostSwitchHeading, WaypointAdvanceAndHeldModeDoNotClearHeading)
{
    navVtolHeadingState_t state = {};
    state.owner = NAV_VTOL_MIXERAT_MODE_WAYPOINT;
    state.command = state.target = 21000;
    state.followTarget = true;
    for (int waypoint = 0; waypoint < 10; waypoint++) {
        navVtolHeadingUpdateOwnership(&state, state.owner, true, true, false, false, false);
        EXPECT_EQ(state.command, 21000);
        EXPECT_TRUE(state.followTarget);
    }
    navVtolHeadingUpdateOwnership(&state, state.owner, true, true, false, false, true);
    EXPECT_TRUE(state.landing);
    navVtolHeadingUpdateOwnership(&state, state.owner, true, true, false, false, false);
    EXPECT_TRUE(state.landing);
    EXPECT_FALSE(navVtolHeadingRecoveryAllowed(true, false, state.landing, true, 10000, 100));
}

TEST(VtolPostSwitchHeading, RthFailsafeKeepsOwnerButMissionToRthDoesNot)
{
    navVtolHeadingState_t state = {};
    state.owner = NAV_VTOL_MIXERAT_MODE_RTH;
    state.command = state.target = 20500;
    navVtolHeadingUpdateOwnership(&state, NAV_VTOL_MIXERAT_MODE_RTH, true, true, false, false, false);
    EXPECT_EQ(state.command, 20500);
    state.owner = NAV_VTOL_MIXERAT_MODE_WAYPOINT;
    navVtolHeadingUpdateOwnership(&state, NAV_VTOL_MIXERAT_MODE_RTH, true, true, false, false, false);
    EXPECT_EQ(state.owner, NAV_VTOL_MIXERAT_MODE_NONE);
}

TEST(VtolPostSwitchHeading, PilotYawCancelsAutomaticTargetWithoutReopeningLanding)
{
    navVtolHeadingState_t state = {};
    state.owner = NAV_VTOL_MIXERAT_MODE_RTH;
    state.command = 5000;
    state.target = 21000;
    state.windAlignment = state.followTarget = state.landing = true;
    state.yawFailure.stableSinceMs = 100;
    navVtolHeadingPilotOverride(&state, 35900);
    EXPECT_EQ(state.command, 35900);
    EXPECT_EQ(state.target, 35900);
    EXPECT_EQ(state.owner, NAV_VTOL_MIXERAT_MODE_RTH);
    EXPECT_TRUE(state.landing);
    EXPECT_FALSE(state.windAlignment);
    EXPECT_FALSE(state.followTarget);
    EXPECT_EQ(state.yawFailure.stableSinceMs, 0u);
    navVtolHeadingUpdateOwnership(&state, state.owner, true, true, false, false, false);
    EXPECT_EQ(state.target, 35900); // releasing the stick cannot restore the old wind target
}

TEST(VtolPostSwitchHeading, ExplicitMissionHeadingKeepsBrakingHeadingAtCaptureHandoff)
{
    for (bool landing : {false, true}) {
        navVtolHeadingState_t state = {};
        // startPostSwitchCapture deliberately gives explicit SET_HEAD/POI no wind owner.
        state.command = state.target = 23700;
        navVtolHeadingCaptureHandoff(&state, NAV_VTOL_MIXERAT_MODE_WAYPOINT,
            true, true, true, landing);
        EXPECT_EQ(state.owner, NAV_VTOL_MIXERAT_MODE_NONE);
        EXPECT_EQ(state.command, 23700);
        EXPECT_EQ(state.target, 23700);
        EXPECT_FALSE(state.windAlignment);
        EXPECT_FALSE(state.followTarget);
        // Once braking is finished, normal mission heading control resumes.
        navVtolHeadingUpdateOwnership(&state, NAV_VTOL_MIXERAT_MODE_WAYPOINT,
            true, true, false, true, landing);
        EXPECT_EQ(state.owner, NAV_VTOL_MIXERAT_MODE_NONE);
    }
}

TEST(VtolPostSwitchHeading, CaptureHandoffDoesNotRestoreHeadingAfterAbortOrOwnerChange)
{
    for (int reason = 0; reason < 3; reason++) {
        navVtolHeadingState_t state = {};
        state.owner = NAV_VTOL_MIXERAT_MODE_WAYPOINT;
        state.command = 23700;
        state.target = 20000;
        state.windAlignment = true;
        navVtolHeadingCaptureHandoff(&state,
            reason == 2 ? NAV_VTOL_MIXERAT_MODE_RTH : NAV_VTOL_MIXERAT_MODE_WAYPOINT,
            reason != 0, reason != 1, false, false);
        EXPECT_EQ(state.owner, NAV_VTOL_MIXERAT_MODE_NONE);
        EXPECT_EQ(state.command, 0);
        EXPECT_FALSE(state.windAlignment);
    }
}

TEST(VtolPostSwitchHeading, SuccessfulCaptureHandoffPreservesFrozenWindDecision)
{
    navVtolHeadingState_t state = {};
    state.owner = NAV_VTOL_MIXERAT_MODE_RTH;
    state.command = 23700;
    state.target = 20500;
    state.windAlignment = true;
    navVtolHeadingCaptureHandoff(&state, state.owner, true, true, false, false);
    EXPECT_EQ(state.command, 23700);
    EXPECT_EQ(state.target, 20500);
    EXPECT_TRUE(state.windAlignment);
}

TEST(VtolPostSwitchHeading, PilotCancelsRecoveryTurnButCannotBypassSettling)
{
    navVtolHeadingState_t state = {};
    state.owner = NAV_VTOL_MIXERAT_MODE_RTH;
    state.command = 5000;
    state.target = 9000;
    state.recovering = NAV_VTOL_HEADING_RECOVERY_ALIGN;
    state.followTarget = true;
    navVtolHeadingPilotOverride(&state, 4700);
    EXPECT_EQ(state.recovering, NAV_VTOL_HEADING_RECOVERY_HOLD);
    EXPECT_FALSE(state.followTarget);
    EXPECT_EQ(state.target, 4700);
    navVtolHeadingUpdateOwnership(&state, state.owner, true, true, false, false, false);
    EXPECT_EQ(state.recovering, NAV_VTOL_HEADING_RECOVERY_HOLD);
    EXPECT_EQ(state.target, 4700);
    // A real mode exit is different: it releases the entire recovery immediately.
    navVtolHeadingUpdateOwnership(&state, NAV_VTOL_MIXERAT_MODE_POSHOLD, true, true, false, false, false);
    EXPECT_EQ(state.recovering, NAV_VTOL_HEADING_RECOVERY_NONE);
}

TEST(VtolPostSwitchHeading, AttitudeRecoveryDoesNotAccumulateYawErrorOrForgetTarget)
{
    navVtolHeadingState_t state = {};
    state.owner = NAV_VTOL_MIXERAT_MODE_RTH;
    state.command = 5000;
    state.target = 9000;
    state.recovering = NAV_VTOL_HEADING_RECOVERY_ALIGN;
    for (int32_t yaw : {4900, 4600, 4000, 2000, 35900}) {
        navVtolHeadingPauseForAttitudeRecovery(&state, yaw);
        EXPECT_EQ(state.command, yaw);
        EXPECT_EQ(state.target, 9000);
        EXPECT_EQ(state.recovering, NAV_VTOL_HEADING_RECOVERY_ALIGN);
    }
    // Resuming after stabilization starts from the actual heading, not the old command.
    EXPECT_EQ(navVtolHeadingStep(state.command, state.target, 35900, 100, 90), 50);
}

TEST(VtolPostSwitchHeading, TakesShortestTurnAcrossNorth)
{
    EXPECT_EQ(navVtolHeadingStep(35900, 100, 35900, 100, 60), 50);
    EXPECT_EQ(navVtolHeadingStep(100, 35900, 100, 100, 60), 35950);
    EXPECT_EQ(navVtolHeadingStep(50, 100, 50, 100, 60), 100);
    EXPECT_EQ(navVtolHeadingStep(0, 18000, 0, 100, 60), 35850);
}

TEST(VtolPostSwitchHeading, BoundsTimeStepAndHonorsLowerConfiguredRate)
{
    EXPECT_EQ(navVtolHeadingStep(0, 9000, 0, 10, 60), 15);
    EXPECT_EQ(navVtolHeadingStep(0, 9000, 0, 100, 5), 50);
    EXPECT_EQ(navVtolHeadingStep(0, 9000, 0, 10000, 60), 150);
    EXPECT_EQ(navVtolHeadingStep(0, 9000, 0, 0, 60), 0);
    EXPECT_EQ(navVtolHeadingStep(0, 9000, 0, 100, 0), 0);
}

TEST(VtolPostSwitchHeading, DoesNotBuildHeadingErrorWhileYawCannotFollow)
{
    int32_t command = 0;
    for (int i = 0; i < 1000; i++) {
        command = navVtolHeadingStep(command, 9000, 0, 10, 60);
        EXPECT_LE(abs(navVtolHeadingError(command, 0)), NAV_VTOL_WIND_HEADING_MAX_LEAD_CD);
    }
    EXPECT_EQ(command, 1500);
    EXPECT_EQ(navVtolHeadingStep(command, 9000, 1000, 100, 60), 1650);
}

TEST(VtolPostSwitchHeading, ReachesAndHoldsOneFrozenTarget)
{
    int32_t command = 35000;
    for (int i = 0; i < 2000; i++) {
        command = navVtolHeadingStep(command, 13000, command, 10, 60);
    }
    EXPECT_EQ(command, 13000);
    EXPECT_EQ(navVtolHeadingStep(command, 13000, 13000, 100, 60), 13000);
}
