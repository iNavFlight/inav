/* Diagnostic-only VTOL weathervaning. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <math.h>

// Diagnostic assumptions, not flight-control gains or a wind estimator.
#define VTOL_WV_DEADBAND_DECI_DEG 10.0f
#define VTOL_WV_ACTIVATION_TIME_MS 2000U
#define VTOL_WV_MAX_SAMPLE_GAP_MS 250U
#define VTOL_WV_FILTER_TIME_MS 1000.0f
#define VTOL_WV_FORCE_FILTER_TIME_MS 500.0f

// Diagnostic status only: never feed these bits into the tilt candidate's blockers.
typedef enum {
    VTOL_WV_STATUS_FORCE_UNAVAILABLE = 1U << 12,
    VTOL_WV_STATUS_WIND_VALID = 1U << 13,
    VTOL_WV_STATUS_IMU_NOT_READY = 1U << 14,
    VTOL_WV_STATUS_ACC_CLIPPED = 1U << 15,
    VTOL_WV_STATUS_ACC_NONFINITE = 1U << 16,
    VTOL_WV_STATUS_FORCE_RANGE = 1U << 17,
    VTOL_WV_STATUS_RTH_CAPTURE = 1U << 18,
    VTOL_WV_STATUS_MISSION_CAPTURE = 1U << 19,
    VTOL_WV_STATUS_PROTECTION_CAPTURE = 1U << 20,
    VTOL_WV_STATUS_WIND_AVAILABLE = 1U << 21,
    VTOL_WV_STATUS_MARKER_HEADING = 1U << 22,
} vtolWeathervaneStatus_e;

#define VTOL_WV_OBSERVATION_STATUS_MASK ((1U << 23) - (1U << 13))

typedef enum {
    VTOL_WV_BLOCK_CONTEXT = 1 << 0,
    VTOL_WV_BLOCK_TRANSITION = 1 << 1,
    VTOL_WV_BLOCK_CAPTURE = 1 << 2,
    VTOL_WV_BLOCK_RECOVERY = 1 << 3,
    VTOL_WV_BLOCK_HEADING_OWNER = 1 << 4,
    VTOL_WV_BLOCK_LANDING = 1 << 5,
    VTOL_WV_BLOCK_PILOT = 1 << 6,
    VTOL_WV_BLOCK_ESTIMATE = 1 << 7,
    VTOL_WV_BLOCK_MOVEMENT = 1 << 8,
    // Bit 9 was the removed tilt/gyro gate; do not reuse it in existing logs.
    VTOL_WV_BLOCK_ACTIVATION = 1 << 10,
    VTOL_WV_BLOCK_GAP = 1 << 11,
} vtolWeathervaneBlock_e;

typedef struct {
    uint8_t session; // Zero: inactive. Nonzero: actual POSH/RTH/WP owner, not RC switch position.
    uint16_t blockers;
    bool pilotYawAccepted;
    float desiredTilt[2]; // Roll/pitch, deci-degrees, MC control frame.
    float actualVelocity[2]; // Horizontal NE, cm/s. Climbing/descending is not a calmness gate.
    float desiredVelocity[2];
    float horizontalLimit;
    float yawRateLimit; // deg/s, from heading_hold_rate_limit
    bool lateralForceValid;
    float lateralForce; // Aligned IMU body Y specific force, cm/s^2; not earth acceleration.
} vtolWeathervaneInput_t;

typedef struct {
    uint32_t lastUpdateMs;
    uint16_t activeMs;
    uint8_t session;
    bool initialized;
    bool pilotCancelled;
    bool eligible;
    float filtered[2];
    bool forceInitialized;
    float filteredForce;
} vtolWeathervaneState_t;

typedef struct {
    uint16_t blockers;
    uint16_t activeMs;
    float raw[2]; // Hypothetical nose/side heading rates, deg/s, positive clockwise, unity gain.
    float filtered[2]; // Zero while blocked or during the activation delay.
    bool forceValid;
    float rawForce;
    float filteredForce; // Observation only, including during activation; not a yaw command.
} vtolWeathervaneOutput_t;

static inline uint32_t vtolWeathervaneForceStatus(bool imuReady, bool clipped, const float acceleration[3])
{
    uint32_t status = (imuReady ? 0 : VTOL_WV_STATUS_IMU_NOT_READY) |
        (clipped ? VTOL_WV_STATUS_ACC_CLIPPED : 0);
    if (!isfinite(acceleration[0]) || !isfinite(acceleration[1]) || !isfinite(acceleration[2])) {
        status |= VTOL_WV_STATUS_ACC_NONFINITE;
    }
    if (isfinite(acceleration[1]) && fabsf(acceleration[1]) > INT16_MAX) {
        status |= VTOL_WV_STATUS_FORCE_RANGE;
    }
    return status;
}

static inline uint32_t vtolWeathervaneWindStatus(bool available, bool valid, float north, float east)
{
    if (!available) {
        return 0;
    }
    // Validity is not proof of wind direction/strength or a new freshness policy.
    return VTOL_WV_STATUS_WIND_AVAILABLE |
        (valid && isfinite(north) && isfinite(east) ? VTOL_WV_STATUS_WIND_VALID : 0);
}

static inline uint32_t vtolWeathervaneCaptureStatus(bool rth, bool mission, bool protection)
{
    return (rth ? VTOL_WV_STATUS_RTH_CAPTURE : 0) |
        (mission ? VTOL_WV_STATUS_MISSION_CAPTURE : 0) |
        (protection ? VTOL_WV_STATUS_PROTECTION_CAPTURE : 0);
}

static inline uint32_t vtolWeathervaneDebugFlags(const vtolWeathervaneOutput_t *output, uint32_t observationStatus)
{
    // Compose only after the observer update; status must never become an eligibility input.
    return output->blockers | (observationStatus & VTOL_WV_OBSERVATION_STATUS_MASK) |
        (output->forceValid ? 0 : VTOL_WV_STATUS_FORCE_UNAVAILABLE);
}

static inline float vtolWeathervaneLimitRate(float rate, float limit)
{
    return rate > limit ? limit : (rate < -limit ? -limit : rate);
}

static inline vtolWeathervaneOutput_t vtolWeathervaneUpdate(
    vtolWeathervaneState_t *state, const vtolWeathervaneInput_t *input, uint32_t nowMs)
{
    vtolWeathervaneOutput_t output = { .blockers = 0, .activeMs = 0, .raw = {0, 0}, .filtered = {0, 0},
        .forceValid = false, .rawForce = 0, .filteredForce = 0 };
    if (!state->initialized || state->session != input->session || !input->session) {
        *state = (vtolWeathervaneState_t){ .lastUpdateMs = nowMs, .activeMs = 0, .session = input->session,
            .initialized = true, .pilotCancelled = false, .eligible = false, .filtered = {0, 0},
            .forceInitialized = false, .filteredForce = 0 };
    }
    const uint32_t elapsedMs = nowMs - state->lastUpdateMs;
    state->lastUpdateMs = nowMs;
    state->pilotCancelled |= input->session && input->pilotYawAccepted;
    output.blockers = input->blockers;
    if (!input->session) {
        output.blockers |= VTOL_WV_BLOCK_CONTEXT;
    }
    if (state->pilotCancelled) {
        output.blockers |= VTOL_WV_BLOCK_PILOT;
    }
    if (elapsedMs > VTOL_WV_MAX_SAMPLE_GAP_MS) {
        output.blockers |= VTOL_WV_BLOCK_GAP;
    }

    bool finite = isfinite(input->horizontalLimit) && input->horizontalLimit > 0 &&
        isfinite(input->yawRateLimit) && input->yawRateLimit >= 0;
    for (unsigned axis = 0; axis < 2; axis++) {
        finite &= isfinite(input->desiredTilt[axis]) && isfinite(input->actualVelocity[axis]) &&
            isfinite(input->desiredVelocity[axis]);
    }
    if (!finite) {
        output.blockers |= VTOL_WV_BLOCK_ESTIMATE;
    }
    // Retain a coarse translation/braking screen, not a claim that slower corrections are wind.
    const float speedLimitSquared = input->horizontalLimit * input->horizontalLimit;
    if (input->actualVelocity[0] * input->actualVelocity[0] +
            input->actualVelocity[1] * input->actualVelocity[1] > speedLimitSquared ||
        input->desiredVelocity[0] * input->desiredVelocity[0] +
            input->desiredVelocity[1] * input->desiredVelocity[1] > speedLimitSquared) {
        output.blockers |= VTOL_WV_BLOCK_MOVEMENT;
    }
    if (output.blockers) {
        state->activeMs = 0;
        state->eligible = false;
        state->filtered[0] = state->filtered[1] = 0;
        state->forceInitialized = false;
        state->filteredForce = 0;
        return output;
    }

    // Keep this observation independent: invalid force must not inhibit or restart the tilt path.
    // Bound the diagnostic representation before filtering/rounding, not as a wind-quality gate.
    if (input->lateralForceValid && isfinite(input->lateralForce) && fabsf(input->lateralForce) <= INT16_MAX) {
        output.forceValid = true;
        output.rawForce = input->lateralForce;
        if (!state->forceInitialized) {
            state->filteredForce = input->lateralForce;
            state->forceInitialized = true;
        } else {
            const float alpha = elapsedMs / (VTOL_WV_FORCE_FILTER_TIME_MS + elapsedMs);
            state->filteredForce += alpha * (input->lateralForce - state->filteredForce);
        }
        output.filteredForce = state->filteredForce;
    } else {
        state->forceInitialized = false;
        state->filteredForce = 0;
    }

    const float roll = input->desiredTilt[0];
    const float pitch = input->desiredTilt[1];
    const float rollError = fabsf(roll) - VTOL_WV_DEADBAND_DECI_DEG;
    const float pitchError = fabsf(pitch) - VTOL_WV_DEADBAND_DECI_DEG;
    if (rollError > 0) {
        output.raw[0] = (roll > 0 ? rollError : -rollError) * 0.1f;
    }
    // At zero lateral tilt the choice between the two broadside headings is ambiguous.
    if (rollError > 0 && pitchError > 0) {
        output.raw[1] = pitchError * 0.1f;
        // INAV positive navigation pitch demands forward acceleration.
        if ((pitch > 0) == (roll > 0)) {
            output.raw[1] = -output.raw[1];
        }
    }
    const uint32_t eligibleMs = state->eligible ? elapsedMs : 0;
    const uint32_t activeMs = state->activeMs + eligibleMs;
    state->activeMs = activeMs < VTOL_WV_ACTIVATION_TIME_MS ? activeMs : VTOL_WV_ACTIVATION_TIME_MS;
    state->eligible = true;
    const float alpha = eligibleMs / (VTOL_WV_FILTER_TIME_MS + eligibleMs);
    for (unsigned axis = 0; axis < 2; axis++) {
        output.raw[axis] = vtolWeathervaneLimitRate(output.raw[axis], input->yawRateLimit);
        // Do not publish a stale opposite-sign rate after crossing the deadband or changing sides.
        if (output.raw[axis] == 0 || state->filtered[axis] * output.raw[axis] < 0) {
            state->filtered[axis] = 0;
        }
        state->filtered[axis] += alpha * (output.raw[axis] - state->filtered[axis]);
        state->filtered[axis] = vtolWeathervaneLimitRate(state->filtered[axis], input->yawRateLimit);
        if (state->activeMs >= VTOL_WV_ACTIVATION_TIME_MS) {
            output.filtered[axis] = state->filtered[axis];
        }
    }
    output.activeMs = state->activeMs;
    if (state->activeMs < VTOL_WV_ACTIVATION_TIME_MS) {
        output.blockers = VTOL_WV_BLOCK_ACTIVATION;
    }
    return output;
}
