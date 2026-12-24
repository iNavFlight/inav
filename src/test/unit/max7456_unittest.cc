/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify this software
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation, either version 3 of the License, or (at your option) any
 * later version.
 *
 * INAV is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR
 * A PARTICULAR PURPOSE. See the GNU General Public License for more details.
 */

#include "gtest/gtest.h"

extern "C" {
    #include <stdbool.h>
    #include <stdint.h>
    #include <string.h>

    #include "drivers/bus.h"
    #include "drivers/max7456.h"
    #include "drivers/osd.h"
    #include "drivers/time.h"

    uint16_t osdCharacterGridBuffer[OSD_CHARACTER_GRID_BUFFER_SIZE];
}

#define REG_CMDO        0xC0
#define REG_STAT        0xA0
#define STAT_NVR_BUSY   0x20

static busDevice_t fakeBusDevice;
static bool chipResponds;
static timeMs_t busyUntil;
static timeMs_t now;

// Every bus access takes 1ms, to let time pass while the driver polls
extern "C" {
    timeMs_t millis(void)
    {
        return now;
    }

    timeUs_t micros(void)
    {
        return now * 1000;
    }

    busDevice_t *busDeviceInit(busType_e, devHardwareType_e, uint8_t, resourceOwner_e)
    {
        return &fakeBusDevice;
    }

    void busSetSpeed(const busDevice_t *, busSpeed_e)
    {
    }

    bool busWrite(const busDevice_t *, uint8_t, uint8_t)
    {
        now++;
        return true;
    }

    bool busTransfer(const busDevice_t *, uint8_t *, const uint8_t *, int)
    {
        now++;
        return true;
    }

    // MISO stays high when the chip doesn't respond, so every register reads 0xFF
    bool busRead(const busDevice_t *, uint8_t reg, uint8_t *data)
    {
        now++;
        if (!chipResponds) {
            *data = 0xFF;
        } else if (reg == REG_STAT) {
            *data = now < busyUntil ? STAT_NVR_BUSY : 0;
        } else {
            *data = reg == REG_CMDO ? 0x42 : 0;
        }
        return true;
    }
}

class Max7456Test : public ::testing::Test
{
protected:
    void init(bool responds)
    {
        now = 0;
        busyUntil = 0;
        chipResponds = responds;
        memset(&chr, 0, sizeof(chr));
        max7456Init(VIDEO_SYSTEM_AUTO);
        start = now;
    }

    osdCharacter_t chr;
    timeMs_t start;
};

TEST_F(Max7456Test, NvmReadGivesUpWhenChipDoesNotRespond)
{
    init(false);

    EXPECT_FALSE(max7456ReadNvm(255, &chr));
    EXPECT_LT(now - start, 100u);
    EXPECT_EQ(0, chr.data[0]);
}

TEST_F(Max7456Test, NvmWriteFailsWhenChipDoesNotRespond)
{
    init(false);

    EXPECT_FALSE(max7456WriteNvm(0, &chr));
    EXPECT_LT(now - start, 100u);
}

TEST_F(Max7456Test, NvmReadReturnsTheCharacter)
{
    init(true);

    EXPECT_TRUE(max7456ReadNvm(255, &chr));
    EXPECT_EQ(0x42, chr.data[0]);
    EXPECT_EQ(0x42, chr.data[OSD_CHAR_VISIBLE_BYTES - 1]);
}

TEST_F(Max7456Test, NvmWriteWaitsUntilTheChipIsDone)
{
    init(true);
    busyUntil = now + 20;

    EXPECT_TRUE(max7456WriteNvm(0, &chr));
    EXPECT_GE(now, busyUntil);
}
