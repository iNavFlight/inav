#include <stdbool.h>
#include <stdint.h>
#include <limits.h>

#include "platform.h"

#include "common/maths.h"

#include "build/debug.h"

#include "drivers/time.h"

#include "fc/fc_core.h"
#include "fc/runtime_config.h"

#include "flight/imu.h"
#include "flight/mixer_profile.h"

#include "navigation/marker_guidance.h"
#include "navigation/navigation_vtol_mc_protection.h"

#include "sensors/sensors.h"

#ifdef USE_MARKER_GUIDANCE

typedef enum {
    MARKER_GUIDANCE_DEBUG_REASON_OK = 0,
    MARKER_GUIDANCE_DEBUG_REASON_DISABLED,
    MARKER_GUIDANCE_DEBUG_REASON_INVALID_TARGET,
    MARKER_GUIDANCE_DEBUG_REASON_STALE_TARGET,
    MARKER_GUIDANCE_DEBUG_REASON_OFFSET_TOO_LARGE,
    MARKER_GUIDANCE_DEBUG_REASON_DISARMED,
    MARKER_GUIDANCE_DEBUG_REASON_FAILSAFE,
    MARKER_GUIDANCE_DEBUG_REASON_NOT_MC,
    MARKER_GUIDANCE_DEBUG_REASON_NO_CONTEXT,
    MARKER_GUIDANCE_DEBUG_REASON_CALIBRATING,
    MARKER_GUIDANCE_DEBUG_REASON_LANDING_DETECTED,
    MARKER_GUIDANCE_DEBUG_REASON_MANUAL_TAKEOVER,
    MARKER_GUIDANCE_DEBUG_REASON_LOW_ALTITUDE,
    MARKER_GUIDANCE_DEBUG_REASON_LOST_HOLD_TIME,
    MARKER_GUIDANCE_DEBUG_REASON_VELOCITY_UNTRUSTED,
    MARKER_GUIDANCE_DEBUG_REASON_HORIZONTAL_SPEED,
    MARKER_GUIDANCE_DEBUG_REASON_ATTITUDE,
    MARKER_GUIDANCE_DEBUG_REASON_SETTLE_TIME,
    MARKER_GUIDANCE_DEBUG_REASON_RETRY_CLIMB,
    MARKER_GUIDANCE_DEBUG_REASON_FALLBACK,
    MARKER_GUIDANCE_DEBUG_REASON_VTOL_CAPTURE,
    MARKER_GUIDANCE_DEBUG_REASON_VTOL_RECOVERY,
    MARKER_GUIDANCE_DEBUG_REASON_POSITION_UNAVAILABLE,
    MARKER_GUIDANCE_DEBUG_REASON_WAIT_NEW_TARGET,
    MARKER_GUIDANCE_DEBUG_REASON_TARGET_CONFIRMATION,
} markerGuidanceDebugReason_e;

typedef enum {
    MARKER_GUIDANCE_DEBUG_FLAG_ENABLED             = 1U << 0,
    MARKER_GUIDANCE_DEBUG_FLAG_ARMED               = 1U << 1,
    MARKER_GUIDANCE_DEBUG_FLAG_MC_PROFILE          = 1U << 2,
    MARKER_GUIDANCE_DEBUG_FLAG_TARGET_VALID        = 1U << 3,
    MARKER_GUIDANCE_DEBUG_FLAG_TARGET_FRESH        = 1U << 4,
    MARKER_GUIDANCE_DEBUG_FLAG_TARGET_ACQUIRED     = 1U << 5,
    MARKER_GUIDANCE_DEBUG_FLAG_PL_MODE             = 1U << 6,
    MARKER_GUIDANCE_DEBUG_FLAG_CONTAINMENT_MODE    = 1U << 7,
    MARKER_GUIDANCE_DEBUG_FLAG_POSHOLD_CONTEXT     = 1U << 8,
    MARKER_GUIDANCE_DEBUG_FLAG_LAND_CONTEXT        = 1U << 9,
    MARKER_GUIDANCE_DEBUG_FLAG_MANUAL_TAKEOVER     = 1U << 10,
    MARKER_GUIDANCE_DEBUG_FLAG_FAILSAFE            = 1U << 11,
    MARKER_GUIDANCE_DEBUG_FLAG_CALIBRATING         = 1U << 12,
    MARKER_GUIDANCE_DEBUG_FLAG_LANDING_DETECTED    = 1U << 13,
    MARKER_GUIDANCE_DEBUG_FLAG_CORRECTION_APPLIED  = 1U << 14,
    MARKER_GUIDANCE_DEBUG_FLAG_HEADING_APPLIED     = 1U << 15,
    MARKER_GUIDANCE_DEBUG_FLAG_VELOCITY_TRUSTED    = 1U << 16,
    MARKER_GUIDANCE_DEBUG_FLAG_RETRY_SPEED_OK      = 1U << 17,
    MARKER_GUIDANCE_DEBUG_FLAG_RETRY_ATTITUDE_OK   = 1U << 18,
    MARKER_GUIDANCE_DEBUG_FLAG_SETTLE_ACTIVE       = 1U << 19,
    MARKER_GUIDANCE_DEBUG_FLAG_SETTLE_READY        = 1U << 20,
    MARKER_GUIDANCE_DEBUG_FLAG_DEADLINE_REACHED    = 1U << 21,
    MARKER_GUIDANCE_DEBUG_FLAG_LOW_ALT_SUPPRESSED  = 1U << 22,
    MARKER_GUIDANCE_DEBUG_FLAG_LOST_HOLD_XY_ACTIVE = 1U << 23,
    MARKER_GUIDANCE_DEBUG_FLAG_RETRY_ALT_USABLE    = 1U << 24,
    MARKER_GUIDANCE_DEBUG_FLAG_LOW_ALT_XY_LOCK     = 1U << 25,
    MARKER_GUIDANCE_DEBUG_FLAG_POSITION_TRUSTED    = 1U << 26,
    MARKER_GUIDANCE_DEBUG_FLAG_ALTITUDE_USABLE     = 1U << 27,
    MARKER_GUIDANCE_DEBUG_FLAG_AGL_USABLE          = 1U << 28,
    MARKER_GUIDANCE_DEBUG_FLAG_POSITION_TARGET_OWNED = 1U << 29,
    MARKER_GUIDANCE_DEBUG_FLAG_HEADING_LATCHED     = 1U << 30,
    MARKER_GUIDANCE_DEBUG_FLAG_HEADING_SAMPLE_REJECTED = 1U << 31,
} markerGuidanceDebugFlag_e;

typedef struct {
    int16_t receivedOffsetNorthCm;
    int16_t receivedOffsetEastCm;
    float offsetNorthCm;
    float offsetEastCm;
    float markerPositionNorthCm;
    float markerPositionEastCm;
    int32_t targetHeadingCd;
    uint16_t markerAglCm;
    uint32_t horizontalOffsetSquaredCm;
    timeMs_t capturedMs;
    uint32_t sequence;
    bool valid;
} markerGuidanceTargetCache_t;

typedef struct {
    timeMs_t releasedMs;
    bool blocked;
    bool checkAge;
} markerGuidanceRelease_t;

typedef struct {
    markerGuidanceState_e state;
    markerGuidanceTargetCache_t target;
    markerGuidanceContext_e activeContext;
    timeMs_t stateDeadlineMs;
    uint8_t retryCount;
    bool targetAcquiredInContext;
    bool headingLatched;
    int32_t latchedHeadingCd;
    uint32_t rejectedHeadingTargetSequence;
    uint32_t rejectedPositionTargetSequence;
    markerGuidanceRelease_t positionRelease;
    markerGuidanceRelease_t headingRelease;
    bool lastFreshMarkerWasLow;
    uint32_t lastLandExitTargetSequence;
    markerGuidanceRetrySettleState_t retrySettle;
    markerGuidanceRetrySettleState_t prelandingSettle;
    markerGuidanceAltitudeHoldState_t altitudeHold;
    markerGuidanceTargetConfirmationState_t targetConfirmation;
    timeMs_t confirmationHoldStartMs;
    bool confirmationHoldStarted;
    markerGuidanceCorrectionDirectionState_t correctionDirection;
    float retryStartAltitudeCm;
    float lostHoldPositionNorthCm;
    float lostHoldPositionEastCm;
    float resumePositionNorthCm;
    float resumePositionEastCm;
    float ownedPositionNorthCm;
    float ownedPositionEastCm;
    float requestedCorrectionNorthCm;
    float requestedCorrectionEastCm;
    uint8_t lastMspReason;
    bool retryStartAltitudeUsable;
    bool lostHoldPositionValid;
    bool confirmedMarkerTargetHeldAfterLoss;
    bool prelandingHeldTargetLoss;
    bool resumePositionValid;
    bool positionTargetOwned;
    uint8_t positionControllerRetargetAxes;
    bool landingSettleRetargetPending;
    bool headingOverrideApplied;
    bool vtolRecoveryPaused;
    bool recoveryHeadingLatched;
    int32_t recoveryHeadingCd;
    fpVector2_t observedVelocity;
    bool observedVelocityValid;
    bool observedPreviousSampleValid;
    markerGuidanceCaptureClock_t captureClock;
    markerGuidanceCaptureStatus_e captureStatus;
    uint32_t captureIntervalUs;
    uint32_t captureAgeMs;
} markerGuidanceRuntime_t;

static markerGuidanceRuntime_t markerGuidance;
static markerGuidanceEstimatorDebug_t estimatorDebug;
static bool estimatorCorrectionSinceDebug;
static bool markerCorrectionSinceDebug;
static void releaseGuidancePositionTarget(void);

static navMarkerGuidanceMode_e markerGuidanceMode(void)
{
    return (navMarkerGuidanceMode_e)navConfig()->general.marker_guidance_mode;
}

static bool markerGuidanceFeatureEnabled(void)
{
    return navConfig()->general.marker_guidance_source == NAV_MARKER_GUIDANCE_SOURCE_MSP &&
           markerGuidanceMode() != NAV_MARKER_GUIDANCE_MODE_OFF;
}

static bool markerGuidanceIsContainmentMode(void)
{
    return markerGuidanceMode() == NAV_MARKER_GUIDANCE_MODE_CONTAINMENT;
}

static bool markerGuidanceIsPlMode(void)
{
    return markerGuidanceMode() == NAV_MARKER_GUIDANCE_MODE_PL;
}

static bool isMcHoverCapableProfileActive(void)
{
    return STATE(MULTIROTOR) && !STATE(AIRPLANE);
}

static bool markerGuidanceIsPosholdContext(navigationFSMStateFlags_t navStateFlags)
{
    return (posControl.navState == NAV_STATE_POSHOLD_3D_IN_PROGRESS) ||
           ((navStateFlags & NAV_CTL_POS) && !(navStateFlags & NAV_CTL_LAND) && FLIGHT_MODE(NAV_POSHOLD_MODE));
}

static bool markerGuidanceIsLandContext(navigationFSMStateFlags_t navStateFlags)
{
    return ((navStateFlags & NAV_CTL_LAND) ||
            (posControl.navState == NAV_STATE_RTH_LOITER_PRIOR_TO_LANDING && navigationRTHAllowsLanding())) &&
           !STATE(AIRPLANE);
}

static bool markerGuidanceIsRthPrelandingContext(void)
{
    return posControl.navState == NAV_STATE_RTH_LOITER_PRIOR_TO_LANDING;
}

static bool markerGuidancePositionTakeoverActiveNow(void)
{
    return markerGuidancePositionTakeoverActive(posControl.flags.isAdjustingPosition);
}

static bool markerGuidanceAnyTakeoverActive(void)
{
    return markerGuidancePositionTakeoverActiveNow() ||
           posControl.flags.isAdjustingAltitude ||
           posControl.flags.isAdjustingHeading;
}

static bool markerGuidanceNavigationCaptureActive(navigationFSMStateFlags_t navStateFlags)
{
    // A manual mixer transition need not enter a NAV_MIXERAT state. Its output
    // recovery must finish before a fresh pose can reacquire XY or heading.
    return (navStateFlags & NAV_MIXERAT) || isMixerTransitionMixing ||
#ifdef USE_AUTO_TRANSITION
        mixerATIsActive() || mixerATOutputsAreSettling() ||
#endif
        STATE(NAV_CRUISE_BRAKING) || navigationVtolTransitionCaptureActive() ||
        navigationVtolMcProtectionPositionCaptureActive() ||
        (!markerGuidance.targetAcquiredInContext && navigationVtolMcProtectionPositionCapturePending(navStateFlags));
}

// Only the reported frame age is in the FC time domain, not the camera clock.
// Keep the release boundary until even the oldest acceptable packet is newer.
static void updateMarkerRelease(markerGuidanceRelease_t *release, bool blocked, timeMs_t nowMs)
{
    if (release->blocked && !blocked) {
        release->releasedMs = nowMs;
        release->checkAge = true;
    }
    release->blocked = blocked;
    if (release->checkAge && nowMs - release->releasedMs > navConfig()->general.marker_guidance_max_target_age_ms) {
        release->checkAge = false;
    }
}

static void updateMarkerReleases(timeMs_t nowMs, bool blockBoth)
{
    if (!markerGuidanceIsPlMode()) {
        return;
    }
    const bool bothWereBlocked = markerGuidance.positionRelease.blocked && markerGuidance.headingRelease.blocked;
    updateMarkerRelease(&markerGuidance.positionRelease, blockBoth || markerGuidancePositionTakeoverActiveNow(), nowMs);
    updateMarkerRelease(&markerGuidance.headingRelease, blockBoth || posControl.flags.isAdjustingHeading, nowMs);
    if (bothWereBlocked && (!markerGuidance.positionRelease.blocked || !markerGuidance.headingRelease.blocked)) {
        // Do not average poses from capture/recovery into a new reference.
        markerGuidanceResetTargetConfirmation(&markerGuidance.targetConfirmation);
    }
    if (markerGuidance.positionRelease.blocked) {
        // Never differentiate a post-release pose against a pre-takeover pose.
        markerGuidance.observedPreviousSampleValid = false;
        markerGuidance.observedVelocityValid = false;
    }
}

