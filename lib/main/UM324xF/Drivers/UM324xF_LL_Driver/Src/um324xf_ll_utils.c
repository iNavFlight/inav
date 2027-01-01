/**
  ******************************************************************************
  * @file    um324xf_ll_utils.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   UTILS LL module driver.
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
#include "um324xf_ll_utils.h"
#include "um324xf_ll_rcm.h"
#include "um324xf_ll_efc.h"
#include "um324xf_ll_bus.h"
#include "um324xf_ll_gpio.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

/** @addtogroup UTILS_LL
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @addtogroup UTILS_LL_Private_Constants
  * @{
  */
#define UTILS_PLL_DM_MIN              1U
#define UTILS_PLL_DM_MAX              63U
#define UTILS_PLL_DN_MIN              16U      /*!< DN must be >= 16 */
#define UTILS_PLL_DN_MAX              1023U
#define UTILS_PLL_DP_MIN              1U
#define UTILS_PLL_DP_MAX              7U
/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @addtogroup UTILS_LL_Private_Macros
  * @{
  */
#define IS_LL_UTILS_SYSCLK_DIV(__VALUE__) (((__VALUE__) == LL_RCM_SYSCLK_DIV_1)   \
                                        || ((__VALUE__) == LL_RCM_SYSCLK_DIV_2)   \
                                        || ((__VALUE__) == LL_RCM_SYSCLK_DIV_4)   \
                                        || ((__VALUE__) == LL_RCM_SYSCLK_DIV_8)   \
                                        || ((__VALUE__) == LL_RCM_SYSCLK_DIV_16)  \
                                        || ((__VALUE__) == LL_RCM_SYSCLK_DIV_32)  \
                                        || ((__VALUE__) == LL_RCM_SYSCLK_DIV_64)  \
                                        || ((__VALUE__) == LL_RCM_SYSCLK_DIV_128) \
                                        || ((__VALUE__) == LL_RCM_SYSCLK_DIV_256))

#define IS_LL_UTILS_PLLDM_VALUE(__VALUE__) (((__VALUE__) >= UTILS_PLL_DM_MIN) && ((__VALUE__) <= UTILS_PLL_DM_MAX))
#define IS_LL_UTILS_PLLDN_VALUE(__VALUE__) (((__VALUE__) >= UTILS_PLL_DN_MIN) && ((__VALUE__) <= UTILS_PLL_DN_MAX))
#define IS_LL_UTILS_PLLDP_VALUE(__VALUE__) (((__VALUE__) >= UTILS_PLL_DP_MIN) && ((__VALUE__) <= UTILS_PLL_DP_MAX))

#define IS_LL_UTILS_PLLVCO_FREQ(__VALUE__) (((__VALUE__) >= UTILS_PLLVCO_MIN_FREQ) && ((__VALUE__) <= UTILS_PLLVCO_MAX_FREQ))

#define IS_LL_UTILS_XTH_BYPASS(__STATE__) (((__STATE__) == LL_UTILS_XTHBYPASS_ON) \
                                        || ((__STATE__) == LL_UTILS_XTHBYPASS_OFF))

#define IS_LL_UTILS_XTH_FREQUENCY(__FREQUENCY__) (((__FREQUENCY__) >= UTILS_XTH_MIN_FREQ) && ((__FREQUENCY__) <= UTILS_XTH_MAX_FREQ))

#define IS_LL_UTILS_XTH_FEEDBACK(__VALUE__) (((__VALUE__) == LL_RCM_XTH_FEEDBACK_500K) \
                                          || ((__VALUE__) == LL_RCM_XTH_FEEDBACK_100K) \
                                          || ((__VALUE__) == LL_RCM_XTH_FEEDBACK_HIZ))

#define IS_LL_UTILS_XTH_STABTIME(__VALUE__) (((__VALUE__) == LL_RCM_XTH_STABTIME_4096CYCLES)  \
                                          || ((__VALUE__) == LL_RCM_XTH_STABTIME_16384CYCLES) \
                                          || ((__VALUE__) == LL_RCM_XTH_STABTIME_32768CYCLES) \
                                          || ((__VALUE__) == LL_RCM_XTH_STABTIME_65535CYCLES))

