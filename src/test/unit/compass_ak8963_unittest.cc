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
 * Non-blocking AK8963 read path (drivers/compass/compass_ak8963.c), the real driver on a fake bus and a fake chip.
 *
 * Detection and init use the blocking calls. A sample is two non-blocking transfers:
 *   read ST1..ST2 (8 bytes from 0x02) -> write CNTL = 16 bit | single measurement
 * The trigger is written whatever ST1 says, so a lost trigger or a power cycle cannot leave the chip in power-down.
 * runSample() drives readStart()/read() the way compassUpdate() in sensors/compass.c does. The fake chip counts a
 * mode set while it is not in power-down (a trigger during a measurement); every test expects none.
 */

#include <cstdint>
#include <cstring>
#include <vector>

#include "gtest/gtest.h"

extern "C" {
    #include "platform.h"

    #include "common/axis.h"
    #include "common/time.h"
    #include "drivers/bus.h"
    #include "drivers/compass/compass.h"
    #include "drivers/compass/compass_ak8963.h"
}

#define REG_WHO_AM_I        0x00
#define REG_ST1             0x02
#define REG_HXL             0x03
#define REG_HZH             0x08
#define REG_ST2             0x09
#define REG_CNTL            0x0A
#define REG_ASAX            0x10
#define CHIP_REGS           0x13

#define DEVICE_ID           0x48
#define ST1_DRDY            0x01
#define ST2_HOFL            0x08
#define ST2_BITM            0x10
#define CNTL_POWER_DOWN     0x00
#define CNTL_ONCE           0x01
#define CNTL_FUSE_ROM       0x0F
#define CNTL_TRIGGER        0x11        // 16 bit, single measurement

#define SAMPLE_LENGTH       8
#define BUSY_POLLS          2           // busIsBusy() calls a transfer stays on the bus
#define MAX_SAMPLE_CALLS    100

struct transfer_t {
    bool write;
    uint8_t reg;
    uint8_t value;                      // written byte, or the length of a read

    bool operator==(const transfer_t &other) const {
        return write == other.write && reg == other.reg && value == other.value;
    }
};

static const transfer_t sampleRead   = {false, REG_ST1, SAMPLE_LENGTH};
static const transfer_t triggerWrite = {true,  REG_CNTL, CNTL_TRIGGER};
static const std::vector<transfer_t> fullSample = { sampleRead, triggerWrite };

typedef enum {
    SAMPLE_OK,          // read() published a sample
    SAMPLE_MISS,        // read() reported no valid sample
    SAMPLE_BUS_ERROR,   // a transfer failed, read() was not called
    SAMPLE_STUCK,       // the sample never finished
} sampleResult_e;

// Fake chip
static uint8_t chipReg[CHIP_REGS];
static uint8_t chipAsa[3];
static uint8_t chipMode;
static int16_t chipField[3];            // what the next measurement returns, chip axes
static bool chipOverflowNext;
static int chipMeasurements;            // measurements started
static bool chipMeasuring;              // a single measurement is in flight, its result is latched below
static int16_t chipResult[3];
static uint8_t chipResultSt2;
static int chipModeViolations;          // a mode other than power-down set while not in power-down

// Fake bus
static busDevice_t fakeBusDevice;
static magDev_t mag;
static std::vector<transfer_t> started;     // accepted non-blocking transfers
static int blockingCalls;
static int refusedStartCalls;
static bool fakeBusTaken;                   // another device holds the bus: start calls are refused
static bool fakeUnplugged;                  // every transfer ends with an error and does nothing
static int fakeFailTransfer;                // index in started[] of a transfer that ends with an error; -1 = none
static bool fakeTransferPending;
static int fakeBusyPolls;
static bool fakeLastError;
static transfer_t fakePending;
static uint8_t *fakeReadBuffer;

// Core state of compassUpdate()
static bool corePending;
static bool coreLastStarted;
static int coreRetries;                     // COMPASS_READ_RETRY_US returns in the last sample

static void chipPowerOn(void)
{
    memset(chipReg, 0, sizeof(chipReg));
    chipReg[REG_WHO_AM_I] = DEVICE_ID;
    chipMode = CNTL_POWER_DOWN;
    chipMeasuring = false;
}

