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

#include <cstdint>
#include <cstring>

extern "C" {
    #include "platform.h"

    #include "drivers/persistent.h"
    #include "drivers/pwm_mapping.h"
    #include "drivers/timer.h"

    #include "fc/runtime_config.h"

    #include "flight/servo_tester.h"
    #include "flight/servos.h"

    #include "io/servo_sbus.h"

    extern bool servoTesterActive;
    extern uint8_t pwmOutputCount;
    extern uint8_t sbusChannelCount;

    uint32_t armingFlags;
    servoConfig_t servoConfig_System;

    static uint32_t resetReason;
    static int resetReasonWrites;
    static bool sbusPortOpens;
    static int sbusUpdates;
    static uint8_t sbusLastIndex;
    static uint16_t sbusLastValue;
    static int padWrites;
    static uint8_t padLastIndex;
    static uint16_t padLastValue;

    uint32_t persistentObjectRead(persistentObjectId_e id)
    {
        return id == PERSISTENT_OBJECT_RESET_REASON ? resetReason : 0;
    }

    void persistentObjectWrite(persistentObjectId_e id, uint32_t value)
    {
        if (id == PERSISTENT_OBJECT_RESET_REASON) {
            resetReason = value;
            resetReasonWrites++;
        }
    }

    bool sbusServoInitialize(void)
    {
        return sbusPortOpens;
    }

    void sbusServoUpdate(uint8_t index, uint16_t value)
    {
        sbusUpdates++;
        sbusLastIndex = index;
        sbusLastValue = value;
    }

    void pwmWriteServoTesterPulse(uint8_t index, uint16_t value)
    {
        padWrites++;
        padLastIndex = index;
        padLastValue = value;
    }
}

#include "unittest_macros.h"
#include "gtest/gtest.h"

class ServoTesterTest : public ::testing::Test {
protected:
    void SetUp() override {
        servoTesterActive = false;
        pwmOutputCount = 0;
        sbusChannelCount = 0;
        armingFlags = 0;
        memset(&servoConfig_System, 0, sizeof(servoConfig_System));
        resetReason = 0;
        resetReasonWrites = 0;
        sbusPortOpens = false;
        sbusUpdates = 0;
        sbusLastIndex = 0xFF;
        sbusLastValue = 0xFFFF;
        padWrites = 0;
        padLastIndex = 0xFF;
        padLastValue = 0xFFFF;
    }

    void bootIntoTester() {
        resetReason = 7;
        servoTesterCheckBootRequest();
    }
};

TEST_F(ServoTesterTest, NormalBootLeavesTesterOff)
{
    servoTesterCheckBootRequest();

    EXPECT_FALSE(isServoTesterActive());
    EXPECT_EQ(0u, armingFlags);
    EXPECT_EQ(0, resetReasonWrites);
    EXPECT_EQ(0, servoTesterGetChannelCount());
    EXPECT_FALSE(isServoTesterPulseValid(0, 1500));
}

TEST_F(ServoTesterTest, OtherResetReasonIsLeftForItsOwner)
{
    resetReason = 2;    // MSC request, read later in init
    servoTesterCheckBootRequest();

    EXPECT_FALSE(isServoTesterActive());
    EXPECT_EQ(2u, resetReason);
    EXPECT_EQ(0, resetReasonWrites);
}

TEST_F(ServoTesterTest, TesterBootClearsRequestAndBlocksArming)
{
    bootIntoTester();

    EXPECT_TRUE(isServoTesterActive());
    EXPECT_EQ(0u, resetReason);
    EXPECT_EQ(1, resetReasonWrites);
    EXPECT_EQ(1u << 17, armingFlags);
    EXPECT_TRUE(armingFlags & ARMING_DISABLED_ALL_FLAGS);
}

TEST_F(ServoTesterTest, FirstTwoOutputsAreNeverUsed)
{
    EXPECT_FALSE(isServoTesterOutputAllowed(0, TIM_USE_SERVO, false));
    EXPECT_FALSE(isServoTesterOutputAllowed(1, TIM_USE_SERVO, false));
    EXPECT_FALSE(isServoTesterOutputAllowed(2, TIM_USE_MOTOR | TIM_USE_SERVO, false));
    EXPECT_TRUE(isServoTesterOutputAllowed(3, TIM_USE_MOTOR | TIM_USE_SERVO, false));
    EXPECT_TRUE(isServoTesterOutputAllowed(255, TIM_USE_SERVO, false));
}

TEST_F(ServoTesterTest, PadsOnMotorTimersAreNeverUsed)
{
    EXPECT_FALSE(isServoTesterOutputAllowed(3, TIM_USE_SERVO, true));
    EXPECT_FALSE(isServoTesterOutputAllowed(8, TIM_USE_MOTOR | TIM_USE_SERVO, true));
}

TEST_F(ServoTesterTest, PadsWithoutServoUseAreNeverUsed)
{
    EXPECT_FALSE(isServoTesterOutputAllowed(3, TIM_USE_MOTOR, false));
    EXPECT_FALSE(isServoTesterOutputAllowed(3, TIM_USE_LED, false));
    EXPECT_FALSE(isServoTesterOutputAllowed(3, TIM_USE_BEEPER, false));
    EXPECT_FALSE(isServoTesterOutputAllowed(3, TIM_USE_PINIO, false));
    EXPECT_FALSE(isServoTesterOutputAllowed(3, TIM_USE_ANY, false));
}

