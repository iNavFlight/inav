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

/*
 * SBUS head tracker input.
 *
 * Reads an SBUS stream from goggles or a radio (for example a head tracker
 * trainer output) on a UART assigned to FUNCTION_SBUS_HEADTRACKER. Three
 * configurable channels are used as pan, tilt and roll.
 *
 * Pan and roll are treated as wrapping (360 degree) inputs: frame-to-frame
 * deltas are accumulated so the output follows the head through the wrap
 * point. The "SBUS HEADTRACKER CENTER" mode captures the current head
 * position as the new center.
 *
 * The decoded values feed the common head tracker device (used by the serial
 * gimbal) and are also written into the SBUS servo output frame when the
 * servo protocol is SBUS, so the same UART can drive an SBUS gimbal on TX.
 *
 * The UART RX interrupt only assembles frames. Decoding runs in task context.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#if defined(USE_HEADTRACKER) && defined(USE_HEADTRACKER_SBUS)

#include "build/atomic.h"

#include "common/maths.h"
#include "common/utils.h"

#include "drivers/headtracker_common.h"
#include "drivers/nvic.h"
#include "drivers/serial.h"
#include "drivers/time.h"

#include "fc/rc_modes.h"

#include "io/headtracker_sbus.h"
#include "io/serial.h"

#include "rx/sbus_channels.h"

#define HEADTRACKER_SBUS_CENTER_VALUE           992
#define HEADTRACKER_SBUS_PWM_MIN                988
#define HEADTRACKER_SBUS_PWM_MAX                2012
#define HEADTRACKER_SBUS_RAW_MAX                2047
#define HEADTRACKER_SBUS_PAN_ROLL_MIN           192
#define HEADTRACKER_SBUS_PAN_ROLL_MAX           1791
#define HEADTRACKER_SBUS_PAN_ROLL_PERIOD        (HEADTRACKER_SBUS_PAN_ROLL_MAX - HEADTRACKER_SBUS_PAN_ROLL_MIN + 1)
#define HEADTRACKER_SBUS_PAN_ROLL_HALF_PERIOD   (HEADTRACKER_SBUS_PAN_ROLL_PERIOD / 2)
#define HEADTRACKER_SBUS_PAN_ROLL_OUT_MIN       (HEADTRACKER_SBUS_CENTER_VALUE - 400)
#define HEADTRACKER_SBUS_PAN_ROLL_OUT_MAX       (HEADTRACKER_SBUS_CENTER_VALUE + 399)
// Pan and roll are Euler angles: when the head points close to straight up or
// down they are poorly defined, and head trackers flip both by about 180
// degrees in a single frame. No head turns this far between two frames
// (45 degrees in 10-20 ms), so a bigger step is treated as such a flip and
// not as movement.
#define HEADTRACKER_SBUS_PAN_ROLL_MAX_STEP      (HEADTRACKER_SBUS_PAN_ROLL_PERIOD / 8)
// Hold pan and roll while tilt is more than about 75 degrees from center,
// where they jump around even without a full flip, and while roll is more
// than 90 degrees from center, which only happens when the goggles are
// turned past vertical (upside down) and pan and roll are reported mirrored.
// On the way out, the net change since the hold began is applied: flips on
// the way in and out cancel, so that is the head's real turn while it was
// held.
#define HEADTRACKER_SBUS_TILT_POLE_HOLD         (HEADTRACKER_SBUS_PAN_ROLL_PERIOD * 75 / 360)
#define HEADTRACKER_SBUS_ROLL_INVERTED_HOLD     (HEADTRACKER_SBUS_PAN_ROLL_PERIOD / 4)
// A net change bigger than this across a hold is not trusted (for example
// after tilting over the top), and is dropped.
#define HEADTRACKER_SBUS_POLE_MAX_NET_CHANGE    (HEADTRACKER_SBUS_PAN_ROLL_PERIOD / 4)
// Gap that marks the start of a new frame. SBUS frames are sent back to back
// within a frame (120us/byte at 100000 baud, 60us at 200000) and are separated
// by several milliseconds, so 500us is safe at both rates.
#define HEADTRACKER_SBUS_FRAME_GAP_US           500


// --- Interrupt context state ---------------------------------------------

static serialPort_t *headTrackerSbusPort;

static struct {
    uint8_t buffer[SBUS_FRAME_SIZE];
    uint8_t position;
    timeUs_t lastByteTimeUs;
} headTrackerSbusParser;

static volatile sbusFrame_t headTrackerSbusPendingFrame;
static volatile timeUs_t headTrackerSbusPendingFrameTimeUs;
static volatile bool headTrackerSbusFrameReady;

static volatile uint32_t headTrackerSbusBytesReceived;
static volatile uint32_t headTrackerSbusFramesReceived;
static volatile uint32_t headTrackerSbusFramesAccepted;
static volatile uint32_t headTrackerSbusFramesFailsafe;
static volatile uint32_t headTrackerSbusFramesSignalLoss;
static volatile uint32_t headTrackerSbusFramesBadEndByte;
static volatile uint32_t headTrackerSbusFrameGapResets;
static volatile uint8_t headTrackerSbusLastFlags;
static volatile uint8_t headTrackerSbusLastEndByte;

// --- Task context state ---------------------------------------------------

static headTrackerDevice_t headTrackerSbusDevice;

static uint16_t headTrackerSbusPanRaw;
static uint16_t headTrackerSbusTiltRaw;
static uint16_t headTrackerSbusRollRaw;
static uint16_t headTrackerSbusPanMin;
static uint16_t headTrackerSbusPanMax;
static uint16_t headTrackerSbusTiltMin;
static uint16_t headTrackerSbusTiltMax;
static uint16_t headTrackerSbusRollMin;
static uint16_t headTrackerSbusRollMax;
static bool headTrackerSbusMinMaxValid;
static uint8_t headTrackerSbusTrackedPanChannel;
static uint8_t headTrackerSbusTrackedTiltChannel;
static uint8_t headTrackerSbusTrackedRollChannel;

static uint16_t headTrackerSbusTiltCenter;
static uint16_t headTrackerSbusRollCenter = HEADTRACKER_SBUS_CENTER_VALUE;
// Keep the accumulated position separate from the bounded value sent to the
// gimbal. Clamping this accumulator at the output limits would lose movement
// and stop it returning to center after a large excursion.
static int32_t headTrackerSbusPanOutput = HEADTRACKER_SBUS_CENTER_VALUE;
static int32_t headTrackerSbusRollOutput = HEADTRACKER_SBUS_CENTER_VALUE;
static uint16_t headTrackerSbusLastPanRaw;
static uint16_t headTrackerSbusLastRollRaw;
static int8_t headTrackerSbusPanScaleRemainder;
static int8_t headTrackerSbusRollScaleRemainder;
static bool headTrackerSbusPanRollTrackingInitialized;
static bool headTrackerSbusPanRollSafetyResetPending;
static bool headTrackerSbusCenterCaptured;
static bool headTrackerSbusCenterCapturePending;
static bool headTrackerSbusCenterModeActive;
static bool headTrackerSbusPoleHold;
static uint16_t headTrackerSbusPoleHoldPanRaw;
static uint16_t headTrackerSbusPoleHoldRollRaw;


static uint16_t headTrackerSbusCenteredValue(uint16_t value, uint16_t center)
{
    return constrain((int32_t)value - center + HEADTRACKER_SBUS_CENTER_VALUE, 0, HEADTRACKER_SBUS_RAW_MAX);
}

static int32_t headTrackerSbusCircularDelta(uint16_t value, uint16_t center)
{
    int32_t delta = (int32_t)value - center;
    if (delta > HEADTRACKER_SBUS_PAN_ROLL_HALF_PERIOD) {
        delta -= HEADTRACKER_SBUS_PAN_ROLL_PERIOD;
    } else if (delta < -HEADTRACKER_SBUS_PAN_ROLL_HALF_PERIOD) {
        delta += HEADTRACKER_SBUS_PAN_ROLL_PERIOD;
    }
    return delta;
}


static uint16_t headTrackerSbusInitialPanRollOutput(uint16_t value)
{
    const int32_t circularDelta = headTrackerSbusCircularDelta(value, HEADTRACKER_SBUS_CENTER_VALUE);
    return constrain(HEADTRACKER_SBUS_CENTER_VALUE + circularDelta / 2,
        HEADTRACKER_SBUS_PAN_ROLL_OUT_MIN, HEADTRACKER_SBUS_PAN_ROLL_OUT_MAX);
}

// Accumulate half of the input movement: a full 360 degree input turn
// (HEADTRACKER_SBUS_PAN_ROLL_PERIOD) maps to half the output range.
static void headTrackerSbusAddPanRollDelta(int32_t delta, int32_t *output, int8_t *scaleRemainder)
{
    const int32_t scaledDelta = delta + *scaleRemainder;
    const int32_t outputDelta = scaledDelta / 2;
    *scaleRemainder = scaledDelta % 2;

    // Bound the accumulator so continuous rotation in one direction cannot
    // overflow it. The bound is far outside the output range.
    *output = constrain(*output + outputDelta, -INT16_MAX, INT16_MAX);
}

static void headTrackerSbusAccumulatePanRoll(uint16_t value, uint16_t *lastRaw,
    int32_t *output, int8_t *scaleRemainder)
{
    const int32_t delta = headTrackerSbusCircularDelta(value, *lastRaw);
    *lastRaw = value;
    if (ABS(delta) > HEADTRACKER_SBUS_PAN_ROLL_MAX_STEP) {
        return;
    }
    headTrackerSbusAddPanRollDelta(delta, output, scaleRemainder);
}

static void headTrackerSbusUpdatePanRoll(void)
{
    if (headTrackerSbusCenterCapturePending) {
        headTrackerSbusTiltCenter = headTrackerSbusTiltRaw;
        headTrackerSbusRollCenter = headTrackerSbusRollRaw;
        headTrackerSbusCenterCaptured = true;
        headTrackerSbusCenterCapturePending = false;
        headTrackerSbusPanOutput = HEADTRACKER_SBUS_CENTER_VALUE;
        headTrackerSbusRollOutput = HEADTRACKER_SBUS_CENTER_VALUE;
        headTrackerSbusLastPanRaw = headTrackerSbusPanRaw;
        headTrackerSbusLastRollRaw = headTrackerSbusRollRaw;
        headTrackerSbusPanScaleRemainder = 0;
        headTrackerSbusRollScaleRemainder = 0;
        headTrackerSbusPanRollTrackingInitialized = true;
        headTrackerSbusPoleHold = false;
        headTrackerSbusPanRollSafetyResetPending = false;
        return;
    }

    if (!headTrackerSbusPanRollTrackingInitialized) {
        headTrackerSbusLastPanRaw = headTrackerSbusPanRaw;
        headTrackerSbusLastRollRaw = headTrackerSbusRollRaw;
        if (headTrackerSbusPanRollSafetyResetPending || headTrackerSbusCenterCaptured) {
            headTrackerSbusPanOutput = HEADTRACKER_SBUS_CENTER_VALUE;
            headTrackerSbusRollOutput = HEADTRACKER_SBUS_CENTER_VALUE;
        } else {
            headTrackerSbusPanOutput = headTrackerSbusInitialPanRollOutput(headTrackerSbusPanRaw);
            headTrackerSbusRollOutput = headTrackerSbusInitialPanRollOutput(headTrackerSbusRollRaw);
        }
        headTrackerSbusPanScaleRemainder = 0;
        headTrackerSbusRollScaleRemainder = 0;
        headTrackerSbusPanRollTrackingInitialized = true;
        headTrackerSbusPoleHold = false;
        headTrackerSbusPanRollSafetyResetPending = false;
        return;
    }

    const uint16_t tiltCenter = headTrackerSbusCenterCaptured ? headTrackerSbusTiltCenter : HEADTRACKER_SBUS_CENTER_VALUE;
    const bool nearPole = ABS((int32_t)headTrackerSbusTiltRaw - tiltCenter) > HEADTRACKER_SBUS_TILT_POLE_HOLD;
    const bool inverted = ABS(headTrackerSbusCircularDelta(headTrackerSbusRollRaw, headTrackerSbusRollCenter)) > HEADTRACKER_SBUS_ROLL_INVERTED_HOLD;
    if (nearPole || inverted) {
        // Remember where the hold began and keep following the raw values,
        // but do not move the outputs.
        if (!headTrackerSbusPoleHold) {
            headTrackerSbusPoleHold = true;
            headTrackerSbusPoleHoldPanRaw = headTrackerSbusLastPanRaw;
            headTrackerSbusPoleHoldRollRaw = headTrackerSbusLastRollRaw;
        }
        headTrackerSbusLastPanRaw = headTrackerSbusPanRaw;
        headTrackerSbusLastRollRaw = headTrackerSbusRollRaw;
        return;
    }
    if (headTrackerSbusPoleHold) {
        headTrackerSbusPoleHold = false;
        const int32_t panNet = headTrackerSbusCircularDelta(headTrackerSbusPanRaw, headTrackerSbusPoleHoldPanRaw);
        const int32_t rollNet = headTrackerSbusCircularDelta(headTrackerSbusRollRaw, headTrackerSbusPoleHoldRollRaw);
        if (ABS(panNet) <= HEADTRACKER_SBUS_POLE_MAX_NET_CHANGE && ABS(rollNet) <= HEADTRACKER_SBUS_POLE_MAX_NET_CHANGE) {
            headTrackerSbusAddPanRollDelta(panNet, &headTrackerSbusPanOutput, &headTrackerSbusPanScaleRemainder);
            headTrackerSbusAddPanRollDelta(rollNet, &headTrackerSbusRollOutput, &headTrackerSbusRollScaleRemainder);
        }
        headTrackerSbusLastPanRaw = headTrackerSbusPanRaw;
        headTrackerSbusLastRollRaw = headTrackerSbusRollRaw;
        return;
    }

    headTrackerSbusAccumulatePanRoll(headTrackerSbusPanRaw, &headTrackerSbusLastPanRaw,
        &headTrackerSbusPanOutput, &headTrackerSbusPanScaleRemainder);
    headTrackerSbusAccumulatePanRoll(headTrackerSbusRollRaw, &headTrackerSbusLastRollRaw,
        &headTrackerSbusRollOutput, &headTrackerSbusRollScaleRemainder);
}

static uint16_t headTrackerSbusApplyMovementRatio(int32_t value, float ratio, uint16_t minimum, uint16_t maximum)
{
    const float scaledValue = HEADTRACKER_SBUS_CENTER_VALUE + (value - HEADTRACKER_SBUS_CENTER_VALUE) * ratio;
    return constrainf(scaledValue + 0.5f, minimum, maximum);
}

static void headTrackerSbusGetOutputValues(uint16_t value[HEADTRACKER_SBUS_AXIS_COUNT])
{
    value[HEADTRACKER_SBUS_AXIS_PAN] = headTrackerSbusApplyMovementRatio(headTrackerSbusPanOutput,
        headTrackerConfig()->pan_ratio, HEADTRACKER_SBUS_PAN_ROLL_OUT_MIN, HEADTRACKER_SBUS_PAN_ROLL_OUT_MAX);

    const uint16_t tilt = headTrackerSbusCenterCaptured ?
        headTrackerSbusCenteredValue(headTrackerSbusTiltRaw, headTrackerSbusTiltCenter) : headTrackerSbusTiltRaw;
    value[HEADTRACKER_SBUS_AXIS_TILT] = headTrackerSbusApplyMovementRatio(tilt,
        headTrackerConfig()->tilt_ratio, 0, HEADTRACKER_SBUS_RAW_MAX);

    value[HEADTRACKER_SBUS_AXIS_ROLL] = headTrackerSbusApplyMovementRatio(headTrackerSbusRollOutput,
        headTrackerConfig()->roll_ratio, HEADTRACKER_SBUS_PAN_ROLL_OUT_MIN, HEADTRACKER_SBUS_PAN_ROLL_OUT_MAX);
}

static int headTrackerSbusToHeadTrackerRange(uint16_t sbusValue)
{
    // sbusDecodeChannelValue() with safe values maps 173..1812 to 988..2012 us
    return scaleRange(sbusDecodeChannelValue(sbusValue, true), HEADTRACKER_SBUS_PWM_MIN, HEADTRACKER_SBUS_PWM_MAX,
        HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX);
}

static uint16_t headTrackerSbusGetChannel(const sbusChannels_t *channels, uint8_t channel)
{
    switch (channel) {
    case 1: return channels->chan0;
    case 2: return channels->chan1;
    case 3: return channels->chan2;
    case 4: return channels->chan3;
    case 5: return channels->chan4;
    case 6: return channels->chan5;
    case 7: return channels->chan6;
    case 8: return channels->chan7;
    case 9: return channels->chan8;
    case 10: return channels->chan9;
    case 11: return channels->chan10;
    case 12: return channels->chan11;
    case 13: return channels->chan12;
    case 14: return channels->chan13;
    case 15: return channels->chan14;
    case 16: return channels->chan15;
    default: return 0;
    }
}

static void headTrackerSbusResetMinMax(void)
{
    headTrackerSbusPanMin = headTrackerSbusTiltMin = headTrackerSbusRollMin = UINT16_MAX;
    headTrackerSbusPanMax = headTrackerSbusTiltMax = headTrackerSbusRollMax = 0;
    headTrackerSbusMinMaxValid = false;
}

// Task context: decode the most recent complete frame, if there is one.
static void headTrackerSbusUpdate(void)
{
    if (!headTrackerSbusFrameReady) {
        return;
    }

    sbusFrame_t frame;
    timeUs_t frameTimeUs;
    ATOMIC_BLOCK(NVIC_PRIO_SERIALUART) {
        memcpy(&frame, (const void *)&headTrackerSbusPendingFrame, sizeof(frame));
        frameTimeUs = headTrackerSbusPendingFrameTimeUs;
        headTrackerSbusFrameReady = false;
    }

    const uint8_t panChannel = headTrackerConfig()->sbus_pan_channel;
    const uint8_t tiltChannel = headTrackerConfig()->sbus_tilt_channel;
    const uint8_t rollChannel = headTrackerConfig()->sbus_roll_channel;
    if (panChannel != headTrackerSbusTrackedPanChannel || tiltChannel != headTrackerSbusTrackedTiltChannel ||
        rollChannel != headTrackerSbusTrackedRollChannel) {
        // Tracked channels are 0 until the first frame. If the assignment is
        // changed later (from the CLI or Configurator), recenter pan and roll
        // rather than jumping to the absolute position of the new channels.
        const bool firstFrame = headTrackerSbusTrackedPanChannel == 0;
        headTrackerSbusTrackedPanChannel = panChannel;
        headTrackerSbusTrackedTiltChannel = tiltChannel;
        headTrackerSbusTrackedRollChannel = rollChannel;
        headTrackerSbusResetMinMax();
        headTrackerSbusPanRollTrackingInitialized = false;
        headTrackerSbusPanRollSafetyResetPending = !firstFrame;
    }

    headTrackerSbusPanRaw = headTrackerSbusGetChannel(&frame.channels, panChannel);
    headTrackerSbusTiltRaw = headTrackerSbusGetChannel(&frame.channels, tiltChannel);
    headTrackerSbusRollRaw = headTrackerSbusGetChannel(&frame.channels, rollChannel);

    headTrackerSbusPanMin = MIN(headTrackerSbusPanMin, headTrackerSbusPanRaw);
    headTrackerSbusPanMax = MAX(headTrackerSbusPanMax, headTrackerSbusPanRaw);
    headTrackerSbusTiltMin = MIN(headTrackerSbusTiltMin, headTrackerSbusTiltRaw);
    headTrackerSbusTiltMax = MAX(headTrackerSbusTiltMax, headTrackerSbusTiltRaw);
    headTrackerSbusRollMin = MIN(headTrackerSbusRollMin, headTrackerSbusRollRaw);
    headTrackerSbusRollMax = MAX(headTrackerSbusRollMax, headTrackerSbusRollRaw);
    headTrackerSbusMinMaxValid = true;

    headTrackerSbusUpdatePanRoll();

    uint16_t output[HEADTRACKER_SBUS_AXIS_COUNT];
    headTrackerSbusGetOutputValues(output);
    headTrackerSbusDevice.pan = headTrackerSbusToHeadTrackerRange(output[HEADTRACKER_SBUS_AXIS_PAN]);
    headTrackerSbusDevice.tilt = headTrackerSbusToHeadTrackerRange(output[HEADTRACKER_SBUS_AXIS_TILT]);
    headTrackerSbusDevice.roll = headTrackerSbusToHeadTrackerRange(output[HEADTRACKER_SBUS_AXIS_ROLL]);
    headTrackerSbusDevice.expires = frameTimeUs + MAX_HEADTRACKER_DATA_AGE_US;
}

static bool headTrackerSbusIsInputValid(void)
{
    return headTrackerSbusPort && headTrackerSbusDevice.expires &&
        cmpTimeUs(micros(), headTrackerSbusDevice.expires) < 0;
}

static void headTrackerSbusProcess(headTrackerDevice_t *device, timeUs_t currentTimeUs)
{
    UNUSED(device);
    UNUSED(currentTimeUs);

    const bool centerModeActive = IS_RC_MODE_ACTIVE(BOXHEADTRACKERSBUSCENTER);
    if (centerModeActive && !headTrackerSbusCenterModeActive) {
        headTrackerSbusCenterCapturePending = true;
    }
    headTrackerSbusCenterModeActive = centerModeActive;


    headTrackerSbusUpdate();
}

static headTrackerDevType_e headTrackerSbusGetDeviceType(const headTrackerDevice_t *device)
{
    UNUSED(device);
    return HEADTRACKER_SBUS;
}

static bool headTrackerSbusIsReady(const headTrackerDevice_t *device)
{
    UNUSED(device);
    return headTrackerSbusPort != NULL && headTrackerConfig()->devType == HEADTRACKER_SBUS;
}

static const headTrackerVTable_t headTrackerSbusVTable = {
    .process = headTrackerSbusProcess,
    .getDeviceType = headTrackerSbusGetDeviceType,
    .isReady = headTrackerSbusIsReady,
};

static bool headTrackerSbusIsValidEndByte(uint8_t endByte)
{
    // 0x00 for SBUS, 0x04/0x14/0x24/0x34 for SBUS2 slot frames, 0x08 seen on some FrSky receivers
    switch (endByte) {
    case 0x00:
    case 0x04:
    case 0x08:
    case 0x14:
    case 0x24:
    case 0x34:
        return true;
    default:
        return false;
    }
}

// Interrupt context: assemble frames and hand complete, usable ones to the task.
static void headTrackerSbusReceive(uint16_t value, void *data)
{
    UNUSED(data);
    const timeUs_t now = micros();
    const uint8_t byte = (uint8_t)value;
    headTrackerSbusBytesReceived++;

    if (headTrackerSbusParser.position &&
        cmpTimeUs(now, headTrackerSbusParser.lastByteTimeUs) > HEADTRACKER_SBUS_FRAME_GAP_US) {
        headTrackerSbusParser.position = 0;
        headTrackerSbusFrameGapResets++;
    }
    headTrackerSbusParser.lastByteTimeUs = now;

    if (!headTrackerSbusParser.position && byte != SBUS_FRAME_BEGIN_BYTE) {
        return;
    }

    headTrackerSbusParser.buffer[headTrackerSbusParser.position++] = byte;
    if (headTrackerSbusParser.position < SBUS_FRAME_SIZE) {
        return;
    }
    headTrackerSbusParser.position = 0;

    const sbusFrame_t *frame = (const sbusFrame_t *)headTrackerSbusParser.buffer;
    headTrackerSbusFramesReceived++;
    headTrackerSbusLastFlags = frame->channels.flags;
    headTrackerSbusLastEndByte = frame->endByte;
    if (frame->channels.flags & SBUS_FLAG_SIGNAL_LOSS) {
        headTrackerSbusFramesSignalLoss++;
    }
    if (frame->channels.flags & SBUS_FLAG_FAILSAFE_ACTIVE) {
        headTrackerSbusFramesFailsafe++;
    }
    if (!headTrackerSbusIsValidEndByte(frame->endByte)) {
        headTrackerSbusFramesBadEndByte++;
        return;
    }
    if (frame->channels.flags & (SBUS_FLAG_SIGNAL_LOSS | SBUS_FLAG_FAILSAFE_ACTIVE)) {
        return;
    }

    headTrackerSbusFramesAccepted++;
    memcpy((void *)&headTrackerSbusPendingFrame, headTrackerSbusParser.buffer, sizeof(headTrackerSbusPendingFrame));
    headTrackerSbusPendingFrameTimeUs = now;
    headTrackerSbusFrameReady = true;
}

void sbusHeadTrackerGetStatus(headTrackerSbusStatus_t *status)
{
    // Pick up a frame that arrived since the last task run so the
    // Configurator sees the latest value.
    headTrackerSbusUpdate();

    memset(status, 0, sizeof(*status));
    status->valid = sbusHeadTrackerGetOutput(NULL, NULL);
    status->minMaxValid = headTrackerSbusMinMaxValid;

    uint16_t output[HEADTRACKER_SBUS_AXIS_COUNT] = { 0 };
    if (status->valid) {
        headTrackerSbusGetOutputValues(output);
    }

    const uint8_t channels[HEADTRACKER_SBUS_AXIS_COUNT] = {
        headTrackerConfig()->sbus_pan_channel, headTrackerConfig()->sbus_tilt_channel, headTrackerConfig()->sbus_roll_channel
    };
    const uint16_t raws[HEADTRACKER_SBUS_AXIS_COUNT] = { headTrackerSbusPanRaw, headTrackerSbusTiltRaw, headTrackerSbusRollRaw };
    const uint16_t mins[HEADTRACKER_SBUS_AXIS_COUNT] = { headTrackerSbusPanMin, headTrackerSbusTiltMin, headTrackerSbusRollMin };
    const uint16_t maxs[HEADTRACKER_SBUS_AXIS_COUNT] = { headTrackerSbusPanMax, headTrackerSbusTiltMax, headTrackerSbusRollMax };
    for (int i = 0; i < HEADTRACKER_SBUS_AXIS_COUNT; i++) {
        status->axis[i].channel = channels[i];
        status->axis[i].raw = status->valid ? raws[i] : 0;
        status->axis[i].min = status->minMaxValid ? mins[i] : 0;
        status->axis[i].max = status->minMaxValid ? maxs[i] : 0;
        status->axis[i].output = output[i];
    }

    status->bytesReceived = headTrackerSbusBytesReceived;
    status->framesReceived = headTrackerSbusFramesReceived;
    status->framesAccepted = headTrackerSbusFramesAccepted;
    status->framesFailsafe = headTrackerSbusFramesFailsafe;
    status->framesSignalLoss = headTrackerSbusFramesSignalLoss;
    status->framesBadEndByte = headTrackerSbusFramesBadEndByte;
    status->frameGapResets = headTrackerSbusFrameGapResets;
    status->lastFlags = headTrackerSbusLastFlags;
    status->lastEndByte = headTrackerSbusLastEndByte;
}

bool sbusHeadTrackerGetOutput(uint8_t channel[HEADTRACKER_SBUS_AXIS_COUNT], uint16_t value[HEADTRACKER_SBUS_AXIS_COUNT])
{
    // Called from the servo task, which may run faster than the head tracker
    // task: decode any new frame here too to keep output latency low.
    headTrackerSbusUpdate();

    const bool valid = headTrackerSbusIsInputValid();
    if (channel) {
        channel[HEADTRACKER_SBUS_AXIS_PAN] = headTrackerConfig()->sbus_pan_channel;
        channel[HEADTRACKER_SBUS_AXIS_TILT] = headTrackerConfig()->sbus_tilt_channel;
        channel[HEADTRACKER_SBUS_AXIS_ROLL] = headTrackerConfig()->sbus_roll_channel;
    }
    if (value) {
        if (valid) {
            headTrackerSbusGetOutputValues(value);
        } else {
            memset(value, 0, sizeof(value[0]) * HEADTRACKER_SBUS_AXIS_COUNT);
        }
    }
    return valid;
}


bool sbusHeadTrackerInit(void)
{
    if (headTrackerConfig()->devType != HEADTRACKER_SBUS) {
        return false;
    }

    const serialPortConfig_t *portConfig = findSerialPortConfig(FUNCTION_SBUS_HEADTRACKER);
    if (!portConfig) {
        return false;
    }

    // Opened RX+TX so the servo SBUS output can share this UART (see servo_sbus.c)
    headTrackerSbusPort = openSerialPort(portConfig->identifier, FUNCTION_SBUS_HEADTRACKER,
        headTrackerSbusReceive, NULL,
        headTrackerConfig()->sbus_fast ? SBUS_BAUDRATE_FAST : SBUS_BAUDRATE,
        MODE_RXTX,
        SBUS_PORT_OPTIONS | SERIAL_INVERTED);
    if (!headTrackerSbusPort) {
        return false;
    }

    headTrackerSbusResetMinMax();
    headTrackerSbusDevice.vTable = &headTrackerSbusVTable;
    headTrackerSbusDevice.pan = 0;
    headTrackerSbusDevice.tilt = 0;
    headTrackerSbusDevice.roll = 0;
    headTrackerSbusDevice.expires = 0;
    headTrackerCommonSetDevice(&headTrackerSbusDevice);
    return true;
}

#endif
