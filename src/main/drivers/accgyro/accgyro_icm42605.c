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
#include <stdlib.h>

#include "platform.h"

#include "build/debug.h"

#include "common/axis.h"
#include "common/maths.h"
#include "common/utils.h"

#include "drivers/system.h"
#include "drivers/time.h"

#include "drivers/sensor.h"
#include "drivers/accgyro/accgyro.h"
#include "drivers/accgyro/accgyro_mpu.h"
#include "drivers/accgyro/accgyro_icm42605.h"
#include "drivers/accgyro/accgyro_data_ready.h"

#if defined(USE_IMU_ICM42605)

#define ICM426XX_RA_DEVICE_CONFIG                   0x11
#define ICM426XX_DEVICE_CONFIG_SOFT_RESET           (1 << 0)

#define ICM42605_RA_PWR_MGMT0                       0x4E

#define ICM42605_PWR_MGMT0_ACCEL_MODE_LN            (3 << 0)
#define ICM42605_PWR_MGMT0_GYRO_MODE_LN             (3 << 2)
#define ICM42605_PWR_MGMT0_TEMP_DISABLE_OFF         (0 << 5)
#define ICM42605_PWR_MGMT0_TEMP_DISABLE_ON          (1 << 5)

#define ICM426XX_RA_REG_BANK_SEL                    0x76
#define ICM426XX_BANK_SELECT0                       0x00
#define ICM426XX_BANK_SELECT1                       0x01
#define ICM426XX_BANK_SELECT2                       0x02
#define ICM426XX_BANK_SELECT3                       0x03
#define ICM426XX_BANK_SELECT4                       0x04

#define ICM42605_RA_GYRO_CONFIG0                    0x4F
#define ICM42605_RA_ACCEL_CONFIG0                   0x50

#define ICM42605_RA_GYRO_ACCEL_CONFIG0              0x52

#define ICM42605_ACCEL_UI_FILT_BW_LOW_LATENCY       (15 << 4)
#define ICM42605_GYRO_UI_FILT_BW_LOW_LATENCY        (15 << 0)

#define ICM42605_RA_GYRO_DATA_X1                    0x25
#define ICM42605_RA_ACCEL_DATA_X1                   0x1F
#define ICM42605_RA_TEMP_DATA1                      0x1D

#define ICM42605_RA_INT_CONFIG                      0x14
#define ICM42605_INT1_MODE_PULSED                   (0 << 2)
#define ICM42605_INT1_MODE_LATCHED                  (1 << 2)
#define ICM42605_INT1_DRIVE_CIRCUIT_OD              (0 << 1)
#define ICM42605_INT1_DRIVE_CIRCUIT_PP              (1 << 1)
#define ICM42605_INT1_POLARITY_ACTIVE_LOW           (0 << 0)
#define ICM42605_INT1_POLARITY_ACTIVE_HIGH          (1 << 0)

#define ICM42605_RA_INT_CONFIG0                     0x63
#define ICM42605_UI_DRDY_INT_CLEAR_ON_SBR           (0 << 4)

#define ICM42605_RA_INT_CONFIG1                     0x64
#define ICM42605_INT_ASYNC_RESET_BIT                4
#define ICM42605_INT_TDEASSERT_DISABLE_BIT          5
#define ICM42605_INT_TDEASSERT_ENABLED              (0 << ICM42605_INT_TDEASSERT_DISABLE_BIT)
#define ICM42605_INT_TDEASSERT_DISABLED             (1 << ICM42605_INT_TDEASSERT_DISABLE_BIT)
#define ICM42605_INT_TPULSE_DURATION_BIT            6
#define ICM42605_INT_TPULSE_DURATION_100            (0 << ICM42605_INT_TPULSE_DURATION_BIT)
#define ICM42605_INT_TPULSE_DURATION_8              (1 << ICM42605_INT_TPULSE_DURATION_BIT)

