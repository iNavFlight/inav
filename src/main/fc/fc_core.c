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
#include <stdlib.h>
#include <stdint.h>

#include "platform.h"

#include "blackbox/blackbox.h"
#include "blackbox/blackbox_io.h"

#include "build/debug.h"

#include "common/maths.h"
#include "common/axis.h"
#include "common/color.h"
#include "common/utils.h"
#include "common/filter.h"

#include "drivers/light_led.h"
#include "drivers/serial.h"
#include "drivers/time.h"
#include "drivers/system.h"
#include "drivers/pwm_output.h"
#include "drivers/dshot/bidir_dshot.h"
#include "drivers/pwm_mapping.h"

#include "sensors/sensors.h"
#include "sensors/diagnostics.h"
#include "sensors/boardalignment.h"
#ifdef USE_CMS
#include "cms/cms.h"
#endif
#include "sensors/acceleration.h"
#include "sensors/barometer.h"
#include "sensors/compass.h"
#include "sensors/pitotmeter.h"
#include "sensors/gyro.h"
#include "sensors/battery.h"
#include "sensors/rangefinder.h"
#include "sensors/opflow.h"
#include "sensors/esc_sensor.h"

#include "fc/fc_core.h"
#include "fc/cli.h"
#include "fc/config.h"
#include "fc/control_profile.h"
#include "fc/multifunction.h"
#include "fc/rc_adjustments.h"
#include "fc/rc_smoothing.h"
#include "fc/rc_controls.h"
#include "fc/rc_curves.h"
#include "fc/rc_modes.h"
#include "fc/runtime_config.h"

#include "io/beeper.h"
#include "io/dashboard.h"
#include "io/gps.h"
#include "io/serial.h"
#include "io/statusindicator.h"
#include "io/asyncfatfs/asyncfatfs.h"
#include "io/piniobox.h"

#include "msp/msp_serial.h"

#include "navigation/navigation.h"
#include "navigation/navigation_vtol_mc_protection.h"

#include "rx/rx.h"
#include "rx/msp.h"

#include "scheduler/scheduler.h"

#include "telemetry/telemetry.h"

#include "flight/mixer_profile.h"
#include "flight/mixer.h"

#include "io/motor_srxl2.h"
#include "flight/servos.h"
#include "flight/pid.h"
#include "flight/imu.h"
#include "flight/rate_dynamics.h"

#include "flight/failsafe.h"
#include "flight/power_limits.h"

#include "config/feature.h"
#include "common/vector.h"
#include "programming/pid.h"

// June 2013     V2.2-dev

enum {
    ALIGN_GYRO = 0,
    ALIGN_ACCEL = 1,
    ALIGN_MAG = 2
};

#define EMERGENCY_ARMING_TIME_WINDOW_MS 10000
#define EMERGENCY_ARMING_COUNTER_STEP_MS 1000
#define EMERGENCY_ARMING_MIN_ARM_COUNT 10
#define EMERGENCY_INFLIGHT_REARM_TIME_WINDOW_MS 5000

timeDelta_t cycleTime = 0;         // this is the number in micro second to achieve a full loop, it can differ a little and is taken into account in the PID loop
static timeUs_t flightTime = 0;
static timeUs_t armTime = 0;

EXTENDED_FASTRAM float dT;

int16_t headFreeModeHold;

uint8_t motorControlEnable = false;

static bool isRXDataNew;
static disarmReason_e lastDisarmReason = DISARM_NONE;
timeUs_t lastDisarmTimeUs = 0;
timeMs_t emergRearmStabiliseTimeout = 0;

static bool prearmWasReset = false; // Prearm must be reset (RC Mode not active) before arming is possible
static timeMs_t prearmActivationTime = 0;

static bool isAccRequired(void) {
    return isModeActivationConditionPresent(BOXNAVPOSHOLD) ||
        isModeActivationConditionPresent(BOXNAVRTH) ||
        isModeActivationConditionPresent(BOXNAVWP) ||
        isModeActivationConditionPresent(BOXANGLE) ||
        isModeActivationConditionPresent(BOXHORIZON) ||
        isModeActivationConditionPresent(BOXNAVALTHOLD) ||
        isModeActivationConditionPresent(BOXHEADINGHOLD) ||
        isModeActivationConditionPresent(BOXNAVLAUNCH) ||
        isModeActivationConditionPresent(BOXTURNASSIST) ||
        isModeActivationConditionPresent(BOXNAVCOURSEHOLD) ||
        isModeActivationConditionPresent(BOXSOARING) ||
        failsafeConfig()->failsafe_procedure != FAILSAFE_PROCEDURE_DROP_IT;
}

bool areSensorsCalibrating(void)
{
#ifdef USE_BARO
    if (sensors(SENSOR_BARO) && !baroIsCalibrationComplete()) {
        return true;
    }
#endif

#ifdef USE_MAG
    if (sensors(SENSOR_MAG) && !compassIsCalibrationComplete()) {
        return true;
    }
#endif

#ifdef USE_PITOT
    if (sensors(SENSOR_PITOT) && !pitotIsCalibrationComplete()) {
        return true;
    }
#endif

    if (!navIsCalibrationComplete() && isAccRequired()) {
        return true;
    }

    if (!accIsCalibrationComplete() && sensors(SENSOR_ACC) && isAccRequired()) {
        return true;
    }

    if (!gyroIsCalibrationComplete()) {
        return true;
    }

    return false;
}

