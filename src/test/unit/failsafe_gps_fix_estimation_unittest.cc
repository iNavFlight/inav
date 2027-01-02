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

#include <cstdbool>
#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"
#include "unittest_macros.h"

extern "C" {
#define _Static_assert static_assert

#include "platform.h"

#include "common/axis.h"
#include "common/maths.h"

#include "config/feature.h"
#include "config/parameter_group.h"
#include "config/parameter_group_ids.h"

#include "drivers/time.h"

#include "fc/config.h"
#include "fc/fc_core.h"
#include "fc/rc_controls.h"
#include "fc/rc_modes.h"
#include "fc/runtime_config.h"

#include "flight/failsafe.h"
#include "flight/mixer.h"

#include "io/beeper.h"

#include "navigation/navigation.h"
#include "navigation/navigation_private.h"

#include "rx/rx.h"

#include "sensors/sensors.h"

#undef _Static_assert

// Real globals referenced by flight/failsafe.c
int16_t rcCommand[4];
uint32_t armingFlags;
uint32_t flightModeFlags;
uint32_t stateFlags;
navigationPosControl_t posControl;

// Controllable test state
static timeMs_t fakeMillis;
static int16_t fakeRxChannels[4];
static bool fakeBoxFailsafeActive;
static bool fakeBoxArmActive;
static bool fakeThrottleLow;
static bool fakeWaypointMissionRthActive;
static uint32_t fakeFeatureMask;
static uint32_t fakeSensorMask;

static int activateForcedRthCalls;
static int abortForcedRthCalls;
static int activateForcedEmergLandingCalls;
static int abortForcedEmergLandingCalls;
static int disarmCalls;

// Safety cap so an unpatched infinite do-while loop fails fast instead of hanging CTest
static constexpr int MAX_ABORT_CALLS_BEFORE_LOOP_BREAK = 16;

timeMs_t millis(void)
{
    return fakeMillis;
}

bool feature(uint32_t mask)
{
    return (fakeFeatureMask & mask) != 0;
}

bool sensors(uint32_t mask)
{
    return (fakeSensorMask & mask) != 0;
}

int getThrottleIdleValue(void)
{
    return 1000;
}

int16_t rxGetChannelValue(unsigned channelNumber)
{
    if (channelNumber < 4) {
        return fakeRxChannels[channelNumber];
    }
    return PWM_RANGE_MIDDLE;
}

bool throttleStickIsLow(void)
{
    return fakeThrottleLow;
}

bool IS_RC_MODE_ACTIVE(boxId_e boxId)
{
    if (boxId == BOXFAILSAFE) {
        return fakeBoxFailsafeActive;
    }
    if (boxId == BOXARM) {
        return fakeBoxArmActive;
    }
    return false;
}

bool isWaypointMissionRTHActive(void)
{
    return fakeWaypointMissionRthActive;
}

uint32_t calculateDistanceToDestination(const fpVector3_t *destinationPos)
{
    UNUSED(destinationPos);
    return 0;
}

void activateForcedRTH(void)
{
    activateForcedRthCalls++;
    posControl.flags.forcedRTHActivated = true;
}

void abortForcedRTH(void)
{
    abortForcedRthCalls++;
    // Match real navigation.c:6870-6879: clears forcedRTHActivated but does NOT clear FLIGHT_MODE(NAV_WP_MODE).
    // Only keep forcedRTHActivated set after MAX_ABORT_CALLS_BEFORE_LOOP_BREAK so a regression fails cleanly.
    if (abortForcedRthCalls <= MAX_ABORT_CALLS_BEFORE_LOOP_BREAK) {
        posControl.flags.forcedRTHActivated = false;
    }
}

rthState_e getStateOfForcedRTH(void)
{
    return posControl.flags.forcedRTHActivated ? RTH_IN_PROGRESS : RTH_IDLE;
}

void activateForcedEmergLanding(void)
{
    activateForcedEmergLandingCalls++;
    posControl.flags.forcedEmergLandingActivated = true;
}

void abortForcedEmergLanding(void)
{
    abortForcedEmergLandingCalls++;
    posControl.flags.forcedEmergLandingActivated = false;
}

emergLandState_e getStateOfForcedEmergLanding(void)
{
    return posControl.flags.forcedEmergLandingActivated ? EMERG_LAND_IN_PROGRESS : EMERG_LAND_IDLE;
}

void disarm(disarmReason_e disarmReason)
{
    UNUSED(disarmReason);
    disarmCalls++;
    DISABLE_ARMING_FLAG(ARMED);
}

void beeper(beeperMode_e mode)
{
    UNUSED(mode);
}

} // extern "C"

class FailsafeGpsFixEstimationTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        memset(rcCommand, 0, sizeof(rcCommand));
        armingFlags = 0;
        flightModeFlags = 0;
        stateFlags = 0;
        memset(&posControl, 0, sizeof(posControl));

        fakeMillis = 1000;
        fakeRxChannels[ROLL] = PWM_RANGE_MIDDLE;
        fakeRxChannels[PITCH] = PWM_RANGE_MIDDLE;
        fakeRxChannels[YAW] = PWM_RANGE_MIDDLE;
        fakeRxChannels[THROTTLE] = 1500;
        fakeBoxFailsafeActive = false;
        fakeBoxArmActive = false;
        fakeThrottleLow = false;
        fakeWaypointMissionRthActive = false;
        fakeFeatureMask = 0;
        fakeSensorMask = 0;

        activateForcedRthCalls = 0;
        abortForcedRthCalls = 0;
        activateForcedEmergLandingCalls = 0;
        abortForcedEmergLandingCalls = 0;
        disarmCalls = 0;

        memset(failsafeConfigMutable(), 0, sizeof(failsafeConfig_t));
        failsafeConfigMutable()->failsafe_delay = 5;
        failsafeConfigMutable()->failsafe_recovery_delay = 5;
        failsafeConfigMutable()->failsafe_off_delay = 200;
        failsafeConfigMutable()->failsafe_throttle_low_delay = 0;
        failsafeConfigMutable()->failsafe_procedure = FAILSAFE_PROCEDURE_RTH;
        failsafeConfigMutable()->failsafe_stick_motion_threshold = 50;
        failsafeConfigMutable()->failsafe_mission_delay = 0;
        failsafeConfigMutable()->failsafe_gps_fix_estimation_delay = 7;

        // Ensure failsafeState is inactive before resetting
        failsafeInit();
        // Force any active failsafe from a previous test back to IDLE if needed
        if (failsafeIsActive()) {
            fakeMillis = 100000;
            failsafeOnRxResume();
            failsafeConfigMutable()->failsafe_stick_motion_threshold = 0;
            failsafeStartMonitoring();
            DISABLE_ARMING_FLAG(ARMED);
            failsafeUpdateState();
            fakeMillis = 1000;
            failsafeConfigMutable()->failsafe_stick_motion_threshold = 50;
        }
        failsafeReset();
        failsafeStartMonitoring();

        // Reset counters and state after any prior-test failsafe cleanup
        memset(&posControl, 0, sizeof(posControl));
        flightModeFlags = 0;
        armingFlags = 0;
        stateFlags = 0;
        activateForcedRthCalls = 0;
        abortForcedRthCalls = 0;
        activateForcedEmergLandingCalls = 0;
        abortForcedEmergLandingCalls = 0;
        disarmCalls = 0;
    }

    void setRcLinkHealthy(void)
    {
        failsafeOnRxResume();
        fakeBoxFailsafeActive = false;
    }

    void setRcLinkLost(void)
    {
        fakeBoxFailsafeActive = true;
    }

    void setSticksCentered(void)
    {
        fakeRxChannels[ROLL] = PWM_RANGE_MIDDLE;
        fakeRxChannels[PITCH] = PWM_RANGE_MIDDLE;
        fakeRxChannels[YAW] = PWM_RANGE_MIDDLE;
    }

    void setSticksMoving(void)
    {
        fakeRxChannels[ROLL] = PWM_RANGE_MIDDLE + 100;
        fakeRxChannels[PITCH] = PWM_RANGE_MIDDLE;
        fakeRxChannels[YAW] = PWM_RANGE_MIDDLE;
    }
};

