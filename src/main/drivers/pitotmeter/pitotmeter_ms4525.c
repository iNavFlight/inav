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

#include <stdbool.h>
#include <stdint.h>

#include <platform.h>
#include <build/debug.h>

#include "common/utils.h"
#include "common/maths.h"
#include "drivers/bus_i2c.h"
#include "drivers/time.h"
#include "drivers/pitotmeter/pitotmeter.h"

// MS4525, Standard address 0x28
#define MS4525_ADDR                 0x28

typedef struct __attribute__ ((__packed__)) ms4525Ctx_s {
    bool     dataValid;
    uint32_t ms4525_ut;
    uint32_t ms4525_up;
} ms4525Ctx_t;

STATIC_ASSERT(sizeof(ms4525Ctx_t) < BUS_SCRATCHPAD_MEMORY_SIZE, busDevice_scratchpad_memory_too_small);

// Targets of the non-blocking reads, filled by the bus driver in the background
static uint8_t ms4525Frames[2][4];          // two consecutive data frames, averaged and checked against each other
static uint8_t ms4525MeasurementRequest;    // byte returned by the measurement request command, not used

static bool ms4525_start(pitotDev_t * pitot)
{
    // A one byte read is the measurement request command, the answer itself is not used
    return busReadBufStart(pitot->busDev, 0xFF, &ms4525MeasurementRequest, 1);
}

/*
 * Two data frames per sample: the first step fetches frame 0, the second one frame 1. They are no longer read back to
 * back but one task run (about 1 ms) apart. That does not change what is compared: the sensor converts once per
 * measurement request and keeps the result, so both frames carry the same measurement (frame 1 with the stale status)
 * and a difference between them can only come from the bus.
 */
static busReadStepResult_e ms4525_read_start(pitotDev_t * pitot, bool firstStep)
{
    uint8_t * const frame = ms4525Frames[firstStep ? 0 : 1];

    if (!busReadBufStart(pitot->busDev, 0xFF, frame, sizeof(ms4525Frames[0]))) {
        return BUS_READ_STEP_BUSY;
    }

    return firstStep ? BUS_READ_STEP_NEXT : BUS_READ_STEP_LAST;
}

static bool ms4525_read(pitotDev_t * pitot)
{
    const uint8_t * const rxbuf1 = ms4525Frames[0];
    const uint8_t * const rxbuf2 = ms4525Frames[1];

    ms4525Ctx_t * ctx = busDeviceGetScratchpadMemory(pitot->busDev);
    ctx->dataValid = false;

    const uint8_t status = ((rxbuf1[0] & 0xC0) >> 6);
    if (status == 2 || status == 3) {
        return false;
    }

    int16_t dP_raw1, dT_raw1;
    int16_t dP_raw2, dT_raw2;

    dP_raw1 = 0x3FFF & ((rxbuf1[0] << 8) + rxbuf1[1]);
    dT_raw1 = (0xFFE0 & ((rxbuf1[2] << 8) + rxbuf1[3])) >> 5;
    dP_raw2 = 0x3FFF & ((rxbuf2[0] << 8) + rxbuf2[1]);
    dT_raw2 = (0xFFE0 & ((rxbuf2[2] << 8) + rxbuf2[3])) >> 5;

    // reject any values that are the absolute minimum or maximums these
    // can happen due to gnd lifts or communication errors on the bus
    if (dP_raw1 == 0x3FFF || dP_raw1 == 0 || dT_raw1 == 0x7FF || dT_raw1 == 0 ||
        dP_raw2 == 0x3FFF || dP_raw2 == 0 || dT_raw2 == 0x7FF || dT_raw2 == 0) {
        return false;
    }

    // reject any double reads where the value has shifted in the upper more than 0xFF
    if (ABS(dP_raw1 - dP_raw2) > 0xFF || ABS(dT_raw1 - dT_raw2) > 0xFF) {
        return false;
    }

    // Data valid, update ut/up values
    ctx->dataValid = true;
    ctx->ms4525_up = (dP_raw1 + dP_raw2) / 2;
    ctx->ms4525_ut = (dT_raw1 + dT_raw2) / 2;

    return true;
}

static void ms4525_calculate(pitotDev_t * pitot, float *pressure, float *temperature)
{
    ms4525Ctx_t * ctx = busDeviceGetScratchpadMemory(pitot->busDev);

    const float P_max = 1.0f;
    const float P_min = -P_max;
    const float PSI_to_Pa = 6894.757f;

    //float dP = ctx->ms4525_up * 10.0f * 0.1052120688f;
    const float dP_psi = -((ctx->ms4525_up - 0.1f * 16383) * (P_max - P_min) / (0.8f * 16383) + P_min);
    float dP = dP_psi * PSI_to_Pa;
    float T  = C_TO_KELVIN((float)(200.0f * (int32_t)ctx->ms4525_ut) / 2047.0f - 50.0f);

    if (pressure) {
        *pressure = dP;    // Pa
    }

    if (temperature) {
        *temperature = T; // K
    }
}

bool ms4525Detect(pitotDev_t * pitot)
{
    uint8_t rxbuf[4];
    bool ack = false;

    pitot->busDev = busDeviceInit(BUSTYPE_I2C, DEVHW_MS4525, 0, OWNER_AIRSPEED);
    if (pitot->busDev == NULL) {
        return false;
    }

    // Read twice to fix:
    // Sending a start-stop condition without any transitions on the SCL line (no clock pulses in between) creates a
    // communication error for the next communication, even if the next start condition is correct and the clock pulse is applied.
    // An additional start condition must be sent, which results in restoration of proper communication.
    ack = busReadBuf(pitot->busDev, 0xFF, rxbuf, 4);
    ack = busReadBuf(pitot->busDev, 0xFF, rxbuf, 4);
    if (!ack) {
        return false;
    }

    // Initialize busDev data
    ms4525Ctx_t * ctx = busDeviceGetScratchpadMemory(pitot->busDev);
    ctx->dataValid = false;
    ctx->ms4525_ut = 0;
    ctx->ms4525_up = 0;

    // Initialize pitotDev object
    pitot->delay = 10000;
    pitot->calibThreshold = 0.00005f;   // noisy sensor
    pitot->start = ms4525_start;
    pitot->readStart = ms4525_read_start;
    pitot->get = ms4525_read;
    pitot->calculate = ms4525_calculate;
    return true;
}
