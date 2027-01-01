/**
  ******************************************************************************
  * @file    system_um324xf.c
  * @author  UM Team
  * @version V1.0.0
  * @brief   CMSIS Cortex-M4 Device Peripheral Access Layer System Source File.
  *
  *   Reset state of the UM324xF clock tree:
  *      RCH 48 MHz enabled, RCM_CFGR0.RCH_DIV = /2  ->  SYSCLK = 24 MHz
  *      AHB_DIV = /1, APB0_DIV = /2, APB1_DIV = /1, APB2_DIV = /1, APB3_DIV = /4
  *   RCH_DIV sits between the RC oscillator and the system clock multiplexer,
  *   so the core starts at 24 MHz rather than 48 MHz.
  * @attention
  *
  * Copyright (c) 2026 Unicmicro
  * SPDX-License-Identifier: Apache-2.0
  *
  * Licensed under the Apache License, Version 2.0 (the "License");
  * you may not use this file except in compliance with the License.
  * You may obtain a copy of the License at
  *
  *     http://www.apache.org/licenses/LICENSE-2.0
  *
  * Unless required by applicable law or agreed to in writing, software
  * distributed under the License is distributed on an "AS IS" BASIS,
  * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  * See the License for the specific language governing permissions and
  * limitations under the License.
  *
  ******************************************************************************
  */

#include "um324xf.h"

#if !defined(XTH_VALUE)
  #define XTH_VALUE    12000000U
#endif

#if !defined(RCH_VALUE)
  #define RCH_VALUE    48000000U
#endif

#if !defined(XTL_VALUE)
  #define XTL_VALUE    32768U
#endif

#if !defined(RCL_VALUE)
  #define RCL_VALUE    32000U
#endif

uint32_t SystemCoreClock = 24000000U;

/* AHB / APB prescaler encoding (RCM_CFGR0): 4'b0xxx = /1, 4'b1000 = /2 .. 4'b1111 = /256 */
const uint8_t AHBPrescTable[16] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8};
const uint8_t APBPrescTable[16] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8};

/**
  * @brief  Setup the microcontroller system:
  *         - unlock PMU and RCM registers (RCMPR stays unlocked for runtime peripheral clock gating),
  *         - configure PDR/BOR thresholds,
  *         - enable FPU and analog boost mode (errata B0),
  *         - safely return the RCM clock tree to its reset 24 MHz state.
  */
void SystemInit(void)
{
    WRITE_REG(PMU->CPR, 0x0000ABCDUL);
    WRITE_REG(RCM->RCMPR, 0xA5A55A5AUL);

    /* PDR 1.87 V rising / 1.77 V falling, BOR 1.85 V, BOR_EN = 1, PDR_EN = 1 */
    WRITE_REG(PMU->VDCR, 0x0000A383UL);
    WRITE_REG(PMU->SASR, 0x00000025UL);

#if (__FPU_PRESENT == 1) && (__FPU_USED == 1)
    SCB->CPACR |= ((3UL << 10 * 2) | (3UL << 11 * 2));
#endif

    /* Vendor analog startup sequence ("boost mode enable", errata B0) */
    *(__IO uint32_t *)0x400801C0UL = 0x77BBBB77UL;
    *(__IO uint32_t *)0x40080000UL = 0xA5A55A5AUL;
    *(__IO uint32_t *)0x40080038UL = ((*(__IO uint32_t *)0x40080038UL) & 0xFFFFFFF0UL) | 0xAUL;
    *(__IO uint32_t *)0x400801C0UL = 0x00000000UL;

    /* Raise Flash wait states to the 336 MHz worst case before switching clocks
       so warm restarts from a high-speed PLL configuration cannot fault */
    WRITE_REG(EFC->TIME, 0xA500614FUL);

    SET_BIT(RCM->CR0, RCM_CR0_RCH_EN_Msk);
    while (READ_BIT(RCM->CR0, RCM_CR0_RCH_STB_Msk) != RCM_CR0_RCH_STB_Msk) {
    }

    MODIFY_REG(RCM->CFGR0, RCM_CFGR0_SYS_SW_Msk, 0 << RCM_CFGR0_SYS_SW_Pos);
    while (READ_BIT(RCM->CFGR0, RCM_CFGR0_SYS_SWS_Msk) != 0) {
    }

    WRITE_REG(RCM->CR0, 0x00200421UL);
    WRITE_REG(RCM->CFGR0, 0x09008040UL);
    WRITE_REG(RCM->CFGR1, 0xFF062002UL);
    WRITE_REG(RCM->PLL0CFGR0, 0x00010388UL);
    WRITE_REG(RCM->PLL0CFGR1, 0x00000000UL);
    WRITE_REG(RCM->PLL0CFGR2, 0x08000000UL);
    WRITE_REG(RCM->PLL1CFGR0, 0x00010390UL);
    WRITE_REG(RCM->PLL1CFGR1, 0x00000000UL);
    WRITE_REG(RCM->PLL1CFGR2, 0x08000000UL);
    WRITE_REG(RCM->PLLTSR, 0x00012EE0UL);
    WRITE_REG(RCM->CIER, 0x00000000UL);
    WRITE_REG(RCM->CIFR, 0xFFFFFFFFUL);

    /* Flash timing for 24 MHz (0 wait states) */
    WRITE_REG(EFC->TIME, 0xA5000017UL);
}