#define IS_LL_UTILS_RCH_DIV(__VALUE__)    (((__VALUE__) == LL_RCM_RCH_DIV_1) \
                                        || ((__VALUE__) == LL_RCM_RCH_DIV_2) \
                                        || ((__VALUE__) == LL_RCM_RCH_DIV_3) \
                                        || ((__VALUE__) == LL_RCM_RCH_DIV_4))
/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/
/** @defgroup UTILS_LL_Private_Functions UTILS Private functions
  * @{
  */
static uint32_t    UTILS_GetPLLOutputFrequency(uint32_t PLL_InputFrequency,
                                               const LL_UTILS_PLLInitTypeDef *UTILS_PLLInitStruct);
static ErrorStatus UTILS_EnablePLLAndSwitchSystem(uint32_t SYSCLK_Frequency, const LL_UTILS_ClkInitTypeDef *UTILS_ClkInitStruct);
/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @addtogroup UTILS_LL_Exported_Functions
  * @{
  */

/** @addtogroup UTILS_LL_EF_DELAY
  * @{
  */

/**
  * @brief  This function configures the Cortex-M SysTick source to have 1ms time base.
  * @note   When a RTOS is used, it is recommended to avoid changing the Systick
  *         configuration by calling this function, for a delay use rather osDelay RTOS service.
  * @param  HCLKFrequency HCLK frequency in Hz
  * @note   HCLK frequency can be calculated thanks to RCM helper macro or function @ref LL_RCM_GetSystemClocksFreq
  * @retval None
  */
void LL_Init1msTick(uint32_t HCLKFrequency)
{
  /* Use frequency provided in argument */
  LL_InitTick(HCLKFrequency, 1000U);
}

/**
  * @brief  This function provides accurate delay (in milliseconds) based
  *         on SysTick counter flag
  * @note   When a RTOS is used, it is recommended to avoid using blocking delay
  *         and use rather osDelay service.
  * @note   To respect 1ms timebase, user should call @ref LL_Init1msTick function which
  *         will configure Systick to 1ms
  * @param  Delay specifies the delay time length, in milliseconds.
  * @retval None
  */
void LL_mDelay(uint32_t Delay)
{
  __IO uint32_t  tmp = SysTick->CTRL;  /* Clear the COUNTFLAG first */
  uint32_t tmpDelay; /* MISRAC2012-Rule-17.8 */
  /* Add this code to indicate that local variable is not used */
  ((void)tmp);
  tmpDelay  = Delay;
  /* Add a period to guaranty minimum wait */
  if (tmpDelay  < LL_MAX_DELAY)
  {
    tmpDelay ++;
  }

  while (tmpDelay  != 0U)
  {
    if ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) != 0U)
    {
      tmpDelay --;
    }
  }
}

/**
  * @}
  */

/** @addtogroup UTILS_EF_SYSTEM
  *  @brief    System Configuration functions
  *
  @verbatim
 ===============================================================================
           ##### System Configuration functions #####
 ===============================================================================
    [..]
         System, AHB and APB buses clocks configuration

         (+) Limits: HCLK 336 MHz (vendor; datasheet 288 MHz), PCLK0 168 MHz,
             PCLK1 / PCLK2 336 MHz, PCLK3 84 MHz
  @endverbatim
  @internal
             Depending on the device voltage range, the maximum frequency should be
             adapted accordingly to the Flash timing.
  @endinternal
  * @{
  */

/**
  * @brief  This function sets directly SystemCoreClock CMSIS variable.
  * @note   Variable can be calculated also through SystemCoreClockUpdate function.
  * @param  HCLKFrequency HCLK frequency in Hz (can be calculated thanks to RCM helper macro)
  * @retval None
  */
void LL_SetSystemCoreClock(uint32_t HCLKFrequency)
{
  /* HCLK clock frequency */
  SystemCoreClock = HCLKFrequency;
}

