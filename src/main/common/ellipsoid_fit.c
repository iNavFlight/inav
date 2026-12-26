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

// Levenberg-Marquardt sphere and ellipsoid fit, on the model of PX4's compass calibration (lm_fit.cpp)

#include <math.h>
#include <string.h>

#include "common/ellipsoid_fit.h"
#include "common/maths.h"

#define FIT_PARAMS_MAX          9
#define FIT_ITERATIONS_MAX      50
#define FIT_DAMPING_START       1e-3f
#define FIT_DAMPING_MAX         1e8f
#define FIT_CONVERGED           1e-6f   // relative cost decrease below which a step counts as no progress

typedef struct fitState_s {
    float offset[XYZ_AXIS_COUNT];
    float m[XYZ_AXIS_COUNT][XYZ_AXIS_COUNT];
    float radius;
} fitState_t;

typedef struct fitSamples_s {
    const int16_t (*raw)[XYZ_AXIS_COUNT];
    uint16_t count;
    float centre[XYZ_AXIS_COUNT];
    float invScale;
} fitSamples_t;

// Solves a * x = b in place, x left in b
static bool fitSolve(float a[FIT_PARAMS_MAX][FIT_PARAMS_MAX], float b[FIT_PARAMS_MAX], int n)
{
    for (int col = 0; col < n; col++) {
        int pivot = col;
        for (int row = col + 1; row < n; row++) {
            if (fabsf(a[row][col]) > fabsf(a[pivot][col])) {
                pivot = row;
            }
        }
        if (a[pivot][col] == 0.0f) {
            return false;
        }
        if (pivot != col) {
            for (int k = 0; k < n; k++) {
                const float t = a[col][k];
                a[col][k] = a[pivot][k];
                a[pivot][k] = t;
            }
            const float t = b[col];
            b[col] = b[pivot];
            b[pivot] = t;
        }
        for (int row = col + 1; row < n; row++) {
            const float f = a[row][col] / a[col][col];
            for (int k = col; k < n; k++) {
                a[row][k] -= f * a[col][k];
            }
            b[row] -= f * b[col];
        }
    }
    for (int row = n - 1; row >= 0; row--) {
        for (int k = row + 1; k < n; k++) {
            b[row] -= a[row][k] * b[k];
        }
        b[row] /= a[row][row];
    }
    return true;
}

// Sum of squared residuals |M (s - offset)| - radius; with jtj set, also the normal equations.
// Free parameters: offset and radius for the sphere, offset, diagonal and cross terms for the ellipsoid.
static float fitCost(const fitSamples_t *in, const fitState_t *st, bool full,
                     float jtj[FIT_PARAMS_MAX][FIT_PARAMS_MAX], float jtr[FIT_PARAMS_MAX])
{
    const int n = full ? 9 : 4;
    float cost = 0.0f;

    if (jtj) {
        memset(jtj, 0, sizeof(float) * FIT_PARAMS_MAX * FIT_PARAMS_MAX);
        memset(jtr, 0, sizeof(float) * FIT_PARAMS_MAX);
    }

    for (unsigned k = 0; k < in->count; k++) {
        float d[XYZ_AXIS_COUNT];
        float v[XYZ_AXIS_COUNT];
        for (int i = 0; i < XYZ_AXIS_COUNT; i++) {
            d[i] = (in->raw[k][i] - in->centre[i]) * in->invScale - st->offset[i];
        }
        for (int i = 0; i < XYZ_AXIS_COUNT; i++) {
            v[i] = st->m[i][0] * d[0] + st->m[i][1] * d[1] + st->m[i][2] * d[2];
        }
        const float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        const float r = len - st->radius;
        cost += r * r;

        if (!jtj || len <= 0.0f) {
            continue;
        }

        float j[FIT_PARAMS_MAX];
        for (int i = 0; i < XYZ_AXIS_COUNT; i++) {
            j[i] = -(st->m[i][0] * v[0] + st->m[i][1] * v[1] + st->m[i][2] * v[2]) / len;
        }
        if (full) {
            j[3] = v[0] * d[0] / len;
            j[4] = v[1] * d[1] / len;
            j[5] = v[2] * d[2] / len;
            j[6] = (v[0] * d[1] + v[1] * d[0]) / len;
            j[7] = (v[0] * d[2] + v[2] * d[0]) / len;
            j[8] = (v[1] * d[2] + v[2] * d[1]) / len;
        } else {
            j[3] = -1.0f;
        }
        for (int a = 0; a < n; a++) {
            jtr[a] += j[a] * r;
            for (int b = 0; b < n; b++) {
                jtj[a][b] += j[a] * j[b];
            }
        }
    }
    return cost;
}

static void fitStep(const fitState_t *from, const float delta[FIT_PARAMS_MAX], bool full, fitState_t *to)
{
    *to = *from;
    for (int i = 0; i < XYZ_AXIS_COUNT; i++) {
        to->offset[i] += delta[i];
    }
    if (!full) {
        to->radius += delta[3];
        return;
    }
    for (int i = 0; i < XYZ_AXIS_COUNT; i++) {
        to->m[i][i] += delta[3 + i];
    }
    to->m[0][1] = to->m[1][0] = from->m[0][1] + delta[6];
    to->m[0][2] = to->m[2][0] = from->m[0][2] + delta[7];
    to->m[1][2] = to->m[2][1] = from->m[1][2] + delta[8];
}

