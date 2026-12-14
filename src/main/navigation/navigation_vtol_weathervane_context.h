#pragma once

#include "navigation/navigation_private.h"
#include "navigation/navigation_vtol_mission_logic.h"

static inline navVtolMixerATMode_e navVtolWeathervaneOwnerForState(navigationFSMState_t state, bool forcedLanding)
{
    switch (state) {
    case NAV_STATE_POSHOLD_3D_INITIALIZE:
    case NAV_STATE_POSHOLD_3D_IN_PROGRESS:
        return NAV_VTOL_MIXERAT_MODE_POSHOLD;
    case NAV_STATE_RTH_INITIALIZE:
    case NAV_STATE_RTH_CLIMB_TO_SAFE_ALT:
    case NAV_STATE_RTH_TRACKBACK:
    case NAV_STATE_RTH_HEAD_HOME:
    case NAV_STATE_RTH_LOITER_PRIOR_TO_LANDING:
    case NAV_STATE_RTH_LOITER_ABOVE_HOME:
    case NAV_STATE_RTH_LANDING:
        return NAV_VTOL_MIXERAT_MODE_RTH;
    case NAV_STATE_WAYPOINT_RTH_LAND:
        return forcedLanding ? NAV_VTOL_MIXERAT_MODE_NONE : NAV_VTOL_MIXERAT_MODE_WAYPOINT;
    case NAV_STATE_WAYPOINT_INITIALIZE:
    case NAV_STATE_WAYPOINT_PRE_ACTION:
    case NAV_STATE_WAYPOINT_IN_PROGRESS:
    case NAV_STATE_WAYPOINT_REACHED:
    case NAV_STATE_WAYPOINT_HOLD_TIME:
    case NAV_STATE_WAYPOINT_NEXT:
    case NAV_STATE_WAYPOINT_FINISHED:
    case NAV_STATE_MIXERAT_MISSION_CAPTURE:
        return NAV_VTOL_MIXERAT_MODE_WAYPOINT;
    default:
        return NAV_VTOL_MIXERAT_MODE_NONE;
    }
}

static inline bool navVtolWeathervaneOwnerBoundary(uint8_t owner, navigationFSMState_t nextState, bool forcedLanding)
{
    // The pending RTH/mission owner is resolved when a NAV transition runs.
    // Manual abort is an exit; internal retry/hot-switch is not.
    return nextState != NAV_STATE_MIXERAT_INITIALIZE && nextState != NAV_STATE_MIXERAT_IN_PROGRESS &&
        owner != navVtolWeathervaneOwnerForState(nextState, forcedLanding);
}