#define ICM42605_RA_INT_SOURCE0                     0x65
#define ICM42605_UI_DRDY_INT1_EN_DISABLED           (0 << 3)
#define ICM42605_UI_DRDY_INT1_EN_ENABLED            (1 << 3)

#define ICM42605_INTF_CONFIG1                       0x4D
#define ICM42605_INTF_CONFIG1_AFSR_MASK             0xC0
#define ICM42605_INTF_CONFIG1_AFSR_DISABLE          0x40

// --- Registers for gyro and acc Anti-Alias Filter ---------
#define ICM426XX_RA_GYRO_CONFIG_STATIC3             0x0C  // User Bank 1
#define ICM426XX_RA_GYRO_CONFIG_STATIC4             0x0D  // User Bank 1
#define ICM426XX_RA_GYRO_CONFIG_STATIC5             0x0E  // User Bank 1
#define ICM426XX_RA_ACCEL_CONFIG_STATIC2            0x03  // User Bank 2
#define ICM426XX_RA_ACCEL_CONFIG_STATIC3            0x04  // User Bank 2
#define ICM426XX_RA_ACCEL_CONFIG_STATIC4            0x05  // User Bank 2

typedef enum {
    ICM42605_VARIANT_42605 = 0,
    ICM42605_VARIANT_42686P,
    ICM42605_VARIANT_42688P,
    ICM42605_VARIANT_IIM42652,
    ICM42605_VARIANT_IIM42653,
} icm42605Variant_e;

static icm42605Variant_e icm42605DetectedVariant = ICM42605_VARIANT_42605;

// WHO_AM_I of each variant; they share the register map
static const uint8_t icm426xxWhoAmI[] = {
    [ICM42605_VARIANT_42605] = ICM42605_WHO_AM_I_CONST,
    [ICM42605_VARIANT_42686P] = ICM42686P_WHO_AM_I_CONST,
    [ICM42605_VARIANT_42688P] = ICM42688P_WHO_AM_I_CONST,
    [ICM42605_VARIANT_IIM42652] = IIM42652_WHO_AM_I_CONST,
    [ICM42605_VARIANT_IIM42653] = IIM42653_WHO_AM_I_CONST,
};

typedef struct aafConfig_s {
    uint8_t delt;
    uint16_t deltSqr;
    uint8_t bitshift;
} aafConfig_t;

// Anti-alias filters for the 256 Hz the gyro task always asks: 258 Hz, or 249 Hz on the ICM-42605 (datasheets 5.3)
static const aafConfig_t aaf42688 = { 6, 36, 10 };
static const aafConfig_t aaf42605 = { 21, 440, 6 };

static void setUserBank(const busDevice_t *dev, const uint8_t user_bank)
{
    busWrite(dev, ICM426XX_RA_REG_BANK_SEL, user_bank & 7);
}

#if defined(USE_SPI_DATA_READY)
static bool icm42605GyroRead(gyroDev_t *gyro);

// From TEMP_DATA1: temperature, accelerometer X, Y, Z, gyro X, Y, Z, big-endian
static void icm426xxDataReadyParse(const uint8_t *data, bool withAccAndTemp, int16_t *gyro, int16_t *acc, int16_t *temp)
{
    if (withAccAndTemp) {
        *temp = int16_val_big_endian(data, 0);
        acc[X] = int16_val_big_endian(data, 1);
        acc[Y] = int16_val_big_endian(data, 2);
        acc[Z] = int16_val_big_endian(data, 3);
        data += 8;
    }
    gyro[X] = int16_val_big_endian(data, 0);
    gyro[Y] = int16_val_big_endian(data, 1);
    gyro[Z] = int16_val_big_endian(data, 2);
}