static void chipWrite(uint8_t reg, uint8_t value)
{
    if (reg != REG_CNTL) {
        return;
    }
    const uint8_t mode = value & 0x0F;

    // Datasheet: any mode is entered from power-down only
    if (mode != CNTL_POWER_DOWN && (chipMode != CNTL_POWER_DOWN || chipMeasuring)) {
        chipModeViolations++;
        return;
    }

    chipMode = mode;
    if (mode == CNTL_ONCE) {
        for (int axis = 0; axis < 3; axis++) {
            chipResult[axis] = chipField[axis];
        }
        chipResultSt2 = (value & ST2_BITM) | (chipOverflowNext ? ST2_HOFL : 0);
        chipOverflowNext = false;
        chipMeasuring = true;
        chipMeasurements++;
    }
}

// The single measurement (9 ms max) ends: result, DRDY, back to power-down
static void chipMeasurementEnds(void)
{
    if (!chipMeasuring) {
        return;
    }
    for (int axis = 0; axis < 3; axis++) {
        chipReg[REG_HXL + 2 * axis] = chipResult[axis] & 0xFF;
        chipReg[REG_HXL + 2 * axis + 1] = (chipResult[axis] >> 8) & 0xFF;
    }
    chipReg[REG_ST1] |= ST1_DRDY;
    chipReg[REG_ST2] = chipResultSt2;
    chipMeasuring = false;
    chipMode = CNTL_POWER_DOWN;
}

static void chipRead(uint8_t reg, uint8_t *data, uint8_t length)
{
    bool clearDrdy = false;
    for (int i = 0; i < length; i++) {
        const uint8_t r = reg + i;
        if (r >= REG_ASAX && r < REG_ASAX + 3) {
            data[i] = (chipMode == CNTL_FUSE_ROM) ? chipAsa[r - REG_ASAX] : 0;
        } else {
            data[i] = (r < CHIP_REGS) ? chipReg[r] : 0;
        }
        if (r >= REG_HXL && r <= REG_ST2) {
            clearDrdy = true;
        }
    }
    if (clearDrdy) {
        chipReg[REG_ST1] &= ~ST1_DRDY;
    }
}

// SPI like bus.c: a start call completes the transfer and busIsBusy() never reports an error
static bool fakeIsSpi(void)
{
    return fakeBusDevice.busType == BUSTYPE_SPI;
}

static void fakeComplete(void)
{
    const int index = started.size() - 1;
    fakeLastError = fakeUnplugged || index == fakeFailTransfer;
    if (!fakeLastError) {
        if (fakePending.write) {
            chipWrite(fakePending.reg, fakePending.value);
        } else {
            chipRead(fakePending.reg, fakeReadBuffer, fakePending.value);
        }
    }
    fakeTransferPending = false;
}

static bool fakeStart(const busDevice_t *dev, const transfer_t &transfer, uint8_t *readBuffer)
{
    EXPECT_EQ(&fakeBusDevice, dev);
    EXPECT_FALSE(fakeTransferPending);      // one outstanding transfer per device
    if (fakeBusTaken) {
        refusedStartCalls++;
        return false;
    }
    started.push_back(transfer);
    fakePending = transfer;
    fakeReadBuffer = readBuffer;
    fakeTransferPending = true;
    fakeBusyPolls = BUSY_POLLS;
    if (fakeIsSpi()) {
        fakeComplete();
        return !fakeLastError;
    }
    return true;
}

extern "C" {
    void delay(timeMs_t) {}

    busDevice_t *busDeviceInit(busType_e, devHardwareType_e hw, uint8_t, resourceOwner_e owner)
    {
        EXPECT_EQ(DEVHW_AK8963, hw);
        EXPECT_EQ(OWNER_COMPASS, owner);
        return &fakeBusDevice;
    }

    void busDeviceDeInit(busDevice_t *) {}

    bool busRead(const busDevice_t *, uint8_t reg, uint8_t *data)
    {
        blockingCalls++;
        if (fakeUnplugged) {
            return false;
        }
        chipRead(reg, data, 1);
        return true;
    }

    bool busReadBuf(const busDevice_t *, uint8_t reg, uint8_t *data, uint8_t length)
    {
        blockingCalls++;
        if (fakeUnplugged) {
            return false;
        }
        chipRead(reg, data, length);
        return true;
    }

    bool busWrite(const busDevice_t *, uint8_t reg, uint8_t data)
    {
        blockingCalls++;
        if (fakeUnplugged) {
            return false;
        }
        chipWrite(reg, data);
        return true;
    }

    bool busReadBufStart(const busDevice_t *dev, uint8_t reg, uint8_t *data, uint8_t length)
    {
        return fakeStart(dev, {false, reg, length}, data);
    }

    bool busWriteStart(const busDevice_t *dev, uint8_t reg, uint8_t data)
    {
        return fakeStart(dev, {true, reg, data}, NULL);
    }

    bool busIsBusy(const busDevice_t *dev, bool *error)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        if (fakeTransferPending) {
            if (fakeBusyPolls > 0) {
                fakeBusyPolls--;
                *error = false;
                return true;
            }
            fakeComplete();
        }
        *error = fakeLastError && !fakeIsSpi();
        return false;
    }
}

