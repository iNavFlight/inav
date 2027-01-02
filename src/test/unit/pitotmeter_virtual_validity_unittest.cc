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
 * Virtual pitot airspeed validity must track CURRENT GPS velocity validity.
 *
 * The real sensors/pitotmeter.c is linked. pitotUpdate() refreshes the cache
 * returned by pitotIsValidForAirspeed(). For PITOT_VIRTUAL the validity must
 * require gpsSol.flags.validVelNE && validVelD (the same gate wind_estimator.c
 * uses before updating the wind estimate); otherwise losing GPS velocity while
 * the (stale) wind estimate is still valid keeps airspeed-based PID attenuation
 * active instead of falling back to throttle TPA.
 */

#include <cstdint>
#include <cstring>
#include <cmath>

#include "gtest/gtest.h"

extern "C" {
    #include "platform.h"

    #include "common/axis.h"
    #include "common/maths.h"
    #include "common/quaternion.h"
    #include "common/time.h"
    #include "config/parameter_group.h"
    #include "config/parameter_group_ids.h"
    #include "drivers/pitotmeter/pitotmeter.h"
    #include "fc/runtime_config.h"
    #include "flight/pid.h"
    #include "flight/imu.h"
    #include "flight/mixer_transition_logic.h"
    #include "flight/wind_estimator.h"
    #include "io/gps.h"
    #include "sensors/barometer.h"
    #include "navigation/navigation.h"
    // navigation_private.h uses C11 _Static_assert; map for C++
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

    static bool windValid = true;
    static timeMs_t fakeMillis = 100000;
    static fpVector3_t wind;
    void imuUpdateTailSitter(void);

    // Stubs for the rest of pitotmeter.c's link surface (unreachable for the virtual pitot path)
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
    float getEstimatedWindSpeed(int axis) { return wind.v[axis]; }

    timeMs_t millis(void) { return fakeMillis; }
    timeUs_t micros(void) { return (timeUs_t)fakeMillis * 1000; }
    bool isEstimatedWindSpeedValid(void) { return windValid; }
    bool busIsBusy(const busDevice_t *, bool *error) { *error = false; return false; }   // the fake device has no readStart, never reached
}

class VirtualPitotValidity : public ::testing::Test {
protected:
    void SetUp() override {
        memset(&gpsSol, 0, sizeof(gpsSol));
        memset(&posControl, 0, sizeof(posControl));
        detectedSensors[SENSOR_INDEX_PITOT] = PITOT_VIRTUAL;
        stateFlags = 0;
        imuUpdateTailSitter();
        quaternionInitUnit(&orientation);
        memset(&wind, 0, sizeof(wind));
        fakeMillis += 200;
        armingFlags = 0;
        ENABLE_STATE(GPS_FIX);
        windValid = true;
        gpsSol.flags.validVelNE = true;
        gpsSol.flags.validVelD = true;
    }

    bool airspeedValid() {
        pitotUpdate(micros());   // virtual pitot: sets lastSeenHealthyMs, refreshes validity cache
        return pitotIsValidForAirspeed(true);
    }

    float sample() {
        fakeMillis += 101;
        pitotUpdate(micros());
        return getAirspeedEstimate();
    }

    void setPhysicalVelocity(float forward, float right, float up) {
        ASSERT_FALSE(STATE(TAILSITTER));
        fpVector3_t velocity = {{ forward, right, up }};
        imuTransformVectorBodyToEarth(&velocity);
        for (int axis = 0; axis < 3; axis++) {
            posControl.actualState.abs.vel.v[axis] = velocity.v[axis] + wind.v[axis];
        }
    }
};

TEST_F(VirtualPitotValidity, ValidWhenGpsVelocityValid) {
    EXPECT_TRUE(airspeedValid());
}

TEST_F(VirtualPitotValidity, NotValidWithoutGpsFix) {
    DISABLE_STATE(GPS_FIX);
    EXPECT_FALSE(airspeedValid());
}

TEST_F(VirtualPitotValidity, NotValidWithoutWindEstimate) {
    windValid = false;
    EXPECT_FALSE(airspeedValid());
}

TEST_F(VirtualPitotValidity, DegradedAirspeedDoesNotSatisfyTransitionAccuracyRequirement) {
    windValid = false;
    pitotUpdate(micros());
    EXPECT_TRUE(pitotIsValidForAirspeed(false));
    EXPECT_FALSE(pitotIsValidForAirspeed(true));

    windValid = true;
    EXPECT_TRUE(airspeedValid());
    gpsSol.flags.validVelNE = false;
    pitotUpdate(micros());
    EXPECT_FALSE(pitotIsValidForAirspeed(false));
    EXPECT_FALSE(pitotIsValidForAirspeed(true));
}

TEST_F(VirtualPitotValidity, NotValidWhenHorizontalVelocityLost) {
    ASSERT_TRUE(airspeedValid());
    gpsSol.flags.validVelNE = false;
    EXPECT_FALSE(airspeedValid());
}

