/**
  ******************************************************************************
  * @file    um324xf_ll_utils.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of UTILS LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL UTILS driver contains a set of generic APIs that can be used by user:
      (+) Device unique ID access
      (+) Timebase configuration (SysTick) and blocking millisecond delay
      (+) System clock configuration through PLL0 fed by RCH or XTH, with the
          Flash timing, the bus prescalers and SystemCoreClock kept consistent

    [..]
    UM324xF specifics:
      (+) PLL0 output = fREF x DN / (DM x DP) with fREF = RCH / RCH_DIV or XTH;
          fREF x DN / DM (VCO) must stay within 300..600 MHz.
          DM, DN and DP are raw register values.
      (+) Clock limits: HCLK 336 MHz (the datasheet lists 288 MHz; 336 MHz is
          confirmed by the vendor). The APB limits keep the datasheet ratios:
          PCLK0 = HCLK / 2 (168 MHz), PCLK1 = PCLK2 = HCLK (336 MHz),
          PCLK3 = HCLK / 4 (84 MHz).
      (+) LL_PLL_ConfigSystemClock_RCH() / _XTH() unlock RCM (left unlocked)
          and start with LL_RCM_DeInit(): call them before setting up
          peripheral kernel clocks.
      (+) The Flash timing (EFC_TIME) is set for the maximum HCLK before the
          clock change and for the new HCLK after it (LL_EFC_ConfigTimingForHCLK()).
      (+) The SysTick can only be clocked by HCLK on this device.
      (+) um324xf_ll_utils.c needs USE_FULL_LL_DRIVER: it uses
          LL_RCM_DeInit() and LL_EFC_ConfigTimingForHCLK() from
          um324xf_ll_rcm.c and um324xf_ll_efc.c.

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
#ifndef UM324XF_LL_UTILS_H
#define UM324XF_LL_UTILS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

/** @defgroup UTILS_LL UTILS
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/

/* Private constants ---------------------------------------------------------*/
/** @defgroup UTILS_LL_Private_Constants UTILS Private Constants
  * @{
  */

/* Max delay can be used in LL_mDelay */
#define LL_MAX_DELAY                  0xFFFFFFFFU

/**
  * @brief Unique device ID register base address (128 bits, 4 words)
  */
