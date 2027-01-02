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

// The BMP388 driver against a fake chip carrying the calibration set used in Betaflight's BMP388 test

#include <cmath>
#include <cstdint>
#include <cstring>

extern "C" {
#include "platform.h"

#include "common/utils.h"
#include "drivers/time.h"
#include "drivers/bus.h"
#include "drivers/barometer/barometer.h"
#include "drivers/barometer/barometer_bmp388.h"
}

#include "gtest/gtest.h"

extern "C" {

static uint8_t fakeRegs[256];
static busDevice_t fakeDev;

busDevice_t * busDeviceInit(busType_e bus, devHardwareType_e hw, uint8_t tag, resourceOwner_e owner)
{
    UNUSED(bus); UNUSED(hw); UNUSED(tag); UNUSED(owner);
    return &fakeDev;
}

void busDeviceDeInit(busDevice_t *dev)
{
    UNUSED(dev);
}

void busSetSpeed(const busDevice_t *dev, busSpeed_e speed)
{
    UNUSED(dev); UNUSED(speed);
}

bool busReadBuf(const busDevice_t *dev, uint8_t reg, uint8_t *data, uint8_t length)
{
    UNUSED(dev);
    memcpy(data, &fakeRegs[reg], length);
    return true;
}

bool busWrite(const busDevice_t *dev, uint8_t reg, uint8_t data)
{
    UNUSED(dev); UNUSED(reg); UNUSED(data);
    return true;
}

void delay(timeMs_t ms)
{
    UNUSED(ms);
}

} // extern "C"

// Register order of the trimming coefficients, from 0x31
typedef struct {
    uint16_t T1;
    uint16_t T2;
    int8_t T3;
    int16_t P1;
    int16_t P2;
    int8_t P3;
    int8_t P4;
    uint16_t P5;
    uint16_t P6;
    int8_t P7;
    int8_t P8;
    int16_t P9;
    int8_t P10;
    int8_t P11;
} __attribute__((packed)) trimming_t;

static const trimming_t sample = { 27772, 18638, -10, 878, -2023, 35, 0, 24476, 30501, -13, -10, 16545, 21, -60 };

// Bosch's floating point compensation (bmp3.c with BMP3_FLOAT_COMPENSATION), in Pa
static double floatPressure(const trimming_t &c, uint32_t up, uint32_t ut)
{
    const double d = ut - c.T1 * 256.0;
    const double t = d * (c.T2 / 1073741824.0) + d * d * (c.T3 / 281474976710656.0);

    const double out1 = c.P5 * 8.0 + t * (c.P6 / 64.0) + t * t * (c.P7 / 256.0) + t * t * t * (c.P8 / 32768.0);
    const double out2 = up * ((c.P1 - 16384) / 1048576.0 + t * (c.P2 - 16384) / 536870912.0 +
                              t * t * (c.P3 / 4294967296.0) + t * t * t * (c.P4 / 137438953472.0));
    const double out3 = (double)up * up * (c.P9 / 281474976710656.0 + t * (c.P10 / 281474976710656.0)) +
                        (double)up * up * up * (c.P11 / 36893488147419103232.0);
    return out1 + out2 + out3;
}

static const uint32_t sampleUp = 7323488;
static const uint32_t sampleUt = 9937920;           // 48.80 degC

class BaroBmp388Test : public ::testing::Test {
protected:
    baroDev_t baro;

    void SetUp() override
    {
        memset(fakeRegs, 0, sizeof(fakeRegs));
        memset(&baro, 0, sizeof(baro));
        fakeDev.busType = BUSTYPE_I2C;
        fakeRegs[0x00] = 0x50;                      // chip ID
        memcpy(&fakeRegs[0x31], &sample, sizeof(sample));
        ASSERT_TRUE(bmp388Detect(&baro));
    }

    void measure(uint32_t up, uint32_t ut, float *pressure, int32_t *temperature)
    {
        for (int i = 0; i < 3; i++) {
            fakeRegs[0x04 + i] = (up >> (8 * i)) & 0xFF;
            fakeRegs[0x07 + i] = (ut >> (8 * i)) & 0xFF;
        }
        baro.get_up(&baro);
        baro.calculate(&baro, pressure, temperature);
    }
};

// The read doesn't check that the measurement is over: the wait has to cover the longest one, 22.5 ms at 8x / 1x
TEST_F(BaroBmp388Test, WaitsForTheLongestMeasurementButNotTwice)
{
    EXPECT_GT(baro.up_delay, 22500);
    EXPECT_LT(baro.up_delay, 25000);
}

TEST_F(BaroBmp388Test, SampleGivesPascal)
{
    float pressure;
    int32_t temperature;
    measure(sampleUp, sampleUt, &pressure, &temperature);

    EXPECT_NEAR(101211.28f, pressure, 0.01f);       // Bosch's integer code gives 10121128, Pa x 100
    EXPECT_EQ(4880, temperature);
}

TEST_F(BaroBmp388Test, AltitudeStepHasItsRealSize)
{
    float ground, lower;
    int32_t temperature;
    measure(sampleUp, sampleUt, &ground, &temperature);
    measure(7386830, sampleUt, &lower, &temperature);

    EXPECT_NEAR(100211.28f, lower, 0.01f);
    const float altitudeCm = (powf(ground / 101325.0f, 0.190295f) - powf(lower / 101325.0f, 0.190295f)) * 4433000.0f;
    EXPECT_NEAR(8366.5f, altitudeCm, 1.0f);         // 1000 Pa below 1012 hPa
}

// About 1100 m above sea level at this temperature: Bosch's older code, which the driver had, overflowed int64 here
TEST_F(BaroBmp388Test, LowPressureDoesNotOverflow)
{
    float pressure;
    int32_t temperature;
    measure(8105000, sampleUt, &pressure, &temperature);

    EXPECT_NEAR(floatPressure(sample, 8105000, sampleUt), pressure, 0.05);    // integer vs float
}

// The unsigned subtraction wrapped here: 9047 degC and 57518 Pa
TEST_F(BaroBmp388Test, BelowZeroDegrees)
{
    float pressure;
    int32_t temperature;
    measure(sampleUp, 7000000, &pressure, &temperature);

    EXPECT_EQ(-190, temperature);
    EXPECT_NEAR(89587.64f, pressure, 0.01f);        // Bosch's integer code gives 8958764
}

TEST_F(BaroBmp388Test, MatchesTheFloatFormulaOverTheWholeRange)
{
    const uint32_t temperatures[] = { 4800000, 7000000, 8300000, 9000000, sampleUt };  // about -40, -2, 21, 33 and 49 degC

    for (uint32_t ut : temperatures) {
        double lowest = 1e9, highest = 0;
        for (uint32_t up = 3000000; up < (1 << 24); up += 20000) {
            const double expected = floatPressure(sample, up, ut);
            if (expected < 30000 || expected > 125000) {
                continue;                               // outside the 300-1250 hPa the sensor covers
            }
            float pressure;
            int32_t temperature;
            measure(up, ut, &pressure, &temperature);
            ASSERT_NEAR(expected, pressure, 0.05) << "up " << up << " ut " << ut;  // integer vs float
            lowest = fmin(lowest, expected);
            highest = fmax(highest, expected);
        }
        // One step of the sweep is about 260 Pa
        EXPECT_LT(lowest, 30500) << "ut " << ut;
        EXPECT_GT(highest, 124500) << "ut " << ut;
    }
}