// One sample, driven like compassUpdate() does. A task period (25 ms or more) has passed since the previous one,
// and the first sample comes after the 500 ms of flashLedsAndBeep() that follow the init
static sampleResult_e runSample(void)
{
    chipMeasurementEnds();
    coreRetries = 0;

    for (int call = 0; call < MAX_SAMPLE_CALLS; call++) {
        bool busError = false;

        if (corePending && busIsBusy(mag.busDev, &busError) && !busError) {
            coreRetries++;
            continue;
        }

        if (busError) {
            corePending = false;
            coreLastStarted = false;
            return SAMPLE_BUS_ERROR;
        }

        if (!coreLastStarted) {
            const busReadStepResult_e result = mag.readStart(&mag, !corePending);
            if (result != BUS_READ_STEP_BUSY) {
                corePending = true;
                coreLastStarted = (result == BUS_READ_STEP_LAST);
            }
            coreRetries++;
            continue;
        }

        corePending = false;
        coreLastStarted = false;
        return mag.read(&mag) ? SAMPLE_OK : SAMPLE_MISS;
    }
    return SAMPLE_STUCK;
}

class Ak8963Test : public ::testing::Test {
protected:
    void SetUp() override
    {
        chipPowerOn();
        chipAsa[0] = 128;       // gain (asa + 128) / 256 = 1
        chipAsa[1] = 128;
        chipAsa[2] = 128;
        chipField[0] = 100;
        chipField[1] = -200;
        chipField[2] = 300;
        chipOverflowNext = false;
        chipMeasurements = 0;
        chipModeViolations = 0;

        memset(&fakeBusDevice, 0, sizeof(fakeBusDevice));
        fakeBusDevice.busType = BUSTYPE_I2C;
        memset(&mag, 0, sizeof(mag));
        started.clear();
        blockingCalls = 0;
        refusedStartCalls = 0;
        fakeBusTaken = false;
        fakeUnplugged = false;
        fakeFailTransfer = -1;
        fakeTransferPending = false;
        fakeLastError = false;
        corePending = false;
        coreLastStarted = false;
        coreRetries = 0;
    }

    void TearDown() override
    {
        EXPECT_EQ(0, chipModeViolations);
    }

    void detectAndInit(void)
    {
        ASSERT_TRUE(ak8963Detect(&mag));
        ASSERT_NE(nullptr, mag.readStart);
        ASSERT_TRUE(mag.init(&mag));
        started.clear();
        blockingCalls = 0;
    }

    void expectField(int16_t x, int16_t y, int16_t z)
    {
        // Board axes: X and Z inverted
        EXPECT_EQ(-x, mag.magADCRaw[X]);
        EXPECT_EQ(y, mag.magADCRaw[Y]);
        EXPECT_EQ(-z, mag.magADCRaw[Z]);
    }
};

TEST_F(Ak8963Test, DetectFailsWithoutChip)
{
    chipReg[REG_WHO_AM_I] = 0x00;
    EXPECT_FALSE(ak8963Detect(&mag));
}

TEST_F(Ak8963Test, InitTriggersFirstMeasurement)
{
    detectAndInit();
    EXPECT_EQ(1, chipMeasurements);
    EXPECT_TRUE(chipMeasuring);
}

TEST_F(Ak8963Test, SampleIsTwoNonBlockingTransfers)
{
    detectAndInit();

    EXPECT_EQ(SAMPLE_OK, runSample());
    EXPECT_EQ(fullSample, started);
    EXPECT_EQ(0, blockingCalls);
    expectField(100, -200, 300);
    EXPECT_EQ(2, chipMeasurements);         // the next one is already triggered
}

