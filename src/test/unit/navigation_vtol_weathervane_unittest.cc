#include <gtest/gtest.h>
#include <cstring>
#include <limits>

extern "C" {
#include "navigation/navigation_vtol_weathervane_logic.h"
}

class VtolWeathervane : public ::testing::Test {
protected:
    vtolWeathervaneState_t state = {};
    vtolWeathervaneInput_t input = {};
    uint32_t now = 0;

    void SetUp() override
    {
        input.session = 1;
        input.horizontalLimit = 75;
        input.yawRateLimit = 15;
        input.lateralForceValid = true;
        input.lateralForce = 100;
        tilt(60, -40);
    }

    void tilt(float roll, float pitch)
    {
        input.desiredTilt[0] = roll;
        input.desiredTilt[1] = pitch;
    }

    vtolWeathervaneOutput_t tick(uint32_t dt = 10)
    {
        now += dt;
        return vtolWeathervaneUpdate(&state, &input, now);
    }

    vtolWeathervaneOutput_t activate(unsigned step = 10)
    {
        tick(0);
        vtolWeathervaneOutput_t output = {};
        for (unsigned ms = 0; ms < 3000; ms += step) {
            output = tick(step);
        }
        return output;
    }
};

TEST_F(VtolWeathervane, ActivationDelayDoesNotPublishEarly)
{
    tick(0);
    for (unsigned i = 0; i < 199; i++) {
        const auto out = tick();
        EXPECT_EQ(out.blockers, VTOL_WV_BLOCK_ACTIVATION);
        EXPECT_EQ(out.filtered[0], 0);
        EXPECT_EQ(out.raw[0], 5);
    }
    const auto out = tick();
    EXPECT_EQ(out.blockers, 0);
    EXPECT_EQ(out.activeMs, VTOL_WV_ACTIVATION_TIME_MS);
    EXPECT_GT(out.filtered[0], 0);
}

TEST_F(VtolWeathervane, ChangingAndLargeNavigationLeanDoesNotRequireCalmness)
{
    tick(0);
    for (unsigned i = 0; i < 200; i++) {
        tilt(i % 2 ? 300 : -300, -250);
        tick();
    }
    EXPECT_EQ(state.activeMs, VTOL_WV_ACTIVATION_TIME_MS);
    EXPECT_EQ(tick().blockers, 0);
    // Measured gyro/tilt are deliberately not eligibility inputs. Explicit recovery still blocks.
    input.blockers = VTOL_WV_BLOCK_RECOVERY;
    EXPECT_EQ(tick().activeMs, 0);
}

TEST_F(VtolWeathervane, SignsAndBroadsideAmbiguity)
{
    for (float roll : {-60.0f, 60.0f}) {
        for (float pitch : {-40.0f, 40.0f}) {
            state = {};
            tilt(roll, pitch);
            const auto out = activate();
            EXPECT_FLOAT_EQ(out.raw[0], roll > 0 ? 5 : -5);
            const float windBearing = atan2f(roll, pitch) * 180.0f / 3.14159265358979323846f;
            const float sideBearing = windBearing + (windBearing > 0 ? -90 : 90);
            EXPECT_GT(out.raw[0] * windBearing, 0);
            EXPECT_GT(out.raw[1] * sideBearing, 0);
            EXPECT_FLOAT_EQ(fabsf(out.raw[1]), 3);
        }
    }
    tilt(0, -40);
    const auto out = tick();
    EXPECT_EQ(out.raw[0], 0);
    EXPECT_EQ(out.raw[1], 0);
    EXPECT_EQ(out.filtered[0], 0);
    EXPECT_EQ(out.filtered[1], 0);
}

