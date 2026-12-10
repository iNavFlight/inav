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

#ifdef USE_MAG_LEARN

#include "build/build_config.h"

#include "common/bitarray.h"
#include "common/ellipsoid_fit.h"
#include "common/maths.h"
#include "common/utils.h"

#include "sensors/compass_calibration.h"
#include "sensors/compass_learn.h"

magLearnStatus_t magLearnStatus;

// Read only where magLearnFilled is set: AT32 startup leaves FASTRAM uncleared
#ifdef USE_MAG_GUIDED_CAL
STATIC_ASSERT(sizeof(magCalSamples) >= sizeof(int16_t[MAG_LEARN_BINS][XYZ_AXIS_COUNT]), magLearnSample_fits);
static int16_t (*const magLearnSample)[XYZ_AXIS_COUNT] = magCalSamples;
#else
STATIC_FASTRAM int16_t magLearnSample[MAG_LEARN_BINS][XYZ_AXIS_COUNT];
#endif
static BITARRAY_DECLARE(magLearnFilled, MAG_LEARN_BINS);
static uint16_t magLearnHeadingsSeen;

void magLearnReset(void)
{
    BITARRAY_CLR_ALL(magLearnFilled);
    magLearnHeadingsSeen = 0;
    memset(&magLearnStatus, 0, sizeof(magLearnStatus));
}

void magLearnAddSample(const float bodyField[XYZ_AXIS_COUNT], const int16_t raw[XYZ_AXIS_COUNT])
{
    const float norm = calc_length_pythagorean_3D(bodyField[X], bodyField[Y], bodyField[Z]);
    if (norm < 1.0f) {
        return;
    }

    // Bands of equal z/|B| have equal area on the sphere
    const int elevation = constrain((bodyField[Z] / norm + 1.0f) * (MAG_LEARN_ELEVATION_BINS / 2.0f), 0, MAG_LEARN_ELEVATION_BINS - 1);
    const int azimuth = constrain((atan2_approx(bodyField[Y], bodyField[X]) + M_PIf) * (MAG_LEARN_AZIMUTH_BINS / (2.0f * M_PIf)), 0, MAG_LEARN_AZIMUTH_BINS - 1);
    const int bin = elevation * MAG_LEARN_AZIMUTH_BINS + azimuth;

    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        magLearnSample[bin][axis] = raw[axis];
    }
    if (!bitArrayGet(magLearnFilled, bin)) {
        bitArraySet(magLearnFilled, bin);
        magLearnStatus.sectors++;
    }
    if (!(magLearnHeadingsSeen & BIT(azimuth))) {
        magLearnHeadingsSeen |= BIT(azimuth);
        magLearnStatus.headings++;
    }
}

// Scaled by the calibration like magADC, so the axes weigh alike and the sphere has radius 1024 while it holds.
// scale is 1024 * inverse(G) when G has cross terms, NULL for the arithmetic of a diagonal G
static void magLearnPass(const float centre[XYZ_AXIS_COUNT], const int16_t gain[XYZ_AXIS_COUNT], const float *scale,
                         sensorCalibrationState_t *fit, float *radius, float *variance)
{
    float sum = 0.0f;
    float sumSq = 0.0f;
    for (int bin = 0; bin < MAG_LEARN_BINS; bin++) {
        if (bitArrayGet(magLearnFilled, bin)) {
            float v[XYZ_AXIS_COUNT];
            if (scale) {
                float d[XYZ_AXIS_COUNT];
                for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
                    d[axis] = magLearnSample[bin][axis] - centre[axis];
                }
                v[X] = scale[0] * d[X] + scale[3] * d[Y] + scale[4] * d[Z];
                v[Y] = scale[3] * d[X] + scale[1] * d[Y] + scale[5] * d[Z];
                v[Z] = scale[4] * d[X] + scale[5] * d[Y] + scale[2] * d[Z];
            } else {
                for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
                    v[axis] = (magLearnSample[bin][axis] - centre[axis]) * 1024 / gain[axis];
                }
            }
            if (fit) {
                sensorCalibrationPushSampleForOffsetCalculation(fit, v);
            }
            const float r = calc_length_pythagorean_3D(v[X], v[Y], v[Z]);
            sum += r;
            sumSq += r * r;
        }
    }
    *radius = sum / magLearnStatus.sectors;
    *variance = sumSq / magLearnStatus.sectors - sq(*radius);
}

