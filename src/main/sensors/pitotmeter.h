/*
 * This file is part of Cleanflight.
 *
 * Cleanflight is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Cleanflight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Cleanflight.  If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include "config/parameter_group.h"
#include "common/filter.h"
#include "common/calibration.h"
#include "common/time.h"

#include "drivers/pitotmeter/pitotmeter.h"

typedef enum {
    PITOT_NONE = 0,
    PITOT_AUTODETECT = 1,
    PITOT_MS4525 = 2,
    PITOT_ADC = 3,
    PITOT_VIRTUAL = 4,
    PITOT_FAKE = 5,
    PITOT_MSP = 6,
    PITOT_DLVR = 7,
    PITOT_MS5525 = 8,
} pitotSensor_e;

#define PITOT_MAX  PITOT_FAKE
#define PITOT_SAMPLE_COUNT_MAX   48

typedef struct pitotmeterConfig_s {
    uint8_t pitot_hardware;                 // Pitotmeter hardware to use
    uint16_t pitot_lpf_milli_hz;            // additional LPF to reduce pitot noise in [0.001Hz]
    float pitot_scale;                      // scale value
} pitotmeterConfig_t;

PG_DECLARE(pitotmeterConfig_t, pitotmeterConfig);

typedef struct pito_s {
    pitotDev_t dev;
    float airSpeed;

    zeroCalibrationScalar_t zeroCalibration;
    pt1Filter_t lpfState;
    timeUs_t lastMeasurementUs;
    timeMs_t lastSeenHealthyMs;

    float pressureZero;
    float pressure;
    float temperature;
} pitot_t;

#ifdef USE_PITOT

extern pitot_t pitot;

// Regular sample rate of the pitot task and the retry delay while a non-blocking read is on the bus
#define PITOT_UPDATE_RATE_HZ        50
#define PITOT_UPDATE_PERIOD_US      (1000000 / PITOT_UPDATE_RATE_HZ)
#define PITOT_READ_RETRY_US         1000
// Added to the sensor delay when the next read is scheduled. The scheduler counts the period from the start of its loop,
// the task gets the time only after the loop's own work, which varies from run to run, so a run can start a little
// before the time asked for
#define PITOT_SCHEDULE_SLACK_US     100

bool pitotInit(void);
bool pitotIsCalibrationComplete(void);
void pitotStartCalibration(void);
uint32_t pitotUpdate(timeUs_t currentTimeUs);   // currentTimeUs as the scheduler passes it, returns the delay until the next call [us]
float getAirspeedEstimate(void);
bool pitotIsHealthy(void);
bool pitotIsValidForAirspeed(bool requireAccuratePitot);
bool pitotHardwareHasFailed(void);

#endif
