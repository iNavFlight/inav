/*
 * This file is part of INAV Project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, the contents of this file may be used under the terms
 * of the GNU General Public License Version 3, as described below:
 *
 * This file is free software: you may copy, redistribute and/or modify
 * it under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This file is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see http://www.gnu.org/licenses/.
 */

/*
 * Servo autotrim with aileron / elevon differential, i.e. servos driven by separate
 * INPUT_STABILIZED_x_PLUS and INPUT_STABILIZED_x_MINUS rules.
 */

#include <cstdint>
#include <cstring>

extern "C" {
    #include "platform.h"

    #include "build/debug.h"

    #include "common/axis.h"
    #include "common/maths.h"

    #include "drivers/headtracker_common.h"

    #include "fc/config.h"
    #include "fc/rc_controls.h"
    #include "fc/rc_modes.h"
    #include "fc/runtime_config.h"

    #include "flight/imu.h"
    #include "flight/mixer.h"
    #include "flight/mixer_profile.h"
    #include "flight/pid.h"
    #include "flight/servos.h"

    #include "io/gps.h"

    #include "programming/global_variables.h"
    #include "programming/logic_condition.h"

    #include "rx/rx.h"

    // Set by the tests
    static bool isContinuousTrim;
    static bool isAutotrimSwitchOn;
    static bool gpsHeadingValid;
    static bool conditionValue;
    static timeMs_t now;
    static float axisIterm[3];
    static int saveCount;
    static int16_t rcChannel;
    static int32_t gvarValue;

    uint32_t armingFlags;
    uint32_t flightModeFlags;
    uint32_t stateFlags;
    int16_t rcCommand[4];
    int16_t axisPID[3];
    int32_t axisPID_I[3];
    attitudeEulerAngles_t attitude;
    fpVector3_t imuMeasuredRotationBF;
    mixerConfig_t currentMixerConfig;
    mixerProfile_t mixerProfiles_SystemArray[MAX_MIXER_PROFILE_COUNT];
    systemConfig_t systemConfig_System;
    simulatorData_t simulatorData;
    int mixerThrottleCommand;
    int32_t debug[DEBUG32_VALUE_COUNT];
    uint8_t debugMode;

    bool feature(uint32_t mask) { return isContinuousTrim && mask == FEATURE_FW_AUTOTRIM; }
    bool isFwAutoModeActive(boxId_e mode) { return isAutotrimSwitchOn && mode == BOXAUTOTRIM; }
    bool areSticksDeflected(void) { return false; }
    bool isGPSHeadingValid(void) { return gpsHeadingValid; }
    int logicConditionGetValue(int8_t conditionId) { return conditionId < 0 || conditionValue; }
    timeMs_t millis(void) { return now; }
    float getAxisIterm(uint8_t axis) { return axisIterm[axis]; }
    void pidReduceErrorAccumulators(int8_t delta, uint8_t axis) { axisIterm[axis] -= delta; }
    void pidResetErrorAccumulators(void) { memset(axisIterm, 0, sizeof(axisIterm)); }
    void saveConfigAndNotify(void) { saveCount++; }

    bool IS_RC_MODE_ACTIVE(boxId_e) { return false; }
    int16_t rxGetChannelValue(unsigned) { return rcChannel; }
    int16_t getRcCommandOverride(int16_t command[], uint8_t axis) { return command[axis]; }
    int32_t gvGet(uint8_t) { return gvarValue; }
    uint32_t getLooptime(void) { return 1000; }
    float getTotalRateTarget(void) { return 0.0f; }
    float getFixedWingLevelTrim(void) { return 0.0f; }
    int16_t mixerATGetTransitionServoInput(void) { return 0; }
    headTrackerDevice_t *headTrackerCommonDevice(void) { return NULL; }
    bool headTrackerCommonIsValid(const headTrackerDevice_t *) { return false; }
    int headTrackerCommonGetPanPWM(const headTrackerDevice_t *) { return PWM_RANGE_MIDDLE; }
    int headTrackerCommonGetTiltPWM(const headTrackerDevice_t *) { return PWM_RANGE_MIDDLE; }
    int headTrackerCommonGetRollPWM(const headTrackerDevice_t *) { return PWM_RANGE_MIDDLE; }
}

#include "unittest_macros.h"
#include "gtest/gtest.h"

namespace {

constexpr int SPOILER = 6;

class ServoAutotrimTest : public ::testing::Test {
protected:
    int ruleCount;

    void SetUp() override
    {
        memset(mixerProfiles_SystemArray, 0, sizeof(mixerProfiles_SystemArray));
        memset(axisPID, 0, sizeof(axisPID));
        memset(axisIterm, 0, sizeof(axisIterm));
        armingFlags = 0;
        flightModeFlags = 0;
        stateFlags = AIRPLANE;
        conditionValue = false;
        rcChannel = PWM_RANGE_MIDDLE;
        gvarValue = 0;
        servoConfigMutable()->servo_autotrim_rotation_limit = 10;

        for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
            servoParamsMutable(i)->min = 1000;
            servoParamsMutable(i)->max = 2000;
            servoParamsMutable(i)->middle = 1500;
            servoParamsMutable(i)->rate = 100;
            servoComputeScalingFactors(i);
        }
        ruleCount = 0;
        servoMixerSetCarryoverOnNextLoad(false);
        loadCustomServoMixer();
        servoMixerSetCarryoverOnNextLoad(true);

