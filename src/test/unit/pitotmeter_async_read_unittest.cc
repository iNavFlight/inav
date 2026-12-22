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
 * Non-blocking read path of sensors/pitotmeter.c.
 *
 * Real sensors/pitotmeter.c is linked and driven through pitotUpdate() with a
 * fake pitot device that has readStart() and a fake bus. A sample is made of
 * one or more transfers: readStart() is called with firstStep for the first
 * one and again after each completed one, get() parses the data once the last
 * transfer is done, and a round that only waits for the bus is reported as a
 * retry with no new sample.
 */

#include <cstdint>
#include <cstring>
#include <cmath>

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

    static timeUs_t fakeMicros = 100000000;

    // Link surface of pitotmeter.c that this test never reaches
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
    float imuGetAirframeForwardSpeed(const fpVector3_t *) { return 0.0f; }
    bool isEstimatedWindSpeedValid(void) { return false; }

    timeMs_t millis(void) { return fakeMicros / 1000; }
    timeUs_t micros(void) { return fakeMicros; }

    // Fake bus: the transfer started by readStart() is busy for one poll, then completes or fails
    static busDevice_t fakeBusDevice;
    static bool fakeTransferPending;
    static bool fakeTransferFails;
    static int fakeBusyPolls;

    bool busIsBusy(const busDevice_t *dev, bool *error)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        *error = false;

        if (!fakeTransferPending) {
            return false;
        }
        if (fakeBusyPolls-- > 0) {
            return true;
        }

        fakeTransferPending = false;
        *error = fakeTransferFails;
        return false;
    }

    // Fake driver: a sample takes fakeStepsPerSample transfers, started one by one through readStart()
    static int fakeStepsPerSample;
    static bool fakeBusTaken;           // another device holds the bus, readStart() cannot start anything
    static bool fakeStartRefused;       // another device holds the bus, start() cannot trigger a measurement
    static bool fakeGetFails;           // get() rejects the sample (stale data, out of range)
    static int fakeStepsStarted;        // transfers started for the sample in progress
    static int startCalls;
    static int getCalls;
    static int readStartCalls;
    static bool lastFirstStep;

    static bool fakeStart(pitotDev_t *) { startCalls++; return !fakeStartRefused; }
    static bool fakeGet(pitotDev_t *) { getCalls++; return !fakeGetFails; }
    static void fakeCalculate(pitotDev_t *, float *pressure, float *temperature)
    {
        *pressure = 0.0f;
        *temperature = 293.15f;
    }

    static busReadStepResult_e fakeReadStart(pitotDev_t *, bool firstStep)
    {
        readStartCalls++;
        lastFirstStep = firstStep;

        if (fakeBusTaken) {
            return BUS_READ_STEP_BUSY;
        }
        if (firstStep) {
            fakeStepsStarted = 0;
        }
        fakeStepsStarted++;
        fakeTransferPending = true;
        fakeBusyPolls = 1;
        return (fakeStepsStarted < fakeStepsPerSample) ? BUS_READ_STEP_NEXT : BUS_READ_STEP_LAST;
    }

    void pitotResetNonBlockingRead(void);
}

#define SENSOR_DELAY_MS 10
#define RETRY_MS        (PITOT_READ_RETRY_US / 1000)
#define PERIOD_MS       (PITOT_UPDATE_PERIOD_US / 1000)

class PitotAsyncRead : public ::testing::Test {
protected:
    uint32_t period = PITOT_UPDATE_PERIOD_US;

    // One task run after the delay the previous run asked for, as the scheduler does it
    void step() { fakeMicros += period; period = pitotUpdate(micros()); }
    // One task run after an arbitrary time
    void tick(timeMs_t stepMs) { fakeMicros += stepMs * 1000; period = pitotUpdate(micros()); }
    void tickUs(timeUs_t stepUs) { fakeMicros += stepUs; period = pitotUpdate(micros()); }

    void SetUp() override {
        memset(&gpsSol, 0, sizeof(gpsSol));
        memset(&posControl, 0, sizeof(posControl));
        memset(&pidProfile_Instance, 0, sizeof(pidProfile_Instance));
        detectedSensors[SENSOR_INDEX_PITOT] = PITOT_MS4525;
        stateFlags = 0;
        armingFlags = 0;
        pitotmeterConfigMutable()->pitot_scale = 1.0f;
        pitotmeterConfigMutable()->pitot_lpf_milli_hz = 0;

        fakeTransferPending = false;
        fakeTransferFails = false;
        fakeBusyPolls = 0;
        fakeStepsPerSample = 2;
        fakeBusTaken = false;
        fakeStartRefused = false;
        fakeGetFails = false;
        fakeStepsStarted = 0;
        startCalls = 0;
        getCalls = 0;
        readStartCalls = 0;
        lastFirstStep = false;

        memset(&pitot, 0, sizeof(pitot));
        pitot.dev.busDev = &fakeBusDevice;
        pitot.dev.delay = SENSOR_DELAY_MS * 1000;
        pitot.dev.calibThreshold = 1.0f;
        pitot.dev.start = fakeStart;
        pitot.dev.readStart = fakeReadStart;
        pitot.dev.get = fakeGet;
        pitot.dev.calculate = fakeCalculate;
        pitotResetNonBlockingRead();
        pitotStartCalibration();
    }

