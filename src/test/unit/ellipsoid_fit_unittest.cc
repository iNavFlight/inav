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

#include <cmath>
#include <cstdint>
#include <cstring>

extern "C" {
#include "common/ellipsoid_fit.h"
}

#include "gtest/gtest.h"

// Samples as a sensor with a hard iron offset and a soft iron matrix gives them: s = A * field + offset,
// the field being the earth's turned into the body for each of the six sides, turned about the vertical on each
namespace {

const int SAMPLES_PER_SIDE = 24;
const int SIDES_MAX = 6;

struct Sensor {
    double offset[3];
    double a[3][3];
    double field;           // counts
    double inclination;     // rad
    double noise;           // counts, uniform half width
};

uint32_t lcg = 12345;
double noise(double halfWidth)
{
    lcg = lcg * 1664525u + 1013904223u;
    return ((lcg >> 8) / double(1 << 24) * 2.0 - 1.0) * halfWidth;
}

void rotZ(double yaw, double r[3][3])
{
    const double c = cos(yaw), s = sin(yaw);
    const double m[3][3] = { { c, -s, 0 }, { s, c, 0 }, { 0, 0, 1 } };
    memcpy(r, m, sizeof(m));
}

// Earth from body for the sides of the six position accelerometer calibration
void side(int k, double r[3][3])
{
    const double sides[6][3][3] = {
        { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } },      // level
        { { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } },    // upside down
        { { 0, 0, 1 }, { 0, 1, 0 }, { -1, 0, 0 } },     // nose down
        { { 0, 0, -1 }, { 0, 1, 0 }, { 1, 0, 0 } },     // nose up
        { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } },     // on one side
        { { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } },     // on the other
    };
    memcpy(r, sides[k], sizeof(sides[k]));
}

int makeSamples(const Sensor &sensor, int sides, int16_t samples[][3])
{
    const double earth[3] = { sensor.field * cos(sensor.inclination), 0, sensor.field * sin(sensor.inclination) };
    int n = 0;
    for (int k = 0; k < sides; k++) {
        double sd[3][3];
        side(k, sd);
        for (int i = 0; i < SAMPLES_PER_SIDE; i++) {
            double rz[3][3], earthFromBody[3][3];
            rotZ(2 * M_PI * i / SAMPLES_PER_SIDE, rz);
            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 3; c++) {
                    earthFromBody[r][c] = rz[r][0] * sd[0][c] + rz[r][1] * sd[1][c] + rz[r][2] * sd[2][c];
                }
            }
            double body[3];
            for (int c = 0; c < 3; c++) {
                body[c] = earthFromBody[0][c] * earth[0] + earthFromBody[1][c] * earth[1] + earthFromBody[2][c] * earth[2];
            }
            for (int r = 0; r < 3; r++) {
                const double s = sensor.a[r][0] * body[0] + sensor.a[r][1] * body[1] + sensor.a[r][2] * body[2]
                               + sensor.offset[r] + noise(sensor.noise);
                samples[n][r] = (int16_t)lrint(s);
            }
            n++;
        }
    }
    return n;
}

// M * A must be a multiple of the identity: the fit undoes the soft iron up to the overall scale
void expectUndoesSoftIron(const ellipsoidFit_t &fit, const Sensor &sensor, double tolerance)
{
    const double m[3][3] = {
        { fit.diag[0], fit.offdiag[0], fit.offdiag[1] },
        { fit.offdiag[0], fit.diag[1], fit.offdiag[2] },
        { fit.offdiag[1], fit.offdiag[2], fit.diag[2] },
    };
    double p[3][3];
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            p[r][c] = m[r][0] * sensor.a[0][c] + m[r][1] * sensor.a[1][c] + m[r][2] * sensor.a[2][c];
        }
    }
    const double scale = (p[0][0] + p[1][1] + p[2][2]) / 3;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            EXPECT_NEAR(p[r][c] / scale, r == c ? 1.0 : 0.0, tolerance) << "M*A[" << r << "][" << c << "]";
        }
    }
}

}

TEST(EllipsoidFitTest, SixSidesRecoverOffsetAndSoftIron)
{
    const Sensor sensor = {
        { 300, -150, 80 },
        { { 1.10, 0.05, -0.03 }, { 0.05, 0.92, 0.02 }, { -0.03, 0.02, 1.04 } },
        500, 1.05, 2,
    };
    int16_t samples[SIDES_MAX * SAMPLES_PER_SIDE][3];
    const int n = makeSamples(sensor, 6, samples);

    ellipsoidFit_t fit;
    ASSERT_TRUE(ellipsoidFitSolve(samples, n, true, &fit));
    for (int i = 0; i < 3; i++) {
        EXPECT_NEAR(fit.offset[i], sensor.offset[i], 3.0) << "offset " << i;
    }
    expectUndoesSoftIron(fit, sensor, 0.01);
    EXPECT_LT(fit.residual / fit.radius, 0.01);
}

TEST(EllipsoidFitTest, LargeOffsetsOfAHighRangeSensor)
{
    const Sensor sensor = {
        { 8000, -12000, 3000 },
        { { 1.0, 0.03, 0.0 }, { 0.03, 1.08, -0.04 }, { 0.0, -0.04, 0.95 } },
        1500, 0.9, 6,
    };
    int16_t samples[SIDES_MAX * SAMPLES_PER_SIDE][3];
    const int n = makeSamples(sensor, 6, samples);

    ellipsoidFit_t fit;
    ASSERT_TRUE(ellipsoidFitSolve(samples, n, true, &fit));
    for (int i = 0; i < 3; i++) {
        EXPECT_NEAR(fit.offset[i], sensor.offset[i], 10.0) << "offset " << i;
    }
    expectUndoesSoftIron(fit, sensor, 0.01);
}

