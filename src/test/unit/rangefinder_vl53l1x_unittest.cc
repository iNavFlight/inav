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
 * Non-blocking VL53L1X measurement cycle (drivers/rangefinder/rangefinder_vl53l1x.c), the real driver on a fake bus.
 *
 * The chip has 16 bit register indexes and is used in raw mode: every access goes to reg 0xFF. A register read is a raw
 * write of the two index bytes followed by a raw read from the index onwards, a write is [idxHi, idxLo, data...].
 * Detection and init use the blocking calls. update() starts one non-blocking transfer per call:
 *   index 0x0031 -> read 1 byte (data ready flag) -> index 0x0096 -> read 2 bytes (range) -> interrupt clear -> publish
 * A flag that is not the interrupt polarity ends the cycle early (next try at the regular period). A bus error is
 * reported as a hardware failure and the cycle starts over. A refused start is retried on short calls; a failure the
 * bus shows again is reported once per regular period, not on every retry.
 */

#include <cstdint>
#include <cstring>
#include <vector>

#include "gtest/gtest.h"

extern "C" {
    #include "platform.h"

    #include "common/time.h"
    #include "drivers/bus.h"
    #include "drivers/rangefinder/rangefinder.h"
    #include "drivers/rangefinder/rangefinder_vl53l1x.h"
}

#define REG_MODEL_ID            0x010F
#define REG_GPIO_HV_MUX_CTRL    0x0030
#define REG_GPIO_TIO_HV_STATUS  0x0031
#define REG_INTERRUPT_CLEAR     0x0086
#define REG_MODE_START          0x0087
#define REG_RANGE_MM            0x0096
#define MODEL_ID                0xEA
#define RAW_REG                 0xFF
#define CHIP_REGS               0x400

#define START_RETRIES           3       // VL53L1X_START_RETRIES of the driver
#define INIT_TIMEOUT_MS         500     // VL53L1X_INIT_RANGING_TIMEOUT_MS of the driver
#define INIT_CONFIG_WRITES      (0x87 - 0x2D + 1)   // default configuration written by VL53L1X_SensorInit
#define FEW_CALLS               (START_RETRIES - 1)
#define MANY_CALLS              100
#define HELD_PERIODS            6
#define UNPLUGGED_PERIODS       5
#define RUN_PERIOD_MAX_CALLS    100
#define TEARDOWN_CYCLES         3
#define TRANSFERS_FULL_CYCLE    5

struct transfer_t {
    bool write;
    std::vector<uint8_t> data;      // written bytes, or the length of a read

    bool operator==(const transfer_t &other) const {
        return write == other.write && data == other.data;
    }
};

static const transfer_t readyIndex  = {true,  {0x00, 0x31}};
static const transfer_t readyRead   = {false, {1}};
static const transfer_t rangeIndex  = {true,  {0x00, 0x96}};
static const transfer_t rangeRead   = {false, {2}};
static const transfer_t clearWrite  = {true,  {0x00, 0x86, 0x01}};

static const std::vector<transfer_t> fullCycle = { readyIndex, readyRead, rangeIndex, rangeRead, clearWrite };

static busDevice_t fakeBusDevice;
static uint8_t chipReg[CHIP_REGS];
static uint16_t chipIndex;                  // register index pointer
static uint8_t muxCtrl;                     // what GPIO_HV_MUX__CTRL reads as; bit 4 set = active low interrupt
static bool readyOnNextStart;               // the first ranging start latches a result (needed by the init)
static std::vector<transfer_t> started;     // accepted non-blocking transfers
static int refusedStartCalls;
static int blockingCalls;
static bool fakeBusTaken;                   // another device holds the bus: start calls are refused
static int fakeBusyPolls;
static bool fakeTransferPending;
static bool fakeTransferFails;              // the pending transfer ends with a bus error (once)
static bool fakeUnplugged;                  // every transfer, blocking ones included, ends with a bus error and does nothing
static bool fakeRecordedFailure;            // outcome the bus driver holds for this device
static int unplugAtBlockingCall;            // the chip stops answering from this blocking call on; 0 = never
static std::vector<uint8_t> fakePendingWrite;
static uint8_t *fakeReadBuffer;
static uint8_t fakeReadLength;
static uint32_t fakeMillis;

