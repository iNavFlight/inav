#include <gtest/gtest.h>

extern "C" {
#include "navigation/navigation_vtol_mission_logic.h"
}

TEST(NavigationVtolMissionLogicTest, ProfileChangeWaypointsCannotBeCutByFwTurnAnticipation)
{
    // USER selection is a target platform, regardless of the mixer profile numbering.
    for (unsigned bit = 0; bit < 16; bit++) {
        const uint16_t mask = uint16_t(1U << bit);
        EXPECT_FALSE(navMissionWaypointAllowsTurnAnticipation(mask, 0, true));
        EXPECT_FALSE(navMissionWaypointAllowsTurnAnticipation(mask, mask, false));
        EXPECT_TRUE(navMissionWaypointAllowsTurnAnticipation(mask, mask, true));
        EXPECT_TRUE(navMissionWaypointAllowsTurnAnticipation(mask, 0, false));
        EXPECT_FALSE(navMissionWaypointAllowsTurnAnticipation(mask, uint16_t(~mask), true));
        EXPECT_TRUE(navMissionWaypointAllowsTurnAnticipation(mask, UINT16_MAX, true));
    }
    EXPECT_TRUE(navMissionWaypointAllowsTurnAnticipation(0, 0, true));
    EXPECT_TRUE(navMissionWaypointAllowsTurnAnticipation(0, UINT16_MAX, false));
}

TEST(NavigationVtolMissionLogicTest, RthLandingSelectionSurvivesInternalStatesAndTransition)
{
    EXPECT_TRUE(navVtolRthLandingMcSelectionRetained(true, true, true, NAV_VTOL_MIXERAT_MODE_NONE));
    EXPECT_TRUE(navVtolRthLandingMcSelectionRetained(true, true, false, NAV_VTOL_MIXERAT_MODE_RTH));
    EXPECT_FALSE(navVtolRthLandingMcSelectionRetained(false, true, true, NAV_VTOL_MIXERAT_MODE_NONE));
}

TEST(NavigationVtolMissionLogicTest, RthLandingSelectionClearsOnModeExitAndCannotLeakIntoNewRth)
{
    for (const auto nextOwner : {NAV_VTOL_MIXERAT_MODE_NONE, NAV_VTOL_MIXERAT_MODE_POSHOLD,
            NAV_VTOL_MIXERAT_MODE_WAYPOINT, NAV_VTOL_MIXERAT_MODE_LAND,
            NAV_VTOL_MIXERAT_MODE_EMERGENCY_LANDING}) {
        bool selected = navVtolRthLandingMcSelectionRetained(true, true, false, nextOwner);
        EXPECT_FALSE(selected);
        selected = navVtolRthLandingMcSelectionRetained(selected, true, false, NAV_VTOL_MIXERAT_MODE_WAYPOINT);
        EXPECT_FALSE(selected);
        EXPECT_FALSE(navVtolRthLandingMcSelectionRetained(selected, true, true, NAV_VTOL_MIXERAT_MODE_NONE));
    }
}

TEST(NavigationVtolMissionLogicTest, DisarmClearsRthLandingSelectionEvenBeforeNavStateChanges)
{
    EXPECT_FALSE(navVtolRthLandingMcSelectionRetained(true, false, true, NAV_VTOL_MIXERAT_MODE_NONE));
    EXPECT_FALSE(navVtolRthLandingMcSelectionRetained(true, false, false, NAV_VTOL_MIXERAT_MODE_RTH));
}

