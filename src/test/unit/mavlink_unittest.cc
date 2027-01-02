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
#include <string.h>

#include <limits.h>
#include <vector>

extern "C" {
    #include "platform.h"

    #include "build/debug.h"

    #include "common/axis.h"
    #include "common/crc.h"
    #include "common/maths.h"
    #include "common/streambuf.h"
    #include "common/time.h"

    #include "config/parameter_group.h"
    #include "config/parameter_group_ids.h"

    #include "drivers/display.h"
    #include "drivers/osd_symbols.h"
    #include "drivers/serial.h"

    #include "fc/config.h"
    #include "fc/rc_modes.h"
    #include "fc/runtime_config.h"
    #include "fc/settings.h"

    #include "flight/failsafe.h"
    #include "flight/imu.h"
    #include "flight/mixer.h"
    #include "flight/mixer_profile.h"

    #include "io/adsb.h"
    #include "io/gps.h"
    #include "io/osd.h"

    #include "msp/msp.h"
    #include "msp/msp_protocol.h"
    #include "msp/msp_serial.h"

    #include "mavlink/mavlink_runtime.h"
    #include "mavlink/mavlink_streams.h"
    #include "navigation/navigation.h"
#ifdef __cplusplus
    #define _Static_assert static_assert
#endif
    #include "navigation/navigation_private.h"
#ifdef __cplusplus
    #undef _Static_assert
#endif

    #include "rx/rx.h"

    #include "sensors/barometer.h"
    #include "sensors/battery.h"
    #include "sensors/diagnostics.h"
    #include "sensors/gyro.h"
    #include "sensors/pitotmeter.h"
    #include "sensors/sensors.h"
    #include "sensors/temperature.h"

    #include "mavlink/mavlink_types.h"
    #include "mavlink/mavlink_internal.h"
    #include "telemetry/mavlink.h"
    #include "telemetry/telemetry.h"

    void mavlinkSendAttitude(void);
    void mavlinkSendHeartbeat(void);
    void mavlinkSendBatteryTemperatureStatusText(void);
    bool mavlinkSendStatusText(void);
    void mavlinkSendPosition(timeUs_t currentTimeUs);
    void mavlinkSendSystemStatus(void);
    void mavlinkSendBatteryStatus(void);
    void mavlinkSendHighLatency2(timeUs_t currentTimeUs);

    PG_REGISTER(telemetryConfig_t, telemetryConfig, PG_TELEMETRY_CONFIG, 0);
    PG_REGISTER(rxConfig_t, rxConfig, PG_RX_CONFIG, 0);
    PG_REGISTER(systemConfig_t, systemConfig, PG_SYSTEM_CONFIG, 0);
    PG_REGISTER_ARRAY(mixerProfile_t, MAX_MIXER_PROFILE_COUNT, mixerProfiles, PG_MIXER_PROFILE, 0);
    PG_REGISTER(navConfig_t, navConfig, PG_NAV_CONFIG, 0);
}

#include "unittest_macros.h"
#include "gtest/gtest.h"

static serialPort_t testSerialPort;
static serialPortConfig_t testPortConfig;
static uint8_t serialRxBuffer[2048];
static uint8_t serialTxBuffer[2048];
static size_t serialRxLen;
static size_t serialRxPos;
static size_t serialTxLen;
// Negative: unlimited (stub reports 1024). Otherwise free TX bytes, consumed by writes, refilled by tests per cycle.
static int32_t serialTxBudget;
static bool serialTxOverrun;
static const int32_t testUartTxBufferFree = 255;
static bool testSecondPortEnabled;
static bool testSecondPortServed;
static serialPort_t testSerialPort2;
static serialPortConfig_t testPortConfig2;
static uint8_t serialRxBuffer2[512];
static uint8_t serialTxBuffer2[2048];
static size_t serialRxLen2;
static size_t serialRxPos2;
static size_t serialTxLen2;
static const uint8_t testTargetComponent = MAV_COMP_ID_AUTOPILOT1;
static const uint8_t testTunnelSourceSystem = 42;
static const uint8_t testTunnelSourceComponent = 200;
static const uint8_t testSimpleMspCommand = 90;
static const uint8_t testLargeReplyMspCommand = 91;
static uint16_t testReplyPayloadLength;
static const timeMs_t testMissionUploadRetryMs = 1500;
static timeMs_t fakeMillis;
static timeUs_t fakeMicros;
static bool testTxBufferEmpty;
static timeUs_t testMicrosPerCommand;
static int mspCommandCallCount;
static int mspPassthroughDispatchCount;
static int mspRebootPostProcessCount;
static int waitForSerialPortToFinishTransmittingCalls;
static serialPort_t *lastPostProcessPort;

const uint32_t baudRates[] = {
    0, 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 230400, 250000,
    460800, 921600, 1000000, 1500000, 2000000, 2470000
};

static navWaypoint_t lastWaypoint;
static uint8_t lastWaypointNumber;
static int setWaypointCalls;
static int resetWaypointCalls;
static int saveWaypointCalls;
static bool saveWaypointResult;
static int mavlinkRxHandleCalls;
static bool gcsValid;
static int waypointCount;
static navWaypoint_t waypointStore[4];
static float estimatedPosition[XYZ_AXIS_COUNT];
static float estimatedVelocity[XYZ_AXIS_COUNT];
static int altitudeTargetSetCalls;
static bool altitudeTargetSetResult;
static geoAltitudeDatumFlag_e lastAltitudeTargetDatum;
static int32_t lastAltitudeTargetCm;
static flightModeForTelemetry_e testFlightMode;
static uint32_t testSensorsMask;
static int setArmStateCalls;
static bool requestedArmState;
static bool setArmStateResult;
static int activateRthCalls;
static rthState_e forcedRthState;
static int activatePositionHoldCalls;
static bool activatePositionHoldResult;
static uint32_t lastLoiterRadiusOverride;
static int activateLandingCalls;
static bool activateLandingResult;
static bool canSetHome;
static navigationFSMStateFlags_t testNavStateFlags;
static bool testModeActivationConditions[CHECKBOX_ITEM_COUNT];
static char testOsdSystemMessage[MAVLINK_MSG_STATUSTEXT_FIELD_TEXT_LEN + 1];
static textAttributes_t testOsdSystemMessageAttributes;
static uint32_t testFeatureMask;
static batteryState_e testBatteryState;
static uint16_t testBatteryVoltage;
static uint8_t testBatteryPercentage;
static uint8_t testBatteryCellCount;
static uint16_t testBatteryAverageCellVoltage;

static void resetSerialBuffers(void)
{
    serialRxLen = 0;
    serialRxPos = 0;
    serialTxLen = 0;
    serialRxLen2 = 0;
    serialRxPos2 = 0;
    serialTxLen2 = 0;
}

static std::vector<uint8_t> makeMspV1Request(uint8_t cmd, const std::vector<uint8_t> &payload = {})
{
    std::vector<uint8_t> frame = {
        '$', 'M', '<',
        static_cast<uint8_t>(payload.size()),
        cmd
    };
    uint8_t checksum = frame[3] ^ frame[4];
    for (const uint8_t byte : payload) {
        frame.push_back(byte);
        checksum ^= byte;
    }
    frame.push_back(checksum);
    return frame;
}

static std::vector<uint8_t> encodeMspReply(uint16_t cmd, int16_t result, mspVersion_e version, const std::vector<uint8_t> &payload = {}, uint8_t flags = 0)
{
    uint8_t payloadBuf[MSP_PORT_OUTBUF_SIZE];
    mspPacket_t reply = {
        .buf = { .ptr = payloadBuf, .end = ARRAYEND(payloadBuf), },
        .cmd = cmd,
        .flags = flags,
        .result = result,
    };
    uint8_t *payloadHead = reply.buf.ptr;
    if (!payload.empty()) {
        sbufWriteData(&reply.buf, payload.data(), (int)payload.size());
    }
    sbufSwitchToReader(&reply.buf, payloadHead);

    mspEncodedFrame_t frame;
    EXPECT_TRUE(mspSerialPrepareFrame(&reply, version, &frame));
    std::vector<uint8_t> encoded(frame.totalLength);
    EXPECT_EQ(mspSerialFrameCopyRange(&frame, 0, encoded.data(), (int)encoded.size()), (int)encoded.size());
    return encoded;
}

static std::vector<uint8_t> encodeMspV1Reply(uint8_t cmd, int16_t result, const std::vector<uint8_t> &payload = {})
{
    return encodeMspReply(cmd, result, MSP_V1, payload);
}

static void pushRxMessage(const mavlink_message_t *msg, bool secondPort = false)
{
    uint8_t buffer[MAVLINK_MAX_PACKET_LEN];
    int length = mavlink_msg_to_send_buffer(buffer, msg);
    if (secondPort) {
        memcpy(&serialRxBuffer2[serialRxLen2], buffer, (size_t)length);
        serialRxLen2 += (size_t)length;
        return;
    }
    memcpy(&serialRxBuffer[serialRxLen], buffer, (size_t)length);
    serialRxLen += (size_t)length;
}

static void handleMavlinkUntilRxEmpty(timeUs_t currentTimeUs)
{
    while (serialRxPos < serialRxLen) {
        handleMAVLinkTelemetry(currentTimeUs);
    }
}

static void pushTunnelPayload(
    uint8_t payloadLength,
    const std::vector<uint8_t> &payload,
    uint8_t targetComponent = testTargetComponent,
    uint8_t sourceSystem = testTunnelSourceSystem,
    uint8_t sourceComponent = testTunnelSourceComponent,
    bool secondPort = false)
{
    uint8_t tunnelPayload[MAVLINK_MSG_TUNNEL_FIELD_PAYLOAD_LEN] = { 0 };
    size_t copyLength = payload.size();
    if (copyLength > MAVLINK_MSG_TUNNEL_FIELD_PAYLOAD_LEN) {
        copyLength = MAVLINK_MSG_TUNNEL_FIELD_PAYLOAD_LEN;
    }
    if (copyLength > 0) {
        memcpy(tunnelPayload, payload.data(), copyLength);
    }

    mavlink_message_t msg;
    mavlink_msg_tunnel_pack(
        sourceSystem,
        sourceComponent,
        &msg,
        telemetryConfig()->mavlink_common.sysid,
        targetComponent,
        0x8001,
        payloadLength,
        tunnelPayload);
    pushRxMessage(&msg, secondPort);
}

static bool popTxMessage(mavlink_message_t *msg)
{
    mavlink_status_t status;
    memset(&status, 0, sizeof(status));
    for (size_t i = 0; i < serialTxLen; i++) {
        if (mavlink_parse_char(0, serialTxBuffer[i], msg, &status) == MAVLINK_FRAMING_OK) {
            return true;
        }
    }
    return false;
}

static bool findTxMessageById(uint32_t msgid, mavlink_message_t *match)
{
    mavlink_status_t status;
    memset(&status, 0, sizeof(status));

    mavlink_message_t msg;
    for (size_t i = 0; i < serialTxLen; i++) {
        if (mavlink_parse_char(0, serialTxBuffer[i], &msg, &status) == MAVLINK_FRAMING_OK && msg.msgid == msgid) {
            *match = msg;
            return true;
        }
    }

    return false;
}

static std::vector<mavlink_message_t> parseTxMessagesFrom(const uint8_t *buffer, size_t length)
{
    std::vector<mavlink_message_t> messages;
    mavlink_status_t status;
    memset(&status, 0, sizeof(status));

    mavlink_message_t msg;
    for (size_t i = 0; i < length; i++) {
        if (mavlink_parse_char(0, buffer[i], &msg, &status) == MAVLINK_FRAMING_OK) {
            messages.push_back(msg);
        }
    }

    return messages;
}

static std::vector<mavlink_message_t> parseTxMessages(void)
{
    return parseTxMessagesFrom(serialTxBuffer, serialTxLen);
}

static std::vector<mavlink_message_t> filterTunnelMessages(const std::vector<mavlink_message_t> &messages)
{
    std::vector<mavlink_message_t> tunnelMessages;
    for (const mavlink_message_t &msg : messages) {
        if (msg.msgid == MAVLINK_MSG_ID_TUNNEL) {
            tunnelMessages.push_back(msg);
        }
    }
    return tunnelMessages;
}

static std::vector<uint8_t> collectTunnelPayload(
    const std::vector<mavlink_message_t> &messages,
    uint8_t expectedTargetSystem = testTunnelSourceSystem,
    uint8_t expectedTargetComponent = testTunnelSourceComponent)
{
    std::vector<uint8_t> payload;

    for (const mavlink_message_t &msg : messages) {
        EXPECT_EQ(msg.msgid, MAVLINK_MSG_ID_TUNNEL);

        mavlink_tunnel_t tunnel;
        mavlink_msg_tunnel_decode(&msg, &tunnel);

        EXPECT_EQ(tunnel.payload_type, 0x8001);
        EXPECT_EQ(tunnel.target_system, expectedTargetSystem);
        EXPECT_EQ(tunnel.target_component, expectedTargetComponent);

        payload.insert(payload.end(), tunnel.payload, tunnel.payload + tunnel.payload_length);
    }

    return payload;
}

static void initMavlinkTestState(bool secondPort = false)
{
    testSecondPortEnabled = secondPort;
    resetSerialBuffers();
    serialTxBudget = -1;
    serialTxOverrun = false;
    fakeMillis = 0;
    fakeMicros = 0;
    testTxBufferEmpty = true;
    testMicrosPerCommand = 0;
    setWaypointCalls = 0;
    lastWaypointNumber = 0;
    resetWaypointCalls = 0;
    saveWaypointCalls = 0;
    saveWaypointResult = true;
    mavlinkRxHandleCalls = 0;
    mspCommandCallCount = 0;
    testReplyPayloadLength = 300;
    mspPassthroughDispatchCount = 0;
    mspRebootPostProcessCount = 0;
    waitForSerialPortToFinishTransmittingCalls = 0;
    lastPostProcessPort = NULL;
    gcsValid = true;
    waypointCount = 0;
    memset(estimatedPosition, 0, sizeof(estimatedPosition));
    memset(estimatedVelocity, 0, sizeof(estimatedVelocity));
    altitudeTargetSetCalls = 0;
    altitudeTargetSetResult = true;
    lastAltitudeTargetDatum = NAV_WP_TAKEOFF_DATUM;
    lastAltitudeTargetCm = 0;
    testFlightMode = FLM_MANUAL;
    testSensorsMask = 0;
    setArmStateCalls = 0;
    requestedArmState = false;
    setArmStateResult = true;
    activateRthCalls = 0;
    forcedRthState = RTH_IDLE;
    activatePositionHoldCalls = 0;
    activatePositionHoldResult = true;
    lastLoiterRadiusOverride = 0;
    activateLandingCalls = 0;
    activateLandingResult = true;
    canSetHome = true;
    testNavStateFlags = (navigationFSMStateFlags_t)0;
    memset(testModeActivationConditions, 0, sizeof(testModeActivationConditions));
    strcpy(testOsdSystemMessage, " ");
    testOsdSystemMessageAttributes = TEXT_ATTRIBUTES_NONE;
    testFeatureMask = 0;
    testBatteryState = BATTERY_OK;
    testBatteryVoltage = 0;
    testBatteryPercentage = 0;
    testBatteryCellCount = 0;
    testBatteryAverageCellVoltage = 0;
    armingFlags = 0;
    stateFlags = 0;
    flightModeFlags = 0;
    memset(&gpsSol, 0, sizeof(gpsSol));
    memset(&GPS_home, 0, sizeof(GPS_home));
    memset(waypointStore, 0, sizeof(waypointStore));
    memset(&rxLinkStatistics, 0, sizeof(rxLinkStatistics));
    posControl.wpReachedSeq = 0;
    posControl.wpReachedNotificationPending = false;

    telemetryConfigMutable()->mavlink_common.sysid = 1;
    telemetryConfigMutable()->mavlink_common.autopilot_type = MAVLINK_AUTOPILOT_ARDUPILOT;
    telemetryConfigMutable()->mavlink_common.version = 2;
    telemetryConfigMutable()->mavlink[0].extended_status_rate = 2;
    telemetryConfigMutable()->mavlink[0].rc_channels_rate = 1;
    telemetryConfigMutable()->mavlink[0].position_rate = 2;
    telemetryConfigMutable()->mavlink[0].extra1_rate = 2;
    telemetryConfigMutable()->mavlink[0].extra2_rate = 2;
    telemetryConfigMutable()->mavlink[0].extra3_rate = 1;
    telemetryConfigMutable()->mavlink[0].min_txbuff = 0;
    telemetryConfigMutable()->halfDuplex = 0;

    rxConfigMutable()->receiverType = RX_TYPE_NONE;
    rxConfigMutable()->serialrx_provider = SERIALRX_SBUS;
    rxConfigMutable()->halfDuplex = 0;

    systemConfigMutable()->current_mixer_profile_index = 0;
    mixerProfilesMutable(0)->mixer_config.platformType = PLATFORM_AIRPLANE;

    rxRuntimeConfig.channelCount = 8;

    initMAVLinkTelemetry();
    checkMAVLinkTelemetryState();
}

TEST(MavlinkTelemetryTest, TunnelMalformedPayloadLengthIsDroppedAndDoesNotPoisonState)
{
    initMavlinkTestState();

    std::vector<uint8_t> request = makeMspV1Request(testSimpleMspCommand);
    request.resize(MAVLINK_MSG_TUNNEL_FIELD_PAYLOAD_LEN, 0);

    pushTunnelPayload(MAVLINK_MSG_TUNNEL_FIELD_PAYLOAD_LEN + 1, request);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 0);
    EXPECT_TRUE(parseTxMessages().empty());

    resetSerialBuffers();
    pushTunnelPayload((uint8_t)makeMspV1Request(testSimpleMspCommand).size(), makeMspV1Request(testSimpleMspCommand));
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(collectTunnelPayload(parseTxMessages()), encodeMspV1Reply(testSimpleMspCommand, MSP_RESULT_ACK));
}

TEST(MavlinkTelemetryTest, TunnelRejectsPassthroughBeforeDispatch)
{
    initMavlinkTestState();

    const std::vector<uint8_t> request = makeMspV1Request((uint8_t)MSP_SET_PASSTHROUGH);

    pushTunnelPayload((uint8_t)request.size(), request);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 0);
    EXPECT_EQ(mspPassthroughDispatchCount, 0);
    EXPECT_EQ(waitForSerialPortToFinishTransmittingCalls, 0);
    EXPECT_EQ(mspRebootPostProcessCount, 0);
    EXPECT_EQ(collectTunnelPayload(parseTxMessages()), encodeMspV1Reply((uint8_t)MSP_SET_PASSTHROUGH, MSP_RESULT_ERROR));
}

TEST(MavlinkTelemetryTest, TunnelRebootUsesIngressPortForPostProcess)
{
    initMavlinkTestState();

    const std::vector<uint8_t> request = makeMspV1Request((uint8_t)MSP_REBOOT);

    pushTunnelPayload((uint8_t)request.size(), request);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(waitForSerialPortToFinishTransmittingCalls, 1);
    EXPECT_EQ(mspRebootPostProcessCount, 1);
    EXPECT_EQ(lastPostProcessPort, &testSerialPort);
    EXPECT_EQ(collectTunnelPayload(parseTxMessages()), encodeMspV1Reply((uint8_t)MSP_REBOOT, MSP_RESULT_ACK));
}

TEST(MavlinkTelemetryTest, TunnelStalePartialFrameResetsBeforeNextRequest)
{
    initMavlinkTestState();

    pushTunnelPayload(3, {'$', 'M', '<'});
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 0);
    EXPECT_TRUE(parseTxMessages().empty());

    resetSerialBuffers();
    fakeMillis = 2000;

    const std::vector<uint8_t> request = makeMspV1Request(testSimpleMspCommand);
    pushTunnelPayload((uint8_t)request.size(), request);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(collectTunnelPayload(parseTxMessages()), encodeMspV1Reply(testSimpleMspCommand, MSP_RESULT_ACK));
}

