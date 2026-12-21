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
#include <math.h>

#include "platform.h"

#include "common/log.h"
#include "common/maths.h"
#include "common/time.h"
#include "common/utils.h"

#include "config/parameter_group.h"
#include "config/parameter_group_ids.h"

#include "drivers/pitotmeter/pitotmeter.h"
#include "drivers/pitotmeter/pitotmeter_ms4525.h"
#include "drivers/pitotmeter/pitotmeter_ms5525.h"
#include "drivers/pitotmeter/pitotmeter_dlvr_l10d.h"
#include "drivers/pitotmeter/pitotmeter_adc.h"
#include "drivers/pitotmeter/pitotmeter_msp.h"
#include "drivers/pitotmeter/pitotmeter_fake.h"
#include "drivers/time.h"

#include "fc/config.h"
#include "fc/runtime_config.h"
#include "fc/settings.h"

#include "flight/imu.h"
#include "flight/pid.h"

#include "scheduler/protothreads.h"

#include "sensors/barometer.h"
#include "sensors/pitotmeter.h"
#include "sensors/sensors.h"

#include "io/gps.h"

#ifdef USE_WIND_ESTIMATOR
#include "flight/wind_estimator.h"
#endif
#include "navigation/navigation_private.h"
//#include "build/debug.h"


#ifdef USE_PITOT

extern baro_t baro;

pitot_t pitot = {.lastMeasurementUs = 0, .lastSeenHealthyMs = 0};

// Pitot sensor validation state
static bool pitotHardwareFailed = false;
static uint16_t pitotFailureCounter = 0;
static uint16_t pitotRecoveryCounter = 0;
static bool pitotAirspeedValidCached = false;
#define PITOT_FAILURE_THRESHOLD 10   // 0.2 seconds at 50Hz - fast detection per LOG00002 analysis
#define PITOT_RECOVERY_THRESHOLD 100 // 2 seconds of consecutive good readings to recover

static bool checkPitotAirspeedValidity(void);

PG_REGISTER_WITH_RESET_TEMPLATE(pitotmeterConfig_t, pitotmeterConfig, PG_PITOTMETER_CONFIG, 2);

#define PITOT_HARDWARE_TIMEOUT_MS   500     // Accept 500ms of non-responsive sensor, report HW failure otherwise

#ifdef USE_PITOT
#define PITOT_HARDWARE_DEFAULT    PITOT_AUTODETECT
#else
#define PITOT_HARDWARE_DEFAULT    PITOT_NONE
#endif

PG_RESET_TEMPLATE(pitotmeterConfig_t, pitotmeterConfig,
    .pitot_hardware = SETTING_PITOT_HARDWARE_DEFAULT,
    .pitot_lpf_milli_hz = SETTING_PITOT_LPF_MILLI_HZ_DEFAULT,
    .pitot_scale = SETTING_PITOT_SCALE_DEFAULT
);