TEST(NavigationVtolMissionLogicTest, NormalRthLandingDoesNotBlockMissionFwButSafetyProtectionStillDoes)
{
    EXPECT_FALSE(navVtolAutomaticFwTransitionAllowed(false, true, NAV_VTOL_MIXERAT_MODE_RTH));
    EXPECT_TRUE(navVtolAutomaticFwTransitionAllowed(false, true, NAV_VTOL_MIXERAT_MODE_WAYPOINT));

    const bool selectedAfterPoshold = navVtolRthLandingMcSelectionRetained(
        true, true, false, NAV_VTOL_MIXERAT_MODE_NONE);
    for (const auto mode : {NAV_VTOL_MIXERAT_MODE_RTH, NAV_VTOL_MIXERAT_MODE_WAYPOINT}) {
        EXPECT_TRUE(navVtolAutomaticFwTransitionAllowed(false, selectedAfterPoshold, mode));
        // Neither a mode exit nor a simultaneous normal RTH landing selection
        // may undo the independent low-speed safety decision.
        EXPECT_FALSE(navVtolAutomaticFwTransitionAllowed(true, selectedAfterPoshold, mode));
        EXPECT_FALSE(navVtolAutomaticFwTransitionAllowed(true, true, mode));
    }
}

TEST(NavigationVtolMissionLogicTest, FailedDepartureCannotStartAnUnboundedRthRetryLoop)
{
    for (bool forced : {false, true}) {
        EXPECT_EQ(navVtolFinishRthInMc(true, forced, false, true), forced);
        EXPECT_FALSE(navVtolFinishRthInMc(false, forced, false, true));
        EXPECT_FALSE(navVtolFinishRthInMc(true, forced, true, false));
        for (bool fromRth : {false, true}) {
            bool selected = navVtolFinishRthInMc(fromRth, forced, true, true);
            for (int i = 0; i < 10; i++) {
                selected = navVtolRthLandingMcSelectionRetained(selected, true, true, NAV_VTOL_MIXERAT_MODE_NONE);
                EXPECT_FALSE(navVtolAutomaticFwTransitionAllowed(false, selected, NAV_VTOL_MIXERAT_MODE_RTH));
            }
            selected = navVtolRthLandingMcSelectionRetained(selected, true, false, NAV_VTOL_MIXERAT_MODE_POSHOLD);
            EXPECT_TRUE(navVtolAutomaticFwTransitionAllowed(false, selected, NAV_VTOL_MIXERAT_MODE_RTH));
        }
    }
}

TEST(NavigationVtolMissionLogicTest, RthProcedureKeepsContextDuringTransitionAndRetry)
{
    EXPECT_TRUE(navVtolRthProcedureActive(true, NAV_VTOL_MIXERAT_MODE_NONE));
    EXPECT_TRUE(navVtolRthProcedureActive(false, NAV_VTOL_MIXERAT_MODE_RTH));

    // Retry may have no active mixer transition. RTH context (SafeHome,
    // altitude plan and selector ownership) must nevertheless remain intact.
    EXPECT_FALSE(navVtolMixerATModeRequestIsOwned(
        false, NAV_VTOL_MIXERAT_MODE_RTH, NAV_VTOL_MIXERAT_MODE_RTH));
    EXPECT_TRUE(navVtolRthProcedureActive(false, NAV_VTOL_MIXERAT_MODE_RTH));
}

TEST(NavigationVtolMissionLogicTest, NonRthTransitionDoesNotAcquireRthContext)
{
    for (const auto owner : {NAV_VTOL_MIXERAT_MODE_NONE, NAV_VTOL_MIXERAT_MODE_WAYPOINT,
            NAV_VTOL_MIXERAT_MODE_LAND, NAV_VTOL_MIXERAT_MODE_POSHOLD,
            NAV_VTOL_MIXERAT_MODE_EMERGENCY_LANDING}) {
        EXPECT_FALSE(navVtolRthProcedureActive(false, owner));
    }
}

TEST(NavigationVtolMissionLogicTest, HomeResetRemainsBlockedThroughoutNavigationOwnedTransitions)
{
    for (const auto owner : {NAV_VTOL_MIXERAT_MODE_RTH, NAV_VTOL_MIXERAT_MODE_WAYPOINT,
            NAV_VTOL_MIXERAT_MODE_LAND}) {
        EXPECT_TRUE(navVtolTransitionBlocksHomeReset(owner));
    }
    // No stale pending state may block manual flight after NAV ownership ends.
    EXPECT_FALSE(navVtolTransitionBlocksHomeReset(NAV_VTOL_MIXERAT_MODE_NONE));
    EXPECT_FALSE(navVtolTransitionBlocksHomeReset(NAV_VTOL_MIXERAT_MODE_POSHOLD));
    EXPECT_FALSE(navVtolTransitionBlocksHomeReset(NAV_VTOL_MIXERAT_MODE_EMERGENCY_LANDING));
}

