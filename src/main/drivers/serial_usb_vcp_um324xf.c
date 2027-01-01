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

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "platform.h"

#ifdef USE_VCP

#include "build/build_config.h"

#include "common/utils.h"

#include "drivers/io.h"
#include "drivers/nvic.h"
#include "drivers/time.h"

#include "io/serial.h"
#include "drivers/serial_usb_vcp.h"
#include "drivers/usb_cdc_acm_um324xf.h"

static vcpPort_t vcpPort;
static uint32_t vcpBaudRate = 115200;

#define RINGBUFFER_SIZE 2048

typedef struct {
    volatile uint8_t buffer[RINGBUFFER_SIZE];
    volatile uint32_t head;
    volatile uint32_t tail;
} cdcRingBuffer_t;

static cdcRingBuffer_t cdcRxBuf;

void usbVcpReceiveData(const uint8_t *data, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        const uint32_t next = (cdcRxBuf.tail + 1) % RINGBUFFER_SIZE;
        if (next == cdcRxBuf.head) {
            break;
        }
        cdcRxBuf.buffer[cdcRxBuf.tail] = data[i];
        cdcRxBuf.tail = next;
    }
}

static bool usbVcpIsConnected(const serialPort_t *instance)
{
    UNUSED(instance);
    return usbCdcAcmIsConnected();
}

static void usbVcpSendData(const uint8_t *data, uint32_t count)
{
    usbCdcAcmWriteBuffer(data, count);
}

static void usbVcpSetBaudRate(serialPort_t *instance, uint32_t baudRate)
{
    UNUSED(instance);
    vcpBaudRate = baudRate;
}

static void usbVcpSetMode(serialPort_t *instance, portMode_t mode)
{
    UNUSED(instance);
    UNUSED(mode);
}

static void usbVcpSetOptions(serialPort_t *instance, portOptions_t options)
{
    UNUSED(instance);
    UNUSED(options);
}

static bool isUsbVcpTransmitBufferEmpty(const serialPort_t *instance)
{
    UNUSED(instance);
    return true;
}

static uint32_t usbVcpAvailable(const serialPort_t *instance)
{
    UNUSED(instance);
    return (cdcRxBuf.tail - cdcRxBuf.head + RINGBUFFER_SIZE) % RINGBUFFER_SIZE;
}

static uint8_t usbVcpRead(serialPort_t *instance)
{
    UNUSED(instance);

    if (cdcRxBuf.head == cdcRxBuf.tail) {
        return 0;
    }
    const uint8_t data = cdcRxBuf.buffer[cdcRxBuf.head];
    cdcRxBuf.head = (cdcRxBuf.head + 1) % RINGBUFFER_SIZE;
    return data;
}

static void usbVcpWriteBuf(serialPort_t *instance, const void *data, int count)
{
    UNUSED(instance);
    if (count > 0) {
        usbVcpSendData((const uint8_t *)data, (uint32_t)count);
    }
}

static void usbVcpWrite(serialPort_t *instance, uint8_t c)
{
    vcpPort_t *port = container_of(instance, vcpPort_t, port);

    port->txBuf[port->txAt++] = c;
    if (!port->buffering || port->txAt >= ARRAYLEN(port->txBuf)) {
        usbVcpSendData(port->txBuf, port->txAt);
        port->txAt = 0;
    }
}

static void usbVcpBeginWrite(serialPort_t *instance)
{
    vcpPort_t *port = container_of(instance, vcpPort_t, port);
    port->buffering = true;
}

static void usbVcpEndWrite(serialPort_t *instance)
{
    vcpPort_t *port = container_of(instance, vcpPort_t, port);
    port->buffering = false;
    if (port->txAt > 0) {
        usbVcpSendData(port->txBuf, port->txAt);
        port->txAt = 0;
    }
}

static uint32_t usbTxBytesFree(const serialPort_t *instance)
{
    UNUSED(instance);
    if (!usbCdcAcmIsConnected() || usbCdcAcmGetTxFlag()) {
        return 0;
    }
    return RINGBUFFER_SIZE;
}

static const struct serialPortVTable usbVTable[] = {
    {
        .serialWrite = usbVcpWrite,
        .serialTotalRxWaiting = usbVcpAvailable,
        .serialTotalTxFree = usbTxBytesFree,
        .serialRead = usbVcpRead,
        .serialSetBaudRate = usbVcpSetBaudRate,
        .isSerialTransmitBufferEmpty = isUsbVcpTransmitBufferEmpty,
        .setMode = usbVcpSetMode,
        .setOptions = usbVcpSetOptions,
        .writeBuf = usbVcpWriteBuf,
        .isConnected = usbVcpIsConnected,
        .isIdle = NULL,
        .beginWrite = usbVcpBeginWrite,
        .endWrite = usbVcpEndWrite,
    }
};

void usbVcpInitHardware(void)
{
    // PA11 = USB_DM, PA12 = USB_DP: switch to analog so the USB FS PHY drives the pads
    IOInit(IOGetByTag(IO_TAG(PA11)), OWNER_USB, RESOURCE_INPUT, 0);
    IOInit(IOGetByTag(IO_TAG(PA12)), OWNER_USB, RESOURCE_OUTPUT, 0);
    IOConfigGPIO(IOGetByTag(IO_TAG(PA11)), IO_CONFIG(UM324xF_IO_MODE_ANALOG, 0, 0, 0));
    IOConfigGPIO(IOGetByTag(IO_TAG(PA12)), IO_CONFIG(UM324xF_IO_MODE_ANALOG, 0, 0, 0));

    // USB FS requires an exact 48 MHz clock from PLL0 (/6 at 288 MHz, /7 at 336 MHz)
    if (LL_RCM_GetUSBClockFreq() != 48000000U) {
        return;
    }

    // Pulse the AHB0 USB reset around clock enable for clean warm re-initialization
    LL_AHB0_ForceReset(LL_AHB0_PERIPH_USB);
    LL_AHB0_EnableClock(LL_AHB0_PERIPH_USB);
    for (int i = 0; i < 8; i++) {
        __NOP();
    }
    LL_AHB0_ReleaseReset(LL_AHB0_PERIPH_USB);
    for (int i = 0; i < 8; i++) {
        __NOP();
    }

    usbCdcAcmInit(0, USB_BASE);

    NVIC_SetPriority(USB_IRQn, NVIC_PRIO_USB);
    NVIC_EnableIRQ(USB_IRQn);
}

serialPort_t *usbVcpOpen(void)
{
    vcpPort_t *s = &vcpPort;
    s->port.vTable = usbVTable;
    s->txAt = 0;
    s->buffering = false;
    return (serialPort_t *)s;
}

uint32_t usbVcpGetBaudRate(serialPort_t *instance)
{
    UNUSED(instance);
    const uint32_t hostBaudRate = usbCdcAcmGetBaudRate();
    return hostBaudRate ? hostBaudRate : vcpBaudRate;
}

portOptions_t usbVcpGetLineCoding(void)
{
    portOptions_t options = SERIAL_NOT_INVERTED;

    // CDC bCharFormat: 0 = 1 stop bit, 2 = 2 stop bits (1.5 not supported in INAV)
    if (usbCdcAcmGetStopBits() == 2) {
        options |= SERIAL_STOPBITS_2;
    }

    // CDC bParityType: 0 = none, 2 = even (odd/mark/space not supported in INAV)
    if (usbCdcAcmGetParity() == 2) {
        options |= SERIAL_PARITY_EVEN;
    }

    return options;
}

#endif // USE_VCP