/**
  * @brief  This function configures system clock with RCH as clock source of the PLL0
  * @note   Resets the RCM clock configuration first with LL_RCM_DeInit(): system
  *         clock back on RCH / 2; XTH, PLL0 and PLL1 off; MCO, USB / SDIO divider
  *         and clock interrupts at reset values. Peripheral clock enables are
  *         kept. Call it before setting up peripheral kernel clocks.
  * @note   Unlocks RCM itself and leaves it unlocked.
  * @note   Function is based on the following formula:
  *         - PLL output frequency = (RCH / RCH_DIV) x PLLDN / (PLLDM x PLLDP)
  *         - the VCO frequency (RCH / RCH_DIV) x PLLDN / PLLDM must stay within 300..600 MHz
  * @note   The RCH divider is applied first: the core temporarily runs from the
  *         divided RCH until the switch to PLL0.
  * @note   Flash timing is set for UTILS_HCLK_MAX_FREQ before the switch and for
  *         the new HCLK after it.
  * @note   Sets the PLL lock time (500 us, from RCH_DIV) and turns the lock gate
  *         on; PLLTSR is shared with PLL1.
  * @param  RCHDivider This parameter can be one of the following values:
  *         @arg @ref LL_RCM_RCH_DIV_1
  *         @arg @ref LL_RCM_RCH_DIV_2
  *         @arg @ref LL_RCM_RCH_DIV_3
  *         @arg @ref LL_RCM_RCH_DIV_4
  * @param  UTILS_PLLInitStruct pointer to a @ref LL_UTILS_PLLInitTypeDef structure that contains
  *                             the configuration information for the PLL.
  * @param  UTILS_ClkInitStruct pointer to a @ref LL_UTILS_ClkInitTypeDef structure that contains
  *                             the configuration information for the BUS prescalers.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: Max frequency configuration done
  *          - ERROR: Max frequency configuration not done (PLL factors or a bus clock
  *                   out of range)
  */
ErrorStatus LL_PLL_ConfigSystemClock_RCH(uint32_t RCHDivider, LL_UTILS_PLLInitTypeDef *UTILS_PLLInitStruct,
                                         LL_UTILS_ClkInitTypeDef *UTILS_ClkInitStruct)
{
  ErrorStatus status;
  uint32_t pllfreq;

  /* Check the parameters */
  assert_param(IS_LL_UTILS_RCH_DIV(RCHDivider));

  /* Calculate the new PLL output frequency (0 when out of range) */
  pllfreq = UTILS_GetPLLOutputFrequency(LL_RCM_CALC_RCHDIV_FREQ(RCHDivider), UTILS_PLLInitStruct);
  if (pllfreq == 0U)
  {
    return ERROR;
  }

  /* RCM is write-protected; writes are ignored while locked */
  LL_RCM_Unlock();

  /* Clock tree back to reset: system on RCH / 2 (RCH on), XTH and PLLs off */
  (void)LL_RCM_DeInit();

  /* Flash timing for the highest HCLK until the switch is done */
  (void)LL_EFC_ConfigTimingForHCLK(UTILS_HCLK_MAX_FREQ);

  /* Reference divider */
  LL_RCM_RCH_SetDivider(RCHDivider);

  /* PLL lock time for the current RCH_DIV, lock gate on (as SystemInit) */
  LL_RCM_PLL_SetLockTimeUs(UTILS_PLL_LOCK_TIME_US);
  LL_RCM_PLL_EnableLockGate();

  /* PLL source and dividers */
  LL_RCM_PLL_SetMainSource(LL_RCM_PLLSOURCE_RCH);
  LL_RCM_PLL0_ConfigDomain_SYS(UTILS_PLLInitStruct->PLLDM, UTILS_PLLInitStruct->PLLDN, UTILS_PLLInitStruct->PLLDP);

  /* Enable PLL0 and switch system clock to PLL0 */
  status = UTILS_EnablePLLAndSwitchSystem(pllfreq, UTILS_ClkInitStruct);

  return status;
}