int16_t FAST_CODE getAxisRcCommand(int16_t rawData, int16_t rate, int16_t deadband)
{
    int16_t stickDeflection = 0;

#if defined(SITL_BUILD) // Workaround due to strange bug in GCC > 10.2 https://gcc.gnu.org/bugzilla/show_bug.cgi?id=108914
    const int16_t value = rawData - PWM_RANGE_MIDDLE;
    if (value < -500) {
        stickDeflection = -500;
    } else if (value > 500) {
        stickDeflection = 500;
    } else {
        stickDeflection = value;
    }
#else
    stickDeflection = constrain(rawData - PWM_RANGE_MIDDLE, -500, 500);
#endif

    stickDeflection = applyDeadbandRescaled(stickDeflection, deadband, -500, 500);
    return rcLookup(stickDeflection, rate);
}

static RP2350_FAST_CODE void updateArmingStatus(void)
{
    if (ARMING_FLAG(ARMED)) {
        LED0_ON;
    } else {
        /* CHECK: Run-time calibration */
        static bool calibratingFinishedBeep = false;
        if (areSensorsCalibrating()) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_SENSORS_CALIBRATING);
            calibratingFinishedBeep = false;
        }
        else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_SENSORS_CALIBRATING);

            if (!calibratingFinishedBeep) {
                calibratingFinishedBeep = true;
                beeper(BEEPER_RUNTIME_CALIBRATION_DONE);
            }
        }

        /* CHECK: RX signal */
        if (!failsafeIsReceivingRxData()) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_RC_LINK);
        }
        else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_RC_LINK);
        }

        /* CHECK: Throttle */
        if (!armingConfig()->fixed_wing_auto_arm) {
            // Don't want this check if fixed_wing_auto_arm is in use - machine arms on throttle > LOW
            if (throttleStickIsLow()) {
                DISABLE_ARMING_FLAG(ARMING_DISABLED_THROTTLE);
            } else {
                ENABLE_ARMING_FLAG(ARMING_DISABLED_THROTTLE);
            }
        }

        /* CHECK: pitch / roll sticks centered when NAV_LAUNCH_MODE enabled */
        if (isNavLaunchEnabled()) {
            if (isRollPitchStickDeflected(CONTROL_DEADBAND)) {
                ENABLE_ARMING_FLAG(ARMING_DISABLED_ROLLPITCH_NOT_CENTERED);
            } else {
                DISABLE_ARMING_FLAG(ARMING_DISABLED_ROLLPITCH_NOT_CENTERED);
            }
        }

        /* CHECK: Angle */
        if (!STATE(SMALL_ANGLE)) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_NOT_LEVEL);
        }
        else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_NOT_LEVEL);
        }

        /* CHECK: CPU load */
        if (isSystemOverloaded()) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_SYSTEM_OVERLOADED);
        }
        else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_SYSTEM_OVERLOADED);
        }

        /* CHECK: Navigation safety */
        if (navigationIsBlockingArming(NULL) != NAV_ARMING_BLOCKER_NONE) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_NAVIGATION_UNSAFE);
        }
        else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_NAVIGATION_UNSAFE);
        }

#if defined(USE_MAG)
        /* CHECK: */
        if (sensors(SENSOR_MAG) && !STATE(COMPASS_CALIBRATED)) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_COMPASS_NOT_CALIBRATED);
        }
        else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_COMPASS_NOT_CALIBRATED);
        }
#endif

#ifdef USE_GEOZONE
        if (feature(FEATURE_GEOZONE) && geozoneIsBlockingArming()) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_GEOZONE);
        } else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_GEOZONE);
        }
#endif

        /* CHECK: */
        // Require ACC calibration only if any of the setting might require it
        if (sensors(SENSOR_ACC) && !STATE(ACCELEROMETER_CALIBRATED) && isAccRequired()) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_ACCELEROMETER_NOT_CALIBRATED);
        }
        else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_ACCELEROMETER_NOT_CALIBRATED);
        }

        /* CHECK: */
        bool escLinkMissing = false;
#ifdef USE_MOTOR_SRXL2
        /*
         * An SRXL2 ESC left unanswered in the third of a second after it gains
         * power never links, and the throttle reaches nothing. Arming meanwhile
         * commands a motor that is not listening - the model looks armed, the
         * telemetry looks sane, and the propeller does not turn.
         *
         * Refuse to arm until the link is up and the ESC obeys the throttle: 10 s
         * after it powers up, or after the board's start-up where both share a
         * battery (about 16 s after power on a Lucid H7). Where it never comes, it
         * is the difference between finding out on the bench and finding out on
         * the takeoff roll.
         */
        escLinkMissing = (motorConfig()->motorPwmProtocol == PWM_TYPE_SRXL2)
                         && !srxl2MotorIsConnected();
#ifdef USE_SIMULATOR
        // Not while a simulator flies the aircraft: HITL disables the outputs itself, so
        // there is no motor to command and nothing this would protect
        escLinkMissing = escLinkMissing && !ARMING_FLAG(SIMULATOR_MODE_HITL);
#endif
#endif
        if (!isHardwareHealthy() || escLinkMissing) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_HARDWARE_FAILURE);
        }
        else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_HARDWARE_FAILURE);
        }

        /* CHECK: BOXFAILSAFE */
        if (IS_RC_MODE_ACTIVE(BOXFAILSAFE)) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_BOXFAILSAFE);
        }
        else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_BOXFAILSAFE);
        }

        /* CHECK: Do not allow arming if Servo AutoTrim is enabled */
        if (IS_RC_MODE_ACTIVE(BOXAUTOTRIM)) {
           ENABLE_ARMING_FLAG(ARMING_DISABLED_SERVO_AUTOTRIM);
        }
        else {
           DISABLE_ARMING_FLAG(ARMING_DISABLED_SERVO_AUTOTRIM);
        }

