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

/*
 * Pitot zero calibration robustness.
 *
 * Real sensors/pitotmeter.c is linked and driven through pitotUpdate() every
 * 20 ms of fake time with a fake pitot device. The calibration input is low-pass
 * filtered so single outliers / ADC quantisation do not reject a 4 s window, and
 * the number of windows is bounded: after 10 rejected windows
 * pitotCalibrationHasFailed() latches (arming stays blocked) until
 * pitotStartCalibration() is called again.
 */

#include <cstdint>
#include <cstring>
#include <cmath>
#include <functional>

#include "gtest/gtest.h"

extern "C" {
    #include "platform.h"

    #include "common/axis.h"
    #include "common/maths.h"
    #include "common/time.h"
    #include "config/parameter_group.h"
    #include "config/parameter_group_ids.h"
    #include "drivers/pitotmeter/pitotmeter.h"
    #include "fc/runtime_config.h"
    #include "flight/pid.h"
    #include "flight/wind_estimator.h"
    #include "io/gps.h"
    #include "sensors/barometer.h"
    #include "navigation/navigation.h"
    #define _Static_assert static_assert
    #include "navigation/navigation_private.h"
    #undef _Static_assert
    #include "sensors/pitotmeter.h"
    #include "sensors/sensors.h"

    gpsSolutionData_t gpsSol;
    uint8_t detectedSensors[SENSOR_INDEX_COUNT] = { 0 };
    uint32_t stateFlags = 0;
    uint32_t armingFlags = 0;
    baro_t baro;
    navigationPosControl_t posControl;

    static timeMs_t fakeMillis = 100000;
    static float fakePressure = 0.0f;   // Pa, fed to pitot.calculate()

    pidProfile_t pidProfile_Instance;
    pidProfile_t *pidProfile_ProfileCurrent = &pidProfile_Instance;
    uint8_t requestedSensors[SENSOR_INDEX_COUNT] = { 0 };
    simulatorData_t simulatorData;
    bool ms4525Detect(pitotDev_t *) { return false; }
    bool ms5525Detect(pitotDev_t *) { return false; }
    bool dlvrDetect(pitotDev_t *) { return false; }
    bool mspPitotmeterDetect(struct pitotDev_s *) { return false; }
    float _logf(float x) { return logf(x); }
    bool feature(uint32_t) { return false; }
    void sensorsSet(uint32_t) {}
    void sensorsClear(uint32_t) {}
    float getEstimatedWindSpeed(int) { return 0.0f; }
    void imuTransformVectorEarthToBody(fpVector3_t *) {}

    timeMs_t millis(void) { return fakeMillis; }
    timeUs_t micros(void) { return (timeUs_t)fakeMillis * 1000; }
    bool isEstimatedWindSpeedValid(void) { return false; }

    static bool fakeStartGet(pitotDev_t *) { return true; }
    static void fakeCalculate(pitotDev_t *, float *pressure, float *temperature) {
        *pressure = fakePressure;
        *temperature = 293.15f;
    }
}

static constexpr int TICK_MS = 20;
// The median needs 3 samples, so the first value reaches the calibration on the third tick
static constexpr int MEDIAN_FILL_TICKS = 2;
// A window ends on the first sample later than CALIBRATING_PITOT_TIME_MS (4000) after its first
// sample: 4000 / TICK_MS + 2 samples. The next window starts on the following tick.
static constexpr int WINDOW_TICKS = 202;
static constexpr float BASE_PA = 37.0f;

typedef std::function<float(int)> InputFn;  // tick index since pitotStartCalibration() -> Pa

class PitotCalibration : public ::testing::Test {
protected:
    int tickIndex = 0;

    void tick(const InputFn &input) {
        fakePressure = input(tickIndex++);
        fakeMillis += TICK_MS;
        pitotUpdate();
    }

