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
 * Pan and roll are treated as wrapping (360 degree) inputs: each is taken
 * relative to its captured center and unwrapped, so the output follows the
 * head through the wrap point and returns to center when the head does.
 * The "HEADTRACKER CENTER" mode captures the current head position as
 * the new center.
 *
 * Scale: a 180 degree head turn from center is full travel on every axis,
 * as with the Walksnail head tracker: +-2048 in the common head tracker
 * range, 192..1791 in the SBUS output (1000..2000 us). The goggles encode
 * a full turn of pan and roll as 192..1791, so at ratio 1 the SBUS output
 * carries the goggles' own values, taken from the captured center. The
 * headtracker_*_ratio settings scale this once on each path; the result is
 * clamped at full travel.
 *
 * The decoded values feed the common head tracker device (used by the serial
 * gimbal) and are also written into the SBUS servo output frame when the
 * servo protocol is SBUS, so the same UART can drive an SBUS gimbal on TX.
 *
 * The UART RX interrupt only assembles frames. Decoding runs in task context.
 *
 * With headtracker_type RX_CHANNELS the same processing reads pan, tilt and
 * roll from three channels of the normal receiver instead, for receivers
 * that already carry the head tracking (no UART of its own). Receiver values
 * in us are converted to the SBUS scale, so 1000..2000 us is a full turn.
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

#include "flight/failsafe.h"

#include "rx/rx.h"
#include "rx/sbus_channels.h"

#define HEADTRACKER_SBUS_CENTER_VALUE           992
#define HEADTRACKER_SBUS_PAN_ROLL_MIN           192
#define HEADTRACKER_SBUS_PAN_ROLL_MAX           1791
#define HEADTRACKER_SBUS_PAN_ROLL_PERIOD        (HEADTRACKER_SBUS_PAN_ROLL_MAX - HEADTRACKER_SBUS_PAN_ROLL_MIN + 1)
#define HEADTRACKER_SBUS_PAN_ROLL_HALF_PERIOD   (HEADTRACKER_SBUS_PAN_ROLL_PERIOD / 2)
// Full travel on every axis: a 180 degree head turn from center
#define HEADTRACKER_SBUS_HALF_TURN              HEADTRACKER_SBUS_PAN_ROLL_HALF_PERIOD
#define HEADTRACKER_SBUS_OUT_MIN                HEADTRACKER_SBUS_PAN_ROLL_MIN
#define HEADTRACKER_SBUS_OUT_MAX                HEADTRACKER_SBUS_PAN_ROLL_MAX
// Pan and roll are Euler angles: when the head points close to straight up or
// down they are poorly defined, and head trackers flip both by about 180
// degrees in a single frame. No head turns this far between two frames
// (45 degrees in 10-20 ms), so a bigger step is treated as such a flip and
// not as movement.
#define HEADTRACKER_SBUS_PAN_ROLL_MAX_STEP      (HEADTRACKER_SBUS_PAN_ROLL_PERIOD / 8)
// The goggles report pitch within +-90 degrees. Close to straight up or down
// the same head pose can come in its twin form: pan and roll half a turn away
// and pitch mirrored about 90 degrees. Above this pitch the form nearer the
// current output is used; below it (minus a few degrees once in the twin
// form) the frame is used as sent.
#define HEADTRACKER_SBUS_QUARTER_TURN           (HEADTRACKER_SBUS_PAN_ROLL_PERIOD / 4)
#define HEADTRACKER_SBUS_TWIN_PITCH             (HEADTRACKER_SBUS_PAN_ROLL_PERIOD * 75 / 360)
#define HEADTRACKER_SBUS_TWIN_PITCH_HYSTERESIS  (HEADTRACKER_SBUS_PAN_ROLL_PERIOD * 5 / 360)
// A jump is ignored for at most this many samples in a row (100 ms at the
// 50 Hz task); one that lasts longer is real.
#define HEADTRACKER_SBUS_MAX_REJECTED_FRAMES    5
// A sample stays valid this long, so a late frame or two does not center
// the outputs (the same 100 ms INAV allows a receiver before a forced update).
#define HEADTRACKER_SBUS_SAMPLE_TIMEOUT_US      100000
// Gap that marks the start of a new frame. SBUS frames are sent back to back
// within a frame (120us/byte at 100000 baud, 60us at 200000) and are separated
// by several milliseconds, so 500us is safe at both rates.
#define HEADTRACKER_SBUS_FRAME_GAP_US           500


