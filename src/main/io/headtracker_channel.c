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
 * Head tracking from three channels. Two headtracker_type values:
 *   DJI_RC   reads three receiver channels (DJI RC FPV3, ELRS or any receiver).
 *   SBUS     reads a head tracker's SBUS output on a hardware UART that the user
 *            assigns with "serial N HEADTRACKER_SBUS" (function bit 13). RX only.
 *            The air unit sends SBUS flipped, so RX must flip it back: F7/H7
 *            do that on their own, F4/AT32 need a hardware inverter on that UART.
 *            headtracker_sbus_mode sets the speed (STANDARD or FAST). Its
 *            _INVERTED values are only for a signal already flipped before
 *            the FC, as with serialrx_inverted.
 * Yaw, pitch and roll become pan, tilt and roll in -2048..2047, read by the servo
 * mixer (INPUT_HEADTRACKER_*) and the serial gimbal like the other headtrackers.
 */

#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include <string.h>

#include "platform.h"

#ifdef USE_HEADTRACKER

#include "build/atomic.h"
#include "build/debug.h"
#include "common/maths.h"
#include "common/utils.h"
#include "config/parameter_group_ids.h"
#include "drivers/gimbal_common.h"
#include "drivers/headtracker_common.h"
#include "drivers/io.h"
#include "drivers/nvic.h"
#include "drivers/serial.h"
#if !defined(SITL_BUILD)
#include "drivers/serial_uart.h"
#endif
#include "drivers/time.h"
#include "fc/config.h"
#include "fc/rc_modes.h"
#include "flight/failsafe.h"
#include "flight/mixer_profile.h"
#include "flight/servos.h"
#include "io/headtracker_channel.h"
#include "rx/rx.h"
#include "rx/sbus_channels.h"

#include "settings_generated.h"

PG_REGISTER_WITH_RESET_TEMPLATE(headTrackerChannelConfig_t, headTrackerChannelConfig, PG_HEADTRACKER_CHANNEL_CONFIG, 0);

PG_RESET_TEMPLATE(headTrackerChannelConfig_t, headTrackerChannelConfig,
    .pitch_channel = SETTING_HEADTRACKER_PITCH_CHANNEL_DEFAULT,
    .yaw_channel = SETTING_HEADTRACKER_YAW_CHANNEL_DEFAULT,
    .roll_channel = SETTING_HEADTRACKER_ROLL_CHANNEL_DEFAULT,
    .sbus_mode = SETTING_HEADTRACKER_SBUS_MODE_DEFAULT,
    .reverse = SETTING_HEADTRACKER_REVERSE_DEFAULT,
);

#define HT_CIRCLE           4096                    // one turn of the goggles' angle
#define HT_MAX_STEP         256                     // output change per new sample: full travel in about 0.3 s
#define HT_FOLLOW_GAIN      1.5f                    // roll: this times the head's twist; pan and roll: this times its whole rotation, less when steep
#define HT_GOGGLES_STEP     4                       // the goggles' angle steps (about 0.35 deg): a smaller turn is not taken as one
#define HT_FOLLOW_SLACK     7                       // plus this per 20 ms (about 3 deg per 0.1 s), so a lagging camera meets a still head within 2 s
#define HT_SLACK_STEP_US    20000                   // the time HT_FOLLOW_SLACK is for: one task run
#define HT_GAP_US           100000                  // a longer gap is signal loss (SBUS) or brings a repeat (DJI_RC)
#define HT_UPRIGHT_WEIGHT   4                       // of the goggles' two forms, prefer the one with roll upright
#define HT_REFS             3                       // last good frames a new one is checked against: two bad frames in a row cannot replace them all
#define HT_RAMP_STEP        22                      // after bad frames the camera catches up at up to 9.7 deg per 0.1 s beyond the head (the swing check is 10)
#define HT_BAD_STEP         (HT_CIRCLE / 8)         // no head turns 45 deg between two samples: such a frame is bad
#define HT_NO_HEAD          15                      // that many new frames (0.3 s) without a head position: head tracking doesn't run in the goggles
#define HT_MAX_DECEL        (8000.0f * HT_CIRCLE / 360 / 1e12f)   // no head stops faster than 8000 deg/s/s (per us per us)
#define HT_MAX_RATE         (1000.0f * HT_CIRCLE / 360 / 1e6f)    // no head turns faster than 1000 deg/s (per us): such a step comes from a bad frame
#define HT_SBUS_FLAGS       (SBUS_FRAME_SIZE - 2)   // flags byte, after the 22 channel bytes

static const float rad = 2 * M_PIf / HT_CIRCLE;    // one count in radians

typedef struct {
    int32_t angle;      // unwrapped measurement
    int16_t lastRaw;
    int16_t output;     // what the servos and the gimbal see
    uint8_t channel;    // the channel that angle was measured on
    bool started;
    bool catchUp;       // after a start or recenter: full step limit until the output gets there
} htAxis_t;

