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

// The DPS310 / SPL06 / SPA06 driver against a fake chip: configuration per chip ID, the datasheet formulas, and the
// rule that the temperature bytes are read only once TMP_RDY says they are complete.

#include <cmath>
#include <cstdint>
#include <cstring>

extern "C" {
#include "platform.h"

#include "common/utils.h"
#include "drivers/time.h"
#include "drivers/bus.h"
#include "drivers/barometer/barometer.h"
#include "drivers/barometer/barometer_dps310.h"
}

#include "gtest/gtest.h"

#define REG_MEAS_CFG    0x08
#define PRS_RDY         0x10
#define TMP_RDY         0x20

extern "C" {

static uint8_t fakeRegs[256];
static uint8_t lastWritten[256];
static int writeCount[256];
static uint8_t lastReadReg;
static uint8_t lastReadLength;
static int deInitCount;
static int32_t singleTemperatureRaw;
static timeUs_t nowUs;
static uint8_t statusAfterReset;
static timeMs_t delaySinceResetMs;
static int statusReadsSinceReset;
static timeMs_t delayBeforeFirstStatusMs;
static int failingReadReg;
static int failingReadsLeft;    // negative: every read fails

static busDevice_t devSpl06;
static busDevice_t devDps310_0;
static busDevice_t devDps310_1;
static busDevice_t *chipDev;

busDevice_t * busDeviceInit(busType_e bus, devHardwareType_e hw, uint8_t tag, resourceOwner_e owner)
{
    UNUSED(bus); UNUSED(tag); UNUSED(owner);
    switch (hw) {
    case DEVHW_SPL06:    return &devSpl06;
    case DEVHW_DPS310_0: return &devDps310_0;
    case DEVHW_DPS310_1: return &devDps310_1;
    default:             return nullptr;
    }
}

void busDeviceDeInit(busDevice_t *dev)
{
    UNUSED(dev);
    deInitCount++;
}

void busSetSpeed(const busDevice_t *dev, busSpeed_e speed)
{
    UNUSED(dev); UNUSED(speed);
}

static void setRaw24(uint8_t reg, int32_t value)
{
    fakeRegs[reg] = (value >> 16) & 0xFF;
    fakeRegs[reg + 1] = (value >> 8) & 0xFF;
    fakeRegs[reg + 2] = value & 0xFF;
}

bool busWrite(const busDevice_t *dev, uint8_t reg, uint8_t data)
{
    if (dev != chipDev) {
        return false;
    }

    lastWritten[reg] = data;
    writeCount[reg]++;

    if (reg == 0x0C && data == 0x09) {
        // Soft reset: configuration back to 0, normally coefficients and sensor ready
        memset(&fakeRegs[0x06], 0, 4);
        fakeRegs[REG_MEAS_CFG] = statusAfterReset;
        delaySinceResetMs = 0;
        statusReadsSinceReset = 0;
    } else if (reg == REG_MEAS_CFG) {
        fakeRegs[REG_MEAS_CFG] = (fakeRegs[REG_MEAS_CFG] & 0xF0) | (data & 0x0F);
        if ((data & 0x07) == 0x02) {
            setRaw24(0x03, singleTemperatureRaw);
            fakeRegs[REG_MEAS_CFG] |= TMP_RDY;
        }
    } else {
        fakeRegs[reg] = data;
    }

    return true;
}

bool busReadBuf(const busDevice_t *dev, uint8_t reg, uint8_t *data, uint8_t length)
{
    if (dev != chipDev) {
        return false;
    }

    if (reg == failingReadReg && failingReadsLeft != 0) {
        if (failingReadsLeft > 0) {
            failingReadsLeft--;
        }
        return false;
    }

    lastReadReg = reg;
    lastReadLength = length;
    memcpy(data, &fakeRegs[reg], length);

    if (reg == REG_MEAS_CFG && statusReadsSinceReset++ == 0) {
        delayBeforeFirstStatusMs = delaySinceResetMs;
    }

    // The ready flags clear when the result bytes are read
    if (reg <= 0x02 && reg + length > 0x02) {
        fakeRegs[REG_MEAS_CFG] &= ~PRS_RDY;
    }
    if (reg <= 0x05 && reg + length > 0x05) {
        fakeRegs[REG_MEAS_CFG] &= ~TMP_RDY;
    }

    return true;
}

bool busRead(const busDevice_t *dev, uint8_t reg, uint8_t *data)
{
    return busReadBuf(dev, reg, data, 1);
}

bool busReadBufStart(const busDevice_t *dev, uint8_t reg, uint8_t *data, uint8_t length)
{
    return busReadBuf(dev, reg, data, length);
}

bool busIsBusy(const busDevice_t *dev, bool *error)
{
    UNUSED(dev);
    *error = false;
    return false;
}

void delay(timeMs_t ms)
{
    delaySinceResetMs += ms;
}

timeUs_t micros(void)
{
    return nowUs;
}

} // extern "C"