// --- Interrupt context state ---------------------------------------------

static serialPort_t *headTrackerSbusPort;
static bool headTrackerSbusStarted;
static headTrackerDevType_e headTrackerSbusDeviceType = HEADTRACKER_NONE;         // input set up: UART open, or receiver channels
static uint32_t headTrackerSbusRxFrameCount; // last receiver frame taken (RX_CHANNELS)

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
static bool headTrackerSbusChannelOutOfRange;
static uint8_t headTrackerSbusTrackedPanChannel;
static uint8_t headTrackerSbusTrackedTiltChannel;
static uint8_t headTrackerSbusTrackedRollChannel;

static uint16_t headTrackerSbusTiltCenter;
static uint16_t headTrackerSbusRollCenter = HEADTRACKER_SBUS_CENTER_VALUE;
// Unwrapped pan and roll, in input counts from their center raw values
static int32_t headTrackerSbusPanPosition;
static int32_t headTrackerSbusRollPosition;
static uint16_t headTrackerSbusPanCenterRaw = HEADTRACKER_SBUS_CENTER_VALUE;
static bool headTrackerSbusPanRollTrackingInitialized;
static bool headTrackerSbusPanRollSafetyResetPending;
static bool headTrackerSbusTwinForm;
static bool headTrackerSbusNearVertical;
static int32_t headTrackerSbusPitchUsed;     // pitch of the form in use, from 992, within +-90 degrees
static uint8_t headTrackerSbusPanRollRejectedFrames;
static bool headTrackerSbusCenterCaptured;
static bool headTrackerSbusCenterCapturePending;
static bool headTrackerSbusCenterModeActive;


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


// A difference of two pan or roll positions, the short way round
static int32_t headTrackerSbusTurnDelta(int32_t delta)
{
    delta %= HEADTRACKER_SBUS_PAN_ROLL_PERIOD;
    if (delta > HEADTRACKER_SBUS_PAN_ROLL_HALF_PERIOD) {
        delta -= HEADTRACKER_SBUS_PAN_ROLL_PERIOD;
    } else if (delta < -HEADTRACKER_SBUS_PAN_ROLL_HALF_PERIOD) {
        delta += HEADTRACKER_SBUS_PAN_ROLL_PERIOD;
    }
    return delta;
}

// The same pan or roll raw value half a turn on
static uint16_t headTrackerSbusHalfTurnOn(uint16_t raw)
{
    return (raw - HEADTRACKER_SBUS_PAN_ROLL_MIN + HEADTRACKER_SBUS_PAN_ROLL_HALF_PERIOD) % HEADTRACKER_SBUS_PAN_ROLL_PERIOD +
        HEADTRACKER_SBUS_PAN_ROLL_MIN;
}

// Pan or roll position for a raw value, in input counts from its center,
// unwrapped to the turn nearest the current position, so the output does
// not jump when the head turns through the back.
static int32_t headTrackerSbusUnwrappedPosition(uint16_t raw, uint16_t centerRaw, int32_t currentPosition)
{
    const int32_t relative = headTrackerSbusCircularDelta(raw, centerRaw);
    int32_t turns = (currentPosition - relative) / HEADTRACKER_SBUS_PAN_ROLL_PERIOD;
    int32_t position = relative + turns * HEADTRACKER_SBUS_PAN_ROLL_PERIOD;
    if (position - currentPosition > HEADTRACKER_SBUS_PAN_ROLL_HALF_PERIOD) {
        position -= HEADTRACKER_SBUS_PAN_ROLL_PERIOD;
    } else if (currentPosition - position > HEADTRACKER_SBUS_PAN_ROLL_HALF_PERIOD) {
        position += HEADTRACKER_SBUS_PAN_ROLL_PERIOD;
    }
    // Bound it so that continuous rotation in one direction cannot overflow.
    return constrain(position, -INT16_MAX, INT16_MAX);
}

