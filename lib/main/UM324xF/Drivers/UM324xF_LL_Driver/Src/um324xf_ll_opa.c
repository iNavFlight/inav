/**
  ******************************************************************************
  * @file    um324xf_ll_opa.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   OPA (operational amplifier) LL module driver.
  * @note    The analog domain at 0x40080000 must already have been brought up
  *          by SystemInit(), which performs vendor start-up writes that
  *          the manual does not document. This driver never reproduces them.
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
#include "um324xf_ll_opa.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (OPA)

/** @defgroup OPA_LL OPA
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/* Private macros ------------------------------------------------------------*/
/** @defgroup OPA_LL_Private_Macros OPA Private Macros
  * @{
  */

#define IS_LL_OPA_AMPLIFIER(__VALUE__)           (((__VALUE__) == LL_OPA_AMPLIFIER_1) \
                                               || ((__VALUE__) == LL_OPA_AMPLIFIER_2))

/* SELP 1, 2 and 5 to 7 are reserved on OPA1 */
#define IS_LL_OPA1_INPUT_POSITIVE(__VALUE__)     (((__VALUE__) == LL_OPA1_INPUT_POSITIVE_PIN) \
                                               || ((__VALUE__) == LL_OPA1_INPUT_POSITIVE_VREF1V1) \
                                               || ((__VALUE__) == LL_OPA1_INPUT_POSITIVE_ADC_MUX))

/* SELP 2, 3 and 5 to 7 are reserved on OPA2 */
#define IS_LL_OPA2_INPUT_POSITIVE(__VALUE__)     (((__VALUE__) == LL_OPA2_INPUT_POSITIVE_PIN) \
                                               || ((__VALUE__) == LL_OPA2_INPUT_POSITIVE_VREF1V1) \
                                               || ((__VALUE__) == LL_OPA2_INPUT_POSITIVE_ADC_MUX))

/* The legal set depends on which amplifier the value is meant for */
#define IS_LL_OPA_INPUT_POSITIVE(__AMP__, __VALUE__)                           \
  (((__AMP__) == LL_OPA_AMPLIFIER_1) ? IS_LL_OPA1_INPUT_POSITIVE(__VALUE__)    \
                                     : IS_LL_OPA2_INPUT_POSITIVE(__VALUE__))

/* SELN 2 and 3 are also analog ground and 4 to 6 are also nothing selected,
   so every encoding of the field has a meaning */
#define IS_LL_OPA_INPUT_NEGATIVE(__VALUE__)      (((__VALUE__) & ~OPA_CFG0_SELN) == 0U)

#define IS_LL_OPA_GAIN(__VALUE__)                (((__VALUE__) == LL_OPA_GAIN_1X) \
                                               || ((__VALUE__) == LL_OPA_GAIN_2X) \
                                               || ((__VALUE__) == LL_OPA_GAIN_4X) \
                                               || ((__VALUE__) == LL_OPA_GAIN_8X) \
                                               || ((__VALUE__) == LL_OPA_GAIN_16X) \
                                               || ((__VALUE__) == LL_OPA_GAIN_32X) \
                                               || ((__VALUE__) == LL_OPA_GAIN_64X) \
                                               || ((__VALUE__) == LL_OPA_GAIN_NONE))

#define IS_LL_OPA_FEEDBACK_RESISTOR(__VALUE__)   (((__VALUE__) == LL_OPA_FEEDBACK_RESISTOR_DISABLE) \
                                               || ((__VALUE__) == LL_OPA_FEEDBACK_RESISTOR_ENABLE))

#define IS_LL_OPA_FEEDBACK_CAPACITOR(__VALUE__)  (((__VALUE__) == LL_OPA_FEEDBACK_CAPACITOR_DISABLE) \
                                               || ((__VALUE__) == LL_OPA_FEEDBACK_CAPACITOR_ENABLE))

#define IS_LL_OPA_OUTPUT_TO_PIN(__VALUE__)       (((__VALUE__) == LL_OPA_OUTPUT_TO_PIN_DISABLE) \
                                               || ((__VALUE__) == LL_OPA_OUTPUT_TO_PIN_ENABLE))

#define IS_LL_OPA_COMPARATOR(__VALUE__)          (((__VALUE__) == LL_OPA_COMPARATOR_DISABLE) \
                                               || ((__VALUE__) == LL_OPA_COMPARATOR_ENABLE))