void magLearnEvaluate(const int16_t zero[XYZ_AXIS_COUNT], const int16_t gain[6])
{
    uint16_t flags = magLearnStatus.flags & ~MAG_LEARN_CHECK_FLAGS;
    if (magLearnStatus.sectors < MAG_LEARN_MIN_SECTORS) {
        flags |= MAG_LEARN_FEW_SECTORS;
    }
    if (magLearnStatus.headings < MAG_LEARN_MIN_HEADINGS) {
        flags |= MAG_LEARN_FEW_HEADINGS;
    }
    if (flags & (MAG_LEARN_FEW_SECTORS | MAG_LEARN_FEW_HEADINGS)) {
        magLearnStatus.flags = flags;
        return;
    }

    // Cross terms set by the guided calibration; a matrix that is not positive definite is applied as diagonal, as compassUpdate does
    float scaleMatrix[6];
    const float g[6] = { gain[0], gain[1], gain[2], gain[3], gain[4], gain[5] };
    const float *scale = (gain[3] || gain[4] || gain[5]) && symmetric3x3Inverse(g, 1024.0f, scaleMatrix) != 0.0f ? scaleMatrix : NULL;

    float centre[XYZ_AXIS_COUNT];
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        centre[axis] = zero[axis];
    }
    sensorCalibrationState_t fit;
    sensorCalibrationResetState(&fit);
    float radius, variance;
    magLearnPass(centre, gain, scale, &fit, &radius, &variance);

    // Pulls the fit toward the stored offset: a direction the flight never swept (the vertical, in level turns) keeps it
    const float ridge = (fit.XtX[X][X] + fit.XtX[Y][Y] + fit.XtX[Z][Z]) / 64.0f;
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        fit.XtX[axis][axis] += ridge;
    }
    float step[XYZ_AXIS_COUNT];
    sensorCalibrationSolveForOffset(&fit, step);
    // Back to raw counts: raw - magzero = G * magADC / 1024
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        centre[axis] += step[axis] * gain[axis] / 1024;
    }
    if (scale) {
        centre[X] += (step[Y] * gain[3] + step[Z] * gain[4]) / 1024;
        centre[Y] += (step[X] * gain[3] + step[Z] * gain[5]) / 1024;
        centre[Z] += (step[X] * gain[4] + step[Y] * gain[5]) / 1024;
    }
    magLearnPass(centre, gain, scale, NULL, &radius, &variance);

    // Every check is written to fail on NaN, so a degenerate fit is never saved
    const float spread = sqrtf(fabsf(variance)) / radius * 1000;
    magLearnStatus.spread = spread < 1000.0f ? lrintf(spread) : 1000;
    if (!(spread <= MAG_LEARN_MAX_SPREAD)) {
        flags |= MAG_LEARN_NOT_SPHERE;
    }
    if (!(fabsf(radius - 1024) <= MAG_LEARN_MAX_SCALE_ERROR * 1024)) {
        flags |= MAG_LEARN_OFF_SCALE;
    }
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        if (!(fabsf(step[axis]) <= MAG_LEARN_MAX_STEP * radius)) {
            flags |= MAG_LEARN_STEP_TOO_BIG;
        }
        const float delta = centre[axis] - zero[axis];
        magLearnStatus.delta[axis] = fabsf(delta) < INT16_MAX ? lrintf(delta) : 0;
    }
    if (!(flags & MAG_LEARN_CHECK_FLAGS)) {
        flags |= MAG_LEARN_SAVE_DUE;
    }
    magLearnStatus.flags = flags;
}

#endif
