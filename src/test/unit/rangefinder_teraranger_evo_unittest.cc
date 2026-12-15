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
 * Non-blocking TeraRanger Evo measurement cycle (drivers/rangefinder/rangefinder_teraranger_evo.c).
 *
 * The real driver is linked against a fake bus. Detection and initialisation
 * may block; update() must issue one non-blocking transfer per call. A regular
 * update starts the read of the reading triggered one period ago and asks for
 * a short call; that call parses the frame and starts the trigger of the next
 * reading, which is picked up by the next regular update. Every reading is
 * handed out once. A bus error reports a hardware failure and the cycle starts
 * over with a trigger. A refused start is retried, but the driver asks the bus
 * about it: a bus that stays refused ends as a hardware failure once the bus
 * driver records one.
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
        for (int i = 0; i < 3; i++) {
            drainCycle();
        }
    }

    void drainCycle() {
        for (int i = 0; i < 10; i++) {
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
        fakeMillis += RANGEFINDER_TERA_EVO_TASK_PERIOD_MS;
        for (int i = 0; i < 100; i++) {
            dev.update(&dev);
            if (!dev.updatePending) {
                return;
            }
        }
        FAIL() << "the driver never returned to the regular period";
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
    EXPECT_FALSE(dev.updatePending);            // the sensor measures during the regular period
    EXPECT_EQ(123, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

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

    fakeBusyPolls = 3;
    for (int i = 0; i < 3; i++) {
        dev.update(&dev);
        EXPECT_EQ(1u, started.size());
        EXPECT_TRUE(dev.updatePending);
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }

    dev.update(&dev);
    EXPECT_EQ(2u, started.size());
    EXPECT_EQ(123, dev.read(&dev));
}

// The trigger is left on the bus over the regular period. One that is still there is waited for before the read.
TEST_F(TeraRangerEvoAsync, ReadWaitsForATriggerStillOnTheBus)
{
    runPeriod();
    ASSERT_EQ(2u, started.size());

    fakeMillis += RANGEFINDER_TERA_EVO_TASK_PERIOD_MS;
    fakeBusyPolls = 2;
    for (int i = 0; i < 2; i++) {
        dev.update(&dev);
        EXPECT_EQ(2u, started.size());
        EXPECT_TRUE(dev.updatePending);
    }

    dev.update(&dev);
    ASSERT_EQ(3u, started.size());
    EXPECT_TRUE(readTransfer == started[2]);
}

TEST_F(TeraRangerEvoAsync, RefusedStartIsRetriedWithTheSameStep)
{
    fakeBusTaken = true;
    for (int i = 0; i < 50; i++) {              // contention alone never turns into a failure
        dev.update(&dev);
        EXPECT_TRUE(started.empty());
        EXPECT_TRUE(dev.updatePending);
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }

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
    for (int i = 0; i < 50; i++) {
        dev.update(&dev);
        EXPECT_EQ(1u, started.size());
        EXPECT_TRUE(dev.updatePending);
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }

    fakeBusTaken = false;
    dev.update(&dev);
    ASSERT_EQ(2u, started.size());
    EXPECT_TRUE(triggerTransfer == started[1]);
    EXPECT_FALSE(dev.updatePending);
}

TEST_F(TeraRangerEvoAsync, FailedReadReportsHardwareFailureAndTriggersAgain)
{
    dev.update(&dev);
    ASSERT_EQ(1u, started.size());

    fakeTransferFails = true;
    dev.update(&dev);
    EXPECT_EQ(1u, started.size());
    EXPECT_FALSE(dev.updatePending);            // the next try waits for the regular period
    EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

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
    runPeriod();
    EXPECT_EQ(123, dev.read(&dev));
    ASSERT_TRUE(triggerTransfer == started.back());

    fakeTransferFails = true;
    runPeriod();                                // finds the failed trigger
    EXPECT_EQ(2u, started.size());
    EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));

    runPeriod();
    ASSERT_EQ(3u, started.size());
    EXPECT_TRUE(triggerTransfer == started[2]);
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    setRangeMm(2000);
    runPeriod();
    EXPECT_EQ(200, dev.read(&dev));
}

// A held bus refuses every start with nothing of ours on it. The bus driver gives up on it after its own timeout and
// records the failure for the device; the driver has to pick that up, or it would report "no new data" for ever.
TEST_F(TeraRangerEvoAsync, HeldBusIsReportedAsHardwareFailure)
{
    runPeriod();
    EXPECT_EQ(123, dev.read(&dev));
    dev.update(&dev);                           // picks up the trigger, starts the read
    dev.update(&dev);
    EXPECT_EQ(123, dev.read(&dev));
    const size_t before = started.size();

    fakeMillis += RANGEFINDER_TERA_EVO_TASK_PERIOD_MS;
    fakeBusTaken = true;
    fakeTransferPending = false;                // the trigger went through before the bus got stuck
    for (int i = 0; i < 5; i++) {               // still looks like contention
        dev.update(&dev);
        EXPECT_TRUE(dev.updatePending);
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }

    fakeRecordedFailure = true;                 // the bus driver reinitialised the peripheral and gave up
    dev.update(&dev);
    EXPECT_FALSE(dev.updatePending);            // the next try waits for the regular period
    EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));

    for (int i = 0; i < 5; i++) {               // and it stays that way while the bus is held
        runPeriod();
        EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));
    }
    EXPECT_EQ(before, started.size());

    fakeBusTaken = false;                       // the bus is back: a new reading is asked for, then read
    fakeRecordedFailure = false;
    runPeriod();
    ASSERT_EQ(before + 1, started.size());
    EXPECT_TRUE(triggerTransfer == started.back());

    setRangeMm(2000);
    runPeriod();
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
