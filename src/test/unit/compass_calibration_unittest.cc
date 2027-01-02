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
#include "platform.h"

#include "common/axis.h"
#include "common/maths.h"
#include "common/time.h"
#include "common/utils.h"
#include "common/vector.h"

#include "flight/imu.h"

#include "io/beeper.h"

#include "sensors/acceleration.h"
#include "sensors/compass.h"
#include "sensors/compass_calibration.h"

acc_t acc;
compassConfig_t compassConfig_System;

static timeUs_t nowUs;
static double earthFromBody[3][3];
static int saves;
static int failBeeps;

timeUs_t micros(void)
{
    return nowUs;
}

void beeper(beeperMode_e mode)
{
    if (mode == BEEPER_ACTION_FAIL) {
        failBeeps++;
    }
}

void saveConfigAndNotify(void)
{
    saves++;
}

void imuTransformVectorBodyToEarth(fpVector3_t *v)
{
    const fpVector3_t b = *v;
    for (int r = 0; r < 3; r++) {
        v->v[r] = earthFromBody[r][0] * b.x + earthFromBody[r][1] * b.y + earthFromBody[r][2] * b.z;
    }
}
}

#include "gtest/gtest.h"

// A compass with a hard iron offset and a soft iron matrix, s = A * field + offset, on an aircraft
// held on one of its sides and turned about the vertical
namespace {

struct Compass {
    double offset[3];
    double a[3][3];
    double earth[3];    // earth field, earth frame, raw counts before the soft iron
};

const Compass skewed = {
    { 300, -150, 80 },
    { { 1.10, 0.05, -0.03 }, { 0.05, 0.92, 0.02 }, { -0.03, 0.02, 1.04 } },
    { 250, 0, 430 },
};

// Earth from body when the side's axis points up: +Z, -Z, +X, -X, +Y, -Y
const double sides[6][3][3] = {
    { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } },
    { { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 } },
    { { 0, 0, -1 }, { 0, 1, 0 }, { 1, 0, 0 } },
    { { 0, 0, 1 }, { 0, 1, 0 }, { -1, 0, 0 } },
    { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } },
    { { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } },
};

void setAttitude(int side, double yawDeg)
{
    const double c = cos(yawDeg * M_PI / 180), s = sin(yawDeg * M_PI / 180);
    const double rz[3][3] = { { c, -s, 0 }, { s, c, 0 }, { 0, 0, 1 } };
    for (int r = 0; r < 3; r++) {
        for (int k = 0; k < 3; k++) {
            earthFromBody[r][k] = rz[r][0] * sides[side][0][k] + rz[r][1] * sides[side][1][k] + rz[r][2] * sides[side][2][k];
        }
    }
    // The accelerometer reads 1 g along the body axis pointing up
    for (int k = 0; k < 3; k++) {
        acc.accADCf[k] = earthFromBody[2][k];
    }
}

void rawSample(const Compass &compass, int16_t raw[3])
{
    double body[3];
    for (int k = 0; k < 3; k++) {
        body[k] = earthFromBody[0][k] * compass.earth[0] + earthFromBody[1][k] * compass.earth[1] + earthFromBody[2][k] * compass.earth[2];
    }
    for (int r = 0; r < 3; r++) {
        raw[r] = (int16_t)lrint(compass.a[r][0] * body[0] + compass.a[r][1] * body[1] + compass.a[r][2] * body[2] + compass.offset[r]);
    }
}

magCalUpdate_e step(const Compass &compass, int side, double yawDeg)
{
    int16_t raw[3];
    setAttitude(side, yawDeg);
    rawSample(compass, raw);
    nowUs += 100000;
    return magCalibrationUpdate(nowUs, raw);
}

// True when one of the steps saved a calibration
bool turn(const Compass &compass, int side, double degrees)
{
    bool saved = false;
    for (double yaw = 0; yaw <= degrees; yaw += 10) {
        saved |= step(compass, side, yaw) == MAG_CAL_UPDATE_SAVED;
    }
    return saved;
}

// 1024 * inverse(G) * (raw - zero), as compassUpdate applies the stored calibration
void calibrated(const int16_t raw[3], double out[3])
{
    const double g[3][3] = {
        { (double)compassConfig()->magGain[0], (double)compassConfig()->magGainCross[0], (double)compassConfig()->magGainCross[1] },
        { (double)compassConfig()->magGainCross[0], (double)compassConfig()->magGain[1], (double)compassConfig()->magGainCross[2] },
        { (double)compassConfig()->magGainCross[1], (double)compassConfig()->magGainCross[2], (double)compassConfig()->magGain[2] },
    };
    const double det = g[0][0] * (g[1][1] * g[2][2] - g[1][2] * g[2][1]) - g[0][1] * (g[1][0] * g[2][2] - g[1][2] * g[2][0])
                     + g[0][2] * (g[1][0] * g[2][1] - g[1][1] * g[2][0]);
    const double inv[3][3] = {
        { g[1][1] * g[2][2] - g[1][2] * g[2][1], g[0][2] * g[2][1] - g[0][1] * g[2][2], g[0][1] * g[1][2] - g[0][2] * g[1][1] },
        { g[1][2] * g[2][0] - g[1][0] * g[2][2], g[0][0] * g[2][2] - g[0][2] * g[2][0], g[0][2] * g[1][0] - g[0][0] * g[1][2] },
        { g[1][0] * g[2][1] - g[1][1] * g[2][0], g[0][1] * g[2][0] - g[0][0] * g[2][1], g[0][0] * g[1][1] - g[0][1] * g[1][0] },
    };
    double d[3];
    for (int k = 0; k < 3; k++) {
        d[k] = raw[k] - compassConfig()->magZero.raw[k];
    }
    for (int r = 0; r < 3; r++) {
        out[r] = 1024.0 * (inv[r][0] * d[0] + inv[r][1] * d[1] + inv[r][2] * d[2]) / det;
    }
}