static uint8_t polarity(void) { return (muxCtrl & 0x10) ? 0 : 1; }

// The interrupt flag the chip shows: the level that means "ready" is the polarity
static void setReady(bool ready)
{
    const uint8_t level = ready ? polarity() : !polarity();
    chipReg[REG_GPIO_TIO_HV_STATUS] = (chipReg[REG_GPIO_TIO_HV_STATUS] & ~0x01) | level;
}

static void chipWrite(const uint8_t *data, uint8_t length)
{
    if (length < 2) {
        return;
    }
    chipIndex = (data[0] << 8) | data[1];
    for (int i = 2; i < length; i++) {
        const uint16_t reg = chipIndex + i - 2;
        if (reg == REG_GPIO_HV_MUX_CTRL) {
            continue;                       // fixed by the test, the init config would overwrite it
        }
        chipReg[reg] = data[i];
        if (reg == REG_INTERRUPT_CLEAR && data[i] == 0x01) {
            setReady(false);
        } else if (reg == REG_MODE_START && data[i] == 0x40 && readyOnNextStart) {
            readyOnNextStart = false;
            setReady(true);
        }
    }
}

static void chipRead(uint8_t *data, uint8_t length)
{
    for (int i = 0; i < length; i++) {
        const uint16_t reg = chipIndex + i;
        data[i] = (reg == REG_GPIO_HV_MUX_CTRL) ? muxCtrl : chipReg[reg];
    }
}

extern "C" {
    uint32_t millis(void) { return fakeMillis; }
    void delay(timeMs_t ms) { fakeMillis += ms; }

    busDevice_t *busDeviceInit(busType_e bus, devHardwareType_e hw, uint8_t tag, resourceOwner_e owner)
    {
        EXPECT_EQ(BUSTYPE_I2C, bus);
        EXPECT_EQ(DEVHW_VL53L1X, hw);
        EXPECT_EQ(0, tag);
        EXPECT_EQ(OWNER_RANGEFINDER, owner);
        return &fakeBusDevice;
    }

    void busDeviceDeInit(busDevice_t *) {}

    bool busRead(const busDevice_t *, uint8_t, uint8_t *) { ADD_FAILURE() << "unexpected busRead"; return false; }
    bool busWrite(const busDevice_t *, uint8_t, uint8_t) { ADD_FAILURE() << "unexpected busWrite"; return false; }

    bool busReadBuf(const busDevice_t *, uint8_t reg, uint8_t *data, uint8_t length)
    {
        EXPECT_EQ(RAW_REG, reg);
        blockingCalls++;
        if (unplugAtBlockingCall > 0 && blockingCalls >= unplugAtBlockingCall) {
            fakeUnplugged = true;
        }
        if (fakeUnplugged) {
            return false;
        }
        chipRead(data, length);
        return true;
    }

    bool busWriteBuf(const busDevice_t *, uint8_t reg, const uint8_t *data, uint8_t length)
    {
        EXPECT_EQ(RAW_REG, reg);
        blockingCalls++;
        if (unplugAtBlockingCall > 0 && blockingCalls >= unplugAtBlockingCall) {
            fakeUnplugged = true;
        }
        if (fakeUnplugged) {
            return false;
        }
        chipWrite(data, length);
        return true;
    }

    bool busWriteBufStart(const busDevice_t *dev, uint8_t reg, const uint8_t *data, uint8_t length)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        EXPECT_EQ(RAW_REG, reg);
        EXPECT_FALSE(fakeTransferPending);      // one outstanding transfer per device
        if (fakeBusTaken) {
            refusedStartCalls++;
            return false;
        }
        started.push_back({true, std::vector<uint8_t>(data, data + length)});
        fakePendingWrite.assign(data, data + length);
        fakeTransferPending = true;
        fakeReadBuffer = NULL;
        return true;
    }

    bool busReadBufStart(const busDevice_t *dev, uint8_t reg, uint8_t *data, uint8_t length)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        EXPECT_EQ(RAW_REG, reg);
        EXPECT_FALSE(fakeTransferPending);
        if (fakeBusTaken) {
            refusedStartCalls++;
            return false;
        }
        started.push_back({false, std::vector<uint8_t>(1, length)});
        fakePendingWrite.clear();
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
        const bool fails = fakeTransferFails || fakeUnplugged;
        fakeRecordedFailure = fails;
        if (fails) {
            fakeTransferFails = false;
            *error = true;
        } else if (fakeReadBuffer) {
            chipRead(fakeReadBuffer, fakeReadLength);
        } else {
            chipWrite(fakePendingWrite.data(), fakePendingWrite.size());    // takes effect only when it went through
        }
        return false;
    }
}

