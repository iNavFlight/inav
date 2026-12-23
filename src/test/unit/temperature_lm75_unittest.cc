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
 * Non-blocking LM75 read (drivers/temperature/lm75.c, sensors/temperature.c).
 *
 * The real driver and the real temperature protothread are linked against a
 * fake bus. Detection must use blocking reads and accept only chips that
 * acknowledge; the periodic read must start a transfer, leave the task while
 * it is on the bus, parse the result on a later run, wait a bounded time for
 * a bus held by somebody else and report a failed transfer as an invalid
 * sensor.
 */

#include <cstdint>
#include <cstring>
#include <vector>

#include "gtest/gtest.h"

extern "C" {
    #include "platform.h"

    #include "common/time.h"
    #include "drivers/1-wire.h"
    #include "drivers/bus.h"
    #include "drivers/temperature/ds18b20.h"
    #include "sensors/sensors.h"
    #include "sensors/temperature.h"

    void temperatureUpdate(void);
}

#define LM75_COUNT 8

static busDevice_t fakeBusDevice[LM75_COUNT];
static uint8_t fakeScratchpad[LM75_COUNT][4];
static bool chipPresent[LM75_COUNT];            // the chip acknowledges its address
static uint8_t chipResponse[LM75_COUNT][2];     // temperature register content

static std::vector<int> started;                // accepted busReadBufStart() calls, by chip
static int blockingReads;                       // busReadBuf() calls
static int refusedStarts;
static bool fakeBusTaken;                       // another device holds the bus: start calls are refused
static int fakeBusyPolls;                       // busIsBusy() reports the transfer on the bus this many more times
static int fakePendingChip;                     // chip with a transfer on the bus, -1 for none
static uint8_t *fakePendingBuffer;
static uint32_t fakeMillis;

static int chipIndex(const busDevice_t *dev)
{
    const int index = dev - fakeBusDevice;
    EXPECT_GE(index, 0);
    EXPECT_LT(index, LM75_COUNT);
    return index;
}

extern "C" {
    uint32_t millis(void) { return fakeMillis; }
    void delay(timeMs_t ms) { fakeMillis += ms; }

    busDevice_t *busDeviceInit(busType_e bus, devHardwareType_e hw, uint8_t tag, resourceOwner_e owner)
    {
        EXPECT_EQ(BUSTYPE_I2C, bus);
        EXPECT_EQ(0, tag);
        EXPECT_EQ(OWNER_TEMPERATURE, owner);
        return &fakeBusDevice[hw - DEVHW_LM75_0];
    }

    void busDeviceDeInit(busDevice_t *) {}

    void *busDeviceGetScratchpadMemory(const busDevice_t *dev)
    {
        return fakeScratchpad[chipIndex(dev)];
    }

    bool busReadBuf(const busDevice_t *dev, uint8_t reg, uint8_t *data, uint8_t length)
    {
        const int chip = chipIndex(dev);
        EXPECT_EQ(0, reg);
        EXPECT_EQ(2, length);
        blockingReads++;
        if (!chipPresent[chip]) {
            return false;
        }
        memcpy(data, chipResponse[chip], 2);
        return true;
    }

    bool busReadBufStart(const busDevice_t *dev, uint8_t reg, uint8_t *data, uint8_t length)
    {
        const int chip = chipIndex(dev);
        EXPECT_EQ(0, reg);
        EXPECT_EQ(2, length);
        EXPECT_EQ(-1, fakePendingChip);         // one outstanding transfer at a time
        if (fakeBusTaken) {
            refusedStarts++;
            return false;
        }
        started.push_back(chip);
        fakePendingChip = chip;
        fakePendingBuffer = data;
        return true;
    }

    bool busIsBusy(const busDevice_t *dev, bool *error)
    {
        const int chip = chipIndex(dev);
        EXPECT_EQ(fakePendingChip, chip);
        *error = false;
        if (fakeBusyPolls > 0) {
            fakeBusyPolls--;
            return true;
        }
        // The transfer ends: an absent chip does not acknowledge and leaves the buffer alone
        if (chipPresent[chip]) {
            memcpy(fakePendingBuffer, chipResponse[chip], 2);
        } else {
            *error = true;
        }
        fakePendingChip = -1;
        return false;
    }

    // The rest of the temperature task: no gyro / baro temperature, no 1-wire bridge
    bool gyroReadTemperature(void) { return false; }
    int16_t gyroGetTemperature(void) { return 0; }
    int16_t baroGetTemperature(void) { return 0; }
    bool sensors(uint32_t) { return false; }
    void sensorsSet(uint32_t) {}
    int tfp_sprintf(char *, const char *, ...) { return 0; }

    owDev_t *getOwDev(void) { return NULL; }
    bool ds18b20Enumerate(owDev_t *, uint64_t *, uint8_t *) { return false; }
    bool ds18b20Configure(owDev_t *, uint64_t, uint8_t) { return false; }
    bool ds18b20StartConversionCommand(owDev_t *) { return false; }
    bool ds18b20ReadScratchpadCommand(owDev_t *) { return false; }
    bool ds18b20ReadTemperatureFromScratchPadBuf(const uint8_t *, int16_t *) { return false; }
}

