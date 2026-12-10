#pragma once

#include "platform.h"

#if defined(USE_TELEMETRY) && defined(USE_TELEMETRY_MAVLINK)

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#include "build/build_config.h"
#include "build/debug.h"
#include "build/version.h"

#include "common/axis.h"
#include "common/color.h"
#include "common/maths.h"
#include "common/utils.h"
#include "common/string_light.h"

#include "config/feature.h"

#include "drivers/serial.h"
#include "drivers/time.h"
#include "drivers/display.h"
#include "drivers/osd_symbols.h"

#include "fc/config.h"
#include "fc/fc_core.h"
#include "fc/fc_msp.h"
#include "fc/rc_controls.h"
#include "fc/rc_modes.h"
#include "fc/runtime_config.h"
#include "fc/settings.h"

#include "flight/failsafe.h"
#include "flight/imu.h"
#include "flight/mixer_profile.h"
#include "flight/pid.h"
#include "flight/servos.h"
#include "flight/wind_estimator.h"

#include "io/adsb.h"
#include "io/gps.h"
#include "io/ledstrip.h"
#include "io/serial.h"
#include "io/osd.h"

#include "msp/msp_protocol.h"
#include "msp/msp_serial.h"

#include "navigation/navigation.h"
#include "navigation/navigation_private.h"

#include "rx/rx.h"
#include "rx/mavlink.h"

#include "sensors/acceleration.h"
#include "sensors/barometer.h"
#include "sensors/battery.h"
#include "sensors/boardalignment.h"
#include "sensors/gyro.h"
#include "sensors/pitotmeter.h"
#include "sensors/diagnostics.h"
#include "sensors/sensors.h"
#include "sensors/temperature.h"
#include "sensors/esc_sensor.h"

#include "mavlink/mavlink_types.h"
#include "telemetry/telemetry.h"

#include "blackbox/blackbox_io.h"

#include "scheduler/scheduler.h"

#ifdef USE_MAVLINK_MSP_TUNNEL
#define MAVLINK_TUNNEL_PAYLOAD_TYPE_INAV_MSP 0x8001
#define MAVLINK_TUNNEL_MSP_TIMEOUT_MS 1000
// Independent of MSP_PORT_OUTBUF_SIZE, which is sized for full-page USE_FLASHFS
// reads that self-clamp to available buffer space (serializeDataflashReadReply())
// and so don't need it here. Sized instead off the largest MSP reply reachable
// through the tunnel: MSP2_INAV_LED_STRIP_CONFIG_EX at LED_MAX_STRIP_LENGTH (128)
// x sizeof(ledConfig_t) (5, packed bitfield) = 640 bytes. That one truncates
// rather than overflows, but sbufWrite*() is not bounds-checked in general, so
// re-audit the handlers in fc_msp.c before shrinking this. H7 needs more for
// MSP2_INAV_SERVO_MIXER with 72 rules.
#ifdef USE_72_SERVO_RULES
#define MAVLINK_TUNNEL_MSP_REPLY_BUF_SIZE 864
#else
#define MAVLINK_TUNNEL_MSP_REPLY_BUF_SIZE 768
#endif

typedef struct mavlinkTunnelPendingReply_s {
    mspEncodedFrame_t frame; // payload points into the shared tunnelReplyPayloadBuf, so one reply at a time
    uint16_t offset;
    uint8_t portIndex;
    uint8_t targetSystem;
    uint8_t targetComponent;
    timeMs_t lastProgressMs;
} mavlinkTunnelPendingReply_t;
#endif
#define MAVLINK_MISSION_UPLOAD_RETRY_MS 1500
#define MAVLINK_MISSION_UPLOAD_MAX_RETRIES 5
#define MAVLINK_MISSION_DOWNLOAD_TIMEOUT_MS 5000
#define MAVLINK_MISSION_CURRENT_INTERVAL_MS 1000
#define MAVLINK_RX_BYTE_BUDGET 64

typedef struct mavlinkContext_s {
    mavlinkPortRuntime_t portStates[MAX_MAVLINK_PORTS];
    uint8_t portCount;
    mavlinkRouteEntry_t routeTable[MAVLINK_MAX_ROUTES];
    uint8_t routeCount;
#ifdef USE_MAVLINK_MSP_TUNNEL
    mspPort_t tunnelMspPorts[MAX_MAVLINK_PORTS];
    uint8_t tunnelRemoteSystemIds[MAX_MAVLINK_PORTS];
    uint8_t tunnelRemoteComponentIds[MAX_MAVLINK_PORTS];
    uint8_t tunnelReplyPayloadBuf[MAVLINK_TUNNEL_MSP_REPLY_BUF_SIZE];
    mavlinkTunnelPendingReply_t tunnelPendingReply;
#endif
    uint8_t sendMask;
    mavlinkPortRuntime_t *activePort;
    const mavlinkTelemetryPortConfig_t *activeConfig;
    mavlink_message_t sendMsg;
    mavlink_message_t recvMsg;
    uint8_t systemId;
    uint8_t autopilotType;
    uint8_t componentId;
    uint8_t recvPortIndex;
    mavlinkMissionTransfer_t missionTransfer;
    bool missionCompleted;
    bool lastWpModeActive;
    uint32_t lastArmingDisableFlags;
    flightModeForTelemetry_e lastFlightMode;
    bool lastGCSNavMode;
    bool modeStatusTextInitialized;
} mavlinkContext_t;

extern mavlinkContext_t mavlinkContext;

#define mavPortStates (mavlinkContext.portStates)
#define mavPortCount (mavlinkContext.portCount)
#define mavRouteTable (mavlinkContext.routeTable)
#define mavRouteCount (mavlinkContext.routeCount)
#ifdef USE_MAVLINK_MSP_TUNNEL
#define mavTunnelMspPorts (mavlinkContext.tunnelMspPorts)
#define mavTunnelRemoteSystemIds (mavlinkContext.tunnelRemoteSystemIds)
#define mavTunnelRemoteComponentIds (mavlinkContext.tunnelRemoteComponentIds)
#define mavTunnelReplyPayloadBuf (mavlinkContext.tunnelReplyPayloadBuf)
#define mavTunnelPendingReply (mavlinkContext.tunnelPendingReply)
#endif
#define mavSendMask (mavlinkContext.sendMask)
#define mavActivePort (mavlinkContext.activePort)
#define mavActiveConfig (mavlinkContext.activeConfig)
#define mavSendMsg (mavlinkContext.sendMsg)
#define mavSystemId (mavlinkContext.systemId)
#define mavAutopilotType (mavlinkContext.autopilotType)
#define mavComponentId (mavlinkContext.componentId)
#define mavRecvPortIndex (mavlinkContext.recvPortIndex)
#define mavMissionTransfer (mavlinkContext.missionTransfer)

#endif