        // Both trim functions keep static state, a disarmed pass returns them to idle
        isAutotrimSwitchOn = false;
        isContinuousTrim = false;
        processServoAutotrim(0.001f);
        isContinuousTrim = true;
        processServoAutotrim(0.001f);
        saveCount = 0;
    }

    void addRule(int target, int source, int rate, int conditionId = -1)
    {
        servoMixer_t *rule = customServoMixersMutable(ruleCount++);
        rule->targetChannel = target;
        rule->inputSource = source;
        rule->rate = rate;
        rule->conditionId = conditionId;
        loadCustomServoMixer();
    }

    // Both ailerons turn the same way on roll: 100 % up, 50 % down
    void addDifferentialAilerons(int up = 100, int down = 50)
    {
        addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL_PLUS, up);
        addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL_MINUS, down);
        addRule(SERVO_FLAPPERON_2, INPUT_STABILIZED_ROLL_PLUS, down);
        addRule(SERVO_FLAPPERON_2, INPUT_STABILIZED_ROLL_MINUS, up);
    }

    void arm() { armingFlags |= ARMED; }
    void disarm() { armingFlags &= ~ARMED; }

    // One trim step. The first pass only records the I-term, so that it counts as stable in the second one.
    void continuousStep(int axis, float iterm)
    {
        isContinuousTrim = true;
        axisIterm[axis] = iterm;
        gpsHeadingValid = false;
        now += 501;
        processServoAutotrim(0.001f);
        gpsHeadingValid = true;
        now += 501;
        processServoAutotrim(0.001f);
    }

    // Autotrim mode: hold the PID output for the given time
    void modeRun(timeMs_t duration)
    {
        isContinuousTrim = false;
        for (timeMs_t t = 0; t < duration; t += 10) {
            now += 10;
            servoMixer(0.01f);
            processServoAutotrim(0.01f);
        }
    }

    int middle(int servoIndex) { return servoParams(servoIndex)->middle; }

    // The way MSP writes a servo
    void setServo(int servoIndex, int min, int middle, int max)
    {
        servoParamsMutable(servoIndex)->min = min;
        servoParamsMutable(servoIndex)->middle = middle;
        servoParamsMutable(servoIndex)->max = max;
        servoComputeScalingFactors(servoIndex);
    }

    void expectServo(int servoIndex, int min, int middle, int max)
    {
        EXPECT_EQ(min, servoParams(servoIndex)->min);
        EXPECT_EQ(middle, servoParams(servoIndex)->middle);
        EXPECT_EQ(max, servoParams(servoIndex)->max);
    }

    int rollOutput(int servoIndex, int roll)
    {
        axisPID[FD_ROLL] = roll;
        servoMixer(0.01f);
        return servo[servoIndex];
    }
};

// ---- Continuous autotrim (feature FW_AUTOTRIM)

TEST_F(ServoAutotrimTest, ContinuousPlainRuleKeepsItsBehaviour)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_2, INPUT_STABILIZED_ROLL, -60);
    addRule(SERVO_ELEVATOR, INPUT_STABILIZED_PITCH, 100);
    arm();

    continuousStep(FD_ROLL, 20);

    EXPECT_EQ(1505, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(1497, middle(SERVO_FLAPPERON_2));
    EXPECT_EQ(1500, middle(SERVO_ELEVATOR));
    EXPECT_FLOAT_EQ(15, axisIterm[FD_ROLL]);
}

TEST_F(ServoAutotrimTest, ContinuousTrimsDifferentialInBothDirections)
{
    addDifferentialAilerons(100, 60);
    arm();

    continuousStep(FD_ROLL, 20);
    EXPECT_EQ(1504, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(1504, middle(SERVO_FLAPPERON_2));
    EXPECT_FLOAT_EQ(15, axisIterm[FD_ROLL]);

    continuousStep(FD_ROLL, -20);
    continuousStep(FD_ROLL, -20);
    EXPECT_EQ(1496, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(1496, middle(SERVO_FLAPPERON_2));
}

TEST_F(ServoAutotrimTest, ContinuousFollowsReversedServoAndNegativeWeights)
{
    addDifferentialAilerons(-100, -60);
    servoParamsMutable(SERVO_FLAPPERON_2)->rate = -100;
    arm();

    continuousStep(FD_ROLL, 20);

    EXPECT_EQ(1496, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(1504, middle(SERVO_FLAPPERON_2));
}

TEST_F(ServoAutotrimTest, ContinuousTrimsElevonWithPitchDifferential)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 50);
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_PITCH_PLUS, 100);
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_PITCH_MINUS, 60);
    arm();

    continuousStep(FD_PITCH, -20);

    EXPECT_EQ(1496, middle(SERVO_FLAPPERON_1));
}