static int16_t goodFrame[HT_REFS][3];  // the goggles' last different frames that the head can have made
static timeUs_t goodFrameUs;
static bool htRamp;             // catching up after frames taken where the head was turning to: at HT_RAMP_STEP, not at once
static bool htUpright;          // on the way to the upright form the goggles send: straight there, no other form
static timeUs_t goodStepUs;             // when the last good new frame came
static float headRate[3];               // the head's turn rate then, less what the fastest stop takes off (per us)
static timeUs_t lastSampleUs;           // when the last new sample came: the slack is per time, not per sample
static uint8_t lastRxSample; // DJI_RC: INAV's receiver sample count at the last task run
static uint8_t lastRxFrame;  // DJI_RC: and its new frame count
static uint8_t noHeadFrames;            // new frames in a row without a head position
static uint8_t panStart;                // after that: so many more good frames set the center of pan
static htAxis_t axes[3];                                // pan, tilt, roll
static headTrackerDevType_e htType = HEADTRACKER_NONE;  // set once the backend works
static bool htValid;
static bool prevRecenter;
static bool recenterPending;                            // an edge that waits: tracking is paused, or a bad frame is held

// SBUS receiver. The ISR fills frame and sets frameDone; the task copies it with that interrupt held off and clears frameDone.
static struct {
    uint8_t position;                   // next byte in buffer: 0 waits for the begin byte, SBUS_FRAME_SIZE for the next gap
    uint8_t buffer[SBUS_FRAME_SIZE];
    timeUs_t lastByteUs;
    timeDelta_t gapUs;
    uint8_t frame[SBUS_FRAME_SIZE];
    timeUs_t frameUs;                   // receive time of frame
    volatile bool frameDone;
} sbusRx;
static uint8_t sbusFrame[SBUS_FRAME_SIZE];  // last frame taken by the task
static timeUs_t sbusFrameUs;
static int16_t sbusPose[3];                 // its angles, to tell a repeat; none after a pause
static bool sbusAlive;                      // a good frame arrived and has not timed out since

static void htSbusReceive(uint16_t c, void *data)
{
    UNUSED(data);
    const timeUs_t now = micros();
    // A quiet line ends any frame, as in rx/sbus.c.
    if (cmpTimeUs(now, sbusRx.lastByteUs) >= sbusRx.gapUs) {
        sbusRx.position = 0;
    }
    sbusRx.lastByteUs = now;

    if (sbusRx.position == SBUS_FRAME_SIZE || (sbusRx.position == 0 && c != SBUS_FRAME_BEGIN_BYTE)) {
        return;
    }
    sbusRx.buffer[sbusRx.position++] = c;
    if (sbusRx.position == SBUS_FRAME_SIZE) {
        // End bytes accepted by rx/sbus.c: 0x00, 0x08 and 0x04/0x14/0x24/0x34.
        const uint8_t end = sbusRx.buffer[SBUS_FRAME_SIZE - 1];
        // Always the newest frame, but a failsafe frame stays until the task has seen it.
        const bool failsafeWaits = sbusRx.frameDone && (sbusRx.frame[HT_SBUS_FLAGS] & SBUS_FLAG_FAILSAFE_ACTIVE);
        if ((end == 0x00 || end == 0x08 || (end & 0xCF) == 0x04) && !failsafeWaits) {
            memcpy(sbusRx.frame, sbusRx.buffer, SBUS_FRAME_SIZE);
            sbusRx.frameUs = now;
            sbusRx.frameDone = true;
        }
    }
}

// Head angle of a pulse. A pulse outside 1000..2000 us is not a new turn.
static int16_t htAngle(int us)
{
    return constrain(scaleRange(us, PWM_RANGE_MIN, PWM_RANGE_MAX, HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX),
                     HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX);
}

// The same of SBUS channel 1..16: 11 bits each, little-endian, packed after the sync byte.
static int16_t htSbusAngle(uint8_t channel)
{
    const unsigned bit = (channel - 1) * 11;
    const uint8_t *p = &sbusFrame[1 + bit / 8];
    return htAngle(sbusDecodeChannelValue(((p[0] | p[1] << 8 | p[2] << 16) >> (bit % 8)) & 0x7FF, false));
}

static bool htLinkOk(void)
{
    if (htType == HEADTRACKER_SBUS) {
        return sbusAlive && cmpTimeUs(micros(), sbusFrameUs) <= HT_GAP_US;
    }
    // rxIsReceivingSignal() drops at once on RX loss; failsafe starts only after its delay.
    return rxIsReceivingSignal() && rxAreFlightChannelsValid() && !failsafeIsActive();
}

// Takes a new frame from the ISR, if there is one (newSample), and tells whether the link is up. After a start, a timeout or a
// failsafe frame, a first good frame only brings it back, so the output restarts from neutral even if the task missed the gap.
static bool htSbusTakeFrame(bool *newSample)
{
    bool up = sbusAlive;
    ATOMIC_BLOCK(NVIC_PRIO_SERIALUART) {
        if (sbusRx.frameDone) {
            *newSample = true;
            up = up && cmpTimeUs(sbusRx.frameUs, sbusFrameUs) <= HT_GAP_US;
            memcpy(sbusFrame, sbusRx.frame, SBUS_FRAME_SIZE);
            sbusFrameUs = sbusRx.frameUs;
            sbusAlive = !(sbusFrame[HT_SBUS_FLAGS] & SBUS_FLAG_FAILSAFE_ACTIVE);
            sbusRx.frameDone = false;
        }
    }
    sbusAlive = htLinkOk();     // once down it stays down until the next frame: the clock wraps, and an old frame would look fresh again
    return up && sbusAlive;
}