bool pitotDetect(pitotDev_t *dev, uint8_t pitotHardwareToUse)
{
    pitotSensor_e pitotHardware = PITOT_NONE;
    requestedSensors[SENSOR_INDEX_PITOT] = pitotHardwareToUse;

    switch (pitotHardwareToUse) {
        case PITOT_AUTODETECT:
        case PITOT_MS4525:
#ifdef USE_PITOT_MS4525
            if (ms4525Detect(dev)) {
                pitotHardware = PITOT_MS4525;
                break;
            }
#endif
            /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
            if (pitotHardwareToUse != PITOT_AUTODETECT) {
                break;
            }
            FALLTHROUGH;

        case PITOT_MS5525:
#ifdef USE_PITOT_MS5525
            if (ms5525Detect(dev)) {
                pitotHardware = PITOT_MS5525;
                break;
            }
#endif
            /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
            if (pitotHardwareToUse != PITOT_AUTODETECT) {
                break;
            }
            FALLTHROUGH;

        case PITOT_DLVR:

			// Skip autodetection for DLVR (it is indistinguishable from MS4525) and allow only manual config
            if (pitotHardwareToUse != PITOT_AUTODETECT && dlvrDetect(dev)) {
                pitotHardware = PITOT_DLVR;
                break;
            }
            FALLTHROUGH;

        case PITOT_ADC:
#if defined(USE_ADC) && defined(USE_PITOT_ADC)
            if (adcPitotDetect(dev)) {
                pitotHardware = PITOT_ADC;
                break;
            }
#endif
            /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
            if (pitotHardwareToUse != PITOT_AUTODETECT) {
                break;
            }
            FALLTHROUGH;

        case PITOT_VIRTUAL:
            if (pitotHardwareToUse != PITOT_AUTODETECT) {
#if defined(USE_WIND_ESTIMATOR) && defined(USE_PITOT_VIRTUAL)
                if (feature(FEATURE_GPS)) {
                    pitotHardware = PITOT_VIRTUAL;
                    break;
                }
#endif
                // set requested to None to prevent hardware failure if GPS not enabled
                requestedSensors[SENSOR_INDEX_PITOT] = PITOT_NONE;
                break;
            }
            FALLTHROUGH;

        case PITOT_MSP:
#ifdef USE_PITOT_MSP
            // Skip autodetection for MSP baro, only allow manual config
            if (pitotHardwareToUse != PITOT_AUTODETECT && mspPitotmeterDetect(dev)) {
                pitotHardware = PITOT_MSP;
                break;
            }
#endif
            /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
            if (pitotHardwareToUse != PITOT_AUTODETECT) {
                break;
            }
            FALLTHROUGH;

        case PITOT_FAKE:
#ifdef USE_PITOT_FAKE
            if (fakePitotDetect(dev)) {
                pitotHardware = PITOT_FAKE;
                break;
            }
#endif
            /* If we are asked for a specific sensor - break out, otherwise - fall through and continue */
            if (pitotHardwareToUse != PITOT_AUTODETECT) {
                break;
            }
            FALLTHROUGH;

        case PITOT_NONE:
            pitotHardware = PITOT_NONE;
            break;
    }

    if (pitotHardware == PITOT_NONE) {
        sensorsClear(SENSOR_PITOT);
        return false;
    }

    detectedSensors[SENSOR_INDEX_PITOT] = pitotHardware;
    sensorsSet(SENSOR_PITOT);
    return true;
}

STATIC_UNIT_TESTED void pitotResetNonBlockingRead(void);

bool pitotInit(void)
{
    if (!pitotDetect(&pitot.dev, pitotmeterConfig()->pitot_hardware)) return false;

    pitotResetNonBlockingRead();
    return true;
}

bool pitotIsCalibrationComplete(void)
{
#if defined(USE_WIND_ESTIMATOR) && defined(USE_PITOT_VIRTUAL)
    if (detectedSensors[SENSOR_INDEX_PITOT] == PITOT_VIRTUAL) return true;
#endif
    return zeroCalibrationIsCompleteS(&pitot.zeroCalibration) && zeroCalibrationIsSuccessfulS(&pitot.zeroCalibration);
}

void pitotStartCalibration(void)
{
    zeroCalibrationStartS(&pitot.zeroCalibration, CALIBRATING_PITOT_TIME_MS, SSL_AIR_PRESSURE * pitot.dev.calibThreshold, false);
}

static void performPitotCalibrationCycle(void)
{
    zeroCalibrationAddValueS(&pitot.zeroCalibration, pitot.pressure);

    if (zeroCalibrationIsCompleteS(&pitot.zeroCalibration)) {
        zeroCalibrationGetZeroS(&pitot.zeroCalibration, &pitot.pressureZero);
        LOG_DEBUG(PITOT, "Pitot calibration complete (%d)", (int)lrintf(pitot.pressureZero));
    }
}