TEST_F(ServoAutotrimTest, ContinuousLeavesOneDirectionServosAlone)
{
    addDifferentialAilerons();
    addRule(SPOILER, INPUT_STABILIZED_ROLL_PLUS, 100);          // Opens on right roll only
    addRule(SPOILER + 1, INPUT_STABILIZED_ROLL_PLUS, 100);      // Opens on both directions
    addRule(SPOILER + 1, INPUT_STABILIZED_ROLL_MINUS, -60);
    arm();

    continuousStep(FD_ROLL, 20);
    continuousStep(FD_ROLL, 20);
    continuousStep(FD_ROLL, -20);

    EXPECT_NE(1500, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(1500, middle(SPOILER));
    EXPECT_EQ(1500, middle(SPOILER + 1));
}

TEST_F(ServoAutotrimTest, ContinuousSkipsRulesWithInactiveCondition)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL_PLUS, 100, 0);
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL_MINUS, 100, 0);
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL_PLUS, 60);
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL_MINUS, 20);
    arm();

    continuousStep(FD_ROLL, 20);

    EXPECT_EQ(1502, middle(SERVO_FLAPPERON_1));
}

TEST_F(ServoAutotrimTest, ContinuousStaysInsideItsLimits)
{
    addDifferentialAilerons();
    arm();

    for (int i = 0; i < 100; i++) {
        continuousStep(FD_ROLL, 100);
    }
    EXPECT_EQ(SERVO_AUTOTRIM_CENTER_MAX, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(SERVO_AUTOTRIM_CENTER_MAX, middle(SERVO_FLAPPERON_2));

    for (int i = 0; i < 200; i++) {
        continuousStep(FD_ROLL, -100);
    }
    EXPECT_EQ(SERVO_AUTOTRIM_CENTER_MIN, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(SERVO_AUTOTRIM_CENTER_MIN, middle(SERVO_FLAPPERON_2));
}

// 100 % differential on top of a plain rule: one direction adds up to zero, the pair is still a trim surface
TEST_F(ServoAutotrimTest, ContinuousTrimsFullDifferentialOnPlainRule)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 80);
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL_MINUS, -80);
    arm();

    continuousStep(FD_ROLL, 20);
    EXPECT_EQ(1502, middle(SERVO_FLAPPERON_1));
    continuousStep(FD_ROLL, -20);
    EXPECT_EQ(1500, middle(SERVO_FLAPPERON_1));
}

TEST_F(ServoAutotrimTest, ContinuousKeepsItermWhenNoMiddleMoves)
{
    addRule(SPOILER, INPUT_STABILIZED_ROLL_PLUS, 100);
    addRule(SERVO_ELEVATOR, INPUT_STABILIZED_PITCH, 100);
    servoParamsMutable(SERVO_ELEVATOR)->middle = SERVO_AUTOTRIM_CENTER_MAX;
    arm();

    continuousStep(FD_ROLL, 20);
    EXPECT_FLOAT_EQ(20, axisIterm[FD_ROLL]);

    continuousStep(FD_PITCH, 20);
    EXPECT_FLOAT_EQ(20, axisIterm[FD_PITCH]);
}

TEST_F(ServoAutotrimTest, ContinuousLeavesMiddlesOutsideTheTrimRangeAlone)
{
    addDifferentialAilerons(100, 60);
    servoParamsMutable(SERVO_FLAPPERON_1)->middle = 1750;
    arm();

    continuousStep(FD_ROLL, 20);

    EXPECT_EQ(1750, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(1504, middle(SERVO_FLAPPERON_2));
}

// The midpoints have to take over what the I-term did: both ailerons together give the same roll output
TEST_F(ServoAutotrimTest, ContinuousStepReplacesTheRemovedIterm)
{
    addDifferentialAilerons(-100, -60);
    arm();

    for (int sign = -1; sign <= 1; sign += 2) {
        axisPID[FD_ROLL] = sign * 100;
        servoMixer(0.01f);
        const int before = servo[SERVO_FLAPPERON_1] + servo[SERVO_FLAPPERON_2];

        continuousStep(FD_ROLL, sign * 100);
        axisPID[FD_ROLL] = axisIterm[FD_ROLL];
        servoMixer(0.01f);

        EXPECT_EQ(before, servo[SERVO_FLAPPERON_1] + servo[SERVO_FLAPPERON_2]);
    }
}

// ---- Autotrim mode (BOXAUTOTRIM)

TEST_F(ServoAutotrimTest, ModeTakesServoPositionsWithDifferential)
{
    addDifferentialAilerons();
    addRule(SERVO_ELEVATOR, INPUT_STABILIZED_PITCH, 100);
    addRule(SPOILER, INPUT_STABILIZED_ROLL_PLUS, 100);
    arm();
    axisPID[FD_ROLL] = 40;
    axisPID[FD_PITCH] = -30;
    axisIterm[FD_ROLL] = 40;
    isAutotrimSwitchOn = true;

    modeRun(2100);

    EXPECT_EQ(1540, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(1520, middle(SERVO_FLAPPERON_2));
    EXPECT_EQ(1470, middle(SERVO_ELEVATOR));
    EXPECT_EQ(1500, middle(SPOILER));
    EXPECT_FLOAT_EQ(0, axisIterm[FD_ROLL]);
    EXPECT_EQ(0, saveCount);

    disarm();
    modeRun(20);
    EXPECT_EQ(1, saveCount);
}

TEST_F(ServoAutotrimTest, ModeTrimsPlainElevonsAndRudderDifferential)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 50);
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_PITCH, 50);
    addRule(SERVO_RUDDER, INPUT_STABILIZED_YAW_PLUS, 100);
    addRule(SERVO_RUDDER, INPUT_STABILIZED_YAW_MINUS, 50);
    arm();
    axisPID[FD_ROLL] = 40;
    axisPID[FD_PITCH] = 20;
    axisPID[FD_YAW] = -40;
    isAutotrimSwitchOn = true;

    modeRun(2100);

    EXPECT_EQ(1530, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(1480, middle(SERVO_RUDDER));
}