static bool markerFrameBlocked(const markerGuidanceRelease_t *release, timeMs_t nowMs, uint32_t ageMs)
{
    return release->blocked || (release->checkAge && ageMs > nowMs - release->releasedMs);
}

static markerGuidanceContext_e markerGuidanceSelectContext(navigationFSMStateFlags_t navStateFlags)
{
    if (!isMcHoverCapableProfileActive()) {
        return MARKER_GUIDANCE_CONTEXT_NONE;
    }

    switch (markerGuidanceMode()) {
    case NAV_MARKER_GUIDANCE_MODE_PL:
        if (markerGuidanceIsLandContext(navStateFlags)) {
            return MARKER_GUIDANCE_CONTEXT_LAND;
        }
        if (markerGuidanceIsPosholdContext(navStateFlags)) {
            return MARKER_GUIDANCE_CONTEXT_POSHOLD;
        }
        break;

    case NAV_MARKER_GUIDANCE_MODE_CONTAINMENT:
        if (markerGuidanceIsPosholdContext(navStateFlags)) {
            return MARKER_GUIDANCE_CONTEXT_POSHOLD;
        }
        break;

    default:
        break;
    }

    return MARKER_GUIDANCE_CONTEXT_NONE;
}

static void setMarkerGuidanceState(markerGuidanceState_e state)
{
    markerGuidance.state = state;
}

static void clearTargetCache(void)
{
    markerGuidance.target.receivedOffsetNorthCm = 0;
    markerGuidance.target.receivedOffsetEastCm = 0;
    markerGuidance.target.offsetNorthCm = 0.0f;
    markerGuidance.target.offsetEastCm = 0.0f;
    markerGuidance.target.markerPositionNorthCm = 0.0f;
    markerGuidance.target.markerPositionEastCm = 0.0f;
    markerGuidance.target.targetHeadingCd = 0;
    markerGuidance.target.markerAglCm = 0;
    markerGuidance.target.horizontalOffsetSquaredCm = 0;
    markerGuidance.target.capturedMs = 0;
    markerGuidance.target.sequence = 0;
    markerGuidance.target.valid = false;
}

static void clearContextRuntime(void)
{
    markerGuidance.observedVelocityValid = false;
    markerGuidance.observedPreviousSampleValid = false;
    markerGuidance.altitudeHold.active = false;
    markerGuidance.activeContext = MARKER_GUIDANCE_CONTEXT_NONE;
    markerGuidance.stateDeadlineMs = 0;
    markerGuidance.retryCount = 0;
    markerGuidance.targetAcquiredInContext = false;
    markerGuidance.headingLatched = false;
    markerGuidance.latchedHeadingCd = 0;
    markerGuidance.rejectedHeadingTargetSequence = 0;
    markerGuidance.rejectedPositionTargetSequence = 0;
    markerGuidance.positionRelease = (markerGuidanceRelease_t){0};
    markerGuidance.headingRelease = (markerGuidanceRelease_t){0};
    markerGuidance.confirmationHoldStarted = false;
    markerGuidance.lastFreshMarkerWasLow = false;
    markerGuidance.lastLandExitTargetSequence = markerGuidance.target.sequence;
    markerGuidanceResetRetrySettle(&markerGuidance.retrySettle);
    markerGuidanceResetRetrySettle(&markerGuidance.prelandingSettle);
    markerGuidanceResetTargetConfirmation(&markerGuidance.targetConfirmation);
    markerGuidanceResetCorrectionDirection(&markerGuidance.correctionDirection);
    markerGuidance.retryStartAltitudeCm = 0.0f;
    markerGuidance.retryStartAltitudeUsable = false;
    markerGuidance.lostHoldPositionNorthCm = 0.0f;
    markerGuidance.lostHoldPositionEastCm = 0.0f;
    markerGuidance.resumePositionNorthCm = 0.0f;
    markerGuidance.resumePositionEastCm = 0.0f;
    markerGuidance.ownedPositionNorthCm = 0.0f;
    markerGuidance.ownedPositionEastCm = 0.0f;
    markerGuidance.lostHoldPositionValid = false;
    markerGuidance.confirmedMarkerTargetHeldAfterLoss = false;
    markerGuidance.prelandingHeldTargetLoss = false;
    markerGuidance.resumePositionValid = false;
    markerGuidance.positionTargetOwned = false;
    markerGuidance.positionControllerRetargetAxes = MARKER_GUIDANCE_AXIS_NONE;
    markerGuidance.landingSettleRetargetPending = false;
    markerGuidance.requestedCorrectionNorthCm = 0.0f;
    markerGuidance.requestedCorrectionEastCm = 0.0f;
    markerGuidance.headingOverrideApplied = false;
    markerGuidance.vtolRecoveryPaused = false;
    markerGuidance.recoveryHeadingLatched = false;
    markerGuidance.recoveryHeadingCd = 0;
}

static void updateContextRuntime(markerGuidanceContext_e newContext)
{
    if (markerGuidance.activeContext == newContext) {
        return;
    }

    const bool recoveryWasPaused = markerGuidance.vtolRecoveryPaused;
    markerGuidance.altitudeHold.active = false;
    releaseGuidancePositionTarget();

    if (markerGuidance.activeContext == MARKER_GUIDANCE_CONTEXT_LAND) {
        // Re-entering LAND must wait for a new pose instead of reviving the previous context's heading latch.
        markerGuidance.lastLandExitTargetSequence = markerGuidance.target.sequence;
    }

    markerGuidance.activeContext = newContext;
    markerGuidance.confirmationHoldStarted = false;
    markerGuidance.stateDeadlineMs = 0;
    markerGuidance.retryCount = 0;
    markerGuidance.targetAcquiredInContext = false;
    markerGuidance.headingLatched = false;
    markerGuidance.latchedHeadingCd = 0;
    if (recoveryWasPaused) {
        markerGuidance.rejectedHeadingTargetSequence = markerGuidance.target.sequence;
        markerGuidance.rejectedPositionTargetSequence = markerGuidance.target.sequence;
    }
    markerGuidance.lastFreshMarkerWasLow = false;
    markerGuidanceResetRetrySettle(&markerGuidance.retrySettle);
    markerGuidanceResetRetrySettle(&markerGuidance.prelandingSettle);
    markerGuidanceResetCorrectionDirection(&markerGuidance.correctionDirection);
    markerGuidance.retryStartAltitudeCm = 0.0f;
    markerGuidance.retryStartAltitudeUsable = false;
    markerGuidance.lostHoldPositionNorthCm = 0.0f;
    markerGuidance.lostHoldPositionEastCm = 0.0f;
    markerGuidance.resumePositionNorthCm = 0.0f;
    markerGuidance.resumePositionEastCm = 0.0f;
    markerGuidance.ownedPositionNorthCm = 0.0f;
    markerGuidance.ownedPositionEastCm = 0.0f;
    markerGuidance.lostHoldPositionValid = false;
    markerGuidance.confirmedMarkerTargetHeldAfterLoss = false;
    markerGuidance.prelandingHeldTargetLoss = false;
    markerGuidance.resumePositionValid = false;
    markerGuidance.positionTargetOwned = false;
    markerGuidance.positionControllerRetargetAxes = MARKER_GUIDANCE_AXIS_NONE;
    markerGuidance.requestedCorrectionNorthCm = 0.0f;
    markerGuidance.requestedCorrectionEastCm = 0.0f;
    markerGuidance.headingOverrideApplied = false;
    markerGuidance.vtolRecoveryPaused = false;
    markerGuidance.recoveryHeadingLatched = false;
    markerGuidance.recoveryHeadingCd = 0;
}

static bool markerGuidanceTargetIsFresh(timeMs_t nowMs, markerGuidanceReason_e *reasonOut)
{
    if (!markerGuidance.target.valid) {
        if (reasonOut) {
            *reasonOut = MARKER_GUIDANCE_REASON_INVALID_TARGET;
        }
        return false;
    }

    if (!markerGuidanceSampleIsFresh(
            true,
            nowMs,
            markerGuidance.target.capturedMs,
            navConfig()->general.marker_guidance_max_target_age_ms)) {
        if (reasonOut) {
            *reasonOut = MARKER_GUIDANCE_REASON_STALE;
        }
        return false;
    }

    const uint16_t maxOffsetCm = navConfig()->general.marker_guidance_max_offset_cm;
    if (maxOffsetCm > 0 &&
        markerGuidance.target.horizontalOffsetSquaredCm > ((uint32_t)maxOffsetCm * maxOffsetCm)) {
        if (reasonOut) {
            *reasonOut = MARKER_GUIDANCE_REASON_OFFSET_TOO_LARGE;
        }
        return false;
    }

    if (reasonOut) {
        *reasonOut = MARKER_GUIDANCE_REASON_OK;
    }
    return true;
}

static bool markerGuidanceComputePositionTarget(markerGuidanceContext_e context, float *targetNOut, float *targetEOut)
{
    if (!targetNOut || !targetEOut || context == MARKER_GUIDANCE_CONTEXT_NONE) {
        return false;
    }

    const bool containmentMode = markerGuidanceIsContainmentMode() && (context == MARKER_GUIDANCE_CONTEXT_POSHOLD);
    const float desiredRelN = containmentMode ? navConfig()->general.marker_containment_hold_north_cm : 0.0f;
    const float desiredRelE = containmentMode ? navConfig()->general.marker_containment_hold_east_cm : 0.0f;
    const fpVector3_t *actualPosition = &navGetCurrentActualPositionAndVelocity()->pos;

    return markerGuidanceComputeHorizontalPositionTarget(
        actualPosition->x,
        actualPosition->y,
        markerGuidance.target.markerPositionNorthCm,
        markerGuidance.target.markerPositionEastCm,
        desiredRelN,
        desiredRelE,
        navConfig()->general.marker_guidance_radius_cm,
        targetNOut,
        targetEOut);
}

static uint16_t getRetryTimeoutMs(void)
{
    const uint16_t configuredRetryTimeoutMs = navConfig()->general.marker_guidance_retry_timeout_ms;
    if (configuredRetryTimeoutMs > 0) {
        return MAX(configuredRetryTimeoutMs, 100);
    }

    const uint16_t lostHoldMs = MAX(navConfig()->general.marker_guidance_lost_hold_time_ms, 100);
    const uint32_t autoTimeoutMs = (uint32_t)lostHoldMs * 2U;
    return (uint16_t)MAX(MIN(autoTimeoutMs, 60000U), 100U);
}

static float getRetryClimbRateCmS(void)
{
    const uint16_t retryTimeoutMs = getRetryTimeoutMs();
    const float retryTimeoutS = retryTimeoutMs / 1000.0f;
    const float climbRate = navConfig()->general.marker_guidance_retry_altitude_cm / retryTimeoutS;
    return constrainf(climbRate, 20.0f, navConfig()->mc.max_auto_climb_rate);
}

static bool markerGuidanceRetrySuppressedByAltitude(void)
{
    const uint16_t retryMinAltitudeCm = navConfig()->general.marker_guidance_retry_min_alt_cm;
    // EST_USABLE AGL may only be global altitude minus the last surface offset.
    // It must not claim touchdown proximity when the marker is still higher.
    return markerGuidanceRetryIsSuppressedByAltitude(
        retryMinAltitudeCm,
        posControl.flags.estAglStatus == EST_TRUSTED,
        posControl.actualState.agl.pos.z,
        markerGuidance.lastFreshMarkerWasLow);
}

static void clearLostHoldPosition(void)
{
    markerGuidance.lostHoldPositionValid = false;
    markerGuidance.confirmedMarkerTargetHeldAfterLoss = false;
    markerGuidance.prelandingHeldTargetLoss = false;
}

static void preserveNavigationPositionTarget(void)
{
    if (markerGuidance.positionTargetOwned) {
        if (posControl.desiredState.pos.x == markerGuidance.ownedPositionNorthCm &&
            posControl.desiredState.pos.y == markerGuidance.ownedPositionEastCm) {
            return;
        }
    } else if (markerGuidance.resumePositionValid) {
        return;
    }

    markerGuidance.resumePositionNorthCm = posControl.desiredState.pos.x;
    markerGuidance.resumePositionEastCm = posControl.desiredState.pos.y;
    markerGuidance.resumePositionValid = true;
}

static void applyGuidancePositionTarget(float targetNorthCm, float targetEastCm)
{
    preserveNavigationPositionTarget();

    markerGuidance.ownedPositionNorthCm = targetNorthCm;
    markerGuidance.ownedPositionEastCm = targetEastCm;
    markerGuidance.positionTargetOwned = true;

    fpVector3_t targetPosition = posControl.desiredState.pos;
    targetPosition.x = targetNorthCm;
    targetPosition.y = targetEastCm;
    setDesiredPosition(&targetPosition, 0, NAV_POS_UPDATE_XY);
}

static void releaseGuidancePositionTarget(void)
{
    const bool releasesLandingTarget = markerGuidance.positionTargetOwned &&
        markerGuidance.activeContext == MARKER_GUIDANCE_CONTEXT_LAND;

    markerGuidance.positionControllerRetargetAxes = MARKER_GUIDANCE_AXIS_NONE;
    markerGuidanceResetCorrectionDirection(&markerGuidance.correctionDirection);

    if (!markerGuidance.positionTargetOwned && !markerGuidance.resumePositionValid) {
        clearLostHoldPosition();
        return;
    }

    preserveNavigationPositionTarget();

    if (markerGuidance.resumePositionValid) {
        fpVector3_t resumePosition = posControl.desiredState.pos;
        resumePosition.x = markerGuidance.resumePositionNorthCm;
        resumePosition.y = markerGuidance.resumePositionEastCm;
        setDesiredPosition(&resumePosition, 0, NAV_POS_UPDATE_XY);
    }

    clearLostHoldPosition();
    markerGuidance.resumePositionValid = false;
    markerGuidance.positionTargetOwned = false;
    markerGuidance.positionControllerRetargetAxes = MARKER_GUIDANCE_AXIS_NONE;
    markerGuidance.requestedCorrectionNorthCm = 0.0f;
    markerGuidance.requestedCorrectionEastCm = 0.0f;

    if (releasesLandingTarget) {
        // A restored GPS Home/mission target needs its own VTOL settle pass.
        navigationVtolMcProtectionResetLandingSettle();
    }
}

