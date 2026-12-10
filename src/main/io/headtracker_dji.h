#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "config/parameter_group.h"
#include "io/serial.h"

// DJI headtracker settings. A parameter group of its own, so that
// PG_HEADTRACKER_CONFIG keeps the layout and version of earlier releases and
// existing SERIAL/MSP headtracker settings survive a firmware upgrade.
typedef struct headTrackerDjiConfig_s {
    uint8_t rc_pitch_channel;       // 1-based RC channel, 0 = axis off
    uint8_t rc_yaw_channel;
    uint8_t rc_roll_channel;
    uint8_t sbus_pitch_channel;     // 1-based SBUS channel, 0 = axis off
    uint8_t sbus_yaw_channel;
    uint8_t sbus_roll_channel;
    bool sbus_fast;                 // ON = 200000 (Goggles 3 "SBUS baud fast")
    bool sbus_inverted;             // ON = hardware invert, standard inverted SBUS
} headTrackerDjiConfig_t;

#ifdef USE_HEADTRACKER
PG_DECLARE(headTrackerDjiConfig_t, headTrackerDjiConfig);

void djiHeadTrackerInit(void);
// DJI SBUS (serial function 30) needs a hardware UART of its own that can receive 8E2.
bool djiSbusIsPortUsable(const serialPortConfig_t *port);
// Drops function 30 from a shared port, so validateAndFixConfig() does not reset
// every port. Never assigns a UART by itself.
void djiSbusPrepareSerialConfig(void);
#endif