struct Coefficients {
    int c0, c1, c00, c10, c01, c11, c20, c21, c30, c31, c40;
};

// Typical DPS310 values; c31 and c40 only exist on the ID 0x11 chips, large enough here to move the result by tens of Pa
static const Coefficients typical = { 209, -264, 80469, -54793, -2983, 1338, -11335, 202, -1582, -900, 1200 };

static const int32_t pressureRaw = -96500;          // about 1013 hPa
static const int32_t temperatureRaw = 157800;       // about 25 degC

class BaroDps310Test : public ::testing::Test {
protected:
    baroDev_t baro;

    void SetUp() override
    {
        memset(fakeRegs, 0, sizeof(fakeRegs));
        memset(lastWritten, 0, sizeof(lastWritten));
        memset(writeCount, 0, sizeof(writeCount));
        memset(&baro, 0, sizeof(baro));
        deInitCount = 0;
        chipDev = nullptr;
        singleTemperatureRaw = temperatureRaw;
        nowUs = 0;
        statusAfterReset = 0xC0;
        delayBeforeFirstStatusMs = 0;
        failingReadReg = -1;
        failingReadsLeft = -1;
    }

    void placeChip(busDevice_t *dev, uint8_t id, uint8_t coefSrce, const Coefficients &c)
    {
        chipDev = dev;
        fakeRegs[0x0D] = id;
        fakeRegs[0x28] = coefSrce;

        uint8_t *r = &fakeRegs[0x10];
        r[0] = (c.c0 >> 4) & 0xFF;
        r[1] = ((c.c0 & 0x0F) << 4) | ((c.c1 >> 8) & 0x0F);
        r[2] = c.c1 & 0xFF;
        r[3] = (c.c00 >> 12) & 0xFF;
        r[4] = (c.c00 >> 4) & 0xFF;
        r[5] = ((c.c00 & 0x0F) << 4) | ((c.c10 >> 16) & 0x0F);
        r[6] = (c.c10 >> 8) & 0xFF;
        r[7] = c.c10 & 0xFF;
        const int c16[] = { c.c01, c.c11, c.c20, c.c21, c.c30 };
        for (int i = 0; i < 5; i++) {
            r[8 + 2 * i] = (c16[i] >> 8) & 0xFF;
            r[9 + 2 * i] = c16[i] & 0xFF;
        }
        r[18] = (c.c31 >> 4) & 0xFF;
        r[19] = ((c.c31 & 0x0F) << 4) | ((c.c40 >> 8) & 0x0F);
        r[20] = c.c40 & 0xFF;
    }

    // One background result, as the chip would leave it
    void newResult(int32_t p, int32_t t, bool withTemperature)
    {
        setRaw24(0x00, p);
        fakeRegs[REG_MEAS_CFG] |= PRS_RDY;
        if (withTemperature) {
            setRaw24(0x03, t);
            fakeRegs[REG_MEAS_CFG] |= TMP_RDY;
        }
    }

    // What baroUpdate() does in the pressure phase: status reads until PRS_RDY, then the result
    void sample(float *pressure, int32_t *temperature)
    {
        ASSERT_TRUE(baro.read_up(&baro));
        ASSERT_EQ(REG_MEAS_CFG, lastReadReg);
        ASSERT_FALSE(baro.get_up(&baro));
        ASSERT_TRUE(baro.read_up(&baro));
        ASSERT_EQ(0x00, lastReadReg);
        ASSERT_TRUE(baro.get_up(&baro));
        ASSERT_TRUE(baro.calculate(&baro, pressure, temperature));
    }
};

