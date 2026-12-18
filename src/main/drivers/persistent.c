/*
 * This file is part of INAV.
 *
 * INAV free software. You can redistribute
 * this software and/or modify this software under the terms of the
 * GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option)
 * any later version.
 *
 * INAV distributed in the hope that it
 * will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software.
 *
 * If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * An implementation of persistent data storage utilizing RTC backup data register.
 * Retains values written across software resets and boot loader activities.
 */

#include <stdint.h>
#include "platform.h"

#include "drivers/persistent.h"
#include "drivers/system.h"

#define PERSISTENT_OBJECT_MAGIC_VALUE (('i' << 24)|('N' << 16)|('a' << 8)|('v' << 0))

#if defined(UM324xF)

// UM324xF's ROM DFU bootloader at 0x04004000 stays in DFU mode while RTC BKREG3
// is non-zero and clears BKREG3 once served. Mirror ROM bootloader requests into
// BKREG3 so checkForBootLoaderRequest() clearing BKREG1 before jumping still
// enters DFU cleanly.
#define BOOTLOADER_REQUEST_BKREG    3

uint32_t persistentObjectRead(persistentObjectId_e id)
{
    const uint32_t value = LL_RTC_BKP_GetRegister(RTC, id);
    if (id == PERSISTENT_OBJECT_RESET_REASON && value == RESET_BOOTLOADER_REQUEST_ROM &&
        LL_RTC_BKP_GetRegister(RTC, BOOTLOADER_REQUEST_BKREG) == 0) {
        return RESET_NONE;
    }
    return value;
}

void persistentObjectWrite(persistentObjectId_e id, uint32_t value)
{
    LL_RTC_BKP_SetRegister(RTC, id, value);
    if (id == PERSISTENT_OBJECT_RESET_REASON && value == RESET_BOOTLOADER_REQUEST_ROM) {
        LL_RTC_BKP_SetRegister(RTC, BOOTLOADER_REQUEST_BKREG, value);
    }
}

void persistentObjectRTCEnable(void)
{
    const uint32_t wasLocked = !LL_PMU_IsUnlocked();
    LL_PMU_Unlock();
    LL_PMU_EnableClock(LL_PMU_PERIPH_RTC);
    LL_PMU_ReleaseReset(LL_PMU_PERIPH_RTC);
    if (wasLocked) {
        LL_PMU_Lock();
    }
}

#elif defined(AT32F43x)

    uint32_t persistentObjectRead(persistentObjectId_e id)
    {
        uint32_t value = ertc_bpr_data_read((ertc_dt_type)id);
        return value;

    }

    void persistentObjectWrite(persistentObjectId_e id, uint32_t value)
    {
        ertc_bpr_data_write((ertc_dt_type)id,value);
    }
    // examples ertc 
    void persistentObjectRTCEnable(void)
    {
         /* enable the pwc clock interface */
        crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);

        /* allow access to bpr domain */
        pwc_battery_powered_domain_access(TRUE);

        // We don't need a clock source for RTC itself. Skip it.
        ertc_write_protect_enable();
        ertc_write_protect_disable();

    }

#elif defined(USE_HAL_DRIVER)

uint32_t persistentObjectRead(persistentObjectId_e id)
{
    RTC_HandleTypeDef rtcHandle = { .Instance = RTC };

    uint32_t value = HAL_RTCEx_BKUPRead(&rtcHandle, id);

    return value;
}

void persistentObjectWrite(persistentObjectId_e id, uint32_t value)
{
    RTC_HandleTypeDef rtcHandle = { .Instance = RTC };

    HAL_RTCEx_BKUPWrite(&rtcHandle, id, value);
}

void persistentObjectRTCEnable(void)
{
    RTC_HandleTypeDef rtcHandle = { .Instance = RTC };

#if !defined(STM32H7)
    __HAL_RCC_PWR_CLK_ENABLE(); // Enable Access to PWR
#endif
    HAL_PWR_EnableBkUpAccess(); // Disable backup domain protection

#if defined(__HAL_RCC_RTC_CLK_ENABLE)
    // For those MCUs with RTCAPBEN bit in RCC clock enable register, turn it on.
    __HAL_RCC_RTC_CLK_ENABLE(); // Enable RTC module
#endif

    // We don't need a clock source for RTC itself. Skip it.

    __HAL_RTC_WRITEPROTECTION_ENABLE(&rtcHandle);  // Reset sequence
    __HAL_RTC_WRITEPROTECTION_DISABLE(&rtcHandle); // Apply sequence
}

#else
uint32_t persistentObjectRead(persistentObjectId_e id)
{
    uint32_t value = RTC_ReadBackupRegister(id);

    return value;
}

void persistentObjectWrite(persistentObjectId_e id, uint32_t value)
{
    RTC_WriteBackupRegister(id, value);
}

void persistentObjectRTCEnable(void)
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR, ENABLE); // Enable Access to PWR
    PWR_BackupAccessCmd(ENABLE); // Disable backup domain protection

    // We don't need a clock source for RTC itself. Skip it.

    RTC_WriteProtectionCmd(ENABLE);  // Reset sequence
    RTC_WriteProtectionCmd(DISABLE); // Apply sequence
}
#endif

void persistentObjectInit(void)
{
    // Configure and enable RTC for backup register access

    persistentObjectRTCEnable();

    // XXX Magic value checking may be sufficient

    uint32_t wasSoftReset;

#if defined(UM324xF)
    // RCM_RFR accumulates across warm resets; systemInit() clears it after persistentObjectInit() runs
    wasSoftReset = LL_RCM_IsActiveFlag_SOFTRST();
#elif defined(AT32F43x)
    wasSoftReset = crm_flag_get(CRM_SW_RESET_FLAG);
#elif defined(STM32H7)
    wasSoftReset = RCC->RSR & RCC_RSR_SFTRSTF;
#else
    wasSoftReset = RCC->CSR & RCC_CSR_SFTRSTF;
#endif

    if (!wasSoftReset || (persistentObjectRead(PERSISTENT_OBJECT_MAGIC) != PERSISTENT_OBJECT_MAGIC_VALUE)) {
        for (int i = 1; i < PERSISTENT_OBJECT_COUNT; i++) {
            persistentObjectWrite(i, 0);
        }
        persistentObjectWrite(PERSISTENT_OBJECT_MAGIC, PERSISTENT_OBJECT_MAGIC_VALUE);
    }
}
