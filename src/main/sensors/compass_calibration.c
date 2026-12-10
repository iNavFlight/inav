/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * INAV is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with INAV.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <math.h>
#include <string.h>

#include "platform.h"

#ifdef USE_MAG_GUIDED_CAL

#include "build/build_config.h"

#include "common/ellipsoid_fit.h"
#include "common/maths.h"
#include "common/utils.h"

#include "drivers/light_led.h"
#include "drivers/time.h"

#include "fc/config.h"

#include "flight/imu.h"

#include "io/beeper.h"

#include "sensors/acceleration.h"
#include "sensors/compass.h"
#include "sensors/compass_calibration.h"

#define MAG_CAL_TIMEOUT_US          (60 * 1000 * 1000)  // without a new sample
#define MAG_CAL_HOLD_US             (500 * 1000)        // on a side before it counts, so passing through one doesn't
#define MAG_CAL_SCALE_RATIO_MAX     5.0f                // per axis against the mean, as ArduPilot (0.2 to 5)
#define MAG_CAL_CROSS_MAX           1.0f                // of the mean scale, as ArduPilot
#define MAG_CAL_FULL_FIT_SIDES      3                   // fewer leave the cross terms unknown: offset and radius only
#define MAG_CAL_RESIDUAL_MAX        0.1f                // of the field: loose, a hand calibration in a clean place gives 1-3 %
#define MAG_CAL_OFFSET_ERROR_MAX    0.05f               // of the field: good sets of sides stay below 4 %, degenerate ones above 8 %

static magCalStatus_t status = { .side = -1, .binsPerSide = MAG_CAL_BINS_PER_SIDE, .binsForSide = MAG_CAL_BINS_FOR_SIDE };
STATIC_ASSERT(sizeof(magCalStatus_t) == 10, magCalStatus_t_size);
// One sample per bin, read only where its bit is set: FASTRAM is not cleared at boot on every MCU
FASTRAM int16_t magCalSamples[MAG_CAL_SIDES * MAG_CAL_BINS_PER_SIDE][XYZ_AXIS_COUNT];
static uint16_t calBins[MAG_CAL_SIDES];
static timeUs_t lastSampleAt;
static timeUs_t restingSince;
static int8_t restingOn = -1;

// The body axis pointing up, as the six position accelerometer calibration tells it: 33 degrees of tilt tolerated
static int8_t magCalRestingSide(void)
{
    const float x = fabsf(acc.accADCf[X]);
    const float y = fabsf(acc.accADCf[Y]);
    const float z = fabsf(acc.accADCf[Z]);

    if (z / 1.5f > x && z / 1.5f > y) {
        return acc.accADCf[Z] > 0 ? 0 : 1;
    }
    if (x / 1.5f > y && x / 1.5f > z) {
        return acc.accADCf[X] > 0 ? 2 : 3;
    }
    if (y / 1.5f > x && y / 1.5f > z) {
        return acc.accADCf[Y] > 0 ? 4 : 5;
    }
    return -1;
}

// The turn about the vertical, as the azimuth of a body axis that lies flat on this side: no heading singularity
static int magCalBin(int side)
{
    fpVector3_t v = { .v = { 0.0f, 0.0f, 0.0f } };
    v.v[side < 2 ? X : (side < 4 ? Y : Z)] = 1.0f;
    imuTransformVectorBodyToEarth(&v);
    const float azimuth = atan2_approx(v.y, v.x) + M_PIf;
    return constrain(lrintf(floorf(azimuth * MAG_CAL_BINS_PER_SIDE / (2.0f * M_PIf))), 0, MAG_CAL_BINS_PER_SIDE - 1);
}

static void magCalFinish(magCalFailure_e failure)
{
    status.phase = failure == MAG_CAL_FAIL_NONE ? MAG_CAL_SUCCESS : MAG_CAL_FAILED;
    status.failure = failure;
    status.side = -1;
    if (failure != MAG_CAL_FAIL_NONE && failure != MAG_CAL_FAIL_CANCELLED) {
        beeper(BEEPER_ACTION_FAIL);
    }
}

// maggain holds the gain matrix G in raw counts, calibrated = 1024 * inverse(G) * (raw - magzero): G = radius * inverse(M)
static bool magCalStore(const ellipsoidFit_t *fit)
{
    const float mean = (fit->diag[X] + fit->diag[Y] + fit->diag[Z]) / 3.0f;
    for (int i = 0; i < XYZ_AXIS_COUNT; i++) {
        // Written to fail on NaN too
        if (!(fit->diag[i] > mean / MAG_CAL_SCALE_RATIO_MAX && fit->diag[i] < mean * MAG_CAL_SCALE_RATIO_MAX &&
              fabsf(fit->offdiag[i]) < mean * MAG_CAL_CROSS_MAX && fabsf(fit->offset[i]) < INT16_MAX)) {
            return false;
        }
    }

    const float m[6] = { fit->diag[X], fit->diag[Y], fit->diag[Z], fit->offdiag[0], fit->offdiag[1], fit->offdiag[2] };
    float gain[6];
    if (!(symmetric3x3Inverse(m, fit->radius, gain) > 0.0f)) {
        return false;
    }
    for (int i = 0; i < 6; i++) {
        if (!(fabsf(gain[i]) < INT16_MAX) || (i < 3 && !(gain[i] >= 1.0f))) {
            return false;
        }
    }

    for (int i = 0; i < XYZ_AXIS_COUNT; i++) {
        compassConfigMutable()->magZero.raw[i] = lrintf(fit->offset[i]);
        compassConfigMutable()->magGain[i] = lrintf(gain[i]);
        compassConfigMutable()->magGainCross[i] = lrintf(gain[3 + i]);
    }
    return true;
}

