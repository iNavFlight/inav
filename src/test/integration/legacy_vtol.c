/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
#include "flight/mixer.h"
#include "flight/mixer_profile.h"
#include "navigation/navigation.h"
#include "navigation/navigation_private.h"
#include "sensors/battery.h"
#include "sensors/sensors.h"

#if defined(USE_AUTO_TRANSITION) || MCU_FLASH_SIZE != 512
#error "Legacy VTOL tests require the 512 KB transition path"
#endif

static timeMs_t now = 10000;

uint32_t __wrap_millis(void) { return now; }
timeUs_t __wrap_micros(void) { return now * 1000; }
bool __wrap_isImuReady(void) { return true; }
bool __wrap_accIsCalibrationComplete(void) { return true; }
bool __wrap_navIsCalibrationComplete(void) { return true; }
bool __wrap_accIsClipped(void) { return false; }
bool __wrap_areSensorsCalibrating(void) { return false; }

static void initAircraft(bool landing, bool failsafe, uint8_t timer, const char *scenario)
{
    resetConfigs();
    setConfigBatteryProfile(0);
    activateBatteryProfile();
    activateControlConfig();

    const flyingPlatformType_e source = landing ? PLATFORM_AIRPLANE : PLATFORM_MULTIROTOR;
    flyingPlatformType_e target = landing ? PLATFORM_MULTIROTOR : PLATFORM_AIRPLANE;
    if (strcmp(scenario, "same") == 0) {
        target = source;
    } else if (strcmp(scenario, "unsupported") == 0) {
        target = PLATFORM_ROVER;
    }
    for (int i = 0; i < MAX_MIXER_PROFILE_COUNT; i++) {
        mixerConfig_t *cfg = &mixerProfilesMutable(i)->mixer_config;
        cfg->platformType = i == 0 ? source : target;
        cfg->automated_switch = strcmp(scenario, "disabled") != 0;
        cfg->switchTransitionTimer = timer;
    }

    // The test starts mid-return, without a recorded distance history.
    navConfigMutable()->general.rth_abort_threshold = 0;
    sensorsSet(SENSOR_GPS | SENSOR_ACC);
    mixerConfigInit();
    navigationInit();
    ENABLE_ARMING_FLAG(ARMED);
    ENABLE_STATE(GPS_FIX_HOME | GPS_FIX);
    ENABLE_FLIGHT_MODE(ANGLE_MODE | NAV_RTH_MODE | NAV_ALTHOLD_MODE);
    boxBitmask_t modes = {0};
    if (failsafe) {
        posControl.flags.forcedRTHActivated = true;
        ENABLE_FLIGHT_MODE(FAILSAFE_MODE);
    } else {
        bitArraySet(modes.bits, BOXNAVRTH);
    }
    rcModeUpdate(&modes);

    // Stay in the same RTH leg long enough for an invalid timer to restart.
    posControl.flags.estPosStatus = posControl.flags.estVelStatus = EST_TRUSTED;
    posControl.flags.estAltStatus = posControl.flags.estHeadingStatus = EST_TRUSTED;
    posControl.actualState.abs.pos.x = landing ? 0 : -80000;
    posControl.actualState.abs.pos.z = 5000;
    posControl.actualState.cosYaw = 1.0f;
    posControl.rthState.homeFlags = NAV_HOME_VALID_ALL;
    posControl.rthState.rthInitialAltitude = posControl.rthState.rthFinalAltitude = 5000;
    posControl.rthSanityChecker.rthSanityOK = true;
    posControl.navState = landing ? NAV_STATE_RTH_LANDING : NAV_STATE_RTH_HEAD_HOME;
}

static void tick(void)
{
    now += 10;
    posControl.lastValidPositionTimeMs = now;
    posControl.lastValidAltitudeTimeMs = now;
    posControl.flags.horizontalPositionDataNew = true;
    posControl.flags.verticalPositionDataNew = true;
    rcCommand[THROTTLE] = 1500;
    updateWaypointsAndNavigationMode();
    if (now % 100 == 0) {
        outputProfileUpdateTask(now * 1000);
    }
    applyWaypointNavigationAndAltitudeHold();
}

int main(int argc, char **argv)
{
    if (argc != 5) {
        return EXIT_FAILURE;
    }
    const bool landing = strcmp(argv[1], "land") == 0;
    const bool failsafe = strcmp(argv[2], "failsafe") == 0;
    const bool shouldSwitch = strcmp(argv[4], "valid") == 0;
    initAircraft(landing, failsafe, atoi(argv[3]), argv[4]);

    const navigationFSMState_t initialState = posControl.navState;
    int starts = 0;
    int switches = 0;
    bool enteredTransition = false;
    for (int i = 0; i < 1000; i++) {
        const int profile = getConfigMixerProfile();
        const timeMs_t start = mixerProfileAT.transitionStartTime;
        tick();
        starts += mixerProfileAT.transitionStartTime != start;
        switches += getConfigMixerProfile() != profile;
        enteredTransition |= posControl.navState == NAV_STATE_MIXERAT_IN_PROGRESS || isMixerTransitionMixing;
    }

    const bool expectFixedWing = shouldSwitch ? !landing : landing;
    if (starts != shouldSwitch || switches != shouldSwitch || enteredTransition != shouldSwitch ||
        posControl.navState != initialState || mixerProfileAT.phase != MIXERAT_PHASE_IDLE ||
        isMixerTransitionMixing || (bool)STATE(AIRPLANE) != expectFixedWing) {
        fprintf(stderr, "Expected %d switches, got %d starts and %d switches, NAV state %d, profile %d\n",
            shouldSwitch, starts, switches, posControl.navState, getConfigMixerProfile());
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
