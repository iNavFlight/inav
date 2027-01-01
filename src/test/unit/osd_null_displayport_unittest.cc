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

/*
 * Regression tests for NULL osdDisplayPort handling in io/osd.c (issue #12377).
 *
 * When no OSD display port is active (FEATURE_OSD disabled, no OSD device
 * detected at boot, or SITL), osdDisplayPort remains NULL. MSP2_INAV_OSD_UPDATE_POSITION
 * invokes osdEraseCustomItem() and osdDrawCustomItem(), which previously passed
 * NULL into displayWriteChar() / displayWriteWithAttr() / customElementDrawElement()
 * and caused an immediate SEGV. Sibling public entry points (osdUpdate,
 * osdDisplayIsPAL, osdDisplayIsHD, osdCrosshairPosition) also dereferenced
 * osdDisplayPort without checking for NULL.
 *
 * Display stubs below fail the test via ADD_FAILURE() whenever they are invoked
 * with a NULL displayPort_t pointer, reproducing the fault without crashing the
 * test runner.
 */

#include "gtest/gtest.h"
#include "unittest_macros.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

extern "C" {

#include "platform.h"

#include "build/debug.h"

#include "common/axis.h"
#include "common/filter.h"
#include "common/log.h"
#include "common/maths.h"
#include "common/time.h"
#include "common/utils.h"

#include "config/feature.h"
#include "config/parameter_group.h"

#include "drivers/display.h"
#include "drivers/display_canvas.h"
#include "drivers/display_font_metadata.h"
#include "drivers/gimbal_common.h"
#include "drivers/osd_symbols.h"
#include "drivers/serial.h"
#include "drivers/time.h"
#include "drivers/vtx_common.h"

#include "fc/config.h"
#include "fc/control_profile.h"
#include "fc/fc_core.h"
#include "fc/multifunction.h"
#include "fc/rc_adjustments.h"
#include "fc/rc_controls.h"
#include "fc/rc_modes.h"
#include "fc/runtime_config.h"
#include "fc/settings.h"

#include "flight/imu.h"
#include "flight/mixer.h"
#include "flight/pid.h"
#include "flight/power_limits.h"
#include "flight/servos.h"
#include "flight/wind_estimator.h"

#include "io/adsb.h"
#include "io/gps.h"
#include "io/gps_ublox.h"
#include "io/osd.h"
#include "io/osd_common.h"
#include "io/osd_hud.h"
#include "io/osd/custom_elements.h"

#include "navigation/navigation.h"
// navigation_private.h uses the C11 _Static_assert keyword; map it for C++.
#define _Static_assert static_assert
#include "navigation/navigation_private.h"
#undef _Static_assert

#include "programming/global_variables.h"
#include "programming/logic_condition.h"

#include "rx/rx.h"
#include "rx/msp_override.h"

#include "sensors/acceleration.h"
#include "sensors/battery.h"
#include "sensors/boardalignment.h"
#include "sensors/diagnostics.h"
#include "sensors/pitotmeter.h"
#include "sensors/rangefinder.h"
#include "sensors/temperature.h"

#ifdef USE_BLACKBOX
#include "blackbox/blackbox_io.h"
#endif

extern displayPort_t *osdDisplayPort;
extern bool osdDisplayIsHD(void);

/* ---- Test-observable display counters -------------------------------- */
static int displayWriteWithAttrCalls = 0;
static int displayWriteCharCalls = 0;
static int displayScreenSizeCalls = 0;
static int customElementDrawCalls = 0;
static int nullDisplayPortCalls = 0;
static int fakeScreenSize = 480;

static void recordNullDisplayPortCall(const char *fnName)
{
    nullDisplayPortCalls++;
    ADD_FAILURE() << fnName << " called with NULL displayPort";
}

/* ---- Display driver stubs -------------------------------------------- */
void displayBeginTransaction(displayPort_t *instance, displayTransactionOption_e opts)
{
    UNUSED(opts);
    if (!instance) {
        recordNullDisplayPortCall("displayBeginTransaction");
    }
}

void displayClearScreen(displayPort_t *instance)
{
    if (!instance) {
        recordNullDisplayPortCall("displayClearScreen");
    }
}

void displayCommitTransaction(displayPort_t *instance)
{
    if (!instance) {
        recordNullDisplayPortCall("displayCommitTransaction");
    }
}

void displayDrawScreen(displayPort_t *instance)
{
    if (!instance) {
        recordNullDisplayPortCall("displayDrawScreen");
    }
}

bool displayGetFontMetadata(displayFontMetadata_t *metadata, const displayPort_t *instance)
{
    if (!instance) {
        recordNullDisplayPortCall("displayGetFontMetadata");
        return false;
    }
    if (metadata) {
        memset(metadata, 0, sizeof(*metadata));
    }
    return false;
}

void displayHeartbeat(displayPort_t *instance)
{
    if (!instance) {
        recordNullDisplayPortCall("displayHeartbeat");
    }
}

bool displayIsGrabbed(const displayPort_t *instance)
{
    return instance && instance->grabCount > 0;
}

bool displayIsReady(displayPort_t *instance)
{
    if (!instance) {
        recordNullDisplayPortCall("displayIsReady");
        return false;
    }
    return true;
}

bool displayIsTransferInProgress(const displayPort_t *instance)
{
    if (!instance) {
        recordNullDisplayPortCall("displayIsTransferInProgress");
        return false;
    }
    return false;
}

bool displayReadCharWithAttr(displayPort_t *instance, uint8_t x, uint8_t y, uint16_t *c, textAttributes_t *attr)
{
    UNUSED(x);
    UNUSED(y);
    UNUSED(c);
    UNUSED(attr);
    if (!instance) {
        recordNullDisplayPortCall("displayReadCharWithAttr");
        return false;
    }
    return false;
}

void displayResync(displayPort_t *instance)
{
    if (!instance) {
        recordNullDisplayPortCall("displayResync");
    }
}

int displayScreenSize(const displayPort_t *instance)
{
    if (!instance) {
        recordNullDisplayPortCall("displayScreenSize");
        return 0;
    }
    displayScreenSizeCalls++;
    return fakeScreenSize;
}

int displayWrite(displayPort_t *instance, uint8_t x, uint8_t y, const char *s)
{
    UNUSED(x);
    UNUSED(y);
    UNUSED(s);
    if (!instance) {
        recordNullDisplayPortCall("displayWrite");
        return -1;
    }
    return 0;
}

int displayWriteChar(displayPort_t *instance, uint8_t x, uint8_t y, uint16_t c)
{
    UNUSED(x);
    UNUSED(y);
    UNUSED(c);
    if (!instance) {
        recordNullDisplayPortCall("displayWriteChar");
        return -1;
    }
    displayWriteCharCalls++;
    return 0;
}

int displayWriteCharWithAttr(displayPort_t *instance, uint8_t x, uint8_t y, uint16_t c, textAttributes_t attr)
{
    UNUSED(x);
    UNUSED(y);
    UNUSED(c);
    UNUSED(attr);
    if (!instance) {
        recordNullDisplayPortCall("displayWriteCharWithAttr");
        return -1;
    }
    return 0;
}

int displayWriteWithAttr(displayPort_t *instance, uint8_t x, uint8_t y, const char *s, textAttributes_t attr)
{
    UNUSED(x);
    UNUSED(y);
    UNUSED(s);
    UNUSED(attr);
    if (!instance) {
        recordNullDisplayPortCall("displayWriteWithAttr");
        return -1;
    }
    displayWriteWithAttrCalls++;
    return 0;
}

void customElementDrawElement(displayPort_t *displayPort, char *buff, uint8_t customElementIndex, uint8_t x, uint8_t y)
{
    UNUSED(buff);
    UNUSED(customElementIndex);
    UNUSED(x);
    UNUSED(y);
    if (!displayPort) {
        recordNullDisplayPortCall("customElementDrawElement");
        return;
    }
    customElementDrawCalls++;
}

uint8_t customElementLength(uint8_t customElementIndex)
{
    UNUSED(customElementIndex);
    return 4;
}

/* ---- Global state stubs required by io/osd.c ------------------------- */
uint32_t armingFlags = 0;
uint32_t flightModeFlags = 0;
uint32_t stateFlags = 0;
int32_t debug[DEBUG32_VALUE_COUNT] = { 0 };
uint8_t debugMode = 0;
bool cmsInMenu = false;

int16_t GPS_directionToHome = 0;
uint32_t GPS_distanceToHome = 0;
gpsLocation_t GPS_home = { 0, 0, 0 };
gpsSolutionData_t gpsSol = {};
navSystemStatus_t NAV_Status = {};
navigationPosControl_t posControl = {};
radar_pois_t radar_pois[RADAR_MAX_POIS] = {};
attitudeEulerAngles_t attitude = {};
fpVector3_t imuMeasuredAccelBF = {};
rxLinkStatistics_t rxLinkStatistics = {};
int16_t servo[MAX_SUPPORTED_SERVOS] = { 0 };
int logicConditionValuesByType[LOGIC_CONDITION_LAST] = { 0 };
uint64_t logicConditionsGlobalFlags = 0;

static batteryProfile_t fakeBatteryProfile = {};
const batteryProfile_t *currentBatteryProfile = &fakeBatteryProfile;
static controlConfig_t fakeControlProfile = {};
const controlConfig_t *currentControlProfile = &fakeControlProfile;

batteryMetersConfig_t batteryMetersConfig_System = {};
boardAlignment_t boardAlignment_System = {};
gimbalConfig_t gimbalConfig_System = {};
navConfig_t navConfig_System = {};
static pidProfile_t fakePidProfile = {};
pidProfile_t *pidProfile_ProfileCurrent = &fakePidProfile;
rxConfig_t rxConfig_System = {};
servoParam_t servoParams_SystemArray[MAX_SUPPORTED_SERVOS] = {};
statsConfig_t statsConfig_System = {};
systemConfig_t systemConfig_System = {};
tempSensorConfig_t tempSensorConfig_SystemArray[MAX_TEMP_SENSORS] = {};

/* ---- Function stubs required by io/osd.c ----------------------------- */
void _logf(logTopic_e topic, unsigned level, const char *fmt, ...) { UNUSED(topic); UNUSED(level); UNUSED(fmt); }
timeUs_t micros(void) { return 0; }
timeMs_t millis(void) { return 0; }
bool feature(uint32_t mask) { UNUSED(mask); return false; }
bool sensors(uint32_t mask) { UNUSED(mask); return false; }
bool IS_RC_MODE_ACTIVE(boxId_e boxId) { UNUSED(boxId); return false; }
bool isFwAutoModeActive(boxId_e mode) { UNUSED(mode); return false; }
bool checkStickPosition(stickPositions_e stickPos) { UNUSED(stickPos); return false; }
bool cmsDisplayPortRegister(displayPort_t *pDisplay) { UNUSED(pDisplay); return true; }
uint32_t cmsGetOpenCountdownRemaining(void) { return 0; }
bool cmsIsMenuSwitchLatched(void) { return false; }

const acc_extremes_t *accGetMeasuredExtremes(void) { static acc_extremes_t e = {}; return &e; }
float accGetMeasuredMaxG(void) { return 0.0f; }
void resetGForceStats(void) {}
bool areMotorsStopped(void) { return true; }
int16_t getThrottlePercent(bool useScaled) { UNUSED(useScaled); return 0; }
bool batteryUsesCapacityThresholds(void) { return false; }
bool batteryWasFullWhenPluggedIn(void) { return false; }
uint8_t calculateBatteryPercentage(void) { return 100; }
uint8_t getBatteryCellCount(void) { return 4; }
uint16_t getBatteryRawAverageCellVoltage(void) { return 400; }
uint16_t getBatteryRawVoltage(void) { return 1600; }
uint32_t getBatteryRemainingCapacity(void) { return 0; }
uint16_t getBatterySagCompensatedAverageCellVoltage(void) { return 400; }
uint16_t getBatterySagCompensatedVoltage(void) { return 1600; }
batteryState_e getBatteryState(void) { return BATTERY_OK; }
uint16_t getBatteryVoltage(void) { return 1600; }
int16_t getAmperage(void) { return 0; }
int32_t getMAhDrawn(void) { return 0; }
int32_t getMWhDrawn(void) { return 0; }
int32_t getPower(void) { return 0; }
uint16_t getPowerSupplyImpedance(void) { return 0; }
bool isPowerSupplyImpedanceValid(void) { return false; }

#ifdef USE_BLACKBOX
int32_t blackboxGetLogNumber(void) { return 0; }
bool isBlackboxDeviceFull(void) { return false; }
bool isBlackboxDeviceWorking(void) { return false; }
#endif

int32_t calculateBearingToDestination(const fpVector3_t *destinationPos) { UNUSED(destinationPos); return 0; }
uint32_t calculateDistanceToDestination(const fpVector3_t *destinationPos) { UNUSED(destinationPos); return 0; }
bool canFwLandingBeCancelled(void) { return false; }
uint32_t distanceToFirstWP(void) { return 0; }
bool failsafeIsReceivingRxData(void) { return true; }
failsafePhase_e failsafePhase(void) { return FAILSAFE_IDLE; }
adsbVehicle_t *findVehicleForAlert(uint32_t alertDistanceCm, uint32_t warningDistanceCm, int32_t maxVerticalDistance) { UNUSED(alertDistanceCm); UNUSED(warningDistanceCm); UNUSED(maxVerticalDistance); return NULL; }
adsbVehicle_t *findVehicleForWarning(uint32_t warningDistanceCm, int32_t maxVerticalDistance) { UNUSED(warningDistanceCm); UNUSED(maxVerticalDistance); return NULL; }
uint8_t getActiveVehiclesCount(void) { return 0; }
adsbVehicleStatus_t *getAdsbStatus(void) { static adsbVehicleStatus_t s = {}; return &s; }
bool isEnvironmentOkForCalculatingADSBDistanceBearing(void) { return false; }
const char *fixedWingLaunchStateMessage(void) { return NULL; }
bool geoConvertGeodeticToLocal(fpVector3_t *pos, const gpsOrigin_t *origin, const gpsLocation_t *llh, geoAltitudeConversionMode_e altConv) { UNUSED(pos); UNUSED(origin); UNUSED(llh); UNUSED(altConv); return false; }
float getAirspeedEstimate(void) { return 0.0f; }
bool pitotIsHealthy(void) { return false; }
bool getBaroTemperature(int16_t *temperature) { UNUSED(temperature); return false; }
bool getIMUTemperature(int16_t *temperature) { UNUSED(temperature); return false; }
bool getSensorTemperature(uint8_t sensorIndex, int16_t *temperature) { UNUSED(sensorIndex); UNUSED(temperature); return false; }
uint8_t getConfigProfile(void) { return 0; }
int32_t getCruiseHeadingAdjustment(void) { return 0; }
disarmReason_e getDisarmReason(void) { return DISARM_NONE; }
float getEstimatedActualPosition(int axis) { UNUSED(axis); return 0.0f; }
float getEstimatedActualVelocity(int axis) { UNUSED(axis); return 0.0f; }
float getEstimatedHorizontalWindSpeed(uint16_t *angle) { UNUSED(angle); return 0.0f; }
float getEstimatedWindSpeed(int axis) { UNUSED(axis); return 0.0f; }
bool isEstimatedWindSpeedValid(void) { return false; }
float getFixedWingLevelTrim(void) { return 0.0f; }
float getFlightTime(void) { return 0.0f; }
void resetFlightTime(void) {}
hardwareSensorStatus_e getHwAccelerometerStatus(void) { return HW_SENSOR_OK; }
hardwareSensorStatus_e getHwBarometerStatus(void) { return HW_SENSOR_OK; }
hardwareSensorStatus_e getHwCompassStatus(void) { return HW_SENSOR_OK; }
hardwareSensorStatus_e getHwGPSStatus(void) { return HW_SENSOR_OK; }
hardwareSensorStatus_e getHwGyroStatus(void) { return HW_SENSOR_OK; }
hardwareSensorStatus_e getHwPitotmeterStatus(void) { return HW_SENSOR_OK; }
hardwareSensorStatus_e getHwRangefinderStatus(void) { return HW_SENSOR_OK; }
uint32_t getMinGroundSpeed(uint32_t minGroundSpeed) { return minGroundSpeed; }
const navigationPIDControllers_t *getNavigationPIDControllers(void) { static navigationPIDControllers_t c = {}; return &c; }
uint16_t getRSSI(void) { return 512; }
uint32_t getTotalTravelDistance(void) { return 0; }
gimbalDevice_t *gimbalCommonDevice(void) { return NULL; }
int16_t gimbalCommonGetPanPwm(const gimbalDevice_t *gimbalDevice) { UNUSED(gimbalDevice); return 1500; }
bool gimbalCommonIsReady(gimbalDevice_t *gimbalDevice) { UNUSED(gimbalDevice); return false; }
uint16_t gpsGetMonRfNoisePerMs(void) { return 0; }
const ubx_nav_sig_info *gpsGetUbloxSatelite(uint8_t index) { UNUSED(index); return NULL; }
void gpsSetOsdMonRfWidgetEnabled(bool enabled) { UNUSED(enabled); }
int32_t gvGet(uint8_t index) { UNUSED(index); return 0; }
bool isAdjustingHeading(void) { return false; }
bool isAdjustingPosition(void) { return false; }
bool isAdjustmentFunctionSelected(uint8_t adjustmentFunction) { UNUSED(adjustmentFunction); return false; }
bool isAngleHoldLevel(void) { return false; }
armingFlag_e isArmingDisabledReason(void) { return ARMED; }
bool isFixedWingAutoThrottleManuallyIncreased(void) { return false; }
bool isFixedWingLevelTrimActive(void) { return false; }
bool isFixedwingAutoSpeedActive(void) { return false; }
int isGCSValid(void) { return 0; }
bool isImuHeadingValid(void) { return false; }
bool isSerialTransmitBufferEmpty(const serialPort_t *instance) { UNUSED(instance); return true; }
void serialWrite(serialPort_t *instance, uint8_t ch) { UNUSED(instance); UNUSED(ch); }
bool isWaypointListValid(void) { return false; }
bool isWaypointMissionRTHActive(void) { return false; }
bool isWaypointNavTrackingActive(void) { return false; }
bool mspOverrideIsInFailsafe(void) { return false; }
int8_t navCheckActiveAngleHoldAxis(void) { return 0; }
navigationFSMStateFlags_t navGetCurrentStateFlags(void) { return (navigationFSMStateFlags_t)0; }
float navigationGetCrossTrackError(void) { return 0.0f; }
int32_t navigationGetHeadingError(void) { return 0; }
int32_t navigationGetHomeHeading(void) { return 0; }
navArmingBlocker_e navigationIsBlockingArming(bool *usedBypass) { UNUSED(usedBypass); return NAV_ARMING_BLOCKER_NONE; }
bool navigationIsControllingThrottle(void) { return false; }
bool navigationIsExecutingAnEmergencyLanding(void) { return false; }
bool navigationPositionEstimateIsHealthy(void) { return false; }
bool navigationRequiresAngleMode(void) { return false; }
void osdDrawArtificialHorizon(displayPort_t *display, displayCanvas_t *canvas, const osdDrawPoint_t *p, float rollAngle, float pitchAngle) { UNUSED(display); UNUSED(canvas); UNUSED(p); UNUSED(rollAngle); UNUSED(pitchAngle); }
void osdDrawDirArrow(displayPort_t *display, displayCanvas_t *canvas, const osdDrawPoint_t *p, float degrees) { UNUSED(display); UNUSED(canvas); UNUSED(p); UNUSED(degrees); }
void osdDrawHeadingGraph(displayPort_t *display, displayCanvas_t *canvas, const osdDrawPoint_t *p, int heading) { UNUSED(display); UNUSED(canvas); UNUSED(p); UNUSED(heading); }
void osdDrawSidebars(displayPort_t *display, displayCanvas_t *canvas) { UNUSED(display); UNUSED(canvas); }
void osdDrawVario(displayPort_t *display, displayCanvas_t *canvas, const osdDrawPoint_t *p, float zvel) { UNUSED(display); UNUSED(canvas); UNUSED(p); UNUSED(zvel); }
textAttributes_t osdGetMultiFunctionMessage(char *buff) { UNUSED(buff); return TEXT_ATTRIBUTES_NONE; }
void osdHudClear(void) {}
void osdHudDrawCrosshair(displayCanvas_t *canvas, uint8_t px, uint8_t py) { UNUSED(canvas); UNUSED(px); UNUSED(py); }
void osdHudDrawHoming(uint8_t px, uint8_t py) { UNUSED(px); UNUSED(py); }
void osdHudDrawPoi(uint32_t poiDistance, int16_t poiDirection, int32_t poiAltitude, uint8_t poiType, uint16_t poiSymbol, int16_t poiP1, int16_t poiP2) { UNUSED(poiDistance); UNUSED(poiDirection); UNUSED(poiAltitude); UNUSED(poiType); UNUSED(poiSymbol); UNUSED(poiP1); UNUSED(poiP2); }
void osdThrottleGauge(displayPort_t *display, displayCanvas_t *canvas, const osdDrawPoint_t *p, uint8_t thrPos) { UNUSED(display); UNUSED(canvas); UNUSED(p); UNUSED(thrPos); }
const char *osdVtolTransitionMessage(void) { return NULL; }
bool osdVtolTransitionMessageShouldBlink(void) { return false; }
const pidBank_t *pidBank(void) { static pidBank_t b = {}; return &b; }
pidType_e pidIndexGetType(pidIndex_e pidIndex) { UNUSED(pidIndex); return PID_TYPE_PID; }
uint16_t powerLimiterGetActiveCurrentLimit(void) { return 0; }
float powerLimiterGetRemainingBurstTime(void) { return 0.0f; }
bool powerLimiterIsLimiting(void) { return false; }
bool powerLimiterIsLimitingCurrent(void) { return false; }
int32_t rangefinderGetLatestRawAltitude(void) { return 0; }
bool rtcGetDateTimeLocal(dateTime_t *dt) { UNUSED(dt); return false; }
int16_t rxGetChannelValue(unsigned channelNumber) { UNUSED(channelNumber); return 1500; }
const setting_t *settingGet(unsigned index) { UNUSED(index); return NULL; }
void settingGetName(const setting_t *val, char *buf) { UNUSED(val); if (buf) buf[0] = '\0'; }
bool settingsValidate(unsigned *invalidIndex) { UNUSED(invalidIndex); return true; }
vtxDevice_t *vtxCommonDevice(void) { return NULL; }
bool vtxCommonGetOsdInfo(vtxDevice_t *vtxDevice, vtxDeviceOsdInfo_t *pOsdInfo) { UNUSED(vtxDevice); UNUSED(pOsdInfo); return false; }
geoAltitudeConversionMode_e waypointMissionAltConvMode(geoAltitudeDatumFlag_e datumFlag) { UNUSED(datumFlag); return GEO_ALT_RELATIVE; }

} // extern "C"

class OsdNullDisplayPortTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        osdDisplayPort = NULL;
        displayWriteWithAttrCalls = 0;
        displayWriteCharCalls = 0;
        displayScreenSizeCalls = 0;
        customElementDrawCalls = 0;
        nullDisplayPortCalls = 0;
        fakeScreenSize = 480;
        memset(osdLayoutsConfigMutable(), 0, sizeof(osdLayoutsConfig_t));
        memset(osdConfigMutable(), 0, sizeof(osdConfig_t));
    }
};

TEST_F(OsdNullDisplayPortTest, DrawCustomItemStandardElementDoesNotDereferenceNull)
{
    osdLayoutsConfigMutable()->item_pos[getCurrentLayout()][OSD_RSSI_VALUE] = OSD_POS(1, 2) | OSD_VISIBLE_FLAG;

    osdDrawCustomItem(OSD_RSSI_VALUE);

    EXPECT_EQ(nullDisplayPortCalls, 0);
    EXPECT_EQ(displayWriteWithAttrCalls, 0);
}

TEST_F(OsdNullDisplayPortTest, DrawCustomItemCustomElementDoesNotDereferenceNull)
{
    osdLayoutsConfigMutable()->item_pos[getCurrentLayout()][OSD_CUSTOM_ELEMENT_1] = OSD_POS(3, 4) | OSD_VISIBLE_FLAG;

    osdDrawCustomItem(OSD_CUSTOM_ELEMENT_1);

    EXPECT_EQ(nullDisplayPortCalls, 0);
    EXPECT_EQ(customElementDrawCalls, 0);
}