TEST_F(ServoAutotrimTest, ModeRestoresAfterRulesChanged)
{
    conditionValue = true;
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL_PLUS, 100, 0);
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL_MINUS, 50, 0);
    addRule(SERVO_FLAPPERON_2, INPUT_STABILIZED_ROLL, 100, 0);
    servoParamsMutable(SERVO_FLAPPERON_2)->middle = 1480;
    arm();
    axisPID[FD_ROLL] = 40;
    isAutotrimSwitchOn = true;
    modeRun(2100);
    EXPECT_EQ(1540, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(1520, middle(SERVO_FLAPPERON_2));

    conditionValue = false;
    isAutotrimSwitchOn = false;
    modeRun(10);
    EXPECT_EQ(1500, middle(SERVO_FLAPPERON_1));
    EXPECT_EQ(1480, middle(SERVO_FLAPPERON_2));
    EXPECT_EQ(0, saveCount);
}

// ---- Endpoints move together with the midpoint

TEST_F(ServoAutotrimTest, ContinuousKeepsTheThrows)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SPOILER, INPUT_STABILIZED_ROLL_PLUS, 100);
    setServo(SERVO_FLAPPERON_1, 1100, 1450, 1900);
    arm();

    for (int i = 0; i < 8; i++) {
        continuousStep(FD_ROLL, 20);
    }
    expectServo(SERVO_FLAPPERON_1, 1140, 1490, 1940);
    expectServo(SPOILER, 1000, 1500, 2000);

    // Same throws in flight and after a reboot, 600 is more than the full command
    EXPECT_EQ(1940, rollOutput(SERVO_FLAPPERON_1, 600));
    EXPECT_EQ(1140, rollOutput(SERVO_FLAPPERON_1, -600));
    EXPECT_EQ(1715, rollOutput(SERVO_FLAPPERON_1, 250));
    servosInit();
    EXPECT_EQ(1940, rollOutput(SERVO_FLAPPERON_1, 600));
    EXPECT_EQ(1140, rollOutput(SERVO_FLAPPERON_1, -600));
    EXPECT_EQ(1715, rollOutput(SERVO_FLAPPERON_1, 250));
}

TEST_F(ServoAutotrimTest, ContinuousAddsNoErrorOverManyFlights)
{
    addDifferentialAilerons(100, 60);
    setServo(SERVO_FLAPPERON_1, 1100, 1450, 1900);

    for (int flight = 0; flight < 50; flight++) {
        arm();
        continuousStep(FD_ROLL, 20);
        continuousStep(FD_ROLL, 20);
        expectServo(SERVO_FLAPPERON_1, 1108, 1458, 1908);
        disarm();
        processServoAutotrim(0.001f);
        servosInit();

        arm();
        continuousStep(FD_ROLL, -20);
        continuousStep(FD_ROLL, -20);
        expectServo(SERVO_FLAPPERON_1, 1100, 1450, 1900);
        disarm();
        processServoAutotrim(0.001f);
        servosInit();
    }
}

