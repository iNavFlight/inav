/**
  ******************************************************************************
  * @file    um324xf_ll_exti.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   EXTI LL module driver.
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
#include "um324xf_ll_exti.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (SYSCFG) && defined (GPIOA)

/** @defgroup EXTI_LL EXTI
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/* Private macros ------------------------------------------------------------*/
/** @addtogroup EXTI_LL_Private_Macros
  * @{
  */

#define IS_LL_EXTI_LINE_0_31(__VALUE__)              (((__VALUE__) & ~LL_EXTI_LINE_ALL_0_31) == 0x00000000U)

#define IS_LL_EXTI_TRIGGER(__VALUE__)                (((__VALUE__) == LL_EXTI_TRIGGER_NONE)       \
                                                   || ((__VALUE__) == LL_EXTI_TRIGGER_RISING)     \
                                                   || ((__VALUE__) == LL_EXTI_TRIGGER_FALLING)    \
                                                   || ((__VALUE__) == LL_EXTI_TRIGGER_RISING_FALLING) \
                                                   || ((__VALUE__) == LL_EXTI_TRIGGER_LEVEL_HIGH) \
                                                   || ((__VALUE__) == LL_EXTI_TRIGGER_LEVEL_LOW))

/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/
/** @defgroup EXTI_LL_Private_Functions EXTI Private Functions
  * @{
  */
static void EXTI_SetEdgeTrigger(uint32_t ExtiLine, uint32_t Both, uint32_t Rising);
/**
  * @}
  */


/* Exported functions --------------------------------------------------------*/
/** @addtogroup EXTI_LL_Exported_Functions
  * @{
  */

/** @addtogroup EXTI_LL_EF_Init
  * @{
  */

/**
  * @brief  Write the edge trigger of a set of lines absolutely.
  * @note   The unitary LL_EXTI_Enable{Rising,Falling}Trig_0_31() functions are
  *         additive on purpose: asking for the rising edge on a line that is
  *         already on the falling edge gives both edges, which is what a caller
  *         building a trigger up one call at a time wants. LL_EXTI_Init() needs
  *         the opposite - the struct says exactly one trigger, so the previous
  *         state must not leak through. Hence this private writer, which sets
  *         IS / IBE / IEV to the requested combination whatever they held.
  * @param  ExtiLine Mask of lines
  * @param  Both     1 for both edges, 0 for a single edge
  * @param  Rising   Single-edge direction: 1 rising, 0 falling (ignored when Both is 1)
  * @retval None
  */
static void EXTI_SetEdgeTrigger(uint32_t ExtiLine, uint32_t Both, uint32_t Rising)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;
  uint32_t mask;
  GPIO_TypeDef *port;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    mask = 1UL << line;
    port = LL_EXTI_GetPort(line);

    /* edge sensitive, not level sensitive */
    CLEAR_BIT(port->IS, mask);
    if (Both != 0U)
    {
      SET_BIT(port->IBE, mask);
    }
    else
    {
      CLEAR_BIT(port->IBE, mask);
      if (Rising != 0U)
      {
        SET_BIT(port->IEV, mask);
      }
      else
      {
        CLEAR_BIT(port->IEV, mask);
      }
    }
  }
}

/**
  * @brief  Initialize the EXTI registers according to the specified parameters in EXTI_InitStruct.
  * @note   The lines must already be routed to their ports (LL_SYSCFG_SetEXTISource())
  *         and the port clocks enabled. Order (UM 7.5.3): mask the lines (also
  *         when they were already enabled), trigger, clear pending, enable
  *         the interrupt; with LineCommand = DISABLE the lines are only masked.
  * @param  EXTI_InitStruct pointer to a @ref LL_EXTI_InitTypeDef structure.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: EXTI registers are initialized
  *          - ERROR: not applicable
  */
ErrorStatus LL_EXTI_Init(LL_EXTI_InitTypeDef *EXTI_InitStruct)
{
  ErrorStatus status = SUCCESS;
  uint32_t lines = EXTI_InitStruct->Line_0_31 & LL_EXTI_LINE_ALL_0_31;

  /* Check the parameters */
  assert_param(IS_LL_EXTI_LINE_0_31(EXTI_InitStruct->Line_0_31));
  assert_param(IS_FUNCTIONAL_STATE(EXTI_InitStruct->LineCommand));
  assert_param(IS_LL_EXTI_TRIGGER(EXTI_InitStruct->Trigger));

  if (lines == LL_EXTI_LINE_NONE)
  {
    return status;
  }

  if (EXTI_InitStruct->LineCommand != DISABLE)
  {
    /* UM 7.5.3: mask the lines first (they may already be enabled), then
       trigger, clear, unmask */
    LL_EXTI_DisableIT_0_31(lines);

    switch (EXTI_InitStruct->Trigger)
    {
      case LL_EXTI_TRIGGER_RISING:
        /* exactly the rising edge: written absolutely, see EXTI_SetEdgeTrigger() */
        EXTI_SetEdgeTrigger(lines, 0U, 1U);
        break;
      case LL_EXTI_TRIGGER_FALLING:
        EXTI_SetEdgeTrigger(lines, 0U, 0U);
        break;
      case LL_EXTI_TRIGGER_RISING_FALLING:
        EXTI_SetEdgeTrigger(lines, 1U, 0U);
        break;
      case LL_EXTI_TRIGGER_LEVEL_HIGH:
        LL_EXTI_EnableHighLevelTrig_0_31(lines);
        break;
      case LL_EXTI_TRIGGER_LEVEL_LOW:
        LL_EXTI_EnableLowLevelTrig_0_31(lines);
        break;
      default:
        /* LL_EXTI_TRIGGER_NONE: keep the current trigger */
        break;
    }

    /* Drop any request latched while configuring, then unmask */
    LL_EXTI_ClearFlag_0_31(lines);
    LL_EXTI_EnableIT_0_31(lines);
  }
  else
  {
    LL_EXTI_DisableIT_0_31(lines);
  }

  return status;
}

/**
  * @brief  De-initialize the EXTI lines: interrupts masked, requests cleared, trigger back to falling edge.
  * @note   Works on the ports currently routed by SYSCFG_EXTICRx (the reset routing is port A
  *         for every line); the SYSCFG routing itself is not changed.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: EXTI registers are de-initialized
  *          - ERROR: not applicable
  */
ErrorStatus LL_EXTI_DeInit(void)
{
  uint32_t line;
  uint32_t mask;
  GPIO_TypeDef *port;

  for (line = 0U; line < 16U; line++)
  {
    mask = 1U << line;
    port = LL_EXTI_GetPort(line);
    CLEAR_BIT(port->IEN, mask);
    CLEAR_BIT(port->IS, mask);
    CLEAR_BIT(port->IBE, mask);
    CLEAR_BIT(port->IEV, mask);
    WRITE_REG(port->IC, mask);
  }

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_EXTI_InitTypeDef field to default value.
  * @param  EXTI_InitStruct Pointer to a @ref LL_EXTI_InitTypeDef structure.
  * @retval None
  */
void LL_EXTI_StructInit(LL_EXTI_InitTypeDef *EXTI_InitStruct)
{
  EXTI_InitStruct->Line_0_31      = LL_EXTI_LINE_NONE;
  EXTI_InitStruct->LineCommand    = DISABLE;
  EXTI_InitStruct->Trigger        = LL_EXTI_TRIGGER_FALLING;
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

#endif /* defined (SYSCFG) && defined (GPIOA) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
