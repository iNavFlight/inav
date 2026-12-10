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

// The ICM426xx driver (detect, then init) against a fake chip with register banks and a soft reset

#include <cstdint>
#include <cstring>
#include <vector>

extern "C" {
#include "platform.h"

#include "common/log.h"
#include "common/utils.h"
#include "drivers/time.h"
#include "drivers/bus.h"
#include "drivers/accgyro/accgyro.h"
#include "drivers/accgyro/accgyro_mpu.h"
#include "drivers/accgyro/accgyro_icm42605.h"
}

#include "gtest/gtest.h"

enum {
    REG_DEVICE_CONFIG = 0x11,
    REG_INT_CONFIG = 0x14,
    REG_INTF_CONFIG1 = 0x4D,
    REG_PWR_MGMT0 = 0x4E,
    REG_GYRO_CONFIG0 = 0x4F,
    REG_ACCEL_CONFIG0 = 0x50,
    REG_GYRO_ACCEL_CONFIG0 = 0x52,
    REG_INT_CONFIG0 = 0x63,
    REG_INT_CONFIG1 = 0x64,
    REG_INT_SOURCE0 = 0x65,
    REG_WHO_AM_I = 0x75,
    REG_BANK_SEL = 0x76,
};

typedef struct {
    uint8_t bank;
    uint8_t reg;
    uint8_t value;
    uint8_t pwrMgmt0;       // PWR_MGMT0 when the write arrived
    unsigned atMs;
} chipWrite_t;

static uint8_t regs[5][128];
static uint8_t bank;
static uint8_t whoAmI;
static bool present;
static int resets;
static unsigned delayMs;
static unsigned msSinceReset;
static int accessesTooSoon;             // within 1 ms of power-up or of a soft reset
static int foreignBankSel;              // what 0x76 reads on another chip, -1 for an ICM426xx
static int failingResets;               // soft reset writes the bus reports as failed
static bool failedResetReachesChip;
static std::vector<chipWrite_t> writes;
static busDevice_t fakeDev;
static uint32_t scratchpad[(BUS_SCRATCHPAD_MEMORY_SIZE + 3) / 4];

static void chipReset(void)
{
    memset(regs, 0, sizeof(regs));
    bank = 0;
    regs[0][REG_INT_CONFIG1] = 0x10;    // INT_ASYNC_RESET set, as after power-up
    regs[0][REG_INTF_CONFIG1] = 0x91;
    regs[0][REG_WHO_AM_I] = whoAmI;
}

extern "C" {

busDevice_t * busDeviceInit(busType_e bus, devHardwareType_e hw, uint8_t tag, resourceOwner_e owner)
{
    UNUSED(bus); UNUSED(hw); UNUSED(tag); UNUSED(owner);
    return &fakeDev;
}

busDevice_t * busDeviceOpen(busType_e bus, devHardwareType_e hw, uint8_t tag)
{
    UNUSED(bus); UNUSED(hw); UNUSED(tag);
    return &fakeDev;
}

void busDeviceDeInit(busDevice_t *dev)
{
    UNUSED(dev);
}

void * busDeviceGetScratchpadMemory(const busDevice_t *dev)
{
    UNUSED(dev);
    return scratchpad;
}

void busSetSpeed(const busDevice_t *dev, busSpeed_e speed)
{
    UNUSED(dev); UNUSED(speed);
}

bool busWrite(const busDevice_t *dev, uint8_t reg, uint8_t data)
{
    UNUSED(dev);
    writes.push_back({ bank, reg, data, regs[0][REG_PWR_MGMT0], delayMs });
    if (!present) {
        return true;
    }
    if (msSinceReset < 1) {
        accessesTooSoon++;
    }
    const bool isReset = bank == 0 && reg == REG_DEVICE_CONFIG && (data & 1);
    const bool fails = isReset && failingResets > 0;
    if (fails) {
        failingResets--;
        if (!failedResetReachesChip) {
            return false;
        }
    }
    if (reg == REG_BANK_SEL) {
        bank = data & 7;                // reachable from every bank
    } else if (isReset) {
        chipReset();
        resets++;
        msSinceReset = 0;
    } else {
        regs[bank][reg & 0x7F] = data;
    }
    return !fails;
}

bool busRead(const busDevice_t *dev, uint8_t reg, uint8_t *data)
{
    UNUSED(dev);
    if (present && msSinceReset < 1) {
        accessesTooSoon++;
    }
    if (!present) {
        *data = 0xFF;
    } else if (reg == REG_BANK_SEL) {
        *data = foreignBankSel >= 0 ? foreignBankSel : bank;
    } else {
        *data = regs[bank][reg & 0x7F];
    }
    return true;
}

bool busReadBuf(const busDevice_t *dev, uint8_t reg, uint8_t *data, uint8_t length)
{
    for (uint8_t i = 0; i < length; i++) {
        busRead(dev, reg + i, &data[i]);
    }
    return true;
}

void delay(timeMs_t ms)
{
    delayMs += ms;
    msSinceReset += ms;
}

// chooseGyroConfig() in accgyro.c logs its choice
void _logf(logTopic_e topic, unsigned level, const char *fmt, ...)
{
    UNUSED(topic); UNUSED(level); UNUSED(fmt);
}

} // extern "C"

