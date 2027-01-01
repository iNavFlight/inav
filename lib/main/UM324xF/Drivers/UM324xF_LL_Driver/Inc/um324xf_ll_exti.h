/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_exti.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of EXTI LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL EXTI driver contains a set of generic APIs that can be used to
    configure the external interrupt lines EXTI0..EXTI15 of the UM324xF:
      (+) Interrupt enable per line, trigger selection (rising / falling /
          both edges, plus high / low level), pending flags and clearing
      (+) Init / DeInit / StructInit functions (USE_FULL_LL_DRIVER)

    [..]
    UM324xF specifics:
      (+) There is no EXTI register block. EXTI line n is pin n of ONE GPIO
          port, selected in SYSCFG_EXTICRx (LL_SYSCFG_SetEXTISource() in
          um324xf_ll_system.h), and the trigger logic lives in that port's
          GPIOx_IEN / IS / IBE / IEV / IC / RIS / MIS registers.
          Every function of this
          driver reads the routing from SYSCFG and then works on the port
          registers, so the usual sequence is kept:
              LL_AHB1_EnableClock(LL_AHB1_PERIPH_GPIOC);
              LL_GPIO_SetPinMode(GPIOC, LL_GPIO_PIN_13, LL_GPIO_MODE_INPUT);
              LL_SYSCFG_SetEXTISource(LL_SYSCFG_EXTI_PORTC, LL_SYSCFG_EXTI_LINE13);
              LL_EXTI_EnableFallingTrig_0_31(LL_EXTI_LINE_13);
              LL_EXTI_ClearFlag_0_31(LL_EXTI_LINE_13);
              LL_EXTI_EnableIT_0_31(LL_EXTI_LINE_13);
              NVIC_EnableIRQ(EXTI15_10_IRQn);
          Route the line BEFORE calling the EXTI functions: they act on the
          port currently selected in SYSCFG.
      (+) The GPIO clock of the routed port must be enabled, otherwise the
          register writes are lost.
      (+) A line always has one active trigger (the port has no "no edge"
          state): disabling the only enabled edge switches the line to the
          other edge; use LL_EXTI_DisableIT_0_31() to silence a line.
      (+) Level triggers (high / low) exist in addition to the edges; with the
          input filter off a level trigger works without clock.
      (+) No event lines, no software interrupt (SWIER) and no internal lines
          (16..31): the RTC / PMU wake-ups have their own interrupt vectors.
      (+) NVIC vectors: EXTI0..EXTI4, EXTI9_5, EXTI15_10.
      (+) The functions only visit the lines set in the mask (highest bit
          found with __CLZ), so a call for one line costs one SYSCFG read
          plus the port access of that line. Change a trigger while the line
          is disabled, then clear the flag before enabling it (UM 7.5.3);
          LL_EXTI_Init() does so.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_EXTI_H
#define UM324XF_LL_EXTI_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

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
/* Private Macros ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup EXTI_LL_Private_Macros EXTI Private Macros
  * @{
  */
/**
  * @}
  */