static const gyroDataReadyDriver_t icm426xxDataReady = {
    .withAccAndTemp = { ICM42605_RA_TEMP_DATA1 | 0x80, 14 },
    .gyroOnly = { ICM42605_RA_GYRO_DATA_X1 | 0x80, 6 },
    .hasTemp = true,
    .parse = icm426xxDataReadyParse,
    .registerRead = icm42605GyroRead,
    .tested = true,
};
#endif

static void icm42605AccInit(accDev_t *acc)
{
    acc->acc_1G = 512 * 4;
}

static bool icm42605AccRead(accDev_t *acc)
{
#if defined(USE_SPI_DATA_READY)
    // The read on data-ready brought the accelerometer too
    int16_t v[XYZ_AXIS_COUNT];
    if (gyroDataReadyAcc(acc->busDev, v)) {
        acc->ADCRaw[X] = v[X];
        acc->ADCRaw[Y] = v[Y];
        acc->ADCRaw[Z] = v[Z];
        return true;
    }
#endif

    uint8_t data[6];

    const bool ack = busReadBuf(acc->busDev, ICM42605_RA_ACCEL_DATA_X1, data, 6);
    if (!ack) {
        return false;
    }

    acc->ADCRaw[X] = (float) int16_val_big_endian(data, 0);
    acc->ADCRaw[Y] = (float) int16_val_big_endian(data, 1);
    acc->ADCRaw[Z] = (float) int16_val_big_endian(data, 2);

    return true;
}

bool icm42605AccDetect(accDev_t *acc)
{
    acc->busDev = busDeviceOpen(BUSTYPE_ANY, DEVHW_ICM42605, acc->imuSensorToUse);
    if (acc->busDev == NULL) {
        return false;
    }

    mpuContextData_t * ctx = busDeviceGetScratchpadMemory(acc->busDev);
    if (ctx->chipMagicNumber != 0x4265) {
        return false;
    }

    acc->initFn = icm42605AccInit;
    acc->readFn = icm42605AccRead;
    acc->accAlign = acc->busDev->param;

    return true;
}

static const gyroFilterAndRateConfig_t icm42605GyroConfigs[] = {
    /*                            DLPF  ODR */
    { GYRO_LPF_256HZ,   8000,   { 6,    3  } },
    { GYRO_LPF_256HZ,   4000,   { 5,    4  } },
    { GYRO_LPF_256HZ,   2000,   { 3,    5  } },
    { GYRO_LPF_256HZ,   1000,   { 1,    6  } },
    { GYRO_LPF_256HZ,    500,   { 0,    15 } },
};

