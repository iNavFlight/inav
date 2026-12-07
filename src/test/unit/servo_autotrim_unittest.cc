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
 * Runs the real flight/servos.c, only its surroundings are stand-ins.
 */

#include <cstdint>
#include <cstring>

extern "C" {
    #include "platform.h"

    #include "common/axis.h"
    #include "common/maths.h"

    #include "fc/cli.h"
    #include "fc/config.h"
    #include "fc/fc_core.h"
    #include "fc/rc_controls.h"
    #include "fc/rc_modes.h"
    #include "fc/runtime_config.h"

    #include "build/debug.h"

    #include "drivers/gimbal_common.h"
    #include "drivers/headtracker_common.h"
    #include "drivers/io_port_expander.h"
    #include "drivers/light_ws2811strip.h"
    #include "drivers/vtx_common.h"

    #include "flight/failsafe.h"
    #include "flight/imu.h"
    #include "flight/mixer.h"
    #include "flight/mixer_profile.h"
    #include "flight/pid.h"
    #include "flight/servos.h"
    #include "flight/wind_estimator.h"

    #include "io/gps.h"
    #include "io/osd_common.h"
    #include "io/vtx.h"

    #include "navigation/navigation.h"
    // navigation_private.h is not valid C++ (_Static_assert); its symbols get stand-ins below.

    #include "programming/global_variables.h"
    #include "programming/logic_condition.h"
    #include "programming/pid.h"

    #include "rx/rx.h"
    #include "rx/msp_override.h"

    #include "sensors/battery.h"
    #include "sensors/diagnostics.h"
    #include "sensors/pitotmeter.h"
    #include "sensors/rangefinder.h"

    int16_t rcCommand[4];
    uint32_t armingFlags;
    uint32_t flightModeFlags;
    uint32_t stateFlags;
    int16_t axisPID[3];
    attitudeEulerAngles_t attitude;
    mixerConfig_t currentMixerConfig;
    bool isMixerTransitionMixing;
    int mixerThrottleCommand;

    systemConfig_t systemConfig_System;
    mixerProfile_t mixerProfiles_SystemArray[MAX_MIXER_PROFILE_COUNT];

    // ---- Inputs of the autotrim, set by the tests
    static bool continuousTrim;
    static bool autotrimSwitch;
    static bool sticksDeflected;
    static bool gpsHeadingValid;
    static timeMs_t now;
    static float axisIterm[3];
    static int saveCount;
    static int itermResetCount;

    bool feature(uint32_t mask) { return continuousTrim && mask == FEATURE_FW_AUTOTRIM; }

    bool IS_RC_MODE_ACTIVE(boxId_e boxId)
    {
        (void)boxId;
        return false;
    }

    int16_t g_rxChannelValues[MAX_SUPPORTED_RC_CHANNEL_COUNT];

    void resetRxChannelValues(void)
    {
        for (unsigned i = 0; i < MAX_SUPPORTED_RC_CHANNEL_COUNT; i++) {
            g_rxChannelValues[i] = PWM_RANGE_MIDDLE;
        }
    }

    int16_t rxGetChannelValue(unsigned channelNumber)
    {
        if (channelNumber < MAX_SUPPORTED_RC_CHANNEL_COUNT) {
            return g_rxChannelValues[channelNumber];
        }
        return PWM_RANGE_MIDDLE;
    }

    uint32_t getLooptime(void)
    {
        return 4000; // 250Hz, arbitrary - servo_lowpass_freq is left at 0 so this is unused
    }

    fpVector3_t imuMeasuredRotationBF;
    int32_t debug[DEBUG32_VALUE_COUNT];
    uint8_t debugMode;
    int32_t axisPID_I[3];

    bool isFwAutoModeActive(boxId_e mode) { return autotrimSwitch && mode == BOXAUTOTRIM; }
    timeMs_t millis(void) { return now; }
    void pidResetErrorAccumulators(void) { memset(axisIterm, 0, sizeof(axisIterm)); itermResetCount++; }
    void pidReduceErrorAccumulators(int8_t delta, uint8_t axis) { axisIterm[axis] -= delta; }
    float getAxisIterm(uint8_t axis) { return axisIterm[axis]; }
    float getTotalRateTarget(void) { return 0.0f; }
    float getFixedWingLevelTrim(void) { return 0.0f; }
    bool areSticksDeflected(void) { return sticksDeflected; }
    void saveConfigAndNotify(void) { saveCount++; }
    bool isGPSHeadingValid(void) { return gpsHeadingValid; }

    pidProfile_t pidProfile_Instance;
    pidProfile_t *pidProfile_ProfileCurrent = &pidProfile_Instance;
    navConfig_t navConfig_System;
    gpsSolutionData_t gpsSol;
    navSystemStatus_t NAV_Status;
    int currentMixerProfileIndex;
    bool cliMode;

    uint32_t GPS_distanceToHome;

    uint8_t posControl[4096];

    typedef uint32_t stubNavigationFSMStateFlags_t;

    static int32_t gvar[8];
    void gvSet(uint8_t index, int32_t value) { gvar[index] = value; }
    int32_t gvGet(uint8_t index) { return gvar[index]; }
    void updateHeadingHoldTarget(int16_t heading) { (void)heading; }
    uint8_t getConfigProfile(void) { return 0; }
    bool setConfigProfile(uint8_t profileIndex) { (void)profileIndex; return false; }
    void pidInit(void) {}
    bool pidInitFilters(void) { return false; }
    void schedulePidGainsUpdate(void) {}
    void navigationUsePIDs(void) {}
    void ledPinStartPWM(uint16_t value) { (void)value; }
    void ledPinStopPWM(void) {}
    stubNavigationFSMStateFlags_t navGetCurrentStateFlags(void) { return 0; }
    bool geoConvertGeodeticToLocal(fpVector3_t *pos, const gpsOrigin_t *origin, const gpsLocation_t *llh, geoAltitudeConversionMode_e altConv)
    {
        (void)pos; (void)origin; (void)llh; (void)altConv;
        return false;
    }
    uint32_t calculateDistanceToDestination(const fpVector3_t *destinationPos) { (void)destinationPos; return 0; }
    float getFlightTime(void) { return 0.0f; }
    uint32_t getTotalTravelDistance(void) { return 0; }
    uint16_t getRSSI(void) { return 0; }
    uint16_t getBatteryVoltage(void) { return 0; }
    uint16_t getBatteryAverageCellVoltage(void) { return 0; }
    uint8_t getBatteryCellCount(void) { return 0; }
    int16_t getAmperage(void) { return 0; }
    int32_t getMAhDrawn(void) { return 0; }
    hardwareSensorStatus_e getHwGPSStatus(void) { return HW_SENSOR_NONE; }
    int16_t osdGet3DSpeed(void) { return 0; }
    float getEstimatedActualPosition(int axis) { (void)axis; return 0.0f; }
    float getEstimatedActualVelocity(int axis) { (void)axis; return 0.0f; }
    uint8_t getConfigBatteryProfile(void) { return 0; }
    uint16_t getFlownLoiterRadius(void) { return 0; }
    bool isEstimatedAglTrusted(void) { return false; }
    float getEstimatedAglPosition(void) { return 0.0f; }
    int32_t rangefinderGetLatestRawAltitude(void) { return 0; }
    int32_t programmingPidGetOutput(uint8_t i) { (void)i; return 0; }
    failsafePhase_e failsafePhase(void) { return FAILSAFE_IDLE; }

    int16_t mixerATGetTransitionServoInput(void) { return 0; }

    headTrackerDevice_t *headTrackerCommonDevice(void) { return NULL; }
    bool headTrackerCommonIsValid(const headTrackerDevice_t *headtrackerDevice) { (void)headtrackerDevice; return false; }
    int headTrackerCommonGetPanPWM(const headTrackerDevice_t *headTrackerDevice) { (void)headTrackerDevice; return PWM_RANGE_MIDDLE; }
    int headTrackerCommonGetTiltPWM(const headTrackerDevice_t *headTrackerDevice) { (void)headTrackerDevice; return PWM_RANGE_MIDDLE; }
    int headTrackerCommonGetRollPWM(const headTrackerDevice_t *headTrackerDevice) { (void)headTrackerDevice; return PWM_RANGE_MIDDLE; }

    simulatorData_t simulatorData;

    vtxSettingsConfig_t vtxSettingsConfig_System;

    vtxDevice_t *vtxCommonDevice(void) { return NULL; }
    bool vtxCommonGetDeviceCapability(vtxDevice_t *vtxDevice, vtxDeviceCapability_t *pDeviceCapability)
    {
        (void)vtxDevice; (void)pDeviceCapability;
        return false;
    }
    void vtxCommonSetPowerByIndex(vtxDevice_t *vtxDevice, uint8_t index) { (void)vtxDevice; (void)index; }
    void vtxCommonSetBandAndChannel(vtxDevice_t *vtxDevice, uint8_t band, uint8_t channel) { (void)vtxDevice; (void)band; (void)channel; }

    void setGimbalSensitivity(int16_t sensitivity) { (void)sensitivity; }
    void ioPortExpanderSet(uint8_t pin, uint8_t value) { (void)pin; (void)value; }
    void ioPortExpanderSync(void) {}

    bool navigationSetAltitudeTargetWithDatum(geoAltitudeDatumFlag_e datumFlag, int32_t targetAltitudeCm)
    {
        (void)datumFlag; (void)targetAltitudeCm;
        return false;
    }
    bool activateRTHMode(void) { return false; }
    bool activateForcedLanding(void) { return false; }
    bool navGetMissionWaypointByRelativeIndex(int16_t relativeIndex, navWaypoint_t *wpData) { (void)relativeIndex; (void)wpData; return false; }
    geoAltitudeConversionMode_e waypointMissionAltConvMode(geoAltitudeDatumFlag_e datumFlag) { (void)datumFlag; return GEO_ALT_ABSOLUTE; }
    bool navigationIsExecutingAnEmergencyLanding(void) { return false; }

    float getAirspeedEstimate(void) { return 0.0f; }
    bool isEstimatedWindSpeedValid(void) { return false; }
    float getEstimatedHorizontalWindSpeed(uint16_t *angle) { (void)angle; return 0.0f; }

    rxLinkStatistics_t rxLinkStatistics;

    bool mspOverrideFlightAxisAngleActive(uint8_t axis, int *target) { (void)axis; (void)target; return false; }
    bool mspOverrideFlightAxisRateActive(uint8_t axis, int *target) { (void)axis; (void)target; return false; }
}