TEST(MavlinkTelemetryTest, TunnelLargeReplyFragmentsAcrossMultipleMessages)
{
    initMavlinkTestState();

    const std::vector<uint8_t> request = makeMspV1Request(testLargeReplyMspCommand);
    pushTunnelPayload((uint8_t)request.size(), request);
    handleMAVLinkTelemetry(1000);

    const std::vector<mavlink_message_t> messages = parseTxMessages();
    ASSERT_EQ(messages.size(), 3U);

    std::vector<uint8_t> expectedPayload(300);
    for (size_t i = 0; i < expectedPayload.size(); i++) {
        expectedPayload[i] = (uint8_t)i;
    }

    EXPECT_EQ(collectTunnelPayload(messages), encodeMspV1Reply(testLargeReplyMspCommand, MSP_RESULT_ACK, expectedPayload));
}


TEST(MavlinkTelemetryTest, TunnelProcessesEveryCompleteFrameInOnePayload)
{
    initMavlinkTestState();

    const std::vector<uint8_t> request = makeMspV1Request(testSimpleMspCommand);
    std::vector<uint8_t> combined = request;
    combined.insert(combined.end(), request.begin(), request.end());

    pushTunnelPayload((uint8_t)combined.size(), combined);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 2);
    const std::vector<uint8_t> singleReply = encodeMspV1Reply(testSimpleMspCommand, MSP_RESULT_ACK);
    std::vector<uint8_t> expected = singleReply;
    expected.insert(expected.end(), singleReply.begin(), singleReply.end());
    EXPECT_EQ(collectTunnelPayload(parseTxMessages()), expected);
}

TEST(MavlinkTelemetryTest, TunnelPreservesPartialFrameAfterCompletedFrame)
{
    initMavlinkTestState();

    const std::vector<uint8_t> request = makeMspV1Request(testSimpleMspCommand);
    std::vector<uint8_t> firstPayload = request;
    firstPayload.insert(firstPayload.end(), request.begin(), request.begin() + 3);

    pushTunnelPayload((uint8_t)firstPayload.size(), firstPayload);
    handleMAVLinkTelemetry(1000);
    EXPECT_EQ(mspCommandCallCount, 1);

    resetSerialBuffers();
    const std::vector<uint8_t> remainder(request.begin() + 3, request.end());
    pushTunnelPayload((uint8_t)remainder.size(), remainder);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 2);
    EXPECT_EQ(collectTunnelPayload(parseTxMessages()), encodeMspV1Reply(testSimpleMspCommand, MSP_RESULT_ACK));
}

TEST(MavlinkTelemetryTest, TunnelTimeoutResetsAtExactBoundary)
{
    initMavlinkTestState();
    fakeMillis = 1000;

    pushTunnelPayload(3, {'$', 'M', '<'});
    handleMAVLinkTelemetry(1000);
    EXPECT_EQ(mspCommandCallCount, 0);

    resetSerialBuffers();
    fakeMillis = 2000;
    const std::vector<uint8_t> request = makeMspV1Request(testSimpleMspCommand);
    pushTunnelPayload((uint8_t)request.size(), request);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(collectTunnelPayload(parseTxMessages()), encodeMspV1Reply(testSimpleMspCommand, MSP_RESULT_ACK));
}

TEST(MavlinkTelemetryTest, TunnelDifferentSenderDisplacesPartialTransaction)
{
    initMavlinkTestState();

    pushTunnelPayload(3, {'$', 'M', '<'});
    handleMAVLinkTelemetry(1000);

    resetSerialBuffers();
    const uint8_t replacementSystem = testTunnelSourceSystem + 1;
    const std::vector<uint8_t> request = makeMspV1Request(testSimpleMspCommand);
    pushTunnelPayload(
        (uint8_t)request.size(),
        request,
        testTargetComponent,
        replacementSystem,
        testTunnelSourceComponent);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(
        collectTunnelPayload(parseTxMessages(), replacementSystem, testTunnelSourceComponent),
        encodeMspV1Reply(testSimpleMspCommand, MSP_RESULT_ACK));
}

TEST(MavlinkTelemetryTest, TunnelReplyFragmentationIsExactAt127128And129Bytes)
{
    const uint16_t payloadLengths[] = { 121, 122, 123 };
    const size_t expectedMessageCounts[] = { 1, 1, 2 };

    for (size_t caseIndex = 0; caseIndex < ARRAYLEN(payloadLengths); caseIndex++) {
        initMavlinkTestState();
        testReplyPayloadLength = payloadLengths[caseIndex];

        const std::vector<uint8_t> request = makeMspV1Request(testLargeReplyMspCommand);
        pushTunnelPayload((uint8_t)request.size(), request);
        handleMAVLinkTelemetry(1000);

        std::vector<uint8_t> expectedPayload(testReplyPayloadLength);
        for (size_t i = 0; i < expectedPayload.size(); i++) {
            expectedPayload[i] = (uint8_t)i;
        }

        const std::vector<mavlink_message_t> messages = parseTxMessages();
        EXPECT_EQ(messages.size(), expectedMessageCounts[caseIndex]);
        EXPECT_EQ(
            collectTunnelPayload(messages),
            encodeMspV1Reply(testLargeReplyMspCommand, MSP_RESULT_ACK, expectedPayload));
    }
}

static std::vector<uint8_t> makeTestReplyPayload(uint16_t length)
{
    std::vector<uint8_t> payload(length);
    for (size_t i = 0; i < payload.size(); i++) {
        payload[i] = (uint8_t)i;
    }
    return payload;
}

static void runTelemetryCycleWithTxBudget(int32_t txBudget)
{
    serialTxBudget = txBudget;
    handleMAVLinkTelemetry(1000);
}

TEST(MavlinkTelemetryTest, TunnelLargeReplyResumesAcrossCyclesOnSmallTxBuffer)
{
    initMavlinkTestState();
    serialTxBudget = testUartTxBufferFree;

    const std::vector<uint8_t> request = makeMspV1Request(testLargeReplyMspCommand);
    pushTunnelPayload((uint8_t)request.size(), request);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(parseTxMessages().size(), 1U);

    runTelemetryCycleWithTxBudget(testUartTxBufferFree);

    const std::vector<mavlink_message_t> messages = parseTxMessages();
    ASSERT_EQ(messages.size(), 3U);
    for (size_t i = 1; i < messages.size(); i++) {
        EXPECT_EQ(messages[i].seq, (uint8_t)(messages[i - 1].seq + 1));
    }
    EXPECT_EQ(collectTunnelPayload(messages), encodeMspV1Reply(testLargeReplyMspCommand, MSP_RESULT_ACK, makeTestReplyPayload(300)));
    EXPECT_FALSE(serialTxOverrun);
    EXPECT_EQ(mavlinkContext.portStates[0].txDroppedFrames, 0U);

    const size_t txLenAfterReply = serialTxLen;
    runTelemetryCycleWithTxBudget(testUartTxBufferFree);
    EXPECT_EQ(serialTxLen, txLenAfterReply);
}

TEST(MavlinkTelemetryTest, TunnelChunkIsHeldBackWhileItDoesNotFit)
{
    initMavlinkTestState();
    testReplyPayloadLength = 500;
    serialTxBudget = 100;

    const std::vector<uint8_t> request = makeMspV1Request(testLargeReplyMspCommand);
    pushTunnelPayload((uint8_t)request.size(), request);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(serialTxLen, 0U);

    runTelemetryCycleWithTxBudget(0);
    runTelemetryCycleWithTxBudget(144);
    EXPECT_EQ(serialTxLen, 0U);

    int cycles = 0;
    while (parseTxMessages().size() < 4U && cycles < 20) {
        runTelemetryCycleWithTxBudget(testUartTxBufferFree);
        cycles++;
    }

    const std::vector<mavlink_message_t> messages = parseTxMessages();
    ASSERT_EQ(messages.size(), 4U);
    EXPECT_EQ(cycles, 4);
    for (size_t i = 1; i < messages.size(); i++) {
        EXPECT_EQ(messages[i].seq, (uint8_t)(messages[i - 1].seq + 1));
    }
    EXPECT_EQ(collectTunnelPayload(messages), encodeMspV1Reply(testLargeReplyMspCommand, MSP_RESULT_ACK, makeTestReplyPayload(500)));
    EXPECT_FALSE(serialTxOverrun);
    EXPECT_EQ(mavlinkContext.portStates[0].txDroppedFrames, 0U);
}

TEST(MavlinkTelemetryTest, TunnelRequestWhileReplyPendingIsDropped)
{
    initMavlinkTestState();
    serialTxBudget = testUartTxBufferFree;

    const std::vector<uint8_t> largeRequest = makeMspV1Request(testLargeReplyMspCommand);
    pushTunnelPayload((uint8_t)largeRequest.size(), largeRequest);
    handleMAVLinkTelemetry(1000);
    EXPECT_EQ(mspCommandCallCount, 1);

    const std::vector<uint8_t> simpleRequest = makeMspV1Request(testSimpleMspCommand);
    pushTunnelPayload((uint8_t)simpleRequest.size(), simpleRequest);
    serialTxBudget = 0;
    handleMavlinkUntilRxEmpty(1000);

    EXPECT_EQ(mspCommandCallCount, 1);

    runTelemetryCycleWithTxBudget(testUartTxBufferFree);

    EXPECT_EQ(
        collectTunnelPayload(parseTxMessages()),
        encodeMspV1Reply(testLargeReplyMspCommand, MSP_RESULT_ACK, makeTestReplyPayload(300)));
    EXPECT_FALSE(serialTxOverrun);

    resetSerialBuffers();
    pushTunnelPayload((uint8_t)simpleRequest.size(), simpleRequest);
    runTelemetryCycleWithTxBudget(testUartTxBufferFree);

    EXPECT_EQ(mspCommandCallCount, 2);
    EXPECT_EQ(collectTunnelPayload(parseTxMessages()), encodeMspV1Reply(testSimpleMspCommand, MSP_RESULT_ACK));
}

TEST(MavlinkTelemetryTest, TunnelStalledReplyIsAbandonedAfterClientTimeout)
{
    initMavlinkTestState();
    serialTxBudget = testUartTxBufferFree;

    const std::vector<uint8_t> largeRequest = makeMspV1Request(testLargeReplyMspCommand);
    pushTunnelPayload((uint8_t)largeRequest.size(), largeRequest);
    handleMAVLinkTelemetry(1000);

    resetSerialBuffers();
    fakeMillis += 1000;
    runTelemetryCycleWithTxBudget(testUartTxBufferFree);
    EXPECT_EQ(serialTxLen, 0U);

    const std::vector<uint8_t> simpleRequest = makeMspV1Request(testSimpleMspCommand);
    pushTunnelPayload((uint8_t)simpleRequest.size(), simpleRequest);
    runTelemetryCycleWithTxBudget(testUartTxBufferFree);

    EXPECT_EQ(mspCommandCallCount, 2);
    EXPECT_EQ(collectTunnelPayload(parseTxMessages()), encodeMspV1Reply(testSimpleMspCommand, MSP_RESULT_ACK));
}

TEST(MavlinkTelemetryTest, TunnelPendingReplyIsDiscardedOnPortReinit)
{
    initMavlinkTestState();
    serialTxBudget = testUartTxBufferFree;

    const std::vector<uint8_t> request = makeMspV1Request(testLargeReplyMspCommand);
    pushTunnelPayload((uint8_t)request.size(), request);
    handleMAVLinkTelemetry(1000);
    EXPECT_EQ(parseTxMessages().size(), 1U);

    freeMAVLinkTelemetryPort();
    checkMAVLinkTelemetryState();

    resetSerialBuffers();
    runTelemetryCycleWithTxBudget(testUartTxBufferFree);
    EXPECT_EQ(serialTxLen, 0U);
}

TEST(MavlinkTelemetryTest, TunnelRequestOnOtherPortWhileReplyPendingIsDroppedWithoutWritingPendingPort)
{
    initMavlinkTestState(true);
    ASSERT_EQ(mavlinkContext.portCount, 2);

    // Port 0 is a half-duplex MAVLink RX port, so its pending reply must wait out the RX backoff.
    rxConfigMutable()->receiverType = RX_TYPE_SERIAL;
    rxConfigMutable()->serialrx_provider = SERIALRX_MAVLINK;
    rxConfigMutable()->halfDuplex = TRISTATE_ON;
    testPortConfig.functionMask |= FUNCTION_RX_SERIAL;
    serialTxBudget = testUartTxBufferFree;

    const std::vector<uint8_t> largeRequest = makeMspV1Request(testLargeReplyMspCommand);
    pushTunnelPayload((uint8_t)largeRequest.size(), largeRequest);
    handleMAVLinkTelemetry(1000);
    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(filterTunnelMessages(parseTxMessages()).size(), 1U);

    const size_t pendingPortTxLen = serialTxLen;
    const uint8_t otherSystem = testTunnelSourceSystem + 1;
    const std::vector<uint8_t> simpleRequest = makeMspV1Request(testSimpleMspCommand);
    pushTunnelPayload((uint8_t)simpleRequest.size(), simpleRequest, testTargetComponent, otherSystem, testTunnelSourceComponent, true);
    serialTxBudget = testUartTxBufferFree;
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(serialRxPos2, serialRxLen2);
    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(serialTxLen, pendingPortTxLen);
    EXPECT_TRUE(filterTunnelMessages(parseTxMessagesFrom(serialTxBuffer2, serialTxLen2)).empty());

    const timeUs_t afterBackoffUs = 1000 + TELEMETRY_MAVLINK_DELAY;
    for (int cycle = 0; cycle < 5; cycle++) {
        serialTxBudget = testUartTxBufferFree;
        handleMAVLinkTelemetry(afterBackoffUs);
    }

    EXPECT_EQ(
        collectTunnelPayload(filterTunnelMessages(parseTxMessages())),
        encodeMspV1Reply(testLargeReplyMspCommand, MSP_RESULT_ACK, makeTestReplyPayload(300)));
    EXPECT_TRUE(filterTunnelMessages(parseTxMessagesFrom(serialTxBuffer2, serialTxLen2)).empty());
    EXPECT_FALSE(serialTxOverrun);
}

TEST(MavlinkTelemetryTest, TunnelPipelinedRequestOnHalfDuplexPortDoesNotTransmitInsideBackoff)
{
    initMavlinkTestState();
    rxConfigMutable()->receiverType = RX_TYPE_SERIAL;
    rxConfigMutable()->serialrx_provider = SERIALRX_MAVLINK;
    rxConfigMutable()->halfDuplex = TRISTATE_ON;
    testPortConfig.functionMask |= FUNCTION_RX_SERIAL;
    serialTxBudget = testUartTxBufferFree;

    const std::vector<uint8_t> largeRequest = makeMspV1Request(testLargeReplyMspCommand);
    pushTunnelPayload((uint8_t)largeRequest.size(), largeRequest);
    handleMAVLinkTelemetry(1000);
    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(filterTunnelMessages(parseTxMessages()).size(), 1U);

    const size_t txLenBeforePipelinedRequest = serialTxLen;
    const std::vector<uint8_t> simpleRequest = makeMspV1Request(testSimpleMspCommand);
    pushTunnelPayload((uint8_t)simpleRequest.size(), simpleRequest);
    serialTxBudget = testUartTxBufferFree;
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(serialRxPos, serialRxLen);
    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(serialTxLen, txLenBeforePipelinedRequest);

    serialTxBudget = testUartTxBufferFree;
    handleMAVLinkTelemetry(1000 + TELEMETRY_MAVLINK_DELAY);

    EXPECT_EQ(mspCommandCallCount, 1);
    EXPECT_EQ(
        collectTunnelPayload(filterTunnelMessages(parseTxMessages())),
        encodeMspV1Reply(testLargeReplyMspCommand, MSP_RESULT_ACK, makeTestReplyPayload(300)));
    EXPECT_FALSE(serialTxOverrun);
}

TEST(MavlinkTelemetryTest, TunnelRebootReplyIsFlushedBeforeRebootWhenTxRingIsFull)
{
    initMavlinkTestState();
    serialTxBudget = 0;

    const std::vector<uint8_t> request = makeMspV1Request((uint8_t)MSP_REBOOT);
    pushTunnelPayload((uint8_t)request.size(), request);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(waitForSerialPortToFinishTransmittingCalls, 2);
    EXPECT_EQ(mspRebootPostProcessCount, 1);
    EXPECT_EQ(collectTunnelPayload(parseTxMessages()), encodeMspV1Reply((uint8_t)MSP_REBOOT, MSP_RESULT_ACK));
    EXPECT_FALSE(serialTxOverrun);
}

TEST(MavlinkTelemetryTest, PreparedFrameMatchesExactV1V2AndV2OverV1Bytes)
{
    const std::vector<uint8_t> payload = { 0x10, 0x20 };

    std::vector<uint8_t> v1 = encodeMspReply(0x5a, MSP_RESULT_ACK, MSP_V1, payload);
    std::vector<uint8_t> expectedV1 = { '$', 'M', '>', 2, 0x5a, 0x10, 0x20 };
    expectedV1.push_back(2 ^ 0x5a ^ 0x10 ^ 0x20);
    EXPECT_EQ(v1, expectedV1);

    const uint16_t v2Command = 0x1234;
    const uint8_t flags = 0x07;
    std::vector<uint8_t> native = encodeMspReply(v2Command, MSP_RESULT_ACK, MSP_V2_NATIVE, payload, flags);
    std::vector<uint8_t> expectedNative = {
        '$', 'X', '>', flags,
        (uint8_t)v2Command, (uint8_t)(v2Command >> 8),
        2, 0,
        0x10, 0x20,
    };
    uint8_t nativeCrc = crc8_dvb_s2_update(0, expectedNative.data() + 3, 5);
    nativeCrc = crc8_dvb_s2_update(nativeCrc, payload.data(), payload.size());
    expectedNative.push_back(nativeCrc);
    EXPECT_EQ(native, expectedNative);

    std::vector<uint8_t> overV1 = encodeMspReply(v2Command, MSP_RESULT_ACK, MSP_V2_OVER_V1, payload, flags);
    std::vector<uint8_t> expectedOverV1 = {
        '$', 'M', '>', 8, MSP_V2_FRAME_ID,
        flags, (uint8_t)v2Command, (uint8_t)(v2Command >> 8), 2, 0,
        0x10, 0x20,
    };
    uint8_t overV1Crc = crc8_dvb_s2_update(0, expectedOverV1.data() + 5, 5);
    overV1Crc = crc8_dvb_s2_update(overV1Crc, payload.data(), payload.size());
    expectedOverV1.push_back(overV1Crc);
    uint8_t v1Checksum = 0;
    for (size_t i = 3; i < expectedOverV1.size(); i++) {
        v1Checksum ^= expectedOverV1[i];
    }
    expectedOverV1.push_back(v1Checksum);
    EXPECT_EQ(overV1, expectedOverV1);
}

TEST(MavlinkTelemetryTest, MlrsRadioLinkStatsUpdateRxStatisticsOnMavlinkSerialRxPort)
{
    initMavlinkTestState();

    telemetryConfigMutable()->mavlink[0].radio_type = MAVLINK_RADIO_MLRS;
    rxConfigMutable()->receiverType = RX_TYPE_SERIAL;
    rxConfigMutable()->serialrx_provider = SERIALRX_MAVLINK;
    testPortConfig.functionMask |= FUNCTION_RX_SERIAL;

    mavlink_message_t msg;
    mavlink_msg_mlrs_radio_link_stats_pack(
        testTunnelSourceSystem,
        MAV_COMP_ID_TELEMETRY_RADIO,
        &msg,
        telemetryConfig()->mavlink_common.sysid,
        testTargetComponent,
        MLRS_RADIO_LINK_STATS_FLAGS_RSSI_DBM | MLRS_RADIO_LINK_STATS_FLAGS_RX_RECEIVE_ANTENNA2,
        91,
        77,
        100,
        7,
        55,
        120,
        9,
        111,
        11,
        130,
        13,
        0.0f,
        0.0f);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    const mavlinkMlrsPortRuntime_t *mlrs = mavlinkGetPortMlrsRuntime(0);
    ASSERT_NE(mlrs, nullptr);
    EXPECT_TRUE(mlrs->stats.valid);
    EXPECT_TRUE(mlrs->stats.rssiIsDbm);
    EXPECT_EQ(mlrs->stats.rxLinkQualityRc, 91);
    EXPECT_EQ(mlrs->stats.rxLinkQualitySerial, 77);
    EXPECT_EQ(mlrs->stats.activeAntenna, 1);
    EXPECT_EQ(mlrs->stats.rxRssi, -111);
    EXPECT_EQ(mlrs->stats.rxSnr, 11);
    EXPECT_EQ(rxLinkStatistics.uplinkLQ, 91);
    EXPECT_EQ(rxLinkStatistics.downlinkLQ, 77);
    EXPECT_EQ(rxLinkStatistics.uplinkRSSI, -111);
    EXPECT_EQ(rxLinkStatistics.uplinkSNR, 11);
    EXPECT_EQ(rxLinkStatistics.activeAntenna, 1);
}

