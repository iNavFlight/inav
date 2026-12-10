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
#include "common/log.h"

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
#define ICM42605_UI_DRDY_INT_CLEAR_ON_SBR           ((0 << 5) || (0 << 4))
#define ICM42605_UI_DRDY_INT_CLEAR_ON_SBR_DUPLICATE ((0 << 5) || (0 << 4)) // duplicate settings in datasheet, Rev 1.2.
#define ICM42605_UI_DRDY_INT_CLEAR_ON_F1BR          ((1 << 5) || (0 << 4))
#define ICM42605_UI_DRDY_INT_CLEAR_ON_SBR_AND_F1BR  ((1 << 5) || (1 << 4))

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
} icm42605Variant_e;

static icm42605Variant_e icm42605DetectedVariant = ICM42605_VARIANT_42605;

typedef struct aafConfig_s {
    uint16_t freq;
    uint8_t delt;
    uint16_t deltSqr;
    uint8_t bitshift;
} aafConfig_t;

// Possible gyro Anti-Alias Filter (AAF) cutoffs for ICM-42688P
static aafConfig_t aafLUT42688[] = {  // see table in section 5.3 https://invensense.tdk.com/wp-content/uploads/2020/04/ds-000347_icm-42688-p-datasheet.pdf
    // freq, delt, deltSqr, bitshift
    { 42,  1,    1, 15 },
    { 84,  2,    4, 13 },
    {126,  3,    9, 12 },
    {170,  4,   16, 11 },
    {213,  5,   25, 10 },
    {258,  6,   36, 10 },
    {303,  7,   49,  9 },
    {536, 12,  144,  8 },
    {997, 21,  440,  6 },
    {1962, 37, 1376,  4 },
    { 0, 0, 0, 0}, // 42HZ
};

// Possible gyro Anti-Alias Filter (AAF) cutoffs for ICM-42688P
static aafConfig_t aafLUT42605[] = {  // see table in section 5.3 https://invensense.tdk.com/wp-content/uploads/2022/09/DS-000292-ICM-42605-v1.7.pdf
    // freq, delt, deltSqr, bitshift
    {  10,  1,    1, 15 },
    {  21,  2,    4, 13 },
    {  32,  3,    9, 12 },
    {  42,  4,   16, 11 },
    {  99,  9,   81,  9 },
    { 171, 15,  224,  7 },
    { 184, 16,  256,  7 },
    { 196, 17,  288,  7 },
    { 249, 21,  440,  6 },
    { 524, 39, 1536,  4 },
    { 995, 63, 3968,  3 },
    {   0,  0,    0,  0 }
};

static const aafConfig_t *getGyroAafConfig(icm42605Variant_e variant, const uint16_t desiredLpf);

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
    { GYRO_LPF_256HZ,   8000,   { 6,    3  } }, /* 400 Hz LPF */
    { GYRO_LPF_256HZ,   4000,   { 5,    4  } }, /* 250 Hz LPF */
    { GYRO_LPF_256HZ,   2000,   { 3,    5  } }, /* 250 Hz LPF */
    { GYRO_LPF_256HZ,   1000,   { 1,    6  } }, /* 250 Hz LPF */
    { GYRO_LPF_256HZ,    500,   { 0,    15 } }, /* 250 Hz LPF */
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

    uint8_t fsSel = 0;
    if (icm42605DetectedVariant == ICM42605_VARIANT_42686P) {
        fsSel = 1; // ICM-42686-P normal range: 2000 deg/s, 16G.
    }

    /* ODR and dynamic range */
    busWrite(dev, ICM42605_RA_GYRO_CONFIG0, fsSel << 5 | (config->gyroConfigValues[1] & 0x0F));    /* 2000 deg/s */
    busWrite(dev, ICM42605_RA_ACCEL_CONFIG0, fsSel << 5 | (config->gyroConfigValues[1] & 0x0F));    /* 16 G deg/s */

    /* LPF bandwidth */
    // low latency, same as BF
    busWrite(dev, ICM42605_RA_GYRO_ACCEL_CONFIG0, ICM42605_ACCEL_UI_FILT_BW_LOW_LATENCY | ICM42605_GYRO_UI_FILT_BW_LOW_LATENCY);

    if (gyro->lpf != GYRO_LPF_NONE) {
        // Configure gyro Anti-Alias Filter (see section 5.3 "ANTI-ALIAS FILTER")
        const aafConfig_t *aafConfig = getGyroAafConfig(icm42605DetectedVariant, gyro->lpf);
    
        setUserBank(dev, ICM426XX_BANK_SELECT1);
        busWrite(dev, ICM426XX_RA_GYRO_CONFIG_STATIC3, aafConfig->delt);
        busWrite(dev, ICM426XX_RA_GYRO_CONFIG_STATIC4, aafConfig->deltSqr & 0xFF);
        busWrite(dev, ICM426XX_RA_GYRO_CONFIG_STATIC5, (aafConfig->deltSqr >> 8) | (aafConfig->bitshift << 4));

        aafConfig = getGyroAafConfig(icm42605DetectedVariant, 256);  // This was hard coded on BF
        setUserBank(dev, ICM426XX_BANK_SELECT2);
        busWrite(dev, ICM426XX_RA_ACCEL_CONFIG_STATIC2, aafConfig->delt << 1);
        busWrite(dev, ICM426XX_RA_ACCEL_CONFIG_STATIC3, aafConfig->deltSqr & 0xFF);
        busWrite(dev, ICM426XX_RA_ACCEL_CONFIG_STATIC4, (aafConfig->deltSqr >> 8) | (aafConfig->bitshift << 4));
    }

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

        switch (whoAmI) {
            /* ICM42605, ICM42686P and ICM42688P share the register structure */
            case ICM42605_WHO_AM_I_CONST:
                icm42605DetectedVariant = ICM42605_VARIANT_42605;
                break;
            case ICM42686P_WHO_AM_I_CONST:
                icm42605DetectedVariant = ICM42605_VARIANT_42686P;
                break;
            case ICM42688P_WHO_AM_I_CONST:
                icm42605DetectedVariant = ICM42605_VARIANT_42688P;
                break;

            default: {
                // A warm restart can leave the chip on bank 1 to 4; only then select bank 0, so another chip on this CS is left alone
                uint8_t bank = 0;
                busRead(dev, ICM426XX_RA_REG_BANK_SEL, &bank);
                if (bank >= ICM426XX_BANK_SELECT1 && bank <= ICM426XX_BANK_SELECT4) {
                    setUserBank(dev, ICM426XX_BANK_SELECT0);
                }
                continue;
            }
        }

        // Start from the reset values, not from what the last run left
        busWrite(dev, ICM426XX_RA_DEVICE_CONFIG, ICM426XX_DEVICE_CONFIG_SOFT_RESET);
        delay(1);
        return true;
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