    // Run until get() was called once more
    void finishSample() {
        const int getCallsBefore = getCalls;
        for (int i = 0; i < 50 && getCalls == getCallsBefore; i++) step();
        ASSERT_EQ(getCallsBefore + 1, getCalls);
    }
};

TEST_F(PitotAsyncRead, SampleIsParsedAfterTheLastTransferCompletes) {
    step();     // measurement triggered, the next run comes when the sensor delay is over
    EXPECT_EQ(1, startCalls);
    EXPECT_EQ(0, readStartCalls);
    EXPECT_EQ((uint32_t)SENSOR_DELAY_MS * 1000 + PITOT_SCHEDULE_SLACK_US, period);

    step();     // first transfer started
    const timeUs_t sampleStartUs = fakeMicros;
    EXPECT_EQ(1, readStartCalls);
    EXPECT_TRUE(lastFirstStep);
    EXPECT_EQ(0, getCalls);
    EXPECT_EQ(PITOT_READ_RETRY_US, period);

    step();     // on the bus: nothing else is started
    EXPECT_EQ(1, readStartCalls);
    EXPECT_EQ(PITOT_READ_RETRY_US, period);

    step();     // first transfer done, second one started
    EXPECT_EQ(2, readStartCalls);
    EXPECT_FALSE(lastFirstStep);
    EXPECT_EQ(0, getCalls);
    EXPECT_EQ(PITOT_READ_RETRY_US, period);

    step();     // on the bus
    EXPECT_EQ(0, getCalls);
    EXPECT_EQ(PITOT_READ_RETRY_US, period);

    step();     // last transfer done: parsed, healthy, next measurement triggered
    EXPECT_EQ(1, getCalls);
    EXPECT_EQ(2, startCalls);
    EXPECT_EQ(2, readStartCalls);
    EXPECT_EQ(millis(), pitot.lastSeenHealthyMs);

    // The next sample begins one regular period after this one, not a period after it ended
    EXPECT_EQ((uint32_t)(PERIOD_MS - 4 * RETRY_MS) * 1000, period);
    step();
    EXPECT_EQ(3, readStartCalls);
    EXPECT_TRUE(lastFirstStep);
    EXPECT_EQ((timeUs_t)PITOT_UPDATE_PERIOD_US, fakeMicros - sampleStartUs);
}

TEST_F(PitotAsyncRead, SingleTransferSampleIsParsedWhenItCompletes) {
    fakeStepsPerSample = 1;

    step();     // measurement triggered
    step();     // the only transfer started
    step();     // on the bus
    EXPECT_EQ(1, readStartCalls);
    EXPECT_EQ(0, getCalls);
    EXPECT_EQ(PITOT_READ_RETRY_US, period);

    step();     // done: parsed without another readStart()
    EXPECT_EQ(1, readStartCalls);
    EXPECT_EQ(1, getCalls);
    EXPECT_EQ((uint32_t)(PERIOD_MS - 2 * RETRY_MS) * 1000, period);
}

TEST_F(PitotAsyncRead, SensorDelayWinsOverTheRegularPeriod) {
    pitot.dev.delay = (PERIOD_MS + 5) * 1000;
    fakeStepsPerSample = 1;

    step();     // measurement triggered
    EXPECT_EQ(pitot.dev.delay + PITOT_SCHEDULE_SLACK_US, period);
    finishSample();
    EXPECT_EQ(pitot.dev.delay + PITOT_SCHEDULE_SLACK_US, period);    // a new trigger, the sensor needs longer than a period
}

TEST_F(PitotAsyncRead, RunStartedSlightlyEarlyStillFindsTheConversionOver) {
    step();     // measurement triggered
    tickUs(period - PITOT_SCHEDULE_SLACK_US);  // the scheduler started the run up to the slack early
    EXPECT_EQ(1, readStartCalls);
    EXPECT_TRUE(lastFirstStep);
}

