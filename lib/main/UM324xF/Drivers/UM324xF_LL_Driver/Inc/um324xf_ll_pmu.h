/**
  ******************************************************************************
  * @file    um324xf_ll_pmu.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of PMU LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL PMU driver contains a set of generic APIs that can be used to
    configure the Power Management Unit of the UM324xF:
      (+) Low power modes (Run / Stop / Standby / DeepStandby) and their
          options (STOP clock, BKSRAM power, core voltage)
      (+) Wake-up sources (PA0 / PA2 / PC0 / PC2 / PC3 / PC13 / RESETN pins,
          RTC alarm and tamper, IWDT, LPUART, LPTIM1/2), edge selection and
          wake-up flags
      (+) Voltage supervisors: PDR, BOR (with its thresholds) and LVD
          (threshold, filter, reset / interrupt)
      (+) PMU reset flags (PDR, BOR, LVD, core power down, XTL failure)
      (+) 32 kHz clocks: XTL enable and tuning, RCL enable, RCL / XTL selection
      (+) Register write protection

    [..]
    UM324xF specifics:
      (+) Write protection: the PMU configuration registers are writable only
          after LL_PMU_Unlock() has written 0xABCD to PMU_CPR; 0x459E locks
          them again. PMU_CPR reads 1 when unlocked and 0 when locked, not
          the key (board test 2026-10-18). SystemInit() of the system_um324xf.c
          template unlocks the PMU and leaves it unlocked.
      (+) PMU_VDCR.BOR_EN and PDR_EN must be 1 in normal operation; BOR_EN resets to 0 and is set by SystemInit().
      (+) The PMU registers cannot be accessed while the system clock is the
          32 kHz clock (XTL or RCL).
      (+) Entering a low power mode also needs EFC_Sys_Mode (um324xf_ll_efc.h)
          and, for Stop / Standby / DeepStandby, SLEEPDEEP in the Cortex-M4
          SCB (LL_LPM_EnableDeepSleep() in um324xf_ll_cortex.h), followed by
          WFI / WFE.
      (+) The clock enable / reset bits of the PMU-domain peripherals
          (LPUART, IWDT, LPTIM1/2, RTC; PMU_FCCR / PMU_FRCR) are in
          um324xf_ll_bus.h (LL_PMU_EnableClock etc.).

  @endverbatim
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

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_PMU_H
#define UM324XF_LL_PMU_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined(PMU)

/** @defgroup PMU_LL PMU
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/* Private macros ------------------------------------------------------------*/
/* Exported types ------------------------------------------------------------*/
/* Exported constants --------------------------------------------------------*/
/** @defgroup PMU_LL_Exported_Constants PMU Exported Constants
  * @{
  */

/** @defgroup PMU_LL_EC_KEY Register keys
  * @{
  */