#ifdef USE_DSHOT
        /* CHECK: Don't arm if the DShot beeper was used recently, as there is a minimum delay before sending the next DShot command */
        if (micros() - getLastDshotBeeperCommandTimeUs() < getDShotBeaconGuardDelayUs()) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_DSHOT_BEEPER);
        } else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_DSHOT_BEEPER);
        }
#else
        DISABLE_ARMING_FLAG(ARMING_DISABLED_DSHOT_BEEPER);
#endif

        if (isModeActivationConditionPresent(BOXPREARM)) {
            if (IS_RC_MODE_ACTIVE(BOXPREARM)) {
                if (prearmWasReset && (armingConfig()->prearmTimeoutMs == 0 || millis() - prearmActivationTime < armingConfig()->prearmTimeoutMs)) {
                    DISABLE_ARMING_FLAG(ARMING_DISABLED_NO_PREARM);
                } else {
                    ENABLE_ARMING_FLAG(ARMING_DISABLED_NO_PREARM);
                }
            } else {
                prearmWasReset = true;
                prearmActivationTime = millis();
                ENABLE_ARMING_FLAG(ARMING_DISABLED_NO_PREARM);
            }
        } else {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_NO_PREARM);
        }

        if (ARMING_FLAG(ARMING_DISABLED_LANDING_DETECTED) && !IS_RC_MODE_ACTIVE(BOXARM)) {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_LANDING_DETECTED);
        }

        /* CHECK: Arming switch */
        // If arming is disabled and the ARM switch is on
        // Note that this should be last check so all other blockers could be cleared correctly
        // if blocking modes are linked to the same RC channel
        if (isArmingDisabled() && IS_RC_MODE_ACTIVE(BOXARM)) {
            ENABLE_ARMING_FLAG(ARMING_DISABLED_ARM_SWITCH);
        } else if (!IS_RC_MODE_ACTIVE(BOXARM)) {
            DISABLE_ARMING_FLAG(ARMING_DISABLED_ARM_SWITCH);
        }

        if (isArmingDisabled()) {
            warningLedFlash();
        } else {
            warningLedDisable();
        }

        warningLedUpdate();
    }
}

static bool emergencyArmingCanOverrideArmingDisabled(void)
{
    uint32_t armingPrevention = armingFlags & ARMING_DISABLED_ALL_FLAGS;
    armingPrevention &= ~ARMING_DISABLED_EMERGENCY_OVERRIDE;
    return armingPrevention == 0;
}

static bool emergencyArmingIsEnabled(void)
{
    return emergencyArmingUpdate(IS_RC_MODE_ACTIVE(BOXARM), false) && emergencyArmingCanOverrideArmingDisabled();
}

static RP2350_FAST_CODE void processPilotAndFailSafeActions(float dT)
{
    if (failsafeShouldApplyControlInput()) {
        // Failsafe will apply rcCommand for us
        failsafeApplyControlInput();
    }
    else {
#ifdef USE_CMS
        // In-flight CMS menu: override stick commands with neutral values
        // so the aircraft continues flying in its current nav mode.
        // Throttle passes through since nav modes manage it automatically.
        // IMPORTANT: Do not skip failsafeUpdateRcCommandValues() - the failsafe
        // system must keep receiving updates to detect RC link loss.
        if (cmsInMenu && ARMING_FLAG(ARMED)) {
            rcCommand[ROLL]  = 0;
            rcCommand[PITCH] = 0;
            rcCommand[YAW]   = 0;
            rcCommand[THROTTLE] = throttleStickMixedValue();

            if (isRXDataNew) {
                failsafeUpdateRcCommandValues();
            }
            return;
        }
#endif
        // Compute ROLL PITCH and YAW command.
        // Only recompute when the RX task has delivered new data (~50 Hz).
        {
            static int16_t cachedCmd[3] = {0, 0, 0};
            if (isRXDataNew) {
                cachedCmd[ROLL]  = getAxisRcCommand(rxGetChannelValue(ROLL),
                    FLIGHT_MODE(MANUAL_MODE) ? currentControlProfile->manual.rcExpo8 : currentControlProfile->stabilized.rcExpo8,
                    rcControlsConfig()->deadband);
                cachedCmd[PITCH] = getAxisRcCommand(rxGetChannelValue(PITCH),
                    FLIGHT_MODE(MANUAL_MODE) ? currentControlProfile->manual.rcExpo8 : currentControlProfile->stabilized.rcExpo8,
                    rcControlsConfig()->deadband);
                cachedCmd[YAW]   = -getAxisRcCommand(rxGetChannelValue(YAW),
                    FLIGHT_MODE(MANUAL_MODE) ? currentControlProfile->manual.rcYawExpo8 : currentControlProfile->stabilized.rcYawExpo8,
                    rcControlsConfig()->yaw_deadband);
            }
            rcCommand[ROLL]  = cachedCmd[ROLL];
            rcCommand[PITCH] = cachedCmd[PITCH];
            rcCommand[YAW]   = cachedCmd[YAW];
        }

        // Apply manual control rates
        if (FLIGHT_MODE(MANUAL_MODE)) {
            rcCommand[ROLL] = rcCommand[ROLL] * currentControlProfile->manual.rates[FD_ROLL] / 100L;
            rcCommand[PITCH] = rcCommand[PITCH] * currentControlProfile->manual.rates[FD_PITCH] / 100L;
            rcCommand[YAW] = rcCommand[YAW] * currentControlProfile->manual.rates[FD_YAW] / 100L;
        } else {
            DEBUG_SET(DEBUG_RATE_DYNAMICS, 0, rcCommand[ROLL]);
            rcCommand[ROLL] = applyRateDynamics(rcCommand[ROLL], ROLL, dT);

            DEBUG_SET(DEBUG_RATE_DYNAMICS, 2, rcCommand[PITCH]);
            rcCommand[PITCH] = applyRateDynamics(rcCommand[PITCH], PITCH, dT);

            DEBUG_SET(DEBUG_RATE_DYNAMICS, 4, rcCommand[YAW]);
            rcCommand[YAW] = applyRateDynamics(rcCommand[YAW], YAW, dT);

            navigationVtolMcProtectionApplyStabilizedCommandShaping(&rcCommand[ROLL], &rcCommand[PITCH], &rcCommand[YAW]);

            DEBUG_SET(DEBUG_RATE_DYNAMICS, 1, rcCommand[ROLL]);
            DEBUG_SET(DEBUG_RATE_DYNAMICS, 3, rcCommand[PITCH]);
            DEBUG_SET(DEBUG_RATE_DYNAMICS, 5, rcCommand[YAW]);

        }

        //Compute THROTTLE command
        rcCommand[THROTTLE] = throttleStickMixedValue();

        // Signal updated rcCommand values to Failsafe system when new RC data arrived
        if (isRXDataNew) {
            failsafeUpdateRcCommandValues();
        }

        if (FLIGHT_MODE(HEADFREE_MODE)) {
            const float radDiff = degreesToRadians(DECIDEGREES_TO_DEGREES(attitude.values.yaw) - headFreeModeHold);
            const float cosDiff = cos_approx(radDiff);
            const float sinDiff = sin_approx(radDiff);
            const int16_t rcCommand_PITCH = rcCommand[PITCH] * cosDiff + rcCommand[ROLL] * sinDiff;
            rcCommand[ROLL] = rcCommand[ROLL] * cosDiff - rcCommand[PITCH] * sinDiff;
            rcCommand[PITCH] = rcCommand_PITCH;
        }
    }
}