TEST_F(VtolWeathervane, DeadbandReversalAndChangedRateLimitCannotPublishStaleDirection)
{
    ASSERT_GT(activate().filtered[0], 0);
    tilt(-60, -40);
    auto out = tick();
    EXPECT_LT(out.filtered[0], 0);
    EXPECT_LT(out.filtered[1], 0);
    tilt(10, -10);
    out = tick();
    EXPECT_EQ(out.filtered[0], 0);
    EXPECT_EQ(out.filtered[1], 0);
    tilt(200, 200);
    out = activate();
    EXPECT_EQ(out.raw[0], 15);
    EXPECT_EQ(out.raw[1], -15);
    input.yawRateLimit = 1;
    EXPECT_LE(tick().filtered[0], 1);
    input.yawRateLimit = 0;
    EXPECT_EQ(tick().filtered[0], 0);
}

TEST_F(VtolWeathervane, EveryOwnerAndSafetyBlockClearsRatherThanHidingOldOutput)
{
    for (uint16_t blocker : {VTOL_WV_BLOCK_CONTEXT, VTOL_WV_BLOCK_TRANSITION, VTOL_WV_BLOCK_CAPTURE,
            VTOL_WV_BLOCK_RECOVERY, VTOL_WV_BLOCK_HEADING_OWNER, VTOL_WV_BLOCK_LANDING,
            VTOL_WV_BLOCK_PILOT, VTOL_WV_BLOCK_ESTIMATE}) {
        input.blockers = 0;
        ASSERT_GT(activate().filtered[0], 0);
        input.blockers = blocker;
        const auto out = tick();
        EXPECT_EQ(out.blockers, blocker);
        EXPECT_EQ(out.raw[0], 0);
        EXPECT_EQ(out.filtered[0], 0);
        EXPECT_EQ(state.filtered[0], 0);
        EXPECT_FALSE(out.forceValid);
        EXPECT_EQ(out.rawForce, 0);
        EXPECT_EQ(out.filteredForce, 0);
        EXPECT_FALSE(state.forceInitialized);
        EXPECT_EQ(state.filteredForce, 0);
        EXPECT_EQ(out.activeMs, 0);
        input.blockers = 0;
        EXPECT_EQ(tick().activeMs, 0);
    }
}

TEST_F(VtolWeathervane, AcceptedYawCancelsDuringCaptureUntilActualSessionExit)
{
    activate();
    input.blockers = VTOL_WV_BLOCK_CAPTURE;
    input.pilotYawAccepted = true;
    tick();
    input.blockers = 0;
    input.pilotYawAccepted = false;
    EXPECT_EQ(activate().blockers, VTOL_WV_BLOCK_PILOT);
    input.session = 0;
    EXPECT_TRUE(tick().blockers & VTOL_WV_BLOCK_CONTEXT);
    input.session = 1;
    EXPECT_EQ(tick().blockers, VTOL_WV_BLOCK_ACTIVATION);
    EXPECT_GT(activate().filtered[0], 0);
}

TEST_F(VtolWeathervane, ActualModeChangeResetsButUnchangedOwnerDoesNot)
{
    activate();
    EXPECT_EQ(tick().blockers, 0); // Ignored switch request: actual owner is unchanged.
    for (uint8_t owner : {2, 3, 1}) {
        input.session = owner;
        const auto out = tick();
        EXPECT_EQ(out.activeMs, 0);
        EXPECT_EQ(out.filtered[0], 0);
        EXPECT_GT(activate().filtered[0], 0);
    }
}

TEST_F(VtolWeathervane, XySuspensionDoesNotErasePilotCancellation)
{
    input.pilotYawAccepted = true;
    tick();
    input.pilotYawAccepted = false;
    input.blockers = VTOL_WV_BLOCK_CONTEXT | VTOL_WV_BLOCK_TRANSITION;
    tick();
    input.blockers = 0;
    EXPECT_EQ(activate().blockers, VTOL_WV_BLOCK_PILOT);
}

