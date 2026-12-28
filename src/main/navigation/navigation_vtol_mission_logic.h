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

#pragma once

#include <stdbool.h>
#include <stdint.h>

static inline bool navMissionWaypointAllowsTurnAnticipation(
    const uint16_t configuredUserActionMask,
    const uint16_t waypointFlags,
    const bool isFixedWing)
{
    // A profile-change waypoint is an action point, not a corner to cut early.
    return configuredUserActionMask == 0 ||
        (((waypointFlags & configuredUserActionMask) != 0) == isFixedWing);
}

typedef enum {
    NAV_MISSION_VTOL_PRECONDITION_READY = 0,
    NAV_MISSION_VTOL_PRECONDITION_WAIT,
    NAV_MISSION_VTOL_PRECONDITION_REJECT,
} navMissionVtolTransitionPrecondition_e;

typedef enum {
    NAV_MISSION_VTOL_START_VALIDATION_READY = 0,
    NAV_MISSION_VTOL_START_VALIDATION_FAIL_ACTION,
    NAV_MISSION_VTOL_START_VALIDATION_REJECT,
} navMissionVtolTransitionStartValidation_e;

typedef enum {
    NAV_VTOL_MIXERAT_MODE_NONE = 0,
    NAV_VTOL_MIXERAT_MODE_WAYPOINT,
    NAV_VTOL_MIXERAT_MODE_RTH,
    NAV_VTOL_MIXERAT_MODE_LAND,
    NAV_VTOL_MIXERAT_MODE_POSHOLD,
    NAV_VTOL_MIXERAT_MODE_EMERGENCY_LANDING,
    NAV_VTOL_MIXERAT_MODE_ALTHOLD,
} navVtolMixerATMode_e;

// Procedure ownership outlives mixer activity during initialization and retry.
// These checks deliberately do not enable any additional NAV controllers.
static inline bool navVtolRthProcedureActive(
    const bool rthStateActive,
    const navVtolMixerATMode_e transitionOwner)
{
    return rthStateActive || transitionOwner == NAV_VTOL_MIXERAT_MODE_RTH;
}

static inline bool navVtolTransitionBlocksHomeReset(const navVtolMixerATMode_e transitionOwner)
{
    return transitionOwner == NAV_VTOL_MIXERAT_MODE_RTH ||
           transitionOwner == NAV_VTOL_MIXERAT_MODE_WAYPOINT ||
           transitionOwner == NAV_VTOL_MIXERAT_MODE_LAND;
}

static inline bool navVtolTransitionHasSensorFailure(
    const navVtolMixerATMode_e transitionOwner,
    const bool departing,
    const bool headingAvailable,
    const bool altitudeAvailable,
    const bool positionTimedOut)
{
    return (transitionOwner == NAV_VTOL_MIXERAT_MODE_RTH ||
            (departing && transitionOwner == NAV_VTOL_MIXERAT_MODE_WAYPOINT)) &&
           (!headingAvailable || (departing && !altitudeAvailable) || positionTimedOut);
}

static inline bool navVtolRthLandingMcSelectionRetained(
    const bool selected,
    const bool armed,
    const bool rthStateActive,
    const navVtolMixerATMode_e transitionOwner)
{
    return selected && armed &&
           (rthStateActive || transitionOwner == NAV_VTOL_MIXERAT_MODE_RTH);
}

static inline bool navVtolAutomaticFwTransitionAllowed(
    const bool lowSpeedProtectionLatched,
    const bool rthLandingMcSelected,
    const navVtolMixerATMode_e requestingMode)
{
    return !lowSpeedProtectionLatched &&
           !(rthLandingMcSelected && requestingMode == NAV_VTOL_MIXERAT_MODE_RTH);
}

static inline bool navVtolFinishRthInMc(bool rthRequest, bool forcedRth, bool configuredRth, bool stillMc)
{
    // A failsafe RTH must not hand a failed departure to an absent pilot.
    return stillMc && (configuredRth || (rthRequest && forcedRth));
}