TEST_F(PitotAsyncRead, RunStartedTooEarlyIsScheduledForTheRestOfTheDelay) {
    step();     // measurement triggered
    tickUs(period - PITOT_SCHEDULE_SLACK_US - 50);     // 50 us inside the sensor delay
    EXPECT_EQ(0, readStartCalls);
    EXPECT_EQ((uint32_t)50 + PITOT_SCHEDULE_SLACK_US, period);  // not a full retry period

    step();
    EXPECT_EQ(1, readStartCalls);
    EXPECT_TRUE(lastFirstStep);
}

TEST_F(PitotAsyncRead, FailedTransferDropsTheSampleAndTriggersANewMeasurement) {
    fakeTransferFails = true;

    step();     // measurement triggered
    const timeMs_t healthyBefore = pitot.lastSeenHealthyMs;
    step();     // first transfer started
    step();     // on the bus
    step();     // failed: nothing parsed, not healthy, the sensor gets a new trigger
    EXPECT_EQ(1, readStartCalls);
    EXPECT_EQ(0, getCalls);
    EXPECT_EQ(2, startCalls);
    EXPECT_EQ(healthyBefore, pitot.lastSeenHealthyMs);
    EXPECT_GT(period, PITOT_READ_RETRY_US);

    fakeTransferFails = false;
    step();     // next attempt begins with the first transfer again
    EXPECT_EQ(2, readStartCalls);
    EXPECT_TRUE(lastFirstStep);

    finishSample();
}

TEST_F(PitotAsyncRead, FailedIntermediateTransferDropsTheSample) {
    step();     // measurement triggered
    step();     // first transfer started
    fakeTransferFails = true;
    step();     // on the bus
    step();     // the first of the two transfers failed: no second transfer, nothing parsed, new trigger
    EXPECT_EQ(1, readStartCalls);
    EXPECT_EQ(0, getCalls);
    EXPECT_EQ(2, startCalls);

    fakeTransferFails = false;
    step();     // the sample starts over from the first transfer
    EXPECT_EQ(2, readStartCalls);
    EXPECT_TRUE(lastFirstStep);

    finishSample();
}

TEST_F(PitotAsyncRead, BusyBusIsRetriedWithoutStartingTheSample) {
    step();     // measurement triggered
    fakeBusTaken = true;

    step();     // readStart() could not start anything
    EXPECT_EQ(1, readStartCalls);
    EXPECT_TRUE(lastFirstStep);
    EXPECT_EQ(PITOT_READ_RETRY_US, period);

    step();     // tried again, still from the first step
    EXPECT_EQ(2, readStartCalls);
    EXPECT_TRUE(lastFirstStep);
    EXPECT_EQ(PITOT_READ_RETRY_US, period);

    fakeBusTaken = false;
    finishSample();
    EXPECT_EQ(4, readStartCalls);   // first and second transfer of the sample
}

TEST_F(PitotAsyncRead, BusyBusOnTheSecondTransferContinuesTheSample) {
    step();     // measurement triggered
    step();     // first transfer started
    step();     // on the bus
    fakeBusTaken = true;

    step();     // first transfer done, the second one cannot start
    EXPECT_EQ(2, readStartCalls);
    EXPECT_FALSE(lastFirstStep);
    EXPECT_EQ(PITOT_READ_RETRY_US, period);

    step();     // tried again as the second transfer, the first one is not repeated
    EXPECT_EQ(3, readStartCalls);
    EXPECT_FALSE(lastFirstStep);

    fakeBusTaken = false;
    step();     // second transfer started
    EXPECT_EQ(4, readStartCalls);
    EXPECT_FALSE(lastFirstStep);
    EXPECT_EQ(0, getCalls);

    finishSample();
    EXPECT_EQ(4, readStartCalls);
}

TEST_F(PitotAsyncRead, RefusedStartIsRetriedSoonAndTheDelayRunsFromTheAcceptedOne) {
    fakeStartRefused = true;

    step();     // bus taken, no measurement triggered
    EXPECT_EQ(1, startCalls);
    EXPECT_EQ(0, readStartCalls);
    EXPECT_EQ(PITOT_READ_RETRY_US, period);

    step();     // still taken
    EXPECT_EQ(2, startCalls);
    EXPECT_EQ(PITOT_READ_RETRY_US, period);

    fakeStartRefused = false;
    step();     // accepted
    EXPECT_EQ(3, startCalls);
    EXPECT_EQ((uint32_t)SENSOR_DELAY_MS * 1000 + PITOT_SCHEDULE_SLACK_US, period);

    tick(SENSOR_DELAY_MS - 1);  // woken early: the sensor is still converting, nothing read
    EXPECT_EQ(0, readStartCalls);
    EXPECT_EQ(PITOT_READ_RETRY_US + PITOT_SCHEDULE_SLACK_US, period);   // the rest of the delay

    step();     // delay over since the accepted start
    EXPECT_EQ(1, readStartCalls);
    EXPECT_TRUE(lastFirstStep);

    finishSample();
}

