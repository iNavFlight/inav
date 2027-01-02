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
 * Non-blocking BMP085 / BMP180 measurement cycle
 * (drivers/barometer/barometer_bmp085.c, sensors/barometer.c).
 *
 * The real driver and the real baroUpdate() are linked against a fake bus that
 * models the chip: the ADC output register holds the result of the last
 * conversion whose trigger write reached the chip. Detection and the
 * calibration PROM read use blocking calls; the periodic path must use only
 * the non-blocking ones, leave the task while a transfer is on the bus, retry
 * a refused start, and never publish a sample whose trigger or read failed.
 */

#include <cmath>
#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"

extern "C" {
    #include "platform.h"

    #include "common/time.h"
    #include "drivers/bus.h"
    #include "drivers/barometer/barometer.h"
    #include "drivers/barometer/barometer_bmp085.h"
    #include "sensors/barometer.h"
    #include "sensors/sensors.h"

    uint8_t requestedSensors[SENSOR_INDEX_COUNT];
    uint8_t detectedSensors[SENSOR_INDEX_COUNT];
    uint32_t armingFlags = 0;
}

#define BMP085_REG_CHIP_ID      0xD0
#define BMP085_REG_PROM         0xAA
#define BMP085_REG_CTRL_MEAS    0xF4
#define BMP085_REG_ADC_OUT      0xF6
#define BMP085_CMD_T            0x2E
#define BMP085_CMD_P_OSS3       (0x34 + (3 << 6))

#define UT_DELAY_US             6000
#define UP_DELAY_US             27000
#define STEP_DELAY_US           1000

// Datasheet example: UT 27898 and UP 271097 (OSS 3) give 15.0 C and 99998 Pa with these coefficients
#define SAMPLE_UT               27898
#define SAMPLE_UP_OSS3          271097
#define SAMPLE_TEMPERATURE      1500
#define SAMPLE_PRESSURE         99998

static const int16_t calibration[11] = { 408, -72, -14383, 32741, 32757, 23153, 6190, 4, -32767, -8711, 2868 };

typedef enum {
    CONVERSION_NONE,
    CONVERSION_T,
    CONVERSION_P,
} conversion_e;

static busDevice_t fakeBusDevice;

static bool chipPresent;                // the chip acknowledges its address
static bool promFails;                  // the blocking PROM read is not acknowledged
static uint16_t chipUt;
static uint32_t chipUp;
static conversion_e adcContent;         // conversion held by the ADC output register

static bool fakeBusTaken;               // another device holds the bus: start calls are refused
static int fakeBusyPolls;               // busIsBusy() reports the transfer on the bus this many more times

static bool transferPending;
static bool pendingIsWrite;
static uint8_t pendingCommand;
static uint8_t *pendingBuffer;
static uint8_t pendingLength;
static bool pendingFails;

static int deInitCalls;
static int blockingCalls;               // busRead() / busReadBuf() / busWrite() calls
static int writeStarts;
static int readStarts;
static int refusedStarts;