#endif /*USE_FULL_LL_DRIVER*/

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup EXTI_LL_ES_INIT EXTI Exported Init structure
  * @{
  */
typedef struct
{

  uint32_t Line_0_31;           /*!< Specifies the EXTI lines to be enabled or disabled for Lines in range 0 to 15
                                     This parameter can be any combination of @ref EXTI_LL_EC_LINE */

  FunctionalState LineCommand;  /*!< Specifies the new state of the selected EXTI lines.
                                     This parameter can be set either to ENABLE or DISABLE */

  uint8_t Trigger;              /*!< Specifies the trigger signal active edge / level for the EXTI lines.
                                     This parameter can be a value of @ref EXTI_LL_EC_TRIGGER. */
} LL_EXTI_InitTypeDef;

/**
  * @}
  */
#endif /*USE_FULL_LL_DRIVER*/

/* Exported constants --------------------------------------------------------*/
/** @defgroup EXTI_LL_Exported_Constants EXTI Exported Constants
  * @{
  */

/** @defgroup EXTI_LL_EC_LINE LINE
  * @{
  */
#define LL_EXTI_LINE_0                 (1U << 0U)    /*!< Extended line 0 */
#define LL_EXTI_LINE_1                 (1U << 1U)    /*!< Extended line 1 */
#define LL_EXTI_LINE_2                 (1U << 2U)    /*!< Extended line 2 */
#define LL_EXTI_LINE_3                 (1U << 3U)    /*!< Extended line 3 */
#define LL_EXTI_LINE_4                 (1U << 4U)    /*!< Extended line 4 */
#define LL_EXTI_LINE_5                 (1U << 5U)    /*!< Extended line 5 */
#define LL_EXTI_LINE_6                 (1U << 6U)    /*!< Extended line 6 */
#define LL_EXTI_LINE_7                 (1U << 7U)    /*!< Extended line 7 */
#define LL_EXTI_LINE_8                 (1U << 8U)    /*!< Extended line 8 */
#define LL_EXTI_LINE_9                 (1U << 9U)    /*!< Extended line 9 */
#define LL_EXTI_LINE_10                (1U << 10U)   /*!< Extended line 10 */
#define LL_EXTI_LINE_11                (1U << 11U)   /*!< Extended line 11 */
#define LL_EXTI_LINE_12                (1U << 12U)   /*!< Extended line 12 */
#define LL_EXTI_LINE_13                (1U << 13U)   /*!< Extended line 13 */
#define LL_EXTI_LINE_14                (1U << 14U)   /*!< Extended line 14 */
#define LL_EXTI_LINE_15                (1U << 15U)   /*!< Extended line 15 */
#define LL_EXTI_LINE_ALL_0_31          0x0000FFFFU   /*!< All Extended lines 0..15 */

#define LL_EXTI_LINE_NONE              0x00000000U   /*!< None Extended line */

/**
  * @}
  */
#if defined(USE_FULL_LL_DRIVER)

/** @defgroup EXTI_LL_EC_TRIGGER Edge Trigger
  * @{
  */
#define LL_EXTI_TRIGGER_NONE            ((uint8_t)0x00U) /*!< No trigger change: the line keeps its current trigger */
#define LL_EXTI_TRIGGER_RISING          ((uint8_t)0x01U) /*!< Trigger Rising Edge */
#define LL_EXTI_TRIGGER_FALLING         ((uint8_t)0x02U) /*!< Trigger Falling Edge */
#define LL_EXTI_TRIGGER_RISING_FALLING  ((uint8_t)0x03U) /*!< Trigger Rising and Falling Edge */
#define LL_EXTI_TRIGGER_LEVEL_HIGH      ((uint8_t)0x04U) /*!< Trigger High Level */
#define LL_EXTI_TRIGGER_LEVEL_LOW       ((uint8_t)0x05U) /*!< Trigger Low Level */
/**
  * @}
  */

#endif /*USE_FULL_LL_DRIVER*/

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup EXTI_LL_Exported_Macros EXTI Exported Macros
  * @{
  */

/** @defgroup EXTI_LL_EM_Port Routed port
  * @{
  */

/**
  * @brief  Return the GPIO port routed to an EXTI line by SYSCFG_EXTICRx
  * @note   Port codes 0..4 are GPIOA..GPIOE (0x400 apart), 7 is GPIOH; the
  *         reserved codes 5, 6 and 8..15 are mapped to GPIOA so that a
  *         misconfigured line never dereferences a wild address.
  * @rmtoll EXTICR0..3   EXTIx         LL_EXTI_GetPort
  * @param  Line One EXTI line index (0..15), not a mask
  * @retval GPIO_TypeDef pointer of the routed port
  */
__STATIC_INLINE GPIO_TypeDef *LL_EXTI_GetPort(uint32_t Line)
{
  uint32_t code = (READ_REG(SYSCFG->EXTICR[Line >> 2U]) >> ((Line & 0x3U) << 2U)) & 0xFU;

  if (code == 0x7U)
  {
    return GPIOH;
  }
  if (code > 0x4U)
  {
    code = 0U;
  }
  return (GPIO_TypeDef *)(GPIOA_BASE + (code * (GPIOB_BASE - GPIOA_BASE)));
}

/**
  * @brief  Return the highest line of a non-empty line mask and remove it
  *         from the mask (used to visit only the lines set in a mask).
  * @param  Lines Pointer to the remaining line mask (must not be 0)
  * @retval Line index (0..15)
  */
__STATIC_INLINE uint32_t LL_EXTI_NextLine(uint32_t *Lines)
{
  uint32_t line = 31U - (uint32_t)__CLZ(*Lines);

  *Lines &= ~(1U << line);
  return line;
}

/**
  * @}
  */

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup EXTI_LL_Exported_Functions EXTI Exported Functions
  * @{
  */
/** @defgroup EXTI_LL_EF_IT_Management IT_Management
  * @{
  */

/**
  * @brief  Enable ExtiLine Interrupt request for Lines in range 0 to 15
  * @note   Clear stale requests with LL_EXTI_ClearFlag_0_31() first.
  * @rmtoll GPIOx_IEN    IENy          LL_EXTI_EnableIT_0_31
  * @param  ExtiLine This parameter can be one of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval None
  */
__STATIC_INLINE void LL_EXTI_EnableIT_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    SET_BIT(LL_EXTI_GetPort(line)->IEN, 1U << line);
  }
}

/**
  * @brief  Disable ExtiLine Interrupt request for Lines in range 0 to 15
  * @rmtoll GPIOx_IEN    IENy          LL_EXTI_DisableIT_0_31
  * @param  ExtiLine This parameter can be one of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval None
  */
__STATIC_INLINE void LL_EXTI_DisableIT_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    CLEAR_BIT(LL_EXTI_GetPort(line)->IEN, 1U << line);
  }
}