#include "unittest_macros.h"
#include "gtest/gtest.h"

namespace {

constexpr int ELEVATOR = 2;
constexpr int AILERON_RIGHT = 3;
constexpr int AILERON_LEFT = 4;
constexpr int RUDDER = 5;
constexpr int SPOILER = 6;

class ServoAutotrimTest : public ::testing::Test {
protected:
    int ruleCount;

    void SetUp() override
    {
        memset(&systemConfig_System, 0, sizeof(systemConfig_System));
        memset(mixerProfiles_SystemArray, 0, sizeof(mixerProfiles_SystemArray));
        memset(axisPID, 0, sizeof(axisPID));
        memset(axisIterm, 0, sizeof(axisIterm));
        memset(gvar, 0, sizeof(gvar));
        memset(&attitude, 0, sizeof(attitude));
        memset(&imuMeasuredRotationBF, 0, sizeof(imuMeasuredRotationBF));
        memset(&currentMixerConfig, 0, sizeof(currentMixerConfig));
        logicConditionsGlobalFlags = 0;
        resetRxChannelValues();
        armingFlags = 0;
        flightModeFlags = 0;
        stateFlags = AIRPLANE;
        sticksDeflected = false;
        gpsHeadingValid = true;
        currentMixerProfileIndex = 0;
        servoConfigMutable()->servo_autotrim_rotation_limit = 10;

        for (int i = 0; i < MAX_SUPPORTED_SERVOS; i++) {
            servoParamsMutable(i)->min = 1000;
            servoParamsMutable(i)->max = 2000;
            servoParamsMutable(i)->middle = 1500;
            servoParamsMutable(i)->rate = 100;
            servoComputeScalingFactors(i);
        }
        ruleCount = 0;

        // Both trim functions keep static state: a disarmed pass with the switch off returns them to idle
        autotrimSwitch = false;
        continuousTrim = false;
        processServoAutotrim(0.001f);
        continuousTrim = true;
        processServoAutotrim(0.001f);
        saveCount = 0;
        itermResetCount = 0;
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
        addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL_PLUS, up);
        addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL_MINUS, down);
        addRule(AILERON_LEFT, INPUT_STABILIZED_ROLL_PLUS, down);
        addRule(AILERON_LEFT, INPUT_STABILIZED_ROLL_MINUS, up);
    }

    // A disabled logic condition is false
    void setCondition(int index, bool value)
    {
        logicCondition_t *condition = logicConditionsMutable(index);
        memset(condition, 0, sizeof(*condition));
        condition->enabled = value;
        condition->activatorId = -1;
        condition->operation = LOGIC_CONDITION_TRUE;
        logicConditionProcess(index);
    }

    void arm() { armingFlags |= ARMED; }
    void disarm() { armingFlags &= ~ARMED; }

    // One trim step. The first pass only records the I-term, so that it counts as stable in the second one.
    void continuousStep(int axis, float iterm)
    {
        const bool gpsHeadingValidInStep = gpsHeadingValid;
        continuousTrim = true;
        axisIterm[axis] = iterm;
        gpsHeadingValid = false;
        now += 501;
        processServoAutotrim(0.001f);
        gpsHeadingValid = gpsHeadingValidInStep;
        now += 501;
        processServoAutotrim(0.001f);
    }

    // Autotrim mode: hold the PID output for the given time
    void modeRun(timeMs_t duration)
    {
        continuousTrim = false;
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
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL, 100);
    addRule(AILERON_LEFT, INPUT_STABILIZED_ROLL, -60);
    addRule(ELEVATOR, INPUT_STABILIZED_PITCH, 100);
    arm();

    continuousStep(FD_ROLL, 20);

    EXPECT_EQ(1505, middle(AILERON_RIGHT));
    EXPECT_EQ(1497, middle(AILERON_LEFT));
    EXPECT_EQ(1500, middle(ELEVATOR));
    EXPECT_FLOAT_EQ(15, axisIterm[FD_ROLL]);
}

