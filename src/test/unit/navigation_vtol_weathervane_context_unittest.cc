#include <gtest/gtest.h>

extern "C" {
#include "platform.h"
#define _Static_assert static_assert
#include "navigation/navigation_vtol_weathervane_context.h"
#undef _Static_assert
#include "navigation/navigation_vtol_weathervane_control.h"
}

TEST(VtolWvContext, McMissionWaypointHoldJumpAndLandShareOwner)
{
    for (auto state : {NAV_STATE_WAYPOINT_INITIALIZE, NAV_STATE_WAYPOINT_PRE_ACTION,
            NAV_STATE_WAYPOINT_IN_PROGRESS, NAV_STATE_WAYPOINT_REACHED,
            NAV_STATE_WAYPOINT_HOLD_TIME, NAV_STATE_WAYPOINT_NEXT,
            NAV_STATE_WAYPOINT_FINISHED, NAV_STATE_WAYPOINT_RTH_LAND,
            NAV_STATE_MIXERAT_MISSION_CAPTURE}) {
        EXPECT_EQ(navVtolWeathervaneOwnerForState(state, false), NAV_VTOL_MIXERAT_MODE_WAYPOINT);
        EXPECT_FALSE(navVtolWeathervaneOwnerBoundary(NAV_VTOL_MIXERAT_MODE_WAYPOINT, state, false));
    }
}

TEST(VtolWvContext, HomeSafeHomeRthStagesShareOwner)
{
    for (auto state : {NAV_STATE_RTH_INITIALIZE, NAV_STATE_RTH_CLIMB_TO_SAFE_ALT,
            NAV_STATE_RTH_TRACKBACK, NAV_STATE_RTH_HEAD_HOME, NAV_STATE_RTH_LOITER_PRIOR_TO_LANDING,
            NAV_STATE_RTH_LOITER_ABOVE_HOME, NAV_STATE_RTH_LANDING}) {
        EXPECT_EQ(navVtolWeathervaneOwnerForState(state, false), NAV_VTOL_MIXERAT_MODE_RTH);
        EXPECT_FALSE(navVtolWeathervaneOwnerBoundary(NAV_VTOL_MIXERAT_MODE_RTH, state, false));
    }
}

TEST(VtolWvContext, NavigationExitsAndForcedLandingCannotKeepMissionWindHeading)
{
    for (auto state : {NAV_STATE_IDLE, NAV_STATE_ALTHOLD_INITIALIZE, NAV_STATE_ALTHOLD_IN_PROGRESS,
            NAV_STATE_EMERGENCY_LANDING_INITIALIZE, NAV_STATE_EMERGENCY_LANDING_IN_PROGRESS,
            NAV_STATE_COURSE_HOLD_INITIALIZE, NAV_STATE_CRUISE_INITIALIZE, NAV_STATE_MIXERAT_ABORT,
            NAV_STATE_RTH_FINISHING, NAV_STATE_RTH_FINISHED, NAV_STATE_SEND_TO_INITALIZE}) {
        EXPECT_EQ(navVtolWeathervaneOwnerForState(state, false), NAV_VTOL_MIXERAT_MODE_NONE);
        EXPECT_TRUE(navVtolWeathervaneOwnerBoundary(NAV_VTOL_MIXERAT_MODE_WAYPOINT, state, false));
    }
    EXPECT_EQ(navVtolWeathervaneOwnerForState(NAV_STATE_WAYPOINT_RTH_LAND, true), NAV_VTOL_MIXERAT_MODE_NONE);
}

TEST(VtolWvContext, TransitionPreservesProcedureButActualModeChangeDoesNot)
{
    for (auto owner : {NAV_VTOL_MIXERAT_MODE_WAYPOINT, NAV_VTOL_MIXERAT_MODE_RTH, NAV_VTOL_MIXERAT_MODE_POSHOLD}) {
        EXPECT_FALSE(navVtolWeathervaneOwnerBoundary(owner, NAV_STATE_MIXERAT_INITIALIZE, false));
        EXPECT_FALSE(navVtolWeathervaneOwnerBoundary(owner, NAV_STATE_MIXERAT_IN_PROGRESS, false));
        EXPECT_TRUE(navVtolWeathervaneOwnerBoundary(owner, NAV_STATE_MIXERAT_ABORT, false));
    }
    EXPECT_TRUE(navVtolWeathervaneOwnerBoundary(NAV_VTOL_MIXERAT_MODE_WAYPOINT, NAV_STATE_POSHOLD_3D_INITIALIZE, false));
    EXPECT_TRUE(navVtolWeathervaneOwnerBoundary(NAV_VTOL_MIXERAT_MODE_POSHOLD, NAV_STATE_RTH_INITIALIZE, false));
    EXPECT_FALSE(navVtolWeathervaneOwnerBoundary(NAV_VTOL_MIXERAT_MODE_POSHOLD, NAV_STATE_POSHOLD_3D_IN_PROGRESS, false));
}