extern "C" {
    void delay(timeMs_t) {}
    timeMs_t millis(void) { return 0; }

    busDevice_t *busDeviceInit(busType_e, devHardwareType_e hw, uint8_t tag, resourceOwner_e owner)
    {
        EXPECT_EQ(DEVHW_BMP085, hw);
        EXPECT_EQ(0, tag);
        EXPECT_EQ(OWNER_BARO, owner);
        return &fakeBusDevice;
    }

    void busDeviceDeInit(busDevice_t *dev)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        deInitCalls++;
    }

    bool busRead(const busDevice_t *dev, uint8_t reg, uint8_t *data)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        EXPECT_EQ(BMP085_REG_CHIP_ID, reg);
        blockingCalls++;
        if (!chipPresent) {
            return false;
        }
        *data = 0x55;
        return true;
    }

    bool busReadBuf(const busDevice_t *dev, uint8_t reg, uint8_t *data, uint8_t length)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        EXPECT_EQ(BMP085_REG_PROM, reg);
        EXPECT_EQ(22, length);
        blockingCalls++;
        if (!chipPresent || promFails) {
            return false;
        }
        for (int i = 0; i < 11; i++) {
            data[2 * i] = (uint16_t)calibration[i] >> 8;
            data[2 * i + 1] = (uint16_t)calibration[i] & 0xFF;
        }
        return true;
    }

    bool busWrite(const busDevice_t *, uint8_t, uint8_t)
    {
        blockingCalls++;
        return false;
    }

    static bool startTransfer(void)
    {
        EXPECT_FALSE(transferPending);          // one outstanding transfer at a time
        if (fakeBusTaken) {
            refusedStarts++;
            return false;
        }
        transferPending = true;
        pendingFails = !chipPresent;
        return true;
    }

    bool busWriteStart(const busDevice_t *dev, uint8_t reg, uint8_t data)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        EXPECT_EQ(BMP085_REG_CTRL_MEAS, reg);
        if (!startTransfer()) {
            return false;
        }
        writeStarts++;
        pendingIsWrite = true;
        pendingCommand = data;
        return true;
    }

    bool busReadBufStart(const busDevice_t *dev, uint8_t reg, uint8_t *data, uint8_t length)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        EXPECT_EQ(BMP085_REG_ADC_OUT, reg);
        if (!startTransfer()) {
            return false;
        }
        readStarts++;
        pendingIsWrite = false;
        pendingBuffer = data;
        pendingLength = length;
        return true;
    }

    // Ends the transfer on the first poll past fakeBusyPolls; a failed one leaves chip and buffer alone
    bool busIsBusy(const busDevice_t *dev, bool *error)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        *error = false;
        if (!transferPending) {
            return false;
        }
        if (fakeBusyPolls > 0) {
            fakeBusyPolls--;
            return true;
        }
        transferPending = false;
        if (pendingFails) {
            *error = true;
            return false;
        }

        if (pendingIsWrite) {
            if (pendingCommand == BMP085_CMD_T) {
                adcContent = CONVERSION_T;
            } else {
                EXPECT_EQ(BMP085_CMD_P_OSS3, pendingCommand);
                adcContent = CONVERSION_P;
            }
        } else {
            uint8_t adc[3] = { 0, 0, 0 };
            if (adcContent == CONVERSION_T) {
                adc[0] = chipUt >> 8;
                adc[1] = chipUt & 0xFF;
            } else if (adcContent == CONVERSION_P) {
                const uint32_t raw = chipUp << (8 - 3);
                adc[0] = raw >> 16;
                adc[1] = (raw >> 8) & 0xFF;
                adc[2] = raw & 0xFF;
            }
            memcpy(pendingBuffer, adc, pendingLength);
        }
        return false;
    }

    // Link surface of sensors/barometer.c that this test never reaches
    bool sensors(uint32_t) { return true; }
    void sensorsSet(uint32_t) {}
    void sensorsClear(uint32_t) {}
    float applySensorTempCompensation(int16_t, float, sensorIndex_e) { return 0.0f; }
    float _logf(float x) { return logf(x); }
}

class Bmp085Async : public ::testing::Test {
protected:
    void SetUp() override {
        chipPresent = true;
        promFails = false;
        chipUt = SAMPLE_UT;
        chipUp = SAMPLE_UP_OSS3;
        fakeBusTaken = false;
        fakeBusyPolls = 0;
        transferPending = false;
        adcContent = CONVERSION_NONE;

        memset(&baro, 0, sizeof(baro));
        ASSERT_TRUE(bmp085Detect(&baro.dev));

        // baroUpdate() keeps its state between tests: run to a sample, the next temperature trigger is then on the bus
        ASSERT_TRUE(runUntilSample(100));
        resetCounters();
    }

    void resetCounters() {
        deInitCalls = 0;
        blockingCalls = 0;
        writeStarts = 0;
        readStarts = 0;
        refusedStarts = 0;
    }

