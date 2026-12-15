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
 * The STM32F4 register level I2C driver starts a transfer on a peripheral whose previous STOP never finished.
 *
 * The REAL drivers/bus_i2c_stm32f40x.c is compiled into this test (it is #included below, under a fake register
 * block and fake vendor/IO/NVIC/RCC symbols, nothing of it is copied). Transfers complete or fail through the
 * driver's own event and error handlers. A client starts a transfer while the STOP bit of the previous one never
 * clears: the peripheral is reinitialised once and the start goes ahead on it, it is not refused. Nobody has a failure
 * recorded up front: the asker is pending, the transfer brings its own outcome (success, or failure when it is
 * NACKed), the other addresses keep their own last outcome. The data byte of i2cWriteStart() survives the reset.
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
    volatile uint16_t CR1, CR2, OAR1, OAR2, DR, SR1, SR2, CCR, TRISE;
} I2C_TypeDef;

#define STM32F4
#define USE_I2C

// Register bits (RM0090)
#define I2C_CR1_START       (1U << 8)
#define I2C_CR1_STOP        (1U << 9)
#define I2C_CR1_POS         (1U << 11)
#define I2C_SR1_SB          (1U << 0)
#define I2C_SR1_ADDR        (1U << 1)
#define I2C_SR1_BTF         (1U << 2)
#define I2C_SR1_RXNE        (1U << 6)
#define I2C_SR1_TXE         (1U << 7)
#define I2C_SR1_BERR        (1U << 8)
#define I2C_SR1_ARLO        (1U << 9)
#define I2C_SR1_AF          (1U << 10)
#define I2C_SR1_OVR         (1U << 11)

// Interrupt enables in CR2, as the vendor library names them
#define I2C_IT_ERR          0x0100
#define I2C_IT_EVT          0x0200
#define I2C_IT_BUF          0x0400

extern I2C_TypeDef fakeI2cRegs[3];
#define I2C1 (&fakeI2cRegs[0])
#define I2C2 (&fakeI2cRegs[1])
#define I2C3 (&fakeI2cRegs[2])

// Vendor names the driver and the headers it includes refer to
enum { I2C1_EV_IRQn = 1, I2C1_ER_IRQn, I2C2_EV_IRQn, I2C2_ER_IRQn, I2C3_EV_IRQn, I2C3_ER_IRQn };
#define GPIO_AF_I2C1            4
#define RCC_APB1ENR_I2C1EN      1
#define RCC_APB1ENR_I2C2EN      2
#define RCC_APB1ENR_I2C3EN      3
#define GPIO_Mode_IN            0
#define GPIO_Mode_OUT           1
#define GPIO_Mode_AF            2
#define GPIO_OType_PP           0
#define GPIO_OType_OD           1
#define GPIO_PuPd_NOPULL        0
#define GPIO_PuPd_UP            1
#define GPIO_PuPd_DOWN          2
#define GPIO_Speed_25MHz        1
#define GPIO_Speed_50MHz        2
#define __DMB() do { } while (0)

#define I2C_Mode_I2C                    0
#define I2C_DutyCycle_2                 0
#define I2C_Ack_Enable                  1
#define I2C_AcknowledgedAddress_7bit    0x4000
#define I2C_Direction_Transmitter       0
#define I2C_Direction_Receiver          1

typedef struct {
    uint32_t I2C_ClockSpeed;
    uint16_t I2C_Mode;
    uint16_t I2C_DutyCycle;
    uint16_t I2C_OwnAddress1;
    uint16_t I2C_Ack;
    uint16_t I2C_AcknowledgedAddress;
} I2C_InitTypeDef;

void I2C_ITConfig(I2C_TypeDef *I2Cx, uint16_t it, FunctionalState state);
void I2C_GenerateSTART(I2C_TypeDef *I2Cx, FunctionalState state);
void I2C_GenerateSTOP(I2C_TypeDef *I2Cx, FunctionalState state);
void I2C_AcknowledgeConfig(I2C_TypeDef *I2Cx, FunctionalState state);
void I2C_Send7bitAddress(I2C_TypeDef *I2Cx, uint8_t address, uint8_t direction);
void I2C_DeInit(I2C_TypeDef *I2Cx);
void I2C_StructInit(I2C_InitTypeDef *init);
void I2C_Init(I2C_TypeDef *I2Cx, I2C_InitTypeDef *init);
void I2C_StretchClockCmd(I2C_TypeDef *I2Cx, FunctionalState state);
void I2C_Cmd(I2C_TypeDef *I2Cx, FunctionalState state);
void NVIC_SetPriority(IRQn_Type irq, uint32_t priority);
void NVIC_EnableIRQ(IRQn_Type irq);

#include "build/debug.h"
#include "drivers/time.h"
#include "drivers/io.h"

/* ---- the driver under test ---- */
// It is C and is compiled here as C++
#include "drivers/bus_i2c_stm32f40x.c"
/* ------------------------------- */

I2C_TypeDef fakeI2cRegs[3];
int32_t debug[DEBUG32_VALUE_COUNT];
uint8_t debugMode;

static timeUs_t fakeNowUs = 1000000;

