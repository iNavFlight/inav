/*
 * This file is part of INAV.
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
 * along with INAV.  If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * Head tracking from DJI Goggles 3 / N3 through the O4 air unit. Two headtracker_type values:
 *   DJI_RC   reads three receiver channels (DJI RC FPV3, ELRS or any receiver).
 *   SBUS     reads a separate SBUS stream, such as the O4 air unit's SBUS output,
 *            on a hardware UART that the user assigns to serial function bit 30. RX only.
 *            Standard (inverted) SBUS needs a UART that can invert RX: built in
 *            on F7/H7, on F4/AT32 only with a board inverter on that UART.
 *            headtracker_sbus_mode sets the speed (STANDARD or FAST) and,
 *            with _INVERTED, works like serialrx_inverted: for a signal that
 *            is already non-inverted.
 * Yaw, pitch and roll become pan, tilt and roll in -2048..2047, read by the servo
 * mixer (INPUT_HEADTRACKER_*) and the serial gimbal like the other headtrackers.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#ifdef USE_HEADTRACKER

#include "build/debug.h"
#include "common/maths.h"
#include "common/utils.h"
#include "config/parameter_group_ids.h"
#include "drivers/headtracker_common.h"
#include "drivers/io.h"
#include "drivers/serial.h"
#if !defined(SITL_BUILD)
#include "drivers/serial_uart.h"
#endif
#include "drivers/time.h"
#include "fc/rc_modes.h"
#include "flight/failsafe.h"
#include "io/headtracker_dji.h"
#include "rx/rx.h"
#include "rx/sbus_channels.h"

#include "settings_generated.h"

PG_REGISTER_WITH_RESET_TEMPLATE(headTrackerChannelConfig_t, headTrackerChannelConfig, PG_HEADTRACKER_CHANNEL_CONFIG, 0);

PG_RESET_TEMPLATE(headTrackerChannelConfig_t, headTrackerChannelConfig,
    .pitch_channel = SETTING_HEADTRACKER_PITCH_CHANNEL_DEFAULT,
    .yaw_channel = SETTING_HEADTRACKER_YAW_CHANNEL_DEFAULT,
    .roll_channel = SETTING_HEADTRACKER_ROLL_CHANNEL_DEFAULT,
    .sbus_mode = SETTING_HEADTRACKER_SBUS_MODE_DEFAULT,
);

#define DJI_HT_CIRCLE       4096                    // one turn of the goggles' angle
#define DJI_HT_ANGLE_LIMIT  (DJI_HT_CIRCLE * 16)    // keeps the unwrapped angle far from overflow
#define DJI_HT_MAX_STEP     256                     // output change per new sample: full travel in about 0.3 s
#define DJI_SBUS_TIMEOUT_US 100000
#define DJI_SBUS_FLAGS      (SBUS_FRAME_SIZE - 2)   // flags byte, after the 22 channel bytes

typedef struct {
    int32_t angle;      // unwrapped measurement
    int32_t zero;       // recenter reference
    int16_t lastRaw;
    int16_t output;     // what the servos and the gimbal see
    uint8_t channel;    // the channel that angle and zero were measured on
    bool started;
    bool recentering;   // a recenter whose output has not had a new sample since
} djiAxis_t;

static djiAxis_t axes[3];                               // pan, tilt, roll
static headTrackerDevType_e djiType = HEADTRACKER_NONE; // set once the backend works
static bool djiValid;
static bool prevRecenter;
static bool recenterPending;                            // an edge seen while tracking was paused
static bool sampleNeeded = true;                        // after a pause the first goggles frame always counts

// SBUS receiver. The ISR fills frame and sets frameDone; the task copies it and clears frameDone.
typedef enum { DJI_SBUS_SYNC, DJI_SBUS_PAYLOAD, DJI_SBUS_WAIT_GAP } djiSbusState_e;
static struct {
    djiSbusState_e state;
    uint8_t position;
    uint8_t buffer[SBUS_FRAME_SIZE];
    timeUs_t lastByteUs;
    timeDelta_t gapUs;
    uint8_t frame[SBUS_FRAME_SIZE];
    timeUs_t frameUs;                   // receive time of frame
    volatile bool frameDone;
    volatile uint8_t failsafeFrames;    // counts every failsafe frame, even one the full mailbox drops
} sbusRx;
static uint8_t sbusFrame[SBUS_FRAME_SIZE];  // last frame taken by the task
static uint8_t sbusFailsafeFramesSeen;
static timeUs_t sbusFrameUs;
static bool sbusAlive;                      // a frame arrived and has not timed out since

static void djiSbusReceive(uint16_t c, void *data)
{
    UNUSED(data);
    const timeUs_t now = micros();
    // A quiet line ends any frame, as in rx/sbus.c.
    if (cmpTimeUs(now, sbusRx.lastByteUs) >= sbusRx.gapUs) {
        sbusRx.state = DJI_SBUS_SYNC;
    }
    sbusRx.lastByteUs = now;

    if (sbusRx.state == DJI_SBUS_SYNC && c == SBUS_FRAME_BEGIN_BYTE) {
        sbusRx.position = 0;
        sbusRx.state = DJI_SBUS_PAYLOAD;
    }
    if (sbusRx.state != DJI_SBUS_PAYLOAD) {
        return;
    }
    sbusRx.buffer[sbusRx.position++] = c;
    if (sbusRx.position == SBUS_FRAME_SIZE) {
        sbusRx.state = DJI_SBUS_WAIT_GAP;
        // End bytes accepted by rx/sbus.c: 0x00, 0x08 and 0x04/0x14/0x24/0x34.
        const uint8_t end = sbusRx.buffer[SBUS_FRAME_SIZE - 1];
        if (end == 0x00 || end == 0x08 || (end & 0xCF) == 0x04) {
            if (sbusRx.buffer[DJI_SBUS_FLAGS] & SBUS_FLAG_FAILSAFE_ACTIVE) {
                sbusRx.failsafeFrames++;
            }
            if (!sbusRx.frameDone) {
                memcpy(sbusRx.frame, sbusRx.buffer, SBUS_FRAME_SIZE);
                sbusRx.frameUs = now;
                sbusRx.frameDone = true;
            }
        }
    }
}

// SBUS channel 1..16: 11 bits each, little-endian, packed after the sync byte.
static uint16_t djiSbusChannel(const uint8_t *frame, uint8_t channel)
{
    const unsigned bit = (channel - 1) * 11;
    const uint8_t *p = &frame[1 + bit / 8];
    return ((p[0] | p[1] << 8 | p[2] << 16) >> (bit % 8)) & 0x7FF;
}

// Head angle of a pulse. A pulse outside 1000..2000 us is not a new turn.
static int16_t djiAngle(int us)
{
    return constrain(scaleRange(us, PWM_RANGE_MIN, PWM_RANGE_MAX, HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX),
                     HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX);
}

static int16_t djiSbusAngle(const uint8_t *frame, uint8_t channel)
{
    return djiAngle(sbusDecodeChannelValue(djiSbusChannel(frame, channel), false));
}

// Age from reception. A negative age is a wrapped clock, never fresh.
static bool djiSbusAgeOk(timeUs_t now)
{
    const timeDelta_t age = cmpTimeUs(now, sbusFrameUs);
    return age >= 0 && age <= DJI_SBUS_TIMEOUT_US;
}

// Takes a new frame from the ISR. Sets newSample when it carries new angles: a frame
// flagged signal loss repeats old data and counts only if a tracked angle changed.
// Returns true when it ends a gap longer than the timeout, or a failsafe frame came
// since the last call, so the output restarts from neutral even if the task missed it.
static bool djiSbusTakeFrame(const uint8_t channel[3], bool *newSample)
{
    const uint8_t failsafeFrames = sbusRx.failsafeFrames;
    const bool failsafeSince = failsafeFrames != sbusFailsafeFramesSeen;
    bool restart = failsafeSince;
    sbusFailsafeFramesSeen = failsafeFrames;
    if (sbusRx.frameDone) {
        restart = restart || !sbusAlive || !djiSbusAgeOk(sbusRx.frameUs);
        *newSample = sampleNeeded || !(sbusRx.frame[DJI_SBUS_FLAGS] & SBUS_FLAG_SIGNAL_LOSS);
        for (int i = 0; i < 3; i++) {
            if (channel[i] >= 1 && channel[i] <= 16
                && djiSbusAngle(sbusRx.frame, channel[i]) != djiSbusAngle(sbusFrame, channel[i])) {
                *newSample = true;
            }
        }
        memcpy(sbusFrame, sbusRx.frame, SBUS_FRAME_SIZE);
        sbusFrameUs = sbusRx.frameUs;
        sbusRx.frameDone = false;
        sbusAlive = true;
    }
    // Read the clock after the mailbox. Once stale, or after a failsafe frame (the mailbox
    // may hold a frame from before it), only a newer frame revives the link.
    sbusAlive = sbusAlive && !failsafeSince && djiSbusAgeOk(micros());
    return restart;
}

static bool djiLinkOk(void)
{
    if (djiType == HEADTRACKER_SBUS) {
        return sbusAlive && djiSbusAgeOk(micros()) && !(sbusFrame[DJI_SBUS_FLAGS] & SBUS_FLAG_FAILSAFE_ACTIVE);
    }
    // rxIsReceivingSignal() drops at once on RX loss; failsafe starts only after its delay.
    return rxIsReceivingSignal() && rxAreFlightChannelsValid() && !failsafeIsActive();
}

static void djiTrackAxis(djiAxis_t *a, int16_t raw, bool setZero, bool newSample)
{
    if (a->started) {
        // 1000 and 2000 us are the same head angle: take the shortest way round.
        // On an ordinary RC channel a full-range jump becomes a 1-count step.
        int32_t step = raw - a->lastRaw;
        if (step > DJI_HT_CIRCLE / 2) {
            step -= DJI_HT_CIRCLE;
        } else if (step < -DJI_HT_CIRCLE / 2) {
            step += DJI_HT_CIRCLE;
        }
        a->angle = constrain(a->angle + step, -DJI_HT_ANGLE_LIMIT, DJI_HT_ANGLE_LIMIT);
    } else {
        // Output is left as it is: neutral after an off axis or at boot, or where a
        // remapped axis was, so the step limit below carries it to the new pose.
        a->angle = raw;
        a->zero = 0;
        a->started = true;
    }
    a->lastRaw = raw;
    if (setZero) {
        a->zero = a->angle;     // the measured angle, so nothing drifts afterwards
    }
    // The output moves at most DJI_HT_MAX_STEP per new sample. A held sample moves it
    // only to finish a recenter: the held angle is then the zero, so the target is 0.
    a->recentering = (a->recentering || setZero) && !newSample;
    const int32_t maxStep = newSample || a->recentering ? DJI_HT_MAX_STEP : 0;
    const int32_t target = constrain(a->angle - a->zero, HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX);
    a->output += constrain(target - a->output, -maxStep, maxStep);
}

static void djiProcess(headTrackerDevice_t *dev, timeUs_t now)
{
    UNUSED(now);
    const headTrackerConfig_t *cfg = headTrackerConfig();
    const headTrackerChannelConfig_t *dji = headTrackerChannelConfig();
    const bool sbus = djiType == HEADTRACKER_SBUS;
    const uint8_t channel[3] = { dji->yaw_channel, dji->pitch_channel, dji->roll_channel };
    // A channel above what the active source carries turns that axis off (below).
    const uint8_t channelCount = sbus ? 16 : MIN(rxRuntimeConfig.channelCount, MAX_SUPPORTED_RC_CHANNEL_COUNT);

    // DJI_RC: the receiver holds its last value between frames; every task tick is a sample.
    bool newSample = !sbus;
    const bool restart = sbus && djiSbusTakeFrame(channel, &newSample);
    djiValid = cfg->devType == djiType && !restart && djiLinkOk();
    sampleNeeded = !djiValid || (sampleNeeded && !newSample);

    // Any edge of HEADTRACKER RECENTER stores the current angle as zero. An edge
    // while tracking is paused, even a quick tap, is kept and applied on resume,
    // but not one made while another headtracker_type is selected.
    const bool recenter = IS_RC_MODE_ACTIVE(BOXHEADTRACKERRECENTER);
    const bool recenterEdge = recenterPending || recenter != prevRecenter;
    const bool setZero = djiValid && recenterEdge;
    recenterPending = !djiValid && recenterEdge && cfg->devType == djiType;
    prevRecenter = recenter;

    for (int i = 0; i < 3; i++) {
        if (axes[i].channel != channel[i]) {
            // Another channel is another measurement: never unwrap across the two.
            axes[i].channel = channel[i];
            axes[i].started = false;
            axes[i].recentering = false;
        }
        if (channel[i] == 0 || channel[i] > channelCount) {
            axes[i].started = false;    // axis off: exactly neutral, starts fresh when on again
            axes[i].output = 0;
            axes[i].recentering = false;
        } else if (!djiValid) {
            axes[i].output = 0;         // paused: keep angle and zero, restart the output from neutral
            axes[i].recentering = false;
        } else {
            const int16_t raw = sbus ? djiSbusAngle(sbusFrame, channel[i]) : djiAngle(rxGetChannelValue(channel[i] - 1));
            djiTrackAxis(&axes[i], raw, setZero, newSample);
        }
    }

    dev->pan = axes[0].output;
    dev->tilt = axes[1].output;
    dev->roll = axes[2].output;
    DEBUG_SET(DEBUG_HEADTRACKING, 0, dev->pan);
    DEBUG_SET(DEBUG_HEADTRACKING, 1, dev->tilt);
    DEBUG_SET(DEBUG_HEADTRACKING, 2, dev->roll);
    DEBUG_SET(DEBUG_HEADTRACKING, 3, sbusFrame[DJI_SBUS_FLAGS]);
}

static headTrackerDevType_e djiGetDeviceType(const headTrackerDevice_t *dev)
{
    UNUSED(dev);
    return djiType;
}

static bool djiIsReady(const headTrackerDevice_t *dev)
{
    UNUSED(dev);
    return djiType != HEADTRACKER_NONE;
}

static bool djiIsValid(const headTrackerDevice_t *dev)
{
    UNUSED(dev);
    return djiValid && headTrackerConfig()->devType == djiType && djiLinkOk();
}

static headTrackerVTable_t djiVTable = {
    .process = djiProcess,
    .getDeviceType = djiGetDeviceType,
    .isReady = djiIsReady,
    .isValid = djiIsValid,
};

static headTrackerDevice_t djiDevice = { .vTable = &djiVTable };

bool headTrackerSbusIsPortUsable(const serialPortConfig_t *port)
{
#if defined(RP2350)
    // UART3/UART4 are PIO UARTs; their receiver does not handle 8E2 parity.
    if (port->identifier == SERIAL_PORT_USART3 || port->identifier == SERIAL_PORT_USART4) {
        return false;
    }
#endif
    if (port->functionMask != FUNCTION_HEADTRACKER_SBUS
        || port->identifier < SERIAL_PORT_USART1 || port->identifier > SERIAL_PORT_USART8) {
        return false;
    }
#if !defined(SITL_BUILD)
    // A UART that the board wires for TX only can never receive the goggles.
    serialPortPins_t pins;
    uartGetPortPins((UARTDevice_e)(UARTDEV_1 + (port->identifier - SERIAL_PORT_USART1)), &pins);
    if (pins.rxPin == IO_TAG(NONE)) {
        return false;
    }
#endif
    return true;
}

void headTrackerSbusPrepareSerialConfig(void)
{
    for (int i = 0; i < SERIAL_PORT_COUNT; i++) {
        serialPortConfig_t *port = &serialConfigMutable()->portConfigs[i];
        if (port->functionMask != FUNCTION_HEADTRACKER_SBUS) {
            port->functionMask &= ~FUNCTION_HEADTRACKER_SBUS;
        }
    }
}

void djiHeadTrackerInit(void)
{
    const headTrackerConfig_t *cfg = headTrackerConfig();
    const headTrackerChannelConfig_t *dji = headTrackerChannelConfig();
    if (cfg->devType == HEADTRACKER_SBUS) {
        // Only the UART the user assigned to function 30. Nothing is claimed here.
        const serialPortConfig_t *port = findSerialPortConfig(FUNCTION_HEADTRACKER_SBUS);
        // Any other value runs as STANDARD: standard speed, standard (inverted) SBUS.
        const bool fast = dji->sbus_mode == HEADTRACKER_SBUS_MODE_FAST || dji->sbus_mode == HEADTRACKER_SBUS_MODE_FAST_INVERTED;
        const bool inverted = dji->sbus_mode == HEADTRACKER_SBUS_MODE_STANDARD_INVERTED || dji->sbus_mode == HEADTRACKER_SBUS_MODE_FAST_INVERTED;
        sbusRx.gapUs = fast ? 240 : 480;    // 4 byte times
        if (!port || !headTrackerSbusIsPortUsable(port) || !openSerialPort(port->identifier, FUNCTION_HEADTRACKER_SBUS,
                djiSbusReceive, NULL, fast ? SBUS_BAUDRATE_FAST : SBUS_BAUDRATE, MODE_RX,
                SBUS_PORT_OPTIONS | (inverted ? 0 : SERIAL_INVERTED))) {   // as rx/sbus.c
            return;
        }
    } else if (cfg->devType != HEADTRACKER_DJI_RC) {
        return;
    }
    djiType = cfg->devType;
    headTrackerCommonSetDevice(&djiDevice);
}

#endif