TEST(NavigationVtolMissionLogicTest, DeparturesKeepPositionGracePeriodButAbortOnSensorFailure)
{
    for (const auto owner : {NAV_VTOL_MIXERAT_MODE_RTH, NAV_VTOL_MIXERAT_MODE_WAYPOINT}) {
        EXPECT_FALSE(navVtolTransitionHasSensorFailure(owner, true, true, true, false));
        EXPECT_TRUE(navVtolTransitionHasSensorFailure(owner, true, true, true, true));
        EXPECT_TRUE(navVtolTransitionHasSensorFailure(owner, true, false, true, false));
        EXPECT_TRUE(navVtolTransitionHasSensorFailure(owner, true, true, false, false));
    }
    // Preserve the existing RTH checks during an inbound transition.
    EXPECT_TRUE(navVtolTransitionHasSensorFailure(NAV_VTOL_MIXERAT_MODE_RTH, false, true, true, true));
    EXPECT_TRUE(navVtolTransitionHasSensorFailure(NAV_VTOL_MIXERAT_MODE_RTH, false, false, true, false));
    for (const auto owner : {NAV_VTOL_MIXERAT_MODE_NONE, NAV_VTOL_MIXERAT_MODE_WAYPOINT,
            NAV_VTOL_MIXERAT_MODE_LAND}) {
        EXPECT_FALSE(navVtolTransitionHasSensorFailure(owner, false, false, false, true));
    }
}

TEST(NavigationVtolMissionLogicTest, RthTransitionContextIsReleasedOnExitAndRestoredOnlyByNewRth)
{
    const navVtolMixerATMode_e owners[] = {
        NAV_VTOL_MIXERAT_MODE_RTH, NAV_VTOL_MIXERAT_MODE_NONE,
        NAV_VTOL_MIXERAT_MODE_WAYPOINT, NAV_VTOL_MIXERAT_MODE_RTH,
    };
    const bool expectedRth[] = {true, false, false, true};
    const bool expectedHomeResetBlock[] = {true, false, true, true};
    for (unsigned i = 0; i < 4; i++) {
        EXPECT_EQ(expectedRth[i], navVtolRthProcedureActive(false, owners[i]));
        EXPECT_EQ(expectedHomeResetBlock[i], navVtolTransitionBlocksHomeReset(owners[i]));
    }
}

TEST(NavigationVtolMissionLogicTest, ReadyWhenAllPreconditionsAreMet)
{
    EXPECT_EQ(NAV_MISSION_VTOL_PRECONDITION_READY,
        navMissionVtolTransitionPreconditionDisposition(
            true,
            false,
            false,
            true,
            true,
            true,
            true,
            false));
}

TEST(NavigationVtolMissionLogicTest, TemporaryRuntimeConditionsWait)
{
    EXPECT_EQ(NAV_MISSION_VTOL_PRECONDITION_WAIT,
        navMissionVtolTransitionPreconditionDisposition(
            true,
            false,
            true,
            true,
            true,
            true,
            true,
            false));

    EXPECT_EQ(NAV_MISSION_VTOL_PRECONDITION_WAIT,
        navMissionVtolTransitionPreconditionDisposition(
            true,
            false,
            false,
            false,
            true,
            true,
            true,
            false));

    EXPECT_EQ(NAV_MISSION_VTOL_PRECONDITION_WAIT,
        navMissionVtolTransitionPreconditionDisposition(
            true,
            false,
            false,
            true,
            false,
            true,
            true,
            false));

    EXPECT_EQ(NAV_MISSION_VTOL_PRECONDITION_WAIT,
        navMissionVtolTransitionPreconditionDisposition(
            true,
            false,
            false,
            true,
            true,
            true,
            true,
            true));
}