#define LL_PMU_UNLOCK_KEY                  0x0000ABCDU   /*!< Written to PMU_CPR: PMU configuration registers writable */
#define LL_PMU_LOCK_KEY                    0x0000459EU   /*!< Written to PMU_CPR: PMU configuration registers write protected */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_CLEAR_FLAG Clear Flags Defines
  * @brief    Flags defines which can be used with LL_PMU_WriteReg function
  * @{
  */
#define LL_PMU_PDWKCR_IO_WK_CLR            PMU_PDWKCR_IO_WK_CLR        /*!< Clear all pin wake-up flags */
#define LL_PMU_SASR_RST_FLAG_CLR           PMU_SASR_RST_FLAG_CLR       /*!< Clear all PMU reset flags */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_GET_FLAG Get Flags Defines
  * @brief    Flags defines which can be used with LL_PMU_ReadReg function
  * @{
  */
#define LL_PMU_PDWKCR_PA0_WK_FLAG          PMU_PDWKCR_PA0_WK_FLAG      /*!< PA0 wake-up flag */
#define LL_PMU_PDWKCR_PA2_WK_FLAG          PMU_PDWKCR_PA2_WK_FLAG      /*!< PA2 wake-up flag */
#define LL_PMU_PDWKCR_PC0_WK_FLAG          PMU_PDWKCR_PC0_WK_FLAG      /*!< PC0 wake-up flag */
#define LL_PMU_PDWKCR_PC2_WK_FLAG          PMU_PDWKCR_PC2_WK_FLAG      /*!< PC2 wake-up flag */
#define LL_PMU_PDWKCR_PC3_WK_FLAG          PMU_PDWKCR_PC3_WK_FLAG      /*!< PC3 wake-up flag */
#define LL_PMU_PDWKCR_PC13_WK_FLAG         PMU_PDWKCR_PC13_WK_FLAG     /*!< PC13 wake-up flag */
#define LL_PMU_PDWKCR_RESETN_WK_FLAG       PMU_PDWKCR_RESETN_WK_FLAG   /*!< RESETN wake-up flag */
#define LL_PMU_SASR_PDR_FLAG               PMU_SASR_PDR_FLAG           /*!< PDR reset flag */
#define LL_PMU_SASR_CORE_PDN_FLAG          PMU_SASR_CORE_PDN_FLAG      /*!< Core power-down reset flag */
#define LL_PMU_SASR_XTL_RSTN_FLAG          PMU_SASR_XTL_RSTN_FLAG      /*!< XTL clock failure flag */
#define LL_PMU_SASR_BOR_FLAG               PMU_SASR_BOR_FLAG           /*!< BOR reset flag */
#define LL_PMU_SASR_LVD_FLAG               PMU_SASR_LVD_FLAG           /*!< LVD reset flag */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_MODE Low power mode
  * @{
  */
#define LL_PMU_MODE_RUN                    0x00000000U                               /*!< Run mode (reset value) */
#define LL_PMU_MODE_STOP                   PMU_MR_PMU_MODE_0                         /*!< Stop mode: RCH / XTH / PLL stopped, 32 kHz clocks and peripherals kept */
#define LL_PMU_MODE_STANDBY                PMU_MR_PMU_MODE_1                         /*!< Standby mode: core domain powered down, 32 kHz clock running */
#define LL_PMU_MODE_DEEPSTANDBY            (PMU_MR_PMU_MODE_1 | PMU_MR_PMU_MODE_0)   /*!< DeepStandby mode: core domain powered down, 32 kHz clock stopped */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_STOP_CLKSOURCE Clock used after wake-up from Stop mode
  * @{
  */
#define LL_PMU_STOP_CLKSOURCE_RCH          0x00000000U                 /*!< Switch to RCH before entering Stop mode, wake up on RCH (reset value) */
#define LL_PMU_STOP_CLKSOURCE_KEEP         PMU_MR_STOP_CLK_SEL         /*!< Keep the clock used before Stop mode (e.g. PLL0); needs RCM_PLLTSR.PLL_LT_EN = 1 for a PLL clock */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_CORE_VOLTAGE Core (MLDO) output voltage
  * @{
  */
#define LL_PMU_CORE_VOLTAGE_1V1            0x00000000U                 /*!< 1.1 V core voltage (reset value) */
#define LL_PMU_CORE_VOLTAGE_0V9            PMU_MR_VOLTAGE_SEL          /*!< 0.9 V core voltage */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_WAKEUP_PIN Wake-up pins
  * @note   Each constant combines the enable bit, the edge bit and the flag bit of the pin in PMU_PDWKCR.
  * @{
  */
#define LL_PMU_WAKEUP_PIN_PA0              (PMU_PDWKCR_PA0_WKE  | PMU_PDWKCR_PA0_WKEG  | PMU_PDWKCR_PA0_WK_FLAG)    /*!< PA0 */
#define LL_PMU_WAKEUP_PIN_PA2              (PMU_PDWKCR_PA2_WKE  | PMU_PDWKCR_PA2_WKEG  | PMU_PDWKCR_PA2_WK_FLAG)    /*!< PA2 */
#define LL_PMU_WAKEUP_PIN_PC0              (PMU_PDWKCR_PC0_WKE  | PMU_PDWKCR_PC0_WKEG  | PMU_PDWKCR_PC0_WK_FLAG)    /*!< PC0 */
#define LL_PMU_WAKEUP_PIN_PC2              (PMU_PDWKCR_PC2_WKE  | PMU_PDWKCR_PC2_WKEG  | PMU_PDWKCR_PC2_WK_FLAG)    /*!< PC2 */
#define LL_PMU_WAKEUP_PIN_PC3              (PMU_PDWKCR_PC3_WKE  | PMU_PDWKCR_PC3_WKEG  | PMU_PDWKCR_PC3_WK_FLAG)    /*!< PC3 */
#define LL_PMU_WAKEUP_PIN_PC13             (PMU_PDWKCR_PC13_WKE | PMU_PDWKCR_PC13_WKEG | PMU_PDWKCR_PC13_WK_FLAG)   /*!< PC13 (Standby1 / DeepStandby only) */
#define LL_PMU_WAKEUP_PIN_RESETN           (PMU_PDWKCR_RSTN_WKE | PMU_PDWKCR_RESETN_WK_FLAG)                        /*!< RESETN pin (falling edge only) */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_WAKEUP_EVENT Wake-up events (peripheral interrupts)
  * @{
  */
#define LL_PMU_WAKEUP_EVENT_RTC_ALARM      PMU_PDWKCR_RTC_ALARM_WKE    /*!< RTC alarm interrupt */
#define LL_PMU_WAKEUP_EVENT_RTC_TAMPER     PMU_PDWKCR_RTC_TAMP_WKE     /*!< RTC tamper interrupt (PC13 in DeepStandby mode) */
#define LL_PMU_WAKEUP_EVENT_IWDT           PMU_PDWKCR_IWDT_WKE         /*!< IWDT interrupt */
#define LL_PMU_WAKEUP_EVENT_LPUART         PMU_PDWKCR_LPUART_WKE       /*!< LPUART interrupt */
#define LL_PMU_WAKEUP_EVENT_LPTIM1         PMU_PDWKCR_LPTIM1_WKE       /*!< LPTIM1 interrupt */
#define LL_PMU_WAKEUP_EVENT_LPTIM2         PMU_PDWKCR_LPTIM2_WKE       /*!< LPTIM2 interrupt */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_WAKEUP_POLARITY Wake-up pin edge
  * @{
  */
#define LL_PMU_WAKEUP_POLARITY_RISING      0x00000000U                 /*!< Rising edge wakes up (reset value) */
#define LL_PMU_WAKEUP_POLARITY_FALLING     0x00000001U                 /*!< Falling edge wakes up */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_PDR_LEVEL PDR (power down reset) threshold
  * @note   Rising / falling trigger points from the manual (typical).
  * @{
  */
#define LL_PMU_PDR_LEVEL_0                 0x00000000U                         /*!< 1.57 V rising / 1.49 V falling (reset value) */
#define LL_PMU_PDR_LEVEL_1                 PMU_VDCR_PDRS_0                     /*!< 1.77 V rising / 1.67 V falling */
#define LL_PMU_PDR_LEVEL_2                 PMU_VDCR_PDRS_1                     /*!< 1.87 V rising / 1.77 V falling */
#define LL_PMU_PDR_LEVEL_3                 (PMU_VDCR_PDRS_1 | PMU_VDCR_PDRS_0) /*!< 1.97 V rising / 1.87 V falling */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_BOR_LEVEL BOR (brown-out reset) threshold
  * @note   Typical trigger points from the manual.
  * @{
  */
#define LL_PMU_BOR_LEVEL_0                 (0x0U << PMU_VDCR_BORS_Pos)   /*!< 1.56 V */
#define LL_PMU_BOR_LEVEL_1                 (0x1U << PMU_VDCR_BORS_Pos)   /*!< 1.66 V */
#define LL_PMU_BOR_LEVEL_2                 (0x2U << PMU_VDCR_BORS_Pos)   /*!< 1.75 V */
#define LL_PMU_BOR_LEVEL_3                 (0x3U << PMU_VDCR_BORS_Pos)   /*!< 1.85 V */
#define LL_PMU_BOR_LEVEL_4                 (0x4U << PMU_VDCR_BORS_Pos)   /*!< 1.95 V */
#define LL_PMU_BOR_LEVEL_5                 (0x5U << PMU_VDCR_BORS_Pos)   /*!< 2.05 V */
#define LL_PMU_BOR_LEVEL_6                 (0x6U << PMU_VDCR_BORS_Pos)   /*!< 2.14 V */
#define LL_PMU_BOR_LEVEL_7                 (0x7U << PMU_VDCR_BORS_Pos)   /*!< 2.24 V (reset value) */
#define LL_PMU_BOR_LEVEL_8                 (0x8U << PMU_VDCR_BORS_Pos)   /*!< 2.34 V */
#define LL_PMU_BOR_LEVEL_9                 (0x9U << PMU_VDCR_BORS_Pos)   /*!< 2.43 V */
#define LL_PMU_BOR_LEVEL_10                (0xAU << PMU_VDCR_BORS_Pos)   /*!< 2.53 V */
#define LL_PMU_BOR_LEVEL_11                (0xBU << PMU_VDCR_BORS_Pos)   /*!< 2.63 V */
#define LL_PMU_BOR_LEVEL_12                (0xCU << PMU_VDCR_BORS_Pos)   /*!< 2.73 V */
#define LL_PMU_BOR_LEVEL_13                (0xDU << PMU_VDCR_BORS_Pos)   /*!< 2.83 V */
#define LL_PMU_BOR_LEVEL_14                (0xEU << PMU_VDCR_BORS_Pos)   /*!< 2.92 V */
#define LL_PMU_BOR_LEVEL_15                (0xFU << PMU_VDCR_BORS_Pos)   /*!< 3.02 V */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_LVD_LEVEL LVD (low voltage detector) threshold
  * @note   Typical trigger points from the manual.
  * @{
  */
#define LL_PMU_LVD_LEVEL_0                 (0x0U << PMU_VDCR_LVDS_Pos)   /*!< 1.59 V */
#define LL_PMU_LVD_LEVEL_1                 (0x1U << PMU_VDCR_LVDS_Pos)   /*!< 1.68 V */
#define LL_PMU_LVD_LEVEL_2                 (0x2U << PMU_VDCR_LVDS_Pos)   /*!< 1.78 V */
#define LL_PMU_LVD_LEVEL_3                 (0x3U << PMU_VDCR_LVDS_Pos)   /*!< 1.88 V */
#define LL_PMU_LVD_LEVEL_4                 (0x4U << PMU_VDCR_LVDS_Pos)   /*!< 1.98 V */
#define LL_PMU_LVD_LEVEL_5                 (0x5U << PMU_VDCR_LVDS_Pos)   /*!< 2.08 V */
#define LL_PMU_LVD_LEVEL_6                 (0x6U << PMU_VDCR_LVDS_Pos)   /*!< 2.18 V */
#define LL_PMU_LVD_LEVEL_7                 (0x7U << PMU_VDCR_LVDS_Pos)   /*!< 2.28 V */
#define LL_PMU_LVD_LEVEL_8                 (0x8U << PMU_VDCR_LVDS_Pos)   /*!< 2.38 V */
#define LL_PMU_LVD_LEVEL_9                 (0x9U << PMU_VDCR_LVDS_Pos)   /*!< 2.48 V */
#define LL_PMU_LVD_LEVEL_10                (0xAU << PMU_VDCR_LVDS_Pos)   /*!< 2.58 V (reset value) */
#define LL_PMU_LVD_LEVEL_11                (0xBU << PMU_VDCR_LVDS_Pos)   /*!< 2.67 V */
#define LL_PMU_LVD_LEVEL_12                (0xCU << PMU_VDCR_LVDS_Pos)   /*!< 2.77 V */
#define LL_PMU_LVD_LEVEL_13                (0xDU << PMU_VDCR_LVDS_Pos)   /*!< 2.87 V */
#define LL_PMU_LVD_LEVEL_14                (0xEU << PMU_VDCR_LVDS_Pos)   /*!< 2.97 V */
#define LL_PMU_LVD_LEVEL_15                (0xFU << PMU_VDCR_LVDS_Pos)   /*!< 3.07 V */
/**
  * @}
  */

/** @defgroup PMU_LL_EC_LSCLK_SOURCE 32 kHz low speed clock source
  * @{
  */
#define LL_PMU_LSCLK_SOURCE_RCL            0x00000000U                 /*!< RCL (internal 32 kHz RC) feeds the 32 kHz clock domain (reset value) */
#define LL_PMU_LSCLK_SOURCE_XTL            PMU_XTLCR_LSCLK_SEL         /*!< XTL (external 32.768 kHz crystal) feeds the 32 kHz clock domain */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup PMU_LL_Exported_Macros PMU Exported Macros
  * @{
  */

/** @defgroup PMU_LL_EM_WRITE_READ Common write and read registers Macros
  * @{
  */

/**
  * @brief  Write a value in PMU register
  * @param  __REG__ Register to be written
  * @param  __VALUE__ Value to be written in the register
  * @retval None
  */
#define LL_PMU_WriteReg(__REG__, __VALUE__) WRITE_REG(PMU->__REG__, (__VALUE__))

/**
  * @brief  Read a value in PMU register
  * @param  __REG__ Register to be read
  * @retval Register value
  */
#define LL_PMU_ReadReg(__REG__) READ_REG(PMU->__REG__)
/**
  * @}
  */

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup PMU_LL_Exported_Functions PMU Exported Functions
  * @{
  */

/** @defgroup PMU_LL_EF_Lock Register write protection
  * @{
  */

/**
  * @brief  Open the write access to the PMU configuration registers
  * @rmtoll CPR          CONFIGEN      LL_PMU_Unlock
  * @retval None
  */
__STATIC_INLINE void LL_PMU_Unlock(void)
{
  WRITE_REG(PMU->CPR, LL_PMU_UNLOCK_KEY);
}

/**
  * @brief  Close the write access to the PMU configuration registers
  * @rmtoll CPR          CONFIGEN      LL_PMU_Lock
  * @retval None
  */
__STATIC_INLINE void LL_PMU_Lock(void)
{
  WRITE_REG(PMU->CPR, LL_PMU_LOCK_KEY);
}

/**
  * @brief  Check if the PMU configuration registers are writable
  * @note   PMU_CPR does not read back the key: on the board it reads
  *         0x00000001 after LL_PMU_Unlock() and 0x00000000 after LL_PMU_Lock()
  *         (2026-10-18). An earlier draft compared it with 0xABCD and always
  *         returned 0, so LL_PMU_DeInit() always returned ERROR.
  * @rmtoll CPR          CONFIGEN      LL_PMU_IsUnlocked
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsUnlocked(void)
{
  return ((READ_BIT(PMU->CPR, PMU_CPR_CONFIGEN) != 0U) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup PMU_LL_EF_Configuration Low power mode configuration
  * @{
  */

/**
  * @brief  Select the low power mode entered by the next WFI / WFE
  * @note   Standby and DeepStandby also need LL_PMU_EnableStandby(); Stop,
  *         Standby and DeepStandby need SLEEPDEEP = 1 (LL_LPM_EnableDeepSleep()).
  *         EFC_Sys_Mode must be 0 for Sleep / Stop and 1 for Standby /
  *         DeepStandby.
  * @rmtoll MR           PMU_MODE      LL_PMU_SetPowerMode
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_PMU_MODE_RUN
  *         @arg @ref LL_PMU_MODE_STOP
  *         @arg @ref LL_PMU_MODE_STANDBY
  *         @arg @ref LL_PMU_MODE_DEEPSTANDBY
  * @retval None
  */
__STATIC_INLINE void LL_PMU_SetPowerMode(uint32_t Mode)
{
  MODIFY_REG(PMU->MR, PMU_MR_PMU_MODE, Mode);
}

/**
  * @brief  Get the selected low power mode
  * @rmtoll MR           PMU_MODE      LL_PMU_GetPowerMode
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_PMU_MODE_RUN
  *         @arg @ref LL_PMU_MODE_STOP
  *         @arg @ref LL_PMU_MODE_STANDBY
  *         @arg @ref LL_PMU_MODE_DEEPSTANDBY
  */
__STATIC_INLINE uint32_t LL_PMU_GetPowerMode(void)
{
  return (uint32_t)(READ_BIT(PMU->MR, PMU_MR_PMU_MODE));
}

/**
  * @brief  Enable the Standby / DeepStandby modes (STDBY_EN)
  * @note   Must be 1 for Standby and DeepStandby, 0 for Sleep and Stop.
  * @rmtoll MR           STDBY_EN      LL_PMU_EnableStandby
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableStandby(void)
{
  SET_BIT(PMU->MR, PMU_MR_STDBY_EN);
}

/**
  * @brief  Disable the Standby / DeepStandby modes
  * @rmtoll MR           STDBY_EN      LL_PMU_DisableStandby
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableStandby(void)
{
  CLEAR_BIT(PMU->MR, PMU_MR_STDBY_EN);
}

/**
  * @brief  Check if the Standby / DeepStandby modes are enabled
  * @rmtoll MR           STDBY_EN      LL_PMU_IsEnabledStandby
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledStandby(void)
{
  return ((READ_BIT(PMU->MR, PMU_MR_STDBY_EN) == PMU_MR_STDBY_EN) ? 1UL : 0UL);
}

/**
  * @brief  Select the clock used when entering and leaving Stop mode
  * @rmtoll MR           STOP_CLK_SEL  LL_PMU_SetStopClockSource
  * @param  Source This parameter can be one of the following values:
  *         @arg @ref LL_PMU_STOP_CLKSOURCE_RCH
  *         @arg @ref LL_PMU_STOP_CLKSOURCE_KEEP
  * @retval None
  */
__STATIC_INLINE void LL_PMU_SetStopClockSource(uint32_t Source)
{
  MODIFY_REG(PMU->MR, PMU_MR_STOP_CLK_SEL, Source);
}

/**
  * @brief  Get the clock used when entering and leaving Stop mode
  * @rmtoll MR           STOP_CLK_SEL  LL_PMU_GetStopClockSource
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_PMU_STOP_CLKSOURCE_RCH
  *         @arg @ref LL_PMU_STOP_CLKSOURCE_KEEP
  */
__STATIC_INLINE uint32_t LL_PMU_GetStopClockSource(void)
{
  return (uint32_t)(READ_BIT(PMU->MR, PMU_MR_STOP_CLK_SEL));
}

/**
  * @brief  Power down BKSRAM, IWDT, LPUART and LPTIM1/2 in Standby / DeepStandby (mode "1")
  * @rmtoll MR           BKSRAMOFF     LL_PMU_EnableBackupSRAMPowerDown
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableBackupSRAMPowerDown(void)
{
  SET_BIT(PMU->MR, PMU_MR_BKSRAMOFF);
}

/**
  * @brief  Keep BKSRAM, IWDT, LPUART and LPTIM1/2 powered in Standby / DeepStandby (mode "0")
  * @rmtoll MR           BKSRAMOFF     LL_PMU_DisableBackupSRAMPowerDown
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableBackupSRAMPowerDown(void)
{
  CLEAR_BIT(PMU->MR, PMU_MR_BKSRAMOFF);
}

/**
  * @brief  Check if BKSRAM, IWDT, LPUART and LPTIM1/2 are powered down in Standby / DeepStandby
  * @rmtoll MR           BKSRAMOFF     LL_PMU_IsEnabledBackupSRAMPowerDown
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledBackupSRAMPowerDown(void)
{
  return ((READ_BIT(PMU->MR, PMU_MR_BKSRAMOFF) == PMU_MR_BKSRAMOFF) ? 1UL : 0UL);
}

/**
  * @brief  Select the core (MLDO) output voltage
  * @note   The manual gives no frequency limit for the 0.9 V setting.
  * @rmtoll MR           VOLTAGE_SEL   LL_PMU_SetCoreVoltage
  * @param  Voltage This parameter can be one of the following values:
  *         @arg @ref LL_PMU_CORE_VOLTAGE_1V1
  *         @arg @ref LL_PMU_CORE_VOLTAGE_0V9
  * @retval None
  */
__STATIC_INLINE void LL_PMU_SetCoreVoltage(uint32_t Voltage)
{
  MODIFY_REG(PMU->MR, PMU_MR_VOLTAGE_SEL, Voltage);
}

/**
  * @brief  Get the core (MLDO) output voltage
  * @rmtoll MR           VOLTAGE_SEL   LL_PMU_GetCoreVoltage
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_PMU_CORE_VOLTAGE_1V1
  *         @arg @ref LL_PMU_CORE_VOLTAGE_0V9
  */
__STATIC_INLINE uint32_t LL_PMU_GetCoreVoltage(void)
{
  return (uint32_t)(READ_BIT(PMU->MR, PMU_MR_VOLTAGE_SEL));
}

/**
  * @brief  Set the MLDO power-up stabilisation time (in 32 kHz clock periods)
  * @note   Reset value 0x7F = 128 periods (about 4 ms); 3 or less is enough in practice.
  * @rmtoll PUSTCR       CNT_VALUE     LL_PMU_SetPowerUpStabTime
  * @param  Count Value between 0 and 0x7F
  * @retval None
  */
__STATIC_INLINE void LL_PMU_SetPowerUpStabTime(uint32_t Count)
{
  MODIFY_REG(PMU->PUSTCR, PMU_PUSTCR_CNT_VALUE, Count << PMU_PUSTCR_CNT_VALUE_Pos);
}

/**
  * @brief  Get the MLDO power-up stabilisation time
  * @rmtoll PUSTCR       CNT_VALUE     LL_PMU_GetPowerUpStabTime
  * @retval Value between 0 and 0x7F
  */
__STATIC_INLINE uint32_t LL_PMU_GetPowerUpStabTime(void)
{
  return (uint32_t)(READ_BIT(PMU->PUSTCR, PMU_PUSTCR_CNT_VALUE) >> PMU_PUSTCR_CNT_VALUE_Pos);
}

/**
  * @brief  Declare that a backup battery (VBAT) is present
  * @note   With an external VDDH failure PDR_EN should be 1; when the chip enters
  *         low power mode on purpose before VDDH is removed, PDR_EN should be 0.
  * @rmtoll SASR         BAT_SEL       LL_PMU_EnableBatteryPresent
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableBatteryPresent(void)
{
  SET_BIT(PMU->SASR, PMU_SASR_BAT_SEL);
}

/**
  * @brief  Declare that no backup battery is present (single supply)
  * @rmtoll SASR         BAT_SEL       LL_PMU_DisableBatteryPresent
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableBatteryPresent(void)
{
  CLEAR_BIT(PMU->SASR, PMU_SASR_BAT_SEL);
}

/**
  * @brief  Check if a backup battery is declared present
  * @rmtoll SASR         BAT_SEL       LL_PMU_IsEnabledBatteryPresent
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledBatteryPresent(void)
{
  return ((READ_BIT(PMU->SASR, PMU_SASR_BAT_SEL) == PMU_SASR_BAT_SEL) ? 1UL : 0UL);
}

/**
  * @brief  Enable the Flash low voltage warning
  * @rmtoll SASR         EFC_LOW_VDD_EN LL_PMU_EnableFlashLowVoltageWarning
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableFlashLowVoltageWarning(void)
{
  SET_BIT(PMU->SASR, PMU_SASR_EFC_LOW_VDD_EN);
}

/**
  * @brief  Disable the Flash low voltage warning
  * @rmtoll SASR         EFC_LOW_VDD_EN LL_PMU_DisableFlashLowVoltageWarning
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableFlashLowVoltageWarning(void)
{
  CLEAR_BIT(PMU->SASR, PMU_SASR_EFC_LOW_VDD_EN);
}

/**
  * @brief  Check if the Flash low voltage warning is enabled
  * @rmtoll SASR         EFC_LOW_VDD_EN LL_PMU_IsEnabledFlashLowVoltageWarning
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledFlashLowVoltageWarning(void)
{
  return ((READ_BIT(PMU->SASR, PMU_SASR_EFC_LOW_VDD_EN) == PMU_SASR_EFC_LOW_VDD_EN) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup PMU_LL_EF_WakeUp Wake-up sources
  * @{
  */

/**
  * @brief  Enable wake-up pins and / or events
  * @note   Pin wake-up is only available from Standby / DeepStandby.
  * @rmtoll PDWKCR       PA0_WKE       LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       PA2_WKE       LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       PC0_WKE       LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       PC2_WKE       LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       PC3_WKE       LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       PC13_WKE      LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       RSTN_WKE      LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       RTC_ALARM_WKE LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       RTC_TAMP_WKE  LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       IWDT_WKE      LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       LPUART_WKE    LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       LPTIM1_WKE    LL_PMU_EnableWakeUpSource\n
  *         PDWKCR       LPTIM2_WKE    LL_PMU_EnableWakeUpSource
  * @param  Sources This parameter can be a combination of the following values:
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC3
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC13
  *         @arg @ref LL_PMU_WAKEUP_PIN_RESETN
  *         @arg @ref LL_PMU_WAKEUP_EVENT_RTC_ALARM
  *         @arg @ref LL_PMU_WAKEUP_EVENT_RTC_TAMPER
  *         @arg @ref LL_PMU_WAKEUP_EVENT_IWDT
  *         @arg @ref LL_PMU_WAKEUP_EVENT_LPUART
  *         @arg @ref LL_PMU_WAKEUP_EVENT_LPTIM1
  *         @arg @ref LL_PMU_WAKEUP_EVENT_LPTIM2
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableWakeUpSource(uint32_t Sources)
{
  SET_BIT(PMU->PDWKCR, Sources & 0x00001FFFU);
}

/**
  * @brief  Disable wake-up pins and / or events
  * @rmtoll PDWKCR       PA0_WKE       LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       PA2_WKE       LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       PC0_WKE       LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       PC2_WKE       LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       PC3_WKE       LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       PC13_WKE      LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       RSTN_WKE      LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       RTC_ALARM_WKE LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       RTC_TAMP_WKE  LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       IWDT_WKE      LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       LPUART_WKE    LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       LPTIM1_WKE    LL_PMU_DisableWakeUpSource\n
  *         PDWKCR       LPTIM2_WKE    LL_PMU_DisableWakeUpSource
  * @param  Sources This parameter can be a combination of the following values:
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC3
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC13
  *         @arg @ref LL_PMU_WAKEUP_PIN_RESETN
  *         @arg @ref LL_PMU_WAKEUP_EVENT_RTC_ALARM
  *         @arg @ref LL_PMU_WAKEUP_EVENT_RTC_TAMPER
  *         @arg @ref LL_PMU_WAKEUP_EVENT_IWDT
  *         @arg @ref LL_PMU_WAKEUP_EVENT_LPUART
  *         @arg @ref LL_PMU_WAKEUP_EVENT_LPTIM1
  *         @arg @ref LL_PMU_WAKEUP_EVENT_LPTIM2
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableWakeUpSource(uint32_t Sources)
{
  CLEAR_BIT(PMU->PDWKCR, Sources & 0x00001FFFU);
}

/**
  * @brief  Check if a wake-up pin or event is enabled
  * @rmtoll PDWKCR       PA0_WKE       LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       PA2_WKE       LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       PC0_WKE       LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       PC2_WKE       LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       PC3_WKE       LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       PC13_WKE      LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       RSTN_WKE      LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       RTC_ALARM_WKE LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       RTC_TAMP_WKE  LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       IWDT_WKE      LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       LPUART_WKE    LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       LPTIM1_WKE    LL_PMU_IsEnabledWakeUpSource\n
  *         PDWKCR       LPTIM2_WKE    LL_PMU_IsEnabledWakeUpSource
  * @param  Source This parameter can be one of the following values:
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC3
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC13
  *         @arg @ref LL_PMU_WAKEUP_PIN_RESETN
  *         @arg @ref LL_PMU_WAKEUP_EVENT_RTC_ALARM
  *         @arg @ref LL_PMU_WAKEUP_EVENT_RTC_TAMPER
  *         @arg @ref LL_PMU_WAKEUP_EVENT_IWDT
  *         @arg @ref LL_PMU_WAKEUP_EVENT_LPUART
  *         @arg @ref LL_PMU_WAKEUP_EVENT_LPTIM1
  *         @arg @ref LL_PMU_WAKEUP_EVENT_LPTIM2
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledWakeUpSource(uint32_t Source)
{
  return ((READ_BIT(PMU->PDWKCR, Source & 0x00001FFFU) == (Source & 0x00001FFFU)) ? 1UL : 0UL);
}

/**
  * @brief  Select the edge that wakes up on a pin
  * @note   RESETN always wakes up on its falling edge and has no edge bit.
  * @rmtoll PDWKCR       PA0_WKEG      LL_PMU_SetWakeUpPinPolarity\n
  *         PDWKCR       PA2_WKEG      LL_PMU_SetWakeUpPinPolarity\n
  *         PDWKCR       PC0_WKEG      LL_PMU_SetWakeUpPinPolarity\n
  *         PDWKCR       PC2_WKEG      LL_PMU_SetWakeUpPinPolarity\n
  *         PDWKCR       PC3_WKEG      LL_PMU_SetWakeUpPinPolarity\n
  *         PDWKCR       PC13_WKEG     LL_PMU_SetWakeUpPinPolarity
  * @param  Pins This parameter can be a combination of the following values:
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC3
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC13
  * @param  Polarity This parameter can be one of the following values:
  *         @arg @ref LL_PMU_WAKEUP_POLARITY_RISING
  *         @arg @ref LL_PMU_WAKEUP_POLARITY_FALLING
  * @retval None
  */
__STATIC_INLINE void LL_PMU_SetWakeUpPinPolarity(uint32_t Pins, uint32_t Polarity)
{
  if (Polarity == LL_PMU_WAKEUP_POLARITY_FALLING)
  {
    SET_BIT(PMU->PDWKCR, Pins & 0x003F0000U);
  }
  else
  {
    CLEAR_BIT(PMU->PDWKCR, Pins & 0x003F0000U);
  }
}

/**
  * @brief  Get the edge that wakes up on a pin
  * @rmtoll PDWKCR       PA0_WKEG      LL_PMU_GetWakeUpPinPolarity\n
  *         PDWKCR       PA2_WKEG      LL_PMU_GetWakeUpPinPolarity\n
  *         PDWKCR       PC0_WKEG      LL_PMU_GetWakeUpPinPolarity\n
  *         PDWKCR       PC2_WKEG      LL_PMU_GetWakeUpPinPolarity\n
  *         PDWKCR       PC3_WKEG      LL_PMU_GetWakeUpPinPolarity\n
  *         PDWKCR       PC13_WKEG     LL_PMU_GetWakeUpPinPolarity
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC3
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC13
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_PMU_WAKEUP_POLARITY_RISING
  *         @arg @ref LL_PMU_WAKEUP_POLARITY_FALLING
  */
__STATIC_INLINE uint32_t LL_PMU_GetWakeUpPinPolarity(uint32_t Pin)
{
  return ((READ_BIT(PMU->PDWKCR, Pin & 0x003F0000U) != 0U) ? LL_PMU_WAKEUP_POLARITY_FALLING : LL_PMU_WAKEUP_POLARITY_RISING);
}

/**
  * @brief  Check if a pin (or RESETN) caused the wake-up from Standby / DeepStandby
  * @note   With several pins enabled the flag only says the pin may have been the source.
  * @rmtoll PDWKCR       PA0_WK_FLAG   LL_PMU_IsActiveFlag_WU\n
  *         PDWKCR       PA2_WK_FLAG   LL_PMU_IsActiveFlag_WU\n
  *         PDWKCR       PC0_WK_FLAG   LL_PMU_IsActiveFlag_WU\n
  *         PDWKCR       PC2_WK_FLAG   LL_PMU_IsActiveFlag_WU\n
  *         PDWKCR       PC3_WK_FLAG   LL_PMU_IsActiveFlag_WU\n
  *         PDWKCR       PC13_WK_FLAG  LL_PMU_IsActiveFlag_WU\n
  *         PDWKCR       RESETN_WK_FLAG LL_PMU_IsActiveFlag_WU
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PA2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC0
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC2
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC3
  *         @arg @ref LL_PMU_WAKEUP_PIN_PC13
  *         @arg @ref LL_PMU_WAKEUP_PIN_RESETN
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsActiveFlag_WU(uint32_t Pin)
{
  return ((READ_BIT(PMU->PDWKCR, Pin & 0x7F000000U) != 0U) ? 1UL : 0UL);
}

/**
  * @brief  Clear all pin wake-up flags
  * @note   Disable the wake-up enables (LL_PMU_DisableWakeUpSource())
  *         before clearing the flags.
  * @rmtoll PDWKCR       IO_WK_CLR     LL_PMU_ClearFlag_WU
  * @retval None
  */
__STATIC_INLINE void LL_PMU_ClearFlag_WU(void)
{
  SET_BIT(PMU->PDWKCR, PMU_PDWKCR_IO_WK_CLR);
}

/**
  * @}
  */

/** @defgroup PMU_LL_EF_Supervisor Voltage supervisors (PDR / BOR / LVD)
  * @{
  */

/**
  * @brief  Enable the power down reset (PDR)
  * @note   Must stay enabled in normal operation; 0 is for test mode only.
  * @rmtoll VDCR         PDR_EN        LL_PMU_EnablePDR
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnablePDR(void)
{
  SET_BIT(PMU->VDCR, PMU_VDCR_PDR_EN);
}

/**
  * @brief  Disable the power down reset (PDR)
  * @rmtoll VDCR         PDR_EN        LL_PMU_DisablePDR
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisablePDR(void)
{
  CLEAR_BIT(PMU->VDCR, PMU_VDCR_PDR_EN);
}

/**
  * @brief  Check if the power down reset (PDR) is enabled
  * @rmtoll VDCR         PDR_EN        LL_PMU_IsEnabledPDR
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledPDR(void)
{
  return ((READ_BIT(PMU->VDCR, PMU_VDCR_PDR_EN) == PMU_VDCR_PDR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set the PDR threshold
  * @rmtoll VDCR         PDRS          LL_PMU_SetPDRLevel
  * @param  Level This parameter can be one of the following values:
  *         @arg @ref LL_PMU_PDR_LEVEL_0
  *         @arg @ref LL_PMU_PDR_LEVEL_1
  *         @arg @ref LL_PMU_PDR_LEVEL_2
  *         @arg @ref LL_PMU_PDR_LEVEL_3
  * @retval None
  */
__STATIC_INLINE void LL_PMU_SetPDRLevel(uint32_t Level)
{
  MODIFY_REG(PMU->VDCR, PMU_VDCR_PDRS, Level);
}

/**
  * @brief  Get the PDR threshold
  * @rmtoll VDCR         PDRS          LL_PMU_GetPDRLevel
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_PMU_PDR_LEVEL_0
  *         @arg @ref LL_PMU_PDR_LEVEL_1
  *         @arg @ref LL_PMU_PDR_LEVEL_2
  *         @arg @ref LL_PMU_PDR_LEVEL_3
  */
__STATIC_INLINE uint32_t LL_PMU_GetPDRLevel(void)
{
  return (uint32_t)(READ_BIT(PMU->VDCR, PMU_VDCR_PDRS));
}

/**
  * @brief  Enable the brown-out reset (BOR)
  * @note   Must be set to 1 in use; the reset value is 0.
  * @rmtoll VDCR         BOR_EN        LL_PMU_EnableBOR
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableBOR(void)
{
  SET_BIT(PMU->VDCR, PMU_VDCR_BOR_EN);
}

/**
  * @brief  Disable the brown-out reset (BOR)
  * @rmtoll VDCR         BOR_EN        LL_PMU_DisableBOR
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableBOR(void)
{
  CLEAR_BIT(PMU->VDCR, PMU_VDCR_BOR_EN);
}

/**
  * @brief  Check if the brown-out reset (BOR) is enabled
  * @rmtoll VDCR         BOR_EN        LL_PMU_IsEnabledBOR
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledBOR(void)
{
  return ((READ_BIT(PMU->VDCR, PMU_VDCR_BOR_EN) == PMU_VDCR_BOR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set the BOR threshold
  * @rmtoll VDCR         BORS          LL_PMU_SetBORLevel
  * @param  Level This parameter can be one of the following values:
  *         @arg @ref LL_PMU_BOR_LEVEL_0
  *         @arg @ref LL_PMU_BOR_LEVEL_1
  *         @arg @ref LL_PMU_BOR_LEVEL_2
  *         @arg @ref LL_PMU_BOR_LEVEL_3
  *         @arg @ref LL_PMU_BOR_LEVEL_4
  *         @arg @ref LL_PMU_BOR_LEVEL_5
  *         @arg @ref LL_PMU_BOR_LEVEL_6
  *         @arg @ref LL_PMU_BOR_LEVEL_7
  *         @arg @ref LL_PMU_BOR_LEVEL_8
  *         @arg @ref LL_PMU_BOR_LEVEL_9
  *         @arg @ref LL_PMU_BOR_LEVEL_10
  *         @arg @ref LL_PMU_BOR_LEVEL_11
  *         @arg @ref LL_PMU_BOR_LEVEL_12
  *         @arg @ref LL_PMU_BOR_LEVEL_13
  *         @arg @ref LL_PMU_BOR_LEVEL_14
  *         @arg @ref LL_PMU_BOR_LEVEL_15
  * @retval None
  */
__STATIC_INLINE void LL_PMU_SetBORLevel(uint32_t Level)
{
  MODIFY_REG(PMU->VDCR, PMU_VDCR_BORS, Level);
}

/**
  * @brief  Get the BOR threshold
  * @rmtoll VDCR         BORS          LL_PMU_GetBORLevel
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_PMU_BOR_LEVEL_0
  *         @arg @ref LL_PMU_BOR_LEVEL_1
  *         @arg @ref LL_PMU_BOR_LEVEL_2
  *         @arg @ref LL_PMU_BOR_LEVEL_3
  *         @arg @ref LL_PMU_BOR_LEVEL_4
  *         @arg @ref LL_PMU_BOR_LEVEL_5
  *         @arg @ref LL_PMU_BOR_LEVEL_6
  *         @arg @ref LL_PMU_BOR_LEVEL_7
  *         @arg @ref LL_PMU_BOR_LEVEL_8
  *         @arg @ref LL_PMU_BOR_LEVEL_9
  *         @arg @ref LL_PMU_BOR_LEVEL_10
  *         @arg @ref LL_PMU_BOR_LEVEL_11
  *         @arg @ref LL_PMU_BOR_LEVEL_12
  *         @arg @ref LL_PMU_BOR_LEVEL_13
  *         @arg @ref LL_PMU_BOR_LEVEL_14
  *         @arg @ref LL_PMU_BOR_LEVEL_15
  */
__STATIC_INLINE uint32_t LL_PMU_GetBORLevel(void)
{
  return (uint32_t)(READ_BIT(PMU->VDCR, PMU_VDCR_BORS));
}

/**
  * @brief  Enable the low voltage detector (LVD)
  * @rmtoll VDCR         LVD_EN        LL_PMU_EnableLVD
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableLVD(void)
{
  SET_BIT(PMU->VDCR, PMU_VDCR_LVD_EN);
}

/**
  * @brief  Disable the low voltage detector (LVD)
  * @rmtoll VDCR         LVD_EN        LL_PMU_DisableLVD
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableLVD(void)
{
  CLEAR_BIT(PMU->VDCR, PMU_VDCR_LVD_EN);
}

/**
  * @brief  Check if the low voltage detector (LVD) is enabled
  * @rmtoll VDCR         LVD_EN        LL_PMU_IsEnabledLVD
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledLVD(void)
{
  return ((READ_BIT(PMU->VDCR, PMU_VDCR_LVD_EN) == PMU_VDCR_LVD_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set the LVD threshold
  * @rmtoll VDCR         LVDS          LL_PMU_SetLVDLevel
  * @param  Level This parameter can be one of the following values:
  *         @arg @ref LL_PMU_LVD_LEVEL_0
  *         @arg @ref LL_PMU_LVD_LEVEL_1
  *         @arg @ref LL_PMU_LVD_LEVEL_2
  *         @arg @ref LL_PMU_LVD_LEVEL_3
  *         @arg @ref LL_PMU_LVD_LEVEL_4
  *         @arg @ref LL_PMU_LVD_LEVEL_5
  *         @arg @ref LL_PMU_LVD_LEVEL_6
  *         @arg @ref LL_PMU_LVD_LEVEL_7
  *         @arg @ref LL_PMU_LVD_LEVEL_8
  *         @arg @ref LL_PMU_LVD_LEVEL_9
  *         @arg @ref LL_PMU_LVD_LEVEL_10
  *         @arg @ref LL_PMU_LVD_LEVEL_11
  *         @arg @ref LL_PMU_LVD_LEVEL_12
  *         @arg @ref LL_PMU_LVD_LEVEL_13
  *         @arg @ref LL_PMU_LVD_LEVEL_14
  *         @arg @ref LL_PMU_LVD_LEVEL_15
  * @retval None
  */
__STATIC_INLINE void LL_PMU_SetLVDLevel(uint32_t Level)
{
  MODIFY_REG(PMU->VDCR, PMU_VDCR_LVDS, Level);
}

/**
  * @brief  Get the LVD threshold
  * @rmtoll VDCR         LVDS          LL_PMU_GetLVDLevel
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_PMU_LVD_LEVEL_0
  *         @arg @ref LL_PMU_LVD_LEVEL_1
  *         @arg @ref LL_PMU_LVD_LEVEL_2
  *         @arg @ref LL_PMU_LVD_LEVEL_3
  *         @arg @ref LL_PMU_LVD_LEVEL_4
  *         @arg @ref LL_PMU_LVD_LEVEL_5
  *         @arg @ref LL_PMU_LVD_LEVEL_6
  *         @arg @ref LL_PMU_LVD_LEVEL_7
  *         @arg @ref LL_PMU_LVD_LEVEL_8
  *         @arg @ref LL_PMU_LVD_LEVEL_9
  *         @arg @ref LL_PMU_LVD_LEVEL_10
  *         @arg @ref LL_PMU_LVD_LEVEL_11
  *         @arg @ref LL_PMU_LVD_LEVEL_12
  *         @arg @ref LL_PMU_LVD_LEVEL_13
  *         @arg @ref LL_PMU_LVD_LEVEL_14
  *         @arg @ref LL_PMU_LVD_LEVEL_15
  */
__STATIC_INLINE uint32_t LL_PMU_GetLVDLevel(void)
{
  return (uint32_t)(READ_BIT(PMU->VDCR, PMU_VDCR_LVDS));
}

/**
  * @brief  Enable the LVD glitch filter (2 periods of the 32 kHz clock)
  * @rmtoll VDCR         LVD_FILTER_EN LL_PMU_EnableLVDFilter
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableLVDFilter(void)
{
  SET_BIT(PMU->VDCR, PMU_VDCR_LVD_FILTER_EN);
}

/**
  * @brief  Disable the LVD glitch filter
  * @rmtoll VDCR         LVD_FILTER_EN LL_PMU_DisableLVDFilter
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableLVDFilter(void)
{
  CLEAR_BIT(PMU->VDCR, PMU_VDCR_LVD_FILTER_EN);
}

/**
  * @brief  Check if the LVD glitch filter is enabled
  * @rmtoll VDCR         LVD_FILTER_EN LL_PMU_IsEnabledLVDFilter
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledLVDFilter(void)
{
  return ((READ_BIT(PMU->VDCR, PMU_VDCR_LVD_FILTER_EN) == PMU_VDCR_LVD_FILTER_EN) ? 1UL : 0UL);
}

/**
  * @brief  Let an LVD event reset the system
  * @rmtoll VDCR         LVD_RST_EN    LL_PMU_EnableLVDReset
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableLVDReset(void)
{
  SET_BIT(PMU->VDCR, PMU_VDCR_LVD_RST_EN);
}

/**
  * @brief  Do not let an LVD event reset the system
  * @rmtoll VDCR         LVD_RST_EN    LL_PMU_DisableLVDReset
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableLVDReset(void)
{
  CLEAR_BIT(PMU->VDCR, PMU_VDCR_LVD_RST_EN);
}

/**
  * @brief  Check if an LVD event resets the system
  * @rmtoll VDCR         LVD_RST_EN    LL_PMU_IsEnabledLVDReset
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledLVDReset(void)
{
  return ((READ_BIT(PMU->VDCR, PMU_VDCR_LVD_RST_EN) == PMU_VDCR_LVD_RST_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the LVD interrupt (LVD_IRQn)
  * @rmtoll VDCR         LVD_INT_EN    LL_PMU_EnableIT_LVD
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableIT_LVD(void)
{
  SET_BIT(PMU->VDCR, PMU_VDCR_LVD_INT_EN);
}

/**
  * @brief  Disable the LVD interrupt
  * @rmtoll VDCR         LVD_INT_EN    LL_PMU_DisableIT_LVD
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableIT_LVD(void)
{
  CLEAR_BIT(PMU->VDCR, PMU_VDCR_LVD_INT_EN);
}

/**
  * @brief  Check if the LVD interrupt is enabled
  * @rmtoll VDCR         LVD_INT_EN    LL_PMU_IsEnabledIT_LVD
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledIT_LVD(void)
{
  return ((READ_BIT(PMU->VDCR, PMU_VDCR_LVD_INT_EN) == PMU_VDCR_LVD_INT_EN) ? 1UL : 0UL);
}

/**
  * @brief  Let an LVD reset also reset the PMU state machine
  * @rmtoll SASR         LVD_PMU_EN    LL_PMU_EnableLVDResetPMU
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableLVDResetPMU(void)
{
  SET_BIT(PMU->SASR, PMU_SASR_LVD_PMU_EN);
}

/**
  * @brief  Do not let an LVD reset reset the PMU state machine
  * @rmtoll SASR         LVD_PMU_EN    LL_PMU_DisableLVDResetPMU
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableLVDResetPMU(void)
{
  CLEAR_BIT(PMU->SASR, PMU_SASR_LVD_PMU_EN);
}

/**
  * @brief  Check if an LVD reset also resets the PMU state machine
  * @rmtoll SASR         LVD_PMU_EN    LL_PMU_IsEnabledLVDResetPMU
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledLVDResetPMU(void)
{
  return ((READ_BIT(PMU->SASR, PMU_SASR_LVD_PMU_EN) == PMU_SASR_LVD_PMU_EN) ? 1UL : 0UL);
}

/**
  * @brief  Let a BOR reset also reset the PMU state machine
  * @rmtoll SASR         BOR_PMU_EN    LL_PMU_EnableBORResetPMU
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableBORResetPMU(void)
{
  SET_BIT(PMU->SASR, PMU_SASR_BOR_PMU_EN);
}

/**
  * @brief  Do not let a BOR reset reset the PMU state machine
  * @rmtoll SASR         BOR_PMU_EN    LL_PMU_DisableBORResetPMU
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableBORResetPMU(void)
{
  CLEAR_BIT(PMU->SASR, PMU_SASR_BOR_PMU_EN);
}

/**
  * @brief  Check if a BOR reset also resets the PMU state machine
  * @rmtoll SASR         BOR_PMU_EN    LL_PMU_IsEnabledBORResetPMU
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledBORResetPMU(void)
{
  return ((READ_BIT(PMU->SASR, PMU_SASR_BOR_PMU_EN) == PMU_SASR_BOR_PMU_EN) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup PMU_LL_EF_FLAG_Management FLAG management (PMU reset flags)
  * @{
  */

/**
  * @brief  Check if a PDR reset occurred
  * @rmtoll SASR         PDR_FLAG      LL_PMU_IsActiveFlag_PDRRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsActiveFlag_PDRRST(void)
{
  return ((READ_BIT(PMU->SASR, PMU_SASR_PDR_FLAG) == PMU_SASR_PDR_FLAG) ? 1UL : 0UL);
}

/**
  * @brief  Check if a core domain power-down reset occurred (wake-up from Standby / DeepStandby)
  * @rmtoll SASR         CORE_PDN_FLAG LL_PMU_IsActiveFlag_COREPDNRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsActiveFlag_COREPDNRST(void)
{
  return ((READ_BIT(PMU->SASR, PMU_SASR_CORE_PDN_FLAG) == PMU_SASR_CORE_PDN_FLAG) ? 1UL : 0UL);
}

/**
  * @brief  Check if an XTL clock failure occurred (the 32 kHz clock fell back to RCL)
  * @note   Shares the RTC_TAMPER_IRQn interrupt.
  * @rmtoll SASR         XTL_RSTN_FLAG LL_PMU_IsActiveFlag_XTLFAIL
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsActiveFlag_XTLFAIL(void)
{
  return ((READ_BIT(PMU->SASR, PMU_SASR_XTL_RSTN_FLAG) == PMU_SASR_XTL_RSTN_FLAG) ? 1UL : 0UL);
}

/**
  * @brief  Check if a BOR reset occurred (only when BOR resets the PMU)
  * @rmtoll SASR         BOR_FLAG      LL_PMU_IsActiveFlag_BORRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsActiveFlag_BORRST(void)
{
  return ((READ_BIT(PMU->SASR, PMU_SASR_BOR_FLAG) == PMU_SASR_BOR_FLAG) ? 1UL : 0UL);
}

/**
  * @brief  Check if an LVD reset occurred (only when LVD resets the PMU)
  * @rmtoll SASR         LVD_FLAG      LL_PMU_IsActiveFlag_LVDRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsActiveFlag_LVDRST(void)
{
  return ((READ_BIT(PMU->SASR, PMU_SASR_LVD_FLAG) == PMU_SASR_LVD_FLAG) ? 1UL : 0UL);
}

/**
  * @brief  Clear all PMU reset flags (PDR, core power-down, XTL failure, BOR, LVD)
  * @rmtoll SASR         RST_FLAG_CLR  LL_PMU_ClearResetFlags
  * @retval None
  */
__STATIC_INLINE void LL_PMU_ClearResetFlags(void)
{
  SET_BIT(PMU->SASR, PMU_SASR_RST_FLAG_CLR);
}

/**
  * @}
  */

/** @defgroup PMU_LL_EF_LSCLK 32 kHz clocks (XTL / RCL)
  * @{
  */

/**
  * @brief  Enable the XTL crystal oscillator (external 32.768 kHz)
  * @note   The stabilisation time is set in the RCM (LL_RCM_XTL_SetStabTime()).
  *         The ready flag is RCM_CIFR.LSERDYF (LL_RCM_IsActiveFlag_LSERDY()):
  *         0.60 to 0.61 s after this call on the evaluation board (XTLSS at
  *         its reset value), and only for a start from off - see
  *         LL_RCM_IsActiveFlag_LSERDY().
  * @note   PC14 (XTL_IN) and PC15 (XTL_OUT) must be in analog mode, no pull
  *         (vendor requirement, not stated in the manual). Reset default is
  *         analog.
  * @rmtoll XTLCR        XTL_EN        LL_PMU_XTL_Enable
  * @retval None
  */
__STATIC_INLINE void LL_PMU_XTL_Enable(void)
{
  SET_BIT(PMU->XTLCR, PMU_XTLCR_XTL_EN);
}

/**
  * @brief  Disable the XTL crystal oscillator
  * @rmtoll XTLCR        XTL_EN        LL_PMU_XTL_Disable
  * @retval None
  */
__STATIC_INLINE void LL_PMU_XTL_Disable(void)
{
  CLEAR_BIT(PMU->XTLCR, PMU_XTLCR_XTL_EN);
}

/**
  * @brief  Check if the XTL crystal oscillator is enabled
  * @rmtoll XTLCR        XTL_EN        LL_PMU_XTL_IsEnabled
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_XTL_IsEnabled(void)
{
  return ((READ_BIT(PMU->XTLCR, PMU_XTLCR_XTL_EN) == PMU_XTLCR_XTL_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set the XTL oscillator feedback resistance (analog tuning, 0..7, reset 4)
  * @rmtoll XTLCR        FBRSET        LL_PMU_XTL_SetFeedbackResistance
  * @param  Value Value between 0 and 7
  * @retval None
  */
__STATIC_INLINE void LL_PMU_XTL_SetFeedbackResistance(uint32_t Value)
{
  MODIFY_REG(PMU->XTLCR, PMU_XTLCR_FBRSET, Value << PMU_XTLCR_FBRSET_Pos);
}

/**
  * @brief  Get the XTL oscillator feedback resistance setting
  * @rmtoll XTLCR        FBRSET        LL_PMU_XTL_GetFeedbackResistance
  * @retval Value between 0 and 7
  */
__STATIC_INLINE uint32_t LL_PMU_XTL_GetFeedbackResistance(void)
{
  return (uint32_t)(READ_BIT(PMU->XTLCR, PMU_XTLCR_FBRSET) >> PMU_XTLCR_FBRSET_Pos);
}

/**
  * @brief  Set the XTL oscillator gain (analog tuning, 0..7, reset 4)
  * @rmtoll XTLCR        GSET          LL_PMU_XTL_SetGain
  * @param  Value Value between 0 and 7
  * @retval None
  */
__STATIC_INLINE void LL_PMU_XTL_SetGain(uint32_t Value)
{
  MODIFY_REG(PMU->XTLCR, PMU_XTLCR_GSET, Value << PMU_XTLCR_GSET_Pos);
}

/**
  * @brief  Get the XTL oscillator gain setting
  * @rmtoll XTLCR        GSET          LL_PMU_XTL_GetGain
  * @retval Value between 0 and 7
  */
__STATIC_INLINE uint32_t LL_PMU_XTL_GetGain(void)
{
  return (uint32_t)(READ_BIT(PMU->XTLCR, PMU_XTLCR_GSET) >> PMU_XTLCR_GSET_Pos);
}

/**
  * @brief  Set the XTL oscillator bias resistance (analog tuning, 0..7, reset 4)
  * @rmtoll XTLCR        RSET          LL_PMU_XTL_SetBiasResistance
  * @param  Value Value between 0 and 7
  * @retval None
  */
__STATIC_INLINE void LL_PMU_XTL_SetBiasResistance(uint32_t Value)
{
  MODIFY_REG(PMU->XTLCR, PMU_XTLCR_RSET, Value << PMU_XTLCR_RSET_Pos);
}

/**
  * @brief  Get the XTL oscillator bias resistance setting
  * @rmtoll XTLCR        RSET          LL_PMU_XTL_GetBiasResistance
  * @retval Value between 0 and 7
  */
__STATIC_INLINE uint32_t LL_PMU_XTL_GetBiasResistance(void)
{
  return (uint32_t)(READ_BIT(PMU->XTLCR, PMU_XTLCR_RSET) >> PMU_XTLCR_RSET_Pos);
}

/**
  * @brief  Set the XTL oscillator current (analog tuning, 0..7, reset 4)
  * @rmtoll XTLCR        ISET          LL_PMU_XTL_SetCurrent
  * @param  Value Value between 0 and 7
  * @retval None
  */
__STATIC_INLINE void LL_PMU_XTL_SetCurrent(uint32_t Value)
{
  MODIFY_REG(PMU->XTLCR, PMU_XTLCR_ISET, Value << PMU_XTLCR_ISET_Pos);
}

/**
  * @brief  Get the XTL oscillator current setting
  * @rmtoll XTLCR        ISET          LL_PMU_XTL_GetCurrent
  * @retval Value between 0 and 7
  */
__STATIC_INLINE uint32_t LL_PMU_XTL_GetCurrent(void)
{
  return (uint32_t)(READ_BIT(PMU->XTLCR, PMU_XTLCR_ISET) >> PMU_XTLCR_ISET_Pos);
}

/**
  * @brief  Enable the XTL clock failure detector
  * @note   Recommended only when XTL is the clock of the backup domain; on a
  *         failure the 32 kHz clock switches to RCL automatically, so RCL
  *         must stay enabled. Seen once on the evaluation board: XTL stopped
  *         while selected, LSCLK fell back to RCL, the calendar kept running,
  *         PMU accesses did not hang and the XTL failure flag was set.
  * @note   XTL_DT_EN does not survive a system reset (measured: SASR read
  *         0x225 after a reset with XTL still selected), so enable it again
  *         at every start-up.
  * @rmtoll SASR         XTL_DT_EN     LL_PMU_XTL_EnableCSS
  * @retval None
  */
__STATIC_INLINE void LL_PMU_XTL_EnableCSS(void)
{
  SET_BIT(PMU->SASR, PMU_SASR_XTL_DT_EN);
}

/**
  * @brief  Disable the XTL clock failure detector
  * @rmtoll SASR         XTL_DT_EN     LL_PMU_XTL_DisableCSS
  * @retval None
  */
__STATIC_INLINE void LL_PMU_XTL_DisableCSS(void)
{
  CLEAR_BIT(PMU->SASR, PMU_SASR_XTL_DT_EN);
}

/**
  * @brief  Check if the XTL clock failure detector is enabled
  * @rmtoll SASR         XTL_DT_EN     LL_PMU_XTL_IsEnabledCSS
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_XTL_IsEnabledCSS(void)
{
  return ((READ_BIT(PMU->SASR, PMU_SASR_XTL_DT_EN) == PMU_SASR_XTL_DT_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the RCL oscillator (internal 32 kHz RC)
  * @note   RCL is switched off automatically in DeepStandby and switched on
  *         again by an external wake-up. Switching it off is not recommended.
  * @rmtoll RCLCR        RCL_PD        LL_PMU_RCL_Enable
  * @retval None
  */
__STATIC_INLINE void LL_PMU_RCL_Enable(void)
{
  CLEAR_BIT(PMU->RCLCR, PMU_RCLCR_RCL_PD);
}

/**
  * @brief  Disable (power down) the RCL oscillator
  * @rmtoll RCLCR        RCL_PD        LL_PMU_RCL_Disable
  * @retval None
  */
__STATIC_INLINE void LL_PMU_RCL_Disable(void)
{
  SET_BIT(PMU->RCLCR, PMU_RCLCR_RCL_PD);
}

/**
  * @brief  Check if the RCL oscillator is enabled
  * @rmtoll RCLCR        RCL_PD        LL_PMU_RCL_IsEnabled
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_RCL_IsEnabled(void)
{
  return ((READ_BIT(PMU->RCLCR, PMU_RCLCR_RCL_PD) == PMU_RCLCR_RCL_PD) ? 0UL : 1UL);
}

/**
  * @brief  Select the 32 kHz low speed clock source (RTC, IWDT, LPTIM, LPUART, system clock option 3)
  * @note   Select XTL only after LL_RCM_IsActiveFlag_LSERDY(): selecting an
  *         XTL that does not oscillate hangs the next PMU access until a
  *         power cycle (board-tested). LSCLK_SEL is in the backup domain and
  *         survives RESETN, software and watchdog resets.
  * @rmtoll XTLCR        LSCLK_SEL     LL_PMU_SetLSClockSource
  * @param  Source This parameter can be one of the following values:
  *         @arg @ref LL_PMU_LSCLK_SOURCE_RCL
  *         @arg @ref LL_PMU_LSCLK_SOURCE_XTL
  * @retval None
  */
__STATIC_INLINE void LL_PMU_SetLSClockSource(uint32_t Source)
{
  MODIFY_REG(PMU->XTLCR, PMU_XTLCR_LSCLK_SEL, Source);
}

/**
  * @brief  Get the 32 kHz low speed clock source
  * @rmtoll XTLCR        LSCLK_SEL     LL_PMU_GetLSClockSource
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_PMU_LSCLK_SOURCE_RCL
  *         @arg @ref LL_PMU_LSCLK_SOURCE_XTL
  */
__STATIC_INLINE uint32_t LL_PMU_GetLSClockSource(void)
{
  return (uint32_t)(READ_BIT(PMU->XTLCR, PMU_XTLCR_LSCLK_SEL));
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup PMU_LL_EF_Init De-initialization function
  * @{
  */
ErrorStatus LL_PMU_DeInit(void);
/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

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

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_PMU_H */
