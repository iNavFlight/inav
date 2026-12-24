/**
  ******************************************************************************
  * @file    um324xf_ll_efc.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   EFC LL module driver.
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
#include "um324xf_ll_efc.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined(EFC)

/** @addtogroup EFC_LL
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @defgroup EFC_LL_Private_Constants EFC Private Constants
  * @{
  */
#define EFC_CTRL_RESET_VALUE               0x00000000U   /*!< no operation selected, verifies off */
#define EFC_INTEN_RESET_VALUE              0x00000000U
#define EFC_INTSTATUS_CLEAR_ALL            (EFC_INTSTATUS_OPDS | EFC_INTSTATUS_VDDLS | EFC_INTSTATUS_PVFS | EFC_INTSTATUS_EVFS)
#define EFC_LPCR_RESET_VALUE               0x00000000U   /*!< sleep mode in low power */
#define EFC_HCLK_MAX                       336000000U    /*!< vendor maximum HCLK: 6 wait cycles, FREQ = 335 (as SystemInit) */
/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup EFC_LL_Private_Macros EFC Private Macros
  * @{
  */
/* Range checks written as (addr - base) < size: no "comparison always true" warning for base 0 */
#define IS_LL_EFC_MAIN_ADDRESS(__ADDR__)   ((((__ADDR__) - LL_EFC_MAIN_BASE) < LL_EFC_MAIN_SIZE) || \
                                            (((__ADDR__) - FLASH_ALIAS_BASE) < LL_EFC_MAIN_SIZE))
#define IS_LL_EFC_USER_ADDRESS(__ADDR__)   (((__ADDR__) - LL_EFC_USER_BASE) < LL_EFC_USER_SIZE)
#define IS_LL_EFC_OTP_ADDRESS(__ADDR__)    (((__ADDR__) - LL_EFC_OTP_BASE) < LL_EFC_OTP_SIZE)
/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/
static void EFC_WaitReady(void);

/* Exported functions --------------------------------------------------------*/
/** @addtogroup EFC_LL_Exported_Functions
  * @{
  */

/** @addtogroup EFC_LL_EF_Init
  * @{
  */

/**
  * @brief  Reset the EFC control registers to their default state.
  * @note   A program / erase operation in progress is first waited for
  *         (EFC_WaitReady(), no timeout).
  * @note   EFC_CTRL, EFC_INTEN and EFC_LPCR are restored, the interrupt flags
  *         cleared and the Flash locked. EFC_TIME is NOT touched: it must keep
  *         matching the running HCLK (use LL_EFC_ConfigTimingForHCLK()).
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: EFC registers are de-initialized
  */
ErrorStatus LL_EFC_DeInit(void)
{
  /* Let a program / erase operation in progress finish */
  EFC_WaitReady();

  LL_EFC_WriteReg(CTRL, EFC_CTRL_RESET_VALUE);
  LL_EFC_WriteReg(INTEN, EFC_INTEN_RESET_VALUE);
  LL_EFC_WriteReg(INTSTATUS, EFC_INTSTATUS_CLEAR_ALL);
  LL_EFC_WriteReg(LPCR, LL_EFC_REG_WRITE_KEY | EFC_LPCR_RESET_VALUE);
  LL_EFC_Lock();

  return SUCCESS;
}

/**
  * @brief  Program the Flash timing (read wait cycles and FREQ) for a given HCLK.
  * @note   Call it BEFORE raising the system clock and AFTER lowering it.
  *         The extra read cycles (RECYC) are kept.
  * @param  HCLKFrequency HCLK frequency in Hz (the EFC runs on HCLK)
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: EFC_TIME programmed
  *          - ERROR: HCLKFrequency is 0 or above the maximum HCLK (336 MHz)
  */
ErrorStatus LL_EFC_ConfigTimingForHCLK(uint32_t HCLKFrequency)
{
  if ((HCLKFrequency == 0U) || (HCLKFrequency > EFC_HCLK_MAX))
  {
    return ERROR;
  }

  LL_EFC_ConfigTiming(LL_EFC_CALC_LATENCY(HCLKFrequency), LL_EFC_CALC_FREQ(HCLKFrequency), LL_EFC_GetReadExtraCycles());

  return SUCCESS;
}

/**
  * @brief  Program one 32-bit word (main, user option or OTP area) with read-back verify.
  * @note   A program / erase operation in progress is first waited for
  *         (EFC_WaitReady(), no timeout).
  * @note   Sequence of the manual's program procedure: interrupts masked, single program
  *         mode + verify, unlock, write, wait idle, restore EFC_CTRL, unmask,
  *         lock. EFC_TIME.FREQ must match HCLK (LL_EFC_ConfigTimingForHCLK()).
  * @param  Address Word aligned address in the main area (or its 0x08000000
  *         alias), the user option area or the OTP area
  * @param  Data Word to program
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: word programmed and verified
  *          - ERROR: bad address / alignment, or verify failed
  */
