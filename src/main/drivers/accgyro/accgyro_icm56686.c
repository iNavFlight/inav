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

#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

#ifdef USE_IMU_ICM56686

#include "common/maths.h"
#include "common/utils.h"
#include "drivers/time.h"
#include "accgyro_icm56686.h"

// TDK DS-000563 v1.1, section 23. The control registers differ from the ICM-45686.
#define ICM56686_ACCEL_DATA         0x00
#define ICM56686_GYRO_DATA          0x06
#define ICM56686_TEMP_DATA          0x0C
#define ICM56686_PWR_MGMT0          0x14
#define ICM56686_INT1_CONFIG0       0x1A
#define ICM56686_INT1_STATUS0       0x1D
#define ICM56686_ACCEL_CONFIG0      0x1F
#define ICM56686_GYRO_CONFIG0       0x20
#define ICM56686_INTF_CONFIG1_OVRD  0x31
#define ICM56686_DRIVE_CONFIG0      0x36
#define ICM56686_IREG_ADDR_H        0x7C
#define ICM56686_IREG_DATA          0x7E
#define ICM56686_REG_MISC2          0x7F

#define ICM56686_RESET_DONE         BIT(7)
#define ICM56686_SOFT_RESET         BIT(1)
#define ICM56686_IREG_DONE          BIT(0)
#define ICM56686_LOW_NOISE          ((3 << 2) | 3)  // Gyro and accel
#define ICM56686_ACCEL_16G_1600HZ   ((1 << 4) | 5)
#define ICM56686_GYRO_2000DPS_6400HZ ((1 << 4) | 3)

// Indirect addresses include the IPREG_TOP1, IPREG_SYS1 or IPREG_SYS2 base (sections 20-22).
#define ICM56686_SREG_CTRL          0xA260
#define ICM56686_GYRO_SRC           0xA49A
#define ICM56686_GYRO_NOTCH         0xA49D
#define ICM56686_GYRO_LPF           0xA49E
#define ICM56686_ACCEL_SRC          0xA56D
#define ICM56686_ACCEL_LPF          0xA570

static bool waitForIreg(const busDevice_t *dev)
{
    // IREG_DONE is also high at idle. Observe the minimum gap before polling (section 13.3).
    delayMicroseconds(4);
    for (int i = 0; i < 20; i++) {
        uint8_t status;
        if (!busRead(dev, ICM56686_REG_MISC2, &status)) {
            return false;
        }
        if (status & ICM56686_IREG_DONE) {
            return true;
        }
        delayMicroseconds(10);
    }
    return false;
}

static bool readIreg(const busDevice_t *dev, uint16_t reg, uint8_t *value)
{
    const uint8_t address[] = {reg >> 8, reg & 0xFF};
    // Releasing CS after the address triggers prefetch. Reading DATA starts another one.
    return busWriteBuf(dev, ICM56686_IREG_ADDR_H, address, sizeof(address)) && waitForIreg(dev)
        && busRead(dev, ICM56686_IREG_DATA, value) && waitForIreg(dev);
}

static bool updateIreg(const busDevice_t *dev, uint16_t reg, uint8_t mask, uint8_t bits)
{
    uint8_t value;
    if (!readIreg(dev, reg, &value)) {
        return false;
    }

    // Keep address and data under one CS assertion for a write (section 13.4).
    const uint8_t expected = (value & ~mask) | bits;
    const uint8_t command[] = {reg >> 8, reg & 0xFF, expected};
    return busWriteBuf(dev, ICM56686_IREG_ADDR_H, command, sizeof(command)) && waitForIreg(dev)
        && readIreg(dev, reg, &value) && value == expected;
}

static bool resetDevice(const busDevice_t *dev)
{
    uint8_t intf, drive, id, status;
    // Soft reset reloads the pad settings from OTP. Preserve the active SPI mode and slew rate.
    if (!busRead(dev, ICM56686_INTF_CONFIG1_OVRD, &intf) || !busRead(dev, ICM56686_DRIVE_CONFIG0, &drive)
        || !busWrite(dev, ICM56686_INT1_CONFIG0, ICM56686_RESET_DONE)
        || !busWrite(dev, ICM56686_REG_MISC2, ICM56686_SOFT_RESET)) {
        return false;
    }

    delay(10);
    return busWrite(dev, ICM56686_DRIVE_CONFIG0, drive) && busWrite(dev, ICM56686_INTF_CONFIG1_OVRD, intf)
        && busRead(dev, ICM56686_RA_WHO_AM_I, &id) && id == ICM56686_WHO_AM_I_CONST
        && busRead(dev, ICM56686_INT1_STATUS0, &status) && (status & ICM56686_RESET_DONE);
}