static void headTrackerSbusRecenterPanRoll(void)
{
    headTrackerSbusPanCenterRaw = headTrackerSbusPanRaw;
    headTrackerSbusRollCenter = headTrackerSbusRollRaw;
    headTrackerSbusPanPosition = 0;
    headTrackerSbusRollPosition = 0;
}

// Pan and roll are taken from where the goggles point, relative to the
// captured center, not added up frame by frame. Whatever happens at the
// extremes, looking back at the center gives the center again.
static void headTrackerSbusUpdatePanRoll(void)
{
    if (headTrackerSbusCenterCapturePending) {
        headTrackerSbusTiltCenter = headTrackerSbusTiltRaw;
        headTrackerSbusCenterCaptured = true;
        headTrackerSbusCenterCapturePending = false;
        headTrackerSbusRecenterPanRoll();
        headTrackerSbusPanRollTrackingInitialized = true;
        headTrackerSbusPanRollSafetyResetPending = false;
        headTrackerSbusTwinForm = false;
        headTrackerSbusNearVertical = false;
        headTrackerSbusPitchUsed = (int32_t)headTrackerSbusTiltRaw - HEADTRACKER_SBUS_CENTER_VALUE;
        headTrackerSbusPanRollRejectedFrames = 0;
        return;
    }

    if (!headTrackerSbusPanRollTrackingInitialized) {
        if (headTrackerSbusPanRollSafetyResetPending || headTrackerSbusCenterCaptured) {
            headTrackerSbusRecenterPanRoll();
        } else {
            // Before any center capture, the SBUS mid value is the center
            headTrackerSbusPanCenterRaw = HEADTRACKER_SBUS_CENTER_VALUE;
            headTrackerSbusRollCenter = HEADTRACKER_SBUS_CENTER_VALUE;
            headTrackerSbusPanPosition = headTrackerSbusCircularDelta(headTrackerSbusPanRaw, HEADTRACKER_SBUS_CENTER_VALUE);
            headTrackerSbusRollPosition = headTrackerSbusCircularDelta(headTrackerSbusRollRaw, HEADTRACKER_SBUS_CENTER_VALUE);
        }
        headTrackerSbusPanRollTrackingInitialized = true;
        headTrackerSbusPanRollSafetyResetPending = false;
        headTrackerSbusTwinForm = false;
        headTrackerSbusNearVertical = false;
        headTrackerSbusPitchUsed = (int32_t)headTrackerSbusTiltRaw - HEADTRACKER_SBUS_CENTER_VALUE;
        headTrackerSbusPanRollRejectedFrames = 0;
        return;
    }

    const bool flipGuard = headTrackerConfig()->sbus_dji_g3_fix;
    const int32_t pitch = (int32_t)headTrackerSbusTiltRaw - HEADTRACKER_SBUS_CENTER_VALUE;
    const int32_t panPosition = headTrackerSbusUnwrappedPosition(headTrackerSbusPanRaw, headTrackerSbusPanCenterRaw, headTrackerSbusPanPosition);
    // Roll is not counted in turns: no head rolls further than half a turn
    const int32_t rollPosition = headTrackerSbusCircularDelta(headTrackerSbusRollRaw, headTrackerSbusRollCenter);
    int32_t newPan = panPosition;
    int32_t newRoll = rollPosition;
    int32_t newPitch = pitch;
    bool twin = false;

    const int32_t twinLimit = HEADTRACKER_SBUS_TWIN_PITCH - (headTrackerSbusTwinForm ? HEADTRACKER_SBUS_TWIN_PITCH_HYSTERESIS : 0);
    const bool nearVertical = flipGuard && ABS(pitch) > twinLimit;
    if (nearVertical) {
        // The twin form: pan and roll half a turn on, pitch mirrored about 90
        // degrees (clamped to 90 below). Take the form nearer the output.
        const int32_t twinPan = headTrackerSbusUnwrappedPosition(headTrackerSbusHalfTurnOn(headTrackerSbusPanRaw),
            headTrackerSbusPanCenterRaw, headTrackerSbusPanPosition);
        const int32_t twinRoll = headTrackerSbusCircularDelta(headTrackerSbusHalfTurnOn(headTrackerSbusRollRaw), headTrackerSbusRollCenter);
        const int32_t sentCost = ABS(panPosition - headTrackerSbusPanPosition) + ABS(headTrackerSbusTurnDelta(rollPosition - headTrackerSbusRollPosition));
        const int32_t twinCost = ABS(twinPan - headTrackerSbusPanPosition) + ABS(headTrackerSbusTurnDelta(twinRoll - headTrackerSbusRollPosition));
        if (twinCost < sentCost) {
            twin = true;
            newPan = twinPan;
            newRoll = twinRoll;
            newPitch = (pitch > 0 ? 2 : -2) * HEADTRACKER_SBUS_QUARTER_TURN - pitch;
        }
    }
    if (flipGuard) {
        // Tilt never goes past straight up or down: no route over the top
        newPitch = constrain(newPitch, -HEADTRACKER_SBUS_QUARTER_TURN, HEADTRACKER_SBUS_QUARTER_TURN);
    }

    if (flipGuard && headTrackerSbusNearVertical && !nearVertical) {
        // Close to vertical pan is poorly defined and may have wandered by a
        // turn: on the way back down, take it the short way from the center.
        newPan = headTrackerSbusCircularDelta(headTrackerSbusPanRaw, headTrackerSbusPanCenterRaw);
    }

    // A jump too fast for a head is a glitch and is ignored, for a short
    // time only: one that lasts is real (the head was turned past vertical,
    // or the input was lost for a while).
    const bool implausibleStep = ABS(newPan - headTrackerSbusPanPosition) > HEADTRACKER_SBUS_PAN_ROLL_MAX_STEP ||
        ABS(headTrackerSbusTurnDelta(newRoll - headTrackerSbusRollPosition)) > HEADTRACKER_SBUS_PAN_ROLL_MAX_STEP;
    if (flipGuard && implausibleStep) {
        if (++headTrackerSbusPanRollRejectedFrames <= HEADTRACKER_SBUS_MAX_REJECTED_FRAMES) {
            return;
        }
        // The jump lasted, so it is real. Which way round it went is not
        // known: take pan the short way from the center, so turns are not
        // added up from a jump of about half a turn.
        newPan = twin ? headTrackerSbusCircularDelta(headTrackerSbusHalfTurnOn(headTrackerSbusPanRaw), headTrackerSbusPanCenterRaw)
                      : headTrackerSbusCircularDelta(headTrackerSbusPanRaw, headTrackerSbusPanCenterRaw);
    }

    headTrackerSbusTwinForm = twin;
    headTrackerSbusNearVertical = nearVertical;
    headTrackerSbusPitchUsed = newPitch;
    headTrackerSbusPanRollRejectedFrames = 0;
    headTrackerSbusPanPosition = newPan;
    headTrackerSbusRollPosition = newRoll;
}

