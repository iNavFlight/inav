/* Experimental heading policy, separate from the passive observer. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include "navigation/navigation_vtol_wind_capture.h"

#define VTOL_WV_CONTROL_FILTER_MS VTOL_WV_WINDOW_MS
#define VTOL_WV_CONTROL_GAP_MS VTOL_WV_SAMPLE_GAP_MS
#define VTOL_WV_CONTROL_MAX_LEAD_CD VTOL_WV_YAW_LEAD_CD

typedef enum {
    VTOL_WV_CONTROL_INACTIVE = 0,
    VTOL_WV_CONTROL_OBSERVING,
    VTOL_WV_CONTROL_HOLD,
    VTOL_WV_CONTROL_TURN,
    VTOL_WV_CONTROL_CANCELLED,
    VTOL_WV_CONTROL_RECOVERY,
    VTOL_WV_CONTROL_VECTOR,
} vtolWvControlStatus_e;

typedef struct {
    uint8_t owner; // Actual navigation procedure, not a waypoint index or RC switch position.
    bool enabled, armed, vtolMc, tailsitter;
    bool transition, captureStop, captureAlign, recovery, xyReleased;
    bool altitudeOnly;
    bool explicitHeading, pilotYaw, pilotXy, markerXy, touchdown, estimatesValid, controlValid;
    float yawCd, inheritedHeadingCd;
    float desiredTiltDeg[2]; // Limited navigation roll/pitch in the already aligned MC frame.
    float rateLimit, deadbandDeg;
    vtolWvSample_t sample;
} vtolWvControlInput_t;

typedef struct {
    uint8_t owner;
    bool initialized, cancelled, tailsitter, suspended, capturing, wasOwner;
    int8_t tailsitterSide;
    uint32_t lastMs;
    float commandCd;
    float filteredTiltDeg[2];
    vtolWvVector_t vector;
    float vectorTargetCd;
    bool aligning;
} vtolWvControlState_t;

typedef struct {
    bool ownsHeading;
    int32_t commandCd;
    vtolWvControlStatus_e status;
    float rateDps; // Applied target movement, zero when another owner or the lead limit intervenes.
} vtolWvControlOutput_t;

static inline float vtolWvWrap(float angle)
{
    angle = fmodf(angle, 36000.0f);
    return angle < 0 ? angle + 36000.0f : angle;
}

static inline float vtolWvError(float target, float actual)
{
    return vtolWvWrap(target - actual + 18000.0f) - 18000.0f;
}

static inline float vtolWvBound(float value, float limit)
{
    return fmaxf(-limit, fminf(value, limit));
}

// Route-facing recovery uses the profile rate, even with weathervaning enabled.
static inline uint8_t vtolWvCaptureRateLimit(bool enabled, bool windAlignment, uint8_t windRate, uint8_t profileRate)
{
    return enabled && windAlignment && windRate < profileRate ? windRate : profileRate;
}

// MC Z is the tailsitter's physical nose; the MC Y-Z wing plane is 90 degrees from this axis.
static inline float vtolWvHeadingForWind(float windFromCd, float referenceCd, bool tailsitter)
{
    if (!tailsitter) {
        return vtolWvWrap(windFromCd);
    }
    const float a = vtolWvWrap(windFromCd + 9000.0f);
    const float b = vtolWvWrap(windFromCd - 9000.0f);
    return fabsf(vtolWvError(a, referenceCd)) <= fabsf(vtolWvError(b, referenceCd)) ? a : b;
}

static inline void vtolWvClearTilt(vtolWvControlState_t *s)
{
    s->filteredTiltDeg[0] = s->filteredTiltDeg[1] = 0;
    s->tailsitterSide = 0;
}

static inline bool vtolWvCaptureTarget(const vtolWvControlState_t *s, uint32_t now,
    int32_t reference, bool hasFwTarget, int32_t *target)
{
    if (!s->capturing || s->cancelled || !s->vector.ready || now - s->vector.sampleMs > VTOL_WV_SAMPLE_GAP_MS) {
        return false;
    }
    const int32_t candidate = lrintf(vtolWvHeadingForWind(s->vector.directionCd, reference, s->tailsitter));
    if (hasFwTarget && !vtolWvDirectionsAgree(candidate, *target)) {
        return false;
    }
    *target = candidate;
    return true;
}

static inline void vtolWvResetVector(vtolWvControlState_t *s)
{
    s->aligning = false;
    memset(&s->vector, 0, sizeof(s->vector));
}

static inline bool vtolWvRecaptureTarget(const vtolWvControlState_t *s, const vtolWvDrift_t *drift,
    uint32_t now, int32_t reference, bool hasFwTarget, int32_t *target)
{
    // Prefer a new stationary observation. A short-lived drift estimate only
    // bridges the braking/settle interval, and can never override an FW fix.
    if (vtolWvCaptureTarget(s, now, reference, hasFwTarget, target)) {
        return true;
    }
    if (!s->capturing || s->cancelled || hasFwTarget || !drift->measured || drift->active ||
        now - drift->measuredMs > VTOL_WV_DRIFT_TIME_MS + 2 * VTOL_WV_WINDOW_MS ||
        (s->vector.previousValid && !vtolWvDirectionsAgree(s->vector.directionCd, drift->directionCd))) {
        return false;
    }
    *target = lrintf(vtolWvHeadingForWind(drift->directionCd, reference, s->tailsitter));
    return true;
}

static inline vtolWvControlOutput_t vtolWvControlUpdate(vtolWvControlState_t *s,
    const vtolWvControlInput_t *in, uint32_t now)
{
    vtolWvControlOutput_t out = {false, 0, VTOL_WV_CONTROL_INACTIVE, 0};
    if (!in->enabled || !in->armed || !in->owner || in->touchdown ||
        !isfinite(in->rateLimit) || in->rateLimit <= 0 ||
        !isfinite(in->deadbandDeg) || in->deadbandDeg <= 0) {
        memset(s, 0, sizeof(*s));
        return out;
    }
    if (!s->initialized || s->owner != in->owner) {
        memset(s, 0, sizeof(*s));
        s->initialized = true;
        s->owner = in->owner;
        s->tailsitter = in->tailsitter;
        s->lastMs = now;
        s->suspended = true;
    }
    const uint32_t elapsed = now - s->lastMs;
    s->lastMs = now;
    // Neither an internal transition nor a temporary loss of an explicit heading
    // source may resurrect a turn which the pilot/mission has cancelled.
    s->cancelled |= in->pilotYaw || in->explicitHeading;
    // Neither marker centering before yaw lock nor leveling for XY relief
    // represents wind compensation. Hold without latching cancellation.
    const bool valid = !in->markerXy && !in->xyReleased && in->controlValid && in->estimatesValid &&
        isfinite(in->yawCd) &&
        isfinite(in->desiredTiltDeg[0]) && isfinite(in->desiredTiltDeg[1]);
    if (in->xyReleased && !in->markerXy && !s->cancelled && !in->transition && in->vtolMc && !in->recovery &&
        !in->pilotXy && in->estimatesValid && in->controlValid && elapsed <= VTOL_WV_CONTROL_GAP_MS) {
        // The release ramp and the preceding brake must not enter this window.
        vtolWvObserveMotion(&s->vector, &in->sample, now, in->deadbandDeg * 17.12f, 15, true);
        s->aligning = false;
        vtolWvClearTilt(s);
        out.status = VTOL_WV_CONTROL_OBSERVING;
        out.ownsHeading = s->wasOwner && !in->captureStop;
        out.commandCd = (int32_t)lrintf(s->commandCd) % 36000;
        return out;
    }
    if (s->cancelled || in->transition || !in->vtolMc || s->tailsitter != in->tailsitter ||
        in->captureAlign || !valid || elapsed > VTOL_WV_CONTROL_GAP_MS || in->pilotXy || in->recovery ||
        (s->capturing && !in->captureStop)) {
        vtolWvResetVector(s);
    } else {
        // A degree of compensating tilt corresponds to about 17 cm/s^2 near hover.
        vtolWvObserveMotion(&s->vector, &in->sample, now, in->deadbandDeg * 17.12f,
            s->aligning ? fmaxf(15, in->rateLimit) : 15, in->altitudeOnly);
        if (!s->vector.ready) {
            s->aligning = false;
        }
    }
    if (s->cancelled) {
        vtolWvClearTilt(s);
        s->wasOwner = false;
        out.status = VTOL_WV_CONTROL_CANCELLED;
        return out;
    }
    // ALTHOLD has no navigation tilt demand. Never infer wind from the pilot's
    // bank angle or hold an old command while the pilot flies a manoeuvre.
    if (in->altitudeOnly && !s->vector.ready) {
        vtolWvClearTilt(s);
        s->wasOwner = false;
        s->suspended = true;
        out.status = VTOL_WV_CONTROL_OBSERVING;
        return out;
    }
    if (in->transition || !in->vtolMc || s->tailsitter != in->tailsitter) {
        vtolWvClearTilt(s);
        s->tailsitter = in->tailsitter;
        s->wasOwner = s->capturing = false;
        s->suspended = true;
        return out;
    }
    if (in->captureStop || in->captureAlign) {
        // Braking/ALIGN has its own heading owner. Do not retain its maneuver
        // tilt and inject it into the first ordinary navigation update.
        vtolWvClearTilt(s);
        s->wasOwner = false;
        s->suspended = s->capturing = true;
        s->commandCd = isfinite(in->inheritedHeadingCd) ? vtolWvWrap(in->inheritedHeadingCd) :
            (isfinite(in->yawCd) ? vtolWvWrap(in->yawCd) : 0);
        out.status = VTOL_WV_CONTROL_OBSERVING;
        return out;
    }
    if (!valid || elapsed > VTOL_WV_CONTROL_GAP_MS || in->pilotXy || in->recovery) {
        vtolWvClearTilt(s);
        s->suspended = true;
        s->capturing = false;
        out.status = in->recovery ? VTOL_WV_CONTROL_RECOVERY : VTOL_WV_CONTROL_OBSERVING;
        // Keep a sensor dropout from exposing a different route bearing. During
        // attitude recovery remove heading lead rather than adding a wind turn.
        if (s->wasOwner && in->controlValid && isfinite(in->yawCd) && !in->pilotXy) {
            if (in->recovery) {
                s->commandCd = vtolWvWrap(in->yawCd);
            }
            out.ownsHeading = true;
            out.commandCd = (int32_t)lrintf(s->commandCd) % 36000;
        } else {
            // Once heading is released to the pilot/another controller, a later
            // partial sensor recovery must not resurrect the pre-release target.
            s->wasOwner = false;
        }
        return out;
    }
    out.ownsHeading = s->wasOwner = true;
    out.status = VTOL_WV_CONTROL_HOLD;
    if (s->suspended) {
        // Preserve the last capture command on its handoff, not a newly written
        // route bearing. Manual/recovery/mode re-entry instead captures actual yaw.
        if (!s->capturing) {
            s->commandCd = vtolWvWrap(in->yawCd);
        }
        s->capturing = s->suspended = false;
    } else if (elapsed) {
        const float alpha = elapsed / (float)(VTOL_WV_CONTROL_FILTER_MS + elapsed);
        for (unsigned axis = 0; axis < 2; axis++) {
            const float tilt = in->altitudeOnly ? 0 : in->desiredTiltDeg[axis];
            if (fabsf(tilt) <= in->deadbandDeg) {
                s->filteredTiltDeg[axis] = 0;
            } else {
                // Never continue a stale opposite-sign turn after the command
                // reverses; build the new response smoothly from zero instead.
                if (tilt * s->filteredTiltDeg[axis] < 0) {
                    s->filteredTiltDeg[axis] = 0;
                }
                s->filteredTiltDeg[axis] += alpha * (tilt - s->filteredTiltDeg[axis]);
            }
        }
        const float roll = s->filteredTiltDeg[0];
        float rate = copysignf(fmaxf(0, fabsf(roll) - in->deadbandDeg), roll);
        if (in->tailsitter && !in->altitudeOnly) {
            // Choose the nearer side from significant lateral tilt. Around the
            // ambiguous front/rear direction retain the side, not noise's sign.
            const int8_t previousSide = s->tailsitterSide;
            if (fabsf(in->desiredTiltDeg[0]) > in->deadbandDeg) {
                s->tailsitterSide = in->desiredTiltDeg[0] > 0 ? 1 : -1;
            } else if (!s->tailsitterSide) {
                s->tailsitterSide = 1;
            }
            if (previousSide && previousSide != s->tailsitterSide) {
                s->filteredTiltDeg[1] = 0;
            }
            const float pitch = s->filteredTiltDeg[1];
            rate = -s->tailsitterSide * copysignf(fmaxf(0, fabsf(pitch) - in->deadbandDeg), pitch);
        }
        // One owner: replace, never add to, the tilt-follower rate. Latch the
        // chosen side across the +/-180 discontinuity while support persists.
        if (s->vector.ready) {
            const float reference = s->aligning ? s->vectorTargetCd : s->commandCd;
            const float target = vtolWvHeadingForWind(s->vector.directionCd, reference, in->tailsitter);
            if (!s->aligning && (in->altitudeOnly ||
                    fabsf(vtolWvError(target, s->commandCd)) > VTOL_WV_CONTROL_MAX_LEAD_CD)) {
                s->vectorTargetCd = target;
                s->aligning = true;
            }
            if (s->aligning && !vtolWvDirectionsAgree(lrintf(target), lrintf(s->vectorTargetCd))) {
                vtolWvResetVector(s);
            }
            if (s->aligning) {
                const float error = vtolWvError(s->vectorTargetCd, s->commandCd);
                rate = error * 10.0f / elapsed;
                out.status = VTOL_WV_CONTROL_VECTOR;
                if (fabsf(error) < 1) {
                    s->aligning = false;
                }
            }
        }
        rate = vtolWvBound(rate, in->rateLimit);
        const float delta = rate * elapsed * 0.1f;
        const float lead = vtolWvError(s->commandCd, in->yawCd);
        if (fabsf(lead + delta) <= VTOL_WV_CONTROL_MAX_LEAD_CD || fabsf(lead + delta) < fabsf(lead)) {
            s->commandCd = vtolWvWrap(s->commandCd + delta);
            out.rateDps = rate;
            if (delta != 0 && !s->aligning) {
                out.status = VTOL_WV_CONTROL_TURN;
            }
        }
    }
    out.commandCd = (int32_t)lrintf(s->commandCd) % 36000;
    return out;
}