class Vl53l1xAsync : public ::testing::Test {
protected:
    rangefinderDev_t dev;
    int initBlockingCalls;

    void SetUp() override {
        resetBus();
        memset(chipReg, 0, sizeof(chipReg));
        chipReg[REG_MODEL_ID] = MODEL_ID;
        muxCtrl = 0x00;
        chipIndex = 0;
        readyOnNextStart = true;
        setRangeMm(1234);

        memset(&dev, 0, sizeof(dev));
        ASSERT_TRUE(vl53l1xDetect(&dev));
        EXPECT_GT(blockingCalls, 0);
        dev.init(&dev);
        initBlockingCalls = blockingCalls;
        EXPECT_TRUE(started.empty());           // detection and init stay on the blocking calls
        EXPECT_FALSE(readyOnNextStart);         // the init ran its ranging start
        // The driver state is static: leave nothing from an earlier test behind
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }

    void TearDown() override {
        // Leave the driver between two cycles with no failure pending and a working link
        resetBus();
        for (int i = 0; i < TEARDOWN_CYCLES; i++) {
            setReady(true);
            for (int j = 0; j < RUN_PERIOD_MAX_CALLS; j++) {
                dev.update(&dev);
                if (!dev.updatePending) {
                    break;
                }
            }
            dev.read(&dev);
        }
        resetBus();
    }

    void resetBus() {
        started.clear();
        refusedStartCalls = 0;
        blockingCalls = 0;
        fakeBusTaken = false;
        fakeBusyPolls = 0;
        fakeTransferPending = false;
        fakeTransferFails = false;
        fakeUnplugged = false;
        fakeRecordedFailure = false;
        unplugAtBlockingCall = 0;
        fakeMillis = 1000;
    }

    void setRangeMm(uint16_t mm) {
        chipReg[REG_RANGE_MM] = mm >> 8;
        chipReg[REG_RANGE_MM + 1] = mm & 0xFF;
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

    // update() calls that each start one transfer of the cycle
    void startTransfers(size_t count) {
        for (size_t i = 0; i < count; i++) {
            dev.update(&dev);
            ASSERT_EQ(i + 1, started.size());
            EXPECT_TRUE(dev.updatePending);
        }
    }

    // The next update finds its transfer failed and reports it
    void failNextTransfer() {
        fakeTransferFails = true;
        dev.update(&dev);
        EXPECT_FALSE(dev.updatePending);        // the next try waits for the regular period
        EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));
    }

    // Calls that find the start refused: the driver wants another short call, and there is nothing to deliver
    // The driver keeps answering HARDWARE_FAILURE to read() until a poll shows a clean bus (isResponding), so after a
    // failure the expected answer is passed in
    void refusedCalls(int count, int32_t expectedRead = RANGEFINDER_NO_NEW_DATA) {
        for (int i = 0; i < count; i++) {
            dev.update(&dev);
            EXPECT_TRUE(dev.updatePending) << "call " << i;
            EXPECT_EQ(expectedRead, dev.read(&dev)) << "call " << i;
        }
    }

    // The call that gives up on the short retries: a failure is handed out and the regular period takes over
    void expectGiveUpWithFailure() {
        dev.update(&dev);
        EXPECT_FALSE(dev.updatePending);
        EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));
    }

    void refusedPeriods(int periods) {
        const size_t startedBefore = started.size();
        for (int period = 0; period < periods; period++) {
            SCOPED_TRACE(period);
            refusedStartCalls = 0;
            refusedCalls(START_RETRIES, RANGEFINDER_HARDWARE_FAILURE);
            EXPECT_EQ(START_RETRIES, refusedStartCalls);
            expectGiveUpWithFailure();
            EXPECT_EQ(startedBefore, started.size());
        }
    }

    // Brings the bus back: a whole new cycle from the index write, publishing the new range once
    void expectRecovery() {
        fakeBusTaken = false;
        fakeUnplugged = false;
        fakeRecordedFailure = false;
        started.clear();
        setReady(true);
        setRangeMm(2000);
        runPeriod();
        ASSERT_EQ(fullCycle.size(), started.size());
        EXPECT_TRUE(readyIndex == started[0]);
        EXPECT_EQ(200, dev.read(&dev));
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }
};