TEST_F(PitotAsyncRead, RefusedStartAfterASampleIsRetriedSoon) {
    step();     // measurement triggered
    fakeStartRefused = true;
    finishSample();     // parsed, the next trigger is refused
    EXPECT_EQ(millis(), pitot.lastSeenHealthyMs);
    EXPECT_EQ(2, startCalls);
    EXPECT_EQ(PITOT_READ_RETRY_US, period);

    fakeStartRefused = false;
    step();     // trigger accepted, nothing read yet
    EXPECT_EQ(3, startCalls);
    EXPECT_EQ(2, readStartCalls);
    EXPECT_GT(period, PITOT_READ_RETRY_US);

    step();     // the next sample begins
    EXPECT_EQ(3, readStartCalls);
    EXPECT_TRUE(lastFirstStep);
}

TEST_F(PitotAsyncRead, PersistentlyRefusedStartFallsBackToTheRegularPeriod) {
    fakeStartRefused = true;

    // About one regular period of fast retries, then the regular period
    int fastRetries = 0;
    for (int i = 0; i < 100; i++) {
        step();
        if (period != PITOT_READ_RETRY_US) {
            break;
        }
        fastRetries++;
    }
    EXPECT_EQ(PERIOD_MS / RETRY_MS - 1, fastRetries);
    EXPECT_EQ(PITOT_UPDATE_PERIOD_US, period);

    step();     // still refused, still the regular period
    EXPECT_EQ(PITOT_UPDATE_PERIOD_US, period);

    fakeStartRefused = false;
    step();     // accepted, but an accepted start does not prove the bus works: the count stays
    EXPECT_EQ((uint32_t)SENSOR_DELAY_MS * 1000 + PITOT_SCHEDULE_SLACK_US, period);
    fakeBusTaken = true;
    step();     // the first transfer is refused, still the regular period
    EXPECT_EQ(PITOT_UPDATE_PERIOD_US, period);

    fakeBusTaken = false;
    step();     // first transfer started
    step();     // on the bus
    fakeBusTaken = true;
    step();     // it completed and cleared the count: the refused second transfer is retried soon again
    EXPECT_EQ(PITOT_READ_RETRY_US, period);
}

TEST_F(PitotAsyncRead, FailedTransfersCountTowardsTheFallBack) {
    // A device that stalls or NACKs every transfer gets every start accepted, the failures alone have to count
    const int failuresForFallBack = PERIOD_MS / RETRY_MS;
    fakeTransferFails = true;
    for (int i = 0; i < 500 && startCalls < 1 + failuresForFallBack; i++) {
        step();     // every sample ends with a failed first transfer and a new trigger
    }
    ASSERT_EQ(1 + failuresForFallBack, startCalls);

    fakeTransferFails = false;
    fakeBusTaken = true;
    const int readStartsBefore = readStartCalls;
    for (int i = 0; i < 10 && readStartCalls == readStartsBefore; i++) {
        step();
    }
    EXPECT_EQ(PITOT_UPDATE_PERIOD_US, period);  // refused after a run of failures: no fast retries

    fakeBusTaken = false;
    finishSample();     // a completed transfer clears the count

    fakeBusTaken = true;
    const int readStartsAfter = readStartCalls;
    for (int i = 0; i < 10 && readStartCalls == readStartsAfter; i++) {
        step();
    }
    EXPECT_EQ(PITOT_READ_RETRY_US, period);     // fast retries again
}

TEST_F(PitotAsyncRead, PersistentlyBusyBusFallsBackToTheRegularPeriod) {
    step();     // measurement triggered
    fakeBusTaken = true;

    for (int i = 0; i < 100; i++) {
        step();
        if (period != PITOT_READ_RETRY_US) {
            break;
        }
    }
    EXPECT_EQ(PERIOD_MS / RETRY_MS, readStartCalls);
    EXPECT_EQ(PITOT_UPDATE_PERIOD_US, period);

    fakeBusTaken = false;
    finishSample();
}

TEST_F(PitotAsyncRead, RejectedSampleIsNotHealthyAndTriggersANewMeasurement) {
    step();     // measurement triggered
    const timeMs_t healthyBefore = pitot.lastSeenHealthyMs;
    fakeGetFails = true;

    finishSample();     // get() ran and rejected the sample
    EXPECT_EQ(healthyBefore, pitot.lastSeenHealthyMs);
    EXPECT_EQ(2, startCalls);

    fakeGetFails = false;
    step();     // the next sample begins only after the new trigger
    EXPECT_EQ(3, readStartCalls);
    EXPECT_TRUE(lastFirstStep);

    finishSample();
    EXPECT_EQ(millis(), pitot.lastSeenHealthyMs);
}
