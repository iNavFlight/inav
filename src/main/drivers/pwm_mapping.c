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

#include "platform.h"

#if !defined(SITL_BUILD) && !defined(RP2350)

#include "build/debug.h"
#include "common/log.h"
#include "common/memory.h"

#include "config/feature.h"

#include "fc/config.h"

#include "drivers/io.h"
#include "drivers/io_impl.h"
#include "drivers/timer.h"
#include "drivers/pwm_output.h"
#include "drivers/pwm_mapping.h"
#include "drivers/serial.h"
#include "drivers/serial_uart.h"

#include "sensors/rangefinder.h"

#include "io/serial.h"
#include "io/serial_pads.h"
#include "io/motor_srxl2.h"
#include "io/servo_sbus.h"

#include "flight/servo_tester.h"

enum {
    MAP_TO_NONE,
    MAP_TO_MOTOR_OUTPUT,
    MAP_TO_SERVO_OUTPUT,
    MAP_TO_LED_OUTPUT
};

static pwmInitError_e pwmInitError = PWM_INIT_ERROR_NONE;

static const char * pwmInitErrorMsg[] = {
    /* PWM_INIT_ERROR_NONE */                     "No error",
    /* PWM_INIT_ERROR_TOO_MANY_MOTORS */          "Mixer defines too many motors",
    /* PWM_INIT_ERROR_TOO_MANY_SERVOS */          "Mixer defines too many servos",
    /* PWM_INIT_ERROR_NOT_ENOUGH_MOTOR_OUTPUTS */ "Not enough motor outputs/timers",
    /* PWM_INIT_ERROR_NOT_ENOUGH_SERVO_OUTPUTS */ "Not enough servo outputs/timers",
    /* PWM_INIT_ERROR_TIMER_INIT_FAILED */        "Output timer init failed",
#ifdef USE_SERIAL_PADS
    /* PWM_INIT_ERROR_OUTPUT_ROUTED_TO_UART */    "Motor or servo output used by a UART",
#endif
};

static const motorProtocolProperties_t motorProtocolProperties[] = {
    [PWM_TYPE_STANDARD]     = { .usesHwTimer = true,    .isDSHOT = false },
    [PWM_TYPE_ONESHOT125]   = { .usesHwTimer = true,    .isDSHOT = false },
    [PWM_TYPE_MULTISHOT]    = { .usesHwTimer = true,    .isDSHOT = false },
    [PWM_TYPE_BRUSHED]      = { .usesHwTimer = true,    .isDSHOT = false },
    [PWM_TYPE_DSHOT150]     = { .usesHwTimer = true,    .isDSHOT = true },
    [PWM_TYPE_DSHOT300]     = { .usesHwTimer = true,    .isDSHOT = true },
    [PWM_TYPE_DSHOT600]     = { .usesHwTimer = true,    .isDSHOT = true },
    /* Not a timer waveform at all: the ESC hangs off a UART. The entry has to be
     * here even on a target built without the protocol, because the value is
     * stored in configuration and a diff restored from a board that does have it
     * would otherwise index past the end of this array. */
    [PWM_TYPE_SRXL2]        = { .usesHwTimer = false,   .isDSHOT = false },
};

pwmInitError_e getPwmInitError(void)
{
    return pwmInitError;
}

const char * getPwmInitErrorMessage(void)
{
    return pwmInitErrorMsg[pwmInitError];
}

const motorProtocolProperties_t * getMotorProtocolProperties(motorPwmProtocolTypes_e proto)
{
    return &motorProtocolProperties[proto];
}

static void getUartPins(UARTDevice_e device, serialPortPins_t *pins)
{
#ifdef USE_SERIAL_PADS
    // a UART moved to a pad leaves the outputs numbered as on its own pins
    serialPadGetOwnPins(device, pins);
#else
    uartGetPortPins(device, pins);
#endif
}

static bool isRoutedToUart(const timerHardware_t *timHw)
{
#ifdef USE_SERIAL_PADS
    return serialPadIsRouted(timHw->tag);
#else
    UNUSED(timHw);
    return false;
#endif
}

