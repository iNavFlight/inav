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

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

extern "C" {
    #include "platform.h"
    #include "blackbox/blackbox.h"
    #include "build/debug.h"
    #include "common/axis.h"
    #include "common/maths.h"
    #include "config/feature.h"
    #include "fc/control_profile.h"
    #include "fc/rc_modes.h"
    #include "fc/runtime_config.h"
    #include "flight/pid.h"

    void autotuneStart(void);
    void autotuneFixedWingUpdate(const flight_dynamics_index_t axis, float desiredRate, float reachedRate, float pidOutput);
    extern const pidAutotuneConfig_t pgResetTemplate_pidAutotuneConfig;
}

#include "unittest_macros.h"
#include "gtest/gtest.h"

static timeMs_t fakeMillis = 1000;
static pidBank_t fakePidBank;
static controlConfig_t fakeControlProfile;
static pidProfile_t fakePidProfile;

extern "C" {
    int32_t debug[DEBUG32_VALUE_COUNT];
    uint8_t debugMode;
    uint32_t flightModeFlags;
    uint32_t stateFlags;
    uint32_t armingFlags;
    const controlConfig_t *currentControlProfile = &fakeControlProfile;
    pidProfile_t *pidProfile_ProfileCurrent = &fakePidProfile;

    timeMs_t millis(void) { return fakeMillis; }
    const pidBank_t *pidBank(void) { return &fakePidBank; }
    pidBank_t *pidBankMutable(void) { return &fakePidBank; }
    uint16_t getPidSumLimit(const flight_dynamics_index_t axis) { UNUSED(axis); return 500; }
    void schedulePidGainsUpdate(void) {}
    bool isFwAutoModeActive(boxId_e modeId) { UNUSED(modeId); return false; }
    bool feature(uint32_t mask) { UNUSED(mask); return false; }
    void blackboxLogEvent(FlightLogEvent event, flightLogEventData_t *data) { UNUSED(event); UNUSED(data); }

    uint32_t enableFlightMode(flightModeFlags_e mask) { flightModeFlags |= mask; return flightModeFlags; }
    uint32_t disableFlightMode(flightModeFlags_e mask) { flightModeFlags &= ~mask; return flightModeFlags; }
}

namespace {

constexpr uint16_t kStartFF = 50;
constexpr uint8_t kStartRateDecaDegPerSec = 20; // 200 deg/s
constexpr float kCommandedRate = 150.0f;        // 75% stick (> default 50% fw_min_stick)
constexpr float kPidOutput = 300.0f;

class PidAutotuneTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Advance time well past any prior test's sample timestamp.
        fakeMillis += 1000;
        flightModeFlags = 0;
        stateFlags = 0;
        armingFlags = 0;
        memset(&fakePidBank, 0, sizeof(fakePidBank));
        memset(&fakeControlProfile, 0, sizeof(fakeControlProfile));
        memset(&fakePidProfile, 0, sizeof(fakePidProfile));

        *pidAutotuneConfigMutable() = pgResetTemplate_pidAutotuneConfig;
        for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
            fakePidBank.pid[axis].FF = kStartFF;
            fakeControlProfile.stabilized.rates[axis] = kStartRateDecaDegPerSec;
        }
        autotuneStart();
    }

    void runLoopMs(int durationMs, bool exciteRoll, bool excitePitch, bool exciteYaw) {
        for (int ms = 0; ms < durationMs; ms++) {
            fakeMillis += 1;
            autotuneFixedWingUpdate(FD_ROLL,
                exciteRoll ? kCommandedRate : 0.0f,
                exciteRoll ? kCommandedRate : 0.0f,
                exciteRoll ? kPidOutput : 0.0f);
            autotuneFixedWingUpdate(FD_PITCH,
                excitePitch ? kCommandedRate : 0.0f,
                excitePitch ? kCommandedRate : 0.0f,
                excitePitch ? kPidOutput : 0.0f);
            autotuneFixedWingUpdate(FD_YAW,
                exciteYaw ? kCommandedRate : 0.0f,
                exciteYaw ? kCommandedRate : 0.0f,
                exciteYaw ? kPidOutput : 0.0f);
        }
    }
};

TEST_F(PidAutotuneTest, SingleAxisIsTuned)
{
    runLoopMs(10000, true, false, false);
    EXPECT_GT(fakePidBank.pid[FD_ROLL].FF, kStartFF);
    EXPECT_EQ(fakePidBank.pid[FD_PITCH].FF, kStartFF);
    EXPECT_EQ(fakePidBank.pid[FD_YAW].FF, kStartFF);
}

TEST_F(PidAutotuneTest, PitchIsTunedWhileRollIsSampling)
{
    runLoopMs(10000, true, true, false);
    EXPECT_GT(fakePidBank.pid[FD_ROLL].FF, kStartFF);
    EXPECT_GT(fakePidBank.pid[FD_PITCH].FF, kStartFF);
    EXPECT_EQ(fakePidBank.pid[FD_PITCH].FF, fakePidBank.pid[FD_ROLL].FF);
}