// Head position on each axis, in input counts from center, before any ratio.
// Pan and roll may be more than half a turn when the head keeps turning.
static void headTrackerSbusGetPositions(int32_t position[HEADTRACKER_SBUS_AXIS_COUNT])
{
    const uint16_t tiltCenter = headTrackerSbusCenterCaptured ? headTrackerSbusTiltCenter : HEADTRACKER_SBUS_CENTER_VALUE;
    position[HEADTRACKER_SBUS_AXIS_PAN] = headTrackerSbusPanPosition;
    // Tilt is the pitch of the form in use, never past straight up or down
    position[HEADTRACKER_SBUS_AXIS_TILT] = headTrackerSbusPitchUsed + HEADTRACKER_SBUS_CENTER_VALUE - tiltCenter;
    position[HEADTRACKER_SBUS_AXIS_ROLL] = headTrackerSbusRollPosition;
}

// SBUS output values: position times ratio, clamped at full travel
static void headTrackerSbusGetOutputValues(uint16_t value[HEADTRACKER_SBUS_AXIS_COUNT])
{
    const float ratios[HEADTRACKER_SBUS_AXIS_COUNT] = {
        headTrackerConfig()->pan_ratio, headTrackerConfig()->tilt_ratio, headTrackerConfig()->roll_ratio
    };
    int32_t position[HEADTRACKER_SBUS_AXIS_COUNT];
    headTrackerSbusGetPositions(position);
    for (int i = 0; i < HEADTRACKER_SBUS_AXIS_COUNT; i++) {
        const float scaledValue = HEADTRACKER_SBUS_CENTER_VALUE + position[i] * ratios[i];
        value[i] = constrainf(scaledValue + 0.5f, HEADTRACKER_SBUS_OUT_MIN, HEADTRACKER_SBUS_OUT_MAX);
    }
}

