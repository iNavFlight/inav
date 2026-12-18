/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_rcm.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of RCM LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL RCM driver contains a set of generic APIs that can be used to
    configure and interrogate the Reset and Clock Module of the UM324xF:
      (+) Oscillators: RCH (internal 48 MHz RC, with its RCH_DIV divider),
          XTH (external high speed crystal, with clock security system),
          XTL stabilisation time
      (+) PLL0 (system PLL) and PLL1 (audio PLL): dividers, fractional and
          spread-spectrum modes, lock time
      (+) System clock source and AHB / APB0..APB3 prescalers
      (+) MCO1 / MCO2 clock outputs
      (+) Peripheral clock sources and prescalers (I2S, TIM, USART7/8 slow
          clock, USB / SDIO 48 MHz clock)
      (+) Clock interrupt flags and reset source flags
      (+) Clock frequency computation (LL_RCM_GetSystemClocksFreq and the
          LL_RCM_Get<PERIPH>ClockFreq functions, USE_FULL_LL_DRIVER)

    [..]
    UM324xF specifics:
      (+) Write protection: every RCM register except RCM_RCMPR is writable
          only after LL_RCM_Unlock() has written the key 0xA5A55A5A to
          RCM_RCMPR. A write to a locked register is
          silently dropped (verified on silicon). SystemInit() of the
          system_um324xf.c template leaves RCM unlocked; LL_RCM_Lock() closes
          it again once the clock tree is configured.
      (+) RCH feeds the system clock mux and the PLL reference mux THROUGH the
          RCH_DIV divider (reset /2, i.e. 24 MHz from the 48 MHz RC). All
          frequency computations in this driver apply RCH_DIV.
      (+) PLL frequencies:
              fVCO  = fREF * DN / DM             (must stay within 300..600 MHz)
              fPLL  = fVCO / DP                  (integer mode)
              fVCO  = fREF * (DN + FRAC / 2^24) / DM   (fractional mode)
          DM, DN and DP are the raw register fields (no +1 offset). The
          reset configuration DM = 2, DN = 28, DP = 2 with fREF = 24 MHz gives
          fVCO = 336 MHz and fPLL0 = 168 MHz. The clock offered to the
          timers by TIM_CLK_SEL1/2 ("SYSPLL" in the RCM_CFGR1 description) is
          the PLL0 output clock fPLL0, after PLL0_DP, not fVCO (user-confirmed;
          the manual text does not say which node). The USB / SDIO divider
          runs from the same node. So the reset divider /7 gives
          168 / 7 = 24 MHz, not 48 MHz, which is why the manual says the
          divider always has to be set when USB is used: /6 at fPLL0 = 288 MHz
          is the setting that lands on exactly 48 MHz.
      (+) The 32 kHz low speed clock (RCL or XTL) is selected in the PMU
          (PMU_XTLCR.LSCLK_SEL), not in the RCM; XTL / RCL enable and the
          PMU-domain peripheral clocks are in um324xf_ll_pmu.h.
      (+) The RCM_CIFR / RCM_CIER bits keep the manual's names HSERDY (XTH
          ready) and LSERDY (XTL ready).

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_RCM_H
#define UM324XF_LL_RCM_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined(RCM)

/** @defgroup RCM_LL RCM
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/* Private macros ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup RCM_LL_Private_Macros RCM Private Macros
  * @{
  */
/**
  * @}
  */
