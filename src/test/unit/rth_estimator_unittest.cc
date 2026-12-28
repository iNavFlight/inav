/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify this software
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation, either version 3 of the License, or (at your option) any
 * later version.
 *
 * INAV is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of FITNESS FOR A PARTICULAR
 * PURPOSE. See the GNU General Public License for more details.
 */

// Drives the real flight/rth_estimator.c through its public entry point
// calculateRemainingFlightTimeBeforeRTH(). The initial RTH altitude change is
// always a climb (>= 0) when the aircraft is below the RTH altitude, so the
// estimated climb must take positive time, cost positive energy, and consume
// ground distance. Every dependency is stubbed below with fixed values.

#include "gtest/gtest.h"

extern "C" {
    #include <stdbool.h>
    #include <stdint.h>
    #include <math.h>
    #include <string.h>
    #include <stdio.h>

    #include "build/debug.h"
    #include "common/maths.h"
    #include "common/axis.h"
    #include "config/parameter_group.h"
    #include "fc/runtime_config.h"
    #include "flight/imu.h"
    #include "flight/mixer.h"
    #include "flight/wind_estimator.h"
    #include "navigation/navigation.h"
    #include "sensors/battery.h"

    float calculateRemainingFlightTimeBeforeRTH(bool takeWindIntoAccount);
    float sin_approx(float x);
}

// ---- stub state ------------------------------------------------------------
static float s_climbMeters = 0;        // required climb (RTH alt - current alt)
static float s_windZ_NEU_cms = 0;      // getEstimatedWindSpeed(Z), NEU: positive = updraft, negative = downdraft
static float s_windHoriz_cms = 0;
static uint32_t s_remainingCapacity_mWh = 100000; // 100 Wh, never runs out
static int32_t s_averagePower_cW = 10000;         // 100 W

static batteryProfile_t s_batteryProfile;

extern "C" {
    navConfig_t navConfig_System;
    navConfig_t navConfig_Copy;
    batteryMetersConfig_t batteryMetersConfig_System;
    batteryMetersConfig_t batteryMetersConfig_Copy;
    const batteryProfile_t *currentBatteryProfile = &s_batteryProfile;

    attitudeEulerAngles_t attitude = {};
    uint32_t GPS_distanceToHome = 2000;
    int16_t GPS_directionToHome = 0;

    uint32_t stateFlags = 0;
    uint32_t armingFlags = 0;
    uint32_t flightModeFlags = 0;
    int32_t debug[DEBUG32_VALUE_COUNT] = {};
    uint8_t debugMode = 0;

    float getEstimatedActualPosition(int axis) { (void)axis; return 0; }
    float getFinalRTHAltitude(void) { return s_climbMeters * 100.0f; }
    float getEstimatedWindSpeed(int axis) { return axis == Z ? s_windZ_NEU_cms : 0; }
    float getEstimatedHorizontalWindSpeed(uint16_t *angle) { *angle = 0; return s_windHoriz_cms; }
    bool isEstimatedWindSpeedValid(void) { return true; }
    int getThrottleIdleValue(void) { return 1000; }
    int32_t heatLossesCompensatedPower(int32_t power) { return power; }
    int32_t calculateAveragePower(void) { return s_averagePower_cW; }
    uint32_t getBatteryRemainingCapacity(void) { return s_remainingCapacity_mWh; }
    bool batteryWasFullWhenPluggedIn(void) { return true; }
    float calculateAverageSpeed(void) { return 15.0f; }
    bool navigationPositionEstimateIsHealthy(void) { return true; }
    bool isImuHeadingValid(void) { return true; }
    bool feature(uint32_t mask) { (void)mask; return true; }
}

