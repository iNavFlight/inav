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

// The IST8310 driver against a fake chip, driven the way compassUpdate() drives a readStart driver: a sample is the
// read of STAT1 to CNTRL3, the setup writes when due, the trigger of the next single measurement, then read().
// Transfers complete at once.

#include <cstdint>
#include <cstring>

extern "C" {
#include "platform.h"

#include "common/axis.h"
#include "drivers/bus.h"
#include "drivers/time.h"
#include "drivers/compass/compass.h"
#include "drivers/compass/compass_ist8310.h"
}

#include "gtest/gtest.h"

#define REG_WHOAMI  0x00
#define REG_STAT1   0x02
#define REG_DATA    0x03
#define REG_CNTRL1  0x0A
#define REG_CNTRL2  0x0B
#define REG_CNTRL3  0x0D
#define CNTRL3_16BIT 0x70
#define ODR_SINGLE  0x01

extern "C" {

static uint8_t regs[256];
static bool supports16Bit;      // a chip without 16 bit keeps CNTRL3 at 0
static bool measures;           // a chip that stopped measuring ignores the trigger
static bool stuck;              // a chip in a state only a soft reset clears ignores the trigger
static int resets;
static int field[XYZ_AXIS_COUNT];   // mG
static int cntrl3Writes;
static int triggers;
static int refusedReg;          // a register whose writes the chip does not acknowledge, -1 for none
static bool transferFailed;
static busDevice_t dev;

static void chipReset(void)
{
    memset(regs, 0, sizeof(regs));
    regs[REG_WHOAMI] = 0x10;
    stuck = false;
}

static void chipWrite(uint8_t reg, uint8_t value)
{
    if (reg == refusedReg) {
        transferFailed = true;
        return;
    }
    if (reg == REG_CNTRL2 && (value & 0x01)) {
        resets++;
        chipReset();
        return;
    }
    if (reg == REG_CNTRL3) {
        cntrl3Writes++;
        regs[REG_CNTRL3] = supports16Bit ? value : 0;
        return;
    }
    regs[reg] = value;
    if (reg == REG_CNTRL1 && value == ODR_SINGLE) {
        triggers++;
        if (measures && !stuck) {
            const bool is16Bit = (regs[REG_CNTRL3] & CNTRL3_16BIT) == CNTRL3_16BIT;
            for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
                const int16_t counts = is16Bit ? field[axis] * 4 / 3 : field[axis] / 3;
                regs[REG_DATA + 2 * axis] = counts & 0xFF;
                regs[REG_DATA + 2 * axis + 1] = (counts >> 8) & 0xFF;
            }
            regs[REG_STAT1] |= 0x01;
        }
        regs[REG_CNTRL1] = 0;   // back to stand-by once measured
    }
}

static void chipRead(uint8_t reg, uint8_t *data, uint8_t length)
{
    memcpy(data, &regs[reg], length);
    if (reg <= REG_DATA + 5 && reg + length > REG_DATA) {
        regs[REG_STAT1] &= ~0x01;   // reading the data clears DRDY
    }
}

busDevice_t * busDeviceInit(busType_e, devHardwareType_e hw, uint8_t, resourceOwner_e)
{
    return hw == DEVHW_IST8310_0 ? &dev : NULL;
}
void busDeviceDeInit(busDevice_t *) {}
bool busRead(const busDevice_t *, uint8_t reg, uint8_t *data) { chipRead(reg, data, 1); return true; }
bool busWrite(const busDevice_t *, uint8_t reg, uint8_t data)
{
    chipWrite(reg, data);
    const bool acknowledged = !transferFailed;
    transferFailed = false;
    return acknowledged;
}
bool busReadBufStart(const busDevice_t *, uint8_t reg, uint8_t *data, uint8_t length) { chipRead(reg, data, length); return true; }
bool busWriteStart(const busDevice_t *, uint8_t reg, uint8_t data) { chipWrite(reg, data); return true; }
void delay(timeMs_t) {}

}

class Ist8310Test : public ::testing::Test {
protected:
    magDev_t mag;

    void SetUp() override
    {
        memset(&mag, 0, sizeof(mag));
        chipReset();
        supports16Bit = true;
        measures = true;
        field[X] = 300;
        field[Y] = -600;
        field[Z] = 900;
        cntrl3Writes = 0;
        triggers = 0;
        resets = 0;
        refusedReg = -1;
        transferFailed = false;
        ASSERT_TRUE(ist8310Detect(&mag));
        ASSERT_TRUE(mag.init(&mag));
        ASSERT_EQ(CNTRL3_16BIT, regs[REG_CNTRL3] & CNTRL3_16BIT);
        ASSERT_EQ(1, triggers);

        // The driver keeps its miss count and setup wait across tests: a good sample brings both to rest
        ASSERT_TRUE(sample());
        cntrl3Writes = 0;
        triggers = 0;
        resets = 0;
    }

    // One sample as compassUpdate() takes it; returns what read() says, false for a sample the bus ended
    bool sample()
    {
        EXPECT_EQ(BUS_READ_STEP_NEXT, mag.readStart(&mag, true));
        int steps = 0;
        busReadStepResult_e result;
        do {
            result = mag.readStart(&mag, false);
            if (transferFailed) {
                transferFailed = false;
                return false;   // compassUpdate() zeroes the vector and skips read()
            }
        } while (result == BUS_READ_STEP_NEXT && ++steps < 10);
        EXPECT_EQ(BUS_READ_STEP_LAST, result);
        return mag.read(&mag);
    }

    void expectField(int x, int y, int z)
    {
        EXPECT_EQ(x, mag.magADCRaw[X]);
        EXPECT_EQ(-y, mag.magADCRaw[Y]);    // the driver turns the chip's left-handed frame into INAV's
        EXPECT_EQ(z, mag.magADCRaw[Z]);
    }
};

