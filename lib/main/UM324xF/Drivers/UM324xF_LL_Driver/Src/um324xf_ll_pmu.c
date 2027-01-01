/**
  ******************************************************************************
  * @file    um324xf_ll_pmu.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   PMU LL module driver.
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
#if defined(USE_FULL_LL_DRIVER)

/* Includes ------------------------------------------------------------------*/
#include "um324xf_ll_pmu.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined(PMU)

/** @addtogroup PMU_LL
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @defgroup PMU_LL_Private_Constants PMU Private Constants
  * @{
  */
/* Register reset values */
#define PMU_MR_RESET_VALUE                 0x00000000U   /*!< Run mode, 1.1 V core, BKSRAM powered, Stop on RCH */
#define PMU_PDWKCR_RESET_VALUE             0x00000000U   /*!< no wake-up source, rising edges */
#define PMU_PUSTCR_RESET_VALUE             0x0000007FU   /*!< 128 x 32 kHz periods */
#define PMU_VDCR_RESET_VALUE               0x0000A701U   /*!< LVDS = 2.58 V, BORS = 2.24 V, PDRS level 0, PDR on, BOR off, LVD off */
#define PMU_VDCR_DEINIT_VALUE              (PMU_VDCR_RESET_VALUE | PMU_VDCR_BOR_EN)   /*!< reset value + BOR_EN, which must be 1 in use (PDRS / BORS replaced by the current levels) */
#define PMU_SASR_RESET_VALUE               0x00000234U   /*!< LVD / BOR reset the PMU, XTL detector off, no battery */
#define PMU_SASR_DEINIT_VALUE              0x00000034U   /*!< reset value without CORE_PDN_FLAG (bit 9, a flag cleared by RST_FLAG_CLR) */
#define PMU_XTLCR_RESET_VALUE              0x00009240U   /*!< XTL tuning 4/4/4/4, XTL off, RCL selected */
/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/* Private function prototypes -----------------------------------------------*/

/* Exported functions --------------------------------------------------------*/
/** @addtogroup PMU_LL_Exported_Functions
  * @{
  */

/** @addtogroup PMU_LL_EF_Init
  * @{
  */

/**
  * @brief  Reset the PMU configuration to its default state.
  * @note   Restores PMU_MR, PMU_PDWKCR, PMU_PUSTCR, PMU_SASR and PMU_XTLCR to
  *         their documented reset values, clears the wake-up and PMU reset
  *         flags and switches the RCL on. Exceptions (2026-10-18):
  *         - PMU_VDCR: PDR and BOR on (the manual requires BOR_EN = 1 in
  *           operation), LVD off and LVDS at its reset value, but the PDR /
  *           BOR levels (PDRS, BORS) are kept: the reset BOR level is 2.24 V,
  *           SystemInit() sets 1.85 V, and a supply below about 2.3 V would
  *           be reset at once.
  *         - PMU_RCLCR: only RCL_PD is cleared. The manual gives the reset
  *           value 0xXXXXXXXX with bits 31:1 reserved; on the board the register
  *           read 0x000011AA, which a write of 0 would change.
  *         - PMU_SASR: CORE_PDN_FLAG is not written with 1.
  *         SystemInit() of the template also programs SASR (BAT_SEL = 1,
  *         BOR_PMU_EN = 0), so a project that relies on it must restore it
  *         after this call.
  * @note   PMU_FCCR / PMU_FRCR (peripheral clocks and resets, um324xf_ll_bus.h)
  *         and the write protection are not modified.
  * @note   Not to be called while the system runs on the 32 kHz clock: the PMU
  *         registers are not accessible then.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: PMU registers are de-initialized
  *          - ERROR: PMU is write protected, nothing was changed
  */
ErrorStatus LL_PMU_DeInit(void)
{
  if (LL_PMU_IsUnlocked() == 0U)
  {
    return ERROR;
  }

  /* Wake-up: disable every source first (required before clearing the flags), then clear the flags */
  LL_PMU_WriteReg(PDWKCR, PMU_PDWKCR_RESET_VALUE);
  LL_PMU_WriteReg(PDWKCR, PMU_PDWKCR_IO_WK_CLR);

  LL_PMU_WriteReg(MR, PMU_MR_RESET_VALUE);
  LL_PMU_WriteReg(PUSTCR, PMU_PUSTCR_RESET_VALUE);
  /* VDCR: reset value with BOR_EN = 1, but the PDR / BOR levels kept */
  LL_PMU_WriteReg(VDCR, (PMU_VDCR_DEINIT_VALUE & ~(PMU_VDCR_PDRS | PMU_VDCR_BORS)) |
                        (LL_PMU_ReadReg(VDCR) & (PMU_VDCR_PDRS | PMU_VDCR_BORS)));

  /* SASR: reset value (CORE_PDN_FLAG not written) plus RST_FLAG_CLR, which
     clears the PMU reset flags */
  LL_PMU_WriteReg(SASR, PMU_SASR_DEINIT_VALUE | PMU_SASR_RST_FLAG_CLR);

  /* 32 kHz clocks: RCL running (bits 31:1 of RCLCR untouched), RCL selected, XTL off */
  CLEAR_BIT(PMU->RCLCR, PMU_RCLCR_RCL_PD);
  LL_PMU_WriteReg(XTLCR, PMU_XTLCR_RESET_VALUE);

  return SUCCESS;
}

/**
  * @}
  */

/**
  * @}
  */

#endif /* defined(PMU) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