TEST_F(ServoAutotrimTest, ContinuousStopsWhenAnEndpointReachesTheOutputRange)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_ELEVATOR, INPUT_STABILIZED_PITCH, 100);
    setServo(SERVO_FLAPPERON_1, 1000, 1500, 2493);
    setServo(SERVO_ELEVATOR, 507, 1500, 2000);
    arm();

    continuousStep(FD_ROLL, 20);
    expectServo(SERVO_FLAPPERON_1, 1005, 1505, 2498);
    continuousStep(FD_ROLL, 20);
    expectServo(SERVO_FLAPPERON_1, 1007, 1507, 2500);
    EXPECT_FLOAT_EQ(15, axisIterm[FD_ROLL]);

    // Nothing left to move, so the I-term has to keep the plane level
    continuousStep(FD_ROLL, 20);
    expectServo(SERVO_FLAPPERON_1, 1007, 1507, 2500);
    EXPECT_FLOAT_EQ(20, axisIterm[FD_ROLL]);

    continuousStep(FD_ROLL, -20);
    expectServo(SERVO_FLAPPERON_1, 1002, 1502, 2495);

    continuousStep(FD_PITCH, -20);
    continuousStep(FD_PITCH, -20);
    continuousStep(FD_PITCH, -20);
    expectServo(SERVO_ELEVATOR, 500, 1493, 1993);
}

TEST_F(ServoAutotrimTest, ContinuousDoesNotPullForeignEndpointsIntoTheOutputRange)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_2, INPUT_STABILIZED_ROLL, 100);
    setServo(SERVO_FLAPPERON_1, 1000, 1500, 2600);
    setServo(SERVO_FLAPPERON_2, 400, 1500, 2000);
    arm();

    continuousStep(FD_ROLL, 20);
    expectServo(SERVO_FLAPPERON_1, 1000, 1500, 2600);
    expectServo(SERVO_FLAPPERON_2, 405, 1505, 2005);

    continuousStep(FD_ROLL, -20);
    expectServo(SERVO_FLAPPERON_1, 995, 1495, 2595);
    expectServo(SERVO_FLAPPERON_2, 405, 1505, 2005);
}

TEST_F(ServoAutotrimTest, ContinuousGoesOnFromNewServoSettings)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    arm();
    continuousStep(FD_ROLL, 20);

    setServo(SERVO_FLAPPERON_1, 1200, 1600, 1700);
    continuousStep(FD_ROLL, 20);

    expectServo(SERVO_FLAPPERON_1, 1205, 1605, 1705);
}

TEST_F(ServoAutotrimTest, ModeKeepsTheThrowsAndRestoresExactly)
{
    addDifferentialAilerons();
    addRule(SPOILER, INPUT_STABILIZED_ROLL_PLUS, 100);
    setServo(SERVO_FLAPPERON_1, 1100, 1450, 1950);
    arm();

    for (int i = 0; i < 20; i++) {
        axisPID[FD_ROLL] = 40;
        axisIterm[FD_ROLL] = 40;
        isAutotrimSwitchOn = true;
        modeRun(2100);
        expectServo(SERVO_FLAPPERON_1, 1140, 1490, 1990);
        expectServo(SERVO_FLAPPERON_2, 1020, 1520, 2020);
        expectServo(SPOILER, 1000, 1500, 2000);
        EXPECT_EQ(1990, rollOutput(SERVO_FLAPPERON_1, 600));
        EXPECT_EQ(1140, rollOutput(SERVO_FLAPPERON_1, -1200));

        isAutotrimSwitchOn = false;
        modeRun(10);
        expectServo(SERVO_FLAPPERON_1, 1100, 1450, 1950);
        expectServo(SERVO_FLAPPERON_2, 1000, 1500, 2000);
    }
    EXPECT_EQ(0, saveCount);
}

TEST_F(ServoAutotrimTest, ModeKeepsTheTrimAfterDisarm)
{
    addDifferentialAilerons();
    arm();
    axisPID[FD_ROLL] = 40;
    isAutotrimSwitchOn = true;
    modeRun(2100);
    disarm();
    modeRun(20);
    isAutotrimSwitchOn = false;
    modeRun(20);

    EXPECT_EQ(1, saveCount);
    expectServo(SERVO_FLAPPERON_1, 1040, 1540, 2040);
    servosInit();
    EXPECT_EQ(2040, rollOutput(SERVO_FLAPPERON_1, 600));
    EXPECT_EQ(1040, rollOutput(SERVO_FLAPPERON_1, -1200));
}

// A partial shift together with the I-term reset would make the surfaces jump
TEST_F(ServoAutotrimTest, ModeDoesNotTrimWhenAnEndpointHasNoRoom)
{
    addDifferentialAilerons();
    setServo(SERVO_FLAPPERON_2, 1000, 1500, 2490);
    arm();
    axisPID[FD_ROLL] = 40;
    axisIterm[FD_ROLL] = 40;
    isAutotrimSwitchOn = true;

    modeRun(2100);
    expectServo(SERVO_FLAPPERON_1, 1000, 1500, 2000);
    expectServo(SERVO_FLAPPERON_2, 1000, 1500, 2490);
    EXPECT_FLOAT_EQ(40, axisIterm[FD_ROLL]);

    disarm();
    modeRun(20);
    EXPECT_EQ(0, saveCount);
}

