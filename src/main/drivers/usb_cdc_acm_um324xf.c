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

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#ifdef USE_VCP

#include "build/build_config.h"

#include "common/utils.h"

#include "usb_io.h"
#include "usbd_core.h"
#include "usbd_cdc_acm.h"
#include "usb_dc.h"

#include "drivers/time.h"
#include "drivers/usb_cdc_acm_um324xf.h"

#define USB_TIMEOUT             50

#define CDC_IN_EP               0x81
#define CDC_OUT_EP              0x02
#define CDC_INT_EP              0x83

#define USBD_VID                0x396A
#define USBD_PID                0x1000
#define USBD_MAX_POWER          100
#define USBD_LANGID_STRING      1033

#define CDC_ACM_TX_BUFFER_SIZE  2048
#define CDC_ACM_RX_BUFFER_SIZE  2048

#define USB_CONFIG_SIZE         (9 + CDC_ACM_DESCRIPTOR_LEN)

#ifdef CONFIG_USB_HS
#define CDC_MAX_MPS             512
#else
#define CDC_MAX_MPS             64
#endif

static volatile bool flagConfigured = false;
static volatile bool flagDtr = false;

USB_MEM_ALIGNX static const uint8_t deviceDescriptor[] = {
    USB_DEVICE_DESCRIPTOR_INIT(USB_2_0, 0xEF, 0x02, 0x01, USBD_VID, USBD_PID, 0x0100, 0x01)
};

USB_MEM_ALIGNX static const uint8_t configDescriptor[] = {
    USB_CONFIG_DESCRIPTOR_INIT(USB_CONFIG_SIZE, 0x02, 0x01, USB_CONFIG_BUS_POWERED, USBD_MAX_POWER),
    CDC_ACM_DESCRIPTOR_INIT(0x00, CDC_INT_EP, CDC_OUT_EP, CDC_IN_EP, CDC_MAX_MPS, 0x02)
};

static const char * const stringDescriptors[] = {
    (const char[]){ 0x09, 0x04 },
    "INAV",
    USBD_PRODUCT_STRING,
    "20260101",
};

static const uint8_t *deviceDescriptorCallback(uint8_t speed)
{
    UNUSED(speed);
    return deviceDescriptor;
}

static const uint8_t *configDescriptorCallback(uint8_t speed)
{
    UNUSED(speed);
    return configDescriptor;
}

static const char *stringDescriptorCallback(uint8_t speed, uint8_t index)
{
    UNUSED(speed);
    if (index >= ARRAYLEN(stringDescriptors)) {
        return NULL;
    }
    return stringDescriptors[index];
}

static const struct usb_descriptor cdcDescriptor = {
    .device_descriptor_callback = deviceDescriptorCallback,
    .config_descriptor_callback = configDescriptorCallback,
    .string_descriptor_callback = stringDescriptorCallback,
};

static USB_MEM_ALIGNX uint8_t readBuffer[CDC_ACM_RX_BUFFER_SIZE];
static USB_MEM_ALIGNX uint8_t writeBuffer[CDC_ACM_TX_BUFFER_SIZE];

static volatile bool epTxBusyFlag = false;
static volatile bool txTimedOut = false;

static struct cdc_line_coding cdcLineCoding = {
    .dwDTERate = 115200,
    .bCharFormat = 0,
    .bParityType = 0,
    .bDataBits = 8,
};

static void usbdEventHandler(uint8_t busid, uint8_t event)
{
    switch (event) {
    case USBD_EVENT_RESET:
    case USBD_EVENT_DISCONNECTED:
        flagConfigured = false;
        flagDtr = false;
        txTimedOut = false;
        epTxBusyFlag = false;
        break;
    case USBD_EVENT_CONFIGURED:
        flagConfigured = true;
        txTimedOut = false;
        epTxBusyFlag = false;
        usbd_ep_start_read(busid, CDC_OUT_EP, readBuffer, CDC_ACM_RX_BUFFER_SIZE);
        break;
    default:
        break;
    }
}

static void usbdCdcAcmBulkOut(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    usbVcpReceiveData(readBuffer, nbytes);
    usbd_ep_start_read(busid, ep, readBuffer, usbd_get_ep_mps(busid, ep));
}

static void usbdCdcAcmBulkIn(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    if ((nbytes % usbd_get_ep_mps(busid, ep)) == 0 && nbytes > 0) {
        // Terminate exact-MPS-multiple transfers with a ZLP
        usbd_ep_start_write(busid, ep, NULL, 0);
    } else {
        txTimedOut = false;
        epTxBusyFlag = false;
    }
}