static void suspendPositionAcquisitionUntilNewSample(void)
{
    releaseGuidancePositionTarget();
    markerGuidance.targetAcquiredInContext = false;
    markerGuidance.rejectedPositionTargetSequence = markerGuidance.target.sequence;
    markerGuidance.stateDeadlineMs = 0;
    markerGuidance.retryCount = 0;
    markerGuidance.lastFreshMarkerWasLow = false;
    markerGuidanceResetRetrySettle(&markerGuidance.retrySettle);
    markerGuidanceResetRetrySettle(&markerGuidance.prelandingSettle);
}

static void suspendHeadingAcquisitionUntilNewSample(void)
{
    markerGuidance.headingLatched = false;
    markerGuidance.rejectedHeadingTargetSequence = markerGuidance.target.sequence;
    markerGuidance.recoveryHeadingLatched = false;
}

static void captureLostHoldPosition(void)
{
    const fpVector3_t *actualPosition = &navGetCurrentActualPositionAndVelocity()->pos;

    markerGuidance.positionControllerRetargetAxes = MARKER_GUIDANCE_AXIS_NONE;
    markerGuidanceResetCorrectionDirection(&markerGuidance.correctionDirection);
    markerGuidance.lostHoldPositionNorthCm = actualPosition->x;
    markerGuidance.lostHoldPositionEastCm = actualPosition->y;
    markerGuidance.lostHoldPositionValid = true;
    markerGuidance.confirmedMarkerTargetHeldAfterLoss = false;
    markerGuidance.prelandingHeldTargetLoss = false;
    applyGuidancePositionTarget(actualPosition->x, actualPosition->y);
}

static void captureConfirmedMarkerHoldPosition(void)
{
    const fpVector3_t *actualPosition = &navGetCurrentActualPositionAndVelocity()->pos;
    const bool markerTargetOwned = markerGuidance.positionTargetOwned;
    float holdNorthCm;
    float holdEastCm;

    // A confirmed static landing marker remains a better LAND fallback than
    // returning to a GPS target that may be metres away. POSH uses this only
    // near touchdown; its ordinary loss behavior still brakes in place.
    markerGuidanceSelectLowAltitudeHoldPosition(
        markerTargetOwned,
        markerGuidance.ownedPositionNorthCm,
        markerGuidance.ownedPositionEastCm,
        actualPosition->x,
        actualPosition->y,
        &holdNorthCm,
        &holdEastCm);

    markerGuidance.positionControllerRetargetAxes = MARKER_GUIDANCE_AXIS_NONE;
    if (!markerTargetOwned) {
        markerGuidanceResetCorrectionDirection(&markerGuidance.correctionDirection);
    }
    markerGuidance.lostHoldPositionNorthCm = holdNorthCm;
    markerGuidance.lostHoldPositionEastCm = holdEastCm;
    markerGuidance.lostHoldPositionValid = true;
    markerGuidance.confirmedMarkerTargetHeldAfterLoss = markerTargetOwned;
    applyGuidancePositionTarget(holdNorthCm, holdEastCm);
}

static void applyLostHoldPosition(void)
{
    if (markerGuidance.lostHoldPositionValid) {
        const fpVector3_t *actualPosition = &navGetCurrentActualPositionAndVelocity()->pos;
        const float correctionNorthCm = markerGuidance.lostHoldPositionNorthCm - actualPosition->x;
        const float correctionEastCm = markerGuidance.lostHoldPositionEastCm - actualPosition->y;

        markerGuidance.requestedCorrectionNorthCm = correctionNorthCm;
        markerGuidance.requestedCorrectionEastCm = correctionEastCm;

        if (markerGuidance.confirmedMarkerTargetHeldAfterLoss) {
            const uint8_t previouslyValidAxes = markerGuidanceCorrectionDirectionValidAxes(
                &markerGuidance.correctionDirection);
            const uint8_t crossedAxes = markerGuidanceCorrectionCrossedTargetAxes(
                &markerGuidance.correctionDirection,
                navConfig()->general.marker_guidance_radius_cm,
                correctionNorthCm,
                correctionEastCm);
            const uint8_t currentlyValidAxes = markerGuidanceCorrectionDirectionValidAxes(
                &markerGuidance.correctionDirection);
            const float alignmentRadiusCm = navConfig()->general.marker_guidance_radius_cm;
            const bool correctionRequired =
                (correctionNorthCm * correctionNorthCm) +
                (correctionEastCm * correctionEastCm) > alignmentRadiusCm * alignmentRadiusCm;
            markerGuidance.positionControllerRetargetAxes |= markerGuidancePositionControllerReconcileAxes(
                correctionRequired,
                true,
                previouslyValidAxes,
                currentlyValidAxes,
                crossedAxes);
        }

        applyGuidancePositionTarget(
            markerGuidance.lostHoldPositionNorthCm,
            markerGuidance.lostHoldPositionEastCm);
    }
}

static void setMarkerFallbackNormalLandState(timeMs_t nowMs)
{
    if (navConfig()->general.marker_guidance_low_alt_lock_xy) {
        if (!markerGuidance.lostHoldPositionValid) {
            captureConfirmedMarkerHoldPosition();
        }
        applyLostHoldPosition();
    } else {
        releaseGuidancePositionTarget();
    }

    markerGuidanceResetRetrySettle(&markerGuidance.retrySettle);
    markerGuidance.stateDeadlineMs = nowMs + MAX(
        navConfig()->general.marker_guidance_lost_hold_time_ms,
        100U);
    setMarkerGuidanceState(MARKER_GUIDANCE_FALLBACK_NORMAL_LAND);
}

static void setLostHoldState(timeMs_t nowMs)
{
    markerGuidanceResetRetrySettle(&markerGuidance.retrySettle);
    setMarkerGuidanceState(MARKER_GUIDANCE_TARGET_LOST_HOLD);
    markerGuidance.stateDeadlineMs = nowMs + MAX(navConfig()->general.marker_guidance_lost_hold_time_ms, 100U);
}

static void startLostTargetHold(timeMs_t nowMs)
{
    if (markerGuidance.activeContext == MARKER_GUIDANCE_CONTEXT_LAND &&
        markerGuidanceShouldKeepConfirmedLandTarget(
            navConfig()->general.marker_guidance_low_alt_lock_xy,
            markerGuidance.positionTargetOwned)) {
        captureConfirmedMarkerHoldPosition();
    } else {
        // Outside an explicitly protected LAND, stop the stale correction and brake in place.
        captureLostHoldPosition();
    }
    setLostHoldState(nowMs);
}

static void setClimbRetryState(timeMs_t nowMs)
{
    markerGuidanceResetRetrySettle(&markerGuidance.retrySettle);
    markerGuidance.retryStartAltitudeCm = navGetCurrentActualPositionAndVelocity()->pos.z;
    markerGuidance.retryStartAltitudeUsable = posControl.flags.estAltStatus >= EST_USABLE;
    setMarkerGuidanceState(MARKER_GUIDANCE_CLIMB_AND_RETRY);
    markerGuidance.stateDeadlineMs = nowMs + getRetryTimeoutMs();
}

static bool markerGuidanceRetryIsSettled(timeMs_t nowMs)
{
    const uint16_t maxAbsAttitudeDeciDeg = MAX(ABS(attitude.values.roll), ABS(attitude.values.pitch));
    const uint16_t speedLimitCmS = markerGuidanceRetrySettleSpeedLimit(navConfig()->mc.braking_disengage_speed);
    const bool conditionsMet = markerGuidanceRetrySettleConditionsMet(
        posControl.flags.estVelStatus == EST_TRUSTED,
        posControl.actualState.velXY,
        maxAbsAttitudeDeciDeg,
        speedLimitCmS);

    return markerGuidanceUpdateRetrySettle(&markerGuidance.retrySettle, conditionsMet, nowMs);
}

static bool markerGuidanceTargetConfirmationPending(timeMs_t nowMs)
{
    if (!markerGuidance.targetConfirmation.active) {
        return false;
    }

    if (!markerGuidanceSampleIsFresh(
            true,
            nowMs,
            markerGuidance.targetConfirmation.lastSampleMs,
            navConfig()->general.marker_guidance_max_target_age_ms)) {
        markerGuidanceResetTargetConfirmation(&markerGuidance.targetConfirmation);
        return false;
    }

    return true;
}

static bool markerConfirmationBlocksDescent(timeMs_t nowMs)
{
    if (!markerGuidanceTargetConfirmationPending(nowMs)) {
        return false;
    }
    // A stream of inconsistent candidates must not renew the pause on every
    // frame. Keep checking candidates even after this landing's budget expires.
    if (!markerGuidance.confirmationHoldStarted) {
        markerGuidance.confirmationHoldStarted = true;
        markerGuidance.confirmationHoldStartMs = nowMs;
    }
    return nowMs - markerGuidance.confirmationHoldStartMs < navConfig()->general.marker_guidance_lost_hold_time_ms;
}

static bool markerGuidanceRthPrelandingXyReady(timeMs_t nowMs)
{
    if (!markerGuidanceIsRthPrelandingContext()) {
        return true;
    }

    if (markerGuidance.prelandingHeldTargetLoss &&
        markerGuidance.state == MARKER_GUIDANCE_TARGET_LOST_HOLD &&
        markerGuidance.confirmedMarkerTargetHeldAfterLoss &&
        markerGuidance.lostHoldPositionValid) {
        const fpVector3_t *actualPosition = &navGetCurrentActualPositionAndVelocity()->pos;
        const float northErrorCm = markerGuidance.lostHoldPositionNorthCm - actualPosition->x;
        const float eastErrorCm = markerGuidance.lostHoldPositionEastCm - actualPosition->y;
        return markerGuidancePrelandingHeldTargetReady(
            markerGuidanceDeadlineReached(nowMs, markerGuidance.stateDeadlineMs),
            markerConfirmationBlocksDescent(nowMs),
            posControl.flags.estPosStatus >= EST_USABLE,
            posControl.flags.estVelStatus == EST_TRUSTED,
            posControl.actualState.velXY,
            markerGuidanceRetrySettleSpeedLimit(navConfig()->mc.braking_disengage_speed),
            northErrorCm * northErrorCm + eastErrorCm * eastErrorCm,
            markerGuidance.target.markerAglCm,
            navConfig()->general.marker_guidance_radius_cm);
    }

    return markerGuidancePrelandingXyReady(
        markerGuidanceTargetIsFresh(nowMs, NULL),
        markerGuidance.targetAcquiredInContext,
        markerGuidance.positionTargetOwned,
        markerConfirmationBlocksDescent(nowMs),
        posControl.flags.estVelStatus == EST_TRUSTED,
        posControl.actualState.velXY,
        markerGuidanceRetrySettleSpeedLimit(navConfig()->mc.braking_disengage_speed),
        markerGuidance.target.horizontalOffsetSquaredCm,
        markerGuidance.target.markerAglCm,
        navConfig()->general.marker_guidance_radius_cm);
}

static bool markerGuidanceUpdateRthPrelandingSettle(timeMs_t nowMs)
{
    if (!markerGuidanceIsPlMode() || !markerGuidanceIsRthPrelandingContext()) {
        markerGuidanceResetRetrySettle(&markerGuidance.prelandingSettle);
        return true;
    }

    const bool confirmationPending = markerConfirmationBlocksDescent(nowMs);
    const bool targetFresh = markerGuidanceTargetIsFresh(nowMs, NULL) &&
        markerGuidanceHeadingSampleAllowed(markerGuidance.target.sequence, markerGuidance.rejectedPositionTargetSequence);

    // Unconfirmed observations can only delay descent for a bounded time.
    // Without a visible target, RTH retains its original landing behavior.
    if (!targetFresh && !confirmationPending && !markerGuidance.prelandingHeldTargetLoss) {
        markerGuidanceResetRetrySettle(&markerGuidance.prelandingSettle);
        return true;
    }

    if (markerGuidanceAnyTakeoverActive()) {
        markerGuidanceResetRetrySettle(&markerGuidance.prelandingSettle);
        return true;
    }

    const bool xyReady = markerGuidanceRthPrelandingXyReady(nowMs);
    const bool headingReady = (markerGuidance.prelandingHeldTargetLoss && !markerGuidance.headingLatched) ||
        (markerGuidance.headingLatched &&
         ABS(wrap_18000(markerGuidance.latchedHeadingCd - posControl.actualState.yaw)) < DEGREES_TO_CENTIDEGREES(15));

    return markerGuidanceUpdateRetrySettle(
        &markerGuidance.prelandingSettle,
        xyReady && headingReady,
        nowMs);
}