class Icm426xxTest : public ::testing::Test {
protected:
    gyroDev_t gyro;

    void SetUp() override
    {
        memset(&gyro, 0, sizeof(gyro));
        memset(scratchpad, 0, sizeof(scratchpad));
        gyro.lpf = GYRO_LPF_256HZ;
        gyro.requestedSampleIntervalUs = 250;
        present = true;
        resets = 0;
        delayMs = 0;
        msSinceReset = 1000;
        accessesTooSoon = 0;
        foreignBankSel = -1;
        failingResets = 0;
        failedResetReachesChip = false;
        writes.clear();
    }

    void powerUp(uint8_t id)
    {
        whoAmI = id;
        chipReset();
        msSinceReset = 0;
    }

    void detectAndInit(void)
    {
        ASSERT_TRUE(icm42605GyroDetect(&gyro));
        writes.clear();
        delayMs = 0;
        gyro.initFn(&gyro);
    }
};

TEST_F(Icm426xxTest, DetectsEachChipQuickly)
{
    const uint8_t ids[] = { ICM42605_WHO_AM_I_CONST, ICM42686P_WHO_AM_I_CONST, ICM42688P_WHO_AM_I_CONST,
                            IIM42652_WHO_AM_I_CONST, IIM42653_WHO_AM_I_CONST };
    for (uint8_t id : ids) {
        powerUp(id);
        delayMs = 0;
        resets = 0;
        EXPECT_TRUE(icm42605GyroDetect(&gyro)) << std::hex << (int)id;
        EXPECT_EQ(1, resets);
        EXPECT_LE(delayMs, 2u);
    }
    EXPECT_EQ(0, accessesTooSoon);
}

// After a warm restart in the middle of the setup the chip can still sit on bank 1 to 4
TEST_F(Icm426xxTest, ChipLeftOnAnotherBankIsFound)
{
    for (uint8_t leftOn = 1; leftOn <= 4; leftOn++) {
        powerUp(ICM42688P_WHO_AM_I_CONST);
        msSinceReset = 1000;
        bank = leftOn;
        regs[0][REG_PWR_MGMT0] = 0x0F;  // and still running
        resets = 0;

        ASSERT_TRUE(icm42605GyroDetect(&gyro)) << (int)leftOn;
        EXPECT_EQ(1, resets);
        EXPECT_EQ(0, bank);
        EXPECT_EQ(0, regs[0][REG_PWR_MGMT0]);
    }
}

