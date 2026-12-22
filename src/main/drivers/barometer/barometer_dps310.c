/*
 * This file is part of INAV.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, the contents of this file may be used under the terms
 * of the GNU General Public License Version 3, as described below:
 *
 * This file is free software: you may copy, redistribute and/or modify
 * it under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This file is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see http://www.gnu.org/licenses/.
 */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include <platform.h>

#include "common/maths.h"
#include "common/utils.h"

#include "drivers/bus.h"
#include "drivers/time.h"
#include "drivers/barometer/barometer.h"
#include "drivers/barometer/barometer_dps310.h"

// One chip family: ID 0x10 is DPS310, DPS368, SPL06-001 and SPL06-007, ID 0x11 is SPA06-003 and SPL07-003 (adds c31, c40)

#if defined(USE_BARO) && (defined(USE_BARO_DPS310) || defined(USE_BARO_SPL06))

#define DPS310_REG_PSR_B2           0x00
#define DPS310_REG_TMP_B2           0x03
#define DPS310_REG_PRS_CFG          0x06
#define DPS310_REG_TMP_CFG          0x07
#define DPS310_REG_MEAS_CFG         0x08
#define DPS310_REG_CFG_REG          0x09
#define DPS310_REG_RESET            0x0C
#define DPS310_REG_ID               0x0D
#define DPS310_REG_COEF             0x10
#define DPS310_REG_COEF_SRCE        0x28    // ID 0x10 only

#define DPS310_ID                   0x10
#define SPA06_ID                    0x11

#define DPS310_COEF_LEN             18
#define SPA06_COEF_LEN              21

#define DPS310_RESET_SOFT_RST       0x09

#define DPS310_MEAS_CFG_COEF_RDY    (1 << 7)
#define DPS310_MEAS_CFG_SENSOR_RDY  (1 << 6)
#define DPS310_MEAS_CFG_TMP_RDY     (1 << 5)
#define DPS310_MEAS_CFG_PRS_RDY     (1 << 4)
#define DPS310_MEAS_CFG_TMP_SINGLE  0x02
#define DPS310_MEAS_CFG_CONTINUOUS  0x07    // bit 3 = 0 picks the internal temperature sensor on ID 0x11, as recommended

// 32 x 27.6 ms of pressure and 4 x 3.6 ms of temperature: 898 ms of measuring per second, the datasheet limit is 1 s
#define DPS310_PRS_CFG_32HZ_16X     0x54
#define DPS310_TMP_CFG_4HZ_1X       0x20
#define DPS310_CFG_REG_P_SHIFT      0x04    // required above 8x
#define DPS310_TMP_EXT              0x80    // same bit in COEF_SRCE and TMP_CFG

#define DPS310_KP_16X               253952.0f
#define DPS310_KT_1X                524288.0f

// The temperature phase only waits: status reads start 3 ms before the next result is due, to absorb clock drift
#define DPS310_SAMPLE_PERIOD_US     31250
#define DPS310_POLL_US              1000
#define DPS310_POLL_EARLY_US        3000
// Status reads start 3 ms early, about 2 ms apart: this many in a row without a result is 11 ms late, the chip stopped measuring
#define DPS310_POLL_MAX_MISSES      8

#define DETECTION_MAX_RETRY_COUNT   5
#define DPS310_ADDRESS_COUNT        2

// In register order: the coefficients are one big-endian bit stream
typedef enum {
    COEF_C0, COEF_C1, COEF_C00, COEF_C10, COEF_C01, COEF_C11, COEF_C20, COEF_C21, COEF_C30, COEF_C31, COEF_C40,
    COEF_COUNT
} dps310Coef_e;

static const uint8_t coefBits[COEF_COUNT] = { 12, 12, 20, 20, 16, 16, 16, 16, 16, 12, 12 };

static float coef[COEF_COUNT];
static float temperatureScaled;
static int32_t pressureRaw;

// Targets of the non-blocking reads
static uint8_t measCfg;
static uint8_t resultBuf[6];
static bool resultReady;
static bool readingResult;
static uint8_t statusMisses;
static timeUs_t statusReadAtUs;

static int32_t signExtend(uint32_t raw, unsigned bits)
{
    const uint32_t sign = 1U << (bits - 1);
    return (int32_t)((raw ^ sign) - sign);
}

static int32_t read24(const uint8_t *buf)
{
    return signExtend(((uint32_t)buf[0] << 16) | ((uint32_t)buf[1] << 8) | buf[2], 24);
}

static void setTemperature(const uint8_t *buf)
{
    temperatureScaled = read24(buf) * (1.0f / DPS310_KT_1X);
}