static inline bool navVtolMixerATModeRequestIsOwned(
    const bool mixerAtActive,
    const navVtolMixerATMode_e owner,
    const navVtolMixerATMode_e requestedMode)
{
    return mixerAtActive &&
           owner != NAV_VTOL_MIXERAT_MODE_NONE &&
           owner == requestedMode;
}

static inline bool navVtolMixerATModeRequestShouldPreempt(
    const bool mixerAtActive,
    const navVtolMixerATMode_e owner,
    const navVtolMixerATMode_e requestedMode,
    const bool modeChangeAccepted)
{
    return modeChangeAccepted && mixerAtActive &&
           requestedMode != NAV_VTOL_MIXERAT_MODE_NONE &&
           !navVtolMixerATModeRequestIsOwned(mixerAtActive, owner, requestedMode);
}

static inline navMissionVtolTransitionPrecondition_e navMissionVtolTransitionPreconditionDisposition(
    const bool armed,
    const bool failsafeActive,
    const bool sensorsCalibrating,
    const bool positionUsable,
    const bool headingUsable,
    const bool mixerProfileModeConfigured,
    const bool hotSwitchAvailable,
    const bool mixerAtActive)
{
    if (!armed || failsafeActive) {
        return NAV_MISSION_VTOL_PRECONDITION_REJECT;
    }

    if (sensorsCalibrating || !positionUsable || !headingUsable || mixerAtActive) {
        return NAV_MISSION_VTOL_PRECONDITION_WAIT;
    }

    if (!mixerProfileModeConfigured || !hotSwitchAvailable) {
        return NAV_MISSION_VTOL_PRECONDITION_REJECT;
    }

    return NAV_MISSION_VTOL_PRECONDITION_READY;
}

static inline navMissionVtolTransitionStartValidation_e navMissionVtolTransitionStartValidation(
    const bool targetPlatformMatchesRequest,
    const bool transitionRequestAllowed)
{
    if (!targetPlatformMatchesRequest) {
        return NAV_MISSION_VTOL_START_VALIDATION_REJECT;
    }

    if (!transitionRequestAllowed) {
        return NAV_MISSION_VTOL_START_VALIDATION_FAIL_ACTION;
    }

    return NAV_MISSION_VTOL_START_VALIDATION_READY;
}

static inline bool navMissionTransitionWaypointAcceptedForAdvance(
    const bool transitionStartedAtWaypoint,
    const bool ordinaryWaypoint,
    const uint16_t waypointEnforceAltitudeCm,
    const float transitionStartAltitudeCm,
    const float waypointAltitudeCm)
{
    return transitionStartedAtWaypoint &&
           ordinaryWaypoint &&
           (waypointEnforceAltitudeCm == 0 ||
            transitionStartAltitudeCm >= waypointAltitudeCm - waypointEnforceAltitudeCm);
}

static inline bool navMissionTransitionReachedTargetProfile(
    const bool mixerAtAborted,
    const bool forcedProfileSwitchCompleted)
{
    // A configured FORCE_SWITCH completes the requested profile change after
    // an airspeed timeout, so mission handling must distinguish it from a
    // real abort that leaves the old profile active.
    return !mixerAtAborted || forcedProfileSwitchCompleted;
}

static inline bool navMissionShouldAdvanceWaypointAfterTransition(
    const bool waypointAcceptedForAdvance,
    const bool transitionReachedTargetProfile)
{
    // Acceptance is latched before transition starts. Rechecking altitude
    // afterwards can send a fast FW aircraft back to an already passed
    // waypoint when the transition itself temporarily loses altitude.
    return waypointAcceptedForAdvance && transitionReachedTargetProfile;
}

