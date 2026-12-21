#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "common/time.h"
#include "navigation/navigation_vtol_mission_logic.h"
#include "navigation/navigation_vtol_mc_protection_logic.h"

// Select a direction once in FW, not from small/noisy wind vectors during capture.
#define NAV_VTOL_WIND_HEADING_MIN_SPEED_CM_S 100.0f
#define NAV_VTOL_WIND_HEADING_RATE_DEG_S 15U
#define NAV_VTOL_WIND_HEADING_MAX_LEAD_CD VTOL_MC_RTH_APPROACH_HEADING_TOLERANCE_CD

typedef enum {
    NAV_VTOL_HEADING_RECOVERY_NONE = 0,
    NAV_VTOL_HEADING_RECOVERY_ALIGN,
    NAV_VTOL_HEADING_RECOVERY_HOLD,
} navVtolHeadingRecovery_e;

typedef struct navVtolHeadingState_s {
    navVtolMixerATMode_e owner;
    int32_t command;
    int32_t target;
    timeMs_t lastUpdateMs;
    bool windAlignment;
    bool followTarget;
    navVtolHeadingRecovery_e recovering;
    bool landing;
    vtolMcProtectionSettleState_t yawFailure;
} navVtolHeadingState_t;

static inline int32_t navVtolHeadingWrap(int32_t heading)
{
    heading %= 36000;
    return heading < 0 ? heading + 36000 : heading;
}

static inline int32_t navVtolHeadingError(int32_t target, int32_t actual)
{
    return navVtolHeadingWrap(target - actual + 18000) - 18000;
}

static inline bool navVtolHeadingStartMcRth(navVtolHeadingState_t *state,
    bool armed, bool vtolMc, int32_t actualYaw, timeMs_t now)
{
    // Internal RTH reinitialization must preserve an already selected heading.
    // A new procedure starts from the pilot's current attitude, never old wind/recovery state.
    if (!armed || !vtolMc || state->owner == NAV_VTOL_MIXERAT_MODE_RTH) {
        return false;
    }
    memset(state, 0, sizeof(*state));
    state->owner = NAV_VTOL_MIXERAT_MODE_RTH;
    state->command = state->target = navVtolHeadingWrap(actualYaw);
    state->lastUpdateMs = now;
    return true;
}

static inline int32_t navVtolHeadingSelect(const navVtolHeadingState_t *state, bool active, int32_t defaultHeading)
{
    return active ? state->command : defaultHeading;
}

static inline bool navVtolWindHeadingUsable(bool valid, float north, float east)
{
    const float speedSquared = north * north + east * east;
    return valid && isfinite(speedSquared) &&
        speedSquared >= NAV_VTOL_WIND_HEADING_MIN_SPEED_CM_S * NAV_VTOL_WIND_HEADING_MIN_SPEED_CM_S;
}

static inline bool navVtolHeadingRecoveryAllowed(bool active, bool pilotInput, bool landing,
    bool positionUsable, uint32_t distanceCm, uint16_t radiusCm)
{
    return active && !pilotInput && !landing && positionUsable && distanceCm > radiusCm;
}

static inline bool navVtolHeadingRecoveryRequired(bool allowed, bool protectionActive,
    bool recoveringAttitude, bool sustainedYawError, bool followingTarget, int32_t bearingErrorCd)
{
    // Settle-speed thresholds describe a stopped aircraft, not instability in flight.
    return allowed && abs(bearingErrorCd) > VTOL_MC_RTH_APPROACH_HEADING_TOLERANCE_CD &&
        (followingTarget || (protectionActive && (recoveringAttitude || sustainedYawError)));
}

static inline bool navVtolHeadingRetained(navVtolMixerATMode_e owner, navVtolMixerATMode_e nextOwner,
    bool armed, bool multirotor, bool newTransition, bool explicitHeading)
{
    return owner != NAV_VTOL_MIXERAT_MODE_NONE && owner == nextOwner &&
        armed && multirotor && !newTransition && !explicitHeading;
}

