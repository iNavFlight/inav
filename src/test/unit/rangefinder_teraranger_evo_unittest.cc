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
 * TeraRanger Evo measurement cycle (drivers/rangefinder/rangefinder_teraranger_evo.c), the real driver on a fake bus.
 * update() starts one non-blocking transfer per call: a regular update starts the read, a short call parses the frame
 * and starts the trigger, the next short call ends the cycle without starting anything, so the next read follows the
 * trigger by a whole task period. A bus error is reported as a hardware failure. A refused start is retried on short
 * calls; a failure the bus shows again is reported once per regular period, not on every retry.
 */

#include <cstdint>
#include <cstring>
#include <vector>

#include "gtest/gtest.h"

extern "C" {
    #include "platform.h"

    #include "common/crc.h"
    #include "common/time.h"
    #include "drivers/bus.h"
    #include "drivers/rangefinder/rangefinder.h"
    #include "drivers/rangefinder/rangefinder_teraranger_evo.h"
}

#define REG_TRIGGER_READING     0x00
#define REG_WHO_AM_I            0x01
#define WHO_AM_I_ANSWER         0xA1
#define FRAME_SIZE              3

#define START_RETRIES           RANGEFINDER_TERA_EVO_START_RETRIES
#define FEW_CALLS               (START_RETRIES - 1)     // fewer refused starts than the driver's bound
#define MANY_CALLS              100     // far more refused starts than the driver's bound
#define HELD_PERIODS            6
#define BUSY_POLLS              4
#define RUN_PERIOD_MAX_CALLS    100
#define DRAIN_MAX_CALLS         10
#define TEARDOWN_CYCLES         3
#define UNPLUGGED_PERIODS       4

struct transfer_t {
    bool write;
    uint8_t reg;
    uint8_t value;      // written byte, or the length of a read

    bool operator==(const transfer_t &other) const {
        return write == other.write && reg == other.reg && value == other.value;
    }
};

static const transfer_t triggerTransfer = {true, REG_TRIGGER_READING, 0x00};
static const transfer_t readTransfer = {false, REG_TRIGGER_READING, FRAME_SIZE};

static busDevice_t fakeBusDevice;
static uint8_t sensorFrame[FRAME_SIZE];     // frame served to reads
static std::vector<transfer_t> started;     // accepted non-blocking transfers
static int refusedStartCalls;               // start calls refused because the bus is taken
static int blockingCalls;
static int blockingTriggers;
static bool fakeBusTaken;                   // another device holds the bus: start calls are refused
static int fakeBusyPolls;                   // busIsBusy() reports the transfer on the bus this many more times
static bool fakeTransferPending;
static bool fakeTransferFails;              // the pending transfer ends with a bus error
static bool fakeRecordedFailure;            // outcome the bus driver holds for this device: its last transfer, or a held bus
static uint8_t *fakeReadBuffer;
static uint8_t fakeReadLength;
static uint32_t fakeMillis;

extern "C" {
    uint32_t millis(void) { return fakeMillis; }
    void delay(timeMs_t ms) { fakeMillis += ms; }

    busDevice_t *busDeviceInit(busType_e bus, devHardwareType_e hw, uint8_t tag, resourceOwner_e owner)
    {
        EXPECT_EQ(BUSTYPE_I2C, bus);
        EXPECT_EQ(DEVHW_TERARANGER_EVO_I2C, hw);
        EXPECT_EQ(0, tag);
        EXPECT_EQ(OWNER_RANGEFINDER, owner);
        return &fakeBusDevice;
    }

    void busDeviceDeInit(busDevice_t *) {}

    bool busRead(const busDevice_t *, uint8_t reg, uint8_t *data)
    {
        blockingCalls++;
        *data = (reg == REG_WHO_AM_I) ? WHO_AM_I_ANSWER : 0;
        return true;
    }

    bool busReadBuf(const busDevice_t *, uint8_t, uint8_t *data, uint8_t length)
    {
        blockingCalls++;
        memcpy(data, sensorFrame, length < FRAME_SIZE ? length : FRAME_SIZE);
        return true;
    }

    bool busWrite(const busDevice_t *, uint8_t reg, uint8_t)
    {
        blockingCalls++;
        if (reg == REG_TRIGGER_READING) {
            blockingTriggers++;
        }
        return true;
    }

    bool busWriteStart(const busDevice_t *dev, uint8_t reg, uint8_t data)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        EXPECT_FALSE(fakeTransferPending);      // one outstanding transfer per device
        if (fakeBusTaken) {
            refusedStartCalls++;
            return false;
        }
        started.push_back({true, reg, data});
        fakeTransferPending = true;
        fakeReadBuffer = NULL;
        return true;
    }

    bool busReadBufStart(const busDevice_t *dev, uint8_t reg, uint8_t *data, uint8_t length)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        EXPECT_FALSE(fakeTransferPending);
        if (fakeBusTaken) {
            refusedStartCalls++;
            return false;
        }
        started.push_back({false, reg, length});
        fakeTransferPending = true;
        fakeReadBuffer = data;
        fakeReadLength = length;
        return true;
    }

    bool busIsBusy(const busDevice_t *dev, bool *error)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        *error = false;
        if (!fakeTransferPending) {
            // Nothing of this device on the bus: the recorded outcome, as the I2C drivers report it
            *error = fakeRecordedFailure;
            return false;
        }
        if (fakeBusyPolls > 0) {
            fakeBusyPolls--;
            return true;
        }
        fakeTransferPending = false;
        fakeRecordedFailure = fakeTransferFails;
        if (fakeTransferFails) {
            fakeTransferFails = false;
            *error = true;
        } else if (fakeReadBuffer) {
            memcpy(fakeReadBuffer, sensorFrame, fakeReadLength < FRAME_SIZE ? fakeReadLength : FRAME_SIZE);
        }
        return false;
    }
}