TEST_F(VtolWeathervane, DisarmOrFwClearsCancellationAndFilters)
{
    activate();
    input.pilotYawAccepted = true;
    tick();
    input.session = 0;
    tick();
    EXPECT_FALSE(state.pilotCancelled);
    EXPECT_EQ(state.filtered[0], 0);
    input.pilotYawAccepted = false;
    input.session = 1;
    EXPECT_EQ(tick().activeMs, 0);
}

TEST_F(VtolWeathervane, ActualAndDemandedHorizontalMotionBlockBothAxesAndSigns)
{
    for (bool desired : {false, true}) {
        for (unsigned axis = 0; axis < 2; axis++) {
            activate();
            float &velocity = desired ? input.desiredVelocity[axis] : input.actualVelocity[axis];
            for (float speed : {-76.0f, 76.0f}) {
                velocity = speed;
                const auto out = tick();
                EXPECT_TRUE(out.blockers & VTOL_WV_BLOCK_MOVEMENT);
                EXPECT_EQ(out.raw[0], 0);
                EXPECT_EQ(out.filtered[0], 0);
                EXPECT_EQ(out.activeMs, 0);
            }
            velocity = 0;
            EXPECT_EQ(tick().activeMs, 0);
        }
    }
}

TEST_F(VtolWeathervane, MotionGateUsesVectorMagnitudeAndIncludesTheBoundary)
{
    for (bool desired : {false, true}) {
        float *velocity = desired ? input.desiredVelocity : input.actualVelocity;
        velocity[0] = velocity[1] = 60;
        EXPECT_TRUE(tick().blockers & VTOL_WV_BLOCK_MOVEMENT);
        velocity[0] = 75;
        velocity[1] = 0;
        EXPECT_EQ(activate().blockers, 0);
        velocity[0] = 0;
    }
}

TEST_F(VtolWeathervane, SlowCorrectionsAreCandidatesNotProofOfWind)
{
    input.actualVelocity[0] = -30;
    input.desiredVelocity[0] = 60;
    tilt(80, 60);
    EXPECT_EQ(activate().blockers, 0);
    // Intentionally document the limitation: low-speed repositioning can look like wind.
}

TEST_F(VtolWeathervane, NonfiniteInputsAndInvalidLimitsResetBeforeBlackboxConversion)
{
    for (float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                     -std::numeric_limits<float>::infinity()}) {
        float *fields[] = {&input.desiredTilt[0], &input.desiredTilt[1],
            &input.actualVelocity[0], &input.actualVelocity[1],
            &input.desiredVelocity[0], &input.desiredVelocity[1],
            &input.horizontalLimit, &input.yawRateLimit};
        for (float *field : fields) {
            activate();
            const float saved = *field;
            *field = bad;
            const auto out = tick();
            EXPECT_TRUE(out.blockers & VTOL_WV_BLOCK_ESTIMATE);
            EXPECT_EQ(out.raw[0], 0);
            EXPECT_EQ(out.filtered[1], 0);
            EXPECT_EQ(out.activeMs, 0);
            *field = saved;
        }
    }
    for (float value : {0.0f, -1.0f}) {
        input.horizontalLimit = value;
        EXPECT_TRUE(tick().blockers & VTOL_WV_BLOCK_ESTIMATE);
    }
    input.horizontalLimit = 75;
    input.yawRateLimit = -1;
    EXPECT_TRUE(tick().blockers & VTOL_WV_BLOCK_ESTIMATE);
}

TEST_F(VtolWeathervane, GapDoesNotCountAsActiveTimeOrClearPilotCancellation)
{
    activate();
    EXPECT_EQ(tick(250).blockers, 0);
    EXPECT_EQ(tick(251).blockers, VTOL_WV_BLOCK_GAP);
    EXPECT_EQ(tick().activeMs, 0);
    input.pilotYawAccepted = true;
    tick();
    input.pilotYawAccepted = false;
    EXPECT_TRUE(tick(10000).blockers & VTOL_WV_BLOCK_PILOT);
}