static markerGuidanceDebugReason_e markerGuidanceDebugReason(
    bool targetFresh,
    markerGuidanceReason_e freshnessReason,
    bool velocityTrusted,
    bool retrySpeedOk,
    bool retryAttitudeOk,
    bool settleReady,
    bool deadlineReached,
    bool lowAltitudeSuppressed,
    bool vtolCaptureActive,
    bool vtolRecoveryActive,
    bool positionEstimateUsable,
    bool positionSampleAllowed,
    bool targetConfirmationPending)
{
    if (!markerGuidanceFeatureEnabled()) {
        return MARKER_GUIDANCE_DEBUG_REASON_DISABLED;
    }
    if (!ARMING_FLAG(ARMED)) {
        return MARKER_GUIDANCE_DEBUG_REASON_DISARMED;
    }
    if (FLIGHT_MODE(FAILSAFE_MODE)) {
        return MARKER_GUIDANCE_DEBUG_REASON_FAILSAFE;
    }
    if (areSensorsCalibrating()) {
        return MARKER_GUIDANCE_DEBUG_REASON_CALIBRATING;
    }
    if (STATE(LANDING_DETECTED)) {
        return MARKER_GUIDANCE_DEBUG_REASON_LANDING_DETECTED;
    }
    if (vtolRecoveryActive) {
        return MARKER_GUIDANCE_DEBUG_REASON_VTOL_RECOVERY;
    }
    if (!positionEstimateUsable) {
        return MARKER_GUIDANCE_DEBUG_REASON_POSITION_UNAVAILABLE;
    }
    if (targetConfirmationPending) {
        return MARKER_GUIDANCE_DEBUG_REASON_TARGET_CONFIRMATION;
    }
    if (!markerGuidance.target.valid || freshnessReason == MARKER_GUIDANCE_REASON_INVALID_TARGET) {
        return MARKER_GUIDANCE_DEBUG_REASON_INVALID_TARGET;
    }
    if (!targetFresh) {
        if (freshnessReason == MARKER_GUIDANCE_REASON_OFFSET_TOO_LARGE) {
            return MARKER_GUIDANCE_DEBUG_REASON_OFFSET_TOO_LARGE;
        }

        const bool handlingPlTargetLoss = markerGuidanceIsPlMode() &&
            markerGuidance.targetAcquiredInContext &&
            (markerGuidance.state == MARKER_GUIDANCE_TARGET_LOST_HOLD ||
             markerGuidance.state == MARKER_GUIDANCE_CLIMB_AND_RETRY ||
             markerGuidance.state == MARKER_GUIDANCE_FALLBACK_NORMAL_LAND);
        if (!handlingPlTargetLoss) {
            return MARKER_GUIDANCE_DEBUG_REASON_STALE_TARGET;
        }
    }
    if (!isMcHoverCapableProfileActive()) {
        return MARKER_GUIDANCE_DEBUG_REASON_NOT_MC;
    }
    if (markerGuidance.activeContext == MARKER_GUIDANCE_CONTEXT_NONE) {
        return MARKER_GUIDANCE_DEBUG_REASON_NO_CONTEXT;
    }
    if (markerGuidanceAnyTakeoverActive()) {
        return MARKER_GUIDANCE_DEBUG_REASON_MANUAL_TAKEOVER;
    }
    if (targetFresh && !positionSampleAllowed) {
        return MARKER_GUIDANCE_DEBUG_REASON_WAIT_NEW_TARGET;
    }
    if (vtolCaptureActive) {
        return MARKER_GUIDANCE_DEBUG_REASON_VTOL_CAPTURE;
    }
    if (lowAltitudeSuppressed) {
        return MARKER_GUIDANCE_DEBUG_REASON_LOW_ALTITUDE;
    }
    if (markerGuidance.state == MARKER_GUIDANCE_CLIMB_AND_RETRY) {
        return MARKER_GUIDANCE_DEBUG_REASON_RETRY_CLIMB;
    }
    if (markerGuidance.state == MARKER_GUIDANCE_FALLBACK_NORMAL_LAND) {
        return MARKER_GUIDANCE_DEBUG_REASON_FALLBACK;
    }
    if (markerGuidance.state != MARKER_GUIDANCE_TARGET_LOST_HOLD) {
        return MARKER_GUIDANCE_DEBUG_REASON_OK;
    }
    if (!deadlineReached) {
        return MARKER_GUIDANCE_DEBUG_REASON_LOST_HOLD_TIME;
    }
    if (!velocityTrusted) {
        return MARKER_GUIDANCE_DEBUG_REASON_VELOCITY_UNTRUSTED;
    }
    if (!retrySpeedOk) {
        return MARKER_GUIDANCE_DEBUG_REASON_HORIZONTAL_SPEED;
    }
    if (!retryAttitudeOk) {
        return MARKER_GUIDANCE_DEBUG_REASON_ATTITUDE;
    }
    if (!settleReady) {
        return MARKER_GUIDANCE_DEBUG_REASON_SETTLE_TIME;
    }

    return MARKER_GUIDANCE_DEBUG_REASON_OK;
}

static uint32_t markerGuidancePackSigned16(int32_t low, int32_t high)
{
    const uint16_t lowPacked = (uint16_t)(int16_t)constrain(low, INT16_MIN, INT16_MAX);
    const uint16_t highPacked = (uint16_t)(int16_t)constrain(high, INT16_MIN, INT16_MAX);
    return (uint32_t)lowPacked | ((uint32_t)highPacked << 16);
}

void markerGuidanceReset(void)
{
    estimatorCorrectionSinceDebug = false;
    markerCorrectionSinceDebug = false;
    markerGuidance.captureClock = (markerGuidanceCaptureClock_t){0};
    markerGuidance.captureStatus = MARKER_CAPTURE_NONE;
    markerGuidance.captureIntervalUs = 0;
    markerGuidance.captureAgeMs = 0;
    markerGuidance.observedVelocity = (fpVector2_t){0};
    releaseGuidancePositionTarget();
    clearTargetCache();
    clearContextRuntime();
    setMarkerGuidanceState(MARKER_GUIDANCE_IDLE);
}