TEST(NavigationVtolMissionLogicTest, HardSafetyAndConfigurationProblemsReject)
{
    EXPECT_EQ(NAV_MISSION_VTOL_PRECONDITION_REJECT,
        navMissionVtolTransitionPreconditionDisposition(
            false,
            false,
            false,
            true,
            true,
            true,
            true,
            false));

    EXPECT_EQ(NAV_MISSION_VTOL_PRECONDITION_REJECT,
        navMissionVtolTransitionPreconditionDisposition(
            true,
            true,
            false,
            true,
            true,
            true,
            true,
            false));

    EXPECT_EQ(NAV_MISSION_VTOL_PRECONDITION_REJECT,
        navMissionVtolTransitionPreconditionDisposition(
            true,
            false,
            false,
            true,
            true,
            false,
            true,
            false));

    EXPECT_EQ(NAV_MISSION_VTOL_PRECONDITION_REJECT,
        navMissionVtolTransitionPreconditionDisposition(
            true,
            false,
            false,
            true,
            true,
            true,
            false,
            false));
}

TEST(NavigationVtolMissionLogicTest, StartValidationRejectsBadTargetProfile)
{
    EXPECT_EQ(NAV_MISSION_VTOL_START_VALIDATION_REJECT,
        navMissionVtolTransitionStartValidation(
            false,
            true));
}

TEST(NavigationVtolMissionLogicTest, StartValidationUsesFailActionWhenRequestCannotStart)
{
    EXPECT_EQ(NAV_MISSION_VTOL_START_VALIDATION_FAIL_ACTION,
        navMissionVtolTransitionStartValidation(
            true,
            false));
}

TEST(NavigationVtolMissionLogicTest, StartValidationAllowsValidTransitionStart)
{
    EXPECT_EQ(NAV_MISSION_VTOL_START_VALIDATION_READY,
        navMissionVtolTransitionStartValidation(
            true,
            true));
}

TEST(NavigationVtolMissionLogicTest, SuccessfulMissionToFixedWingAdvancesAcceptedPlainWaypoint)
{
    const bool acceptedForAdvance = navMissionTransitionWaypointAcceptedForAdvance(
        true,
        true,
        100,
        12000.0f,
        12000.0f);

    EXPECT_TRUE(navMissionShouldAdvanceWaypointAfterTransition(
        acceptedForAdvance,
        true));
}

TEST(NavigationVtolMissionLogicTest, SuccessfulMissionToMultirotorAdvancesAcceptedPlainWaypoint)
{
    const bool acceptedForAdvance = navMissionTransitionWaypointAcceptedForAdvance(
        true,
        true,
        100,
        12000.0f,
        12000.0f);

    EXPECT_TRUE(navMissionShouldAdvanceWaypointAfterTransition(
        acceptedForAdvance,
        true));
}

TEST(NavigationVtolMissionLogicTest, AcceptedWaypointAdvancesDespiteAltitudeLossDuringTransition)
{
    const bool acceptedForAdvance = navMissionTransitionWaypointAcceptedForAdvance(
        true,
        true,
        100,
        12000.0f,
        12000.0f);

    EXPECT_TRUE(navMissionShouldAdvanceWaypointAfterTransition(
        acceptedForAdvance,
        true));
}

TEST(NavigationVtolMissionLogicTest, MissionTransitionStartedBelowEnforcedAltitudeDoesNotLatchWaypoint)
{
    const bool acceptedForAdvance = navMissionTransitionWaypointAcceptedForAdvance(
        true,
        true,
        100,
        11899.0f,
        12000.0f);

    EXPECT_FALSE(acceptedForAdvance);
    EXPECT_FALSE(navMissionShouldAdvanceWaypointAfterTransition(
        acceptedForAdvance,
        true));
}

TEST(NavigationVtolMissionLogicTest, MissionTransitionKeepsLegacyAdvanceWhenAltitudeEnforcementIsDisabled)
{
    const bool acceptedForAdvance = navMissionTransitionWaypointAcceptedForAdvance(
        true,
        true,
        0,
        11000.0f,
        12000.0f);

    EXPECT_TRUE(navMissionShouldAdvanceWaypointAfterTransition(
        acceptedForAdvance,
        true));
}