#define IS_LL_OPA_TRIGGER(__VALUE__)             (((__VALUE__) == LL_OPA_TRIGGER_NONE) \
                                               || ((__VALUE__) == LL_OPA_TRIGGER_BOTH_EDGES) \
                                               || ((__VALUE__) == LL_OPA_TRIGGER_FALLING) \
                                               || ((__VALUE__) == LL_OPA_TRIGGER_RISING))

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @addtogroup OPA_LL_Exported_Functions
  * @{
  */

/** @addtogroup OPA_LL_EF_Init
  * @{
  */

/**
  * @brief  Configure one amplifier according to OPA_InitStruct.
  * @note   The function walks every step of the flow the manual gives for
  *         the mode the structure describes, except the first and the last:
  *         it unlocks the analog block, writes the feedback network, the
  *         gain, the output pin connection, the comparator enable, the two
  *         input selections and the interrupt trigger. Putting the pins into
  *         analog mode belongs to the GPIO driver, and enabling the amplifier
  *         is left to @ref LL_OPA_Enable(), which is the last step of all
  *         four flows. The mode table in um324xf_ll_opa.h lists the field
  *         values each of the four modes needs.
  * @note   The amplifier is disabled first and the whole configuration then
  *         lands in a single write. The manual does not say the fields
  *         must be written while EN is 0, but all four flows put the enable
  *         last, and the alternative - the vendor HAL's dozen separate
  *         read-modify-writes on a live register - makes the amplifier step
  *         through feedback and input configurations nobody asked for.
  * @note   The stale interrupt flag is cleared before the trigger is chosen,
  *         so a level that was already present when the amplifier was last
  *         used cannot fire the handler immediately. INT is write-1-to-clear
  *         and is deliberately not carried into the
  *         configuration word.
  * @note   The positive input is checked against the amplifier it is meant
  *         for. SELP does not have the same encoding in the two registers -
  *         the 1.1 V core reference is 3 on OPA1 and 1 on OPA2, and each of
  *         those is reserved in the other (compare the OPA1 and OPA2 register descriptions) -
  *         so a value out of the wrong group is refused here rather than
  *         written. The vendor HAL has one constant for both and writes
  *         SELP = 3 to OPA2, which is a reserved encoding.
  * @note   The analog block is left unlocked on purpose. Locking it would
  *         also lock ACMP, VREF and TS, which share the unlock word.
  *         The vendor HAL re-locks after every single
  *         access.
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @param  OPA_InitStruct pointer to a @ref LL_OPA_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the amplifier is configured and left disabled
  *          - ERROR: the positive input is not one of the values
  *            the manual defines for this amplifier, so
  *            nothing was written
  */
ErrorStatus LL_OPA_Init(uint32_t Amplifier, const LL_OPA_InitTypeDef *OPA_InitStruct)
{
  /* Check the parameters */
  assert_param(IS_LL_OPA_AMPLIFIER(Amplifier));
  assert_param(IS_LL_OPA_INPUT_POSITIVE(Amplifier, OPA_InitStruct->PositiveInput));
  assert_param(IS_LL_OPA_INPUT_NEGATIVE(OPA_InitStruct->NegativeInput));
  assert_param(IS_LL_OPA_GAIN(OPA_InitStruct->Gain));
  assert_param(IS_LL_OPA_FEEDBACK_RESISTOR(OPA_InitStruct->FeedbackResistor));
  assert_param(IS_LL_OPA_FEEDBACK_CAPACITOR(OPA_InitStruct->FeedbackCapacitor));
  assert_param(IS_LL_OPA_OUTPUT_TO_PIN(OPA_InitStruct->OutputToPin));
  assert_param(IS_LL_OPA_COMPARATOR(OPA_InitStruct->ComparatorMode));
  assert_param(IS_LL_OPA_TRIGGER(OPA_InitStruct->InterruptTrigger));

  /* SELP is encoded differently in the two amplifiers, so the check has to
     know which one this is (compare the OPA1 and OPA2 register descriptions) */
  if (!IS_LL_OPA_INPUT_POSITIVE(Amplifier, OPA_InitStruct->PositiveInput))
  {
    return ERROR;
  }

  /* Step 2 of every flow: unlock the analog register block */
  LL_OPA_Unlock();

  /* Configure with the amplifier off, as the manual enables it last */
  LL_OPA_Disable(Amplifier);

  /* Drop an edge latched by a previous run before a trigger is selected */
  LL_OPA_ClearFlag_INT(Amplifier);

  /* The whole mode in one write; EN and COMPOUT are left alone, 0 is written
     to INT */
  __LL_OPA_CFG_MODIFY(Amplifier,
             OPA_CFG0_FBRESEN | OPA_CFG0_CAPEN | OPA_CFG0_OTPEN |
             OPA_CFG0_SELN | OPA_CFG0_SELP | OPA_CFG0_GAINSEL |
             OPA_CFG0_COMPEN | OPA_CFG0_INT_CFG,
             OPA_InitStruct->FeedbackResistor |
             OPA_InitStruct->FeedbackCapacitor |
             OPA_InitStruct->OutputToPin |
             OPA_InitStruct->NegativeInput |
             OPA_InitStruct->PositiveInput |
             OPA_InitStruct->Gain |
             OPA_InitStruct->ComparatorMode |
             OPA_InitStruct->InterruptTrigger);

  return SUCCESS;
}

/**
  * @brief  Put one amplifier register back into its reset state.
  * @note   The relevant sections of the manual give both OPA_CFGx a reset value of
  *         0x00000000, so unlike the rest of the analog block a plain write
  *         of zero is the correct reset: the amplifier ends up disabled, with
  *         both inputs on their pins, no internal feedback network, gain 1x,
  *         the output off the pin and the interrupt masked. Writing zero
  *         clears nothing in INT, which is write-1-to-clear, so the flag is
  *         cleared first.
  * @note   Only the selected amplifier is touched. The other one lives in its
  *         own register of the same peripheral and is left running.
  * @note   The analog block is unlocked to perform the write and deliberately
  *         left unlocked afterwards: the manual shows OPA_UNLOCK
  *         resetting to 0, but that same word gates ACMP, VREF and TS, and
  *         SystemInit() leaves it open. Call @ref LL_OPA_Lock() explicitly if
  *         the application really wants the whole analog block locked.
  * @note   If the amplifier was buffering an ADC, clear ADC_ANCTRL.OPAMP_EN
  *         of that converter as well; this driver does not
  *         write ADC registers.
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the register is back to its reset value
  *          - ERROR: not applicable
  */
ErrorStatus LL_OPA_DeInit(uint32_t Amplifier)
{
  /* Check the parameters */
  assert_param(IS_LL_OPA_AMPLIFIER(Amplifier));

  LL_OPA_Unlock();

  /* INT is write-1-to-clear, so zeroing the word would leave it set */
  LL_OPA_ClearFlag_INT(Amplifier);

  /* Reset value of OPA_CFGx */
  WRITE_REG(__LL_OPA_CFG_REG(Amplifier), OPA_CFG_RESET_VALUE);

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_OPA_InitTypeDef field to a default value.
  * @note   The default is the unity buffer of the manual's follower flow: internal
  *         feedback resistor and capacitor in, output on the pin, gain 1x,
  *         comparator function off, both inputs on their pins and no
  *         interrupt. That is a usable amplifier, and it is NOT the reset
  *         state of the register: OPA_CFG0 resets FBRESEN, CAPEN and
  *         OTPEN to 0, while the follower flow sets all three (step 3).
  * @note   The positive input default is the amplifier pin, which is SELP = 0
  *         in both registers, so the structure can be handed to either
  *         amplifier. Any other positive input has to be taken from the group
  *         that matches - see @ref LL_OPA_SetPositiveInput().
  * @param  OPA_InitStruct pointer to a @ref LL_OPA_InitTypeDef structure
  * @retval None
  */
void LL_OPA_StructInit(LL_OPA_InitTypeDef *OPA_InitStruct)
{
  OPA_InitStruct->PositiveInput     = LL_OPA1_INPUT_POSITIVE_PIN;
  OPA_InitStruct->NegativeInput     = LL_OPA_INPUT_NEGATIVE_PIN;
  OPA_InitStruct->Gain              = LL_OPA_GAIN_1X;
  OPA_InitStruct->FeedbackResistor  = LL_OPA_FEEDBACK_RESISTOR_ENABLE;
  OPA_InitStruct->FeedbackCapacitor = LL_OPA_FEEDBACK_CAPACITOR_ENABLE;
  OPA_InitStruct->OutputToPin       = LL_OPA_OUTPUT_TO_PIN_ENABLE;
  OPA_InitStruct->ComparatorMode    = LL_OPA_COMPARATOR_DISABLE;
  OPA_InitStruct->InterruptTrigger  = LL_OPA_TRIGGER_NONE;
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

#endif /* defined (OPA) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
