/**
  ******************************************************************************
  * @file    um324xf_ll_rcm.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   RCM LL module driver.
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
#include "um324xf_ll_rcm.h"
#include "um324xf_ll_efc.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined(RCM)

/** @addtogroup RCM_LL
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @defgroup RCM_LL_Private_Constants RCM Private Constants
  * @{
  */
/* Register reset values */
#define RCM_CR0_RESET_VALUE                0x00200421U   /*!< RCH on, XTHSS = 32768 cycles, XTLSS = 16384 cycles */
#define RCM_PLL0CFGR0_RESET_VALUE          0x00010388U   /*!< PLL0: DM = 2, DN = 28, DP = 2 */
#define RCM_PLL0CFGR1_RESET_VALUE          0x00000000U
#define RCM_PLL0CFGR2_RESET_VALUE          0x08000000U   /*!< integer mode, fractional logic held in reset */
#define RCM_PLL1CFGR0_RESET_VALUE          0x00010390U   /*!< PLL1: DM = 2, DN = 28, DP = 4 */
#define RCM_PLL1CFGR1_RESET_VALUE          0x00000000U
#define RCM_PLL1CFGR2_RESET_VALUE          0x08000000U
#define RCM_PLLTSR_RESET_VALUE             0x00012EE0U   /*!< PLL lock time 0.5 ms, lock gate on (as SystemInit; manual: 0x2EE0) */
#define RCM_CFGR0_RESET_VALUE              0x09008040U   /*!< SYS_SW = RCH, RCH_DIV = /2, AHB /1, APB0 /2, APB1 /1, APB2 /1, APB3 /4 */
#define RCM_CFGR1_RESET_VALUE              0xFF062002U   /*!< MCO1 = LSCLK /1, MCO2 = RCH_DIV /4, USB_SDIO /7, USART7/8 slow clock = LSCLK, /16 */
#define RCM_CIER_RESET_VALUE               0x00000000U
#define RCM_CIFR_CLEAR_ALL                 (RCM_CIFR_LSERDYF | RCM_CIFR_HSERDYF | RCM_CIFR_PLL0RDYF | RCM_CIFR_PLL1RDYF | RCM_CIFR_CSSF)

/* Flash timing used by LL_RCM_DeInit(), same values as SystemInit() */
#define RCM_DEINIT_EFC_FREQ_MAX            335U          /*!< EFC_TIME.FREQ worst case: 336 MHz - 1 */
#define RCM_DEINIT_HCLK                    (RCH_VALUE / 2U) /*!< HCLK after DeInit: RCH / 2 = 24 MHz */
/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @addtogroup RCM_LL_Private_Macros
  * @{
  */
#define IS_LL_RCM_UART_CLKSOURCE(__VALUE__)    (((__VALUE__) == LL_RCM_UART1_CLKSOURCE)  \
                                             || ((__VALUE__) == LL_RCM_UART2_CLKSOURCE)  \
                                             || ((__VALUE__) == LL_RCM_UART3_CLKSOURCE)  \
                                             || ((__VALUE__) == LL_RCM_UART4_CLKSOURCE)  \
                                             || ((__VALUE__) == LL_RCM_UART5_CLKSOURCE)  \
                                             || ((__VALUE__) == LL_RCM_UART6_CLKSOURCE)  \
                                             || ((__VALUE__) == LL_RCM_USART7_CLKSOURCE) \
                                             || ((__VALUE__) == LL_RCM_USART8_CLKSOURCE) \
                                             || ((__VALUE__) == LL_RCM_LPUART_CLKSOURCE))

#define IS_LL_RCM_USART_SLOWCLKSOURCE(__VALUE__) (((__VALUE__) == LL_RCM_USART7_SLOWCLKSOURCE) \
                                               || ((__VALUE__) == LL_RCM_USART8_SLOWCLKSOURCE))