TEST_F(FailsafeGpsFixEstimationTest, StickThresholdPositivePilotAbortDoesNotLoopOrThrash)
{
    ENABLE_ARMING_FLAG(ARMED);
    ENABLE_STATE(GPS_ESTIMATED_FIX);
    ENABLE_FLIGHT_MODE(NAV_WP_MODE);
    setRcLinkHealthy();
    setSticksCentered();

    // Start GPS fix estimation failsafe delay timer
    fakeMillis = 1000;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_EQ(0, activateForcedRthCalls);

    // At exact 7000ms boundary, timer has not yet exceeded 7s
    fakeMillis = 8000;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_EQ(0, activateForcedRthCalls);

    // Past 7s with centered sticks -> enters forced RTH failsafe
    fakeMillis = 8001;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_RETURN_TO_HOME, failsafePhase());
    EXPECT_TRUE(failsafeIsActive());
    EXPECT_TRUE(FLIGHT_MODE(FAILSAFE_MODE));
    EXPECT_TRUE(posControl.flags.forcedRTHActivated);
    EXPECT_EQ(1, activateForcedRthCalls);
    EXPECT_EQ(0, abortForcedRthCalls);

    // Pilot moves sticks while NAV_WP_MODE is still set (nav task has not cleared it yet).
    // Previously this caused an infinite do-while loop in failsafeUpdateState().
    setSticksMoving();
    fakeMillis = 8050;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_FALSE(failsafeIsActive());
    EXPECT_FALSE(FLIGHT_MODE(FAILSAFE_MODE));
    EXPECT_FALSE(posControl.flags.forcedRTHActivated);
    EXPECT_EQ(1, activateForcedRthCalls);
    EXPECT_EQ(1, abortForcedRthCalls);

    // Subsequent ticks while pilot keeps moving sticks must not thrash activate <-> abort
    fakeMillis = 8070;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_EQ(1, activateForcedRthCalls);
    EXPECT_EQ(1, abortForcedRthCalls);

    // Centering sticks shortly after abort must not immediately re-trigger forced RTH
    setSticksCentered();
    fakeMillis = 8100;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_EQ(1, activateForcedRthCalls);
    EXPECT_EQ(1, abortForcedRthCalls);

    // Still within fresh 7s grace period after abort
    fakeMillis = 15050;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_EQ(1, activateForcedRthCalls);
    EXPECT_EQ(1, abortForcedRthCalls);

    // Once >7s elapse again with NAV_WP_MODE + GPS_ESTIMATED_FIX + centered sticks, RTH activates cleanly
    fakeMillis = 15051;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_RETURN_TO_HOME, failsafePhase());
    EXPECT_TRUE(posControl.flags.forcedRTHActivated);
    EXPECT_EQ(2, activateForcedRthCalls);
    EXPECT_EQ(1, abortForcedRthCalls);
}

TEST_F(FailsafeGpsFixEstimationTest, StickThresholdPositiveAlreadyMovingAtExpiryDoesNotLoopOrThrash)
{
    ENABLE_ARMING_FLAG(ARMED);
    ENABLE_STATE(GPS_ESTIMATED_FIX);
    ENABLE_FLIGHT_MODE(NAV_WP_MODE);
    setRcLinkHealthy();
    setSticksCentered();

    fakeMillis = 1000;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());

    // Sticks are already moving when the 7s timer expires with healthy RC
    setSticksMoving();
    fakeMillis = 8001;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_FALSE(failsafeIsActive());
    EXPECT_EQ(0, activateForcedRthCalls);
    EXPECT_EQ(0, abortForcedRthCalls);

    // Multiple subsequent ticks while sticks remain moving must not thrash
    for (timeMs_t t = 8100; t <= 20000; t += 1000) {
        fakeMillis = t;
        failsafeUpdateState();
        EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
        EXPECT_EQ(0, activateForcedRthCalls);
        EXPECT_EQ(0, abortForcedRthCalls);
    }
}

