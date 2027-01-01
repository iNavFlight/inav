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

#pragma once

#include "config/parameter_group.h"
#include "programming/logic_condition.h"

#define MAX_SUPPORTED_SERVOS 18

// These must be consecutive
typedef enum {
    INPUT_STABILIZED_ROLL           = 0,
    INPUT_STABILIZED_PITCH          = 1,
    INPUT_STABILIZED_YAW            = 2,
    INPUT_STABILIZED_THROTTLE       = 3,
    INPUT_RC_ROLL                   = 4,
    INPUT_RC_PITCH                  = 5,
    INPUT_RC_YAW                    = 6,
    INPUT_RC_THROTTLE               = 7,
    INPUT_RC_CH5                    = 8,
    INPUT_RC_CH6                    = 9,
    INPUT_RC_CH7                    = 10,
    INPUT_RC_CH8                    = 11,
    INPUT_GIMBAL_PITCH              = 12,
    INPUT_GIMBAL_ROLL               = 13,
    INPUT_FEATURE_FLAPS             = 14,
    INPUT_RC_CH9                    = 15,
    INPUT_RC_CH10                   = 16,
    INPUT_RC_CH11                   = 17,
    INPUT_RC_CH12                   = 18,
    INPUT_RC_CH13                   = 19,
    INPUT_RC_CH14                   = 20,
    INPUT_RC_CH15                   = 21,
    INPUT_RC_CH16                   = 22,
    INPUT_STABILIZED_ROLL_PLUS      = 23,
    INPUT_STABILIZED_ROLL_MINUS     = 24,
    INPUT_STABILIZED_PITCH_PLUS     = 25,
    INPUT_STABILIZED_PITCH_MINUS    = 26,
    INPUT_STABILIZED_YAW_PLUS       = 27,
    INPUT_STABILIZED_YAW_MINUS      = 28,
    INPUT_MAX                       = 29,
    INPUT_GVAR_0                    = 30,
    INPUT_GVAR_1                    = 31,
    INPUT_GVAR_2                    = 32,
    INPUT_GVAR_3                    = 33,
    INPUT_GVAR_4                    = 34,
    INPUT_GVAR_5                    = 35,
    INPUT_GVAR_6                    = 36,
    INPUT_GVAR_7                    = 37,
    INPUT_MIXER_TRANSITION          = 38,
    INPUT_HEADTRACKER_PAN           = 39,
    INPUT_HEADTRACKER_TILT          = 40,
    INPUT_HEADTRACKER_ROLL          = 41,
    INPUT_RC_CH17                   = 42,
    INPUT_RC_CH18                   = 43,
    INPUT_RC_CH19                   = 44,
    INPUT_RC_CH20                   = 45,
    INPUT_RC_CH21                   = 46,
    INPUT_RC_CH22                   = 47,
    INPUT_RC_CH23                   = 48,
    INPUT_RC_CH24                   = 49,
    INPUT_RC_CH25                   = 50,
    INPUT_RC_CH26                   = 51,
    INPUT_RC_CH27                   = 52,
    INPUT_RC_CH28                   = 53,
    INPUT_RC_CH29                   = 54,
    INPUT_RC_CH30                   = 55,
    INPUT_RC_CH31                   = 56,
    INPUT_RC_CH32                   = 57,
    INPUT_RC_CH33                   = 58,
    INPUT_RC_CH34                   = 59,
    INPUT_MIXER_SWITCH_HELPER       = 60,
#ifdef USE_AUTO_TRANSITION
    INPUT_AUTOTRANSITION_TARGET_STABILIZED_ROLL     = 61,
    INPUT_AUTOTRANSITION_TARGET_STABILIZED_PITCH    = 62,
    INPUT_AUTOTRANSITION_TARGET_STABILIZED_YAW      = 63,
    INPUT_AUTOTRANSITION_TARGET_STABILIZED_ROLL_PLUS = 64,
    INPUT_AUTOTRANSITION_TARGET_STABILIZED_ROLL_MINUS = 65,
    INPUT_AUTOTRANSITION_TARGET_STABILIZED_PITCH_PLUS = 66,
    INPUT_AUTOTRANSITION_TARGET_STABILIZED_PITCH_MINUS = 67,
    INPUT_AUTOTRANSITION_TARGET_STABILIZED_YAW_PLUS = 68,
    INPUT_AUTOTRANSITION_TARGET_STABILIZED_YAW_MINUS = 69,
#endif
    INPUT_SOURCE_COUNT
} inputSource_e;

// target servo channels
typedef enum {
    SERVO_GIMBAL_PITCH = 0,
    SERVO_GIMBAL_ROLL = 1,
    SERVO_ELEVATOR = 2,
    SERVO_FLAPPERON_1 = 3,
    SERVO_FLAPPERON_2 = 4,
    SERVO_RUDDER = 5,

    SERVO_BICOPTER_LEFT = 4,
    SERVO_BICOPTER_RIGHT = 5,

    SERVO_DUALCOPTER_LEFT = 4,
    SERVO_DUALCOPTER_RIGHT = 5,

    SERVO_SINGLECOPTER_1 = 3,
    SERVO_SINGLECOPTER_2 = 4,
    SERVO_SINGLECOPTER_3 = 5,
    SERVO_SINGLECOPTER_4 = 6,

} servoIndex_e; // FIXME rename to servoChannel_e