class TeraRangerEvoAsync : public ::testing::Test {
protected:
    rangefinderDev_t dev;
    int initBlockingCalls;

    void SetUp() override {
        setRangeMm(1234);

        started.clear();
        refusedStartCalls = 0;
        blockingCalls = 0;
        blockingTriggers = 0;
        fakeBusTaken = false;
        fakeBusyPolls = 0;
        fakeTransferPending = false;
        fakeTransferFails = false;
        fakeRecordedFailure = false;
        fakeMillis = 1000;

        memset(&dev, 0, sizeof(dev));
        ASSERT_TRUE(teraRangerDetect(&dev));
        dev.init(&dev);
        initBlockingCalls = blockingCalls;
        EXPECT_EQ(1, blockingTriggers);         // the reading the first update fetches
        EXPECT_TRUE(started.empty());           // detection and init stay on the blocking calls

        // The driver state is static: bring it back to "a reading is triggered, nothing delivered"
        drainCycle();
        dev.read(&dev);
        started.clear();
    }

    void TearDown() override {
        // Leave the driver between two cycles with no failure pending
        fakeBusTaken = false;
        fakeBusyPolls = 0;
        fakeTransferFails = false;
        fakeRecordedFailure = false;
        for (int i = 0; i < TEARDOWN_CYCLES; i++) {
            drainCycle();
        }
    }

    void drainCycle() {
        for (int i = 0; i < DRAIN_MAX_CALLS; i++) {
            dev.update(&dev);
            if (!dev.updatePending) {
                break;
            }
        }
    }

    void setRangeMm(uint16_t mm) {
        sensorFrame[0] = mm >> 8;
        sensorFrame[1] = mm & 0xFF;
        sensorFrame[2] = crc8_update(0, sensorFrame, 2);
    }

    // One regular task period: runs update() until the driver no longer asks for a quick call
    void runPeriod() {
        for (int i = 0; i < RUN_PERIOD_MAX_CALLS; i++) {
            dev.update(&dev);
            if (!dev.updatePending) {
                return;
            }
        }
        FAIL() << "the driver never returned to the regular period";
    }

    // Regular update starts the read, the short call parses it and starts the trigger, which is left on the bus
    void startTrigger() {
        started.clear();
        dev.update(&dev);
        dev.update(&dev);
        ASSERT_EQ(2u, started.size());
        ASSERT_TRUE(triggerTransfer == started[1]);
        EXPECT_TRUE(dev.updatePending);
    }

    // The next update finds its transfer failed and reports it
    void failNextTransfer() {
        fakeTransferFails = true;
        dev.update(&dev);
        EXPECT_FALSE(dev.updatePending);        // the next try waits for the regular period
        EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }

    void failRead() {
        started.clear();
        dev.update(&dev);
        ASSERT_EQ(1u, started.size());
        ASSERT_TRUE(readTransfer == started[0]);
        failNextTransfer();
    }

