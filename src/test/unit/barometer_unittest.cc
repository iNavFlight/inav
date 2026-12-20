/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify this software
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation, either version 3 of the License, or (at your option) any
 * later version.
 *
 * INAV is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of FITNESS FOR A PARTICULAR
 * PURPOSE. See the GNU General Public License for more details.
 */

#include <cstring>
#include "gtest/gtest.h"

extern "C" {
#include "platform.h"
#include "common/utils.h"
#include "drivers/time.h"
#include "drivers/barometer/barometer.h"
#include "drivers/barometer/barometer_bmp280.h"

static busDevice_t device;
static uint8_t respondingAddress;

busDevice_t *busDeviceInit(busType_e, devHardwareType_e hw, uint8_t, resourceOwner_e)
{
    return hw == DEVHW_BMP280 ? &device : nullptr;
}

bool busRead(const busDevice_t *dev, uint8_t reg, uint8_t *data)
{
    if (reg != BMP280_CHIP_ID_REG || (dev->busType == BUSTYPE_I2C && dev->busdev.i2c.address != respondingAddress)) {
        return false;
    }
    *data = BMP280_DEFAULT_CHIP_ID;
    return true;
}

void delay(timeMs_t) {}
void busDeviceDeInit(busDevice_t *) {}
void busSetSpeed(const busDevice_t *, busSpeed_e) {}
bool busReadBuf(const busDevice_t *, uint8_t, uint8_t *, uint8_t) { return true; }
bool busWrite(const busDevice_t *, uint8_t, uint8_t) { return true; }
bool busWriteStart(const busDevice_t *, uint8_t, uint8_t) { return true; }
bool busReadBufStart(const busDevice_t *, uint8_t, uint8_t *, uint8_t) { return true; }
}

TEST(Barometer, ZeroKeepsTargetAddress)
{
    baroDev_t baro = {};
    device = {};
    device.busType = BUSTYPE_I2C;
    device.busdev.i2c.address = 0x77;
    respondingAddress = 0x77;
    EXPECT_TRUE(bmp280Detect(&baro));
}

TEST(Barometer, OverrideAppliesBeforeChipIdRead)
{
    baroDev_t baro = {};
    device = {};
    device.busType = BUSTYPE_I2C;
    device.busdev.i2c.address = 0x76;
    respondingAddress = 0x77;
    baro.i2cAddress = 0x77;
    ASSERT_TRUE(bmp280Detect(&baro));
    EXPECT_EQ(0x77, baro.busDev->busdev.i2c.address);
}

TEST(Barometer, NoFallbackToOnboardSensor)
{
    baroDev_t baro = {};
    device = {};
    device.busType = BUSTYPE_I2C;
    device.busdev.i2c.address = 0x77;
    respondingAddress = 0x77;
    baro.i2cAddress = 0x76;
    EXPECT_FALSE(bmp280Detect(&baro));
}

TEST(Barometer, OverrideLeavesSpiAlone)
{
    baroDev_t baro = {};
    device = {};
    device.busType = BUSTYPE_SPI;
    unsigned char originalBus[sizeof(device.busdev)];
    std::memcpy(originalBus, &device.busdev, sizeof(originalBus));
    baro.i2cAddress = 0x77;
    ASSERT_TRUE(bmp280Detect(&baro));
    EXPECT_EQ(0, std::memcmp(originalBus, &device.busdev, sizeof(originalBus)));
}