class RthEstimatorTest : public ::testing::Test {
protected:
    void SetUp() override {
        memset(&navConfig_System, 0, sizeof(navConfig_System));
        memset(&batteryMetersConfig_System, 0, sizeof(batteryMetersConfig_System));
        memset(&s_batteryProfile, 0, sizeof(s_batteryProfile));
        navConfig_System.fw.cruise_speed = 1500;
        navConfig_System.fw.max_climb_angle = 20;
        navConfig_System.fw.max_dive_angle = 15;
        navConfig_System.general.flags.rth_climb_first = 0;
        navConfig_System.general.flags.rth_alt_control_mode = NAV_RTH_AT_LEAST_ALT;
        s_batteryProfile.nav.fw.pitch_to_throttle = 10;
        s_batteryProfile.nav.fw.min_throttle = 1200;
        s_batteryProfile.nav.fw.cruise_throttle = 1400;
        s_batteryProfile.nav.fw.max_throttle = 1700;
        s_batteryProfile.capacity.value = 5000000;
        s_batteryProfile.capacity.critical = 0;
        batteryMetersConfig_System.idle_power = 0;
        batteryMetersConfig_System.cruise_power = 10000;
        batteryMetersConfig_System.rth_energy_margin = 0;
        s_climbMeters = 0;
        s_windZ_NEU_cms = 0;
        s_windHoriz_cms = 0;
        GPS_distanceToHome = 2000;
        attitude.values.yaw = 0;
        GPS_directionToHome = 0;
    }
    float time(float climbM, float windZ_NEU_cms = 0) {
        s_climbMeters = climbM;
        s_windZ_NEU_cms = windZ_NEU_cms;
        return calculateRemainingFlightTimeBeforeRTH(true);
    }
    float timeNoWind(float climbM, float windZ_NEU_cms = 0) {
        s_climbMeters = climbM;
        s_windZ_NEU_cms = windZ_NEU_cms;
        return calculateRemainingFlightTimeBeforeRTH(false);
    }
};

// ---- closed-form helpers (mirror the intended model, using stub values) ----
// Stub model: idle throttle 1000, cruise 1400, min 1200, max 1700, idle_power 0,
// cruise_power 100 W, cruise speed 15 m/s, distance to home 2000 m, 100 Wh left,
// average power 100 W. Power at throttle thr = 100 W * (thr-1000)/(1400-1000).
static const double CRUISE = 15.0;
static const double DIST = 2000.0;
static const double CLIMB_DEG = 20.0;
static double rad(double d) { return d * M_PIf / 180.0; }
static double powerAtThrottle(double thr) { return 100.0 * (thr - 1000.0) / 400.0; }

// Remaining time (s) for a climb of climbM at vertical speed vs (m/s, up positive)
// costed at climbPowerW, followed by level cruise (100 W) over the rest of DIST.
static double expectedTime(double climbM, double vs, double climbPowerW) {
    double tc = 0, groundDist = 0, eClimb = 0;
    if (climbM > 0) {
        tc = climbM / vs;
        groundDist = CRUISE * cos(rad(CLIMB_DEG)) * tc;
        eClimb = climbPowerW * tc / 3600.0;
    }
    double eCruise = 100.0 * ((DIST - groundDist) / CRUISE) / 3600.0;
    return (100.0 - eClimb - eCruise) * 3600.0 / 100.0;
}
// Uses the same sin_approx as production so near-zero climb rates are exact.
// sin_approx is not exactly odd, so evaluate it at -20 deg like production does (negated).
static double climbVs() { return -CRUISE * sin_approx((float)rad(-CLIMB_DEG)); } // ~5.13 m/s

// ---- existing behaviour -----------------------------------------------------
TEST_F(RthEstimatorTest, NoClimbReturnsFinitePositiveTime) {
    float t = time(0);
    EXPECT_TRUE(std::isfinite(t));
    EXPECT_GT(t, 0.0f);
}

TEST_F(RthEstimatorTest, RequiredClimbReducesRemainingTime) {
    EXPECT_LT(time(100), time(0));
}

TEST_F(RthEstimatorTest, RemainingTimeDecreasesMonotonicallyWithClimb) {
    float prev = time(0);
    for (float c : {25.0f, 50.0f, 100.0f, 200.0f}) {
        float t = time(c);
        EXPECT_LT(t, prev) << "climb " << c;
        prev = t;
    }
}

TEST_F(RthEstimatorTest, UpdraftIncreasesRemainingTime) {
    EXPECT_GT(time(100, 300), time(100, 0));
}

TEST_F(RthEstimatorTest, DowndraftDecreasesRemainingTime) {
    EXPECT_LT(time(100, -300), time(100, 0));
}