TEST_F(OsdNullDisplayPortTest, EraseCustomItemDoesNotDereferenceNull)
{
    osdLayoutsConfigMutable()->item_pos[getCurrentLayout()][OSD_CUSTOM_ELEMENT_1] = OSD_POS(3, 4) | OSD_VISIBLE_FLAG;
    osdLayoutsConfigMutable()->item_pos[getCurrentLayout()][OSD_CUSTOM_ELEMENT_4] = OSD_POS(5, 6) | OSD_VISIBLE_FLAG;

    osdEraseCustomItem(OSD_CUSTOM_ELEMENT_1);
    osdEraseCustomItem(OSD_CUSTOM_ELEMENT_4);

    EXPECT_EQ(nullDisplayPortCalls, 0);
    EXPECT_EQ(displayWriteCharCalls, 0);
}

TEST_F(OsdNullDisplayPortTest, UpdateDoesNotDereferenceNull)
{
    osdUpdate(1000);

    EXPECT_EQ(nullDisplayPortCalls, 0);
}

TEST_F(OsdNullDisplayPortTest, DisplayFormatHelpersReturnFalseWhenNull)
{
    EXPECT_FALSE(osdDisplayIsPAL());
    EXPECT_FALSE(osdDisplayIsHD());
    EXPECT_EQ(nullDisplayPortCalls, 0);
    EXPECT_EQ(displayScreenSizeCalls, 0);
}