    // Run up to maxTicks; returns the number of ticks used, or -1 if calibration did not complete.
    int runUntilCalibrated(const InputFn &input, int maxTicks) {
        for (int i = 0; i < maxTicks; i++) {
            tick(input);
            if (pitotIsCalibrationComplete()) {
                return i + 1;
            }
        }
        return -1;
    }

    void startCalibration() {
        tickIndex = 0;
        pitotStartCalibration();
    }

    static InputFn constant(float pa) {
        return [pa](int) { return pa; };
    }

    void SetUp() override {
        memset(&gpsSol, 0, sizeof(gpsSol));
        memset(&posControl, 0, sizeof(posControl));
        memset(&pidProfile_Instance, 0, sizeof(pidProfile_Instance));
        detectedSensors[SENSOR_INDEX_PITOT] = PITOT_MS4525;
        stateFlags = 0;
        armingFlags = 0;
        fakePressure = 0.0f;
        pitotmeterConfigMutable()->pitot_scale = 1.0f;
        pitotmeterConfigMutable()->pitot_lpf_milli_hz = 350;

        memset(&pitot, 0, sizeof(pitot));
        pitot.dev.delay = 0;
        pitot.dev.calibThreshold = 0.00001f;    // as the ADC driver: threshold 1.013 Pa
        pitot.dev.start = fakeStartGet;
        pitot.dev.get = fakeStartGet;
        pitot.dev.calculate = fakeCalculate;

        startCalibration();
    }
};

// 1. Clean constant pressure calibrates in the first window and the zero is that pressure.
TEST_F(PitotCalibration, CleanConstantPressureCalibratesInFirstWindow) {
    const int ticks = runUntilCalibrated(constant(BASE_PA), 210);
    ASSERT_GT(ticks, 0) << "calibration did not complete within one window";
    EXPECT_NEAR(pitot.pressureZero, BASE_PA, 0.05f);
}

// 2. Large constant offset from the first sample: filter must not start from 0.
TEST_F(PitotCalibration, LargeConstantOffsetCalibratesInFirstWindow) {
    const int ticks = runUntilCalibrated(constant(800.0f), 210);
    ASSERT_GT(ticks, 0) << "calibration did not complete within one window (filter started from 0?)";
    EXPECT_NEAR(pitot.pressureZero, 800.0f, 0.05f);
}

// 3. A single +25 Pa outlier sample every 150th tick must not reject windows.
TEST_F(PitotCalibration, SingleOutlierPerWindowStillCalibrates) {
    InputFn input = [](int i) { return BASE_PA + ((i % 150) == 149 ? 25.0f : 0.0f); };
    const int ticks = runUntilCalibrated(input, 2 * WINDOW_TICKS + 20);
    ASSERT_GT(ticks, 0) << "calibration did not complete within 2 windows";
    EXPECT_NEAR(pitot.pressureZero, BASE_PA, 0.2f);
}

// 4. One-ADC-count two-level quantisation noise passes within 2 windows.
TEST_F(PitotCalibration, TwoLevelQuantisationNoiseCalibrates) {
    InputFn input = [](int i) { return (i & 1) ? 38.6f : 37.0f; };
    const int ticks = runUntilCalibrated(input, 2 * WINDOW_TICKS + 20);
    ASSERT_GT(ticks, 0) << "calibration did not complete within 2 windows";
    EXPECT_NEAR(pitot.pressureZero, 37.8f, 0.2f);
}

// 5. A disturbance over the first window rejects it; the next, clean window calibrates.
TEST_F(PitotCalibration, RejectedWindowThenCleanWindowCalibrates) {
    InputFn input = [](int i) { return i < 100 ? BASE_PA + ((i & 1) ? 200.0f : -200.0f) : BASE_PA; };
    const int ticks = runUntilCalibrated(input, 3 * WINDOW_TICKS);
    EXPECT_EQ(ticks, MEDIAN_FILL_TICKS + 2 * WINDOW_TICKS) << "expected: first window rejected, second accepted";
    EXPECT_FALSE(pitotCalibrationHasFailed());
    EXPECT_NEAR(pitot.pressureZero, BASE_PA, 0.2f);
}