TEST_F(Ist8310Test, SixteenBitSampleInMilliGauss)
{
    EXPECT_TRUE(sample());
    expectField(300, -600, 900);
}

// A quarter of 3 mG per count, rounded to the nearest mG both ways
TEST_F(Ist8310Test, SixteenBitCountsRoundToTheNearestMilliGauss)
{
    field[X] = 301;
    field[Y] = -301;
    field[Z] = 299;
    EXPECT_TRUE(sample());
    EXPECT_TRUE(sample());
    expectField(301, -301, 299);
}

// The same field in mG at 14 bit: stored calibrations stay valid whichever way the chip measured
TEST_F(Ist8310Test, FourteenBitChipGivesTheSameMilliGauss)
{
    supports16Bit = false;
    chipReset();
    ASSERT_TRUE(mag.init(&mag));
    cntrl3Writes = 0;

    for (int i = 0; i < 25; i++) {
        EXPECT_TRUE(sample()) << "sample " << i;
        if (i == 9 || i == 10) {
            EXPECT_EQ(i == 9 ? 1 : 2, cntrl3Writes) << "sample " << i;    // set up again every 10 samples, not on each
        }
    }
    expectField(300, -600, 900);
    EXPECT_EQ(3, cntrl3Writes);
}

// A chip that refuses a setup write still measures at 14 bit: one sample in ten is lost, not each
TEST_F(Ist8310Test, RefusedSetupWriteIsRetriedEveryTenSamples)
{
    supports16Bit = false;
    refusedReg = REG_CNTRL3;
    chipReset();
    ASSERT_TRUE(mag.init(&mag));

    int lost = 0;
    for (int i = 0; i < 21; i++) {
        const bool ok = sample();
        EXPECT_EQ(i % 10 != 0, ok) << "sample " << i;
        lost += !ok;
    }
    EXPECT_EQ(3, lost);
    expectField(300, -600, 900);
}

// A supply dip puts the chip back at its defaults in stand-by: set up again before the trigger, and no failure
TEST_F(Ist8310Test, ResetChipIsSetUpAgainAndMeasures)
{
    chipReset();
    field[X] = 450;

    const int triggersBefore = triggers;
    EXPECT_TRUE(sample());          // no DRDY, CNTRL3 at 14 bit: the setup goes out, then the trigger
    EXPECT_EQ(triggersBefore + 1, triggers);
    EXPECT_EQ(CNTRL3_16BIT, regs[REG_CNTRL3] & CNTRL3_16BIT);
    EXPECT_EQ(0x24, regs[0x41]);    // averaging
    EXPECT_EQ(0xC0, regs[0x42]);    // pulse duration
    expectField(300, -600, 900);    // nothing new yet

    EXPECT_TRUE(sample());
    expectField(450, -600, 900);
}

// A chip that stopped measuring would otherwise look healthy with frozen values
TEST_F(Ist8310Test, ChipThatStopsMeasuringFailsAfterFiveSamples)
{
    measures = false;
    EXPECT_TRUE(sample());          // the measurement triggered before it stopped

    for (int i = 0; i < 4; i++) {
        EXPECT_TRUE(sample()) << "miss " << i + 1;
    }
    EXPECT_FALSE(sample());
    EXPECT_FALSE(sample());
    expectField(300, -600, 900);

    measures = true;
    field[Z] = 1200;
    EXPECT_FALSE(sample());         // this read's data was never measured; its trigger is the first that counts
    EXPECT_TRUE(sample());
    expectField(300, -600, 1200);
}

// A chip stuck where it ignores the trigger is reset after three silent samples, before the read fails, and measures again
TEST_F(Ist8310Test, StuckChipIsResetBeforeTheReadFails)
{
    stuck = true;
    for (int i = 0; i < 8; i++) {
        EXPECT_TRUE(sample()) << "sample " << i;
    }
    EXPECT_EQ(1, resets);
    EXPECT_EQ(CNTRL3_16BIT, regs[REG_CNTRL3] & CNTRL3_16BIT);
    field[Z] = 1200;
    EXPECT_TRUE(sample());
    EXPECT_TRUE(sample());
    expectField(300, -600, 1200);
}

// A chip a reset doesn't bring back is reset again every 10 silent samples, and reported failed meanwhile
TEST_F(Ist8310Test, SilentChipIsResetEverySecond)
{
    measures = false;
    EXPECT_TRUE(sample());          // the measurement triggered before it stopped
    for (int i = 1; i <= 25; i++) {
        EXPECT_EQ(i < 5, sample()) << "miss " << i;
    }
    EXPECT_EQ(3, resets);           // at the 3rd, 13th and 23rd miss
}

// A reset the bus fails is tried again ten silent samples later
TEST_F(Ist8310Test, ResetTheBusFailsIsTriedAgain)
{
    stuck = true;
    refusedReg = REG_CNTRL2;
    const bool expected[] = { true, true, true, false, true, true, false, false, false, false,
                              false, false, false, false, false, false, true };
    for (unsigned i = 0; i < sizeof(expected); i++) {
        EXPECT_EQ(expected[i], sample()) << "sample " << i;
        if (i == 3) {
            refusedReg = -1;    // only the first reset write fails
        }
    }
    EXPECT_EQ(1, resets);
    expectField(300, -600, 900);
}

TEST_F(Ist8310Test, SampleOutsideTheRangeIsDropped)
{
    field[X] = 20000;               // past the 16000 mG of X and Y: only a corrupt sample reads like this
    EXPECT_TRUE(sample());
    EXPECT_TRUE(sample());
    expectField(300, -600, 900);
}