// Common head tracker range, before the ratio: the common code applies the
// ratio and clamps. Left unclamped so a ratio below 1 can still reach full
// travel for a head turned further than half a turn.
static int headTrackerSbusToHeadTrackerRange(int32_t position)
{
    return position * (HEADTRACKER_RANGE_MAX - HEADTRACKER_RANGE_MIN + 1) / (2 * HEADTRACKER_SBUS_HALF_TURN);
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

// Task context: take one sample of the three raw values (SBUS scale)
static void headTrackerSbusProcessSample(uint16_t panRaw, uint16_t tiltRaw, uint16_t rollRaw, timeUs_t sampleTimeUs)
{
    const uint8_t panChannel = headTrackerConfig()->pan_channel;
    const uint8_t tiltChannel = headTrackerConfig()->tilt_channel;
    const uint8_t rollChannel = headTrackerConfig()->roll_channel;
    if (panChannel != headTrackerSbusTrackedPanChannel || tiltChannel != headTrackerSbusTrackedTiltChannel ||
        rollChannel != headTrackerSbusTrackedRollChannel) {
        // Tracked channels are 0 until the first frame. If the assignment is
        // changed later (from the CLI or Configurator), take the first sample
        // of the new channels as the center, tilt included, rather than
        // jumping to their absolute position or measuring tilt from the old
        // channel's center.
        const bool firstFrame = headTrackerSbusTrackedPanChannel == 0;
        headTrackerSbusTrackedPanChannel = panChannel;
        headTrackerSbusTrackedTiltChannel = tiltChannel;
        headTrackerSbusTrackedRollChannel = rollChannel;
        headTrackerSbusResetMinMax();
        headTrackerSbusPanRollTrackingInitialized = false;
        headTrackerSbusPanRollSafetyResetPending = !firstFrame;
        if (!firstFrame) {
            headTrackerSbusCenterCapturePending = true;
        }
    }

    headTrackerSbusPanRaw = panRaw;
    headTrackerSbusTiltRaw = tiltRaw;
    headTrackerSbusRollRaw = rollRaw;

    headTrackerSbusPanMin = MIN(headTrackerSbusPanMin, headTrackerSbusPanRaw);
    headTrackerSbusPanMax = MAX(headTrackerSbusPanMax, headTrackerSbusPanRaw);
    headTrackerSbusTiltMin = MIN(headTrackerSbusTiltMin, headTrackerSbusTiltRaw);
    headTrackerSbusTiltMax = MAX(headTrackerSbusTiltMax, headTrackerSbusTiltRaw);
    headTrackerSbusRollMin = MIN(headTrackerSbusRollMin, headTrackerSbusRollRaw);
    headTrackerSbusRollMax = MAX(headTrackerSbusRollMax, headTrackerSbusRollRaw);
    headTrackerSbusMinMaxValid = true;

    headTrackerSbusUpdatePanRoll();

    int32_t position[HEADTRACKER_SBUS_AXIS_COUNT];
    headTrackerSbusGetPositions(position);
    headTrackerSbusDevice.pan = headTrackerSbusToHeadTrackerRange(position[HEADTRACKER_SBUS_AXIS_PAN]);
    headTrackerSbusDevice.tilt = headTrackerSbusToHeadTrackerRange(position[HEADTRACKER_SBUS_AXIS_TILT]);
    headTrackerSbusDevice.roll = headTrackerSbusToHeadTrackerRange(position[HEADTRACKER_SBUS_AXIS_ROLL]);
    headTrackerSbusDevice.expires = sampleTimeUs + HEADTRACKER_SBUS_SAMPLE_TIMEOUT_US;
}

// Task context: decode the most recent complete frame, if there is one.
static void headTrackerSbusUpdateFromUart(void)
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

    // An SBUS frame has 16 channels: a higher channel setting is reported in
    // the status (see sbusHeadTrackerGetStatus) instead of silently giving no input
    headTrackerSbusChannelOutOfRange = headTrackerConfig()->pan_channel > 16 ||
        headTrackerConfig()->tilt_channel > 16 || headTrackerConfig()->roll_channel > 16;
    if (headTrackerSbusChannelOutOfRange) {
        return;
    }

    headTrackerSbusProcessSample(
        headTrackerSbusGetChannel(&frame.channels, headTrackerConfig()->pan_channel),
        headTrackerSbusGetChannel(&frame.channels, headTrackerConfig()->tilt_channel),
        headTrackerSbusGetChannel(&frame.channels, headTrackerConfig()->roll_channel),
        frameTimeUs);
}