static bool waitForStatus(busDevice_t *busDev, uint8_t flags)
{
    // Coefficients come 40 ms after a reset, a 1x temperature measurement takes 3.6 ms
    for (int i = 0; i < 20; i++) {
        delay(5);
        uint8_t status;
        if (busRead(busDev, DPS310_REG_MEAS_CFG, &status) && (status & flags) == flags) {
            return true;
        }
    }

    return false;
}

static bool deviceConfigure(busDevice_t *busDev, uint8_t chipId)
{
    // The chip may not acknowledge its own reset
    busWrite(busDev, DPS310_REG_RESET, DPS310_RESET_SOFT_RST);

    if (!waitForStatus(busDev, DPS310_MEAS_CFG_COEF_RDY | DPS310_MEAS_CFG_SENSOR_RDY)) {
        return false;
    }

    // ID 0x10 has no c31 and c40: their bytes stay 0
    uint8_t raw[SPA06_COEF_LEN] = { 0 };
    if (!busReadBuf(busDev, DPS310_REG_COEF, raw, chipId == SPA06_ID ? SPA06_COEF_LEN : DPS310_COEF_LEN)) {
        return false;
    }

    const uint8_t *src = raw;
    uint32_t stream = 0;
    unsigned streamBits = 0;
    for (int i = 0; i < COEF_COUNT; i++) {
        while (streamBits < coefBits[i]) {
            stream = (stream << 8) | *src++;
            streamBits += 8;
        }
        streamBits -= coefBits[i];
        coef[i] = signExtend((stream >> streamBits) & ((1U << coefBits[i]) - 1), coefBits[i]);
    }

    uint8_t tmpCfg = DPS310_TMP_CFG_4HZ_1X;

    if (chipId != SPA06_ID) {
        // The coefficients belong to one of the two temperature sensors, the other one reads about 27 degC off
        uint8_t coefSrce;
        // Not listed in the SPL06-001 datasheet; read twice, so that one bus error does not change the sensor
        if (!busRead(busDev, DPS310_REG_COEF_SRCE, &coefSrce) && !busRead(busDev, DPS310_REG_COEF_SRCE, &coefSrce)) {
            coefSrce = DPS310_TMP_EXT;
        }
        tmpCfg |= coefSrce & DPS310_TMP_EXT;

        // Infineon's fix for DPS310 parts whose fuses give a wrong temperature, harmless on the others
        static const uint8_t fuseFix[][2] = {
            { 0x0E, 0xA5 }, { 0x0F, 0x96 }, { 0x62, 0x02 }, { 0x0E, 0x00 }, { 0x0F, 0x00 }
        };
        for (unsigned i = 0; i < ARRAYLEN(fuseFix); i++) {
            busWrite(busDev, fuseFix[i][0], fuseFix[i][1]);
        }
    }

    if (!busWrite(busDev, DPS310_REG_PRS_CFG, DPS310_PRS_CFG_32HZ_16X) ||
        !busWrite(busDev, DPS310_REG_TMP_CFG, tmpCfg) ||
        !busWrite(busDev, DPS310_REG_CFG_REG, DPS310_CFG_REG_P_SHIFT)) {
        return false;
    }

    // One temperature before the background mode, so that the first pressure is compensated too
    uint8_t tmp[3];
    if (!busWrite(busDev, DPS310_REG_MEAS_CFG, DPS310_MEAS_CFG_TMP_SINGLE) ||
        !waitForStatus(busDev, DPS310_MEAS_CFG_TMP_RDY) ||
        !busReadBuf(busDev, DPS310_REG_TMP_B2, tmp, sizeof(tmp))) {
        return false;
    }
    setTemperature(tmp);

    resultReady = false;

    return busWrite(busDev, DPS310_REG_MEAS_CFG, DPS310_MEAS_CFG_CONTINUOUS);
}

static bool deviceStartRead(baroDev_t *baro)
{
    readingResult = resultReady;
    if (!readingResult) {
        statusReadAtUs = micros();
        return busReadBufStart(baro->busDev, DPS310_REG_MEAS_CFG, &measCfg, sizeof(measCfg));
    }

    // One result read per status read: a failed transfer skips get_up, and the status is read again
    resultReady = false;
    // The temperature is measured right after the pressure: read it only once TMP_RDY said it is complete
    const uint8_t length = (measCfg & DPS310_MEAS_CFG_TMP_RDY) ? 6 : 3;
    return busReadBufStart(baro->busDev, DPS310_REG_PSR_B2, resultBuf, length);
}

