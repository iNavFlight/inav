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

    void measure(uint32_t up, uint32_t ut, int32_t *pressure, int32_t *temperature)
    {
        for (int i = 0; i < 3; i++) {
            fakeRegs[0x04 + i] = (up >> (8 * i)) & 0xFF;
            fakeRegs[0x07 + i] = (ut >> (8 * i)) & 0xFF;
        }
        baro.get_up(&baro);
        baro.calculate(&baro, pressure, temperature);
    }
};

TEST_F(BaroBmp388Test, SampleGivesPascal)
{
    int32_t pressure, temperature;
    measure(sampleUp, sampleUt, &pressure, &temperature);

    EXPECT_EQ(101211, pressure);                    // Bosch's integer code gives 10121128, Pa x 100
    EXPECT_EQ(4880, temperature);
}

TEST_F(BaroBmp388Test, AltitudeStepHasItsRealSize)
{
    int32_t ground, lower, temperature;
    measure(sampleUp, sampleUt, &ground, &temperature);
    measure(7386830, sampleUt, &lower, &temperature);

    EXPECT_EQ(100211, lower);
    const float altitudeCm = (powf((float)ground / 101325.0f, 0.190295f) - powf((float)lower / 101325.0f, 0.190295f)) * 4433000.0f;
    EXPECT_NEAR(8366.5f, altitudeCm, 1.0f);         // 1000 Pa below 1012 hPa
}