// 1000 and 2000 us are the same head angle: the shortest way round.
// On an ordinary RC channel a full-range jump becomes a 1-count step.
static int32_t htShortWay(int32_t step)
{
    return ((step % HT_CIRCLE) + HT_CIRCLE * 3 / 2) % HT_CIRCLE - HT_CIRCLE / 2;
}

// How far one orientation (yaw, pitch, roll) is from another, in radians.
static float htTurnBetween(const int16_t a[3], const int16_t b[3])
{
    float q[2][4];
    for (int i = 0; i < 2; i++) {
        const int16_t *e = i ? b : a;
        const float cy = cos_approx(e[0] * rad / 2), sy = sin_approx(e[0] * rad / 2);
        const float cp = cos_approx(e[1] * rad / 2), sp = sin_approx(e[1] * rad / 2);
        const float cr = cos_approx(e[2] * rad / 2), sr = sin_approx(e[2] * rad / 2);
        q[i][0] = cr * cp * cy + sr * sp * sy;
        q[i][1] = sr * cp * cy - cr * sp * sy;
        q[i][2] = cr * sp * cy + sr * cp * sy;
        q[i][3] = cr * cp * sy - sr * sp * cy;
    }
    return 2 * acos_approx(MIN(fabsf(q[0][0] * q[1][0] + q[0][1] * q[1][1] + q[0][2] * q[1][2] + q[0][3] * q[1][3]), 1));
}

// The head axes the gimbal has, as bits: 1 pan, 2 tilt, 4 roll. A 3-axis gimbal is built pan, roll,
// tilt (see the docs): a servo mixer rule for roll tells it from a 2-axis one. A serial gimbal (the
// Walksnail GM series) has no rules and all three axes, built that way too: it counts once it started
// at boot and has the GIMBAL HEADTRACKER mode assigned, so it can follow the head.
static uint8_t htMixedAxes(void)
{
    uint8_t mixed = 0;
#ifdef USE_SERIAL_GIMBAL
    mixed = gimbalCommonIsReady(gimbalCommonDevice()) && isModeActivationConditionPresent(BOXGIMBALHTRK) ? 7 : 0;
#endif
    for (int i = 0; i < MAX_SERVO_RULES && customServoMixers(i)->rate != 0; i++) {
        const uint8_t input = customServoMixers(i)->inputSource;
        if (input >= INPUT_HEADTRACKER_PAN && input <= INPUT_HEADTRACKER_ROLL) {
            mixed |= 1 << (input - INPUT_HEADTRACKER_PAN);
        }
    }
    return mixed;
}

// The goggles' yaw, pitch, roll (Z-Y-X) as the pan, tilt, roll of a pan, roll, tilt gimbal (Z-X-Y):
// the same head pose, smooth through straight up and down and over the top.
static int8_t htOver;       // 3-axis: past 90 deg of raw roll the head has tilted over the top (1) or rolled over (-1)
static float htTiltOver;    // The Judge: a roll, tilt gimbal past 90 deg roll goes on upside down (0), or tilt over the top (+-pi: which way)

static bool htPanRollTilt(int16_t pose[3], bool noPan)
{
    const float sy = sin_approx(pose[0] * rad), cy = cos_approx(pose[0] * rad);
    const float sp = sin_approx(pose[1] * rad), cp = cos_approx(pose[1] * rad);
    float sr = sin_approx(pose[2] * rad), cr = cos_approx(pose[2] * rad);
    const float least = sqrtf(MAX(0.25f - sq(sp), 0));      // the gaze's part in tilt's plane at 60 deg of gimbal roll
    if (!noPan) {
        // 3-axis gimbals roll to 60 deg. With the head rolled further, roll waits there, and pan and tilt keep the camera on
        // what the head looks at: the exact angles would turn pan and tilt half round as the head rolls past 90. Rolled over
        // and then pitched more than 30 deg, the camera goes to the exact angles bit by bit, or a small nod would swing it.
        const float end = least / MAX(cp, 0.5f);    // the raw roll's cosine there
        htOver = cr >= 0 ? 0 : htOver > 0 || sq(sp) > (htOver ? 0.95f : 0.25f) ? 1 : -1;
        const float c = htOver > 0 ? MIN(cr, -end) : MAX(cr, end) + MIN(cr, 0) * MAX(sq(sp) - 0.25f, 0) / 0.7f;
        sr = c != cr ? copysignf(sqrtf(1 - sq(c)), htOver < 0 && axes[2].started ? axes[2].lastRaw : sr) : sr;   // a start takes the head's side
        cr = c;
    }
    pose[0] = lrintf(atan2_approx(sy * cr - cy * sp * sr, cy * cr + sy * sp * sr) / rad);
    // Without pan (a roll, tilt gimbal), tilt past 60 deg roll leans toward level: near 90 it swings on any small turn.
    pose[1] = lrintf(atan2_approx(sp, copysignf(MAX(fabsf(cp * cr), least), cp * cr)) / rad);
    pose[2] = lrintf(atan2_approx(cp * sr, sqrtf(sp * sp + cp * cp * cr * cr)) / rad);
    const bool goOn = noPan && cr < 0;     // past 90 deg roll the Judge's route goes on, also across a restart
    if (!goOn) {
        htTiltOver = sq(sp) < 0.125f ? 0 : copysignf(M_PIf, sp);
    } else {
        // The Judge: past 90 deg roll the form nearer at 90 (upside down within 20.7 deg of level, made by the twin below),
        // its jump at 90 spread over the next roll: 60 deg for a 90 deg jump, less for smaller ones (60 x (jump / 90)^2).
        const float t0 = atan2_approx(sp, least), jt = 2 * t0 - htTiltOver;
        const float k = constrainf(1 - (M_PIf / 2 - acos_approx(-cr)) / MAX(M_PIf / 3 * MIN(1, sq(jt * 2 / M_PIf)), 0.01f), 0, 1);
        pose[1] += lrintf(jt * k / rad);
        pose[2] += !htTiltOver ? lrintf(copysignf(2 * atan2_approx(ABS(sp), cp), sr) * k / rad) : 0;
    }
    // The Judge's form without pan: past 90 deg roll the other one (tilt + 180, roll 180 - roll) where tilt would turn round
    // since the last sample, so roll goes on.
    if (noPan && (goOn || (axes[1].started && !htUpright)) && ABS(htShortWay(pose[1] - axes[1].lastRaw)) > HT_CIRCLE / 4) {
        pose[0] += HT_CIRCLE / 2;
        pose[1] += HT_CIRCLE / 2;
        pose[2] = HT_CIRCLE / 2 - pose[2];
    }
    return goOn;
}