static bool checkPwmTimerConflicts(const timerHardware_t *timHw)
{
    serialPortPins_t uartPins;

#if defined(USE_UART1)
    // MSP is UART1's default next to the VCP and has always given these pins up to the outputs
    const serialPortConfig_t *uart1Config = serialFindPortConfiguration(SERIAL_PORT_USART1);
    getUartPins(UARTDEV_1, &uartPins);
    if (uart1Config && (uart1Config->functionMask & ~FUNCTION_MSP) && (timHw->tag == uartPins.txPin || timHw->tag == uartPins.rxPin)) {
        return true;
    }
#endif

#if defined(USE_UART2)
    getUartPins(UARTDEV_2, &uartPins);
    if (doesConfigurationUsePort(SERIAL_PORT_USART2) && (timHw->tag == uartPins.txPin || timHw->tag == uartPins.rxPin)) {
        return true;
    }
#endif

#if defined(USE_UART3)
    getUartPins(UARTDEV_3, &uartPins);
    if (doesConfigurationUsePort(SERIAL_PORT_USART3) && (timHw->tag == uartPins.txPin || timHw->tag == uartPins.rxPin)) {
        return true;
    }
#endif

#if defined(USE_UART4)
    getUartPins(UARTDEV_4, &uartPins);
    if (doesConfigurationUsePort(SERIAL_PORT_USART4) && (timHw->tag == uartPins.txPin || timHw->tag == uartPins.rxPin)) {
        return true;
    }
#endif

#if defined(USE_UART5)
    getUartPins(UARTDEV_5, &uartPins);
    if (doesConfigurationUsePort(SERIAL_PORT_USART5) && (timHw->tag == uartPins.txPin || timHw->tag == uartPins.rxPin)) {
        return true;
    }
#endif

#if defined(USE_UART6)
    getUartPins(UARTDEV_6, &uartPins);
    if (doesConfigurationUsePort(SERIAL_PORT_USART6) && (timHw->tag == uartPins.txPin || timHw->tag == uartPins.rxPin)) {
        return true;
    }
#endif

#if defined(USE_UART7)
    getUartPins(UARTDEV_7, &uartPins);
    if (doesConfigurationUsePort(SERIAL_PORT_USART7) && (timHw->tag == uartPins.txPin || timHw->tag == uartPins.rxPin)) {
        return true;
    }
#endif

#if defined(USE_UART8)
    getUartPins(UARTDEV_8, &uartPins);
    if (doesConfigurationUsePort(SERIAL_PORT_USART8) && (timHw->tag == uartPins.txPin || timHw->tag == uartPins.rxPin)) {
        return true;
    }
#endif

#if defined(USE_SOFTSERIAL1)
    if (feature(FEATURE_SOFTSERIAL)) {
        const timerHardware_t *ssrx = timerGetByTag(IO_TAG(SOFTSERIAL_1_RX_PIN), TIM_USE_ANY);
        const timerHardware_t *sstx = timerGetByTag(IO_TAG(SOFTSERIAL_1_TX_PIN), TIM_USE_ANY);
        if ((ssrx != NULL && ssrx->tim == timHw->tim) || (sstx != NULL && sstx->tim == timHw->tim)) {
            return true;
        }
    }
#endif

#if defined(USE_SOFTSERIAL2)
    if (feature(FEATURE_SOFTSERIAL)) {
        const timerHardware_t *ssrx = timerGetByTag(IO_TAG(SOFTSERIAL_2_RX_PIN), TIM_USE_ANY);
        const timerHardware_t *sstx = timerGetByTag(IO_TAG(SOFTSERIAL_2_TX_PIN), TIM_USE_ANY);
        if ((ssrx != NULL && ssrx->tim == timHw->tim) || (sstx != NULL && sstx->tim == timHw->tim)) {
            return true;
        }
    }
#endif

#if defined(USE_LED_STRIP)
    if (feature(FEATURE_LED_STRIP)) {
        for (int i = 0; i < timerHardwareCount; i++) {
            if (timHw->tim == timerHardware[i].tim && timerHardware[i].usageFlags & TIM_USE_LED) {
				return true;
            }
        }

        //const timerHardware_t * ledTimHw = timerGetByTag(IO_TAG(WS2811_PIN), TIM_USE_ANY);
        //if (ledTimHw != NULL && timHw->tim == ledTimHw->tim) {
        //    return true;
        //}
    }
#endif

#if defined(USE_ADC)
#if defined(ADC_CHANNEL_1_PIN)
    if (timHw->tag == IO_TAG(ADC_CHANNEL_1_PIN)) {
        return true;
    }
#endif
#if defined(ADC_CHANNEL_2_PIN)
    if (timHw->tag == IO_TAG(ADC_CHANNEL_2_PIN)) {
        return true;
    }
#endif
#if defined(ADC_CHANNEL_3_PIN)
    if (timHw->tag == IO_TAG(ADC_CHANNEL_3_PIN)) {
        return true;
    }
#endif
#if defined(ADC_CHANNEL_4_PIN)
    if (timHw->tag == IO_TAG(ADC_CHANNEL_4_PIN)) {
        return true;
    }
#endif
#if defined(ADC_CHANNEL_5_PIN)
    if (timHw->tag == IO_TAG(ADC_CHANNEL_5_PIN)) {
        return true;
    }
#endif
#if defined(ADC_CHANNEL_6_PIN)
    if (timHw->tag == IO_TAG(ADC_CHANNEL_6_PIN)) {
        return true;
    }
#endif
#endif

    return false;
}