/**
  * @brief  Indicate if ExtiLine Interrupt request is enabled for Lines in range 0 to 15
  * @rmtoll GPIOx_IEN    IENy          LL_EXTI_IsEnabledIT_0_31
  * @param  ExtiLine This parameter can be one of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval State of bit (1 or 0): 1 when every line of the mask is enabled.
  */
__STATIC_INLINE uint32_t LL_EXTI_IsEnabledIT_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    if (READ_BIT(LL_EXTI_GetPort(line)->IEN, 1U << line) == 0U)
    {
      return 0UL;
    }
  }
  return ((ExtiLine & LL_EXTI_LINE_ALL_0_31) != 0U) ? 1UL : 0UL;
}

/**
  * @}
  */

/** @defgroup EXTI_LL_EF_Trigger_Management Trigger_Management
  * @{
  */

/**
  * @brief  Enable ExtiLine Rising Edge Trigger for Lines in range 0 to 15
  * @note   If the falling edge is already enabled, both edges become active
  *         (GPIOx_IBE); otherwise the line is set to rising edge only. Level
  *         mode is left.
  * @rmtoll GPIOx_IS     ISy           LL_EXTI_EnableRisingTrig_0_31\n
  *         GPIOx_IBE    IBEy          LL_EXTI_EnableRisingTrig_0_31\n
  *         GPIOx_IEV    IEVy          LL_EXTI_EnableRisingTrig_0_31
  * @param  ExtiLine This parameter can be a combination of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval None
  */