static inline void navVtolHeadingUpdateOwnership(navVtolHeadingState_t *state,
    navVtolMixerATMode_e nextOwner, bool armed, bool multirotor, bool newTransition,
    bool explicitHeading, bool landing)
{
    if (!navVtolHeadingRetained(state->owner, nextOwner, armed, multirotor, newTransition, explicitHeading)) {
        memset(state, 0, sizeof(*state));
    } else {
        // Once landing starts, position noise must not re-enable a route-facing turn.
        state->landing |= landing;
    }
}

static inline void navVtolHeadingPilotOverride(navVtolHeadingState_t *state, int32_t actualYaw)
{
    state->command = state->target = navVtolHeadingWrap(actualYaw);
    state->windAlignment = false;
    state->followTarget = false;
    state->yawFailure = (vtolMcProtectionSettleState_t){0, 0};
    if (state->recovering != NAV_VTOL_HEADING_RECOVERY_NONE) {
        // Cancel the automatic turn, not the braking/settle requirement.
        state->recovering = NAV_VTOL_HEADING_RECOVERY_HOLD;
    }
}

static inline void navVtolHeadingPauseForAttitudeRecovery(navVtolHeadingState_t *state, int32_t actualYaw)
{
    // Keep the intended destination heading, but do not wind up heading error
    // while attitude recovery needs the available control authority.
    state->command = navVtolHeadingWrap(actualYaw);
}

static inline bool navVtolHeadingAcceptMarker(navVtolHeadingState_t *state,
    bool active, bool captureActive, int32_t headingCd)
{
    if (!active || captureActive) {
        return false;
    }
    navVtolHeadingPilotOverride(state, headingCd);
    return true;
}

static inline void navVtolHeadingCaptureHandoff(navVtolHeadingState_t *state,
    navVtolMixerATMode_e nextOwner, bool armed, bool multirotor, bool explicitHeading, bool landing)
{
    const int32_t brakingHeading = state->command;
    const bool sameProcedure = state->owner == NAV_VTOL_MIXERAT_MODE_NONE || state->owner == nextOwner;
    navVtolHeadingUpdateOwnership(state, nextOwner, armed, multirotor, false, explicitHeading, landing);
    if (armed && multirotor && sameProcedure && state->owner == NAV_VTOL_MIXERAT_MODE_NONE) {
        // Explicit mission heading disables wind/route ownership, not the heading
        // needed to finish braking. Never turn to zero as a side effect of cleanup.
        state->command = state->target = brakingHeading;
    }
}

static inline int32_t navVtolHeadingStepLimited(int32_t command, int32_t target, int32_t actual,
    uint32_t elapsedMs, uint8_t configuredRateDegS)
{
    // Do not accumulate a large heading error when the airframe cannot follow.
    const int32_t lead = navVtolHeadingError(command, actual);
    if (lead > NAV_VTOL_WIND_HEADING_MAX_LEAD_CD || lead < -NAV_VTOL_WIND_HEADING_MAX_LEAD_CD) {
        return command;
    }
    const uint32_t dt = elapsedMs < 100U ? elapsedMs : 100U;
    const int32_t step = configuredRateDegS * dt / 10U;
    const int32_t error = navVtolHeadingError(target, command);
    const int32_t delta = error > step ? step : (error < -step ? -step : error);
    const int32_t nextLead = lead + delta;
    if (nextLead > NAV_VTOL_WIND_HEADING_MAX_LEAD_CD || nextLead < -NAV_VTOL_WIND_HEADING_MAX_LEAD_CD) {
        return command;
    }
    return navVtolHeadingWrap(command + delta);
}

static inline int32_t navVtolHeadingStep(int32_t command, int32_t target, int32_t actual,
    uint32_t elapsedMs, uint8_t configuredRateDegS)
{
    const uint8_t rate = configuredRateDegS < NAV_VTOL_WIND_HEADING_RATE_DEG_S ?
        configuredRateDegS : NAV_VTOL_WIND_HEADING_RATE_DEG_S;
    return navVtolHeadingStepLimited(command, target, actual, elapsedMs, rate);
}