TEST_F(ServoAutotrimTest, ContinuousTrimsDifferentialInBothDirections)
{
    addDifferentialAilerons(100, 60);
    arm();

    continuousStep(FD_ROLL, 20);
    EXPECT_EQ(1504, middle(AILERON_RIGHT));
    EXPECT_EQ(1504, middle(AILERON_LEFT));
    EXPECT_FLOAT_EQ(15, axisIterm[FD_ROLL]);

    continuousStep(FD_ROLL, -20);
    continuousStep(FD_ROLL, -20);
    EXPECT_EQ(1496, middle(AILERON_RIGHT));
    EXPECT_EQ(1496, middle(AILERON_LEFT));
}

TEST_F(ServoAutotrimTest, ContinuousFollowsReversedServoAndNegativeWeights)
{
    addDifferentialAilerons(-100, -60);
    servoParamsMutable(AILERON_LEFT)->rate = -100;
    arm();

    continuousStep(FD_ROLL, 20);

    EXPECT_EQ(1496, middle(AILERON_RIGHT));
    EXPECT_EQ(1504, middle(AILERON_LEFT));
}

// The I-term crosses zero again and again in turbulence. That must not raise both ailerons step by step.
TEST_F(ServoAutotrimTest, ContinuousDoesNotDriftWhenItermAlternates)
{
    addDifferentialAilerons(100, 40);
    arm();

    for (int i = 0; i < 200; i++) {
        continuousStep(FD_ROLL, 20);
        continuousStep(FD_ROLL, -20);
    }

    EXPECT_EQ(1500, middle(AILERON_RIGHT));
    EXPECT_EQ(1500, middle(AILERON_LEFT));
}