void markerGuidanceUpdate(navigationFSMStateFlags_t navStateFlags)
{
    const timeMs_t nowMs = millis();
    markerGuidance.requestedCorrectionNorthCm = 0.0f;
    markerGuidance.requestedCorrectionEastCm = 0.0f;
    markerGuidance.headingOverrideApplied = false;

    if (!markerGuidanceFeatureEnabled()) {
        markerGuidanceReset();
        return;
    }

    if (!ARMING_FLAG(ARMED) || FLIGHT_MODE(FAILSAFE_MODE) || areSensorsCalibrating() || STATE(LANDING_DETECTED)) {
        markerGuidanceReset();
        return;
    }

    if (!isMcHoverCapableProfileActive()) {
        releaseGuidancePositionTarget();
        clearContextRuntime();
        updateMarkerReleases(nowMs, true);
        // A pose observed in FW must not become an MC guidance
        // target after a profile switch without a new post-switch observation.
        markerGuidance.rejectedPositionTargetSequence = markerGuidance.target.sequence;
        markerGuidance.rejectedHeadingTargetSequence = markerGuidance.target.sequence;
        setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
        return;
    }

    markerGuidanceReason_e freshnessReason = MARKER_GUIDANCE_REASON_OK;
    const bool targetFresh = markerGuidanceTargetIsFresh(nowMs, &freshnessReason);

    const bool positionEstimateUsable = posControl.flags.estPosStatus >= EST_USABLE;
    const markerGuidanceContext_e selectedContext = markerGuidanceSelectContext(navStateFlags);
    const bool positionTakeover = markerGuidancePositionTakeoverActiveNow();

    // GetLandControl is only called by LAND. Invalidate here as well, so a
    // pilot/mode/recovery interruption cannot revive an earlier altitude lock.
    if (!(navStateFlags & NAV_CTL_LAND) || (navStateFlags & NAV_CTL_EMERG) ||
        positionTakeover || posControl.flags.isAdjustingAltitude || posControl.flags.isTerrainFollowEnabled ||
        posControl.flags.estAltStatus < EST_USABLE || !positionEstimateUsable ||
        navigationVtolMcProtectionGuidanceRecoveryActive() ||
        (markerGuidance.altitudeHold.active &&
            (posControl.flags.rocToAltMode != ROC_TO_ALT_TARGET ||
             posControl.desiredState.pos.z != markerGuidance.altitudeHold.altitudeCm))) {
        markerGuidance.altitudeHold.active = false;
    }

    updateContextRuntime(selectedContext);

    const bool captureActive = markerGuidanceNavigationCaptureActive(navStateFlags);
    const bool vtolRecoveryRequested = navigationVtolMcProtectionGuidanceRecoveryActive();
    updateMarkerReleases(nowMs, captureActive || vtolRecoveryRequested || !positionEstimateUsable);

    if (posControl.flags.isAdjustingHeading) {
        // Do not restore a cached marker heading when the pilot releases yaw.
        // A subsequent marker packet explicitly returns heading ownership to PL.
        suspendHeadingAcquisitionUntilNewSample();
    }

    if (selectedContext == MARKER_GUIDANCE_CONTEXT_NONE) {
        markerGuidance.vtolRecoveryPaused = false;
        markerGuidance.recoveryHeadingLatched = false;
        setMarkerGuidanceState(targetFresh ? MARKER_GUIDANCE_STANDBY : MARKER_GUIDANCE_IDLE);
        return;
    }

    if (captureActive) {
        // Braking/capture owns XY and yaw, including post-transition mission LAND.
        // A pose from this phase must not be replayed as soon as capture ends.
        suspendPositionAcquisitionUntilNewSample();
        suspendHeadingAcquisitionUntilNewSample();
        markerGuidance.vtolRecoveryPaused = false;
        markerGuidance.recoveryHeadingLatched = false;
        setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
        return;
    }

    if (!positionEstimateUsable) {
        suspendPositionAcquisitionUntilNewSample();
        suspendHeadingAcquisitionUntilNewSample();
        markerGuidance.vtolRecoveryPaused = false;
        markerGuidance.recoveryHeadingLatched = false;
        setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
        return;
    }

    const bool recoveryWasPaused = markerGuidance.vtolRecoveryPaused;
    const bool targetBelongsToContext = selectedContext != MARKER_GUIDANCE_CONTEXT_LAND ||
        markerGuidanceLandSampleIsNewForContext(
            markerGuidance.target.sequence,
            markerGuidance.lastLandExitTargetSequence);
    const bool vtolCaptureBlocksAcquisition = navigationVtolMcProtectionPositionCaptureActive() ||
        (!markerGuidance.targetAcquiredInContext &&
         navigationVtolMcProtectionPositionCapturePending(navStateFlags));
    const bool navigationBlocksMarkerAcquisition = STATE(NAV_CRUISE_BRAKING) || vtolCaptureBlocksAcquisition;
    const bool rthPrelandingHeadingReady = !markerGuidanceIsRthPrelandingContext() ||
        markerGuidanceRthPrelandingXyReady(nowMs);

    // Position and heading ownership are independent. Roll/pitch releases XY,
    // while a fresh marker heading can still be acquired unless yaw itself is
    // under pilot control or another horizontal navigation owner is active.
    if (markerGuidanceIsPlMode() &&
        (selectedContext == MARKER_GUIDANCE_CONTEXT_POSHOLD || selectedContext == MARKER_GUIDANCE_CONTEXT_LAND) &&
        targetFresh && targetBelongsToContext && !recoveryWasPaused && !vtolRecoveryRequested &&
        !navigationBlocksMarkerAcquisition && !posControl.flags.isAdjustingHeading &&
        rthPrelandingHeadingReady &&
        markerGuidanceHeadingSampleAllowed(markerGuidance.target.sequence, markerGuidance.rejectedHeadingTargetSequence)) {
        markerGuidance.headingLatched = true;
        markerGuidance.latchedHeadingCd = markerGuidance.target.targetHeadingCd;
        markerGuidance.rejectedHeadingTargetSequence = 0;
    }

    if (positionTakeover) {
        suspendPositionAcquisitionUntilNewSample();
        markerGuidance.vtolRecoveryPaused = false;
        markerGuidance.recoveryHeadingLatched = false;
        setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
        return;
    }

    if (vtolRecoveryRequested && !markerGuidance.targetAcquiredInContext) {
        // Recovery also owns navigation before the first marker acquisition.
        // Do not let a pose received while tilted start a new XY chase.
        suspendPositionAcquisitionUntilNewSample();
        suspendHeadingAcquisitionUntilNewSample();
        setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
        return;
    }

    markerGuidance.vtolRecoveryPaused = markerGuidanceVtolRecoveryShouldPause(
        vtolRecoveryRequested,
        markerGuidance.targetAcquiredInContext,
        selectedContext);

    if (markerGuidance.vtolRecoveryPaused) {
        // Stop chasing the marker while the attitude controller is recovering.
        // The fixed current-position target lets the normal MC controller brake
        // without reactivating the ordinary VTOL entry capture on PL movement.
        if (!recoveryWasPaused || !markerGuidance.lostHoldPositionValid) {
            captureLostHoldPosition();
        } else {
            applyLostHoldPosition();
        }

        if (markerGuidanceIsPlMode() && !posControl.flags.isAdjustingHeading && !markerGuidance.recoveryHeadingLatched) {
            markerGuidance.recoveryHeadingCd = posControl.actualState.yaw;
            markerGuidance.recoveryHeadingLatched = true;
        }

        markerGuidance.stateDeadlineMs = 0;
        markerGuidanceResetRetrySettle(&markerGuidance.retrySettle);
        markerGuidanceResetRetrySettle(&markerGuidance.prelandingSettle);
        setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
        return;
    }

    if (recoveryWasPaused) {
        // A pose observed before recovery finished may have been measured while
        // the vehicle was tilted. Hold the recovered XY/yaw until a new packet
        // confirms that the marker is visible from the settled attitude.
        markerGuidance.rejectedPositionTargetSequence = markerGuidance.target.sequence;
        markerGuidance.rejectedHeadingTargetSequence = markerGuidance.target.sequence;
        if (markerGuidance.recoveryHeadingLatched) {
            markerGuidance.headingLatched = true;
            markerGuidance.latchedHeadingCd = markerGuidance.recoveryHeadingCd;
        }
        startLostTargetHold(nowMs);
    }
    markerGuidance.recoveryHeadingLatched = false;

    const bool positionSampleAllowed = markerGuidanceHeadingSampleAllowed(
        markerGuidance.target.sequence,
        markerGuidance.rejectedPositionTargetSequence);

    const bool positionTargetAllowed = markerGuidancePositionTargetAllowed(
        navStateFlags & NAV_CTL_POS,
        positionEstimateUsable,
        STATE(NAV_CRUISE_BRAKING),
        vtolCaptureBlocksAcquisition,
        positionTakeover);
    if (targetFresh && targetBelongsToContext && positionSampleAllowed && !positionTargetAllowed) {
        // Braking/capture owns the complete horizontal guidance path, including
        // marker yaw acquisition. Require a later packet after that owner exits.
        suspendPositionAcquisitionUntilNewSample();
        setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
        return;
    }

    if (markerGuidanceTargetCanBeAcquired(
            targetFresh,
            targetBelongsToContext,
            positionSampleAllowed,
            positionTargetAllowed)) {
        const bool startsLandingTargetOwnership = selectedContext == MARKER_GUIDANCE_CONTEXT_LAND &&
            !markerGuidance.positionTargetOwned;
        const markerGuidanceState_e correctionState = selectedContext == MARKER_GUIDANCE_CONTEXT_LAND ?
            MARKER_GUIDANCE_LAND_CORRECTION : MARKER_GUIDANCE_POSHOLD_CORRECTION;
        // A missed pose did not hand XY to another controller while we kept
        // pursuing the confirmed marker. Preserve its wind compensation on
        // return, but not after braking in place, recovery or a retry climb.
        // A confirmed target replacement still queues reconciliation in MSP.
        const bool resumesConfirmedMarkerHold = markerGuidance.confirmedMarkerTargetHeldAfterLoss &&
            markerGuidance.lostHoldPositionValid &&
            (markerGuidance.state == MARKER_GUIDANCE_TARGET_LOST_HOLD ||
             markerGuidance.state == MARKER_GUIDANCE_FALLBACK_NORMAL_LAND) &&
            markerGuidance.stateDeadlineMs != 0 &&
            !markerGuidanceDeadlineReached(nowMs, markerGuidance.stateDeadlineMs);
        const bool markerTargetContinuouslyOwned = markerGuidanceTargetOwnershipIsContinuous(
            markerGuidance.targetAcquiredInContext,
            markerGuidance.positionTargetOwned,
            markerGuidance.state == correctionState || resumesConfirmedMarkerHold,
            markerGuidance.state == MARKER_GUIDANCE_STANDBY);
        clearLostHoldPosition();
        markerGuidance.prelandingHeldTargetLoss = false;
        markerGuidance.stateDeadlineMs = 0;
        markerGuidance.targetAcquiredInContext = true;
        markerGuidance.rejectedPositionTargetSequence = 0;
        markerGuidanceResetRetrySettle(&markerGuidance.retrySettle);

        if (markerGuidanceIsPlMode() && selectedContext == MARKER_GUIDANCE_CONTEXT_LAND) {

            const uint16_t retryMinAltitudeCm = navConfig()->general.marker_guidance_retry_min_alt_cm;
            markerGuidance.lastFreshMarkerWasLow = retryMinAltitudeCm > 0 &&
                markerGuidance.target.markerAglCm <= retryMinAltitudeCm;
        }

        float targetNorthCm = 0.0f;
        float targetEastCm = 0.0f;
        const bool correctionRequired = markerGuidanceComputePositionTarget(
            selectedContext,
            &targetNorthCm,
            &targetEastCm);
        const fpVector3_t *actualPosition = &navGetCurrentActualPositionAndVelocity()->pos;
        markerGuidance.requestedCorrectionNorthCm = targetNorthCm - actualPosition->x;
        markerGuidance.requestedCorrectionEastCm = targetEastCm - actualPosition->y;

        if (markerGuidanceIsPlMode()) {
            const uint8_t previouslyValidAxes = markerGuidanceCorrectionDirectionValidAxes(
                &markerGuidance.correctionDirection);
            const uint8_t crossedMarkerTargetAxes = markerGuidanceCorrectionCrossedTargetAxes(
                &markerGuidance.correctionDirection,
                navConfig()->general.marker_guidance_radius_cm,
                markerGuidance.target.markerPositionNorthCm - actualPosition->x,
                markerGuidance.target.markerPositionEastCm - actualPosition->y);
            const uint8_t reconcileAxes = markerGuidancePositionControllerReconcileAxes(
                correctionRequired,
                markerTargetContinuouslyOwned,
                previouslyValidAxes,
                markerGuidanceCorrectionDirectionValidAxes(&markerGuidance.correctionDirection),
                crossedMarkerTargetAxes);
            markerGuidance.positionControllerRetargetAxes |= reconcileAxes;
            if (!correctionRequired) {
                markerGuidance.positionControllerRetargetAxes = MARKER_GUIDANCE_AXIS_NONE;
            }
        } else {
            markerGuidance.positionControllerRetargetAxes = MARKER_GUIDANCE_AXIS_NONE;
            markerGuidanceResetCorrectionDirection(&markerGuidance.correctionDirection);
        }

        applyGuidancePositionTarget(targetNorthCm, targetEastCm);

        if (selectedContext == MARKER_GUIDANCE_CONTEXT_LAND &&
            (startsLandingTargetOwnership || markerGuidance.landingSettleRetargetPending)) {
            // The VTOL settle approval may have been calculated against the
            // previous Home/mission/marker point before PL changed XY ownership.
            navigationVtolMcProtectionResetLandingSettle();
            markerGuidanceResetRetrySettle(&markerGuidance.prelandingSettle);
            markerGuidance.landingSettleRetargetPending = false;
        }

        if (correctionRequired) {
            setMarkerGuidanceState(correctionState);
        } else {
            setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
        }
        markerGuidanceUpdateRthPrelandingSettle(nowMs);
        return;
    }

    if (selectedContext == MARKER_GUIDANCE_CONTEXT_POSHOLD) {
        if (STATE(NAV_CRUISE_BRAKING) || navigationVtolMcProtectionPositionCaptureActive()) {
            // Capturing before braking finishes could pull the aircraft back toward a point passed while stopping.
            releaseGuidancePositionTarget();
            markerGuidance.stateDeadlineMs = 0;
            setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
            return;
        }

        if (markerGuidance.targetAcquiredInContext) {
            if (markerGuidance.state != MARKER_GUIDANCE_TARGET_LOST_HOLD) {
                if (markerGuidanceShouldKeepLowAltitudeMarkerTarget(
                        navConfig()->general.marker_guidance_low_alt_lock_xy,
                        markerGuidance.positionTargetOwned,
                        navConfig()->general.marker_guidance_retry_min_alt_cm,
                        markerGuidance.target.markerAglCm)) {
                    captureConfirmedMarkerHoldPosition();
                    setLostHoldState(nowMs);
                } else {
                    startLostTargetHold(nowMs);
                }
            } else {
                applyLostHoldPosition();
            }
        } else {
            releaseGuidancePositionTarget();
            setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
        }
        return;
    }

    if (markerGuidanceIsRthPrelandingContext()) {
        if (markerGuidanceShouldHoldPrelandingTarget(
                markerGuidanceIsPlMode(),
                navConfig()->general.marker_guidance_low_alt_lock_xy,
                markerGuidance.targetAcquiredInContext,
                markerGuidance.positionTargetOwned)) {
            if (!markerGuidance.prelandingHeldTargetLoss) {
                // A confirmed marker must not hand XY back to a displaced GPS
                // Home point on one missed camera update before descent.
                captureConfirmedMarkerHoldPosition();
                setLostHoldState(nowMs);
                markerGuidance.prelandingHeldTargetLoss = true;
                markerGuidanceResetRetrySettle(&markerGuidance.prelandingSettle);
            } else {
                applyLostHoldPosition();
            }
            return;
        }

        // With the explicit lock disabled, retain the original RTH fallback.
        releaseGuidancePositionTarget();
        markerGuidance.targetAcquiredInContext = false;
        markerGuidance.rejectedPositionTargetSequence = markerGuidance.target.sequence;
        markerGuidance.stateDeadlineMs = 0;
        markerGuidance.retryCount = 0;
        markerGuidanceResetRetrySettle(&markerGuidance.retrySettle);
        markerGuidanceResetRetrySettle(&markerGuidance.prelandingSettle);
        setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
        return;
    }

    if (!markerGuidanceIsPlMode() || !markerGuidance.targetAcquiredInContext) {
        releaseGuidancePositionTarget();
        setMarkerGuidanceState(MARKER_GUIDANCE_STANDBY);
        return;
    }

    if (markerGuidance.prelandingHeldTargetLoss) {
        // A loss before LAND must not become a climb-and-retry after the FSM
        // advances or restart the hold timer after it has already elapsed.
        markerGuidance.prelandingHeldTargetLoss = false;
        applyLostHoldPosition();
        markerGuidanceResetRetrySettle(&markerGuidance.retrySettle);
        setMarkerGuidanceState(MARKER_GUIDANCE_FALLBACK_NORMAL_LAND);
        return;
    }

    if (markerGuidanceRetrySuppressedByAltitude()) {
        if (markerGuidance.state != MARKER_GUIDANCE_FALLBACK_NORMAL_LAND) {
            setMarkerFallbackNormalLandState(nowMs);
        } else if (navConfig()->general.marker_guidance_low_alt_lock_xy) {
            applyLostHoldPosition();
        }
        return;
    }

    switch (markerGuidance.state) {
    case MARKER_GUIDANCE_TARGET_LOST_HOLD: {
        applyLostHoldPosition();
        const bool retrySettled = markerGuidanceRetryIsSettled(nowMs);
        if (markerGuidanceDeadlineReached(nowMs, markerGuidance.stateDeadlineMs)) {
            if (markerGuidance.retryCount < navConfig()->general.marker_guidance_retry_count) {
                if (retrySettled) {
                    setClimbRetryState(nowMs);
                }
            } else {
                setMarkerFallbackNormalLandState(nowMs);
            }
        }
        break;
    }

    case MARKER_GUIDANCE_CLIMB_AND_RETRY:
        applyLostHoldPosition();
        if (markerGuidanceRetryClimbFinished(
                markerGuidance.retryStartAltitudeUsable && posControl.flags.estAltStatus >= EST_USABLE,
                markerGuidance.retryStartAltitudeCm,
                navGetCurrentActualPositionAndVelocity()->pos.z,
                navConfig()->general.marker_guidance_retry_altitude_cm,
                markerGuidanceDeadlineReached(nowMs, markerGuidance.stateDeadlineMs))) {
            markerGuidance.retryCount++;
            if (markerGuidance.retryCount >= navConfig()->general.marker_guidance_retry_count) {
                setMarkerFallbackNormalLandState(nowMs);
            } else {
                setLostHoldState(nowMs);
            }
        }
        break;

    case MARKER_GUIDANCE_FALLBACK_NORMAL_LAND:
        break;

    default:
        startLostTargetHold(nowMs);
        break;
    }
}

bool markerGuidanceGetHeadingTarget(int32_t *desiredYawCd)
{
    // FSM landing checks run before markerGuidanceUpdate: reject stale context
    // immediately and use exactly the same heading as the heading controller.
    const navigationFSMStateFlags_t navStateFlags = navGetCurrentStateFlags();
    if (!desiredYawCd || !markerGuidanceFeatureEnabled() || areSensorsCalibrating() ||
        STATE(LANDING_DETECTED) || markerGuidanceNavigationCaptureActive(navStateFlags) ||
        posControl.flags.estPosStatus < EST_USABLE ||
        markerGuidanceSelectContext(navStateFlags) != markerGuidance.activeContext ||
        (markerGuidance.activeContext == MARKER_GUIDANCE_CONTEXT_POSHOLD &&
         (navStateFlags & (NAV_AUTO_RTH | NAV_AUTO_WP | NAV_MIXERAT | NAV_CTL_EMERG))) ||
        (navigationVtolMcProtectionGuidanceRecoveryActive() && !markerGuidance.vtolRecoveryPaused)) {
        return false;
    }
    if (markerGuidance.vtolRecoveryPaused && markerGuidance.recoveryHeadingLatched) {
        return markerGuidanceSelectHeadingOverride(
            markerGuidanceIsPlMode(),
            markerGuidance.activeContext,
            ARMING_FLAG(ARMED),
            !isMcHoverCapableProfileActive(),
            FLIGHT_MODE(FAILSAFE_MODE),
            posControl.flags.isAdjustingHeading,
            false,
            markerGuidance.targetAcquiredInContext,
            0,
            true,
            markerGuidance.recoveryHeadingCd,
            desiredYawCd);
    }

    const timeMs_t nowMs = millis();
    const bool targetFresh = markerGuidanceTargetIsFresh(nowMs, NULL) &&
        markerGuidanceHeadingSampleAllowed(markerGuidance.target.sequence, markerGuidance.rejectedHeadingTargetSequence) &&
        (!markerGuidanceIsRthPrelandingContext() || markerGuidanceRthPrelandingXyReady(nowMs));

    return markerGuidanceSelectHeadingOverride(
        markerGuidanceIsPlMode(),
        markerGuidance.activeContext,
        ARMING_FLAG(ARMED),
        !isMcHoverCapableProfileActive(),
        FLIGHT_MODE(FAILSAFE_MODE),
        posControl.flags.isAdjustingHeading,
        targetFresh,
        markerGuidance.targetAcquiredInContext,
        markerGuidance.target.targetHeadingCd,
        markerGuidance.headingLatched,
        markerGuidance.latchedHeadingCd,
        desiredYawCd);
}

bool markerGuidanceApplyHeadingOverride(int32_t *desiredYawCd)
{
    markerGuidance.headingOverrideApplied = markerGuidanceGetHeadingTarget(desiredYawCd);
    if (markerGuidance.headingOverrideApplied) {
        navigationAcceptMarkerHeading(*desiredYawCd);
    }
    return markerGuidance.headingOverrideApplied;
}

bool markerGuidanceOwnsHeading(void)
{
    return markerGuidance.headingOverrideApplied;
}

bool markerGuidanceOwnsPositionTarget(void)
{
    return markerGuidance.positionTargetOwned;
}

