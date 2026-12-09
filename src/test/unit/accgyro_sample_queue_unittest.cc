#include <gtest/gtest.h>

extern "C" {
#include "platform.h"
#include "common/log.h"
#include "drivers/sensor.h"
#include "drivers/accgyro/accgyro.h"
void _logf(logTopic_e, unsigned, const char *, ...) {}
}

TEST(GyroSampleQueue, EmptyReadDoesNotReplaceLastMeasurement)
{
    gyroDev_t gyro = {};
    gyro.gyroADCRaw[X] = 123;
    EXPECT_FALSE(gyroSamplePending(&gyro));
    EXPECT_FALSE(gyroSampleQueuePop(&gyro));
    EXPECT_FLOAT_EQ(123, gyro.gyroADCRaw[X]);
}

TEST(GyroSampleQueue, FullQueuePreservesOldestSamplesAcrossWraparound)
{
    gyroDev_t gyro = {};
    for (int cycle = 0; cycle < 20; cycle++) {
        for (int i = 0; i < GYRO_SAMPLE_QUEUE_LENGTH - 1; i++) {
            ASSERT_TRUE(gyroSampleQueuePush(&gyro, i, -i, cycle));
        }
        EXPECT_FALSE(gyroSampleQueuePush(&gyro, 100, 100, 100));
        for (int i = 0; i < GYRO_SAMPLE_QUEUE_LENGTH - 1; i++) {
            ASSERT_TRUE(gyroSamplePending(&gyro));
            ASSERT_TRUE(gyroSampleQueuePop(&gyro));
            EXPECT_FLOAT_EQ(i, gyro.gyroADCRaw[X]);
            EXPECT_FLOAT_EQ(-i, gyro.gyroADCRaw[Y]);
            EXPECT_FLOAT_EQ(cycle, gyro.gyroADCRaw[Z]);
        }
        EXPECT_FALSE(gyroSamplePending(&gyro));
        EXPECT_FALSE(gyroSampleQueuePop(&gyro));
    }
}

TEST(GyroSampleQueue, SecondaryGyroDoesNotOverwritePrimaryQueue)
{
    gyroDev_t primary = {};
    gyroDev_t secondary = {};
    ASSERT_TRUE(gyroSampleQueuePush(&primary, -32768, 0, 32767));
    ASSERT_TRUE(gyroSampleQueuePush(&secondary, 1, 2, 3));
    ASSERT_TRUE(gyroSampleQueuePop(&secondary));
    EXPECT_TRUE(gyroSamplePending(&primary));
    ASSERT_TRUE(gyroSampleQueuePop(&primary));
    EXPECT_FLOAT_EQ(-32768, primary.gyroADCRaw[X]);
    EXPECT_FLOAT_EQ(32767, primary.gyroADCRaw[Z]);
    EXPECT_FLOAT_EQ(1, secondary.gyroADCRaw[X]);
}