static void icm42605AccAndGyroInit(gyroDev_t *gyro)
{
    busDevice_t * dev = gyro->busDev;
    const gyroFilterAndRateConfig_t * config = chooseGyroConfig(gyro->lpf, 1000000 / gyro->requestedSampleIntervalUs,
                                                                &icm42605GyroConfigs[0], ARRAYLEN(icm42605GyroConfigs));
    gyro->sampleRateIntervalUs = 1000000 / config->gyroRateHz;

    busSetSpeed(dev, BUS_SPEED_INITIALIZATION);

    // Only ODR, full scale and mode may change while the sensors run ("Register values modification"), so configure them off
    setUserBank(dev, ICM426XX_BANK_SELECT0);
    busWrite(dev, ICM42605_RA_PWR_MGMT0, 0);

    // FS_SEL 0 is 4000 deg/s and 32G on the ICM-42686-P and IIM-42653
    const uint8_t fsSel = (((1 << ICM42605_VARIANT_42686P) | (1 << ICM42605_VARIANT_IIM42653)) >> icm42605DetectedVariant) & 1;

    /* ODR and dynamic range */
    busWrite(dev, ICM42605_RA_GYRO_CONFIG0, fsSel << 5 | (config->gyroConfigValues[1] & 0x0F));    /* 2000 deg/s */
    busWrite(dev, ICM42605_RA_ACCEL_CONFIG0, fsSel << 5 | (config->gyroConfigValues[1] & 0x0F));    /* 16 G deg/s */

    /* LPF bandwidth */
    // low latency, same as BF
    busWrite(dev, ICM42605_RA_GYRO_ACCEL_CONFIG0, ICM42605_ACCEL_UI_FILT_BW_LOW_LATENCY | ICM42605_GYRO_UI_FILT_BW_LOW_LATENCY);

    const aafConfig_t *aafConfig = icm42605DetectedVariant == ICM42605_VARIANT_42605 ? &aaf42605 : &aaf42688;
    setUserBank(dev, ICM426XX_BANK_SELECT1);
    busWrite(dev, ICM426XX_RA_GYRO_CONFIG_STATIC3, aafConfig->delt);
    busWrite(dev, ICM426XX_RA_GYRO_CONFIG_STATIC4, aafConfig->deltSqr & 0xFF);
    busWrite(dev, ICM426XX_RA_GYRO_CONFIG_STATIC5, (aafConfig->deltSqr >> 8) | (aafConfig->bitshift << 4));

    setUserBank(dev, ICM426XX_BANK_SELECT2);
    busWrite(dev, ICM426XX_RA_ACCEL_CONFIG_STATIC2, aafConfig->delt << 1);
    busWrite(dev, ICM426XX_RA_ACCEL_CONFIG_STATIC3, aafConfig->deltSqr & 0xFF);
    busWrite(dev, ICM426XX_RA_ACCEL_CONFIG_STATIC4, (aafConfig->deltSqr >> 8) | (aafConfig->bitshift << 4));

    setUserBank(dev, ICM426XX_BANK_SELECT0);
    busWrite(dev, ICM42605_RA_INT_CONFIG, ICM42605_INT1_MODE_PULSED | ICM42605_INT1_DRIVE_CIRCUIT_PP | ICM42605_INT1_POLARITY_ACTIVE_HIGH);
    busWrite(dev, ICM42605_RA_INT_CONFIG0, ICM42605_UI_DRDY_INT_CLEAR_ON_SBR);

    uint8_t intConfig1Value;

    busWrite(dev, ICM42605_RA_INT_SOURCE0, ICM42605_UI_DRDY_INT1_EN_ENABLED);

    // Datasheet says: "User should change setting to 0 from default setting of 1, for proper INT1 and INT2 pin operation"
    busRead(dev, ICM42605_RA_INT_CONFIG1, &intConfig1Value);

    intConfig1Value &= ~(1 << ICM42605_INT_ASYNC_RESET_BIT);
    intConfig1Value |= (ICM42605_INT_TPULSE_DURATION_8 | ICM42605_INT_TDEASSERT_DISABLED);

    busWrite(dev, ICM42605_RA_INT_CONFIG1, intConfig1Value);

    //Disable AFSR as in BF and Ardupilot
    uint8_t intfConfig1Value;
    busRead(dev, ICM42605_INTF_CONFIG1, &intfConfig1Value);
    intfConfig1Value &= ~ICM42605_INTF_CONFIG1_AFSR_MASK;
    intfConfig1Value |= ICM42605_INTF_CONFIG1_AFSR_DISABLE;
    busWrite(dev, ICM42605_INTF_CONFIG1, intfConfig1Value);

    busWrite(dev, ICM42605_RA_PWR_MGMT0, ICM42605_PWR_MGMT0_TEMP_DISABLE_OFF | ICM42605_PWR_MGMT0_ACCEL_MODE_LN | ICM42605_PWR_MGMT0_GYRO_MODE_LN);
    // The gyro gives valid data 30 ms after it is turned on (the datasheet asks no writes for the first 200 us)
    delay(30);

    busSetSpeed(dev, BUS_SPEED_FAST);

#if defined(USE_SPI_DATA_READY)
    gyro->dataReadyDriver = &icm426xxDataReady;
#endif
}