// Endpoints move with the midpoint, over several flights they must not run away
TEST_F(ServoAutotrimTest, ModeStopsAtTheLimitOfTheMidpoint)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_ELEVATOR, INPUT_STABILIZED_PITCH, 100);
    axisPID[FD_PITCH] = -20;
    for (int roll = -80; roll <= 80; roll += 160) {
        axisPID[FD_ROLL] = roll;
        setServo(SERVO_FLAPPERON_1, 1000, 1500, 2000);
        setServo(SERVO_ELEVATOR, 1000, 1500, 2000);
        saveCount = 0;
        for (int flight = 1; flight <= 6; flight++) {
            axisIterm[FD_ROLL] = roll;
            arm();
            isAutotrimSwitchOn = true;
            modeRun(2100);
            disarm();
            modeRun(20);
            isAutotrimSwitchOn = false;
            modeRun(20);

            const int trims = MIN(flight, 2);   // The third one would end at 1260 or 1740
            expectServo(SERVO_FLAPPERON_1, 1000 + roll * trims, 1500 + roll * trims, 2000 + roll * trims);
            expectServo(SERVO_ELEVATOR, 1000 - 20 * trims, 1500 - 20 * trims, 2000 - 20 * trims);
            EXPECT_FLOAT_EQ(flight > 2 ? roll : 0, axisIterm[FD_ROLL]);
            EXPECT_EQ(trims, saveCount);
        }
    }
}

// A servo that is not trimmed may have its midpoint anywhere
TEST_F(ServoAutotrimTest, ModeIgnoresTheMidpointOfOtherServos)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    setServo(SPOILER, 1000, 1050, 2000);
    arm();
    axisPID[FD_ROLL] = 40;
    isAutotrimSwitchOn = true;
    modeRun(2100);
    expectServo(SERVO_FLAPPERON_1, 1040, 1540, 2040);
    expectServo(SPOILER, 1000, 1050, 2000);
}

// MSP accepts endpoints outside of the output range
TEST_F(ServoAutotrimTest, ModeRestoresServosWithForeignEndpoints)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_2, INPUT_STABILIZED_ROLL, 100);
    setServo(SERVO_FLAPPERON_2, 1000, 1500, 2600);
    arm();
    axisPID[FD_ROLL] = -40;
    isAutotrimSwitchOn = true;
    modeRun(2100);
    expectServo(SERVO_FLAPPERON_2, 960, 1460, 2560);
    isAutotrimSwitchOn = false;
    modeRun(10);
    expectServo(SERVO_FLAPPERON_1, 1000, 1500, 2000);
    expectServo(SERVO_FLAPPERON_2, 1000, 1500, 2600);
}

TEST_F(ServoAutotrimTest, ModeAddsTheTrimToAMidpointSetWhileCollecting)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    arm();
    axisPID[FD_ROLL] = 40;
    isAutotrimSwitchOn = true;
    modeRun(1000);
    setServo(SERVO_FLAPPERON_1, 1100, 1600, 2100);
    modeRun(1100);
    expectServo(SERVO_FLAPPERON_1, 1140, 1640, 2140);
}

TEST_F(ServoAutotrimTest, ModeRestoreRespectsNewServoSettings)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_2, INPUT_STABILIZED_ROLL, 100);
    addRule(SPOILER, INPUT_STABILIZED_ROLL_PLUS, 100);
    arm();
    axisPID[FD_ROLL] = 40;
    isAutotrimSwitchOn = true;
    modeRun(2100);

    setServo(SERVO_FLAPPERON_1, 1040, 1540, 1900);  // Only the endpoint changed, the trim is still in there
    setServo(SERVO_FLAPPERON_2, 1000, 1500, 2000);  // New midpoint
    setServo(SPOILER, 1200, 1400, 1800);
    isAutotrimSwitchOn = false;
    modeRun(10);

    expectServo(SERVO_FLAPPERON_1, 1000, 1500, 1860);
    expectServo(SERVO_FLAPPERON_2, 1000, 1500, 2000);
    expectServo(SPOILER, 1200, 1400, 1800);
}

// ---- Servos parked at an endpoint by a fixed value, e.g. tilt servos in the airplane profile

TEST_F(ServoAutotrimTest, ContinuousKeepsParkedServos)
{
    addRule(SERVO_ELEVATOR, INPUT_STABILIZED_PITCH, 100);
    for (int i = 0; i < 4; i++) {
        // Both ends, 50 % and 100 % weight
        addRule(SPOILER + i, INPUT_MAX, i % 2 ? 100 : -100);
        addRule(SPOILER + i, INPUT_STABILIZED_PITCH, i < 2 ? 50 : 100);
        setServo(SPOILER + i, 1100, 1450, 1900);
    }
    arm();

    for (int sign = -1; sign <= 1; sign += 2) {
        for (int i = 0; i < 6; i++) {
            continuousStep(FD_PITCH, sign * 20);
        }
        expectServo(SERVO_ELEVATOR, sign < 0 ? 970 : 1000, sign < 0 ? 1470 : 1500, sign < 0 ? 1970 : 2000);
        servoMixer(0.01f);
        for (int i = 0; i < 4; i++) {
            expectServo(SPOILER + i, 1100, 1450, 1900);
            EXPECT_EQ(i % 2 ? 1900 : 1100, servo[SPOILER + i]);
        }
    }
}