TEST(NavigationVtolMissionLogicTest, MissionTransitionDoesNotAdvanceHoldWaypointOrAbort)
{
    const bool holdWaypointAccepted = navMissionTransitionWaypointAcceptedForAdvance(
        true,
        false,
        100,
        12000.0f,
        12000.0f);

    EXPECT_FALSE(navMissionShouldAdvanceWaypointAfterTransition(
        holdWaypointAccepted,
        true));

    EXPECT_FALSE(navMissionShouldAdvanceWaypointAfterTransition(
        true,
        false));
}

TEST(NavigationVtolMissionLogicTest, ForcedFwToMcProfileSwitchAdvancesAcceptedWaypoint)
{
    const bool acceptedForAdvance = navMissionTransitionWaypointAcceptedForAdvance(
        true,
        true,
        300,
        12042.0f,
        12000.0f);

    EXPECT_TRUE(navMissionTransitionReachedTargetProfile(true, true));
    EXPECT_TRUE(navMissionShouldAdvanceWaypointAfterTransition(
        acceptedForAdvance,
        navMissionTransitionReachedTargetProfile(true, true)));
}

TEST(NavigationVtolMissionLogicTest, AbortedTransitionWithoutProfileSwitchDoesNotAdvanceWaypoint)
{
    EXPECT_FALSE(navMissionTransitionReachedTargetProfile(true, false));
    EXPECT_FALSE(navMissionShouldAdvanceWaypointAfterTransition(
        true,
        navMissionTransitionReachedTargetProfile(true, false)));
}

TEST(NavigationVtolMissionLogicTest, FwToMcHoldWaypointCapturesBeforeMissionResume)
{
    EXPECT_TRUE(navMissionTransitionShouldCaptureBeforeWaypointResume(
        true,
        true,
        true,
        true,
        false));

    EXPECT_FALSE(navMissionTransitionShouldRebaseWaypointBeforeResume(
        true,
        true,
        false,
        true));
}

TEST(NavigationVtolMissionLogicTest, McToFwHoldWaypointRebasesWithoutMultirotorCapture)
{
    EXPECT_FALSE(navMissionTransitionShouldCaptureBeforeWaypointResume(
        true,
        true,
        false,
        false,
        false));

    EXPECT_TRUE(navMissionTransitionShouldRebaseWaypointBeforeResume(
        true,
        true,
        false,
        false));
}

TEST(NavigationVtolMissionLogicTest, AcceptedWaypointCapturesBeforeAdvanceButAbortDoesNotCapture)
{
    EXPECT_TRUE(navMissionTransitionShouldCaptureBeforeWaypointResume(
        true,
        true,
        true,
        true,
        true));
    EXPECT_FALSE(navMissionTransitionShouldRebaseWaypointBeforeResume(
        true,
        true,
        true,
        false));

    EXPECT_FALSE(navMissionTransitionShouldCaptureBeforeWaypointResume(
        true,
        false,
        true,
        true,
        false));
    EXPECT_FALSE(navMissionTransitionShouldRebaseWaypointBeforeResume(
        true,
        false,
        false,
        false));
}

TEST(NavigationVtolMissionLogicTest, MissionTransitionSuppressesWaypointFallbackOnlyWhileInProgress)
{
    EXPECT_TRUE(navMissionVtolTransitionSuppressesWaypointRestartGuard(true));
    EXPECT_TRUE(navMissionVtolTransitionSuppressesWaypointFallbackToRth(true));
    EXPECT_TRUE(navMissionVtolTransitionHoldsWaypointSelector(true, true));

    EXPECT_FALSE(navMissionVtolTransitionSuppressesWaypointRestartGuard(false));
    EXPECT_FALSE(navMissionVtolTransitionSuppressesWaypointFallbackToRth(false));
    EXPECT_FALSE(navMissionVtolTransitionHoldsWaypointSelector(false, true));
    EXPECT_FALSE(navMissionVtolTransitionHoldsWaypointSelector(true, false));
}

