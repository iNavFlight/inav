/*
 * This file is part of INAV Project.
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

#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>

#include "platform.h"

#include "build/build_config.h"
#include "build/debug.h"

#include "common/maths.h"
#include "common/crc.h"

#include "io/serial.h"
#include "io/servo_sbus.h"
#include "rx/sbus_channels.h"

#include "drivers/headtracker_common.h"
#include "io/headtracker_sbus.h"

#if defined(USE_SERVO_SBUS)

#define SERVO_SBUS_UART_BAUD            100000
#define SERVO_SBUS_OPTIONS              (SBUS_PORT_OPTIONS | SERIAL_INVERTED | SERIAL_UNIDIR)

static serialPort_t * servoSbusPort = NULL;
static sbusFrame_t sbusFrame;

bool sbusServoInitialize(void)
{
    serialPortConfig_t * portConfig;

    // Avoid double initialization
    if (servoSbusPort) {
        return true;
    }

    // A dedicated SBUS output port comes first. Without one, the servo frame
    // is sent on the TX of the SBUS head tracker UART, which sbusHeadTrackerInit()
    // opens RX+TX, so one link carries the head tracker input and the gimbal
    // output. That UART is opened after the servos are configured, so
    // fc_init.c calls this function again once it is open.
    portConfig = findSerialPortConfig(FUNCTION_SERVO_SERIAL);
    if (portConfig) {
        servoSbusPort = openSerialPort(portConfig->identifier, FUNCTION_SERVO_SERIAL, NULL, NULL, SERVO_SBUS_UART_BAUD, MODE_TX, SERVO_SBUS_OPTIONS);
    }
#if defined(USE_HEADTRACKER) && defined(USE_HEADTRACKER_SBUS)
    else if (headTrackerConfig()->devType == HEADTRACKER_SBUS && (portConfig = findSerialPortConfig(FUNCTION_SBUS_HEADTRACKER))) {
        const serialPortUsage_t *portUsage = findSerialPortUsageByIdentifier(portConfig->identifier);
        if (portUsage && portUsage->function == FUNCTION_SBUS_HEADTRACKER) {
            servoSbusPort = portUsage->serialPort;
        }
    }
#endif
    if (!servoSbusPort) {
        return false;
    }

    // SBUS V1 magical values
    sbusFrame.syncByte = 0x0F;
    sbusFrame.channels.flags = 0;
    sbusFrame.channels.chan0  = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan1  = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan2  = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan3  = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan4  = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan5  = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan6  = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan7  = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan8  = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan9  = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan10 = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan11 = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan12 = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan13 = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan14 = sbusEncodeChannelValue(1500);
    sbusFrame.channels.chan15 = sbusEncodeChannelValue(1500);
    sbusFrame.endByte = 0x00;

    return true;
}

void sbusServoUpdate(uint8_t index, uint16_t value)
{
    switch(index) {
        case 0: sbusFrame.channels.chan0 = sbusEncodeChannelValue(value); break;
        case 1: sbusFrame.channels.chan1 = sbusEncodeChannelValue(value); break;
        case 2: sbusFrame.channels.chan2 = sbusEncodeChannelValue(value); break;
        case 3: sbusFrame.channels.chan3 = sbusEncodeChannelValue(value); break;
        case 4: sbusFrame.channels.chan4 = sbusEncodeChannelValue(value); break;
        case 5: sbusFrame.channels.chan5 = sbusEncodeChannelValue(value); break;
        case 6: sbusFrame.channels.chan6 = sbusEncodeChannelValue(value); break;
        case 7: sbusFrame.channels.chan7 = sbusEncodeChannelValue(value); break;
        case 8: sbusFrame.channels.chan8 = sbusEncodeChannelValue(value); break;
        case 9: sbusFrame.channels.chan9 = sbusEncodeChannelValue(value); break;
        case 10: sbusFrame.channels.chan10 = sbusEncodeChannelValue(value); break;
        case 11: sbusFrame.channels.chan11 = sbusEncodeChannelValue(value); break;
        case 12: sbusFrame.channels.chan12 = sbusEncodeChannelValue(value); break;
        case 13: sbusFrame.channels.chan13 = sbusEncodeChannelValue(value); break;
        case 14: sbusFrame.channels.chan14 = sbusEncodeChannelValue(value); break;
        case 15: sbusFrame.channels.chan15 = sbusEncodeChannelValue(value); break;
        case 16: sbusFrame.channels.flags = value > PWM_RANGE_MIDDLE ? (sbusFrame.channels.flags | SBUS_FLAG_CHANNEL_DG1) : (sbusFrame.channels.flags & ~SBUS_FLAG_CHANNEL_DG1) ; break;
        case 17: sbusFrame.channels.flags = value > PWM_RANGE_MIDDLE ? (sbusFrame.channels.flags | SBUS_FLAG_CHANNEL_DG2) : (sbusFrame.channels.flags & ~SBUS_FLAG_CHANNEL_DG2) ; break;
        default:
            break;
    }
}

#if defined(USE_HEADTRACKER) && defined(USE_HEADTRACKER_SBUS)
// channel is 1-based, value is a raw SBUS value
static void sbusServoUpdateRawChannel(sbusFrame_t *frame, uint8_t channel, uint16_t value)
{
    const uint16_t rawValue = MIN(value, 2047);
    switch (channel) {
        case 1: frame->channels.chan0 = rawValue; break;
        case 2: frame->channels.chan1 = rawValue; break;
        case 3: frame->channels.chan2 = rawValue; break;
        case 4: frame->channels.chan3 = rawValue; break;
        case 5: frame->channels.chan4 = rawValue; break;
        case 6: frame->channels.chan5 = rawValue; break;
        case 7: frame->channels.chan6 = rawValue; break;
        case 8: frame->channels.chan7 = rawValue; break;
        case 9: frame->channels.chan8 = rawValue; break;
        case 10: frame->channels.chan9 = rawValue; break;
        case 11: frame->channels.chan10 = rawValue; break;
        case 12: frame->channels.chan11 = rawValue; break;
        case 13: frame->channels.chan12 = rawValue; break;
        case 14: frame->channels.chan13 = rawValue; break;
        case 15: frame->channels.chan14 = rawValue; break;
        case 16: frame->channels.chan15 = rawValue; break;
        default: break;
    }
}
#endif

void sbusServoSendUpdate(void)
{
    // Check if the port is initialized
    if (!servoSbusPort) {
        return;
    }

    // Skip update if previous one is not yet fully sent
    // This helps to avoid buffer overflow and evenyually the data corruption
    if (!isSerialTransmitBufferEmpty(servoSbusPort)) {
        return;
    }

#if defined(USE_HEADTRACKER) && defined(USE_HEADTRACKER_SBUS)
    // Head tracker channels replace the mixer servo values on the same
    // channels. They go in a copy, so the mixer frame is sent unchanged, with
    // 1500 us on unused channels, once the head tracker input stops.
    uint8_t channel[HEADTRACKER_SBUS_AXIS_COUNT];
    uint16_t value[HEADTRACKER_SBUS_AXIS_COUNT];
    if (sbusHeadTrackerGetOutput(channel, value)) {
        sbusFrame_t frame = sbusFrame;
        for (int i = 0; i < HEADTRACKER_SBUS_AXIS_COUNT; i++) {
            sbusServoUpdateRawChannel(&frame, channel[i], value[i]);
        }
        serialWriteBuf(servoSbusPort, (const uint8_t *)&frame, sizeof(frame));
        return;
    }
#endif

    serialWriteBuf(servoSbusPort, (const uint8_t *)&sbusFrame, sizeof(sbusFrame));
}

#endif
