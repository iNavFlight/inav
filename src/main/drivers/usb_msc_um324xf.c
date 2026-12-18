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

#include "platform.h"

#ifdef USE_USB_MSC

#include "build/build_config.h"

#include "common/utils.h"

#include "blackbox/blackbox.h"
#include "blackbox/blackbox_io.h"

#include "drivers/io.h"
#include "drivers/light_led.h"
#include "drivers/nvic.h"
#include "drivers/persistent.h"
#include "drivers/time.h"
#include "drivers/usb_msc.h"

#include "usbd_core.h"
#include "usbd_msc.h"
#include "msc/usbd_storage.h"

#define MSC_IN_EP           0x81
#define MSC_OUT_EP          0x02

#define USBD_VID            0x396A
#define USBD_PID            0x1000
#define USBD_MAX_POWER      100

#define USB_CONFIG_SIZE     (9 + MSC_DESCRIPTOR_LEN)

#ifdef CONFIG_USB_HS
#define MSC_MAX_MPS         512
#else
#define MSC_MAX_MPS         64
#endif

#define DEBOUNCE_TIME_MS    20

static USBD_StorageTypeDef *mscStorage = NULL;
static struct usbd_interface mscIntf;

USB_MEM_ALIGNX static const uint8_t mscDeviceDescriptor[] = {
    USB_DEVICE_DESCRIPTOR_INIT(USB_2_0, 0x00, 0x00, 0x00, USBD_VID, USBD_PID, 0x0200, 0x01)
};

USB_MEM_ALIGNX static const uint8_t mscConfigDescriptor[] = {
    USB_CONFIG_DESCRIPTOR_INIT(USB_CONFIG_SIZE, 0x01, 0x01, USB_CONFIG_BUS_POWERED, USBD_MAX_POWER),
    MSC_DESCRIPTOR_INIT(0x00, MSC_OUT_EP, MSC_IN_EP, MSC_MAX_MPS, 0x02)
};

USB_MEM_ALIGNX static const uint8_t mscDeviceQualifierDescriptor[] = {
    0x0A,
    USB_DESCRIPTOR_TYPE_DEVICE_QUALIFIER,
    0x00,
    0x02,
    0x00,
    0x00,
    0x00,
    0x40,
    0x00,
    0x00,
};

static const char * const mscStringDescriptors[] = {
    (const char[]){ 0x09, 0x04 },
    "INAV",
    "INAV MSC",
    "20260101",
};

static const uint8_t *mscDeviceDescriptorCallback(uint8_t speed)
{
    UNUSED(speed);
    return mscDeviceDescriptor;
}

static const uint8_t *mscConfigDescriptorCallback(uint8_t speed)
{
    UNUSED(speed);
    return mscConfigDescriptor;
}

static const uint8_t *mscDeviceQualifierDescriptorCallback(uint8_t speed)
{
    UNUSED(speed);
    return mscDeviceQualifierDescriptor;
}

static const char *mscStringDescriptorCallback(uint8_t speed, uint8_t index)
{
    UNUSED(speed);
    if (index >= ARRAYLEN(mscStringDescriptors)) {
        return NULL;
    }
    return mscStringDescriptors[index];
}

static const struct usb_descriptor mscDescriptor = {
    .device_descriptor_callback = mscDeviceDescriptorCallback,
    .config_descriptor_callback = mscConfigDescriptorCallback,
    .device_quality_descriptor_callback = mscDeviceQualifierDescriptorCallback,
    .string_descriptor_callback = mscStringDescriptorCallback,
};

static void mscUpdateReadonlyFlag(uint8_t busid)
{
    const bool readonly = mscStorage && mscStorage->IsWriteProtected && (mscStorage->IsWriteProtected(0) != 0);
    usbd_msc_set_readonly(busid, readonly);
}