TEST_F(PidAutotuneTest, RollPitchYawSimultaneouslyAreAllTuned)
{
    runLoopMs(10000, true, true, true);
    EXPECT_GT(fakePidBank.pid[FD_ROLL].FF, kStartFF);
    EXPECT_GT(fakePidBank.pid[FD_PITCH].FF, kStartFF);
    EXPECT_GT(fakePidBank.pid[FD_YAW].FF, kStartFF);
    EXPECT_EQ(fakePidBank.pid[FD_PITCH].FF, fakePidBank.pid[FD_ROLL].FF);
    EXPECT_EQ(fakePidBank.pid[FD_YAW].FF, fakePidBank.pid[FD_ROLL].FF);
}

TEST_F(PidAutotuneTest, SingleAxisIdenticalToMultiAxis)
{
    runLoopMs(10000, true, false, false);
    const uint16_t singleRollFF = fakePidBank.pid[FD_ROLL].FF;
    const uint8_t singleRollRate = fakeControlProfile.stabilized.rates[FD_ROLL];

    SetUp();
    runLoopMs(10000, true, true, true);
    EXPECT_EQ(fakePidBank.pid[FD_ROLL].FF, singleRollFF);
    EXPECT_EQ(fakeControlProfile.stabilized.rates[FD_ROLL], singleRollRate);
}

TEST_F(PidAutotuneTest, PerAxisSampleIntervalEnforced)
{
    // 250 samples at 20 ms cadence requires 5000 ms; 4000 ms (~200 samples) must not update yet.
    runLoopMs(4000, true, true, true);
    EXPECT_EQ(fakePidBank.pid[FD_ROLL].FF, kStartFF);
    EXPECT_EQ(fakePidBank.pid[FD_PITCH].FF, kStartFF);
    EXPECT_EQ(fakePidBank.pid[FD_YAW].FF, kStartFF);

    // Another 3000 ms (7000 ms total -> ~350 samples) must trigger updates on all three axes.
    runLoopMs(3000, true, true, true);
    EXPECT_GT(fakePidBank.pid[FD_ROLL].FF, kStartFF);
    EXPECT_GT(fakePidBank.pid[FD_PITCH].FF, kStartFF);
    EXPECT_GT(fakePidBank.pid[FD_YAW].FF, kStartFF);
}

TEST_F(PidAutotuneTest, AngleModeTunesRollAndPitchWithoutChangingRates)
{
    enableFlightMode(ANGLE_MODE);
    fakePidProfile.max_angle_inclination[FD_ROLL] = 450;  // 45.0 deg
    fakePidProfile.max_angle_inclination[FD_PITCH] = 450; // 45.0 deg
    fakePidBank.pid[PID_LEVEL].P = 20;

    runLoopMs(10000, true, true, false);
    EXPECT_GT(fakePidBank.pid[FD_ROLL].FF, kStartFF);
    EXPECT_GT(fakePidBank.pid[FD_PITCH].FF, kStartFF);
    EXPECT_EQ(fakePidBank.pid[FD_PITCH].FF, fakePidBank.pid[FD_ROLL].FF);
    // Rate discovery is disabled in ANGLE mode.
    EXPECT_EQ(fakeControlProfile.stabilized.rates[FD_ROLL], kStartRateDecaDegPerSec);
    EXPECT_EQ(fakeControlProfile.stabilized.rates[FD_PITCH], kStartRateDecaDegPerSec);
}

TEST_F(PidAutotuneTest, MillisWraparoundHandledPerAxis)
{
    // Advance fakeMillis to UINT32_MAX - 500 in steps < INT32_MAX (valid timeDelta_t range)
    // so each axis's previousSampleTimeMs is primed right before the 32-bit wrap boundary.
    constexpr uint32_t kTarget = UINT32_MAX - 500;
    while ((kTarget - fakeMillis) > 0x40000000U) {
        fakeMillis += 0x40000000U;
        runLoopMs(25, true, true, true);
    }
    fakeMillis = kTarget;
    runLoopMs(25, true, true, true);

    // Reset gains/accumulators right before the wraparound window.
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        fakePidBank.pid[axis].FF = kStartFF;
        fakeControlProfile.stabilized.rates[axis] = kStartRateDecaDegPerSec;
    }
    autotuneStart();

    runLoopMs(10000, true, true, true);
    EXPECT_GT(fakePidBank.pid[FD_ROLL].FF, kStartFF);
    EXPECT_GT(fakePidBank.pid[FD_PITCH].FF, kStartFF);
    EXPECT_GT(fakePidBank.pid[FD_YAW].FF, kStartFF);
    EXPECT_EQ(fakePidBank.pid[FD_PITCH].FF, fakePidBank.pid[FD_ROLL].FF);
    EXPECT_EQ(fakePidBank.pid[FD_YAW].FF, fakePidBank.pid[FD_ROLL].FF);
}

} // namespace