TEST(NavigationVtolMissionLogicTest, MixerATOwnerKeepsMatchingNavigationMode)
{
    EXPECT_TRUE(navVtolMixerATModeRequestIsOwned(
        true,
        NAV_VTOL_MIXERAT_MODE_WAYPOINT,
        NAV_VTOL_MIXERAT_MODE_WAYPOINT));
    EXPECT_TRUE(navVtolMixerATModeRequestIsOwned(
        true,
        NAV_VTOL_MIXERAT_MODE_RTH,
        NAV_VTOL_MIXERAT_MODE_RTH));
    EXPECT_TRUE(navVtolMixerATModeRequestIsOwned(
        true,
        NAV_VTOL_MIXERAT_MODE_LAND,
        NAV_VTOL_MIXERAT_MODE_LAND));

    EXPECT_FALSE(navVtolMixerATModeRequestShouldPreempt(
        true,
        NAV_VTOL_MIXERAT_MODE_RTH,
        NAV_VTOL_MIXERAT_MODE_RTH, true));
}

TEST(NavigationVtolMissionLogicTest, DifferentNavigationModePreemptsMixerAT)
{
    EXPECT_TRUE(navVtolMixerATModeRequestShouldPreempt(
        true,
        NAV_VTOL_MIXERAT_MODE_WAYPOINT,
        NAV_VTOL_MIXERAT_MODE_RTH, true));
    EXPECT_TRUE(navVtolMixerATModeRequestShouldPreempt(
        true,
        NAV_VTOL_MIXERAT_MODE_RTH,
        NAV_VTOL_MIXERAT_MODE_LAND, true));
    EXPECT_TRUE(navVtolMixerATModeRequestShouldPreempt(
        true,
        NAV_VTOL_MIXERAT_MODE_LAND,
        NAV_VTOL_MIXERAT_MODE_POSHOLD, true));
    EXPECT_TRUE(navVtolMixerATModeRequestShouldPreempt(
        true,
        NAV_VTOL_MIXERAT_MODE_WAYPOINT,
        NAV_VTOL_MIXERAT_MODE_EMERGENCY_LANDING, true));
}

TEST(NavigationVtolMissionLogicTest, NavigationModePreemptsUnownedManualMixerAT)
{
    EXPECT_TRUE(navVtolMixerATModeRequestShouldPreempt(
        true,
        NAV_VTOL_MIXERAT_MODE_NONE,
        NAV_VTOL_MIXERAT_MODE_RTH, true));
}

TEST(NavigationVtolMissionLogicTest, InactiveMixerATNeverOwnsOrPreemptsNavigation)
{
    EXPECT_FALSE(navVtolMixerATModeRequestIsOwned(
        false,
        NAV_VTOL_MIXERAT_MODE_RTH,
        NAV_VTOL_MIXERAT_MODE_RTH));
    EXPECT_FALSE(navVtolMixerATModeRequestShouldPreempt(
        false,
        NAV_VTOL_MIXERAT_MODE_WAYPOINT,
        NAV_VTOL_MIXERAT_MODE_LAND, true));
    EXPECT_FALSE(navVtolMixerATModeRequestShouldPreempt(
        true,
        NAV_VTOL_MIXERAT_MODE_WAYPOINT,
        NAV_VTOL_MIXERAT_MODE_NONE, true));
}

TEST(NavigationVtolMissionLogicTest, RepeatedModeRequestPreservesPostSwitchCaptureDuringFade)
{
    // Mixer fade is active, but NAV has left MIXERAT_IN_PROGRESS and therefore
    // has no transition owner. RTH_HEAD_HOME / MISSION_CAPTURE ignore the held
    // RTH / WP request; that must not abort the fade or clear capture.
    for (const auto requested : {NAV_VTOL_MIXERAT_MODE_RTH, NAV_VTOL_MIXERAT_MODE_WAYPOINT}) {
        for (const bool fadeActive : {false, true}) {
            EXPECT_FALSE(navVtolMixerATModeRequestShouldPreempt(
                fadeActive, NAV_VTOL_MIXERAT_MODE_NONE, requested, false));
        }
    }
}