bool markerGuidanceUsesLocalVelocity(void)
{
    const navigationFSMStateFlags_t flags = navGetCurrentStateFlags();
    // The estimator can run before the PL update releases ownership for capture.
    return markerGuidanceFeatureEnabled() && markerGuidanceIsPlMode() &&
        markerGuidance.positionTargetOwned && markerGuidance.targetAcquiredInContext &&
        markerGuidance.activeContext != MARKER_GUIDANCE_CONTEXT_NONE &&
        markerGuidanceSelectContext(flags) == markerGuidance.activeContext &&
        (flags & NAV_CTL_POS) && !(flags & NAV_CTL_EMERG) &&
        ARMING_FLAG(ARMED) && isMcHoverCapableProfileActive() &&
        !FLIGHT_MODE(FAILSAFE_MODE) && !STATE(LANDING_DETECTED) &&
        !areSensorsCalibrating() && !markerGuidancePositionTakeoverActiveNow() &&
        !markerGuidanceNavigationCaptureActive(flags) &&
        !navigationVtolMcProtectionGuidanceRecoveryActive() && !markerGuidance.vtolRecoveryPaused;
}

void markerGuidanceSetEstimatorDebug(const markerGuidanceEstimatorDebug_t *diagnostics)
{
    estimatorDebug = *diagnostics;
    estimatorCorrectionSinceDebug |= diagnostics->applied;
    markerCorrectionSinceDebug |= diagnostics->markerApplied;
}

bool markerGuidanceGetVelocityObservation(markerGuidanceVelocityObservation_t *observation)
{
    const uint32_t ageMs = millis() - markerGuidance.target.capturedMs;
    if (!observation || !markerGuidanceUsesLocalVelocity() ||
        !markerGuidance.observedVelocityValid || markerGuidance.targetConfirmation.active ||
        markerGuidance.captureStatus != MARKER_CAPTURE_CONTINUOUS ||
        ageMs > navConfig()->general.marker_guidance_max_target_age_ms) {
        return false;
    }
    *observation = (markerGuidanceVelocityObservation_t) {
        .offset = { .x = markerGuidance.target.offsetNorthCm, .y = markerGuidance.target.offsetEastCm },
        .captureTimeUs = markerGuidance.captureClock.captureTimeUs,
        .sequence = markerGuidance.target.sequence,
        .captureAgeMs = ageMs,
        .maxAgeMs = navConfig()->general.marker_guidance_max_target_age_ms,
    };
    return true;
}

static uint32_t markerGuidancePackVelocity(const fpVector2_t *velocity)
{
    const int32_t north = isfinite(velocity->x) ? lrintf(constrainf(velocity->x, INT16_MIN, INT16_MAX)) : 0;
    const int32_t east = isfinite(velocity->y) ? lrintf(constrainf(velocity->y, INT16_MIN, INT16_MAX)) : 0;
    return markerGuidancePackSigned16(north, east);
}

float markerGuidanceGetPositionResponseScale(void)
{
    const timeMs_t nowMs = millis();
    if (!markerGuidanceIsPlMode() ||
        (markerGuidance.activeContext != MARKER_GUIDANCE_CONTEXT_LAND &&
         markerGuidance.activeContext != MARKER_GUIDANCE_CONTEXT_POSHOLD) ||
        !markerGuidance.positionTargetOwned ||
        !ARMING_FLAG(ARMED) ||
        !isMcHoverCapableProfileActive() ||
        FLIGHT_MODE(FAILSAFE_MODE) ||
        STATE(LANDING_DETECTED) ||
        areSensorsCalibrating() ||
        markerGuidancePositionTakeoverActiveNow() ||
        navigationVtolMcProtectionGuidanceRecoveryActive() ||
        markerGuidance.vtolRecoveryPaused) {
        return 1.0f;
    }

    float horizontalOffsetCm;
    if ((markerGuidance.state == MARKER_GUIDANCE_LAND_CORRECTION ||
         markerGuidance.state == MARKER_GUIDANCE_POSHOLD_CORRECTION) &&
        markerGuidanceTargetIsFresh(nowMs, NULL)) {
        horizontalOffsetCm = sqrtf(markerGuidance.target.horizontalOffsetSquaredCm);
    } else {
        const bool lostHoldCorrectionActive = markerGuidance.confirmedMarkerTargetHeldAfterLoss &&
            markerGuidance.lostHoldPositionValid &&
            (markerGuidance.state == MARKER_GUIDANCE_TARGET_LOST_HOLD ||
             (markerGuidance.state == MARKER_GUIDANCE_FALLBACK_NORMAL_LAND &&
              markerGuidance.stateDeadlineMs != 0 &&
              !markerGuidanceDeadlineReached(nowMs, markerGuidance.stateDeadlineMs)));
        if (!lostHoldCorrectionActive || posControl.flags.estPosStatus < EST_USABLE) {
            return 1.0f;
        }

        const fpVector3_t *actualPosition = &navGetCurrentActualPositionAndVelocity()->pos;
        const float northErrorCm = markerGuidance.lostHoldPositionNorthCm - actualPosition->x;
        const float eastErrorCm = markerGuidance.lostHoldPositionEastCm - actualPosition->y;
        horizontalOffsetCm = sqrtf((northErrorCm * northErrorCm) + (eastErrorCm * eastErrorCm));
    }

    return markerGuidanceLandingPositionResponseScale(
        horizontalOffsetCm,
        markerGuidance.target.markerAglCm,
        navConfig()->general.marker_guidance_radius_cm);
}

uint8_t markerGuidanceConsumePositionControllerRetargetAxes(void)
{
    uint8_t retargetAxes = MARKER_GUIDANCE_AXIS_NONE;
    const bool confirmedMarkerHoldActive = markerGuidance.confirmedMarkerTargetHeldAfterLoss &&
        (markerGuidance.state == MARKER_GUIDANCE_TARGET_LOST_HOLD ||
         markerGuidance.state == MARKER_GUIDANCE_CLIMB_AND_RETRY ||
         markerGuidance.state == MARKER_GUIDANCE_FALLBACK_NORMAL_LAND);
    if (markerGuidance.positionControllerRetargetAxes != MARKER_GUIDANCE_AXIS_NONE &&
        markerGuidance.positionTargetOwned &&
        (markerGuidance.state == MARKER_GUIDANCE_POSHOLD_CORRECTION ||
         markerGuidance.state == MARKER_GUIDANCE_LAND_CORRECTION ||
         confirmedMarkerHoldActive)) {
        retargetAxes = markerGuidance.positionControllerRetargetAxes;
    }

    markerGuidance.positionControllerRetargetAxes = MARKER_GUIDANCE_AXIS_NONE;
    return retargetAxes;
}

bool markerGuidanceGetActiveLandingHeading(int32_t *headingCdOut)
{
    if (markerGuidance.activeContext != MARKER_GUIDANCE_CONTEXT_LAND) {
        return false;
    }

    return markerGuidanceGetHeadingTarget(headingCdOut);
}

bool markerGuidanceRthPrelandingReady(void)
{
    return markerGuidanceUpdateRthPrelandingSettle(millis());
}

bool markerGuidanceGetActiveLandingPositionTarget(fpVector3_t *targetOut)
{
    if (!targetOut ||
        !markerGuidanceIsPlMode() ||
        markerGuidance.activeContext != MARKER_GUIDANCE_CONTEXT_LAND ||
        !markerGuidance.targetAcquiredInContext ||
        !markerGuidance.positionTargetOwned ||
        !ARMING_FLAG(ARMED) ||
        !isMcHoverCapableProfileActive() ||
        FLIGHT_MODE(FAILSAFE_MODE) ||
        areSensorsCalibrating() ||
        markerGuidancePositionTakeoverActiveNow()) {
        return false;
    }

    targetOut->x = markerGuidance.ownedPositionNorthCm;
    targetOut->y = markerGuidance.ownedPositionEastCm;
    return true;
}

