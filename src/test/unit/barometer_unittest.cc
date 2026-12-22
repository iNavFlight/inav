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
#include "config/parameter_group_ids.h"
#include "sensors/barometer.h"

// Linker section boundaries are absent in host builds.
const pgRegistry_t __pg_registry_start[] = {{}};
const pgRegistry_t __pg_registry_end[] = {{}};
const uint8_t __pg_resetdata_start[] = {0};
const uint8_t __pg_resetdata_end[] = {0};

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

TEST(Barometer, UpgradeKeepsV5SettingsAndIgnoresPadding)
{
    // v5 stored hardware, an unused byte, tolerance and temperature correction.
    const uint8_t record[] = {BARO_BMP280, 119, 0x2c, 0x01, 0, 0, 0x48, 0xc1};
    barometerConfig_t config = {};
    pgRegistry_t reg = {};
    reg.pgn = PG_BAROMETER_CONFIG | (6 << 12);
    reg.size = sizeof(config);
    reg.address = reinterpret_cast<uint8_t *>(&config);

    pgLoad(&reg, 0, record, sizeof(record), 5);
    EXPECT_EQ(BARO_BMP280, config.baro_hardware);
    EXPECT_EQ(300, config.baro_calibration_tolerance);
    EXPECT_FLOAT_EQ(-12.5f, config.baro_temp_correction);
    EXPECT_EQ(0, config.baro_i2c_address);

    // Truncated legacy records must still reset to defaults.
    pgLoad(&reg, 0, record, sizeof(record) - 1, 5);
    EXPECT_EQ(0, config.baro_hardware);
    EXPECT_EQ(0, config.baro_calibration_tolerance);

    // The same byte is a real override in v6.
    pgLoad(&reg, 0, record, sizeof(record), 6);
    EXPECT_EQ(119, config.baro_i2c_address);
}