// Every attitude, not only the ones collected, reads a field of 1024
void expectCalibratedEverywhere(const Compass &compass, double tolerance)
{
    for (int side = 0; side < 6; side++) {
        for (int yaw = 0; yaw < 360; yaw += 30) {
            int16_t raw[3];
            double out[3];
            setAttitude(side, yaw + 7);
            rawSample(compass, raw);
            calibrated(raw, out);
            EXPECT_NEAR(sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]), 1024.0, 1024.0 * tolerance)
                << "side " << side << " yaw " << yaw;
        }
    }
}

class CompassCalibrationTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        memset(&compassConfig_System, 0, sizeof(compassConfig_System));
        for (int k = 0; k < 3; k++) {
            compassConfigMutable()->magGain[k] = 1024;
        }
        nowUs = 1000000;
        saves = 0;
        failBeeps = 0;
    }
};

}

TEST_F(CompassCalibrationTest, SixSidesSaveAMatrixThatUndoesTheSoftIron)
{
    magCalibrationStart(0);
    EXPECT_EQ(magCalibrationGetStatus()->sidesRequired, MAG_CAL_SIDES_ALL);

    for (int side = 0; side < 6; side++) {
        const bool saved = turn(skewed, side, 400);
        EXPECT_TRUE(magCalibrationGetStatus()->sidesDone & BIT(side)) << "side " << side;
        EXPECT_EQ(saved, side == 5) << "side " << side;
    }

    const magCalStatus_t *status = magCalibrationGetStatus();
    EXPECT_EQ(status->phase, MAG_CAL_SUCCESS);
    EXPECT_EQ(status->failure, MAG_CAL_FAIL_NONE);
    EXPECT_LE(status->residual, 10);    // 0.1 % of the field each
    EXPECT_EQ(saves, 1);
    EXPECT_FALSE(magCalibrationIsActive());
    for (int k = 0; k < 3; k++) {
        EXPECT_NEAR(compassConfig()->magZero.raw[k], skewed.offset[k], 3) << "offset " << k;
    }
    EXPECT_NE(compassConfig()->magGainCross[0], 0);
    expectCalibratedEverywhere(skewed, 0.01);
}