static void htProcess(headTrackerDevice_t *dev, timeUs_t now)
{
    const headTrackerChannelConfig_t *chCfg = headTrackerChannelConfig();
    const bool sbus = htType == HEADTRACKER_SBUS;
    const uint8_t channel[3] = { chCfg->yaw_channel, chCfg->pitch_channel, chCfg->roll_channel };
    const uint8_t channelCount = sbus ? 16 : rxRuntimeConfig.channelCount;

    // DJI_RC: a sample is each run of INAV's receiver code since the last task run: each frame,
    // and every 100 ms without one a repeat of the last values.
    bool newSample = !sbus && rxGetSampleIndex() != lastRxSample;
    lastRxSample = rxGetSampleIndex();
    const bool linkOk = sbus ? htSbusTakeFrame(&newSample) : htLinkOk();

    // SBUS only: with DJI_RC a receiver channel that counts the other way is reversed in the radio.
    const uint8_t reverse = sbus ? chCfg->reverse : 0;      // axis bits: 1 pan, 2 tilt, 4 roll
    int16_t pose[3];
    bool allOn = true, tracking = true;                     // every axis has a channel, every axis has started
    for (int i = 0; i < 3; i++) {
        htAxis_t *a = &axes[i];
        if (a->channel != channel[i]) {
            // Another channel is another measurement: never unwrap across the two.
            a->channel = channel[i];
            a->angle = a->lastRaw;      // starts at the channel's own center
            a->started = false;
        }
        // An axis without a channel, or with one above what the active source carries, always looks straight ahead.
        const bool on = channel[i] != 0 && channel[i] <= channelCount;
        pose[i] = !on ? 0 : sbus ? htSbusAngle(channel[i]) : htAngle(rxGetChannelValue(channel[i] - 1));
        DEBUG_SET(DEBUG_HEADTRACKING, i, pose[i]);          // as the tracker sends it: to check its directions
        if (reverse & (1 << i)) {
            pose[i] = htShortWay(-pose[i]);                 // to the standard signs, before any of the maths below
        }
        allOn = allOn && on;
        tracking = tracking && a->started;
    }
    DEBUG_SET(DEBUG_HEADTRACKING, 3, sbusFrame[HT_SBUS_FLAGS]);
    if (newSample) {
        // A goggles frame flagged signal loss repeats old data: it counts only if an angle changed, or as the first one after a pause.
        newSample = !(sbusFrame[HT_SBUS_FLAGS] & SBUS_FLAG_SIGNAL_LOSS) || memcmp(pose, sbusPose, sizeof(pose)) != 0;
        memcpy(sbusPose, pose, sizeof(pose));
    }
    // Only a new frame, not a repeat, can end the hold of a bad frame (below).
    const bool newFrame = sbus ? newSample : rxGetFrameIndex() != lastRxFrame;
    lastRxFrame = rxGetFrameIndex();

    // No head pitches 180 deg: 1000 us there is a bad frame, or head tracking doesn't run in the goggles (DJI sends 1000 on
    // all three channels for some 10 s after they are switched on). When it lasts, wait at the center.
    const bool noHead = pose[1] == HEADTRACKER_RANGE_MIN;
    noHeadFrames = noHead ? MIN(noHeadFrames + (linkOk && newFrame), HT_NO_HEAD) : 0;
    panStart = noHeadFrames == HT_NO_HEAD ? HT_REFS : panStart;
    htValid = headTrackerConfig()->devType == htType && linkOk && !(noHead && (!axes[1].started || noHeadFrames == HT_NO_HEAD));
    // The slack for the time since the last sample, so a slower stream catches up as fast, in
    // bigger steps. A gap counts for at most HT_GAP_US, so one step stays small (also
    // the first sample after a long pause, when the time difference may have wrapped).
    const int32_t slack = newSample ? lrintf(HT_FOLLOW_SLACK * (float)constrain(cmpTimeUs(now, lastSampleUs), 0, HT_GAP_US) / HT_SLACK_STEP_US) : HT_FOLLOW_SLACK;
    lastSampleUs = newSample ? now : lastSampleUs;

    // Any edge of HEADTRACKER RECENTER makes the current angle the center. An edge
    // while tracking is paused, even a quick tap, is kept and applied on resume.
    const bool recenter = IS_RC_MODE_ACTIVE(BOXHEADTRACKERRECENTER);
    recenterPending = recenterPending || recenter != prevRecenter;
    prevRecenter = recenter;

    if (!htValid) {
        // Paused: exactly neutral until the next sample. The centers stay.
        for (int i = 0; i < 3; i++) {
            axes[i].started = axes[i].catchUp = false;
            axes[i].output = 0;
        }
        htRamp = false;
        sbusPose[0] = HT_CIRCLE;    // no angle: the next goggles frame counts as new
        dev->pan = dev->tilt = dev->roll = 0;
        return;
    }

    // A bad frame coasts on as far as the head is sure to have turned since the last good one, even
    // stopping as fast as a head can, so the camera doesn't stop and then jump.
    const float t = cmpTimeUs(now, goodStepUs);
    int16_t coast[3], ahead[3];
    int32_t turned[3];
    for (int i = 0; i < 3; i++) {
        coast[i] = htShortWay(goodFrame[0][i] + lrintf(copysignf(MAX(0, fabsf(headRate[i]) * t - HT_MAX_DECEL * t * t / 2), headRate[i])));
        // Or it turned on as fast, at most half a turn. After the hold time that rate is old news.
        turned[i] = t > MS2US(MAX_INVALID_RX_PULSE_TIME) ? 0 : constrain(lrintf(headRate[i] * t), -HT_CIRCLE / 2, HT_CIRCLE / 2);
        ahead[i] = htShortWay(goodFrame[0][i] + turned[i]);
    }
    // A frame in which the head would have turned more than 45 deg since all of the last
    // good ones is not the head (two bad frames may have passed as good). Like INAV with a bad
    // receiver value, keep the last good one, for at most MAX_INVALID_RX_PULSE_TIME; after that
    // the next new frame is judged again, so a held bad frame alone never moves the camera.
    // A new frame near where the head would be had it turned on as fast is the head (bad frames
    // in a fast turn).
    bool far = tracking && htTurnBetween(coast, pose) > HT_BAD_STEP * rad;   // an axis that is off counts as straight ahead and level
    for (int k = 0; k < HT_REFS; k++) {
        far = far && htTurnBetween(goodFrame[k], pose) > HT_BAD_STEP * rad;
    }
    const bool bad = noHead || (far && (!newFrame || htTurnBetween(ahead, pose) > HT_BAD_STEP * rad));
    float limit = (bad && htRamp ? 0 : htTurnBetween(goodFrame[0], pose) / rad) + slack;    // camera turn allowed this sample, counts: the head's, which a bad frame doesn't show
    const bool hold = bad && (noHead || !newFrame || cmpTimeUs(now, goodFrameUs) <= MS2US(MAX_INVALID_RX_PULSE_TIME));
    const bool setZero = recenterPending && !hold;      // the head may be elsewhere: a recenter waits for the next good frame
    recenterPending = recenterPending && hold;
    const bool panZero = newFrame && !hold && panStart > 0;
    panStart -= panZero;
    if (hold) {
        pose[0] = coast[0];
        pose[1] = ABS(htShortWay(pose[1] - coast[1])) > HT_BAD_STEP ? coast[1] : pose[1];   // pitch never jumps near straight up: its own step tells
        pose[2] = coast[2];
    }
    const bool level = ABS(pose[1]) < HT_CIRCLE / 8 && ABS(pose[2]) < HT_CIRCLE / 8;
    if (!hold) {
        // Good, or still elsewhere after that: then start again from there, as after a pause
        // (the short way from the center: what came before may have been garbage). An axis
        // past its end stop keeps its turns, so it stays there until the head comes back, unless
        // no other frame has confirmed the first one after a start: that was the bad one.
        for (int i = 0; i < 3; i++) {
            axes[i].started = axes[i].started && (!bad || (ABS(axes[i].angle) > HEADTRACKER_RANGE_MAX && memcmp(goodFrame[0], goodFrame[1], sizeof(goodFrame[0])) != 0));
            axes[i].catchUp = axes[i].catchUp || far;
        }
        htRamp = htRamp || (far && !bad);
        if (newFrame) {
            // The head's rate since the last good frame, near level and upright only, where the angles
            // turn like the head, less what the fastest stop takes off in half a frame (it may be stopping)
            const bool steady = tracking && t < HT_GAP_US && level;
            for (int i = 0; i < 3; i++) {
                const int32_t step = htShortWay(pose[i] - goodFrame[0][i]);
                headRate[i] = steady && ABS(step) < HT_MAX_RATE * t ? copysignf(MAX(0, ABS(step) / t - HT_MAX_DECEL * t / 2), step) : 0;
            }
            goodStepUs = now;
        }
        if (!tracking || memcmp(pose, goodFrame[0], sizeof(goodFrame[0])) != 0) {
            for (int k = HT_REFS - 1; k >= 0; k--) {
                memcpy(goodFrame[k], tracking && k > 0 ? goodFrame[k - 1] : pose, sizeof(goodFrame[0]));     // a start forgets them all
            }
        }
        goodFrameUs = now;
    }
    const uint8_t mixed = allOn ? htMixedAxes() : 0;    // with an axis off, every axis goes its own way
    const bool noPan = mixed == 6, panRollTilt = mixed & 4, threeAxis = panRollTilt && !noPan;
    // Goggles turned by hand can leave tilt or roll a turn on, or all axes in the upside-down form: the outputs then stay at
    // their ends. Level again, or on a recenter with the head pitched less than 45 deg, start again upright, the short way.
    const bool over = ABS(htShortWay(axes[2].lastRaw)) > HT_CIRCLE / 4 && ABS(axes[2].angle) > HT_CIRCLE * 3 / 8;
    bool wound = over || ABS(axes[1].angle) > HT_CIRCLE * 3 / 4 || ABS(axes[2].angle) > HT_CIRCLE * 3 / 4;
    // PAN CASE: the same for pan of a 3-axis gimbal after more than 270 deg of yaw (a swivel chair). The camera swings back once,
    // fast. To turn it off, delete the next line: pan then waits at its end until the head turns back or a recenter.
    wound = wound || (threeAxis && ABS(axes[0].angle) > HT_CIRCLE * 3 / 4);
    wound = wound && allOn && level;
    for (int i = 0; i < 3; i++) {
        axes[i].started = axes[i].started && !wound;
    }
    // Level again with pan of a 3-axis gimbal more than 60 deg behind: catch up at full speed, following on would take seconds.
    axes[0].catchUp = axes[0].catchUp || (threeAxis && level && ABS(constrain(axes[0].angle, HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX) - axes[0].output) > HT_CIRCLE / 6);
    const bool catchingUp = axes[0].catchUp || axes[1].catchUp || axes[2].catchUp;
    htUpright = wound || (setZero ? ABS(pose[1]) < HT_CIRCLE / 8 : htUpright && catchingUp);
    const bool goOn = panRollTilt && htPanRollTilt(pose, noPan);    // the Judge also picks the form
    if (panZero) {
        // The goggles were switched on again and count yaw from a new zero: where the head looks now is the center of pan.
        // Tilt and roll have a level, so they keep their centers.
        axes[0].angle = 0;
        axes[0].lastRaw = pose[0];
    }
    int32_t angle[3];
    for (int i = 0; i < 3; i++) {
        htAxis_t *a = &axes[i];
        // A paused axis keeps its center; the head may have turned any way meanwhile, so
        // take the short way from it. The output is left where it is and catches up.
        // Straight behind counts on the camera's side, or the camera would go the long way round.
        // While tracking goes on, a fast turn may pass 180 deg in a gap: then the way it was turning.
        const int32_t lead = newFrame && !hold ? turned[i] : 0;
        angle[i] = a->started || goOn ? a->angle + htShortWay(pose[i] - a->lastRaw - lead) + lead : htShortWay(pose[i] - a->lastRaw + a->angle - (a->output > 0)) + (a->output > 0);
        // With an axis off, the goggles' swing near straight up (below) looks like a real turn: a count more than
        // a quarter turn past the end stop goes back a turn, so it can't stay stuck there.
        if (!allOn && ABS(angle[i]) > HT_CIRCLE * 3 / 4) {
            angle[i] -= angle[i] > 0 ? HT_CIRCLE : -HT_CIRCLE;
        }
    }
    // Pan without roll (with a roll axis, or without pan to lag behind, there is nothing to work around).
    // Past straight up or down the goggles give the same head pose in another form: yaw and
    // roll half a turn away, pitch mirrored. With all three axes on, go on in the form that
    // continues the last sample (counting turns, so an axis past its end stays there until
    // the head comes back), or change to the other form where that is nearer the output;
    // prefer the form with roll upright. Near straight up the goggles' yaw and roll swing
    // although the head hardly turns: pan and roll move only with the head's own turns, and
    // tilt aims at the gaze in the plane pan points in, so it goes on over the top.
    int32_t follow[3] = { HT_MAX_STEP, HT_MAX_STEP, HT_MAX_STEP };
    const bool fullPose = (mixed & 5) == 1 && !htUpright && axes[0].started && axes[1].started && axes[2].started;
    if (fullPose) {
        const int16_t twin[3] = { pose[0] + HT_CIRCLE / 2, (pose[1] < 0 ? -HT_CIRCLE / 2 : HT_CIRCLE / 2) - pose[1], pose[2] + HT_CIRCLE / 2 };
        int32_t step[2] = { 0, 0 };
        for (int i = 0; i < 3; i++) {
            step[0] += ABS(htShortWay(pose[i] - axes[i].lastRaw));
            step[1] += ABS(htShortWay(twin[i] - axes[i].lastRaw));
        }
        const int16_t *near = step[1] < step[0] ? twin : pose;
        const int16_t *far = step[1] < step[0] ? pose : twin;
        int32_t other[3];
        int32_t cost[2] = { 0, 0 };
        for (int i = 0; i < 3; i++) {
            const htAxis_t *a = &axes[i];
            angle[i] = a->angle + htShortWay(near[i] - a->lastRaw);
            other[i] = a->output + htShortWay(far[i] - a->lastRaw + a->angle - a->output);
            // Capped at a turn: an angle far past its end stop must not make the other form look nearer.
            cost[0] += ABS(constrain(angle[i] - a->output, -HT_CIRCLE, HT_CIRCLE));
            cost[1] += ABS(other[i] - a->output);
        }
        // The head's turn since the last sample: about the vertical, about its own up axis
        // (the gaze now against the head's side axis before: exact also where the goggles'
        // angles swing) and about its view.
        const float yaw = htShortWay(near[0] - axes[0].lastRaw) * rad;
        const float pitch = htShortWay(near[1] - axes[1].lastRaw) * rad;
        const float roll = htShortWay(near[2] - axes[2].lastRaw) * rad;
        const float sinP = sin_approx(near[1] * rad);
        const float cosP = cos_approx(near[1] * rad);
        // The tracker sends yaw, pitch and roll in the standard aviation order and signs.
        const float vert = fabsf(yaw - roll * sinP);
        const float spin = fabsf(roll - yaw * sinP);
        const float y0 = axes[0].lastRaw * rad, p0 = axes[1].lastRaw * rad, r0 = axes[2].lastRaw * rad;
        const float gx = cos_approx(near[0] * rad) * cosP, gy = sin_approx(near[0] * rad) * cosP;
        const float sideFlat = cos_approx(r0) * (gy * cos_approx(y0) - gx * sin_approx(y0));
        const float sideTilt = sin_approx(r0) * ((gx * cos_approx(y0) + gy * sin_approx(y0)) * sin_approx(p0) - sinP * cos_approx(p0));
        const float up = fabsf(sideFlat + sideTilt);
        const float steep = sqrtf(pitch * pitch + yaw * cosP * yaw * cosP + spin * spin) * cosP * cosP;    // the whole rotation, less when steep
        // While it follows (not when tracking starts again or on a recenter: then the camera catches up
        // at the fixed step), never turn the camera more than the head, plus the slack, so a lagging
        // camera still meets a still head.
        const int16_t from[3] = { axes[0].lastRaw, axes[1].lastRaw, axes[2].lastRaw };
        limit = htTurnBetween(from, near) / rad + slack;
        // Pan moves with the head's turn about the vertical or its own up axis, roll with its
        // twist and with what pan's move takes; both also with the head's whole rotation, the
        // less the steeper it looks, so they catch up on the way back down. Tilt aims (below).
        follow[0] = (MAX(MAX(vert, up) - HT_GOGGLES_STEP * rad, 0) + HT_FOLLOW_GAIN * steep) / rad + slack;
        follow[2] = HT_FOLLOW_GAIN * (spin + steep) / rad + slack;
        // Roll upright decides the route only near vertical: level and upside down, the gaze is the
        // same in both forms, and the upright one would send the camera the long way round.
        // Full weight from 80 deg up (1 / sin 80 deg = 1.0154), less toward level.
        const float upright = HT_UPRIGHT_WEIGHT * MIN(1.0f, fabsf(sinP) * 1.0154f);
        if (cost[1] + upright * ABS(htShortWay(other[2])) < cost[0] + upright * ABS(htShortWay(angle[2]))) {
            memcpy(angle, other, sizeof(angle));
            near = far;
        }
        memcpy(pose, near, sizeof(pose));
        follow[2] += MIN(ABS(constrain(angle[0], HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX) - axes[0].output), follow[0]) * fabsf(sinP);
    }

    const int16_t before[3] = { axes[0].output, axes[1].output, axes[2].output };
    const bool jump = setZero || (!htRamp && catchingUp);
    int32_t gap[3], most = 1;    // a ramp brings all axes there together: the straight way in gimbal angles
    for (int i = 0; i < 3; i++) {
        gap[i] = ABS(constrain(angle[i], HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX) - axes[i].output);
        most = MAX(most, gap[i]);
    }
    for (int i = 0; i < 3; i++) {
        htAxis_t *a = &axes[i];
        int32_t aim = 0;
        if (fullPose && i == 1) {
            // Tilt aims at the gaze in the plane pan points in: the same as the goggles' pitch
            // while pan follows, and over the top instead of a swing while pan holds back.
            const float lag = (constrain(axes[0].angle, HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX) - axes[0].output) * rad;
            aim = htShortWay(lrintf(atan2_approx(sin_approx(pose[1] * rad), cos_approx(pose[1] * rad) * cos_approx(lag)) / rad) - pose[1]);
            if (axes[0].catchUp && ABS(axes[0].angle - axes[0].output) <= HT_CIRCLE / 2) {
                // But while pan jumps there (the link is back, a recenter), tilt stays between where it is and where it goes:
                // over the top and back would look up or down on the way.
                const int32_t way = a->output - angle[1];
                aim = constrain(aim, MIN(way, 0), MAX(way, 0));
            }
        }
        a->catchUp = a->catchUp || setZero || !a->started;
        a->started = true;
        a->lastRaw = pose[i];
        a->angle = setZero ? 0 : angle[i];      // a recenter makes this the center
        // After a start or recenter the output goes to the head at full speed, otherwise
        // no faster than follow allows; a held sample moves it only to finish that.
        const int32_t step = !a->catchUp ? (newSample ? MIN(follow[i], HT_MAX_STEP) : 0) : htRamp ? MAX(1, HT_MAX_STEP * gap[i] / most) : HT_MAX_STEP;
        const int32_t target = constrain(a->angle + aim, HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX);
        a->output += constrain(target - a->output, -step, step);
        a->catchUp = a->catchUp && a->output != target;
    }

    if ((fullPose || panRollTilt || htRamp) && !jump) {
        // The camera's own turn, with and without roll (a 2-axis gimbal has none).
        const int16_t after[3] = { axes[0].output, axes[1].output, axes[2].output };
        const int16_t before2[3] = { before[0], before[1], 0 }, after2[3] = { after[0], after[1], 0 };
        const int16_t pan = !noPan, zxy[2][3] = { { -before[1], -before[2], -before[0] * pan }, { -after[1], -after[2], -after[0] * pan } };   // Z-X-Y as Z-Y-X of the inverse
        const float turn = (panRollTilt ? htTurnBetween(zxy[0], zxy[1]) : MAX(htTurnBetween(before, after), htTurnBetween(before2, after2))) / rad;
        const float k = MIN((htRamp ? MAX(limit, HT_RAMP_STEP) : limit) / MAX(turn, 1), 1);
        for (int i = 0; i < 3; i++) {
            axes[i].output = before[i] + lrintf((axes[i].output - before[i]) * k);
            axes[i].catchUp = axes[i].catchUp || (htRamp && k < 1);     // cut short: still catching up
        }
    }

    htRamp = htRamp && !setZero && (axes[0].catchUp || axes[1].catchUp || axes[2].catchUp);
    dev->pan = axes[0].output;
    dev->tilt = axes[1].output;
    dev->roll = axes[2].output;
}