    // Calls that find the start refused: the driver wants another short call, and there is nothing to deliver
    void refusedCalls(int count) {
        for (int i = 0; i < count; i++) {
            dev.update(&dev);
            EXPECT_TRUE(dev.updatePending) << "call " << i;
            EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev)) << "call " << i;
        }
    }

    // The call that gives up on the short retries: a failure is handed out and the regular period takes over
    void expectGiveUpWithFailure() {
        dev.update(&dev);
        EXPECT_FALSE(dev.updatePending);
        EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));
    }

    // Regular periods against a start that stays refused while the bus shows a failure: the retries on the short calls,
    // then the failure again, and nothing gets through
    void refusedPeriods(int periods) {
        const size_t startedBefore = started.size();
        for (int period = 0; period < periods; period++) {
            SCOPED_TRACE(period);
            refusedStartCalls = 0;
            refusedCalls(START_RETRIES);
            EXPECT_EQ(START_RETRIES, refusedStartCalls);
            expectGiveUpWithFailure();
            EXPECT_EQ(startedBefore, started.size());
        }
    }

    // Brings the bus back and checks the cycle recovers: trigger first, then a good reading
    void expectRecovery() {
        fakeBusTaken = false;
        fakeRecordedFailure = false;
        started.clear();
        runPeriod();
        ASSERT_EQ(1u, started.size());
        EXPECT_TRUE(triggerTransfer == started[0]);
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

        setRangeMm(2000);
        runPeriod();
        ASSERT_EQ(3u, started.size());
        EXPECT_TRUE(readTransfer == started[1]);
        EXPECT_EQ(200, dev.read(&dev));
    }
};