#define SERVO_PLANE_INDEX_MIN SERVO_ELEVATOR
#define SERVO_PLANE_INDEX_MAX SERVO_RUDDER

#define SERVO_DUALCOPTER_INDEX_MIN SERVO_DUALCOPTER_LEFT
#define SERVO_DUALCOPTER_INDEX_MAX SERVO_DUALCOPTER_RIGHT

#define SERVO_SINGLECOPTER_INDEX_MIN SERVO_SINGLECOPTER_1
#define SERVO_SINGLECOPTER_INDEX_MAX SERVO_SINGLECOPTER_4

#define SERVO_FLAPPERONS_MIN SERVO_FLAPPERON_1
#define SERVO_FLAPPERONS_MAX SERVO_FLAPPERON_2

#define FLAPERON_THROW_DEFAULT 200
#define FLAPERON_THROW_MIN 50
#define FLAPERON_THROW_MAX 450

typedef struct servoMixer_s {
    uint8_t targetChannel;                  // servo that receives the output of the rule
    uint8_t inputSource;                    // input channel for this rule
    int16_t rate;                           // range [-1000;+1000] ; can be used to adjust a rate 0-1000% and a direction
    uint8_t speed;                          // reduces the speed of the rule, 0=unlimited speed
#ifdef USE_PROGRAMMING_FRAMEWORK
    int8_t conditionId;
#endif
} servoMixer_t;

// MSP2_INAV_SERVO_MIXER sends 2 profiles x 6 bytes per rule: 42 rules fill the 512-byte MSP reply buffers,
// H7 grows them to 864 for 72 (static asserts in fc_msp.c and fc_mavlink.c)
#ifdef USE_72_SERVO_RULES
#define MAX_SERVO_RULES 72
#else
#define MAX_SERVO_RULES 42
#endif
#define MAX_SERVO_SPEED UINT8_MAX
#define SERVO_OUTPUT_MAX 2500
#define SERVO_OUTPUT_MIN 500

PG_DECLARE_ARRAY(servoMixer_t, MAX_SERVO_RULES, customServoMixers);

typedef struct servoMixerSwitch_s {
    //this is used to keep track of servoSpeedLimitFilter of servo rules during the mixer switch
    uint8_t targetChannel;                  // servo that receives the output of the rule
    int16_t rate;                           // range [-1000;+1000] ; can be used to adjust a rate 0-1000% and a direction
    uint8_t speed;                          // reduces the speed of the rule, 0=unlimited speed
    float speedLimitFilterState;     // rate limit filter for this rule
} servoMixerSwitch_t;
#define MAX_SERVO_RULES_SWITCH_CARRY (MAX_SERVO_RULES / 2)

typedef struct servoParam_s {
    int16_t min;                            // servo min
    int16_t max;                            // servo max
    int16_t middle;                         // servo middle
    int8_t rate;                            // range [-125;+125] ; can be used to adjust a rate 0-125% and a direction
} servoParam_t;

PG_DECLARE_ARRAY(servoParam_t, MAX_SUPPORTED_SERVOS, servoParams);

#define SERVO_AUTOTRIM_FILTER_CUTOFF    1.0f     // LPF cutoff frequency
#define SERVO_AUTOTRIM_CENTER_MIN       1300
#define SERVO_AUTOTRIM_CENTER_MAX       1700
#define SERVO_AUTOTRIM_UPDATE_SIZE      5
#define SERVO_AUTOTRIM_ATTITUDE_LIMIT   50       // 5 degrees
#define SERVO_AUTOTRIM_ITERM_RATE_LIMIT 30       // ~90th percentile during stable cruise (blackbox-derived)

typedef struct servoConfig_s {
    // PWM values, in milliseconds, common range is 1000-2000 (1ms to 2ms)
    uint16_t servoCenterPulse;              // This is the value for servos when they should be in the middle. e.g. 1500.
    uint16_t servoPwmRate;                  // The update rate of servo outputs (50-498Hz)
    int16_t servo_lowpass_freq;             // lowpass servo filter frequency selection; 1/1000ths of loop freq
    uint16_t flaperon_throw_offset;
    uint8_t servo_protocol;                 // See servoProtocolType_e
    uint8_t tri_unarmed_servo;              // send tail servo correction pulses even when unarmed
    uint8_t servo_autotrim_rotation_limit;  // Max rotation for servo midpoints to be updated
} servoConfig_t;

PG_DECLARE(servoConfig_t, servoConfig);

typedef struct servoMetadata_s {
    float scaleMax;
    float scaleMin;
} servoMetadata_t;

extern int16_t servo[MAX_SUPPORTED_SERVOS];

void Reset_servoMixers(servoMixer_t* instance);
bool isServoOutputEnabled(void);
void setServoOutputEnabled(bool flag);
bool isMixerUsingServos(void);
void writeServos(void);
bool servoMixerInputSupported(int inputSource);
bool servoMixerRulesValid(void);
void loadCustomServoMixer(void);
void servoMixerSetCarryoverOnNextLoad(bool enabled);
#ifdef USE_AUTO_TRANSITION
int32_t servoMixerGetVtolTransitionDebug(uint8_t slot);
#endif
void servoMixer(float dT);
void servoComputeScalingFactors(uint8_t servoIndex);
void servosInit(void);
int getServoCount(void);
uint8_t getMinServoIndex(void);