TEST_F(VtolWeathervane, ClockWrapAndDuplicateTimestampDoNotAdvanceActivation)
{
    now = UINT32_MAX - 100;
    EXPECT_GT(activate().filtered[0], 0);
    const auto before = state;
    tick(0);
    EXPECT_EQ(state.activeMs, before.activeMs);
    EXPECT_EQ(state.filtered[0], before.filtered[0]);
    input.blockers = VTOL_WV_BLOCK_RECOVERY;
    tick(0);
    input.blockers = 0;
    EXPECT_EQ(tick(0).activeMs, 0);
}

TEST_F(VtolWeathervane, FilterIsApproximatelyLoopRateIndependent)
{
    const float fast = activate(1).filtered[0];
    for (unsigned step : {10, 20, 100}) {
        state = {};
        EXPECT_NEAR(activate(step).filtered[0], fast, 0.05f);
    }
}

TEST_F(VtolWeathervane, OnlyDiagnosticStateIsMutable)
{
    vtolWeathervaneInput_t before;
    std::memcpy(&before, &input, sizeof(input));
    activate();
    EXPECT_EQ(std::memcmp(&before, &input, sizeof(input)), 0);
}

TEST_F(VtolWeathervane, ForceIsAnObservationNotAnActivationOrAgreementGate)
{
    input.lateralForce = -100; // Opposite to positive roll: record, do not veto or combine.
    const auto first = tick(0);
    EXPECT_EQ(first.blockers, VTOL_WV_BLOCK_ACTIVATION);
    EXPECT_TRUE(first.forceValid);
    EXPECT_FLOAT_EQ(first.rawForce, -100);
    EXPECT_FLOAT_EQ(first.filteredForce, -100);
    const auto out = activate();
    EXPECT_EQ(out.blockers, 0);
    EXPECT_GT(out.filtered[0], 0);
    EXPECT_FLOAT_EQ(out.filteredForce, -100);
    input.lateralForce = 0;
    EXPECT_TRUE(tick().forceValid); // Zero lateral load is valid, not missing data.
}

TEST_F(VtolWeathervane, ForceInvalidationDoesNotChangeAnyTiltCandidateOrTimer)
{
    vtolWeathervaneState_t reference = {};
    for (unsigned i = 0; i < 800; i++) {
        tilt(i % 70 < 35 ? 60 : -60, 40);
        input.session = i < 400 ? 1 : 2;
        input.blockers = i % 99 == 0 ? VTOL_WV_BLOCK_CAPTURE : 0;
        input.pilotYawAccepted = i == 350;
        input.lateralForceValid = i % 3 != 0;
        input.lateralForce = i % 2 ? std::numeric_limits<float>::quiet_NaN() : -200;
        const auto actual = tick();
        auto referenceInput = input;
        referenceInput.lateralForceValid = true;
        referenceInput.lateralForce = 50;
        const auto expected = vtolWeathervaneUpdate(&reference, &referenceInput, now);
        EXPECT_EQ(actual.blockers, expected.blockers);
        EXPECT_EQ(actual.activeMs, expected.activeMs);
        for (unsigned axis = 0; axis < 2; axis++) {
            EXPECT_FLOAT_EQ(actual.raw[axis], expected.raw[axis]);
            EXPECT_FLOAT_EQ(actual.filtered[axis], expected.filtered[axis]);
        }
    }
}