TEST_F(VirtualPitotValidity, NotValidWhenVerticalVelocityLost) {
    ASSERT_TRUE(airspeedValid());
    gpsSol.flags.validVelD = false;
    EXPECT_FALSE(airspeedValid());
}

TEST_F(VirtualPitotValidity, RecoversWhenVelocityReturns) {
    gpsSol.flags.validVelNE = false;
    ASSERT_FALSE(airspeedValid());
    gpsSol.flags.validVelNE = true;
    EXPECT_TRUE(airspeedValid());
}

TEST_F(VirtualPitotValidity, NormalAirframesKeepLongitudinalProjection) {
    // Tilt/pusher MC and FW profiles do not apply the tailsitter rotation.
    for (const auto platform : { MULTIROTOR, AIRPLANE }) {
        stateFlags = GPS_FIX | platform;
        setPhysicalVelocity(1200, 900, 600);
        EXPECT_FLOAT_EQ(sample(), 1200);
        setPhysicalVelocity(-1200, 900, 600);
        EXPECT_FLOAT_EQ(sample(), 1200);
        setPhysicalVelocity(0, 2000, 2000);
        EXPECT_FLOAT_EQ(sample(), 0);
    }
}

TEST_F(VirtualPitotValidity, TailsitterUsesPhysicalNoseNotMcForwardAxis) {
    setPhysicalVelocity(1600, 300, 190);
    ENABLE_STATE(TAILSITTER);
    imuUpdateTailSitter();
    fpVector3_t body = posControl.actualState.abs.vel;
    imuTransformVectorEarthToBody(&body);
    EXPECT_NEAR(fabsf(body.x), 190, 0.1f);
    EXPECT_NEAR(sample(), 1600, 0.1f);
}

TEST_F(VirtualPitotValidity, TailsitterRejectsLateralSpeedAsForwardSpeed) {
    setPhysicalVelocity(0, 1800, 1200);
    ENABLE_STATE(TAILSITTER);
    imuUpdateTailSitter();
    EXPECT_NEAR(sample(), 0, 0.1f);
}

TEST_F(VirtualPitotValidity, TailsitterProjectionSurvivesAttitudeAndWindChanges) {
    for (int angle = -180; angle < 180; angle += 30) {
        DISABLE_STATE(TAILSITTER);
        imuUpdateTailSitter();
        fpAxisAngle_t rotation = {{{ 0.6f, 0.0f, 0.8f }}, DEGREES_TO_RADIANS(angle)};
        axisAngleToQuaternion(&orientation, &rotation);
        wind = {{ -300, 420, -75 }};
        for (float speed : { -1400.0f, 0.0f, 1400.0f }) {
            setPhysicalVelocity(speed, 500, -250);
            const float fwSpeed = sample();
            EXPECT_NEAR(fwSpeed, fabsf(speed), 0.2f);
            ENABLE_STATE(TAILSITTER);
            imuUpdateTailSitter();
            EXPECT_NEAR(sample(), fwSpeed, 0.2f);
            DISABLE_STATE(TAILSITTER);
            imuUpdateTailSitter();
            EXPECT_NEAR(sample(), fwSpeed, 0.2f);
        }
    }
}

TEST_F(VirtualPitotValidity, UsesAppliedFrameBeforeAndAfterProfileFlagChanges) {
    setPhysicalVelocity(1500, 200, 80);
    EXPECT_NEAR(sample(), 1500, 0.1f);
    for (int repeat = 0; repeat < 10; repeat++) {
        ENABLE_STATE(TAILSITTER);
        EXPECT_NEAR(sample(), 1500, 0.2f); // profile changed, IMU has not run yet
        imuUpdateTailSitter();
        EXPECT_NEAR(sample(), 1500, 0.2f);
        imuUpdateTailSitter(); // repeated updates must not rotate twice
        EXPECT_NEAR(sample(), 1500, 0.2f);
        DISABLE_STATE(TAILSITTER);
        EXPECT_NEAR(sample(), 1500, 0.2f);
        imuUpdateTailSitter();
        EXPECT_NEAR(sample(), 1500, 0.2f);
    }
}

TEST_F(VirtualPitotValidity, CachedValueStaysInPhysicalFrameAcrossHotSwitch) {
    setPhysicalVelocity(1500, 100, 30);
    EXPECT_NEAR(sample(), 1500, 0.1f);
    ENABLE_STATE(TAILSITTER);
    imuUpdateTailSitter();
    fakeMillis += 20;
    pitotUpdate(micros());
    EXPECT_NEAR(getAirspeedEstimate(), 1500, 0.1f);
    EXPECT_NEAR(sample(), 1500, 0.1f);
    DISABLE_STATE(TAILSITTER);
    imuUpdateTailSitter();
    fakeMillis += 20;
    pitotUpdate(micros());
    EXPECT_NEAR(getAirspeedEstimate(), 1500, 0.1f);
    EXPECT_NEAR(sample(), 1500, 0.1f);
}