TEST_F(ServoTesterTest, PadsAreListedInOrderWithNumber)
{
    bootIntoTester();
    servoTesterAddPwmOutput(3);
    servoTesterAddPwmOutput(4);
    servoTesterAddPwmOutput(6);

    ASSERT_EQ(3, servoTesterGetChannelCount());

    servoTesterChannel_t channel = servoTesterGetChannel(0);
    EXPECT_EQ(SERVO_TESTER_OUTPUT_PWM, channel.type);
    EXPECT_EQ(3, channel.number);

    channel = servoTesterGetChannel(2);
    EXPECT_EQ(SERVO_TESTER_OUTPUT_PWM, channel.type);
    EXPECT_EQ(6, channel.number);
}

TEST_F(ServoTesterTest, SbusChannelsFollowThePadsWhenSbusIsSetUp)
{
    bootIntoTester();
    servoTesterAddPwmOutput(3);
    servoConfig_System.servo_protocol = SERVO_TYPE_SBUS;
    sbusPortOpens = true;

    servoTesterInit();

    ASSERT_EQ(1 + 16, servoTesterGetChannelCount());
    servoTesterChannel_t channel = servoTesterGetChannel(1);
    EXPECT_EQ(SERVO_TESTER_OUTPUT_SBUS, channel.type);
    EXPECT_EQ(1, channel.number);
    channel = servoTesterGetChannel(16);
    EXPECT_EQ(SERVO_TESTER_OUTPUT_SBUS, channel.type);
    EXPECT_EQ(16, channel.number);
}

TEST_F(ServoTesterTest, SbusAndPwmProtocolAlsoOffersSbus)
{
    bootIntoTester();
    servoConfig_System.servo_protocol = SERVO_TYPE_SBUS_PWM;
    sbusPortOpens = true;

    servoTesterInit();

    EXPECT_EQ(16, servoTesterGetChannelCount());
}

TEST_F(ServoTesterTest, NoSbusChannelsWithoutSbusSetUp)
{
    bootIntoTester();
    servoConfig_System.servo_protocol = SERVO_TYPE_PWM;
    sbusPortOpens = true;
    servoTesterInit();
    EXPECT_EQ(0, servoTesterGetChannelCount());

    servoConfig_System.servo_protocol = SERVO_TYPE_SBUS;
    sbusPortOpens = false;     // no port with the servo serial function
    servoTesterInit();
    EXPECT_EQ(0, servoTesterGetChannelCount());
}

TEST_F(ServoTesterTest, NormalModeNeverOpensSbus)
{
    servoConfig_System.servo_protocol = SERVO_TYPE_SBUS;
    sbusPortOpens = true;

    servoTesterInit();

    EXPECT_EQ(0, servoTesterGetChannelCount());
}

TEST_F(ServoTesterTest, PadPulseRange)
{
    bootIntoTester();
    servoTesterAddPwmOutput(3);

    EXPECT_TRUE(isServoTesterPulseValid(0, 0));
    EXPECT_FALSE(isServoTesterPulseValid(0, 1));
    EXPECT_FALSE(isServoTesterPulseValid(0, 499));
    EXPECT_TRUE(isServoTesterPulseValid(0, 500));
    EXPECT_TRUE(isServoTesterPulseValid(0, 1500));
    EXPECT_TRUE(isServoTesterPulseValid(0, 2500));
    EXPECT_FALSE(isServoTesterPulseValid(0, 2501));
    EXPECT_FALSE(isServoTesterPulseValid(0, 65535));
}

TEST_F(ServoTesterTest, ChannelOutsideTheListIsRejected)
{
    bootIntoTester();
    servoTesterAddPwmOutput(3);

    EXPECT_FALSE(isServoTesterPulseValid(1, 1500));
    EXPECT_FALSE(isServoTesterPulseValid(255, 1500));
}

TEST_F(ServoTesterTest, SbusChannelNeedsAPulse)
{
    bootIntoTester();
    servoTesterAddPwmOutput(3);
    servoConfig_System.servo_protocol = SERVO_TYPE_SBUS;
    sbusPortOpens = true;
    servoTesterInit();

    EXPECT_FALSE(isServoTesterPulseValid(1, 0));
    EXPECT_FALSE(isServoTesterPulseValid(1, 499));
    EXPECT_TRUE(isServoTesterPulseValid(1, 500));
    EXPECT_TRUE(isServoTesterPulseValid(16, 2500));
    EXPECT_FALSE(isServoTesterPulseValid(16, 2501));
    EXPECT_FALSE(isServoTesterPulseValid(17, 1500));
}

TEST_F(ServoTesterTest, PadPulseGoesToItsServoPort)
{
    bootIntoTester();
    servoTesterAddPwmOutput(3);
    servoTesterAddPwmOutput(6);

    servoTesterSetPulse(1, 2345);

    EXPECT_EQ(1, padWrites);
    EXPECT_EQ(1, padLastIndex);
    EXPECT_EQ(2345, padLastValue);
    EXPECT_EQ(0, sbusUpdates);
}

TEST_F(ServoTesterTest, SbusPulseGoesToItsChannel)
{
    bootIntoTester();
    servoTesterAddPwmOutput(3);
    servoTesterAddPwmOutput(4);
    servoConfig_System.servo_protocol = SERVO_TYPE_SBUS;
    sbusPortOpens = true;
    servoTesterInit();

    servoTesterSetPulse(2 + 5, 1234);

    EXPECT_EQ(1, sbusUpdates);
    EXPECT_EQ(5, sbusLastIndex);
    EXPECT_EQ(0, padWrites);
    EXPECT_EQ(1234, sbusLastValue);
}

TEST_F(ServoTesterTest, InvalidPulseIsNotWritten)
{
    bootIntoTester();
    servoConfig_System.servo_protocol = SERVO_TYPE_SBUS;
    sbusPortOpens = true;
    servoTesterInit();

    servoTesterSetPulse(0, 0);
    servoTesterSetPulse(0, 3000);
    servoTesterSetPulse(16, 1500);

    EXPECT_EQ(0, sbusUpdates);
}