timeUs_t micros(void) { return fakeNowUs; }
// The bit release wait polls this one: every look takes time, so a bit that never clears times the wait out
timeUs_t microsISR(void) { return fakeNowUs += 100; }
void delayMicroseconds(timeUs_t) {}

// The vendor library calls act on the fake registers the way the hardware does
void I2C_ITConfig(I2C_TypeDef *I2Cx, uint16_t it, FunctionalState state)
{
    if (state == ENABLE) {
        I2Cx->CR2 |= it;
    } else {
        I2Cx->CR2 &= ~it;
    }
}
void I2C_GenerateSTART(I2C_TypeDef *I2Cx, FunctionalState state)
{
    if (state == ENABLE) {
        I2Cx->CR1 |= I2C_CR1_START;
    } else {
        I2Cx->CR1 &= ~I2C_CR1_START;
    }
}
void I2C_GenerateSTOP(I2C_TypeDef *I2Cx, FunctionalState state)
{
    if (state == ENABLE) {
        I2Cx->CR1 |= I2C_CR1_STOP;
    } else {
        I2Cx->CR1 &= ~I2C_CR1_STOP;
    }
}
void I2C_AcknowledgeConfig(I2C_TypeDef *, FunctionalState) {}
void I2C_Send7bitAddress(I2C_TypeDef *I2Cx, uint8_t address, uint8_t direction) { I2Cx->DR = address | direction; }
void I2C_DeInit(I2C_TypeDef *I2Cx) { memset((void *)I2Cx, 0, sizeof(*I2Cx)); }     // RCC peripheral reset: all registers back to their reset value 0, CR1.STOP included
void I2C_StructInit(I2C_InitTypeDef *init) { memset(init, 0, sizeof(*init)); }
void I2C_Init(I2C_TypeDef *, I2C_InitTypeDef *) {}
void I2C_StretchClockCmd(I2C_TypeDef *, FunctionalState) {}
void I2C_Cmd(I2C_TypeDef *, FunctionalState) {}
void NVIC_SetPriority(IRQn_Type, uint32_t) {}
void NVIC_EnableIRQ(IRQn_Type) {}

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

const uint8_t ADDR_X = 0x1E;    // the client whose start hits the stuck STOP
const uint8_t ADDR_Y = 0x68;    // another client on the same bus
const uint8_t ADDR_Z = 0x77;    // a client whose last transfer failed

class StuckStop : public ::testing::Test {
protected:
    void SetUp() override
    {
        memset(fakeI2cRegs, 0, sizeof(fakeI2cRegs));
        fakeNowUs = 1000000;
        i2cInit(I2CDEV_1);                  // clean bus, initialized
    }

    // Deliver one event through the driver's event handler. The hardware clears START when the start condition is out
    void deliverEvent(uint16_t sr1)
    {
        fakeI2cRegs[0].SR1 = sr1;
        if (sr1 & I2C_SR1_SB) {
            fakeI2cRegs[0].CR1 &= ~I2C_CR1_START;
        }
        I2C1_EV_IRQHandler();
        fakeI2cRegs[0].SR1 = 0;
    }

    // The hardware sends the requested STOP and clears the bit
    void stopGoesOut() { fakeI2cRegs[0].CR1 &= ~I2C_CR1_STOP; }

    // The STOP of the previous transfer never goes out
    void stickStop() { fakeI2cRegs[0].CR1 |= I2C_CR1_STOP; }

    // The slave NACKs: the error interrupt with AF, delivered through the driver's error handler
    void nack()
    {
        fakeI2cRegs[0].SR1 = I2C_SR1_AF;
        I2C1_ER_IRQHandler();
        fakeI2cRegs[0].SR1 = 0;
        stopGoesOut();
    }

    // Events of a register write of one byte, up to and including the byte sent. Returns the byte that was put in DR
    uint8_t runWriteEvents()
    {
        deliverEvent(I2C_SR1_SB);
        deliverEvent(I2C_SR1_ADDR);
        deliverEvent(I2C_SR1_TXE);          // register byte
        deliverEvent(I2C_SR1_TXE);          // data byte
        const uint8_t sent = (uint8_t)fakeI2cRegs[0].DR;
        deliverEvent(I2C_SR1_BTF);
        stopGoesOut();
        return sent;
    }

    // Events of a two byte register read: write phase, repeated START, read phase
    void runReadEvents()
    {
        deliverEvent(I2C_SR1_SB);
        deliverEvent(I2C_SR1_ADDR);
        deliverEvent(I2C_SR1_TXE);          // register byte
        deliverEvent(I2C_SR1_BTF);          // repeated START
        deliverEvent(I2C_SR1_SB);
        deliverEvent(I2C_SR1_ADDR);
        deliverEvent(I2C_SR1_BTF);          // both bytes in, the driver requests STOP
        stopGoesOut();
    }

    bool startReadFrom(uint8_t addr)
    {
        static uint8_t buf[2];
        return i2cReadStart(I2CDEV_1, addr, 0x20, 2, buf, false);
    }

