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
 * A stuck non-blocking I2C transfer must be timed out from the start path of the STM32F7 register level driver.
 *
 * The REAL drivers/bus_i2c_stm32f7xx.c is compiled into this test (it is #included below, under a fake register
 * block and fake vendor/IO/NVIC/RCC symbols, nothing of it is copied). The transfer to address X is started and
 * then never progresses: no interrupt is delivered and nobody calls i2cBusy(). Other clients keep trying to
 * start transfers to address Y. After I2C_TIMEOUT of looks the peripheral has to be reinitialised, the failure
 * recorded for X and the new start has to go ahead.
 */

#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"

extern "C" {

// platform.h of the unit tests defines I2C_TypeDef as an empty placeholder, the driver needs the registers.
#define I2C_TypeDef unit_test_placeholder_I2C_TypeDef
#include "platform.h"
#undef I2C_TypeDef

typedef struct {
    volatile uint32_t CR1, CR2, OAR1, OAR2, TIMINGR, TIMEOUTR, ISR, ICR, PECR, RXDR, TXDR;
} I2C_TypeDef;

#define STM32F7
#define USE_I2C

// Register bits (RM0385)
#define I2C_CR1_PE          (1U << 0)
#define I2C_CR1_TXIE        (1U << 1)
#define I2C_CR1_RXIE        (1U << 2)
#define I2C_CR1_NACKIE      (1U << 4)
#define I2C_CR1_STOPIE      (1U << 5)
#define I2C_CR1_TCIE        (1U << 6)
#define I2C_CR1_ERRIE       (1U << 7)
#define I2C_CR2_RD_WRN      (1U << 10)
#define I2C_CR2_START       (1U << 13)
#define I2C_CR2_AUTOEND     (1U << 25)
#define I2C_CR2_NBYTES_Pos  16
#define I2C_ISR_TXIS        (1U << 1)
#define I2C_ISR_RXNE        (1U << 2)
#define I2C_ISR_NACKF       (1U << 4)
#define I2C_ISR_STOPF       (1U << 5)
#define I2C_ISR_TC          (1U << 6)
#define I2C_ISR_BERR        (1U << 8)
#define I2C_ISR_ARLO        (1U << 9)
#define I2C_ISR_OVR         (1U << 10)
#define I2C_ICR_NACKCF      (1U << 4)
#define I2C_ICR_STOPCF      (1U << 5)
#define I2C_ICR_BERRCF      (1U << 8)
#define I2C_ICR_ARLOCF      (1U << 9)
#define I2C_ICR_OVRCF       (1U << 10)

extern I2C_TypeDef fakeI2cRegs[4];
#define I2C1 (&fakeI2cRegs[0])
#define I2C2 (&fakeI2cRegs[1])
#define I2C3 (&fakeI2cRegs[2])
#define I2C4 (&fakeI2cRegs[3])

// Vendor / HAL names the driver and the headers it includes refer to
enum { I2C1_EV_IRQn = 1, I2C1_ER_IRQn, I2C2_EV_IRQn, I2C2_ER_IRQn, I2C3_EV_IRQn, I2C3_ER_IRQn, I2C4_EV_IRQn, I2C4_ER_IRQn };
#define GPIO_AF4_I2C1 4
#define GPIO_AF4_I2C2 4
#define GPIO_AF4_I2C3 4
#define GPIO_AF4_I2C4 4
#define RCC_APB1ENR_I2C1EN 1
#define RCC_APB1ENR_I2C2EN 2
#define RCC_APB1ENR_I2C3EN 3
#define RCC_APB1ENR_I2C4EN 4
#define GPIO_MODE_INPUT 0
#define GPIO_MODE_OUTPUT_PP 1
#define GPIO_MODE_OUTPUT_OD 2
#define GPIO_MODE_AF_PP 3
#define GPIO_MODE_AF_OD 4
#define GPIO_SPEED_FREQ_LOW 0
#define GPIO_SPEED_FREQ_HIGH 2
#define GPIO_SPEED_FREQ_VERY_HIGH 3
#define GPIO_NOPULL 0
#define GPIO_PULLUP 1
#define GPIO_PULLDOWN 2
#define __DMB() do { } while (0)

void HAL_NVIC_DisableIRQ(int);
void HAL_NVIC_EnableIRQ(int);
void HAL_NVIC_ClearPendingIRQ(int);
void HAL_NVIC_SetPriority(int, int, int);
uint32_t HAL_RCC_GetPCLK1Freq(void);

#include "build/debug.h"
#include "drivers/time.h"
#include "drivers/io.h"

/* ---- the driver under test ---- */
// It is C and is compiled here as C++ (with -fpermissive from CMakeLists.txt): the only thing C++ rejects is an
// uint8_t assigned to the I2CSpeed enum in i2cSetSpeed()
#include "drivers/bus_i2c_stm32f7xx.c"
/* ------------------------------- */

I2C_TypeDef fakeI2cRegs[4];
int32_t debug[DEBUG32_VALUE_COUNT];
uint8_t debugMode;

static timeUs_t fakeNowUs = 0;
static int nvicDisableCalls = 0;    // i2cInit() disables the ER and the EV interrupt: two calls per peripheral reinitialisation

timeUs_t micros(void) { return fakeNowUs; }
timeUs_t microsISR(void) { return fakeNowUs; }
void delayMicroseconds(timeUs_t) {}

void HAL_NVIC_DisableIRQ(int) { nvicDisableCalls++; }
void HAL_NVIC_EnableIRQ(int) {}
void HAL_NVIC_ClearPendingIRQ(int) {}
void HAL_NVIC_SetPriority(int, int, int) {}
uint32_t HAL_RCC_GetPCLK1Freq(void) { return 54000000; }

void RCC_ClockCmd(rccPeriphTag_t, FunctionalState) {}
IO_t IOGetByTag(ioTag_t) { return NULL; }
void IOInit(IO_t, resourceOwner_e, resourceType_e, uint8_t) {}
void IOConfigGPIO(IO_t, ioConfig_t) {}
void IOConfigGPIOAF(IO_t, ioConfig_t, uint8_t) {}
bool IORead(IO_t) { return true; }
void IOHi(IO_t) {}
void IOLo(IO_t) {}

}   // extern "C"

