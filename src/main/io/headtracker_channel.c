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
#define HT_ANGLE_LIMIT      (HT_CIRCLE * 16)        // keeps the unwrapped angle far from overflow
#define HT_MAX_STEP         256                     // output change per new sample: full travel in about 0.3 s
#define HT_FOLLOW_GAIN      1.5f                    // roll: this times the head's twist; pan and roll: this times its whole rotation, less when steep
#define HT_GOGGLES_STEP     4                       // the goggles' angle steps (about 0.35 deg): a smaller turn is not taken as one
#define HT_FOLLOW_SLACK     7                       // plus this per 20 ms (about 3 deg per 0.1 s), so a lagging camera meets a still head within 2 s
#define HT_SLACK_STEP_US    20000                   // the time HT_FOLLOW_SLACK is for: one task run
#define HT_SLACK_GAP_US     100000                  // a longer gap is signal loss (SBUS) or brings a repeat (DJI_RC)
#define HT_UPRIGHT_WEIGHT   4                       // of the goggles' two forms, prefer the one with roll upright
#define HT_REFS             3                       // last good frames a new one is checked against: two bad frames in a row cannot replace them all
#define HT_RAMP_STEP        22                      // after bad frames the camera catches up at up to 9.7 deg per 0.1 s beyond the head (the swing check is 10)
#define HT_BAD_STEP         (HT_CIRCLE / 8)         // no head turns 45 deg between two samples: such a frame is bad
#define HT_NO_HEAD          15                      // that many new frames (0.3 s) without a head position: head tracking doesn't run in the goggles
#define HT_MAX_DECEL        (8000.0f * HT_CIRCLE / 360 / 1e12f)   // no head stops faster than 8000 deg/s/s (per us per us)
#define HT_MAX_RATE         (1000.0f * HT_CIRCLE / 360 / 1e6f)    // no head turns faster than 1000 deg/s (per us): such a step comes from a bad frame
#define HT_SBUS_TIMEOUT_US  100000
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
static bool recenterPending;                            // an edge seen while tracking was paused
static bool sampleNeeded = true;                        // after a pause the first goggles frame always counts

// SBUS receiver. The ISR fills frame, then sets frameDone (release); the task reads it after an acquire, then clears it.
typedef enum { HT_SBUS_SYNC, HT_SBUS_PAYLOAD, HT_SBUS_WAIT_GAP } htSbusState_e;
static struct {
    htSbusState_e state;
    uint8_t position;
    uint8_t buffer[SBUS_FRAME_SIZE];
    timeUs_t lastByteUs;
    timeDelta_t gapUs;
    uint8_t frame[SBUS_FRAME_SIZE];
    timeUs_t frameUs;                   // receive time of frame
    volatile bool frameDone;
    volatile uint8_t failsafeFrames;    // every failsafe frame, even one the full mailbox drops; a miss needs 256 per task run
} sbusRx;
static uint8_t sbusFrame[SBUS_FRAME_SIZE];  // last frame taken by the task
static uint8_t sbusFailsafeFramesSeen;
static timeUs_t sbusFrameUs;
static bool sbusAlive;                      // a frame arrived and has not timed out since

static void htSbusReceive(uint16_t c, void *data)
{
    UNUSED(data);
    const timeUs_t now = micros();
    // A quiet line ends any frame, as in rx/sbus.c.
    if (cmpTimeUs(now, sbusRx.lastByteUs) >= sbusRx.gapUs) {
        sbusRx.state = HT_SBUS_SYNC;
    }
    sbusRx.lastByteUs = now;

    if (sbusRx.state == HT_SBUS_SYNC && c == SBUS_FRAME_BEGIN_BYTE) {
        sbusRx.position = 0;
        sbusRx.state = HT_SBUS_PAYLOAD;
    }
    if (sbusRx.state != HT_SBUS_PAYLOAD) {
        return;
    }
    sbusRx.buffer[sbusRx.position++] = c;
    if (sbusRx.position == SBUS_FRAME_SIZE) {
        sbusRx.state = HT_SBUS_WAIT_GAP;
        // End bytes accepted by rx/sbus.c: 0x00, 0x08 and 0x04/0x14/0x24/0x34.
        const uint8_t end = sbusRx.buffer[SBUS_FRAME_SIZE - 1];
        if (end == 0x00 || end == 0x08 || (end & 0xCF) == 0x04) {
            if (sbusRx.buffer[HT_SBUS_FLAGS] & SBUS_FLAG_FAILSAFE_ACTIVE) {
                sbusRx.failsafeFrames++;
            }
            // Always the newest frame: the task copies it with this interrupt held off.
            memcpy(sbusRx.frame, sbusRx.buffer, SBUS_FRAME_SIZE);
            sbusRx.frameUs = now;
            sbusRx.frameDone = true;
        }
    }
}