TEST(NavigationVtolMissionLogicTest, RealModeChangeStillPreemptsPostSwitchFade)
{
    // This includes global commanded LAND, which is accepted even without
    // a corresponding edge in the current state's normal event table.
    for (const auto requested : {NAV_VTOL_MIXERAT_MODE_POSHOLD, NAV_VTOL_MIXERAT_MODE_LAND,
            NAV_VTOL_MIXERAT_MODE_EMERGENCY_LANDING, NAV_VTOL_MIXERAT_MODE_RTH,
            NAV_VTOL_MIXERAT_MODE_WAYPOINT}) {
        EXPECT_TRUE(navVtolMixerATModeRequestShouldPreempt(
            true, NAV_VTOL_MIXERAT_MODE_NONE, requested, true));
        EXPECT_FALSE(navVtolMixerATModeRequestShouldPreempt(
            false, NAV_VTOL_MIXERAT_MODE_NONE, requested, true));
    }
}

TEST(NavigationVtolMissionLogicTest, RejectedModeChangeCannotAbortCurrentProcedure)
{
    for (const auto owner : {NAV_VTOL_MIXERAT_MODE_NONE, NAV_VTOL_MIXERAT_MODE_RTH,
            NAV_VTOL_MIXERAT_MODE_WAYPOINT, NAV_VTOL_MIXERAT_MODE_LAND}) {
        for (const auto requested : {NAV_VTOL_MIXERAT_MODE_RTH, NAV_VTOL_MIXERAT_MODE_WAYPOINT,
                NAV_VTOL_MIXERAT_MODE_POSHOLD, NAV_VTOL_MIXERAT_MODE_EMERGENCY_LANDING}) {
            EXPECT_FALSE(navVtolMixerATModeRequestShouldPreempt(true, owner, requested, false));
        }
    }
}

TEST(NavigationVtolMissionLogicTest, ManualExitKeepsExistingFsmAbortPath)
{
    // IDLE uses its existing FSM abort. ALTHOLD is a distinct takeover only
    // while NAV owns the transition, not during a manual transition.
    for (const auto owner : {NAV_VTOL_MIXERAT_MODE_NONE, NAV_VTOL_MIXERAT_MODE_RTH,
            NAV_VTOL_MIXERAT_MODE_WAYPOINT}) {
        EXPECT_FALSE(navVtolMixerATModeRequestShouldPreempt(
            true, owner, NAV_VTOL_MIXERAT_MODE_NONE, true));
        if (owner != NAV_VTOL_MIXERAT_MODE_NONE) {
            EXPECT_TRUE(navVtolMixerATModeRequestShouldPreempt(true, owner, NAV_VTOL_MIXERAT_MODE_ALTHOLD, true));
            EXPECT_FALSE(navVtolMixerATModeRequestShouldPreempt(true, owner, owner, true));
        }
    }
}

TEST(NavigationVtolMissionLogicTest, MultirotorWaypointHoldsForEnforcedAltitudeInsideRadius)
{
    EXPECT_TRUE(navMissionShouldHoldMultirotorWaypointForAltitude(
        true,
        false,
        100,
        250.0f,
        250.0f,
        500,
        12000.0f));
}

TEST(NavigationVtolMissionLogicTest, MultirotorWaypointKeepsAltitudeHoldWhenStartedInsideRadius)
{
    EXPECT_TRUE(navMissionShouldHoldMultirotorWaypointForAltitude(
        true,
        false,
        100,
        650.0f,
        250.0f,
        500,
        12000.0f));
}

TEST(NavigationVtolMissionLogicTest, MultirotorWaypointDoesNotHoldWhenAltitudeReached)
{
    EXPECT_FALSE(navMissionShouldHoldMultirotorWaypointForAltitude(
        true,
        false,
        100,
        250.0f,
        250.0f,
        500,
        99.0f));
}

TEST(NavigationVtolMissionLogicTest, MultirotorWaypointAltitudeHoldIsDisabledWithoutEnforceAltitude)
{
    EXPECT_FALSE(navMissionShouldHoldMultirotorWaypointForAltitude(
        true,
        false,
        0,
        250.0f,
        250.0f,
        500,
        12000.0f));
}

