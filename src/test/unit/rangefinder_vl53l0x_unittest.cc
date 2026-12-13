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
 * Non-blocking VL53L0X measurement cycle (drivers/rangefinder/rangefinder_vl53l0x.c).
 *
 * The real driver is linked against a fake bus. Detection and initialisation
 * may block; update() must issue one non-blocking transfer per call, publish
 * updatePending while it is in the middle of the cycle, start the next
 * measurement right after it cleared the interrupt of the previous one, wait
 * for the measurement at the regular task period and start over after a bus
 * error.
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
    #include "drivers/rangefinder/rangefinder_vl53l0x.h"
}

#define REG_SYSRANGE_START      0x00
#define REG_INTERRUPT_CLEAR     0x0B
#define REG_INTERRUPT_STATUS    0x13
#define REG_RANGE_RESULT        0x1E
#define REG_STOP_VARIABLE       0x91
#define REG_MODEL_ID            0xC0

#define STOP_VARIABLE           0x3C

struct transfer_t {
    bool write;
    uint8_t reg;
    uint8_t value;      // written byte, or the length of a read

    bool operator==(const transfer_t &other) const {
        return write == other.write && reg == other.reg && value == other.value;
    }
};

static busDevice_t fakeBusDevice;
static uint8_t chipReg[256];                // register content served to reads
static std::vector<transfer_t> started;     // accepted non-blocking transfers
static int blockingCalls;
static bool fakeBusTaken;                   // another device holds the bus: start calls are refused
static int fakeBusyPolls;                   // busIsBusy() reports the transfer on the bus this many more times
static bool fakeTransferPending;
static bool fakeTransferFails;              // the pending transfer ends with a bus error
static uint8_t *fakeReadBuffer;
static uint8_t fakeReadReg;
static uint8_t fakeReadLength;
static uint32_t fakeMillis;

extern "C" {
    uint32_t millis(void) { return fakeMillis; }
    void delay(timeMs_t ms) { fakeMillis += ms; }

    busDevice_t *busDeviceInit(busType_e bus, devHardwareType_e hw, uint8_t tag, resourceOwner_e owner)
    {
        EXPECT_EQ(BUSTYPE_I2C, bus);
        EXPECT_EQ(DEVHW_VL53L0X, hw);
        EXPECT_EQ(0, tag);
        EXPECT_EQ(OWNER_RANGEFINDER, owner);
        return &fakeBusDevice;
    }

    void busDeviceDeInit(busDevice_t *) {}

    bool busRead(const busDevice_t *, uint8_t reg, uint8_t *data)
    {
        blockingCalls++;
        *data = chipReg[reg];
        return true;
    }

    bool busReadBuf(const busDevice_t *, uint8_t reg, uint8_t *data, uint8_t length)
    {
        blockingCalls++;
        for (int i = 0; i < length; i++) {
            data[i] = chipReg[(uint8_t)(reg + i)];
        }
        return true;
    }

    bool busWrite(const busDevice_t *, uint8_t, uint8_t)
    {
        blockingCalls++;
        return true;
    }

    bool busWriteBuf(const busDevice_t *, uint8_t, const uint8_t *, uint8_t)
    {
        blockingCalls++;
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
        if (reg == REG_INTERRUPT_CLEAR) {
            chipReg[REG_INTERRUPT_STATUS] = 0x00;   // as the chip does: no result until the next measurement is over
        }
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
        fakeReadReg = reg;
        fakeReadLength = length;
        return true;
    }

    bool busIsBusy(const busDevice_t *dev, bool *error)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        EXPECT_TRUE(fakeTransferPending);       // the driver only asks about a transfer it started
        *error = false;
        if (fakeBusyPolls > 0) {
            fakeBusyPolls--;
            return true;
        }
        fakeTransferPending = false;
        if (fakeTransferFails) {
            fakeTransferFails = false;
            *error = true;
        } else if (fakeReadBuffer) {
            for (int i = 0; i < fakeReadLength; i++) {
                fakeReadBuffer[i] = chipReg[(uint8_t)(fakeReadReg + i)];
            }
        }
        return false;
    }
}

static const std::vector<transfer_t> startSequence = {
    {true, 0x80, 0x01},
    {true, 0xFF, 0x01},
    {true, 0x00, 0x00},
    {true, REG_STOP_VARIABLE, STOP_VARIABLE},
    {true, 0x00, 0x01},
    {true, 0xFF, 0x00},
    {true, 0x80, 0x00},
    {true, REG_SYSRANGE_START, 0x01},
};