TEST_F(Ak8963Test, ConsecutiveSamplesFollowTheField)
{
    detectAndInit();
    EXPECT_EQ(SAMPLE_OK, runSample());      // measured at init

    chipField[0] = -1234;
    chipField[1] = 5678;
    chipField[2] = -32000;
    EXPECT_EQ(SAMPLE_OK, runSample());      // still the value measured before the change
    expectField(100, -200, 300);
    EXPECT_EQ(SAMPLE_OK, runSample());
    expectField(-1234, 5678, -32000);
    EXPECT_EQ(0, blockingCalls);
}

TEST_F(Ak8963Test, SensitivityAdjustmentApplied)
{
    chipAsa[0] = 0;         // gain 128 / 256
    chipAsa[1] = 255;       // gain 383 / 256
    chipAsa[2] = 64;        // gain 192 / 256
    chipField[0] = 1000;
    chipField[1] = 1000;
    chipField[2] = -1000;
    detectAndInit();

    EXPECT_EQ(SAMPLE_OK, runSample());
    expectField(500, 1496, -750);
}

TEST_F(Ak8963Test, AdjustedValueIsClamped)
{
    chipAsa[0] = 255;
    chipAsa[1] = 255;
    chipAsa[2] = 255;
    chipField[0] = -32000;      // inverted axes: the clamp must not flip the sign
    chipField[1] = 32000;
    chipField[2] = 32000;
    detectAndInit();

    EXPECT_EQ(SAMPLE_OK, runSample());
    EXPECT_EQ(INT16_MAX, mag.magADCRaw[X]);
    EXPECT_EQ(INT16_MAX, mag.magADCRaw[Y]);
    EXPECT_EQ(INT16_MIN, mag.magADCRaw[Z]);
}

TEST_F(Ak8963Test, OverflowIsRejectedAndNextMeasurementTriggered)
{
    chipOverflowNext = true;
    detectAndInit();

    EXPECT_EQ(SAMPLE_MISS, runSample());
    EXPECT_EQ(fullSample, started);
    EXPECT_EQ(SAMPLE_OK, runSample());
    expectField(100, -200, 300);
}

TEST_F(Ak8963Test, NoDataReadyIsAMissNotStaleData)
{
    detectAndInit();
    EXPECT_EQ(SAMPLE_OK, runSample());

    chipMeasuring = false;                  // the trigger of the last sample got lost
    chipMode = CNTL_POWER_DOWN;
    EXPECT_EQ(SAMPLE_MISS, runSample());
}

TEST_F(Ak8963Test, LostTriggerRecoversOnNextSample)
{
    detectAndInit();
    fakeFailTransfer = 1;                   // the trigger of the first sample

    EXPECT_EQ(SAMPLE_BUS_ERROR, runSample());
    EXPECT_EQ(1, chipMeasurements);         // the chip sits in power-down
    EXPECT_EQ(SAMPLE_MISS, runSample());    // no data ready, but the trigger goes out
    EXPECT_EQ(SAMPLE_OK, runSample());
    expectField(100, -200, 300);
    EXPECT_EQ(0, blockingCalls);
}

TEST_F(Ak8963Test, FailedDataReadStartsOver)
{
    detectAndInit();
    fakeFailTransfer = 0;

    EXPECT_EQ(SAMPLE_BUS_ERROR, runSample());
    ASSERT_EQ(1u, started.size());          // the sample was abandoned at the read

    started.clear();
    fakeFailTransfer = -1;
    EXPECT_EQ(SAMPLE_OK, runSample());
    EXPECT_EQ(fullSample, started);         // starts again with the read
}

TEST_F(Ak8963Test, BusTakenIsRetriedWithoutBlocking)
{
    detectAndInit();
    fakeBusTaken = true;

    EXPECT_EQ(SAMPLE_STUCK, runSample());
    EXPECT_TRUE(started.empty());
    EXPECT_GT(refusedStartCalls, 0);
    EXPECT_EQ(0, blockingCalls);

    fakeBusTaken = false;
    EXPECT_EQ(SAMPLE_OK, runSample());
    EXPECT_EQ(fullSample, started);
}