#endif /*USE_FULL_LL_DRIVER*/

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup RCM_LL_Exported_Types RCM Exported Types
  * @{
  */

/** @defgroup LL_ES_CLOCK_FREQ Clocks Frequency Structure
  * @{
  */

/**
  * @brief  RCM Clocks Frequency Structure
  */
typedef struct
{
  uint32_t SYSCLK_Frequency;        /*!< SYSCLK clock frequency (clk_pll / RCH / XTH / 32 kHz after the SYS_SW mux) */
  uint32_t HCLK_Frequency;          /*!< HCLK clock frequency (AHB, Cortex-M4) */
  uint32_t PCLK0_Frequency;         /*!< PCLK0 clock frequency (APB0) */
  uint32_t PCLK1_Frequency;         /*!< PCLK1 clock frequency (APB1) */
  uint32_t PCLK2_Frequency;         /*!< PCLK2 clock frequency (APB2) */
  uint32_t PCLK3_Frequency;         /*!< PCLK3 clock frequency (APB3) */
} LL_RCM_ClocksTypeDef;

/**
  * @}
  */

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/* Exported constants --------------------------------------------------------*/
/** @defgroup RCM_LL_Exported_Constants RCM Exported Constants
  * @{
  */

/** @defgroup RCM_LL_EC_KEY Register keys
  * @{
  */
#define LL_RCM_UNLOCK_KEY                  0xA5A55A5AU   /*!< Written to RCM_RCMPR: RCM registers writable */
#define LL_RCM_LOCK_VALUE                  0x00000000U   /*!< Written to RCM_RCMPR: RCM registers write protected (any value other than the key) */
#define LL_RCM_SOFTRESET_KEY               0xA5A54321U   /*!< Written to RCM_SOFTRSTR: software reset of CPU and all AHB/APB peripherals */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_CLEAR_FLAG Clear Flags Defines
  * @brief    Flags defines which can be used with LL_RCM_WriteReg function
  * @{
  */
#define LL_RCM_CIFR_LSERDYC                RCM_CIFR_LSERDYF     /*!< XTL ready interrupt flag clear */
#define LL_RCM_CIFR_HSERDYC                RCM_CIFR_HSERDYF     /*!< XTH ready interrupt flag clear */
#define LL_RCM_CIFR_PLL0RDYC               RCM_CIFR_PLL0RDYF    /*!< PLL0 lock interrupt flag clear */
#define LL_RCM_CIFR_PLL1RDYC               RCM_CIFR_PLL1RDYF    /*!< PLL1 lock interrupt flag clear */
#define LL_RCM_CIFR_CSSC                   RCM_CIFR_CSSF        /*!< Clock security system (XTH failure) interrupt flag clear */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_GET_FLAG Get Flags Defines
  * @brief    Flags defines which can be used with LL_RCM_ReadReg function
  * @{
  */
#define LL_RCM_CIFR_LSERDYF                RCM_CIFR_LSERDYF     /*!< XTL ready interrupt flag */
#define LL_RCM_CIFR_HSERDYF                RCM_CIFR_HSERDYF     /*!< XTH ready interrupt flag */
#define LL_RCM_CIFR_PLL0RDYF               RCM_CIFR_PLL0RDYF    /*!< PLL0 lock interrupt flag */
#define LL_RCM_CIFR_PLL1RDYF               RCM_CIFR_PLL1RDYF    /*!< PLL1 lock interrupt flag */
#define LL_RCM_CIFR_CSSF                   RCM_CIFR_CSSF        /*!< Clock security system (XTH failure) interrupt flag */
#define LL_RCM_RFR_PORRSTF                 RCM_RFR_PORRSTF      /*!< POR reset flag */
#define LL_RCM_RFR_PINRSTF                 RCM_RFR_PINRSTF      /*!< RESETN pin reset flag */
#define LL_RCM_RFR_SOFTRSTF                RCM_RFR_SOFTRSTF     /*!< Cortex-M4 SYSRESETREQ reset flag */
#define LL_RCM_RFR_IWDTRSTF                RCM_RFR_IWDTRSTF     /*!< Independent watchdog reset flag */
#define LL_RCM_RFR_WWDTRSTF                RCM_RFR_WWDTRSTF     /*!< Window watchdog reset flag */
#define LL_RCM_RFR_XTHRSTF                 RCM_RFR_XTHRSTF      /*!< XTH clock failure reset flag */
#define LL_RCM_RFR_BORRSTF                 RCM_RFR_BORRSTF      /*!< BOR reset flag */
#define LL_RCM_RFR_SYSSOFTRSTF             RCM_RFR_SYSSOFTRSTF  /*!< RCM_SOFTRSTR software reset flag */
#define LL_RCM_RFR_LVDRSTF                 RCM_RFR_LVDRSTF      /*!< LVD reset flag */
#define LL_RCM_RFR_LOCKUPRSTF              RCM_RFR_LOCKUPRSTF   /*!< Cortex-M4 LOCKUP reset flag */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_IT IT Defines
  * @brief    IT defines which can be used with LL_RCM_ReadReg and  LL_RCM_WriteReg functions
  * @{
  */
#define LL_RCM_CIER_LSERDYIE               RCM_CIER_LSERDYIE    /*!< XTL ready interrupt enable */
#define LL_RCM_CIER_HSERDYIE               RCM_CIER_HSERDYIE    /*!< XTH ready interrupt enable */
#define LL_RCM_CIER_PLL0RDYIE              RCM_CIER_PLL0RDYIE   /*!< PLL0 lock interrupt enable */
#define LL_RCM_CIER_PLL1RDYIE              RCM_CIER_PLL1RDYIE   /*!< PLL1 lock interrupt enable */
#define LL_RCM_CIER_CSSIE                  RCM_CIER_CSSIE       /*!< Clock security system interrupt enable */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_RCH_DIV RCH divider
  * @{
  */
#define LL_RCM_RCH_DIV_1                   0x00000000U                                 /*!< RCH not divided (48 MHz) */
#define LL_RCM_RCH_DIV_2                   RCM_CFGR0_RCH_DIV_0                         /*!< RCH divided by 2 (24 MHz, reset value) */
#define LL_RCM_RCH_DIV_3                   RCM_CFGR0_RCH_DIV_1                         /*!< RCH divided by 3 (16 MHz) */
#define LL_RCM_RCH_DIV_4                   (RCM_CFGR0_RCH_DIV_1 | RCM_CFGR0_RCH_DIV_0) /*!< RCH divided by 4 (12 MHz) */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_RCH_STABTIME RCH stabilisation time
  * @{
  */
#define LL_RCM_RCH_STABTIME_4CYCLES        0x00000000U                             /*!< 4 RCH cycles (reset value) */
#define LL_RCM_RCH_STABTIME_16CYCLES       RCM_CR0_RCHSS_0                         /*!< 16 RCH cycles */
#define LL_RCM_RCH_STABTIME_64CYCLES       RCM_CR0_RCHSS_1                         /*!< 64 RCH cycles */
#define LL_RCM_RCH_STABTIME_256CYCLES      (RCM_CR0_RCHSS_1 | RCM_CR0_RCHSS_0)     /*!< 256 RCH cycles */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_XTH_STABTIME XTH stabilisation time
  * @{
  */
#define LL_RCM_XTH_STABTIME_4096CYCLES     0x00000000U                             /*!< 4096 XTH cycles */
#define LL_RCM_XTH_STABTIME_16384CYCLES    RCM_CR0_XTHSS_0                         /*!< 16384 XTH cycles */
#define LL_RCM_XTH_STABTIME_32768CYCLES    RCM_CR0_XTHSS_1                         /*!< 32768 XTH cycles (reset value) */
#define LL_RCM_XTH_STABTIME_65535CYCLES    (RCM_CR0_XTHSS_1 | RCM_CR0_XTHSS_0)     /*!< 65535 XTH cycles */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_XTL_STABTIME XTL stabilisation time
  * @{
  */
#define LL_RCM_XTL_STABTIME_1024CYCLES     0x00000000U                             /*!< 1024 XTL cycles */
#define LL_RCM_XTL_STABTIME_4096CYCLES     RCM_CR0_XTLSS_0                         /*!< 4096 XTL cycles */
#define LL_RCM_XTL_STABTIME_16384CYCLES    RCM_CR0_XTLSS_1                         /*!< 16384 XTL cycles (reset value) */
#define LL_RCM_XTL_STABTIME_32768CYCLES    (RCM_CR0_XTLSS_1 | RCM_CR0_XTLSS_0)     /*!< 32768 XTL cycles */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_XTH_FREQRANGE XTH crystal frequency range
  * @{
  */
#define LL_RCM_XTH_FREQRANGE_1M_4M         0x00000000U                             /*!< 1 MHz .. 4 MHz crystal */
#define LL_RCM_XTH_FREQRANGE_4M_12M        RCM_CR0_XTH_SF_0                        /*!< 4.1 MHz .. 12 MHz crystal */
#define LL_RCM_XTH_FREQRANGE_12M_24M       RCM_CR0_XTH_SF_1                        /*!< 12.1 MHz .. 24 MHz crystal */
#define LL_RCM_XTH_FREQRANGE_24M_48M       (RCM_CR0_XTH_SF_1 | RCM_CR0_XTH_SF_0)   /*!< 24.1 MHz .. 48 MHz crystal */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_XTH_FEEDBACK XTH feedback resistor
  * @{
  */
#define LL_RCM_XTH_FEEDBACK_500K           0x00000000U                             /*!< 500 kOhm (reset value) */
#define LL_RCM_XTH_FEEDBACK_100K           RCM_CR0_XTH_SFRB_0                      /*!< 100 kOhm */
#define LL_RCM_XTH_FEEDBACK_HIZ            RCM_CR0_XTH_SFRB_1                      /*!< High impedance (1X) */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_XTH_CSS_ACTION XTH clock security system action
  * @{
  */
#define LL_RCM_XTH_CSS_ACTION_IT           0x00000000U                             /*!< XTH failure raises the CSS interrupt */
#define LL_RCM_XTH_CSS_ACTION_RESET        RCM_CR0_XTH_STOP_SEL                    /*!< XTH failure resets the system */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_SYSCLK_DIV AHB prescaler
  * @note   Encoding shared by every bus prescaler of RCM_CFGR0: 0xxx = /1, 1000 = /2 ... 1111 = /256.
  * @{
  */
#define LL_RCM_SYSCLK_DIV_1                0x00000000U                                                                     /*!< SYSCLK not divided */
#define LL_RCM_SYSCLK_DIV_2                RCM_CFGR0_AHB_DIV_3                                                             /*!< SYSCLK divided by 2 */
#define LL_RCM_SYSCLK_DIV_4                (RCM_CFGR0_AHB_DIV_3 | RCM_CFGR0_AHB_DIV_0)                                     /*!< SYSCLK divided by 4 */
#define LL_RCM_SYSCLK_DIV_8                (RCM_CFGR0_AHB_DIV_3 | RCM_CFGR0_AHB_DIV_1)                                     /*!< SYSCLK divided by 8 */
#define LL_RCM_SYSCLK_DIV_16               (RCM_CFGR0_AHB_DIV_3 | RCM_CFGR0_AHB_DIV_1 | RCM_CFGR0_AHB_DIV_0)               /*!< SYSCLK divided by 16 */
#define LL_RCM_SYSCLK_DIV_32               (RCM_CFGR0_AHB_DIV_3 | RCM_CFGR0_AHB_DIV_2)                                     /*!< SYSCLK divided by 32 */
#define LL_RCM_SYSCLK_DIV_64               (RCM_CFGR0_AHB_DIV_3 | RCM_CFGR0_AHB_DIV_2 | RCM_CFGR0_AHB_DIV_0)               /*!< SYSCLK divided by 64 */
#define LL_RCM_SYSCLK_DIV_128              (RCM_CFGR0_AHB_DIV_3 | RCM_CFGR0_AHB_DIV_2 | RCM_CFGR0_AHB_DIV_1)               /*!< SYSCLK divided by 128 */
#define LL_RCM_SYSCLK_DIV_256              RCM_CFGR0_AHB_DIV                                                               /*!< SYSCLK divided by 256 */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_APB0_DIV APB0 prescaler
  * @{
  */
#define LL_RCM_APB0_DIV_1                  0x00000000U                                                                     /*!< HCLK not divided */
#define LL_RCM_APB0_DIV_2                  RCM_CFGR0_APB0_DIV_3                                                            /*!< HCLK divided by 2 (reset value) */
#define LL_RCM_APB0_DIV_4                  (RCM_CFGR0_APB0_DIV_3 | RCM_CFGR0_APB0_DIV_0)                                   /*!< HCLK divided by 4 */
#define LL_RCM_APB0_DIV_8                  (RCM_CFGR0_APB0_DIV_3 | RCM_CFGR0_APB0_DIV_1)                                   /*!< HCLK divided by 8 */
#define LL_RCM_APB0_DIV_16                 (RCM_CFGR0_APB0_DIV_3 | RCM_CFGR0_APB0_DIV_1 | RCM_CFGR0_APB0_DIV_0)            /*!< HCLK divided by 16 */
#define LL_RCM_APB0_DIV_32                 (RCM_CFGR0_APB0_DIV_3 | RCM_CFGR0_APB0_DIV_2)                                   /*!< HCLK divided by 32 */
#define LL_RCM_APB0_DIV_64                 (RCM_CFGR0_APB0_DIV_3 | RCM_CFGR0_APB0_DIV_2 | RCM_CFGR0_APB0_DIV_0)            /*!< HCLK divided by 64 */
#define LL_RCM_APB0_DIV_128                (RCM_CFGR0_APB0_DIV_3 | RCM_CFGR0_APB0_DIV_2 | RCM_CFGR0_APB0_DIV_1)            /*!< HCLK divided by 128 */
#define LL_RCM_APB0_DIV_256                RCM_CFGR0_APB0_DIV                                                              /*!< HCLK divided by 256 */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_APB1_DIV APB1 prescaler
  * @{
  */
#define LL_RCM_APB1_DIV_1                  0x00000000U                                                                     /*!< HCLK not divided (reset value) */
#define LL_RCM_APB1_DIV_2                  RCM_CFGR0_APB1_DIV_3                                                            /*!< HCLK divided by 2 */
#define LL_RCM_APB1_DIV_4                  (RCM_CFGR0_APB1_DIV_3 | RCM_CFGR0_APB1_DIV_0)                                   /*!< HCLK divided by 4 */
#define LL_RCM_APB1_DIV_8                  (RCM_CFGR0_APB1_DIV_3 | RCM_CFGR0_APB1_DIV_1)                                   /*!< HCLK divided by 8 */
#define LL_RCM_APB1_DIV_16                 (RCM_CFGR0_APB1_DIV_3 | RCM_CFGR0_APB1_DIV_1 | RCM_CFGR0_APB1_DIV_0)            /*!< HCLK divided by 16 */
#define LL_RCM_APB1_DIV_32                 (RCM_CFGR0_APB1_DIV_3 | RCM_CFGR0_APB1_DIV_2)                                   /*!< HCLK divided by 32 */
#define LL_RCM_APB1_DIV_64                 (RCM_CFGR0_APB1_DIV_3 | RCM_CFGR0_APB1_DIV_2 | RCM_CFGR0_APB1_DIV_0)            /*!< HCLK divided by 64 */
#define LL_RCM_APB1_DIV_128                (RCM_CFGR0_APB1_DIV_3 | RCM_CFGR0_APB1_DIV_2 | RCM_CFGR0_APB1_DIV_1)            /*!< HCLK divided by 128 */
#define LL_RCM_APB1_DIV_256                RCM_CFGR0_APB1_DIV                                                              /*!< HCLK divided by 256 */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_APB2_DIV APB2 prescaler
  * @{
  */
#define LL_RCM_APB2_DIV_1                  0x00000000U                                                                     /*!< HCLK not divided (reset value) */
#define LL_RCM_APB2_DIV_2                  RCM_CFGR0_APB2_DIV_3                                                            /*!< HCLK divided by 2 */
#define LL_RCM_APB2_DIV_4                  (RCM_CFGR0_APB2_DIV_3 | RCM_CFGR0_APB2_DIV_0)                                   /*!< HCLK divided by 4 */
#define LL_RCM_APB2_DIV_8                  (RCM_CFGR0_APB2_DIV_3 | RCM_CFGR0_APB2_DIV_1)                                   /*!< HCLK divided by 8 */
#define LL_RCM_APB2_DIV_16                 (RCM_CFGR0_APB2_DIV_3 | RCM_CFGR0_APB2_DIV_1 | RCM_CFGR0_APB2_DIV_0)            /*!< HCLK divided by 16 */
#define LL_RCM_APB2_DIV_32                 (RCM_CFGR0_APB2_DIV_3 | RCM_CFGR0_APB2_DIV_2)                                   /*!< HCLK divided by 32 */
#define LL_RCM_APB2_DIV_64                 (RCM_CFGR0_APB2_DIV_3 | RCM_CFGR0_APB2_DIV_2 | RCM_CFGR0_APB2_DIV_0)            /*!< HCLK divided by 64 */
#define LL_RCM_APB2_DIV_128                (RCM_CFGR0_APB2_DIV_3 | RCM_CFGR0_APB2_DIV_2 | RCM_CFGR0_APB2_DIV_1)            /*!< HCLK divided by 128 */
#define LL_RCM_APB2_DIV_256                RCM_CFGR0_APB2_DIV                                                              /*!< HCLK divided by 256 */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_APB3_DIV APB3 prescaler
  * @{
  */
#define LL_RCM_APB3_DIV_1                  0x00000000U                                                                     /*!< HCLK not divided */
#define LL_RCM_APB3_DIV_2                  RCM_CFGR0_APB3_DIV_3                                                            /*!< HCLK divided by 2 */
#define LL_RCM_APB3_DIV_4                  (RCM_CFGR0_APB3_DIV_3 | RCM_CFGR0_APB3_DIV_0)                                   /*!< HCLK divided by 4 (reset value) */
#define LL_RCM_APB3_DIV_8                  (RCM_CFGR0_APB3_DIV_3 | RCM_CFGR0_APB3_DIV_1)                                   /*!< HCLK divided by 8 */
#define LL_RCM_APB3_DIV_16                 (RCM_CFGR0_APB3_DIV_3 | RCM_CFGR0_APB3_DIV_1 | RCM_CFGR0_APB3_DIV_0)            /*!< HCLK divided by 16 */
#define LL_RCM_APB3_DIV_32                 (RCM_CFGR0_APB3_DIV_3 | RCM_CFGR0_APB3_DIV_2)                                   /*!< HCLK divided by 32 */
#define LL_RCM_APB3_DIV_64                 (RCM_CFGR0_APB3_DIV_3 | RCM_CFGR0_APB3_DIV_2 | RCM_CFGR0_APB3_DIV_0)            /*!< HCLK divided by 64 */
#define LL_RCM_APB3_DIV_128                (RCM_CFGR0_APB3_DIV_3 | RCM_CFGR0_APB3_DIV_2 | RCM_CFGR0_APB3_DIV_1)            /*!< HCLK divided by 128 */
#define LL_RCM_APB3_DIV_256                RCM_CFGR0_APB3_DIV                                                              /*!< HCLK divided by 256 */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_I2S_DIV I2S_MCLK prescaler
  * @{
  */
#define LL_RCM_I2S_DIV_1                   0x00000000U                                                                     /*!< PLL1 clock not divided (reset value) */
#define LL_RCM_I2S_DIV_2                   RCM_CFGR0_I2S_DIV_3                                                             /*!< PLL1 clock divided by 2 */
#define LL_RCM_I2S_DIV_4                   (RCM_CFGR0_I2S_DIV_3 | RCM_CFGR0_I2S_DIV_0)                                     /*!< PLL1 clock divided by 4 */
#define LL_RCM_I2S_DIV_8                   (RCM_CFGR0_I2S_DIV_3 | RCM_CFGR0_I2S_DIV_1)                                     /*!< PLL1 clock divided by 8 */
#define LL_RCM_I2S_DIV_16                  (RCM_CFGR0_I2S_DIV_3 | RCM_CFGR0_I2S_DIV_1 | RCM_CFGR0_I2S_DIV_0)               /*!< PLL1 clock divided by 16 */
#define LL_RCM_I2S_DIV_32                  (RCM_CFGR0_I2S_DIV_3 | RCM_CFGR0_I2S_DIV_2)                                     /*!< PLL1 clock divided by 32 */
#define LL_RCM_I2S_DIV_64                  (RCM_CFGR0_I2S_DIV_3 | RCM_CFGR0_I2S_DIV_2 | RCM_CFGR0_I2S_DIV_0)               /*!< PLL1 clock divided by 64 */
#define LL_RCM_I2S_DIV_128                 (RCM_CFGR0_I2S_DIV_3 | RCM_CFGR0_I2S_DIV_2 | RCM_CFGR0_I2S_DIV_1)               /*!< PLL1 clock divided by 128 */
#define LL_RCM_I2S_DIV_256                 RCM_CFGR0_I2S_DIV                                                               /*!< PLL1 clock divided by 256 */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_SYS_CLKSOURCE System clock switch
  * @{
  */
#define LL_RCM_SYS_CLKSOURCE_RCH           0x00000000U                                 /*!< RCH (through RCH_DIV) selected as system clock */
#define LL_RCM_SYS_CLKSOURCE_XTH           RCM_CFGR0_SYS_SW_0                          /*!< XTH selected as system clock */
#define LL_RCM_SYS_CLKSOURCE_PLL0          RCM_CFGR0_SYS_SW_1                          /*!< PLL0 output selected as system clock */
#define LL_RCM_SYS_CLKSOURCE_LSCLK         (RCM_CFGR0_SYS_SW_1 | RCM_CFGR0_SYS_SW_0)   /*!< 32 kHz low speed clock (RCL or XTL, PMU_XTLCR.LSCLK_SEL) selected as system clock */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_SYS_CLKSOURCE_STATUS System clock switch status
  * @{
  */
#define LL_RCM_SYS_CLKSOURCE_STATUS_RCH    0x00000000U                                 /*!< RCH used as system clock */
#define LL_RCM_SYS_CLKSOURCE_STATUS_XTH    RCM_CFGR0_SYS_SWS_0                         /*!< XTH used as system clock */
#define LL_RCM_SYS_CLKSOURCE_STATUS_PLL0   RCM_CFGR0_SYS_SWS_1                         /*!< PLL0 output used as system clock */
#define LL_RCM_SYS_CLKSOURCE_STATUS_LSCLK  (RCM_CFGR0_SYS_SWS_1 | RCM_CFGR0_SYS_SWS_0) /*!< 32 kHz low speed clock used as system clock */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_MCO1SOURCE MCO1 SOURCE selection
  * @note   Measured on the board (2026-10-16, MCO1 and MCO2 alike): all eight
  *         dividers; RCH_DIV about 24.02 MHz (RCH about 48.04 MHz); LSCLK with
  *         RCL selected about 32.6 kHz, not the nominal RCL_VALUE 32000; XTL
  *         gives no output while XTL is off (PMU_XTLCR.XTL_EN = 0); PLL1 is
  *         the PLL1 output (VCO / DP), and nothing while PLL1 is off. Code 110,
  *         which the manual does not list, is accepted and outputs the same
  *         32 kHz clock as LSCLK; the driver does not offer it.
  * @{
  */
#define LL_RCM_MCO1SOURCE_RCHDIV           0x00000000U                                                     /*!< RCH_DIV output (e.g. 24 MHz) selected as MCO1 (PA8) source */
#define LL_RCM_MCO1SOURCE_XTH              RCM_CFGR1_MCO1_0                                                /*!< XTH selected as MCO1 source */
#define LL_RCM_MCO1SOURCE_LSCLK            RCM_CFGR1_MCO1_1                                                /*!< 32 kHz low speed clock (RCL or XTL) selected as MCO1 source (reset value) */
#define LL_RCM_MCO1SOURCE_XTL              (RCM_CFGR1_MCO1_1 | RCM_CFGR1_MCO1_0)                           /*!< XTL selected as MCO1 source */
#define LL_RCM_MCO1SOURCE_PLL0CLK          RCM_CFGR1_MCO1_2                                                /*!< PLL0 output (VCO / DP, confirmed on silicon) selected as MCO1 source */
#define LL_RCM_MCO1SOURCE_PLL1CLK          (RCM_CFGR1_MCO1_2 | RCM_CFGR1_MCO1_0)                           /*!< PLL1 output (VCO / DP, measured) selected as MCO1 source */
#define LL_RCM_MCO1SOURCE_HCLK             (RCM_CFGR1_MCO1_2 | RCM_CFGR1_MCO1_1 | RCM_CFGR1_MCO1_0)        /*!< AHB clock selected as MCO1 source */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_MCO2SOURCE MCO2 SOURCE selection
  * @note   Same sources and measurements as MCO1, see @ref RCM_LL_EC_MCO1SOURCE.
  * @{
  */
#define LL_RCM_MCO2SOURCE_RCHDIV           0x00000000U                                                     /*!< RCH_DIV output (e.g. 24 MHz) selected as MCO2 (PC9) source (reset value) */
#define LL_RCM_MCO2SOURCE_XTH              RCM_CFGR1_MCO2_0                                                /*!< XTH selected as MCO2 source */
#define LL_RCM_MCO2SOURCE_LSCLK            RCM_CFGR1_MCO2_1                                                /*!< 32 kHz low speed clock (RCL or XTL) selected as MCO2 source */
#define LL_RCM_MCO2SOURCE_XTL              (RCM_CFGR1_MCO2_1 | RCM_CFGR1_MCO2_0)                           /*!< XTL selected as MCO2 source */
#define LL_RCM_MCO2SOURCE_PLL0CLK          RCM_CFGR1_MCO2_2                                                /*!< PLL0 output (VCO / DP) selected as MCO2 source */
#define LL_RCM_MCO2SOURCE_PLL1CLK          (RCM_CFGR1_MCO2_2 | RCM_CFGR1_MCO2_0)                           /*!< PLL1 output (VCO / DP, measured) selected as MCO2 source */
#define LL_RCM_MCO2SOURCE_HCLK             (RCM_CFGR1_MCO2_2 | RCM_CFGR1_MCO2_1 | RCM_CFGR1_MCO2_0)        /*!< AHB clock selected as MCO2 source */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_MCO1_DIV MCO1 prescaler
  * @{
  */
#define LL_RCM_MCO1_DIV_1                  0x00000000U                                                             /*!< MCO1 not divided (reset value) */
#define LL_RCM_MCO1_DIV_2                  RCM_CFGR1_MCO1_DIV_0                                                    /*!< MCO1 divided by 2 */
#define LL_RCM_MCO1_DIV_4                  RCM_CFGR1_MCO1_DIV_1                                                    /*!< MCO1 divided by 4 */
#define LL_RCM_MCO1_DIV_8                  (RCM_CFGR1_MCO1_DIV_1 | RCM_CFGR1_MCO1_DIV_0)                           /*!< MCO1 divided by 8 */
#define LL_RCM_MCO1_DIV_16                 RCM_CFGR1_MCO1_DIV_2                                                    /*!< MCO1 divided by 16 */
#define LL_RCM_MCO1_DIV_32                 (RCM_CFGR1_MCO1_DIV_2 | RCM_CFGR1_MCO1_DIV_0)                           /*!< MCO1 divided by 32 */
#define LL_RCM_MCO1_DIV_64                 (RCM_CFGR1_MCO1_DIV_2 | RCM_CFGR1_MCO1_DIV_1)                           /*!< MCO1 divided by 64 */
#define LL_RCM_MCO1_DIV_128                RCM_CFGR1_MCO1_DIV                                                      /*!< MCO1 divided by 128 */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_MCO2_DIV MCO2 prescaler
  * @{
  */
#define LL_RCM_MCO2_DIV_1                  0x00000000U                                                             /*!< MCO2 not divided */
#define LL_RCM_MCO2_DIV_2                  RCM_CFGR1_MCO2_DIV_0                                                    /*!< MCO2 divided by 2 */
#define LL_RCM_MCO2_DIV_4                  RCM_CFGR1_MCO2_DIV_1                                                    /*!< MCO2 divided by 4 (reset value) */
#define LL_RCM_MCO2_DIV_8                  (RCM_CFGR1_MCO2_DIV_1 | RCM_CFGR1_MCO2_DIV_0)                           /*!< MCO2 divided by 8 */
#define LL_RCM_MCO2_DIV_16                 RCM_CFGR1_MCO2_DIV_2                                                    /*!< MCO2 divided by 16 */
#define LL_RCM_MCO2_DIV_32                 (RCM_CFGR1_MCO2_DIV_2 | RCM_CFGR1_MCO2_DIV_0)                           /*!< MCO2 divided by 32 */
#define LL_RCM_MCO2_DIV_64                 (RCM_CFGR1_MCO2_DIV_2 | RCM_CFGR1_MCO2_DIV_1)                           /*!< MCO2 divided by 64 */
#define LL_RCM_MCO2_DIV_128                RCM_CFGR1_MCO2_DIV                                                      /*!< MCO2 divided by 128 */
/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup RCM_LL_EC_PERIPH_FREQUENCY Peripheral clock frequency
  * @{
  */
#define LL_RCM_PERIPH_FREQUENCY_NO         0x00000000U                 /*!< No clock enabled for the peripheral            */
#define LL_RCM_PERIPH_FREQUENCY_NA         0xFFFFFFFFU                 /*!< Frequency cannot be provided as external clock */
/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/** @defgroup RCM_LL_EC_I2S_CLKSOURCE I2S clock source
  * @{
  */
#define LL_RCM_I2S_CLKSOURCE_PLL1          0x00000000U                 /*!< PLL1 (audio PLL) output, through I2S_DIV, used as I2S clock (reset value) */
#define LL_RCM_I2S_CLKSOURCE_PIN           RCM_CFGR0_I2S_SRC           /*!< External clock on the I2S_MCLK pin used as I2S clock */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_TIM_CLKSOURCE Timer clock source
  * @{
  */
#define LL_RCM_APB1TIM_CLKSOURCE_PCLK1     0x00000000U                 /*!< TIM2/3/4/5/12/13/14 clocked by PCLK1 (reset value), no x2 when APB1 is divided. TIM6/7 always use PCLK1 (both measured) */
#define LL_RCM_APB1TIM_CLKSOURCE_PLL0OUT   RCM_CFGR1_TIM_CLK_SEL1      /*!< TIM2/3/4/5/12/13/14 clocked by the PLL0 output clock (after PLL0_DP, "SYSPLL") */
#define LL_RCM_APB2TIM_CLKSOURCE_PCLK2     0x00000000U                 /*!< TIM1/8/9/10/11 clocked by PCLK2 (reset value), no x2 when APB2 is divided (measured) */
#define LL_RCM_APB2TIM_CLKSOURCE_PLL0OUT   RCM_CFGR1_TIM_CLK_SEL2      /*!< TIM1/8/9/10/11 clocked by the PLL0 output clock (after PLL0_DP, "SYSPLL") */
/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup RCM_LL_EC_TIM_GROUP Timer group selectors for LL_RCM_GetTIMClockFreq
  * @{
  */
#define LL_RCM_APB1TIM_CLKSOURCE           RCM_CFGR1_TIM_CLK_SEL1      /*!< TIM2/3/4/5/12/13/14 group */
#define LL_RCM_APB2TIM_CLKSOURCE           RCM_CFGR1_TIM_CLK_SEL2      /*!< TIM1/8/9/10/11 group */
/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/** @defgroup RCM_LL_EC_USART_SLOWCLKSOURCE USART7/8 slow clock source
  * @{
  */
#define LL_RCM_USART7_SLOWCLKSOURCE_LSCLK  0x00000000U                 /*!< USART7 slow clock = 32 kHz low speed clock (reset value) */
#define LL_RCM_USART7_SLOWCLKSOURCE_PCLK0  RCM_CFGR1_USART7_CLK_SEL    /*!< USART7 slow clock = PCLK0 / USART7_DIV */
#define LL_RCM_USART8_SLOWCLKSOURCE_LSCLK  0x00000000U                 /*!< USART8 slow clock = 32 kHz low speed clock (reset value) */
#define LL_RCM_USART8_SLOWCLKSOURCE_PCLK2  RCM_CFGR1_USART8_CLK_SEL    /*!< USART8 slow clock = PCLK2 / USART8_DIV */
/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup RCM_LL_EC_USART_SLOWCLK USART selectors for LL_RCM_GetUSARTSlowClockFreq
  * @{
  */
#define LL_RCM_USART7_SLOWCLKSOURCE        RCM_CFGR1_USART7_CLK_SEL    /*!< USART7 slow clock */
#define LL_RCM_USART8_SLOWCLKSOURCE        RCM_CFGR1_USART8_CLK_SEL    /*!< USART8 slow clock */
/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/** @defgroup RCM_LL_EC_USART7_DIV USART7 slow clock prescaler (based on PCLK0)
  * @note   Field value 0 is reserved; value n gives a division by n + 1.
  * @{
  */
#define LL_RCM_USART7_DIV_2                (0x1U << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 2 */
#define LL_RCM_USART7_DIV_3                (0x2U << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 3 */
#define LL_RCM_USART7_DIV_4                (0x3U << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 4 */
#define LL_RCM_USART7_DIV_5                (0x4U << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 5 */
#define LL_RCM_USART7_DIV_6                (0x5U << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 6 */
#define LL_RCM_USART7_DIV_7                (0x6U << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 7 */
#define LL_RCM_USART7_DIV_8                (0x7U << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 8 */
#define LL_RCM_USART7_DIV_9                (0x8U << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 9 */
#define LL_RCM_USART7_DIV_10               (0x9U << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 10 */
#define LL_RCM_USART7_DIV_11               (0xAU << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 11 */
#define LL_RCM_USART7_DIV_12               (0xBU << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 12 */
#define LL_RCM_USART7_DIV_13               (0xCU << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 13 */
#define LL_RCM_USART7_DIV_14               (0xDU << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 14 */
#define LL_RCM_USART7_DIV_15               (0xEU << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 15 */
#define LL_RCM_USART7_DIV_16               (0xFU << RCM_CFGR1_USART7_DIV_Pos)   /*!< PCLK0 divided by 16 (reset value) */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_USART8_DIV USART8 slow clock prescaler (based on PCLK2)
  * @note   Field value 0 is reserved; value n gives a division by n + 1.
  * @{
  */
#define LL_RCM_USART8_DIV_2                (0x1U << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 2 */
#define LL_RCM_USART8_DIV_3                (0x2U << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 3 */
#define LL_RCM_USART8_DIV_4                (0x3U << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 4 */
#define LL_RCM_USART8_DIV_5                (0x4U << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 5 */
#define LL_RCM_USART8_DIV_6                (0x5U << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 6 */
#define LL_RCM_USART8_DIV_7                (0x6U << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 7 */
#define LL_RCM_USART8_DIV_8                (0x7U << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 8 */
#define LL_RCM_USART8_DIV_9                (0x8U << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 9 */
#define LL_RCM_USART8_DIV_10               (0x9U << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 10 */
#define LL_RCM_USART8_DIV_11               (0xAU << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 11 */
#define LL_RCM_USART8_DIV_12               (0xBU << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 12 */
#define LL_RCM_USART8_DIV_13               (0xCU << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 13 */
#define LL_RCM_USART8_DIV_14               (0xDU << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 14 */
#define LL_RCM_USART8_DIV_15               (0xEU << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 15 */
#define LL_RCM_USART8_DIV_16               (0xFU << RCM_CFGR1_USART8_DIV_Pos)   /*!< PCLK2 divided by 16 (reset value) */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_USB_SDIO_DIV USB / SDIO 48 MHz clock prescaler
  * @note   Divides the PLL0 output clock; field value n gives a division by n + 1.
  * @{
  */
#define LL_RCM_USB_SDIO_DIV_1              0x00000000U                                                                   /*!< PLL0 output clock not divided */
#define LL_RCM_USB_SDIO_DIV_2              RCM_CFGR1_USB_SDIO_DIV_0                                                      /*!< PLL0 output clock divided by 2 */
#define LL_RCM_USB_SDIO_DIV_3              RCM_CFGR1_USB_SDIO_DIV_1                                                      /*!< PLL0 output clock divided by 3 */
#define LL_RCM_USB_SDIO_DIV_4              (RCM_CFGR1_USB_SDIO_DIV_1 | RCM_CFGR1_USB_SDIO_DIV_0)                         /*!< PLL0 output clock divided by 4 */
#define LL_RCM_USB_SDIO_DIV_5              RCM_CFGR1_USB_SDIO_DIV_2                                                      /*!< PLL0 output clock divided by 5 */
#define LL_RCM_USB_SDIO_DIV_6              (RCM_CFGR1_USB_SDIO_DIV_2 | RCM_CFGR1_USB_SDIO_DIV_0)                         /*!< PLL0 output clock divided by 6 */
#define LL_RCM_USB_SDIO_DIV_7              (RCM_CFGR1_USB_SDIO_DIV_2 | RCM_CFGR1_USB_SDIO_DIV_1)                         /*!< PLL0 output clock divided by 7 (reset value) */
#define LL_RCM_USB_SDIO_DIV_8              RCM_CFGR1_USB_SDIO_DIV                                                        /*!< PLL0 output clock divided by 8 */
/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup RCM_LL_EC_UART_CLKSOURCE UART / USART kernel clock (bus the instance sits on)
  * @note   The UARTs have no clock mux; each one runs from the APB bus it is attached to.
  *         The instances are spread over three buses, which is a silent baud rate error
  *         when the wrong PCLK is used. Values are the LL_RCM_GetUARTClockFreq selectors.
  * @{
  */
#define LL_RCM_UART1_CLKSOURCE             0x00000002U   /*!< UART1  -> PCLK2 */
#define LL_RCM_UART2_CLKSOURCE             0x00000000U   /*!< UART2  -> PCLK0 */
#define LL_RCM_UART3_CLKSOURCE             0x00000001U   /*!< UART3  -> PCLK1 */
#define LL_RCM_UART4_CLKSOURCE             0x00000011U   /*!< UART4  -> PCLK1 */
#define LL_RCM_UART5_CLKSOURCE             0x00000021U   /*!< UART5  -> PCLK1 */
#define LL_RCM_UART6_CLKSOURCE             0x00000031U   /*!< UART6  -> PCLK1 */
#define LL_RCM_USART7_CLKSOURCE            0x00000010U   /*!< USART7 -> PCLK0 */
#define LL_RCM_USART8_CLKSOURCE            0x00000012U   /*!< USART8 -> PCLK2 */
#define LL_RCM_LPUART_CLKSOURCE            0x00000003U   /*!< LPUART -> PMU domain, see um324xf_ll_pmu.h (LL_RCM_PERIPH_FREQUENCY_NA here) */
/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/** @defgroup RCM_LL_EC_PLLSOURCE PLL entry clock source
  * @{
  */
#define LL_RCM_PLLSOURCE_RCH               0x00000000U                 /*!< RCH (through RCH_DIV) used as PLL0 / PLL1 reference (reset value) */
#define LL_RCM_PLLSOURCE_XTH               RCM_CR0_PLLSRC              /*!< XTH used as PLL0 / PLL1 reference */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_PLL_MODE PLL operating mode
  * @{
  */
#define LL_RCM_PLL_MODE_INTEGER            0x00000000U                 /*!< Integer mode (reset value) */
#define LL_RCM_PLL_MODE_FRACTIONAL         RCM_PLL0CFGR2_MODE_0        /*!< Fractional mode: fVCO = fREF * (DN + FRAC / 2^24) / DM */
#define LL_RCM_PLL_MODE_SPREADSPECTRUM     RCM_PLL0CFGR2_MODE_1        /*!< Spread spectrum mode */
/**
  * @}
  */

/** @defgroup RCM_LL_EC_PLL_SSC_MODE PLL spread spectrum mode
  * @{
  */
#define LL_RCM_PLL_SSC_MODE_DOWN           0x00000000U                 /*!< Down spread */
#define LL_RCM_PLL_SSC_MODE_CENTER         RCM_PLL0CFGR1_SSC_MODE_0    /*!< Center spread */
#define LL_RCM_PLL_SSC_MODE_UP             RCM_PLL0CFGR1_SSC_MODE_1    /*!< Up spread */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup RCM_LL_Exported_Macros RCM Exported Macros
  * @{
  */

/** @defgroup RCM_LL_EM_WRITE_READ Common Write and read registers Macros
  * @{
  */

/**
  * @brief  Write a value in RCM register
  * @param  __REG__ Register to be written
  * @param  __VALUE__ Value to be written in the register
  * @retval None
  */
#define LL_RCM_WriteReg(__REG__, __VALUE__) WRITE_REG(RCM->__REG__, (__VALUE__))

/**
  * @brief  Read a value in RCM register
  * @param  __REG__ Register to be read
  * @retval Register value
  */
#define LL_RCM_ReadReg(__REG__) READ_REG(RCM->__REG__)
/**
  * @}
  */

/** @defgroup RCM_LL_EM_CALC_FREQ Calculate frequencies
  * @{
  */

/**
  * @brief  Helper macro to calculate the RCH clock frequency after RCH_DIV.
  * @param  __RCHDIV__ This parameter can be one of the following values:
  *         @arg @ref LL_RCM_RCH_DIV_1
  *         @arg @ref LL_RCM_RCH_DIV_2
  *         @arg @ref LL_RCM_RCH_DIV_3
  *         @arg @ref LL_RCM_RCH_DIV_4
  * @retval RCH_DIV output frequency (in Hz)
  */
#define LL_RCM_CALC_RCHDIV_FREQ(__RCHDIV__) (RCH_VALUE / (((__RCHDIV__) >> RCM_CFGR0_RCH_DIV_Pos) + 1U))

/**
  * @brief  Helper macro to calculate the PLL VCO frequency (integer mode).
  * @note   ex: @ref LL_RCM_CALC_PLLVCO_FREQ (RCH_VALUE / 2, @ref LL_RCM_PLL0_GetDM (),
  *             @ref LL_RCM_PLL0_GetDN ());
  *         fVCO = fREF * DN / DM, which the manual requires to stay within 300..600 MHz;
  *         within that range the 32-bit arithmetic cannot overflow.
  * @param  __INPUTFREQ__ PLL reference frequency (RCH_DIV output or XTH, in Hz)
  * @param  __PLLDM__ Reference divider, raw field value 1..63
  * @param  __PLLDN__ Feedback divider, raw field value 16..1023
  * @retval PLL VCO frequency (in Hz)
  */
#define LL_RCM_CALC_PLLVCO_FREQ(__INPUTFREQ__, __PLLDM__, __PLLDN__) (((__INPUTFREQ__) / (__PLLDM__)) * (__PLLDN__))

/**
  * @brief  Helper macro to calculate the PLL output clock frequency (integer mode).
  * @note   ex: @ref LL_RCM_CALC_PLLCLK_FREQ (RCH_VALUE / 2, @ref LL_RCM_PLL0_GetDM (),
  *             @ref LL_RCM_PLL0_GetDN (), @ref LL_RCM_PLL0_GetDP ());
  *         fPLL = fREF * DN / (DM * DP)
  * @param  __INPUTFREQ__ PLL reference frequency (RCH_DIV output or XTH, in Hz)
  * @param  __PLLDM__ Reference divider, raw field value 1..63
  * @param  __PLLDN__ Feedback divider, raw field value 16..1023
  * @param  __PLLDP__ Post divider, raw field value 1..7
  * @retval PLL clock frequency (in Hz)
  */
#define LL_RCM_CALC_PLLCLK_FREQ(__INPUTFREQ__, __PLLDM__, __PLLDN__, __PLLDP__) \
  (LL_RCM_CALC_PLLVCO_FREQ((__INPUTFREQ__), (__PLLDM__), (__PLLDN__)) / (__PLLDP__))

/**
  * @brief  Helper macro to calculate the HCLK frequency
  * @param  __SYSCLKFREQ__ SYSCLK frequency (based on RCH_DIV / XTH / PLL0 / 32 kHz)
  * @param  __AHBPRESCALER__ This parameter can be one of the following values:
  *         @arg @ref LL_RCM_SYSCLK_DIV_1
  *         @arg @ref LL_RCM_SYSCLK_DIV_2
  *         @arg @ref LL_RCM_SYSCLK_DIV_4
  *         @arg @ref LL_RCM_SYSCLK_DIV_8
  *         @arg @ref LL_RCM_SYSCLK_DIV_16
  *         @arg @ref LL_RCM_SYSCLK_DIV_32
  *         @arg @ref LL_RCM_SYSCLK_DIV_64
  *         @arg @ref LL_RCM_SYSCLK_DIV_128
  *         @arg @ref LL_RCM_SYSCLK_DIV_256
  * @retval HCLK clock frequency (in Hz)
  */
#define LL_RCM_CALC_HCLK_FREQ(__SYSCLKFREQ__, __AHBPRESCALER__) \
  ((__SYSCLKFREQ__) >> AHBPrescTable[((__AHBPRESCALER__) & RCM_CFGR0_AHB_DIV) >> RCM_CFGR0_AHB_DIV_Pos])

/**
  * @brief  Helper macro to calculate the PCLK0 frequency (APB0)
  * @param  __HCLKFREQ__ HCLK frequency
  * @param  __APB0PRESCALER__ This parameter can be one of the following values:
  *         @arg @ref LL_RCM_APB0_DIV_1
  *         @arg @ref LL_RCM_APB0_DIV_2
  *         @arg @ref LL_RCM_APB0_DIV_4
  *         @arg @ref LL_RCM_APB0_DIV_8
  *         @arg @ref LL_RCM_APB0_DIV_16
  *         @arg @ref LL_RCM_APB0_DIV_32
  *         @arg @ref LL_RCM_APB0_DIV_64
  *         @arg @ref LL_RCM_APB0_DIV_128
  *         @arg @ref LL_RCM_APB0_DIV_256
  * @retval PCLK0 clock frequency (in Hz)
  */
#define LL_RCM_CALC_PCLK0_FREQ(__HCLKFREQ__, __APB0PRESCALER__) \
  ((__HCLKFREQ__) >> APBPrescTable[((__APB0PRESCALER__) & RCM_CFGR0_APB0_DIV) >> RCM_CFGR0_APB0_DIV_Pos])

/**
  * @brief  Helper macro to calculate the PCLK1 frequency (APB1)
  * @param  __HCLKFREQ__ HCLK frequency
  * @param  __APB1PRESCALER__ This parameter can be one of the following values:
  *         @arg @ref LL_RCM_APB1_DIV_1
  *         @arg @ref LL_RCM_APB1_DIV_2
  *         @arg @ref LL_RCM_APB1_DIV_4
  *         @arg @ref LL_RCM_APB1_DIV_8
  *         @arg @ref LL_RCM_APB1_DIV_16
  *         @arg @ref LL_RCM_APB1_DIV_32
  *         @arg @ref LL_RCM_APB1_DIV_64
  *         @arg @ref LL_RCM_APB1_DIV_128
  *         @arg @ref LL_RCM_APB1_DIV_256
  * @retval PCLK1 clock frequency (in Hz)
  */
#define LL_RCM_CALC_PCLK1_FREQ(__HCLKFREQ__, __APB1PRESCALER__) \
  ((__HCLKFREQ__) >> APBPrescTable[((__APB1PRESCALER__) & RCM_CFGR0_APB1_DIV) >> RCM_CFGR0_APB1_DIV_Pos])

/**
  * @brief  Helper macro to calculate the PCLK2 frequency (APB2)
  * @param  __HCLKFREQ__ HCLK frequency
  * @param  __APB2PRESCALER__ This parameter can be one of the following values:
  *         @arg @ref LL_RCM_APB2_DIV_1
  *         @arg @ref LL_RCM_APB2_DIV_2
  *         @arg @ref LL_RCM_APB2_DIV_4
  *         @arg @ref LL_RCM_APB2_DIV_8
  *         @arg @ref LL_RCM_APB2_DIV_16
  *         @arg @ref LL_RCM_APB2_DIV_32
  *         @arg @ref LL_RCM_APB2_DIV_64
  *         @arg @ref LL_RCM_APB2_DIV_128
  *         @arg @ref LL_RCM_APB2_DIV_256
  * @retval PCLK2 clock frequency (in Hz)
  */
#define LL_RCM_CALC_PCLK2_FREQ(__HCLKFREQ__, __APB2PRESCALER__) \
  ((__HCLKFREQ__) >> APBPrescTable[((__APB2PRESCALER__) & RCM_CFGR0_APB2_DIV) >> RCM_CFGR0_APB2_DIV_Pos])

/**
  * @brief  Helper macro to calculate the PCLK3 frequency (APB3)
  * @param  __HCLKFREQ__ HCLK frequency
  * @param  __APB3PRESCALER__ This parameter can be one of the following values:
  *         @arg @ref LL_RCM_APB3_DIV_1
  *         @arg @ref LL_RCM_APB3_DIV_2
  *         @arg @ref LL_RCM_APB3_DIV_4
  *         @arg @ref LL_RCM_APB3_DIV_8
  *         @arg @ref LL_RCM_APB3_DIV_16
  *         @arg @ref LL_RCM_APB3_DIV_32
  *         @arg @ref LL_RCM_APB3_DIV_64
  *         @arg @ref LL_RCM_APB3_DIV_128
  *         @arg @ref LL_RCM_APB3_DIV_256
  * @retval PCLK3 clock frequency (in Hz)
  */
#define LL_RCM_CALC_PCLK3_FREQ(__HCLKFREQ__, __APB3PRESCALER__) \
  ((__HCLKFREQ__) >> APBPrescTable[((__APB3PRESCALER__) & RCM_CFGR0_APB3_DIV) >> RCM_CFGR0_APB3_DIV_Pos])

/**
  * @}
  */

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup RCM_LL_Exported_Functions RCM Exported Functions
  * @{
  */

/** @defgroup RCM_LL_EF_Lock Register write protection
  * @{
  */

/**
  * @brief  Open the write access to the RCM registers
  * @note   Every RCM register except RCM_RCMPR ignores writes while locked.
  *         Call this before any other LL_RCM_* or
  *         LL_<BUS>_* function.
  * @rmtoll RCMPR        RCMPR         LL_RCM_Unlock
  * @retval None
  */
__STATIC_INLINE void LL_RCM_Unlock(void)
{
  WRITE_REG(RCM->RCMPR, LL_RCM_UNLOCK_KEY);
}

/**
  * @brief  Close the write access to the RCM registers
  * @note   Recommended once the clock tree is configured.
  * @rmtoll RCMPR        RCMPR         LL_RCM_Lock
  * @retval None
  */
__STATIC_INLINE void LL_RCM_Lock(void)
{
  WRITE_REG(RCM->RCMPR, LL_RCM_LOCK_VALUE);
}

/**
  * @brief  Check if the RCM registers are writable
  * @rmtoll RCMPR        RCMPR         LL_RCM_IsUnlocked
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsUnlocked(void)
{
  return ((READ_REG(RCM->RCMPR) != 0U) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_RCH RCH
  * @{
  */

/**
  * @brief  Enable RCH oscillator (internal 48 MHz RC)
  * @note   RCH is switched off automatically in STANDBY and DEEPSTANDBY mode.
  * @rmtoll CR0          RCH_EN        LL_RCM_RCH_Enable
  * @retval None
  */
__STATIC_INLINE void LL_RCM_RCH_Enable(void)
{
  SET_BIT(RCM->CR0, RCM_CR0_RCH_EN);
}

/**
  * @brief  Disable RCH oscillator
  * @rmtoll CR0          RCH_EN        LL_RCM_RCH_Disable
  * @retval None
  */
__STATIC_INLINE void LL_RCM_RCH_Disable(void)
{
  CLEAR_BIT(RCM->CR0, RCM_CR0_RCH_EN);
}

/**
  * @brief  Check if RCH oscillator is enabled
  * @rmtoll CR0          RCH_EN        LL_RCM_RCH_IsEnabled
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_RCH_IsEnabled(void)
{
  return ((READ_BIT(RCM->CR0, RCM_CR0_RCH_EN) == RCM_CR0_RCH_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check if RCH oscillator is stable (ready)
  * @rmtoll CR0          RCH_STB       LL_RCM_RCH_IsReady
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_RCH_IsReady(void)
{
  return ((READ_BIT(RCM->CR0, RCM_CR0_RCH_STB) == RCM_CR0_RCH_STB) ? 1UL : 0UL);
}

/**
  * @brief  Set the RCH divider
  * @note   The divided clock (24 MHz at reset) is what the system clock mux
  *         and the PLL reference mux see as "RCH". At power-up pre-read the
  *         hardware uses a fixed /4 (12 MHz).
  * @rmtoll CFGR0        RCH_DIV       LL_RCM_RCH_SetDivider
  * @param  Divider This parameter can be one of the following values:
  *         @arg @ref LL_RCM_RCH_DIV_1
  *         @arg @ref LL_RCM_RCH_DIV_2
  *         @arg @ref LL_RCM_RCH_DIV_3
  *         @arg @ref LL_RCM_RCH_DIV_4
  * @retval None
  */
__STATIC_INLINE void LL_RCM_RCH_SetDivider(uint32_t Divider)
{
  MODIFY_REG(RCM->CFGR0, RCM_CFGR0_RCH_DIV, Divider);
}

/**
  * @brief  Get the RCH divider
  * @rmtoll CFGR0        RCH_DIV       LL_RCM_RCH_GetDivider
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_RCH_DIV_1
  *         @arg @ref LL_RCM_RCH_DIV_2
  *         @arg @ref LL_RCM_RCH_DIV_3
  *         @arg @ref LL_RCM_RCH_DIV_4
  */
__STATIC_INLINE uint32_t LL_RCM_RCH_GetDivider(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR0, RCM_CFGR0_RCH_DIV));
}

/**
  * @brief  Set the RCH stabilisation time (cycles counted before RCH_STB is set)
  * @note   A smaller value shortens the wake-up time from STOP mode.
  * @rmtoll CR0          RCHSS         LL_RCM_RCH_SetStabTime
  * @param  StabTime This parameter can be one of the following values:
  *         @arg @ref LL_RCM_RCH_STABTIME_4CYCLES
  *         @arg @ref LL_RCM_RCH_STABTIME_16CYCLES
  *         @arg @ref LL_RCM_RCH_STABTIME_64CYCLES
  *         @arg @ref LL_RCM_RCH_STABTIME_256CYCLES
  * @retval None
  */
__STATIC_INLINE void LL_RCM_RCH_SetStabTime(uint32_t StabTime)
{
  MODIFY_REG(RCM->CR0, RCM_CR0_RCHSS, StabTime);
}

/**
  * @brief  Get the RCH stabilisation time
  * @rmtoll CR0          RCHSS         LL_RCM_RCH_GetStabTime
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_RCH_STABTIME_4CYCLES
  *         @arg @ref LL_RCM_RCH_STABTIME_16CYCLES
  *         @arg @ref LL_RCM_RCH_STABTIME_64CYCLES
  *         @arg @ref LL_RCM_RCH_STABTIME_256CYCLES
  */
__STATIC_INLINE uint32_t LL_RCM_RCH_GetStabTime(void)
{
  return (uint32_t)(READ_BIT(RCM->CR0, RCM_CR0_RCHSS));
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_XTH XTH
  * @{
  */

/**
  * @brief  Enable XTH crystal oscillator (external high speed clock)
  * @note   PH0 (XTH_IN) and PH1 (XTH_OUT) must be in analog mode, no pull,
  *         with or without bypass; PH1 has no other use while XTH is on
  *         (vendor requirement, not stated in the manual). Reset default is
  *         analog.
  * @rmtoll CR0          XTH_EN        LL_RCM_XTH_Enable
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_Enable(void)
{
  SET_BIT(RCM->CR0, RCM_CR0_XTH_EN);
}

/**
  * @brief  Disable XTH crystal oscillator
  * @rmtoll CR0          XTH_EN        LL_RCM_XTH_Disable
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_Disable(void)
{
  CLEAR_BIT(RCM->CR0, RCM_CR0_XTH_EN);
}

/**
  * @brief  Check if XTH oscillator is enabled
  * @rmtoll CR0          XTH_EN        LL_RCM_XTH_IsEnabled
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_XTH_IsEnabled(void)
{
  return ((READ_BIT(RCM->CR0, RCM_CR0_XTH_EN) == RCM_CR0_XTH_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check if XTH oscillator is stable (ready)
  * @rmtoll CR0          XTH_STB       LL_RCM_XTH_IsReady
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_XTH_IsReady(void)
{
  return ((READ_BIT(RCM->CR0, RCM_CR0_XTH_STB) == RCM_CR0_XTH_STB) ? 1UL : 0UL);
}

/**
  * @brief  Enable XTH external clock bypass (clock fed directly on the pin, no crystal)
  * @note   PH0 (XTH_IN) and PH1 (XTH_OUT) must be in analog mode, no pull,
  *         with or without bypass; PH1 has no other use while XTH is on
  *         (vendor requirement, not stated in the manual). Reset default is
  *         analog.
  * @rmtoll CR0          XTH_BYP       LL_RCM_XTH_EnableBypass
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_EnableBypass(void)
{
  SET_BIT(RCM->CR0, RCM_CR0_XTH_BYP);
}

/**
  * @brief  Disable XTH external clock bypass
  * @rmtoll CR0          XTH_BYP       LL_RCM_XTH_DisableBypass
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_DisableBypass(void)
{
  CLEAR_BIT(RCM->CR0, RCM_CR0_XTH_BYP);
}

/**
  * @brief  Check if XTH external clock bypass is enabled
  * @rmtoll CR0          XTH_BYP       LL_RCM_XTH_IsEnabledBypass
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_XTH_IsEnabledBypass(void)
{
  return ((READ_BIT(RCM->CR0, RCM_CR0_XTH_BYP) == RCM_CR0_XTH_BYP) ? 1UL : 0UL);
}

/**
  * @brief  Set the XTH crystal frequency range (oscillator drive selection)
  * @rmtoll CR0          XTH_SF        LL_RCM_XTH_SetFreqRange
  * @param  FreqRange This parameter can be one of the following values:
  *         @arg @ref LL_RCM_XTH_FREQRANGE_1M_4M
  *         @arg @ref LL_RCM_XTH_FREQRANGE_4M_12M
  *         @arg @ref LL_RCM_XTH_FREQRANGE_12M_24M
  *         @arg @ref LL_RCM_XTH_FREQRANGE_24M_48M
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_SetFreqRange(uint32_t FreqRange)
{
  MODIFY_REG(RCM->CR0, RCM_CR0_XTH_SF, FreqRange);
}

/**
  * @brief  Get the XTH crystal frequency range
  * @rmtoll CR0          XTH_SF        LL_RCM_XTH_GetFreqRange
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_XTH_FREQRANGE_1M_4M
  *         @arg @ref LL_RCM_XTH_FREQRANGE_4M_12M
  *         @arg @ref LL_RCM_XTH_FREQRANGE_12M_24M
  *         @arg @ref LL_RCM_XTH_FREQRANGE_24M_48M
  */
__STATIC_INLINE uint32_t LL_RCM_XTH_GetFreqRange(void)
{
  return (uint32_t)(READ_BIT(RCM->CR0, RCM_CR0_XTH_SF));
}

/**
  * @brief  Set the XTH crystal frequency range from the crystal frequency
  * @note   1..4 MHz -> 1M_4M, ..12 MHz -> 4M_12M, ..24 MHz -> 12M_24M, above -> 24M_48M.
  * @note   Valid input is 1..48 MHz; values outside are not checked.
  * @rmtoll CR0          XTH_SF        LL_RCM_XTH_SetFreqRangeByHz
  * @param  XTHFrequency Crystal frequency in Hz
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_SetFreqRangeByHz(uint32_t XTHFrequency)
{
  uint32_t range;

  if (XTHFrequency <= 4000000U)
  {
    range = LL_RCM_XTH_FREQRANGE_1M_4M;
  }
  else if (XTHFrequency <= 12000000U)
  {
    range = LL_RCM_XTH_FREQRANGE_4M_12M;
  }
  else if (XTHFrequency <= 24000000U)
  {
    range = LL_RCM_XTH_FREQRANGE_12M_24M;
  }
  else
  {
    range = LL_RCM_XTH_FREQRANGE_24M_48M;
  }
  LL_RCM_XTH_SetFreqRange(range);
}

/**
  * @brief  Set the XTH feedback resistor
  * @rmtoll CR0          XTH_SFRB      LL_RCM_XTH_SetFeedbackResistor
  * @param  Resistor This parameter can be one of the following values:
  *         @arg @ref LL_RCM_XTH_FEEDBACK_500K
  *         @arg @ref LL_RCM_XTH_FEEDBACK_100K
  *         @arg @ref LL_RCM_XTH_FEEDBACK_HIZ
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_SetFeedbackResistor(uint32_t Resistor)
{
  MODIFY_REG(RCM->CR0, RCM_CR0_XTH_SFRB, Resistor);
}

/**
  * @brief  Get the XTH feedback resistor
  * @rmtoll CR0          XTH_SFRB      LL_RCM_XTH_GetFeedbackResistor
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_XTH_FEEDBACK_500K
  *         @arg @ref LL_RCM_XTH_FEEDBACK_100K
  *         @arg @ref LL_RCM_XTH_FEEDBACK_HIZ
  */
__STATIC_INLINE uint32_t LL_RCM_XTH_GetFeedbackResistor(void)
{
  return (uint32_t)(READ_BIT(RCM->CR0, RCM_CR0_XTH_SFRB));
}

/**
  * @brief  Set the XTH stabilisation time (cycles counted before XTH_STB is set)
  * @rmtoll CR0          XTHSS         LL_RCM_XTH_SetStabTime
  * @param  StabTime This parameter can be one of the following values:
  *         @arg @ref LL_RCM_XTH_STABTIME_4096CYCLES
  *         @arg @ref LL_RCM_XTH_STABTIME_16384CYCLES
  *         @arg @ref LL_RCM_XTH_STABTIME_32768CYCLES
  *         @arg @ref LL_RCM_XTH_STABTIME_65535CYCLES
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_SetStabTime(uint32_t StabTime)
{
  MODIFY_REG(RCM->CR0, RCM_CR0_XTHSS, StabTime);
}

/**
  * @brief  Get the XTH stabilisation time
  * @rmtoll CR0          XTHSS         LL_RCM_XTH_GetStabTime
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_XTH_STABTIME_4096CYCLES
  *         @arg @ref LL_RCM_XTH_STABTIME_16384CYCLES
  *         @arg @ref LL_RCM_XTH_STABTIME_32768CYCLES
  *         @arg @ref LL_RCM_XTH_STABTIME_65535CYCLES
  */
__STATIC_INLINE uint32_t LL_RCM_XTH_GetStabTime(void)
{
  return (uint32_t)(READ_BIT(RCM->CR0, RCM_CR0_XTHSS));
}

/**
  * @brief  Enable the XTH clock security system (clock monitor)
  * @note   What happens on a failure is chosen with LL_RCM_XTH_SetCSSAction()
  *         and armed with LL_RCM_XTH_EnableCSSAction().
  * @rmtoll CR0          XTH_MEN       LL_RCM_XTH_EnableCSS
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_EnableCSS(void)
{
  SET_BIT(RCM->CR0, RCM_CR0_XTH_MEN);
}

/**
  * @brief  Disable the XTH clock security system
  * @rmtoll CR0          XTH_MEN       LL_RCM_XTH_DisableCSS
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_DisableCSS(void)
{
  CLEAR_BIT(RCM->CR0, RCM_CR0_XTH_MEN);
}

/**
  * @brief  Check if the XTH clock security system is enabled
  * @rmtoll CR0          XTH_MEN       LL_RCM_XTH_IsEnabledCSS
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_XTH_IsEnabledCSS(void)
{
  return ((READ_BIT(RCM->CR0, RCM_CR0_XTH_MEN) == RCM_CR0_XTH_MEN) ? 1UL : 0UL);
}

/**
  * @brief  Select what an XTH clock failure does: interrupt or system reset
  * @note   This bit is not cleared by the XTH failure reset itself; write 0 to clear it.
  * @rmtoll CR0          XTH_STOP_SEL  LL_RCM_XTH_SetCSSAction
  * @param  Action This parameter can be one of the following values:
  *         @arg @ref LL_RCM_XTH_CSS_ACTION_IT
  *         @arg @ref LL_RCM_XTH_CSS_ACTION_RESET
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_SetCSSAction(uint32_t Action)
{
  MODIFY_REG(RCM->CR0, RCM_CR0_XTH_STOP_SEL, Action);
}

/**
  * @brief  Get the XTH clock failure action
  * @rmtoll CR0          XTH_STOP_SEL  LL_RCM_XTH_GetCSSAction
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_XTH_CSS_ACTION_IT
  *         @arg @ref LL_RCM_XTH_CSS_ACTION_RESET
  */
__STATIC_INLINE uint32_t LL_RCM_XTH_GetCSSAction(void)
{
  return (uint32_t)(READ_BIT(RCM->CR0, RCM_CR0_XTH_STOP_SEL));
}

/**
  * @brief  Allow an XTH clock failure to raise the selected action (interrupt or reset)
  * @note   This bit is not cleared by the XTH failure reset itself. Writing 0
  *         clears it and also clears the XTH stop interrupt.
  * @rmtoll CR0          XTH_RST_INT_EN LL_RCM_XTH_EnableCSSAction
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_EnableCSSAction(void)
{
  SET_BIT(RCM->CR0, RCM_CR0_XTH_RST_INT_EN);
}

/**
  * @brief  Forbid an XTH clock failure to raise the action (also clears the XTH stop interrupt)
  * @rmtoll CR0          XTH_RST_INT_EN LL_RCM_XTH_DisableCSSAction
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTH_DisableCSSAction(void)
{
  CLEAR_BIT(RCM->CR0, RCM_CR0_XTH_RST_INT_EN);
}

/**
  * @brief  Check if an XTH clock failure is allowed to raise the action
  * @rmtoll CR0          XTH_RST_INT_EN LL_RCM_XTH_IsEnabledCSSAction
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_XTH_IsEnabledCSSAction(void)
{
  return ((READ_BIT(RCM->CR0, RCM_CR0_XTH_RST_INT_EN) == RCM_CR0_XTH_RST_INT_EN) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_XTL XTL
  * @note   XTL enable and the RCL / XTL selection live in the PMU (um324xf_ll_pmu.h);
  *         only the stabilisation time is an RCM setting.
  * @{
  */

/**
  * @brief  Set the XTL stabilisation time
  * @rmtoll CR0          XTLSS         LL_RCM_XTL_SetStabTime
  * @param  StabTime This parameter can be one of the following values:
  *         @arg @ref LL_RCM_XTL_STABTIME_1024CYCLES
  *         @arg @ref LL_RCM_XTL_STABTIME_4096CYCLES
  *         @arg @ref LL_RCM_XTL_STABTIME_16384CYCLES
  *         @arg @ref LL_RCM_XTL_STABTIME_32768CYCLES
  * @retval None
  */
__STATIC_INLINE void LL_RCM_XTL_SetStabTime(uint32_t StabTime)
{
  MODIFY_REG(RCM->CR0, RCM_CR0_XTLSS, StabTime);
}

/**
  * @brief  Get the XTL stabilisation time
  * @rmtoll CR0          XTLSS         LL_RCM_XTL_GetStabTime
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_XTL_STABTIME_1024CYCLES
  *         @arg @ref LL_RCM_XTL_STABTIME_4096CYCLES
  *         @arg @ref LL_RCM_XTL_STABTIME_16384CYCLES
  *         @arg @ref LL_RCM_XTL_STABTIME_32768CYCLES
  */
__STATIC_INLINE uint32_t LL_RCM_XTL_GetStabTime(void)
{
  return (uint32_t)(READ_BIT(RCM->CR0, RCM_CR0_XTLSS));
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_System System
  * @{
  */

/**
  * @brief  Configure the system clock source
  * @note   Wait for LL_RCM_GetSysClkSource() to report the new source before
  *         relying on it. The switch to PLL0 requires PLL0 to be locked
  *         (LL_RCM_PLL0_IsReady()) unless the PLL lock gate is enabled.
  * @rmtoll CFGR0        SYS_SW        LL_RCM_SetSysClkSource
  * @param  Source This parameter can be one of the following values:
  *         @arg @ref LL_RCM_SYS_CLKSOURCE_RCH
  *         @arg @ref LL_RCM_SYS_CLKSOURCE_XTH
  *         @arg @ref LL_RCM_SYS_CLKSOURCE_PLL0
  *         @arg @ref LL_RCM_SYS_CLKSOURCE_LSCLK
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetSysClkSource(uint32_t Source)
{
  MODIFY_REG(RCM->CFGR0, RCM_CFGR0_SYS_SW, Source);
}

/**
  * @brief  Get the system clock source (switch status)
  * @note   This is the SYS_SWS status field, not the SYS_SW request field: the
  *         hardware falls back to RCH when XTH is missing, and only the status
  *         tells which clock is really running.
  * @rmtoll CFGR0        SYS_SWS       LL_RCM_GetSysClkSource
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_SYS_CLKSOURCE_STATUS_RCH
  *         @arg @ref LL_RCM_SYS_CLKSOURCE_STATUS_XTH
  *         @arg @ref LL_RCM_SYS_CLKSOURCE_STATUS_PLL0
  *         @arg @ref LL_RCM_SYS_CLKSOURCE_STATUS_LSCLK
  */
__STATIC_INLINE uint32_t LL_RCM_GetSysClkSource(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR0, RCM_CFGR0_SYS_SWS));
}

/**
  * @brief  Set AHB prescaler
  * @rmtoll CFGR0        AHB_DIV       LL_RCM_SetAHBPrescaler
  * @param  Prescaler This parameter can be one of the following values:
  *         @arg @ref LL_RCM_SYSCLK_DIV_1
  *         @arg @ref LL_RCM_SYSCLK_DIV_2
  *         @arg @ref LL_RCM_SYSCLK_DIV_4
  *         @arg @ref LL_RCM_SYSCLK_DIV_8
  *         @arg @ref LL_RCM_SYSCLK_DIV_16
  *         @arg @ref LL_RCM_SYSCLK_DIV_32
  *         @arg @ref LL_RCM_SYSCLK_DIV_64
  *         @arg @ref LL_RCM_SYSCLK_DIV_128
  *         @arg @ref LL_RCM_SYSCLK_DIV_256
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetAHBPrescaler(uint32_t Prescaler)
{
  MODIFY_REG(RCM->CFGR0, RCM_CFGR0_AHB_DIV, Prescaler);
}

/**
  * @brief  Set APB0 prescaler
  * @rmtoll CFGR0        APB0_DIV      LL_RCM_SetAPB0Prescaler
  * @param  Prescaler This parameter can be one of the following values:
  *         @arg @ref LL_RCM_APB0_DIV_1
  *         @arg @ref LL_RCM_APB0_DIV_2
  *         @arg @ref LL_RCM_APB0_DIV_4
  *         @arg @ref LL_RCM_APB0_DIV_8
  *         @arg @ref LL_RCM_APB0_DIV_16
  *         @arg @ref LL_RCM_APB0_DIV_32
  *         @arg @ref LL_RCM_APB0_DIV_64
  *         @arg @ref LL_RCM_APB0_DIV_128
  *         @arg @ref LL_RCM_APB0_DIV_256
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetAPB0Prescaler(uint32_t Prescaler)
{
  MODIFY_REG(RCM->CFGR0, RCM_CFGR0_APB0_DIV, Prescaler);
}

/**
  * @brief  Set APB1 prescaler
  * @rmtoll CFGR0        APB1_DIV      LL_RCM_SetAPB1Prescaler
  * @param  Prescaler This parameter can be one of the following values:
  *         @arg @ref LL_RCM_APB1_DIV_1
  *         @arg @ref LL_RCM_APB1_DIV_2
  *         @arg @ref LL_RCM_APB1_DIV_4
  *         @arg @ref LL_RCM_APB1_DIV_8
  *         @arg @ref LL_RCM_APB1_DIV_16
  *         @arg @ref LL_RCM_APB1_DIV_32
  *         @arg @ref LL_RCM_APB1_DIV_64
  *         @arg @ref LL_RCM_APB1_DIV_128
  *         @arg @ref LL_RCM_APB1_DIV_256
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetAPB1Prescaler(uint32_t Prescaler)
{
  MODIFY_REG(RCM->CFGR0, RCM_CFGR0_APB1_DIV, Prescaler);
}

/**
  * @brief  Set APB2 prescaler
  * @rmtoll CFGR0        APB2_DIV      LL_RCM_SetAPB2Prescaler
  * @param  Prescaler This parameter can be one of the following values:
  *         @arg @ref LL_RCM_APB2_DIV_1
  *         @arg @ref LL_RCM_APB2_DIV_2
  *         @arg @ref LL_RCM_APB2_DIV_4
  *         @arg @ref LL_RCM_APB2_DIV_8
  *         @arg @ref LL_RCM_APB2_DIV_16
  *         @arg @ref LL_RCM_APB2_DIV_32
  *         @arg @ref LL_RCM_APB2_DIV_64
  *         @arg @ref LL_RCM_APB2_DIV_128
  *         @arg @ref LL_RCM_APB2_DIV_256
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetAPB2Prescaler(uint32_t Prescaler)
{
  MODIFY_REG(RCM->CFGR0, RCM_CFGR0_APB2_DIV, Prescaler);
}

/**
  * @brief  Set APB3 prescaler
  * @rmtoll CFGR0        APB3_DIV      LL_RCM_SetAPB3Prescaler
  * @param  Prescaler This parameter can be one of the following values:
  *         @arg @ref LL_RCM_APB3_DIV_1
  *         @arg @ref LL_RCM_APB3_DIV_2
  *         @arg @ref LL_RCM_APB3_DIV_4
  *         @arg @ref LL_RCM_APB3_DIV_8
  *         @arg @ref LL_RCM_APB3_DIV_16
  *         @arg @ref LL_RCM_APB3_DIV_32
  *         @arg @ref LL_RCM_APB3_DIV_64
  *         @arg @ref LL_RCM_APB3_DIV_128
  *         @arg @ref LL_RCM_APB3_DIV_256
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetAPB3Prescaler(uint32_t Prescaler)
{
  MODIFY_REG(RCM->CFGR0, RCM_CFGR0_APB3_DIV, Prescaler);
}

/**
  * @brief  Get AHB prescaler
  * @rmtoll CFGR0        AHB_DIV       LL_RCM_GetAHBPrescaler
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_SYSCLK_DIV_1
  *         @arg @ref LL_RCM_SYSCLK_DIV_2
  *         @arg @ref LL_RCM_SYSCLK_DIV_4
  *         @arg @ref LL_RCM_SYSCLK_DIV_8
  *         @arg @ref LL_RCM_SYSCLK_DIV_16
  *         @arg @ref LL_RCM_SYSCLK_DIV_32
  *         @arg @ref LL_RCM_SYSCLK_DIV_64
  *         @arg @ref LL_RCM_SYSCLK_DIV_128
  *         @arg @ref LL_RCM_SYSCLK_DIV_256
  */
__STATIC_INLINE uint32_t LL_RCM_GetAHBPrescaler(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR0, RCM_CFGR0_AHB_DIV));
}

/**
  * @brief  Get APB0 prescaler
  * @rmtoll CFGR0        APB0_DIV      LL_RCM_GetAPB0Prescaler
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_APB0_DIV_1
  *         @arg @ref LL_RCM_APB0_DIV_2
  *         @arg @ref LL_RCM_APB0_DIV_4
  *         @arg @ref LL_RCM_APB0_DIV_8
  *         @arg @ref LL_RCM_APB0_DIV_16
  *         @arg @ref LL_RCM_APB0_DIV_32
  *         @arg @ref LL_RCM_APB0_DIV_64
  *         @arg @ref LL_RCM_APB0_DIV_128
  *         @arg @ref LL_RCM_APB0_DIV_256
  */
__STATIC_INLINE uint32_t LL_RCM_GetAPB0Prescaler(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR0, RCM_CFGR0_APB0_DIV));
}

/**
  * @brief  Get APB1 prescaler
  * @rmtoll CFGR0        APB1_DIV      LL_RCM_GetAPB1Prescaler
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_APB1_DIV_1
  *         @arg @ref LL_RCM_APB1_DIV_2
  *         @arg @ref LL_RCM_APB1_DIV_4
  *         @arg @ref LL_RCM_APB1_DIV_8
  *         @arg @ref LL_RCM_APB1_DIV_16
  *         @arg @ref LL_RCM_APB1_DIV_32
  *         @arg @ref LL_RCM_APB1_DIV_64
  *         @arg @ref LL_RCM_APB1_DIV_128
  *         @arg @ref LL_RCM_APB1_DIV_256
  */
__STATIC_INLINE uint32_t LL_RCM_GetAPB1Prescaler(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR0, RCM_CFGR0_APB1_DIV));
}

/**
  * @brief  Get APB2 prescaler
  * @rmtoll CFGR0        APB2_DIV      LL_RCM_GetAPB2Prescaler
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_APB2_DIV_1
  *         @arg @ref LL_RCM_APB2_DIV_2
  *         @arg @ref LL_RCM_APB2_DIV_4
  *         @arg @ref LL_RCM_APB2_DIV_8
  *         @arg @ref LL_RCM_APB2_DIV_16
  *         @arg @ref LL_RCM_APB2_DIV_32
  *         @arg @ref LL_RCM_APB2_DIV_64
  *         @arg @ref LL_RCM_APB2_DIV_128
  *         @arg @ref LL_RCM_APB2_DIV_256
  */
__STATIC_INLINE uint32_t LL_RCM_GetAPB2Prescaler(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR0, RCM_CFGR0_APB2_DIV));
}

/**
  * @brief  Get APB3 prescaler
  * @rmtoll CFGR0        APB3_DIV      LL_RCM_GetAPB3Prescaler
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_APB3_DIV_1
  *         @arg @ref LL_RCM_APB3_DIV_2
  *         @arg @ref LL_RCM_APB3_DIV_4
  *         @arg @ref LL_RCM_APB3_DIV_8
  *         @arg @ref LL_RCM_APB3_DIV_16
  *         @arg @ref LL_RCM_APB3_DIV_32
  *         @arg @ref LL_RCM_APB3_DIV_64
  *         @arg @ref LL_RCM_APB3_DIV_128
  *         @arg @ref LL_RCM_APB3_DIV_256
  */
__STATIC_INLINE uint32_t LL_RCM_GetAPB3Prescaler(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR0, RCM_CFGR0_APB3_DIV));
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_MCO MCO
  * @{
  */

/**
  * @brief  Configure MCO1 (PA8) clock output
  * @rmtoll CFGR1        MCO1          LL_RCM_ConfigMCO1\n
  *         CFGR1        MCO1_DIV      LL_RCM_ConfigMCO1
  * @param  MCOxSource This parameter can be one of the following values:
  *         @arg @ref LL_RCM_MCO1SOURCE_RCHDIV
  *         @arg @ref LL_RCM_MCO1SOURCE_XTH
  *         @arg @ref LL_RCM_MCO1SOURCE_LSCLK
  *         @arg @ref LL_RCM_MCO1SOURCE_XTL
  *         @arg @ref LL_RCM_MCO1SOURCE_PLL0CLK
  *         @arg @ref LL_RCM_MCO1SOURCE_PLL1CLK
  *         @arg @ref LL_RCM_MCO1SOURCE_HCLK
  * @param  MCOxPrescaler This parameter can be one of the following values:
  *         @arg @ref LL_RCM_MCO1_DIV_1
  *         @arg @ref LL_RCM_MCO1_DIV_2
  *         @arg @ref LL_RCM_MCO1_DIV_4
  *         @arg @ref LL_RCM_MCO1_DIV_8
  *         @arg @ref LL_RCM_MCO1_DIV_16
  *         @arg @ref LL_RCM_MCO1_DIV_32
  *         @arg @ref LL_RCM_MCO1_DIV_64
  *         @arg @ref LL_RCM_MCO1_DIV_128
  * @retval None
  */
__STATIC_INLINE void LL_RCM_ConfigMCO1(uint32_t MCOxSource, uint32_t MCOxPrescaler)
{
  MODIFY_REG(RCM->CFGR1, RCM_CFGR1_MCO1 | RCM_CFGR1_MCO1_DIV, MCOxSource | MCOxPrescaler);
}

/**
  * @brief  Configure MCO2 (PC9) clock output
  * @rmtoll CFGR1        MCO2          LL_RCM_ConfigMCO2\n
  *         CFGR1        MCO2_DIV      LL_RCM_ConfigMCO2
  * @param  MCOxSource This parameter can be one of the following values:
  *         @arg @ref LL_RCM_MCO2SOURCE_RCHDIV
  *         @arg @ref LL_RCM_MCO2SOURCE_XTH
  *         @arg @ref LL_RCM_MCO2SOURCE_LSCLK
  *         @arg @ref LL_RCM_MCO2SOURCE_XTL
  *         @arg @ref LL_RCM_MCO2SOURCE_PLL0CLK
  *         @arg @ref LL_RCM_MCO2SOURCE_PLL1CLK
  *         @arg @ref LL_RCM_MCO2SOURCE_HCLK
  * @param  MCOxPrescaler This parameter can be one of the following values:
  *         @arg @ref LL_RCM_MCO2_DIV_1
  *         @arg @ref LL_RCM_MCO2_DIV_2
  *         @arg @ref LL_RCM_MCO2_DIV_4
  *         @arg @ref LL_RCM_MCO2_DIV_8
  *         @arg @ref LL_RCM_MCO2_DIV_16
  *         @arg @ref LL_RCM_MCO2_DIV_32
  *         @arg @ref LL_RCM_MCO2_DIV_64
  *         @arg @ref LL_RCM_MCO2_DIV_128
  * @retval None
  */
__STATIC_INLINE void LL_RCM_ConfigMCO2(uint32_t MCOxSource, uint32_t MCOxPrescaler)
{
  MODIFY_REG(RCM->CFGR1, RCM_CFGR1_MCO2 | RCM_CFGR1_MCO2_DIV, MCOxSource | MCOxPrescaler);
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_Peripheral_Clock_Source Peripheral Clock Source
  * @{
  */

/**
  * @brief  Configure I2S clock source
  * @rmtoll CFGR0        I2S_SRC       LL_RCM_SetI2SClockSource
  * @param  Source This parameter can be one of the following values:
  *         @arg @ref LL_RCM_I2S_CLKSOURCE_PLL1
  *         @arg @ref LL_RCM_I2S_CLKSOURCE_PIN
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetI2SClockSource(uint32_t Source)
{
  MODIFY_REG(RCM->CFGR0, RCM_CFGR0_I2S_SRC, Source);
}

/**
  * @brief  Get I2S clock source
  * @rmtoll CFGR0        I2S_SRC       LL_RCM_GetI2SClockSource
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_I2S_CLKSOURCE_PLL1
  *         @arg @ref LL_RCM_I2S_CLKSOURCE_PIN
  */
__STATIC_INLINE uint32_t LL_RCM_GetI2SClockSource(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR0, RCM_CFGR0_I2S_SRC));
}

/**
  * @brief  Set the I2S_MCLK prescaler (applied to the PLL1 clock)
  * @rmtoll CFGR0        I2S_DIV       LL_RCM_SetI2SPrescaler
  * @param  Prescaler This parameter can be one of the following values:
  *         @arg @ref LL_RCM_I2S_DIV_1
  *         @arg @ref LL_RCM_I2S_DIV_2
  *         @arg @ref LL_RCM_I2S_DIV_4
  *         @arg @ref LL_RCM_I2S_DIV_8
  *         @arg @ref LL_RCM_I2S_DIV_16
  *         @arg @ref LL_RCM_I2S_DIV_32
  *         @arg @ref LL_RCM_I2S_DIV_64
  *         @arg @ref LL_RCM_I2S_DIV_128
  *         @arg @ref LL_RCM_I2S_DIV_256
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetI2SPrescaler(uint32_t Prescaler)
{
  MODIFY_REG(RCM->CFGR0, RCM_CFGR0_I2S_DIV, Prescaler);
}

/**
  * @brief  Get the I2S_MCLK prescaler
  * @rmtoll CFGR0        I2S_DIV       LL_RCM_GetI2SPrescaler
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_I2S_DIV_1
  *         @arg @ref LL_RCM_I2S_DIV_2
  *         @arg @ref LL_RCM_I2S_DIV_4
  *         @arg @ref LL_RCM_I2S_DIV_8
  *         @arg @ref LL_RCM_I2S_DIV_16
  *         @arg @ref LL_RCM_I2S_DIV_32
  *         @arg @ref LL_RCM_I2S_DIV_64
  *         @arg @ref LL_RCM_I2S_DIV_128
  *         @arg @ref LL_RCM_I2S_DIV_256
  */
__STATIC_INLINE uint32_t LL_RCM_GetI2SPrescaler(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR0, RCM_CFGR0_I2S_DIV));
}

/**
  * @brief  Configure the kernel clock source of the TIM2/3/4/5/12/13/14 group
  * @note   TIM6/7 always use PCLK1. When the PLL0 output clock is selected
  *         the manual expects HCLK = SYSPLL / 2. Measured with HCLK = SYSPLL
  *         = 288 MHz and APB1 / 2: TIM3 counted at 288 MHz, TIM6 / TIM7 at
  *         144 MHz (PCLK1).
  * @rmtoll CFGR1        TIM_CLK_SEL1  LL_RCM_SetAPB1TIMClockSource
  * @param  Source This parameter can be one of the following values:
  *         @arg @ref LL_RCM_APB1TIM_CLKSOURCE_PCLK1
  *         @arg @ref LL_RCM_APB1TIM_CLKSOURCE_PLL0OUT
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetAPB1TIMClockSource(uint32_t Source)
{
  MODIFY_REG(RCM->CFGR1, RCM_CFGR1_TIM_CLK_SEL1, Source);
}

/**
  * @brief  Get the kernel clock source of the TIM2/3/4/5/12/13/14 group
  * @rmtoll CFGR1        TIM_CLK_SEL1  LL_RCM_GetAPB1TIMClockSource
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_APB1TIM_CLKSOURCE_PCLK1
  *         @arg @ref LL_RCM_APB1TIM_CLKSOURCE_PLL0OUT
  */
__STATIC_INLINE uint32_t LL_RCM_GetAPB1TIMClockSource(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR1, RCM_CFGR1_TIM_CLK_SEL1));
}

/**
  * @brief  Configure the kernel clock source of the TIM1/8/9/10/11 group
  * @note   When the PLL0 output clock is selected the manual expects
  *         HCLK = SYSPLL / 2. Measured with HCLK = SYSPLL = 288 MHz and
  *         APB2 / 2: TIM1 counted at 288 MHz.
  * @rmtoll CFGR1        TIM_CLK_SEL2  LL_RCM_SetAPB2TIMClockSource
  * @param  Source This parameter can be one of the following values:
  *         @arg @ref LL_RCM_APB2TIM_CLKSOURCE_PCLK2
  *         @arg @ref LL_RCM_APB2TIM_CLKSOURCE_PLL0OUT
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetAPB2TIMClockSource(uint32_t Source)
{
  MODIFY_REG(RCM->CFGR1, RCM_CFGR1_TIM_CLK_SEL2, Source);
}

/**
  * @brief  Get the kernel clock source of the TIM1/8/9/10/11 group
  * @rmtoll CFGR1        TIM_CLK_SEL2  LL_RCM_GetAPB2TIMClockSource
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_APB2TIM_CLKSOURCE_PCLK2
  *         @arg @ref LL_RCM_APB2TIM_CLKSOURCE_PLL0OUT
  */
__STATIC_INLINE uint32_t LL_RCM_GetAPB2TIMClockSource(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR1, RCM_CFGR1_TIM_CLK_SEL2));
}

/**
  * @brief  Configure the USART7 slow clock source
  * @rmtoll CFGR1        USART7_CLK_SEL LL_RCM_SetUSART7SlowClockSource
  * @param  Source This parameter can be one of the following values:
  *         @arg @ref LL_RCM_USART7_SLOWCLKSOURCE_LSCLK
  *         @arg @ref LL_RCM_USART7_SLOWCLKSOURCE_PCLK0
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetUSART7SlowClockSource(uint32_t Source)
{
  MODIFY_REG(RCM->CFGR1, RCM_CFGR1_USART7_CLK_SEL, Source);
}

/**
  * @brief  Get the USART7 slow clock source
  * @rmtoll CFGR1        USART7_CLK_SEL LL_RCM_GetUSART7SlowClockSource
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_USART7_SLOWCLKSOURCE_LSCLK
  *         @arg @ref LL_RCM_USART7_SLOWCLKSOURCE_PCLK0
  */
__STATIC_INLINE uint32_t LL_RCM_GetUSART7SlowClockSource(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR1, RCM_CFGR1_USART7_CLK_SEL));
}

/**
  * @brief  Configure the USART8 slow clock source
  * @rmtoll CFGR1        USART8_CLK_SEL LL_RCM_SetUSART8SlowClockSource
  * @param  Source This parameter can be one of the following values:
  *         @arg @ref LL_RCM_USART8_SLOWCLKSOURCE_LSCLK
  *         @arg @ref LL_RCM_USART8_SLOWCLKSOURCE_PCLK2
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetUSART8SlowClockSource(uint32_t Source)
{
  MODIFY_REG(RCM->CFGR1, RCM_CFGR1_USART8_CLK_SEL, Source);
}

/**
  * @brief  Get the USART8 slow clock source
  * @rmtoll CFGR1        USART8_CLK_SEL LL_RCM_GetUSART8SlowClockSource
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_USART8_SLOWCLKSOURCE_LSCLK
  *         @arg @ref LL_RCM_USART8_SLOWCLKSOURCE_PCLK2
  */
__STATIC_INLINE uint32_t LL_RCM_GetUSART8SlowClockSource(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR1, RCM_CFGR1_USART8_CLK_SEL));
}

/**
  * @brief  Set the USART7 slow clock prescaler (based on PCLK0)
  * @rmtoll CFGR1        USART7_DIV    LL_RCM_SetUSART7Prescaler
  * @param  Prescaler This parameter can be one of the following values:
  *         @arg @ref LL_RCM_USART7_DIV_2
  *         @arg @ref LL_RCM_USART7_DIV_3
  *         @arg @ref LL_RCM_USART7_DIV_4
  *         @arg @ref LL_RCM_USART7_DIV_5
  *         @arg @ref LL_RCM_USART7_DIV_6
  *         @arg @ref LL_RCM_USART7_DIV_7
  *         @arg @ref LL_RCM_USART7_DIV_8
  *         @arg @ref LL_RCM_USART7_DIV_9
  *         @arg @ref LL_RCM_USART7_DIV_10
  *         @arg @ref LL_RCM_USART7_DIV_11
  *         @arg @ref LL_RCM_USART7_DIV_12
  *         @arg @ref LL_RCM_USART7_DIV_13
  *         @arg @ref LL_RCM_USART7_DIV_14
  *         @arg @ref LL_RCM_USART7_DIV_15
  *         @arg @ref LL_RCM_USART7_DIV_16
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetUSART7Prescaler(uint32_t Prescaler)
{
  MODIFY_REG(RCM->CFGR1, RCM_CFGR1_USART7_DIV, Prescaler);
}

/**
  * @brief  Get the USART7 slow clock prescaler
  * @rmtoll CFGR1        USART7_DIV    LL_RCM_GetUSART7Prescaler
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_USART7_DIV_2
  *         @arg @ref LL_RCM_USART7_DIV_3
  *         @arg @ref LL_RCM_USART7_DIV_4
  *         @arg @ref LL_RCM_USART7_DIV_5
  *         @arg @ref LL_RCM_USART7_DIV_6
  *         @arg @ref LL_RCM_USART7_DIV_7
  *         @arg @ref LL_RCM_USART7_DIV_8
  *         @arg @ref LL_RCM_USART7_DIV_9
  *         @arg @ref LL_RCM_USART7_DIV_10
  *         @arg @ref LL_RCM_USART7_DIV_11
  *         @arg @ref LL_RCM_USART7_DIV_12
  *         @arg @ref LL_RCM_USART7_DIV_13
  *         @arg @ref LL_RCM_USART7_DIV_14
  *         @arg @ref LL_RCM_USART7_DIV_15
  *         @arg @ref LL_RCM_USART7_DIV_16
  */
__STATIC_INLINE uint32_t LL_RCM_GetUSART7Prescaler(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR1, RCM_CFGR1_USART7_DIV));
}

/**
  * @brief  Set the USART8 slow clock prescaler (based on PCLK2)
  * @rmtoll CFGR1        USART8_DIV    LL_RCM_SetUSART8Prescaler
  * @param  Prescaler This parameter can be one of the following values:
  *         @arg @ref LL_RCM_USART8_DIV_2
  *         @arg @ref LL_RCM_USART8_DIV_3
  *         @arg @ref LL_RCM_USART8_DIV_4
  *         @arg @ref LL_RCM_USART8_DIV_5
  *         @arg @ref LL_RCM_USART8_DIV_6
  *         @arg @ref LL_RCM_USART8_DIV_7
  *         @arg @ref LL_RCM_USART8_DIV_8
  *         @arg @ref LL_RCM_USART8_DIV_9
  *         @arg @ref LL_RCM_USART8_DIV_10
  *         @arg @ref LL_RCM_USART8_DIV_11
  *         @arg @ref LL_RCM_USART8_DIV_12
  *         @arg @ref LL_RCM_USART8_DIV_13
  *         @arg @ref LL_RCM_USART8_DIV_14
  *         @arg @ref LL_RCM_USART8_DIV_15
  *         @arg @ref LL_RCM_USART8_DIV_16
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetUSART8Prescaler(uint32_t Prescaler)
{
  MODIFY_REG(RCM->CFGR1, RCM_CFGR1_USART8_DIV, Prescaler);
}

/**
  * @brief  Get the USART8 slow clock prescaler
  * @rmtoll CFGR1        USART8_DIV    LL_RCM_GetUSART8Prescaler
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_USART8_DIV_2
  *         @arg @ref LL_RCM_USART8_DIV_3
  *         @arg @ref LL_RCM_USART8_DIV_4
  *         @arg @ref LL_RCM_USART8_DIV_5
  *         @arg @ref LL_RCM_USART8_DIV_6
  *         @arg @ref LL_RCM_USART8_DIV_7
  *         @arg @ref LL_RCM_USART8_DIV_8
  *         @arg @ref LL_RCM_USART8_DIV_9
  *         @arg @ref LL_RCM_USART8_DIV_10
  *         @arg @ref LL_RCM_USART8_DIV_11
  *         @arg @ref LL_RCM_USART8_DIV_12
  *         @arg @ref LL_RCM_USART8_DIV_13
  *         @arg @ref LL_RCM_USART8_DIV_14
  *         @arg @ref LL_RCM_USART8_DIV_15
  *         @arg @ref LL_RCM_USART8_DIV_16
  */
__STATIC_INLINE uint32_t LL_RCM_GetUSART8Prescaler(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR1, RCM_CFGR1_USART8_DIV));
}

/**
  * @brief  Set the USB / SDIO 48 MHz clock prescaler (applied to the PLL0 output clock)
  * @note   USB needs exactly 48 MHz, and the manual says the divider must
  *         be chosen to produce it - the reset value does not, so it always has
  *         to be set. The divider runs from the PLL0 output clock (after
  *         PLL0_DP), not from the VCO: with fPLL0 = 288 MHz the value is /6.
  * @rmtoll CFGR1        USB_SDIO_DIV  LL_RCM_SetUSBSDIOPrescaler
  * @param  Prescaler This parameter can be one of the following values:
  *         @arg @ref LL_RCM_USB_SDIO_DIV_1
  *         @arg @ref LL_RCM_USB_SDIO_DIV_2
  *         @arg @ref LL_RCM_USB_SDIO_DIV_3
  *         @arg @ref LL_RCM_USB_SDIO_DIV_4
  *         @arg @ref LL_RCM_USB_SDIO_DIV_5
  *         @arg @ref LL_RCM_USB_SDIO_DIV_6
  *         @arg @ref LL_RCM_USB_SDIO_DIV_7
  *         @arg @ref LL_RCM_USB_SDIO_DIV_8
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SetUSBSDIOPrescaler(uint32_t Prescaler)
{
  MODIFY_REG(RCM->CFGR1, RCM_CFGR1_USB_SDIO_DIV, Prescaler);
}

/**
  * @brief  Get the USB / SDIO 48 MHz clock prescaler
  * @rmtoll CFGR1        USB_SDIO_DIV  LL_RCM_GetUSBSDIOPrescaler
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_USB_SDIO_DIV_1
  *         @arg @ref LL_RCM_USB_SDIO_DIV_2
  *         @arg @ref LL_RCM_USB_SDIO_DIV_3
  *         @arg @ref LL_RCM_USB_SDIO_DIV_4
  *         @arg @ref LL_RCM_USB_SDIO_DIV_5
  *         @arg @ref LL_RCM_USB_SDIO_DIV_6
  *         @arg @ref LL_RCM_USB_SDIO_DIV_7
  *         @arg @ref LL_RCM_USB_SDIO_DIV_8
  */
__STATIC_INLINE uint32_t LL_RCM_GetUSBSDIOPrescaler(void)
{
  return (uint32_t)(READ_BIT(RCM->CFGR1, RCM_CFGR1_USB_SDIO_DIV));
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_PLL0 PLL0 (system PLL)
  * @{
  */

/**
  * @brief  Enable PLL0
  * @note   Configure the dividers and call LL_RCM_PLL0_ApplyConfig() first;
  *         wait for LL_RCM_PLL0_IsReady() (or use the PLL lock gate) before
  *         using the output.
  * @rmtoll CR0          PLL0EN        LL_RCM_PLL0_Enable
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_Enable(void)
{
  SET_BIT(RCM->CR0, RCM_CR0_PLL0EN);
}

/**
  * @brief  Disable PLL0
  * @note   Not allowed while PLL0 is the system clock source; switch to RCH or XTH first.
  * @rmtoll CR0          PLL0EN        LL_RCM_PLL0_Disable
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_Disable(void)
{
  CLEAR_BIT(RCM->CR0, RCM_CR0_PLL0EN);
}

/**
  * @brief  Check if PLL0 is enabled
  * @rmtoll CR0          PLL0EN        LL_RCM_PLL0_IsEnabled
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL0_IsEnabled(void)
{
  return ((READ_BIT(RCM->CR0, RCM_CR0_PLL0EN) == RCM_CR0_PLL0EN) ? 1UL : 0UL);
}

/**
  * @brief  Check if PLL0 is locked (stable)
  * @rmtoll CR0          PLL0STB       LL_RCM_PLL0_IsReady
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL0_IsReady(void)
{
  return ((READ_BIT(RCM->CR0, RCM_CR0_PLL0STB) == RCM_CR0_PLL0STB) ? 1UL : 0UL);
}

/**
  * @brief  Configure the PLL0 dividers used for the system clock (SYSCLK, USB / SDIO and timer kernel clocks)
  * @note   fPLL0 = fREF * DN / (DM * DP); fREF * DN / DM (the VCO clock) must stay
  *         within 300..600 MHz. The reference clock (RCH_DIV
  *         output or XTH) is shared by both PLLs, see LL_RCM_PLL_SetMainSource().
  *         The new values take effect after LL_RCM_PLL0_ApplyConfig().
  * @rmtoll PLL0CFGR0     PLL0_DM       LL_RCM_PLL0_ConfigDomain_SYS\n
  *         PLL0CFGR0     PLL0_DN       LL_RCM_PLL0_ConfigDomain_SYS\n
  *         PLL0CFGR0     PLL0_DP       LL_RCM_PLL0_ConfigDomain_SYS
  * @param  PLLDM Reference divider, raw value between 1 and 63
  * @param  PLLDN Feedback divider, raw value between 16 and 1023
  * @param  PLLDP Post divider, raw value between 1 and 7
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_ConfigDomain_SYS(uint32_t PLLDM, uint32_t PLLDN, uint32_t PLLDP)
{
  MODIFY_REG(RCM->PLL0CFGR0, RCM_PLL0CFGR0_PLL0_DM | RCM_PLL0CFGR0_PLL0_DN | RCM_PLL0CFGR0_PLL0_DP,
             (PLLDM << RCM_PLL0CFGR0_PLL0_DM_Pos) | (PLLDN << RCM_PLL0CFGR0_PLL0_DN_Pos) | (PLLDP << RCM_PLL0CFGR0_PLL0_DP_Pos));
}

/**
  * @brief  Get the PLL0 reference divider DM
  * @rmtoll PLL0CFGR0     PLL0_DM       LL_RCM_PLL0_GetDM
  * @retval Raw divider value between 0 and 63 (0 is not a valid configuration)
  */
__STATIC_INLINE uint32_t LL_RCM_PLL0_GetDM(void)
{
  return (uint32_t)(READ_BIT(RCM->PLL0CFGR0, RCM_PLL0CFGR0_PLL0_DM) >> RCM_PLL0CFGR0_PLL0_DM_Pos);
}

/**
  * @brief  Get the PLL0 feedback divider DN
  * @rmtoll PLL0CFGR0     PLL0_DN       LL_RCM_PLL0_GetDN
  * @retval Raw divider value between 0 and 1023
  */
__STATIC_INLINE uint32_t LL_RCM_PLL0_GetDN(void)
{
  return (uint32_t)(READ_BIT(RCM->PLL0CFGR0, RCM_PLL0CFGR0_PLL0_DN) >> RCM_PLL0CFGR0_PLL0_DN_Pos);
}

/**
  * @brief  Get the PLL0 post divider DP
  * @rmtoll PLL0CFGR0     PLL0_DP       LL_RCM_PLL0_GetDP
  * @retval Raw divider value between 0 and 7 (0 is not a valid configuration)
  */
__STATIC_INLINE uint32_t LL_RCM_PLL0_GetDP(void)
{
  return (uint32_t)(READ_BIT(RCM->PLL0CFGR0, RCM_PLL0CFGR0_PLL0_DP) >> RCM_PLL0CFGR0_PLL0_DP_Pos);
}

/**
  * @brief  Signal that the PLL0 configuration has changed (load the new parameters)
  * @note   Set this bit after changing any PLL parameter, then
  *         wait for the PLL lock time before switching a clock onto the PLL.
  * @rmtoll PLL0CFGR0     PLL0_CFGEN    LL_RCM_PLL0_ApplyConfig
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_ApplyConfig(void)
{
  SET_BIT(RCM->PLL0CFGR0, RCM_PLL0CFGR0_PLL0_CFGEN);
}

/**
  * @brief  Clear the PLL0 configuration-changed bit
  * @rmtoll PLL0CFGR0     PLL0_CFGEN    LL_RCM_PLL0_ClearConfigFlag
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_ClearConfigFlag(void)
{
  CLEAR_BIT(RCM->PLL0CFGR0, RCM_PLL0CFGR0_PLL0_CFGEN);
}

/**
  * @brief  Check if the PLL0 configuration-changed bit is set
  * @rmtoll PLL0CFGR0     PLL0_CFGEN    LL_RCM_PLL0_IsConfigPending
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL0_IsConfigPending(void)
{
  return ((READ_BIT(RCM->PLL0CFGR0, RCM_PLL0CFGR0_PLL0_CFGEN) == RCM_PLL0CFGR0_PLL0_CFGEN) ? 1UL : 0UL);
}

/**
  * @brief  Enable PLL0 bypass (output = reference clock, VCO bypassed)
  * @rmtoll PLL0CFGR0     PLL0_BYP      LL_RCM_PLL0_EnableBypass
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_EnableBypass(void)
{
  SET_BIT(RCM->PLL0CFGR0, RCM_PLL0CFGR0_PLL0_BYP);
}

/**
  * @brief  Disable PLL0 bypass (output = VCO / DP)
  * @rmtoll PLL0CFGR0     PLL0_BYP      LL_RCM_PLL0_DisableBypass
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_DisableBypass(void)
{
  CLEAR_BIT(RCM->PLL0CFGR0, RCM_PLL0CFGR0_PLL0_BYP);
}

/**
  * @brief  Check if PLL0 bypass is enabled
  * @rmtoll PLL0CFGR0     PLL0_BYP      LL_RCM_PLL0_IsEnabledBypass
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL0_IsEnabledBypass(void)
{
  return ((READ_BIT(RCM->PLL0CFGR0, RCM_PLL0CFGR0_PLL0_BYP) == RCM_PLL0CFGR0_PLL0_BYP) ? 1UL : 0UL);
}

/**
  * @brief  Set the PLL0 operating mode
  * @note   In fractional and spread spectrum modes the fractional logic reset
  *         (COUNT[1]) must be released, see LL_RCM_PLL0_ReleaseFracReset().
  * @rmtoll PLL0CFGR2     MODE          LL_RCM_PLL0_SetMode
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_RCM_PLL_MODE_INTEGER
  *         @arg @ref LL_RCM_PLL_MODE_FRACTIONAL
  *         @arg @ref LL_RCM_PLL_MODE_SPREADSPECTRUM
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_SetMode(uint32_t Mode)
{
  MODIFY_REG(RCM->PLL0CFGR2, RCM_PLL0CFGR2_MODE, Mode);
}

/**
  * @brief  Get the PLL0 operating mode
  * @rmtoll PLL0CFGR2     MODE          LL_RCM_PLL0_GetMode
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_PLL_MODE_INTEGER
  *         @arg @ref LL_RCM_PLL_MODE_FRACTIONAL
  *         @arg @ref LL_RCM_PLL_MODE_SPREADSPECTRUM
  */
__STATIC_INLINE uint32_t LL_RCM_PLL0_GetMode(void)
{
  return (uint32_t)(READ_BIT(RCM->PLL0CFGR2, RCM_PLL0CFGR2_MODE));
}

/**
  * @brief  Set the PLL0 fractional divider FRAC (fVCO = fREF * (DN + FRAC / 2^24) / DM)
  * @rmtoll PLL0CFGR2     FRAC          LL_RCM_PLL0_SetFRAC
  * @param  Frac Value between 0 and 0xFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_SetFRAC(uint32_t Frac)
{
  MODIFY_REG(RCM->PLL0CFGR2, RCM_PLL0CFGR2_FRAC, Frac << RCM_PLL0CFGR2_FRAC_Pos);
}

/**
  * @brief  Get the PLL0 fractional divider FRAC
  * @rmtoll PLL0CFGR2     FRAC          LL_RCM_PLL0_GetFRAC
  * @retval Value between 0 and 0xFFFFFF
  */
__STATIC_INLINE uint32_t LL_RCM_PLL0_GetFRAC(void)
{
  return (uint32_t)(READ_BIT(RCM->PLL0CFGR2, RCM_PLL0CFGR2_FRAC) >> RCM_PLL0CFGR2_FRAC_Pos);
}

/**
  * @brief  Configure the PLL0 spread spectrum parameters
  * @note   Activate with LL_RCM_PLL0_SetMode(LL_RCM_PLL_MODE_SPREADSPECTRUM).
  *         The manual gives no formula for SSRATE and SLOPE.
  * @rmtoll PLL0CFGR1     SSC_MODE      LL_RCM_PLL0_ConfigSpreadSpectrum\n
  *         PLL0CFGR1     SLOPE         LL_RCM_PLL0_ConfigSpreadSpectrum\n
  *         PLL0CFGR0     SSRATE        LL_RCM_PLL0_ConfigSpreadSpectrum
  * @param  SSCMode This parameter can be one of the following values:
  *         @arg @ref LL_RCM_PLL_SSC_MODE_DOWN
  *         @arg @ref LL_RCM_PLL_SSC_MODE_CENTER
  *         @arg @ref LL_RCM_PLL_SSC_MODE_UP
  * @param  Rate Spread rate SSRATE, value between 0 and 0x7FF
  * @param  Slope Spread slope SLOPE, value between 0 and 0xFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_ConfigSpreadSpectrum(uint32_t SSCMode, uint32_t Rate, uint32_t Slope)
{
  MODIFY_REG(RCM->PLL0CFGR1, RCM_PLL0CFGR1_SSC_MODE | RCM_PLL0CFGR1_SLOPE, SSCMode | (Slope << RCM_PLL0CFGR1_SLOPE_Pos));
  MODIFY_REG(RCM->PLL0CFGR0, RCM_PLL0CFGR0_SSRATE, Rate << RCM_PLL0CFGR0_SSRATE_Pos);
}

/**
  * @brief  Enable the PLL0 dither function (COUNT[0])
  * @rmtoll PLL0CFGR2     COUNT         LL_RCM_PLL0_EnableDither
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_EnableDither(void)
{
  SET_BIT(RCM->PLL0CFGR2, RCM_PLL0CFGR2_COUNT_0);
}

/**
  * @brief  Disable the PLL0 dither function (COUNT[0])
  * @rmtoll PLL0CFGR2     COUNT         LL_RCM_PLL0_DisableDither
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_DisableDither(void)
{
  CLEAR_BIT(RCM->PLL0CFGR2, RCM_PLL0CFGR2_COUNT_0);
}

/**
  * @brief  Check if the PLL0 dither function is enabled
  * @rmtoll PLL0CFGR2     COUNT         LL_RCM_PLL0_IsEnabledDither
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL0_IsEnabledDither(void)
{
  return ((READ_BIT(RCM->PLL0CFGR2, RCM_PLL0CFGR2_COUNT_0) == RCM_PLL0CFGR2_COUNT_0) ? 1UL : 0UL);
}

/**
  * @brief  Hold the PLL0 fractional logic in reset (COUNT[1] = 1, reset value)
  * @rmtoll PLL0CFGR2     COUNT         LL_RCM_PLL0_HoldFracReset
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_HoldFracReset(void)
{
  SET_BIT(RCM->PLL0CFGR2, RCM_PLL0CFGR2_COUNT_1);
}

/**
  * @brief  Release the PLL0 fractional logic reset (COUNT[1] = 0)
  * @note   Required in fractional and spread spectrum modes.
  * @rmtoll PLL0CFGR2     COUNT         LL_RCM_PLL0_ReleaseFracReset
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL0_ReleaseFracReset(void)
{
  CLEAR_BIT(RCM->PLL0CFGR2, RCM_PLL0CFGR2_COUNT_1);
}

/**
  * @brief  Check if the PLL0 fractional logic is held in reset
  * @rmtoll PLL0CFGR2     COUNT         LL_RCM_PLL0_IsHeldFracReset
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL0_IsHeldFracReset(void)
{
  return ((READ_BIT(RCM->PLL0CFGR2, RCM_PLL0CFGR2_COUNT_1) == RCM_PLL0CFGR2_COUNT_1) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_PLL1 PLL1 (audio PLL)
  * @{
  */

/**
  * @brief  Enable PLL1
  * @note   Configure the dividers and call LL_RCM_PLL1_ApplyConfig() first;
  *         wait for LL_RCM_PLL1_IsReady() (or use the PLL lock gate) before
  *         using the output.
  * @rmtoll CR0          PLL1EN        LL_RCM_PLL1_Enable
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_Enable(void)
{
  SET_BIT(RCM->CR0, RCM_CR0_PLL1EN);
}

/**
  * @brief  Disable PLL1
  * @note   Not allowed while the I2S peripherals use PLL1 as clock source.
  * @rmtoll CR0          PLL1EN        LL_RCM_PLL1_Disable
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_Disable(void)
{
  CLEAR_BIT(RCM->CR0, RCM_CR0_PLL1EN);
}

/**
  * @brief  Check if PLL1 is enabled
  * @rmtoll CR0          PLL1EN        LL_RCM_PLL1_IsEnabled
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL1_IsEnabled(void)
{
  return ((READ_BIT(RCM->CR0, RCM_CR0_PLL1EN) == RCM_CR0_PLL1EN) ? 1UL : 0UL);
}

/**
  * @brief  Check if PLL1 is locked (stable)
  * @rmtoll CR0          PLL1STB       LL_RCM_PLL1_IsReady
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL1_IsReady(void)
{
  return ((READ_BIT(RCM->CR0, RCM_CR0_PLL1STB) == RCM_CR0_PLL1STB) ? 1UL : 0UL);
}

/**
  * @brief  Configure the PLL1 dividers used for the I2S clock (I2S_MCLK through I2S_DIV)
  * @note   fPLL1 = fREF * DN / (DM * DP); fREF * DN / DM (the VCO clock) must stay
  *         within 300..600 MHz. The reference clock (RCH_DIV
  *         output or XTH) is shared by both PLLs, see LL_RCM_PLL_SetMainSource().
  *         The new values take effect after LL_RCM_PLL1_ApplyConfig().
  * @rmtoll PLL1CFGR0     PLL1_DM       LL_RCM_PLL1_ConfigDomain_I2S\n
  *         PLL1CFGR0     PLL1_DN       LL_RCM_PLL1_ConfigDomain_I2S\n
  *         PLL1CFGR0     PLL1_DP       LL_RCM_PLL1_ConfigDomain_I2S
  * @param  PLLDM Reference divider, raw value between 1 and 63
  * @param  PLLDN Feedback divider, raw value between 16 and 1023
  * @param  PLLDP Post divider, raw value between 1 and 7
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_ConfigDomain_I2S(uint32_t PLLDM, uint32_t PLLDN, uint32_t PLLDP)
{
  MODIFY_REG(RCM->PLL1CFGR0, RCM_PLL1CFGR0_PLL1_DM | RCM_PLL1CFGR0_PLL1_DN | RCM_PLL1CFGR0_PLL1_DP,
             (PLLDM << RCM_PLL1CFGR0_PLL1_DM_Pos) | (PLLDN << RCM_PLL1CFGR0_PLL1_DN_Pos) | (PLLDP << RCM_PLL1CFGR0_PLL1_DP_Pos));
}

/**
  * @brief  Get the PLL1 reference divider DM
  * @rmtoll PLL1CFGR0     PLL1_DM       LL_RCM_PLL1_GetDM
  * @retval Raw divider value between 0 and 63 (0 is not a valid configuration)
  */
__STATIC_INLINE uint32_t LL_RCM_PLL1_GetDM(void)
{
  return (uint32_t)(READ_BIT(RCM->PLL1CFGR0, RCM_PLL1CFGR0_PLL1_DM) >> RCM_PLL1CFGR0_PLL1_DM_Pos);
}

/**
  * @brief  Get the PLL1 feedback divider DN
  * @rmtoll PLL1CFGR0     PLL1_DN       LL_RCM_PLL1_GetDN
  * @retval Raw divider value between 0 and 1023
  */
__STATIC_INLINE uint32_t LL_RCM_PLL1_GetDN(void)
{
  return (uint32_t)(READ_BIT(RCM->PLL1CFGR0, RCM_PLL1CFGR0_PLL1_DN) >> RCM_PLL1CFGR0_PLL1_DN_Pos);
}

/**
  * @brief  Get the PLL1 post divider DP
  * @rmtoll PLL1CFGR0     PLL1_DP       LL_RCM_PLL1_GetDP
  * @retval Raw divider value between 0 and 7 (0 is not a valid configuration)
  */
__STATIC_INLINE uint32_t LL_RCM_PLL1_GetDP(void)
{
  return (uint32_t)(READ_BIT(RCM->PLL1CFGR0, RCM_PLL1CFGR0_PLL1_DP) >> RCM_PLL1CFGR0_PLL1_DP_Pos);
}

/**
  * @brief  Signal that the PLL1 configuration has changed (load the new parameters)
  * @note   Set this bit after changing any PLL parameter, then
  *         wait for the PLL lock time before switching a clock onto the PLL.
  * @rmtoll PLL1CFGR0     PLL1_CFGEN    LL_RCM_PLL1_ApplyConfig
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_ApplyConfig(void)
{
  SET_BIT(RCM->PLL1CFGR0, RCM_PLL1CFGR0_PLL1_CFGEN);
}

/**
  * @brief  Clear the PLL1 configuration-changed bit
  * @rmtoll PLL1CFGR0     PLL1_CFGEN    LL_RCM_PLL1_ClearConfigFlag
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_ClearConfigFlag(void)
{
  CLEAR_BIT(RCM->PLL1CFGR0, RCM_PLL1CFGR0_PLL1_CFGEN);
}

/**
  * @brief  Check if the PLL1 configuration-changed bit is set
  * @rmtoll PLL1CFGR0     PLL1_CFGEN    LL_RCM_PLL1_IsConfigPending
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL1_IsConfigPending(void)
{
  return ((READ_BIT(RCM->PLL1CFGR0, RCM_PLL1CFGR0_PLL1_CFGEN) == RCM_PLL1CFGR0_PLL1_CFGEN) ? 1UL : 0UL);
}

/**
  * @brief  Enable PLL1 bypass (output = reference clock, VCO bypassed)
  * @rmtoll PLL1CFGR0     PLL1_BYP      LL_RCM_PLL1_EnableBypass
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_EnableBypass(void)
{
  SET_BIT(RCM->PLL1CFGR0, RCM_PLL1CFGR0_PLL1_BYP);
}

/**
  * @brief  Disable PLL1 bypass (output = VCO / DP)
  * @rmtoll PLL1CFGR0     PLL1_BYP      LL_RCM_PLL1_DisableBypass
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_DisableBypass(void)
{
  CLEAR_BIT(RCM->PLL1CFGR0, RCM_PLL1CFGR0_PLL1_BYP);
}

/**
  * @brief  Check if PLL1 bypass is enabled
  * @rmtoll PLL1CFGR0     PLL1_BYP      LL_RCM_PLL1_IsEnabledBypass
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL1_IsEnabledBypass(void)
{
  return ((READ_BIT(RCM->PLL1CFGR0, RCM_PLL1CFGR0_PLL1_BYP) == RCM_PLL1CFGR0_PLL1_BYP) ? 1UL : 0UL);
}

/**
  * @brief  Set the PLL1 operating mode
  * @note   In fractional and spread spectrum modes the fractional logic reset
  *         (COUNT[1]) must be released, see LL_RCM_PLL1_ReleaseFracReset().
  * @rmtoll PLL1CFGR2     MODE          LL_RCM_PLL1_SetMode
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_RCM_PLL_MODE_INTEGER
  *         @arg @ref LL_RCM_PLL_MODE_FRACTIONAL
  *         @arg @ref LL_RCM_PLL_MODE_SPREADSPECTRUM
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_SetMode(uint32_t Mode)
{
  MODIFY_REG(RCM->PLL1CFGR2, RCM_PLL1CFGR2_MODE, Mode);
}

/**
  * @brief  Get the PLL1 operating mode
  * @rmtoll PLL1CFGR2     MODE          LL_RCM_PLL1_GetMode
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_PLL_MODE_INTEGER
  *         @arg @ref LL_RCM_PLL_MODE_FRACTIONAL
  *         @arg @ref LL_RCM_PLL_MODE_SPREADSPECTRUM
  */
__STATIC_INLINE uint32_t LL_RCM_PLL1_GetMode(void)
{
  return (uint32_t)(READ_BIT(RCM->PLL1CFGR2, RCM_PLL1CFGR2_MODE));
}

/**
  * @brief  Set the PLL1 fractional divider FRAC (fVCO = fREF * (DN + FRAC / 2^24) / DM)
  * @rmtoll PLL1CFGR2     FRAC          LL_RCM_PLL1_SetFRAC
  * @param  Frac Value between 0 and 0xFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_SetFRAC(uint32_t Frac)
{
  MODIFY_REG(RCM->PLL1CFGR2, RCM_PLL1CFGR2_FRAC, Frac << RCM_PLL1CFGR2_FRAC_Pos);
}

/**
  * @brief  Get the PLL1 fractional divider FRAC
  * @rmtoll PLL1CFGR2     FRAC          LL_RCM_PLL1_GetFRAC
  * @retval Value between 0 and 0xFFFFFF
  */
__STATIC_INLINE uint32_t LL_RCM_PLL1_GetFRAC(void)
{
  return (uint32_t)(READ_BIT(RCM->PLL1CFGR2, RCM_PLL1CFGR2_FRAC) >> RCM_PLL1CFGR2_FRAC_Pos);
}

/**
  * @brief  Configure the PLL1 spread spectrum parameters
  * @note   Activate with LL_RCM_PLL1_SetMode(LL_RCM_PLL_MODE_SPREADSPECTRUM).
  *         The manual gives no formula for SSRATE and SLOPE.
  * @rmtoll PLL1CFGR1     SSC_MODE      LL_RCM_PLL1_ConfigSpreadSpectrum\n
  *         PLL1CFGR1     SLOPE         LL_RCM_PLL1_ConfigSpreadSpectrum\n
  *         PLL1CFGR0     SSRATE        LL_RCM_PLL1_ConfigSpreadSpectrum
  * @param  SSCMode This parameter can be one of the following values:
  *         @arg @ref LL_RCM_PLL_SSC_MODE_DOWN
  *         @arg @ref LL_RCM_PLL_SSC_MODE_CENTER
  *         @arg @ref LL_RCM_PLL_SSC_MODE_UP
  * @param  Rate Spread rate SSRATE, value between 0 and 0x7FF
  * @param  Slope Spread slope SLOPE, value between 0 and 0xFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_ConfigSpreadSpectrum(uint32_t SSCMode, uint32_t Rate, uint32_t Slope)
{
  MODIFY_REG(RCM->PLL1CFGR1, RCM_PLL1CFGR1_SSC_MODE | RCM_PLL1CFGR1_SLOPE, SSCMode | (Slope << RCM_PLL1CFGR1_SLOPE_Pos));
  MODIFY_REG(RCM->PLL1CFGR0, RCM_PLL1CFGR0_SSRATE, Rate << RCM_PLL1CFGR0_SSRATE_Pos);
}

/**
  * @brief  Enable the PLL1 dither function (COUNT[0])
  * @rmtoll PLL1CFGR2     COUNT         LL_RCM_PLL1_EnableDither
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_EnableDither(void)
{
  SET_BIT(RCM->PLL1CFGR2, RCM_PLL1CFGR2_COUNT_0);
}

/**
  * @brief  Disable the PLL1 dither function (COUNT[0])
  * @rmtoll PLL1CFGR2     COUNT         LL_RCM_PLL1_DisableDither
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_DisableDither(void)
{
  CLEAR_BIT(RCM->PLL1CFGR2, RCM_PLL1CFGR2_COUNT_0);
}

/**
  * @brief  Check if the PLL1 dither function is enabled
  * @rmtoll PLL1CFGR2     COUNT         LL_RCM_PLL1_IsEnabledDither
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL1_IsEnabledDither(void)
{
  return ((READ_BIT(RCM->PLL1CFGR2, RCM_PLL1CFGR2_COUNT_0) == RCM_PLL1CFGR2_COUNT_0) ? 1UL : 0UL);
}

/**
  * @brief  Hold the PLL1 fractional logic in reset (COUNT[1] = 1, reset value)
  * @rmtoll PLL1CFGR2     COUNT         LL_RCM_PLL1_HoldFracReset
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_HoldFracReset(void)
{
  SET_BIT(RCM->PLL1CFGR2, RCM_PLL1CFGR2_COUNT_1);
}

/**
  * @brief  Release the PLL1 fractional logic reset (COUNT[1] = 0)
  * @note   Required in fractional and spread spectrum modes.
  * @rmtoll PLL1CFGR2     COUNT         LL_RCM_PLL1_ReleaseFracReset
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL1_ReleaseFracReset(void)
{
  CLEAR_BIT(RCM->PLL1CFGR2, RCM_PLL1CFGR2_COUNT_1);
}

/**
  * @brief  Check if the PLL1 fractional logic is held in reset
  * @rmtoll PLL1CFGR2     COUNT         LL_RCM_PLL1_IsHeldFracReset
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL1_IsHeldFracReset(void)
{
  return ((READ_BIT(RCM->PLL1CFGR2, RCM_PLL1CFGR2_COUNT_1) == RCM_PLL1CFGR2_COUNT_1) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_PLL PLL common settings
  * @{
  */

/**
  * @brief  Configure the reference clock shared by PLL0 and PLL1
  * @note   Only allowed while both PLLs are disabled.
  * @rmtoll CR0          PLLSRC        LL_RCM_PLL_SetMainSource
  * @param  PLLSource This parameter can be one of the following values:
  *         @arg @ref LL_RCM_PLLSOURCE_RCH
  *         @arg @ref LL_RCM_PLLSOURCE_XTH
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL_SetMainSource(uint32_t PLLSource)
{
  MODIFY_REG(RCM->CR0, RCM_CR0_PLLSRC, PLLSource);
}

/**
  * @brief  Get the reference clock shared by PLL0 and PLL1
  * @rmtoll CR0          PLLSRC        LL_RCM_PLL_GetMainSource
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RCM_PLLSOURCE_RCH
  *         @arg @ref LL_RCM_PLLSOURCE_XTH
  */
__STATIC_INLINE uint32_t LL_RCM_PLL_GetMainSource(void)
{
  return (uint32_t)(READ_BIT(RCM->CR0, RCM_CR0_PLLSRC));
}

/**
  * @brief  Set the PLL lock time in cycles of the RCH_DIV output
  * @note   Counted with the RCH_DIV output, also with XTH as PLL reference
  *         (vendor information, not in the manual).
  * @note   Reset value 0x2EE0 (12000) = 0.5 ms at RCH / 2 (24 MHz).
  * @rmtoll PLLTSR       PLL_LT        LL_RCM_PLL_SetLockTime
  * @param  LockTime Value between 0 and 0xFFFF
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL_SetLockTime(uint32_t LockTime)
{
  MODIFY_REG(RCM->PLLTSR, RCM_PLLTSR_PLL_LT, LockTime << RCM_PLLTSR_PLL_LT_Pos);
}

/**
  * @brief  Get the PLL lock time
  * @rmtoll PLLTSR       PLL_LT        LL_RCM_PLL_GetLockTime
  * @retval Value between 0 and 0xFFFF
  */
__STATIC_INLINE uint32_t LL_RCM_PLL_GetLockTime(void)
{
  return (uint32_t)(READ_BIT(RCM->PLLTSR, RCM_PLLTSR_PLL_LT) >> RCM_PLLTSR_PLL_LT_Pos);
}

/**
  * @brief  Set the PLL lock time in us from the current RCH divider
  * @note   Count = RCH_DIV output (MHz) x TimeUs, clamped to 0xFFFF. Set it
  *         before enabling the PLL; call again after changing RCH_DIV.
  * @note   PLL_LT counts the RCH_DIV output, whatever the PLL reference
  *         (vendor information, not in the manual).
  * @rmtoll PLLTSR       PLL_LT        LL_RCM_PLL_SetLockTimeUs
  * @param  TimeUs Lock time in us (reset value 0x2EE0 = 500 us at RCH / 2)
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL_SetLockTimeUs(uint32_t TimeUs)
{
  uint32_t mhz = LL_RCM_CALC_RCHDIV_FREQ(LL_RCM_RCH_GetDivider()) / 1000000U;
  uint32_t count;

  if (TimeUs > ((RCM_PLLTSR_PLL_LT >> RCM_PLLTSR_PLL_LT_Pos) / mhz))
  {
    count = RCM_PLLTSR_PLL_LT >> RCM_PLLTSR_PLL_LT_Pos;
  }
  else
  {
    count = mhz * TimeUs;
  }
  LL_RCM_PLL_SetLockTime(count);
}

/**
  * @brief  Enable the PLL lock gate: the PLL clock is applied to the system only once the PLL is stable
  * @note   Disabled (reset): software must wait for PLL0STB / PLL1STB before
  *         switching the system clock. Must be enabled when the system clock
  *         is PLL in STOP mode and the PLL clock is to be kept after wake-up.
  * @rmtoll PLLTSR       PLL_LT_EN     LL_RCM_PLL_EnableLockGate
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL_EnableLockGate(void)
{
  SET_BIT(RCM->PLLTSR, RCM_PLLTSR_PLL_LT_EN);
}

/**
  * @brief  Disable the PLL lock gate (software waits for the stable flags)
  * @rmtoll PLLTSR       PLL_LT_EN     LL_RCM_PLL_DisableLockGate
  * @retval None
  */
__STATIC_INLINE void LL_RCM_PLL_DisableLockGate(void)
{
  CLEAR_BIT(RCM->PLLTSR, RCM_PLLTSR_PLL_LT_EN);
}

/**
  * @brief  Check if the PLL lock gate is enabled
  * @rmtoll PLLTSR       PLL_LT_EN     LL_RCM_PLL_IsEnabledLockGate
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_PLL_IsEnabledLockGate(void)
{
  return ((READ_BIT(RCM->PLLTSR, RCM_PLLTSR_PLL_LT_EN) == RCM_PLLTSR_PLL_LT_EN) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_FLAG_Management FLAG Management
  * @{
  */

/**
  * @brief  Clear XTL ready interrupt flag
  * @rmtoll CIFR         LSERDYF       LL_RCM_ClearFlag_LSERDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_ClearFlag_LSERDY(void)
{
  WRITE_REG(RCM->CIFR, RCM_CIFR_LSERDYF);
}

/**
  * @brief  Clear XTH ready interrupt flag
  * @rmtoll CIFR         HSERDYF       LL_RCM_ClearFlag_HSERDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_ClearFlag_HSERDY(void)
{
  WRITE_REG(RCM->CIFR, RCM_CIFR_HSERDYF);
}

/**
  * @brief  Clear PLL0 lock interrupt flag
  * @rmtoll CIFR         PLL0RDYF      LL_RCM_ClearFlag_PLL0RDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_ClearFlag_PLL0RDY(void)
{
  WRITE_REG(RCM->CIFR, RCM_CIFR_PLL0RDYF);
}

/**
  * @brief  Clear PLL1 lock interrupt flag
  * @rmtoll CIFR         PLL1RDYF      LL_RCM_ClearFlag_PLL1RDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_ClearFlag_PLL1RDY(void)
{
  WRITE_REG(RCM->CIFR, RCM_CIFR_PLL1RDYF);
}

/**
  * @brief  Clear clock security system (XTH failure) interrupt flag
  * @rmtoll CIFR         CSSF          LL_RCM_ClearFlag_CSS
  * @retval None
  */
__STATIC_INLINE void LL_RCM_ClearFlag_CSS(void)
{
  WRITE_REG(RCM->CIFR, RCM_CIFR_CSSF);
}

/**
  * @brief  Check if XTL ready interrupt occurred or not
  * @note   The flag is set without LSERDYIE. Measured on the board
  *         (2026-10-16) it is a one-shot, not an "XTL is running" status: it
  *         was set 0.60 to 0.61 s after XTL was started from off, but not
  *         again after XTL_EN was cleared and set a second time, nor within
  *         60 s in a debug session whose reset found XTL already running -
  *         while MCO1 = XTL on PA8 showed the crystal oscillating in both
  *         cases. A start that waits for this flag must start XTL from off.
  * @rmtoll CIFR         LSERDYF       LL_RCM_IsActiveFlag_LSERDY
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_LSERDY(void)
{
  return ((READ_BIT(RCM->CIFR, RCM_CIFR_LSERDYF) == RCM_CIFR_LSERDYF) ? 1UL : 0UL);
}

/**
  * @brief  Check if XTH ready interrupt occurred or not
  * @rmtoll CIFR         HSERDYF       LL_RCM_IsActiveFlag_HSERDY
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_HSERDY(void)
{
  return ((READ_BIT(RCM->CIFR, RCM_CIFR_HSERDYF) == RCM_CIFR_HSERDYF) ? 1UL : 0UL);
}

/**
  * @brief  Check if PLL0 lock interrupt occurred or not
  * @rmtoll CIFR         PLL0RDYF      LL_RCM_IsActiveFlag_PLL0RDY
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_PLL0RDY(void)
{
  return ((READ_BIT(RCM->CIFR, RCM_CIFR_PLL0RDYF) == RCM_CIFR_PLL0RDYF) ? 1UL : 0UL);
}

/**
  * @brief  Check if PLL1 lock interrupt occurred or not
  * @rmtoll CIFR         PLL1RDYF      LL_RCM_IsActiveFlag_PLL1RDY
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_PLL1RDY(void)
{
  return ((READ_BIT(RCM->CIFR, RCM_CIFR_PLL1RDYF) == RCM_CIFR_PLL1RDYF) ? 1UL : 0UL);
}

/**
  * @brief  Check if clock security system (XTH failure) interrupt occurred or not
  * @rmtoll CIFR         CSSF          LL_RCM_IsActiveFlag_CSS
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_CSS(void)
{
  return ((READ_BIT(RCM->CIFR, RCM_CIFR_CSSF) == RCM_CIFR_CSSF) ? 1UL : 0UL);
}

/**
  * @brief  Check if RCM flag POR reset is set or not
  * @rmtoll RFR          PORRSTF       LL_RCM_IsActiveFlag_PORRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_PORRST(void)
{
  return ((READ_BIT(RCM->RFR, RCM_RFR_PORRSTF) == RCM_RFR_PORRSTF) ? 1UL : 0UL);
}

/**
  * @brief  Check if RCM flag RESETN pin reset is set or not
  * @rmtoll RFR          PINRSTF       LL_RCM_IsActiveFlag_PINRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_PINRST(void)
{
  return ((READ_BIT(RCM->RFR, RCM_RFR_PINRSTF) == RCM_RFR_PINRSTF) ? 1UL : 0UL);
}

/**
  * @brief  Check if RCM flag Cortex-M4 software reset (SYSRESETREQ) is set or not
  * @rmtoll RFR          SOFTRSTF      LL_RCM_IsActiveFlag_SOFTRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_SOFTRST(void)
{
  return ((READ_BIT(RCM->RFR, RCM_RFR_SOFTRSTF) == RCM_RFR_SOFTRSTF) ? 1UL : 0UL);
}

/**
  * @brief  Check if RCM flag independent watchdog reset is set or not
  * @rmtoll RFR          IWDTRSTF      LL_RCM_IsActiveFlag_IWDTRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_IWDTRST(void)
{
  return ((READ_BIT(RCM->RFR, RCM_RFR_IWDTRSTF) == RCM_RFR_IWDTRSTF) ? 1UL : 0UL);
}

/**
  * @brief  Check if RCM flag window watchdog reset is set or not
  * @rmtoll RFR          WWDTRSTF      LL_RCM_IsActiveFlag_WWDTRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_WWDTRST(void)
{
  return ((READ_BIT(RCM->RFR, RCM_RFR_WWDTRSTF) == RCM_RFR_WWDTRSTF) ? 1UL : 0UL);
}

/**
  * @brief  Check if RCM flag XTH clock failure reset is set or not
  * @rmtoll RFR          XTHRSTF       LL_RCM_IsActiveFlag_XTHRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_XTHRST(void)
{
  return ((READ_BIT(RCM->RFR, RCM_RFR_XTHRSTF) == RCM_RFR_XTHRSTF) ? 1UL : 0UL);
}

/**
  * @brief  Check if RCM flag BOR reset is set or not
  * @rmtoll RFR          BORRSTF       LL_RCM_IsActiveFlag_BORRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_BORRST(void)
{
  return ((READ_BIT(RCM->RFR, RCM_RFR_BORRSTF) == RCM_RFR_BORRSTF) ? 1UL : 0UL);
}

/**
  * @brief  Check if RCM flag RCM_SOFTRSTR software reset is set or not
  * @rmtoll RFR          SYSSOFTRSTF   LL_RCM_IsActiveFlag_SYSSOFTRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_SYSSOFTRST(void)
{
  return ((READ_BIT(RCM->RFR, RCM_RFR_SYSSOFTRSTF) == RCM_RFR_SYSSOFTRSTF) ? 1UL : 0UL);
}

/**
  * @brief  Check if RCM flag LVD reset is set or not
  * @rmtoll RFR          LVDRSTF       LL_RCM_IsActiveFlag_LVDRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_LVDRST(void)
{
  return ((READ_BIT(RCM->RFR, RCM_RFR_LVDRSTF) == RCM_RFR_LVDRSTF) ? 1UL : 0UL);
}

/**
  * @brief  Check if RCM flag Cortex-M4 LOCKUP reset is set or not
  * @rmtoll RFR          LOCKUPRSTF    LL_RCM_IsActiveFlag_LOCKUPRST
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsActiveFlag_LOCKUPRST(void)
{
  return ((READ_BIT(RCM->RFR, RCM_RFR_LOCKUPRSTF) == RCM_RFR_LOCKUPRSTF) ? 1UL : 0UL);
}

/**
  * @brief  Set RSTM bit to clear all reset flags
  * @note   RCM_RFR is only reset by POR, so the flags accumulate over warm resets.
  * @rmtoll RFR          RSTM          LL_RCM_ClearResetFlags
  * @retval None
  */
__STATIC_INLINE void LL_RCM_ClearResetFlags(void)
{
  WRITE_REG(RCM->RFR, RCM_RFR_RSTM);
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_IT_Management IT Management
  * @{
  */

/**
  * @brief  Enable XTL ready interrupt
  * @rmtoll CIER         LSERDYIE      LL_RCM_EnableIT_LSERDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_EnableIT_LSERDY(void)
{
  SET_BIT(RCM->CIER, RCM_CIER_LSERDYIE);
}

/**
  * @brief  Enable XTH ready interrupt
  * @rmtoll CIER         HSERDYIE      LL_RCM_EnableIT_HSERDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_EnableIT_HSERDY(void)
{
  SET_BIT(RCM->CIER, RCM_CIER_HSERDYIE);
}

/**
  * @brief  Enable PLL0 lock interrupt
  * @rmtoll CIER         PLL0RDYIE     LL_RCM_EnableIT_PLL0RDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_EnableIT_PLL0RDY(void)
{
  SET_BIT(RCM->CIER, RCM_CIER_PLL0RDYIE);
}

/**
  * @brief  Enable PLL1 lock interrupt
  * @rmtoll CIER         PLL1RDYIE     LL_RCM_EnableIT_PLL1RDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_EnableIT_PLL1RDY(void)
{
  SET_BIT(RCM->CIER, RCM_CIER_PLL1RDYIE);
}

/**
  * @brief  Enable clock security system (XTH failure) interrupt
  * @rmtoll CIER         CSSIE         LL_RCM_EnableIT_CSS
  * @retval None
  */
__STATIC_INLINE void LL_RCM_EnableIT_CSS(void)
{
  SET_BIT(RCM->CIER, RCM_CIER_CSSIE);
}

/**
  * @brief  Disable XTL ready interrupt
  * @rmtoll CIER         LSERDYIE      LL_RCM_DisableIT_LSERDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_DisableIT_LSERDY(void)
{
  CLEAR_BIT(RCM->CIER, RCM_CIER_LSERDYIE);
}

/**
  * @brief  Disable XTH ready interrupt
  * @rmtoll CIER         HSERDYIE      LL_RCM_DisableIT_HSERDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_DisableIT_HSERDY(void)
{
  CLEAR_BIT(RCM->CIER, RCM_CIER_HSERDYIE);
}

/**
  * @brief  Disable PLL0 lock interrupt
  * @rmtoll CIER         PLL0RDYIE     LL_RCM_DisableIT_PLL0RDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_DisableIT_PLL0RDY(void)
{
  CLEAR_BIT(RCM->CIER, RCM_CIER_PLL0RDYIE);
}

/**
  * @brief  Disable PLL1 lock interrupt
  * @rmtoll CIER         PLL1RDYIE     LL_RCM_DisableIT_PLL1RDY
  * @retval None
  */
__STATIC_INLINE void LL_RCM_DisableIT_PLL1RDY(void)
{
  CLEAR_BIT(RCM->CIER, RCM_CIER_PLL1RDYIE);
}

/**
  * @brief  Disable clock security system (XTH failure) interrupt
  * @rmtoll CIER         CSSIE         LL_RCM_DisableIT_CSS
  * @retval None
  */
__STATIC_INLINE void LL_RCM_DisableIT_CSS(void)
{
  CLEAR_BIT(RCM->CIER, RCM_CIER_CSSIE);
}

/**
  * @brief  Checks if XTL ready interrupt source is enabled or disabled.
  * @rmtoll CIER         LSERDYIE      LL_RCM_IsEnabledIT_LSERDY
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsEnabledIT_LSERDY(void)
{
  return ((READ_BIT(RCM->CIER, RCM_CIER_LSERDYIE) == RCM_CIER_LSERDYIE) ? 1UL : 0UL);
}

/**
  * @brief  Checks if XTH ready interrupt source is enabled or disabled.
  * @rmtoll CIER         HSERDYIE      LL_RCM_IsEnabledIT_HSERDY
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsEnabledIT_HSERDY(void)
{
  return ((READ_BIT(RCM->CIER, RCM_CIER_HSERDYIE) == RCM_CIER_HSERDYIE) ? 1UL : 0UL);
}

/**
  * @brief  Checks if PLL0 lock interrupt source is enabled or disabled.
  * @rmtoll CIER         PLL0RDYIE     LL_RCM_IsEnabledIT_PLL0RDY
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsEnabledIT_PLL0RDY(void)
{
  return ((READ_BIT(RCM->CIER, RCM_CIER_PLL0RDYIE) == RCM_CIER_PLL0RDYIE) ? 1UL : 0UL);
}

/**
  * @brief  Checks if PLL1 lock interrupt source is enabled or disabled.
  * @rmtoll CIER         PLL1RDYIE     LL_RCM_IsEnabledIT_PLL1RDY
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsEnabledIT_PLL1RDY(void)
{
  return ((READ_BIT(RCM->CIER, RCM_CIER_PLL1RDYIE) == RCM_CIER_PLL1RDYIE) ? 1UL : 0UL);
}

/**
  * @brief  Checks if clock security system interrupt source is enabled or disabled.
  * @rmtoll CIER         CSSIE         LL_RCM_IsEnabledIT_CSS
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsEnabledIT_CSS(void)
{
  return ((READ_BIT(RCM->CIER, RCM_CIER_CSSIE) == RCM_CIER_CSSIE) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup RCM_LL_EF_Reset Reset control
  * @{
  */

/**
  * @brief  Enable the glitch filter on the external RESETN pin
  * @rmtoll EXRSTFER     EXT_FILTER_EN LL_RCM_EnableExtResetFilter
  * @retval None
  */
__STATIC_INLINE void LL_RCM_EnableExtResetFilter(void)
{
  SET_BIT(RCM->EXRSTFER, RCM_EXRSTFER_EXT_FILTER_EN);
}

/**
  * @brief  Disable the glitch filter on the external RESETN pin
  * @rmtoll EXRSTFER     EXT_FILTER_EN LL_RCM_DisableExtResetFilter
  * @retval None
  */
__STATIC_INLINE void LL_RCM_DisableExtResetFilter(void)
{
  CLEAR_BIT(RCM->EXRSTFER, RCM_EXRSTFER_EXT_FILTER_EN);
}

/**
  * @brief  Check if the glitch filter on the external RESETN pin is enabled
  * @rmtoll EXRSTFER     EXT_FILTER_EN LL_RCM_IsEnabledExtResetFilter
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_RCM_IsEnabledExtResetFilter(void)
{
  return ((READ_BIT(RCM->EXRSTFER, RCM_EXRSTFER_EXT_FILTER_EN) == RCM_EXRSTFER_EXT_FILTER_EN) ? 1UL : 0UL);
}

/**
  * @brief  Generate a software reset of the CPU and of every AHB / APB peripheral
  * @note   The Flash address map is re-mapped (remap = 1) by this reset. The
  *         manual marks it "normally not used"; NVIC_SystemReset() is the usual
  *         way (it sets RCM_RFR.SOFTRSTF, this one sets SYSSOFTRSTF).
  * @rmtoll SOFTRSTR     SOFTRST       LL_RCM_SoftwareReset
  * @retval None
  */
__STATIC_INLINE void LL_RCM_SoftwareReset(void)
{
  WRITE_REG(RCM->SOFTRSTR, LL_RCM_SOFTRESET_KEY);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup RCM_LL_EF_Init De-initialization function
  * @{
  */
ErrorStatus LL_RCM_DeInit(void);
/**
  * @}
  */

/** @defgroup RCM_LL_EF_Get_Freq Get system and peripherals clocks frequency functions
  * @{
  */
void        LL_RCM_GetSystemClocksFreq(LL_RCM_ClocksTypeDef *RCM_Clocks);
uint32_t    LL_RCM_GetPLLRefClockFreq(void);
uint32_t    LL_RCM_GetPLL0VCOClockFreq(void);
uint32_t    LL_RCM_GetPLL0ClockFreq(void);
uint32_t    LL_RCM_GetPLL1ClockFreq(void);
uint32_t    LL_RCM_GetLSClockFreq(void);
uint32_t    LL_RCM_GetUARTClockFreq(uint32_t UARTxSource);
uint32_t    LL_RCM_GetUSARTSlowClockFreq(uint32_t USARTxSource);
uint32_t    LL_RCM_GetTIMClockFreq(uint32_t TIMxGroup);
uint32_t    LL_RCM_GetI2SClockFreq(void);
uint32_t    LL_RCM_GetUSBClockFreq(void);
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

#endif /* defined(RCM) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_RCM_H */