void markerGuidanceUpdateDebug(void)
{
    if (debugMode != DEBUG_MARKER_GUIDANCE) {
        return;
    }

    const timeMs_t nowMs = millis();
    markerGuidanceReason_e freshnessReason = MARKER_GUIDANCE_REASON_OK;
    const bool targetFresh = markerGuidanceTargetIsFresh(nowMs, &freshnessReason);
    const bool velocityTrusted = posControl.flags.estVelStatus == EST_TRUSTED;
    const uint16_t speedLimitCmS = markerGuidanceRetrySettleSpeedLimit(navConfig()->mc.braking_disengage_speed);
    const bool retrySpeedOk = posControl.actualState.velXY <= speedLimitCmS;
    const uint16_t maxAbsAttitudeDeciDeg = MAX(ABS(attitude.values.roll), ABS(attitude.values.pitch));
    const bool retryAttitudeOk = maxAbsAttitudeDeciDeg <= MARKER_GUIDANCE_RETRY_SETTLE_MAX_ATTITUDE_DECIDEG;
    const bool settleReady = markerGuidance.retrySettle.active &&
        (nowMs - markerGuidance.retrySettle.stableSinceMs) >= MARKER_GUIDANCE_RETRY_SETTLE_TIME_MS;
    const bool deadlineReached = markerGuidance.stateDeadlineMs != 0 &&
        markerGuidanceDeadlineReached(nowMs, markerGuidance.stateDeadlineMs);
    const bool lowAltitudeSuppressed = markerGuidanceIsPlMode() &&
        markerGuidance.activeContext == MARKER_GUIDANCE_CONTEXT_LAND &&
        markerGuidanceRetrySuppressedByAltitude();
    const bool vtolCaptureActive = navigationVtolMcProtectionPositionCaptureActive();
    const bool positionEstimateUsable = posControl.flags.estPosStatus >= EST_USABLE;
    const bool positionSampleAllowed = markerGuidanceHeadingSampleAllowed(
        markerGuidance.target.sequence,
        markerGuidance.rejectedPositionTargetSequence);
    const bool targetConfirmationPending = markerGuidanceTargetConfirmationPending(nowMs);

    uint32_t flags = 0;
    if (markerGuidanceFeatureEnabled()) flags |= MARKER_GUIDANCE_DEBUG_FLAG_ENABLED;
    if (ARMING_FLAG(ARMED)) flags |= MARKER_GUIDANCE_DEBUG_FLAG_ARMED;
    if (isMcHoverCapableProfileActive()) flags |= MARKER_GUIDANCE_DEBUG_FLAG_MC_PROFILE;
    if (markerGuidance.target.valid) flags |= MARKER_GUIDANCE_DEBUG_FLAG_TARGET_VALID;
    if (targetFresh) flags |= MARKER_GUIDANCE_DEBUG_FLAG_TARGET_FRESH;
    if (markerGuidance.targetAcquiredInContext) flags |= MARKER_GUIDANCE_DEBUG_FLAG_TARGET_ACQUIRED;
    if (markerGuidanceIsPlMode()) flags |= MARKER_GUIDANCE_DEBUG_FLAG_PL_MODE;
    if (markerGuidanceIsContainmentMode()) flags |= MARKER_GUIDANCE_DEBUG_FLAG_CONTAINMENT_MODE;
    if (markerGuidance.activeContext == MARKER_GUIDANCE_CONTEXT_POSHOLD) {
        flags |= MARKER_GUIDANCE_DEBUG_FLAG_POSHOLD_CONTEXT;
    }
    if (markerGuidance.activeContext == MARKER_GUIDANCE_CONTEXT_LAND) flags |= MARKER_GUIDANCE_DEBUG_FLAG_LAND_CONTEXT;
    if (markerGuidanceAnyTakeoverActive()) flags |= MARKER_GUIDANCE_DEBUG_FLAG_MANUAL_TAKEOVER;
    if (FLIGHT_MODE(FAILSAFE_MODE)) flags |= MARKER_GUIDANCE_DEBUG_FLAG_FAILSAFE;
    if (areSensorsCalibrating()) flags |= MARKER_GUIDANCE_DEBUG_FLAG_CALIBRATING;
    if (STATE(LANDING_DETECTED)) flags |= MARKER_GUIDANCE_DEBUG_FLAG_LANDING_DETECTED;
    if (markerGuidance.requestedCorrectionNorthCm != 0.0f || markerGuidance.requestedCorrectionEastCm != 0.0f) {
        flags |= MARKER_GUIDANCE_DEBUG_FLAG_CORRECTION_APPLIED;
    }
    if (markerGuidance.headingOverrideApplied) flags |= MARKER_GUIDANCE_DEBUG_FLAG_HEADING_APPLIED;
    if (velocityTrusted) flags |= MARKER_GUIDANCE_DEBUG_FLAG_VELOCITY_TRUSTED;
    if (retrySpeedOk) flags |= MARKER_GUIDANCE_DEBUG_FLAG_RETRY_SPEED_OK;
    if (retryAttitudeOk) flags |= MARKER_GUIDANCE_DEBUG_FLAG_RETRY_ATTITUDE_OK;
    if (markerGuidance.retrySettle.active) flags |= MARKER_GUIDANCE_DEBUG_FLAG_SETTLE_ACTIVE;
    if (settleReady) flags |= MARKER_GUIDANCE_DEBUG_FLAG_SETTLE_READY;
    if (deadlineReached) flags |= MARKER_GUIDANCE_DEBUG_FLAG_DEADLINE_REACHED;
    if (lowAltitudeSuppressed) flags |= MARKER_GUIDANCE_DEBUG_FLAG_LOW_ALT_SUPPRESSED;
    if (markerGuidance.lostHoldPositionValid) flags |= MARKER_GUIDANCE_DEBUG_FLAG_LOST_HOLD_XY_ACTIVE;
    if (markerGuidance.retryStartAltitudeUsable) flags |= MARKER_GUIDANCE_DEBUG_FLAG_RETRY_ALT_USABLE;
    if (navConfig()->general.marker_guidance_low_alt_lock_xy) flags |= MARKER_GUIDANCE_DEBUG_FLAG_LOW_ALT_XY_LOCK;
    if (posControl.flags.estPosStatus == EST_TRUSTED) flags |= MARKER_GUIDANCE_DEBUG_FLAG_POSITION_TRUSTED;
    if (posControl.flags.estAltStatus >= EST_USABLE) flags |= MARKER_GUIDANCE_DEBUG_FLAG_ALTITUDE_USABLE;
    if (posControl.flags.estAglStatus >= EST_USABLE) flags |= MARKER_GUIDANCE_DEBUG_FLAG_AGL_USABLE;
    if (markerGuidance.positionTargetOwned) flags |= MARKER_GUIDANCE_DEBUG_FLAG_POSITION_TARGET_OWNED;
    if (markerGuidance.headingLatched) flags |= MARKER_GUIDANCE_DEBUG_FLAG_HEADING_LATCHED;
    if (!markerGuidanceHeadingSampleAllowed(markerGuidance.target.sequence, markerGuidance.rejectedHeadingTargetSequence) &&
        markerGuidance.rejectedHeadingTargetSequence != 0) {
        flags |= MARKER_GUIDANCE_DEBUG_FLAG_HEADING_SAMPLE_REJECTED;
    }

    const markerGuidanceDebugReason_e debugReason = markerGuidanceDebugReason(
        targetFresh,
        freshnessReason,
        velocityTrusted,
        retrySpeedOk,
        retryAttitudeOk,
        settleReady,
        deadlineReached,
        lowAltitudeSuppressed,
        vtolCaptureActive,
        markerGuidance.vtolRecoveryPaused,
        positionEstimateUsable,
        positionSampleAllowed,
        targetConfirmationPending);
    const uint32_t packedStatus =
        ((uint32_t)markerGuidance.activeContext & 0xFFU) |
        (((uint32_t)debugReason & 0xFFU) << 8) |
        (((uint32_t)markerGuidance.retryCount & 0xFFU) << 16) |
        (((uint32_t)markerGuidance.lastMspReason & 0xFFU) << 24);
    const uint32_t targetAgeMs = markerGuidance.target.valid ? nowMs - markerGuidance.target.capturedMs : 0;
    const int32_t targetAgeDebug = markerGuidance.target.valid
        ? (targetAgeMs <= INT32_MAX ? (int32_t)targetAgeMs : INT32_MAX)
        : -1;
    const uint32_t packedPose =
        (uint32_t)markerGuidance.target.markerAglCm |
        (((uint32_t)(markerGuidance.target.targetHeadingCd / 10) & 0xFFFFU) << 16);

    // MARKER_GUIDANCE debug channels:
    // [0] state | page << 8 | capture status << 16 | raw velocity valid << 24 | fusion reason << 25
    // [1] flags bitmask
    // [2] context | (runtime reason << 8) | (retry count << 16) | (last MSP reason << 24)
    // [3] target age [ms], -1 when no valid cached target
    // [4] received North offset [cm] | (received East offset [cm] << 16), signed int16 values
    // [5] pending/committed absolute local North | East marker position [cm], signed int16 values
    // [6] requested North displacement [cm] | (requested East displacement [cm] << 16), signed int16 values
    // [7] marker AGL [cm] | (absolute target heading [deci-degrees] << 16)
    const uint8_t page = (nowMs / 100U) % 6U;
    const uint64_t captureAgeMs = markerGuidance.captureClock.initialized ?
        (uint64_t)markerGuidance.captureAgeMs + (uint32_t)(nowMs - markerGuidance.captureClock.receivedMs) : UINT64_MAX;
    const bool observedVelocityValid = markerGuidance.observedVelocityValid && targetFresh &&
        !targetConfirmationPending && captureAgeMs <= navConfig()->general.marker_guidance_max_target_age_ms;
    DEBUG_SET(DEBUG_MARKER_GUIDANCE, 0, markerGuidance.state | ((uint32_t)page << 8) |
        ((uint32_t)markerGuidance.captureStatus << 16) | ((uint32_t)observedVelocityValid << 24) |
        ((uint32_t)estimatorDebug.markerReason << 25));
    DEBUG_SET(DEBUG_MARKER_GUIDANCE, 1, (int32_t)flags);
    DEBUG_SET(DEBUG_MARKER_GUIDANCE, 2, (int32_t)packedStatus);
    DEBUG_SET(DEBUG_MARKER_GUIDANCE, 3, targetAgeDebug);
    DEBUG_SET(DEBUG_MARKER_GUIDANCE, 4, (int32_t)markerGuidancePackSigned16(
        markerGuidance.target.receivedOffsetNorthCm,
        markerGuidance.target.receivedOffsetEastCm));
    const float debugMarkerNorthCm = targetConfirmationPending ?
        markerGuidance.targetConfirmation.candidateNorthCm : markerGuidance.target.markerPositionNorthCm;
    const float debugMarkerEastCm = targetConfirmationPending ?
        markerGuidance.targetConfirmation.candidateEastCm : markerGuidance.target.markerPositionEastCm;
    DEBUG_SET(DEBUG_MARKER_GUIDANCE, 5, (int32_t)markerGuidancePackSigned16(
        lrintf(debugMarkerNorthCm),
        lrintf(debugMarkerEastCm)));
    DEBUG_SET(DEBUG_MARKER_GUIDANCE, 6, (int32_t)markerGuidancePackSigned16(
        lrintf(markerGuidance.requestedCorrectionNorthCm),
        lrintf(markerGuidance.requestedCorrectionEastCm)));
    DEBUG_SET(DEBUG_MARKER_GUIDANCE, 7, (int32_t)packedPose);
    // Only [5]/[6] are multiplexed. Keep marker offset, freshness and control
    // ownership visible on every row, even while comparing sensor velocities.
    switch (page) {
    case 1:
        DEBUG_SET(DEBUG_MARKER_GUIDANCE, 5, (int32_t)markerGuidancePackVelocity(&estimatorDebug.flowVelocity));
        DEBUG_SET(DEBUG_MARKER_GUIDANCE, 6, (int32_t)markerGuidancePackVelocity(&estimatorDebug.gpsVelocity));
        break;
    case 2:
        DEBUG_SET(DEBUG_MARKER_GUIDANCE, 5, (int32_t)markerGuidancePackVelocity(&markerGuidance.observedVelocity));
        DEBUG_SET(DEBUG_MARKER_GUIDANCE, 6, (int32_t)markerGuidancePackVelocity(&estimatorDebug.insVelocity));
        break;
    case 3: {
        const uint32_t status = (uint32_t)estimatorDebug.reason |
            ((uint32_t)estimatorDebug.quality << 8) | ((uint32_t)estimatorDebug.reliability << 16) |
            ((uint32_t)estimatorCorrectionSinceDebug << 24) | ((uint32_t)observedVelocityValid << 25) |
            ((uint32_t)estimatorDebug.gpsValid << 26) |
            ((uint32_t)estimatorDebug.flowHealthy << 27) | ((uint32_t)estimatorDebug.flowQualityValid << 28) |
            ((uint32_t)estimatorDebug.markerReady << 29) | ((uint32_t)estimatorDebug.markerSelected << 30) |
            ((uint32_t)markerCorrectionSinceDebug << 31);
        DEBUG_SET(DEBUG_MARKER_GUIDANCE, 5, (int32_t)((uint32_t)estimatorDebug.rangeCm |
            ((uint32_t)estimatorDebug.flowAgeMs << 16)));
        DEBUG_SET(DEBUG_MARKER_GUIDANCE, 6, (int32_t)status);
        estimatorCorrectionSinceDebug = false;
        markerCorrectionSinceDebug = false;
        break;
    }
    case 4:
        DEBUG_SET(DEBUG_MARKER_GUIDANCE, 5, (int32_t)markerGuidance.captureIntervalUs);
        DEBUG_SET(DEBUG_MARKER_GUIDANCE, 6, captureAgeMs == UINT64_MAX ? -1 :
            (int32_t)MIN(captureAgeMs, (uint64_t)INT32_MAX));
        break;
    case 5:
        DEBUG_SET(DEBUG_MARKER_GUIDANCE, 5, (int32_t)markerGuidancePackVelocity(&estimatorDebug.markerVelocity));
        DEBUG_SET(DEBUG_MARKER_GUIDANCE, 6, (int32_t)markerGuidancePackVelocity(&estimatorDebug.markerResidual));
        break;
    default:
        break;
    }
}

static void calculateMarkerGuidanceLandControl(markerGuidanceLandControl_t *controlOut, float nominalDescentCmS)
{
    if (!controlOut) {
        return;
    }

    controlOut->mode = MARKER_GUIDANCE_LAND_CTRL_NONE;
    controlOut->rateCmS = 0.0f;
    controlOut->descentScale = 1.0f;

    if (!markerGuidanceIsPlMode() || markerGuidance.activeContext != MARKER_GUIDANCE_CONTEXT_LAND) {
        return;
    }

    // Vertical pilot input releases only marker Z hold/climb ownership. Marker
    // XY and heading remain independent and continue through their own paths.
    if (posControl.flags.isAdjustingAltitude) {
        return;
    }

    if (markerGuidance.vtolRecoveryPaused &&
        !markerGuidancePositionTakeoverActiveNow()) {
        controlOut->mode = MARKER_GUIDANCE_LAND_CTRL_HOLD;
        return;
    }

    if (markerConfirmationBlocksDescent(millis())) {
        // Do not continue a mission/RTH descent while a substantially moved
        // marker target is still being checked.
        controlOut->mode = MARKER_GUIDANCE_LAND_CTRL_HOLD;
        return;
    }

    if (markerGuidance.state == MARKER_GUIDANCE_TARGET_LOST_HOLD) {
        controlOut->mode = MARKER_GUIDANCE_LAND_CTRL_HOLD;
    } else if (markerGuidance.state == MARKER_GUIDANCE_CLIMB_AND_RETRY) {
        controlOut->mode = MARKER_GUIDANCE_LAND_CTRL_CLIMB;
        controlOut->rateCmS = getRetryClimbRateCmS();
    } else if (markerGuidanceTargetOwnershipIsContinuous(
                   markerGuidance.targetAcquiredInContext,
                   markerGuidance.positionTargetOwned,
                   markerGuidance.state == MARKER_GUIDANCE_LAND_CORRECTION,
                   markerGuidance.state == MARKER_GUIDANCE_STANDBY) &&
               markerGuidanceTargetIsFresh(millis(), NULL)) {
        const float horizontalOffsetCm = sqrtf(markerGuidance.target.horizontalOffsetSquaredCm);
        controlOut->descentScale = markerGuidanceLandingDescentScale(
            horizontalOffsetCm,
            markerGuidance.target.markerAglCm,
            navConfig()->general.marker_guidance_radius_cm);

        const navEstimatedPosVel_t *actualState = navGetCurrentActualPositionAndVelocity();
        controlOut->descentScale = fminf(controlOut->descentScale, markerGuidanceLandingMotionDescentScale(
            markerGuidance.target.markerPositionNorthCm - actualState->pos.x,
            markerGuidance.target.markerPositionEastCm - actualState->pos.y,
            actualState->vel.x,
            actualState->vel.y,
            posControl.flags.estVelStatus == EST_TRUSTED,
            markerGuidance.target.markerAglCm,
            navConfig()->general.marker_guidance_radius_cm,
            nominalDescentCmS));

        if (controlOut->descentScale <= 0.0f) {
            controlOut->mode = MARKER_GUIDANCE_LAND_CTRL_HOLD;
        }
    } else if (markerGuidance.state == MARKER_GUIDANCE_FALLBACK_NORMAL_LAND &&
               navConfig()->general.marker_guidance_low_alt_lock_xy) {
        const timeMs_t nowMs = millis();
        const fpVector3_t *actualPosition = &navGetCurrentActualPositionAndVelocity()->pos;
        controlOut->descentScale = markerGuidanceLostTargetDescentScale(
            markerGuidance.stateDeadlineMs != 0 &&
                !markerGuidanceDeadlineReached(nowMs, markerGuidance.stateDeadlineMs),
            markerGuidance.confirmedMarkerTargetHeldAfterLoss,
            posControl.flags.estPosStatus >= EST_USABLE,
            actualPosition->x,
            actualPosition->y,
            markerGuidance.lostHoldPositionNorthCm,
            markerGuidance.lostHoldPositionEastCm,
            markerGuidance.target.markerAglCm,
            navConfig()->general.marker_guidance_radius_cm);

        if (controlOut->descentScale <= 0.0f) {
            controlOut->mode = MARKER_GUIDANCE_LAND_CTRL_HOLD;
        }
    }
}

void markerGuidanceGetLandControl(markerGuidanceLandControl_t *controlOut, float nominalDescentCmS)
{
    if (!controlOut) {
        return;
    }
    *controlOut = (markerGuidanceLandControl_t){ .descentScale = 1.0f };
    const navigationFSMStateFlags_t flags = navGetCurrentStateFlags();
    if (markerGuidanceFeatureEnabled() && ARMING_FLAG(ARMED) && !FLIGHT_MODE(FAILSAFE_MODE) && !STATE(LANDING_DETECTED) &&
        !areSensorsCalibrating() && isMcHoverCapableProfileActive() &&
        (flags & NAV_CTL_LAND) && !(flags & NAV_CTL_EMERG)) {
        calculateMarkerGuidanceLandControl(controlOut, nominalDescentCmS);
    }

    // Recovery retains its existing zero-rate/throttle-priority behavior. Do
    // not fight it by restoring the altitude held before the disturbance.
    // Terrain following also retains its own altitude reference/ownership.
    controlOut->holdAltitudeValid = markerGuidanceUpdateAltitudeHold(
        &markerGuidance.altitudeHold,
        controlOut->mode == MARKER_GUIDANCE_LAND_CTRL_HOLD &&
            !markerGuidancePositionTakeoverActiveNow() &&
            !posControl.flags.isTerrainFollowEnabled &&
            posControl.flags.estPosStatus >= EST_USABLE &&
            !navigationVtolMcProtectionGuidanceRecoveryActive() && !markerGuidance.vtolRecoveryPaused,
        posControl.flags.estAltStatus >= EST_USABLE,
        navGetCurrentActualPositionAndVelocity()->pos.z);
    if (controlOut->holdAltitudeValid) {
        controlOut->holdAltitudeCm = markerGuidance.altitudeHold.altitudeCm;
    }
}