static inline bool navMissionTransitionShouldCaptureBeforeWaypointResume(
    const bool missionTransitionActive,
    const bool transitionSucceeded,
    const bool transitionedToMultirotor,
    const bool currentStateIsMultirotor,
    const bool waypointShouldAdvance)
{
    // Capture before either resuming a landing/hold or advancing an accepted
    // waypoint. Advancing must not bypass post-switch braking and alignment.
    (void)waypointShouldAdvance;
    return missionTransitionActive &&
           transitionSucceeded &&
           transitionedToMultirotor &&
           currentStateIsMultirotor;
}

static inline bool navMissionTransitionShouldRebaseWaypointBeforeResume(
    const bool missionTransitionActive,
    const bool transitionSucceeded,
    const bool waypointShouldAdvance,
    const bool missionCapturePending)
{
    // Do not let the bearing that authorized the transition immediately mark
    // the same waypoint as reached after the new platform takes control.
    return missionTransitionActive &&
           transitionSucceeded &&
           !waypointShouldAdvance &&
           !missionCapturePending;
}

static inline bool navMissionVtolTransitionSuppressesWaypointRestartGuard(
    const bool missionTransitionInProgress)
{
    return missionTransitionInProgress;
}

static inline bool navMissionVtolTransitionSuppressesWaypointFallbackToRth(
    const bool missionTransitionInProgress)
{
    return missionTransitionInProgress;
}

static inline bool navMissionVtolTransitionHoldsWaypointSelector(
    const bool missionTransitionInProgress,
    const bool waypointModeSwitchActive)
{
    return missionTransitionInProgress && waypointModeSwitchActive;
}

static inline bool navMissionShouldHoldMultirotorWaypointForAltitude(
    const bool isMultirotor,
    const bool waypointAltitudeEnforceActive,
    const uint16_t waypointEnforceAltitudeCm,
    const float waypointDistanceCm,
    const float waypointInitialDistanceCm,
    const uint16_t waypointRadiusCm,
    const float altitudeErrorCm)
{
    return isMultirotor &&
           waypointEnforceAltitudeCm > 0 &&
           (waypointAltitudeEnforceActive || waypointDistanceCm <= waypointRadiusCm || waypointInitialDistanceCm <= waypointRadiusCm) &&
           altitudeErrorCm >= waypointEnforceAltitudeCm;
}

static inline bool navMissionUpdateMultirotorWaypointAltitudeEnforceActive(
    const bool isMultirotor,
    const bool waypointAltitudeEnforceActive,
    const bool forceFromWaypointStart,
    const uint16_t waypointEnforceAltitudeCm,
    const float waypointDistanceCm,
    const float waypointInitialDistanceCm,
    const uint16_t waypointRadiusCm)
{
    return waypointAltitudeEnforceActive ||
           (isMultirotor &&
            waypointEnforceAltitudeCm > 0 &&
            (forceFromWaypointStart || waypointDistanceCm <= waypointRadiusCm || waypointInitialDistanceCm <= waypointRadiusCm));
}

static inline bool navMissionShouldForceFirstGeoWaypointAltitudeFromStart(
    const bool isMultirotor,
    const bool firstGeoWaypoint)
{
    return isMultirotor && firstGeoWaypoint;
}

static inline bool navMissionShouldHoldFirstMultirotorWaypointXyForAltitude(
    const bool isMultirotor,
    const bool waypointAltitudeEnforceFromStart,
    const uint16_t waypointEnforceAltitudeCm,
    const float altitudeErrorCm)
{
    return isMultirotor &&
           waypointAltitudeEnforceFromStart &&
           waypointEnforceAltitudeCm > 0 &&
           altitudeErrorCm >= waypointEnforceAltitudeCm;
}

static inline float navMissionMultirotorWaypointAltitudeTarget(
    const bool isMultirotor,
    const bool waypointAltitudeEnforceActive,
    const float waypointAltitudeCm,
    const float interpolatedAltitudeCm)
{
    return (isMultirotor && waypointAltitudeEnforceActive) ?
           waypointAltitudeCm :
           interpolatedAltitudeCm;
}