static void timerHardwareOverride(timerHardware_t * timer, bool isCanonicalBeeperPad, bool isCanonicalLedPad) {
    switch (timerOverrides(timer2id(timer->tim))->outputMode) {
        case OUTPUT_MODE_MOTORS:
            timer->usageFlags &= ~(TIM_USE_SERVO|TIM_USE_LED|TIM_USE_BEEPER);
            timer->usageFlags |= TIM_USE_MOTOR;
            break;
        case OUTPUT_MODE_SERVOS:
            timer->usageFlags &= ~(TIM_USE_MOTOR|TIM_USE_LED|TIM_USE_BEEPER);
            timer->usageFlags |= TIM_USE_SERVO;
            break;
        case OUTPUT_MODE_LED:
            // Other channels of this timer share its period register, so they can't
            // be repurposed as motor/servo/BEEPER either. Only the first (canonical)
            // pad is the one ws2811LedStripInit() actually wires up; siblings can still
            // drive a GPIO-only PINIO (binary on/off, no PWM), since that doesn't need
            // the timer's fixed WS2811-bitrate period.
            timer->usageFlags &= ~(TIM_USE_MOTOR|TIM_USE_SERVO|TIM_USE_BEEPER|TIM_USE_LED);
            timer->usageFlags |= TIM_USE_PINIO;
            if (isCanonicalLedPad) {
                timer->usageFlags &= ~TIM_USE_PINIO;
                timer->usageFlags |= TIM_USE_LED;
            }
            break;
        case OUTPUT_MODE_PINIO:
            timer->usageFlags &= ~(TIM_USE_MOTOR|TIM_USE_SERVO|TIM_USE_LED|TIM_USE_BEEPER);
            timer->usageFlags |= TIM_USE_PINIO;
            break;
        case OUTPUT_MODE_BEEPER:
            // Other channels of this timer share its period register, so they can't
            // be repurposed as motor/servo/LED either. They can still drive a GPIO-only
            // PINIO (binary on/off, no PWM), since that doesn't need the timer's period.
            timer->usageFlags &= ~(TIM_USE_MOTOR|TIM_USE_SERVO|TIM_USE_LED|TIM_USE_BEEPER);
            timer->usageFlags |= TIM_USE_PINIO;
            if (isCanonicalBeeperPad) {
                timer->usageFlags &= ~TIM_USE_PINIO;
                timer->usageFlags |= TIM_USE_BEEPER;
            }
            break;
    }
}

bool pwmHasMotorOnTimer(timMotorServoHardware_t * timOutputs, HAL_Timer_t *tim)
{
    for (int i = 0; i < timOutputs->maxTimMotorCount; ++i) {
        if (timOutputs->timMotors[i]->tim == tim) {
            return true;
        }
    }

    return false;
}

bool pwmHasServoOnTimer(timMotorServoHardware_t * timOutputs, HAL_Timer_t *tim)
{
    for (int i = 0; i < timOutputs->maxTimServoCount; ++i) {
        if (timOutputs->timServos[i]->tim == tim) {
            return true;
        }
    }

    return false;
}

uint8_t pwmClaimTimer(HAL_Timer_t *tim, uint32_t usageFlags) {
    uint8_t changed = 0;
    for (int idx = 0; idx < timerHardwareCount; idx++) {
        timerHardware_t *timHw = &timerHardware[idx];
        if (timHw->tim == tim && timHw->usageFlags != usageFlags) {
            timHw->usageFlags = usageFlags;
            changed++;
        }
    }

    return changed;
}