ErrorStatus LL_EFC_ProgramWord(uint32_t Address, uint32_t Data)
{
  uint32_t primask;
  ErrorStatus status = SUCCESS;

  if (((Address & 0x3U) != 0U) ||
      !(IS_LL_EFC_MAIN_ADDRESS(Address) || IS_LL_EFC_USER_ADDRESS(Address) || IS_LL_EFC_OTP_ADDRESS(Address)))
  {
    return ERROR;
  }
  /* Let a program / erase operation in progress finish */
  EFC_WaitReady();

  /* 1. mask interrupts */
  primask = __get_PRIMASK();
  __disable_irq();

  /* 2. single program mode with verify */
  LL_EFC_WriteReg(CTRL, EFC_CTRL_PROGS | EFC_CTRL_PROGVE);
  LL_EFC_WriteReg(INTSTATUS, EFC_INTSTATUS_OPDS | EFC_INTSTATUS_PVFS);

  /* 3. unlock, 4. write the data to the Flash address, 5. wait until idle */
  LL_EFC_Unlock();
  *(__IO uint32_t *)Address = Data;
  EFC_WaitReady();

  if (LL_EFC_IsActiveFlag_PVF() != 0U)
  {
    LL_EFC_ClearFlag_PVF();
    status = ERROR;
  }

  /* 6. restore EFC_CTRL, 7. unmask interrupts, 8. lock */
  LL_EFC_WriteReg(CTRL, EFC_CTRL_RESET_VALUE);
  __set_PRIMASK(primask);
  LL_EFC_Lock();

  return status;
}

/**
  * @brief  Erase one 8 KB page of the main area with blank check.
  * @note   A program / erase operation in progress is first waited for
  *         (EFC_WaitReady(), no timeout).
  * @note   Sequence of the manual's page erase procedure: interrupts masked, page erase mode
  *         + verify, unlock, dummy write into the page, wait idle, restore
  *         EFC_CTRL, lock, unmask. The OTP area cannot be erased.
  * @param  PageAddress Any address inside the page (main area or its alias)
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: page erased and blank
  *          - ERROR: address outside the main area, or blank check failed
  */
ErrorStatus LL_EFC_ErasePage(uint32_t PageAddress)
{
  uint32_t primask;
  ErrorStatus status = SUCCESS;

  if (!IS_LL_EFC_MAIN_ADDRESS(PageAddress))
  {
    return ERROR;
  }
  /* Let a program / erase operation in progress finish */
  EFC_WaitReady();

  primask = __get_PRIMASK();
  __disable_irq();

  LL_EFC_WriteReg(CTRL, EFC_CTRL_PERASES | EFC_CTRL_ERASEVE);
  LL_EFC_WriteReg(INTSTATUS, EFC_INTSTATUS_OPDS | EFC_INTSTATUS_EVFS);

  LL_EFC_Unlock();
  *(__IO uint32_t *)(PageAddress & ~(LL_EFC_PAGE_SIZE - 1U)) = 0xFFFFFFFFU;
  EFC_WaitReady();

  if (LL_EFC_IsActiveFlag_EVF() != 0U)
  {
    LL_EFC_ClearFlag_EVF();
    status = ERROR;
  }

  LL_EFC_WriteReg(CTRL, EFC_CTRL_RESET_VALUE);
  LL_EFC_Lock();
  __set_PRIMASK(primask);

  return status;
}

/**
  * @brief  Erase the whole main area (all 64 pages) with blank check.
  * @note   A program / erase operation in progress is first waited for
  *         (EFC_WaitReady(), no timeout).
  * @note   Sequence of the manual's mass erase procedure. The code that calls this function
  *         is itself in the main area unless it runs from SRAM: the function
  *         does not check that.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: main area erased and blank
  *          - ERROR: blank check failed
  */
ErrorStatus LL_EFC_MassErase(void)
{
  uint32_t primask;
  ErrorStatus status = SUCCESS;

  /* Let a program / erase operation in progress finish */
  EFC_WaitReady();

  primask = __get_PRIMASK();
  __disable_irq();

  LL_EFC_WriteReg(CTRL, EFC_CTRL_MERASES | EFC_CTRL_ERASEVE);
  LL_EFC_WriteReg(INTSTATUS, EFC_INTSTATUS_OPDS | EFC_INTSTATUS_EVFS);

  LL_EFC_Unlock();
  *(__IO uint32_t *)LL_EFC_MAIN_BASE = 0xFFFFFFFFU;
  EFC_WaitReady();

  if (LL_EFC_IsActiveFlag_EVF() != 0U)
  {
    LL_EFC_ClearFlag_EVF();
    status = ERROR;
  }

  LL_EFC_WriteReg(CTRL, EFC_CTRL_RESET_VALUE);
  LL_EFC_Lock();
  __set_PRIMASK(primask);

  return status;
}

/**
  * @}
  */

/**
  * @}
  */

/** @defgroup EFC_LL_Private_Functions EFC Private functions
  * @{
  */

/**
  * @brief  Wait until the Flash controller is idle
  * @retval None
  */
static void EFC_WaitReady(void)
{
  while (LL_EFC_IsActiveFlag_RDY() == 0U)
  {
  }
}

/**
  * @}
  */

#endif /* defined(EFC) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