TEST_F(Vl53l1xAsync, DetectionAndInitUseOnlyBlockingCalls)
{
    EXPECT_GT(initBlockingCalls, 0);
    EXPECT_TRUE(started.empty());
    EXPECT_EQ(0, refusedStartCalls);
}

TEST_F(Vl53l1xAsync, UpdateNeverCallsTheBlockingBus)
{
    setReady(true);
    const int before = blockingCalls;
    for (int i = 0; i < 12; i++) {
        dev.update(&dev);
        dev.read(&dev);
    }
    EXPECT_EQ(before, blockingCalls);
}

TEST_F(Vl53l1xAsync, FullCycleOneTransferPerUpdate)
{
    setReady(true);
    for (size_t i = 0; i < fullCycle.size(); i++) {
        dev.update(&dev);
        ASSERT_EQ(i + 1, started.size());
        EXPECT_TRUE(fullCycle[i] == started[i]) << "transfer " << i;
        EXPECT_TRUE(dev.updatePending);         // mid cycle
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }

    dev.update(&dev);                           // the clear is through: publish
    EXPECT_FALSE(dev.updatePending);
    EXPECT_EQ(fullCycle.size(), started.size());
    EXPECT_EQ(123, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    EXPECT_FALSE(chipReg[REG_GPIO_TIO_HV_STATUS] & 1);      // the interrupt got cleared

    // The next period asks again; nothing is latched, so nothing is published
    started.clear();
    runPeriod();
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
}

TEST_F(Vl53l1xAsync, NotReadyEndsTheCycleAfterTwoTransfers)
{
    setReady(false);
    runPeriod();
    ASSERT_EQ(2u, started.size());
    EXPECT_TRUE(readyIndex == started[0]);
    EXPECT_TRUE(readyRead == started[1]);
    EXPECT_FALSE(dev.updatePending);
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    for (int period = 0; period < 3; period++) {
        started.clear();
        runPeriod();
        ASSERT_EQ(2u, started.size());          // every period asks the flag again, never clears or reads the range
        EXPECT_TRUE(readyIndex == started[0]);
        EXPECT_TRUE(readyRead == started[1]);
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }

    started.clear();
    setReady(true);
    runPeriod();
    EXPECT_TRUE(fullCycle == started);
    EXPECT_EQ(123, dev.read(&dev));
}

TEST_F(Vl53l1xAsync, RangeIsDeliveredInCentimetresOnce)
{
    setRangeMm(2990);
    setReady(true);
    runPeriod();
    EXPECT_EQ(299, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    setRangeMm(5);
    setReady(true);
    runPeriod();
    EXPECT_EQ(0, dev.read(&dev));
}

TEST_F(Vl53l1xAsync, RangeBeyondTheSensorLimitIsOutOfRange)
{
    setRangeMm(3000);
    setReady(true);
    runPeriod();
    EXPECT_EQ(RANGEFINDER_OUT_OF_RANGE, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    setRangeMm(8190);
    setReady(true);
    runPeriod();
    EXPECT_EQ(RANGEFINDER_OUT_OF_RANGE, dev.read(&dev));
}

TEST_F(Vl53l1xAsync, NothingIsStartedWhileATransferIsOnTheBus)
{
    for (size_t step = 0; step < fullCycle.size(); step++) {
        SCOPED_TRACE(step);
        setReady(false);
        runPeriod();                            // park the driver at the start of a cycle
        dev.read(&dev);
        started.clear();
        setReady(true);
        startTransfers(step + 1);               // transfer `step` is on the bus now
        const size_t count = started.size();

        fakeBusyPolls = 3;
        for (int i = 0; i < 3; i++) {
            dev.update(&dev);
            EXPECT_EQ(count, started.size());
            EXPECT_TRUE(dev.updatePending);
            EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
        }
        dev.update(&dev);                       // the transfer ended: the next step goes out (or the range is published)
        if (step + 1 < fullCycle.size()) {
            EXPECT_EQ(count + 1, started.size());
            EXPECT_TRUE(dev.updatePending);
        } else {
            EXPECT_EQ(count, started.size());
            EXPECT_FALSE(dev.updatePending);
            EXPECT_EQ(123, dev.read(&dev));
        }
    }
}

TEST_F(Vl53l1xAsync, RefusedStartIsRetriedWithTheSameStep)
{
    setReady(true);
    fakeBusTaken = true;
    refusedCalls(MANY_CALLS);                   // contention alone never turns into a failure
    EXPECT_TRUE(started.empty());

    fakeBusTaken = false;
    dev.update(&dev);
    ASSERT_EQ(1u, started.size());
    EXPECT_TRUE(readyIndex == started[0]);

    // The same in the middle of the cycle, with the flag already read: the retry carries on with the range index
    dev.update(&dev);
    dev.update(&dev);                           // flag is ready, range index start goes out
    ASSERT_EQ(3u, started.size());
    EXPECT_TRUE(rangeIndex == started[2]);

    dev.update(&dev);                           // range read started
    ASSERT_EQ(4u, started.size());
    fakeBusTaken = true;
    refusedCalls(MANY_CALLS);                   // the clear is refused
    EXPECT_EQ(4u, started.size());

    fakeBusTaken = false;
    dev.update(&dev);
    ASSERT_EQ(5u, started.size());
    EXPECT_TRUE(clearWrite == started[4]);
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    dev.update(&dev);
    EXPECT_FALSE(dev.updatePending);
    EXPECT_EQ(123, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
}

TEST_F(Vl53l1xAsync, RefusedFlagReadAfterTheIndexIsRetriedWithTheRead)
{
    setReady(true);
    dev.update(&dev);
    ASSERT_EQ(1u, started.size());
    fakeBusTaken = true;
    refusedCalls(MANY_CALLS);
    fakeBusTaken = false;
    dev.update(&dev);
    ASSERT_EQ(2u, started.size());
    EXPECT_TRUE(readyRead == started[1]);
    runPeriod();
    EXPECT_TRUE(fullCycle == started);
    EXPECT_EQ(123, dev.read(&dev));
}

TEST_F(Vl53l1xAsync, BusErrorOnAnyTransferRestartsTheCycle)
{
    for (size_t failing = 0; failing < fullCycle.size(); failing++) {
        SCOPED_TRACE(failing);
        started.clear();
        setReady(true);
        setRangeMm(1234);
        startTransfers(failing + 1);            // `failing` is on the bus now

        failNextTransfer();
        EXPECT_EQ(failing + 1, started.size());
        EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));   // no stale range handed out

        // On the next regular period the cycle starts again at the index write
        started.clear();
        setRangeMm(2000);
        runPeriod();
        ASSERT_FALSE(started.empty());
        EXPECT_TRUE(readyIndex == started[0]);

        // The interrupt stays latched until a clear goes through (for the last transfer: the failed clear itself), so
        // the restarted cycle runs in full and publishes the range exactly once
        EXPECT_TRUE(fullCycle == started);
        EXPECT_EQ(200, dev.read(&dev));
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

        // and the one after finds nothing latched any more
        started.clear();
        runPeriod();
        EXPECT_EQ(2u, started.size());
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }
}

TEST_F(Vl53l1xAsync, FailedInterruptClearDropsTheRangeAndPublishesTheLatchedOneOnce)
{
    setReady(true);
    startTransfers(fullCycle.size());           // the clear is on the bus
    fakeTransferFails = true;
    dev.update(&dev);
    EXPECT_FALSE(dev.updatePending);
    EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));
    EXPECT_TRUE(chipReg[REG_GPIO_TIO_HV_STATUS] & 1);           // still latched, the clear did not reach the chip

    started.clear();
    runPeriod();
    EXPECT_TRUE(fullCycle == started);
    EXPECT_EQ(123, dev.read(&dev));             // the ranging whose clear failed, exactly once
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    started.clear();
    runPeriod();
    EXPECT_EQ(2u, started.size());
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
}