TEST_F(OsdNullDisplayPortTest, CrosshairPositionSafeWhenNull)
{
    uint8_t x = 99;
    uint8_t y = 99;

    osdCrosshairPosition(&x, &y);

    EXPECT_EQ(x, 0);
    EXPECT_EQ(y, 0);
}

TEST_F(OsdNullDisplayPortTest, ActiveDisplayPortDrawsAndErasesNormally)
{
    displayPort_t activeDisplayPort = {};
    activeDisplayPort.cols = 30;
    activeDisplayPort.rows = 16;

    osdInit(&activeDisplayPort);
    ASSERT_EQ(osdGetDisplayPort(), &activeDisplayPort);

    osdLayoutsConfigMutable()->item_pos[getCurrentLayout()][OSD_RSSI_VALUE] = OSD_POS(1, 2) | OSD_VISIBLE_FLAG;
    osdLayoutsConfigMutable()->item_pos[getCurrentLayout()][OSD_CUSTOM_ELEMENT_1] = OSD_POS(3, 4) | OSD_VISIBLE_FLAG;

    osdDrawCustomItem(OSD_RSSI_VALUE);
    EXPECT_EQ(displayWriteWithAttrCalls, 1);

    osdDrawCustomItem(OSD_CUSTOM_ELEMENT_1);
    EXPECT_EQ(customElementDrawCalls, 1);

    osdEraseCustomItem(OSD_CUSTOM_ELEMENT_1);
    EXPECT_EQ(displayWriteCharCalls, 4);

    EXPECT_TRUE(osdDisplayIsPAL());
    EXPECT_FALSE(osdDisplayIsHD());
    EXPECT_EQ(displayScreenSizeCalls, 2);

    uint8_t x = 0;
    uint8_t y = 0;
    osdCrosshairPosition(&x, &y);
    EXPECT_EQ(x, 15);
    EXPECT_EQ(y, 8);
    EXPECT_EQ(nullDisplayPortCalls, 0);
}