__STATIC_INLINE void LL_EXTI_EnableRisingTrig_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;
  uint32_t mask;
  GPIO_TypeDef *port;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    mask = 1U << line;
    port = LL_EXTI_GetPort(line);
    if (READ_BIT(port->IS, mask) != 0U)
    {
      /* level mode: switch to rising edge only */
      CLEAR_BIT(port->IS, mask);
      CLEAR_BIT(port->IBE, mask);
      SET_BIT(port->IEV, mask);
    }
    else if ((READ_BIT(port->IBE, mask) == 0U) && (READ_BIT(port->IEV, mask) == 0U))
    {
      /* falling edge only: add the rising edge */
      SET_BIT(port->IBE, mask);
    }
    else
    {
      /* rising edge or both edges already selected: nothing to do */
    }
  }
}

/**
  * @brief  Disable ExtiLine Rising Edge Trigger for Lines in range 0 to 15
  * @note   The port always keeps one active edge: when the rising edge was the
  *         only trigger, the line is switched to the falling edge.
  * @rmtoll GPIOx_IBE    IBEy          LL_EXTI_DisableRisingTrig_0_31\n
  *         GPIOx_IEV    IEVy          LL_EXTI_DisableRisingTrig_0_31
  * @param  ExtiLine This parameter can be a combination of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval None
  */
__STATIC_INLINE void LL_EXTI_DisableRisingTrig_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;
  uint32_t mask;
  GPIO_TypeDef *port;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    mask = 1U << line;
    port = LL_EXTI_GetPort(line);
    CLEAR_BIT(port->IBE, mask);
    CLEAR_BIT(port->IEV, mask);
  }
}

/**
  * @brief  Check if rising edge trigger is enabled for Lines in range 0 to 15
  * @note   True when the line is in edge mode and either the rising edge or both edges are selected.
  * @rmtoll GPIOx_IS     ISy           LL_EXTI_IsEnabledRisingTrig_0_31\n
  *         GPIOx_IBE    IBEy          LL_EXTI_IsEnabledRisingTrig_0_31\n
  *         GPIOx_IEV    IEVy          LL_EXTI_IsEnabledRisingTrig_0_31
  * @param  ExtiLine This parameter can be one of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15 (one line)
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EXTI_IsEnabledRisingTrig_0_31(uint32_t ExtiLine)
{
  uint32_t line = POSITION_VAL(ExtiLine);
  GPIO_TypeDef *port = LL_EXTI_GetPort(line);

  if (READ_BIT(port->IS, ExtiLine) != 0U)
  {
    return 0UL;
  }
  return (((READ_BIT(port->IBE, ExtiLine) != 0U) || (READ_BIT(port->IEV, ExtiLine) != 0U)) ? 1UL : 0UL);
}

/**
  * @brief  Enable ExtiLine Falling Edge Trigger for Lines in range 0 to 15
  * @note   If the rising edge is already enabled, both edges become active
  *         (GPIOx_IBE); otherwise the line is set to falling edge only. Level
  *         mode is left.
  * @rmtoll GPIOx_IS     ISy           LL_EXTI_EnableFallingTrig_0_31\n
  *         GPIOx_IBE    IBEy          LL_EXTI_EnableFallingTrig_0_31\n
  *         GPIOx_IEV    IEVy          LL_EXTI_EnableFallingTrig_0_31
  * @param  ExtiLine This parameter can be a combination of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval None
  */
__STATIC_INLINE void LL_EXTI_EnableFallingTrig_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;
  uint32_t mask;
  GPIO_TypeDef *port;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    mask = 1U << line;
    port = LL_EXTI_GetPort(line);
    if (READ_BIT(port->IS, mask) != 0U)
    {
      /* level mode: switch to falling edge only */
      CLEAR_BIT(port->IS, mask);
      CLEAR_BIT(port->IBE, mask);
      CLEAR_BIT(port->IEV, mask);
    }
    else if ((READ_BIT(port->IBE, mask) == 0U) && (READ_BIT(port->IEV, mask) != 0U))
    {
      /* rising edge only: add the falling edge */
      SET_BIT(port->IBE, mask);
    }
    else
    {
      /* falling edge or both edges already selected: nothing to do */
    }
  }
}