// A held bus refuses every start with nothing of ours on it. The bus driver gives up on it after its own timeout and
// records the failure for the device; the driver has to pick that up, or it would report "no new data" for ever.
TEST_F(Vl53l1xAsync, HeldBusIsReportedAsHardwareFailure)
{
    setReady(true);
    runPeriod();
    EXPECT_EQ(123, dev.read(&dev));

    fakeBusTaken = true;
    refusedCalls(FEW_CALLS - 1);                // still looks like contention, one refused start short of the bound

    fakeRecordedFailure = true;                 // the bus driver reinitialised the peripheral and gave up
    expectGiveUpWithFailure();                  // a failure not handed out yet is reported at once, not at the bound

    expectRecovery();
}

// The failure a held bus keeps showing is handed out once per regular period: short retries, then the report
TEST_F(Vl53l1xAsync, RefusedStartWhileTheBusShowsAFailureReportsOnePerPeriod)
{
    setReady(true);
    startTransfers(2);
    failNextTransfer();
    ASSERT_TRUE(fakeRecordedFailure);

    fakeBusTaken = true;
    refusedPeriods(HELD_PERIODS);

    expectRecovery();
}

TEST_F(Vl53l1xAsync, HeldBusAfterAGoodCycleIsReportedAtOnce)
{
    setReady(true);
    startTransfers(2);
    failNextTransfer();
    runPeriod();                                // a good cycle clears the "already reported" memory
    EXPECT_EQ(123, dev.read(&dev));

    fakeBusTaken = true;
    fakeRecordedFailure = true;
    dev.update(&dev);                           // refused
    EXPECT_TRUE(dev.updatePending);
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    expectGiveUpWithFailure();                  // new failure, no waiting for the bound

    expectRecovery();
}