TEST_F(VtolWeathervane, InvalidForceClearsOnlyForceAndReacquiresWithoutOldHistory)
{
    for (float invalid : {std::numeric_limits<float>::quiet_NaN(),
            std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
            std::numeric_limits<float>::max(), -32768.0f}) {
        input.lateralForce = 100;
        activate();
        input.lateralForce = invalid;
        const auto out = tick();
        EXPECT_FALSE(out.forceValid);
        EXPECT_EQ(out.rawForce, 0);
        EXPECT_EQ(out.filteredForce, 0);
        EXPECT_FALSE(state.forceInitialized);
        EXPECT_EQ(out.blockers, 0);
        EXPECT_GT(out.filtered[0], 0);
        input.lateralForce = -100;
        EXPECT_FLOAT_EQ(tick().filteredForce, -100);
    }
    input.lateralForceValid = false;
    EXPECT_FALSE(tick().forceValid);
    EXPECT_EQ(state.filteredForce, 0);
    input.lateralForceValid = true;
    for (float limit : {-32767.0f, 32767.0f}) {
        input.lateralForce = limit;
        const auto out = tick();
        EXPECT_TRUE(out.forceValid);
        EXPECT_TRUE(std::isfinite(out.filteredForce));
    }
}

TEST_F(VtolWeathervane, ForceFilterIsTimeBasedAndDoesNotEraseRealSignCrossings)
{
    tick(0);
    input.lateralForce = -100;
    const auto out = tick(100);
    EXPECT_NEAR(out.filteredForce, 100 + (100.0f / 600.0f) * (-200), 0.0001f);
    // Unlike a command, measured force is allowed to retain filter lag across zero.
    EXPECT_GT(out.filteredForce, 0);
    EXPECT_LT(out.rawForce, 0);
    EXPECT_FLOAT_EQ(tick(0).filteredForce, out.filteredForce);
}

TEST_F(VtolWeathervane, ForceDoesNotSurviveMovementGapOwnerChangeOrExit)
{
    activate();
    input.actualVelocity[0] = 100;
    EXPECT_FALSE(tick().forceValid);
    EXPECT_FALSE(state.forceInitialized);
    input.actualVelocity[0] = 0;
    input.lateralForce = -100;
    EXPECT_FLOAT_EQ(tick().filteredForce, -100);
    EXPECT_FALSE(tick(251).forceValid);
    input.lateralForce = 200;
    EXPECT_FLOAT_EQ(tick().filteredForce, 200);
    input.session = 2;
    input.lateralForce = -200;
    EXPECT_FLOAT_EQ(tick().filteredForce, -200);
    input.session = 0;
    EXPECT_FALSE(tick().forceValid);
    EXPECT_EQ(state.filteredForce, 0);
}

TEST_F(VtolWeathervane, ForceRespectsLatchedPilotCancellationAndClockWrap)
{
    now = UINT32_MAX - 100;
    activate();
    input.pilotYawAccepted = true;
    EXPECT_FALSE(tick().forceValid);
    input.pilotYawAccepted = false;
    EXPECT_FALSE(activate().forceValid);
    input.session = 2;
    input.lateralForce = -200;
    EXPECT_FLOAT_EQ(tick().filteredForce, -200);
}

TEST_F(VtolWeathervane, ForceFilteringIsApproximatelyLoopRateIndependent)
{
    auto response = [this](unsigned step) {
        state = {};
        input.lateralForce = 0;
        tick(0);
        input.lateralForce = 100;
        for (unsigned elapsed = 0; elapsed < 1000; elapsed += step) {
            tick(step);
        }
        return state.filteredForce;
    };
    const float fast = response(1);
    for (unsigned step : {10, 20, 100}) {
        EXPECT_NEAR(response(step), fast, 3.0f);
    }
}