TEST(MavlinkTelemetryTest, MlrsRadioLinkStatsStayCachedOffReceiverPort)
{
    initMavlinkTestState();

    telemetryConfigMutable()->mavlink[0].radio_type = MAVLINK_RADIO_MLRS;

    mavlink_message_t msg;
    mavlink_msg_mlrs_radio_link_stats_pack(
        testTunnelSourceSystem,
        MAV_COMP_ID_TELEMETRY_RADIO,
        &msg,
        telemetryConfig()->mavlink_common.sysid,
        testTargetComponent,
        MLRS_RADIO_LINK_STATS_FLAGS_RSSI_DBM,
        65,
        44,
        101,
        6,
        33,
        121,
        8,
        0,
        INT8_MAX,
        0,
        INT8_MAX,
        0.0f,
        0.0f);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    const mavlinkMlrsPortRuntime_t *mlrs = mavlinkGetPortMlrsRuntime(0);
    ASSERT_NE(mlrs, nullptr);
    EXPECT_TRUE(mlrs->stats.valid);
    EXPECT_EQ(mlrs->stats.rxLinkQualityRc, 65);
    EXPECT_EQ(mlrs->stats.rxLinkQualitySerial, 44);
    EXPECT_EQ(mlrs->stats.rxRssi, -101);
    EXPECT_EQ(mlrs->stats.rxSnr, 6);
    EXPECT_EQ(rxLinkStatistics.uplinkLQ, 0);
    EXPECT_EQ(rxLinkStatistics.downlinkLQ, 0);
    EXPECT_EQ(rxLinkStatistics.uplinkRSSI, 0);
    EXPECT_EQ(rxLinkStatistics.uplinkSNR, 0);
}

TEST(MavlinkTelemetryTest, MlrsRadioLinkInformationUpdatesReceiverFacingMetadata)
{
    initMavlinkTestState();

    telemetryConfigMutable()->mavlink[0].radio_type = MAVLINK_RADIO_MLRS;
    rxConfigMutable()->receiverType = RX_TYPE_SERIAL;
    rxConfigMutable()->serialrx_provider = SERIALRX_MAVLINK;
    testPortConfig.functionMask |= FUNCTION_RX_SERIAL;

    mavlink_message_t msg;
    mavlink_msg_mlrs_radio_link_information_pack(
        testTunnelSourceSystem,
        MAV_COMP_ID_TELEMETRY_RADIO,
        &msg,
        telemetryConfig()->mavlink_common.sysid,
        testTargetComponent,
        MLRS_RADIO_LINK_TYPE_MLRS,
        3,
        20,
        10,
        50,
        50,
        "50HZ",
        "915",
        9600,
        4800,
        115,
        117);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    const mavlinkMlrsPortRuntime_t *mlrs = mavlinkGetPortMlrsRuntime(0);
    ASSERT_NE(mlrs, nullptr);
    EXPECT_TRUE(mlrs->info.valid);
    EXPECT_STREQ(mlrs->info.modeStr, "50HZ");
    EXPECT_STREQ(mlrs->info.bandStr, "915");
    EXPECT_EQ(mlrs->info.txPowerMw, 100);
    EXPECT_EQ(mlrs->info.rxPowerMw, 10);
    EXPECT_EQ(mlrs->info.txReceiveSensitivityDbm, -115);
    EXPECT_EQ(mlrs->info.rxReceiveSensitivityDbm, -117);
    EXPECT_EQ(rxLinkStatistics.uplinkTXPower, 100);
    EXPECT_EQ(rxLinkStatistics.downlinkTXPower, 10);
    EXPECT_STREQ(rxLinkStatistics.band, "915");
    EXPECT_STREQ(rxLinkStatistics.mode, "50HZ");
}

TEST(MavlinkTelemetryTest, MlrsFlowControlUsesIngressPortAndAcceptsZeroTxbuf)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_mlrs_radio_link_flow_control_pack(
        testTunnelSourceSystem,
        MAV_COMP_ID_TELEMETRY_RADIO,
        &msg,
        9600,
        4800,
        90,
        40,
        0);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    const mavlinkMlrsPortRuntime_t *mlrs = mavlinkGetPortMlrsRuntime(0);
    ASSERT_NE(mlrs, nullptr);
    EXPECT_TRUE(mlrs->flowControl.valid);
    EXPECT_EQ(mlrs->flowControl.packet.txbuf, 0);
    EXPECT_TRUE(mavlinkPortTxBufferIsValid(0));
    EXPECT_EQ(mavlinkPortTxBufferFree(0), 0);
}

TEST(MavlinkTelemetryTest, RadioStatusZeroTxbufHoldsTelemetryUntilBufferFrees)
{
    initMavlinkTestState();
    telemetryConfigMutable()->mavlink[0].min_txbuff = 33;

    mavlink_message_t msg;
    mavlink_msg_radio_status_pack(51, MAV_COMP_ID_TELEMETRY_RADIO, &msg, 200, 190, 0, 10, 0, 0, 0);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(2000000);

    mavlink_message_t attitude;
    EXPECT_TRUE(mavlinkPortTxBufferIsValid(0));
    EXPECT_EQ(mavlinkPortTxBufferFree(0), 0);
    EXPECT_FALSE(findTxMessageById(MAVLINK_MSG_ID_ATTITUDE, &attitude));

    serialTxLen = 0;
    mavlink_msg_radio_status_pack(51, MAV_COMP_ID_TELEMETRY_RADIO, &msg, 200, 190, 100, 10, 0, 0, 0);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(4000000);

    EXPECT_EQ(mavlinkPortTxBufferFree(0), 100);
    EXPECT_TRUE(findTxMessageById(MAVLINK_MSG_ID_ATTITUDE, &attitude));
}

TEST(MavlinkTelemetryTest, RadioStatusTxbufAboveHundredIsIgnored)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_radio_status_pack(51, MAV_COMP_ID_TELEMETRY_RADIO, &msg, 200, 190, 255, 10, 0, 0, 0);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    EXPECT_FALSE(mavlinkPortTxBufferIsValid(0));
    EXPECT_EQ(mavlinkPortTxBufferFree(0), 100);
}

TEST(MavlinkTelemetryTest, StaleTxbufReportReleasesThePort)
{
    initMavlinkTestState();
    telemetryConfigMutable()->mavlink[0].min_txbuff = 33;

    mavlink_message_t msg;
    mavlink_msg_radio_status_pack(51, MAV_COMP_ID_TELEMETRY_RADIO, &msg, 200, 190, 0, 10, 0, 0, 0);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000000);
    EXPECT_TRUE(mavlinkPortTxBufferIsValid(0));

    handleMAVLinkTelemetry(1000000 + MAVLINK_TXBUFF_REPORT_TIMEOUT_US);
    EXPECT_TRUE(mavlinkPortTxBufferIsValid(0));

    serialTxLen = 0;
    handleMAVLinkTelemetry(1000000 + MAVLINK_TXBUFF_REPORT_TIMEOUT_US + 20000);
    mavlink_message_t attitude;
    EXPECT_FALSE(mavlinkPortTxBufferIsValid(0));
    EXPECT_EQ(mavlinkPortTxBufferFree(0), 100);
    EXPECT_TRUE(findTxMessageById(MAVLINK_MSG_ID_ATTITUDE, &attitude));
}

TEST(MavlinkTelemetryTest, MlrsMessagesRequireTelemetryRadioComponent)
{
    initMavlinkTestState();

    telemetryConfigMutable()->mavlink[0].radio_type = MAVLINK_RADIO_MLRS;
    rxConfigMutable()->receiverType = RX_TYPE_SERIAL;
    rxConfigMutable()->serialrx_provider = SERIALRX_MAVLINK;
    testPortConfig.functionMask |= FUNCTION_RX_SERIAL;

    mavlink_message_t statsMsg;
    mavlink_msg_mlrs_radio_link_stats_pack(
        testTunnelSourceSystem,
        testTunnelSourceComponent,
        &statsMsg,
        telemetryConfig()->mavlink_common.sysid,
        testTargetComponent,
        MLRS_RADIO_LINK_STATS_FLAGS_RSSI_DBM,
        91,
        77,
        100,
        7,
        55,
        120,
        9,
        0,
        INT8_MAX,
        0,
        INT8_MAX,
        0.0f,
        0.0f);
    pushRxMessage(&statsMsg);

    mavlink_message_t flowControlMsg;
    mavlink_msg_mlrs_radio_link_flow_control_pack(
        testTunnelSourceSystem,
        testTunnelSourceComponent,
        &flowControlMsg,
        9600,
        4800,
        90,
        40,
        10);
    pushRxMessage(&flowControlMsg);

    handleMAVLinkTelemetry(1000);

    const mavlinkMlrsPortRuntime_t *mlrs = mavlinkGetPortMlrsRuntime(0);
    ASSERT_NE(mlrs, nullptr);
    EXPECT_FALSE(mlrs->stats.valid);
    EXPECT_FALSE(mlrs->flowControl.valid);
    EXPECT_EQ(rxLinkStatistics.uplinkLQ, 0);
    EXPECT_FALSE(mavlinkPortTxBufferIsValid(0));
    EXPECT_EQ(mavlinkPortTxBufferFree(0), 100);
}

static void pushRadioStatusTxbuf(uint8_t txbuf)
{
    mavlink_message_t msg;
    mavlink_msg_radio_status_pack(51, MAV_COMP_ID_TELEMETRY_RADIO, &msg, 200, 190, txbuf, 10, 0, 0, 0);
    pushRxMessage(&msg);
}

static void countAttitudeAndHeartbeat(timeUs_t start, timeUs_t end, int *attitude, int *heartbeat)
{
    for (timeUs_t now = start; now < end; now += 20000) {
        serialTxLen = 0;
        handleMAVLinkTelemetry(now);
        for (const mavlink_message_t &msg : parseTxMessages()) {
            if (msg.msgid == MAVLINK_MSG_ID_ATTITUDE) {
                (*attitude)++;
            } else if (msg.msgid == MAVLINK_MSG_ID_HEARTBEAT) {
                (*heartbeat)++;
            }
        }
    }
}

TEST(MavlinkTelemetryTest, TxbufSlowdownFollowsArduPilotSteps)
{
    initMavlinkTestState();

    const uint8_t reports[] = { 10, 10, 40, 92, 99 };
    const uint16_t expectedMs[] = { 60, 120, 140, 120, 100 };
    timeUs_t now = 1000000;
    for (size_t i = 0; i < ARRAYLEN(reports); i++) {
        pushRadioStatusTxbuf(reports[i]);
        handleMavlinkUntilRxEmpty(now);
        now += 20000;
        EXPECT_EQ(mavlinkPortStreamSlowdownMs(0), expectedMs[i]);
    }

    for (int i = 0; i < 40; i++) {
        pushRadioStatusTxbuf(10);
        handleMavlinkUntilRxEmpty(now);
        now += 20000;
    }
    EXPECT_EQ(mavlinkPortStreamSlowdownMs(0), 2020);

    pushRadioStatusTxbuf(100);
    handleMavlinkUntilRxEmpty(now);
    EXPECT_EQ(mavlinkPortStreamSlowdownMs(0), 1980);
}

TEST(MavlinkTelemetryTest, StaleTxbufReportClearsTheSlowdown)
{
    initMavlinkTestState();

    pushRadioStatusTxbuf(10);
    handleMavlinkUntilRxEmpty(1000000);
    EXPECT_EQ(mavlinkPortStreamSlowdownMs(0), 60);

    handleMAVLinkTelemetry(1000000 + MAVLINK_TXBUFF_REPORT_TIMEOUT_US + 20000);
    EXPECT_FALSE(mavlinkPortTxBufferIsValid(0));
    EXPECT_EQ(mavlinkPortStreamSlowdownMs(0), 0);
}

TEST(MavlinkTelemetryTest, TxbufAboveHundredClearsTheSlowdown)
{
    initMavlinkTestState();

    pushRadioStatusTxbuf(10);
    pushRadioStatusTxbuf(10);
    handleMavlinkUntilRxEmpty(1000000);
    EXPECT_EQ(mavlinkPortStreamSlowdownMs(0), 120);

    pushRadioStatusTxbuf(255);
    handleMavlinkUntilRxEmpty(1020000);
    EXPECT_FALSE(mavlinkPortTxBufferIsValid(0));
    EXPECT_EQ(mavlinkPortStreamSlowdownMs(0), 0);
}

TEST(MavlinkTelemetryTest, MlrsFlowControlFeedsTheSlowdown)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_mlrs_radio_link_flow_control_pack(
        testTunnelSourceSystem,
        MAV_COMP_ID_TELEMETRY_RADIO,
        &msg,
        9600,
        4800,
        90,
        40,
        0);
    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000000);

    EXPECT_EQ(mavlinkPortStreamSlowdownMs(0), 60);
}

TEST(MavlinkTelemetryTest, LongMessageIntervalPlusSlowdownDoesNotWrap)
{
    initMavlinkTestState();
    for (int i = 0; i < 5; i++) {
        pushRadioStatusTxbuf(10);
    }
    handleMavlinkUntilRxEmpty(1000000);
    ASSERT_EQ(mavlinkPortStreamSlowdownMs(0), 300);

    mavlink_message_t setMsg;
    mavlink_msg_command_long_pack(
        42, 200, &setMsg,
        1, testTargetComponent,
        MAV_CMD_SET_MESSAGE_INTERVAL,
        0,
        (float)MAVLINK_MSG_ID_ATTITUDE,
        2147480000.0f, 0, 0, 0, 0, 0);
    pushRxMessage(&setMsg);

    int attitude = 0;
    int heartbeat = 0;
    countAttitudeAndHeartbeat(1100000, 2100000, &attitude, &heartbeat);
    EXPECT_LE(attitude, 1);
}

TEST(MavlinkTelemetryTest, StreamsKeepTheirRateWithoutTxbufReports)
{
    initMavlinkTestState();
    int attitude = 0;
    int heartbeat = 0;
    // Ends right after the 8th attitude at 4.5 s, so a delay of even 20 ms would drop it
    countAttitudeAndHeartbeat(1000000, 4520000, &attitude, &heartbeat);
    EXPECT_EQ(attitude, 8);
    EXPECT_EQ(heartbeat, 4);
}

TEST(MavlinkTelemetryTest, TxbufSlowdownStretchesStreamsButNotHeartbeat)
{
    initMavlinkTestState();
    for (int i = 0; i < 30; i++) {
        pushRadioStatusTxbuf(10);
    }
    int attitude = 0;
    int heartbeat = 0;
    countAttitudeAndHeartbeat(1000000, 5000000, &attitude, &heartbeat);
    EXPECT_EQ(mavlinkPortStreamSlowdownMs(0), 1800);
    EXPECT_LE(attitude, 3);
    EXPECT_EQ(heartbeat, 4);
}

TEST(MavlinkTelemetryTest, HeartbeatKeepsGoingWhileTheGateIsClosed)
{
    initMavlinkTestState();
    telemetryConfigMutable()->mavlink[0].min_txbuff = 33;
    pushRadioStatusTxbuf(10);

    int attitude = 0;
    int heartbeat = 0;
    countAttitudeAndHeartbeat(1000000, 5000000, &attitude, &heartbeat);
    EXPECT_TRUE(mavlinkPortTxBufferIsValid(0));
    EXPECT_EQ(attitude, 0);
    EXPECT_EQ(heartbeat, 4);
}

TEST(MavlinkTelemetryTest, HighLatencySendsNoHeartbeatWhileTheGateIsClosed)
{
    initMavlinkTestState();
    telemetryConfigMutable()->mavlink[0].min_txbuff = 33;

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_CONTROL_HIGH_LATENCY,
        0,
        1.0f, 0, 0, 0, 0, 0, 0);
    pushRxMessage(&cmd);
    pushRadioStatusTxbuf(10);

    int attitude = 0;
    int heartbeat = 0;
    countAttitudeAndHeartbeat(1000000, 5000000, &attitude, &heartbeat);
    EXPECT_TRUE(mavlinkPortTxBufferIsValid(0));
    EXPECT_EQ(heartbeat, 0);
}

TEST(MavlinkTelemetryTest, DefaultMinTxbufferSlowsButNeverPausesTheStreams)
{
    EXPECT_EQ(SETTING_MAVLINK_PORT2_MIN_TXBUFFER_DEFAULT, SETTING_MAVLINK_PORT1_MIN_TXBUFFER_DEFAULT);
    EXPECT_EQ(SETTING_MAVLINK_PORT3_MIN_TXBUFFER_DEFAULT, SETTING_MAVLINK_PORT1_MIN_TXBUFFER_DEFAULT);
    EXPECT_EQ(SETTING_MAVLINK_PORT4_MIN_TXBUFFER_DEFAULT, SETTING_MAVLINK_PORT1_MIN_TXBUFFER_DEFAULT);

    initMavlinkTestState();
    telemetryConfigMutable()->mavlink[0].min_txbuff = SETTING_MAVLINK_PORT1_MIN_TXBUFFER_DEFAULT;
    for (int i = 0; i < 10; i++) {
        pushRadioStatusTxbuf(0);
    }

    int attitude = 0;
    int heartbeat = 0;
    countAttitudeAndHeartbeat(1000000, 5000000, &attitude, &heartbeat);
    EXPECT_EQ(mavlinkPortTxBufferFree(0), 0);
    EXPECT_EQ(mavlinkPortStreamSlowdownMs(0), 600);
    EXPECT_GT(attitude, 0);
    EXPECT_LT(attitude, 8);
    EXPECT_EQ(heartbeat, 4);
}

TEST(MavlinkTelemetryTest, AttitudeUsesRadiansPerSecond)
{
    initMavlinkTestState();

    attitude.values.roll = 100;
    attitude.values.pitch = -200;
    attitude.values.yaw = 450;
    gyro.gyroADCf[FD_ROLL] = 90.0f;
    gyro.gyroADCf[FD_PITCH] = -45.0f;
    gyro.gyroADCf[FD_YAW] = 180.0f;

    mavlinkSendAttitude();

    mavlink_message_t msg;
    ASSERT_TRUE(popTxMessage(&msg));
    ASSERT_EQ(msg.msgid, MAVLINK_MSG_ID_ATTITUDE);

    mavlink_attitude_t att;
    mavlink_msg_attitude_decode(&msg, &att);

    EXPECT_NEAR(att.rollspeed, DEGREES_TO_RADIANS(gyro.gyroADCf[FD_ROLL]), 1e-6f);
    EXPECT_NEAR(att.pitchspeed, DEGREES_TO_RADIANS(gyro.gyroADCf[FD_PITCH]), 1e-6f);
    EXPECT_NEAR(att.yawspeed, DEGREES_TO_RADIANS(gyro.gyroADCf[FD_YAW]), 1e-6f);
}

TEST(MavlinkTelemetryTest, CommandLongRepositionUsesGlobalFrameAndParams)
{
    initMavlinkTestState();

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_DO_REPOSITION,
        0,
        0, 0, 0, 123.4f,
        37.5f, -122.25f, 12.3f);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_COMMAND_ACK);

    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_DO_REPOSITION);
    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(setWaypointCalls, 1);
    EXPECT_EQ(lastWaypoint.lat, (int32_t)(37.5f * 1e7f));
    EXPECT_EQ(lastWaypoint.lon, (int32_t)(-122.25f * 1e7f));
    EXPECT_EQ(lastWaypoint.alt, (int32_t)(12.3f * 100.0f));
    EXPECT_EQ(lastWaypoint.p3, NAV_WP_ALTMODE);
    EXPECT_EQ(lastWaypoint.p1, 123);
}