static void pwmAssignOutput(timMotorServoHardware_t *timOutputs, timerHardware_t *timHw, int type)
{
    switch (type) {
        case MAP_TO_MOTOR_OUTPUT:
            timHw->usageFlags &= TIM_USE_MOTOR;
            timOutputs->timMotors[timOutputs->maxTimMotorCount++] = timHw;
            pwmClaimTimer(timHw->tim, timHw->usageFlags);
            break;
        case MAP_TO_SERVO_OUTPUT:
            timHw->usageFlags &= TIM_USE_SERVO;
            timOutputs->timServos[timOutputs->maxTimServoCount++] = timHw;
            pwmClaimTimer(timHw->tim, timHw->usageFlags);
            break;
        case MAP_TO_LED_OUTPUT:
            // Unlike motor/servo, do NOT pwmClaimTimer() here: that propagates
            // this pad's flags to every sibling pad sharing the physical timer,
            // which is correct for motor/servo (a multi-channel timer should
            // offer multiple motor/servo outputs) but wrong for LED — only this
            // one canonical pad is ever driven, and propagating TIM_USE_LED would
            // overwrite siblings' correct TIM_USE_PINIO/BEEPER (from the earlier
            // canonical-pad pass in timerHardwareOverride()) back to a false LED flag.
            timHw->usageFlags &= TIM_USE_LED;
            break;
        default:
            break;
    }
}

static bool motorsUseHardwareTimers(void)
{
    return getMotorProtocolProperties(motorConfig()->motorPwmProtocol)->usesHwTimer;
}

void pwmBuildTimerOutputList(timMotorServoHardware_t *timOutputs)
{
    timOutputs->maxTimMotorCount = 0;
    timOutputs->maxTimServoCount = 0;

    // A motor driven over a serial bus has no pad: reserving one would only take a servo's timer
    const uint8_t motorCount = motorsUseHardwareTimers() ? getMotorCount() : 0;

    // Count servo outputs needed across all mixer profiles, matching
    // computeServoCount() / getServoCount() which also walk all profiles.
    // Using only the active profile would under-count on targets with a second
    // profile that has more servos, causing the simulation to diverge from
    // the real pwmInitServos() result.
    uint8_t minServo = 255, maxServo = 0;
    bool anyServo = false;
    for (int j = 0; j < MAX_MIXER_PROFILE_COUNT; j++) {
        for (int i = 0; i < MAX_SERVO_RULES; i++) {
            if (mixerServoMixersByIndex(j)[i].rate == 0) break;
            uint8_t ch = mixerServoMixersByIndex(j)[i].targetChannel;
            if (ch >= MAX_SUPPORTED_SERVOS) continue;
            if (ch < minServo) minServo = ch;
            if (ch > maxServo) maxServo = ch;
            anyServo = true;
        }
    }
    uint8_t servoCount = anyServo ? (uint8_t)(1 + maxServo - minServo) : 0;

    // Apply all timerOverrides upfront so flag state is stable for both passes
    bool beeperClaimed[HARDWARE_TIMER_DEFINITION_COUNT] = { false };
    bool ledClaimed[HARDWARE_TIMER_DEFINITION_COUNT] = { false };
    for (int idx = 0; idx < timerHardwareCount; idx++) {
        timerHardware_t *timHw = &timerHardware[idx];
        uint8_t timId = timer2id(timHw->tim);
        bool isCanonicalBeeperPad = false;
        if (timerOverrides(timId)->outputMode == OUTPUT_MODE_BEEPER && !beeperClaimed[timId]) {
            beeperClaimed[timId] = true;
            isCanonicalBeeperPad = true;
        }
        bool isCanonicalLedPad = false;
        if (timerOverrides(timId)->outputMode == OUTPUT_MODE_LED && !ledClaimed[timId]) {
            ledClaimed[timId] = true;
            isCanonicalLedPad = true;
        }
        timerHardwareOverride(timHw, isCanonicalBeeperPad, isCanonicalLedPad);
    }

    // Assign outputs in priority order: dedicated first, then auto.
    // Within each pass, array order (S1, S2, ...) is preserved.
    // Motors and servos cannot share a timer, enforced by pwmHasMotorOnTimer/pwmHasServoOnTimer.
    for (int priority = 0; priority < 2; priority++) {
        uint8_t motorIdx = timOutputs->maxTimMotorCount;

        for (int idx = 0; idx < timerHardwareCount; idx++) {
            timerHardware_t *timHw = &timerHardware[idx];
            outputMode_e mode = timerOverrides(timer2id(timHw->tim))->outputMode;
            bool isDedicated = (priority == 0);

            if (checkPwmTimerConflicts(timHw)) {
                if (priority == 0) {
                    LOG_WARNING(PWM, "Timer output %d skipped", idx);
                }
                continue;
            }

            // Motors: dedicated (OUTPUT_MODE_MOTORS) first, then auto
            if (TIM_IS_MOTOR(timHw->usageFlags) && motorIdx < motorCount
                    && !pwmHasServoOnTimer(timOutputs, timHw->tim)
                    && (isDedicated ? mode == OUTPUT_MODE_MOTORS : mode != OUTPUT_MODE_MOTORS)) {
                pwmAssignOutput(timOutputs, timHw, MAP_TO_MOTOR_OUTPUT);
                motorIdx++;
                continue;
            }

            // Servos: dedicated (OUTPUT_MODE_SERVOS) first, then auto
            if (TIM_IS_SERVO(timHw->usageFlags) && timOutputs->maxTimServoCount < servoCount
                    && !pwmHasMotorOnTimer(timOutputs, timHw->tim)
                    && (isDedicated ? mode == OUTPUT_MODE_SERVOS : mode != OUTPUT_MODE_SERVOS)) {
                pwmAssignOutput(timOutputs, timHw, MAP_TO_SERVO_OUTPUT);
                continue;
            }

            // LEDs: only on the auto pass, and only if timer is uncontested
            if (!isDedicated && TIM_IS_LED(timHw->usageFlags) && !isRoutedToUart(timHw)
                    && !pwmHasMotorOnTimer(timOutputs, timHw->tim)
                    && !pwmHasServoOnTimer(timOutputs, timHw->tim)) {
                pwmAssignOutput(timOutputs, timHw, MAP_TO_LED_OUTPUT);
            }
        }
    }

    // the beeper, LED strip and PINIO find their pads by these flags
    for (int idx = 0; idx < timerHardwareCount; idx++) {
        if (isRoutedToUart(&timerHardware[idx])) {
            timerHardware[idx].usageFlags &= ~(TIM_USE_LED | TIM_USE_BEEPER | TIM_USE_PINIO);
        }
    }
}