// SBUS channel 1..16: 11 bits each, little-endian, packed after the sync byte.
static uint16_t htSbusChannel(const uint8_t *frame, uint8_t channel)
{
    const unsigned bit = (channel - 1) * 11;
    const uint8_t *p = &frame[1 + bit / 8];
    return ((p[0] | p[1] << 8 | p[2] << 16) >> (bit % 8)) & 0x7FF;
}

// Head angle of a pulse. A pulse outside 1000..2000 us is not a new turn.
static int16_t htAngle(int us)
{
    return constrain(scaleRange(us, PWM_RANGE_MIN, PWM_RANGE_MAX, HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX),
                     HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX);
}

static int16_t htSbusAngle(const uint8_t *frame, uint8_t channel)
{
    return htAngle(sbusDecodeChannelValue(htSbusChannel(frame, channel), false));
}

// Age from reception. A negative age is a wrapped clock, never fresh.
static bool htSbusAgeOk(timeUs_t now)
{
    const timeDelta_t age = cmpTimeUs(now, sbusFrameUs);
    return age >= 0 && age <= HT_SBUS_TIMEOUT_US;
}

// Takes a new frame from the ISR. Sets newSample when it carries new angles: a frame
// flagged signal loss repeats old data and counts only if a tracked angle changed.
// Returns true when it ends a gap longer than the timeout, or a failsafe frame came
// since the last call, so the output restarts from neutral even if the task missed it.
static bool htSbusTakeFrame(const uint8_t channel[3], bool *newSample)
{
    bool restart = false;
    uint8_t frame[SBUS_FRAME_SIZE];
    bool got = false;
    timeUs_t frameUs = 0;
    ATOMIC_BLOCK(NVIC_PRIO_SERIALUART) {
        got = sbusRx.frameDone;
        memcpy(frame, sbusRx.frame, SBUS_FRAME_SIZE);
        frameUs = sbusRx.frameUs;
        sbusRx.frameDone = false;
    }
    if (got) {
        restart = !sbusAlive || !htSbusAgeOk(frameUs);
        *newSample = sampleNeeded || !(frame[HT_SBUS_FLAGS] & SBUS_FLAG_SIGNAL_LOSS);
        for (int i = 0; i < 3; i++) {
            if (channel[i] >= 1 && channel[i] <= 16
                && htSbusAngle(frame, channel[i]) != htSbusAngle(sbusFrame, channel[i])) {
                *newSample = true;
            }
        }
        memcpy(sbusFrame, frame, SBUS_FRAME_SIZE);
        sbusFrameUs = frameUs;
        sbusAlive = true;
    }
    // Read the failsafe count and the clock after the mailbox. Once stale, or after a failsafe
    // frame (the mailbox may hold a frame from before it), only a newer frame revives the link.
    const uint8_t failsafeFrames = sbusRx.failsafeFrames;
    const bool failsafeSince = failsafeFrames != sbusFailsafeFramesSeen;
    sbusFailsafeFramesSeen = failsafeFrames;
    sbusAlive = sbusAlive && !failsafeSince && htSbusAgeOk(micros());
    return restart || failsafeSince;
}

