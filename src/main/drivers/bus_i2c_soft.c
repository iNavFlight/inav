/*
 * This file is part of Cleanflight.
 *
 * Cleanflight is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Cleanflight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Cleanflight.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdbool.h>
#include <stdint.h>

#include <platform.h>

#include "build/build_config.h"

#include "drivers/bus_i2c.h"
#include "drivers/time.h"
#include "drivers/io.h"

// Software I2C driver, using same pins as hardware I2C, with hw i2c module disabled.
// Can be configured for I2C2 pinout (SCL: PB10, SDA: PB11) or I2C1 pinout (SCL: PB6, SDA: PB7)

#ifdef SOFT_I2C

static IO_t scl;
static IO_t sda;
static volatile uint16_t i2cErrorCount = 0;
static i2cAddrResults_t addrResults;    // outcome of the last start call per slave, reported by i2cBusy(); one bus only

#define SCL_H         IOHi(scl)
#define SCL_L         IOLo(scl)

#define SDA_H         IOHi(sda)
#define SDA_L         IOLo(sda)

#define SCL_read      IORead(scl)
#define SDA_read      IORead(sda)

#if !defined(SOFT_I2C_SCL) || !defined(SOFT_I2C_SDA)
#error "Must define the software i2c pins (SOFT_I2C_SCL and SOFT_I2C_SDA) in target.h"
#endif

static uint32_t delayTicks = 90;
static bool softInitialised;

void i2cSetSpeed(I2CDevice device, uint8_t speed)
{
    // a single software bus, which takes the first bus's speed
    if (device != I2CDEV_1) {
        return;
    }

    switch (speed) {
        case I2C_SPEED_100KHZ:
            delayTicks = SystemCoreClock / 100000 / 2;
            break;

        case I2C_SPEED_200KHZ:
            delayTicks = SystemCoreClock / 200000 / 2;
            break;

        case I2C_SPEED_400KHZ:
            delayTicks = SystemCoreClock / 400000 / 2;
            break;

        case I2C_SPEED_800KHZ:
            delayTicks = SystemCoreClock / 800000 / 2;
            break;

        case I2C_SPEED_1000KHZ:
            delayTicks = SystemCoreClock / 1000000 / 2;
            break;
    }
}

static void I2C_delay(void)
{
    uint32_t now = ticks();
    while ((ticks() - now) < delayTicks) {
        ;
    }
}

static bool I2C_Start(void)
{
    SDA_H;
    SCL_H;
    I2C_delay();
    if (!SDA_read) {
        return false;
    }
    SDA_L;
    I2C_delay();
    if (SDA_read) {
        return false;
    }
    SCL_L;
    I2C_delay();
    return true;
}

static void I2C_Stop(void)
{
    SCL_L;
    I2C_delay();
    SDA_L;
    I2C_delay();
    SCL_H;
    I2C_delay();
    SDA_H;
    I2C_delay();
}

static void I2C_Ack(void)
{
    SCL_L;
    I2C_delay();
    SDA_L;
    I2C_delay();
    SCL_H;
    I2C_delay();
    SCL_L;
    I2C_delay();
}

static void I2C_NoAck(void)
{
    SCL_L;
    I2C_delay();
    SDA_H;
    I2C_delay();
    SCL_H;
    I2C_delay();
    SCL_L;
    I2C_delay();
}

static bool I2C_WaitAck(void)
{
    SCL_L;
    I2C_delay();
    SDA_H;
    I2C_delay();
    SCL_H;
    I2C_delay();
    if (SDA_read) {
        SCL_L;
        return false;
    }
    SCL_L;
    return true;
}

static void I2C_SendByte(uint8_t byte)
{
    uint8_t i = 8;
    while (i--) {
        SCL_L;
        I2C_delay();
        if (byte & 0x80) {
            SDA_H;
        }
        else {
            SDA_L;
        }
        byte <<= 1;
        I2C_delay();
        SCL_H;
        I2C_delay();
    }
    SCL_L;
}

static uint8_t I2C_ReceiveByte(void)
{
    uint8_t i = 8;
    uint8_t byte = 0;

    SDA_H;
    while (i--) {
        byte <<= 1;
        SCL_L;
        I2C_delay();
        SCL_H;
        I2C_delay();
        if (SDA_read) {
            byte |= 0x01;
        }
    }
    SCL_L;
    return byte;
}

bool i2cIsInitialised(I2CDevice device)
{
    UNUSED(device);
    return softInitialised;
}

void i2cInit(I2CDevice device)
{
    UNUSED(device);

    scl = IOGetByTag(IO_TAG(SOFT_I2C_SCL));
    sda = IOGetByTag(IO_TAG(SOFT_I2C_SDA));

    IOConfigGPIOAF(scl, IOCFG_OUT_OD, 0);
    IOConfigGPIOAF(sda, IOCFG_OUT_OD, 0);
    softInitialised = true;
}

// Send a byte and take the slave's answer. A NACK ends the transfer: the bus is released and the error counted
static bool I2C_SendByteAcked(uint8_t byte)
{
    I2C_SendByte(byte);
    if (!I2C_WaitAck()) {
        I2C_Stop();
        i2cErrorCount++;
        return false;
    }
    return true;
}

bool i2cWriteBuffer(I2CDevice device, uint8_t addr, uint8_t reg, uint8_t len, const uint8_t * data, bool allowRawAccess)
{
    UNUSED(device);

    int i;
    if (!I2C_Start()) {
        i2cErrorCount++;
        return false;
    }
    if (!I2C_SendByteAcked(addr << 1 | I2C_Direction_Transmitter)) {
        return false;
    }
    if ((!allowRawAccess || reg != 0xFF) && !I2C_SendByteAcked(reg)) {
        return false;
    }
    for (i = 0; i < len; i++) {
        if (!I2C_SendByteAcked(data[i])) {
            return false;
        }
    }
    I2C_Stop();
    return true;
}

bool i2cWrite(I2CDevice device, uint8_t addr, uint8_t reg, uint8_t data, bool allowRawAccess)
{
    return i2cWriteBuffer(device, addr, reg, 1, &data, allowRawAccess);
}

bool i2cRead(I2CDevice device, uint8_t addr, uint8_t reg, uint8_t len, uint8_t *buf, bool allowRawAccess)
{
    UNUSED(device);

    if (!I2C_Start()) {
        i2cErrorCount++;
        return false;
    }

    if (!allowRawAccess || reg != 0xFF) {
        if (!I2C_SendByteAcked(addr << 1 | I2C_Direction_Transmitter)) {
            return false;
        }
        if (!I2C_SendByteAcked(reg)) {
            return false;
        }
        if (!I2C_Start()) {                 // repeated start
            I2C_Stop();
            i2cErrorCount++;
            return false;
        }
    }

    if (!I2C_SendByteAcked(addr << 1 | I2C_Direction_Receiver)) {
        return false;
    }
    while (len) {
        *buf = I2C_ReceiveByte();
        if (len == 1) {
            I2C_NoAck();
        }
        else {
            I2C_Ack();
        }
        buf++;
        len--;
    }
    I2C_Stop();
    return true;
}

// Non-blocking transfers are not implemented for this platform yet - complete them synchronously. A NACK or bus
// error is a finished, failed transfer that i2cBusy() reports, the same as the interrupt driven drivers once the
// transfer is over; the start call itself always succeeds
static bool i2cTransferDone(uint8_t addr_, bool ok)
{
    i2cAddrResultSet(&addrResults, addr_, !ok);
    return true;
}

bool i2cReadStart(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t len, uint8_t* buf, bool allowRawAccess)
{
    return i2cTransferDone(addr_, i2cRead(device, addr_, reg_, len, buf, allowRawAccess));
}

bool i2cWriteBufferStart(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t len_, const uint8_t *data, bool allowRawAccess)
{
    return i2cTransferDone(addr_, i2cWriteBuffer(device, addr_, reg_, len_, data, allowRawAccess));
}

bool i2cWriteStart(I2CDevice device, uint8_t addr_, uint8_t reg_, uint8_t data, bool allowRawAccess)
{
    return i2cTransferDone(addr_, i2cWrite(device, addr_, reg_, data, allowRawAccess));
}

bool i2cBusy(I2CDevice device, uint8_t addr_, bool *error)
{
    UNUSED(device);
    if (error) {
        *error = i2cAddrResultFailed(&addrResults, addr_);
    }
    // Blocking driver - a transfer is finished when the start call returns
    return false;
}

uint16_t i2cGetErrorCounter(void)
{
    return i2cErrorCount;
}

#endif