TEST_F(ServoAutotrimTest, ModeKeepsParkedServosAndTrimsTheOthers)
{
    addRule(SERVO_ELEVATOR, INPUT_STABILIZED_PITCH, 100);
    for (int i = 0; i < 4; i++) {
        addRule(SPOILER + i, INPUT_MAX, i % 2 ? 100 : -100);
        addRule(SPOILER + i, INPUT_STABILIZED_PITCH, i < 2 ? 50 : 100);
    }
    arm();
    axisPID[FD_PITCH] = 40;
    isAutotrimSwitchOn = true;

    modeRun(2100);

    expectServo(SERVO_ELEVATOR, 1040, 1540, 2040);
    axisPID[FD_PITCH] = 0;
    servoMixer(0.01f);
    for (int i = 0; i < 4; i++) {
        expectServo(SPOILER + i, 1000, 1500, 2000);
        EXPECT_EQ(i % 2 ? 2000 : 1000, servo[SPOILER + i]);
    }
}

// The sum of all fixed values and the servo rate decide, one percent less is not the endpoint
TEST_F(ServoAutotrimTest, ParkedServoIsFoundBySumAndServoRate)
{
    for (int i = 0; i < 4; i++) {
        addRule(SPOILER + i, INPUT_STABILIZED_PITCH, 100);
    }
    addRule(SPOILER, INPUT_MAX, 60);
    addRule(SPOILER, INPUT_MAX, 40);
    addRule(SPOILER + 1, INPUT_MAX, 99);
    addRule(SPOILER + 2, INPUT_MAX, -80);
    servoParamsMutable(SPOILER + 2)->rate = -125;
    addRule(SPOILER + 3, INPUT_MAX, 100);
    addRule(SPOILER + 3, INPUT_MAX, -90);
    arm();

    continuousStep(FD_PITCH, 20);

    EXPECT_EQ(1500, middle(SPOILER));
    EXPECT_EQ(1505, middle(SPOILER + 1));
    EXPECT_EQ(1500, middle(SPOILER + 2));
    EXPECT_EQ(1505, middle(SPOILER + 3));
}

// Butterfly drives the ailerons up to the endpoint, they still are trim surfaces
TEST_F(ServoAutotrimTest, ConditionalFixedValueDoesNotPark)
{
    addDifferentialAilerons(100, 60);
    addRule(SERVO_FLAPPERON_1, INPUT_MAX, 100, 0);
    addRule(SERVO_FLAPPERON_2, INPUT_MAX, -20, 0);
    arm();

    continuousStep(FD_ROLL, 20);
    expectServo(SERVO_FLAPPERON_1, 1004, 1504, 2004);
    expectServo(SERVO_FLAPPERON_2, 1004, 1504, 2004);

    conditionValue = true;
    continuousStep(FD_ROLL, 20);
    expectServo(SERVO_FLAPPERON_1, 1008, 1508, 2008);
    expectServo(SERVO_FLAPPERON_2, 1008, 1508, 2008);
}

TEST_F(ServoAutotrimTest, SmallReflexDoesNotPark)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 50);
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_PITCH, 100);
    addRule(SERVO_FLAPPERON_1, INPUT_MAX, 10);
    arm();

    continuousStep(FD_PITCH, 20);

    expectServo(SERVO_FLAPPERON_1, 1005, 1505, 2005);
}

// ---- Deflections that do not come from the trim (Autotrim mode)

class ServoAutotrimDeflectionTest : public ServoAutotrimTest {
protected:
    // Needs a trim of 40 on roll. All trims have to end up at the given midpoint, without any movement of the servo.
    void expectTrim(int expectedMiddle)
    {
        const int throwMax = servoParams(SERVO_FLAPPERON_1)->max - 1500;
        const int throwMin = 1500 - servoParams(SERVO_FLAPPERON_1)->min;
        arm();
        servoMixer(0.01f);
        const int before = rollOutput(SERVO_FLAPPERON_1, 40);
        isAutotrimSwitchOn = true;
        modeRun(2100);
        expectServo(SERVO_FLAPPERON_1, expectedMiddle - throwMin, expectedMiddle, expectedMiddle + throwMax);
        EXPECT_EQ(before, rollOutput(SERVO_FLAPPERON_1, 0));
    }
};

TEST_F(ServoAutotrimDeflectionTest, CamberDefaultEndpoints)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_1, INPUT_MAX, 50, 0);
    conditionValue = true;
    expectTrim(1540);
}

TEST_F(ServoAutotrimDeflectionTest, CamberNarrowEndpoints)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_1, INPUT_MAX, 50, 0);
    setServo(SERVO_FLAPPERON_1, 1300, 1500, 1700);
    conditionValue = true;
    expectTrim(1516);
}