static bool htLinkOk(void)
{
    if (htType == HEADTRACKER_SBUS) {
        return sbusAlive && htSbusAgeOk(micros()) && !(sbusFrame[HT_SBUS_FLAGS] & SBUS_FLAG_FAILSAFE_ACTIVE);
    }
    // rxIsReceivingSignal() drops at once on RX loss; failsafe starts only after its delay.
    return rxIsReceivingSignal() && rxAreFlightChannelsValid() && !failsafeIsActive();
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
// Walksnail GM series) has no rules and is built that way too: it counts once it started at boot
// and has the GIMBAL HEADTRACKER mode assigned, so it can follow the head.
static uint8_t htMixedAxes(void)
{
    uint8_t mixed = 0;
#ifdef USE_SERIAL_GIMBAL
    mixed = gimbalCommonIsReady(gimbalCommonDevice()) && isModeActivationConditionPresent(BOXGIMBALHTRK) ? 4 : 0;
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
    if (!noPan) {
        // 3-axis gimbals roll to 60 deg. With the head rolled further, roll waits there, and pan and tilt keep the camera on
        // what the head looks at: the exact angles would turn pan and tilt half round as the head rolls past 90. Rolled over
        // and then pitched more than 30 deg, the camera goes to the exact angles bit by bit, or a small nod would swing it.
        const float end = sqrtf(MAX(0.25f - sq(sp), 0)) / MAX(cp, 0.5f);    // the raw roll's cosine there
        htOver = cr >= 0 ? 0 : htOver > 0 || sq(sp) > (htOver ? 0.95f : 0.25f) ? 1 : -1;
        const float c = htOver > 0 ? MIN(cr, -end) : MAX(cr, end) + MIN(cr, 0) * MAX(sq(sp) - 0.25f, 0) / 0.7f;
        sr = c != cr ? copysignf(sqrtf(1 - sq(c)), htOver < 0 && axes[2].started ? axes[2].lastRaw : sr) : sr;   // a start takes the head's side
        cr = c;
    }
    pose[0] = lrintf(atan2_approx(sy * cr - cy * sp * sr, cy * cr + sy * sp * sr) / rad);
    // Without pan (a roll, tilt gimbal), tilt past 60 deg roll leans toward level: near 90 it swings on any small turn.
    const float level = noPan ? copysignf(sqrtf(MAX(sq(cp * cr), 0.25f - sq(sp))), cp * cr) : cp * cr;
    pose[1] = lrintf(atan2_approx(sp, level) / rad);
    pose[2] = lrintf(atan2_approx(cp * sr, sqrtf(sp * sp + cp * cp * cr * cr)) / rad);
    htTiltOver = cr >= 0 ? (sq(sp) < 0.125f ? 0 : copysignf(M_PIf, sp)) : htTiltOver;
    if (noPan && cr < 0) {
        // The Judge: past 90 deg roll the form nearer at 90 (upside down within 20.7 deg of level, made by the twin below),
        // its jump at 90 spread over the next roll: 60 deg for a 90 deg jump, less for smaller ones (60 x (jump / 90)^2).
        const float t0 = atan2_approx(sp, sqrtf(MAX(0.25f - sq(sp), 0))), jt = 2 * t0 - htTiltOver;
        const float k = constrainf(1 - (M_PIf / 2 - acos_approx(-cr)) / MAX(M_PIf / 3 * MIN(1, sq(jt * 2 / M_PIf)), 0.01f), 0, 1);
        pose[1] += lrintf(jt * k / rad);
        pose[2] += !htTiltOver ? lrintf(copysignf(2 * atan2_approx(ABS(sp), cp), sr) * k / rad) : 0;
    }
    // The Judge's form without pan: past 90 deg roll the other one (tilt + 180, roll 180 - roll) where tilt would turn round
    // since the last sample, so roll goes on.
    const bool goOn = noPan && cr < 0;     // past 90 deg roll the Judge's route goes on, also across a restart
    const bool on = (axes[1].started && !htUpright) || goOn;
    const bool upright = htRamp && !on && ABS(pose[1]) > HT_CIRCLE / 4 && ABS(axes[1].output) < HT_CIRCLE / 4;   // a restart while ramping doesn't turn an upright camera upside down
    const int16_t half = noPan && (upright || (on && ABS(htShortWay(pose[1] - axes[1].lastRaw)) > HT_CIRCLE / 4)) ? HT_CIRCLE / 2 : 0;
    const int16_t twin[3] = { pose[0] + half, pose[1] + half, half ? half - pose[2] : pose[2] };
    memcpy(pose, twin, sizeof(twin));
    return goOn;
}

static void htTrackAxis(htAxis_t *a, int16_t raw, int32_t angle, bool setZero, bool newSample, int32_t follow, int32_t aim, int32_t step)
{
    a->catchUp = a->catchUp || setZero || !a->started;
    a->started = true;
    a->lastRaw = raw;
    a->angle = setZero ? 0 : constrain(angle, -HT_ANGLE_LIMIT, HT_ANGLE_LIMIT);  // a recenter makes this the center
    // After a start or recenter the output goes to the head at full speed, otherwise
    // no faster than follow allows; a held sample moves it only to finish that.
    const int32_t maxStep = a->catchUp ? step : newSample ? MIN(follow, HT_MAX_STEP) : 0;
    const int32_t target = constrain(a->angle + aim, HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX);
    a->output += constrain(target - a->output, -maxStep, maxStep);
    a->catchUp = a->catchUp && a->output != target;
}

static void htProcess(headTrackerDevice_t *dev, timeUs_t now)
{
    const headTrackerConfig_t *cfg = headTrackerConfig();
    const headTrackerChannelConfig_t *chCfg = headTrackerChannelConfig();
    const bool sbus = htType == HEADTRACKER_SBUS;
    const uint8_t channel[3] = { chCfg->yaw_channel, chCfg->pitch_channel, chCfg->roll_channel };
    // A channel above what the active source carries turns that axis off (below).
    const uint8_t channelCount = sbus ? 16 : MIN(rxRuntimeConfig.channelCount, MAX_SUPPORTED_RC_CHANNEL_COUNT);

    // DJI_RC: a sample is each run of INAV's receiver code since the last task run: each frame,
    // and every 100 ms without one a repeat of the last values.
    bool newSample = !sbus && rxGetSampleIndex() != lastRxSample;
    lastRxSample = rxGetSampleIndex();
    const bool restart = sbus && htSbusTakeFrame(channel, &newSample);
    // Only a new frame, not a repeat, can end the hold of a bad frame (below).
    const bool newFrame = sbus ? newSample : rxGetFrameIndex() != lastRxFrame;
    lastRxFrame = rxGetFrameIndex();
    // No head pitches 180 deg: 1000 us there is a bad frame, or head tracking doesn't run in the goggles (DJI sends 1000 on
    // all three channels for some 10 s after they are switched on). When it lasts, wait at the center.
    const bool noHead = channel[1] >= 1 && channel[1] <= channelCount
        && (sbus ? htSbusAngle(sbusFrame, channel[1]) : htAngle(rxGetChannelValue(channel[1] - 1))) == HEADTRACKER_RANGE_MIN;
    const bool linkOk = !restart && htLinkOk();
    noHeadFrames = noHead ? MIN(noHeadFrames + (linkOk && newFrame), HT_NO_HEAD) : 0;
    panStart = noHeadFrames == HT_NO_HEAD ? HT_REFS : panStart;
    htValid = cfg->devType == htType && linkOk && !(noHead && (!axes[1].started || noHeadFrames == HT_NO_HEAD));
    sampleNeeded = !htValid || (sampleNeeded && !newSample);
    // The slack for the time since the last sample, so a slower stream catches up as fast, in
    // bigger steps. A gap counts for at most HT_SLACK_GAP_US, so one step stays small (also
    // the first sample after a long pause, when the time difference may have wrapped).
    int32_t slack = HT_FOLLOW_SLACK;
    if (newSample) {
        slack = lrintf(HT_FOLLOW_SLACK * (float)constrain(cmpTimeUs(now, lastSampleUs), 0, HT_SLACK_GAP_US) / HT_SLACK_STEP_US);
        lastSampleUs = now;
    }

    // Any edge of HEADTRACKER RECENTER makes the current angle the center. An edge
    // while tracking is paused, even a quick tap, is kept and applied on resume,
    // but not one made while another headtracker_type is selected.
    const bool recenter = IS_RC_MODE_ACTIVE(BOXHEADTRACKERRECENTER);
    const bool recenterEdge = recenterPending || recenter != prevRecenter;
    bool setZero = htValid && recenterEdge;
    recenterPending = !htValid && recenterEdge && cfg->devType == htType;
    prevRecenter = recenter;

    // Past straight up or down the goggles give the same head pose in another form: yaw and
    // roll half a turn away, pitch mirrored. With all three axes on, go on in the form that
    // continues the last sample (counting turns, so an axis past its end stays there until
    // the head comes back), or change to the other form where that is nearer the output;
    // prefer the form with roll upright. Near straight up the goggles' yaw and roll swing
    // although the head hardly turns: pan and roll move only with the head's own turns, and
    // tilt aims at the gaze in the plane pan points in, so it goes on over the top. With an
    // axis off, that swing looks like a real turn: a count more than a quarter turn past the
    // end stop goes back a turn, so it can't stay stuck there.
    int16_t pose[3];
    int32_t angle[3];
    bool fullPose = htValid;
    int32_t follow[3] = { HT_MAX_STEP, HT_MAX_STEP, HT_MAX_STEP };
    float limit = 0;                            // camera turn allowed this sample, counts
    bool allOn = htValid;
    bool tracking = htValid;                    // every axis in use has started
    bool panZero = false;
    int32_t lead[3] = { 0, 0, 0 };              // the Judge's way round after a gap: the head's turn at its last rate
    // SBUS only: with DJI_RC a receiver channel that counts the other way is reversed in the radio.
    const uint8_t reverse = sbus && chCfg->reverse <= HEADTRACKER_REVERSE_ALL ? chCfg->reverse : 0;   // axis bits: 1 pan, 2 tilt, 4 roll
    for (int i = 0; i < 3; i++) {
        htAxis_t *a = &axes[i];
        if (a->channel != channel[i]) {
            // Another channel is another measurement: never unwrap across the two.
            a->channel = channel[i];
            a->angle = a->lastRaw;      // starts at the channel's own center
            a->started = false;
        }
        const bool on = channel[i] != 0 && channel[i] <= channelCount;
        pose[i] = on ? (sbus ? htSbusAngle(sbusFrame, channel[i]) : htAngle(rxGetChannelValue(channel[i] - 1))) : 0;
        DEBUG_SET(DEBUG_HEADTRACKING, i, pose[i]);  // as the tracker sends it: to check its directions
        if (reverse & (1 << i)) {
            pose[i] = htShortWay(-pose[i]);     // to the standard signs, before any of the maths below
        }
        allOn = allOn && on;
        tracking = tracking && (a->started || !on);
    }
    if (htValid) {
        // A frame in which the head would have turned more than 45° since all of the last
        // good ones is not the head (two bad frames may have passed as good). Like INAV with a bad
        // receiver value, keep the last good one, for at most MAX_INVALID_RX_PULSE_TIME; after that
        // the next new frame is judged again, so a held bad frame alone never moves the camera.
        // A new frame near where the head would be had it turned on as fast is the head (bad frames
        // in a fast turn), but only within the hold time: after that the head's rate is old news.
        // Pitch never jumps near straight up: its own step tells.
        limit = htTurnBetween(goodFrame[0], pose) / rad + slack;   // the head's turn
        // A bad frame coasts on as far as the head is sure to have turned since the last good one, even
        // stopping as fast as a head can, so the camera doesn't stop and then jump.
        const float t = cmpTimeUs(now, goodStepUs);
        int16_t coast[3], ahead[3];
        for (int i = 0; i < 3; i++) {
            coast[i] = htShortWay(goodFrame[0][i] + lrintf(copysignf(MAX(0, fabsf(headRate[i]) * t - HT_MAX_DECEL * t * t / 2), headRate[i])));
            ahead[i] = htShortWay(goodFrame[0][i] + constrain(lrintf(headRate[i] * t), -HT_CIRCLE / 2, HT_CIRCLE / 2));    // or turned on as fast, at most half a turn
        }
        bool far = tracking && htTurnBetween(coast, pose) > HT_BAD_STEP * rad;   // an axis that is off counts as straight ahead and level
        for (int k = 0; k < HT_REFS; k++) {
            far = far && htTurnBetween(goodFrame[k], pose) > HT_BAD_STEP * rad;
        }
        const bool bad = noHead || (far && (!newFrame || t > MS2US(MAX_INVALID_RX_PULSE_TIME) || htTurnBetween(ahead, pose) > HT_BAD_STEP * rad));
        if (bad && (noHead || !newFrame || cmpTimeUs(now, goodFrameUs) <= MS2US(MAX_INVALID_RX_PULSE_TIME))) {
            recenterPending = setZero;          // the head may be elsewhere: a recenter waits for the next good frame
            setZero = false;
            pose[0] = coast[0];
            pose[1] = ABS(htShortWay(pose[1] - coast[1])) > HT_BAD_STEP ? coast[1] : pose[1];
            pose[2] = coast[2];
        } else {
            // Good, or still elsewhere after that: then start again from there, as after a pause
            // (the short way from the center: what came before may have been garbage). An axis
            // past its end stop keeps its turns, so it stays there until the head comes back, unless
            // no other frame has confirmed the first one after a start: that was the bad one.
            for (int i = 0; i < 3; i++) {
                axes[i].started = axes[i].started && (!bad || (ABS(axes[i].angle) > HEADTRACKER_RANGE_MAX && memcmp(goodFrame[0], goodFrame[1], sizeof(goodFrame[0])) != 0));
                axes[i].catchUp = axes[i].catchUp || far;
            }
            htRamp = (htRamp && tracking) || (far && !bad);
            if (!tracking || memcmp(pose, goodFrame[0], sizeof(goodFrame[0])) != 0) {
                for (int k = HT_REFS - 1; k > 0; k--) {
                    memcpy(goodFrame[k], tracking ? goodFrame[k - 1] : pose, sizeof(goodFrame[0]));  // a start forgets them all
                }
            }
            if (newFrame) {
                panZero = panStart > 0;
                panStart -= panZero;
                // The head's rate since the last good frame, near level and upright only, where the angles
                // turn like the head, less what the fastest stop takes off in half a frame (it may be stopping)
                const float dt = cmpTimeUs(now, goodStepUs);
                const bool steady = tracking && !bad && dt > 0 && dt < HT_SLACK_GAP_US && ABS(pose[1]) < HT_CIRCLE / 8 && ABS(pose[2]) < HT_CIRCLE / 8;
                for (int i = 0; i < 3; i++) {
                    lead[i] = dt > MS2US(MAX_INVALID_RX_PULSE_TIME) ? 0 : constrain(lrintf(headRate[i] * dt), -HT_CIRCLE / 2, HT_CIRCLE / 2);   // a fast turn may pass 180 deg in a gap: the way it was turning, at most half a turn; after the hold time that is old news
                    const int32_t step = htShortWay(pose[i] - goodFrame[0][i]);
                    headRate[i] = steady && ABS(step) < HT_MAX_RATE * dt ? copysignf(MAX(0, ABS(step) / dt - HT_MAX_DECEL * dt / 2), step) : 0;
                }
                goodStepUs = now;
            }
            memcpy(goodFrame[0], pose, sizeof(goodFrame[0]));
            goodFrameUs = now;
        }
        limit = bad && htRamp ? slack : limit;    // a bad frame is not the head's turn
    }
    const uint8_t mixed = htMixedAxes();
    const bool panRollTilt = allOn && (mixed & 4);
    // Goggles turned by hand can leave tilt or roll a turn on, or all axes in the upside-down form: the outputs then stay at
    // their ends. Level again, or on a recenter with the head pitched less than 45 deg, start again upright, the short way.
    const bool level = ABS(pose[1]) < HT_CIRCLE / 8 && ABS(pose[2]) < HT_CIRCLE / 8;
    const bool over = ABS(htShortWay(axes[2].lastRaw)) > HT_CIRCLE / 4 && ABS(axes[2].angle) > HT_CIRCLE * 3 / 8;
    bool wound = over || ABS(axes[1].angle) > HT_CIRCLE * 3 / 4 || ABS(axes[2].angle) > HT_CIRCLE * 3 / 4;
    // PAN CASE: the same for pan of a 3-axis gimbal after more than 270 deg of yaw (a swivel chair). The camera swings back once,
    // fast. To turn it off, delete the next line: pan then waits at its end until the head turns back or a recenter.
    wound = wound || (panRollTilt && (mixed & 7) != 6 && ABS(axes[0].angle) > HT_CIRCLE * 3 / 4);
    wound = wound && allOn && level;
    for (int i = 0; i < 3; i++) {
        axes[i].started = axes[i].started && !wound;
    }
    // Level again with pan of a 3-axis gimbal more than 60 deg behind: catch up at full speed, following on would take seconds.
    axes[0].catchUp = axes[0].catchUp || (panRollTilt && level && (mixed & 7) != 6 && ABS(constrain(axes[0].angle, HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX) - axes[0].output) > HT_CIRCLE / 6);
    htUpright = wound || (setZero ? ABS(pose[1]) < HT_CIRCLE / 8 : htUpright && (axes[0].catchUp || axes[1].catchUp || axes[2].catchUp));
    const bool goOn = panRollTilt && htPanRollTilt(pose, (mixed & 7) == 6);    // the Judge also picks the form
    if (panZero) {
        // The goggles were switched on again and count yaw from a new zero: where the head looks now is the center of pan.
        // Tilt and roll have a level, so they keep their centers.
        axes[0].angle = 0;
        axes[0].lastRaw = pose[0];
    }
    for (int i = 0; i < 3; i++) {
        htAxis_t *a = &axes[i];
        // A paused axis keeps its center; the head may have turned any way meanwhile, so
        // take the short way from it. The output is left where it is and catches up.
        // Straight behind counts on the camera's side, or the camera would go the long way round.
        angle[i] = a->started || goOn ? a->angle + htShortWay(pose[i] - a->lastRaw - lead[i]) + lead[i] : htShortWay(pose[i] - a->lastRaw + a->angle - (a->output > 0)) + (a->output > 0);
        if (!allOn && ABS(angle[i]) > HT_CIRCLE * 3 / 4) {
            angle[i] -= angle[i] > 0 ? HT_CIRCLE : -HT_CIRCLE;
        }
        fullPose = fullPose && allOn && a->started && !htUpright && !(mixed & 4) && mixed != 2;   // nothing to work around with a roll axis, or tilt alone (no pan to lag behind)
    }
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
        const float whole = sqrtf(pitch * pitch + yaw * cosP * yaw * cosP + spin * spin);
        const float steep = whole * cosP * cosP;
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
    const bool jump = setZero || (!htRamp && (axes[0].catchUp || axes[1].catchUp || axes[2].catchUp));
    int32_t gap[3], most = 1;    // a ramp brings all axes there together: the straight way in gimbal angles
    for (int i = 0; i < 3; i++) {
        gap[i] = ABS(constrain(angle[i], HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX) - axes[i].output);
        most = MAX(most, gap[i]);
    }
    for (int i = 0; i < 3; i++) {
        if (channel[i] == 0 || channel[i] > channelCount || !htValid) {
            axes[i].started = false;    // off or paused: exactly neutral until the next sample
            axes[i].output = 0;
            axes[i].catchUp = false;    // nor catching up, which would keep the other axes from the turn limit
        } else {
            // Tilt aims at the gaze in the plane pan points in: the same as the goggles' pitch
            // while pan follows, and over the top instead of a swing while pan holds back.
            const float lag = (constrain(axes[0].angle, HEADTRACKER_RANGE_MIN, HEADTRACKER_RANGE_MAX) - axes[0].output) * rad;
            int32_t aim = fullPose && i == 1 ? htShortWay(lrintf(atan2_approx(sin_approx(pose[1] * rad), cos_approx(pose[1] * rad) * cos_approx(lag)) / rad) - pose[1]) : 0;
            if (axes[0].catchUp && ABS(axes[0].angle - axes[0].output) <= HT_CIRCLE / 2) {
                // But while pan jumps there (the link is back, a recenter), tilt stays between where it is and where it goes:
                // over the top and back would look up or down on the way.
                const int32_t way = axes[i].output - angle[i];
                aim = constrain(aim, MIN(way, 0), MAX(way, 0));
            }
            htTrackAxis(&axes[i], pose[i], angle[i], setZero, newSample, follow[i], aim, htRamp ? MAX(1, HT_MAX_STEP * gap[i] / most) : HT_MAX_STEP);
        }
    }

    if ((fullPose || panRollTilt || htRamp) && !jump) {
        // The camera's own turn, with and without roll (a 2-axis gimbal has none).
        const int16_t after[3] = { axes[0].output, axes[1].output, axes[2].output };
        const int16_t before2[3] = { before[0], before[1], 0 }, after2[3] = { after[0], after[1], 0 };
        const int16_t pan = (mixed & 7) != 6, zxy[2][3] = { { -before[1], -before[2], -before[0] * pan }, { -after[1], -after[2], -after[0] * pan } };   // Z-X-Y as Z-Y-X of the inverse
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
    DEBUG_SET(DEBUG_HEADTRACKING, 3, sbusFrame[HT_SBUS_FLAGS]);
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
    return htValid && headTrackerConfig()->devType == htType && htLinkOk();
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