navSystemStatus_State_e markerGuidanceOverrideNavStatusState(navSystemStatus_State_e defaultState)
{
    if (markerGuidance.activeContext == MARKER_GUIDANCE_CONTEXT_NONE) {
        return defaultState;
    }

    switch (markerGuidance.state) {
    case MARKER_GUIDANCE_STANDBY:
        return MW_NAV_STATE_MARKER_GUIDANCE_STANDBY;
    case MARKER_GUIDANCE_POSHOLD_CORRECTION:
        return MW_NAV_STATE_MARKER_GUIDANCE_POSHOLD_CORRECTION;
    case MARKER_GUIDANCE_LAND_CORRECTION:
        return MW_NAV_STATE_MARKER_GUIDANCE_LAND_CORRECTION;
    case MARKER_GUIDANCE_TARGET_LOST_HOLD:
        return MW_NAV_STATE_MARKER_GUIDANCE_TARGET_LOST_HOLD;
    case MARKER_GUIDANCE_CLIMB_AND_RETRY:
        return MW_NAV_STATE_MARKER_GUIDANCE_CLIMB_AND_RETRY;
    case MARKER_GUIDANCE_FALLBACK_NORMAL_LAND:
        return MW_NAV_STATE_MARKER_GUIDANCE_FALLBACK_NORMAL_LAND;
    default:
        return defaultState;
    }
}

bool markerGuidanceHandleMspTargetUpdate(
    const markerGuidanceTargetUpdate_t *update,
    markerGuidanceMspResponse_t *responseOut)
{
    if (!update || !responseOut) {
        return false;
    }

    responseOut->accepted = 0;
    responseOut->usedNow = 0;
    responseOut->navGuidanceState = (uint8_t)markerGuidance.state;
    responseOut->reason = MARKER_GUIDANCE_REASON_INVALID_TARGET;
    responseOut->retryCount = markerGuidance.retryCount;

    if (!markerGuidanceFeatureEnabled()) {
        markerGuidanceResetTargetConfirmation(&markerGuidance.targetConfirmation);
        responseOut->reason = MARKER_GUIDANCE_REASON_NOT_ENABLED;
        markerGuidance.lastMspReason = responseOut->reason;
        return true;
    }

    if (!markerGuidancePoseIsValid(update, 0)) {
        markerGuidanceResetTargetConfirmation(&markerGuidance.targetConfirmation);
        markerGuidance.lastMspReason = responseOut->reason;
        return true;
    }

    markerGuidanceResolvedPose_t resolved;
    if (!markerGuidanceTryResolvePose(
            update,
            navConfig()->general.marker_guidance_max_offset_cm,
            posControl.actualState.yaw,
            &resolved)) {
        markerGuidanceResetTargetConfirmation(&markerGuidance.targetConfirmation);
        responseOut->reason = MARKER_GUIDANCE_REASON_OFFSET_TOO_LARGE;
        markerGuidance.lastMspReason = responseOut->reason;
        return true;
    }

    if (posControl.flags.estPosStatus < EST_USABLE) {
        markerGuidanceResetTargetConfirmation(&markerGuidance.targetConfirmation);
        responseOut->reason = MARKER_GUIDANCE_REASON_POSITION_UNAVAILABLE;
        markerGuidance.lastMspReason = responseOut->reason;
        return true;
    }

    const fpVector3_t *actualPosition = &navGetCurrentActualPositionAndVelocity()->pos;
    const timeMs_t nowMs = millis();
    const navigationFSMStateFlags_t navStateFlags = navGetCurrentStateFlags();
    const bool mcProfileActive = isMcHoverCapableProfileActive();
    const bool vtolRecoveryActive = navigationVtolMcProtectionGuidanceRecoveryActive();
    const bool captureActive = markerGuidanceNavigationCaptureActive(navStateFlags);
    // MSP may run on either side of the NAV update that ends a takeover.
    updateMarkerReleases(nowMs, !mcProfileActive || captureActive || vtolRecoveryActive);
    const bool blockPosition = markerGuidanceIsPlMode() &&
        markerFrameBlocked(&markerGuidance.positionRelease, nowMs, update->captureAgeMs);
    const bool blockHeading = markerGuidanceIsPlMode() &&
        markerFrameBlocked(&markerGuidance.headingRelease, nowMs, update->captureAgeMs);
    const markerGuidanceCaptureStatus_e captureStatus = markerGuidanceCheckCaptureTime(
        &markerGuidance.captureClock, update, nowMs, navConfig()->general.marker_guidance_max_target_age_ms);
    markerGuidance.captureStatus = captureStatus;
    if (!markerGuidanceCaptureIsAccepted(captureStatus)) {
        markerGuidance.observedVelocityValid = false;
        markerGuidance.observedPreviousSampleValid = false;
        responseOut->reason = captureStatus == MARKER_CAPTURE_INVALID_TIME ?
            MARKER_GUIDANCE_REASON_INVALID_TARGET : MARKER_GUIDANCE_REASON_STALE;
        markerGuidance.lastMspReason = responseOut->reason;
        return true;
    }
    if (blockPosition && blockHeading && !markerGuidance.positionRelease.blocked &&
        !markerGuidance.headingRelease.blocked) {
        // A queued pre-release frame cannot replace the confirmed reference.
        responseOut->reason = MARKER_GUIDANCE_REASON_STALE;
        markerGuidance.lastMspReason = responseOut->reason;
        return true;
    }
    const uint64_t captureIntervalUs = markerGuidance.captureClock.initialized &&
        update->captureTimeUs > markerGuidance.captureClock.captureTimeUs ?
        update->captureTimeUs - markerGuidance.captureClock.captureTimeUs : 0;
    markerGuidance.captureIntervalUs = (uint32_t)MIN(captureIntervalUs, (uint64_t)INT32_MAX);
    markerGuidance.captureClock = (markerGuidanceCaptureClock_t){
        .captureTimeUs = update->captureTimeUs,
        .receivedMs = nowMs,
        .initialized = true,
    };
    markerGuidance.captureAgeMs = update->captureAgeMs;
    if (captureStatus == MARKER_CAPTURE_CLOCK_RESET || captureStatus == MARKER_CAPTURE_GAP) {
        markerGuidanceResetTargetConfirmation(&markerGuidance.targetConfirmation);
    }
    markerGuidance.target.receivedOffsetNorthCm = update->offsetNorthCm;
    markerGuidance.target.receivedOffsetEastCm = update->offsetEastCm;
    float markerPositionNorthCm = actualPosition->x + resolved.offsetNorthCm;
    float markerPositionEastCm = actualPosition->y + resolved.offsetEastCm;
    bool targetCommitted = true;
    bool targetReferenceChanged = false;

    if (markerGuidanceIsPlMode()) {
        const float consistencyToleranceCm = markerGuidanceTargetConsistencyToleranceCm(
            resolved.markerAglCm,
            navConfig()->general.marker_guidance_radius_cm);
        const bool consistentWithCommittedTarget = markerGuidance.target.valid &&
            markerGuidanceTargetPositionIsConsistent(
                markerGuidance.target.markerPositionNorthCm,
                markerGuidance.target.markerPositionEastCm,
                markerPositionNorthCm,
                markerPositionEastCm,
                consistencyToleranceCm);

        if (consistentWithCommittedTarget) {
            markerGuidanceResetTargetConfirmation(&markerGuidance.targetConfirmation);
        } else {
            targetCommitted = markerGuidanceUpdateTargetConfirmation(
                &markerGuidance.targetConfirmation,
                markerPositionNorthCm,
                markerPositionEastCm,
                resolved.markerAglCm,
                navConfig()->general.marker_guidance_radius_cm,
                nowMs,
                navConfig()->general.marker_guidance_max_target_age_ms,
                &markerPositionNorthCm,
                &markerPositionEastCm);
            targetReferenceChanged = targetCommitted;
        }
    } else {
        markerGuidanceResetTargetConfirmation(&markerGuidance.targetConfirmation);
    }

    responseOut->accepted = 1;
    responseOut->reason = MARKER_GUIDANCE_REASON_OK;

    if (targetCommitted) {
        // Diagnostic only: a stationary marker's relative NE displacement
        // differentiates to NEGATIVE vehicle velocity, independent of GPS.
        // Exposure intervals remove transport jitter, but this remains an
        // interval-average observation, NOT an instantaneous control input.
        markerGuidance.observedVelocityValid = markerGuidanceIsPlMode() && !blockPosition &&
            markerGuidance.observedPreviousSampleValid && markerGuidance.target.valid &&
            !targetReferenceChanged && captureStatus == MARKER_CAPTURE_CONTINUOUS;
        if (markerGuidance.observedVelocityValid) {
            const float inverseDt = 1000000.0f / (float)captureIntervalUs;
            markerGuidance.observedVelocity.x = (markerGuidance.target.offsetNorthCm - resolved.offsetNorthCm) * inverseDt;
            markerGuidance.observedVelocity.y = (markerGuidance.target.offsetEastCm - resolved.offsetEastCm) * inverseDt;
        } else {
            markerGuidance.observedVelocity = (fpVector2_t){ .x = 0, .y = 0 };
        }
        const markerGuidanceTargetCache_t newTarget = {
            .receivedOffsetNorthCm = update->offsetNorthCm,
            .receivedOffsetEastCm = update->offsetEastCm,
            .offsetNorthCm = resolved.offsetNorthCm,
            .offsetEastCm = resolved.offsetEastCm,
            .markerPositionNorthCm = markerPositionNorthCm,
            .markerPositionEastCm = markerPositionEastCm,
            .targetHeadingCd = resolved.targetHeadingCd,
            .markerAglCm = resolved.markerAglCm,
            .horizontalOffsetSquaredCm = markerGuidanceHorizontalOffsetSquaredCm(update),
            .capturedMs = markerGuidanceIsPlMode() ? nowMs - update->captureAgeMs : nowMs,
            .sequence = markerGuidanceNextSampleSequence(markerGuidance.target.sequence),
            .valid = true,
        };
        markerGuidance.target = newTarget;
        if (blockPosition) {
            markerGuidance.rejectedPositionTargetSequence = newTarget.sequence;
        } else {
            markerGuidance.confirmationHoldStarted = false;
        }
        if (blockHeading) {
            markerGuidance.rejectedHeadingTargetSequence = newTarget.sequence;
        }
        markerGuidance.observedPreviousSampleValid = markerGuidanceIsPlMode() && !blockPosition;
        if (targetReferenceChanged) {
            markerGuidance.captureStatus = MARKER_CAPTURE_REFERENCE_RESET;
        }
        markerGuidance.landingSettleRetargetPending |= targetReferenceChanged;
        if (markerGuidanceTargetReplacementNeedsControllerReconcile(
                markerGuidanceIsPlMode() && targetReferenceChanged,
                markerGuidance.positionTargetOwned)) {
            // A confirmed target replacement can reverse the requested
            // velocity without releasing marker ownership. Reconcile the old
            // controller state once the new target reaches the position loop.
            markerGuidance.positionControllerRetargetAxes = MARKER_GUIDANCE_AXIS_BOTH;
            markerGuidanceResetCorrectionDirection(&markerGuidance.correctionDirection);
        }
    } else {
        markerGuidance.observedVelocityValid = false;
        markerGuidance.observedPreviousSampleValid = false;
        markerGuidance.captureStatus = MARKER_CAPTURE_REFERENCE_RESET;
    }

    const markerGuidanceContext_e selectedContext = markerGuidanceSelectContext(navStateFlags);
    const bool positionTakeover = markerGuidancePositionTakeoverActiveNow();

    if (!ARMING_FLAG(ARMED)) {
        responseOut->reason = MARKER_GUIDANCE_REASON_NOT_ARMED;
    } else if (FLIGHT_MODE(FAILSAFE_MODE)) {
        responseOut->reason = MARKER_GUIDANCE_REASON_FAILSAFE;
    } else if (!mcProfileActive) {
        responseOut->reason = MARKER_GUIDANCE_REASON_NOT_MC_PROFILE;
    } else if (selectedContext == MARKER_GUIDANCE_CONTEXT_NONE) {
        responseOut->reason = MARKER_GUIDANCE_REASON_NOT_IN_POSHOLD_OR_LAND;
    } else if (areSensorsCalibrating() || STATE(LANDING_DETECTED)) {
        // The navigation loop resets guidance in these states, so the accepted sample is cached but not in use.
        responseOut->reason = MARKER_GUIDANCE_REASON_OK;
    } else {
        const bool horizontalCorrectionUsed = !vtolRecoveryActive && !blockPosition && markerGuidancePositionTargetAllowed(
            navStateFlags & NAV_CTL_POS,
            posControl.flags.estPosStatus >= EST_USABLE,
            STATE(NAV_CRUISE_BRAKING),
            captureActive,
            positionTakeover);

        int32_t headingCd = posControl.desiredState.yaw;
        const bool headingUsed = !blockHeading && (navStateFlags & NAV_CTL_YAW) && markerGuidanceSelectHeadingOverride(
            markerGuidanceIsPlMode(),
            selectedContext,
            true,
            false,
            false,
            posControl.flags.isAdjustingHeading,
            true,
            true,
            markerGuidance.target.targetHeadingCd,
            markerGuidance.headingLatched,
            markerGuidance.latchedHeadingCd,
            &headingCd);

        responseOut->usedNow = targetCommitted && (horizontalCorrectionUsed || headingUsed);
        responseOut->reason = MARKER_GUIDANCE_REASON_OK;
    }

    responseOut->navGuidanceState = (uint8_t)markerGuidance.state;
    responseOut->retryCount = markerGuidance.retryCount;
    markerGuidance.lastMspReason = responseOut->reason;
    return true;
}

#endif
