/* VTOL compensation direction, not a meteorological wind estimate. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define VTOL_WV_WINDOW_MS 500U
#define VTOL_WV_SAMPLE_GAP_MS 250U
#define VTOL_WV_AGREEMENT_CD 2000
#define VTOL_WV_MAX_SPEED_CMS 150
#define VTOL_WV_MAX_DEMAND_CMS 100
#define VTOL_WV_MAX_ACCEL_CMSS 60
#define VTOL_WV_MIN_FORCE_CMSS 35

// Exit thresholds, NOT a guarantee of available stopping distance.
#define VTOL_WV_DRIFT_LIMIT_CM 100
#define VTOL_WV_DRIFT_FLOOR_CM 500
#define VTOL_WV_DRIFT_HOME_FLOOR_CM 2000
#define VTOL_WV_DRIFT_TIME_MS 1000U
#define VTOL_WV_DRIFT_LEVEL_MS 250U
#define VTOL_WV_YAW_LEAD_CD 1500

typedef enum {
    VTOL_WV_HEIGHT_BLOCKED,
    VTOL_WV_HEIGHT_AGL,
    VTOL_WV_HEIGHT_HOME,
} vtolWvHeight_e;

typedef struct {
    float agl, aboveHome;
    int32_t range, maxRange;
    uint16_t landMin, landMax;
    bool aglTrusted, homeValid, rangeFault;
} vtolWvHeightInput_t;

static inline vtolWvHeight_e vtolWvDriftHeight(const vtolWvHeightInput_t *in)
{
    const int32_t floorCm = in->landMin > VTOL_WV_DRIFT_FLOOR_CM ? in->landMin : VTOL_WV_DRIFT_FLOOR_CM;
    // A close return vetoes release even before the AGL filter converges.
    if (in->rangeFault || (in->range >= 0 && in->range <= floorCm)) {
        return VTOL_WV_HEIGHT_BLOCKED;
    }
    if (in->aglTrusted) {
        return isfinite(in->agl) && in->agl > floorCm && in->range > floorCm && in->range <= in->maxRange ?
            VTOL_WV_HEIGHT_AGL : VTOL_WV_HEIGHT_BLOCKED;
    }
    // Home-relative altitude is not terrain clearance. Require extra margin.
    return in->homeValid && isfinite(in->aboveHome) && in->aboveHome > VTOL_WV_DRIFT_HOME_FLOOR_CM &&
        in->aboveHome > in->landMax ? VTOL_WV_HEIGHT_HOME : VTOL_WV_HEIGHT_BLOCKED;
}

typedef struct {
    uint32_t sinceMs, lastMs;
    float north, east;
    bool pending, active, spent;
    uint8_t heightSource;
    bool measured;
    int16_t directionCd;
    uint32_t measuredMs;
} vtolWvDrift_t;

typedef struct {
    bool allowed, saturated, zProtection, pilot, failsafe, restricted;
    float north, east, speed, verticalSpeed;
    vtolWvHeight_e heightSource;
    int32_t yawErrorCd;
} vtolWvDriftInput_t;

static inline bool vtolWvDriftUpdate(vtolWvDrift_t *s, const vtolWvDriftInput_t *in, uint32_t now)
{
    const uint32_t elapsed = now - s->sinceMs;
    const uint32_t gap = now - s->lastMs;
    s->lastMs = now;
    const bool safe = in->allowed && !in->zProtection && !in->pilot && !in->failsafe && !in->restricted &&
        isfinite(in->north) && isfinite(in->east) &&
        in->heightSource != VTOL_WV_HEIGHT_BLOCKED &&
        fabsf(in->verticalSpeed) < 100 && in->speed >= 0 && in->speed < VTOL_WV_MAX_SPEED_CMS;
    if (s->active) {
        const float dn = in->north - s->north, de = in->east - s->east;
        s->active = safe && s->heightSource == in->heightSource &&
            gap <= VTOL_WV_SAMPLE_GAP_MS && elapsed < VTOL_WV_DRIFT_TIME_MS &&
            dn * dn + de * de < VTOL_WV_DRIFT_LIMIT_CM * VTOL_WV_DRIFT_LIMIT_CM &&
            (in->yawErrorCd > VTOL_WV_YAW_LEAD_CD || in->yawErrorCd < -VTOL_WV_YAW_LEAD_CD);
        return s->active;
    }

    // Time alone cannot trigger a release. Require a near-stop and sustained
    // lost heading authority, not a normal braking or alignment transient.
    if (s->spent || !safe || in->speed > VTOL_WV_MAX_DEMAND_CMS || !in->saturated ||
        (in->yawErrorCd <= VTOL_WV_YAW_LEAD_CD && in->yawErrorCd >= -VTOL_WV_YAW_LEAD_CD)) {
        s->pending = false;
        return false;
    }
    if (!s->pending || gap > VTOL_WV_SAMPLE_GAP_MS || s->heightSource != in->heightSource) {
        s->pending = true;
        s->heightSource = in->heightSource;
        s->sinceMs = now;
    } else if (elapsed >= VTOL_WV_DRIFT_TIME_MS) {
        s->pending = false;
        s->active = s->spent = true;
        s->north = in->north;
        s->east = in->east;
        s->sinceMs = now;
    }
    return s->active;
}

typedef struct {
    float velocity[3], acceleration[3]; // North, east, up; cm/s and cm/s^2.
    float slope[2];                     // Horizontal thrust per unit vertical thrust, NE.
    float speedDemand, yawRate;
    bool valid, fresh;
} vtolWvSample_t;

typedef struct {
    uint32_t startMs, sampleMs;
    float startVelocity[3], slope[2], force[2];
    int16_t directionCd; // Signed, -18000..18000.
    bool started, previousValid, ready;
} vtolWvVector_t;

static inline bool vtolWvDirectionsAgree(int a, int b)
{
    const int d = (a - b + 54000) % 36000 - 18000;
    return d >= -VTOL_WV_AGREEMENT_CD && d <= VTOL_WV_AGREEMENT_CD;
}

static inline float vtolWvNormSquared(float x, float y)
{
    return x * x + y * y;
}

static inline bool vtolWvSameDirection(const float *a, const float *b)
{
    const float dot = a[0] * b[0] + a[1] * b[1];
    // Both vectors must point the same way within 20 degrees.
    return dot > 0 && fabsf(a[0] * b[1] - a[1] * b[0]) <= 0.36397023f * dot;
}

static inline bool vtolWvSampleUsable(const vtolWvSample_t *in)
{
    return in->valid && in->speedDemand <= VTOL_WV_MAX_DEMAND_CMS &&
        vtolWvNormSquared(in->velocity[0], in->velocity[1]) <= VTOL_WV_MAX_SPEED_CMS * VTOL_WV_MAX_SPEED_CMS &&
        fabsf(in->velocity[2]) <= 100 && isfinite(in->yawRate) &&
        isfinite(in->acceleration[0]) && isfinite(in->acceleration[1]) && isfinite(in->acceleration[2]) &&
        isfinite(in->slope[0]) && isfinite(in->slope[1]);
}

static inline void vtolWvObserveMotion(vtolWvVector_t *s, const vtolWvSample_t *in, uint32_t now,
    float minForce, float maxYawRate, bool drifting)
{
    const uint32_t dt = now - s->sampleMs;
    if (!vtolWvSampleUsable(in) || fabsf(in->yawRate) > maxYawRate ||
        (s->started && dt > VTOL_WV_SAMPLE_GAP_MS)) {
        memset(s, 0, sizeof(*s));
        return;
    }
    if (!in->fresh) {
        return;
    }
    s->sampleMs = now;
    if (!s->started) {
        s->started = true;
        s->startMs = now;
        memcpy(s->startVelocity, in->velocity, sizeof(s->startVelocity));
        return;
    }

    // Integrate in earth axes. Remove the acceleration actually achieved, once
    // from the IMU and separately from delta-velocity over the same interval.
    const float gravity = 980.665f;
    for (unsigned i = 0; i < 2; i++) {
        s->slope[i] += in->slope[i] * dt;
        s->force[i] += (in->slope[i] * (gravity + in->acceleration[2]) - in->acceleration[i]) * dt;
    }
    const uint32_t window = now - s->startMs;
    if (window < (drifting ? VTOL_WV_WINDOW_MS / 2 : VTOL_WV_WINDOW_MS)) {
        return;
    }
    const float inv = 1.0f / window;
    const float vertical = gravity + (in->velocity[2] - s->startVelocity[2]) * 1000 * inv;
    float accel[2], residual[2];
    for (unsigned i = 0; i < 2; i++) {
        accel[i] = (in->velocity[i] - s->startVelocity[i]) * 1000 * inv;
        residual[i] = s->slope[i] * inv * vertical - accel[i];
        s->force[i] *= inv;
    }
    const float threshold = fmaxf(minForce, VTOL_WV_MIN_FORCE_CMSS);
    // At level in free drift, the opposite of the CHANGE of velocity must
    // corroborate the external force. Ground track includes residual braking.
    const float opposing[2] = {-accel[0], -accel[1]};
    const float accelSq = vtolWvNormSquared(accel[0], accel[1]);
    const bool consistent = drifting ?
        (accelSq >= threshold * threshold && vtolWvSameDirection(opposing, residual)) :
        (accelSq <= VTOL_WV_MAX_ACCEL_CMSS * VTOL_WV_MAX_ACCEL_CMSS && vtolWvSameDirection(s->slope, residual));
    const bool valid = consistent &&
        vtolWvNormSquared(residual[0], residual[1]) >= threshold * threshold &&
        vtolWvNormSquared(s->force[0], s->force[1]) >= threshold * threshold &&
        vtolWvSameDirection(s->force, residual);
    s->ready = false;
    if (valid) {
        const int16_t direction = lrintf(atan2f(residual[1], residual[0]) * (18000.0f / 3.14159265f));
        s->ready = s->previousValid && vtolWvDirectionsAgree(direction, s->directionCd);
        s->directionCd = direction;
    }
    s->previousValid = valid;
    s->startMs = now;
    memcpy(s->startVelocity, in->velocity, sizeof(s->startVelocity));
    memset(s->force, 0, sizeof(s->force));
    memset(s->slope, 0, sizeof(s->slope));
}

static inline void vtolWvObserve(vtolWvVector_t *s, const vtolWvSample_t *in, uint32_t now,
    float minForce, float maxYawRate)
{
    vtolWvObserveMotion(s, in, now, minForce, maxYawRate, false);
}