TEST(MavlinkTelemetryTest, ComponentArmDisarmUsesFcArmingPath)
{
    initMavlinkTestState();

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_COMPONENT_ARM_DISARM,
        0,
        1.0f, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_COMPONENT_ARM_DISARM);
    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(setArmStateCalls, 1);
    EXPECT_TRUE(requestedArmState);
}

TEST(MavlinkTelemetryTest, ReturnToLaunchRequiresArmedState)
{
    initMavlinkTestState();

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_NAV_RETURN_TO_LAUNCH,
        0,
        0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.result, MAV_RESULT_DENIED);
    EXPECT_EQ(activateRthCalls, 0);
}

TEST(MavlinkTelemetryTest, ReturnToLaunchUsesNormalRthModePath)
{
    initMavlinkTestState();
    ENABLE_ARMING_FLAG(ARMED);
    forcedRthState = RTH_IN_PROGRESS;

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_NAV_RETURN_TO_LAUNCH,
        0,
        0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(activateRthCalls, 1);
}

TEST(MavlinkTelemetryTest, DoSetModeRtlRequiresArmedState)
{
    initMavlinkTestState();

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_DO_SET_MODE,
        0,
        MAV_MODE_FLAG_CUSTOM_MODE_ENABLED, PLANE_MODE_RTL, 0, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_DO_SET_MODE);
    EXPECT_EQ(ack.result, MAV_RESULT_DENIED);
    EXPECT_EQ(activateRthCalls, 0);
}

TEST(MavlinkTelemetryTest, DoSetModeRtlUsesNormalRthModePath)
{
    initMavlinkTestState();
    ENABLE_ARMING_FLAG(ARMED);
    forcedRthState = RTH_IN_PROGRESS;

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_DO_SET_MODE,
        0,
        MAV_MODE_FLAG_CUSTOM_MODE_ENABLED, PLANE_MODE_RTL, 0, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_DO_SET_MODE);
    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(activateRthCalls, 1);
}

TEST(MavlinkTelemetryTest, DoSetModeCopterRtlUsesNormalRthModePath)
{
    initMavlinkTestState();
    mixerProfilesMutable(0)->mixer_config.platformType = PLATFORM_MULTIROTOR;
    ENABLE_ARMING_FLAG(ARMED);
    forcedRthState = RTH_IN_PROGRESS;

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_DO_SET_MODE,
        0,
        MAV_MODE_FLAG_CUSTOM_MODE_ENABLED, COPTER_MODE_RTL, 0, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_DO_SET_MODE);
    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(activateRthCalls, 1);
}

TEST(MavlinkTelemetryTest, DoSetModeLoiterUsesNormalPositionHoldModePath)
{
    initMavlinkTestState();
    ENABLE_ARMING_FLAG(ARMED);

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_DO_SET_MODE,
        0,
        MAV_MODE_FLAG_CUSTOM_MODE_ENABLED, PLANE_MODE_LOITER, 0, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_DO_SET_MODE);
    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(activateRthCalls, 0);
    EXPECT_EQ(activatePositionHoldCalls, 1);
}

TEST(MavlinkTelemetryTest, DoSetModeUnsupportedModeStaysUnsupported)
{
    initMavlinkTestState();
    ENABLE_ARMING_FLAG(ARMED);

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_DO_SET_MODE,
        0,
        MAV_MODE_FLAG_CUSTOM_MODE_ENABLED, PLANE_MODE_CRUISE, 0, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_DO_SET_MODE);
    EXPECT_EQ(ack.result, MAV_RESULT_UNSUPPORTED);
    EXPECT_EQ(activateRthCalls, 0);
    EXPECT_EQ(activatePositionHoldCalls, 0);
}

TEST(MavlinkTelemetryTest, LandUsesNormalForcedLandingPath)
{
    initMavlinkTestState();

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_NAV_LAND,
        0,
        0, 0, 0, 0, 37.5f, -122.25f, 12.3f);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(activateLandingCalls, 1);
}

TEST(MavlinkTelemetryTest, ConditionYawIsAcceptedDuringNormalYawControl)
{
    initMavlinkTestState();
    testNavStateFlags = NAV_CTL_YAW;

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_CONDITION_YAW,
        0,
        90.0f, 0, 1.0f, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
}

TEST(MavlinkTelemetryTest, ConditionYawIsDeniedDuringMixerAT)
{
    initMavlinkTestState();
    testNavStateFlags = (navigationFSMStateFlags_t)(NAV_CTL_YAW | NAV_MIXERAT);

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_CONDITION_YAW,
        0,
        90.0f, 0, 1.0f, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.result, MAV_RESULT_DENIED);
}

TEST(MavlinkTelemetryTest, TakeoffFoundationReturnsUnsupported)
{
    initMavlinkTestState();

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_NAV_TAKEOFF,
        0,
        0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.result, MAV_RESULT_UNSUPPORTED);
}

TEST(MavlinkTelemetryTest, SetHomeUsesWaypointZeroAndConvertsAbsoluteAltitude)
{
    initMavlinkTestState();
    posControl.gpsOrigin.alt = 1000;

    mavlink_message_t cmd;
    mavlink_msg_command_int_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_FRAME_GLOBAL_INT,
        MAV_CMD_DO_SET_HOME,
        0, 0,
        0, 0, 0, 0,
        375000000, -1222500000, 34.56f);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(lastWaypointNumber, 0);
    EXPECT_EQ(lastWaypoint.lat, 375000000);
    EXPECT_NEAR((double)lastWaypoint.lon, -1222500000.0, 100.0);
    EXPECT_EQ(lastWaypoint.alt, 2456);
}

TEST(MavlinkTelemetryTest, SetHomeCurrentPositionUsesGpsLocation)
{
    initMavlinkTestState();
    posControl.gpsOrigin.alt = 1000;
    gpsSol.llh.lat = 375000000;
    gpsSol.llh.lon = -1222500000;
    gpsSol.llh.alt = 3456;

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_CMD_DO_SET_HOME,
        0,
        1.0f, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(lastWaypointNumber, 0);
    EXPECT_EQ(lastWaypoint.lat, 375000000);
    EXPECT_EQ(lastWaypoint.lon, -1222500000);
    EXPECT_EQ(lastWaypoint.alt, 2456);
}

TEST(MavlinkTelemetryTest, BroadcastCommandLongRepositionExecutesLocally)
{
    initMavlinkTestState();

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        42, 200, &cmd,
        0, 0,
        MAV_CMD_DO_REPOSITION,
        0,
        0, 0, 0, 123.4f,
        37.5f, -122.25f, 12.3f);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_COMMAND_ACK, &ackMsg));

    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_DO_REPOSITION);
    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(setWaypointCalls, 1);
}

TEST(MavlinkTelemetryTest, SameSystemDifferentComponentIsNotDroppedAsLocalIdentity)
{
    initMavlinkTestState();

    mavlink_message_t cmd;
    mavlink_msg_command_long_pack(
        1, 42, &cmd,
        1, testTargetComponent,
        MAV_CMD_DO_REPOSITION,
        0,
        0, 0, 0, 0,
        37.5f, -122.25f, 12.3f);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_COMMAND_ACK, &ackMsg));

    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_DO_REPOSITION);
    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(setWaypointCalls, 1);
}

TEST(MavlinkTelemetryTest, CommandIntUnsupportedFrameIsRejected)
{
    initMavlinkTestState();

    mavlink_message_t cmd;
    mavlink_msg_command_int_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_FRAME_BODY_NED,
        MAV_CMD_DO_REPOSITION,
        0, 0,
        0, 0, 0, 0,
        100000000, 200000000, 10.0f);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_COMMAND_ACK);

    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_DO_REPOSITION);
    EXPECT_EQ(ack.result, MAV_RESULT_UNSUPPORTED);
    EXPECT_EQ(setWaypointCalls, 0);
}

TEST(MavlinkTelemetryTest, CommandIntRepositionScalesCoordinates)
{
    initMavlinkTestState();

    mavlink_message_t cmd;
    mavlink_msg_command_int_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_DO_REPOSITION,
        0, 0,
        0, 0, 0, 45.6f,
        375000000, -1222500000, 12.3f);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_COMMAND_ACK);

    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_DO_REPOSITION);
    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(setWaypointCalls, 1);
    EXPECT_EQ(lastWaypoint.lat, 375000000);
    EXPECT_NEAR((double)lastWaypoint.lon, -1222500000.0, 100.0);
    EXPECT_EQ(lastWaypoint.alt, (int32_t)(12.3f * 100.0f));
    EXPECT_EQ(lastWaypoint.p3, 0);
    EXPECT_EQ(lastWaypoint.p1, 45);
}

TEST(MavlinkTelemetryTest, CommandIntRepositionSetsLoiterRadiusOverride)
{
    initMavlinkTestState();

    mavlink_message_t cmd;
    mavlink_msg_command_int_pack(
        42, 200, &cmd,
        1, testTargetComponent,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_DO_REPOSITION,
        0, 0,
        0, 0, 42.5f, 45.6f,
        375000000, -1222500000, 12.3f);

    pushRxMessage(&cmd);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_COMMAND_ACK);

    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.command, MAV_CMD_DO_REPOSITION);
    EXPECT_EQ(ack.result, MAV_RESULT_ACCEPTED);
    EXPECT_EQ(lastLoiterRadiusOverride, 4250U);
}

TEST(MavlinkTelemetryTest, MissionClearAllAcksAndResets)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_mission_clear_all_pack(
        42, 200, &msg,
        1, testTargetComponent, MAV_MISSION_TYPE_MISSION);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(resetWaypointCalls, 1);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_MISSION_ACK);

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.type, MAV_MISSION_ACCEPTED);
    EXPECT_EQ(ack.mission_type, MAV_MISSION_TYPE_MISSION);
}

TEST(MavlinkTelemetryTest, MissionClearAllReportsErrorOnPersistFailure)
{
    initMavlinkTestState();

    waypointCount = 1;
    waypointStore[0].action = NAV_WP_ACTION_WAYPOINT;
    waypointStore[0].lat = 365304400;
    waypointStore[0].lon = -832163830;
    waypointStore[0].alt = 1234;
    waypointStore[0].flag = NAV_WP_FLAG_LAST;
    saveWaypointResult = false;

    mavlink_message_t msg;
    mavlink_msg_mission_clear_all_pack(
        42, 200, &msg,
        1, testTargetComponent, MAV_MISSION_TYPE_MISSION);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_MISSION_ACK);

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);

    // The mission is cleared in RAM regardless of whether the flash save
    // succeeded; the ack still reports MAV_MISSION_ERROR so the GCS knows the
    // clear did not survive a reboot.
    EXPECT_EQ(ack.type, MAV_MISSION_ERROR);
    EXPECT_EQ(resetWaypointCalls, 1);
    EXPECT_EQ(waypointCount, 0);
}

TEST(MavlinkTelemetryTest, MissionCountRequestsFirstItem)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_mission_count_pack(
        42, 200, &msg,
        1, testTargetComponent, 1, MAV_MISSION_TYPE_MISSION, 0);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t reqMsg;
    ASSERT_TRUE(popTxMessage(&reqMsg));
    ASSERT_EQ(reqMsg.msgid, MAVLINK_MSG_ID_MISSION_REQUEST_INT);

    mavlink_mission_request_int_t req;
    mavlink_msg_mission_request_int_decode(&reqMsg, &req);

    EXPECT_EQ(req.seq, 0);
    EXPECT_EQ(req.mission_type, MAV_MISSION_TYPE_MISSION);
}

TEST(MavlinkTelemetryTest, MissionCountZeroReportsErrorOnPersistFailure)
{
    initMavlinkTestState();

    waypointCount = 1;
    waypointStore[0].action = NAV_WP_ACTION_LAND;
    waypointStore[0].lat = 365304400;
    waypointStore[0].lon = -832163830;
    waypointStore[0].flag = NAV_WP_FLAG_LAST;
    saveWaypointResult = false;

    mavlink_message_t msg;
    mavlink_msg_mission_count_pack(
        42, 200, &msg,
        1, testTargetComponent, 0, MAV_MISSION_TYPE_MISSION, 0);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_MISSION_ACK);

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);

    // Cleared in RAM even though the flash save failed - see
    // MissionClearAllReportsErrorOnPersistFailure above.
    EXPECT_EQ(ack.type, MAV_MISSION_ERROR);
    EXPECT_EQ(waypointCount, 0);
}

TEST(MavlinkTelemetryTest, MissionUploadRejectedWhileWpModeStaleAfterDisarm)
{
    initMavlinkTestState();

    // Pre-existing mission that must survive an upload landing in the window
    // after disarm but before the nav task has cleared NAV_WP_MODE: ARMED is
    // already false (mavlinkHandleIncomingMissionCount's own gate would
    // otherwise reject this), but the flight-mode flag is stale-true because
    // disarm() does not clear it synchronously.
    waypointCount = 1;
    waypointStore[0].action = NAV_WP_ACTION_WAYPOINT;
    waypointStore[0].lat = 365304400;
    waypointStore[0].lon = -832163830;
    waypointStore[0].alt = 1234;
    waypointStore[0].flag = NAV_WP_FLAG_LAST;
    flightModeFlags = NAV_WP_MODE;

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 1, MAV_MISSION_TYPE_MISSION, 0);
    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);
    serialTxLen = 0;

    mavlink_message_t itemMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &itemMsg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 1,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&itemMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_MISSION_ACK);

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.type, MAV_MISSION_INVALID);
    // The old mission must never be touched: resetWaypointList() must not
    // even be called once the FLIGHT_MODE(NAV_WP_MODE) guard rejects the
    // commit.
    EXPECT_EQ(resetWaypointCalls, 0);
    EXPECT_EQ(waypointCount, 1);
    EXPECT_EQ(waypointStore[0].lat, 365304400);
    EXPECT_EQ(waypointStore[0].lon, -832163830);
    EXPECT_EQ(waypointStore[0].alt, 1234);
    EXPECT_EQ(waypointStore[0].flag, NAV_WP_FLAG_LAST);
}

TEST(MavlinkTelemetryTest, MissionUploadWithNoStoredWaypointsRejectedWhileWpModeStaleAfterDisarm)
{
    initMavlinkTestState();

    // An upload whose only item is a DO_CHANGE_SPEED resolves to zero staged
    // waypoints and would otherwise take the mavlinkClearPersistedMission()
    // path unconditionally - that path must still be blocked by the
    // FLIGHT_MODE(NAV_WP_MODE) guard, the same as a normal upload, since the
    // GCS asked for an upload here, not an explicit MISSION_CLEAR_ALL.
    waypointCount = 1;
    waypointStore[0].action = NAV_WP_ACTION_WAYPOINT;
    waypointStore[0].lat = 365304400;
    waypointStore[0].lon = -832163830;
    waypointStore[0].alt = 1234;
    waypointStore[0].flag = NAV_WP_FLAG_LAST;
    flightModeFlags = NAV_WP_MODE;

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 1, MAV_MISSION_TYPE_MISSION, 0);
    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);
    serialTxLen = 0;

    mavlink_message_t itemMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &itemMsg,
        1, testTargetComponent, 0,
        MAV_FRAME_MISSION,
        MAV_CMD_DO_CHANGE_SPEED, 0, 1,
        0, -1, 0, 0,
        0, 0, 0,
        MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&itemMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_MISSION_ACK);

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.type, MAV_MISSION_INVALID);
    EXPECT_EQ(resetWaypointCalls, 0);
    EXPECT_EQ(waypointCount, 1);
    EXPECT_EQ(waypointStore[0].lat, 365304400);
    EXPECT_EQ(waypointStore[0].lon, -832163830);
    EXPECT_EQ(waypointStore[0].alt, 1234);
    EXPECT_EQ(waypointStore[0].flag, NAV_WP_FLAG_LAST);
}

TEST(MavlinkTelemetryTest, MissionCountWhileArmedIsRejected)
{
    initMavlinkTestState();
    ENABLE_ARMING_FLAG(ARMED);

    mavlink_message_t msg;
    mavlink_msg_mission_count_pack(
        42, 200, &msg,
        1, testTargetComponent, 1, MAV_MISSION_TYPE_MISSION, 0);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_status_t status;
    memset(&status, 0, sizeof(status));
    mavlink_message_t outMsg;
    bool sawAck = false;
    bool sawRequest = false;

    for (size_t i = 0; i < serialTxLen; i++) {
        if (mavlink_parse_char(0, serialTxBuffer[i], &outMsg, &status) == MAVLINK_FRAMING_OK) {
            if (outMsg.msgid == MAVLINK_MSG_ID_MISSION_ACK) {
                mavlink_mission_ack_t ack;
                mavlink_msg_mission_ack_decode(&outMsg, &ack);
                EXPECT_EQ(ack.type, MAV_MISSION_DENIED);
                sawAck = true;
            }
            if (outMsg.msgid == MAVLINK_MSG_ID_MISSION_REQUEST_INT) {
                sawRequest = true;
            }
        }
    }

    EXPECT_TRUE(sawAck);
    EXPECT_FALSE(sawRequest);
}

TEST(MavlinkTelemetryTest, MissionItemIntSingleItemAcksAccepted)
{
    initMavlinkTestState();

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 1, MAV_MISSION_TYPE_MISSION, 0);

    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);

    serialTxLen = 0;

    mavlink_message_t itemMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &itemMsg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 1,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);

    pushRxMessage(&itemMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_MISSION_ACK);

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.type, MAV_MISSION_ACCEPTED);
    EXPECT_EQ(setWaypointCalls, 1);
    EXPECT_EQ(lastWaypoint.lat, 375000000);
    EXPECT_EQ(lastWaypoint.lon, -1222500000);
    EXPECT_EQ(lastWaypoint.alt, (int32_t)(12.3f * 100.0f));
}

TEST(MavlinkTelemetryTest, MissionLandRetainsSuppliedPosition)
{
    initMavlinkTestState();

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 1, MAV_MISSION_TYPE_MISSION, 0);

    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);
    serialTxLen = 0;

    mavlink_message_t itemMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &itemMsg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_LAND, 0, 1,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);

    pushRxMessage(&itemMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.type, MAV_MISSION_ACCEPTED);
    EXPECT_EQ(lastWaypoint.action, NAV_WP_ACTION_LAND);
    EXPECT_EQ(lastWaypoint.lat, 375000000);
    EXPECT_EQ(lastWaypoint.lon, -1222500000);
    EXPECT_EQ(lastWaypoint.alt, 1230);
}

TEST(MavlinkTelemetryTest, MissionItemIntSingleFinalItemAllowsAutocontinueZero)
{
    initMavlinkTestState();

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 1, MAV_MISSION_TYPE_MISSION, 0);

    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);

    serialTxLen = 0;

    mavlink_message_t itemMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &itemMsg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 0,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);

    pushRxMessage(&itemMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_MISSION_ACK);

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.type, MAV_MISSION_ACCEPTED);
}

TEST(MavlinkTelemetryTest, MissionItemIntNonFinalAutocontinueZeroIsRejected)
{
    initMavlinkTestState();

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 2, MAV_MISSION_TYPE_MISSION, 0);

    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);

    serialTxLen = 0;

    mavlink_message_t itemMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &itemMsg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 0,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);

    pushRxMessage(&itemMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_MISSION_ACK);

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.type, MAV_MISSION_UNSUPPORTED);
}

TEST(MavlinkTelemetryTest, MissionItemIntGuidedWhileArmedUpdatesWaypoint)
{
    initMavlinkTestState();
    ENABLE_ARMING_FLAG(ARMED);

    mavlink_message_t msg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &msg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 2, 1,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    EXPECT_EQ(setWaypointCalls, 1);
    EXPECT_EQ(lastWaypoint.lat, 375000000);
    EXPECT_EQ(lastWaypoint.lon, -1222500000);
    EXPECT_EQ(lastWaypoint.alt, (int32_t)(12.3f * 100.0f));
    EXPECT_EQ(lastWaypoint.p3, 0);
}