static bool icm42605ReadTemperature(gyroDev_t *gyro, int16_t * temp)
{
#if defined(USE_SPI_DATA_READY)
    int16_t raw;
    if (gyroDataReadyTemperature(gyro->busDev, &raw)) {
        *temp = (raw / 13.248) + 250; // as below, degC*10
        return true;
    }
#endif

    uint8_t data[2];

    const bool ack = busReadBuf(gyro->busDev, ICM42605_RA_TEMP_DATA1, data, 2);
    if (!ack) {
        return false;
    }
    // From datasheet: Temperature in Degrees Centigrade = (TEMP_DATA / 132.48) + 25 
    *temp = ( int16_val_big_endian(data, 0) / 13.248 ) + 250; // Temperature stored as degC*10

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

static uint16_t getAafFreq(const uint8_t gyroLpf)
{
    switch (gyroLpf) {
        default:
        case GYRO_LPF_256HZ:
            return 256;
        case GYRO_LPF_188HZ:
            return 188;
        case GYRO_LPF_98HZ:
            return 98;
        case GYRO_LPF_42HZ:
            return 42;
        case GYRO_LPF_20HZ:
            return 20;
        case GYRO_LPF_10HZ:
            return 10;
        case GYRO_LPF_5HZ:
            return 5;
        case GYRO_LPF_NONE:
            return 0;
    }
}

static const char *icm42605VariantName(icm42605Variant_e variant)
{
    switch (variant) {
    case ICM42605_VARIANT_42686P:
        return "42686P";
    case ICM42605_VARIANT_42688P:
        return "42688P";
    case ICM42605_VARIANT_42605:
    default:
        return "42605";
    }
}

static const aafConfig_t *getGyroAafConfig(icm42605Variant_e variant, const uint16_t desiredLpf)
{
    uint16_t desiredFreq = getAafFreq(desiredLpf);
    const aafConfig_t *aafConfigs = NULL;
    if (variant == ICM42605_VARIANT_42686P || variant == ICM42605_VARIANT_42688P) {
        aafConfigs = aafLUT42688;
    } else {
        aafConfigs = aafLUT42605;
    }
    int i;
    uint16_t selectedFreq = aafConfigs[0].freq;
    const aafConfig_t * candidate = &aafConfigs[0];

    // Choose closest supported LPF value
    for (i = 1; aafConfigs[i].freq != 0; i++) {
        if (ABS(desiredFreq - aafConfigs[i].freq) < ABS(desiredFreq - selectedFreq)) {
            selectedFreq = aafConfigs[i].freq;
            candidate = &aafConfigs[i];
        }
    }

    LOG_VERBOSE(GYRO, "ICM%s AAF CONFIG { %d, %d } -> { %d }; delt: %d deltSqr: %d, shift: %d",
                icm42605VariantName(variant),
                desiredLpf, desiredFreq,
                candidate->freq,
                candidate->delt, candidate->deltSqr, candidate->bitshift);

    return candidate;
}

#endif