static double expectedPressure(const Coefficients &c, bool spa06, int32_t praw, int32_t traw)
{
    const double p = praw / 253952.0;
    const double t = traw / 524288.0;
    const double c31 = spa06 ? c.c31 : 0;
    const double c40 = spa06 ? c.c40 : 0;
    return c.c00 + p * c.c10 + p * p * c.c20 + p * p * p * c.c30 + p * p * p * p * c40
         + t * (c.c01 + p * c.c11 + p * p * c.c21 + p * p * p * c31);
}

static double expectedTemperature(const Coefficients &c, int32_t traw)
{
    return c.c0 * 0.5 + c.c1 * (traw / 524288.0);
}

TEST_F(BaroDps310Test, Dps310TakesTheTemperatureSensorFromCoefSrce)
{
    placeChip(&devDps310_1, 0x10, 0x80, typical);

    ASSERT_TRUE(baroDPS310Detect(&baro));
    EXPECT_EQ(&devDps310_1, baro.busDev);
    EXPECT_EQ(1, deInitCount);                      // the empty address

    EXPECT_EQ(0x54, lastWritten[0x06]);             // 32 Hz, 16x
    EXPECT_EQ(0xA0, lastWritten[0x07]);             // external sensor, 4 Hz, 1x
    EXPECT_EQ(0x04, lastWritten[0x09]);             // P_SHIFT only
    EXPECT_EQ(0x07, lastWritten[REG_MEAS_CFG]);     // background, pressure and temperature
    EXPECT_EQ(1, writeCount[0x62]);                 // fuse fix
}

TEST_F(BaroDps310Test, CoefSrceZeroKeepsTheInternalSensor)
{
    placeChip(&devSpl06, 0x10, 0x00, typical);

    ASSERT_TRUE(baroSPL06Detect(&baro));
    EXPECT_EQ(&devSpl06, baro.busDev);
    EXPECT_EQ(0x20, lastWritten[0x07]);
}

// The SPL06-001 datasheet does not list register 0x28
TEST_F(BaroDps310Test, Register28NotAnsweringMeansTheExternalSensor)
{
    placeChip(&devSpl06, 0x10, 0x00, typical);
    failingReadReg = 0x28;

    ASSERT_TRUE(baroSPL06Detect(&baro));
    EXPECT_EQ(&devSpl06, baro.busDev);
    EXPECT_EQ(0xA0, lastWritten[0x07]);
}

TEST_F(BaroDps310Test, OneBusErrorOnRegister28KeepsItsSensor)
{
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    failingReadReg = 0x28;
    failingReadsLeft = 1;

    ASSERT_TRUE(baroDPS310Detect(&baro));
    EXPECT_EQ(0x20, lastWritten[0x07]);
}

TEST_F(BaroDps310Test, Spa06IgnoresRegister28AndSkipsTheFuseFix)
{
    placeChip(&devSpl06, 0x11, 0x80, typical);

    ASSERT_TRUE(baroSPL06Detect(&baro));
    EXPECT_EQ(0x20, lastWritten[0x07]);             // bit 7 is part of TMP_RATE here
    EXPECT_EQ(0x07, lastWritten[REG_MEAS_CFG]);     // bit 3 = 0: internal sensor
    EXPECT_EQ(0, writeCount[0x62]);
}

TEST_F(BaroDps310Test, OtherChipIsNotTaken)
{
    placeChip(&devDps310_0, 0x58, 0x00, typical);

    EXPECT_FALSE(baroDPS310Detect(&baro));
    EXPECT_EQ(nullptr, baro.busDev);
    EXPECT_EQ(2, deInitCount);
    EXPECT_EQ(0, writeCount[0x0C]);
}

TEST_F(BaroDps310Test, Dps310MatchesTheDatasheetFormula)
{
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    ASSERT_TRUE(baroDPS310Detect(&baro));

    float pressure;
    int32_t temperature;
    newResult(pressureRaw, temperatureRaw, true);
    sample(&pressure, &temperature);

    EXPECT_NEAR(expectedPressure(typical, false, pressureRaw, temperatureRaw), pressure, 0.05);
    EXPECT_NEAR(expectedTemperature(typical, temperatureRaw) * 100, temperature, 0.6);
}