    // The transfer currently on the bus is not acknowledged
    void failTransferOnTheBus() {
        ASSERT_TRUE(transferPending);
        pendingFails = true;
    }

    uint32_t step(bool *sample) {
        return baroUpdate(sample);
    }

    bool runUntilSample(int maxCalls) {
        for (int i = 0; i < maxCalls; i++) {
            bool sample;
            step(&sample);
            if (sample) {
                return true;
            }
        }
        return false;
    }
};

TEST_F(Bmp085Async, DetectionUsesBlockingReadsAndInstallsNonBlockingHooks)
{
    baroDev_t dev;
    memset(&dev, 0, sizeof(dev));

    ASSERT_TRUE(bmp085Detect(&dev));
    EXPECT_GT(blockingCalls, 0);
    EXPECT_EQ(0, writeStarts + readStarts);
    EXPECT_NE(nullptr, dev.read_ut);
    EXPECT_NE(nullptr, dev.read_up);
    EXPECT_FALSE(dev.combined_read);
    EXPECT_EQ(UT_DELAY_US, dev.ut_delay);
    EXPECT_EQ(UP_DELAY_US, dev.up_delay);
}

TEST_F(Bmp085Async, DetectionFailsWithoutChip)
{
    baroDev_t dev;
    memset(&dev, 0, sizeof(dev));
    chipPresent = false;

    EXPECT_FALSE(bmp085Detect(&dev));
    EXPECT_EQ(1, deInitCalls);
}

TEST_F(Bmp085Async, DetectionFailsWhenCalibrationReadIsNotAcknowledged)
{
    baroDev_t dev;
    memset(&dev, 0, sizeof(dev));
    promFails = true;

    EXPECT_FALSE(bmp085Detect(&dev));
    EXPECT_EQ(1, deInitCalls);
}

TEST_F(Bmp085Async, CycleMatchesDatasheetExample)
{
    baro.baroPressure = 0;
    baro.baroTemperature = 0;

    ASSERT_TRUE(runUntilSample(100));

    EXPECT_EQ(SAMPLE_PRESSURE, baro.baroPressure);
    EXPECT_EQ(SAMPLE_TEMPERATURE, baro.baroTemperature);
}

TEST_F(Bmp085Async, PeriodicPathDoesNotBlock)
{
    for (int i = 0; i < 5; i++) {
        ASSERT_TRUE(runUntilSample(100));
    }

    EXPECT_EQ(0, blockingCalls);
    EXPECT_EQ(10, writeStarts);         // a temperature and a pressure trigger per sample
    EXPECT_EQ(10, readStarts);
}

TEST_F(Bmp085Async, DelaysFollowConversionTimes)
{
    bool sample;

    // The temperature trigger from SetUp() is on the bus, the conversion time has passed
    EXPECT_EQ((uint32_t)STEP_DELAY_US, step(&sample));     // trigger confirmed, temperature read started
    EXPECT_FALSE(sample);
    EXPECT_EQ((uint32_t)UP_DELAY_US, step(&sample));       // temperature parsed, pressure trigger started
    EXPECT_FALSE(sample);
    EXPECT_EQ((uint32_t)STEP_DELAY_US, step(&sample));     // pressure read started
    EXPECT_FALSE(sample);
    EXPECT_EQ((uint32_t)UT_DELAY_US, step(&sample));       // sample published, next temperature trigger started
    EXPECT_TRUE(sample);
}

TEST_F(Bmp085Async, WaitsForTransferOnTheBus)
{
    bool sample;

    step(&sample);                      // temperature read started
    fakeBusyPolls = 3;
    for (int i = 0; i < 3; i++) {
        EXPECT_EQ((uint32_t)STEP_DELAY_US, step(&sample));
        EXPECT_FALSE(sample);
    }
    EXPECT_EQ(1, readStarts);
    EXPECT_EQ((uint32_t)UP_DELAY_US, step(&sample));
}