static void setResponse(int chip, uint8_t msb, uint8_t lsb)
{
    chipResponse[chip][0] = msb;
    chipResponse[chip][1] = lsb;
}

// Chips 0 and 3 are fitted; they end up in config slots 0 and 1
#define SLOT_CHIP_0 0
#define SLOT_CHIP_3 1

class Lm75Async : public ::testing::Test {
protected:
    void SetUp() override {
        memset(chipPresent, 0, sizeof(chipPresent));
        chipPresent[0] = true;
        chipPresent[3] = true;
        setResponse(0, 20, 0x00);
        setResponse(3, 30, 0x00);
        fakeBusTaken = false;
        fakeBusyPolls = 0;
        fakePendingChip = -1;

        blockingReads = 0;
        started.clear();
        resetTempSensorConfig();
        temperatureInit();

        // One full round, so every test starts from 20.0 C / 30.0 C whatever ran before it
        wake();
        park();
        started.clear();
        refusedStarts = 0;
    }

    void TearDown() override {
        // The protothread keeps its state between tests, leave it in its sleep
        fakeBusTaken = false;
        fakeBusyPolls = 0;
        park();
    }

    // Runs the task until it sleeps between two rounds
    void park() {
        for (int i = 0; i < 4 * MAX_TEMP_SENSORS; i++) {
            temperatureUpdate();
        }
    }

    // Ends the sleep; the next task run starts a round with config slot 0
    void wake() {
        fakeMillis += 101;
    }

    int16_t value(int slot) {
        int16_t temperature;
        getSensorTemperature(slot, &temperature);
        return temperature;
    }

    bool valid(int slot) {
        int16_t temperature;
        return getSensorTemperature(slot, &temperature);
    }
};

TEST_F(Lm75Async, DetectionIsBlockingAndFindsOnlyAcknowledgingChips)
{
    // SetUp ran temperatureInit(): one read for each fitted chip, five tries for each of the six missing
    EXPECT_EQ(2 + 6 * 5, blockingReads);

    EXPECT_EQ(TEMP_SENSOR_LM75, tempSensorConfig(SLOT_CHIP_0)->type);
    EXPECT_EQ(0u, tempSensorConfig(SLOT_CHIP_0)->address);
    EXPECT_EQ(TEMP_SENSOR_LM75, tempSensorConfig(SLOT_CHIP_3)->type);
    EXPECT_EQ(3u, tempSensorConfig(SLOT_CHIP_3)->address);
    EXPECT_EQ(TEMP_SENSOR_NONE, tempSensorConfig(2)->type);
}

TEST_F(Lm75Async, ReadLeavesTheTaskWhileTheTransferIsOnTheBus)
{
    setResponse(0, 25, 0x80);       // 25.5 C
    fakeBusyPolls = 3;

    wake();
    temperatureUpdate();
    ASSERT_EQ(1u, started.size());
    EXPECT_EQ(0, started[0]);
    EXPECT_EQ(200, value(SLOT_CHIP_0));     // still the value of the previous round

    temperatureUpdate();
    temperatureUpdate();
    EXPECT_EQ(1u, started.size());
    EXPECT_EQ(200, value(SLOT_CHIP_0));

    temperatureUpdate();                    // transfer over, parsed
    EXPECT_EQ(255, value(SLOT_CHIP_0));
    EXPECT_TRUE(valid(SLOT_CHIP_0));
    EXPECT_EQ(1u, started.size());          // the next sensor waits for the next task run
    EXPECT_EQ(0, blockingReads - (2 + 6 * 5));
}

TEST_F(Lm75Async, EverySensorHasItsOwnResult)
{
    setResponse(0, 0xE7, 0x00);     // -25.0 C
    setResponse(3, 0xFF, 0x80);     // -0.5 C

    wake();
    park();

    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(0, started[0]);
    EXPECT_EQ(3, started[1]);
    EXPECT_EQ(-250, value(SLOT_CHIP_0));
    EXPECT_EQ(-5, value(SLOT_CHIP_3));
    EXPECT_TRUE(valid(SLOT_CHIP_0));
    EXPECT_TRUE(valid(SLOT_CHIP_3));
}