void disarm(disarmReason_e disarmReason)
{
    if (ARMING_FLAG(ARMED)) {
        lastDisarmReason = disarmReason;
        lastDisarmTimeUs = micros();
        DISABLE_ARMING_FLAG(ARMED);
        DISABLE_STATE(IN_FLIGHT_EMERG_REARM);
#ifdef USE_DSHOT
        if (FLIGHT_MODE(TURTLE_MODE)) {
            sendDShotCommand(DSHOT_CMD_SPIN_DIRECTION_NORMAL);
            DISABLE_FLIGHT_MODE(TURTLE_MODE);
        }
#endif
        statsOnDisarm();
        logicConditionReset();
        navigationVtolMcProtectionResetTransientStates();

#ifdef USE_PROGRAMMING_FRAMEWORK
        programmingPidReset();
#endif
        beeper(BEEPER_DISARMING);      // emit disarm tone

        prearmWasReset = false;
    }
}

timeUs_t getLastDisarmTimeUs(void) {
    return lastDisarmTimeUs;
}

disarmReason_e getDisarmReason(void)
{
    return lastDisarmReason;
}

bool emergencyArmingUpdate(bool armingSwitchIsOn, bool forceArm)
{
    if (ARMING_FLAG(ARMED)) {
        return false;
    }

    static timeMs_t timeout = 0;
    static int8_t counter = 0;
    static bool toggle;
    timeMs_t currentTimeMs = millis();

    if (timeout && currentTimeMs > timeout) {
        timeout += EMERGENCY_ARMING_COUNTER_STEP_MS;
        counter -= counter ? 1 : 0;
        if (!counter) {
            timeout = 0;
        }
    }

    if (armingSwitchIsOn) {
        if (!timeout && toggle) {
            timeout = currentTimeMs + EMERGENCY_ARMING_TIME_WINDOW_MS;
        }
        counter += toggle;
        toggle = false;
    } else {
        toggle = true;
    }

    if (forceArm) {
        counter = EMERGENCY_ARMING_MIN_ARM_COUNT;
    }

    return counter >= EMERGENCY_ARMING_MIN_ARM_COUNT;
}

static bool emergInflightRearmCheck(void)
{
    /* Emergency rearm allowed within 5s timeout period after disarm if craft still flying */
    timeMs_t currentTimeMs = millis();

    if ((lastDisarmReason != DISARM_SWITCH) ||
        (currentTimeMs > US2MS(lastDisarmTimeUs) + EMERGENCY_INFLIGHT_REARM_TIME_WINDOW_MS)) {
        return false;
    }

    // allow emergency rearm if MR has vertical speed at least 1.5 sec after disarm indicating still flying
    bool mcDisarmVertVelCheck = STATE(MULTIROTOR) && (currentTimeMs > US2MS(lastDisarmTimeUs) + 1500) && fabsf(getEstimatedActualVelocity(Z)) > 100.0f;

    if (isProbablyStillFlying() || mcDisarmVertVelCheck) {
        return true;
    }

    return false;   // craft doesn't appear to be flying, don't allow emergency rearm
}

bool emergInflightRearmEnabled(void)
{
    emergRearmStabiliseTimeout = 0;

    if (emergInflightRearmCheck()) {
        emergRearmStabiliseTimeout = millis() + 5000;  // activate Angle mode for 5s after rearm to help stabilise craft
        ENABLE_STATE(IN_FLIGHT_EMERG_REARM);
        return true;
    }

    return false;   // craft doesn't appear to be flying, don't allow emergency rearm
}

#ifdef USE_DSHOT_BIDIR
// As in Betaflight: the ESC sends EDT frames only after being asked and forgets it on power-up,
// so ask on every arm, while the motors are still stopped and the ESC accepts commands
static void requestDshotExtendedTelemetry(void)
{
    if (dshotTelemetryIsActive() && motorConfig()->useDshotEdt) {
        sendDShotCommand(DSHOT_CMD_EXTENDED_TELEMETRY_ENABLE);
    }
}
#endif