TEST_F(Bmp085Async, RetriesRefusedStartWhileBusIsTaken)
{
    bool sample;

    fakeBusTaken = true;
    for (int i = 0; i < 5; i++) {
        EXPECT_EQ((uint32_t)STEP_DELAY_US, step(&sample));
        EXPECT_FALSE(sample);
    }
    EXPECT_EQ(5, refusedStarts);

    fakeBusTaken = false;
    ASSERT_TRUE(runUntilSample(100));
    EXPECT_EQ(SAMPLE_PRESSURE, baro.baroPressure);
}

TEST_F(Bmp085Async, FailedTemperatureTriggerRestartsPhase)
{
    bool sample;

    // The ADC register holds the pressure conversion of the last sample; the temperature trigger on the bus fails
    ASSERT_EQ(CONVERSION_P, adcContent);
    failTransferOnTheBus();

    EXPECT_EQ((uint32_t)UT_DELAY_US, step(&sample));       // phase restarted with a new trigger, nothing read
    EXPECT_FALSE(sample);
    EXPECT_EQ(1, writeStarts);
    EXPECT_EQ(0, readStarts);

    baro.baroTemperature = 0;
    ASSERT_TRUE(runUntilSample(100));
    EXPECT_EQ(SAMPLE_TEMPERATURE, baro.baroTemperature);
    EXPECT_EQ(SAMPLE_PRESSURE, baro.baroPressure);
}

TEST_F(Bmp085Async, FailedPressureTriggerRestartsPhase)
{
    bool sample;

    step(&sample);                                          // temperature read started
    EXPECT_EQ((uint32_t)UP_DELAY_US, step(&sample));       // temperature parsed, pressure trigger started
    // The ADC register still holds the temperature conversion, reading it now would publish it as pressure
    failTransferOnTheBus();
    resetCounters();

    EXPECT_EQ((uint32_t)UP_DELAY_US, step(&sample));       // phase restarted with a new trigger, nothing read
    EXPECT_FALSE(sample);
    EXPECT_EQ(1, writeStarts);
    EXPECT_EQ(0, readStarts);

    baro.baroPressure = 0;
    ASSERT_TRUE(runUntilSample(100));
    EXPECT_EQ(SAMPLE_PRESSURE, baro.baroPressure);
}

TEST_F(Bmp085Async, FailedReadRestartsPhaseAndPublishesNothing)
{
    bool sample;

    step(&sample);                      // temperature read started
    failTransferOnTheBus();
    resetCounters();
    baro.baroTemperature = 0;
    baro.baroPressure = 0;

    EXPECT_EQ((uint32_t)UT_DELAY_US, step(&sample));       // temperature phase restarted with a new trigger
    EXPECT_FALSE(sample);
    EXPECT_EQ(1, writeStarts);
    EXPECT_EQ(0, readStarts);

    ASSERT_TRUE(runUntilSample(100));
    EXPECT_EQ(SAMPLE_TEMPERATURE, baro.baroTemperature);
    EXPECT_EQ(SAMPLE_PRESSURE, baro.baroPressure);
}

TEST_F(Bmp085Async, UnpluggedSensorDoesNotHangAndRecovers)
{
    chipPresent = false;
    failTransferOnTheBus();
    baro.baroPressure = 0;

    for (int i = 0; i < 200; i++) {
        bool sample;
        EXPECT_GE(step(&sample), (uint32_t)STEP_DELAY_US);
        EXPECT_FALSE(sample);
    }
    EXPECT_EQ(0, baro.baroPressure);
    EXPECT_EQ(0, blockingCalls);
    EXPECT_EQ(0, readStarts);           // no failed trigger is followed by a read

    chipPresent = true;
    ASSERT_TRUE(runUntilSample(100));
    EXPECT_EQ(SAMPLE_PRESSURE, baro.baroPressure);
}

TEST_F(Bmp085Async, EveryCallReturnsADelay)
{
    // No call asks to be run again at once: at least the 1 ms step, so the scheduler is never spun on the bus
    for (int i = 0; i < 50; i++) {
        bool sample;
        EXPECT_GE(step(&sample), (uint32_t)STEP_DELAY_US);
    }
}