// With camber down the trim works on the other scaling factor: 40 * 250 / 500
TEST_F(ServoAutotrimDeflectionTest, CamberUnevenEndpointsAndReversedServo)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, -100);
    addRule(SERVO_FLAPPERON_1, INPUT_MAX, 50, 0);
    servoParamsMutable(SERVO_FLAPPERON_1)->rate = -100;
    setServo(SERVO_FLAPPERON_1, 1250, 1500, 2000);
    conditionValue = true;
    expectTrim(1520);
}

TEST_F(ServoAutotrimDeflectionTest, FlaperonOffset)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_1, INPUT_FEATURE_FLAPS, 100);
    servoConfigMutable()->flaperon_throw_offset = 200;
    flightModeFlags = FLAPERON;
    expectTrim(1540);
}

TEST_F(ServoAutotrimDeflectionTest, RcChannel)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_1, INPUT_RC_CH7, 50);
    rcChannel = 1100;
    expectTrim(1540);
}

TEST_F(ServoAutotrimDeflectionTest, GlobalVariable)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_1, INPUT_GVAR_0, 30);
    gvarValue = 500;
    expectTrim(1540);
}

// The rule is still on its way back when the trim starts
TEST_F(ServoAutotrimDeflectionTest, SlowRule)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_1, INPUT_MAX, 50, 0);
    customServoMixersMutable(1)->speed = 10;
    loadCustomServoMixer();
    conditionValue = true;
    for (int i = 0; i < 500; i++) {
        servoMixer(0.01f);
    }
    conditionValue = false;
    arm();
    axisPID[FD_ROLL] = 40;
    isAutotrimSwitchOn = true;
    modeRun(2100);
    expectServo(SERVO_FLAPPERON_1, 1040, 1540, 2040);
}

TEST_F(ServoAutotrimDeflectionTest, ConditionSwitchesWhileCollecting)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_1, INPUT_MAX, 50, 0);
    arm();
    axisPID[FD_ROLL] = 40;
    isAutotrimSwitchOn = true;
    modeRun(1000);
    conditionValue = true;
    modeRun(1100);
    expectServo(SERVO_FLAPPERON_1, 1040, 1540, 2040);
}

// At the endpoint a part of the trim is hidden, so nothing is trimmed and the I-term stays
TEST_F(ServoAutotrimDeflectionTest, NoTrimAtTheEndpoint)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_1, INPUT_MAX, 95, 0);
    addRule(SERVO_ELEVATOR, INPUT_STABILIZED_PITCH, 100);
    arm();
    axisIterm[FD_ROLL] = 40;

    for (int fixed = -110; fixed <= 110; fixed += 5) {
        customServoMixersMutable(1)->rate = fixed ? fixed : 1;
        loadCustomServoMixer();
        for (int roll = -40; roll <= 40; roll += 80) {
            axisIterm[FD_ROLL] = roll;
            axisPID[FD_ROLL] = roll;
            axisPID[FD_PITCH] = 30;
            conditionValue = true;
            isAutotrimSwitchOn = true;
            modeRun(1000);
            conditionValue = false;     // One part of the time is enough
            modeRun(1100);

            const bool isHidden = ABS(fixed) >= 100 || ABS(fixed * 5 + roll) >= 500;
            EXPECT_EQ(isHidden ? 1500 : 1500 + roll, middle(SERVO_FLAPPERON_1)) << fixed;
            EXPECT_EQ(isHidden ? 1500 : 1530, middle(SERVO_ELEVATOR)) << fixed;
            EXPECT_FLOAT_EQ(isHidden ? roll : 0, axisIterm[FD_ROLL]) << fixed;
            isAutotrimSwitchOn = false;
            modeRun(10);
        }
    }
}

// Flaps alone at the endpoint are no trim surface and do not block the others
TEST_F(ServoAutotrimDeflectionTest, FlapAtTheEndpointDoesNotBlockTheTrim)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SPOILER, INPUT_MAX, 100, 0);
    conditionValue = true;
    expectTrim(1540);
}

// Without other inputs the endpoint is just the limit of the trim, as it always was
TEST_F(ServoAutotrimDeflectionTest, PlainTrimAtTheEndpoint)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    setServo(SERVO_FLAPPERON_1, 1300, 1500, 1700);
    arm();
    axisPID[FD_ROLL] = 600;
    isAutotrimSwitchOn = true;
    modeRun(2100);
    expectServo(SERVO_FLAPPERON_1, 1500, 1700, 1900);
}

// Stick trim in MANUAL
TEST_F(ServoAutotrimDeflectionTest, ManualStickTrimWithCamber)
{
    addRule(SERVO_FLAPPERON_1, INPUT_STABILIZED_ROLL, 100);
    addRule(SERVO_FLAPPERON_1, INPUT_MAX, 20, 0);
    flightModeFlags = MANUAL_MODE;
    conditionValue = true;
    rcCommand[FD_ROLL] = -150;
    arm();
    isAutotrimSwitchOn = true;
    modeRun(2100);
    expectServo(SERVO_FLAPPERON_1, 850, 1350, 1850);
    rcCommand[FD_ROLL] = 0;
}

}