namespace {

const uint8_t ADDR_X = 0x1E;    // owner of the transfer that gets stuck
const uint8_t ADDR_Y = 0x68;    // client that keeps trying to start

class StuckTransferStartPath : public ::testing::Test {
protected:
    void SetUp() override
    {
        memset(fakeI2cRegs, 0, sizeof(fakeI2cRegs));
        fakeNowUs = 1000000;
        i2cInit(I2CDEV_1);                  // clean bus, initialized
        errorsBefore = i2cGetErrorCounter();
        initsBefore = nvicDisableCalls;
    }

    // Start a transfer to X that never progresses (no interrupt is delivered afterwards)
    void startStuckTransferToX(bool write = false)
    {
        static uint8_t buf[2];
        const bool started = write ? i2cWriteBufferStart(I2CDEV_1, ADDR_X, 0x10, 1, buf, false)
                                   : i2cReadStart(I2CDEV_1, ADDR_X, 0x10, 2, buf, false);
        ASSERT_TRUE(started);
    }

    // One look from another client at the given gap after the previous event
    bool tryStartY(uint32_t gapUs)
    {
        static uint8_t buf[2];
        fakeNowUs += gapUs;
        return i2cReadStart(I2CDEV_1, ADDR_Y, 0x20, 2, buf, false);
    }

    uint16_t errorsBefore = 0;
    int initsBefore = 0;
};

// After I2C_TIMEOUT (10 ms, a look counts at most 1 ms) of refused starts the stuck transfer is reset and the start goes ahead
TEST_F(StuckTransferStartPath, RefusedStartsTimeOutStuckTransfer)
{
    startStuckTransferToX();

    for (int look = 1; look <= 9; look++) {
        EXPECT_FALSE(tryStartY(1000)) << "look " << look;
    }
    EXPECT_EQ(errorsBefore, i2cGetErrorCounter());      // not yet
    EXPECT_EQ(initsBefore, nvicDisableCalls);

    EXPECT_TRUE(tryStartY(1000)) << "10th look: the stuck transfer is timed out and the start goes ahead";
    EXPECT_EQ(errorsBefore + 1, i2cGetErrorCounter());
    EXPECT_EQ(initsBefore + 2, nvicDisableCalls);

    // The failure was recorded for X (the owner never looked), Y's transfer is the pending one now
    bool error = false;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_X, &error));
    EXPECT_TRUE(error);
    EXPECT_TRUE(i2cBusy(I2CDEV_1, ADDR_Y, &error));
    EXPECT_FALSE(error);
}