// Delay until the next run of the task, set by the non-blocking read. pitotUpdate() starts every run with the regular
// period, which is what the blocking drivers, HITL and the virtual pitot keep
static uint32_t pitotNextRunUs = PITOT_UPDATE_PERIOD_US;
// Start of the current task run as the scheduler counts it, the base of every delay handed back to it
static timeUs_t pitotRunStartUs;

// A refused start or transfer is retried after PITOT_READ_RETRY_US until about one regular period of bus failures in a
// row, then at the regular period: a bus that stays unusable (held line, failed peripheral, a device that stalls every
// transfer) must not keep the task at 1 kHz
#define PITOT_BUS_FAILURE_FAST_RETRIES  (PITOT_UPDATE_PERIOD_US / PITOT_READ_RETRY_US)

typedef enum {
    PITOT_READ_TRIGGER = 0,     // start() has to be issued
    PITOT_READ_WAIT,            // the measurement was triggered, the sensor delay is not over yet
    PITOT_READ_SAMPLE,          // the sample is fetched over one or more readStart() transfers
} pitotReadPhase_e;

// State of the non-blocking read, see pitotDev_t.readStart
static struct {
    pitotReadPhase_e phase;
    timeUs_t triggeredUs;       // when start() was accepted, the sensor delay runs from here
    timeUs_t sampleStartedUs;   // when the first transfer of the previous sample was attempted, the sample rate runs from here
    uint8_t busFailures;        // refused starts and transfers and failed transfers since the last transfer that completed
    bool transferPending;       // a transfer started by readStart() is on the bus
    bool lastTransferStarted;   // the transfer in flight is the last one of the sample
} pitotRead;

STATIC_UNIT_TESTED void pitotResetNonBlockingRead(void)
{
    pitotRead.phase = PITOT_READ_TRIGGER;
    pitotRead.triggeredUs = 0;
    pitotRead.sampleStartedUs = 0;
    pitotRead.busFailures = 0;
    pitotRead.transferPending = false;
    pitotRead.lastTransferStarted = false;
}

/*
 * A refused start or transfer, or a transfer that failed. Only a transfer that completes proves the bus works and clears
 * the count: an accepted start does not, a device that stalls every transfer gets its starts accepted all the time.
 */
static void pitotCountBusFailure(void)
{
    if (pitotRead.busFailures < PITOT_BUS_FAILURE_FAST_RETRIES) {
        pitotRead.busFailures++;
    }
}

// The bus refused a start or a transfer: come back soon, or at the regular period once the bus keeps failing
static void pitotRetryRefused(void)
{
    pitotCountBusFailure();
    pitotNextRunUs = (pitotRead.busFailures < PITOT_BUS_FAILURE_FAST_RETRIES) ? PITOT_READ_RETRY_US : PITOT_UPDATE_PERIOD_US;
}

/*
 * Schedule the first transfer of the next sample: once the sensor delay since the trigger is over, and not before one
 * regular period since the previous sample began, so samples start at PITOT_UPDATE_RATE_HZ however long the transfers
 * of the previous one took. Both terms are bounded, a time stamp from long ago cannot turn into a long wait.
 * PITOT_SCHEDULE_SLACK_US on the sensor delay keeps a run that starts a little early from finding the conversion not
 * over; one that is earlier still is scheduled again for the rest of the delay, not for a full retry period.
 */
static void pitotScheduleSampleRead(void)
{
    const timeDelta_t untilConverted = MIN(cmpTimeUs(pitotRead.triggeredUs + pitot.dev.delay, pitotRunStartUs), (timeDelta_t)pitot.dev.delay) + PITOT_SCHEDULE_SLACK_US;
    const timeDelta_t untilPeriod = MIN(cmpTimeUs(pitotRead.sampleStartedUs + PITOT_UPDATE_PERIOD_US, pitotRunStartUs), (timeDelta_t)PITOT_UPDATE_PERIOD_US);

    pitotNextRunUs = MAX(MAX(untilConverted, untilPeriod), (timeDelta_t)PITOT_SCHEDULE_SLACK_US);
}

