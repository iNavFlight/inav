/* VTOL navigation integration scenarios. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "platform.h"

#include "common/maths.h"
#include "common/utils.h"
#include "drivers/time.h"
#include "fc/config.h"
#include "fc/control_profile.h"
#include "fc/rc_controls.h"
#include "fc/rc_modes.h"
#include "fc/runtime_config.h"
#include "flight/imu.h"
#include "flight/mixer_profile.h"
#include "flight/pid.h"
#include "navigation/marker_guidance.h"
#include "navigation/navigation.h"
#include "navigation/navigation_private.h"
#include "sensors/battery.h"
#include "sensors/gyro.h"
#include "sensors/pitotmeter.h"
#include "sensors/sensors.h"

static timeMs_t now = 10000;
static int airspeed = 200;
static bool saturated;
static bool useMotorMixRange;
static int16_t pilotYaw;
static fpVector3_t acceleration;
static bool released;
static unsigned releaseTicks;
static unsigned releaseCount;
static unsigned attempts;
static boxId_e selected = BOXNAVRTH;
static bool profile2Selected;
static bool transitionSelected;
static bool surfaceSelected;
static bool holdWpSwitch;

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%u ms, state %d, attempts %u, line %d: %s\n", \
            now, posControl.navState, attempts, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

uint32_t __wrap_millis(void) { return now; }
timeUs_t __wrap_micros(void) { return now * 1000; }
bool __wrap_isImuReady(void) { return true; }
bool __wrap_accIsCalibrationComplete(void) { return true; }
bool __wrap_navIsCalibrationComplete(void) { return true; }
bool __wrap_accIsClipped(void) { return false; }
bool __wrap_areSensorsCalibrating(void) { return false; }
bool __wrap_pitotIsValidForAirspeed(bool required) { UNUSED(required); return airspeed >= 0; }
bool __wrap_pitotHardwareHasFailed(void) { return false; }
float __wrap_getAirspeedEstimate(void) { return airspeed; }
bool __real_mixerIsOutputSaturated(void);
bool __wrap_mixerIsOutputSaturated(void) { return useMotorMixRange ? __real_mixerIsOutputSaturated() : saturated; }
const fpVector3_t *__wrap_navVtolAccelerationNEU(void) { return &acceleration; }

// Observe the actual controller bypass, including its early exit conditions.
bool __real_navigationApplyVtolDrift(void);
bool __wrap_navigationApplyVtolDrift(void)
{
    const bool active = __real_navigationApplyVtolDrift();
    releaseCount += active && !released;
    releaseTicks += active;
    released = active;
    return active;
}

static void initAircraft(void)
{
    resetConfigs();
    setConfigBatteryProfile(0);
    activateBatteryProfile();
    activateControlConfig();
    modeActivationConditionsMutable(0)->modeId = BOXMIXERPROFILE;
    modeActivationConditionsMutable(0)->range.endStep = 30;
    updateUsedModeActivationConditionFlags();
    for (int i = 0; i < 2; i++) {
        mixerConfig_t *cfg = &mixerProfilesMutable(i)->mixer_config;
        cfg->platformType = i ? PLATFORM_AIRPLANE : PLATFORM_MULTIROTOR;
        cfg->automated_switch = true;
        cfg->switchTransitionTimer = 5;
        cfg->vtolTransitionAirspeedTimeoutMs = 2000;
    }
    systemConfigMutable()->vtolTransitionToFwMinAirspeed = 1000;
    systemConfigMutable()->vtolTransitionToMcMaxAirspeed = 0;
    systemConfigMutable()->vtolMcProtectionMode = VTOL_MC_PROTECTION_NAV;
    vtolWeathervaneConfigMutable()->enabled = true;
    vtolWeathervaneConfigMutable()->rate = 10;
    vtolWeathervaneConfigMutable()->deadband = 1;
    navConfigMutable()->general.vtol_transition_retry_on_airspeed_timeout = true;
    navConfigMutable()->general.vtol_transition_fail_action_mc_to_fw = NAV_VTOL_TRANSITION_FAIL_ACTION_MC_TO_FW_RTH;
    navConfigMutable()->general.pos_failure_timeout = 2;
    navConfigMutable()->fw.loiter_radius = 7500;
    navConfigMutable()->general.rth_abort_threshold = 0;
    sensorsSet(SENSOR_PITOT | SENSOR_GPS | SENSOR_ACC);
    detectedSensors[SENSOR_INDEX_PITOT] = PITOT_FAKE;
    activateMixerConfig();
    mixerUpdateStateFlags();
    navigationInit();
    ENABLE_ARMING_FLAG(ARMED);
    ENABLE_STATE(GPS_FIX_HOME | GPS_FIX);
    ENABLE_FLIGHT_MODE(ANGLE_MODE | NAV_RTH_MODE | NAV_ALTHOLD_MODE);
    posControl.flags.estPosStatus = posControl.flags.estVelStatus = EST_TRUSTED;
    posControl.flags.estAltStatus = posControl.flags.estHeadingStatus = EST_TRUSTED;
    posControl.actualState.abs.pos.x = -80000;
    posControl.actualState.abs.pos.z = 5000;
    posControl.actualState.yaw = 27000;
    posControl.rthState.homeFlags = NAV_HOME_VALID_ALL;
    posControl.rthState.rthInitialAltitude = posControl.rthState.rthFinalAltitude = 5000;
    posControl.rthSanityChecker.rthSanityOK = true;
    posControl.navState = NAV_STATE_RTH_HEAD_HOME;
}

static void startMission(int start, int count, int index)
{
    selected = BOXNAVWP;
    DISABLE_FLIGHT_MODE(NAV_RTH_MODE);
    ENABLE_FLIGHT_MODE(NAV_WP_MODE);
    navConfigMutable()->general.vtol_mission_transition_user_action = NAV_MISSION_USER_ACTION_1;
    navConfigMutable()->general.vtol_mission_transition_min_altitude = 1200;
    const gpsLocation_t origin = { .lat = 450000000, .lon = 230000000 };
    geoSetOrigin(&posControl.gpsOrigin, &origin, GEO_ORIGIN_SET);
    posControl.waypointListValid = true;
    posControl.startWpIndex = start;
    posControl.waypointCount = posControl.geoWaypointCount = count;
    for (int i = start; i < start + count; i++) {
        posControl.waypointList[i] = (navWaypoint_t){
            .lat = origin.lat + (i - index) * 10000, .lon = origin.lon, .alt = 1300,
            .p3 = i >= index ? NAV_WP_USER1 : 0, .action = NAV_WP_ACTION_WAYPOINT,
            .flag = i == start + count - 1 ? NAV_WP_FLAG_LAST : 0,
        };
    }
    posControl.activeWaypointIndex = index;
    posControl.actualState.abs.pos.x = 0;
    posControl.actualState.abs.pos.z = 1300;
    posControl.navState = NAV_STATE_WAYPOINT_PRE_ACTION;
}

static void tick(void)
{
    now += 10;
    if (posControl.flags.estPosStatus != EST_NONE) {
        posControl.lastValidPositionTimeMs = now;
    }
    if (posControl.flags.estAltStatus != EST_NONE) {
        posControl.lastValidAltitudeTimeMs = now;
    }
    posControl.actualState.sinYaw = sin_approx(CENTIDEGREES_TO_RADIANS(posControl.actualState.yaw));
    posControl.actualState.cosYaw = cos_approx(CENTIDEGREES_TO_RADIANS(posControl.actualState.yaw));
    posControl.flags.horizontalPositionDataNew = posControl.flags.estPosStatus != EST_NONE;
    posControl.flags.verticalPositionDataNew = posControl.flags.estAltStatus != EST_NONE;
    rcCommand[ROLL] = rcCommand[PITCH] = 0;
    rcCommand[YAW] = pilotYaw;
    rcCommand[THROTTLE] = selected == BOXNAVALTHOLD ? currentBatteryProfile->nav.mc.hover_throttle : 1500;
    boxBitmask_t modes = {0};
    if (selected != BOXID_NONE) {
        bitArraySet(modes.bits, selected);
    }
    if (profile2Selected) {
        bitArraySet(modes.bits, BOXMIXERPROFILE);
    }
    if (transitionSelected) {
        bitArraySet(modes.bits, BOXMIXERTRANSITION);
    }
    if (surfaceSelected) {
        bitArraySet(modes.bits, BOXSURFACE);
    }
    if (holdWpSwitch) {
        bitArraySet(modes.bits, BOXNAVWP);
    }
    rcModeUpdate(&modes);
    const bool running = mixerProfileAT.phase == MIXERAT_PHASE_TRANSITIONING;
    updateWaypointsAndNavigationMode();
    if (now % 100 == 0) {
        outputProfileUpdateTask(now * 1000);
    }
    applyWaypointNavigationAndAltitudeHold();
    mixerATUpdateOutputs();
    if (!running && mixerProfileAT.phase == MIXERAT_PHASE_TRANSITIONING) {
        attempts++;
    }
}

static void advance(int ticks)
{
    for (int i = 0; i < ticks; i++) {
        tick();
    }
}

static void checkMarkerPriority(void)
{
    selected = BOXNAVPOSHOLD;
    navConfigMutable()->general.marker_guidance_source = NAV_MARKER_GUIDANCE_SOURCE_MSP;
    navConfigMutable()->general.marker_guidance_mode = NAV_MARKER_GUIDANCE_MODE_PL;
    navConfigMutable()->general.marker_guidance_radius_cm = 5;
    navConfigMutable()->general.marker_guidance_max_offset_cm = 5000;
    navConfigMutable()->general.marker_guidance_max_target_age_ms = 500;
    navConfigMutable()->general.marker_guidance_lost_hold_time_ms = 1500;
    navConfigMutable()->general.marker_guidance_retry_min_alt_cm = 50;
    navConfigMutable()->general.marker_guidance_low_alt_lock_xy = true;
    markerGuidanceReset();
    posControl.actualState.abs.pos.x = 0;
    posControl.actualState.abs.pos.z = 100;
    posControl.actualState.yaw = 9000;
    attitude.values.roll = 50;
    // Let POSH capture settle and the wind observer complete both windows.
    advance(300);
    CHECK(posControl.navState == NAV_STATE_POSHOLD_3D_IN_PROGRESS);
    CHECK(navigationGetHeadingControlState() == NAV_HEADING_CONTROL_AUTO);
    CHECK(!markerGuidanceOwnsHeading() && getHeadingHoldTarget() > 90 && getHeadingHoldTarget() <= 105);

    for (int i = 0; i < 3; i++) {
        markerGuidanceTargetUpdate_t pose = {
            .offsetNorthCm = 100, .offsetEastCm = 100, .markerAglCm = 100,
            .yawErrorDeciDeg = 400, .captureTimeUs = (uint64_t)now * 1000,
        };
        markerGuidanceMspResponse_t response = {0};
        CHECK(markerGuidanceHandleMspTargetUpdate(&pose, &response) && response.accepted);
        advance(i == 2 ? 1 : 10);
    }
    CHECK(markerGuidanceOwnsPositionTarget());
    CHECK(markerGuidanceOwnsHeading() && getHeadingHoldTarget() == 130);
    CHECK(!navigationIsVtolDepartureHeadingActive());
    // Keep the wind signal present after the sample expires, during the PL hold.
    advance(65);
    CHECK(markerGuidanceOwnsHeading() && getHeadingHoldTarget() == 130);
    CHECK(!navigationIsVtolDepartureHeadingActive());
    CHECK(releaseCount == 0);
}

static void checkMission(int start, int count, int index, bool last)
{
    startMission(start, count, index);
    airspeed = 1300;
    tick();
    posControl.actualState.yaw = 24500;
    advance(20);
    CHECK(navigationGetHeadingControlState() == NAV_HEADING_CONTROL_AUTO);
    CHECK(getHeadingHoldTarget() == 270);
    CHECK(!(navGetCurrentStateFlags() & NAV_CTL_POS));
    advance(60);
    CHECK(attempts == 1 && STATE(AIRPLANE));
    CHECK(posControl.activeWaypointIndex == (last ? index : index + 1));
    CHECK(posControl.navState == (last ? NAV_STATE_WAYPOINT_FINISHED : NAV_STATE_WAYPOINT_IN_PROGRESS));
}

static void startRecovery(void)
{
    // Include a full output-profile tick after abort so the mixer has settled.
    advance(220);
    CHECK(attempts == 1 && STATE(MULTIROTOR));
    CHECK(posControl.navState == NAV_STATE_MIXERAT_IN_PROGRESS && !mixerATIsActive());
    CHECK(navigationGetHeadingControlState() == NAV_HEADING_CONTROL_AUTO);
    CHECK(!navigationIsVtolDepartureHeadingActive());
}

// Model an aircraft that follows only commands sent to heading hold.
static void followUntilRetry(int ticks)
{
    for (int i = 0; i < ticks && attempts == 1; i++) {
        tick();
        if (attempts == 1) {
            CHECK(!navigationIsVtolDepartureHeadingActive());
        }
        if (navigationGetHeadingControlState() == NAV_HEADING_CONTROL_AUTO) {
            posControl.actualState.yaw = DEGREES_TO_CENTIDEGREES(getHeadingHoldTarget());
        }
    }
}

static void checkRetry(bool wind, bool scan)
{
    vtolWeathervaneConfigMutable()->enabled = !scan;
    startRecovery();
    if (!scan) {
        // Braking must actually reach the horizontal velocity controller.
        posControl.actualState.velXY = posControl.actualState.abs.vel.x = 220;
        advance(30);
        CHECK(posControl.rcAdjustment[ROLL] || posControl.rcAdjustment[PITCH]);
        posControl.actualState.velXY = posControl.actualState.abs.vel.x = 0;
        if (wind) {
            attitude.values.roll = 50;
        }
    }
    followUntilRetry(1800);
    CHECK(attempts == 2 && !(navGetCurrentStateFlags() & NAV_CTL_POS));
    CHECK(navigationIsVtolDepartureHeadingActive());
    CHECK(navigationGetHeadingControlState() == NAV_HEADING_CONTROL_AUTO);
    if (wind) {
        CHECK(ABS(wrap_18000(posControl.actualState.yaw)) <= 500);
    }
    airspeed = 1300;
    advance(80);
    CHECK(STATE(AIRPLANE) && releaseCount == 0);
}

static void forceRth(void)
{
    selected = BOXID_NONE;
    posControl.flags.forcedRTHActivated = true;
    ENABLE_FLIGHT_MODE(FAILSAFE_MODE);
}

static void checkRelease(const char *scenario)
{
    if (!strcmp(scenario, "failsafe_release")) {
        forceRth();
    }
    if (!strcmp(scenario, "low_height")) {
        posControl.actualState.abs.pos.z = 1900;
    }
    startRecovery();
    saturated = true;
    posControl.actualState.yaw = 24000;
    advance(100);
    CHECK(!released && attempts == 1);
    if (!strcmp(scenario, "short_saturation")) {
        saturated = false;
    }
    tick();
    if (!strcmp(scenario, "failsafe_release") || !strcmp(scenario, "low_height") ||
        !strcmp(scenario, "short_saturation")) {
        advance(150);
        CHECK(releaseCount == 0);
        return;
    }
    CHECK(released);
    CHECK(!navigationIsVtolDepartureHeadingActive());
    if (!strcmp(scenario, "bailout")) {
        attitude.values.roll = 650;
    } else if (!strcmp(scenario, "pilot_yaw")) {
        pilotYaw = 150;
    } else if (!strcmp(scenario, "distance_limit")) {
        posControl.actualState.abs.pos.x += 100;
    } else if (!strcmp(scenario, "speed_limit")) {
        posControl.actualState.velXY = posControl.actualState.abs.vel.x = 150;
    } else if (!strcmp(scenario, "vertical_limit")) {
        posControl.actualState.abs.vel.z = 100;
    }
    if (strcmp(scenario, "release")) {
        tick();
        CHECK(!released && releaseTicks == 1 && attempts == 1);
        attitude.values.roll = pilotYaw = 0;
        posControl.actualState.velXY = posControl.actualState.abs.vel.x = posControl.actualState.abs.vel.z = 0;
        advance(150);
        CHECK(releaseCount == 1);
        return;
    }
    // Let a northward disturbance build during the level part of the release.
    // It should be remembered across braking and result in a southward turn.
    advance(25);
    acceleration.x = 80;
    for (int i = 1; i <= 74; i++) {
        posControl.actualState.velXY = posControl.actualState.abs.vel.x = i * 0.8f;
        tick();
        CHECK(released && attempts == 1);
    }
    acceleration.x = 0;
    tick();
    CHECK(!released && releaseTicks == 100);
    posControl.actualState.velXY = posControl.actualState.abs.vel.x = 0;
    advance(90);
    CHECK(attempts == 1 && (navGetCurrentStateFlags() & NAV_CTL_POS));
    CHECK(getHeadingHoldTarget() == 270);
    followUntilRetry(1500);
    CHECK(releaseCount == 1 && attempts == 2);
    CHECK(ABS(posControl.actualState.yaw - 18000) <= 500);
}

static void checkFailure(bool forced, navVtolTransitionFailActionMcToFw_e action, navigationFSMState_t expected)
{
    navConfigMutable()->general.vtol_transition_fail_action_mc_to_fw = action;
    navConfigMutable()->general.vtol_transition_retry_on_airspeed_timeout = forced;
    if (forced) {
        forceRth();
    }
    advance(1350);
    CHECK(attempts == (forced ? 2 : 1) && posControl.navState == expected);
    if (forced) {
        CHECK(getStateOfForcedRTH() == RTH_IN_PROGRESS);
        abortForcedRTH();
        DISABLE_FLIGHT_MODE(FAILSAFE_MODE);
    }
    selected = BOXID_NONE;
    advance(10);
    CHECK(posControl.navState == NAV_STATE_IDLE);
    selected = BOXNAVRTH;
    advance(100);
    CHECK(attempts == (forced ? 3 : 2));
}

static void checkSensorLoss(const char *scenario)
{
    vtolWeathervaneConfigMutable()->enabled = strcmp(scenario, "lost_scan") != 0;
    startMission(0, 3, 1);
    startRecovery();
    if (!strcmp(scenario, "lost_altitude")) {
        posControl.flags.estAltStatus = EST_NONE;
    } else if (!strcmp(scenario, "lost_heading") || !strcmp(scenario, "lost_scan")) {
        posControl.flags.estHeadingStatus = EST_NONE;
    } else {
        posControl.flags.estPosStatus = EST_NONE;
        advance(100);
        CHECK(posControl.navState == NAV_STATE_MIXERAT_IN_PROGRESS);
        if (!strcmp(scenario, "brief_loss")) {
            posControl.flags.estPosStatus = EST_TRUSTED;
            advance(150);
            CHECK(attempts == 2 && posControl.navState == NAV_STATE_MIXERAT_IN_PROGRESS);
            return;
        }
        advance(100);
    }
    tick();
    CHECK(attempts == 1 && posControl.navState == NAV_STATE_EMERGENCY_LANDING_IN_PROGRESS);
}

static void checkGate(bool mission, bool scan)
{
    vtolWeathervaneConfigMutable()->enabled = !scan;
    navConfigMutable()->general.vtol_transition_fail_action_mc_to_fw =
        NAV_VTOL_TRANSITION_FAIL_ACTION_MC_TO_FW_EMERGENCY_LANDING;
    if (mission) {
        startMission(0, 3, 1);
    } else {
        posControl.actualState.abs.pos.x = -22600;
    }
    startRecovery();
    if (mission) {
        posControl.actualState.abs.pos.z = 900;
    } else {
        posControl.actualState.abs.pos.x = -22200;
    }
    followUntilRetry(1600);
    CHECK(attempts == 1 && STATE(MULTIROTOR));
    CHECK(posControl.navState == (mission ? NAV_STATE_EMERGENCY_LANDING_IN_PROGRESS : NAV_STATE_RTH_HEAD_HOME));
}

static void checkAltHoldSwitch(const char *scenario)
{
    const bool separateSwitch = !strcmp(scenario, "alt_transition");
    const bool protection = !strcmp(scenario, "alt_protection");
    const bool abortFirst = !strcmp(scenario, "alt_abort");
    surfaceSelected = !strcmp(scenario, "alt_terrain");
    navConfigMutable()->mc.althold_throttle_type = MC_ALT_HOLD_HOVER;
    systemConfigMutable()->vtolAutotransitionAlways = !separateSwitch;
    systemConfigMutable()->vtolTransitionToFwMinAirspeed = 0;
    for (int i = 0; i < 2; i++) {
        mixerConfig_t *cfg = &mixerProfilesMutable(i)->mixer_config;
        cfg->manualVtolTransitionController = true;
        cfg->vtolTransitionDynamicMixer = true;
        cfg->vtolTransitionScaleRampTimeMs = 400;
        mixerProfilesMutable(i)->MotorMixers[i].throttle = 1;
    }
    mixerConfigInit();
    posControl.navState = NAV_STATE_IDLE;
    DISABLE_FLIGHT_MODE(NAV_RTH_MODE | NAV_ALTHOLD_MODE);
    posControl.actualState.agl.pos.z = 700;
    posControl.flags.estAglStatus = EST_TRUSTED;
    selected = BOXNAVALTHOLD;
    advance(20);
    CHECK(posControl.navState == NAV_STATE_ALTHOLD_IN_PROGRESS);
    CHECK(navigationTerrainFollowingEnabled() == surfaceSelected);
    CHECK(!outputProfileDirectSwitchImmediate(1));
    // Distinguish preserving a target from capturing the new actual altitude.
    posControl.actualState.abs.pos.z = 4900;
    if (abortFirst) {
        profile2Selected = true;
        advance(20);
        CHECK(mixerATIsActive() && STATE(MULTIROTOR));
        profile2Selected = false;
        advance(20);
        CHECK(!mixerATIsActive() && mixerATWasAborted() && STATE(MULTIROTOR));
    }

    // Holding either input past the timer must yield exactly one profile change.
    for (int target = 1; target >= 0; target--) {
        if (protection && !target) {
            systemConfigMutable()->vtolFwToMcAutoSwitchAirspeed = 700;
        } else if (separateSwitch) {
            transitionSelected = true;
        } else {
            profile2Selected = target;
        }
        for (int i = 0; i < 330; i++) {
            const int previous = getConfigMixerProfile();
            tick();
            CHECK(posControl.navState == NAV_STATE_ALTHOLD_IN_PROGRESS && FLIGHT_MODE(NAV_ALTHOLD_MODE));
            CHECK(!navigationIsVtolDepartureHeadingActive());
            if (previous != getConfigMixerProfile()) {
                CHECK(getConfigMixerProfile() == target);
                const int expectedZ = surfaceSelected ? (target ? 4900 : 700) : 5000;
                CHECK(posControl.desiredState.pos.z == expectedZ);
            }
        }
        CHECK(getConfigMixerProfile() == target && !mixerATIsActive());
        CHECK(attempts == (unsigned)(2 - target + abortFirst));
        CHECK(!mixerATWasAborted() && !releaseCount);
        CHECK(navigationTerrainFollowingEnabled() == (surfaceSelected && !target));
        if (separateSwitch) {
            profile2Selected = target;
            transitionSelected = false;
            advance(20);
        }
    }
}

static void checkWpSwitch(const char *scenario)
{
    if (!strcmp(scenario, "wp_invalid")) {
        selected = BOXNAVWP;
        tick();
        CHECK(!posControl.waypointListValid && mixerProfileAT.request == MIXERAT_REQUEST_RTH);
        return;
    }
    const bool inbound = !strcmp(scenario, "wp_restart_capture");
    startMission(0, 3, 1);
    posControl.wpMissionRestart = false;
    posControl.waypointList[1].alt = 5000;
    posControl.actualState.abs.pos.z = 5000;
    // A spurious RTH would start a fresh MC -> FW at this distance.
    posControl.rthState.homePosition.pos.x = -80000;
    if (inbound) {
        CHECK(setConfigMixerProfile(1));
        mixerConfigInit();
        posControl.waypointList[1].p3 = posControl.waypointList[2].p3 = 0;
        advance(70);
        CHECK(STATE(MULTIROTOR) && posControl.navState == NAV_STATE_MIXERAT_MISSION_CAPTURE);
    } else if (!strcmp(scenario, "wp_restart_release")) {
        startRecovery();
        saturated = true;
        posControl.actualState.yaw = 24000;
        advance(110);
        CHECK(released);
    } else {
        advance(20);
        CHECK(mixerProfileAT.request == MIXERAT_REQUEST_MISSION_TO_FW);
    }
    if (!strcmp(scenario, "wp_held_rth")) {
        holdWpSwitch = true;
        selected = BOXNAVRTH;
        advance(20);
        selected = BOXID_NONE;
        airspeed = 1300;
        advance(120);
        CHECK(posControl.navState == NAV_STATE_RTH_HEAD_HOME);
        return;
    }

    selected = !strcmp(scenario, "wp_restart_posh") ? BOXNAVPOSHOLD : BOXID_NONE;
    saturated = false;
    tick(); // A single deselected RX sample must rearm WP, even inside MIXERAT.
    CHECK(!mixerATIsActive() && !(navGetCurrentStateFlags() & NAV_MIXERAT));
    selected = BOXNAVWP;
    airspeed = 1300;
    posControl.actualState.yaw = 12300;
    for (int i = 0; i < 200; i++) {
        tick();
        CHECK(!(navGetCurrentStateFlags() & NAV_AUTO_RTH) && mixerProfileAT.request != MIXERAT_REQUEST_RTH);
        CHECK(mixerProfileAT.request != MIXERAT_REQUEST_MISSION_TO_FW || getHeadingHoldTarget() == 123);
    }
    CHECK(attempts == (inbound ? 1U : 2U));
    CHECK(posControl.navState == NAV_STATE_WAYPOINT_IN_PROGRESS && posControl.activeWaypointIndex == 2);
}

static void checkDepartureYaw(const char *scenario)
{
    const bool mission = !strcmp(scenario, "yaw_wp_pitch");
    const bool rateOnly = !strcmp(scenario, "yaw_rate");
    const bool freeMix = !strcmp(scenario, "yaw_free");
    const int axis = mission ? PITCH : ROLL;
    const bool shared = !strcmp(scenario, "yaw_shared");
    const motorMixer_t lift[] = {
        {1, -1, 1, -1}, {1, -1, -1, 1}, {1, 1, 1, 1}, {1, 1, -1, -1},
    };
    gyroConfigMutable()->looptime = 1000;
    gyro.targetLooptime = 1000;
    for (int i = 0; i < 2; i++) {
        mixerConfig_t *cfg = &mixerProfilesMutable(i)->mixer_config;
        cfg->vtolTransitionDynamicMixer = true;
        cfg->vtolTransitionScaleRampTimeMs = 400;
        cfg->transition_PID_mmix_multiplier_roll = 1000;
        cfg->transition_PID_mmix_multiplier_pitch = 1000;
        cfg->transition_PID_mmix_multiplier_yaw = 1000;
        cfg->motorstopOnLow = false;
        memset(mixerProfilesMutable(i)->MotorMixers, 0, sizeof(mixerProfilesMutable(i)->MotorMixers));
    }
    memcpy(mixerProfilesMutable(0)->MotorMixers, lift, sizeof(lift));
    mixerProfilesMutable(1)->MotorMixers[4].throttle = 1;
    if (shared) {
        mixerProfilesMutable(1)->MotorMixers[0] = (motorMixer_t){1, -1, 0, 0};
    }
    mixerConfigInit();
    CHECK(getMotorCount() == 5);
    ENABLE_STATE(AIRMODE_ACTIVE);
    useMotorMixRange = true;
    if (mission) {
        startMission(0, 3, 1);
    }
    // A constant gyro input drives the real lateral PID. Avoid a derivative
    // spike on the first sample. The integrators retain their normal setup.
    pidBankMutable()->pid[axis].P = FP_PID_RATE_P_MULTIPLIER;
    pidBankMutable()->pid[axis].D = 0;
    if (!strcmp(scenario, "yaw_dterm")) {
        pidBankMutable()->pid[PID_YAW].D = 15;
    }
    CHECK(pidInitFilters());
    schedulePidGainsUpdate();
    resetHeadingHoldTarget(270);
    advance(10);
    CHECK(navigationIsVtolDepartureHeadingActive() && isMixerTransitionMixing);
    if (!strcmp(scenario, "yaw_pilot")) {
        pilotYaw = 155;
        tick();
        CHECK(!navigationIsVtolDepartureHeadingActive());
        pilotYaw = 0;
        tick();
        CHECK(navigationIsVtolDepartureHeadingActive());
        return;
    }
    if (shared) {
        // A shared lift motor carries a FW roll contribution as well. The
        // limit must be directional and agree with the actual mixed span.
        axisPID[ROLL] = 400;
        autoTransitionTargetAxisPID[ROLL] = 500;
        const int positive = mixerGetVtolYawLimit(200);
        const int negative = mixerGetVtolYawLimit(-200);
        CHECK(positive > negative && negative > 0);
        axisPID[YAW] = -negative;
        mixTable(0.001f);
        CHECK(!mixerIsOutputSaturated());
        axisPID[YAW] = -200;
        mixTable(0.001f);
        CHECK(mixerIsOutputSaturated());
        return;
    }
    if (!strcmp(scenario, "yaw_mixer")) {
        axisPID[ROLL] = 400;
        const int room = (getMaxThrottle() - getThrottleIdleValue() - 1) / 2 - 400;
        CHECK(mixerGetVtolYawLimit(200) == room && mixerGetVtolYawLimit(-200) == room);
        currentMixerConfig.transition_PID_mmix_multiplier_yaw = 500;
        CHECK(mixerGetVtolYawLimit(200) == 2 * room + 1);
        currentMixerConfig.transition_PID_mmix_multiplier_yaw = 0;
        CHECK(mixerGetVtolYawLimit(200) == 200);
        return;
    }
    posControl.actualState.yaw = rateOnly ? 27000 : (mission ? 30000 : 24000);
    attitude.values.yaw = posControl.actualState.yaw / 10;
    gyro.gyroADCf[axis] = freeMix ? 0 : (rateOnly ? -450 : -400);
    gyro.gyroADCf[YAW] = rateOnly ? 20 : 0;
    unsigned saturationMs = 0;
    for (int ms = 0; ms < 200; ms++) {
        if (ms % 10 == 9) {
            tick();
        }
        rcCommand[THROTTLE] = 1500;
        updatePIDCoefficients();
        pidController(0.001f);
        mixTable(0.001f);
        saturationMs += mixerIsOutputSaturated();
    }
    CHECK(navigationIsVtolDepartureHeadingActive() && !releaseCount && getHeadingHoldTarget() == 270);
    if (rateOnly) {
        // A final PID clamp would suppress gyro braking in this case.
        CHECK(axisPID[YAW] < -30 && saturationMs > 0);
    } else if (freeMix) {
        CHECK(axisPID[YAW] < -100 && !saturationMs);
    } else {
        CHECK(axisPID[axis] >= 395 && !saturationMs);
        CHECK(mission ? axisPID[YAW] > 0 : axisPID[YAW] < 0);
    }
    if (!strcmp(scenario, "yaw_abort")) {
        const float integral = getAxisIterm(YAW);
        CHECK(integral != 0);
        selected = BOXID_NONE;
        tick();
        CHECK(!navigationIsVtolDepartureHeadingActive() && !mixerATIsActive());
        selected = BOXNAVRTH;
        posControl.actualState.yaw = 12300;
        advance(10);
        CHECK(navigationIsVtolDepartureHeadingActive() && getHeadingHoldTarget() == 123 && attempts == 2);
        // No intervening PID tick, so changing NAV ownership must not clear I.
        CHECK(getAxisIterm(YAW) == integral);
        airspeed = 1300;
        advance(150);
        CHECK(STATE(AIRPLANE) && !navigationIsVtolDepartureHeadingActive());
    }
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    initAircraft();
    const char *scenario = argv[1];
    if (!strcmp(scenario, "marker_priority")) {
        checkMarkerPriority();
    } else if (!strcmp(scenario, "mission")) {
        checkMission(0, 3, 1, false);
    } else if (!strcmp(scenario, "last")) {
        checkMission(0, 2, 1, true);
    } else if (!strcmp(scenario, "sub_mission")) {
        checkMission(3, 2, 4, true);
    } else if (!strcmp(scenario, "full_mission")) {
        checkMission(0, NAV_MAX_WAYPOINTS, NAV_MAX_WAYPOINTS - 1, true);
    } else if (!strcmp(scenario, "wind") || !strcmp(scenario, "retry") || !strcmp(scenario, "scan")) {
        checkRetry(!strcmp(scenario, "wind"), !strcmp(scenario, "scan"));
    } else if (!strcmp(scenario, "release") || !strcmp(scenario, "failsafe_release") ||
        !strcmp(scenario, "bailout") || !strcmp(scenario, "pilot_yaw") || !strcmp(scenario, "distance_limit") ||
        !strcmp(scenario, "speed_limit") || !strcmp(scenario, "vertical_limit") || !strcmp(scenario, "low_height") ||
        !strcmp(scenario, "short_saturation")) {
        checkRelease(scenario);
    } else if (!strcmp(scenario, "forced_landing") || !strcmp(scenario, "held_landing")) {
        checkFailure(!strcmp(scenario, "forced_landing"), NAV_VTOL_TRANSITION_FAIL_ACTION_MC_TO_FW_EMERGENCY_LANDING,
            NAV_STATE_EMERGENCY_LANDING_IN_PROGRESS);
    } else if (!strcmp(scenario, "held_idle")) {
        checkFailure(false, NAV_VTOL_TRANSITION_FAIL_ACTION_MC_TO_FW_IDLE, NAV_STATE_IDLE);
    } else if (!strcmp(scenario, "held_posh")) {
        checkFailure(false, NAV_VTOL_TRANSITION_FAIL_ACTION_MC_TO_FW_POSH, NAV_STATE_POSHOLD_3D_IN_PROGRESS);
    } else if (!strcmp(scenario, "lost_heading") || !strcmp(scenario, "lost_position") ||
        !strcmp(scenario, "lost_altitude") || !strcmp(scenario, "lost_scan") || !strcmp(scenario, "brief_loss")) {
        checkSensorLoss(scenario);
    } else if (!strcmp(scenario, "low_retry") || !strcmp(scenario, "low_scan")) {
        checkGate(true, !strcmp(scenario, "low_scan"));
    } else if (!strcmp(scenario, "near_retry") || !strcmp(scenario, "near_scan")) {
        checkGate(false, !strcmp(scenario, "near_scan"));
    } else if (!strncmp(scenario, "alt_", 4)) {
        checkAltHoldSwitch(scenario);
    } else if (!strncmp(scenario, "wp_", 3)) {
        checkWpSwitch(scenario);
    } else if (!strncmp(scenario, "yaw_", 4)) {
        checkDepartureYaw(scenario);
    } else {
        return EXIT_FAILURE;
    }
    printf("%s passed\n", argv[1]);
    return 0;
}