/**
  * @brief  This function configures system clock with XTH as clock source of the PLL0
  * @note   Resets the RCM clock configuration first with LL_RCM_DeInit(): system
  *         clock back on RCH / 2; XTH, PLL0 and PLL1 off; MCO, USB / SDIO divider
  *         and clock interrupts at reset values. Peripheral clock enables are
  *         kept. Call it before setting up peripheral kernel clocks.
  * @note   Unlocks RCM itself and leaves it unlocked.
  * @note   Function is based on the following formula:
  *         - PLL output frequency = XTH x PLLDN / (PLLDM x PLLDP)
  *         - the VCO frequency XTH x PLLDN / PLLDM must stay within 300..600 MHz
  * @note   Puts PH0 / PH1 (XTH_IN / XTH_OUT) in analog mode, no pull, then starts
  *         XTH and waits for it with no timeout: without a crystal (or clock in
  *         bypass mode) the function never returns.
  * @note   RCH stays on (LL_RCM_DeInit()): it clocks the PLL lock-time counter
  *         (vendor information, not in the manual). Sets the PLL lock time
  *         (500 us, from RCH_DIV) and turns the lock gate on; PLLTSR is shared with PLL1.
  * @note   Flash timing is set for UTILS_HCLK_MAX_FREQ before the switch and for
  *         the new HCLK after it.
  * @param  XTHFrequency Value between 1 000 000 and 48 000 000 Hz (drives RCM_CR0.XTH_SF)
  * @param  XTHBypass This parameter can be one of the following values:
  *         @arg @ref LL_UTILS_XTHBYPASS_ON
  *         @arg @ref LL_UTILS_XTHBYPASS_OFF
  * @param  XTHFeedback XTH feedback resistor. This parameter can be one of the following values:
  *         @arg @ref LL_RCM_XTH_FEEDBACK_500K (reset value)
  *         @arg @ref LL_RCM_XTH_FEEDBACK_100K
  *         @arg @ref LL_RCM_XTH_FEEDBACK_HIZ
  * @param  XTHStabTime XTH stabilisation time. This parameter can be one of the following values:
  *         @arg @ref LL_RCM_XTH_STABTIME_4096CYCLES
  *         @arg @ref LL_RCM_XTH_STABTIME_16384CYCLES
  *         @arg @ref LL_RCM_XTH_STABTIME_32768CYCLES (reset value)
  *         @arg @ref LL_RCM_XTH_STABTIME_65535CYCLES
  * @param  UTILS_PLLInitStruct pointer to a @ref LL_UTILS_PLLInitTypeDef structure that contains
  *                             the configuration information for the PLL.
  * @param  UTILS_ClkInitStruct pointer to a @ref LL_UTILS_ClkInitTypeDef structure that contains
  *                             the configuration information for the BUS prescalers.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: Max frequency configuration done
  *          - ERROR: Max frequency configuration not done (XTHFrequency, PLL factors or a
  *                   bus clock out of range)
  */