TEST_F(RthEstimatorTest, StrongUpdraftStillIncreasesRemainingTime) {
    float still = time(100, 0);
    float mild = time(100, 300);
    float strong = time(100, 600);
    EXPECT_GT(mild, still);
    EXPECT_GT(strong, mild);
}

// ---- 1. estimatePitchPower: throttle = cruise + pitchUp * pitch_to_throttle --
// Level cruise (no climb, no descent) must be costed at cruise power (ratio 1),
// not clamped up to min_throttle.
TEST_F(RthEstimatorTest, LevelCruiseCostedAtCruisePower) {
    EXPECT_NEAR(time(0), expectedTime(0, 0, 0), 1.0);   // 3466.67 s
}

// Climb of 100 m at 20 deg: throttle 1400 + 20*10 = 1600 (within [1200,1700]).
TEST_F(RthEstimatorTest, ClimbCostedAtCruisePlusPitchThrottle) {
    EXPECT_NEAR(time(100), expectedTime(100, climbVs(), powerAtThrottle(1600)), 2.0);
}

// Climb throttle above max_throttle must clamp to max (1700), not to min.
TEST_F(RthEstimatorTest, ClimbThrottleClampedToMax) {
    s_batteryProfile.nav.fw.pitch_to_throttle = 20; // 1400 + 400 = 1800 -> 1700
    EXPECT_NEAR(time(100), expectedTime(100, climbVs(), powerAtThrottle(1700)), 2.0);
}

// Descent to home with linear descent: pitchUp = -pitchToHome, so throttle is
// BELOW cruise (1400 - pitch*10) and power below cruise power.
// Current altitude 0, final RTH altitude -400 m, 2000 m away: atan(0.2) = 11.31 deg.
TEST_F(RthEstimatorTest, LinearDescentCostedBelowCruisePower) {
    navConfig_System.general.flags.rth_alt_control_mode = NAV_RTH_AT_LEAST_ALT_LINEAR_DESCENT;
    double pitch = atan2(400.0, DIST) * 180.0 / M_PIf;    // 11.31 deg, not truncated
    double thr = 1400.0 - pitch * 10.0;                  // ~1286.9, within [1200,1700]
    double e = powerAtThrottle(thr) * (DIST / CRUISE) / 3600.0;
    double expected = (100.0 - e) * 36.0;
    float t = time(-400);
    EXPECT_NEAR(t, expected, 2.0);    // residual: throttle rounded to integer
    EXPECT_GT(t, time(0));            // cheaper than level cruise
}

// ---- 2. Downdraft guard ------------------------------------------------------
// vertical speed = 5.13 - 6.0 = -0.87 m/s: can never climb -> error -2.
TEST_F(RthEstimatorTest, StrongDowndraftCannotClimbReturnsMinus2) {
    EXPECT_EQ(time(100, -600), -2.0f);
}

// Climb rate ~0.05 m/s (<= 0.1 threshold) -> -2 as well.
TEST_F(RthEstimatorTest, NearZeroClimbRateReturnsMinus2) {
    float windCms = (float)(-(climbVs() - 0.05) * 100.0);
    EXPECT_EQ(time(100, windCms), -2.0f);
}

// Other side of the boundary: climb rate ~0.15 m/s (> 0.1) -> finite positive result.
TEST_F(RthEstimatorTest, JustAboveMinClimbRateIsFinite) {
    float windCms = (float)(-(climbVs() - 0.15) * 100.0);
    // 20 m climb (not 100 m): at 0.15 m/s the climb covers ~1880 m of ground, which
    // must stay below the 2000 m distance home or the model's "remaining distance" goes negative.
    float t = time(20, windCms);
    EXPECT_TRUE(std::isfinite(t));
    EXPECT_GT(t, 0.0f);
    EXPECT_NEAR(t, expectedTime(20, 0.15, powerAtThrottle(1600)), 3.0);
}