TEST(MavlinkTelemetryTest, MissionItemIntGuidedWhileArmedCurrentThreeChangesAltitude)
{
    initMavlinkTestState();
    ENABLE_ARMING_FLAG(ARMED);

    mavlink_message_t msg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &msg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 3, 1,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_MISSION_ACK);

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);

    EXPECT_EQ(ack.type, MAV_MISSION_ACCEPTED);
    EXPECT_EQ(altitudeTargetSetCalls, 1);
    EXPECT_EQ(lastAltitudeTargetDatum, NAV_WP_TAKEOFF_DATUM);
    EXPECT_EQ(lastAltitudeTargetCm, 1230);
}

TEST(MavlinkTelemetryTest, MissionRequestListSendsCount)
{
    initMavlinkTestState();
    waypointCount = 2;

    mavlink_message_t msg;
    mavlink_msg_mission_request_list_pack(
        42, 200, &msg,
        1, testTargetComponent, MAV_MISSION_TYPE_MISSION);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    mavlink_message_t countMsg;
    ASSERT_TRUE(popTxMessage(&countMsg));
    ASSERT_EQ(countMsg.msgid, MAVLINK_MSG_ID_MISSION_COUNT);

    mavlink_mission_count_t count;
    mavlink_msg_mission_count_decode(&countMsg, &count);

    EXPECT_EQ(count.count, 2);
    EXPECT_EQ(count.mission_type, MAV_MISSION_TYPE_MISSION);
}

TEST(MavlinkTelemetryTest, MissionRequestSendsWaypointInt)
{
    initMavlinkTestState();
    waypointCount = 1;
    waypointStore[0].action = NAV_WP_ACTION_WAYPOINT;
    waypointStore[0].lat = 375000000;
    waypointStore[0].lon = -1222500000;
    waypointStore[0].alt = 1234;
    waypointStore[0].p3 = 0;

    mavlink_message_t listMsg;
    mavlink_msg_mission_request_list_pack(
        42, 200, &listMsg,
        1, testTargetComponent, MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&listMsg);
    handleMAVLinkTelemetry(1000);
    resetSerialBuffers();

    mavlink_message_t msg;
    mavlink_msg_mission_request_pack(
        42, 200, &msg,
        1, testTargetComponent, 0, MAV_MISSION_TYPE_MISSION);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    mavlink_message_t itemMsg;
    ASSERT_TRUE(popTxMessage(&itemMsg));
    ASSERT_EQ(itemMsg.msgid, MAVLINK_MSG_ID_MISSION_ITEM_INT);

    mavlink_mission_item_int_t item;
    mavlink_msg_mission_item_int_decode(&itemMsg, &item);

    EXPECT_EQ(item.seq, 0);
    EXPECT_EQ(item.command, MAV_CMD_NAV_WAYPOINT);
    EXPECT_EQ(item.frame, MAV_FRAME_GLOBAL_RELATIVE_ALT_INT);
    EXPECT_EQ(item.x, 375000000);
    EXPECT_EQ(item.y, -1222500000);
    EXPECT_NEAR(item.z, 12.34f, 1e-4f);
}

TEST(MavlinkTelemetryTest, MissionItemReachedIsBroadcastOnceWhenPending)
{
    initMavlinkTestState();

    posControl.wpReachedSeq = 3;
    posControl.wpReachedNotificationPending = true;

    handleMAVLinkTelemetry(1000);

    mavlink_message_t reachedMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_ITEM_REACHED, &reachedMsg));

    mavlink_mission_item_reached_t reached;
    mavlink_msg_mission_item_reached_decode(&reachedMsg, &reached);

    EXPECT_EQ(reached.seq, 3);

    resetSerialBuffers();
    handleMAVLinkTelemetry(1000);

    EXPECT_FALSE(findTxMessageById(MAVLINK_MSG_ID_MISSION_ITEM_REACHED, &reachedMsg));
}

TEST(MavlinkTelemetryTest, LegacyGuidedMissionItemUsesAbsoluteAltitude)
{
    initMavlinkTestState();
    ENABLE_ARMING_FLAG(ARMED);

    mavlink_message_t msg;
    mavlink_msg_mission_item_pack(
        42, 200, &msg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL,
        MAV_CMD_NAV_WAYPOINT, 2, 1,
        0, 0, 0, 0,
        37.5f, -122.25f, 12.3f,
        MAV_MISSION_TYPE_MISSION);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    EXPECT_EQ(setWaypointCalls, 1);
    EXPECT_EQ(lastWaypoint.p3, NAV_WP_ALTMODE);
}

TEST(MavlinkTelemetryTest, ParamRequestListRespondsWithEmptyParam)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_param_request_list_pack(
        42, 200, &msg,
        1, testTargetComponent);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    mavlink_message_t paramMsg;
    ASSERT_TRUE(popTxMessage(&paramMsg));
    ASSERT_EQ(paramMsg.msgid, MAVLINK_MSG_ID_PARAM_VALUE);

    mavlink_param_value_t param;
    mavlink_msg_param_value_decode(&paramMsg, &param);

    EXPECT_EQ(param.param_count, 0);
    EXPECT_EQ(param.param_index, 0);
}

TEST(MavlinkTelemetryTest, BroadcastParamRequestListRespondsWithEmptyParam)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_param_request_list_pack(
        42, 200, &msg,
        0, 0);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t paramMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_PARAM_VALUE, &paramMsg));

    mavlink_param_value_t param;
    mavlink_msg_param_value_decode(&paramMsg, &param);

    EXPECT_EQ(param.param_count, 0);
    EXPECT_EQ(param.param_index, 0);
}

TEST(MavlinkTelemetryTest, SetPositionTargetGlobalIntSetsWaypoint)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_set_position_target_global_int_pack(
        42, 200, &msg,
        0, 1, testTargetComponent,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT, 0,
        375000000, -1222500000, 12.3f,
        0, 0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    EXPECT_EQ(setWaypointCalls, 1);
    EXPECT_EQ(lastWaypoint.lat, 375000000);
    EXPECT_EQ(lastWaypoint.lon, -1222500000);
    EXPECT_EQ(lastWaypoint.alt, (int32_t)(12.3f * 100.0f));
    EXPECT_EQ(lastWaypoint.p3, 0);
}

TEST(MavlinkTelemetryTest, BroadcastSetPositionTargetGlobalIntSetsWaypoint)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_set_position_target_global_int_pack(
        42, 200, &msg,
        0, 0, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT, 0,
        375000000, -1222500000, 12.3f,
        0, 0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    EXPECT_EQ(setWaypointCalls, 1);
    EXPECT_EQ(lastWaypoint.lat, 375000000);
    EXPECT_EQ(lastWaypoint.lon, -1222500000);
}

TEST(MavlinkTelemetryTest, SetPositionTargetGlobalIntUsesAbsoluteAltitude)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_set_position_target_global_int_pack(
        42, 200, &msg,
        0, 1, testTargetComponent,
        MAV_FRAME_GLOBAL_INT, 0,
        375000000, -1222500000, 12.3f,
        0, 0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    EXPECT_EQ(setWaypointCalls, 1);
    EXPECT_EQ(lastWaypoint.p3, NAV_WP_ALTMODE);
}

TEST(MavlinkTelemetryTest, SetPositionTargetGlobalIntAltitudeOnlyRequiresValidGcs)
{
    initMavlinkTestState();
    gcsValid = false;

    mavlink_message_t msg;
    mavlink_msg_set_position_target_global_int_pack(
        42, 200, &msg,
        0, 1, testTargetComponent,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        POSITION_TARGET_TYPEMASK_X_IGNORE |
            POSITION_TARGET_TYPEMASK_Y_IGNORE |
            POSITION_TARGET_TYPEMASK_VX_IGNORE |
            POSITION_TARGET_TYPEMASK_VY_IGNORE |
            POSITION_TARGET_TYPEMASK_VZ_IGNORE |
            POSITION_TARGET_TYPEMASK_AX_IGNORE |
            POSITION_TARGET_TYPEMASK_AY_IGNORE |
            POSITION_TARGET_TYPEMASK_AZ_IGNORE |
            POSITION_TARGET_TYPEMASK_YAW_IGNORE |
            POSITION_TARGET_TYPEMASK_YAW_RATE_IGNORE,
        0, 0, 12.3f,
        0, 0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    EXPECT_EQ(altitudeTargetSetCalls, 0);
}

TEST(MavlinkTelemetryTest, SetPositionTargetLocalNedAltitudeOnlySetsAltitudeTarget)
{
    initMavlinkTestState();
    estimatedPosition[Z] = 1000.0f;

    mavlink_message_t msg;
    mavlink_msg_set_position_target_local_ned_pack(
        42, 200, &msg,
        0, 1, testTargetComponent,
        MAV_FRAME_LOCAL_OFFSET_NED,
        POSITION_TARGET_TYPEMASK_X_IGNORE |
            POSITION_TARGET_TYPEMASK_Y_IGNORE |
            POSITION_TARGET_TYPEMASK_VX_IGNORE |
            POSITION_TARGET_TYPEMASK_VY_IGNORE |
            POSITION_TARGET_TYPEMASK_VZ_IGNORE |
            POSITION_TARGET_TYPEMASK_AX_IGNORE |
            POSITION_TARGET_TYPEMASK_AY_IGNORE |
            POSITION_TARGET_TYPEMASK_AZ_IGNORE |
            POSITION_TARGET_TYPEMASK_YAW_IGNORE |
            POSITION_TARGET_TYPEMASK_YAW_RATE_IGNORE,
        0.0f, 0.0f, -2.5f,
        0, 0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    EXPECT_EQ(altitudeTargetSetCalls, 1);
    EXPECT_EQ(lastAltitudeTargetDatum, NAV_WP_TAKEOFF_DATUM);
    EXPECT_EQ(lastAltitudeTargetCm, 1250);
}

TEST(MavlinkTelemetryTest, BroadcastSetPositionTargetLocalNedAltitudeOnlySetsAltitudeTarget)
{
    initMavlinkTestState();
    estimatedPosition[Z] = 1000.0f;

    mavlink_message_t msg;
    mavlink_msg_set_position_target_local_ned_pack(
        42, 200, &msg,
        0, 0, 0,
        MAV_FRAME_LOCAL_OFFSET_NED,
        POSITION_TARGET_TYPEMASK_X_IGNORE |
            POSITION_TARGET_TYPEMASK_Y_IGNORE |
            POSITION_TARGET_TYPEMASK_VX_IGNORE |
            POSITION_TARGET_TYPEMASK_VY_IGNORE |
            POSITION_TARGET_TYPEMASK_VZ_IGNORE |
            POSITION_TARGET_TYPEMASK_AX_IGNORE |
            POSITION_TARGET_TYPEMASK_AY_IGNORE |
            POSITION_TARGET_TYPEMASK_AZ_IGNORE |
            POSITION_TARGET_TYPEMASK_YAW_IGNORE |
            POSITION_TARGET_TYPEMASK_YAW_RATE_IGNORE,
        0.0f, 0.0f, -2.5f,
        0, 0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    EXPECT_EQ(altitudeTargetSetCalls, 1);
    EXPECT_EQ(lastAltitudeTargetCm, 1250);
}

TEST(MavlinkTelemetryTest, SetPositionTargetLocalNedIgnoresXyMotionRequests)
{
    initMavlinkTestState();
    estimatedPosition[Z] = 1000.0f;

    mavlink_message_t msg;
    mavlink_msg_set_position_target_local_ned_pack(
        42, 200, &msg,
        0, 1, testTargetComponent,
        MAV_FRAME_LOCAL_OFFSET_NED,
        POSITION_TARGET_TYPEMASK_VX_IGNORE |
            POSITION_TARGET_TYPEMASK_VY_IGNORE |
            POSITION_TARGET_TYPEMASK_VZ_IGNORE |
            POSITION_TARGET_TYPEMASK_AX_IGNORE |
            POSITION_TARGET_TYPEMASK_AY_IGNORE |
            POSITION_TARGET_TYPEMASK_AZ_IGNORE |
            POSITION_TARGET_TYPEMASK_YAW_IGNORE |
            POSITION_TARGET_TYPEMASK_YAW_RATE_IGNORE,
        1.0f, 0.0f, -2.5f,
        0, 0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&msg);
    handleMavlinkUntilRxEmpty(1000);

    EXPECT_EQ(altitudeTargetSetCalls, 0);
}

TEST(MavlinkTelemetryTest, RequestDataStreamStopsStream)
{
    initMavlinkTestState();

    mavlink_message_t setMsg;
    mavlink_msg_request_data_stream_pack(
        42, 200, &setMsg,
        1, testTargetComponent,
        MAV_DATA_STREAM_RC_CHANNELS, 10, 1);

    pushRxMessage(&setMsg);
    handleMAVLinkTelemetry(1000);

    serialTxLen = 0;

    mavlink_message_t getMsg;
    mavlink_msg_command_long_pack(
        42, 200, &getMsg,
        1, testTargetComponent,
        MAV_CMD_GET_MESSAGE_INTERVAL,
        0,
        (float)MAVLINK_MSG_ID_RC_CHANNELS,
        0, 0, 0, 0, 0, 0);

    pushRxMessage(&getMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t intervalMsg;
    ASSERT_TRUE(popTxMessage(&intervalMsg));
    ASSERT_EQ(intervalMsg.msgid, MAVLINK_MSG_ID_MESSAGE_INTERVAL);

    mavlink_message_interval_t interval;
    mavlink_msg_message_interval_decode(&intervalMsg, &interval);

    EXPECT_EQ(interval.message_id, MAVLINK_MSG_ID_RC_CHANNELS);
    EXPECT_EQ(interval.interval_us, 100000);

    serialTxLen = 0;

    mavlink_message_t stopMsg;
    mavlink_msg_request_data_stream_pack(
        42, 200, &stopMsg,
        1, testTargetComponent,
        MAV_DATA_STREAM_RC_CHANNELS, 0, 0);

    pushRxMessage(&stopMsg);
    handleMAVLinkTelemetry(1000);

    serialTxLen = 0;

    pushRxMessage(&getMsg);
    handleMAVLinkTelemetry(1000);

    ASSERT_TRUE(popTxMessage(&intervalMsg));
    ASSERT_EQ(intervalMsg.msgid, MAVLINK_MSG_ID_MESSAGE_INTERVAL);

    mavlink_msg_message_interval_decode(&intervalMsg, &interval);

    EXPECT_EQ(interval.message_id, MAVLINK_MSG_ID_RC_CHANNELS);
    EXPECT_EQ(interval.interval_us, -1);
}

TEST(MavlinkTelemetryTest, BroadcastRequestDataStreamAdjustsBaseInterval)
{
    initMavlinkTestState();

    mavlink_message_t setMsg;
    mavlink_msg_request_data_stream_pack(
        42, 200, &setMsg,
        0, 0,
        MAV_DATA_STREAM_RC_CHANNELS, 10, 1);

    pushRxMessage(&setMsg);
    handleMAVLinkTelemetry(1000);

    serialTxLen = 0;

    mavlink_message_t getMsg;
    mavlink_msg_command_long_pack(
        42, 200, &getMsg,
        1, testTargetComponent,
        MAV_CMD_GET_MESSAGE_INTERVAL,
        0,
        (float)MAVLINK_MSG_ID_RC_CHANNELS,
        0, 0, 0, 0, 0, 0);

    pushRxMessage(&getMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t intervalMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MESSAGE_INTERVAL, &intervalMsg));

    mavlink_message_interval_t interval;
    mavlink_msg_message_interval_decode(&intervalMsg, &interval);

    EXPECT_EQ(interval.message_id, MAVLINK_MSG_ID_RC_CHANNELS);
    EXPECT_EQ(interval.interval_us, 100000);
}

TEST(MavlinkTelemetryTest, SetMessageIntervalOverridesOnlyRequestedPositionMessage)
{
    initMavlinkTestState();

    mavlink_message_t setMsg;
    mavlink_msg_command_long_pack(
        42, 200, &setMsg,
        1, testTargetComponent,
        MAV_CMD_SET_MESSAGE_INTERVAL,
        0,
        (float)MAVLINK_MSG_ID_GLOBAL_POSITION_INT,
        200000.0f, 0, 0, 0, 0, 0);

    pushRxMessage(&setMsg);
    handleMAVLinkTelemetry(1000);

    const uint16_t messageIds[] = {
        MAVLINK_MSG_ID_GLOBAL_POSITION_INT,
        MAVLINK_MSG_ID_GPS_RAW_INT,
        MAVLINK_MSG_ID_GPS_GLOBAL_ORIGIN
    };
    const int32_t expectedIntervals[] = {
        200000,
        500000,
        500000
    };

    for (size_t i = 0; i < ARRAYLEN(messageIds); i++) {
        serialTxLen = 0;

        mavlink_message_t getMsg;
        mavlink_msg_command_long_pack(
            42, 200, &getMsg,
            1, testTargetComponent,
            MAV_CMD_GET_MESSAGE_INTERVAL,
            0,
            (float)messageIds[i],
            0, 0, 0, 0, 0, 0);

        pushRxMessage(&getMsg);
        handleMAVLinkTelemetry(1000);

        mavlink_message_t intervalMsg;
        ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MESSAGE_INTERVAL, &intervalMsg));

        mavlink_message_interval_t interval;
        mavlink_msg_message_interval_decode(&intervalMsg, &interval);

        EXPECT_EQ(interval.message_id, messageIds[i]);
        EXPECT_EQ(interval.interval_us, expectedIntervals[i]);
    }
}

TEST(MavlinkTelemetryTest, SetMessageIntervalCanDisableBatteryStatusWithoutAffectingScaledPressure)
{
    initMavlinkTestState();

    mavlink_message_t setMsg;
    mavlink_msg_command_long_pack(
        42, 200, &setMsg,
        1, testTargetComponent,
        MAV_CMD_SET_MESSAGE_INTERVAL,
        0,
        (float)MAVLINK_MSG_ID_BATTERY_STATUS,
        -1.0f, 0, 0, 0, 0, 0);

    pushRxMessage(&setMsg);
    handleMAVLinkTelemetry(1000);

    const uint16_t messageIds[] = {
        MAVLINK_MSG_ID_BATTERY_STATUS,
        MAVLINK_MSG_ID_SCALED_PRESSURE
    };
    const int32_t expectedIntervals[] = {
        -1,
        1000000
    };

    for (size_t i = 0; i < ARRAYLEN(messageIds); i++) {
        serialTxLen = 0;

        mavlink_message_t getMsg;
        mavlink_msg_command_long_pack(
            42, 200, &getMsg,
            1, testTargetComponent,
            MAV_CMD_GET_MESSAGE_INTERVAL,
            0,
            (float)messageIds[i],
            0, 0, 0, 0, 0, 0);

        pushRxMessage(&getMsg);
        handleMAVLinkTelemetry(1000);

        mavlink_message_t intervalMsg;
        ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MESSAGE_INTERVAL, &intervalMsg));

        mavlink_message_interval_t interval;
        mavlink_msg_message_interval_decode(&intervalMsg, &interval);

        EXPECT_EQ(interval.message_id, messageIds[i]);
        EXPECT_EQ(interval.interval_us, expectedIntervals[i]);
    }
}