TEST_F(FailsafeGpsFixEstimationTest, StickThresholdZeroDoesNotLoopOrThrashWithHealthyRc)
{
    failsafeConfigMutable()->failsafe_stick_motion_threshold = 0;

    ENABLE_ARMING_FLAG(ARMED);
    ENABLE_STATE(GPS_ESTIMATED_FIX);
    ENABLE_FLIGHT_MODE(NAV_WP_MODE);
    setRcLinkHealthy();
    setSticksCentered();

    fakeMillis = 1000;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());

    // With threshold == 0 and healthy RC, sticksAreMoving is always true.
    // Must neither infinite-loop nor spuriously activate/abort forced RTH.
    for (timeMs_t t = 8001; t <= 25001; t += 1000) {
        fakeMillis = t;
        failsafeUpdateState();
        EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
        EXPECT_FALSE(failsafeIsActive());
        EXPECT_EQ(0, activateForcedRthCalls);
        EXPECT_EQ(0, abortForcedRthCalls);
    }

    // If RC is later lost while still on GPS_ESTIMATED_FIX > 7s, forced RTH must activate cleanly
    setRcLinkLost();
    fakeMillis = 26000;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_RETURN_TO_HOME, failsafePhase());
    EXPECT_TRUE(failsafeIsActive());
    EXPECT_TRUE(posControl.flags.forcedRTHActivated);
    EXPECT_EQ(1, activateForcedRthCalls);
    EXPECT_EQ(0, abortForcedRthCalls);

    // When RC recovers with threshold == 0, forced RTH aborts cleanly without looping
    setRcLinkHealthy();
    fakeMillis = 27000;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_FALSE(failsafeIsActive());
    EXPECT_FALSE(posControl.flags.forcedRTHActivated);
    EXPECT_EQ(1, activateForcedRthCalls);
    EXPECT_EQ(1, abortForcedRthCalls);
}

TEST_F(FailsafeGpsFixEstimationTest, RxLossIdleTriggersAndRecoversWithoutLoop)
{
    failsafeConfigMutable()->failsafe_mission_delay = -1;

    ENABLE_ARMING_FLAG(ARMED);
    ENABLE_STATE(GPS_ESTIMATED_FIX);
    ENABLE_FLIGHT_MODE(NAV_WP_MODE);
    setRcLinkLost();
    setSticksCentered();

    // RC loss during WP mission with failsafe_mission_delay == -1 enters FAILSAFE_RX_LOSS_IDLE
    fakeMillis = 1000;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_RX_LOSS_IDLE, failsafePhase());
    EXPECT_EQ(0, activateForcedRthCalls);

    // After >7s of GPS_ESTIMATED_FIX while in FAILSAFE_RX_LOSS_IDLE, forced RTH activates
    fakeMillis = 8001;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_RETURN_TO_HOME, failsafePhase());
    EXPECT_TRUE(posControl.flags.forcedRTHActivated);
    EXPECT_EQ(1, activateForcedRthCalls);
    EXPECT_EQ(0, abortForcedRthCalls);

    // RC recovers and pilot moves sticks while NAV_WP_MODE is still set -> exits cleanly
    setRcLinkHealthy();
    setSticksMoving();
    fakeMillis = 9000;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_FALSE(failsafeIsActive());
    EXPECT_FALSE(posControl.flags.forcedRTHActivated);
    EXPECT_EQ(1, activateForcedRthCalls);
    EXPECT_EQ(1, abortForcedRthCalls);
}