static void magCalSolve(void)
{
    // Packed in place, in order: a sample only ever moves to a lower index
    uint16_t count = 0;
    for (int side = 0; side < MAG_CAL_SIDES; side++) {
        for (int bin = 0; bin < MAG_CAL_BINS_PER_SIDE; bin++) {
            if (calBins[side] & BIT(bin)) {
                memmove(magCalSamples[count++], magCalSamples[side * MAG_CAL_BINS_PER_SIDE + bin], sizeof(magCalSamples[0]));
            }
        }
    }

    ellipsoidFit_t fit;
    const bool full = __builtin_popcount(status.sidesDone) >= MAG_CAL_FULL_FIT_SIDES;
    if (!ellipsoidFitSolve((const int16_t (*)[XYZ_AXIS_COUNT])magCalSamples, count, full, &fit)) {
        magCalFinish(MAG_CAL_FAIL_FIT);
        return;
    }
    const float residual = fit.residual / fit.radius;
    status.residual = residual >= 0.0f && residual < 65.0f ? lrintf(residual * 1000.0f) : UINT16_MAX;
    // Steel or a powered circuit nearby bends the samples off any ellipsoid
    if (!(residual >= 0.0f && residual <= MAG_CAL_RESIDUAL_MAX)) {
        magCalFinish(MAG_CAL_FAIL_RESIDUAL);
    } else if (!(fit.offsetError <= MAG_CAL_OFFSET_ERROR_MAX)) {
        magCalFinish(MAG_CAL_FAIL_UNCONSTRAINED);
    } else if (!magCalStore(&fit)) {
        magCalFinish(MAG_CAL_FAIL_RANGE);
    } else {
        magCalFinish(MAG_CAL_FAIL_NONE);
        saveConfigAndNotify();
    }
}

void magCalibrationStart(uint8_t sidesRequired)
{
    memset(calBins, 0, sizeof(calBins));
    memset(&status, 0, sizeof(status));
    status.binsPerSide = MAG_CAL_BINS_PER_SIDE;
    status.binsForSide = MAG_CAL_BINS_FOR_SIDE;
    status.phase = MAG_CAL_COLLECTING;
    status.sidesRequired = sidesRequired ? (sidesRequired & MAG_CAL_SIDES_ALL) : MAG_CAL_SIDES_ALL;
    status.side = -1;
    restingOn = -1;
    lastSampleAt = micros();
    beeper(BEEPER_ACTION_SUCCESS);

    // One side leaves the offset along the vertical unknown
    if (__builtin_popcount(status.sidesRequired) < 2) {
        magCalFinish(MAG_CAL_FAIL_SIDES);
    }
}

void magCalibrationCancel(void)
{
    if (status.phase == MAG_CAL_COLLECTING) {
        magCalFinish(MAG_CAL_FAIL_CANCELLED);
    }
}

bool magCalibrationIsActive(void)
{
    return status.phase == MAG_CAL_COLLECTING;
}

const magCalStatus_t *magCalibrationGetStatus(void)
{
    return &status;
}

void magCalibrationCheckTimeout(timeUs_t currentTimeUs)
{
    if (status.phase == MAG_CAL_COLLECTING && cmpTimeUs(currentTimeUs, lastSampleAt) > MAG_CAL_TIMEOUT_US) {
        magCalFinish(MAG_CAL_FAIL_TIMEOUT);
    }
}

magCalUpdate_e magCalibrationUpdate(timeUs_t currentTimeUs, const int16_t raw[XYZ_AXIS_COUNT])
{
    if (status.phase != MAG_CAL_COLLECTING) {
        return MAG_CAL_UPDATE_NONE;
    }
    LED0_TOGGLE;

    if (cmpTimeUs(currentTimeUs, lastSampleAt) > MAG_CAL_TIMEOUT_US) {
        magCalFinish(MAG_CAL_FAIL_TIMEOUT);
        return MAG_CAL_UPDATE_NONE;
    }

    const int8_t side = magCalRestingSide();
    if (side != restingOn) {
        restingOn = side;
        restingSince = currentTimeUs;
    }
    if (side < 0 || !(status.sidesRequired & BIT(side)) || (status.sidesDone & BIT(side)) ||
        cmpTimeUs(currentTimeUs, restingSince) < MAG_CAL_HOLD_US) {
        status.side = -1;
        return MAG_CAL_UPDATE_NONE;
    }
    status.side = side;
    status.sideBins = __builtin_popcount(calBins[side]);

    const int bin = magCalBin(side);
    if (calBins[side] & BIT(bin)) {
        return MAG_CAL_UPDATE_NONE;
    }
    calBins[side] |= BIT(bin);
    memcpy(magCalSamples[side * MAG_CAL_BINS_PER_SIDE + bin], raw, sizeof(magCalSamples[0]));
    lastSampleAt = currentTimeUs;
    status.sideBins++;

    if (status.sideBins >= MAG_CAL_BINS_FOR_SIDE) {
        status.sidesDone |= BIT(side);
        status.side = -1;
        if (status.sidesDone == status.sidesRequired) {
            magCalSolve();
            return status.phase == MAG_CAL_SUCCESS ? MAG_CAL_UPDATE_SAVED : MAG_CAL_UPDATE_SAMPLE;
        }
        beeper(BEEPER_ACTION_SUCCESS);
    }
    return MAG_CAL_UPDATE_SAMPLE;
}

#endif