TEST(MavlinkTelemetryTest, SetMessageIntervalResetRevertsToCurrentGroupInterval)
{
    initMavlinkTestState();

    mavlink_message_t streamMsg;
    mavlink_msg_request_data_stream_pack(
        42, 200, &streamMsg,
        1, testTargetComponent,
        MAV_DATA_STREAM_POSITION, 10, 1);

    pushRxMessage(&streamMsg);
    handleMAVLinkTelemetry(1000);

    serialTxLen = 0;

    mavlink_message_t setMsg;
    mavlink_msg_command_long_pack(
        42, 200, &setMsg,
        1, testTargetComponent,
        MAV_CMD_SET_MESSAGE_INTERVAL,
        0,
        (float)MAVLINK_MSG_ID_GLOBAL_POSITION_INT,
        250000.0f, 0, 0, 0, 0, 0);

    pushRxMessage(&setMsg);
    handleMAVLinkTelemetry(1000);

    serialTxLen = 0;

    mavlink_message_t clearMsg;
    mavlink_msg_command_long_pack(
        42, 200, &clearMsg,
        1, testTargetComponent,
        MAV_CMD_SET_MESSAGE_INTERVAL,
        0,
        (float)MAVLINK_MSG_ID_GLOBAL_POSITION_INT,
        0.0f, 0, 0, 0, 0, 0);

    pushRxMessage(&clearMsg);
    handleMAVLinkTelemetry(1000);

    serialTxLen = 0;

    mavlink_message_t getMsg;
    mavlink_msg_command_long_pack(
        42, 200, &getMsg,
        1, testTargetComponent,
        MAV_CMD_GET_MESSAGE_INTERVAL,
        0,
        (float)MAVLINK_MSG_ID_GLOBAL_POSITION_INT,
        0, 0, 0, 0, 0, 0);

    pushRxMessage(&getMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t intervalMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MESSAGE_INTERVAL, &intervalMsg));

    mavlink_message_interval_t interval;
    mavlink_msg_message_interval_decode(&intervalMsg, &interval);

    EXPECT_EQ(interval.message_id, MAVLINK_MSG_ID_GLOBAL_POSITION_INT);
    EXPECT_EQ(interval.interval_us, 100000);
}

TEST(MavlinkTelemetryTest, HeartbeatIntervalIsIndependentFromExtra2Stream)
{
    initMavlinkTestState();

    mavlink_message_t stopExtra2Msg;
    mavlink_msg_request_data_stream_pack(
        42, 200, &stopExtra2Msg,
        1, testTargetComponent,
        MAV_DATA_STREAM_EXTRA2, 0, 0);

    pushRxMessage(&stopExtra2Msg);
    handleMAVLinkTelemetry(1000);

    serialTxLen = 0;

    mavlink_message_t getMsg;
    mavlink_msg_command_long_pack(
        42, 200, &getMsg,
        1, testTargetComponent,
        MAV_CMD_GET_MESSAGE_INTERVAL,
        0,
        (float)MAVLINK_MSG_ID_HEARTBEAT,
        0, 0, 0, 0, 0, 0);

    pushRxMessage(&getMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t intervalMsg;
    ASSERT_TRUE(popTxMessage(&intervalMsg));
    ASSERT_EQ(intervalMsg.msgid, MAVLINK_MSG_ID_MESSAGE_INTERVAL);

    mavlink_message_interval_t interval;
    mavlink_msg_message_interval_decode(&intervalMsg, &interval);

    EXPECT_EQ(interval.message_id, MAVLINK_MSG_ID_HEARTBEAT);
    EXPECT_EQ(interval.interval_us, 1000000);
}

TEST(MavlinkTelemetryTest, RequestProtocolVersionUsesConfiguredVersion)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_command_long_pack(
        42, 200, &msg,
        1, testTargetComponent,
        MAV_CMD_REQUEST_PROTOCOL_VERSION,
        0,
        0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t versionMsg;
    ASSERT_TRUE(popTxMessage(&versionMsg));
    ASSERT_EQ(versionMsg.msgid, MAVLINK_MSG_ID_PROTOCOL_VERSION);

    mavlink_protocol_version_t version;
    mavlink_msg_protocol_version_decode(&versionMsg, &version);

    EXPECT_EQ(version.version, 200);
    EXPECT_EQ(version.min_version, 200);
    EXPECT_EQ(version.max_version, 200);
}

TEST(MavlinkTelemetryTest, SystemTimeSupportsRequestPeriodicOutputAndIntervalQuery)
{
    initMavlinkTestState();
    fakeMillis = 1234;

    mavlink_message_t requestMsg;
    mavlink_msg_command_long_pack(
        42, 200, &requestMsg,
        1, testTargetComponent,
        MAV_CMD_REQUEST_MESSAGE,
        0,
        (float)MAVLINK_MSG_ID_SYSTEM_TIME,
        0, 0, 0, 0, 0, 0);

    pushRxMessage(&requestMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t systemTimeMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_SYSTEM_TIME, &systemTimeMsg));

    mavlink_system_time_t systemTime;
    mavlink_msg_system_time_decode(&systemTimeMsg, &systemTime);

    EXPECT_EQ(systemTime.time_unix_usec, 0U);
    EXPECT_EQ(systemTime.time_boot_ms, 1234U);

    serialTxLen = 0;
    handleMAVLinkTelemetry(1040000);

    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_SYSTEM_TIME, &systemTimeMsg));
    mavlink_msg_system_time_decode(&systemTimeMsg, &systemTime);
    EXPECT_EQ(systemTime.time_boot_ms, 1234U);

    serialTxLen = 0;

    mavlink_message_t getMsg;
    mavlink_msg_command_long_pack(
        42, 200, &getMsg,
        1, testTargetComponent,
        MAV_CMD_GET_MESSAGE_INTERVAL,
        0,
        (float)MAVLINK_MSG_ID_SYSTEM_TIME,
        0, 0, 0, 0, 0, 0);

    pushRxMessage(&getMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t intervalMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MESSAGE_INTERVAL, &intervalMsg));

    mavlink_message_interval_t interval;
    mavlink_msg_message_interval_decode(&intervalMsg, &interval);

    EXPECT_EQ(interval.message_id, MAVLINK_MSG_ID_SYSTEM_TIME);
    EXPECT_EQ(interval.interval_us, 1000000);
}

TEST(MavlinkTelemetryTest, RequestAutopilotCapabilitiesReportsLocalNedCapabilityAndPackedVersion)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_command_long_pack(
        42, 200, &msg,
        1, testTargetComponent,
        MAV_CMD_REQUEST_AUTOPILOT_CAPABILITIES,
        0,
        1, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_status_t status;
    memset(&status, 0, sizeof(status));
    mavlink_message_t outMsg;
    bool sawAutopilotVersion = false;

    for (size_t i = 0; i < serialTxLen; i++) {
        if (mavlink_parse_char(0, serialTxBuffer[i], &outMsg, &status) == MAVLINK_FRAMING_OK) {
            if (outMsg.msgid == MAVLINK_MSG_ID_AUTOPILOT_VERSION) {
                mavlink_autopilot_version_t version;
                mavlink_msg_autopilot_version_decode(&outMsg, &version);
                EXPECT_NE((version.capabilities & MAV_PROTOCOL_CAPABILITY_SET_POSITION_TARGET_LOCAL_NED), 0U);
                EXPECT_EQ(version.flight_sw_version,
                    ((uint32_t)ARDUPILOT_VERSION_MAJOR << 24) |
                    ((uint32_t)ARDUPILOT_VERSION_MINOR << 16) |
                    ((uint32_t)ARDUPILOT_VERSION_PATCH << 8));
                EXPECT_EQ(version.middleware_sw_version, 0U);
                EXPECT_EQ(version.os_sw_version, 0U);
                sawAutopilotVersion = true;
            }
        }
    }

    EXPECT_TRUE(sawAutopilotVersion);
}

TEST(MavlinkTelemetryTest, HeartbeatGuidedFlagRequiresValidGcsInPoshold)
{
    initMavlinkTestState();
    testFlightMode = FLM_POSITION_HOLD;
    gcsValid = false;

    mavlinkSendHeartbeat();

    mavlink_message_t msg;
    ASSERT_TRUE(popTxMessage(&msg));
    ASSERT_EQ(msg.msgid, MAVLINK_MSG_ID_HEARTBEAT);

    mavlink_heartbeat_t heartbeat;
    mavlink_msg_heartbeat_decode(&msg, &heartbeat);
    EXPECT_EQ((heartbeat.base_mode & MAV_MODE_FLAG_GUIDED_ENABLED), 0);

    serialTxLen = 0;
    gcsValid = true;

    mavlinkSendHeartbeat();

    ASSERT_TRUE(popTxMessage(&msg));
    ASSERT_EQ(msg.msgid, MAVLINK_MSG_ID_HEARTBEAT);

    mavlink_msg_heartbeat_decode(&msg, &heartbeat);
    EXPECT_NE((heartbeat.base_mode & MAV_MODE_FLAG_GUIDED_ENABLED), 0);
}

TEST(MavlinkTelemetryTest, PositionReportsPositiveDownVelocity)
{
    initMavlinkTestState();
    testSensorsMask = SENSOR_GPS;
    gpsSol.fixType = GPS_FIX_3D;
    gpsSol.llh.lat = 375000000;
    gpsSol.llh.lon = -1222500000;
    gpsSol.llh.alt = 12345;
    estimatedVelocity[Z] = 321.0f;

    mavlinkSendPosition(1000);

    mavlink_status_t status;
    memset(&status, 0, sizeof(status));
    mavlink_message_t msg;
    bool sawGlobalPosition = false;

    for (size_t i = 0; i < serialTxLen; i++) {
        if (mavlink_parse_char(0, serialTxBuffer[i], &msg, &status) == MAVLINK_FRAMING_OK) {
            if (msg.msgid == MAVLINK_MSG_ID_GLOBAL_POSITION_INT) {
                mavlink_global_position_int_t position;
                mavlink_msg_global_position_int_decode(&msg, &position);
                EXPECT_EQ(position.vz, -321);
                sawGlobalPosition = true;
            }
        }
    }

    EXPECT_TRUE(sawGlobalPosition);
}

TEST(MavlinkTelemetryTest, BatteryStatusDoesNotSendExtendedSysState)
{
    initMavlinkTestState();

    mavlinkSendBatteryTemperatureStatusText();

    mavlink_status_t status;
    memset(&status, 0, sizeof(status));
    mavlink_message_t msg;
    bool sawExtSysState = false;

    for (size_t i = 0; i < serialTxLen; i++) {
        if (mavlink_parse_char(0, serialTxBuffer[i], &msg, &status) == MAVLINK_FRAMING_OK) {
            if (msg.msgid == MAVLINK_MSG_ID_EXTENDED_SYS_STATE) {
                sawExtSysState = true;
                break;
            }
        }
    }

    EXPECT_FALSE(sawExtSysState);
}

static void expectBatteryFields(uint16_t sysStatusVoltage, uint16_t cellVoltage, int cellCount, int8_t remaining)
{
    mavlink_message_t msg;

    serialTxLen = 0;
    mavlinkSendSystemStatus();
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_SYS_STATUS, &msg));
    mavlink_sys_status_t sysStatus;
    mavlink_msg_sys_status_decode(&msg, &sysStatus);
    EXPECT_EQ(sysStatus.voltage_battery, sysStatusVoltage);
    EXPECT_EQ(sysStatus.battery_remaining, remaining);

    serialTxLen = 0;
    mavlinkSendBatteryStatus();
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_BATTERY_STATUS, &msg));
    mavlink_battery_status_t batteryStatus;
    mavlink_msg_battery_status_decode(&msg, &batteryStatus);
    for (int cell = 0; cell < MAVLINK_MSG_BATTERY_STATUS_FIELD_VOLTAGES_LEN; cell++) {
        EXPECT_EQ(batteryStatus.voltages[cell], cell < cellCount ? cellVoltage : UINT16_MAX);
    }
    for (int cell = 0; cell < MAVLINK_MSG_BATTERY_STATUS_FIELD_VOLTAGES_EXT_LEN; cell++) {
        EXPECT_EQ(batteryStatus.voltages_ext[cell], 0);
    }
    EXPECT_EQ(batteryStatus.battery_remaining, remaining);

    serialTxLen = 0;
    mavlinkSendHighLatency2(0);
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_HIGH_LATENCY2, &msg));
    mavlink_high_latency2_t highLatency;
    mavlink_msg_high_latency2_decode(&msg, &highLatency);
    EXPECT_EQ(highLatency.battery, remaining);
}

TEST(MavlinkTelemetryTest, BatteryNotPresentIsReportedAsUnknown)
{
    initMavlinkTestState();
    testFeatureMask = FEATURE_VBAT;
    testBatteryState = BATTERY_NOT_PRESENT;
    testBatteryVoltage = 37;
    testBatteryPercentage = 0;

    expectBatteryFields(UINT16_MAX, UINT16_MAX, 0, -1);
}

TEST(MavlinkTelemetryTest, BatteryWithVbatFeatureOffIsReportedAsUnknown)
{
    initMavlinkTestState();
    testBatteryState = BATTERY_OK;
    testBatteryVoltage = 1512;
    testBatteryPercentage = 57;

    expectBatteryFields(UINT16_MAX, UINT16_MAX, 0, -1);
}

TEST(MavlinkTelemetryTest, BatteryPresentReportsMeasuredValues)
{
    initMavlinkTestState();
    testFeatureMask = FEATURE_VBAT;
    testBatteryState = BATTERY_CRITICAL;
    testBatteryVoltage = 1512;
    testBatteryCellCount = 4;
    testBatteryAverageCellVoltage = 378;
    testBatteryPercentage = 57;

    expectBatteryFields(15120, 3780, 4, 57);
}

TEST(MavlinkTelemetryTest, StatusTextSuppressesUnchangedOsdNoticeUntilRepeatInterval)
{
    initMavlinkTestState();
    strcpy(testOsdSystemMessage, "LOITERING AROUND HOME");
    fakeMillis = 1000;

    EXPECT_TRUE(mavlinkSendStatusText());

    mavlink_message_t statusMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_STATUSTEXT, &statusMsg));

    resetSerialBuffers();
    fakeMillis = 2000;
    EXPECT_FALSE(mavlinkSendStatusText());
    EXPECT_FALSE(findTxMessageById(MAVLINK_MSG_ID_STATUSTEXT, &statusMsg));

    fakeMillis = 31000;
    EXPECT_TRUE(mavlinkSendStatusText());
    EXPECT_TRUE(findTxMessageById(MAVLINK_MSG_ID_STATUSTEXT, &statusMsg));
}

TEST(MavlinkTelemetryTest, StatusTextSendsChangedOsdMessageImmediately)
{
    initMavlinkTestState();
    strcpy(testOsdSystemMessage, "LOITERING AROUND HOME");
    fakeMillis = 1000;

    EXPECT_TRUE(mavlinkSendStatusText());

    resetSerialBuffers();
    strcpy(testOsdSystemMessage, "RETURNING HOME");
    fakeMillis = 2000;
    EXPECT_TRUE(mavlinkSendStatusText());

    mavlink_message_t statusMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_STATUSTEXT, &statusMsg));

    mavlink_statustext_t status;
    mavlink_msg_statustext_decode(&statusMsg, &status);
    EXPECT_NE(strstr(status.text, "RETURNING HOME"), nullptr);
}

TEST(MavlinkTelemetryTest, StatusTextWarningUsesShorterRepeatInterval)
{
    initMavlinkTestState();
    strcpy(testOsdSystemMessage, "GPS FIX LOST");
    TEXT_ATTRIBUTES_ADD_INVERTED(testOsdSystemMessageAttributes);
    fakeMillis = 1000;

    EXPECT_TRUE(mavlinkSendStatusText());

    resetSerialBuffers();
    fakeMillis = 9000;
    EXPECT_FALSE(mavlinkSendStatusText());

    mavlink_message_t statusMsg;
    EXPECT_FALSE(findTxMessageById(MAVLINK_MSG_ID_STATUSTEXT, &statusMsg));

    fakeMillis = 11000;
    EXPECT_TRUE(mavlinkSendStatusText());
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_STATUSTEXT, &statusMsg));

    mavlink_statustext_t status;
    mavlink_msg_statustext_decode(&statusMsg, &status);
    EXPECT_EQ(status.severity, MAV_SEVERITY_WARNING);
}

TEST(MavlinkTelemetryTest, RadioStatusUpdatesRxLinkStats)
{
    initMavlinkTestState();
    rxConfigMutable()->receiverType = RX_TYPE_SERIAL;
    rxConfigMutable()->serialrx_provider = SERIALRX_MAVLINK;
    telemetryConfigMutable()->mavlink[0].radio_type = MAVLINK_RADIO_ELRS;

    mavlink_message_t msg;
    mavlink_msg_radio_status_pack(
        42, 200, &msg,
        200, 150, 255, 7, 3, 0, 0);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(rxLinkStatistics.uplinkRSSI, -150);
    EXPECT_EQ(rxLinkStatistics.uplinkSNR, 7);
    EXPECT_EQ(rxLinkStatistics.uplinkLQ, scaleRange(200, 0, 255, 0, 100));
}

TEST(MavlinkTelemetryTest, RcChannelsOverrideIsForwarded)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_rc_channels_override_pack(
        42, 200, &msg,
        1, testTargetComponent,
        1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mavlinkRxHandleCalls, 1);
}

TEST(MavlinkTelemetryTest, RcChannelsOverrideIgnoresTargetSystemMismatch)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_rc_channels_override_pack(
        42, 200, &msg,
        99, testTargetComponent,
        1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0);

    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(mavlinkRxHandleCalls, 1);
}

TEST(MavlinkTelemetryTest, PingRequestEchoesSequenceAndTimestamp)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_ping_pack(42, 200, &msg, 123456789, 77, 0, 0);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t responseMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_PING, &responseMsg));

    mavlink_ping_t response;
    mavlink_msg_ping_decode(&responseMsg, &response);
    EXPECT_EQ(response.time_usec, 123456789U);
    EXPECT_EQ(response.seq, 77U);
    EXPECT_EQ(response.target_system, 42);
    EXPECT_EQ(response.target_component, 200);
}

TEST(MavlinkTelemetryTest, TimesyncRequestReturnsNanosecondBootTime)
{
    initMavlinkTestState();
    fakeMicros = 1234;

    mavlink_message_t msg;
    mavlink_msg_timesync_pack(42, 200, &msg, 0, 987654321, 1, testTargetComponent);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t responseMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_TIMESYNC, &responseMsg));

    mavlink_timesync_t response;
    mavlink_msg_timesync_decode(&responseMsg, &response);
    EXPECT_EQ(response.tc1, 1234000);
    EXPECT_EQ(response.ts1, 987654321);
    EXPECT_EQ(response.target_system, 42);
    EXPECT_EQ(response.target_component, 200);
}

TEST(MavlinkTelemetryTest, RequestMessageRejectsNanMessageId)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_command_long_pack(
        42, 200, &msg,
        1, testTargetComponent,
        MAV_CMD_REQUEST_MESSAGE,
        0,
        NAN, 0, 0, 0, 0, 0, 0);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_COMMAND_ACK, &ackMsg));

    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);
    EXPECT_EQ(ack.result, MAV_RESULT_DENIED);
}

#ifdef USE_MAVLINK_STANDARD_MODES
TEST(MavlinkTelemetryTest, RequestMessageReturnsIndexedAvailableMode)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_command_long_pack(
        42, 200, &msg,
        1, testTargetComponent,
        MAV_CMD_REQUEST_MESSAGE,
        0,
        MAVLINK_MSG_ID_AVAILABLE_MODES, 1, 0, 0, 0, 0, 0);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t modeMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_AVAILABLE_MODES, &modeMsg));

    mavlink_available_modes_t mode;
    mavlink_msg_available_modes_decode(&modeMsg, &mode);
    EXPECT_EQ(mode.number_modes, 1);
    EXPECT_EQ(mode.mode_index, 1);
    EXPECT_EQ(mode.custom_mode, PLANE_MODE_ACRO);
}