// Looks that come closer together than the timeout, or one very late look, do not reset the peripheral early
TEST_F(StuckTransferStartPath, NoEarlyResetWhenLooksAreClose)
{
    startStuckTransferToX();

    // 500 looks 10 us apart: 5 ms of real time, 5 ms of counted time
    for (int look = 0; look < 500; look++) {
        EXPECT_FALSE(tryStartY(10));
    }
    EXPECT_EQ(errorsBefore, i2cGetErrorCounter());

    // 4 more looks at 1 ms: 9 ms counted in total
    for (int look = 0; look < 4; look++) {
        EXPECT_FALSE(tryStartY(1000));
    }
    EXPECT_EQ(errorsBefore, i2cGetErrorCounter());

    // A single look after a long pause (main loop busy elsewhere) counts as 1 ms only: 10 ms exactly -> resets
    EXPECT_TRUE(tryStartY(5000000));
    EXPECT_EQ(errorsBefore + 1, i2cGetErrorCounter());
}

TEST_F(StuckTransferStartPath, LongGapsCountOneMillisecondEach)
{
    startStuckTransferToX();

    for (int look = 1; look <= 9; look++) {
        EXPECT_FALSE(tryStartY(2000000)) << "look " << look;    // 2 s apart, still only 1 ms counted
    }
    EXPECT_EQ(errorsBefore, i2cGetErrorCounter());
    EXPECT_TRUE(tryStartY(2000000));
    EXPECT_EQ(errorsBefore + 1, i2cGetErrorCounter());
}

// A transfer that keeps moving is not reset, however many starts are refused meanwhile
TEST_F(StuckTransferStartPath, ProgressingTransferIsNotReset)
{
    static uint8_t buf[32];
    ASSERT_TRUE(i2cReadStart(I2CDEV_1, ADDR_X, 0x10, 20, buf, false));

    for (int look = 1; look <= 15; look++) {
        fakeI2cRegs[0].ISR = (look == 1) ? I2C_ISR_TXIS : I2C_ISR_RXNE;     // register byte out, then one data byte per look
        I2C1_EV_IRQHandler();
        EXPECT_FALSE(tryStartY(1000)) << "look " << look;
    }
    fakeI2cRegs[0].ISR = 0;
    EXPECT_EQ(errorsBefore, i2cGetErrorCounter());
    EXPECT_EQ(initsBefore, nvicDisableCalls);
}

// i2cWriteStart(): the data byte is stored after the reset the service may do (the reset clears the whole state)
TEST_F(StuckTransferStartPath, WriteStartDataByteSurvivesTheReset)
{
    startStuckTransferToX();

    for (int look = 1; look <= 9; look++) {
        fakeNowUs += 1000;
        EXPECT_FALSE(i2cWriteStart(I2CDEV_1, ADDR_Y, 0x30, 0xA5, false)) << "look " << look;
    }
    EXPECT_EQ(errorsBefore, i2cGetErrorCounter());

    fakeNowUs += 1000;
    ASSERT_TRUE(i2cWriteStart(I2CDEV_1, ADDR_Y, 0x30, 0xA5, false));
    EXPECT_EQ(errorsBefore + 1, i2cGetErrorCounter());

    bool error = false;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_X, &error));
    EXPECT_TRUE(error);

    // Deliver the bytes the way the hardware would: the register byte, then the data byte
    fakeI2cRegs[0].ISR = I2C_ISR_TXIS;
    I2C1_EV_IRQHandler();
    EXPECT_EQ(0x30u, fakeI2cRegs[0].TXDR);
    I2C1_EV_IRQHandler();
    EXPECT_EQ(0xA5u, fakeI2cRegs[0].TXDR);

    fakeI2cRegs[0].ISR = I2C_ISR_STOPF;
    I2C1_EV_IRQHandler();
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_Y, &error));
    EXPECT_FALSE(error);
}

// Guard: an ordinary transfer is not disturbed by the service in the start path
TEST_F(StuckTransferStartPath, OrdinaryWriteCompletes)
{
    ASSERT_TRUE(i2cWriteStart(I2CDEV_1, ADDR_Y, 0x30, 0x5A, false));
    EXPECT_FALSE(tryStartY(1000));                      // refused: bus busy, not stuck yet

    fakeI2cRegs[0].ISR = I2C_ISR_TXIS;
    I2C1_EV_IRQHandler();
    I2C1_EV_IRQHandler();
    EXPECT_EQ(0x5Au, fakeI2cRegs[0].TXDR);
    fakeI2cRegs[0].ISR = I2C_ISR_STOPF;
    I2C1_EV_IRQHandler();

    bool error = true;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_Y, &error));
    EXPECT_FALSE(error);
    EXPECT_EQ(errorsBefore, i2cGetErrorCounter());
    EXPECT_TRUE(tryStartY(1000));                       // bus is free again
}

}   // namespace