static bool servosUseHardwareTimers(void)
{
    return servoConfig()->servo_protocol == SERVO_TYPE_PWM ||
        servoConfig()->servo_protocol == SERVO_TYPE_SBUS_PWM;
}

static void pwmInitMotors(timMotorServoHardware_t * timOutputs)
{
    const int motorCount = getMotorCount();

    // Check if too many motors
    if (motorCount > MAX_MOTORS) {
        pwmInitError = PWM_INIT_ERROR_TOO_MANY_MOTORS;
        LOG_ERROR(PWM, "Too many motors. Mixer requested %d, max %d", motorCount, MAX_MOTORS);
        return;
    }

    // Do the pre-configuration. For motors w/o hardware timers this should be sufficient
    pwmMotorPreconfigure();

#ifdef USE_MOTOR_SRXL2
    /*
     * SRXL2 carries one ESC per port, so the mixer's motor count has to be met by
     * that many assigned ports. A motor with no port has nowhere to send its
     * command and no timer output to fall back on, and dropping it silently would
     * mean arming a twin that can only drive one side.
     */
    if (motorConfig()->motorPwmProtocol == PWM_TYPE_SRXL2 && srxl2MotorCount() < motorCount) {
        pwmInitError = PWM_INIT_ERROR_NOT_ENOUGH_MOTOR_OUTPUTS;
        LOG_ERROR(PWM, "Not enough SRXL2 ports. Mixer requested %d, ports %d", motorCount, srxl2MotorCount());
        return;
    }
#endif

    // Now if we need to configure individual motor outputs - do that
    if (!motorsUseHardwareTimers()) {
        LOG_INFO(PWM, "Skipped timer init for motors");
        return;
    }

    // If mixer requests more motors than we have timer outputs - throw an error
    if (motorCount > timOutputs->maxTimMotorCount) {
        pwmInitError = PWM_INIT_ERROR_NOT_ENOUGH_MOTOR_OUTPUTS;
        LOG_ERROR(PWM, "Not enough motor outputs. Mixer requested %d, outputs %d", motorCount, timOutputs->maxTimMotorCount);
        return;
    }

    // Finally initialize individual motor outputs
    for (int idx = 0; idx < motorCount; idx++) {
        const timerHardware_t *timHw = timOutputs->timMotors[idx];
        if (isRoutedToUart(timHw)) {
            pwmInitError = PWM_INIT_ERROR_OUTPUT_ROUTED_TO_UART;
            LOG_ERROR(PWM, "Motor %d output is used by a UART", idx);
            return;
        }
        if (!pwmMotorConfig(timHw, idx, feature(FEATURE_PWM_OUTPUT_ENABLE))) {
            pwmInitError = PWM_INIT_ERROR_TIMER_INIT_FAILED;
            LOG_ERROR(PWM, "Timer allocation failed for motor %d", idx);
            return;
        }
    }
}