ErrorStatus LL_PLL_ConfigSystemClock_XTH(uint32_t XTHFrequency, uint32_t XTHBypass,
                                         uint32_t XTHFeedback, uint32_t XTHStabTime,
                                         LL_UTILS_PLLInitTypeDef *UTILS_PLLInitStruct,
                                         LL_UTILS_ClkInitTypeDef *UTILS_ClkInitStruct)
{
  ErrorStatus status;
  uint32_t pllfreq;

  /* Check the parameters */
  assert_param(IS_LL_UTILS_XTH_FREQUENCY(XTHFrequency));
  assert_param(IS_LL_UTILS_XTH_BYPASS(XTHBypass));
  assert_param(IS_LL_UTILS_XTH_FEEDBACK(XTHFeedback));
  assert_param(IS_LL_UTILS_XTH_STABTIME(XTHStabTime));

  if (!IS_LL_UTILS_XTH_FREQUENCY(XTHFrequency))
  {
    return ERROR;
  }

  /* Calculate the new PLL output frequency (0 when out of range) */
  pllfreq = UTILS_GetPLLOutputFrequency(XTHFrequency, UTILS_PLLInitStruct);
  if (pllfreq == 0U)
  {
    return ERROR;
  }

  /* RCM is write-protected; writes are ignored while locked */
  LL_RCM_Unlock();

  /* Clock tree back to reset: system on RCH / 2 (RCH on), XTH and PLLs off */
  (void)LL_RCM_DeInit();

  /* Flash timing for the highest HCLK until the switch is done */
  (void)LL_EFC_ConfigTimingForHCLK(UTILS_HCLK_MAX_FREQ);

  /* PH0 = XTH_IN, PH1 = XTH_OUT: analog, no pull, also in bypass mode; PH1 has
     no other use while XTH is on (vendor requirement). Reset default is analog. */
  LL_AHB1_EnableClock(LL_AHB1_PERIPH_GPIOH);
  LL_AHB1_ReleaseReset(LL_AHB1_PERIPH_GPIOH);
  LL_GPIO_SetPinMode(GPIOH, LL_GPIO_PIN_0, LL_GPIO_MODE_ANALOG);
  LL_GPIO_SetPinPull(GPIOH, LL_GPIO_PIN_0, LL_GPIO_PULL_NO);
  LL_GPIO_SetPinMode(GPIOH, LL_GPIO_PIN_1, LL_GPIO_MODE_ANALOG);
  LL_GPIO_SetPinPull(GPIOH, LL_GPIO_PIN_1, LL_GPIO_PULL_NO);

  /* XTH oscillator settings */
  LL_RCM_XTH_SetFreqRangeByHz(XTHFrequency);
  LL_RCM_XTH_SetFeedbackResistor(XTHFeedback);
  LL_RCM_XTH_SetStabTime(XTHStabTime);
  if (XTHBypass == LL_UTILS_XTHBYPASS_ON)
  {
    LL_RCM_XTH_EnableBypass();
  }
  else
  {
    LL_RCM_XTH_DisableBypass();
  }

  /* Start XTH and wait for it (no timeout) */
  LL_RCM_XTH_Enable();
  while (LL_RCM_XTH_IsReady() != 1U)
  {
    /* Wait for XTH ready */
  }

  /* PLL lock time for the current RCH_DIV, lock gate on (as SystemInit) */
  LL_RCM_PLL_SetLockTimeUs(UTILS_PLL_LOCK_TIME_US);
  LL_RCM_PLL_EnableLockGate();

  /* PLL source and dividers */
  LL_RCM_PLL_SetMainSource(LL_RCM_PLLSOURCE_XTH);
  LL_RCM_PLL0_ConfigDomain_SYS(UTILS_PLLInitStruct->PLLDM, UTILS_PLLInitStruct->PLLDN, UTILS_PLLInitStruct->PLLDP);

  /* Enable PLL0 and switch system clock to PLL0 */
  status = UTILS_EnablePLLAndSwitchSystem(pllfreq, UTILS_ClkInitStruct);

  return status;
}

/**
  * @}
  */

/**
  * @}
  */

/** @addtogroup UTILS_LL_Private_Functions
  * @{
  */

/**
  * @brief  Function to calculate the PLL0 output frequency and check the dividers and the VCO range
  * @param  PLL_InputFrequency PLL reference frequency (RCH / RCH_DIV or XTH) in Hz
  * @param  UTILS_PLLInitStruct pointer to a @ref LL_UTILS_PLLInitTypeDef structure that contains
  *                             the configuration information for the PLL.
  * @retval PLL0 output frequency in Hz, or 0 when a divider or the VCO frequency is out of range
  */
static uint32_t UTILS_GetPLLOutputFrequency(uint32_t PLL_InputFrequency,
                                            const LL_UTILS_PLLInitTypeDef *UTILS_PLLInitStruct)
{
  uint32_t vco;

  /* Check the parameters */
  assert_param(IS_LL_UTILS_PLLDM_VALUE(UTILS_PLLInitStruct->PLLDM));
  assert_param(IS_LL_UTILS_PLLDN_VALUE(UTILS_PLLInitStruct->PLLDN));
  assert_param(IS_LL_UTILS_PLLDP_VALUE(UTILS_PLLInitStruct->PLLDP));

  if (!IS_LL_UTILS_PLLDM_VALUE(UTILS_PLLInitStruct->PLLDM) ||
      !IS_LL_UTILS_PLLDN_VALUE(UTILS_PLLInitStruct->PLLDN) ||
      !IS_LL_UTILS_PLLDP_VALUE(UTILS_PLLInitStruct->PLLDP))
  {
    return 0U;
  }

  /* (fREF / DM) x DN cannot overflow while the VCO limit of 600 MHz holds */
  vco = LL_RCM_CALC_PLLVCO_FREQ(PLL_InputFrequency, UTILS_PLLInitStruct->PLLDM, UTILS_PLLInitStruct->PLLDN);
  if (!IS_LL_UTILS_PLLVCO_FREQ(vco))
  {
    return 0U;
  }

  return (vco / UTILS_PLLInitStruct->PLLDP);
}