TEST_F(TeraRangerEvoAsync, FullCycleOneTransferPerUpdate)
{
    dev.update(&dev);                           // regular update: the read goes out
    ASSERT_EQ(1u, started.size());
    EXPECT_TRUE(readTransfer == started[0]);
    EXPECT_TRUE(dev.updatePending);
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    dev.update(&dev);                           // short update: the frame is in, the next reading is triggered
    ASSERT_EQ(2u, started.size());
    EXPECT_TRUE(triggerTransfer == started[1]);
    EXPECT_TRUE(dev.updatePending);
    EXPECT_EQ(123, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    drainCycle();                               // the trigger leaves the bus

    setRangeMm(2000);
    runPeriod();
    ASSERT_EQ(4u, started.size());
    EXPECT_TRUE(readTransfer == started[2]);
    EXPECT_TRUE(triggerTransfer == started[3]);
    EXPECT_EQ(200, dev.read(&dev));
    EXPECT_EQ(initBlockingCalls, blockingCalls);
}

TEST_F(TeraRangerEvoAsync, NothingIsStartedWhileATransferIsOnTheBus)
{
    dev.update(&dev);
    ASSERT_EQ(1u, started.size());

    fakeBusyPolls = BUSY_POLLS;
    for (int i = 0; i < BUSY_POLLS; i++) {
        dev.update(&dev);
        EXPECT_EQ(1u, started.size());
        EXPECT_TRUE(dev.updatePending);
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }

    dev.update(&dev);
    EXPECT_EQ(2u, started.size());
    EXPECT_EQ(123, dev.read(&dev));
}

// The call that sees the trigger complete starts nothing, however long the trigger stayed on the bus: the sensor needs
// about 500us after the trigger before its reading can be read, and only the next regular update reads
TEST_F(TeraRangerEvoAsync, ReadIsNotStartedByTheCallThatSeesTheTriggerComplete)
{
    const int busyPollsCases[] = {0, BUSY_POLLS};

    for (int busyPolls : busyPollsCases) {
        SCOPED_TRACE(busyPolls);
        startTrigger();

        fakeBusyPolls = busyPolls;
        for (int i = 0; i < busyPolls; i++) {
            dev.update(&dev);
            EXPECT_EQ(2u, started.size());
            EXPECT_TRUE(dev.updatePending);
        }

        dev.update(&dev);                       // sees the trigger complete
        EXPECT_EQ(2u, started.size());
        EXPECT_FALSE(dev.updatePending);

        dev.update(&dev);                       // the next regular update
        ASSERT_EQ(3u, started.size());
        EXPECT_TRUE(readTransfer == started[2]);

        drainCycle();                           // back to the start of a cycle
    }
}

TEST_F(TeraRangerEvoAsync, RefusedStartIsRetriedWithTheSameStep)
{
    fakeBusTaken = true;
    refusedCalls(MANY_CALLS);                   // contention alone never turns into a failure
    EXPECT_TRUE(started.empty());

    fakeBusTaken = false;
    dev.update(&dev);
    ASSERT_EQ(1u, started.size());
    EXPECT_TRUE(readTransfer == started[0]);

    // The same goes for the trigger; the frame that came in is delivered once all the same
    fakeBusTaken = true;
    dev.update(&dev);
    EXPECT_EQ(1u, started.size());
    EXPECT_TRUE(dev.updatePending);
    EXPECT_EQ(123, dev.read(&dev));
    refusedCalls(MANY_CALLS);
    EXPECT_EQ(1u, started.size());

    fakeBusTaken = false;
    dev.update(&dev);
    ASSERT_EQ(2u, started.size());
    EXPECT_TRUE(triggerTransfer == started[1]);
    EXPECT_TRUE(dev.updatePending);
    dev.update(&dev);
    EXPECT_FALSE(dev.updatePending);
}

TEST_F(TeraRangerEvoAsync, FailedReadReportsHardwareFailureAndTriggersAgain)
{
    failRead();
    EXPECT_EQ(1u, started.size());

    runPeriod();                                // a new reading is asked for, nothing is read yet
    ASSERT_EQ(2u, started.size());
    EXPECT_TRUE(triggerTransfer == started[1]);
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    setRangeMm(2000);
    runPeriod();
    ASSERT_EQ(4u, started.size());
    EXPECT_TRUE(readTransfer == started[2]);
    EXPECT_EQ(200, dev.read(&dev));
}

// A trigger the sensor did not take leaves the previous reading in it: the driver must not read that as a new sample
TEST_F(TeraRangerEvoAsync, FailedTriggerDoesNotDeliverTheOldReading)
{
    startTrigger();
    EXPECT_EQ(123, dev.read(&dev));

    failNextTransfer();
    EXPECT_EQ(2u, started.size());

    runPeriod();                                // the trigger again, no read
    ASSERT_EQ(3u, started.size());
    EXPECT_TRUE(triggerTransfer == started[2]);
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    setRangeMm(2000);
    runPeriod();
    ASSERT_EQ(5u, started.size());
    EXPECT_TRUE(readTransfer == started[3]);
    EXPECT_EQ(200, dev.read(&dev));
}

// A held bus refuses every start with nothing of ours on it. The bus driver gives up on it after its own timeout and
// records the failure for the device; the driver has to pick that up, or it would report "no new data" for ever.
TEST_F(TeraRangerEvoAsync, HeldBusIsReportedAsHardwareFailure)
{
    dev.update(&dev);                           // read
    fakeBusTaken = true;                        // the bus gets stuck before the trigger
    dev.update(&dev);                           // parse, trigger refused
    EXPECT_EQ(1u, started.size());
    EXPECT_EQ(123, dev.read(&dev));
    refusedCalls(FEW_CALLS - 1);                // still looks like contention, one refused start short of the bound

    fakeRecordedFailure = true;                 // the bus driver reinitialised the peripheral and gave up
    expectGiveUpWithFailure();                  // a failure not handed out yet is reported at once, not at the bound

    expectRecovery();
}

// The failure a held bus keeps showing is handed out once per regular period: short retries, then the report
TEST_F(TeraRangerEvoAsync, HeldBusReportsOneFailurePerPeriod)
{
    dev.update(&dev);                           // read
    fakeBusTaken = true;
    dev.update(&dev);                           // parse, trigger refused
    EXPECT_EQ(123, dev.read(&dev));
    fakeRecordedFailure = true;                 // the last transfer was fine, now the bus driver records the held bus

    expectGiveUpWithFailure();                  // first sight of the failure
    refusedPeriods(HELD_PERIODS);

    expectRecovery();
}

// After a reported failure the trigger start is refused by plain contention while the bus still shows that failure.
// Not a new failure: retried on the short calls until the start is accepted, with no second report.
TEST_F(TeraRangerEvoAsync, StaleFailureIsNotReportedAgainWhileTheTriggerIsRetried)
{
    failRead();
    ASSERT_TRUE(fakeRecordedFailure);           // the bus still shows it

    fakeBusTaken = true;                        // another device has the bus when the trigger is due
    refusedCalls(FEW_CALLS);
    EXPECT_EQ(1u, started.size());

    fakeBusTaken = false;                       // the bus is free: the trigger goes out and completes
    dev.update(&dev);
    ASSERT_EQ(2u, started.size());
    EXPECT_TRUE(triggerTransfer == started[1]);
    EXPECT_TRUE(dev.updatePending);
    dev.update(&dev);
    EXPECT_FALSE(dev.updatePending);
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    setRangeMm(2000);
    runPeriod();
    ASSERT_EQ(4u, started.size());
    EXPECT_TRUE(readTransfer == started[2]);
    EXPECT_EQ(200, dev.read(&dev));
}

// A start that stays refused while the bus shows the failure is retried on the short calls, then the failure is
// reported again and the bus is left alone until the next regular period
TEST_F(TeraRangerEvoAsync, RefusedStartAfterAFailureRetriesThenReportsAgain)
{
    failRead();
    ASSERT_TRUE(fakeRecordedFailure);

    fakeBusTaken = true;
    refusedPeriods(HELD_PERIODS);

    expectRecovery();
}

// Contention with no failure recorded is not a reason to give up: it is retried on the short calls without a bound
TEST_F(TeraRangerEvoAsync, PlainContentionIsRetriedWithoutABound)
{
    ASSERT_FALSE(fakeRecordedFailure);
    fakeBusTaken = true;
    refusedCalls(MANY_CALLS);
    EXPECT_TRUE(started.empty());

    fakeBusTaken = false;
    dev.update(&dev);
    ASSERT_EQ(1u, started.size());
    EXPECT_TRUE(readTransfer == started[0]);
}

// A completed transfer clears the "already reported" memory: a held-bus failure that shows through a refused start
// afterwards is a new failure, reported at once and not only after the short retries
TEST_F(TeraRangerEvoAsync, HeldBusFailureAfterAGoodCycleIsReportedAtOnce)
{
    failRead();

    runPeriod();                                // trigger
    setRangeMm(2000);
    runPeriod();                                // a good cycle
    EXPECT_EQ(200, dev.read(&dev));

    fakeBusTaken = true;
    fakeRecordedFailure = true;
    dev.update(&dev);                           // the read is refused
    EXPECT_TRUE(dev.updatePending);
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    expectGiveUpWithFailure();

    expectRecovery();
}

// A refused start for which the bus shows no failure clears the memory as well: a failure that shows up while the
// bus stays taken is new, reported at once
TEST_F(TeraRangerEvoAsync, RefusedStartWithoutErrorClearsTheReportedFailure)
{
    failRead();
    fakeRecordedFailure = false;                // the bus no longer shows it

    fakeBusTaken = true;
    refusedCalls(FEW_CALLS);

    fakeRecordedFailure = true;                 // the bus driver gives up on the held bus
    expectGiveUpWithFailure();
}

// Sensor gone for good: its transfers keep failing and the bus keeps showing the failure. A failed trigger is reported
// every period, however recently the failure was reported before, and no read follows a trigger that did not go out.
TEST_F(TeraRangerEvoAsync, UnpluggedSensorIsReportedEveryPeriodAndNeverRead)
{
    failRead();
    ASSERT_TRUE(fakeRecordedFailure);
    started.clear();

    for (int period = 0; period < UNPLUGGED_PERIODS; period++) {
        SCOPED_TRACE(period);
        dev.update(&dev);                       // the trigger goes out ...
        ASSERT_EQ(1u, started.size());
        EXPECT_TRUE(triggerTransfer == started.back());
        EXPECT_TRUE(dev.updatePending);
        failNextTransfer();                     // ... and fails
        started.clear();
    }

    fakeRecordedFailure = false;                // the sensor is back
    runPeriod();                                // trigger, no read
    ASSERT_EQ(1u, started.size());
    EXPECT_TRUE(triggerTransfer == started[0]);
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    setRangeMm(2000);
    runPeriod();
    ASSERT_EQ(3u, started.size());
    EXPECT_TRUE(readTransfer == started[1]);
    EXPECT_EQ(200, dev.read(&dev));
}

TEST_F(TeraRangerEvoAsync, FrameWithBadCrcIsDropped)
{
    sensorFrame[2] ^= 0xFF;
    runPeriod();
    ASSERT_EQ(2u, started.size());
    EXPECT_TRUE(triggerTransfer == started[1]); // the next reading is asked for all the same
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    setRangeMm(2000);
    runPeriod();
    EXPECT_EQ(200, dev.read(&dev));
}

TEST_F(TeraRangerEvoAsync, TooCloseAndTooFarAreOutOfRange)
{
    setRangeMm(0x0000);
    runPeriod();
    EXPECT_EQ(RANGEFINDER_OUT_OF_RANGE, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    setRangeMm(0xFFFF);
    runPeriod();
    EXPECT_EQ(RANGEFINDER_OUT_OF_RANGE, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
}