/**
  * @brief  Disable ExtiLine Falling Edge Trigger for Lines in range 0 to 15
  * @note   The port always keeps one active edge: when the falling edge was
  *         the only trigger, the line is switched to the rising edge.
  * @rmtoll GPIOx_IBE    IBEy          LL_EXTI_DisableFallingTrig_0_31\n
  *         GPIOx_IEV    IEVy          LL_EXTI_DisableFallingTrig_0_31
  * @param  ExtiLine This parameter can be a combination of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval None
  */
__STATIC_INLINE void LL_EXTI_DisableFallingTrig_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;
  uint32_t mask;
  GPIO_TypeDef *port;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    mask = 1U << line;
    port = LL_EXTI_GetPort(line);
    CLEAR_BIT(port->IBE, mask);
    SET_BIT(port->IEV, mask);
  }
}

/**
  * @brief  Check if falling edge trigger is enabled for Lines in range 0 to 15
  * @note   True when the line is in edge mode and either the falling edge or both edges are selected.
  * @rmtoll GPIOx_IS     ISy           LL_EXTI_IsEnabledFallingTrig_0_31\n
  *         GPIOx_IBE    IBEy          LL_EXTI_IsEnabledFallingTrig_0_31\n
  *         GPIOx_IEV    IEVy          LL_EXTI_IsEnabledFallingTrig_0_31
  * @param  ExtiLine This parameter can be one of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15 (one line)
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EXTI_IsEnabledFallingTrig_0_31(uint32_t ExtiLine)
{
  uint32_t line = POSITION_VAL(ExtiLine);
  GPIO_TypeDef *port = LL_EXTI_GetPort(line);

  if (READ_BIT(port->IS, ExtiLine) != 0U)
  {
    return 0UL;
  }
  return (((READ_BIT(port->IBE, ExtiLine) != 0U) || (READ_BIT(port->IEV, ExtiLine) == 0U)) ? 1UL : 0UL);
}

/**
  * @brief  Select the high level as trigger for Lines in range 0 to 15
  * @note   Level triggers are specific to this device. A level request
  *         re-asserts as long as the level is present; with the input filter
  *         off it works without any clock.
  * @rmtoll GPIOx_IS     ISy           LL_EXTI_EnableHighLevelTrig_0_31\n
  *         GPIOx_IEV    IEVy          LL_EXTI_EnableHighLevelTrig_0_31
  * @param  ExtiLine This parameter can be a combination of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval None
  */
__STATIC_INLINE void LL_EXTI_EnableHighLevelTrig_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;
  uint32_t mask;
  GPIO_TypeDef *port;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    mask = 1U << line;
    port = LL_EXTI_GetPort(line);
    CLEAR_BIT(port->IBE, mask);
    SET_BIT(port->IEV, mask);
    SET_BIT(port->IS, mask);
  }
}

/**
  * @brief  Select the low level as trigger for Lines in range 0 to 15
  * @rmtoll GPIOx_IS     ISy           LL_EXTI_EnableLowLevelTrig_0_31\n
  *         GPIOx_IEV    IEVy          LL_EXTI_EnableLowLevelTrig_0_31
  * @param  ExtiLine This parameter can be a combination of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval None
  */
__STATIC_INLINE void LL_EXTI_EnableLowLevelTrig_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;
  uint32_t mask;
  GPIO_TypeDef *port;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    mask = 1U << line;
    port = LL_EXTI_GetPort(line);
    CLEAR_BIT(port->IBE, mask);
    CLEAR_BIT(port->IEV, mask);
    SET_BIT(port->IS, mask);
  }
}