TEST_F(BaroDps310Test, Spa06MatchesTheDatasheetFormula)
{
    placeChip(&devSpl06, 0x11, 0x00, typical);
    ASSERT_TRUE(baroSPL06Detect(&baro));

    float pressure;
    int32_t temperature;
    newResult(pressureRaw, temperatureRaw, true);
    sample(&pressure, &temperature);

    EXPECT_NEAR(expectedPressure(typical, true, pressureRaw, temperatureRaw), pressure, 0.05);
    // c31 and c40 do move the result, so the test above would catch them being dropped
    EXPECT_GT(fabs(expectedPressure(typical, true, pressureRaw, temperatureRaw) -
                   expectedPressure(typical, false, pressureRaw, temperatureRaw)), 10.0);
}

TEST_F(BaroDps310Test, FirstPressureIsCompensatedWithTheInitialTemperature)
{
    singleTemperatureRaw = temperatureRaw - 20000;
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    ASSERT_TRUE(baroDPS310Detect(&baro));

    float pressure;
    int32_t temperature;
    newResult(pressureRaw, 0, false);
    sample(&pressure, &temperature);

    EXPECT_NEAR(expectedPressure(typical, false, pressureRaw, singleTemperatureRaw), pressure, 0.05);
    EXPECT_NEAR(expectedTemperature(typical, singleTemperatureRaw) * 100, temperature, 0.6);
}

TEST_F(BaroDps310Test, TemperatureBytesAreReadOnlyWhenTmpRdyWasSet)
{
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    ASSERT_TRUE(baroDPS310Detect(&baro));

    float pressure;
    int32_t temperature;

    // A temperature still being measured: its bytes must not be taken
    newResult(pressureRaw, 0, false);
    setRaw24(0x03, temperatureRaw + 50000);
    sample(&pressure, &temperature);
    EXPECT_EQ(3, lastReadLength);
    EXPECT_NEAR(expectedTemperature(typical, temperatureRaw) * 100, temperature, 0.6);

    newResult(pressureRaw, temperatureRaw + 50000, true);
    sample(&pressure, &temperature);
    EXPECT_EQ(6, lastReadLength);
    EXPECT_NEAR(expectedTemperature(typical, temperatureRaw + 50000) * 100, temperature, 0.6);
    EXPECT_EQ(0, fakeRegs[REG_MEAS_CFG] & (PRS_RDY | TMP_RDY));
}

TEST_F(BaroDps310Test, StatusIsReadAgainUntilPressureIsReady)
{
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    ASSERT_TRUE(baroDPS310Detect(&baro));

    for (int i = 0; i < 3; i++) {
        ASSERT_TRUE(baro.read_up(&baro));
        EXPECT_EQ(REG_MEAS_CFG, lastReadReg);
        EXPECT_FALSE(baro.get_up(&baro));
    }

    float pressure;
    int32_t temperature;
    newResult(pressureRaw, temperatureRaw, true);
    sample(&pressure, &temperature);
}

TEST_F(BaroDps310Test, TemperaturePhaseOnlyWaits)
{
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    ASSERT_TRUE(baroDPS310Detect(&baro));

    EXPECT_FALSE(baro.combined_read);
    EXPECT_EQ(nullptr, baro.start_ut);
    EXPECT_EQ(nullptr, baro.read_ut);
    EXPECT_EQ(nullptr, baro.get_ut);
    EXPECT_EQ(nullptr, baro.start_up);
    EXPECT_EQ(31250, baro.ut_delay + baro.up_delay);    // one 32 Hz period, also the HITL rate before any sample
}

// baroUpdate() starts the next status read ut_delay + up_delay after the sample: 3 ms before the next result is due,
// counted from the status read that found this one, whenever the sample came
TEST_F(BaroDps310Test, NextPollIsDueThreeMsBeforeTheNextResult)
{
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    ASSERT_TRUE(baroDPS310Detect(&baro));

    const timeUs_t lateness[] = { 3000, 10000 };
    for (timeUs_t late : lateness) {
        const timeUs_t statusReadAt = 1000000;
        newResult(pressureRaw, temperatureRaw, true);

        nowUs = statusReadAt;
        ASSERT_TRUE(baro.read_up(&baro));
        ASSERT_FALSE(baro.get_up(&baro));
        nowUs = statusReadAt + late;
        ASSERT_TRUE(baro.read_up(&baro));
        ASSERT_TRUE(baro.get_up(&baro));

        EXPECT_EQ(statusReadAt + 31250 - 3000, nowUs + baro.ut_delay + baro.up_delay);
    }
}