static bool deviceReadResult(baroDev_t *baro)
{
    if (!readingResult) {
        // A status read: the phase restarts and reads the result next, or the status again
        resultReady = (measCfg & DPS310_MEAS_CFG_PRS_RDY) != 0;
        if (resultReady) {
            statusMisses = 0;
        } else if (statusMisses < DPS310_POLL_MAX_MISSES) {
            statusMisses++;
        }
        // A chip that stopped measuring is asked once a period, not every 2 ms
        baro->up_delay = statusMisses >= DPS310_POLL_MAX_MISSES ? DPS310_SAMPLE_PERIOD_US : DPS310_POLL_US;
        return false;
    }

    pressureRaw = read24(&resultBuf[0]);
    if (measCfg & DPS310_MEAS_CFG_TMP_RDY) {
        setTemperature(&resultBuf[3]);
    }

    // The next result is due one period after the status read that found this one; baroUpdate adds up_delay to ut_delay.
    // At least half a period: HITL keeps publishing at the last ut_delay + up_delay, this holds it between 32 and 60 Hz
    const timeDelta_t untilPoll = cmpTimeUs(statusReadAtUs + DPS310_SAMPLE_PERIOD_US - DPS310_POLL_EARLY_US, micros());
    baro->ut_delay = constrain(untilPoll - DPS310_POLL_US, DPS310_SAMPLE_PERIOD_US / 2,
                               DPS310_SAMPLE_PERIOD_US - DPS310_POLL_US);

    return true;
}

static bool deviceCalculate(baroDev_t *baro, int32_t *pressure, int32_t *temperature)
{
    UNUSED(baro);

    const float p = pressureRaw * (1.0f / DPS310_KP_16X);
    const float t = temperatureScaled;

    // c31 and c40 are 0 on the ID 0x10 chips, which leaves their formula
    *pressure = lrintf(coef[COEF_C00] +
                       p * (coef[COEF_C10] + p * (coef[COEF_C20] + p * (coef[COEF_C30] + p * coef[COEF_C40]))) +
                       t * (coef[COEF_C01] + p * (coef[COEF_C11] + p * (coef[COEF_C21] + p * coef[COEF_C31]))));
    *temperature = lrintf((coef[COEF_C0] * 0.5f + coef[COEF_C1] * t) * 100);

    return true;
}

static bool deviceDetect(baroDev_t *baro, devHardwareType_e firstHw, int count)
{
    busDevice_t *candidates[DPS310_ADDRESS_COUNT] = { NULL };
    int candidateCount = 0;

    for (int index = 0; index < count; index++) {
        candidates[index] = busDeviceInit(BUSTYPE_ANY, firstHw + index, 0, OWNER_BARO);
        if (candidates[index]) {
            busSetSpeed(candidates[index], BUS_SPEED_STANDARD);
            candidateCount++;
        }
    }

    baro->busDev = NULL;

    // All addresses share one retry window: a late chip keeps the full window and a second address adds no boot delay
    for (int retry = 0; retry < DETECTION_MAX_RETRY_COUNT && candidateCount > 0 && !baro->busDev; retry++) {
        delay(100);

        for (int index = 0; index < count && !baro->busDev; index++) {
            uint8_t chipId;
            if (!candidates[index] || !busRead(candidates[index], DPS310_REG_ID, &chipId) ||
                (chipId != DPS310_ID && chipId != SPA06_ID)) {
                continue;
            }

            if (deviceConfigure(candidates[index], chipId)) {
                baro->busDev = candidates[index];
            } else {
                busDeviceDeInit(candidates[index]);
                candidates[index] = NULL;
                candidateCount--;
            }
        }
    }

    for (int index = 0; index < count; index++) {
        if (candidates[index] && candidates[index] != baro->busDev) {
            busDeviceDeInit(candidates[index]);
        }
    }

    if (!baro->busDev) {
        return false;
    }

    baro->combined_read = false;

    baro->ut_delay = DPS310_SAMPLE_PERIOD_US - DPS310_POLL_US;
    baro->start_ut = NULL;
    baro->read_ut = NULL;
    baro->get_ut = NULL;

    baro->up_delay = DPS310_POLL_US;
    baro->start_up = NULL;
    baro->read_up = deviceStartRead;
    baro->get_up = deviceReadResult;

    baro->calculate = deviceCalculate;

    return true;
}

// baro_hardware DPS310 and SPL06 only differ in the bus devices they probe
#if defined(USE_BARO_DPS310)
bool baroDPS310Detect(baroDev_t *baro)
{
    return deviceDetect(baro, DEVHW_DPS310_0, DPS310_ADDRESS_COUNT);
}
#endif

#if defined(USE_BARO_SPL06)
bool baroSPL06Detect(baroDev_t *baro)
{
    return deviceDetect(baro, DEVHW_SPL06, 1);
}
#endif

#endif