TEST_F(Lm75Async, AllEightAddressesAreRead)
{
    for (int chip = 0; chip < LM75_COUNT; chip++) {
        chipPresent[chip] = true;
        setResponse(chip, 10 + chip, 0x00);
    }
    resetTempSensorConfig();
    temperatureInit();

    wake();
    park();

    ASSERT_EQ((size_t)LM75_COUNT, started.size());
    for (int chip = 0; chip < LM75_COUNT; chip++) {
        EXPECT_EQ(chip, started[chip]);
        EXPECT_TRUE(valid(chip));
        EXPECT_EQ((10 + chip) * 10, value(chip));
    }
}

TEST_F(Lm75Async, SlotWithoutDetectedChipIsSkipped)
{
    // A slot kept in the configuration for a chip that did not answer at boot
    tempSensorConfigMutable(2)->type = TEMP_SENSOR_LM75;
    tempSensorConfigMutable(2)->address = 5;

    wake();
    park();

    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(0, started[0]);
    EXPECT_EQ(3, started[1]);
    EXPECT_FALSE(valid(2));
    EXPECT_TRUE(valid(SLOT_CHIP_3));
}

TEST_F(Lm75Async, OneRoundPerSleep)
{
    wake();
    park();
    EXPECT_EQ(2u, started.size());

    park();                                 // asleep: nothing more goes out
    EXPECT_EQ(2u, started.size());

    wake();
    park();
    EXPECT_EQ(4u, started.size());
}

TEST_F(Lm75Async, FailedTransferInvalidatesOnlyThatSensor)
{
    chipPresent[0] = false;                 // unplugged after boot
    setResponse(0, 99, 0x00);
    setResponse(3, 31, 0x00);

    wake();
    park();

    EXPECT_EQ(2u, started.size());
    EXPECT_FALSE(valid(SLOT_CHIP_0));
    EXPECT_EQ(200, value(SLOT_CHIP_0));     // last good value kept, nothing parsed
    EXPECT_TRUE(valid(SLOT_CHIP_3));
    EXPECT_EQ(310, value(SLOT_CHIP_3));

    chipPresent[0] = true;                  // back again
    wake();
    park();
    EXPECT_TRUE(valid(SLOT_CHIP_0));
    EXPECT_EQ(990, value(SLOT_CHIP_0));
}

TEST_F(Lm75Async, BusyBusIsRetried)
{
    setResponse(0, 21, 0x00);
    fakeBusTaken = true;

    wake();
    for (int i = 0; i < 3; i++) {
        temperatureUpdate();
        fakeMillis += 1;
    }
    EXPECT_EQ(3, refusedStarts);
    EXPECT_EQ(0u, started.size());
    EXPECT_TRUE(valid(SLOT_CHIP_0));        // not given up yet

    fakeBusTaken = false;
    temperatureUpdate();
    ASSERT_EQ(1u, started.size());
    EXPECT_EQ(0, started[0]);
    EXPECT_EQ(210, value(SLOT_CHIP_0));
    EXPECT_TRUE(valid(SLOT_CHIP_0));
}

TEST_F(Lm75Async, BusBusyForTooLongGivesUpOnTheSensor)
{
    setResponse(0, 21, 0x00);
    setResponse(3, 32, 0x00);
    fakeBusTaken = true;

    wake();
    int heldMs = 0;
    for (; heldMs < 30; heldMs++) {
        temperatureUpdate();
        if (!valid(SLOT_CHIP_0)) {
            break;
        }
        fakeMillis += 1;
    }
    EXPECT_EQ(21, heldMs);                  // still waiting at 20 ms, given up on the first run after that
    EXPECT_FALSE(valid(SLOT_CHIP_0));
    EXPECT_EQ(200, value(SLOT_CHIP_0));
    EXPECT_EQ(0u, started.size());

    fakeBusTaken = false;                   // the round goes on with the next sensor
    park();
    ASSERT_EQ(1u, started.size());
    EXPECT_EQ(3, started[0]);
    EXPECT_EQ(320, value(SLOT_CHIP_3));
}