static void mscEventHandler(uint8_t busid, uint8_t event)
{
    switch (event) {
    case USBD_EVENT_RESET:
    case USBD_EVENT_CONFIGURED:
        // CherryUSB's usbd_msc_reset() clears readonly on every bus reset
        mscUpdateReadonlyFlag(busid);
        break;
    default:
        break;
    }
}

void usbd_msc_get_cap(uint8_t busid, uint8_t lun, uint32_t *block_num, uint32_t *block_size)
{
    UNUSED(busid);
    uint16_t blkSize = 0;
    *block_num = 0;
    *block_size = 0;
    if (mscStorage && mscStorage->GetCapacity) {
        mscStorage->GetCapacity(lun, block_num, &blkSize);
        *block_size = blkSize;
    }
}

int usbd_msc_sector_read(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t length)
{
    UNUSED(busid);
    if (!mscStorage || !mscStorage->Read) {
        return -1;
    }
    return mscStorage->Read(lun, buffer, sector, (uint16_t)(length / 512U));
}

int usbd_msc_sector_write(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t length)
{
    UNUSED(busid);
    if (!mscStorage || !mscStorage->Write) {
        return -1;
    }
    return mscStorage->Write(lun, buffer, sector, (uint16_t)(length / 512U));
}

void mscInit(void)
{
    // MSC mode on UM324xF targets is entered via CLI `msc` / MSP reboot request.
}

uint8_t mscStart(void)
{
    ledInit(false);

    switch (blackboxConfig()->device) {
#ifdef USE_SDCARD
    case BLACKBOX_DEVICE_SDCARD:
        mscStorage = &USBD_MSC_MICRO_SDIO_fops;
        break;
#endif
#ifdef USE_FLASHFS
    case BLACKBOX_DEVICE_FLASH:
        mscStorage = &USBD_MSC_EMFAT_fops;
        break;
#endif
    default:
        return 1;
    }

    // Initialize storage backend before usbd_msc_init_intf() queries capacity
    if (mscStorage->Init(0) != 0) {
        return 1;
    }

    // PA11 = USB_DM, PA12 = USB_DP: switch to analog so the USB FS PHY drives the pads
    IOInit(IOGetByTag(IO_TAG(PA11)), OWNER_USB, RESOURCE_INPUT, 0);
    IOInit(IOGetByTag(IO_TAG(PA12)), OWNER_USB, RESOURCE_OUTPUT, 0);
    IOConfigGPIO(IOGetByTag(IO_TAG(PA11)), IO_CONFIG(UM324xF_IO_MODE_ANALOG, 0, 0, 0));
    IOConfigGPIO(IOGetByTag(IO_TAG(PA12)), IO_CONFIG(UM324xF_IO_MODE_ANALOG, 0, 0, 0));

    if (LL_RCM_GetUSBClockFreq() != 48000000U) {
        return 1;
    }

    LL_AHB0_ForceReset(LL_AHB0_PERIPH_USB);
    LL_AHB0_EnableClock(LL_AHB0_PERIPH_USB);
    for (int i = 0; i < 8; i++) {
        __NOP();
    }
    LL_AHB0_ReleaseReset(LL_AHB0_PERIPH_USB);
    for (int i = 0; i < 8; i++) {
        __NOP();
    }

    usbd_desc_register(0, &mscDescriptor);
    usbd_add_interface(0, usbd_msc_init_intf(0, &mscIntf, MSC_OUT_EP, MSC_IN_EP));
    mscUpdateReadonlyFlag(0);
    usbd_initialize(0, USB_BASE, mscEventHandler);

    persistentObjectWrite(PERSISTENT_OBJECT_RESET_REASON, RESET_NONE);

    NVIC_SetPriority(USB_IRQn, NVIC_PRIO_USB);
    NVIC_EnableIRQ(USB_IRQn);

    return 0;
}

bool mscCheckButton(void)
{
    return false;
}

void mscWaitForButton(void)
{
    while (mscCheckButton());
    delay(DEBOUNCE_TIME_MS);
    while (true) {
        __NOP();
    }
}

#endif // USE_USB_MSC
