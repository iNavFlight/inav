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
 * Timeout of the MSP pitot.
 *
 * Real sensors/pitotmeter.c and drivers/pitotmeter/pitotmeter_msp.c are linked.
 * Messages are fed through mspPitotmeterReceiveNewData(), time is simulated.
 */

#include <cmath>
#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"

extern "C" {
    #include "platform.h"

    #include "common/axis.h"
    #include "common/maths.h"
    #include "common/time.h"
    #include "config/parameter_group.h"
    #include "config/parameter_group_ids.h"
    #include "drivers/pitotmeter/pitotmeter.h"
    #include "drivers/pitotmeter/pitotmeter_msp.h"
    #include "fc/runtime_config.h"
    #include "flight/pid.h"
    #include "io/gps.h"
    #include "msp/msp_protocol_v2_sensor_msg.h"
    #include "sensors/barometer.h"
    #include "navigation/navigation.h"
    #define _Static_assert static_assert
    #include "navigation/navigation_private.h"
    #undef _Static_assert
    #include "sensors/pitotmeter.h"
    #include "sensors/sensors.h"

    gpsSolutionData_t gpsSol;
    uint8_t detectedSensors[SENSOR_INDEX_COUNT] = { 0 };
    uint8_t requestedSensors[SENSOR_INDEX_COUNT] = { 0 };
    uint32_t stateFlags = 0;
    uint32_t armingFlags = 0;
    baro_t baro;
    navigationPosControl_t posControl;
    pidProfile_t pidProfile_Instance;
    pidProfile_t *pidProfile_ProfileCurrent = &pidProfile_Instance;
    simulatorData_t simulatorData;

    static timeMs_t fakeMillis = 0;
    timeMs_t millis(void) { return fakeMillis; }
    timeUs_t micros(void) { return (timeUs_t)fakeMillis * 1000; }

    bool ms4525Detect(pitotDev_t *) { return false; }
    bool ms5525Detect(pitotDev_t *) { return false; }
    bool dlvrDetect(pitotDev_t *) { return false; }
    bool busIsBusy(const busDevice_t *, bool *error) { *error = false; return false; }   // the MSP pitot has no readStart, never reached
    float _logf(float x) { return logf(x); }
    bool feature(uint32_t) { return false; }
    void sensorsSet(uint32_t) {}
    void sensorsClear(uint32_t) {}
    float getEstimatedWindSpeed(int) { return 0.0f; }
    void imuTransformVectorEarthToBody(fpVector3_t *) {}
    float imuGetAirframeForwardSpeed(const fpVector3_t *v) { return fabsf(v->x); }
    bool isEstimatedWindSpeedValid(void) { return false; }
}

class MspPitotTimeout : public ::testing::Test {
protected:
    static void send(float pressurePa) {
        mspSensorAirspeedDataMessage_t msg = {};
        msg.timeMs = fakeMillis;
        msg.diffPressurePa = pressurePa;
        msg.temp = 2000;
        mspPitotmeterReceiveNewData((uint8_t *)&msg, sizeof(msg));
    }

    // Run the pitot task at 50 Hz, optionally with a 10 Hz sensor
    static void run(timeMs_t durationMs, bool sensorAlive, float pressurePa = 0.0f) {
        for (timeMs_t t = 0; t < durationMs; t += 20) {
            fakeMillis += 20;
            if (sensorAlive && t % 100 == 0) {
                send(pressurePa);
            }
            pitotUpdate(micros());
        }
    }

    void SetUp() override {
        fakeMillis += 100000;
        memset(&pitot, 0, sizeof(pitot));
        pitotmeterConfigMutable()->pitot_hardware = PITOT_MSP;
        pitotmeterConfigMutable()->pitot_scale = 1.0f;
        pitotmeterConfigMutable()->pitot_lpf_milli_hz = 0;
        ASSERT_TRUE(pitotInit());
        ASSERT_EQ(PITOT_MSP, detectedSensors[SENSOR_INDEX_PITOT]);
        pitotStartCalibration();
    }
};

TEST_F(MspPitotTimeout, NotHealthyWithoutAnyMessage) {
    run(5000, false);
    EXPECT_FALSE(pitotIsHealthy());
    EXPECT_FALSE(pitotIsValidForAirspeed(false));
}

TEST_F(MspPitotTimeout, StaysHealthyWhileMessagesArrive) {
    run(5000, true);
    ASSERT_TRUE(pitotIsCalibrationComplete());
    for (int i = 0; i < 100; i++) {
        run(100, true, 150.0f);
        ASSERT_TRUE(pitotIsHealthy());
        ASSERT_TRUE(pitotIsValidForAirspeed(false));
    }
    EXPECT_NEAR(1565.0f, getAirspeedEstimate(), 2.0f);
}

TEST_F(MspPitotTimeout, BecomesInvalidWhenMessagesStop) {
    run(5000, true);
    run(1000, true, 150.0f);
    ASSERT_TRUE(pitotIsValidForAirspeed(false));

    run(400, false);        // a short gap is tolerated
    EXPECT_TRUE(pitotIsValidForAirspeed(false));

    run(1000, false);
    EXPECT_FALSE(pitotIsHealthy());
    EXPECT_FALSE(pitotIsValidForAirspeed(false));
}

TEST_F(MspPitotTimeout, RecoversWhenMessagesResume) {
    run(5000, true);
    run(2000, false);
    ASSERT_FALSE(pitotIsHealthy());

    run(200, true, 150.0f);
    EXPECT_TRUE(pitotIsHealthy());
    EXPECT_TRUE(pitotIsValidForAirspeed(false));
}