// Another chip on the chip select, probed after the ICM426xx: no write unless its 0x76 reads 1 to 4
TEST_F(Icm426xxTest, OtherChipIsNotWrittenTo)
{
    const uint8_t bankSelValues[] = { 0x00, 0x05, 0x80, 0xFE };
    for (uint8_t value : bankSelValues) {
        powerUp(0x00);
        foreignBankSel = value;
        writes.clear();
        delayMs = 0;

        EXPECT_FALSE(icm42605GyroDetect(&gyro)) << std::hex << (int)value;
        EXPECT_TRUE(writes.empty());
        EXPECT_LE(delayMs, 20u);
    }
}

// The bus reports the soft reset as failed: it is sent again, whether or not it reached the chip
TEST_F(Icm426xxTest, FailedResetIsSentAgain)
{
    for (bool reachesChip : { false, true }) {
        powerUp(ICM42688P_WHO_AM_I_CONST);
        msSinceReset = 1000;
        failingResets = 2;
        failedResetReachesChip = reachesChip;
        resets = 0;

        EXPECT_TRUE(icm42605GyroDetect(&gyro)) << reachesChip;
        EXPECT_EQ(reachesChip ? 3 : 1, resets);
        EXPECT_EQ(0, failingResets);
    }
    EXPECT_EQ(0, accessesTooSoon);
}

TEST_F(Icm426xxTest, ResetThatNeverGoesThroughIsNotDetected)
{
    powerUp(ICM42688P_WHO_AM_I_CONST);
    msSinceReset = 1000;
    failingResets = 1000;
    delayMs = 0;

    EXPECT_FALSE(icm42605GyroDetect(&gyro));
    EXPECT_LE(delayMs, 20u);
}

TEST_F(Icm426xxTest, AbsentChipIsGivenUpQuickly)
{
    present = false;

    EXPECT_FALSE(icm42605GyroDetect(&gyro));
    EXPECT_TRUE(writes.empty());
    EXPECT_LE(delayMs, 20u);
}

TEST_F(Icm426xxTest, NothingButRateAndRangeChangesWhileTheSensorsRun)
{
    powerUp(ICM42688P_WHO_AM_I_CONST);
    ASSERT_TRUE(icm42605GyroDetect(&gyro));
    regs[0][REG_PWR_MGMT0] = 0x0F;      // the init turns the sensors off itself, not trusting the reset
    writes.clear();
    delayMs = 0;
    gyro.initFn(&gyro);

    ASSERT_FALSE(writes.empty());
    for (const chipWrite_t &w : writes) {
        if (w.pwrMgmt0 & 0x0F) {
            // The bank pointer too, to reach PWR_MGMT0
            const bool allowed = w.reg == REG_BANK_SEL || (w.bank == 0 && (w.reg == REG_PWR_MGMT0 || w.reg == REG_GYRO_CONFIG0 || w.reg == REG_ACCEL_CONFIG0));
            EXPECT_TRUE(allowed) << "bank " << (int)w.bank << " reg 0x" << std::hex << (int)w.reg << " written with the sensors on";
        }
    }
    EXPECT_EQ(REG_PWR_MGMT0, writes.back().reg);
    EXPECT_EQ(0x0F, regs[0][REG_PWR_MGMT0]);    // gyro and accelerometer in low noise mode, temperature on
    EXPECT_GE(delayMs - writes.back().atMs, 30u);  // gyro start-up time after the last write
    EXPECT_EQ(0, accessesTooSoon);
}