TEST_F(ServoAutotrimTest, ContinuousTrimsElevonWithPitchDifferential)
{
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL, 50);
    addRule(AILERON_RIGHT, INPUT_STABILIZED_PITCH_PLUS, 100);
    addRule(AILERON_RIGHT, INPUT_STABILIZED_PITCH_MINUS, 60);
    arm();

    continuousStep(FD_PITCH, -20);

    EXPECT_EQ(1496, middle(AILERON_RIGHT));
}

TEST_F(ServoAutotrimTest, ContinuousTrimsPlainRuleWithAdditionalDirectionRule)
{
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL, 60);
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL_PLUS, 40);
    arm();

    continuousStep(FD_ROLL, 20);

    EXPECT_EQ(1504, middle(AILERON_RIGHT));
}

TEST_F(ServoAutotrimTest, ContinuousLeavesOneDirectionServosAlone)
{
    addDifferentialAilerons();
    addRule(SPOILER, INPUT_STABILIZED_ROLL_PLUS, 100);          // Opens on right roll only
    addRule(SPOILER + 1, INPUT_STABILIZED_ROLL_PLUS, 100);      // Same deflection on both directions
    addRule(SPOILER + 1, INPUT_STABILIZED_ROLL_MINUS, -100);
    arm();

    continuousStep(FD_ROLL, 20);
    continuousStep(FD_ROLL, 20);
    continuousStep(FD_ROLL, -20);

    EXPECT_NE(1500, middle(AILERON_RIGHT));
    EXPECT_EQ(1500, middle(SPOILER));
    EXPECT_EQ(1500, middle(SPOILER + 1));
}