// 5.13 - 4.0 = 1.13 m/s: slow but possible -> finite positive result.
TEST_F(RthEstimatorTest, ModerateDowndraftStillFinite) {
    float t = time(100, -400);
    EXPECT_TRUE(std::isfinite(t));
    EXPECT_GT(t, 0.0f);
    EXPECT_NEAR(t, expectedTime(100, climbVs() - 4.0, powerAtThrottle(1600)), 3.0);
}

// No climb needed: downdraft must not trigger the guard.
TEST_F(RthEstimatorTest, NoClimbNeededStrongDowndraftNoGuard) {
    float t = time(0, -600);
    EXPECT_TRUE(std::isfinite(t));
    EXPECT_GT(t, 0.0f);
    EXPECT_NEAR(t, expectedTime(0, 0, 0), 1.0);
}

// ---- 3. Updraft discount (RTH_ESTIMATOR_UPDRAFT_FACTOR = 0.5, up only) -------
// 3 m/s updraft counts as 1.5 m/s; 100 m climb at 5.13 + 1.5 m/s.
TEST_F(RthEstimatorTest, UpdraftIsHalved) {
    EXPECT_NEAR(time(100, 300), expectedTime(100, climbVs() + 1.5, powerAtThrottle(1600)), 2.0);
}

// Downdrafts are NOT discounted: 3 m/s down is the full 3 m/s.
TEST_F(RthEstimatorTest, DowndraftNotDiscounted) {
    EXPECT_NEAR(time(100, -300), expectedTime(100, climbVs() - 3.0, powerAtThrottle(1600)), 2.0);
}

// ---- 4. takeWindIntoAccount=false ignores ALL wind, including vertical -------
TEST_F(RthEstimatorTest, NoWindModeIgnoresStrongDowndraft) {
    float still = timeNoWind(100, 0);
    float t = timeNoWind(100, -600);
    EXPECT_NE(t, -2.0f);
    EXPECT_NEAR(t, still, 0.01);
    EXPECT_NEAR(t, expectedTime(100, climbVs(), powerAtThrottle(1600)), 2.0);
}

TEST_F(RthEstimatorTest, NoWindModeIgnoresUpdraft) {
    float still = timeNoWind(100, 0);
    EXPECT_NEAR(timeNoWind(100, 300), still, 0.01);
}

// ---- 5. Misconfigured cruise throttle <= idle throttle (idle stub = 1000) -----
// The throttle ratio must not divide by zero (or go negative): power is costed at
// cruise power (ratio 1.0) throughout, giving a sane finite result.
TEST_F(RthEstimatorTest, CruiseThrottleEqualToIdleCostedAtCruisePower) {
    s_batteryProfile.nav.fw.cruise_throttle = 1000;
    float t0 = time(0);
    EXPECT_TRUE(std::isfinite(t0));
    EXPECT_NEAR(t0, expectedTime(0, 0, 0), 1.0);                       // 3466.67 s
    float t1 = time(100);
    EXPECT_TRUE(std::isfinite(t1));
    EXPECT_NEAR(t1, expectedTime(100, climbVs(), 100.0), 2.0);          // ratio 1.0 -> 100 W
}

TEST_F(RthEstimatorTest, CruiseThrottleBelowIdleCostedAtCruisePower) {
    s_batteryProfile.nav.fw.cruise_throttle = 900;
    float t0 = time(0);
    EXPECT_TRUE(std::isfinite(t0));
    EXPECT_NEAR(t0, expectedTime(0, 0, 0), 1.0);
    float t1 = time(100);
    EXPECT_TRUE(std::isfinite(t1));
    EXPECT_NEAR(t1, expectedTime(100, climbVs(), 100.0), 2.0);
}

// ---- 6. Climb ground distance exceeding the distance home --------------------
// Climb first OFF, 100 m from home, 12 m/s wind: tailwind on the climb, headwind
// home. Only the climb is costed; the remaining distance must not go negative.
TEST_F(RthEstimatorTest, ClimbPastHomeAddsNoNegativeCruiseEnergy) {
    GPS_distanceToHome = 100;
    GPS_directionToHome = 180;
    s_windHoriz_cms = 1200;
    double eClimb = powerAtThrottle(1600) * (100.0 / climbVs()) / 3600.0;
    EXPECT_NEAR(time(100), (100.0 - eClimb) * 36.0, 2.0);
}