void tryArm(void)
{
    updateArmingStatus();

    if (ARMING_FLAG(ARMED)) {
        return;
    }

#ifdef USE_DSHOT
#ifdef USE_MULTI_FUNCTIONS
    const bool turtleIsActive = IS_RC_MODE_ACTIVE(BOXTURTLE) || MULTI_FUNC_FLAG(MF_TURTLE_MODE);
#else
    const bool turtleIsActive = IS_RC_MODE_ACTIVE(BOXTURTLE);
#endif
    if (STATE(MULTIROTOR) && turtleIsActive && !FLIGHT_MODE(TURTLE_MODE) && emergencyArmingCanOverrideArmingDisabled() && isMotorProtocolDshot()) {
#ifdef USE_DSHOT_BIDIR
        requestDshotExtendedTelemetry();
#endif
        sendDShotCommand(DSHOT_CMD_SPIN_DIRECTION_REVERSED);
        ENABLE_ARMING_FLAG(ARMED);
        ENABLE_FLIGHT_MODE(TURTLE_MODE);
        return;
    }
#endif

#ifdef USE_PROGRAMMING_FRAMEWORK
    if (emergInflightRearmEnabled() || !isArmingDisabled() || emergencyArmingIsEnabled() ||
        // The failsafe lockout must survive the override, or it re-arms right after a failsafe disarm
        (LOGIC_CONDITION_GLOBAL_FLAG(LOGIC_CONDITION_GLOBAL_FLAG_OVERRIDE_ARMING_SAFETY) &&
         !ARMING_FLAG(ARMING_DISABLED_FAILSAFE_SYSTEM))) {
#else
    if (emergInflightRearmEnabled() || !isArmingDisabled() || emergencyArmingIsEnabled()) {
#endif
        // If nav_extra_arming_safety was bypassed we always
        // allow bypassing it even without the sticks set
        // in the correct position to allow re-arming quickly
        // in case of a mid-air accidental disarm.
        bool usedBypass = false;
        navigationIsBlockingArming(&usedBypass);
        if (usedBypass) {
            ENABLE_STATE(NAV_EXTRA_ARMING_SAFETY_BYPASSED);
        }

        lastDisarmReason = DISARM_NONE;

#ifdef USE_DSHOT_BIDIR
        requestDshotExtendedTelemetry();
#endif
        ENABLE_ARMING_FLAG(ARMED);
        ENABLE_ARMING_FLAG(WAS_EVER_ARMED);
        //It is required to inform the mixer that arming was executed and it has to switch to the FORWARD direction
        ENABLE_STATE(SET_REVERSIBLE_MOTORS_FORWARD);

        if (!STATE(IN_FLIGHT_EMERG_REARM)) {
            resetLandingDetectorActiveState();  // reset landing detector after arming to avoid false detection before flight
            logicConditionReset();
#ifdef USE_PROGRAMMING_FRAMEWORK
            programmingPidReset();
#endif
        }

        headFreeModeHold = DECIDEGREES_TO_DEGREES(attitude.values.yaw);

        resetHeadingHoldTarget(DECIDEGREES_TO_DEGREES(attitude.values.yaw));

        //beep to indicate arming
        if (navigationPositionEstimateIsHealthy()) {
            beeper(BEEPER_ARMING_GPS_FIX);
        } else {
            beeper(BEEPER_ARMING);
        }

        statsOnArm();

        return;
    }

    if (!ARMING_FLAG(ARMED)) {
        // Only beep if blocked by something other than DShot beeper guard delay to avoid feedback loop
        if (armingFlags & ~ARMING_DISABLED_DSHOT_BEEPER) {
            beeperConfirmationBeeps(1);
        }
    }
}

bool fcSetArmState(bool arm)
{
    if (arm) {
        tryArm();
    } else {
        disarm(DISARM_SWITCH);
    }

    return (ARMING_FLAG(ARMED) != 0) == arm;
}

#define TELEMETRY_FUNCTION_MASK (FUNCTION_TELEMETRY_HOTT | FUNCTION_TELEMETRY_SMARTPORT | FUNCTION_TELEMETRY_LTM | FUNCTION_TELEMETRY_MAVLINK | FUNCTION_TELEMETRY_IBUS)

void releaseSharedTelemetryPorts(void) {
    serialPort_t *sharedPort = findSharedSerialPort(TELEMETRY_FUNCTION_MASK, FUNCTION_MSP);
    while (sharedPort) {
        mspSerialReleasePortIfAllocated(sharedPort);
        sharedPort = findNextSharedSerialPort(TELEMETRY_FUNCTION_MASK, FUNCTION_MSP);
    }
}

void processRx(timeUs_t currentTimeUs)
{
    // Calculate RPY channel data
    calculateRxChannelsAndUpdateFailsafe(currentTimeUs);

    // in 3D mode, we need to be able to disarm by switch at any time
    if (feature(FEATURE_REVERSIBLE_MOTORS)) {
        if (!IS_RC_MODE_ACTIVE(BOXARM)) {
            disarm(DISARM_SWITCH_3D);
        }
    }

    updateRSSI(currentTimeUs);

    // Update failsafe monitoring system
    if (currentTimeUs > FAILSAFE_POWER_ON_DELAY_US && !failsafeIsMonitoring()) {
        failsafeStartMonitoring();
    }

    failsafeUpdateState();

    const bool throttleIsLow = throttleStickIsLow();

    // When armed and motors aren't spinning, do beeps periodically
    if (ARMING_FLAG(ARMED) && ifMotorstopFeatureEnabled() && !STATE(FIXED_WING_LEGACY)) {
        static bool armedBeeperOn = false;

        if (throttleIsLow) {
            beeper(BEEPER_ARMED);
            armedBeeperOn = true;
        } else if (armedBeeperOn) {
            beeperSilence();
            armedBeeperOn = false;
        }
    }

    processRcStickPositions(throttleIsLow);
    processAirmode();
    updateActivatedModes();

#ifdef USE_PINIOBOX
    pinioBoxUpdate();
#endif

    if (!cliMode) {
        bool canUseRxData = rxIsReceivingSignal() && !FLIGHT_MODE(FAILSAFE_MODE);
        updateAdjustmentStates(canUseRxData);
        processRcAdjustments(CONST_CAST(controlConfig_t*, currentControlProfile), canUseRxData);
    }

    // Angle mode forced on briefly after emergency inflight rearm to help stabilise attitude (currently limited to MR)
    bool emergRearmAngleEnforce = STATE(MULTIROTOR) && emergRearmStabiliseTimeout > US2MS(currentTimeUs);
    bool autoEnableAngle = failsafeRequiresAngleMode() || navigationRequiresAngleMode() || emergRearmAngleEnforce;

    /* Disable stabilised modes initially, will be enabled as required with priority ANGLE > HORIZON > ANGLEHOLD
     * MANUAL mode has priority over these modes except when ANGLE auto enabled */
    DISABLE_FLIGHT_MODE(ANGLE_MODE);
    DISABLE_FLIGHT_MODE(HORIZON_MODE);
    DISABLE_FLIGHT_MODE(ANGLEHOLD_MODE);

    if (sensors(SENSOR_ACC) && (!FLIGHT_MODE(MANUAL_MODE) || autoEnableAngle)) {
        if (IS_RC_MODE_ACTIVE(BOXANGLE) || autoEnableAngle) {
            ENABLE_FLIGHT_MODE(ANGLE_MODE);
        } else if (IS_RC_MODE_ACTIVE(BOXHORIZON)) {
            ENABLE_FLIGHT_MODE(HORIZON_MODE);
        } else if (STATE(AIRPLANE) && IS_RC_MODE_ACTIVE(BOXANGLEHOLD)) {
            ENABLE_FLIGHT_MODE(ANGLEHOLD_MODE);
        }
    }

    if (FLIGHT_MODE(ANGLE_MODE) || FLIGHT_MODE(HORIZON_MODE)) {
        LED1_ON;
    } else {
        LED1_OFF;
    }

    /* Flaperon mode */
    if (IS_RC_MODE_ACTIVE(BOXFLAPERON) && STATE(FLAPERON_AVAILABLE)) {
        ENABLE_FLIGHT_MODE(FLAPERON);
    } else {
        DISABLE_FLIGHT_MODE(FLAPERON);
    }

    /* Turn assistant mode */
    if (IS_RC_MODE_ACTIVE(BOXTURNASSIST) || navigationRequiresTurnAssistance()) {
         ENABLE_FLIGHT_MODE(TURN_ASSISTANT);
    } else {
        DISABLE_FLIGHT_MODE(TURN_ASSISTANT);
    }

    if (sensors(SENSOR_ACC)) {
        if (IS_RC_MODE_ACTIVE(BOXHEADINGHOLD)) {
            if (!FLIGHT_MODE(HEADING_MODE)) {
                resetHeadingHoldTarget(DECIDEGREES_TO_DEGREES(attitude.values.yaw));
                ENABLE_FLIGHT_MODE(HEADING_MODE);
            }
        } else {
            DISABLE_FLIGHT_MODE(HEADING_MODE);
        }
    }

#if defined(USE_MAG)
    if (sensors(SENSOR_ACC) || sensors(SENSOR_MAG)) {
        if (IS_RC_MODE_ACTIVE(BOXHEADFREE) && STATE(MULTIROTOR)) {
            ENABLE_FLIGHT_MODE(HEADFREE_MODE);
        } else {
            DISABLE_FLIGHT_MODE(HEADFREE_MODE);
        }
        if (IS_RC_MODE_ACTIVE(BOXHEADADJ) && STATE(MULTIROTOR)) {
            headFreeModeHold = DECIDEGREES_TO_DEGREES(attitude.values.yaw); // acquire new heading
        }
    }
#endif

    // Handle passthrough mode
    if (STATE(FIXED_WING_LEGACY)) {
        if ((IS_RC_MODE_ACTIVE(BOXMANUAL) && !navigationRequiresAngleMode() && !failsafeRequiresAngleMode()) ||    // Normal activation of passthrough
            (!ARMING_FLAG(ARMED) && areSensorsCalibrating())){                                                              // Backup - if we are not armed - enforce passthrough while calibrating
            ENABLE_FLIGHT_MODE(MANUAL_MODE);
        } else {
            DISABLE_FLIGHT_MODE(MANUAL_MODE);
        }
    } else {
        DISABLE_FLIGHT_MODE(MANUAL_MODE);
    }

    /* In airmode Iterm should be prevented to grow when Low thottle and Roll + Pitch Centered.
       This is needed to prevent Iterm winding on the ground, but keep full stabilisation on 0 throttle while in air
       Low Throttle + roll and Pitch centered is assuming the copter is on the ground. Done to prevent complex air/ground detections */

    if (!ARMING_FLAG(ARMED)) {
        DISABLE_STATE(ANTI_WINDUP_DEACTIVATED);
    }

    const rollPitchStatus_e rollPitchStatus = calculateRollPitchCenterStatus();

    // In MANUAL mode we reset integrators prevent I-term wind-up (PID output is not used in MANUAL)
    if (FLIGHT_MODE(MANUAL_MODE) || !ARMING_FLAG(ARMED)) {
        DISABLE_STATE(ANTI_WINDUP);
        pidResetErrorAccumulators();
    }
    else if (rcControlsConfig()->airmodeHandlingType == STICK_CENTER) {
        if (throttleIsLow) {
            if (STATE(AIRMODE_ACTIVE)) {
                if ((rollPitchStatus == CENTERED) || (ifMotorstopFeatureEnabled() && !STATE(FIXED_WING_LEGACY))) {
                    ENABLE_STATE(ANTI_WINDUP);
                }
                else {
                    DISABLE_STATE(ANTI_WINDUP);
                }
            }
            else {
                DISABLE_STATE(ANTI_WINDUP);
                pidResetErrorAccumulators();
            }
        }
        else {
            DISABLE_STATE(ANTI_WINDUP);
        }
    }
    else if (rcControlsConfig()->airmodeHandlingType == STICK_CENTER_ONCE) {
        if (throttleIsLow) {
            if (STATE(AIRMODE_ACTIVE)) {
                if ((rollPitchStatus == CENTERED) && !STATE(ANTI_WINDUP_DEACTIVATED)) {
                    ENABLE_STATE(ANTI_WINDUP);
                }
                else {
                    DISABLE_STATE(ANTI_WINDUP);
                }
            }
            else {
                DISABLE_STATE(ANTI_WINDUP);
                pidResetErrorAccumulators();
            }
        }
        else {
            DISABLE_STATE(ANTI_WINDUP);
            if (rollPitchStatus != CENTERED) {
                ENABLE_STATE(ANTI_WINDUP_DEACTIVATED);
            }
        }
    }
    else if (rcControlsConfig()->airmodeHandlingType == THROTTLE_THRESHOLD) {
        DISABLE_STATE(ANTI_WINDUP);
        //This case applies only to MR when Airmode management is throttle threshold activated
        if (throttleIsLow && !STATE(AIRMODE_ACTIVE)) {
            pidResetErrorAccumulators();
        }
    }
//---------------------------------------------------------
    if (currentMixerConfig.platformType == PLATFORM_AIRPLANE) {
        DISABLE_FLIGHT_MODE(HEADFREE_MODE);
    }

#if defined(USE_AUTOTUNE_FIXED_WING) || defined(USE_AUTOTUNE_MULTIROTOR)
    autotuneUpdateState();
#endif

#ifdef USE_TELEMETRY
    if (feature(FEATURE_TELEMETRY)) {
        if ((!telemetryConfig()->telemetry_switch && ARMING_FLAG(ARMED)) ||
                (telemetryConfig()->telemetry_switch && IS_RC_MODE_ACTIVE(BOXTELEMETRY))) {

            releaseSharedTelemetryPorts();
        } else {
            // the telemetry state must be checked immediately so that shared serial ports are released.
            telemetryCheckState();
            mspSerialAllocatePorts();
        }
    }
#endif
    // Sound a beeper if the flight mode state has changed
    updateFlightModeChangeBeeper();
}

// Function for loop trigger
void FAST_CODE taskGyro(timeUs_t currentTimeUs) {
    UNUSED(currentTimeUs);
    // getTaskDeltaTime() returns delta time frozen at the moment of entering the scheduler. currentTime is frozen at the very same point.
    // To make busy-waiting timeout work we need to account for time spent within busy-waiting loop
    const timeDelta_t currentDeltaTime = getTaskDeltaTime(TASK_SELF);

    /* Update actual hardware readings */
    gyroUpdate();

#ifdef USE_OPFLOW
    if (sensors(SENSOR_OPFLOW)) {
        opflowGyroUpdateCallback(currentDeltaTime);
    }
#endif
}

static void applyThrottleTiltCompensation(void)
{
    if (STATE(MULTIROTOR)) {
        int16_t thrTiltCompStrength = 0;

        if (navigationRequiresThrottleTiltCompensation()) {
            thrTiltCompStrength = 100;
        }
        else if (systemConfig()->throttle_tilt_compensation_strength && (FLIGHT_MODE(ANGLE_MODE) || FLIGHT_MODE(HORIZON_MODE))) {
            thrTiltCompStrength = systemConfig()->throttle_tilt_compensation_strength;
        }

        if (thrTiltCompStrength) {
            const int throttleIdleValue = getThrottleIdleValue();
            float tiltCompFactor = 1.0f / constrainf(calculateCosTiltAngle(), 0.6f, 1.0f);  // max tilt about 50 deg
            tiltCompFactor = 1.0f + (tiltCompFactor - 1.0f) * (thrTiltCompStrength / 100.f);

            rcCommand[THROTTLE] = setDesiredThrottle(throttleIdleValue + (rcCommand[THROTTLE] - throttleIdleValue) * tiltCompFactor, false);
        }
    }
}

bool isMspConfigActive(bool isActive)
{
    static timeMs_t lastActive = 0;

    if (isActive) {
        lastActive = millis();
    }

    return millis() - lastActive < 1000;
}
#ifdef USE_BLACKBOX
static void processBlackbox(void)
{
    if (getBlackboxState() == BLACKBOX_STATE_DISABLED || isBlackboxDeviceFull()) {
        return;
    }

    /* Logging with arm_control set to -1 inhibited when connected to Configurator to avoid Blackbox setting issues */
    if (getBlackboxState() == BLACKBOX_STATE_STOPPED) {
        if ((blackboxConfig()->arm_control == -1 && !areSensorsCalibrating() && !isMspConfigActive(NULL)) || ARMING_FLAG(ARMED)) {
            serialPort_t *sharedBlackboxAndMspPort = findSharedSerialPort(FUNCTION_BLACKBOX, FUNCTION_MSP);
            if (sharedBlackboxAndMspPort) {
                mspSerialReleasePortIfAllocated(sharedBlackboxAndMspPort);
            }

            blackboxStart();
        }
    } else if (!ARMING_FLAG(ARMED)) {
        if ((blackboxConfig()->arm_control == -1 && isMspConfigActive(NULL)) ||
            (blackboxConfig()->arm_control >= 0 && micros() - lastDisarmTimeUs > (timeUs_t)(USECS_PER_SEC * blackboxConfig()->arm_control))) {

            blackboxFinish();
        }
    }

    blackboxUpdate(micros());
}
#endif
RP2350_FAST_CODE void taskMainPidLoop(timeUs_t currentTimeUs)
{

    cycleTime = getTaskDeltaTime(TASK_SELF);
    dT = US2S(cycleTime);

    bool fwLaunchIsActive = STATE(AIRPLANE) && isNavLaunchEnabled() && armTime == 0;

    if (ARMING_FLAG(ARMED) && (!STATE(AIRPLANE) || !fwLaunchIsActive || fixedWingLaunchStatus() >= FW_LAUNCH_DETECTED)) {
        flightTime += cycleTime;
        armTime += cycleTime;
        updateAccExtremes();
    }

    if (!ARMING_FLAG(ARMED)) {
        armTime = 0;

        // Delay saving for 0.5s to allow other functions to process save actions on disarm
        if (!emergInflightRearmCheck() && currentTimeUs - lastDisarmTimeUs > USECS_PER_SEC / 2) {
            processDelayedSave();
        }
    }

    if (armTime > 1 * USECS_PER_SEC) {     // reset in flight emerg rearm flag 1 sec after arming once it's served its purpose
        DISABLE_STATE(IN_FLIGHT_EMERG_REARM);
    }

#if defined(SITL_BUILD)
    if (ARMING_FLAG(SIMULATOR_MODE_HITL) || lockMainPID()) {
#endif

    gyroFilter();

    imuUpdateAccelerometer();
    imuUpdateAttitude(currentTimeUs);

#if defined(SITL_BUILD)
    }
#endif

    processPilotAndFailSafeActions(dT);

    // Check battery, GPS signal, arming status etc @ 200 Hz
    static uint8_t armingStatusDivider = 0;
    if (++armingStatusDivider >= 10) {
        armingStatusDivider = 0;
        updateArmingStatus();
    }

    if (rxConfig()->rcFilterFrequency) {
        rcInterpolationApply(isRXDataNew, currentTimeUs);
    }

    if (isRXDataNew) {
        updateWaypointsAndNavigationMode();
    }
    isRXDataNew = false;

    updatePositionEstimator();
    applyWaypointNavigationAndAltitudeHold();

    // Apply throttle tilt compensation
    applyThrottleTiltCompensation();

#ifdef USE_POWER_LIMITS
    powerLimiterApply(&rcCommand[THROTTLE]);
#endif

    // Calculate stabilisation
#ifdef USE_AUTO_TRANSITION
    // Refresh outputs independently of the 10 Hz switch/programming task.
    // Profile changes and transition completion remain with their owners.
    mixerATUpdateOutputs();
#endif
    pidController(dT);

    mixTable(dT);

    if (isMixerUsingServos()) {
        servoMixer(dT);
        processServoAutotrim(dT);
    }

    //Servos should be filtered or written only when mixer is using servos or special feaures are enabled

#ifdef USE_SIMULATOR
    if (!ARMING_FLAG(SIMULATOR_MODE_HITL)) {
        if (isServoOutputEnabled()) {
            writeServos();
        }

        if (motorControlEnable) {
            writeMotors();
        }
    }
#else
    if (isServoOutputEnabled()) {
        writeServos();
    }

    if (motorControlEnable) {
        writeMotors();
    }
#endif
    // Check if landed, FW and MR
    if (STATE(ALTITUDE_CONTROL)) {
        updateLandingStatus(US2MS(currentTimeUs));
    }

#ifdef USE_BLACKBOX
    if (!cliMode && feature(FEATURE_BLACKBOX)) {
        processBlackbox();
    }
#endif
}

// This function is called in a busy-loop, everything called from here should do it's own
// scheduling and avoid doing heavy calculations
void taskRunRealtimeCallbacks(timeUs_t currentTimeUs)
{
    UNUSED(currentTimeUs);

#ifdef USE_SDCARD
    afatfs_poll();
#endif

#ifdef USE_DSHOT
    pwmCompleteMotorUpdate();
#endif

#ifdef USE_ESC_SENSOR
    escSensorUpdate(currentTimeUs);
#endif
}

bool taskUpdateRxCheck(timeUs_t currentTimeUs, timeDelta_t currentDeltaTime)
{
    UNUSED(currentDeltaTime);

    return rxUpdateCheck(currentTimeUs, currentDeltaTime);
}

void taskUpdateRxMain(timeUs_t currentTimeUs)
{
    processRx(currentTimeUs);
    isRXDataNew = true;
}

// returns seconds
float getFlightTime(void)
{
    return US2S(flightTime);
}

void resetFlightTime(void) {
    flightTime = 0;
}

float getArmTime(void)
{
    return US2S(armTime);
}

void fcReboot(bool bootLoader)
{
    // stop motor/servo outputs
    stopMotors();
    stopPwmAllMotors();

    // extra delay before reboot to give ESCs chance to reset
    delay(1000);

    if (bootLoader) {
        systemResetToBootloader();
    }
    else {
        systemReset();
    }

    while (true);
}
