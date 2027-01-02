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

// The dynamic idle's gains are not settings: up to 3500 RPM they are Betaflight's
// defaults, above it P and D fall as dynamic_idle_min_rpm rises.

#include "gtest/gtest.h"

#include <algorithm>
#include <deque>

extern "C" {
    #include <stdbool.h>
    #include <stdint.h>
    #include <string.h>

    #include "build/debug.h"
    #include "config/feature.h"
    #include "config/parameter_group.h"
    #include "config/parameter_group_ids.h"
    #include "fc/config.h"
    #include "fc/rc_controls.h"
    #include "fc/runtime_config.h"
    #include "flight/mixer.h"
    #include "flight/mixer_profile.h"
    #include "flight/pid.h"
    #include "navigation/navigation.h"
    #include "programming/logic_condition.h"
    #include "rx/rx.h"
    #include "sensors/battery.h"
    #include "sensors/esc_sensor.h"

    void testDynamicIdleStart(uint16_t minRpm, float hz);
    float testDynamicIdleIncrease(float minHz, float dT);
    float testDynamicIdleFilteredIncrease(float minHz, float dT);
}

// Stand-ins for what mixer.c uses elsewhere, as in
// mixer_battery_profile_throttle_rate_limit_unittest.cc
extern "C" {
    PG_REGISTER_ARRAY(mixerProfile_t, MAX_MIXER_PROFILE_COUNT, mixerProfiles, PG_MIXER_PROFILE, 1);
    PG_REGISTER(rcControlsConfig_t, rcControlsConfig, PG_RC_CONTROLS_CONFIG, 0);
}

extern "C" {
    mixerConfig_t currentMixerConfig;
    bool isMixerTransitionMixing = false;

    uint32_t stateFlags = 0;
    uint32_t flightModeFlags = 0;
    uint32_t armingFlags = 0;

    int16_t rcCommand[4] = {};
    int16_t axisPID[FLIGHT_DYNAMICS_INDEX_COUNT] = {};

    uint64_t logicConditionsGlobalFlags = 0;
    int logicConditionValuesByType[LOGIC_CONDITION_LAST] = {};

    systemConfig_t systemConfig_System = {};
    systemConfig_t systemConfig_Copy = {};
    navConfig_t navConfig_System = {};
    navConfig_t navConfig_Copy = {};

    int32_t debug[DEBUG32_VALUE_COUNT] = {};
    uint8_t debugMode = 0;
}

extern "C" {
    const batteryProfile_t *currentBatteryProfile;
    float calculateThrottleCompensationFactor(void) { return 1.0f; }
    bool isAmperageConfigured(void) { return false; }

    bool isMotorProtocolDigital(void) { return true; }
    bool dshotTelemetryIsActive(void) { return true; }
    bool dshotTelemetryIsFresh(uint8_t motorIndex) { (void)motorIndex; return true; }
    float dshotTelemetryGetFrequencyHz(uint8_t motorIndex) { (void)motorIndex; return 0.0f; }
    escFrameCounter_t *escSensorFrameCounter(uint8_t esc) { static escFrameCounter_t frames; (void)esc; return &frames; }

    bool feature(uint32_t mask)
    {
        (void)mask;
        return false;
    }

    void delay(timeMs_t ms) { (void)ms; }
    bool failsafeIsActive(void) { return false; }
    bool throttleStickIsLow(void) { return true; }

    bool navigationRequiresAutoThrottleMode(void) { return false; }
    bool navigationIsFlyingAutonomousMode(void) { return false; }
    bool isFixedwingAutoSpeedActive(void) { return false; }
    bool navigationIsExecutingAnEmergencyLanding(void) { return false; }
    int16_t rxGetChannelValue(unsigned channelNumber) { (void)channelNumber; return 1500; }

    float getThrottleScale(float globalThrottleScale) { return globalThrottleScale; }
}

