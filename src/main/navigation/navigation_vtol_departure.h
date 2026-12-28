/* MC recovery before a navigation-owned FW departure. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "navigation/navigation_vtol_heading_logic.h"
#include "navigation/navigation_vtol_wind_capture.h"

#define NAV_VTOL_RETRY_BASE_MS 45000U
#define NAV_VTOL_DEPARTURE_TOL_CD 500

typedef enum {
    VTOL_DEPARTURE_IDLE,
    VTOL_DEPARTURE_STOP,
    VTOL_DEPARTURE_ALIGN,
    VTOL_DEPARTURE_READY,
    VTOL_DEPARTURE_FAILED,
} vtolDepartureStage_e;

typedef struct {
    vtolDepartureStage_e stage;
    uint32_t startMs, lastMs, budgetMs;
    int32_t command, target;
    bool hasTarget, budgetSet;
} vtolDeparture_t;

typedef struct {
    int32_t yaw, windHeading;
    uint8_t rate;
    bool windValid, trusted, recovery, settled, cancelTurn, release, unstable;
} vtolDepartureInput_t;

static inline void vtolDepartureBegin(vtolDeparture_t *s, int32_t yaw, uint32_t now)
{
    memset(s, 0, sizeof(*s));
    s->stage = VTOL_DEPARTURE_STOP;
    s->command = yaw;
    s->startMs = s->lastMs = now;
    s->budgetMs = NAV_VTOL_RETRY_BASE_MS;
}

static inline vtolDepartureStage_e vtolDepartureUpdate(vtolDeparture_t *s, const vtolDepartureInput_t *in,
    uint32_t now)
{
    const uint32_t dt = now - s->lastMs;
    s->lastMs = now;
    if (now - s->startMs >= s->budgetMs) {
        return s->stage = VTOL_DEPARTURE_FAILED;
    }
    if (in->release && !in->recovery && in->trusted && !in->cancelTurn) {
        // Keep the original yaw error while relief qualifies. Following actual
        // yaw would cancel saturation confirmation on the next sample.
        return s->stage = VTOL_DEPARTURE_STOP;
    }
    if (in->cancelTurn || !in->rate || !in->trusted || in->recovery ||
        (s->stage == VTOL_DEPARTURE_ALIGN && (in->unstable ||
        abs(navVtolHeadingError(s->command, in->yaw)) > NAV_VTOL_WIND_HEADING_MAX_LEAD_CD))) {
        s->command = in->yaw;
        s->hasTarget = false;
        s->stage = VTOL_DEPARTURE_STOP;
        if (!in->settled || !in->trusted || in->recovery || in->release || in->unstable) {
            return s->stage;
        }
        if (in->cancelTurn || !in->rate) {
            return s->stage = VTOL_DEPARTURE_READY;
        }
        return s->stage;
    }
    if (s->stage == VTOL_DEPARTURE_STOP) {
        if (!in->settled) {
            return s->stage;
        }
        if (in->windValid) {
            s->target = in->windHeading;
            s->hasTarget = true;
        }
        if (!s->hasTarget) {
            // Allow two clean observation windows after braking, not an
            // indefinite wait for a direction in calm air.
            if (now - s->startMs < VTOL_MC_SETTLE_TIME_MS + 2 * VTOL_WV_WINDOW_MS) {
                return s->stage;
            }
            return s->stage = VTOL_DEPARTURE_READY;
        }
        s->command = in->yaw;
        if (!s->budgetSet) {
            const uint32_t turnMs = abs(navVtolHeadingError(s->target, in->yaw)) * 10U / in->rate;
            s->budgetMs += turnMs < NAV_VTOL_RETRY_BASE_MS ? turnMs : NAV_VTOL_RETRY_BASE_MS;
            s->budgetSet = true;
        }
        return s->stage = VTOL_DEPARTURE_ALIGN;
    }
    s->command = navVtolHeadingStepLimited(s->command, s->target, in->yaw, dt, in->rate);
    if (s->command == s->target && abs(navVtolHeadingError(s->target, in->yaw)) <= NAV_VTOL_DEPARTURE_TOL_CD &&
        in->settled) {
        s->stage = VTOL_DEPARTURE_READY;
    }
    return s->stage;
}
