/*
 * This file is part of Betaflight.
 *
 * Betaflight is free software. You can redistribute this software
 * and/or modify this software under the terms of the GNU General
 * Public License as published by the Free Software Foundation,
 * either version 3 of the License, or (at your option) any later
 * version.
 *
 * Betaflight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software.
 *
 * If not, see <http://www.gnu.org/licenses/>.
 */

#include <math.h>

#include "platform.h"
#include "drivers/dshot/bidir_dshot.h"
#include "drivers/time.h"

// Bidirectional DSHOT telemetry only: GCR symbol decoding shared by the timer and bitbang
// capture paths, eRPM / EDT decoding, RPM state for the RPM filter and the ESC sensor. Frame
// generation, DMA and DSHOT commands for plain DSHOT live in dshot.c under USE_DSHOT. Every
// user of this API is guarded by USE_DSHOT_BIDIR.
//
// Values are published as decoded, unfiltered: frames arrive at the DSHOT frame rate, which
// follows the scheduler's idle time rather than any fixed period, so smoothing belongs to the
// consumer that samples them at a known rate (rpmFilterUpdateTask()).

#ifdef USE_DSHOT_BIDIR

#include "flight/mixer.h"

// Only eRPM, temperature, voltage and current are kept; the EDT debug and status frames
// have no consumer and just mark their type as seen
#define DSHOT_TELEMETRY_STORED_TYPE_COUNT (DSHOT_TELEMETRY_TYPE_CURRENT + 1)

// A silent ESC (reset, brownout, desync) must not leave the RPM notches on its last speed.
// Replies come with every frame, so this is far longer than any regular gap, EDT included
#define DSHOT_ERPM_TIMEOUT_MS 100

typedef struct {
    uint16_t telemetryData[DSHOT_TELEMETRY_STORED_TYPE_COUNT];
    uint8_t telemetryTypes;     // bit per dshotTelemetryType_e seen since boot
    timeMs_t lastErpmMs;        // millis(), not micros(): a dead ESC must not turn fresh on wrap
} dshotTelemetryMotorState_t;

// Runtime state; the setting is motorConfig()->useDshotTelemetry
static bool dshotTelemetryActive = false;

static dshotTelemetryMotorState_t motorTelemetry[MAX_SUPPORTED_MOTORS];
static float erpmToHz;

// 5-bit GCR symbol to its nibble. An invalid quintet must fail the frame by itself (as in
// Betaflight's bitbang decoder, its timer decoder maps them to 0): with 0 a frame with two
// damaged quintets passes whenever the nibbles happen to XOR to 0xf, and the checksum alone
// misses one in sixteen
#define GCR_INVALID 0xffffffff
static const uint32_t gcrDecode[32] = {
    GCR_INVALID, GCR_INVALID, GCR_INVALID, GCR_INVALID, GCR_INVALID, GCR_INVALID, GCR_INVALID, GCR_INVALID,
    GCR_INVALID, 9, 10, 11, GCR_INVALID, 13, 14, 15,
    GCR_INVALID, GCR_INVALID, 2, 3, GCR_INVALID, 5, 6, 7,
    GCR_INVALID, 0, 8, 1, GCR_INVALID, 4, 12, GCR_INVALID
};

uint16_t dshotDecodeGcr(uint32_t value)
{
    value &= 0xfffff;

    uint32_t decodedValue = gcrDecode[value & 0x1f];
    decodedValue |= gcrDecode[(value >> 5) & 0x1f] << 4;
    decodedValue |= gcrDecode[(value >> 10) & 0x1f] << 8;
    decodedValue |= gcrDecode[(value >> 15) & 0x1f] << 12;

    uint32_t csum = decodedValue;
    csum = csum ^ (csum >> 8); // xor bytes
    csum = csum ^ (csum >> 4); // xor nibbles

    if ((csum & 0xf) != 0xf || decodedValue > 0xffff) {
        return DSHOT_TELEMETRY_INVALID;
    }

    return decodedValue >> 4;
}

static uint32_t dshotDecodeErpmTelemetryValue(uint16_t value)
{
    if (value == 0x0fff) {
        return 0;
    }

    value = (value & 0x01ff) << ((value & 0xfe00) >> 9);
    if (!value) {
        return DSHOT_TELEMETRY_INVALID;
    }

    return (1000000 * 60 / 100 + value / 2) / value;
}

static void dshotDecodeTelemetryValue(uint16_t value, uint8_t motorIndex, uint32_t *decoded, dshotTelemetryType_e *type)
{
    const bool edtEnabled = motorConfig()->useDshotEdt || (motorTelemetry[motorIndex].telemetryTypes & DSHOT_EXTENDED_TELEMETRY_MASK) != 0;
    const unsigned telemetryType = (value & 0x0f00) >> 8;
    const bool isErpm = !edtEnabled || (telemetryType & 0x01) || (telemetryType == 0);

    if (isErpm) {
        *decoded = dshotDecodeErpmTelemetryValue(value);
        *type = DSHOT_TELEMETRY_TYPE_ERPM;
    } else {
        // EDT frame types 2, 4, ... 14 are the enum values 1..7 in order
        *type = telemetryType >> 1;
        *decoded = value & 0x00ff;
    }
}