namespace {

const float DT = 0.001f;

// The raise on the first call, with the slowest motor steady at `percent` below the target
float firstRaise(uint16_t minRpm, float percent)
{
    const float hz = minRpm / 60.0f * (1.0f - percent / 100.0f);
    testDynamicIdleStart(minRpm, hz);
    return testDynamicIdleIncrease(hz, DT);
}

// Spread of the raise over the last second of 5 s, with motors of the given gain (Hz per 1 % of output) that follow
// it with a 20 ms lag after 2 ms: the lag and delay that match the bench runs without props
float steadySpread(uint16_t minRpm, float hzPerPercent)
{
    const float target = minRpm / 60.0f;
    float hz = target * 1.5f;
    std::deque<float> pending(2, 0.0f);
    float low = 1.0f, high = 0.0f;
    testDynamicIdleStart(minRpm, hz);
    for (int ms = 0; ms < 5000; ms++) {
        const float raise = testDynamicIdleFilteredIncrease(hz, DT);
        pending.push_back(raise);
        const float steadyHz = target + hzPerPercent * (pending.front() * 100.0f - 11.0f);
        pending.pop_front();
        hz += DT / 0.02f * (std::max(steadyHz, 0.0f) - hz);
        if (ms >= 4000) {
            low = std::min(low, raise);
            high = std::max(high, raise);
        }
    }
    return high - low;
}

TEST(DynamicIdleTest, FullGainsUpTo3500Rpm)
{
    // 5 Hz below the target: P 5 * 0.0075, I 5 * 0.5 * 1 ms
    testDynamicIdleStart(3500, 3500 / 60.0f - 5.0f);
    EXPECT_NEAR(testDynamicIdleIncrease(3500 / 60.0f - 5.0f, DT), 0.0400f, 1e-5f);
    testDynamicIdleStart(2000, 2000 / 60.0f - 5.0f);
    EXPECT_NEAR(testDynamicIdleIncrease(2000 / 60.0f - 5.0f, DT), 0.0400f, 1e-5f);
}

TEST(DynamicIdleTest, SameDropInPercentSamePAbove3500Rpm)
{
    const float iPerRpm = 0.1f / 60.0f * 0.5f * DT;
    const float p = firstRaise(3500, 10.0f) - 3500 * iPerRpm;
    EXPECT_NEAR(firstRaise(5500, 10.0f) - 5500 * iPerRpm, p, 1e-5f);
    EXPECT_NEAR(firstRaise(14000, 10.0f) - 14000 * iPerRpm, p, 1e-5f);
}

TEST(DynamicIdleTest, DFallsAbove3500RpmToo)
{
    // At the target, 10 Hz slower than the smoothed speed: P and I are 0, D is 10 * 40 * 0.000015
    testDynamicIdleStart(3500, 3500 / 60.0f + 10.0f);
    EXPECT_NEAR(testDynamicIdleIncrease(3500 / 60.0f, DT), 0.0060f, 1e-5f);
    testDynamicIdleStart(14000, 14000 / 60.0f + 10.0f);
    EXPECT_NEAR(testDynamicIdleIncrease(14000 / 60.0f, DT), 0.0015f, 1e-5f);
}

TEST(DynamicIdleTest, FastMotorsDoNotOscillate)
{
    // A quad that oscillated with the full gains on the bench: 18.4 Hz per 1 %, 14000 RPM
    EXPECT_LT(steadySpread(14000, 18.4f), 0.002f);
    EXPECT_LT(steadySpread(3500, 6.1f), 0.002f);
}

TEST(DynamicIdleTest, RaiseStaysWithinItsLimit)
{
    testDynamicIdleStart(20000, 0.0f);
    EXPECT_FLOAT_EQ(testDynamicIdleIncrease(0.0f, DT), 0.15f);
    testDynamicIdleStart(3500, 500.0f);
    EXPECT_FLOAT_EQ(testDynamicIdleIncrease(500.0f, DT), 0.0f);
}

} // namespace