TEST(MavlinkTelemetryTest, GuidedAvailableModeIsNamedNonStandard)
{
    initMavlinkTestState();
    testModeActivationConditions[BOXNAVPOSHOLD] = true;
    testModeActivationConditions[BOXGCSNAV] = true;

    mavlink_message_t msg;
    mavlink_msg_command_long_pack(
        42, 200, &msg,
        1, testTargetComponent,
        MAV_CMD_REQUEST_MESSAGE,
        0,
        MAVLINK_MSG_ID_AVAILABLE_MODES, 3, 0, 0, 0, 0, 0);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t modeMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_AVAILABLE_MODES, &modeMsg));

    mavlink_available_modes_t mode;
    mavlink_msg_available_modes_decode(&modeMsg, &mode);
    EXPECT_EQ(mode.number_modes, 3);
    EXPECT_EQ(mode.mode_index, 3);
    EXPECT_EQ(mode.standard_mode, MAV_STANDARD_MODE_NON_STANDARD);
    EXPECT_EQ(mode.custom_mode, PLANE_MODE_GUIDED);
    EXPECT_STREQ(mode.mode_name, "GUIDED");
}
#else
TEST(MavlinkTelemetryTest, RequestMessageRejectsAvailableModeWhenStandardModesDisabled)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_command_long_pack(
        42, 200, &msg,
        1, testTargetComponent,
        MAV_CMD_REQUEST_MESSAGE,
        0,
        MAVLINK_MSG_ID_AVAILABLE_MODES, 1, 0, 0, 0, 0, 0);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t modeMsg;
    EXPECT_FALSE(findTxMessageById(MAVLINK_MSG_ID_AVAILABLE_MODES, &modeMsg));

    mavlink_message_t ackMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_COMMAND_ACK, &ackMsg));

    mavlink_command_ack_t ack;
    mavlink_msg_command_ack_decode(&ackMsg, &ack);
    EXPECT_EQ(ack.result, MAV_RESULT_UNSUPPORTED);
}
#endif

TEST(MavlinkTelemetryTest, MissionUploadPersistsAndRetriesMissingItem)
{
    initMavlinkTestState();

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 1, MAV_MISSION_TYPE_MISSION, 0);
    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);

    resetSerialBuffers();
    fakeMillis = testMissionUploadRetryMs;
    handleMAVLinkTelemetry((timeUs_t)testMissionUploadRetryMs * 1000);

    mavlink_message_t retryMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_REQUEST_INT, &retryMsg));
    mavlink_mission_request_int_t retry;
    mavlink_msg_mission_request_int_decode(&retryMsg, &retry);
    EXPECT_EQ(retry.seq, 0);

    resetSerialBuffers();
    mavlink_message_t itemMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &itemMsg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 1,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&itemMsg);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(saveWaypointCalls, 1);
}

TEST(MavlinkTelemetryTest, MissionUploadOutOfSequenceRerequestsExpectedItem)
{
    initMavlinkTestState();

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 2, MAV_MISSION_TYPE_MISSION, 0);
    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);
    resetSerialBuffers();

    mavlink_message_t itemMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &itemMsg,
        1, testTargetComponent, 1,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 1,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&itemMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t requestMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_REQUEST_INT, &requestMsg));

    mavlink_mission_request_int_t request;
    mavlink_msg_mission_request_int_decode(&requestMsg, &request);
    EXPECT_EQ(request.seq, 0);

    mavlink_message_t ackMsg;
    EXPECT_FALSE(findTxMessageById(MAVLINK_MSG_ID_MISSION_ACK, &ackMsg));
    EXPECT_EQ(setWaypointCalls, 0);
}

TEST(MavlinkTelemetryTest, MissionUploadCancelAckResetsTransfer)
{
    initMavlinkTestState();

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 1, MAV_MISSION_TYPE_MISSION, 0);
    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);
    resetSerialBuffers();

    mavlink_message_t cancelMsg;
    mavlink_msg_mission_ack_pack(
        42, 200, &cancelMsg,
        1, testTargetComponent,
        MAV_MISSION_OPERATION_CANCELLED,
        MAV_MISSION_TYPE_MISSION,
        0);
    pushRxMessage(&cancelMsg);
    handleMAVLinkTelemetry(1000);
    resetSerialBuffers();

    mavlink_message_t itemMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &itemMsg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 1,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&itemMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_ACK, &ackMsg));

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);
    EXPECT_EQ(ack.type, MAV_MISSION_INVALID_SEQUENCE);
    EXPECT_EQ(setWaypointCalls, 0);
}

TEST(MavlinkTelemetryTest, MissionUploadReportsErrorOnPersistFailure)
{
    initMavlinkTestState();

    waypointCount = 1;
    waypointStore[0].action = NAV_WP_ACTION_WAYPOINT;
    waypointStore[0].lat = 365304400;
    waypointStore[0].lon = -832163830;
    waypointStore[0].alt = 1234;
    waypointStore[0].flag = NAV_WP_FLAG_LAST;
    saveWaypointResult = false;

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 1, MAV_MISSION_TYPE_MISSION, 0);
    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);
    resetSerialBuffers();

    mavlink_message_t itemMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &itemMsg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 1,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&itemMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_ACK, &ackMsg));

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);
    // The new mission is committed to RAM before the flash save is attempted,
    // so a persist failure leaves the upload in place rather than restoring
    // the old waypoint - see MissionClearAllReportsErrorOnPersistFailure above.
    EXPECT_EQ(ack.type, MAV_MISSION_INVALID);
    EXPECT_EQ(waypointCount, 1);
    EXPECT_EQ(waypointStore[0].lat, 375000000);
    EXPECT_EQ(waypointStore[0].lon, -1222500000);
    EXPECT_EQ(waypointStore[0].alt, 1230);
    EXPECT_EQ(waypointStore[0].flag, NAV_WP_FLAG_LAST);
}

TEST(MavlinkTelemetryTest, MissionUploadSkipsQgcPlannedHomeAndAcceptsWaypointNanParams)
{
    initMavlinkTestState();

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 2, MAV_MISSION_TYPE_MISSION, 0);
    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);

    resetSerialBuffers();
    mavlink_message_t homeMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &homeMsg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 1,
        NAN, NAN, NAN, NAN,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&homeMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t requestMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_REQUEST_INT, &requestMsg));
    mavlink_mission_request_int_t request;
    mavlink_msg_mission_request_int_decode(&requestMsg, &request);
    EXPECT_EQ(request.seq, 1);

    resetSerialBuffers();
    mavlink_message_t waypointMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &waypointMsg,
        1, testTargetComponent, 1,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 1,
        NAN, NAN, NAN, NAN,
        375001000, -1222501000, 45.6f,
        MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&waypointMsg);
    handleMAVLinkTelemetry(1000);

    EXPECT_EQ(setWaypointCalls, 1);
    EXPECT_EQ(lastWaypointNumber, 1);
    EXPECT_EQ(lastWaypoint.action, NAV_WP_ACTION_WAYPOINT);
    EXPECT_EQ(lastWaypoint.lat, 375001000);
    EXPECT_EQ(lastWaypoint.lon, -1222501000);
    EXPECT_EQ(lastWaypoint.alt, 4560);
    EXPECT_EQ(saveWaypointCalls, 1);
}

TEST(MavlinkTelemetryTest, MissionUploadPreservesCurrentAbsoluteFirstWaypoint)
{
    initMavlinkTestState();

    mavlink_message_t countMsg;
    mavlink_msg_mission_count_pack(
        42, 200, &countMsg,
        1, testTargetComponent, 2, MAV_MISSION_TYPE_MISSION, 0);
    pushRxMessage(&countMsg);
    handleMAVLinkTelemetry(1000);
    resetSerialBuffers();

    mavlink_message_t firstMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &firstMsg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_INT,
        MAV_CMD_NAV_WAYPOINT, 1, 1,
        0, 0, 0, 0,
        375000000, -1222500000, 123.4f,
        MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&firstMsg);
    handleMAVLinkTelemetry(1000);
    resetSerialBuffers();

    mavlink_message_t secondMsg;
    mavlink_msg_mission_item_int_pack(
        42, 200, &secondMsg,
        1, testTargetComponent, 1,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 1,
        0, 0, 0, 0,
        375001000, -1222501000, 45.6f,
        MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&secondMsg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_ACK, &ackMsg));

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);
    EXPECT_EQ(ack.type, MAV_MISSION_ACCEPTED);
    EXPECT_EQ(setWaypointCalls, 2);
    EXPECT_EQ(waypointCount, 2);
    EXPECT_EQ(waypointStore[0].lat, 375000000);
    EXPECT_EQ(waypointStore[0].lon, -1222500000);
    EXPECT_EQ(waypointStore[0].alt, 12340);
    EXPECT_EQ(waypointStore[0].p3, NAV_WP_ALTMODE);
    EXPECT_EQ(waypointStore[1].lat, 375001000);
    EXPECT_EQ(waypointStore[1].lon, -1222501000);
    EXPECT_EQ(waypointStore[1].alt, 4560);
}

TEST(MavlinkTelemetryTest, MissionDownloadServesValidOutOfOrderRequests)
{
    initMavlinkTestState();

    waypointCount = 2;
    waypointStore[0].action = NAV_WP_ACTION_WAYPOINT;
    waypointStore[0].lat = 375000000;
    waypointStore[0].lon = -1222500000;
    waypointStore[0].alt = 1234;
    waypointStore[1].action = NAV_WP_ACTION_LAND;
    waypointStore[1].lat = 375001000;
    waypointStore[1].lon = -1222501000;
    waypointStore[1].alt = 0;
    waypointStore[1].flag = NAV_WP_FLAG_LAST;

    mavlink_message_t listMsg;
    mavlink_msg_mission_request_list_pack(
        42, 200, &listMsg,
        1, testTargetComponent, MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&listMsg);
    handleMAVLinkTelemetry(1000);
    resetSerialBuffers();

    mavlink_message_t requestMsg;
    mavlink_msg_mission_request_int_pack(
        42, 200, &requestMsg,
        1, testTargetComponent, 1, MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&requestMsg);
    handleMavlinkUntilRxEmpty(1000);

    mavlink_message_t itemMsg;
    ASSERT_TRUE(popTxMessage(&itemMsg));
    ASSERT_EQ(itemMsg.msgid, MAVLINK_MSG_ID_MISSION_ITEM_INT);

    mavlink_mission_item_int_t item;
    mavlink_msg_mission_item_int_decode(&itemMsg, &item);
    EXPECT_EQ(item.seq, 1);
    EXPECT_EQ(item.command, MAV_CMD_NAV_LAND);

    resetSerialBuffers();
    mavlink_msg_mission_request_int_pack(
        42, 200, &requestMsg,
        1, testTargetComponent, 0, MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&requestMsg);
    handleMavlinkUntilRxEmpty(1000);

    ASSERT_TRUE(popTxMessage(&itemMsg));
    ASSERT_EQ(itemMsg.msgid, MAVLINK_MSG_ID_MISSION_ITEM_INT);
    mavlink_msg_mission_item_int_decode(&itemMsg, &item);
    EXPECT_EQ(item.seq, 0);
    EXPECT_EQ(item.command, MAV_CMD_NAV_WAYPOINT);
}

TEST(MavlinkTelemetryTest, MissionCurrentReportsLoadedMission)
{
    initMavlinkTestState();
    waypointCount = 2;

    handleMAVLinkTelemetry(1100000);

    mavlink_message_t currentMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_CURRENT, &currentMsg));

    mavlink_mission_current_t current;
    mavlink_msg_mission_current_decode(&currentMsg, &current);
    EXPECT_EQ(current.seq, 0);
    EXPECT_EQ(current.total, 2);
    EXPECT_EQ(current.mission_state, MISSION_STATE_NOT_STARTED);
    EXPECT_EQ(current.mission_mode, 2);
}

TEST(MavlinkTelemetryTest, MissionCurrentCompletionOutranksWpModeAndClearsOnReengage)
{
    initMavlinkTestState();
    waypointCount = 2;
    flightModeFlags = NAV_WP_MODE;

    handleMAVLinkTelemetry(1100000);

    mavlink_message_t currentMsg;
    mavlink_mission_current_t current;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_CURRENT, &currentMsg));
    mavlink_msg_mission_current_decode(&currentMsg, &current);
    EXPECT_EQ(current.mission_state, MISSION_STATE_ACTIVE);

    // Final item reached; the FSM parks in WAYPOINT_FINISHED which still maps
    // to NAV_WP_MODE - the landed vehicle must report COMPLETE, not ACTIVE.
    posControl.wpReachedSeq = 1;
    posControl.wpReachedNotificationPending = true;
    resetSerialBuffers();
    handleMAVLinkTelemetry(2100000);
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_CURRENT, &currentMsg));
    mavlink_msg_mission_current_decode(&currentMsg, &current);
    EXPECT_EQ(current.mission_state, MISSION_STATE_COMPLETE);

    // Leaving WP mode keeps COMPLETE.
    flightModeFlags = 0;
    resetSerialBuffers();
    handleMAVLinkTelemetry(3100000);
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_CURRENT, &currentMsg));
    mavlink_msg_mission_current_decode(&currentMsg, &current);
    EXPECT_EQ(current.mission_state, MISSION_STATE_COMPLETE);

    // Re-engaging WP mode is a new run: stale COMPLETE must clear.
    flightModeFlags = NAV_WP_MODE;
    resetSerialBuffers();
    handleMAVLinkTelemetry(4100000);
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_CURRENT, &currentMsg));
    mavlink_msg_mission_current_decode(&currentMsg, &current);
    EXPECT_EQ(current.mission_state, MISSION_STATE_ACTIVE);
}

static int countTxMessagesById(uint32_t msgid)
{
    int count = 0;
    for (const mavlink_message_t &msg : parseTxMessages()) {
        if (msg.msgid == msgid) {
            count++;
        }
    }
    return count;
}

static void sendCommandLong(uint16_t command, float param1, float param2)
{
    mavlink_message_t msg;
    mavlink_msg_command_long_pack(
        42, 200, &msg,
        1, testTargetComponent,
        command,
        0,
        param1, param2, 0, 0, 0, 0, 0);
    pushRxMessage(&msg);
}

TEST(MavlinkTelemetryTest, SetMessageIntervalControlsMissionCurrent)
{
    initMavlinkTestState();
    waypointCount = 2;

    sendCommandLong(MAV_CMD_GET_MESSAGE_INTERVAL, (float)MAVLINK_MSG_ID_MISSION_CURRENT, 0);
    handleMAVLinkTelemetry(1000);
    mavlink_message_t intervalMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MESSAGE_INTERVAL, &intervalMsg));
    mavlink_message_interval_t interval;
    mavlink_msg_message_interval_decode(&intervalMsg, &interval);
    EXPECT_EQ(interval.message_id, MAVLINK_MSG_ID_MISSION_CURRENT);
    EXPECT_EQ(interval.interval_us, 1000000);

    resetSerialBuffers();
    sendCommandLong(MAV_CMD_SET_MESSAGE_INTERVAL, (float)MAVLINK_MSG_ID_MISSION_CURRENT, 200000.0f);
    handleMAVLinkTelemetry(2000);
    mavlink_message_t ackMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_COMMAND_ACK, &ackMsg));
    EXPECT_EQ(mavlink_msg_command_ack_get_result(&ackMsg), MAV_RESULT_ACCEPTED);

    resetSerialBuffers();
    for (timeUs_t t = 100000; t <= 1100000; t += 10000) {
        handleMAVLinkTelemetry(t);
    }
    EXPECT_GE(countTxMessagesById(MAVLINK_MSG_ID_MISSION_CURRENT), 4);

    sendCommandLong(MAV_CMD_SET_MESSAGE_INTERVAL, (float)MAVLINK_MSG_ID_MISSION_CURRENT, -1.0f);
    handleMAVLinkTelemetry(1110000);
    resetSerialBuffers();
    for (timeUs_t t = 1200000; t <= 4200000; t += 10000) {
        handleMAVLinkTelemetry(t);
    }
    EXPECT_EQ(countTxMessagesById(MAVLINK_MSG_ID_MISSION_CURRENT), 0);
}

TEST(MavlinkTelemetryTest, MissionCurrentDefaultIgnoresDataStreamRates)
{
    initMavlinkTestState();

    const uint8_t streams[] = { MAV_DATA_STREAM_HEARTBEAT, MAV_DATA_STREAM_ALL };
    for (size_t i = 0; i < ARRAYLEN(streams); i++) {
        mavlink_message_t streamMsg;
        mavlink_msg_request_data_stream_pack(
            42, 200, &streamMsg,
            1, testTargetComponent,
            streams[i], 5, 1);
        pushRxMessage(&streamMsg);
        handleMAVLinkTelemetry(1000);

        resetSerialBuffers();
        sendCommandLong(MAV_CMD_GET_MESSAGE_INTERVAL, (float)MAVLINK_MSG_ID_MISSION_CURRENT, 0);
        handleMAVLinkTelemetry(2000);

        mavlink_message_t intervalMsg;
        ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MESSAGE_INTERVAL, &intervalMsg));
        mavlink_message_interval_t interval;
        mavlink_msg_message_interval_decode(&intervalMsg, &interval);
        EXPECT_EQ(interval.interval_us, 1000000);
    }
}

TEST(MavlinkTelemetryTest, HighLatencyPortDoesNotSendMissionCurrent)
{
    initMavlinkTestState();
    waypointCount = 2;

    sendCommandLong(MAV_CMD_CONTROL_HIGH_LATENCY, 1.0f, 0);
    handleMAVLinkTelemetry(1000);

    resetSerialBuffers();
    for (timeUs_t t = 100000; t <= 6100000; t += 10000) {
        handleMAVLinkTelemetry(t);
    }
    EXPECT_GT(countTxMessagesById(MAVLINK_MSG_ID_HIGH_LATENCY2), 0);
    EXPECT_EQ(countTxMessagesById(MAVLINK_MSG_ID_MISSION_CURRENT), 0);
}

TEST(MavlinkTelemetryTest, MissionItemReachedSurvivesPortlessCycle)
{
    initMavlinkTestState();
    waypointCount = 2;
    posControl.wpReachedSeq = 1;
    posControl.wpReachedNotificationPending = true;

    // No active port: the latch must not be consumed and discarded (a shared
    // port closing on disarm right after landing would otherwise eat the
    // final item's notification).
    mavlinkRuntimeFreePorts();
    handleMAVLinkTelemetry(1000);
    EXPECT_TRUE(posControl.wpReachedNotificationPending);

    checkMAVLinkTelemetryState();
    resetSerialBuffers();
    handleMAVLinkTelemetry(2000);

    mavlink_message_t reachedMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_ITEM_REACHED, &reachedMsg));

    mavlink_mission_item_reached_t reached;
    mavlink_msg_mission_item_reached_decode(&reachedMsg, &reached);
    EXPECT_EQ(reached.seq, 1);
}

TEST(MavlinkTelemetryTest, MissionClearAllDeniedForNonOwningSender)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_mission_count_pack(
        42, 200, &msg,
        1, testTargetComponent, 2, MAV_MISSION_TYPE_MISSION, 0);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);

    mavlink_message_t reqMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_REQUEST_INT, &reqMsg));
    resetSerialBuffers();

    // A different GCS may not cancel another partner's transfer.
    mavlink_msg_mission_clear_all_pack(
        43, 200, &msg,
        1, testTargetComponent, MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(2000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_MISSION_ACK);

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);
    EXPECT_EQ(ack.type, MAV_MISSION_DENIED);
    EXPECT_EQ(resetWaypointCalls, 0);

    // The owning sender's transfer is still alive: item 0 is accepted and
    // item 1 requested.
    resetSerialBuffers();
    mavlink_msg_mission_item_int_pack(
        42, 200, &msg,
        1, testTargetComponent, 0,
        MAV_FRAME_GLOBAL_RELATIVE_ALT_INT,
        MAV_CMD_NAV_WAYPOINT, 0, 1,
        0, 0, 0, 0,
        375000000, -1222500000, 12.3f,
        MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(3000);

    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_MISSION_REQUEST_INT, &reqMsg));
    mavlink_mission_request_int_t req;
    mavlink_msg_mission_request_int_decode(&reqMsg, &req);
    EXPECT_EQ(req.seq, 1);
}

TEST(MavlinkTelemetryTest, MissionClearAllFromOwnerCancelsOwnTransfer)
{
    initMavlinkTestState();

    mavlink_message_t msg;
    mavlink_msg_mission_count_pack(
        42, 200, &msg,
        1, testTargetComponent, 2, MAV_MISSION_TYPE_MISSION, 0);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(1000);
    resetSerialBuffers();

    mavlink_msg_mission_clear_all_pack(
        42, 200, &msg,
        1, testTargetComponent, MAV_MISSION_TYPE_MISSION);
    pushRxMessage(&msg);
    handleMAVLinkTelemetry(2000);

    mavlink_message_t ackMsg;
    ASSERT_TRUE(popTxMessage(&ackMsg));
    ASSERT_EQ(ackMsg.msgid, MAVLINK_MSG_ID_MISSION_ACK);

    mavlink_mission_ack_t ack;
    mavlink_msg_mission_ack_decode(&ackMsg, &ack);
    EXPECT_EQ(ack.type, MAV_MISSION_ACCEPTED);
    EXPECT_EQ(resetWaypointCalls, 1);
}