static bool icm42605DeviceDetect(busDevice_t * dev)
{
    busSetSpeed(dev, BUS_SPEED_INITIALIZATION);

    // Registers answer 1 ms after power-up
    for (int attempt = 0; attempt < 20; attempt++) {
        delay(1);

        uint8_t whoAmI = 0;
        busRead(dev, MPU_RA_WHO_AM_I, &whoAmI);

        unsigned variant = 0;
        while (variant < ARRAYLEN(icm426xxWhoAmI) && whoAmI != icm426xxWhoAmI[variant]) {
            variant++;
        }

        if (variant == ARRAYLEN(icm426xxWhoAmI)) {
            // A warm restart can leave the chip on bank 1 to 4; only then select bank 0, so another chip on this CS is left alone
            uint8_t bank = 0;
            busRead(dev, ICM426XX_RA_REG_BANK_SEL, &bank);
            if (bank >= ICM426XX_BANK_SELECT1 && bank <= ICM426XX_BANK_SELECT4) {
                setUserBank(dev, ICM426XX_BANK_SELECT0);
            }
            continue;
        }

        icm42605DetectedVariant = variant;
        // Start from the reset values, not from what the last run left, so a failed write is sent again
        if (busWrite(dev, ICM426XX_RA_DEVICE_CONFIG, ICM426XX_DEVICE_CONFIG_SOFT_RESET)) {
            delay(1);
            return true;
        }
    }

    return false;
}

static bool icm42605GyroRead(gyroDev_t *gyro)
{
    uint8_t data[6];

    const bool ack = busReadBuf(gyro->busDev, ICM42605_RA_GYRO_DATA_X1, data, 6);
    if (!ack) {
        return false;
    }

    gyro->gyroADCRaw[X] = (float) int16_val_big_endian(data, 0);
    gyro->gyroADCRaw[Y] = (float) int16_val_big_endian(data, 1);
    gyro->gyroADCRaw[Z] = (float) int16_val_big_endian(data, 2);

    return true;
}

// Tenths of degC from TEMP_DATA / 132.48 + 25, with 13.248 = 1656 / 125
static int16_t icm42605TemperatureDeci(int16_t raw)
{
    return (raw * 125 + 250 * 1656) / 1656;
}

static bool icm42605ReadTemperature(gyroDev_t *gyro, int16_t * temp)
{
#if defined(USE_SPI_DATA_READY)
    int16_t raw;
    if (gyroDataReadyTemperature(gyro->busDev, &raw)) {
        *temp = icm42605TemperatureDeci(raw);
        return true;
    }
#endif

    uint8_t data[2];

    const bool ack = busReadBuf(gyro->busDev, ICM42605_RA_TEMP_DATA1, data, 2);
    if (!ack) {
        return false;
    }
    *temp = icm42605TemperatureDeci(int16_val_big_endian(data, 0));

    return true;
}

bool icm42605GyroDetect(gyroDev_t *gyro)
{
    gyro->busDev = busDeviceInit(BUSTYPE_ANY, DEVHW_ICM42605, gyro->imuSensorToUse, OWNER_MPU);
    if (gyro->busDev == NULL) {
        return false;
    }

    if (!icm42605DeviceDetect(gyro->busDev)) {
        busDeviceDeInit(gyro->busDev);
        return false;
    }

    // Magic number for ACC detection to indicate that we have detected icm42605 gyro
    mpuContextData_t * ctx = busDeviceGetScratchpadMemory(gyro->busDev);
    ctx->chipMagicNumber = 0x4265;

    gyro->initFn = icm42605AccAndGyroInit;
    gyro->readFn = icm42605GyroRead;
    gyro->intStatusFn = gyroCheckDataReady;
    gyro->temperatureFn = icm42605ReadTemperature;
    gyro->scale = 1.0f / 16.4f;     // 16.4 dps/lsb scalefactor
    gyro->gyroAlign = gyro->busDev->param;

    return true;
}

#endif