/*
 * Trigger the next measurement. start() is non-blocking and refuses when it cannot start the transfer: another device
 * holds the bus, or the bus driver failed to start it (a held line, a peripheral that had to be reset). The trigger is
 * then retried, otherwise the next read would find no measurement and the sample be lost. The outcome of an accepted
 * start is not waited for, a NACKed trigger shows up as a stale or zero reading that get() rejects.
 */
static void pitotTriggerMeasurement(void)
{
    pitotRead.phase = PITOT_READ_TRIGGER;

    if (!pitot.dev.start(&pitot.dev)) {
        pitotRetryRefused();
        return;
    }

    if (pitot.lastSeenHealthyMs == 0) {
        // As on the blocking path: a sensor that took its first trigger counts as healthy until its first sample is due
        pitot.lastSeenHealthyMs = millis();
    }

    pitotRead.triggeredUs = pitotRunStartUs;   // a few us before the trigger went out, well inside the margin of delay
    pitotRead.phase = PITOT_READ_WAIT;
    pitotScheduleSampleRead();
}

/*
 * One step of the non-blocking read. Returns true when this run handled a sample (parsed or rejected by get()), so
 * calculate() follows. Every other run only moves the read on; pitotNextRunUs says when the task comes back.
 */
static bool pitotReadNonBlocking(void)
{
    switch (pitotRead.phase) {
    case PITOT_READ_TRIGGER:
        pitotTriggerMeasurement();
        return false;

    case PITOT_READ_WAIT:
        // The sensor delay is a hard minimum. A run that came early anyway is scheduled again for the rest of it
        if (cmpTimeUs(pitotRunStartUs, pitotRead.triggeredUs) < (timeDelta_t)pitot.dev.delay) {
            pitotScheduleSampleRead();
            return false;
        }
        pitotRead.phase = PITOT_READ_SAMPLE;
        pitotRead.sampleStartedUs = pitotRunStartUs;
        pitotRead.transferPending = false;
        pitotRead.lastTransferStarted = false;
        FALLTHROUGH;

    case PITOT_READ_SAMPLE:
        if (pitotRead.transferPending) {
            bool busError = false;

            if (pitot.dev.busDev && busIsBusy(pitot.dev.busDev, &busError) && !busError) {
                pitotNextRunUs = PITOT_READ_RETRY_US;   // still on the bus
                return false;
            }

            if (busError) {
                // The sample is lost and the sensor has no measurement to deliver any more, trigger a new one
                pitotCountBusFailure();
                pitotRead.transferPending = false;
                pitotTriggerMeasurement();
                return false;
            }

            pitotRead.busFailures = 0;             // the transfer completed, the bus works

            if (pitotRead.lastTransferStarted) {
                // The last transfer of the sample is complete, get() only parses it. Only a parsed sample counts as
                // healthy, a rejected one is followed by a new measurement all the same
                pitotRead.transferPending = false;
                if (pitot.dev.get(&pitot.dev)) {
                    pitot.lastSeenHealthyMs = millis();
                }
                pitotTriggerMeasurement();
                return true;
            }
        }

        // Next transfer of the sample, or its first one
        const busReadStepResult_e result = pitot.dev.readStart(&pitot.dev, !pitotRead.transferPending);
        if (result == BUS_READ_STEP_BUSY) {
            pitotRetryRefused();
            return false;
        }

        pitotRead.transferPending = true;
        pitotRead.lastTransferStarted = (result == BUS_READ_STEP_LAST);
        pitotNextRunUs = PITOT_READ_RETRY_US;   // wait for the transfer
        return false;
    }

    return false;
}

