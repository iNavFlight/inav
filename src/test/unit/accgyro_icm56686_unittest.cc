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

#include <cstdint>
#include <cstring>

extern "C" {
#include "platform.h"
#include "drivers/time.h"
#include "drivers/accgyro/accgyro_icm56686.h"
}

#include "gtest/gtest.h"

static busDevice_t device;
static bool opened;
static uint8_t regs[128];
static uint8_t iregs[65536];
static uint16_t address;
static int writes;
static bool dropIregWrite;
static bool failDataRead;

extern "C" {
busDevice_t *busDeviceInit(busType_e bus, devHardwareType_e hw, uint8_t tag, resourceOwner_e)
{
    opened = bus == BUSTYPE_SPI && hw == DEVHW_ICM56686 && tag == 1;
    return opened ? &device : nullptr;
}

busDevice_t *busDeviceOpen(busType_e bus, devHardwareType_e hw, uint8_t tag)
{
    return opened && bus == BUSTYPE_SPI && hw == DEVHW_ICM56686 && tag == 1 ? &device : nullptr;
}

void busDeviceDeInit(busDevice_t *)
{
    opened = false;
}

bool busWrite(const busDevice_t *, uint8_t reg, uint8_t value)
{
    writes++;
    if (reg == 0x7F && value == 0x02) {
        // Soft reset restores the SPI pads. The test controls RESET_DONE and IREG_DONE.
        regs[0x31] = 0x0C;
        regs[0x36] = 0x36;
    } else {
        regs[reg] = value;
    }
    return true;
}

bool busWriteBuf(const busDevice_t *, uint8_t reg, const uint8_t *data, uint8_t length)
{
    writes++;
    if (reg != 0x7C || (length != 2 && length != 3) || regs[0x14] != 0) {
        return false;
    }
    address = (data[0] << 8) | data[1];
    if (length == 3 && !dropIregWrite) {
        iregs[address] = data[2];
    }
    return true;
}

bool busRead(const busDevice_t *, uint8_t reg, uint8_t *value)
{
    *value = reg == 0x7E ? iregs[address++] : regs[reg];
    return true;
}

bool busReadBuf(const busDevice_t *, uint8_t reg, uint8_t *data, uint8_t length)
{
    if (failDataRead) {
        return false;
    }
    memcpy(data, regs + reg, length);
    return true;
}

void busSetSpeed(const busDevice_t *, busSpeed_e) {}
void delay(timeMs_t) {}
void delayMicroseconds(timeUs_t) {}
bool gyroCheckDataReady(gyroDev_t *) { return false; }
}

class Icm56686Test : public ::testing::Test {
protected:
    gyroDev_t gyro{};
    accDev_t acc{};

    void SetUp() override
    {
        gyro.imuSensorToUse = acc.imuSensorToUse = 1;
        device.param = CW90_DEG;
        opened = dropIregWrite = failDataRead = false;
        writes = 0;
        memset(regs, 0, sizeof(regs));
        memset(iregs, 0, sizeof(iregs));
        regs[0x72] = 0x08;
        regs[0x1D] = 0x80;
        regs[0x7F] = 0x01;
        regs[0x31] = 0x0E;
        regs[0x36] = 0x32;
        iregs[0xA260] = 0x0A;
        iregs[0xA49A] = 0x20;
        iregs[0xA49D] = 0x05;
        iregs[0xA49E] = 0x01;
        iregs[0xA570] = 0x20;
    }
};

TEST_F(Icm56686Test, LeavesOtherDevicesOnSharedChipSelectUntouched)
{
    regs[0x72] = 0xE9; // ICM-45686
    EXPECT_FALSE(icm56686GyroDetect(&gyro));
    EXPECT_EQ(writes, 0);
    EXPECT_FALSE(icm56686AccDetect(&acc));
}

TEST_F(Icm56686Test, RejectsIncompleteReset)
{
    regs[0x1D] = 0;
    EXPECT_FALSE(icm56686GyroDetect(&gyro));
    EXPECT_FALSE(opened);
}

TEST_F(Icm56686Test, RejectsStalledIndirectAccess)
{
    regs[0x7F] = 0;
    EXPECT_FALSE(icm56686GyroDetect(&gyro));
    EXPECT_FALSE(opened);
}

TEST_F(Icm56686Test, RejectsUnchangedResolutionAfterWrite)
{
    dropIregWrite = true;
    EXPECT_FALSE(icm56686GyroDetect(&gyro));
    EXPECT_FALSE(icm56686AccDetect(&acc));
    EXPECT_EQ(regs[0x14], 0);
}

TEST_F(Icm56686Test, ConfiguresFiltersAndScalesBeforePowerUp)
{
    ASSERT_TRUE(icm56686GyroDetect(&gyro));
    gyro.requestedSampleIntervalUs = 250;
    gyro.initFn(&gyro);
    ASSERT_TRUE(icm56686AccDetect(&acc));
    acc.initFn(&acc);

    EXPECT_EQ(regs[0x31], 0x0E);
    EXPECT_EQ(regs[0x36], 0x32);
    EXPECT_EQ(iregs[0xA260], 0x02); // 16-bit, big-endian
    EXPECT_EQ(iregs[0xA49A], 0x28);
    EXPECT_EQ(iregs[0xA49D], 0x85);
    EXPECT_EQ(iregs[0xA49E], 0x31);
    EXPECT_EQ(iregs[0xA56D], 0x02);
    EXPECT_EQ(iregs[0xA570], 0x22);
    EXPECT_EQ(regs[0x1F], 0x15);
    EXPECT_EQ(regs[0x20], 0x13);
    EXPECT_EQ(regs[0x14], 0x0F);
    EXPECT_EQ(gyro.sampleRateIntervalUs, 250u);
    EXPECT_EQ(gyro.gyroAlign, CW90_DEG);
    EXPECT_EQ(acc.accAlign, CW90_DEG);
    EXPECT_EQ(acc.acc_1G, 2048);
    EXPECT_FLOAT_EQ(gyro.scale * 16384, 1000.0f);
}

TEST_F(Icm56686Test, ReadsSignedAxesAndTemperatureInDecidegrees)
{
    ASSERT_TRUE(icm56686GyroDetect(&gyro));
    gyro.initFn(&gyro);
    ASSERT_TRUE(icm56686AccDetect(&acc));
    acc.initFn(&acc);
    const uint8_t sample[] = {0xF8, 0, 0, 1, 0x08, 0, 0x12, 0x34, 0xFF, 0xFE, 0xC0, 0, 0xFF, 0x80};
    memcpy(regs, sample, sizeof(sample));
    int16_t temp = 0;
    ASSERT_TRUE(acc.readFn(&acc));
    ASSERT_TRUE(gyro.readFn(&gyro));
    ASSERT_TRUE(gyro.temperatureFn(&gyro, &temp));
    EXPECT_EQ(acc.ADCRaw[X], -2048);
    EXPECT_EQ(acc.ADCRaw[Y], 1);
    EXPECT_EQ(acc.ADCRaw[Z], 2048);
    EXPECT_EQ(gyro.gyroADCRaw[X], 0x1234);
    EXPECT_EQ(gyro.gyroADCRaw[Y], -2);
    EXPECT_EQ(gyro.gyroADCRaw[Z], -16384);
    EXPECT_EQ(temp, 240);

    failDataRead = true;
    EXPECT_FALSE(acc.readFn(&acc));
    EXPECT_FALSE(gyro.readFn(&gyro));
    EXPECT_FALSE(gyro.temperatureFn(&gyro, &temp));
}
