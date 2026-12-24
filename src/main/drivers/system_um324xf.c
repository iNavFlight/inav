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
 * UM324xF system clock tree and low-level initialization:
 *   UM3241F: PLL0 = (XTH / DM) * 576 / 2 = 288 MHz = SYSCLK = HCLK (VCO 576 MHz)
 *   UM3247F: PLL0 = (XTH / DM) * 336 / 1 = 336 MHz = SYSCLK = HCLK (VCO 336 MHz)
 *   APB0 = SYSCLK / 2, APB1 = APB2 = SYSCLK, APB3 = SYSCLK / 4
 *   USB / SDIO = 48 MHz (PLL0 / 6 at 288 MHz, PLL0 / 7 at 336 MHz)
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#include "drivers/nvic.h"
#include "drivers/persistent.h"
#include "drivers/qspi_xip_um324xf.h"
#include "drivers/system.h"

#if (HSE_VALUE % 1000000) != 0
#error "UM324xF: HSE_VALUE must be a whole number of MHz (PLL0 reference is 1 MHz)"
#endif

void enableGPIOPowerUsageAndNoiseReductions(void)
{
    const uint32_t gpio = LL_AHB1_PERIPH_GPIOA | LL_AHB1_PERIPH_GPIOB | LL_AHB1_PERIPH_GPIOC |
                          LL_AHB1_PERIPH_GPIOD | LL_AHB1_PERIPH_GPIOE | LL_AHB1_PERIPH_GPIOH;

    LL_AHB1_EnableClock(gpio);
    LL_AHB1_ReleaseReset(gpio);

    LL_AHB0_EnableClock(LL_AHB0_PERIPH_DMA1 | LL_AHB0_PERIPH_DMA2);
    LL_AHB0_ReleaseReset(LL_AHB0_PERIPH_DMA1 | LL_AHB0_PERIPH_DMA2);
}

bool isMPUSoftReset(void)
{
    return (cachedRccCsrValue & RCM_RFR_SOFTRSTF) != 0;
}

uint32_t systemBootloaderAddress(void)
{
    return 0x04004000;
}

#ifdef UM3247F
#define UM324XF_PLL_DN       336
#define UM324XF_PLL_DP       1
#define UM324XF_USB_SDIO_DIV LL_RCM_USB_SDIO_DIV_7
#else
#define UM324XF_PLL_DN       576
#define UM324XF_PLL_DP       2
#define UM324XF_USB_SDIO_DIV LL_RCM_USB_SDIO_DIV_6
#endif

static void systemClockConfig(void)
{
    LL_UTILS_PLLInitTypeDef pll = {
        .PLLDM = HSE_VALUE / 1000000,
        .PLLDN = UM324XF_PLL_DN,
        .PLLDP = UM324XF_PLL_DP,
    };
    LL_UTILS_ClkInitTypeDef clk = {
        .AHBCLKDivider  = LL_RCM_SYSCLK_DIV_1,
        .APB0CLKDivider = LL_RCM_APB0_DIV_2,
        .APB1CLKDivider = LL_RCM_APB1_DIV_1,
        .APB2CLKDivider = LL_RCM_APB2_DIV_1,
        .APB3CLKDivider = LL_RCM_APB3_DIV_4,
    };

    if (LL_PLL_ConfigSystemClock_XTH(HSE_VALUE, LL_UTILS_XTHBYPASS_OFF,
                                     LL_RCM_XTH_FEEDBACK_500K,
                                     LL_RCM_XTH_STABTIME_32768CYCLES,
                                     &pll, &clk) != SUCCESS) {
        SystemCoreClockUpdate();
        return;
    }

    LL_RCM_SetUSBSDIOPrescaler(UM324XF_USB_SDIO_DIV);

    // Line prefetch may only be modified while ICACHE and DCACHE are disabled
    LL_CACHE_Disable(ICACHE);
    while (LL_CACHE_GetState(ICACHE) != LL_CACHE_STATE_OFF);
    LL_CACHE_Disable(DCACHE);
    while (LL_CACHE_GetState(DCACHE) != LL_CACHE_STATE_OFF);
    LL_FLASH_EnablePrefetch();
    LL_CACHE_Enable(ICACHE);
    while (LL_CACHE_GetState(ICACHE) != LL_CACHE_STATE_ON);
    LL_CACHE_Enable(DCACHE);
    while (LL_CACHE_GetState(DCACHE) != LL_CACHE_STATE_ON);

    SystemCoreClockUpdate();
}

void systemInit(void)
{
    // persistentObjectInit() and checkForBootLoaderRequest() already ran in Reset_Handler

    systemClockConfig();

    // Cold code (XIP) and CODERAM load images reside in the co-packaged QSPI Flash;
    // enter DFU if the QSPI partition was not programmed or belongs to a different build
    if (!qspiXipInit()) {
        systemResetToBootloader();
    }

    // Copy FAST_CODE (.tcm_code) from QSPI Flash into 0-wait-state CODERAM
    initialiseMemorySections();
    __DSB();
    __ISB();

    NVIC_SetPriorityGrouping(NVIC_PRIORITY_GROUPING);

    // RCM_RFR accumulates across warm resets until POR; snapshot and clear it
    cachedRccCsrValue = RCM->RFR;
    LL_RCM_ClearResetFlags();

    // Relocate the interrupt vector table into 0-wait-state SRAM1 before IRQs are enabled
    extern uint8_t isr_vector_table_base;
    extern uint8_t isr_vector_table_end;
    extern uint8_t _ram_isr_vector_start;
    memcpy(&_ram_isr_vector_start, &isr_vector_table_base,
           (size_t)(&isr_vector_table_end - &isr_vector_table_base));
    __DSB();
    SCB->VTOR = (uint32_t)&_ram_isr_vector_start;
    __DSB();
    __ISB();

    enableGPIOPowerUsageAndNoiseReductions();

    // Delay DWT CYCCNT init 50 ms so an SWD debug probe disconnecting right
    // after flashing does not leave DEMCR.TRCENA cleared; SysTick_Handler()
    // also guards TRCENA against later probe disconnects.
    LL_Init1msTick(SystemCoreClock);
    LL_mDelay(50);
    cycleCounterInit();

    SysTick_Config(SystemCoreClock / 1000);
}