/**
  * @brief  Check if a level trigger (high or low) is selected for a line
  * @rmtoll GPIOx_IS     ISy           LL_EXTI_IsEnabledLevelTrig_0_31
  * @param  ExtiLine This parameter can be one of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15 (one line)
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EXTI_IsEnabledLevelTrig_0_31(uint32_t ExtiLine)
{
  return ((READ_BIT(LL_EXTI_GetPort(POSITION_VAL(ExtiLine))->IS, ExtiLine) != 0U) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup EXTI_LL_EF_Flag_Management Flag_Management
  * @{
  */

/**
  * @brief  Check if the ExtLine Flag is set or not for Lines in range 0 to 15
  * @note   Raw status (GPIOx_RIS): set whether or not the interrupt is enabled.
  * @rmtoll GPIOx_RIS    RISy          LL_EXTI_IsActiveFlag_0_31
  * @param  ExtiLine This parameter can be a combination of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval State of bit (1 or 0): 1 when every line of the mask is pending.
  */
__STATIC_INLINE uint32_t LL_EXTI_IsActiveFlag_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    if (READ_BIT(LL_EXTI_GetPort(line)->RIS, 1U << line) == 0U)
    {
      return 0UL;
    }
  }
  return ((ExtiLine & LL_EXTI_LINE_ALL_0_31) != 0U) ? 1UL : 0UL;
}

/**
  * @brief  Read ExtLine Combination Flag for Lines in range 0 to 15
  * @note   Raw status (GPIOx_RIS) of every line of the mask, gathered from the routed ports.
  * @rmtoll GPIOx_RIS    RISy          LL_EXTI_ReadFlag_0_31
  * @param  ExtiLine This parameter can be a combination of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval @note This bit is set by hardware when the selected edge / level event arrives on the line
  */
__STATIC_INLINE uint32_t LL_EXTI_ReadFlag_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;
  uint32_t flags = 0U;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    flags |= READ_BIT(LL_EXTI_GetPort(line)->RIS, 1U << line);
  }
  return flags;
}

/**
  * @brief  Read the masked (interrupt-enabled) status of the lines, i.e. the requests that reach the NVIC
  * @rmtoll GPIOx_MIS    MISy          LL_EXTI_ReadMaskedFlag_0_31
  * @param  ExtiLine This parameter can be a combination of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval Line mask of the active interrupts
  */
__STATIC_INLINE uint32_t LL_EXTI_ReadMaskedFlag_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;
  uint32_t flags = 0U;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    flags |= READ_BIT(LL_EXTI_GetPort(line)->MIS, 1U << line);
  }
  return flags;
}

/**
  * @brief  Clear ExtLine Flags for Lines in range 0 to 15
  * @note   GPIOx_IC is write-only; a level request re-asserts while the level is present.
  * @rmtoll GPIOx_IC     ICy           LL_EXTI_ClearFlag_0_31
  * @param  ExtiLine This parameter can be a combination of the following values:
  *         @arg @ref LL_EXTI_LINE_0 .. @ref LL_EXTI_LINE_15
  *         @arg @ref LL_EXTI_LINE_ALL_0_31
  * @retval None
  */
__STATIC_INLINE void LL_EXTI_ClearFlag_0_31(uint32_t ExtiLine)
{
  uint32_t line;
  uint32_t lines = ExtiLine & LL_EXTI_LINE_ALL_0_31;

  while (lines != 0U)
  {
    line = LL_EXTI_NextLine(&lines);
    WRITE_REG(LL_EXTI_GetPort(line)->IC, 1U << line);
  }
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup EXTI_LL_EF_Init Initialization and de-initialization functions
  * @{
  */

ErrorStatus LL_EXTI_Init(LL_EXTI_InitTypeDef *EXTI_InitStruct);
ErrorStatus LL_EXTI_DeInit(void);
void        LL_EXTI_StructInit(LL_EXTI_InitTypeDef *EXTI_InitStruct);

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

#endif /* defined (SYSCFG) && defined (GPIOA) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_EXTI_H */