class Vl53l0xAsync : public ::testing::Test {
protected:
    rangefinderDev_t dev;
    int initBlockingCalls;

    void SetUp() override {
        memset(chipReg, 0, sizeof(chipReg));
        chipReg[REG_MODEL_ID] = 0xEE;
        chipReg[REG_STOP_VARIABLE] = STOP_VARIABLE;
        chipReg[REG_INTERRUPT_STATUS] = 0x07;   // the reference calibrations of the init finish at once
        chipReg[0x83] = 0x01;                   // so does the SPAD info strobe
        setRangeMm(1234);

        started.clear();
        blockingCalls = 0;
        fakeBusTaken = false;
        fakeBusyPolls = 0;
        fakeTransferPending = false;
        fakeTransferFails = false;
        fakeMillis = 1000;

        memset(&dev, 0, sizeof(dev));
        ASSERT_TRUE(vl53l0xDetect(&dev));
        dev.init(&dev);
        initBlockingCalls = blockingCalls;
        EXPECT_GT(initBlockingCalls, 0);
        EXPECT_TRUE(started.empty());           // detection and init stay on the blocking calls
        EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    }

    void setRangeMm(uint16_t mm) {
        chipReg[REG_RANGE_RESULT] = mm >> 8;
        chipReg[REG_RANGE_RESULT + 1] = mm & 0xFF;
    }

    // Runs update() until the driver no longer asks for a quick call
    void runUntilIdle() {
        for (int i = 0; i < 100; i++) {
            dev.update(&dev);
            if (!dev.updatePending) {
                return;
            }
        }
        FAIL() << "the driver never returned to the regular period";
    }
};

TEST_F(Vl53l0xAsync, FullCycleOneTransferPerUpdate)
{
    std::vector<transfer_t> expected = startSequence;
    expected.push_back({false, REG_SYSRANGE_START, 1});
    expected.push_back({false, REG_INTERRUPT_STATUS, 1});
    expected.push_back({false, REG_RANGE_RESULT, 2});
    expected.push_back({true, REG_INTERRUPT_CLEAR, 0x01});

    for (size_t i = 0; i < expected.size(); i++) {
        dev.update(&dev);
        ASSERT_EQ(i + 1, started.size());
        EXPECT_TRUE(expected[i] == started[i]) << "transfer " << i;
        EXPECT_TRUE(dev.updatePending);
    }

    // The range was parsed on the run that started the interrupt clear
    EXPECT_EQ(123, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    dev.update(&dev);                           // the clear is over, the next measurement follows without a pause
    EXPECT_TRUE(dev.updatePending);
    EXPECT_EQ(expected.size(), started.size());

    dev.update(&dev);
    ASSERT_EQ(expected.size() + 1, started.size());
    EXPECT_TRUE(startSequence[0] == started.back());
    EXPECT_TRUE(dev.updatePending);

    // The driver sleeps for the regular period only once that measurement runs
    runUntilIdle();
    ASSERT_EQ(expected.size() + 10, started.size());
    EXPECT_TRUE((transfer_t{false, REG_INTERRUPT_STATUS, 1}) == started.back());
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
    EXPECT_EQ(initBlockingCalls, blockingCalls);
}

TEST_F(Vl53l0xAsync, NothingIsStartedWhileATransferIsOnTheBus)
{
    dev.update(&dev);
    ASSERT_EQ(1u, started.size());

    fakeBusyPolls = 3;
    for (int i = 0; i < 3; i++) {
        dev.update(&dev);
        EXPECT_EQ(1u, started.size());
        EXPECT_TRUE(dev.updatePending);
    }

    dev.update(&dev);
    EXPECT_EQ(2u, started.size());
}

TEST_F(Vl53l0xAsync, RefusedStartIsRetriedWithTheSameStep)
{
    for (int i = 0; i < 3; i++) {
        dev.update(&dev);
    }
    ASSERT_EQ(3u, started.size());

    fakeBusTaken = true;
    dev.update(&dev);
    dev.update(&dev);
    EXPECT_EQ(3u, started.size());
    EXPECT_TRUE(dev.updatePending);

    fakeBusTaken = false;
    dev.update(&dev);
    ASSERT_EQ(4u, started.size());
    EXPECT_TRUE(startSequence[3] == started[3]);

    // The same goes for the reads
    for (int i = 4; i < 8; i++) {
        dev.update(&dev);
    }
    ASSERT_EQ(8u, started.size());
    fakeBusTaken = true;
    dev.update(&dev);
    EXPECT_EQ(8u, started.size());
    EXPECT_TRUE(dev.updatePending);
    fakeBusTaken = false;

    runUntilIdle();
    EXPECT_EQ(12u + 10u, started.size());       // the result is in and the next measurement is running
    EXPECT_EQ(123, dev.read(&dev));
}

TEST_F(Vl53l0xAsync, SlowMeasurementIsPolledAtTheRegularPeriod)
{
    chipReg[REG_INTERRUPT_STATUS] = 0x00;       // no result yet

    runUntilIdle();
    ASSERT_EQ(10u, started.size());
    EXPECT_TRUE((transfer_t{false, REG_INTERRUPT_STATUS, 1}) == started.back());
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));

    fakeMillis += 33;
    runUntilIdle();                             // asks for the status again, nothing else
    ASSERT_EQ(11u, started.size());
    EXPECT_TRUE((transfer_t{false, REG_INTERRUPT_STATUS, 1}) == started.back());

    chipReg[REG_INTERRUPT_STATUS] = 0x04;
    fakeMillis += 33;
    runUntilIdle();
    ASSERT_EQ(14u + 10u, started.size());
    EXPECT_TRUE((transfer_t{false, REG_INTERRUPT_STATUS, 1}) == started[11]);
    EXPECT_TRUE((transfer_t{false, REG_RANGE_RESULT, 2}) == started[12]);
    EXPECT_TRUE((transfer_t{true, REG_INTERRUPT_CLEAR, 0x01}) == started[13]);
    EXPECT_TRUE(startSequence[0] == started[14]);   // the next measurement, started in the same burst
    EXPECT_EQ(123, dev.read(&dev));
}