TEST_F(VtolWeathervane, ForceStatusReportsSimultaneousReasonsAndClearsImmediately)
{
    float acceleration[3] = {0, 100, 980};
    EXPECT_EQ(vtolWeathervaneForceStatus(true, false, acceleration), 0U);
    EXPECT_EQ(vtolWeathervaneForceStatus(false, true, acceleration),
        VTOL_WV_STATUS_IMU_NOT_READY | VTOL_WV_STATUS_ACC_CLIPPED);
    for (unsigned axis = 0; axis < 3; axis++) {
        const float saved = acceleration[axis];
        for (float bad : {std::numeric_limits<float>::quiet_NaN(),
                std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()}) {
            acceleration[axis] = bad;
            EXPECT_EQ(vtolWeathervaneForceStatus(false, true, acceleration),
                VTOL_WV_STATUS_IMU_NOT_READY | VTOL_WV_STATUS_ACC_CLIPPED | VTOL_WV_STATUS_ACC_NONFINITE);
        }
        acceleration[axis] = saved;
        EXPECT_EQ(vtolWeathervaneForceStatus(true, false, acceleration), 0U);
    }
    for (float limit : {-32767.0f, 32767.0f}) {
        acceleration[1] = limit;
        EXPECT_EQ(vtolWeathervaneForceStatus(true, false, acceleration), 0U);
        acceleration[1] = limit * 2;
        EXPECT_EQ(vtolWeathervaneForceStatus(true, false, acceleration), VTOL_WV_STATUS_FORCE_RANGE);
    }
    acceleration[0] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(vtolWeathervaneForceStatus(true, false, acceleration),
        VTOL_WV_STATUS_ACC_NONFINITE | VTOL_WV_STATUS_FORCE_RANGE);
}

TEST_F(VtolWeathervane, ForceReasonCollectionPreservesPreviousAvailabilityPolicy)
{
    for (bool ready : {false, true}) {
        for (bool clipped : {false, true}) {
            for (float lateral : {0.0f, -100.0f, 32768.0f, std::numeric_limits<float>::quiet_NaN()}) {
                for (float vertical : {980.0f, std::numeric_limits<float>::infinity()}) {
                    float acceleration[3] = {0, lateral, vertical};
                    const auto status = vtolWeathervaneForceStatus(ready, clipped, acceleration);
                    auto oldInput = input;
                    oldInput.lateralForce = lateral;
                    oldInput.lateralForceValid = ready && !clipped && std::isfinite(lateral) && std::isfinite(vertical);
                    auto newInput = oldInput;
                    newInput.lateralForceValid = status == 0;
                    vtolWeathervaneState_t oldState = {}, newState = {};
                    for (uint32_t t = 0; t <= 3000; t += 10) {
                        const auto oldOut = vtolWeathervaneUpdate(&oldState, &oldInput, t);
                        const auto newOut = vtolWeathervaneUpdate(&newState, &newInput, t);
                        EXPECT_EQ(oldOut.blockers, newOut.blockers);
                        EXPECT_EQ(oldOut.activeMs, newOut.activeMs);
                        EXPECT_EQ(oldOut.forceValid, newOut.forceValid);
                        EXPECT_FLOAT_EQ(oldOut.rawForce, newOut.rawForce);
                        EXPECT_FLOAT_EQ(oldOut.filteredForce, newOut.filteredForce);
                        for (unsigned axis = 0; axis < 2; axis++) {
                            EXPECT_FLOAT_EQ(oldOut.raw[axis], newOut.raw[axis]);
                            EXPECT_FLOAT_EQ(oldOut.filtered[axis], newOut.filtered[axis]);
                        }
                    }
                }
            }
        }
    }
}

TEST_F(VtolWeathervane, WindStatusDistinguishesUnavailableInvalidAndValidWithoutStrengthPolicy)
{
    EXPECT_EQ(vtolWeathervaneWindStatus(false, true, 100, 200), 0U);
    EXPECT_EQ(vtolWeathervaneWindStatus(true, false, 100, 200), VTOL_WV_STATUS_WIND_AVAILABLE);
    EXPECT_EQ(vtolWeathervaneWindStatus(true, true, 100, -200),
        VTOL_WV_STATUS_WIND_AVAILABLE | VTOL_WV_STATUS_WIND_VALID);
    // A qualified zero vector is not a usable bearing, but diagnostics must not invent a threshold.
    EXPECT_EQ(vtolWeathervaneWindStatus(true, true, 0, 0),
        VTOL_WV_STATUS_WIND_AVAILABLE | VTOL_WV_STATUS_WIND_VALID);
    for (float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        EXPECT_EQ(vtolWeathervaneWindStatus(true, true, bad, 100), VTOL_WV_STATUS_WIND_AVAILABLE);
        EXPECT_EQ(vtolWeathervaneWindStatus(true, true, 100, bad), VTOL_WV_STATUS_WIND_AVAILABLE);
    }
}