bool dshotTelemetryIsActive(void)
{
    return dshotTelemetryActive;
}

void dshotTelemetrySetActive(bool active)
{
    dshotTelemetryActive = active;
}

void dshotTelemetryInit(void)
{
    if (!dshotTelemetryActive) {
        return;
    }

    erpmToHz = ERPM_PER_LSB / 60.0f / (motorConfig()->motorPoleCount / 2.0f);
}

void dshotProcessPacket(uint16_t rawValue, uint8_t motorIndex)
{
    if (!dshotTelemetryActive || motorIndex >= MAX_SUPPORTED_MOTORS) {
        return;
    }

    // As in Betaflight, a window without a reply is not counted: an ESC may skip replies
    // when busy, so only replies that were at least partly captured count
    if (rawValue == DSHOT_TELEMETRY_NOEDGE) {
        return;
    }

    escFrameCounter_t *frames = escSensorFrameCounter(motorIndex);
    frames->total++;

    if (rawValue == DSHOT_TELEMETRY_INVALID) {
        return;
    }

    dshotTelemetryType_e type;
    uint32_t decoded;
    dshotDecodeTelemetryValue(rawValue, motorIndex, &decoded, &type);
    if (decoded == DSHOT_TELEMETRY_INVALID) {
        return;
    }

    frames->valid++;

    motorTelemetry[motorIndex].telemetryTypes |= (1 << type);
    if (type < DSHOT_TELEMETRY_STORED_TYPE_COUNT) {
        motorTelemetry[motorIndex].telemetryData[type] = decoded;
    }
    if (type == DSHOT_TELEMETRY_TYPE_ERPM) {
        motorTelemetry[motorIndex].lastErpmMs = millis();
    }

#ifdef USE_ESC_SENSOR
    // Nothing to publish without a fresh eRPM value (an EDT frame may come first, or outlive it)
    escSensorData_t data;
    if (dshotTelemetryGetEscSensorData(&data, motorIndex)) {
        escSensorSetDshotData(motorIndex, data.rpm, data.temperature, data.voltage, data.current);
    }
#endif
}

// lastErpmMs starts at 0, so this is also false before the first eRPM frame (an EDT frame may
// come first); the first DSHOT frame goes out long after the first DSHOT_ERPM_TIMEOUT_MS of boot
bool dshotTelemetryIsFresh(uint8_t motorIndex)
{
    return millis() - motorTelemetry[motorIndex].lastErpmMs <= DSHOT_ERPM_TIMEOUT_MS;
}

float dshotTelemetryGetFrequencyHz(uint8_t motorIndex)
{
    if (!dshotTelemetryIsFresh(motorIndex)) {
        return 0.0f;
    }

    return motorTelemetry[motorIndex].telemetryData[DSHOT_TELEMETRY_TYPE_ERPM] * erpmToHz;
}

float dshotTelemetryGetRpm(uint8_t motorIndex)
{
    return dshotTelemetryGetFrequencyHz(motorIndex) * 60.0f;
}

bool dshotTelemetryGetEscSensorData(escSensorData_t *data, uint8_t motorIndex)
{
    if (!dshotTelemetryActive || motorIndex >= MAX_SUPPORTED_MOTORS) {
        return false;
    }

    // Not the sticky ERPM bit of telemetryTypes: once eRPM has timed out, an EDT frame must not
    // hand the ESC sensor a timed-out RPM and the old values as fresh data
    if (!dshotTelemetryIsFresh(motorIndex)) {
        return false;
    }

    const dshotTelemetryMotorState_t *state = &motorTelemetry[motorIndex];

    // escSensorData_t units: rpm (mechanical), degrees C, 0.01 V, 0.01 A. EDT reports
    // the temperature in degrees C, the voltage in 0.25 V and the current in 1 A steps.
    data->rpm = lrintf(dshotTelemetryGetRpm(motorIndex));
    data->temperature = (state->telemetryTypes & (1 << DSHOT_TELEMETRY_TYPE_TEMPERATURE)) ? state->telemetryData[DSHOT_TELEMETRY_TYPE_TEMPERATURE] : 0;
    data->voltage = (state->telemetryTypes & (1 << DSHOT_TELEMETRY_TYPE_VOLTAGE)) ? state->telemetryData[DSHOT_TELEMETRY_TYPE_VOLTAGE] * 25 : 0;
    data->current = (state->telemetryTypes & (1 << DSHOT_TELEMETRY_TYPE_CURRENT)) ? state->telemetryData[DSHOT_TELEMETRY_TYPE_CURRENT] * 100 : 0;

    return true;
}

#endif