TEST_F(ServoAutotrimTest, ContinuousSkipsRulesWithInactiveCondition)
{
    // Logic condition 0 is disabled and therefore false
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL_PLUS, 100, 0);
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL_MINUS, 100, 0);
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL_PLUS, 60);
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL_MINUS, 20);
    arm();

    continuousStep(FD_ROLL, 20);

    EXPECT_EQ(1502, middle(AILERON_RIGHT));
}

TEST_F(ServoAutotrimTest, ContinuousStaysInsideItsLimits)
{
    addDifferentialAilerons();
    arm();

    for (int i = 0; i < 100; i++) {
        continuousStep(FD_ROLL, 100);
    }
    EXPECT_EQ(SERVO_AUTOTRIM_CENTER_MAX, middle(AILERON_RIGHT));
    EXPECT_EQ(SERVO_AUTOTRIM_CENTER_MAX, middle(AILERON_LEFT));

    for (int i = 0; i < 200; i++) {
        continuousStep(FD_ROLL, -100);
    }
    EXPECT_EQ(SERVO_AUTOTRIM_CENTER_MIN, middle(AILERON_RIGHT));
    EXPECT_EQ(SERVO_AUTOTRIM_CENTER_MIN, middle(AILERON_LEFT));
}

TEST_F(ServoAutotrimTest, ContinuousStopsWithoutGpsInManualAndWithDeflectedSticks)
{
    addDifferentialAilerons();
    arm();

    gpsHeadingValid = false;
    continuousStep(FD_ROLL, 20);
    gpsHeadingValid = true;

    flightModeFlags = MANUAL_MODE;
    continuousStep(FD_ROLL, 20);
    flightModeFlags = 0;

    sticksDeflected = true;
    continuousStep(FD_ROLL, 20);

    EXPECT_EQ(1500, middle(AILERON_RIGHT));
    EXPECT_EQ(1500, middle(AILERON_LEFT));
}

TEST_F(ServoAutotrimTest, ContinuousSavesOnceOnDisarm)
{
    addDifferentialAilerons();
    arm();
    continuousStep(FD_ROLL, 20);
    EXPECT_EQ(0, saveCount);

    disarm();
    processServoAutotrim(0.001f);
    processServoAutotrim(0.001f);

    EXPECT_EQ(1, saveCount);
    EXPECT_EQ(1503, middle(AILERON_RIGHT));
}

// 100 % differential on top of a plain rule: one direction adds up to zero, the pair is still a trim surface
TEST_F(ServoAutotrimTest, ContinuousTrimsFullDifferentialOnPlainRule)
{
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL, 80);
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL_MINUS, -80);
    arm();

    continuousStep(FD_ROLL, 20);
    EXPECT_EQ(1502, middle(AILERON_RIGHT));
    continuousStep(FD_ROLL, -20);
    EXPECT_EQ(1500, middle(AILERON_RIGHT));
}

