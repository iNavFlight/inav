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

#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

#ifdef USE_SERVO_TESTER

#include "build/build_config.h"

#include "drivers/persistent.h"
#include "drivers/pwm_mapping.h"
#include "drivers/pwm_output.h"
#include "drivers/timer.h"

#include "fc/runtime_config.h"

#include "flight/servo_tester.h"
#include "flight/servos.h"

#include "io/servo_sbus.h"

STATIC_UNIT_TESTED bool servoTesterActive;
static uint8_t pwmOutputs[MAX_SERVOS];
STATIC_UNIT_TESTED uint8_t pwmOutputCount;
STATIC_UNIT_TESTED uint8_t sbusChannelCount;

void servoTesterCheckBootRequest(void)
{
    if (persistentObjectRead(PERSISTENT_OBJECT_RESET_REASON) == RESET_SERVO_TESTER) {
        // Cleared before anything else runs, so any later reset comes back in normal mode
        persistentObjectWrite(PERSISTENT_OBJECT_RESET_REASON, RESET_NONE);
        servoTesterActive = true;
    }

    if (isServoTesterActive()) {
        ENABLE_ARMING_FLAG(ARMING_DISABLED_SERVO_TESTER);
    }
}

void servoTesterInit(void)
{
#ifdef USE_SERVO_SBUS
    const uint8_t protocol = servoConfig()->servo_protocol;
    // S.Bus only where the board is already set up for it
    if (isServoTesterActive() && (protocol == SERVO_TYPE_SBUS || protocol == SERVO_TYPE_SBUS_PWM) && sbusServoInitialize()) {
        sbusChannelCount = SERVO_TESTER_SBUS_CHANNELS;
    }
#endif
}

bool isServoTesterActive(void)
{
#ifdef SERVO_TESTER_ONLY
    return true;
#else
    return servoTesterActive;
#endif
}

bool isServoTesterOutputAllowed(uint8_t outputNumber, uint32_t usageFlags, bool timerHasMotor)
{
    // A timer has one period for all its pads, a servo rate would reach the motor
    return outputNumber >= SERVO_TESTER_FIRST_OUTPUT && TIM_IS_SERVO(usageFlags) && !timerHasMotor;
}

void servoTesterAddPwmOutput(uint8_t outputNumber)
{
    pwmOutputs[pwmOutputCount++] = outputNumber;
}

uint8_t servoTesterGetChannelCount(void)
{
    return pwmOutputCount + sbusChannelCount;
}

// Pads come first, numbered like their servo ports, then the S.Bus channels
servoTesterChannel_t servoTesterGetChannel(uint8_t index)
{
    if (index < pwmOutputCount) {
        return (servoTesterChannel_t) {
            .type = SERVO_TESTER_OUTPUT_PWM,
            .number = pwmOutputs[index],
        };
    }

    return (servoTesterChannel_t) {
        .type = SERVO_TESTER_OUTPUT_SBUS,
        .number = index - pwmOutputCount + 1,
    };
}

bool isServoTesterPulseValid(uint8_t channel, uint16_t pulse)
{
    if (channel >= servoTesterGetChannelCount()) {
        return false;
    }

    // 0 stops the pulses on a pad, but an S.Bus frame always carries a value
    if (pulse == 0) {
        return channel < pwmOutputCount;
    }

    return pulse >= SERVO_TESTER_PULSE_MIN && pulse <= SERVO_TESTER_PULSE_MAX;
}

void servoTesterSetPulse(uint8_t channel, uint16_t pulse)
{
    if (!isServoTesterPulseValid(channel, pulse)) {
        return;
    }

    if (channel < pwmOutputCount) {
#if !defined(SITL_BUILD) || defined(UNIT_TEST)
        pwmWriteServoTesterPulse(channel, pulse);
#endif
        return;
    }

#ifdef USE_SERVO_SBUS
    sbusServoUpdate(channel - pwmOutputCount, pulse);
#endif
}

#endif