STATIC_PROTOTHREAD(pitotThread)
{
    ptBegin(pitotThread);

    static float pitotPressureTmp;
    static float pitotTemperatureTmp;
    timeUs_t currentTimeUs;

    // Init filter
    pitot.lastMeasurementUs = micros();

    const float pitot_lpf_hz = 0.001f * pitotmeterConfig()->pitot_lpf_milli_hz;
    if (pitot_lpf_hz > 0) {
        pt1FilterSetCutoff(&pitot.lpfState, pitot_lpf_hz);
    }

    while(1) {
        if (pitot.dev.readStart) {
            // Non-blocking driver: the sample arrives over one or more bus transfers spread across runs
            if (!pitotReadNonBlocking()) {
                ptYield();                      // no sample handled this run, keep the last airspeed
                continue;
            }
        }
        else {
            if (pitot.lastSeenHealthyMs == 0) {
                if (pitot.dev.start(&pitot.dev)) {
                    pitot.lastSeenHealthyMs = millis();
                }
            }

            if ((millis() - pitot.lastSeenHealthyMs) >= US2MS(pitot.dev.delay)) {
                if (pitot.dev.get(&pitot.dev)) {    // read current data
                    pitot.lastSeenHealthyMs = millis();
                }

                if (pitot.dev.start(&pitot.dev)) {  // init for next read
                    pitot.lastSeenHealthyMs = millis();
                }
            }
        }

        pitot.dev.calculate(&pitot.dev, &pitotPressureTmp, &pitotTemperatureTmp);

#if defined(USE_PITOT_FAKE)
        if (detectedSensors[SENSOR_INDEX_PITOT] == PITOT_FAKE) {
            pitot.airSpeed = fakePitotGetAirspeed();
        }
#endif

        // Calculate IAS
        if (pitotIsCalibrationComplete()) {
            // NOTE ::
            // https://en.wikipedia.org/wiki/Indicated_airspeed
            // Indicated airspeed (IAS) is the airspeed read directly from the airspeed indicator on an aircraft, driven by the pitot-static system.
            // The IAS is an important value for the pilot because it is the indicated speeds which are specified in the aircraft flight manual for
            // such important performance values as the stall speed. A typical aircraft will always stall at the same indicated airspeed (for the current configuration)
            // regardless of density, altitude or true airspeed.
            //
            // Therefore we shouldn't care about CAS/TAS and only calculate IAS since it's more indicative to the pilot and more useful in calculations
            // It also allows us to use pitot_scale to calibrate the dynamic pressure sensor scale

            // NOTE ::filter pressure - apply filter when NOT calibrating for zero !!!
            currentTimeUs = micros();
            if (detectedSensors[SENSOR_INDEX_PITOT] != PITOT_FAKE) {
                if (pitotmeterConfig()->pitot_lpf_milli_hz) {
                    pitot.pressure = pt1FilterApply3(&pitot.lpfState, pitotPressureTmp, US2S(currentTimeUs - pitot.lastMeasurementUs));
                } else {
                    pitot.pressure = pitotPressureTmp;
                }

                pitot.airSpeed = pitotmeterConfig()->pitot_scale * fast_fsqrtf(2.0f * fabsf(pitot.pressure - pitot.pressureZero) / SSL_AIR_DENSITY) * 100;  // cm/s
                pitot.temperature = pitotTemperatureTmp;   // Kelvin
            }
            pitot.lastMeasurementUs = currentTimeUs;
        } else {
            pitot.pressure = pitotPressureTmp;
            performPitotCalibrationCycle();
            pitot.airSpeed = 0.0f;
        }

        ptYield();
    }

    ptEnd(0);
}

/**
 * Calculate virtual airspeed estimate (same as virtual pitot)
 *
 * Uses GPS velocity with wind correction when available, providing a reference
 * airspeed that already accounts for wind conditions.
 *
 * @return virtual airspeed in cm/s, or 0 if GPS unavailable
 */