// HITL republishes at the ut_delay + up_delay left by the last real sample: a very late one must not make that fast
TEST_F(BaroDps310Test, LateSampleStillWaitsHalfAPeriod)
{
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    ASSERT_TRUE(baroDPS310Detect(&baro));

    newResult(pressureRaw, temperatureRaw, true);
    nowUs = 5000000;
    ASSERT_TRUE(baro.read_up(&baro));
    ASSERT_FALSE(baro.get_up(&baro));
    nowUs += 40000;
    ASSERT_TRUE(baro.read_up(&baro));
    ASSERT_TRUE(baro.get_up(&baro));

    EXPECT_EQ(31250 / 2, baro.ut_delay);
}

// The chip may not answer during its reset
TEST_F(BaroDps310Test, StatusIsFirstReadAfterADelay)
{
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    ASSERT_TRUE(baroDPS310Detect(&baro));

    EXPECT_GE(delayBeforeFirstStatusMs, 5u);
}

TEST_F(BaroDps310Test, ChipWithoutCoefficientsIsReleased)
{
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    statusAfterReset = 0x40;                            // SENSOR_RDY without COEF_RDY

    EXPECT_FALSE(baroDPS310Detect(&baro));
    EXPECT_EQ(nullptr, baro.busDev);
    EXPECT_EQ(2, deInitCount);
    EXPECT_EQ(1, writeCount[0x0C]);                     // not configured again on the next retries
    EXPECT_EQ(0, writeCount[0x06]);
}

// baroUpdate() skips get_up on a bus error: the flags of the status read before it must not choose the next read
TEST_F(BaroDps310Test, FailedResultReadReadsTheStatusAgain)
{
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    ASSERT_TRUE(baroDPS310Detect(&baro));

    newResult(pressureRaw, temperatureRaw, true);
    ASSERT_TRUE(baro.read_up(&baro));
    ASSERT_FALSE(baro.get_up(&baro));
    ASSERT_TRUE(baro.read_up(&baro));
    ASSERT_EQ(6, lastReadLength);

    // The transfer failed; the chip has the next pressure, its temperature still being measured
    newResult(pressureRaw + 1000, 0, false);
    ASSERT_TRUE(baro.read_up(&baro));
    EXPECT_EQ(REG_MEAS_CFG, lastReadReg);
    ASSERT_FALSE(baro.get_up(&baro));
    ASSERT_TRUE(baro.read_up(&baro));
    EXPECT_EQ(0x00, lastReadReg);
    EXPECT_EQ(3, lastReadLength);
    EXPECT_TRUE(baro.get_up(&baro));
}

TEST_F(BaroDps310Test, StoppedChipIsAskedOncePerPeriod)
{
    placeChip(&devDps310_0, 0x10, 0x00, typical);
    ASSERT_TRUE(baroDPS310Detect(&baro));

    for (int i = 0; i < 7; i++) {
        ASSERT_TRUE(baro.read_up(&baro));
        ASSERT_FALSE(baro.get_up(&baro));
        EXPECT_EQ(1000, baro.up_delay);
    }
    for (int i = 0; i < 300; i++) {
        ASSERT_TRUE(baro.read_up(&baro));
        ASSERT_FALSE(baro.get_up(&baro));
        ASSERT_EQ(31250, baro.up_delay);
    }

    // Measuring again: the result is read 1 ms after the status read that found it
    newResult(pressureRaw, temperatureRaw, true);
    ASSERT_TRUE(baro.read_up(&baro));
    ASSERT_FALSE(baro.get_up(&baro));
    EXPECT_EQ(1000, baro.up_delay);
    ASSERT_TRUE(baro.read_up(&baro));
    EXPECT_TRUE(baro.get_up(&baro));
}