TEST(EllipsoidFitTest, SphereFromTwoSides)
{
    const Sensor sensor = {
        { -200, 120, 400 },
        { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } },
        450, 1.0, 2,
    };
    int16_t samples[SIDES_MAX * SAMPLES_PER_SIDE][3];
    const int n = makeSamples(sensor, 2, samples);

    ellipsoidFit_t fit;
    ASSERT_TRUE(ellipsoidFitSolve(samples, n, false, &fit));
    for (int i = 0; i < 3; i++) {
        EXPECT_NEAR(fit.offset[i], sensor.offset[i], 5.0) << "offset " << i;
        EXPECT_FLOAT_EQ(fit.diag[i], fit.diag[0]);
    }
    EXPECT_NEAR(fit.radius / fit.diag[0], sensor.field, 5.0);
}

TEST(EllipsoidFitTest, RefusesDegenerateInput)
{
    int16_t samples[40][3];
    for (int k = 0; k < 40; k++) {
        samples[k][0] = 100;
        samples[k][1] = -50;
        samples[k][2] = 30;
    }
    ellipsoidFit_t fit;
    EXPECT_FALSE(ellipsoidFitSolve(samples, 40, false, &fit));
    EXPECT_FALSE(ellipsoidFitSolve(samples, 40, true, &fit));
    EXPECT_FALSE(ellipsoidFitSolve(samples, 4, false, &fit));
}

TEST(EllipsoidFitTest, SphereAloneLeavesTheSoftIron)
{
    const Sensor sensor = {
        { 300, -150, 80 },
        { { 1.10, 0.05, -0.03 }, { 0.05, 0.92, 0.02 }, { -0.03, 0.02, 1.04 } },
        500, 1.05, 2,
    };
    int16_t samples[SIDES_MAX * SAMPLES_PER_SIDE][3];
    const int n = makeSamples(sensor, 6, samples);

    ellipsoidFit_t sphere;
    ellipsoidFit_t full;
    ASSERT_TRUE(ellipsoidFitSolve(samples, n, false, &sphere));
    ASSERT_TRUE(ellipsoidFitSolve(samples, n, true, &full));
    EXPECT_GT(sphere.residual / sphere.radius, 5 * full.residual / full.radius);
    EXPECT_NEAR(sphere.offdiag[0], 0.0f, 1e-6f);
}

TEST(EllipsoidFitTest, ThreeSidesAreEnoughForTheFullFit)
{
    const Sensor sensor = {
        { -400, 250, 150 },
        { { 0.95, -0.04, 0.02 }, { -0.04, 1.06, 0.03 }, { 0.02, 0.03, 1.0 } },
        480, 1.1, 2,
    };
    int16_t samples[SIDES_MAX * SAMPLES_PER_SIDE][3];
    const int n = makeSamples(sensor, 3, samples);

    ellipsoidFit_t fit;
    ASSERT_TRUE(ellipsoidFitSolve(samples, n, true, &fit));
    for (int i = 0; i < 3; i++) {
        EXPECT_NEAR(fit.offset[i], sensor.offset[i], 5.0) << "offset " << i;
    }
    expectUndoesSoftIron(fit, sensor, 0.02);
}

TEST(EllipsoidFitTest, SymmetricInverse)
{
    // xx, yy, zz, xy, xz, yz
    const float m[6] = { 549, 459, 519, 25, -15, 10 };
    const int row[3][3] = { { 0, 3, 4 }, { 3, 1, 5 }, { 4, 5, 2 } };
    float inv[6];
    const float det = symmetric3x3Inverse(m, 1024.0f, inv);
    ASSERT_GT(det, 0.0f);
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            float product = 0;
            for (int k = 0; k < 3; k++) {
                product += m[row[i][k]] * inv[row[k][j]];
            }
            EXPECT_NEAR(product, i == j ? 1024.0f : 0.0f, 1e-3f) << i << "," << j;
        }
    }

    // Singular: two equal rows, the output is left alone
    const float singular[6] = { 1, 1, 1, 1, 0, 0 };
    float untouched[6] = { 7, 7, 7, 7, 7, 7 };
    EXPECT_EQ(symmetric3x3Inverse(singular, 1.0f, untouched), 0.0f);
    EXPECT_EQ(untouched[0], 7.0f);

    // Invertible but indefinite: it would reverse the field along one direction
    const float indefinite[6] = { 1024, 1024, 1024, 2048, 0, 0 };
    EXPECT_EQ(symmetric3x3Inverse(indefinite, 1024.0f, untouched), 0.0f);
    EXPECT_EQ(untouched[0], 7.0f);
}

// Two opposite sides in a horizontal field turn through the same circle: the offset across it is not measured
TEST(EllipsoidFitTest, OffsetErrorShowsAnOffsetTheSidesLeaveFree)
{
    Sensor sensor = {
        { 300, -150, 80 },
        { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } },
        450, 0.0, 2,
    };
    int16_t samples[SIDES_MAX * SAMPLES_PER_SIDE][3];
    ellipsoidFit_t fit;
    int n = makeSamples(sensor, 2, samples);
    const bool solved = ellipsoidFitSolve(samples, n, false, &fit);
    EXPECT_TRUE(!solved || fit.offsetError > 0.1f) << fit.offsetError;

    sensor.inclination = 60 * M_PI / 180;
    n = makeSamples(sensor, 2, samples);
    ASSERT_TRUE(ellipsoidFitSolve(samples, n, false, &fit));
    EXPECT_LT(fit.offsetError, 0.02f);
    n = makeSamples(sensor, 6, samples);
    ASSERT_TRUE(ellipsoidFitSolve(samples, n, true, &fit));
    EXPECT_LT(fit.offsetError, 0.01f);
}