static struct usbd_endpoint cdcOutEp = {
    .ep_addr = CDC_OUT_EP,
    .ep_cb = usbdCdcAcmBulkOut,
};

static struct usbd_endpoint cdcInEp = {
    .ep_addr = CDC_IN_EP,
    .ep_cb = usbdCdcAcmBulkIn,
};

static struct usbd_interface intf0;
static struct usbd_interface intf1;

void usbCdcAcmInit(uint8_t busid, uintptr_t regBase)
{
    flagConfigured = false;
    flagDtr = false;
    txTimedOut = false;
    epTxBusyFlag = false;

    usbd_desc_register(busid, &cdcDescriptor);
    usbd_add_interface(busid, usbd_cdc_acm_init_intf(busid, &intf0));
    usbd_add_interface(busid, usbd_cdc_acm_init_intf(busid, &intf1));
    usbd_add_endpoint(busid, &cdcOutEp);
    usbd_add_endpoint(busid, &cdcInEp);
    usbd_initialize(busid, regBase, usbdEventHandler);
}

void usbd_cdc_acm_set_dtr(uint8_t busid, uint8_t intf, bool dtr)
{
    UNUSED(busid);
    UNUSED(intf);
    flagDtr = dtr;
}

void usbd_cdc_acm_set_line_coding(uint8_t busid, uint8_t intf, struct cdc_line_coding *line_coding)
{
    UNUSED(busid);
    UNUSED(intf);
    if (line_coding) {
        cdcLineCoding = *line_coding;
    }
}

void usbd_cdc_acm_get_line_coding(uint8_t busid, uint8_t intf, struct cdc_line_coding *line_coding)
{
    UNUSED(busid);
    UNUSED(intf);
    if (line_coding) {
        *line_coding = cdcLineCoding;
    }
}

static bool usbCdcAcmWriteChunk(const uint8_t *data, uint32_t len, uint32_t startMs)
{
    // Never touch writeBuffer while a prior IN transfer is still armed in hardware,
    // because usb_dc_um324xf reads subsequent MPS packets directly from writeBuffer.
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    const bool busy = epTxBusyFlag;
    __set_PRIMASK(primask);
    if (busy) {
        return false;
    }

    memcpy(writeBuffer, data, len);

    txTimedOut = false;
    epTxBusyFlag = true;
    if (usbd_ep_start_write(0, CDC_IN_EP, writeBuffer, len) != 0) {
        epTxBusyFlag = false;
        return false;
    }

    while (epTxBusyFlag) {
        if (!usbCdcAcmIsConnected()) {
            return false;
        }
        if (millis() - startMs > USB_TIMEOUT) {
            primask = __get_PRIMASK();
            __disable_irq();
            if (epTxBusyFlag) {
                txTimedOut = true;
            }
            __set_PRIMASK(primask);
            return !txTimedOut;
        }
    }

    return true;
}

void usbCdcAcmWriteBuffer(const uint8_t *data, uint32_t count)
{
    // Drop writes when not configured, when the host has not asserted DTR, or
    // while a previous timed-out IN packet is still waiting to be drained.
    if (!usbCdcAcmIsConnected() || count == 0 || txTimedOut) {
        return;
    }

    const uint32_t startMs = millis();
    while (count > 0) {
        const uint32_t chunkLen = (count > CDC_ACM_TX_BUFFER_SIZE) ? CDC_ACM_TX_BUFFER_SIZE : count;
        if (!usbCdcAcmWriteChunk(data, chunkLen, startMs)) {
            break;
        }
        data += chunkLen;
        count -= chunkLen;
    }
}

bool usbCdcAcmGetTxFlag(void)
{
    return epTxBusyFlag;
}

bool usbCdcAcmIsConnected(void)
{
    // USBD_EVENT_CONFIGURED indicates enumeration completed on this controller,
    // and DTR (SET_CONTROL_LINE_STATE) tracks the host opening/closing the port.
    return flagConfigured && flagDtr;
}

uint32_t usbCdcAcmGetBaudRate(void)
{
    return cdcLineCoding.dwDTERate;
}

uint8_t usbCdcAcmGetStopBits(void)
{
    return cdcLineCoding.bCharFormat;
}

uint8_t usbCdcAcmGetParity(void)
{
    return cdcLineCoding.bParityType;
}

#endif // USE_VCP