static bool configureDevice(const busDevice_t *dev)
{
    // Configure while both sensors are off. In 20-bit mode the digital ranges are fixed
    // at +/-32 g and +/-4000 dps. Select 16-bit output and retain big-endian order.
    if (!resetDevice(dev) || !waitForIreg(dev)
        || !updateIreg(dev, ICM56686_SREG_CTRL, BIT(3) | BIT(1), BIT(1))) {
        return false;
    }

    // Match Betaflight's direct-read path: SRC with prefilter, notch bypassed,
    // gyro LPF at ODR/16 (400 Hz nominal) and accel LPF at ODR/8 (200 Hz nominal).
    if (!updateIreg(dev, ICM56686_GYRO_SRC, 3 << 2, 2 << 2)
        || !updateIreg(dev, ICM56686_GYRO_NOTCH, BIT(7), BIT(7))
        || !updateIreg(dev, ICM56686_GYRO_LPF, 7 << 4, 3 << 4)
        || !updateIreg(dev, ICM56686_ACCEL_SRC, 3, 2)
        || !updateIreg(dev, ICM56686_ACCEL_LPF, 7, 2)) {
        return false;
    }

    uint8_t value;
    if (!busWrite(dev, ICM56686_ACCEL_CONFIG0, ICM56686_ACCEL_16G_1600HZ)
        || !busWrite(dev, ICM56686_GYRO_CONFIG0, ICM56686_GYRO_2000DPS_6400HZ)
        || !busRead(dev, ICM56686_ACCEL_CONFIG0, &value) || value != ICM56686_ACCEL_16G_1600HZ
        || !busRead(dev, ICM56686_GYRO_CONFIG0, &value) || value != ICM56686_GYRO_2000DPS_6400HZ
        || !busWrite(dev, ICM56686_PWR_MGMT0, ICM56686_LOW_NOISE)) {
        return false;
    }

    delay(70); // ArduPilot's startup margin for the 35 ms typical gyro startup time.
    busSetSpeed(dev, BUS_SPEED_STANDARD);
    return busRead(dev, ICM56686_PWR_MGMT0, &value) && value == ICM56686_LOW_NOISE;
}

static bool readAxes(const busDevice_t *dev, uint8_t reg, float *axes)
{
    uint8_t data[6];
    if (!busReadBuf(dev, reg, data, sizeof(data))) {
        return false;
    }
    for (int axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
        axes[axis] = int16_val_big_endian(data, axis);
    }
    return true;
}

static bool icm56686GyroRead(gyroDev_t *gyro)
{
    return readAxes(gyro->busDev, ICM56686_GYRO_DATA, gyro->gyroADCRaw);
}

static bool icm56686AccRead(accDev_t *acc)
{
    return readAxes(acc->busDev, ICM56686_ACCEL_DATA, acc->ADCRaw);
}

static bool icm56686ReadTemperature(gyroDev_t *gyro, int16_t *temperature)
{
    uint8_t data[2];
    if (!busReadBuf(gyro->busDev, ICM56686_TEMP_DATA, data, sizeof(data))) {
        return false;
    }
    // 128 LSB per degree C, zero at 25 C. INAV uses tenths of a degree.
    *temperature = 250 + int16_val_big_endian(data, 0) * 10 / 128;
    return true;
}

static void icm56686GyroInit(gyroDev_t *gyro)
{
    // The sensor has no 4 kHz ODR. Poll its 6.4 kHz output at the requested gyro task rate.
    gyro->sampleRateIntervalUs = gyro->requestedSampleIntervalUs;
}

static void icm56686AccInit(accDev_t *acc)
{
    acc->acc_1G = 2048;
}

bool icm56686GyroDetect(gyroDev_t *gyro)
{
    busDevice_t *dev = busDeviceInit(BUSTYPE_SPI, DEVHW_ICM56686, gyro->imuSensorToUse, OWNER_MPU);
    if (!dev) {
        return false;
    }

    // Only reset a matching chip. Configure here because initFn cannot report a failed write.
    busSetSpeed(dev, BUS_SPEED_INITIALIZATION);
    uint8_t id;
    if (!busRead(dev, ICM56686_RA_WHO_AM_I, &id) || id != ICM56686_WHO_AM_I_CONST || !configureDevice(dev)) {
        busDeviceDeInit(dev);
        return false;
    }

    gyro->busDev = dev;
    gyro->initFn = icm56686GyroInit;
    gyro->readFn = icm56686GyroRead;
    gyro->intStatusFn = gyroCheckDataReady;
    gyro->temperatureFn = icm56686ReadTemperature;
    gyro->scale = 2000.0f / 32768.0f;
    gyro->gyroAlign = dev->param;
    return true;
}

bool icm56686AccDetect(accDev_t *acc)
{
    // Only a successful gyro probe leaves this device open for the matching IMU tag.
    acc->busDev = busDeviceOpen(BUSTYPE_SPI, DEVHW_ICM56686, acc->imuSensorToUse);
    if (!acc->busDev) {
        return false;
    }

    acc->initFn = icm56686AccInit;
    acc->readFn = icm56686AccRead;
    acc->accAlign = acc->busDev->param;
    return true;
}

#endif