// The timeout used to compare a 16-bit truncated clock: past 65.5 s of uptime every unfinished measurement timed out at once
TEST_F(Vl53l0xAsync, MeasurementTimeoutWorksPastThe16BitClock)
{
    chipReg[REG_INTERRUPT_STATUS] = 0x00;
    fakeMillis = 0x10000 + 500;

    runUntilIdle();
    ASSERT_EQ(10u, started.size());

    for (size_t polls = 11; polls <= 13; polls++) {
        fakeMillis += 33;                       // 99 ms in total, still inside the 100 ms timeout
        runUntilIdle();
        ASSERT_EQ(polls, started.size());
        EXPECT_TRUE((transfer_t{false, REG_INTERRUPT_STATUS, 1}) == started.back());
    }

    fakeMillis += 33;                           // now it is over
    runUntilIdle();
    ASSERT_EQ(14u, started.size());
    runUntilIdle();
    EXPECT_TRUE(startSequence[0] == started[14]);
}

TEST_F(Vl53l0xAsync, MeasurementThatNeverFinishesIsStartedAgain)
{
    chipReg[REG_INTERRUPT_STATUS] = 0x00;

    runUntilIdle();
    ASSERT_EQ(10u, started.size());

    fakeMillis += 150;                          // past the 100 ms measurement timeout
    runUntilIdle();
    EXPECT_EQ(11u, started.size());             // the status read that found the timeout

    chipReg[REG_INTERRUPT_STATUS] = 0x07;
    runUntilIdle();
    ASSERT_EQ(11u + 12u + 10u, started.size()); // the restarted measurement and the start of the one after it
    EXPECT_TRUE(startSequence[0] == started[11]);
    EXPECT_EQ(123, dev.read(&dev));
}

TEST_F(Vl53l0xAsync, BusErrorRestartsTheCycle)
{
    for (int i = 0; i < 5; i++) {
        dev.update(&dev);
    }
    ASSERT_EQ(5u, started.size());

    fakeTransferFails = true;
    dev.update(&dev);
    EXPECT_EQ(5u, started.size());
    EXPECT_FALSE(dev.updatePending);            // the next try waits for the regular period
    EXPECT_EQ(RANGEFINDER_HARDWARE_FAILURE, dev.read(&dev));

    runUntilIdle();                             // the whole cycle from the first register, then the next start
    ASSERT_EQ(5u + 12u + 10u, started.size());
    EXPECT_TRUE(startSequence[0] == started[5]);
    EXPECT_EQ(123, dev.read(&dev));
}

TEST_F(Vl53l0xAsync, RangeBeyondTheSensorLimitIsOutOfRange)
{
    setRangeMm(8190);

    runUntilIdle();
    EXPECT_EQ(RANGEFINDER_OUT_OF_RANGE, dev.read(&dev));
    EXPECT_EQ(RANGEFINDER_NO_NEW_DATA, dev.read(&dev));
}