TEST_F(Ak8963Test, UnpluggedSensorNeverHangsAndRecovers)
{
    detectAndInit();
    EXPECT_EQ(SAMPLE_OK, runSample());

    fakeUnplugged = true;
    for (int i = 0; i < 5; i++) {
        EXPECT_EQ(SAMPLE_BUS_ERROR, runSample());
    }
    EXPECT_EQ(0, blockingCalls);

    // Plugged back: a fresh chip in power-down, no data
    fakeUnplugged = false;
    chipPowerOn();
    EXPECT_EQ(SAMPLE_MISS, runSample());
    EXPECT_EQ(SAMPLE_OK, runSample());
    expectField(100, -200, 300);
}

// The SPI case of busReadBufStart() / busWriteStart(): the transfer is over when the start call returns
TEST_F(Ak8963Test, TransferCompletedInStartCall)
{
    fakeBusDevice.busType = BUSTYPE_SPI;
    detectAndInit();

    EXPECT_EQ(SAMPLE_OK, runSample());
    EXPECT_EQ(fullSample, started);
    expectField(100, -200, 300);

    chipField[0] = -50;
    EXPECT_EQ(SAMPLE_OK, runSample());
    EXPECT_EQ(SAMPLE_OK, runSample());
    expectField(-50, -200, 300);
}

// SPI: a start call that returns false is a failed transfer, not a busy bus. The sample ends as a miss
// (compassUpdate() zeroes the vector and goes back to the normal period) instead of a 1 ms retry loop
TEST_F(Ak8963Test, SpiFailedDataReadEndsTheSample)
{
    fakeBusDevice.busType = BUSTYPE_SPI;
    detectAndInit();
    EXPECT_EQ(SAMPLE_OK, runSample());
    started.clear();

    fakeFailTransfer = 0;
    EXPECT_EQ(SAMPLE_MISS, runSample());
    EXPECT_EQ(1, coreRetries);              // one 1 ms wait for the step, then read()
    ASSERT_EQ(1u, started.size());          // no trigger after a failed read

    started.clear();
    fakeFailTransfer = -1;
    EXPECT_EQ(SAMPLE_OK, runSample());      // the failure flag does not stick
    EXPECT_EQ(fullSample, started);
    expectField(100, -200, 300);
}

TEST_F(Ak8963Test, SpiPersistentFailureNeverLoops)
{
    fakeBusDevice.busType = BUSTYPE_SPI;
    detectAndInit();
    EXPECT_EQ(SAMPLE_OK, runSample());

    fakeUnplugged = true;
    for (int i = 0; i < 5; i++) {
        EXPECT_EQ(SAMPLE_MISS, runSample());
        EXPECT_EQ(1, coreRetries);
    }
    EXPECT_EQ(0, blockingCalls);
}

// SPI: the data is already read when the trigger fails, so the sample is published
TEST_F(Ak8963Test, SpiFailedTriggerStillPublishesTheSample)
{
    fakeBusDevice.busType = BUSTYPE_SPI;
    detectAndInit();
    fakeFailTransfer = 1;

    EXPECT_EQ(SAMPLE_OK, runSample());
    EXPECT_EQ(fullSample, started);
    expectField(100, -200, 300);
    EXPECT_EQ(1, chipMeasurements);         // the trigger got lost, the chip sits in power-down

    // The next sample starts clean: a full read and trigger, a miss only for the missing DRDY
    fakeFailTransfer = -1;
    chipField[0] = -50;                     // latched by the trigger of this sample
    started.clear();
    EXPECT_EQ(SAMPLE_MISS, runSample());
    EXPECT_EQ(fullSample, started);
    EXPECT_EQ(2, chipMeasurements);         // the trigger went out

    // and the sample after it carries the new measurement, not the stale vector
    started.clear();
    EXPECT_EQ(SAMPLE_OK, runSample());
    EXPECT_EQ(fullSample, started);
    expectField(-50, -200, 300);
}

// I2C: a refused start is a busy bus and is retried, never a failed sample
TEST_F(Ak8963Test, I2cRefusedStartStaysBusy)
{
    detectAndInit();
    fakeBusTaken = true;

    EXPECT_EQ(BUS_READ_STEP_BUSY, mag.readStart(&mag, true));
    EXPECT_EQ(BUS_READ_STEP_BUSY, mag.readStart(&mag, false));
    EXPECT_TRUE(started.empty());

    fakeBusTaken = false;
    EXPECT_EQ(SAMPLE_OK, runSample());
    EXPECT_EQ(fullSample, started);
}