// Residual variance (one count at least) times the offset terms of inverse(JtJ): a direction the samples don't constrain
// shows here and not in the cost, as two identical circles near the magnetic equator or a field along the turn axis
// a and e are the caller's work space, not to grow the stack of the compass task
static float fitOffsetError(const fitSamples_t *in, const float jtj[FIT_PARAMS_MAX][FIT_PARAMS_MAX], float cost, int n,
                            float a[FIT_PARAMS_MAX][FIT_PARAMS_MAX], float e[FIT_PARAMS_MAX])
{
    const float variance = MAX(cost / (in->count - n), in->invScale * in->invScale);
    float worst = 0.0f;
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        memcpy(a, jtj, sizeof(float) * FIT_PARAMS_MAX * FIT_PARAMS_MAX);
        memset(e, 0, sizeof(float) * FIT_PARAMS_MAX);
        e[axis] = 1.0f;
        if (!fitSolve(a, e, n) || !isfinite(e[axis])) {
            return INFINITY;
        }
        worst = MAX(worst, fabsf(e[axis]));
    }
    return sqrtf(worst * variance);
}

// Levenberg-Marquardt with the damping scaled by the diagonal, so it doesn't depend on the parameter units
static bool fitRun(const fitSamples_t *in, fitState_t *st, bool full, float *cost, float *offsetError)
{
    const int n = full ? 9 : 4;
    float jtj[FIT_PARAMS_MAX][FIT_PARAMS_MAX];
    float jtr[FIT_PARAMS_MAX];
    float a[FIT_PARAMS_MAX][FIT_PARAMS_MAX];
    float delta[FIT_PARAMS_MAX];
    float damping = FIT_DAMPING_START;

    *cost = fitCost(in, st, full, jtj, jtr);

    for (int iteration = 0; iteration < FIT_ITERATIONS_MAX && damping < FIT_DAMPING_MAX; iteration++) {
        for (int i = 0; i < n; i++) {
            for (int k = 0; k < n; k++) {
                a[i][k] = jtj[i][k];
            }
            a[i][i] += damping * jtj[i][i];
            delta[i] = -jtr[i];
        }

        fitState_t trial;
        if (fitSolve(a, delta, n)) {
            fitStep(st, delta, full, &trial);
            const float trialCost = fitCost(in, &trial, full, NULL, NULL);
            if (trialCost < *cost) {
                const bool converged = *cost - trialCost < *cost * FIT_CONVERGED;
                *st = trial;
                *cost = fitCost(in, st, full, jtj, jtr);
                if (converged) {
                    break;
                }
                damping *= 0.1f;
                continue;
            }
        }
        damping *= 10.0f;
    }
    *offsetError = fitOffsetError(in, jtj, *cost, n, a, delta);
    return isfinite(*cost);
}

float symmetric3x3Inverse(const float m[6], float k, float inv[6])
{
    const float xx = m[0], yy = m[1], zz = m[2], xy = m[3], xz = m[4], yz = m[5];
    const float cofactor[6] = {
        yy * zz - yz * yz, xx * zz - xz * xz, xx * yy - xy * xy,
        xz * yz - xy * zz, xy * yz - xz * yy, xy * xz - xx * yz,
    };
    const float det = xx * cofactor[0] + xy * cofactor[3] + xz * cofactor[4];
    // Leading minors: an indefinite matrix would reverse a field component
    if (!(xx > 0.0f && cofactor[2] > 0.0f && det > 0.0f)) {
        return 0.0f;
    }
    const float scale = k / det;
    for (int i = 0; i < 6; i++) {
        inv[i] = cofactor[i] * scale;
    }
    return det;
}

bool ellipsoidFitSolve(const int16_t samples[][XYZ_AXIS_COUNT], uint16_t count, bool full, ellipsoidFit_t *fit)
{
    if (count <= (full ? 9 : 4)) {
        return false;
    }

    // Around the centre of the box and in its half size: the normal equations stay well conditioned in float
    fitSamples_t in = { .raw = samples, .count = count };
    float halfSize = 0.0f;
    for (int i = 0; i < XYZ_AXIS_COUNT; i++) {
        int16_t lo = samples[0][i];
        int16_t hi = samples[0][i];
        for (unsigned k = 1; k < count; k++) {
            lo = samples[k][i] < lo ? samples[k][i] : lo;
            hi = samples[k][i] > hi ? samples[k][i] : hi;
        }
        in.centre[i] = (lo + hi) * 0.5f;
        halfSize = (hi - lo) * 0.5f > halfSize ? (hi - lo) * 0.5f : halfSize;
    }
    if (halfSize < 1.0f) {
        return false;
    }
    in.invScale = 1.0f / halfSize;

    fitState_t st;
    memset(&st, 0, sizeof(st));
    for (int i = 0; i < XYZ_AXIS_COUNT; i++) {
        st.m[i][i] = 1.0f;
    }
    st.radius = 1.0f;

    float cost, offsetError;
    if (!fitRun(&in, &st, false, &cost, &offsetError) || (full && !fitRun(&in, &st, true, &cost, &offsetError))) {
        return false;
    }

    for (int i = 0; i < XYZ_AXIS_COUNT; i++) {
        fit->offset[i] = in.centre[i] + st.offset[i] * halfSize;
        fit->diag[i] = st.m[i][i] * in.invScale;
    }
    fit->offdiag[0] = st.m[0][1] * in.invScale;
    fit->offdiag[1] = st.m[0][2] * in.invScale;
    fit->offdiag[2] = st.m[1][2] * in.invScale;
    fit->radius = st.radius;
    fit->residual = sqrtf(cost / count);
    fit->offsetError = st.radius > 0.0f ? offsetError / st.radius : INFINITY;
    return isfinite(fit->residual) && isfinite(fit->radius);
}
