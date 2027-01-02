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

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

#include "flight/mixer.h"

#include "sensors/esc_sensor.h"

#define DSHOT_TELEMETRY_NOEDGE          (0xfffe)
#define DSHOT_TELEMETRY_INVALID         (0xffff)

// A reply on the wire: the start bit and four 5-bit GCR symbols
#define DSHOT_TELEMETRY_GCR_BITS        (21)

typedef enum {
    DSHOT_TELEMETRY_TYPE_ERPM = 0,
    DSHOT_TELEMETRY_TYPE_TEMPERATURE,
    DSHOT_TELEMETRY_TYPE_VOLTAGE,
    DSHOT_TELEMETRY_TYPE_CURRENT,
    DSHOT_TELEMETRY_TYPE_DEBUG1,
    DSHOT_TELEMETRY_TYPE_DEBUG2,
    DSHOT_TELEMETRY_TYPE_DEBUG3,
    DSHOT_TELEMETRY_TYPE_STATE_EVENTS,
    DSHOT_TELEMETRY_TYPE_COUNT
} dshotTelemetryType_e;

#define DSHOT_NORMAL_TELEMETRY_MASK     (1 << DSHOT_TELEMETRY_TYPE_ERPM)
#define DSHOT_EXTENDED_TELEMETRY_MASK   (~DSHOT_NORMAL_TELEMETRY_MASK)

#ifdef USE_DSHOT_BIDIR
void dshotTelemetryInit(void);
bool dshotTelemetryIsActive(void);
// Set by the DSHOT driver (dshotInit()), which knows whether the outputs were configured
// for DSHOT at all, and cleared again if the bitbang driver finds no spare timer
void dshotTelemetrySetActive(bool active);
// The 21 GCR bits of a reply (start bit on top, each run of the line packed as 1000...) to the
// 16-bit telemetry value without its checksum; DSHOT_TELEMETRY_INVALID for a quintet that is
// no GCR symbol or a failed checksum
uint16_t dshotDecodeGcr(uint32_t value);
// One reply as the capture path decoded it (a telemetry value, DSHOT_TELEMETRY_INVALID or
// DSHOT_TELEMETRY_NOEDGE): counts it, stores the value and hands fresh data to the ESC sensor
void dshotProcessPacket(uint16_t rawValue, uint8_t motorIndex);
float dshotTelemetryGetRpm(uint8_t motorIndex);
// True while the motor's last eRPM frame is within the timeout; EDT frames do not count
bool dshotTelemetryIsFresh(uint8_t motorIndex);
// Mechanical frequency from the last decoded eRPM frame, unfiltered (see bidir_dshot.c); 0 once it is stale
float dshotTelemetryGetFrequencyHz(uint8_t motorIndex);
bool dshotTelemetryGetEscSensorData(escSensorData_t *data, uint8_t motorIndex);
#endif