TEST_F(ServoAutotrimTest, ContinuousKeepsItermWhenNoMiddleMoves)
{
    addRule(SPOILER, INPUT_STABILIZED_ROLL_PLUS, 100);
    addRule(ELEVATOR, INPUT_STABILIZED_PITCH, 100);
    servoParamsMutable(ELEVATOR)->middle = SERVO_AUTOTRIM_CENTER_MAX;
    arm();

    continuousStep(FD_ROLL, 20);
    EXPECT_FLOAT_EQ(20, axisIterm[FD_ROLL]);

    axisIterm[FD_ROLL] = 0;
    continuousStep(FD_PITCH, 20);
    EXPECT_FLOAT_EQ(20, axisIterm[FD_PITCH]);
    continuousStep(FD_PITCH, -20);
    EXPECT_FLOAT_EQ(-15, axisIterm[FD_PITCH]);
}

TEST_F(ServoAutotrimTest, ContinuousLeavesMiddlesOutsideTheTrimRangeAlone)
{
    addDifferentialAilerons(100, 60);
    servoParamsMutable(AILERON_RIGHT)->middle = 1750;
    arm();

    continuousStep(FD_ROLL, 20);
    EXPECT_EQ(1750, middle(AILERON_RIGHT));
    EXPECT_EQ(1504, middle(AILERON_LEFT));

    continuousStep(FD_ROLL, -20);
    EXPECT_EQ(1750, middle(AILERON_RIGHT));
    EXPECT_EQ(1500, middle(AILERON_LEFT));
}

// The midpoints have to take over what the I-term did: both ailerons together give the same roll output
TEST_F(ServoAutotrimTest, ContinuousStepReplacesTheRemovedIterm)
{
    addDifferentialAilerons(-100, -60);
    arm();

    for (int sign = -1; sign <= 1; sign += 2) {
        axisPID[FD_ROLL] = sign * 100;
        servoMixer(0.01f);
        const int before = servo[AILERON_RIGHT] + servo[AILERON_LEFT];

        continuousStep(FD_ROLL, sign * 100);
        axisPID[FD_ROLL] = axisIterm[FD_ROLL];
        servoMixer(0.01f);

        EXPECT_EQ(before, servo[AILERON_RIGHT] + servo[AILERON_LEFT]);
    }
}

// ---- Autotrim mode (BOXAUTOTRIM)

TEST_F(ServoAutotrimTest, ModeTakesServoPositionsWithDifferential)
{
    addDifferentialAilerons();
    addRule(ELEVATOR, INPUT_STABILIZED_PITCH, 100);
    arm();
    axisPID[FD_ROLL] = 40;
    axisPID[FD_PITCH] = -30;
    autotrimSwitch = true;

    modeRun(2100);

    EXPECT_EQ(1540, middle(AILERON_RIGHT));
    EXPECT_EQ(1520, middle(AILERON_LEFT));
    EXPECT_EQ(1470, middle(ELEVATOR));
    EXPECT_EQ(1, itermResetCount);
    EXPECT_EQ(0, saveCount);

    disarm();
    modeRun(20);
    EXPECT_EQ(1, saveCount);
}

TEST_F(ServoAutotrimTest, ModeRestoresMiddlesWhenSwitchedOffBeforeDisarm)
{
    addDifferentialAilerons();
    servoParamsMutable(AILERON_LEFT)->middle = 1480;
    arm();
    axisPID[FD_ROLL] = -40;
    autotrimSwitch = true;
    modeRun(2100);
    EXPECT_EQ(1480, middle(AILERON_RIGHT));
    EXPECT_EQ(1440, middle(AILERON_LEFT));

    autotrimSwitch = false;
    modeRun(10);

    EXPECT_EQ(1500, middle(AILERON_RIGHT));
    EXPECT_EQ(1480, middle(AILERON_LEFT));
    EXPECT_EQ(0, saveCount);
}