#define IS_LL_RCM_TIM_GROUP(__VALUE__)         (((__VALUE__) == LL_RCM_APB1TIM_CLKSOURCE) \
                                             || ((__VALUE__) == LL_RCM_APB2TIM_CLKSOURCE))
/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/
/** @defgroup RCM_LL_Private_Functions RCM Private functions
  * @{
  */
static uint32_t RCM_GetSystemClockFreq(void);
static uint32_t RCM_GetHCLKClockFreq(uint32_t SYSCLK_Frequency);
static uint32_t RCM_GetPCLK0ClockFreq(uint32_t HCLK_Frequency);
static uint32_t RCM_GetPCLK1ClockFreq(uint32_t HCLK_Frequency);
static uint32_t RCM_GetPCLK2ClockFreq(uint32_t HCLK_Frequency);
static uint32_t RCM_GetPCLK3ClockFreq(uint32_t HCLK_Frequency);
static uint32_t RCM_PLL_GetVCOFreq(uint32_t PLLxDM, uint32_t PLLxDN, uint32_t PLLxMode, uint32_t PLLxFrac);
static uint32_t RCM_PLL_GetOutputFreq(uint32_t PLLxBypass, uint32_t PLLxVCO, uint32_t PLLxDP);
/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @addtogroup RCM_LL_Exported_Functions
  * @{
  */

/** @addtogroup RCM_LL_EF_Init
  * @{
  */

/**
  * @brief  Reset the RCM clock configuration to the default reset state.
  * @note   The default reset state of the clock configuration is given below:
  *         - RCH ON and used as system clock source, RCH_DIV = /2 (24 MHz)
  *         - XTH, PLL0 and PLL1 OFF, XTH clock security system OFF
  *         - AHB /1, APB0 /2, APB1 /1, APB2 /1, APB3 /4
  *         - PLL0 / PLL1 dividers, MCO, USB / SDIO and USART slow clock
  *           selections at their reset values
  *         - All clock interrupts disabled and their flags cleared
  *         - PLLTSR = 0x12EE0: lock time 0.5 ms with the lock gate on, as in
  *           SystemInit() (the manual's reset value is 0x2EE0)
  * @note   Same sequence as SystemInit(): EFC_TIME is first set to the worst
  *         case (6 read wait cycles, FREQ = 335) so the Flash stays readable
  *         at any clock, and set for the resulting 24 MHz at the end
  *         (0 wait cycles, FREQ = 23; RECYC = 0 in both).
  * @note   This function does not modify the peripheral clock enable / reset
  *         registers, the reset flags (RCM_RFR) or the RESETN filter.
  * @note   The function unlocks RCM itself (LL_RCM_Unlock()) and leaves it
  *         unlocked; call LL_RCM_Lock() afterwards if needed.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: RCM registers are de-initialized
  */
ErrorStatus LL_RCM_DeInit(void)
{
  /* Flash timing for the highest possible frequency before any clock change */
  LL_EFC_ConfigTiming(LL_EFC_LATENCY_6, RCM_DEINIT_EFC_FREQ_MAX, 0U);

  /* Open the write access to the RCM registers */
  LL_RCM_Unlock();

  /* Make sure RCH is running and stable before switching to it */
  LL_RCM_RCH_Enable();
  while (LL_RCM_RCH_IsReady() == 0U)
  {
  }

  /* Switch the system clock to RCH and wait until the switch has taken effect */
  LL_RCM_SetSysClkSource(LL_RCM_SYS_CLKSOURCE_RCH);
  while (LL_RCM_GetSysClkSource() != LL_RCM_SYS_CLKSOURCE_STATUS_RCH)
  {
  }

  /* Restore the registers to their reset values. CR0 first: it switches XTH,
     PLL0, PLL1 and the clock security system off. */
  LL_RCM_WriteReg(CR0, RCM_CR0_RESET_VALUE);
  LL_RCM_WriteReg(CFGR0, RCM_CFGR0_RESET_VALUE);
  LL_RCM_WriteReg(CFGR1, RCM_CFGR1_RESET_VALUE);
  LL_RCM_WriteReg(PLL0CFGR0, RCM_PLL0CFGR0_RESET_VALUE);
  LL_RCM_WriteReg(PLL0CFGR1, RCM_PLL0CFGR1_RESET_VALUE);
  LL_RCM_WriteReg(PLL0CFGR2, RCM_PLL0CFGR2_RESET_VALUE);
  LL_RCM_WriteReg(PLL1CFGR0, RCM_PLL1CFGR0_RESET_VALUE);
  LL_RCM_WriteReg(PLL1CFGR1, RCM_PLL1CFGR1_RESET_VALUE);
  LL_RCM_WriteReg(PLL1CFGR2, RCM_PLL1CFGR2_RESET_VALUE);
  LL_RCM_WriteReg(PLLTSR, RCM_PLLTSR_RESET_VALUE);

  /* Disable all interrupts and clear their flags */
  LL_RCM_WriteReg(CIER, RCM_CIER_RESET_VALUE);
  LL_RCM_WriteReg(CIFR, RCM_CIFR_CLEAR_ALL);

  /* Flash timing for the 24 MHz now running (RCH / 2) */
  LL_EFC_ConfigTiming(LL_EFC_CALC_LATENCY(RCM_DEINIT_HCLK), LL_EFC_CALC_FREQ(RCM_DEINIT_HCLK), 0U);

  return SUCCESS;
}

/**
  * @}
  */

/** @addtogroup RCM_LL_EF_Get_Freq
  * @brief  Return the frequencies of different on chip clocks; System, AHB and
  *         APB0..APB3 buses clocks and different peripheral clocks available
  *         on the device.
  * @note   If SYSCLK source is RCH, function returns values based on
  *         RCH_VALUE / RCH_DIV.
  * @note   If SYSCLK source is XTH, function returns values based on XTH_VALUE.
  * @note   If SYSCLK source is PLL0, function returns values based on
  *         RCH_VALUE / RCH_DIV or XTH_VALUE multiplied / divided by the PLL0
  *         factors (integer or fractional mode, bypass honoured).
  * @note   If SYSCLK source is the 32 kHz clock, function returns XTL_VALUE or
  *         RCL_VALUE according to PMU_XTLCR.LSCLK_SEL.
  * @note   RCH_VALUE, XTH_VALUE, XTL_VALUE and RCL_VALUE are constants defined
  *         in the device header (um324xf.h) and must match the hardware.
  * @note   The result of these functions could be incorrect when using
  *         fractional value for the PLL because of rounding (1 Hz resolution).
  * @{
  */

/**
  * @brief  Return the frequencies of different on chip clocks; System, AHB
  *         and APB0..APB3 buses clocks.
  * @note   Each time SYSCLK, HCLK and/or PCLKx clock changes, this function
  *         must be called to update the structure fields. Otherwise, any
  *         configuration based on this function will be incorrect.
  * @param  RCM_Clocks pointer to a @ref LL_RCM_ClocksTypeDef structure which
  *         will hold the clocks frequencies
  * @retval None
  */
void LL_RCM_GetSystemClocksFreq(LL_RCM_ClocksTypeDef *RCM_Clocks)
{
  /* Get SYSCLK frequency */
  RCM_Clocks->SYSCLK_Frequency = RCM_GetSystemClockFreq();

  /* HCLK clock frequency */
  RCM_Clocks->HCLK_Frequency   = RCM_GetHCLKClockFreq(RCM_Clocks->SYSCLK_Frequency);

  /* PCLK0..PCLK3 clock frequency */
  RCM_Clocks->PCLK0_Frequency  = RCM_GetPCLK0ClockFreq(RCM_Clocks->HCLK_Frequency);
  RCM_Clocks->PCLK1_Frequency  = RCM_GetPCLK1ClockFreq(RCM_Clocks->HCLK_Frequency);
  RCM_Clocks->PCLK2_Frequency  = RCM_GetPCLK2ClockFreq(RCM_Clocks->HCLK_Frequency);
  RCM_Clocks->PCLK3_Frequency  = RCM_GetPCLK3ClockFreq(RCM_Clocks->HCLK_Frequency);
}

/**
  * @brief  Return the frequency of the reference clock shared by PLL0 and PLL1
  * @note   RCH_DIV is applied when the reference is RCH.
  * @retval PLL reference clock frequency (in Hz)
  */
uint32_t LL_RCM_GetPLLRefClockFreq(void)
{
  uint32_t pllref;

  if (LL_RCM_PLL_GetMainSource() == LL_RCM_PLLSOURCE_XTH)
  {
    pllref = XTH_VALUE;
  }
  else
  {
    pllref = LL_RCM_CALC_RCHDIV_FREQ(LL_RCM_RCH_GetDivider());
  }

  return pllref;
}

/**
  * @brief  Return the PLL0 VCO frequency (fREF * DN / DM)
  * @note   The timers (TIM_CLK_SEL1/2) and the USB / SDIO divider take the
  *         PLL0 output after DP, see @ref LL_RCM_GetPLL0ClockFreq(), not the
  *         VCO (timers measured counting at fPLL0 = 288 MHz with
  *         fVCO = 576 MHz). Bypass is not applied here.
  * @retval PLL0 VCO frequency (in Hz), 0 when DM is 0
  */
uint32_t LL_RCM_GetPLL0VCOClockFreq(void)
{
  return RCM_PLL_GetVCOFreq(LL_RCM_PLL0_GetDM(), LL_RCM_PLL0_GetDN(), LL_RCM_PLL0_GetMode(), LL_RCM_PLL0_GetFRAC());
}

/**
  * @brief  Return the PLL0 output frequency (VCO / DP, or the reference clock when bypassed)
  * @retval PLL0 clock frequency (in Hz), 0 when DM or DP is 0
  */
uint32_t LL_RCM_GetPLL0ClockFreq(void)
{
  return RCM_PLL_GetOutputFreq(LL_RCM_PLL0_IsEnabledBypass(), LL_RCM_GetPLL0VCOClockFreq(), LL_RCM_PLL0_GetDP());
}

/**
  * @brief  Return the PLL1 output frequency (VCO / DP, or the reference clock when bypassed)
  * @note   Measured through MCO (2026-10-16): DM 1, DN 32, DP 4 from XTH 12 MHz
  *         gives 96 MHz, as computed.
  * @retval PLL1 clock frequency (in Hz), 0 when DM or DP is 0
  */
uint32_t LL_RCM_GetPLL1ClockFreq(void)
{
  uint32_t vco;

  vco = RCM_PLL_GetVCOFreq(LL_RCM_PLL1_GetDM(), LL_RCM_PLL1_GetDN(), LL_RCM_PLL1_GetMode(), LL_RCM_PLL1_GetFRAC());
  return RCM_PLL_GetOutputFreq(LL_RCM_PLL1_IsEnabledBypass(), vco, LL_RCM_PLL1_GetDP());
}

/**
  * @brief  Return the frequency of the 32 kHz low speed clock (RCL or XTL)
  * @note   The value is the nominal XTL_VALUE / RCL_VALUE. RCL is an RC
  *         oscillator: measured on the board through MCO (2026-10-16) at
  *         about 32.6 kHz, 2% above RCL_VALUE = 32000.
  * @rmtoll PMU_XTLCR    LSCLK_SEL     LL_RCM_GetLSClockFreq
  * @retval XTL_VALUE or RCL_VALUE (in Hz) according to PMU_XTLCR.LSCLK_SEL
  */
uint32_t LL_RCM_GetLSClockFreq(void)
{
  return ((READ_BIT(PMU->XTLCR, PMU_XTLCR_LSCLK_SEL) != 0U) ? XTL_VALUE : RCL_VALUE);
}

/**
  * @brief  Return the kernel clock frequency of a UART / USART instance
  * @note   The value is the APB clock of the bus the instance is attached to.
  *         The instances are spread over three buses (UART1 -> PCLK2,
  *         UART2 -> PCLK0, UART3..6 -> PCLK1, USART7 -> PCLK0,
  *         USART8 -> PCLK2); this is the frequency to hand to the baud rate
  *         functions of um324xf_ll_uart.h.
  * @param  UARTxSource This parameter can be one of the following values:
  *         @arg @ref LL_RCM_UART1_CLKSOURCE
  *         @arg @ref LL_RCM_UART2_CLKSOURCE
  *         @arg @ref LL_RCM_UART3_CLKSOURCE
  *         @arg @ref LL_RCM_UART4_CLKSOURCE
  *         @arg @ref LL_RCM_UART5_CLKSOURCE
  *         @arg @ref LL_RCM_UART6_CLKSOURCE
  *         @arg @ref LL_RCM_USART7_CLKSOURCE
  *         @arg @ref LL_RCM_USART8_CLKSOURCE
  *         @arg @ref LL_RCM_LPUART_CLKSOURCE
  * @retval UART clock frequency (in Hz). For LPUART this is the 32 kHz LSCLK of
  *         the PMU domain, which is what that peripheral runs
  *         from - not an APB bus clock. See um324xf_ll_pmu.h for selecting
  *         between XTL and RCL.
  */
uint32_t LL_RCM_GetUARTClockFreq(uint32_t UARTxSource)
{
  uint32_t uart_frequency = LL_RCM_PERIPH_FREQUENCY_NA;
  uint32_t hclk;

  /* Check parameter */
  assert_param(IS_LL_RCM_UART_CLKSOURCE(UARTxSource));

  hclk = RCM_GetHCLKClockFreq(RCM_GetSystemClockFreq());

  /* The low nibble of the selector is the APB bus number */
  switch (UARTxSource & 0x0FU)
  {
    case 0x00U:
      uart_frequency = RCM_GetPCLK0ClockFreq(hclk);
      break;

    case 0x01U:
      uart_frequency = RCM_GetPCLK1ClockFreq(hclk);
      break;

    case 0x02U:
      uart_frequency = RCM_GetPCLK2ClockFreq(hclk);
      break;

    default:
      /* LPUART: not derived from the RCM bus clocks at all. It runs from the
         32 kHz low-speed clock of the PMU domain, the
         same LSCLK that PMU_XTLCR.LSCLK_SEL picks between XTL and RCL, gated
         by PMU_FCCR bit 0. */
      uart_frequency = LL_RCM_GetLSClockFreq();
      break;
  }

  return uart_frequency;
}

/**
  * @brief  Return the slow clock frequency of USART7 or USART8
  * @note   RCM_CFGR1.USARTx_CLK_SEL chooses between the 32 kHz low speed
  *         clock and the APB clock of the instance divided by USARTx_DIV.
  *         What the USART uses this slow clock for is not
  *         described in the RCM chapter.
  * @note   Measured on silicon (USART7): this is NOT the clock the USART
  *         baud rate generator gets with USART_MR.USCLKS = 01 (MCK/DIV). That
  *         clock is PCLK / (USARTx_DIV + 1) whatever USARTx_CLK_SEL holds, so
  *         um324xf_ll_usart.c computes it directly and does not call this
  *         function. What USARTx_CLK_SEL changes is not known.
  * @param  USARTxSource This parameter can be one of the following values:
  *         @arg @ref LL_RCM_USART7_SLOWCLKSOURCE
  *         @arg @ref LL_RCM_USART8_SLOWCLKSOURCE
  * @retval USART slow clock frequency (in Hz), or @ref LL_RCM_PERIPH_FREQUENCY_NO
  *         when the reserved prescaler value 0 is programmed
  */
uint32_t LL_RCM_GetUSARTSlowClockFreq(uint32_t USARTxSource)
{
  uint32_t usart_frequency = LL_RCM_PERIPH_FREQUENCY_NO;
  uint32_t hclk;
  uint32_t div;

  /* Check parameter */
  assert_param(IS_LL_RCM_USART_SLOWCLKSOURCE(USARTxSource));

  if (READ_BIT(RCM->CFGR1, USARTxSource) == 0U)
  {
    /* 32 kHz low speed clock selected */
    usart_frequency = LL_RCM_GetLSClockFreq();
  }
  else
  {
    hclk = RCM_GetHCLKClockFreq(RCM_GetSystemClockFreq());

    if (USARTxSource == LL_RCM_USART7_SLOWCLKSOURCE)
    {
      div = LL_RCM_GetUSART7Prescaler() >> RCM_CFGR1_USART7_DIV_Pos;
      if (div != 0U)
      {
        usart_frequency = RCM_GetPCLK0ClockFreq(hclk) / (div + 1U);
      }
    }
    else
    {
      div = LL_RCM_GetUSART8Prescaler() >> RCM_CFGR1_USART8_DIV_Pos;
      if (div != 0U)
      {
        usart_frequency = RCM_GetPCLK2ClockFreq(hclk) / (div + 1U);
      }
    }
  }

  return usart_frequency;
}

/**
  * @brief  Return the kernel clock frequency of a timer group
  * @note   With TIM_CLK_SELx = 0 the timers run from their APB clock (no x2
  *         multiplier exists on this device); with TIM_CLK_SELx = 1 they run
  *         from the PLL0 output clock (after PLL0_DP). Both measured on TIM1,
  *         TIM3, TIM6 and TIM7 with APB / 1, / 2 and / 4 (2026-10-16).
  * @param  TIMxGroup This parameter can be one of the following values:
  *         @arg @ref LL_RCM_APB1TIM_CLKSOURCE (TIM2/3/4/5/12/13/14; TIM6/7 always PCLK1)
  *         @arg @ref LL_RCM_APB2TIM_CLKSOURCE (TIM1/8/9/10/11)
  * @retval Timer kernel clock frequency (in Hz), or @ref LL_RCM_PERIPH_FREQUENCY_NO
  *         when the PLL0 output clock is selected and PLL0 is not locked
  */
uint32_t LL_RCM_GetTIMClockFreq(uint32_t TIMxGroup)
{
  uint32_t tim_frequency = LL_RCM_PERIPH_FREQUENCY_NO;
  uint32_t hclk;

  /* Check parameter */
  assert_param(IS_LL_RCM_TIM_GROUP(TIMxGroup));

  if (READ_BIT(RCM->CFGR1, TIMxGroup) == 0U)
  {
    /* APB clock selected */
    hclk = RCM_GetHCLKClockFreq(RCM_GetSystemClockFreq());

    if (TIMxGroup == LL_RCM_APB1TIM_CLKSOURCE)
    {
      tim_frequency = RCM_GetPCLK1ClockFreq(hclk);
    }
    else
    {
      tim_frequency = RCM_GetPCLK2ClockFreq(hclk);
    }
  }
  else
  {
    /* PLL0 output clock selected */
    if (LL_RCM_PLL0_IsReady() != 0U)
    {
      tim_frequency = LL_RCM_GetPLL0ClockFreq();
    }
  }

  return tim_frequency;
}

/**
  * @brief  Return the I2S clock frequency (I2S_MCLK)
  * @retval I2S clock frequency (in Hz), @ref LL_RCM_PERIPH_FREQUENCY_NO when
  *         PLL1 is not locked, or @ref LL_RCM_PERIPH_FREQUENCY_NA when the
  *         external I2S_MCLK pin is selected
  */
uint32_t LL_RCM_GetI2SClockFreq(void)
{
  uint32_t i2s_frequency = LL_RCM_PERIPH_FREQUENCY_NO;

  if (LL_RCM_GetI2SClockSource() == LL_RCM_I2S_CLKSOURCE_PIN)
  {
    i2s_frequency = LL_RCM_PERIPH_FREQUENCY_NA;
  }
  else if (LL_RCM_PLL1_IsReady() != 0U)
  {
    /* I2S_DIV uses the same encoding as the bus prescalers */
    i2s_frequency = LL_RCM_GetPLL1ClockFreq() >> APBPrescTable[LL_RCM_GetI2SPrescaler() >> RCM_CFGR0_I2S_DIV_Pos];
  }
  else
  {
    /* PLL1 not ready: LL_RCM_PERIPH_FREQUENCY_NO */
  }

  return i2s_frequency;
}

/**
  * @brief  Return the USB / SDIO 48 MHz clock frequency
  * @note   PLL0 output clock (after PLL0_DP) divided by USB_SDIO_DIV + 1.
  *         USB needs exactly 48 MHz, so the divider has to be chosen to match
  *         the PLL0 output in use: /6 at fPLL0 = 288 MHz, /7 at 336 MHz.
  * @retval USB / SDIO clock frequency (in Hz), or @ref LL_RCM_PERIPH_FREQUENCY_NO
  *         when PLL0 is not locked
  */
uint32_t LL_RCM_GetUSBClockFreq(void)
{
  uint32_t usb_frequency = LL_RCM_PERIPH_FREQUENCY_NO;

  if (LL_RCM_PLL0_IsReady() != 0U)
  {
    usb_frequency = LL_RCM_GetPLL0ClockFreq() / ((LL_RCM_GetUSBSDIOPrescaler() >> RCM_CFGR1_USB_SDIO_DIV_Pos) + 1U);
  }

  return usb_frequency;
}

/**
  * @}
  */

/**
  * @}
  */

/** @addtogroup RCM_LL_Private_Functions
  * @{
  */

/**
  * @brief  Return SYSTEM clock frequency
  * @retval SYSTEM clock frequency (in Hz)
  */
static uint32_t RCM_GetSystemClockFreq(void)
{
  uint32_t frequency;

  /* Get SYSCLK source -------------------------------------------------------*/
  switch (LL_RCM_GetSysClkSource())
  {
    case LL_RCM_SYS_CLKSOURCE_STATUS_RCH:   /* RCH (through RCH_DIV) used as system clock source */
      frequency = LL_RCM_CALC_RCHDIV_FREQ(LL_RCM_RCH_GetDivider());
      break;

    case LL_RCM_SYS_CLKSOURCE_STATUS_XTH:   /* XTH used as system clock source */
      frequency = XTH_VALUE;
      break;

    case LL_RCM_SYS_CLKSOURCE_STATUS_PLL0:  /* PLL0 used as system clock source */
      frequency = LL_RCM_GetPLL0ClockFreq();
      break;

    default:                                /* 32 kHz clock (XTL or RCL) used as system clock source */
      frequency = LL_RCM_GetLSClockFreq();
      break;
  }

  return frequency;
}

/**
  * @brief  Return HCLK clock frequency
  * @param  SYSCLK_Frequency SYSCLK clock frequency
  * @retval HCLK clock frequency (in Hz)
  */
static uint32_t RCM_GetHCLKClockFreq(uint32_t SYSCLK_Frequency)
{
  /* HCLK clock frequency */
  return LL_RCM_CALC_HCLK_FREQ(SYSCLK_Frequency, LL_RCM_GetAHBPrescaler());
}

/**
  * @brief  Return PCLK0 clock frequency
  * @param  HCLK_Frequency HCLK clock frequency
  * @retval PCLK0 clock frequency (in Hz)
  */
static uint32_t RCM_GetPCLK0ClockFreq(uint32_t HCLK_Frequency)
{
  /* PCLK0 clock frequency */
  return LL_RCM_CALC_PCLK0_FREQ(HCLK_Frequency, LL_RCM_GetAPB0Prescaler());
}

/**
  * @brief  Return PCLK1 clock frequency
  * @param  HCLK_Frequency HCLK clock frequency
  * @retval PCLK1 clock frequency (in Hz)
  */
static uint32_t RCM_GetPCLK1ClockFreq(uint32_t HCLK_Frequency)
{
  /* PCLK1 clock frequency */
  return LL_RCM_CALC_PCLK1_FREQ(HCLK_Frequency, LL_RCM_GetAPB1Prescaler());
}

/**
  * @brief  Return PCLK2 clock frequency
  * @param  HCLK_Frequency HCLK clock frequency
  * @retval PCLK2 clock frequency (in Hz)
  */
static uint32_t RCM_GetPCLK2ClockFreq(uint32_t HCLK_Frequency)
{
  /* PCLK2 clock frequency */
  return LL_RCM_CALC_PCLK2_FREQ(HCLK_Frequency, LL_RCM_GetAPB2Prescaler());
}

/**
  * @brief  Return PCLK3 clock frequency
  * @param  HCLK_Frequency HCLK clock frequency
  * @retval PCLK3 clock frequency (in Hz)
  */
static uint32_t RCM_GetPCLK3ClockFreq(uint32_t HCLK_Frequency)
{
  /* PCLK3 clock frequency */
  return LL_RCM_CALC_PCLK3_FREQ(HCLK_Frequency, LL_RCM_GetAPB3Prescaler());
}

/**
  * @brief  Return the VCO frequency of a PLL
  * @note   fVCO = fREF * DN / DM (integer mode) or fREF * (DN + FRAC / 2^24) / DM
  *         (fractional mode). The integer part is computed as (fREF / DM) * DN,
  *         which cannot overflow for a legal configuration (fVCO <= 600 MHz);
  *         the fractional part uses 64-bit arithmetic.
  * @param  PLLxDM    Reference divider (raw field value)
  * @param  PLLxDN    Feedback divider (raw field value)
  * @param  PLLxMode  @ref LL_RCM_PLL_MODE_INTEGER, @ref LL_RCM_PLL_MODE_FRACTIONAL or @ref LL_RCM_PLL_MODE_SPREADSPECTRUM
  * @param  PLLxFrac  Fractional divider (raw field value)
  * @retval PLL VCO frequency (in Hz), 0 when DM is 0
  */
static uint32_t RCM_PLL_GetVCOFreq(uint32_t PLLxDM, uint32_t PLLxDN, uint32_t PLLxMode, uint32_t PLLxFrac)
{
  uint32_t pllref;
  uint32_t vco;

  if (PLLxDM == 0U)
  {
    return 0U;   /* illegal divider: an obviously wrong 0 instead of a division by zero */
  }

  pllref = LL_RCM_GetPLLRefClockFreq() / PLLxDM;
  vco    = pllref * PLLxDN;

  if (PLLxMode == LL_RCM_PLL_MODE_FRACTIONAL)
  {
    vco += (uint32_t)(((uint64_t)pllref * (uint64_t)PLLxFrac) >> 24U);
  }

  return vco;
}

/**
  * @brief  Return the output frequency of a PLL
  * @param  PLLxBypass 1 when the PLL bypass is enabled (output = reference clock)
  * @param  PLLxVCO    VCO frequency (in Hz)
  * @param  PLLxDP     Post divider (raw field value)
  * @retval PLL output frequency (in Hz), 0 when DP is 0
  */
static uint32_t RCM_PLL_GetOutputFreq(uint32_t PLLxBypass, uint32_t PLLxVCO, uint32_t PLLxDP)
{
  uint32_t frequency;

  if (PLLxBypass != 0U)
  {
    frequency = LL_RCM_GetPLLRefClockFreq();
  }
  else if (PLLxDP == 0U)
  {
    frequency = 0U;   /* illegal divider */
  }
  else
  {
    frequency = PLLxVCO / PLLxDP;
  }

  return frequency;
}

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

#endif /* USE_FULL_LL_DRIVER */