static void pwmInitServos(timMotorServoHardware_t * timOutputs)
{
    const int servoCount = getServoCount();

    if (!isMixerUsingServos()) {
        LOG_INFO(PWM, "Mixer does not use servos");
        return;
    }

    // Check if too many servos
    if (servoCount > MAX_SERVOS) {
        pwmInitError = PWM_INIT_ERROR_TOO_MANY_SERVOS;
        LOG_ERROR(PWM, "Too many servos. Mixer requested %d, max %d", servoCount, MAX_SERVOS);
        return;
    }

    // Do the pre-configuration. This should configure non-timer PWM drivers
    pwmServoPreconfigure();

    // Check if we need to init timer output for servos
    if (!servosUseHardwareTimers()) {
        // External PWM servo driver
        LOG_INFO(PWM, "Skipped timer init for servos - using external servo driver");
        return;
    }


    // If mixer requests more servos than we have timer outputs - throw an error
    uint16_t maxServos = timOutputs->maxTimServoCount;
    if (servoConfig()->servo_protocol == SERVO_TYPE_SBUS_PWM) {
        maxServos = MAX(SERVO_SBUS_MAX_SERVOS, timOutputs->maxTimServoCount);
    }

    if (servoCount > maxServos) {
        pwmInitError = PWM_INIT_ERROR_NOT_ENOUGH_SERVO_OUTPUTS;
        LOG_ERROR(PWM, "Too many servos. Mixer requested %d, timer outputs %d", servoCount, timOutputs->maxTimServoCount);
        return;
    }

    // Configure individual servo outputs
    for (int idx = 0; idx < MIN(servoCount, timOutputs->maxTimServoCount); idx++) {
        const timerHardware_t *timHw = timOutputs->timServos[idx];
        if (isRoutedToUart(timHw)) {
            pwmInitError = PWM_INIT_ERROR_OUTPUT_ROUTED_TO_UART;
            LOG_ERROR(PWM, "Servo %d output is used by a UART", idx);
            return;
        }

        if (!pwmServoConfig(timHw, idx, servoConfig()->servoPwmRate, servoConfig()->servoCenterPulse, feature(FEATURE_PWM_OUTPUT_ENABLE))) {
            pwmInitError = PWM_INIT_ERROR_TIMER_INIT_FAILED;
            LOG_ERROR(PWM, "Timer allocation failed for servo %d", idx);
            return;
        }
    }
}

#ifdef USE_SERVO_TESTER
/*
 * The motors keep the pads the regular assignment gave them. Every other
 * servo-capable pad from SERVO_TESTER_FIRST_OUTPUT on becomes a tester servo,
 * whatever the mixer and the PWM output feature say. servoWritePtr stays unset,
 * so the mixer cannot reach these ports.
 */
static void pwmInitServoTester(timMotorServoHardware_t * timOutputs)
{
    uint8_t outputNumber = 0;

    timOutputs->maxTimServoCount = 0;
    for (int idx = 0; idx < timerHardwareCount && timOutputs->maxTimServoCount < MAX_SERVOS; idx++) {
        timerHardware_t *timHw = &timerHardware[idx];

        // numbered like MSP2_INAV_OUTPUT_MAPPING_EXT2
        if (timHw->usageFlags & (TIM_USE_PPM | TIM_USE_PWM)) {
            continue;
        }
        outputNumber++;

        if (!isServoTesterOutputAllowed(outputNumber, timHw->usageFlags, pwmHasMotorOnTimer(timOutputs, timHw->tim))
                || checkPwmTimerConflicts(timHw) || isRoutedToUart(timHw)) {
            continue;
        }

        if (!pwmServoConfig(timHw, timOutputs->maxTimServoCount, SERVO_TESTER_PWM_RATE_HZ, 0, true)) {
            pwmInitError = PWM_INIT_ERROR_TIMER_INIT_FAILED;
            LOG_ERROR(PWM, "Timer allocation failed for servo tester output %d", outputNumber);
            return;
        }

        timHw->usageFlags &= TIM_USE_SERVO;
        timOutputs->timServos[timOutputs->maxTimServoCount++] = timHw;
        servoTesterAddPwmOutput(outputNumber);

        // beeperInit() runs later and would give the shared timer its own period
        for (int i = 0; i < timerHardwareCount; i++) {
            if (timerHardware[i].tim == timHw->tim) {
                timerHardware[i].usageFlags &= ~TIM_USE_BEEPER;
            }
        }
    }
}
#endif

