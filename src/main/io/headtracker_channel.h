#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "config/parameter_group.h"
#include "io/serial.h"

// Headtracker channel settings. A parameter group of its own, so that
// PG_HEADTRACKER_CONFIG keeps the layout and version of earlier releases and
// existing SERIAL/MSP headtracker settings survive a firmware upgrade.
// Values of headtracker_sbus_mode. STANDARD and FAST match the goggles menu
// (100000 and 200000 baud). _INVERTED is only for a signal already flipped
// before the FC, as with serialrx_inverted. Bit 0 is the speed and bit 1 the
// inversion, so an older test build's speed byte (0 = STANDARD, 1 = FAST) reads
// as the same speed.
typedef enum {
    HEADTRACKER_SBUS_MODE_STANDARD = 0,
    HEADTRACKER_SBUS_MODE_FAST = 1,
    HEADTRACKER_SBUS_MODE_STANDARD_INVERTED = 2,
    HEADTRACKER_SBUS_MODE_FAST_INVERTED = 3,
} headTrackerSbusMode_e;

// Values of headtracker_reverse (SBUS only): the head tracker axes that count the other way
// from the standard (turning right, looking up and tilting right all raise the value), as bits.
typedef enum {
    HEADTRACKER_REVERSE_NONE = 0,
    HEADTRACKER_REVERSE_PAN = 1,
    HEADTRACKER_REVERSE_TILT = 2,
    HEADTRACKER_REVERSE_PAN_TILT = 3,
    HEADTRACKER_REVERSE_ROLL = 4,
    HEADTRACKER_REVERSE_PAN_ROLL = 5,
    HEADTRACKER_REVERSE_TILT_ROLL = 6,
    HEADTRACKER_REVERSE_ALL = 7,
} headTrackerReverse_e;

typedef struct headTrackerChannelConfig_s {
    // 1-based channel, 0 = axis off. Shared by DJI_RC (receiver channel) and
    // SBUS (goggles SBUS channel); only one source is active at a time.
    // A channel the active source does not carry (above 16 on SBUS, above the
    // receiver's channel count on RC) turns the axis off.
    uint8_t pitch_channel;
    uint8_t yaw_channel;
    uint8_t roll_channel;
    uint8_t sbus_mode;              // headTrackerSbusMode_e
    uint8_t reverse;                // headTrackerReverse_e
} headTrackerChannelConfig_t;

#ifdef USE_HEADTRACKER
PG_DECLARE(headTrackerChannelConfig_t, headTrackerChannelConfig);

void channelHeadTrackerInit(void);
// SBUS headtracker (serial function bit 13) needs a hardware UART of its own that can receive 8E2.
bool sbusHeadTrackerIsPortUsable(const serialPortConfig_t *port);
// Drops HEADTRACKER_SBUS from a shared port, so validateAndFixConfig() does not reset
// every port. Never assigns a UART by itself.
void sbusHeadTrackerPrepareSerialConfig(void);
#endif