/**
  * @brief  Function to enable PLL0 and switch system clock to PLL0
  * @param  SYSCLK_Frequency SYSCLK frequency (PLL0 output)
  * @param  UTILS_ClkInitStruct pointer to a @ref LL_UTILS_ClkInitTypeDef structure that contains
  *                             the configuration information for the BUS prescalers.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: No problem to switch system to PLL0
  *          - ERROR: A bus clock exceeds its datasheet limit, or the Flash timing cannot be set
  */
static ErrorStatus UTILS_EnablePLLAndSwitchSystem(uint32_t SYSCLK_Frequency, const LL_UTILS_ClkInitTypeDef *UTILS_ClkInitStruct)
{
  uint32_t hclk_frequency;

  assert_param(IS_LL_UTILS_SYSCLK_DIV(UTILS_ClkInitStruct->AHBCLKDivider));

  /* Calculate the new bus frequencies and check the datasheet limits */
  hclk_frequency = LL_RCM_CALC_HCLK_FREQ(SYSCLK_Frequency, UTILS_ClkInitStruct->AHBCLKDivider);
  if ((hclk_frequency > UTILS_HCLK_MAX_FREQ) ||
      (LL_RCM_CALC_PCLK0_FREQ(hclk_frequency, UTILS_ClkInitStruct->APB0CLKDivider) > UTILS_PCLK0_MAX_FREQ) ||
      (LL_RCM_CALC_PCLK1_FREQ(hclk_frequency, UTILS_ClkInitStruct->APB1CLKDivider) > UTILS_PCLK1_MAX_FREQ) ||
      (LL_RCM_CALC_PCLK2_FREQ(hclk_frequency, UTILS_ClkInitStruct->APB2CLKDivider) > UTILS_PCLK2_MAX_FREQ) ||
      (LL_RCM_CALC_PCLK3_FREQ(hclk_frequency, UTILS_ClkInitStruct->APB3CLKDivider) > UTILS_PCLK3_MAX_FREQ))
  {
    return ERROR;
  }

  /* Load the new PLL0 parameters, enable PLL0 and wait for the lock */
  LL_RCM_PLL0_ApplyConfig();
  LL_RCM_PLL0_Enable();
  while (LL_RCM_PLL0_IsReady() != 1U)
  {
    /* Wait for PLL0 ready */
  }

  /* Bus prescalers before the switch, so that no bus ever exceeds its limit */
  LL_RCM_SetAHBPrescaler(UTILS_ClkInitStruct->AHBCLKDivider);
  LL_RCM_SetAPB0Prescaler(UTILS_ClkInitStruct->APB0CLKDivider);
  LL_RCM_SetAPB1Prescaler(UTILS_ClkInitStruct->APB1CLKDivider);
  LL_RCM_SetAPB2Prescaler(UTILS_ClkInitStruct->APB2CLKDivider);
  LL_RCM_SetAPB3Prescaler(UTILS_ClkInitStruct->APB3CLKDivider);

  /* Switch the system clock to PLL0 */
  LL_RCM_SetSysClkSource(LL_RCM_SYS_CLKSOURCE_PLL0);
  while (LL_RCM_GetSysClkSource() != LL_RCM_SYS_CLKSOURCE_STATUS_PLL0)
  {
    /* Wait for the switch */
  }

  /* Flash timing for the new HCLK */
  if (LL_EFC_ConfigTimingForHCLK(hclk_frequency) != SUCCESS)
  {
    return ERROR;
  }

  /* Update SystemCoreClock variable */
  LL_SetSystemCoreClock(hclk_frequency);

  return SUCCESS;
}

/**
  * @}
  */

/**
  * @}
  */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