static timMotorServoHardware_t timOutputsStatic;

bool pwmMotorAndServoInit(void)
{
    pwmBuildTimerOutputList(&timOutputsStatic);
    pwmInitMotors(&timOutputsStatic);
#ifdef USE_SERVO_TESTER
    if (isServoTesterActive()) {
        pwmInitServoTester(&timOutputsStatic);
        return (pwmInitError == PWM_INIT_ERROR_NONE);
    }
#endif
    pwmInitServos(&timOutputsStatic);
    return (pwmInitError == PWM_INIT_ERROR_NONE);
}

const timMotorServoHardware_t *pwmGetOutputAssignment(void)
{
    return &timOutputsStatic;
}

#ifdef USE_SERIAL_PADS
uint32_t pwmGetPadFunction(const timerHardware_t *timHw, uint8_t *number)
{
    for (int i = 0; motorsUseHardwareTimers() && i < timOutputsStatic.maxTimMotorCount; i++) {
        if (timOutputsStatic.timMotors[i] == timHw) {
            *number = i + 1;
            return TIM_USE_MOTOR;
        }
    }
    for (int i = 0; servosUseHardwareTimers() && i < timOutputsStatic.maxTimServoCount; i++) {
        if (timOutputsStatic.timServos[i] == timHw) {
            *number = i + 1;
            return TIM_USE_SERVO;
        }
    }
    *number = 0;
    return feature(FEATURE_LED_STRIP) && TIM_IS_LED(timHw->usageFlags) ? TIM_USE_LED : 0;
}
#endif

// Upper bound for timerHardware[] size across all supported targets.
// timerHardwareCount is a runtime value; this constant prevents a VLA on the MSP
// task stack. Targets with 22+ entries (e.g. OMNIBUSF4) need more than MAX_PWM_OUTPUTS.
#define TIMER_HW_MAX 64

// Simulate pwmBuildTimerOutputList() with proposed overrides without modifying live state.
// IMPORTANT: Must only be called from the main loop / MSP task — not ISR-safe.
// timerHardware[].usageFlags are modified in-place during the simulation; this function
// saves and restores them so hardware state is identical on exit.
void pwmCalculateAssignment(timMotorServoHardware_t *out, const uint8_t *proposedModes)
{
    if (timerHardwareCount > TIMER_HW_MAX) {
        return; // Safety guard: target exceeds the buffer — increase TIMER_HW_MAX
    }

    // Snapshot timerHardware flags — pwmBuildTimerOutputList() modifies them in-place
    // via timerHardwareOverride() and pwmClaimTimer().
    uint32_t savedFlags[TIMER_HW_MAX];
    for (int i = 0; i < timerHardwareCount; i++) {
        savedFlags[i] = timerHardware[i].usageFlags;
    }

    // Snapshot timerOverrides config so the proposed values can be applied temporarily.
    uint8_t savedModes[HARDWARE_TIMER_DEFINITION_COUNT];
    for (int i = 0; i < HARDWARE_TIMER_DEFINITION_COUNT; i++) {
        savedModes[i] = timerOverrides(i)->outputMode;
    }

    for (int i = 0; i < HARDWARE_TIMER_DEFINITION_COUNT; i++) {
        timerOverridesMutable(i)->outputMode = proposedModes[i];
    }

    pwmBuildTimerOutputList(out);

    for (int i = 0; i < HARDWARE_TIMER_DEFINITION_COUNT; i++) {
        timerOverridesMutable(i)->outputMode = savedModes[i];
    }
    for (int i = 0; i < timerHardwareCount; i++) {
        timerHardware[i].usageFlags = savedFlags[i];
    }
}

#endif
