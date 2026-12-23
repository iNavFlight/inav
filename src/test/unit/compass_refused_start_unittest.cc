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
 * compassUpdate() with a non-blocking (readStart) magnetometer driver, when the bus refuses to start a transfer.
 *
 * The real sensors/compass.c is linked and driven through compassUpdate() with a fake magDev. The bus is faked
 * at the busIsBusy() level: the test controls what the bus reports for the compass address (busy, error).
 * Healthy vectors are produced by running a good sample through compassUpdate(), not by poking mag.magADC.
 */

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
    #include "drivers/bus.h"
    #include "drivers/compass/compass.h"
    #include "fc/runtime_config.h"
    #include "flight/imu.h"
    #include "build/debug.h"
    #include "io/beeper.h"
    #include "sensors/boardalignment.h"
    #include "sensors/compass.h"
    #include "sensors/sensors.h"

    static timeUs_t nowUs = 1000000;
    uint32_t stateFlags = 0;
    uint32_t armingFlags = 0;
    uint32_t flightModeFlags = 0;
    uint8_t detectedSensors[SENSOR_INDEX_COUNT] = { 0 };

    // Controlled by the tests
    static bool busReportsBusy = false;     // value returned by busIsBusy()
    static bool busReportsError = false;    // *error reported by busIsBusy()

    bool busIsBusy(const busDevice_t *, bool *error)
    {
        if (error) {
            *error = busReportsError;
        }
        return busReportsBusy;
    }

    // Unrelated dependencies of compass.c
    uint8_t requestedSensors[SENSOR_INDEX_COUNT] = { 0 };
    fpQuaternion_t orientation;
    int32_t debug[DEBUG32_VALUE_COUNT] = {};
    uint8_t debugMode = 0;
    timeMs_t millis(void) { return nowUs / 1000; }
    void sensorsSet(uint32_t) {}
    void sensorsClear(uint32_t) {}
    void saveConfigAndNotify(void) {}
    void beeper(beeperMode_e) {}
    void ledToggle(void) {}
    void applySensorAlignment(float *, float *, uint8_t) {}
    void applyBoardAlignment(float *) {}
    void applyTailSitterAlignment(fpVector3_t *) {}
}

// Fake driver
static busDevice_t fakeBus;
static busReadStepResult_e nextStartResult = BUS_READ_STEP_BUSY;
static int readStartCalls = 0;
static int readCalls = 0;
static bool readOk = true;
static int16_t nextRaw[3] = { 100, 200, 300 };

static busReadStepResult_e fakeReadStart(magDev_t *, bool)
{
    readStartCalls++;
    return nextStartResult;
}

static bool fakeRead(magDev_t *dev)
{
    readCalls++;
    for (int i = 0; i < 3; i++) {
        dev->magADCRaw[i] = nextRaw[i];
    }
    return readOk;
}


// At namespace scope: gtest takes them by reference, a static constexpr class member would need a definition in C++11
static const uint32_t RETRY_US = 1000;      // COMPASS_READ_RETRY_US
static const uint32_t PERIOD_US = 100000;   // COMPASS_UPDATE_PERIOD_US

class CompassRefusedStart : public ::testing::Test {
protected:
    uint32_t update() { nowUs += 1000; return compassUpdate(nowUs); }

    // One complete, successful single-transfer sample: accepted start, transfer completes, read() parses
    void goodSample(int16_t x, int16_t y, int16_t z)
    {
        nextRaw[0] = x; nextRaw[1] = y; nextRaw[2] = z;
        busReportsBusy = false; busReportsError = false;
        nextStartResult = BUS_READ_STEP_LAST;
        ASSERT_EQ(RETRY_US, update());      // start accepted, transfer pending
        ASSERT_EQ(PERIOD_US, update());     // transfer complete, sample parsed
    }

    void SetUp() override
    {
        stateFlags = 0;
        armingFlags = 0;
        compassConfigMutable()->magZero.raw[X] = compassConfigMutable()->magZero.raw[Y] = compassConfigMutable()->magZero.raw[Z] = 0;
        compassConfigMutable()->magGain[X] = compassConfigMutable()->magGain[Y] = compassConfigMutable()->magGain[Z] = 1024;
        compassConfigMutable()->rollDeciDegrees = compassConfigMutable()->pitchDeciDegrees = compassConfigMutable()->yawDeciDegrees = 0;

        memset(&mag, 0, sizeof(mag));
        memset(&fakeBus, 0, sizeof(fakeBus));
        mag.dev.busDev = &fakeBus;
        mag.dev.readStart = fakeReadStart;
        mag.dev.read = fakeRead;

        busReportsBusy = false;
        busReportsError = false;
        readStartCalls = 0;
        readCalls = 0;
        readOk = true;
        nextStartResult = BUS_READ_STEP_BUSY;
    }