TEST_F(FailsafeGpsFixEstimationTest, PilotAbortAtMillisZeroDoesNotLoopOrImmediatelyRetrigger)
{
    ENABLE_ARMING_FLAG(ARMED);
    ENABLE_STATE(GPS_ESTIMATED_FIX);
    ENABLE_FLIGHT_MODE(NAV_WP_MODE);
    setRcLinkHealthy();
    setSticksCentered();

    fakeMillis = 1000;
    failsafeUpdateState();
    fakeMillis = 8001;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_RETURN_TO_HOME, failsafePhase());
    EXPECT_EQ(1, activateForcedRthCalls);

    // Pilot aborts right at millis() == 0 wraparound
    fakeMillis = 0;
    setSticksMoving();
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_FALSE(failsafeIsActive());
    EXPECT_EQ(1, activateForcedRthCalls);
    EXPECT_EQ(1, abortForcedRthCalls);

    // Centering sticks at millis() == 0 must not re-trigger
    setSticksCentered();
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_EQ(1, activateForcedRthCalls);

    // Fresh timer starts once millis() advances past 0
    fakeMillis = 1;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());

    fakeMillis = 7001;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());

    fakeMillis = 7002;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_RETURN_TO_HOME, failsafePhase());
    EXPECT_EQ(2, activateForcedRthCalls);
}

TEST_F(FailsafeGpsFixEstimationTest, BoxFailsafeDropItNotPreemptedByExpiredGpsFixEstimation)
{
    failsafeConfigMutable()->failsafe_procedure = FAILSAFE_PROCEDURE_DROP_IT;
    failsafeConfigMutable()->failsafe_mission_delay = 0;

    ENABLE_ARMING_FLAG(ARMED);
    ENABLE_STATE(GPS_ESTIMATED_FIX);
    ENABLE_FLIGHT_MODE(NAV_WP_MODE);
    setRcLinkHealthy();
    setSticksMoving();

    // Start GPS fix estimation failsafe delay timer while pilot moves sticks
    fakeMillis = 1000;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());

    // Timer expires (> 7s), still in FAILSAFE_IDLE because pilot has healthy RC and moving sticks
    fakeMillis = 8500;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_EQ(0, activateForcedRthCalls);

    // Pilot explicitly triggers BOXFAILSAFE: must execute configured DROP_IT, not hijack into RTH
    fakeBoxFailsafeActive = true;
    failsafeUpdateState();
    EXPECT_EQ(0, activateForcedRthCalls);
    EXPECT_FALSE(posControl.flags.forcedRTHActivated);
    EXPECT_EQ(1, disarmCalls);
    EXPECT_FALSE(ARMING_FLAG(ARMED));
    EXPECT_EQ(FAILSAFE_RX_LOSS_MONITORING, failsafePhase());
}

TEST_F(FailsafeGpsFixEstimationTest, RxLossAutoLandingNotPreemptedByExpiredGpsFixEstimation)
{
    failsafeConfigMutable()->failsafe_procedure = FAILSAFE_PROCEDURE_AUTO_LANDING;
    failsafeConfigMutable()->failsafe_mission_delay = 0;

    ENABLE_ARMING_FLAG(ARMED);
    ENABLE_STATE(GPS_ESTIMATED_FIX);
    ENABLE_FLIGHT_MODE(NAV_WP_MODE);
    fakeMillis = 1000;
    setRcLinkHealthy();
    setSticksMoving();

    // Start GPS fix estimation failsafe delay timer while pilot moves sticks
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());

    // Timer expires (> 7s), still in FAILSAFE_IDLE while RC is healthy and sticks move
    fakeMillis = 8500;
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_IDLE, failsafePhase());
    EXPECT_EQ(0, activateForcedRthCalls);
    EXPECT_EQ(0, activateForcedEmergLandingCalls);

    // True RX link loss: must execute configured AUTO_LANDING, not hijack into RTH
    failsafeOnValidDataFailed();
    ASSERT_FALSE(failsafeIsReceivingRxData());
    failsafeUpdateState();
    EXPECT_EQ(FAILSAFE_LANDING, failsafePhase());
    EXPECT_TRUE(failsafeIsActive());
    EXPECT_EQ(1, activateForcedEmergLandingCalls);
    EXPECT_TRUE(posControl.flags.forcedEmergLandingActivated);
    EXPECT_EQ(0, activateForcedRthCalls);
    EXPECT_FALSE(posControl.flags.forcedRTHActivated);
}