// Receiver channel value in us converted to the SBUS scale (inverse of
// sbusDecodeChannelValue()): 1000 us is 192, 1500 us is 992, 2000 us is 1792.
static uint16_t headTrackerSbusRxChannelRaw(uint8_t channel)
{
    const int32_t us = rxGetChannelValue(channel - 1);
    return constrain((us - 880) * 8 / 5, 0, 2047);
}

// Task context: one sample per new receiver frame, while the receiver is
// receiving and not in failsafe.
static void headTrackerSbusUpdateFromRx(void)
{
    const uint32_t frameCount = rxGetProcessedFrameCount();
    if (frameCount == headTrackerSbusRxFrameCount) {
        return;
    }
    headTrackerSbusRxFrameCount = frameCount;
    headTrackerSbusFramesReceived++;

    const uint8_t channels[HEADTRACKER_SBUS_AXIS_COUNT] = {
        headTrackerConfig()->pan_channel, headTrackerConfig()->tilt_channel, headTrackerConfig()->roll_channel
    };
    for (int i = 0; i < HEADTRACKER_SBUS_AXIS_COUNT; i++) {
        if (channels[i] < 1 || channels[i] > rxRuntimeConfig.channelCount) {
            return;
        }
    }
    if (!rxIsReceivingSignal() || !rxAreFlightChannelsValid() || failsafeIsActive()) {
        headTrackerSbusFramesFailsafe++;
        headTrackerSbusDevice.expires = 0;
        return;
    }

    headTrackerSbusFramesAccepted++;
    headTrackerSbusProcessSample(headTrackerSbusRxChannelRaw(channels[0]), headTrackerSbusRxChannelRaw(channels[1]),
        headTrackerSbusRxChannelRaw(channels[2]), micros());
}

static bool headTrackerSbusUsesRx(void)
{
    return headTrackerSbusDeviceType == HEADTRACKER_RX_CHANNELS;
}

// The type is taken at boot: after a change of headtracker_type the input
// stops until the next reboot (saving in the Configurator reboots).
static bool headTrackerSbusIsActive(void)
{
    return headTrackerSbusStarted && headTrackerConfig()->devType == headTrackerSbusDeviceType;
}

static void headTrackerSbusUpdate(void)
{
    if (!headTrackerSbusIsActive()) {
        return;
    }
    if (headTrackerSbusUsesRx()) {
        headTrackerSbusUpdateFromRx();
    } else {
        headTrackerSbusUpdateFromUart();
    }
}

// A sample is valid until it expires. An expired one is retired, so that the
// 32-bit time compare cannot make it look recent again after a long outage.
static bool headTrackerSbusIsInputValid(void)
{
    if (!headTrackerSbusDevice.expires) {
        return false;
    }
    if (!headTrackerSbusIsActive() || cmpTimeUs(micros(), headTrackerSbusDevice.expires) >= 0 ||
        (headTrackerSbusUsesRx() && (!rxIsReceivingSignal() || failsafeIsActive()))) {
        headTrackerSbusDevice.expires = 0;
        return false;
    }
    return true;
}

static bool headTrackerSbusIsValid(const headTrackerDevice_t *device)
{
    UNUSED(device);
    return headTrackerSbusIsInputValid();
}

static void headTrackerSbusProcess(headTrackerDevice_t *device, timeUs_t currentTimeUs)
{
    UNUSED(device);
    UNUSED(currentTimeUs);

    // The center is taken on every change of the mode, on and off, so each
    // flip of a toggle switch recenters. A request is taken with the next
    // valid frame, so one made while the input is lost, even a quick tap,
    // applies when the input returns.
    const bool centerModeActive = IS_RC_MODE_ACTIVE(BOXHEADTRACKERCENTER);
    if (centerModeActive != headTrackerSbusCenterModeActive) {
        headTrackerSbusCenterCapturePending = true;
    }
    headTrackerSbusCenterModeActive = centerModeActive;

    headTrackerSbusUpdate();
    headTrackerSbusIsInputValid();  // retires an expired sample
}