    void TearDown() override
    {
        // compassUpdate() keeps static state: leave it idle for the next case. A sample ends with the regular
        // period delay, whatever state the machine was in (pending last transfer, pending intermediate one, idle).
        busReportsBusy = false;
        busReportsError = false;
        nextStartResult = BUS_READ_STEP_LAST;
        bool idle = false;
        for (int i = 0; i < 8 && !idle; i++) {
            idle = (update() == PERIOD_US);
        }
        ASSERT_TRUE(idle) << "state machine did not return to idle";
    }
};

static void expectVector(int32_t x, int32_t y, int32_t z)
{
    EXPECT_EQ(x, mag.magADC[X]);
    EXPECT_EQ(y, mag.magADC[Y]);
    EXPECT_EQ(z, mag.magADC[Z]);
}

// Normal sample: two transfers, the intermediate one is waited for without asking the driver again
TEST_F(CompassRefusedStart, TwoStepSampleDelivers)
{
    nextRaw[0] = 11; nextRaw[1] = 22; nextRaw[2] = 33;
    nextStartResult = BUS_READ_STEP_NEXT;
    EXPECT_EQ(RETRY_US, update());
    EXPECT_EQ(1, readStartCalls);

    busReportsBusy = true;                      // intermediate transfer still on the bus
    EXPECT_EQ(RETRY_US, update());
    EXPECT_EQ(1, readStartCalls);
    EXPECT_EQ(0, readCalls);
    EXPECT_FALSE(compassIsHealthy());

    busReportsBusy = false;
    nextStartResult = BUS_READ_STEP_LAST;
    EXPECT_EQ(RETRY_US, update());              // second step started
    EXPECT_EQ(2, readStartCalls);
    EXPECT_EQ(0, readCalls);

    EXPECT_EQ(PERIOD_US, update());             // done, parsed
    EXPECT_EQ(1, readCalls);
    EXPECT_TRUE(compassIsHealthy());
    expectVector(11, 22, 33);
}

// A transfer that fails while pending zeroes the vector and waits for the regular period
TEST_F(CompassRefusedStart, TransferErrorWhilePendingZeroesVector)
{
    goodSample(100, 200, 300);
    ASSERT_TRUE(compassIsHealthy());

    nextStartResult = BUS_READ_STEP_LAST;
    ASSERT_EQ(RETRY_US, update());              // new transfer started
    busReportsBusy = false;
    busReportsError = true;                     // it failed
    EXPECT_EQ(PERIOD_US, update());
    EXPECT_FALSE(compassIsHealthy());
    expectVector(0, 0, 0);
    EXPECT_EQ(1, readCalls);                    // read() was not run for the failed transfer
}

// Case 1: the first step is refused and the bus recorded a failure for the compass: it must not stay healthy
TEST_F(CompassRefusedStart, RefusedStartWithRecordedFailureMakesCompassUnhealthy)
{
    goodSample(100, 200, 300);
    ASSERT_TRUE(compassIsHealthy());
    const int readsBefore = readCalls;

    nextStartResult = BUS_READ_STEP_BUSY;
    busReportsBusy = false;
    busReportsError = true;
    EXPECT_EQ(RETRY_US, update());
    EXPECT_FALSE(compassIsHealthy());
    expectVector(0, 0, 0);
    EXPECT_EQ(readsBefore, readCalls);
}

// Case 2: the first step is refused by plain contention: previous vector is kept, a later start delivers a new sample
TEST_F(CompassRefusedStart, RefusedStartByContentionKeepsVectorAndRetries)
{
    goodSample(100, 200, 300);

    nextStartResult = BUS_READ_STEP_BUSY;
    busReportsBusy = false;
    busReportsError = false;
    EXPECT_EQ(RETRY_US, update());
    EXPECT_TRUE(compassIsHealthy());
    expectVector(100, 200, 300);

    EXPECT_EQ(RETRY_US, update());              // still refused
    expectVector(100, 200, 300);

    goodSample(400, 500, 600);
    EXPECT_TRUE(compassIsHealthy());
    expectVector(400, 500, 600);
}

// Case 3: failed transfer, then the next sample's first step is refused while the stale error is still reported
TEST_F(CompassRefusedStart, StaleErrorWithRefusedStartStaysUnhealthyUntilGoodTransfer)
{
    goodSample(100, 200, 300);

    nextStartResult = BUS_READ_STEP_LAST;
    ASSERT_EQ(RETRY_US, update());
    busReportsError = true;
    ASSERT_EQ(PERIOD_US, update());             // transfer failed
    ASSERT_FALSE(compassIsHealthy());

    nextStartResult = BUS_READ_STEP_BUSY;       // next sample: refused, error of the previous transfer still reported
    busReportsBusy = false;
    busReportsError = true;
    EXPECT_EQ(RETRY_US, update());
    EXPECT_FALSE(compassIsHealthy());
    EXPECT_EQ(RETRY_US, update());
    EXPECT_FALSE(compassIsHealthy());

    goodSample(700, 800, 900);                  // bus is back
    EXPECT_TRUE(compassIsHealthy());
    expectVector(700, 800, 900);
}
