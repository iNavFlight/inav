/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify this software
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation, either version 3 of the License, or (at your option) any
 * later version.
 *
 * INAV is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of FITNESS FOR A PARTICULAR
 * PURPOSE. See the GNU General Public License for more details.
 */

// failsafeUpdateState() has a "just disarm" shortcut for RX loss. It was added
// for a fixed-wing plane that waits for launch at idle throttle: then
// NAV_MOTOR_STOP_OR_IDLE is set and dropping the plane is the right thing.
// The same state flag is also set every cycle while soaring with
// nav_fw_soaring_motor_stop = ON, so RX loss while soaring disarmed the plane
// in flight instead of running the configured failsafe procedure.
//
// This links the real flight/failsafe.c and stubs what it touches.

#include "gtest/gtest.h"

extern "C" {
    #include <stdbool.h>
    #include <stdint.h>
    #include <string.h>

    #include "platform.h"

    #include "build/debug.h"
    #include "common/utils.h"
    #include "config/feature.h"
    #include "config/parameter_group.h"
    #include "config/parameter_group_ids.h"
    #include "fc/config.h"
    #include "fc/fc_core.h"
    #include "fc/rc_controls.h"
    #include "fc/rc_modes.h"
    #include "fc/runtime_config.h"
    #include "flight/failsafe.h"
    #include "flight/mixer.h"
    #include "io/beeper.h"
    #include "navigation/navigation.h"
    // navigation_private.h uses the C11 _Static_assert keyword.
    #define _Static_assert static_assert
    #include "navigation/navigation_private.h"
    #undef _Static_assert
    #include "rx/rx.h"
}

extern "C" {
    uint32_t stateFlags = 0;
    uint32_t flightModeFlags = 0;
    uint32_t armingFlags = 0;
    int16_t rcCommand[4];
    navigationPosControl_t posControl;

    static uint32_t fakeMillis = 0;
    static int disarmCalls = 0;
    static int forcedRthCalls = 0;

    uint32_t millis(void) { return fakeMillis; }

    void disarm(disarmReason_e reason) { UNUSED(reason); disarmCalls++; DISABLE_ARMING_FLAG(ARMED); }
    void activateForcedRTH(void) { forcedRthCalls++; }
    void abortForcedRTH(void) {}
    rthState_e getStateOfForcedRTH(void) { return RTH_IN_PROGRESS; }
    void activateForcedEmergLanding(void) {}
    void abortForcedEmergLanding(void) {}
    emergLandState_e getStateOfForcedEmergLanding(void) { return EMERG_LAND_IN_PROGRESS; }
    bool isWaypointMissionRTHActive(void) { return false; }
    uint32_t calculateDistanceToDestination(const fpVector3_t *destinationPos) { UNUSED(destinationPos); return 0; }

    throttleStatus_e calculateThrottleStatus(throttleStatusType_e type) { UNUSED(type); return THROTTLE_LOW; }
    bool throttleStickIsLow(void) { return true; }
    int getThrottleIdleValue(void) { return 1000; }
    bool feature(uint32_t mask) { UNUSED(mask); return false; }
    bool sensors(uint32_t mask) { UNUSED(mask); return false; }
    bool IS_RC_MODE_ACTIVE(boxId_e boxId) { UNUSED(boxId); return false; }
    int16_t rxGetChannelValue(unsigned channel) { UNUSED(channel); return 1500; }
    void beeper(beeperMode_e mode) { UNUSED(mode); }
}

// failsafeState is file-static and failsafeReset() refuses while failsafe is
// active, so let the link come back until failsafe hands control back.
static void recoverFromFailsafe(void)
{
    for (int i = 0; i < 5 && failsafeIsActive(); i++) {
        failsafeOnRxResume();
        fakeMillis += 60000;
        failsafeUpdateState();
    }
    ASSERT_FALSE(failsafeIsActive());
}