// 6. A +25 Pa burst of 2 consecutive samples passes the median of 3; the low-pass filter has to
// keep the window under the threshold (unfiltered std dev would be about 2.5 Pa).
TEST_F(PitotCalibration, TwoSampleBurstStillCalibratesInFirstWindow) {
    InputFn input = [](int i) { return BASE_PA + ((i % 150) >= 148 ? 25.0f : 0.0f); };
    const int ticks = runUntilCalibrated(input, 3 * WINDOW_TICKS);
    EXPECT_EQ(ticks, MEDIAN_FILL_TICKS + WINDOW_TICKS) << "expected: first window accepted";
    // each burst adds 2 * 25 Pa * 20 ms = 1 Pa*s to the 4 s window, there are 2 of them at most
    EXPECT_NEAR(pitot.pressureZero, BASE_PA, 0.7f);
}

// Bad input: large alternating swing that the LPF cannot bring under the threshold
// (+-200 Pa; +-50 Pa would be attenuated to ~1.07 Pa std dev, right at the 1.013 threshold).
static float badInput(int i) { return BASE_PA + ((i & 1) ? 200.0f : -200.0f); }

// 7. Persistent bad input: fails exactly when the 10th window ends, stays failed, never silently restarts.
TEST_F(PitotCalibration, PersistentBadInputLatchesFailureAfterTenWindows) {
    for (int i = 0; i < MEDIAN_FILL_TICKS + 10 * WINDOW_TICKS - 1; i++) tick(badInput);
    EXPECT_FALSE(pitotCalibrationHasFailed()) << "failed before the 10th window ended";
    EXPECT_FALSE(pitotIsCalibrationComplete());

    tick(badInput);
    EXPECT_TRUE(pitotCalibrationHasFailed()) << "not failed at the end of the 10th window";
    EXPECT_FALSE(pitotIsCalibrationComplete());
    EXPECT_EQ(pitot.pressureZero, 0.0f);

    // 20 s of clean input: no silent restart, arming stays blocked
    for (int i = 0; i < 1000; i++) {
        tick(constant(BASE_PA));
        ASSERT_TRUE(pitotCalibrationHasFailed()) << "failure cleared at clean tick " << i;
        ASSERT_FALSE(pitotIsCalibrationComplete()) << "calibration completed after failure at clean tick " << i;
    }
}

// 8. pitotStartCalibration() after a failure clears it and calibration works again.
TEST_F(PitotCalibration, RestartAfterFailureClearsFailureAndCalibrates) {
    for (int i = 0; i < 10 * 210; i++) tick(badInput);
    ASSERT_TRUE(pitotCalibrationHasFailed());

    startCalibration();
    EXPECT_FALSE(pitotCalibrationHasFailed());
    const int ticks = runUntilCalibrated(constant(BASE_PA), 210);
    ASSERT_GT(ticks, 0) << "calibration did not complete in first window after restart";
    EXPECT_FALSE(pitotCalibrationHasFailed());
    EXPECT_NEAR(pitot.pressureZero, BASE_PA, 0.05f);
}

// 9. Not failed right after start, nor after a successful calibration.
TEST_F(PitotCalibration, NotFailedAfterStartAndAfterSuccess) {
    EXPECT_FALSE(pitotCalibrationHasFailed());
    for (int i = 0; i < 5; i++) tick(constant(BASE_PA));
    EXPECT_FALSE(pitotCalibrationHasFailed());
    ASSERT_GT(runUntilCalibrated(constant(BASE_PA), 210), 0);
    EXPECT_FALSE(pitotCalibrationHasFailed());
    for (int i = 0; i < 50; i++) tick(constant(BASE_PA));
    EXPECT_TRUE(pitotIsCalibrationComplete());
    EXPECT_FALSE(pitotCalibrationHasFailed());
}