TEST(MavlinkTelemetryTest, ArmingDisableChangeSendsStatusTextOnce)
{
    initMavlinkTestState();
    ENABLE_ARMING_FLAG(ARMING_DISABLED_THROTTLE);

    handleMAVLinkTelemetry(1000);

    mavlink_message_t statusMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_STATUSTEXT, &statusMsg));

    mavlink_statustext_t status;
    mavlink_msg_statustext_decode(&statusMsg, &status);
    EXPECT_NE(strstr(status.text, "THR"), nullptr);

    resetSerialBuffers();
    handleMAVLinkTelemetry(2000);
    EXPECT_FALSE(findTxMessageById(MAVLINK_MSG_ID_STATUSTEXT, &statusMsg));
}

TEST(MavlinkTelemetryTest, ArmingDisableStatusWaitsForAnActivePort)
{
    initMavlinkTestState();
    ENABLE_ARMING_FLAG(ARMING_DISABLED_THROTTLE);

    mavlinkRuntimeFreePorts();
    mavlinkSendArmingStatusText();
    checkMAVLinkTelemetryState();
    mavlinkSendArmingStatusText();

    mavlink_message_t statusMsg;
    EXPECT_TRUE(findTxMessageById(MAVLINK_MSG_ID_STATUSTEXT, &statusMsg));
}

TEST(MavlinkTelemetryTest, GpsRawReportsNativeAccuracyExtensions)
{
    initMavlinkTestState();
    testSensorsMask = SENSOR_GPS;
    gpsSol.fixType = GPS_FIX_3D;
    gpsSol.flags.validEPE = true;
    gpsSol.flags.validEllipsoidAltitude = true;
    gpsSol.flags.validSpeedAccuracy = true;
    gpsSol.flags.validHeadingAccuracy = true;
    gpsSol.eph = 123;
    gpsSol.epv = 456;
    gpsSol.ellipsoidAltitude = 12345;
    gpsSol.speedAccuracy = 789;
    gpsSol.headingAccuracy = 321;

    mavlinkSendPosition(1000);

    mavlink_message_t rawMsg;
    ASSERT_TRUE(findTxMessageById(MAVLINK_MSG_ID_GPS_RAW_INT, &rawMsg));

    mavlink_gps_raw_int_t raw;
    mavlink_msg_gps_raw_int_decode(&rawMsg, &raw);
    EXPECT_EQ(raw.alt_ellipsoid, 123450);
    EXPECT_EQ(raw.h_acc, 1230U);
    EXPECT_EQ(raw.v_acc, 4560U);
    EXPECT_EQ(raw.vel_acc, 789U);
    EXPECT_EQ(raw.hdg_acc, 321U);
}

static void queueSerialRequests(int count)
{
    const std::vector<uint8_t> request = makeMspV1Request(testSimpleMspCommand);
    for (int i = 0; i < count; i++) {
        memcpy(&serialRxBuffer[serialRxLen], request.data(), request.size());
        serialRxLen += request.size();
    }
}

TEST(MspSerialTest, OneCommandPerRunOutsideHitl)
{
    initMavlinkTestState();
    queueSerialRequests(3);
    mspPort_t port;
    resetMspPort(&port, &testSerialPort);

    mspSerialProcessOnePort(&port, MSP_SKIP_NON_MSP_DATA, mspFcProcessCommand);

    EXPECT_EQ(mspCommandCallCount, 1);
}

TEST(MspSerialTest, HitlRunsQueuedCommandsUpToTheCap)
{
    initMavlinkTestState();
    queueSerialRequests(6);
    ENABLE_ARMING_FLAG(SIMULATOR_MODE_HITL);
    mspPort_t port;
    resetMspPort(&port, &testSerialPort);

    mspSerialProcessOnePort(&port, MSP_SKIP_NON_MSP_DATA, mspFcProcessCommand);
    EXPECT_EQ(mspCommandCallCount, 4);

    mspSerialProcessOnePort(&port, MSP_SKIP_NON_MSP_DATA, mspFcProcessCommand);
    EXPECT_EQ(mspCommandCallCount, 6);
    EXPECT_EQ(serialRxPos, serialRxLen);
}

TEST(MspSerialTest, HitlTakesOneCommandWhileTheTransmitBufferIsBusy)
{
    initMavlinkTestState();
    queueSerialRequests(3);
    ENABLE_ARMING_FLAG(SIMULATOR_MODE_HITL);
    testTxBufferEmpty = false;   // a UART still sending the previous reply
    mspPort_t port;
    resetMspPort(&port, &testSerialPort);

    mspSerialProcessOnePort(&port, MSP_SKIP_NON_MSP_DATA, mspFcProcessCommand);

    EXPECT_EQ(mspCommandCallCount, 1);
}

TEST(MspSerialTest, HitlEndsTheRunAfterASlowReply)
{
    initMavlinkTestState();
    queueSerialRequests(3);
    ENABLE_ARMING_FLAG(SIMULATOR_MODE_HITL);
    testMicrosPerCommand = 50000;   // a USB host that stopped reading: the write waits out its timeout
    mspPort_t port;
    resetMspPort(&port, &testSerialPort);

    mspSerialProcessOnePort(&port, MSP_SKIP_NON_MSP_DATA, mspFcProcessCommand);

    EXPECT_EQ(mspCommandCallCount, 1);
}

extern "C" {

int32_t debug[DEBUG32_VALUE_COUNT];

uint32_t armingFlags;
uint32_t stateFlags;
uint32_t flightModeFlags;
bool cliMode;
const char *armingDisableFlagNames[] = {
    "GEOZONE", "FS", "ANGLE", "CAL", "OVRLD", "NAV", "COMPASS",
    "ACC", "ARMSW", "HWFAIL", "BOXFS", "PLACEHOLDER", "RX",
    "THR", "CLI", "CMS", "OSD", "ROLL/PITCH", "AUTOTRIM", "OOM",
    "SETTINGFAIL", "PWMOUT", "NOPREARM", "DSHOTBEEPER", "LANDED"
};

attitudeEulerAngles_t attitude;
gyro_t gyro;
gpsSolutionData_t gpsSol;
gpsLocation_t GPS_home;
navSystemStatus_t NAV_Status;
navigationPosControl_t posControl;
rxRuntimeConfig_t rxRuntimeConfig;
rxLinkStatistics_t rxLinkStatistics;
uint16_t averageSystemLoadPercent;

timeUs_t micros(void)
{
    return fakeMicros;
}

uint32_t millis(void)
{
    return fakeMillis;
}

bool rtcGet(rtcTime_t *t)
{
    UNUSED(t);
    return false;
}

serialPortConfig_t *findSerialPortConfig(serialPortFunction_e function)
{
    UNUSED(function);
    testPortConfig.functionMask = FUNCTION_TELEMETRY_MAVLINK;
    testPortConfig.identifier = SERIAL_PORT_USART1;
    testPortConfig.telemetry_baudrateIndex = BAUD_115200;
    testPortConfig2.functionMask = FUNCTION_TELEMETRY_MAVLINK;
    testPortConfig2.identifier = SERIAL_PORT_USART2;
    testPortConfig2.telemetry_baudrateIndex = BAUD_115200;
    testSecondPortServed = false;
    return &testPortConfig;
}

serialPortConfig_t *findNextSerialPortConfig(serialPortFunction_e function)
{
    UNUSED(function);
    if (!testSecondPortEnabled || testSecondPortServed) {
        return NULL;
    }
    testSecondPortServed = true;
    return &testPortConfig2;
}

// No mixer-profile switching is configured in these tests, so nothing here is a VTOL and
// the platform is whatever the fixture set on mixer profile 0.
bool platformTypeConfigured(flyingPlatformType_e platformType)
{
    UNUSED(platformType);
    return false;
}

portSharing_e determinePortSharing(const serialPortConfig_t *portConfig, serialPortFunction_e function)
{
    UNUSED(portConfig);
    UNUSED(function);
    return PORTSHARING_NOT_SHARED;
}

serialPort_t *openSerialPort(serialPortIdentifier_e identifier, serialPortFunction_e function,
                             serialReceiveCallbackPtr rxCallback, void *rxCallbackData,
                             uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    UNUSED(function);
    UNUSED(rxCallback);
    UNUSED(rxCallbackData);
    UNUSED(baudRate);
    UNUSED(mode);
    UNUSED(options);
    return identifier == testPortConfig2.identifier ? &testSerialPort2 : &testSerialPort;
}

void closeSerialPort(serialPort_t *serialPort)
{
    UNUSED(serialPort);
}

uint32_t serialRxBytesWaiting(const serialPort_t *instance)
{
    if (instance == &testSerialPort2) {
        return (uint32_t)(serialRxLen2 - serialRxPos2);
    }
    return (uint32_t)(serialRxLen - serialRxPos);
}

uint32_t serialTxBytesFree(const serialPort_t *instance)
{
    if (instance == &testSerialPort2) {
        return 1024;
    }
    return serialTxBudget < 0 ? 1024 : (uint32_t)serialTxBudget;
}

static void consumeSerialTxBudget(int count)
{
    if (serialTxBudget < 0) {
        return;
    }
    if (count > serialTxBudget) {
        serialTxOverrun = true;
        serialTxBudget = 0;
        return;
    }
    serialTxBudget -= count;
}

uint8_t serialRead(serialPort_t *instance)
{
    if (instance == &testSerialPort2) {
        return serialRxBuffer2[serialRxPos2++];
    }
    return serialRxBuffer[serialRxPos++];
}

void serialWrite(serialPort_t *instance, uint8_t ch)
{
    if (instance == &testSerialPort2) {
        serialTxBuffer2[serialTxLen2++] = ch;
        return;
    }
    consumeSerialTxBudget(1);
    serialTxBuffer[serialTxLen++] = ch;
}

void serialWriteBuf(serialPort_t *instance, const uint8_t *data, int count)
{
    if (instance == &testSerialPort2) {
        memcpy(&serialTxBuffer2[serialTxLen2], data, (size_t)count);
        serialTxLen2 += (size_t)count;
        return;
    }
    consumeSerialTxBudget(count);
    memcpy(&serialTxBuffer[serialTxLen], data, (size_t)count);
    serialTxLen += (size_t)count;
}

void serialBeginWrite(serialPort_t *instance)
{
    UNUSED(instance);
}

void serialEndWrite(serialPort_t *instance)
{
    UNUSED(instance);
}

void serialSetMode(serialPort_t *instance, portMode_t mode)
{
    UNUSED(instance);
    UNUSED(mode);
}

bool telemetryDetermineEnabledState(portSharing_e portSharing)
{
    UNUSED(portSharing);
    return true;
}

bool serialIsConnected(const serialPort_t *instance)
{
    UNUSED(instance);
    return true;
}

bool isSerialTransmitBufferEmpty(const serialPort_t *instance)
{
    UNUSED(instance);
    return testTxBufferEmpty;
}

void waitForSerialPortToFinishTransmitting(serialPort_t *serialPort)
{
    if (serialTxBudget >= 0) {
        serialTxBudget = testUartTxBufferFree;
    }
    waitForSerialPortToFinishTransmittingCalls++;
    lastPostProcessPort = serialPort;
}

void cliEnter(serialPort_t *serialPort)
{
    UNUSED(serialPort);
}

bool sensors(uint32_t mask)
{
    return (testSensorsMask & mask) != 0;
}

bool isAmperageConfigured(void)
{
    return false;
}

bool isBlackboxDeviceFull(void)
{
    return false;
}

bool feature(uint32_t mask)
{
    return (testFeatureMask & mask) != 0;
}

int16_t getAmperage(void)
{
    return 0;
}

int32_t getMAhDrawn(void)
{
    return 0;
}

int32_t getMWhDrawn(void)
{
    return 0;
}

uint8_t getBatteryCellCount(void)
{
    return testBatteryCellCount;
}

batteryState_e getBatteryState(void)
{
    return testBatteryState;
}

bool isEstimatedWindSpeedValid(void)
{
    return false;
}

float getEstimatedHorizontalWindSpeed(uint16_t *angle)
{
    if (angle) {
        *angle = 0;
    }
    return 0;
}

uint16_t getBatteryAverageCellVoltage(void)
{
    return testBatteryAverageCellVoltage;
}

uint16_t getBatteryVoltage(void)
{
    return testBatteryVoltage;
}

int16_t getThrottlePercent(bool scaled)
{
    UNUSED(scaled);
    return 0;
}

bool osdUsingScaledThrottle(void)
{
    return false;
}

float getEstimatedActualPosition(int axis)
{
    return estimatedPosition[axis];
}

float getEstimatedActualVelocity(int axis)
{
    return estimatedVelocity[axis];
}

float getAirspeedEstimate(void)
{
    return 0.0f;
}

bool pitotIsHealthy(void)
{
    return false;
}

bool rxIsReceivingSignal(void)
{
    return false;
}

bool rxAreFlightChannelsValid(void)
{
    return false;
}

uint16_t getRSSI(void)
{
    return 0;
}

int16_t rxGetChannelValue(unsigned channel)
{
    UNUSED(channel);
    return 1500;
}

hardwareSensorStatus_e getHwGyroStatus(void) { return HW_SENSOR_NONE; }
hardwareSensorStatus_e getHwAccelerometerStatus(void) { return HW_SENSOR_NONE; }
hardwareSensorStatus_e getHwCompassStatus(void) { return HW_SENSOR_NONE; }
hardwareSensorStatus_e getHwBarometerStatus(void) { return HW_SENSOR_NONE; }
hardwareSensorStatus_e getHwGPSStatus(void) { return HW_SENSOR_NONE; }
hardwareSensorStatus_e getHwRangefinderStatus(void) { return HW_SENSOR_NONE; }
hardwareSensorStatus_e getHwPitotmeterStatus(void) { return HW_SENSOR_NONE; }
hardwareSensorStatus_e getHwOpticalFlowStatus(void) { return HW_SENSOR_NONE; }

bool getBaroTemperature(int16_t *temperature)
{
    *temperature = 0;
    return false;
}

bool getIMUTemperature(int16_t *temperature)
{
    *temperature = 0;
    return false;
}

bool areSensorsCalibrating(void)
{
    return false;
}

bool failsafeIsActive(void)
{
    return false;
}

failsafePhase_e failsafePhase(void)
{
    return FAILSAFE_IDLE;
}

int isGCSValid(void)
{
    return gcsValid;
}

bool fcSetArmState(bool arm)
{
    setArmStateCalls++;
    requestedArmState = arm;
    return setArmStateResult;
}

void activateForcedRTH(void)
{
    activateRthCalls++;
}

bool activateRTHMode(void)
{
    activateRthCalls++;
    return forcedRthState != RTH_IDLE;
}

bool activatePositionHoldMode(void)
{
    activatePositionHoldCalls++;
    return activatePositionHoldResult;
}

void navigationSetLoiterRadiusOverride(uint32_t loiterRadiusCm)
{
    lastLoiterRadiusOverride = loiterRadiusCm;
}

uint32_t navigationGetLoiterRadiusOverride(void)
{
    return lastLoiterRadiusOverride;
}

uint32_t navigationGetLoiterRadius(void)
{
    return lastLoiterRadiusOverride;
}

rthState_e getStateOfForcedRTH(void)
{
    return forcedRthState;
}

bool activateForcedLanding(void)
{
    activateLandingCalls++;
    return activateLandingResult;
}

bool navCanSetHome(void)
{
    return canSetHome;
}

bool navigationSetAltitudeTargetWithDatum(geoAltitudeDatumFlag_e datumFlag, int32_t targetAltitudeCm)
{
    altitudeTargetSetCalls++;
    lastAltitudeTargetDatum = datumFlag;
    lastAltitudeTargetCm = targetAltitudeCm;
    return altitudeTargetSetResult;
}

bool navigationConsumeWaypointReached(uint16_t *seq)
{
    if (!posControl.wpReachedNotificationPending) {
        return false;
    }

    *seq = posControl.wpReachedSeq;
    posControl.wpReachedNotificationPending = false;
    return true;
}

navigationFSMStateFlags_t navGetCurrentStateFlags(void)
{
    return testNavStateFlags;
}

void updateHeadingHoldTarget(int16_t heading)
{
    UNUSED(heading);
}

void setWaypoint(uint8_t wpNumber, const navWaypoint_t *wp)
{
    lastWaypointNumber = wpNumber;
    lastWaypoint = *wp;
    setWaypointCalls++;
    if (wpNumber > 0 && wpNumber <= ARRAYLEN(waypointStore)) {
        waypointStore[wpNumber - 1] = *wp;
        if (wpNumber > waypointCount) {
            waypointCount = wpNumber;
        }
    }
}

int getWaypointCount(void)
{
    return waypointCount;
}

uint8_t getActiveWpNumber(void)
{
    return NAV_Status.activeWpNumber;
}

void getWaypoint(uint8_t wpNumber, navWaypoint_t *wp)
{
    if (wpNumber == 0 || wpNumber > ARRAYLEN(waypointStore)) {
        memset(wp, 0, sizeof(*wp));
        return;
    }
    *wp = waypointStore[wpNumber - 1];
}

bool isWaypointListValid(void)
{
    return true;
}

bool saveNonVolatileWaypointList(void)
{
    saveWaypointCalls++;
    return saveWaypointResult;
}

void resetWaypointList(void)
{
    resetWaypointCalls++;
    waypointCount = 0;
    memset(waypointStore, 0, sizeof(waypointStore));
}

flightModeForTelemetry_e getFlightModeForTelemetry(void)
{
    return testFlightMode;
}

bool isModeActivationConditionPresent(boxId_e modeId)
{
    return testModeActivationConditions[modeId];
}

textAttributes_t osdGetSystemMessage(char *message, size_t length, bool remove)
{
    UNUSED(remove);
    strncpy(message, testOsdSystemMessage, length - 1);
    message[length - 1] = '\0';
    return testOsdSystemMessageAttributes;
}

void mavlinkRxHandleMessage(const mavlink_rc_channels_override_t *msg)
{
    UNUSED(msg);
    mavlinkRxHandleCalls++;
}

static void testMspRebootPostProcess(serialPort_t *serialPort)
{
    mspRebootPostProcessCount++;
    lastPostProcessPort = serialPort;
}

mspResult_e mspFcProcessCommand(mspPacket_t *cmd, mspPacket_t *reply, mspPostProcessFnPtr *mspPostProcessFn)
{
    mspCommandCallCount++;
    fakeMicros += testMicrosPerCommand;
    reply->cmd = cmd->cmd;
    reply->flags = 0;
    reply->result = 0;

    switch (cmd->cmd) {
    case MSP_SET_PASSTHROUGH:
        mspPassthroughDispatchCount++;
        if (mspPostProcessFn) {
            *mspPostProcessFn = testMspRebootPostProcess;
        }
        return MSP_RESULT_ACK;
    case MSP_REBOOT:
        if (mspPostProcessFn) {
            *mspPostProcessFn = testMspRebootPostProcess;
        }
        return MSP_RESULT_ACK;
    case testLargeReplyMspCommand:
        for (uint16_t i = 0; i < testReplyPayloadLength; i++) {
            sbufWriteU8(&reply->buf, (uint8_t)i);
        }
        return MSP_RESULT_ACK;
    default:
        return MSP_RESULT_ACK;
    }
}

adsbVehicleValues_t* getVehicleForFill(void)
{
    return NULL;
}

void adsbNewVehicle(adsbVehicleValues_t *vehicle)
{
    UNUSED(vehicle);
}

bool adsbHeartbeat(void)
{
    return false;
}

uint8_t calculateBatteryPercentage(void)
{
    return testBatteryPercentage;
}

}
