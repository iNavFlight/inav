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

    #include "build/debug.h"
    #include "common/axis.h"
    #include "config/parameter_group.h"
    #include "fc/runtime_config.h"
    #include "flight/imu.h"
    #include "flight/mixer.h"
    #include "flight/wind_estimator.h"
    #include "navigation/navigation.h"
    #include "sensors/battery.h"

    float calculateRemainingFlightTimeBeforeRTH(bool takeWindIntoAccount);
}

// ---- stub state ------------------------------------------------------------
static float s_climbMeters = 0;        // required climb (RTH alt - current alt)
static float s_windZ_NED_cms = 0;      // getEstimatedWindSpeed(Z), NED: negative = up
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
    float getEstimatedWindSpeed(int axis) { return axis == Z ? s_windZ_NED_cms : 0; }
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
        s_windZ_NED_cms = 0;
        s_windHoriz_cms = 0;
        GPS_distanceToHome = 2000;
        attitude.values.yaw = 0;
        GPS_directionToHome = 0;
    }
    float time(float climbM, float windZ_NED_cms = 0) {
        s_climbMeters = climbM;
        s_windZ_NED_cms = windZ_NED_cms;
        return calculateRemainingFlightTimeBeforeRTH(true);
    }
};

// Sanity: level RTH (no climb) gives a finite positive time. Passes today.
TEST_F(RthEstimatorTest, NoClimbReturnsFinitePositiveTime) {
    float t = time(0);
    EXPECT_TRUE(std::isfinite(t));
    EXPECT_GT(t, 0.0f);
}

// A required climb costs energy: more climb => less remaining time.
TEST_F(RthEstimatorTest, RequiredClimbReducesRemainingTime) {
    float t0 = time(0);
    float t100 = time(100);
    printf("t(0m)=%f t(100m)=%f\n", t0, t100);
    EXPECT_LT(t100, t0);
}

// Same, monotonic over several climb heights.
TEST_F(RthEstimatorTest, RemainingTimeDecreasesMonotonicallyWithClimb) {
    float prev = time(0);
    for (float c : {25.0f, 50.0f, 100.0f, 200.0f}) {
        float t = time(c);
        printf("t(%gm)=%f\n", c, t);
        EXPECT_LT(t, prev) << "climb " << c;
        prev = t;
    }
}

// Zero-wind climb never has negative duration: climbing 100 m must cost more
// energy than staying level (remaining energy strictly lower).
TEST_F(RthEstimatorTest, ClimbEnergyIsPositive) {
    EXPECT_LT(time(100), time(0));
}

// Updraft (NED Z negative) shortens the climb => more remaining time than still air.
TEST_F(RthEstimatorTest, UpdraftIncreasesRemainingTime) {
    float still = time(100, 0);
    float updraft = time(100, -300);
    printf("still=%f updraft=%f\n", still, updraft);
    EXPECT_GT(updraft, still);
}

// Downdraft (NED Z positive) lengthens the climb => less remaining time.
TEST_F(RthEstimatorTest, DowndraftDecreasesRemainingTime) {
    float still = time(100, 0);
    float down = time(100, 300);
    printf("still=%f downdraft=%f\n", still, down);
    EXPECT_LT(down, still);
}

// Stronger updraft (6 m/s, more than the ~5.1 m/s sink-free climb rate at
// max_climb_angle) must still make the climb faster, not slower.
TEST_F(RthEstimatorTest, StrongUpdraftStillIncreasesRemainingTime) {
    float still = time(100, 0);
    float mild = time(100, -300);
    float strong = time(100, -600);
    printf("still=%f mild=%f strong=%f\n", still, mild, strong);
    EXPECT_GT(mild, still);
    EXPECT_GT(strong, mild);
}