    void completeWriteTo(uint8_t addr)
    {
        static const uint8_t data = 0x5A;
        ASSERT_TRUE(i2cWriteBufferStart(I2CDEV_1, addr, 0x10, 1, &data, false));
        runWriteEvents();
        bool error = true;
        ASSERT_FALSE(i2cBusy(I2CDEV_1, addr, &error));
        ASSERT_FALSE(error);
    }

    void failWriteTo(uint8_t addr)
    {
        static const uint8_t data = 0x5A;
        ASSERT_TRUE(i2cWriteBufferStart(I2CDEV_1, addr, 0x10, 1, &data, false));
        deliverEvent(I2C_SR1_SB);
        nack();
        bool error = false;
        ASSERT_FALSE(i2cBusy(I2CDEV_1, addr, &error));
        ASSERT_TRUE(error);
    }
};

// The reset is done once, the start is accepted and the transfer completes on the fresh peripheral
TEST_F(StuckStop, StartGoesAheadAfterOneReset)
{
    completeWriteTo(ADDR_X);
    const uint16_t errorsBefore = i2cGetErrorCounter();

    stickStop();
    EXPECT_TRUE(startReadFrom(ADDR_X));
    EXPECT_EQ(errorsBefore + 1, i2cGetErrorCounter());
    EXPECT_FALSE(fakeI2cRegs[0].CR1 & I2C_CR1_STOP);                // the reset cleared it
    EXPECT_TRUE(fakeI2cRegs[0].CR1 & I2C_CR1_START);                // the new transfer asks for its START
    EXPECT_EQ(I2C_IT_EVT | I2C_IT_ERR, fakeI2cRegs[0].CR2 & (I2C_IT_EVT | I2C_IT_ERR));

    bool error = true;
    EXPECT_TRUE(i2cBusy(I2CDEV_1, ADDR_X, &error));                 // pending, nothing recorded up front
    EXPECT_FALSE(error);

    runReadEvents();
    error = true;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_X, &error));
    EXPECT_FALSE(error);
    EXPECT_EQ(errorsBefore + 1, i2cGetErrorCounter());
}

// The asker is not the owner of the previous transfer: nobody is blamed for the STOP
TEST_F(StuckStop, NobodyIsBlamedWhenAnotherAddressAsks)
{
    completeWriteTo(ADDR_Y);
    stickStop();
    ASSERT_TRUE(startReadFrom(ADDR_X));

    bool error = true;
    EXPECT_TRUE(i2cBusy(I2CDEV_1, ADDR_X, &error));
    EXPECT_FALSE(error);
    error = true;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_Y, &error));
    EXPECT_FALSE(error);

    runReadEvents();
    error = true;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_X, &error));
    EXPECT_FALSE(error);
    error = true;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_Y, &error));
    EXPECT_FALSE(error);
}

// An earlier failure of another address survives the reset
TEST_F(StuckStop, EarlierFailureOfAnotherAddressIsKept)
{
    failWriteTo(ADDR_Z);
    completeWriteTo(ADDR_X);

    stickStop();
    ASSERT_TRUE(startReadFrom(ADDR_X));
    runReadEvents();

    bool error = false;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_Z, &error));
    EXPECT_TRUE(error);
    error = true;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_X, &error));
    EXPECT_FALSE(error);
}

// The single data byte i2cWriteStart() keeps in the driver survives the reset and is the one put on the bus
TEST_F(StuckStop, WriteStartKeepsTheCallersByte)
{
    completeWriteTo(ADDR_X);
    const uint16_t errorsBefore = i2cGetErrorCounter();

    stickStop();
    ASSERT_TRUE(i2cWriteStart(I2CDEV_1, ADDR_X, 0x10, 0xA7, false));
    EXPECT_EQ(errorsBefore + 1, i2cGetErrorCounter());

    EXPECT_EQ(0xA7, runWriteEvents());
    bool error = true;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_X, &error));
    EXPECT_FALSE(error);
}

// A transfer that is NACKed after the reset is a failure of its owner
TEST_F(StuckStop, NackAfterTheResetIsRecordedForTheOwner)
{
    completeWriteTo(ADDR_Y);
    completeWriteTo(ADDR_X);

    stickStop();
    ASSERT_TRUE(startReadFrom(ADDR_X));
    deliverEvent(I2C_SR1_SB);
    nack();

    bool error = false;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_X, &error));
    EXPECT_TRUE(error);
    error = true;
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_Y, &error));
    EXPECT_FALSE(error);
}

// Guard: without a stuck STOP nothing is reset
TEST_F(StuckStop, NoResetWithoutStuckStop)
{
    completeWriteTo(ADDR_X);
    const uint16_t errorsBefore = i2cGetErrorCounter();

    EXPECT_TRUE(startReadFrom(ADDR_X));
    EXPECT_EQ(errorsBefore, i2cGetErrorCounter());

    bool error = true;
    EXPECT_TRUE(i2cBusy(I2CDEV_1, ADDR_X, &error));
    EXPECT_FALSE(error);
    runReadEvents();
    EXPECT_FALSE(i2cBusy(I2CDEV_1, ADDR_X, &error));
    EXPECT_FALSE(error);
    EXPECT_EQ(errorsBefore, i2cGetErrorCounter());
}

}   // namespace