// After a reported failure a start refused by plain contention while the bus still shows the failure is not a new
// failure: retried on the short calls with no second report
TEST_F(Vl53l1xAsync, StaleFailureIsNotReportedAgainWhileTheStartIsRetried)
{
    setReady(true);
    startTransfers(1);
    failNextTransfer();
    ASSERT_TRUE(fakeRecordedFailure);

    fakeBusTaken = true;                        // another device has the bus when the cycle is due
    refusedCalls(FEW_CALLS, RANGEFINDER_HARDWARE_FAILURE);
    EXPECT_EQ(1u, started.size());

    fakeBusTaken = false;
    dev.update(&dev);
    ASSERT_EQ(2u, started.size());
    EXPECT_TRUE(readyIndex == started[1]);
    EXPECT_TRUE(dev.updatePending);
    setReady(false);
    runPeriod();                                // flag read, not ready
    EXPECT_EQ(3u, started.size());

    expectRecovery();
}

TEST_F(Vl53l1xAsync, PlainContentionIsRetriedWithoutABound)
{
    ASSERT_FALSE(fakeRecordedFailure);
    fakeBusTaken = true;
    refusedCalls(MANY_CALLS);
    EXPECT_TRUE(started.empty());
    EXPECT_NE(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));

    fakeBusTaken = false;
    dev.update(&dev);
    ASSERT_EQ(1u, started.size());
    EXPECT_TRUE(readyIndex == started[0]);
}