static void resetAll(void)
{
    recoverFromFailsafe();
    stateFlags = 0;
    flightModeFlags = 0;
    armingFlags = 0;
    fakeMillis = 1000;
    disarmCalls = 0;
    forcedRthCalls = 0;
    memset(&posControl, 0, sizeof(posControl));

    memset(failsafeConfigMutable(), 0, sizeof(failsafeConfig_t));
    failsafeConfigMutable()->failsafe_procedure = FAILSAFE_PROCEDURE_RTH;
    failsafeConfigMutable()->failsafe_throttle_low_delay = 0; // never "just disarm" on low throttle
    failsafeConfigMutable()->failsafe_min_distance = 0;

    failsafeInit();
    failsafeReset();
    failsafeStartMonitoring();
    ENABLE_ARMING_FLAG(ARMED);
    ENABLE_ARMING_FLAG(WAS_EVER_ARMED);
}

// RX link is down from failsafeReset() on, so one update sees RX loss.
static void loseRxLink(void)
{
    fakeMillis += 100;
    failsafeUpdateState();
}

TEST(FailsafeMotorStopTest, SoaringMotorStopRunsConfiguredProcedure)
{
    resetAll();
    ENABLE_FLIGHT_MODE(SOARING_MODE);
    ENABLE_STATE(NAV_MOTOR_STOP_OR_IDLE); // set by nav_fw_soaring_motor_stop

    loseRxLink();

    EXPECT_EQ(0, disarmCalls);
    EXPECT_EQ(1, forcedRthCalls);
    EXPECT_EQ(FAILSAFE_RETURN_TO_HOME, failsafePhase());
    EXPECT_TRUE(ARMING_FLAG(ARMED));
}

TEST(FailsafeMotorStopTest, WaitingForLaunchStillDisarms)
{
    resetAll();
    ENABLE_FLIGHT_MODE(NAV_LAUNCH_MODE);
    ENABLE_STATE(NAV_MOTOR_STOP_OR_IDLE); // set while waiting for launch

    loseRxLink();

    EXPECT_EQ(1, disarmCalls);
    EXPECT_EQ(0, forcedRthCalls);
    EXPECT_FALSE(ARMING_FLAG(ARMED));
}

// Navigation also sets NAV_MOTOR_STOP_OR_IDLE outside launch and soaring, for
// example on the final stage of a fixed-wing landing. Those keep the shortcut.
TEST(FailsafeMotorStopTest, OtherMotorStopStillDisarms)
{
    resetAll();
    ENABLE_FLIGHT_MODE(NAV_RTH_MODE);
    ENABLE_STATE(NAV_MOTOR_STOP_OR_IDLE); // e.g. fixed-wing landing below nav_land_slowdown_minalt

    loseRxLink();

    EXPECT_EQ(1, disarmCalls);
    EXPECT_EQ(0, forcedRthCalls);
    EXPECT_FALSE(ARMING_FLAG(ARMED));
}

TEST(FailsafeMotorStopTest, NoMotorStopRunsConfiguredProcedure)
{
    resetAll();

    loseRxLink();

    EXPECT_EQ(0, disarmCalls);
    EXPECT_EQ(1, forcedRthCalls);
    EXPECT_EQ(FAILSAFE_RETURN_TO_HOME, failsafePhase());
}

// Touchdown while still in SOARING: failsafe selects no procedure once landing
// is detected, so the shortcut has to stay or the craft is left armed.
TEST(FailsafeMotorStopTest, LandedWhileSoaringStillDisarms)
{
    resetAll();
    ENABLE_FLIGHT_MODE(SOARING_MODE);
    ENABLE_STATE(NAV_MOTOR_STOP_OR_IDLE);
    ENABLE_STATE(LANDING_DETECTED);

    loseRxLink();

    EXPECT_EQ(1, disarmCalls);
    EXPECT_EQ(0, forcedRthCalls);
    EXPECT_FALSE(ARMING_FLAG(ARMED));
}