TEST_F(CompassCalibrationTest, TwoSidesFitTheSphereOnly)
{
    const Compass round = { { -200, 120, 400 }, { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, { 220, 0, 400 } };
    magCalibrationStart(BIT(0) | BIT(1));
    turn(round, 0, 400);
    turn(round, 1, 400);

    EXPECT_EQ(magCalibrationGetStatus()->phase, MAG_CAL_SUCCESS);
    for (int k = 0; k < 3; k++) {
        EXPECT_NEAR(compassConfig()->magZero.raw[k], round.offset[k], 5) << "offset " << k;
        EXPECT_EQ(compassConfig()->magGainCross[k], 0);
    }
    expectCalibratedEverywhere(round, 0.02);
}

TEST_F(CompassCalibrationTest, ASideCountsOnlyOnceHeld)
{
    magCalibrationStart(0);
    // Four samples, 0.4 s: passing through a side doesn't count
    for (int i = 0; i < 4; i++) {
        step(skewed, 0, i * 20);
    }
    EXPECT_EQ(magCalibrationGetStatus()->side, -1);
    step(skewed, 0, 80);
    step(skewed, 0, 100);
    EXPECT_EQ(magCalibrationGetStatus()->side, 0);
    EXPECT_GT(magCalibrationGetStatus()->sideBins, 0);
}

TEST_F(CompassCalibrationTest, SidesNotAskedForAreIgnored)
{
    magCalibrationStart(BIT(0) | BIT(1));
    turn(skewed, 2, 400);
    EXPECT_EQ(magCalibrationGetStatus()->sidesDone, 0);
    EXPECT_EQ(magCalibrationGetStatus()->side, -1);
    EXPECT_TRUE(magCalibrationIsActive());
}

TEST_F(CompassCalibrationTest, CancelKeepsThePreviousCalibration)
{
    compassConfigMutable()->magZero.raw[0] = 11;
    compassConfigMutable()->magGain[1] = 333;
    magCalibrationStart(0);
    turn(skewed, 0, 400);
    turn(skewed, 1, 400);
    magCalibrationCancel();

    EXPECT_EQ(magCalibrationGetStatus()->phase, MAG_CAL_FAILED);
    EXPECT_EQ(magCalibrationGetStatus()->failure, MAG_CAL_FAIL_CANCELLED);
    EXPECT_EQ(compassConfig()->magZero.raw[0], 11);
    EXPECT_EQ(compassConfig()->magGain[1], 333);
    EXPECT_EQ(saves, 0);
    EXPECT_EQ(failBeeps, 0);
}

TEST_F(CompassCalibrationTest, AMinuteWithoutSamplesTimesOut)
{
    magCalibrationStart(0);
    for (int i = 0; i < 620; i++) {
        step(skewed, 0, 0);     // held still: one bin, then nothing new
    }
    EXPECT_EQ(magCalibrationGetStatus()->phase, MAG_CAL_FAILED);
    EXPECT_EQ(magCalibrationGetStatus()->failure, MAG_CAL_FAIL_TIMEOUT);
    EXPECT_EQ(failBeeps, 1);
    EXPECT_EQ(saves, 0);
}

TEST_F(CompassCalibrationTest, OneSideIsRefused)
{
    magCalibrationStart(BIT(0));
    EXPECT_EQ(magCalibrationGetStatus()->phase, MAG_CAL_FAILED);
    EXPECT_EQ(magCalibrationGetStatus()->failure, MAG_CAL_FAIL_SIDES);
}

// Steel nearby adds a field that follows the attitude but lies on no ellipsoid
TEST_F(CompassCalibrationTest, SamplesOffAnyEllipsoidAreRefused)
{
    compassConfigMutable()->magGain[2] = 444;
    magCalibrationStart(0);
    for (int side = 0; side < 6; side++) {
        for (double yaw = 0; yaw <= 400; yaw += 10) {
            int16_t raw[3];
            setAttitude(side, yaw);
            rawSample(skewed, raw);
            const double t = yaw * M_PI / 180;
            raw[0] += (int16_t)lrint(150 * sin(3 * t));
            raw[1] += (int16_t)lrint(150 * cos(5 * t));
            raw[2] += (int16_t)lrint(150 * sin(2 * t + side));
            nowUs += 100000;
            magCalibrationUpdate(nowUs, raw);
        }
    }

    EXPECT_EQ(magCalibrationGetStatus()->phase, MAG_CAL_FAILED);
    EXPECT_EQ(magCalibrationGetStatus()->failure, MAG_CAL_FAIL_RESIDUAL);
    EXPECT_GT(magCalibrationGetStatus()->residual, 100);
    EXPECT_EQ(compassConfig()->magGain[2], 444);
    EXPECT_EQ(saves, 0);
    EXPECT_EQ(failBeeps, 1);
}

TEST_F(CompassCalibrationTest, ADeadCompassSavesNothing)
{
    const Compass dead = { { 0, 0, 0 }, { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } }, { 0, 0, 0 } };
    compassConfigMutable()->magGain[2] = 444;
    magCalibrationStart(BIT(0) | BIT(1));
    turn(dead, 0, 400);
    turn(dead, 1, 400);

    EXPECT_EQ(magCalibrationGetStatus()->phase, MAG_CAL_FAILED);
    EXPECT_NE(magCalibrationGetStatus()->failure, MAG_CAL_FAIL_NONE);
    EXPECT_EQ(compassConfig()->magGain[2], 444);
    EXPECT_EQ(saves, 0);
}
// Near the magnetic equator two opposite sides trace the same circle and leave the vertical offset free
TEST_F(CompassCalibrationTest, OppositeSidesInAHorizontalFieldAreRefused)
{
    const Compass equator = { { 300, -150, 80 }, { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, { 450, 0, 0 } };
    compassConfigMutable()->magGain[2] = 444;
    magCalibrationStart(BIT(0) | BIT(1));
    turn(equator, 0, 400);
    turn(equator, 1, 400);

    EXPECT_EQ(magCalibrationGetStatus()->phase, MAG_CAL_FAILED);
    EXPECT_EQ(magCalibrationGetStatus()->failure, MAG_CAL_FAIL_UNCONSTRAINED);
    EXPECT_EQ(compassConfig()->magGain[2], 444);
    EXPECT_EQ(saves, 0);
}

// The timeout also runs without samples, as compassUpdate calls it when the compass stops answering
TEST_F(CompassCalibrationTest, TimeoutRunsWithoutSamples)
{
    magCalibrationStart(0);
    nowUs += 59 * 1000000;
    magCalibrationCheckTimeout(nowUs);
    EXPECT_EQ(magCalibrationGetStatus()->phase, MAG_CAL_COLLECTING);
    nowUs += 2 * 1000000;
    magCalibrationCheckTimeout(nowUs);
    EXPECT_EQ(magCalibrationGetStatus()->phase, MAG_CAL_FAILED);
    EXPECT_EQ(magCalibrationGetStatus()->failure, MAG_CAL_FAIL_TIMEOUT);
}