TEST(VtolWvContext, SamePassExitAndReentryCannotResurrectCancelledMission)
{
    vtolWvControlState_t runtime = {};
    runtime.owner = NAV_VTOL_MIXERAT_MODE_WAYPOINT;
    runtime.initialized = runtime.cancelled = true;
    runtime.commandCd = 17000;
    // The actual FSM boundary hook executes even if no control tick runs between states.
    for (auto state : {NAV_STATE_IDLE, NAV_STATE_WAYPOINT_INITIALIZE, NAV_STATE_WAYPOINT_PRE_ACTION}) {
        if (navVtolWeathervaneOwnerBoundary(runtime.owner, state, false)) {
            runtime = {};
        }
    }
    EXPECT_FALSE(runtime.cancelled);
    EXPECT_FALSE(runtime.initialized);
    EXPECT_EQ(runtime.commandCd, 0);
}

class VtolWvProcedure : public ::testing::Test {
protected:
    vtolWvControlState_t runtime = {};
    vtolWvControlInput_t input = {};
    uint32_t now = 0;
    void SetUp() override
    {
        input.enabled = input.armed = input.vtolMc = input.controlValid = input.estimatesValid = true;
        input.rateLimit = 5;
        input.deadbandDeg = 1;
        input.desiredTiltDeg[0] = 6;
    }
    void enter(navigationFSMState_t next)
    {
        if (navVtolWeathervaneOwnerBoundary(runtime.owner,next,false)) {
            runtime = {};
        }
        input.owner = navVtolWeathervaneOwnerForState(next,false);
    }
    vtolWvControlOutput_t tick()
    {
        now += 10;
        return vtolWvControlUpdate(&runtime,&input,now);
    }
};

TEST_F(VtolWvProcedure, MissionHoldNextJumpAndLandPreserveCommandUntilExplicitYaw)
{
    enter(NAV_STATE_WAYPOINT_IN_PROGRESS);
    for (int i=0;i<100;i++) tick();
    const float command = runtime.commandCd;
    for (auto next : {NAV_STATE_WAYPOINT_REACHED,NAV_STATE_WAYPOINT_HOLD_TIME,
            NAV_STATE_WAYPOINT_NEXT,NAV_STATE_WAYPOINT_PRE_ACTION,NAV_STATE_WAYPOINT_IN_PROGRESS,
            NAV_STATE_WAYPOINT_RTH_LAND}) {
        enter(next);
        EXPECT_TRUE(tick().ownsHeading);
        EXPECT_GT(runtime.commandCd,command);
    }
    input.explicitHeading = true;
    EXPECT_FALSE(tick().ownsHeading);
    input.explicitHeading = false;
    enter(NAV_STATE_WAYPOINT_FINISHED);
    EXPECT_EQ(tick().status,VTOL_WV_CONTROL_CANCELLED);
}

TEST_F(VtolWvProcedure, RthHomeSafeHomeLandingDoesNotInjectHomeHeadingZero)
{
    input.yawCd = 21000;
    enter(NAV_STATE_RTH_HEAD_HOME);
    for (int i=0;i<100;i++) tick();
    const float command = runtime.commandCd;
    input.inheritedHeadingCd = 0;
    input.desiredTiltDeg[0] = 0;
    for (auto next : {NAV_STATE_RTH_LOITER_PRIOR_TO_LANDING,NAV_STATE_RTH_LOITER_ABOVE_HOME,
            NAV_STATE_RTH_LANDING}) {
        enter(next);
        EXPECT_EQ(tick().commandCd,lrintf(command));
    }
    enter(NAV_STATE_RTH_FINISHING);
    EXPECT_FALSE(tick().ownsHeading);
}

TEST_F(VtolWvProcedure, MissionCancellationThenImmediateRthStartsANewProcedure)
{
    enter(NAV_STATE_WAYPOINT_IN_PROGRESS);
    tick();
    input.pilotYaw = true;
    EXPECT_FALSE(tick().ownsHeading);
    input.pilotYaw = false;
    enter(NAV_STATE_IDLE);
    enter(NAV_STATE_RTH_INITIALIZE); // No control tick between actual mode boundaries.
    input.yawCd = 27000;
    EXPECT_EQ(tick().commandCd,27000);
    EXPECT_FALSE(runtime.cancelled);
}