// Sensor gone for good: every transfer fails. A failure is reported every period, never hangs, never publishes.
TEST_F(Vl53l1xAsync, UnpluggedSensorIsReportedEveryPeriodAndRecovers)
{
    setReady(true);
    fakeUnplugged = true;
    for (int period = 0; period < UNPLUGGED_PERIODS; period++) {
        SCOPED_TRACE(period);
        started.clear();
        dev.update(&dev);                       // the index write goes out ...
        ASSERT_EQ(1u, started.size());
        EXPECT_TRUE(readyIndex == started[0]);
        EXPECT_TRUE(dev.updatePending);
        dev.update(&dev);                       // ... and fails
        EXPECT_FALSE(dev.updatePending);
        EXPECT_EQ(1u, started.size());          // nothing else is started
        EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));
    }

    expectRecovery();
}

TEST_F(Vl53l1xAsync, InvertedInterruptPolarityIsHonoured)
{
    muxCtrl = 0x10;                             // bit 4 set: active low, "ready" is a 0 in the flag
    readyOnNextStart = true;                    // the init needs a latched result to get through
    dev.init(&dev);
    ASSERT_FALSE(readyOnNextStart);
    ASSERT_EQ(0, polarity());

    // The level that means "ready" under the default polarity (1) is not ready here
    chipReg[REG_GPIO_TIO_HV_STATUS] = 0x01;
    started.clear();
    runPeriod();
    EXPECT_EQ(2u, started.size());
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    chipReg[REG_GPIO_TIO_HV_STATUS] = 0x00;     // active low: ready
    started.clear();
    runPeriod();
    EXPECT_TRUE(fullCycle == started);
    EXPECT_EQ(123, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
}

TEST_F(Vl53l1xAsync, ActiveHighPolarityIgnoresTheLowLevel)
{
    chipReg[REG_GPIO_TIO_HV_STATUS] = 0x00;     // default polarity 1: a 0 means still ranging
    runPeriod();
    EXPECT_EQ(2u, started.size());
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
}

TEST_F(Vl53l1xAsync, InitFailsWhenTheFirstRangingNeverEnds)
{
    readyOnNextStart = false;
    setReady(false);
    const uint32_t startMs = fakeMillis;
    dev.init(&dev);                             // returns instead of waiting for ever
    EXPECT_EQ((uint32_t)INIT_TIMEOUT_MS, fakeMillis - startMs);
    EXPECT_EQ(0x00, chipReg[REG_MODE_START]);   // the ranging started for the wait is stopped
    EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));

    started.clear();
    dev.update(&dev);
    EXPECT_FALSE(dev.updatePending);
    EXPECT_TRUE(started.empty());               // an uninitialised driver leaves the bus alone
}

TEST_F(Vl53l1xAsync, InitFailsWhenTheChipStopsAnswering)
{
    fakeUnplugged = true;
    blockingCalls = 0;
    const uint32_t startMs = fakeMillis;
    dev.init(&dev);
    EXPECT_EQ(1, blockingCalls);                // the first failed write ends the init
    EXPECT_EQ(startMs, fakeMillis);
    EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));
}

TEST_F(Vl53l1xAsync, InitFailsWhenTheChipStopsAnsweringWhileWaitingForTheFirstRanging)
{
    readyOnNextStart = false;
    setReady(false);
    blockingCalls = 0;
    unplugAtBlockingCall = INIT_CONFIG_WRITES + 2;  // the configuration and the ranging start go through
    const uint32_t startMs = fakeMillis;
    dev.init(&dev);
    EXPECT_EQ(startMs, fakeMillis);             // the failed poll ends the wait at once
    // One poll (its polarity and flag reads both fail) and the attempt to stop the ranging
    EXPECT_EQ(INIT_CONFIG_WRITES + 4, blockingCalls);
    EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));
}

TEST_F(Vl53l1xAsync, InitAfterAFailureStartsWithAWorkingLink)
{
    fakeUnplugged = true;
    runPeriod();
    EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));

    resetBus();
    readyOnNextStart = true;
    dev.init(&dev);
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    setReady(true);
    started.clear();
    runPeriod();
    EXPECT_TRUE(fullCycle == started);
    EXPECT_EQ(123, dev.read(&dev));
}