TEST_F(Lm75Async, BusFreedAfterTheDeadlineDoesNotStartALateRead)
{
    setResponse(0, 21, 0x00);
    setResponse(3, 32, 0x00);
    fakeBusTaken = true;

    wake();
    temperatureUpdate();                    // 0 ms
    fakeMillis += 10;
    temperatureUpdate();                    // 10 ms
    fakeMillis += 10;
    temperatureUpdate();                    // 20 ms, the last try
    EXPECT_EQ(3, refusedStarts);
    EXPECT_TRUE(valid(SLOT_CHIP_0));        // still waiting

    fakeMillis += 10;
    fakeBusTaken = false;                   // the bus is free again, but the time is up
    temperatureUpdate();                    // 30 ms
    EXPECT_FALSE(valid(SLOT_CHIP_0));
    EXPECT_EQ(200, value(SLOT_CHIP_0));
    EXPECT_EQ(3, refusedStarts);

    park();                                 // the round went on with the next sensor
    ASSERT_EQ(1u, started.size());
    EXPECT_EQ(3, started[0]);
    EXPECT_EQ(320, value(SLOT_CHIP_3));
}

TEST_F(Lm75Async, SlotMovedToAnotherChipDuringTheTransferDropsTheResult)
{
    setResponse(0, 25, 0x00);
    fakeBusyPolls = 3;             // the starting run takes the first one

    wake();
    temperatureUpdate();
    ASSERT_EQ(1u, started.size());
    EXPECT_EQ(0, started[0]);

    tempSensorConfigMutable(SLOT_CHIP_0)->address = 3;      // the configurator edits the slot

    temperatureUpdate();
    temperatureUpdate();
    EXPECT_EQ(0, fakePendingChip);          // the transfer of the old chip is still waited for
    temperatureUpdate();
    EXPECT_EQ(-1, fakePendingChip);
    EXPECT_FALSE(valid(SLOT_CHIP_0));       // chip 0 answered 25.0 C, it is not the slot's sensor any more
    EXPECT_EQ(200, value(SLOT_CHIP_0));

    park();
    wake();
    park();                                 // the next round reads the slot's new chip
    EXPECT_TRUE(valid(SLOT_CHIP_0));
    EXPECT_EQ(300, value(SLOT_CHIP_0));
}

TEST_F(Lm75Async, SlotDisabledDuringTheTransferDropsTheResult)
{
    setResponse(0, 25, 0x00);
    fakeBusyPolls = 1;

    wake();
    temperatureUpdate();
    ASSERT_EQ(1u, started.size());

    tempSensorConfigMutable(SLOT_CHIP_0)->type = TEMP_SENSOR_NONE;

    temperatureUpdate();
    temperatureUpdate();
    EXPECT_EQ(-1, fakePendingChip);
    EXPECT_FALSE(valid(SLOT_CHIP_0));
    EXPECT_EQ(200, value(SLOT_CHIP_0));
}

TEST_F(Lm75Async, SlotChangedWhileTheStartIsRefusedIsNotStarted)
{
    setResponse(0, 25, 0x00);
    fakeBusTaken = true;

    wake();
    temperatureUpdate();
    EXPECT_EQ(1, refusedStarts);

    tempSensorConfigMutable(SLOT_CHIP_0)->address = 5;      // no chip was detected there
    fakeBusTaken = false;
    fakeMillis += 10;

    park();
    EXPECT_EQ(1, refusedStarts);
    ASSERT_EQ(1u, started.size());          // only the other slot was read, chip 0 never
    EXPECT_EQ(3, started[0]);
    EXPECT_FALSE(valid(SLOT_CHIP_0));
    EXPECT_EQ(200, value(SLOT_CHIP_0));
}

TEST_F(Lm75Async, TheDeadlineSurvivesAWrapOfTheMillisecondCounter)
{
    // Walk the clock up in steps the task's own sleep can follow, a round is run and parked after each
    fakeMillis = 0x60000000;
    park();
    fakeMillis = 0xC0000000;
    park();
    fakeMillis = UINT32_MAX - 110;
    park();
    started.clear();

    setResponse(0, 21, 0x00);
    fakeBusTaken = true;
    wake();                                 // the round starts 9 ms before the counter wraps

    temperatureUpdate();                    // 0 ms
    fakeMillis += 10;
    temperatureUpdate();                    // 10 ms, the counter has wrapped
    EXPECT_LT(fakeMillis, 10u);
    EXPECT_EQ(2, refusedStarts);
    EXPECT_TRUE(valid(SLOT_CHIP_0));        // not given up early

    fakeBusTaken = false;
    fakeMillis += 10;
    temperatureUpdate();                    // 20 ms, still inside the window
    park();
    EXPECT_TRUE(valid(SLOT_CHIP_0));
    EXPECT_EQ(210, value(SLOT_CHIP_0));
}