TEST_F(VtolWeathervane, CaptureSourcesCanOverlapAndDoNotLatchAfterExit)
{
    auto out = activate();
    for (unsigned combination = 0; combination < 8; combination++) {
        const uint32_t status = vtolWeathervaneCaptureStatus(combination & 1, combination & 2, combination & 4);
        EXPECT_EQ(bool(status & VTOL_WV_STATUS_RTH_CAPTURE), bool(combination & 1));
        EXPECT_EQ(bool(status & VTOL_WV_STATUS_MISSION_CAPTURE), bool(combination & 2));
        EXPECT_EQ(bool(status & VTOL_WV_STATUS_PROTECTION_CAPTURE), bool(combination & 4));
        EXPECT_EQ(vtolWeathervaneDebugFlags(&out, status) & 0xFFFU, out.blockers);
    }
    EXPECT_EQ(vtolWeathervaneCaptureStatus(false, false, false), 0U);
    EXPECT_EQ(vtolWeathervaneDebugFlags(&out, 0), 0U);
}

TEST_F(VtolWeathervane, DebugStatusCannotInjectBlockersOrModifyObserverOutputs)
{
    const auto out = activate();
    vtolWeathervaneOutput_t before;
    std::memcpy(&before, &out, sizeof(out));
    for (unsigned bit = 0; bit < 32; bit++) {
        const auto flags = vtolWeathervaneDebugFlags(&out, 1U << bit);
        EXPECT_EQ(flags & 0xFFFU, out.blockers);
        EXPECT_EQ(flags & VTOL_WV_STATUS_FORCE_UNAVAILABLE, 0U);
    }
    EXPECT_EQ(std::memcmp(&before, &out, sizeof(out)), 0);
    EXPECT_EQ(vtolWeathervaneDebugFlags(&out, UINT32_MAX), VTOL_WV_OBSERVATION_STATUS_MASK);
    EXPECT_EQ(tick().activeMs, VTOL_WV_ACTIVATION_TIME_MS);
}

TEST_F(VtolWeathervane, BlockedForceIsDistinctFromSensorFailureAndValidZero)
{
    input.blockers = VTOL_WV_BLOCK_CAPTURE;
    auto out = tick();
    const auto captureStatus = vtolWeathervaneCaptureStatus(true, false, false);
    EXPECT_EQ(vtolWeathervaneDebugFlags(&out, captureStatus),
        VTOL_WV_BLOCK_CAPTURE | VTOL_WV_STATUS_RTH_CAPTURE | VTOL_WV_STATUS_FORCE_UNAVAILABLE);
    const float acceleration[3] = {0, 100, 980};
    const auto badSensor = vtolWeathervaneForceStatus(true, true, acceleration);
    EXPECT_EQ(vtolWeathervaneDebugFlags(&out, captureStatus | badSensor),
        VTOL_WV_BLOCK_CAPTURE | VTOL_WV_STATUS_RTH_CAPTURE | VTOL_WV_STATUS_FORCE_UNAVAILABLE | VTOL_WV_STATUS_ACC_CLIPPED);
    input.blockers = 0;
    input.lateralForce = 0;
    out = tick();
    EXPECT_EQ(vtolWeathervaneDebugFlags(&out, 0), VTOL_WV_BLOCK_ACTIVATION);
    EXPECT_FLOAT_EQ(out.rawForce, 0);
    EXPECT_TRUE(out.forceValid);
}