static headTrackerDevType_e htGetDeviceType(const headTrackerDevice_t *dev)
{
    UNUSED(dev);
    return htType;
}

static bool htIsReady(const headTrackerDevice_t *dev)
{
    UNUSED(dev);
    return htType != HEADTRACKER_NONE;
}

static bool htIsValid(const headTrackerDevice_t *dev)
{
    UNUSED(dev);
    return htValid && htLinkOk();
}

static headTrackerVTable_t htVTable = {
    .process = htProcess,
    .getDeviceType = htGetDeviceType,
    .isReady = htIsReady,
    .isValid = htIsValid,
};

static headTrackerDevice_t htDevice = { .vTable = &htVTable };

bool sbusHeadTrackerIsPortUsable(const serialPortConfig_t *port)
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

void sbusHeadTrackerPrepareSerialConfig(void)
{
    for (int i = 0; i < SERIAL_PORT_COUNT; i++) {
        serialPortConfig_t *port = &serialConfigMutable()->portConfigs[i];
        if (port->functionMask != FUNCTION_HEADTRACKER_SBUS) {
            port->functionMask &= ~FUNCTION_HEADTRACKER_SBUS;
        }
    }
}

void channelHeadTrackerInit(void)
{
    const headTrackerConfig_t *cfg = headTrackerConfig();
    const headTrackerChannelConfig_t *chCfg = headTrackerChannelConfig();
    if (cfg->devType == HEADTRACKER_SBUS) {
        // Only the UART the user assigned to HEADTRACKER_SBUS. Nothing is claimed here.
        const serialPortConfig_t *port = findSerialPortConfig(FUNCTION_HEADTRACKER_SBUS);
        const bool fast = chCfg->sbus_mode & 1, inverted = chCfg->sbus_mode & 2;    // headTrackerSbusMode_e: bit 0 speed, bit 1 inversion
        sbusRx.gapUs = fast ? 480 : 960;    // 8 byte times: a FIFO UART delivers bytes in groups of 4
        if (!port || !sbusHeadTrackerIsPortUsable(port) || !openSerialPort(port->identifier, FUNCTION_HEADTRACKER_SBUS,
                htSbusReceive, NULL, fast ? SBUS_BAUDRATE_FAST : SBUS_BAUDRATE, MODE_RX,
                SBUS_PORT_OPTIONS | (inverted ? 0 : SERIAL_INVERTED))) {   // as rx/sbus.c
            return;
        }
    } else if (cfg->devType != HEADTRACKER_DJI_RC) {
        return;
    }
    htType = cfg->devType;
    headTrackerCommonSetDevice(&htDevice);
}

#endif