#if defined(USE_GPS) && defined(USE_WIND_ESTIMATOR)
static float getWindEstimatedVirtualAirspeed(void)
{
    static float virtualAirspeed = 0.0f;
    static timeMs_t lastUpdateTimeMs = 0;
    const timeMs_t currentTimeMs = millis();

    if (currentTimeMs - lastUpdateTimeMs > 100) {   // 10Hz update rate should be sufficient for virtual airspeed
        lastUpdateTimeMs = currentTimeMs;

        fpVector3_t windCorrectedVel;

        // Correct nav velocities with estimated wind velocities in earth frame
        // Z: posControl.actualState.abs.vel.z and getEstimatedWindSpeed(Z) are both NEU
        for (uint8_t axis = 0; axis < XYZ_AXIS_COUNT; axis++) {
            windCorrectedVel.v[axis] = posControl.actualState.abs.vel.v[axis] - getEstimatedWindSpeed(axis);
        }

        // Transform to body frame to obtain virtual airspeed in the x direction
        imuTransformVectorEarthToBody(&windCorrectedVel);

        virtualAirspeed = fabsf(windCorrectedVel.x);
    }

    return virtualAirspeed;
}
#endif
static float getVirtualAirspeedEstimate(void)
{
#if defined(USE_GPS)
    if (STATE(GPS_FIX)) {
#if defined(USE_WIND_ESTIMATOR)
        return getWindEstimatedVirtualAirspeed();
#else
        return posControl.actualState.vel3D;
#endif
    }
#endif
    return pidProfile()->fixedWingReferenceAirspeed; //float cm/s
}

uint32_t pitotUpdate(timeUs_t currentTimeUs)
{
    pitotRunStartUs = currentTimeUs;
    pitotNextRunUs = PITOT_UPDATE_PERIOD_US;

#ifdef USE_SIMULATOR
    if (SIMULATOR_HAS_OPTION(HITL_AIRSPEED)) {
        if (!SIMULATOR_HAS_OPTION(HITL_PITOT_FAILURE)) {
            pitot.airSpeed = simulatorData.airSpeed;
            pitot.lastSeenHealthyMs = millis();
        }
    } else
#endif
#if defined(USE_WIND_ESTIMATOR) && defined(USE_PITOT_VIRTUAL)
    if (detectedSensors[SENSOR_INDEX_PITOT] == PITOT_VIRTUAL) {
        pitot.airSpeed = getVirtualAirspeedEstimate();
        pitot.lastSeenHealthyMs = millis();
    } else
#endif
    {
        pitotThread();
    }

    // Check pitot airspeed validity and cache result for external use
    pitotAirspeedValidCached = checkPitotAirspeedValidity();

    return pitotNextRunUs;
}

static bool isGpsVelocityUsable(void)
{
    return STATE(GPS_FIX) && gpsSol.flags.validVelNE && gpsSol.flags.validVelD;
}

/*
 * Airspeed estimate in cm/s
 * Returns hardware pitot if valid, GPS-based virtual airspeed if pitot failed,
 * or raw pitot value as last resort
 */
float getAirspeedEstimate(void)
{
    // If hardware pitot has failed validation, use GPS-based virtual airspeed
    if (pitotHardwareFailed && isGpsVelocityUsable()) {
        float virtualAirspeed = getVirtualAirspeedEstimate();
        if (virtualAirspeed > 0.0f) {
            return virtualAirspeed;
        }
    }

    return pitot.airSpeed;
}

bool pitotIsHealthy(void)
{
    return (millis() - pitot.lastSeenHealthyMs) < PITOT_HARDWARE_TIMEOUT_MS;
}

/**
 * Pitot sensor sanity check against virtual airspeed
 *
 * Compares hardware pitot reading against virtual airspeed (GPS + wind estimator)
 * to detect gross sensor failures like blocked pitot tubes.
 *
 * Uses wide thresholds to catch implausible readings while avoiding false positives:
 * - Compares against wind-corrected virtual airspeed (not raw GPS groundspeed)
 * - Wide tolerance (30%-200%) catches gross failures only
 * - Detects: blocked pitot reading 25 km/h when virtual shows 85 km/h
 * - Avoids: false positives from sensor accuracy differences
 *
 * @return true if pitot reading appears plausible, false if likely failed
 */