TEST_F(ServoAutotrimTest, ModeChangesNothingWhenDisarmedWhileCollecting)
{
    addDifferentialAilerons();
    arm();
    axisPID[FD_ROLL] = 40;
    autotrimSwitch = true;
    modeRun(1000);

    disarm();
    modeRun(2000);

    EXPECT_EQ(1500, middle(AILERON_RIGHT));
    EXPECT_EQ(1500, middle(AILERON_LEFT));
    EXPECT_EQ(0, saveCount);
}

TEST_F(ServoAutotrimTest, ModeLeavesOneDirectionServosAlone)
{
    addDifferentialAilerons();
    addRule(SPOILER, INPUT_STABILIZED_ROLL_PLUS, 100);
    arm();
    axisPID[FD_ROLL] = 40;
    autotrimSwitch = true;

    modeRun(2100);

    EXPECT_EQ(1540, middle(AILERON_RIGHT));
    EXPECT_EQ(1500, middle(SPOILER));
}

TEST_F(ServoAutotrimTest, ModeTrimsPlainElevonsAndRudderDifferential)
{
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL, 50);
    addRule(AILERON_RIGHT, INPUT_STABILIZED_PITCH, 50);
    addRule(RUDDER, INPUT_STABILIZED_YAW_PLUS, 100);
    addRule(RUDDER, INPUT_STABILIZED_YAW_MINUS, 50);
    arm();
    axisPID[FD_ROLL] = 40;
    axisPID[FD_PITCH] = 20;
    axisPID[FD_YAW] = -40;
    autotrimSwitch = true;

    modeRun(2100);

    EXPECT_EQ(1530, middle(AILERON_RIGHT));
    EXPECT_EQ(1480, middle(RUDDER));
}

TEST_F(ServoAutotrimTest, ModeTrimsAndRestoresWhenConditionsChange)
{
    setCondition(0, false);
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL_PLUS, 100, 0);
    addRule(AILERON_RIGHT, INPUT_STABILIZED_ROLL_MINUS, 50, 0);
    addRule(AILERON_LEFT, INPUT_STABILIZED_ROLL, 100, 0);
    arm();
    axisPID[FD_ROLL] = 40;
    autotrimSwitch = true;

    modeRun(10);
    setCondition(0, true);
    modeRun(2100);
    EXPECT_NEAR(1540, middle(AILERON_RIGHT), 1);
    EXPECT_NEAR(1540, middle(AILERON_LEFT), 1);

    setCondition(0, false);
    autotrimSwitch = false;
    modeRun(10);
    EXPECT_EQ(1500, middle(AILERON_RIGHT));
    EXPECT_EQ(1500, middle(AILERON_LEFT));
}

TEST_F(ServoAutotrimTest, ModeGivesUpWhenMixerProfileChangesWhileCollecting)
{
    addDifferentialAilerons();
    arm();
    axisPID[FD_ROLL] = 40;
    autotrimSwitch = true;
    modeRun(1000);

    currentMixerProfileIndex = 1;
    modeRun(3000);
    EXPECT_EQ(1500, middle(AILERON_RIGHT));
    EXPECT_EQ(0, itermResetCount);

    autotrimSwitch = false;
    modeRun(10);
    autotrimSwitch = true;
    modeRun(2100);
    EXPECT_EQ(1540, middle(AILERON_RIGHT));
    EXPECT_EQ(1520, middle(AILERON_LEFT));
}

TEST_F(ServoAutotrimTest, ModeRestoresAfterMixerProfileChange)
{
    addDifferentialAilerons();
    arm();
    axisPID[FD_ROLL] = 40;
    autotrimSwitch = true;
    modeRun(2100);
    EXPECT_EQ(1540, middle(AILERON_RIGHT));

    currentMixerProfileIndex = 1;
    memset(mixerProfiles_SystemArray, 0, sizeof(mixerProfiles_SystemArray));
    loadCustomServoMixer();
    autotrimSwitch = false;
    modeRun(10);

    EXPECT_EQ(1500, middle(AILERON_RIGHT));
    EXPECT_EQ(1500, middle(AILERON_LEFT));
}

}
