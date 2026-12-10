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

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "common/axis.h"

// Calibrated field = M * (sample - offset), M symmetric: diag on the diagonal, offdiag = xy, xz, yz
typedef struct ellipsoidFit_s {
    float offset[XYZ_AXIS_COUNT];
    float diag[XYZ_AXIS_COUNT];
    float offdiag[XYZ_AXIS_COUNT];
    float radius;       // of the calibrated field
    float residual;     // RMS of |calibrated| - radius, in the same units
    float offsetError;  // standard error of the offset against the radius: large where the samples leave it unconstrained
} ellipsoidFit_t;

// Sphere first (offset and radius), then with full set the scales and cross terms at that radius.
// The cross terms need samples from at least three sides; false when a fit doesn't converge or comes out singular.
bool ellipsoidFitSolve(const int16_t samples[][XYZ_AXIS_COUNT], uint16_t count, bool full, ellipsoidFit_t *fit);

// Symmetric 3x3 matrix as xx, yy, zz, xy, xz, yz: inv gets k * inverse in the same layout and the determinant is returned,
// or 0 and inv untouched unless the matrix is positive definite
float symmetric3x3Inverse(const float m[6], float k, float inv[6]);