static bool isPitotReadingPlausible(void)
{
#ifdef USE_GPS
    if (STATE(GPS_FIX)) {
        const float virtualAirspeedCmS = getVirtualAirspeedEstimate();
        const float minValidationSpeed = 700.0f;  // 7 m/s

        if (virtualAirspeedCmS > minValidationSpeed) {
            // Wide thresholds to catch gross failures (blocked pitot) only
            const float minPlausibleAirspeed = virtualAirspeedCmS * 0.3f;  // 30% of virtual
            const float maxPlausibleAirspeed = virtualAirspeedCmS * 2.0f;  // 200% of virtual

            if (pitot.airSpeed < minPlausibleAirspeed || pitot.airSpeed > maxPlausibleAirspeed) {
                return false;
            }
        }
    }
#endif
    return true;
}

/**
 * Check if pitot sensor has failed validation
 *
 * @return true if pitot has failed sanity checks and should not be trusted
 */
bool pitotHardwareHasFailed(void)
{
    return pitotHardwareFailed;
}

static bool checkPitotAirspeedValidity(void)
{
    bool ret = false;
    ret = pitotIsHealthy() && pitotIsCalibrationComplete();
#if defined(USE_WIND_ESTIMATOR) && defined(USE_PITOT_VIRTUAL)
    // For virtual pitot, we need GPS fix, current GPS velocity and a valid wind estimate
    if (detectedSensors[SENSOR_INDEX_PITOT] == PITOT_VIRTUAL) {
        return ret && isGpsVelocityUsable();
    }
#endif
    // For hardware pitot sensors, validate readings against GPS when armed
    // This detects blocked or failed pitot tubes
    if (ret && detectedSensors[SENSOR_INDEX_PITOT] != PITOT_VIRTUAL && detectedSensors[SENSOR_INDEX_PITOT] != PITOT_NONE) {
        if (ARMING_FLAG(ARMED)) {
            if (isPitotReadingPlausible()) {
                if (pitotHardwareFailed) {
                    // Recovery: require sustained consecutive good readings to clear failure
                    pitotRecoveryCounter++;

                    if (pitotRecoveryCounter >= PITOT_RECOVERY_THRESHOLD) {
                        pitotHardwareFailed = false;  // Sensor has recovered
                        pitotFailureCounter = 0;
                        pitotRecoveryCounter = 0;
                    }
                }

                if (pitotFailureCounter > 0) {
                    pitotFailureCounter--;  // Decay failure counter if sensor appears healthy
                }
            } else {
                pitotRecoveryCounter = 0;   // Bad reading resets recovery progress

                if (pitotFailureCounter <= PITOT_FAILURE_THRESHOLD) {
                    pitotFailureCounter++;

                    // Declare failure after sustained implausible readings
                    if (pitotFailureCounter >= PITOT_FAILURE_THRESHOLD) {
                        pitotHardwareFailed = true;
                    }
                }
            }
        } else {
            // Reset on disarm for next flight
            pitotHardwareFailed = false;
            pitotFailureCounter = 0;
            pitotRecoveryCounter = 0;
        }

        // A failed pitot is only usable through the GPS-based virtual airspeed, never its own reading
        if (pitotHardwareFailed) {
            ret = ret && isGpsVelocityUsable() && getVirtualAirspeedEstimate() > 0.0f;
        }
    }

    return ret;
}

bool pitotIsValidForAirspeed(bool requireAccuratePitot)
{
    /* If an accurate pitot output is required:
     * - Wind estimation must be valid for virtual pitot and failed hardware pitot
     * - If no valid wind estimation -> hardware pitot must be working correctly (not degraded to using virtual GPS 3D speed).*/

    if (pitotAirspeedValidCached && requireAccuratePitot) {
#if defined(USE_WIND_ESTIMATOR) && defined(USE_PITOT_VIRTUAL)
        if (detectedSensors[SENSOR_INDEX_PITOT] == PITOT_VIRTUAL || pitotHardwareFailed) {
            return isEstimatedWindSpeedValid();
        }
#endif
    }

    return pitotAirspeedValidCached;
}
#endif /* PITOT */
