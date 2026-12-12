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

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

typedef enum {
    HEADTRACKER_SBUS_AXIS_PAN = 0,
    HEADTRACKER_SBUS_AXIS_TILT,
    HEADTRACKER_SBUS_AXIS_ROLL,
    HEADTRACKER_SBUS_AXIS_COUNT
} headTrackerSbusAxis_e;

typedef struct headTrackerSbusAxisStatus_s {
    uint8_t channel;        // 1-based SBUS channel
    uint16_t raw;           // Last raw SBUS value (0-2047)
    uint16_t min;           // Lowest raw value seen since boot
    uint16_t max;           // Highest raw value seen since boot
    uint16_t output;        // Centered value written to the SBUS output
} headTrackerSbusAxisStatus_t;

typedef enum {
    HEADTRACKER_SBUS_ERROR_NONE = 0,
    HEADTRACKER_SBUS_ERROR_CHANNEL_ABOVE_16 = 1,  // type SBUS with a channel setting above 16
} headTrackerSbusConfigError_e;

typedef struct headTrackerSbusStatus_s {
    bool valid;
    bool minMaxValid;
    headTrackerSbusAxisStatus_t axis[HEADTRACKER_SBUS_AXIS_COUNT];
    uint32_t bytesReceived;
    uint32_t framesReceived;
    uint32_t framesAccepted;
    uint32_t framesFailsafe;
    uint32_t framesSignalLoss;
    uint32_t framesBadEndByte;
    uint32_t frameGapResets;
    uint8_t lastFlags;
    uint8_t lastEndByte;
    uint8_t configError;    // headTrackerSbusConfigError_e
} headTrackerSbusStatus_t;

#if defined(USE_HEADTRACKER) && defined(USE_HEADTRACKER_SBUS)


struct serialPortConfig_s;

bool sbusHeadTrackerInit(void);
// True when the port can carry the SBUS head tracker: a hardware UART that
// can do SBUS framing (8E2), with no other function assigned to it.
bool sbusHeadTrackerIsPortUsable(const struct serialPortConfig_s *portConfig);
void sbusHeadTrackerGetStatus(headTrackerSbusStatus_t *status);
// Fills channel[] (1-based) and value[] (raw SBUS) for pan, tilt and roll.
// Returns false, leaving value[] at 0, when there is no recent valid input.
bool sbusHeadTrackerGetOutput(uint8_t channel[HEADTRACKER_SBUS_AXIS_COUNT], uint16_t value[HEADTRACKER_SBUS_AXIS_COUNT]);

#endif