static headTrackerDevType_e headTrackerSbusGetDeviceType(const headTrackerDevice_t *device)
{
    UNUSED(device);
    return headTrackerSbusDeviceType;
}

static bool headTrackerSbusIsReady(const headTrackerDevice_t *device)
{
    UNUSED(device);
    return headTrackerSbusIsActive();
}

static const headTrackerVTable_t headTrackerSbusVTable = {
    .process = headTrackerSbusProcess,
    .getDeviceType = headTrackerSbusGetDeviceType,
    .isReady = headTrackerSbusIsReady,
    .isValid = headTrackerSbusIsValid,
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
        headTrackerConfig()->pan_channel, headTrackerConfig()->tilt_channel, headTrackerConfig()->roll_channel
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
    status->configError = headTrackerSbusChannelOutOfRange ? HEADTRACKER_SBUS_ERROR_CHANNEL_ABOVE_16 : HEADTRACKER_SBUS_ERROR_NONE;
}

bool sbusHeadTrackerGetOutput(uint8_t channel[HEADTRACKER_SBUS_AXIS_COUNT], uint16_t value[HEADTRACKER_SBUS_AXIS_COUNT])
{
    // Called from the servo task, which may run faster than the head tracker
    // task: decode any new frame here too to keep output latency low.
    headTrackerSbusUpdate();

    const bool valid = headTrackerSbusIsInputValid();
    if (channel) {
        channel[HEADTRACKER_SBUS_AXIS_PAN] = headTrackerConfig()->pan_channel;
        channel[HEADTRACKER_SBUS_AXIS_TILT] = headTrackerConfig()->tilt_channel;
        channel[HEADTRACKER_SBUS_AXIS_ROLL] = headTrackerConfig()->roll_channel;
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


bool sbusHeadTrackerIsPortUsable(const serialPortConfig_t *portConfig)
{
    if (!portConfig || portConfig->functionMask != FUNCTION_SBUS_HEADTRACKER) {
        return false;
    }
#if defined(RP2350)
    // UART3 and UART4 are PIO UARTs, which only do 8N1
    if (portConfig->identifier == SERIAL_PORT_USART3 || portConfig->identifier == SERIAL_PORT_USART4) {
        return false;
    }
#endif
    // Hardware UARTs only: software serial and USB VCP cannot receive SBUS
    return portConfig->identifier >= SERIAL_PORT_USART1 && portConfig->identifier <= SERIAL_PORT_USART8;
}

bool sbusHeadTrackerInit(void)
{
    const headTrackerDevType_e type = headTrackerConfig()->devType;
    if (type == HEADTRACKER_SBUS) {
        const serialPortConfig_t *portConfig = findSerialPortConfig(FUNCTION_SBUS_HEADTRACKER);
        if (!sbusHeadTrackerIsPortUsable(portConfig) || findNextSerialPortConfig(FUNCTION_SBUS_HEADTRACKER)) {
            return false;   // no usable port, or more than one: the function is for one port
        }

        // Opened RX+TX so the servo SBUS output can share this UART (see servo_sbus.c)
        headTrackerSbusPort = openSerialPort(portConfig->identifier, FUNCTION_SBUS_HEADTRACKER,
            headTrackerSbusReceive, NULL,
            headTrackerConfig()->sbus_fast ? SBUS_BAUDRATE_FAST : SBUS_BAUDRATE,
            MODE_RXTX,
            SBUS_PORT_OPTIONS | (headTrackerConfig()->sbus_inverted ? SERIAL_INVERTED : SERIAL_NOT_INVERTED));
        if (!headTrackerSbusPort) {
            return false;
        }
    } else if (type == HEADTRACKER_RX_CHANNELS) {
        headTrackerSbusRxFrameCount = rxGetProcessedFrameCount();
    } else {
        return false;
    }

    headTrackerSbusDeviceType = type;
    headTrackerSbusStarted = true;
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