#define UID_BASE_ADDRESS              UID_BASE

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup UTILS_LL_Private_Macros UTILS Private Macros
  * @{
  */
/**
  * @}
  */
/* Exported types ------------------------------------------------------------*/
/** @defgroup UTILS_LL_ES_INIT UTILS Exported structures
  * @{
  */
/**
  * @brief  UTILS PLL structure definition
  */
typedef struct
{
  uint32_t PLLDM;   /*!< Reference divider (raw register value, 1..63).
                         PLL0 VCO = fREF x PLLDN / PLLDM must stay within 300..600 MHz.

                         This feature can be modified afterwards using unitary function
                         @ref LL_RCM_PLL0_ConfigDomain_SYS(). */

  uint32_t PLLDN;   /*!< Feedback divider (raw register value, 16..1023).

                         This feature can be modified afterwards using unitary function
                         @ref LL_RCM_PLL0_ConfigDomain_SYS(). */

  uint32_t PLLDP;   /*!< Post divider (raw register value, 1..7): SYSCLK = VCO / PLLDP.

                         This feature can be modified afterwards using unitary function
                         @ref LL_RCM_PLL0_ConfigDomain_SYS(). */
} LL_UTILS_PLLInitTypeDef;

/**
  * @brief  UTILS System, AHB and APB buses clock configuration structure definition
  */
typedef struct
{
  uint32_t AHBCLKDivider;         /*!< The AHB clock (HCLK) divider. This clock is derived from the system clock (SYSCLK).
                                       This parameter can be a value of @ref RCM_LL_EC_SYSCLK_DIV

                                       This feature can be modified afterwards using unitary function
                                       @ref LL_RCM_SetAHBPrescaler(). */

  uint32_t APB0CLKDivider;        /*!< The APB0 clock (PCLK0) divider. This clock is derived from the AHB clock (HCLK).
                                       This parameter can be a value of @ref RCM_LL_EC_APB0_DIV

                                       This feature can be modified afterwards using unitary function
                                       @ref LL_RCM_SetAPB0Prescaler(). */

  uint32_t APB1CLKDivider;        /*!< The APB1 clock (PCLK1) divider. This clock is derived from the AHB clock (HCLK).
                                       This parameter can be a value of @ref RCM_LL_EC_APB1_DIV

                                       This feature can be modified afterwards using unitary function
                                       @ref LL_RCM_SetAPB1Prescaler(). */

  uint32_t APB2CLKDivider;        /*!< The APB2 clock (PCLK2) divider. This clock is derived from the AHB clock (HCLK).
                                       This parameter can be a value of @ref RCM_LL_EC_APB2_DIV

                                       This feature can be modified afterwards using unitary function
                                       @ref LL_RCM_SetAPB2Prescaler(). */

  uint32_t APB3CLKDivider;        /*!< The APB3 clock (PCLK3) divider. This clock is derived from the AHB clock (HCLK).
                                       This parameter can be a value of @ref RCM_LL_EC_APB3_DIV

                                       This feature can be modified afterwards using unitary function
                                       @ref LL_RCM_SetAPB3Prescaler(). */
} LL_UTILS_ClkInitTypeDef;

/**
  * @}
  */

/* Exported constants --------------------------------------------------------*/
/**
  * @brief  Timeout value meaning "no timeout": the wait polls until the
  *         condition is met. Any other value is a poll budget (0 = check once).
  */
#ifndef LL_WAIT_FOREVER
#define LL_WAIT_FOREVER                    0xFFFFFFFFUL
#endif

/** @defgroup UTILS_LL_Exported_Constants UTILS Exported Constants
  * @{
  */

/** @defgroup UTILS_EC_XTH_BYPASS XTH Bypass activation
  * @{
  */
#define LL_UTILS_XTHBYPASS_OFF        0x00000000U       /*!< XTH bypass not activated: a crystal is connected */
#define LL_UTILS_XTHBYPASS_ON         0x00000001U       /*!< XTH bypass activated: an external clock is fed on the pin */
/**
  * @}
  */

/** @defgroup UTILS_EC_CLOCK_LIMITS Clock limits
  * @note   336 MHz is the vendor's maximum (the datasheet lists 288 MHz); the APB
  *         limits keep the datasheet's HCLK ratios.
  * @{
  */
#define UTILS_HCLK_MAX_FREQ           336000000U                /*!< Maximum AHB / CPU frequency */
#define UTILS_PCLK0_MAX_FREQ          (UTILS_HCLK_MAX_FREQ / 2U) /*!< Maximum APB0 frequency: 168 MHz */
#define UTILS_PCLK1_MAX_FREQ          UTILS_HCLK_MAX_FREQ       /*!< Maximum APB1 frequency: 336 MHz */
#define UTILS_PCLK2_MAX_FREQ          UTILS_HCLK_MAX_FREQ       /*!< Maximum APB2 frequency: 336 MHz */
#define UTILS_PCLK3_MAX_FREQ          (UTILS_HCLK_MAX_FREQ / 4U) /*!< Maximum APB3 frequency: 84 MHz */
#define UTILS_PLLVCO_MIN_FREQ         300000000U        /*!< Minimum PLL0 VCO frequency (fREF x DN / DM) */
#define UTILS_PLLVCO_MAX_FREQ         600000000U        /*!< Maximum PLL0 VCO frequency */
#define UTILS_XTH_MIN_FREQ            1000000U          /*!< Minimum XTH crystal frequency (RCM_CR0.XTH_SF range) */
#define UTILS_XTH_MAX_FREQ            48000000U         /*!< Maximum XTH crystal frequency */
#define UTILS_PLL_LOCK_TIME_US        500U              /*!< PLL lock time (PLL_LT reset value = 500 us) */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/

/* Exported functions --------------------------------------------------------*/
/** @defgroup UTILS_LL_Exported_Functions UTILS Exported Functions
  * @{
  */

/** @defgroup UTILS_EF_DEVICE_ELECTRONIC_SIGNATURE DEVICE ELECTRONIC SIGNATURE
  * @{
  */

/**
  * @brief  Get Word0 of the unique device identifier (UID based on 128 bits)
  * @note   The byte meaning of the UID is not described in the manual.
  * @retval UID[31:0]
  */
__STATIC_INLINE uint32_t LL_GetUID_Word0(void)
{
  return (uint32_t)(READ_REG(*((__IO uint32_t *)UID_BASE_ADDRESS)));
}

/**
  * @brief  Get Word1 of the unique device identifier (UID based on 128 bits)
  * @retval UID[63:32]
  */
__STATIC_INLINE uint32_t LL_GetUID_Word1(void)
{
  return (uint32_t)(READ_REG(*((__IO uint32_t *)(UID_BASE_ADDRESS + 4U))));
}

/**
  * @brief  Get Word2 of the unique device identifier (UID based on 128 bits)
  * @retval UID[95:64]
  */
__STATIC_INLINE uint32_t LL_GetUID_Word2(void)
{
  return (uint32_t)(READ_REG(*((__IO uint32_t *)(UID_BASE_ADDRESS + 8U))));
}

/**
  * @brief  Get Word3 of the unique device identifier (UID based on 128 bits)
  * @retval UID[127:96]
  */
__STATIC_INLINE uint32_t LL_GetUID_Word3(void)
{
  return (uint32_t)(READ_REG(*((__IO uint32_t *)(UID_BASE_ADDRESS + 12U))));
}

/**
  * @}
  */

/** @defgroup UTILS_LL_EF_DELAY DELAY
  * @{
  */

/**
  * @brief  This function configures the Cortex-M SysTick source of the time base.
  * @param  HCLKFrequency HCLK frequency in Hz (can be calculated thanks to RCM helper macro)
  * @note   When a RTOS is used, it is recommended to avoid changing the SysTick
  *         configuration by calling this function, for a delay use rather osDelay RTOS service.
  * @note   The SysTick of the UM324xF is always clocked by HCLK (CLKSOURCE = 1).
  * @param  Ticks Number of ticks
  * @retval None
  */
__STATIC_INLINE void LL_InitTick(uint32_t HCLKFrequency, uint32_t Ticks)
{
  /* Configure the SysTick to have interrupt in 1ms time base */
  SysTick->LOAD  = (uint32_t)((HCLKFrequency / Ticks) - 1UL);  /* set reload register */
  SysTick->VAL   = 0UL;                                       /* Load the SysTick Counter Value */
  SysTick->CTRL  = SysTick_CTRL_CLKSOURCE_Msk |
                   SysTick_CTRL_ENABLE_Msk;                   /* Enable the Systick Timer */
}

void        LL_Init1msTick(uint32_t HCLKFrequency);
void        LL_mDelay(uint32_t Delay);

/**
  * @}
  */

/** @defgroup UTILS_EF_SYSTEM SYSTEM
  * @{
  */

void        LL_SetSystemCoreClock(uint32_t HCLKFrequency);
ErrorStatus LL_PLL_ConfigSystemClock_RCH(uint32_t RCHDivider, LL_UTILS_PLLInitTypeDef *UTILS_PLLInitStruct,
                                         LL_UTILS_ClkInitTypeDef *UTILS_ClkInitStruct);
ErrorStatus LL_PLL_ConfigSystemClock_XTH(uint32_t XTHFrequency, uint32_t XTHBypass,
                                         uint32_t XTHFeedback, uint32_t XTHStabTime,
                                         LL_UTILS_PLLInitTypeDef *UTILS_PLLInitStruct,
                                         LL_UTILS_ClkInitTypeDef *UTILS_ClkInitStruct);

/**
  * @}
  */

/**
  * @}
  */

/**
  * @}
  */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_UTILS_H */