TEST_F(VirtualPitotValidity, BecomingTrustedDoesNotChangePhysicalAxis) {
    setPhysicalVelocity(1500, 100, 50);
    ENABLE_STATE(TAILSITTER);
    imuUpdateTailSitter();
    windValid = false;
    EXPECT_NEAR(sample(), 1500, 0.1f);
    EXPECT_FALSE(pitotIsValidForAirspeed(true));
    windValid = true;
    EXPECT_NEAR(sample(), 1500, 0.1f);
    EXPECT_TRUE(pitotIsValidForAirspeed(true));
    gpsSol.flags.validVelD = false;
    EXPECT_FALSE(airspeedValid());
    gpsSol.flags.validVelD = true;
    gpsSol.flags.validVelNE = false;
    EXPECT_FALSE(airspeedValid());
    gpsSol.flags.validVelNE = true;
    EXPECT_TRUE(airspeedValid());
    DISABLE_STATE(GPS_FIX);
    EXPECT_FALSE(airspeedValid());
}

TEST_F(VirtualPitotValidity, FirstTimerTransitionAndLaterTrustedTransitionUseSameNoseAxis) {
    setPhysicalVelocity(1500, 100, 50);
    ENABLE_STATE(TAILSITTER);
    imuUpdateTailSitter();
    windValid = false;
    sample();
    auto result = mixerTransitionEvaluateHotSwitch(MIXERAT_DIRECTION_TO_FW,
        1111, pitotIsValidForAirspeed(true), getAirspeedEstimate(), false, 0, 2500, 2500);
    EXPECT_FALSE(result.usedAirspeed);
    EXPECT_TRUE(result.readyForHotSwitch);

    windValid = true;
    mixerTransitionAirspeedProgressFilter_t filter = {};
    float acceptedProgress = 0;
    for (unsigned elapsed = 0; elapsed <= 600; elapsed += 100) {
        sample();
        result = mixerTransitionEvaluateHotSwitch(MIXERAT_DIRECTION_TO_FW,
            1111, pitotIsValidForAirspeed(true), getAirspeedEstimate(), false, 0, elapsed, 2500);
        ASSERT_TRUE(result.usedAirspeed);
        ASSERT_TRUE(result.readyForHotSwitch);
        acceptedProgress = mixerTransitionResolveHandoffProgress(true, result.usedAirspeed,
            acceptedProgress, result.progress, 1000 + elapsed, 300, 100, &filter);
        EXPECT_EQ(mixerTransitionAirspeedProgressEndpointConfirmed(&filter), elapsed >= 300);
    }
    EXPECT_FLOAT_EQ(acceptedProgress, 1.0f);
}

TEST_F(VirtualPitotValidity, RealLowForwardSpeedStillBlocksAirspeedTransition) {
    setPhysicalVelocity(800, 1700, 1500);
    ENABLE_STATE(TAILSITTER);
    imuUpdateTailSitter();
    sample();
    const auto result = mixerTransitionEvaluateHotSwitch(MIXERAT_DIRECTION_TO_FW,
        1111, pitotIsValidForAirspeed(true), getAirspeedEstimate(), false, 0, 10000, 2500);
    EXPECT_TRUE(result.usedAirspeed);
    EXPECT_FALSE(result.readyForHotSwitch);
    EXPECT_NEAR(result.progress, 800.0f / 1111, 0.001f);
}

TEST_F(VirtualPitotValidity, ExplicitTimerModeInBothDirectionsIgnoresAirspeed) {
    for (const auto direction : { MIXERAT_DIRECTION_TO_MC, MIXERAT_DIRECTION_TO_FW }) {
        if (direction == MIXERAT_DIRECTION_TO_FW) {
            ENABLE_STATE(TAILSITTER);
            imuUpdateTailSitter();
        }
        for (const unsigned elapsed : { 0U, 2499U, 2500U }) {
            sample();
            const auto result = mixerTransitionEvaluateHotSwitch(direction,
                0, pitotIsValidForAirspeed(true), getAirspeedEstimate(), false, 0, elapsed, 2500);
            EXPECT_FALSE(result.usedAirspeed);
            EXPECT_EQ(result.readyForHotSwitch, elapsed >= 2500);
        }
    }
}

TEST_F(VirtualPitotValidity, VirtualAirspeedCacheRefreshesAcrossClockWrap) {
    setPhysicalVelocity(1500, 200, 80);
    fakeMillis = UINT32_MAX - 50;
    pitotUpdate(micros());
    EXPECT_FLOAT_EQ(getAirspeedEstimate(), 1500);
    setPhysicalVelocity(1200, 200, 80);
    ENABLE_STATE(TAILSITTER);
    imuUpdateTailSitter();
    fakeMillis = 30;
    pitotUpdate(micros());
    EXPECT_FLOAT_EQ(getAirspeedEstimate(), 1500);
    fakeMillis = 60;
    pitotUpdate(micros());
    EXPECT_NEAR(getAirspeedEstimate(), 1200, 0.1f);
}
