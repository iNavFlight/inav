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
    int16_t rxGetChannelValue(unsigned) { return PWM_RANGE_MIDDLE; }
    int16_t getRcCommandOverride(int16_t command[], uint8_t axis) { return command[axis]; }
    int32_t gvGet(uint8_t) { return 0; }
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
        servoConfigMutable()->servo_autotrim_rotation_limit = 10;

        for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
            servoParamsMutable(i)->min = 1000;
            servoParamsMutable(i)->max = 2000;
            servoParamsMutable(i)->middle = 1500;
            servoParamsMutable(i)->rate = 100;
            servoComputeScalingFactors(i);
        }
        ruleCount = 0;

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

}
