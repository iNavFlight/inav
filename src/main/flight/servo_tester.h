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

#pragma once

#include <stdbool.h>
#include <stdint.h>

// S1 and S2 are left out: most boards carry their motors there
#define SERVO_TESTER_FIRST_OUTPUT       3
#define SERVO_TESTER_PWM_RATE_HZ        50
#define SERVO_TESTER_PULSE_MIN          500
#define SERVO_TESTER_PULSE_MAX          2500
// DG1 and DG2 only switch on and off, there is nothing for a slider to set
#define SERVO_TESTER_SBUS_CHANNELS      16

typedef enum {
    SERVO_TESTER_OUTPUT_PWM = 0,
    SERVO_TESTER_OUTPUT_SBUS,
} servoTesterOutputType_e;

typedef struct {
    uint8_t type;       // servoTesterOutputType_e
    uint8_t number;     // S number of the pad, or S.Bus channel from 1
} servoTesterChannel_t;

void servoTesterCheckBootRequest(void);
void servoTesterInit(void);
bool isServoTesterActive(void);

bool isServoTesterOutputAllowed(uint8_t outputNumber, uint32_t usageFlags, bool timerHasMotor);
void servoTesterAddPwmOutput(uint8_t outputNumber);

uint8_t servoTesterGetChannelCount(void);
servoTesterChannel_t servoTesterGetChannel(uint8_t index);

bool isServoTesterPulseValid(uint8_t channel, uint16_t pulse);
void servoTesterSetPulse(uint8_t channel, uint16_t pulse);