TEST(NavigationVtolMissionLogicTest, MultirotorWaypointAltitudeHoldDoesNotAffectFixedWing)
{
    EXPECT_FALSE(navMissionShouldHoldMultirotorWaypointForAltitude(
        false,
        false,
        100,
        250.0f,
        250.0f,
        500,
        12000.0f));
}

TEST(NavigationVtolMissionLogicTest, MultirotorWaypointAltitudeHoldWaitsForHorizontalRadius)
{
    EXPECT_FALSE(navMissionShouldHoldMultirotorWaypointForAltitude(
        true,
        false,
        100,
        501.0f,
        501.0f,
        500,
        12000.0f));
}

TEST(NavigationVtolMissionLogicTest, MultirotorWaypointKeepsAltitudeHoldAfterEnteringRadius)
{
    EXPECT_TRUE(navMissionUpdateMultirotorWaypointAltitudeEnforceActive(
        true,
        false,
        false,
        100,
        250.0f,
        650.0f,
        500));

    EXPECT_TRUE(navMissionShouldHoldMultirotorWaypointForAltitude(
        true,
        true,
        100,
        650.0f,
        650.0f,
        500,
        12000.0f));
}

TEST(NavigationVtolMissionLogicTest, FirstMultirotorWaypointCanEnforceAltitudeBeforeRadius)
{
    EXPECT_TRUE(navMissionUpdateMultirotorWaypointAltitudeEnforceActive(
        true,
        false,
        true,
        100,
        1200.0f,
        1200.0f,
        500));

    EXPECT_TRUE(navMissionShouldHoldMultirotorWaypointForAltitude(
        true,
        true,
        100,
        1200.0f,
        1200.0f,
        500,
        12000.0f));
}

TEST(NavigationVtolMissionLogicTest, NonFirstMultirotorWaypointStillWaitsForRadius)
{
    EXPECT_FALSE(navMissionUpdateMultirotorWaypointAltitudeEnforceActive(
        true,
        false,
        false,
        100,
        1200.0f,
        1200.0f,
        500));
}

TEST(NavigationVtolMissionLogicTest, FirstGeoWaypointAltitudeForceRequiresMultirotor)
{
    EXPECT_TRUE(navMissionShouldForceFirstGeoWaypointAltitudeFromStart(
        true,
        true));

    EXPECT_FALSE(navMissionShouldForceFirstGeoWaypointAltitudeFromStart(
        true,
        false));

    EXPECT_FALSE(navMissionShouldForceFirstGeoWaypointAltitudeFromStart(
        false,
        true));
}

TEST(NavigationVtolMissionLogicTest, FirstMultirotorWaypointHoldsXyUntilAltitudeReached)
{
    EXPECT_TRUE(navMissionShouldHoldFirstMultirotorWaypointXyForAltitude(
        true,
        true,
        100,
        12000.0f));

    EXPECT_FALSE(navMissionShouldHoldFirstMultirotorWaypointXyForAltitude(
        true,
        true,
        100,
        99.0f));

    EXPECT_FALSE(navMissionShouldHoldFirstMultirotorWaypointXyForAltitude(
        true,
        false,
        100,
        12000.0f));

    EXPECT_FALSE(navMissionShouldHoldFirstMultirotorWaypointXyForAltitude(
        false,
        true,
        100,
        12000.0f));
}

TEST(NavigationVtolMissionLogicTest, ActiveMultirotorAltitudeEnforcementKeepsWaypointAltitude)
{
    EXPECT_FLOAT_EQ(12000.0f, navMissionMultirotorWaypointAltitudeTarget(
        true,
        true,
        12000.0f,
        250.0f));

    EXPECT_FLOAT_EQ(250.0f, navMissionMultirotorWaypointAltitudeTarget(
        true,
        false,
        12000.0f,
        250.0f));

    EXPECT_FLOAT_EQ(250.0f, navMissionMultirotorWaypointAltitudeTarget(
        false,
        true,
        12000.0f,
        250.0f));
}