void SystemCoreClockUpdate(void)
{
    uint32_t cfgr0 = RCM->CFGR0;
    uint32_t rchdiv = ((cfgr0 & RCM_CFGR0_RCH_DIV) >> RCM_CFGR0_RCH_DIV_Pos) + 1U;
    uint32_t sysclk;

    switch ((cfgr0 & RCM_CFGR0_SYS_SWS) >> RCM_CFGR0_SYS_SWS_Pos) {
    case 0x00U:
        sysclk = RCH_VALUE / rchdiv;
        break;

    case 0x01U:
        sysclk = XTH_VALUE;
        break;

    case 0x02U: {
        uint32_t pllm = (RCM->PLL0CFGR0 & RCM_PLL0CFGR0_PLL0_DM) >> RCM_PLL0CFGR0_PLL0_DM_Pos;
        uint32_t plln = (RCM->PLL0CFGR0 & RCM_PLL0CFGR0_PLL0_DN) >> RCM_PLL0CFGR0_PLL0_DN_Pos;
        uint32_t pllp = (RCM->PLL0CFGR0 & RCM_PLL0CFGR0_PLL0_DP) >> RCM_PLL0CFGR0_PLL0_DP_Pos;
        if ((pllm == 0U) || (pllp == 0U)) {
            sysclk = 0U;
            break;
        }
        uint32_t fref_khz = ((RCM->CR0 & RCM_CR0_PLLSRC) != 0U) ? (XTH_VALUE / 1000U) : ((RCH_VALUE / rchdiv) / 1000U);
        uint32_t vco_khz = (fref_khz * plln) / pllm;
        if (((RCM->PLL0CFGR2 & RCM_PLL0CFGR2_MODE) >> RCM_PLL0CFGR2_MODE_Pos) == 1U) {
            vco_khz += ((fref_khz * ((RCM->PLL0CFGR2 & RCM_PLL0CFGR2_FRAC) >> 8)) >> 16) / pllm;
        }
        sysclk = (vco_khz / pllp) * 1000U;
        break;
    }

    default:
        sysclk = ((PMU->XTLCR & PMU_XTLCR_LSCLK_SEL) != 0U) ? XTL_VALUE : RCL_VALUE;
        break;
    }

    SystemCoreClock = sysclk >> AHBPrescTable[(cfgr0 & RCM_CFGR0_AHB_DIV) >> RCM_CFGR0_AHB_DIV_Pos];
}