TEST_F(Icm426xxTest, Icm42688pRegisters)
{
    powerUp(ICM42688P_WHO_AM_I_CONST);
    detectAndInit();

    EXPECT_EQ(250u, gyro.sampleRateIntervalUs);
    EXPECT_EQ(0x04, regs[0][REG_GYRO_CONFIG0]);         // 2000 dps, 4 kHz
    EXPECT_EQ(0x04, regs[0][REG_ACCEL_CONFIG0]);        // 16 g, 4 kHz
    EXPECT_EQ(0xFF, regs[0][REG_GYRO_ACCEL_CONFIG0]);   // low latency UI filters
    EXPECT_EQ(6, regs[1][0x0C]);                        // 258 Hz gyro AAF
    EXPECT_EQ(36, regs[1][0x0D]);
    EXPECT_EQ(10 << 4, regs[1][0x0E]);
    EXPECT_EQ(6 << 1, regs[2][0x03]);                   // 258 Hz accelerometer AAF
    EXPECT_EQ(36, regs[2][0x04]);
    EXPECT_EQ(10 << 4, regs[2][0x05]);
    EXPECT_EQ(0x03, regs[0][REG_INT_CONFIG]);           // INT1 pulsed, push-pull, active high
    EXPECT_EQ(0x00, regs[0][REG_INT_CONFIG0]);
    EXPECT_EQ(0x08, regs[0][REG_INT_SOURCE0]);          // data ready on INT1
    EXPECT_EQ(0x60, regs[0][REG_INT_CONFIG1]);          // 8 us pulses, no deassert time, async reset off
    EXPECT_EQ(0x51, regs[0][REG_INTF_CONFIG1]);         // AFSR off
    EXPECT_EQ(0, bank);
}

TEST_F(Icm426xxTest, Icm42605Filters)
{
    powerUp(ICM42605_WHO_AM_I_CONST);
    detectAndInit();

    EXPECT_EQ(0x04, regs[0][REG_GYRO_CONFIG0]);
    EXPECT_EQ(21, regs[1][0x0C]);                       // 249 Hz, the closest the 42605 has
    EXPECT_EQ(440 & 0xFF, regs[1][0x0D]);
    EXPECT_EQ((440 >> 8) | (6 << 4), regs[1][0x0E]);
    EXPECT_EQ(21 << 1, regs[2][0x03]);
}

TEST_F(Icm426xxTest, Icm42686pUses2000dps)
{
    powerUp(ICM42686P_WHO_AM_I_CONST);
    detectAndInit();

    EXPECT_EQ((1 << 5) | 0x04, regs[0][REG_GYRO_CONFIG0]);     // FS_SEL 0 would be 4000 dps
    EXPECT_EQ((1 << 5) | 0x04, regs[0][REG_ACCEL_CONFIG0]);    // and 32 g
    EXPECT_FLOAT_EQ(1.0f / 16.4f, gyro.scale);
    EXPECT_EQ(6, regs[1][0x0C]);
}

TEST_F(Icm426xxTest, IimVariants)
{
    powerUp(IIM42652_WHO_AM_I_CONST);
    detectAndInit();
    EXPECT_EQ(0x04, regs[0][REG_GYRO_CONFIG0]);                 // FS_SEL 0 is 2000 dps
    EXPECT_EQ(0x04, regs[0][REG_ACCEL_CONFIG0]);                // and 16 g
    EXPECT_EQ(6, regs[1][0x0C]);                                // 258 Hz AAF

    powerUp(IIM42653_WHO_AM_I_CONST);
    detectAndInit();
    EXPECT_EQ((1 << 5) | 0x04, regs[0][REG_GYRO_CONFIG0]);     // FS_SEL 0 would be 4000 dps
    EXPECT_EQ((1 << 5) | 0x04, regs[0][REG_ACCEL_CONFIG0]);    // and 32 g
    EXPECT_EQ(6, regs[1][0x0C]);
}

TEST_F(Icm426xxTest, TemperatureInTenthsOfDegree)
{
    powerUp(ICM42688P_WHO_AM_I_CONST);
    ASSERT_TRUE(icm42605GyroDetect(&gyro));

    // TEMP_DATA / 132.48 + 25 degC, truncated toward zero like the double formula it replaces
    const struct { int16_t raw; int16_t deci; } cases[] = {
        { 0, 250 }, { -662, 200 }, { 1325, 350 }, { -5000, -127 }, { 32767, 2723 }, { -32768, -2223 },
    };
    for (const auto &c : cases) {
        regs[0][0x1D] = (uint16_t)c.raw >> 8;
        regs[0][0x1E] = c.raw & 0xFF;
        int16_t temp = 0;
        ASSERT_TRUE(gyro.temperatureFn(&gyro, &temp));
        EXPECT_EQ(c.deci, temp) << "raw " << c.raw;
    }
}
