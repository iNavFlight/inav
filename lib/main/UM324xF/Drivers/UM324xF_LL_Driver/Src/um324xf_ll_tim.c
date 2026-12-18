/**
  ******************************************************************************
  * @file    um324xf_ll_tim.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   TIM LL module driver.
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
#include "um324xf_ll_tim.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (TIM1) || defined (TIM2) || defined (TIM3) || defined (TIM4) || \
    defined (TIM5) || defined (TIM6) || defined (TIM7) || defined (TIM8) || \
    defined (TIM9) || defined (TIM10) || defined (TIM11) || defined (TIM12) || \
    defined (TIM13) || defined (TIM14)

/** @defgroup TIM_LL TIM
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @addtogroup TIM_LL_Private_Constants
  * @{
  */

/* Reset values of the timer registers, as the manual lists them:
   every register of every instance resets to
   0x00000000, including TIM_BDTR - so MOE starts clear and the advanced timers
   come out of reset with their outputs disabled. */
#define TIM_REGISTER_RESET_VALUE           0x00000000U

/* Mask of the TIM_BDTR fields LL_TIM_BDTR_Init() owns; MOE is left alone. */
#define TIM_BDTR_INIT_MASK                 (TIM_BDTR_DTG | TIM_BDTR_LOCK | TIM_BDTR_OSSI | \
                                            TIM_BDTR_OSSR | TIM_BDTR_BKE | TIM_BDTR_BKP | \
                                            TIM_BDTR_AOE)

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @addtogroup TIM_LL_Private_Macros
  * @{
  */

#define IS_LL_TIM_CHANNEL(__VALUE__)             ((__VALUE__) <= LL_TIM_CHANNEL_CH4)

#define IS_LL_TIM_PRESCALER(__VALUE__)           ((__VALUE__) <= LL_TIM_MAX_PRESCALER)

/* No IS_LL_TIM_AUTORELOAD() and no IS_LL_TIM_COMPARE(). TIM_ARR and TIM_CCRx
   are 32 bits wide on all fourteen instances of this part (see the header
   banner), so LL_TIM_MAX_AUTORELOAD and LL_TIM_MAX_COMPARE are both
   0xFFFFFFFF and a uint32_t cannot fail the test: "x <= 0xFFFFFFFFU" is always
   true, and armclang says so (warning #186-D). The two constants stay in the
   header because the @param documentation names them; there is simply nothing
   left to assert. IS_LL_TIM_PRESCALER (0xFFFF), IS_LL_TIM_REPETITION (0xFF)
   and IS_LL_TIM_DEADTIME (0xFF) are real checks and are kept. */

#define IS_LL_TIM_REPETITION(__VALUE__)          ((__VALUE__) <= LL_TIM_MAX_REPETITION)

#define IS_LL_TIM_DEADTIME(__VALUE__)            ((__VALUE__) <= LL_TIM_MAX_DEADTIME)

#define IS_LL_TIM_COUNTERMODE(__VALUE__)         (((__VALUE__) == LL_TIM_COUNTERMODE_UP) \
                                               || ((__VALUE__) == LL_TIM_COUNTERMODE_DOWN) \
                                               || ((__VALUE__) == LL_TIM_COUNTERMODE_CENTER_UP) \
                                               || ((__VALUE__) == LL_TIM_COUNTERMODE_CENTER_DOWN) \
                                               || ((__VALUE__) == LL_TIM_COUNTERMODE_CENTER_UP_DOWN))

#define IS_LL_TIM_CLOCKDIVISION(__VALUE__)       (((__VALUE__) == LL_TIM_CLOCKDIVISION_DIV1) \
                                               || ((__VALUE__) == LL_TIM_CLOCKDIVISION_DIV2) \
                                               || ((__VALUE__) == LL_TIM_CLOCKDIVISION_DIV4))

#define IS_LL_TIM_OCMODE(__VALUE__)              (((__VALUE__) == LL_TIM_OCMODE_FROZEN) \
                                               || ((__VALUE__) == LL_TIM_OCMODE_ACTIVE) \
                                               || ((__VALUE__) == LL_TIM_OCMODE_INACTIVE) \
                                               || ((__VALUE__) == LL_TIM_OCMODE_TOGGLE) \
                                               || ((__VALUE__) == LL_TIM_OCMODE_FORCED_INACTIVE) \
                                               || ((__VALUE__) == LL_TIM_OCMODE_FORCED_ACTIVE) \
                                               || ((__VALUE__) == LL_TIM_OCMODE_PWM1) \
                                               || ((__VALUE__) == LL_TIM_OCMODE_PWM2))

#define IS_LL_TIM_OCSTATE(__VALUE__)             (((__VALUE__) == LL_TIM_OCSTATE_DISABLE) \
                                               || ((__VALUE__) == LL_TIM_OCSTATE_ENABLE))

#define IS_LL_TIM_OCPOLARITY(__VALUE__)          (((__VALUE__) == LL_TIM_OCPOLARITY_HIGH) \
                                               || ((__VALUE__) == LL_TIM_OCPOLARITY_LOW))

#define IS_LL_TIM_OCIDLESTATE(__VALUE__)         (((__VALUE__) == LL_TIM_OCIDLESTATE_LOW) \
                                               || ((__VALUE__) == LL_TIM_OCIDLESTATE_HIGH))

#define IS_LL_TIM_ACTIVEINPUT(__VALUE__)         (((__VALUE__) == LL_TIM_ACTIVEINPUT_DIRECTTI) \
                                               || ((__VALUE__) == LL_TIM_ACTIVEINPUT_INDIRECTTI) \
                                               || ((__VALUE__) == LL_TIM_ACTIVEINPUT_TRC))

#define IS_LL_TIM_ICPSC(__VALUE__)               (((__VALUE__) == LL_TIM_ICPSC_DIV1) \
                                               || ((__VALUE__) == LL_TIM_ICPSC_DIV2) \
                                               || ((__VALUE__) == LL_TIM_ICPSC_DIV4) \
                                               || ((__VALUE__) == LL_TIM_ICPSC_DIV8))

#define IS_LL_TIM_IC_FILTER(__VALUE__)           (((__VALUE__) & ~((uint32_t)TIM_CCMR1_IC1F)) == 0U)

#define IS_LL_TIM_IC_POLARITY(__VALUE__)         (((__VALUE__) == LL_TIM_IC_POLARITY_RISING) \
                                               || ((__VALUE__) == LL_TIM_IC_POLARITY_FALLING) \
                                               || ((__VALUE__) == LL_TIM_IC_POLARITY_BOTHEDGE))

#define IS_LL_TIM_ENCODER_POLARITY(__VALUE__)    (((__VALUE__) == LL_TIM_IC_POLARITY_RISING) \
                                               || ((__VALUE__) == LL_TIM_IC_POLARITY_FALLING))

#define IS_LL_TIM_ENCODERMODE(__VALUE__)         (((__VALUE__) == LL_TIM_ENCODERMODE_X2_TI1) \
                                               || ((__VALUE__) == LL_TIM_ENCODERMODE_X2_TI2) \
                                               || ((__VALUE__) == LL_TIM_ENCODERMODE_X4_TI12))

#define IS_LL_TIM_OSSR(__VALUE__)                (((__VALUE__) == LL_TIM_OSSR_DISABLE) \
                                               || ((__VALUE__) == LL_TIM_OSSR_ENABLE))

#define IS_LL_TIM_OSSI(__VALUE__)                (((__VALUE__) == LL_TIM_OSSI_DISABLE) \
                                               || ((__VALUE__) == LL_TIM_OSSI_ENABLE))

#define IS_LL_TIM_LOCKLEVEL(__VALUE__)           (((__VALUE__) == LL_TIM_LOCKLEVEL_OFF) \
                                               || ((__VALUE__) == LL_TIM_LOCKLEVEL_1) \
                                               || ((__VALUE__) == LL_TIM_LOCKLEVEL_2) \
                                               || ((__VALUE__) == LL_TIM_LOCKLEVEL_3))

#define IS_LL_TIM_BREAK_STATE(__VALUE__)         (((__VALUE__) == LL_TIM_BREAK_DISABLE) \
                                               || ((__VALUE__) == LL_TIM_BREAK_ENABLE))

#define IS_LL_TIM_BREAK_POLARITY(__VALUE__)      (((__VALUE__) == LL_TIM_BREAK_POLARITY_LOW) \
                                               || ((__VALUE__) == LL_TIM_BREAK_POLARITY_HIGH))

#define IS_LL_TIM_AUTOMATICOUTPUT(__VALUE__)     (((__VALUE__) == LL_TIM_AUTOMATICOUTPUT_DISABLE) \
                                               || ((__VALUE__) == LL_TIM_AUTOMATICOUTPUT_ENABLE))

/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/
/** @defgroup TIM_LL_Private_Functions TIM Private Functions
  * @{
  */
static void TIM_ResetChannels(TIM_TypeDef *TIMx);
static ErrorStatus TIM_BothEdge_Check(const TIM_TypeDef *TIMx, uint32_t Channel);
static void TIM_BothEdge_Route(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t ICFilter);
static void TIM_BothEdge_Select(TIM_TypeDef *TIMx);
/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @addtogroup TIM_LL_Exported_Functions
  * @{
  */

/** @addtogroup TIM_LL_EF_Init
  * @{
  */

/**
  * @brief  Put every capture/compare register of a timer back to its reset
  *         value.
  * @note   TIM_CCER goes first: the manual only lets CCxS be written
  *         while the channel is disabled, and the same write drops the
  *         complementary outputs.
  * @param  TIMx Timer instance, which must have capture/compare channels
  * @retval None
  */
static void TIM_ResetChannels(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->CCER, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->CCMR1, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->CCMR2, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->CCR1, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->CCR2, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->CCR3, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->CCR4, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->DCR, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->DMAR, TIM_REGISTER_RESET_VALUE);
}

/**
  * @brief  Tell whether @p Channel of @p TIMx can capture both edges through
  *         the trigger path (TS = TI1F_ED, CCxS = TRC).
  * @note   Refused: channel 4 (its pin is outside the CH1 ^ CH2 ^ CH3
  *         exclusive-or and no trigger source carries it); a slave-mode
  *         controller that is running (SMS != 000), because the route has to
  *         write TS twice and TS is only writable with SMS = 000 (manual,
  *         TIM_SMCR.TS) - set the route up first, the slave mode afterwards;
  *         and, for channels 2 and 3, a channel 1 that is enabled, because
  *         channel 1 becomes the holder of the filter.
  * @param  TIMx Timer instance with capture/compare channels
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval SUCCESS when the route can be set up, ERROR otherwise
  */
static ErrorStatus TIM_BothEdge_Check(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  if (Channel > LL_TIM_CHANNEL_CH3)
  {
    return ERROR;
  }

  if (LL_TIM_GetSlaveMode(TIMx) != LL_TIM_SLAVEMODE_DISABLED)
  {
    return ERROR;
  }

  if ((Channel != LL_TIM_CHANNEL_CH1)
      && (LL_TIM_CC_IsEnabledChannel(TIMx, LL_TIM_CHANNEL_CH1) != 0U))
  {
    return ERROR;
  }

  return SUCCESS;
}

/**
  * @brief  First half of the both-edge route: make CCxS = TRC writable and
  *         route the pin of @p Channel to TI1.
  * @note   Measured on TIM4 (2026-10-09): a write of CCxS = 11 is IGNORED -
  *         the field keeps its old value while the other bits of the same
  *         write land - as long as TS selects TI1F_ED, TI1FP1 or ETRF, and
  *         it is accepted while TS selects ITR0 or ITR3. Read back again on
  *         all twelve timers with channels (2026-10-16): accepted under ITR0,
  *         ITR1, ITR2 and ITR3, ignored under TI1F_ED and TI2FP2 as well.
  *         Once written, the field survives a later change of TS. So this function parks TS on ITR0, the caller
  *         writes the channel, and @ref TIM_BothEdge_Select() moves TS to
  *         TI1F_ED afterwards. That is also how the manual words it (18.6.6
  *         / 19.5.5: TS = 000..011, then CCxS = 11).
  * @note   Channel 1 takes TI1 from its own pin (TI1S = 0) and keeps the
  *         filter in its own IC1F, which the caller writes with the channel.
  *         Channels 2 and 3 take TI1 from the exclusive-or of the three pins
  *         (TI1S = 1) and the filter is written into IC1F here, with channel
  *         1 set to "input from TI1" so that the bits mean a filter; channel 1
  *         stays disabled and captures nothing.
  * @param  TIMx Timer instance with capture/compare channels, SMS = 000
  * @param  Channel This parameter can be one of @ref LL_TIM_CHANNEL_CH1,
  *         @ref LL_TIM_CHANNEL_CH2 or @ref LL_TIM_CHANNEL_CH3
  * @param  ICFilter This parameter can be one of @ref TIM_LL_EC_IC_FILTER
  * @retval None
  */
static void TIM_BothEdge_Route(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t ICFilter)
{
  LL_TIM_SetTriggerInput(TIMx, LL_TIM_TS_ITR0);

  if (Channel == LL_TIM_CHANNEL_CH1)
  {
    LL_TIM_IC_DisableXORCombination(TIMx);
  }
  else
  {
    LL_TIM_IC_EnableXORCombination(TIMx);
    MODIFY_REG(TIMx->CCMR1, TIM_CCMR_CHANNEL_FIELD, (LL_TIM_ACTIVEINPUT_DIRECTTI | ICFilter));
  }
}

/**
  * @brief  Second half of the both-edge route: TRC becomes TI1F_ED, both
  *         edges of the filtered TI1.
  * @note   Call it after the channel's CCxS = TRC has been written, see
  *         @ref TIM_BothEdge_Route().
  * @param  TIMx Timer instance with capture/compare channels, SMS = 000
  * @retval None
  */
static void TIM_BothEdge_Select(TIM_TypeDef *TIMx)
{
  LL_TIM_SetTriggerInput(TIMx, LL_TIM_TS_TI1F_ED);
}

/**
  * @brief  Put one timer back into its reset state.
  * @note   Every TIM register resets to 0x00000000 on every instance,
  *         so this writes zeros - but only to the
  *         registers the instance actually has. TIM6 and TIM7 have no TIM_SMCR,
  *         TIM_CCMRx, TIM_CCER, TIM_RCR, TIM_CCRx, TIM_BDTR, TIM_DCR or
  *         TIM_DMAR and those words are left untouched.
  * @note   The counter is stopped first, then the outputs are released, then
  *         the channels, so nothing is left driving a pin halfway through.
  * @note   TIM_SR is write-0-to-clear, so the flags are dropped with
  *         @ref LL_TIM_ClearFlag_ALL() rather than with a plain zero write,
  *         which would do nothing at all.
  * @warning A lock level that has already been written into TIM_BDTR survives
  *          this function: the manual makes the protected fields
  *          read-only until the peripheral is reset. When that is the case the
  *          function reports ERROR; use LL_APB2_ForceReset() /
  *          LL_APB2_ReleaseReset() from um324xf_ll_bus.h to really clear it.
  * @param  TIMx Timer instance
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: every register of the instance reads its reset value
  *          - ERROR: TIM_BDTR could not be cleared, so a lock level is engaged
  */
ErrorStatus LL_TIM_DeInit(TIM_TypeDef *TIMx)
{
  ErrorStatus status = SUCCESS;

  /* Check the parameters */
  assert_param(IS_TIM_INSTANCE(TIMx));

  /* Stop the counter before anything else is touched */
  WRITE_REG(TIMx->CR1, TIM_REGISTER_RESET_VALUE);

  /* Release the pins, then the channels */
  if (IS_TIM_BREAK_INSTANCE(TIMx))
  {
    WRITE_REG(TIMx->BDTR, TIM_REGISTER_RESET_VALUE);
    if (READ_REG(TIMx->BDTR) != TIM_REGISTER_RESET_VALUE)
    {
      /* A lock level is in force; only a peripheral reset gets rid of it */
      status = ERROR;
    }
  }

  if (IS_TIM_CC_INSTANCE(TIMx))
  {
    TIM_ResetChannels(TIMx);
    WRITE_REG(TIMx->SMCR, TIM_REGISTER_RESET_VALUE);
  }

  if (IS_TIM_REPETITION_COUNTER_INSTANCE(TIMx))
  {
    WRITE_REG(TIMx->RCR, TIM_REGISTER_RESET_VALUE);
  }

  WRITE_REG(TIMx->CR2, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->DIER, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->CNT, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->PSC, TIM_REGISTER_RESET_VALUE);
  WRITE_REG(TIMx->ARR, TIM_REGISTER_RESET_VALUE);

  /* Drop whatever the timer had already raised. Writing zeros here would set
     nothing and clear nothing: the flags are write-0-to-clear. */
  LL_TIM_ClearFlag_ALL(TIMx);

  return status;
}

/**
  * @brief  Set each @ref LL_TIM_InitTypeDef field to a default value.
  * @note   The defaults describe a free-running up-counter at the full timer
  *         clock. Only the auto-reload differs from the reset state: the reset
  *         value 0 would leave the counter nothing to count, so the structure
  *         asks for the largest period instead.
  * @param  TIM_InitStruct pointer to a @ref LL_TIM_InitTypeDef structure
  * @retval None
  */
void LL_TIM_StructInit(LL_TIM_InitTypeDef *TIM_InitStruct)
{
  TIM_InitStruct->Prescaler         = 0U;
  TIM_InitStruct->CounterMode       = LL_TIM_COUNTERMODE_UP;
  TIM_InitStruct->Autoreload        = LL_TIM_MAX_AUTORELOAD;
  TIM_InitStruct->ClockDivision     = LL_TIM_CLOCKDIVISION_DIV1;
  TIM_InitStruct->RepetitionCounter = 0U;
}

/**
  * @brief  Configure the time base of a timer from TIM_InitStruct.
  * @note   The function ends with a software update event, because TIM_PSC is
  *         always preloaded and TIM_ARR may be: without it the values just
  *         written would only reach the counter at the first overflow
  *         (step 9 of the manual's timer counting flow, step 4 of its counter start flow). The update flag that this
  *         raises is cleared afterwards, as step 5 of the counter start flow asks.
  * @note   The counter is left stopped and the interrupts left masked.
  * @param  TIMx Timer instance
  * @param  TIM_InitStruct pointer to a @ref LL_TIM_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the time base is configured
  *          - ERROR: the structure asks for something the instance does not
  *            have - a direction or a centre-aligned mode on a basic timer, a
  *            clock division on a basic timer, or a non-zero repetition counter
  *            on a timer without TIM_RCR
  */
ErrorStatus LL_TIM_Init(TIM_TypeDef *TIMx, const LL_TIM_InitTypeDef *TIM_InitStruct)
{
  uint32_t cr1_mask = 0U;
  uint32_t cr1_value = 0U;

  /* Check the parameters */
  assert_param(IS_TIM_INSTANCE(TIMx));
  assert_param(IS_LL_TIM_PRESCALER(TIM_InitStruct->Prescaler));
  assert_param(IS_LL_TIM_COUNTERMODE(TIM_InitStruct->CounterMode));
  /* Autoreload needs no check: TIM_ARR is the full 32 bits on every instance */
  assert_param(IS_LL_TIM_CLOCKDIVISION(TIM_InitStruct->ClockDivision));
  assert_param(IS_LL_TIM_REPETITION(TIM_InitStruct->RepetitionCounter));

  if ((TIM_InitStruct->CounterMode != LL_TIM_COUNTERMODE_UP)
      && (IS_TIM_COUNTER_MODE_SELECT_INSTANCE(TIMx) == 0))
  {
    return ERROR;
  }

  if ((TIM_InitStruct->ClockDivision != LL_TIM_CLOCKDIVISION_DIV1)
      && (IS_TIM_CLOCK_DIVISION_INSTANCE(TIMx) == 0))
  {
    return ERROR;
  }

  if ((TIM_InitStruct->RepetitionCounter != 0U)
      && (IS_TIM_REPETITION_COUNTER_INSTANCE(TIMx) == 0))
  {
    return ERROR;
  }

  /* Only touch the CR1 fields this instance really has */
  if (IS_TIM_COUNTER_MODE_SELECT_INSTANCE(TIMx) != 0)
  {
    cr1_mask |= (TIM_CR1_DIR | TIM_CR1_CMS);
    cr1_value |= TIM_InitStruct->CounterMode;
  }

  if (IS_TIM_CLOCK_DIVISION_INSTANCE(TIMx) != 0)
  {
    cr1_mask |= TIM_CR1_CKD;
    cr1_value |= TIM_InitStruct->ClockDivision;
  }

  if (cr1_mask != 0U)
  {
    MODIFY_REG(TIMx->CR1, cr1_mask, cr1_value);
  }

  WRITE_REG(TIMx->ARR, TIM_InitStruct->Autoreload);
  WRITE_REG(TIMx->PSC, TIM_InitStruct->Prescaler);

  if (IS_TIM_REPETITION_COUNTER_INSTANCE(TIMx) != 0)
  {
    WRITE_REG(TIMx->RCR, TIM_InitStruct->RepetitionCounter);
  }

  /* Move the preload registers into their shadows, then drop the flag that
     doing so raised */
  LL_TIM_GenerateEvent_UPDATE(TIMx);
  LL_TIM_ClearFlag_UPDATE(TIMx);

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_TIM_OC_InitTypeDef field to a default value.
  * @note   The defaults are the reset state of the registers: a frozen output
  *         that the comparison never touches, both output stages disabled,
  *         active-high polarity and a low idle level.
  * @param  TIM_OC_InitStruct pointer to a @ref LL_TIM_OC_InitTypeDef structure
  * @retval None
  */
void LL_TIM_OC_StructInit(LL_TIM_OC_InitTypeDef *TIM_OC_InitStruct)
{
  TIM_OC_InitStruct->OCMode       = LL_TIM_OCMODE_FROZEN;
  TIM_OC_InitStruct->OCState      = LL_TIM_OCSTATE_DISABLE;
  TIM_OC_InitStruct->OCNState     = LL_TIM_OCSTATE_DISABLE;
  TIM_OC_InitStruct->CompareValue = 0U;
  TIM_OC_InitStruct->OCPolarity   = LL_TIM_OCPOLARITY_HIGH;
  TIM_OC_InitStruct->OCNPolarity  = LL_TIM_OCPOLARITY_HIGH;
  TIM_OC_InitStruct->OCIdleState  = LL_TIM_OCIDLESTATE_LOW;
  TIM_OC_InitStruct->OCNIdleState = LL_TIM_OCIDLESTATE_LOW;
}

/**
  * @brief  Configure one channel as an output from TIM_OC_InitStruct.
  * @note   The channel is disabled while CCxS is written, because the manual only accepts that field with CCxE at 0. It is then enabled
  *         again if the structure asks for it.
  * @note   The idle states are only written on TIM1 and TIM8: TIM_CR2 bits
  *         14:8 are reserved on the other timers, and there
  *         is no OIS4N bit anywhere.
  * @note   The output still needs @ref LL_TIM_EnableAllOutputs() on TIM1 and
  *         TIM8 before anything appears on a pin, and TIM_CCRx is left without
  *         preload - call @ref LL_TIM_OC_EnablePreload() for a PWM whose duty
  *         cycle changes while it runs.
  * @note   A channel that was an input has its whole TIM_CCMRx half cleared
  *         first: ICxF and ICxPSC occupy the bits that are OCxCE, OCxPE and
  *         OCxFE for an output, and a filter of fDTS/8 or slower would
  *         otherwise come back as OCxCE = 1. A channel that was already an
  *         output keeps its OCxPE / OCxFE / OCxCE, as before.
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @param  TIM_OC_InitStruct pointer to a @ref LL_TIM_OC_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the channel is configured
  *          - ERROR: the instance has no such channel, or the structure asks
  *            for a complementary output or an idle level that this channel
  *            does not have
  */
ErrorStatus LL_TIM_OC_Init(TIM_TypeDef *TIMx, uint32_t Channel, const LL_TIM_OC_InitTypeDef *TIM_OC_InitStruct)
{
  __IO uint32_t *ccmr;
  uint32_t ccmr_shift;
  uint32_t ccer_shift;

  /* Check the parameters */
  assert_param(IS_TIM_INSTANCE(TIMx));
  assert_param(IS_LL_TIM_CHANNEL(Channel));
  assert_param(IS_LL_TIM_OCMODE(TIM_OC_InitStruct->OCMode));
  assert_param(IS_LL_TIM_OCSTATE(TIM_OC_InitStruct->OCState));
  assert_param(IS_LL_TIM_OCSTATE(TIM_OC_InitStruct->OCNState));
  /* CompareValue needs no check: TIM_CCRx is the full 32 bits on every instance */
  assert_param(IS_LL_TIM_OCPOLARITY(TIM_OC_InitStruct->OCPolarity));
  assert_param(IS_LL_TIM_OCPOLARITY(TIM_OC_InitStruct->OCNPolarity));
  assert_param(IS_LL_TIM_OCIDLESTATE(TIM_OC_InitStruct->OCIdleState));
  assert_param(IS_LL_TIM_OCIDLESTATE(TIM_OC_InitStruct->OCNIdleState));

  if (IS_TIM_CCX_INSTANCE(TIMx, Channel) == 0)
  {
    return ERROR;
  }

  /* Nothing complementary may be asked of a channel that has no OCxN */
  if ((IS_TIM_CCXN_INSTANCE(TIMx, Channel) == 0)
      && ((TIM_OC_InitStruct->OCNState != LL_TIM_OCSTATE_DISABLE)
          || (TIM_OC_InitStruct->OCNPolarity != LL_TIM_OCPOLARITY_HIGH)
          || (TIM_OC_InitStruct->OCNIdleState != LL_TIM_OCIDLESTATE_LOW)))
  {
    return ERROR;
  }

  /* OISx only exists where there is a break function to drive the outputs to it */
  if ((IS_TIM_BREAK_INSTANCE(TIMx) == 0)
      && (TIM_OC_InitStruct->OCIdleState != LL_TIM_OCIDLESTATE_LOW))
  {
    return ERROR;
  }

  ccmr = TIM_CCMR_REG(TIMx, Channel);
  ccmr_shift = TIM_CCMR_SHIFT(Channel);
  ccer_shift = TIM_CCER_SHIFT(Channel);

  /* Disable both output stages: CCxS is only writable like this */
  CLEAR_BIT(TIMx->CCER, ((TIM_CCER_CC1E | TIM_CCER_CC1NE) << ccer_shift));

  /* An input leaves ICxF / ICxPSC in the bits an output reads as OCxCE /
     OCxPE / OCxFE: drop the whole half before it is read the other way */
  if (READ_BIT(*ccmr, (TIM_CCMR1_CC1S << ccmr_shift)) != 0U)
  {
    CLEAR_BIT(*ccmr, (TIM_CCMR_CHANNEL_FIELD << ccmr_shift));
  }

  /* Mode, and CCxS back to "output" */
  MODIFY_REG(*ccmr,
             ((TIM_CCMR1_OC1M | TIM_CCMR1_CC1S) << ccmr_shift),
             (TIM_OC_InitStruct->OCMode << ccmr_shift));

  /* Polarities */
  MODIFY_REG(TIMx->CCER,
             ((TIM_CCER_CC1P | TIM_CCER_CC1NP) << ccer_shift),
             ((TIM_OC_InitStruct->OCPolarity
               | (TIM_OC_InitStruct->OCNPolarity << (TIM_CCER_CC1NP_Pos - TIM_CCER_CC1P_Pos)))
              << ccer_shift));

  /* Idle states, advanced timers only */
  if (IS_TIM_BREAK_INSTANCE(TIMx) != 0)
  {
    uint32_t ois_shift = TIM_CR2_OIS_SHIFT(Channel);

    MODIFY_REG(TIMx->CR2,
               (TIM_CR2_OIS1 << (ois_shift - TIM_CR2_OIS1_Pos)),
               (TIM_OC_InitStruct->OCIdleState << ois_shift));

    if (IS_TIM_CCXN_INSTANCE(TIMx, Channel) != 0)
    {
      MODIFY_REG(TIMx->CR2,
                 (TIM_CR2_OIS1 << ((ois_shift + 1U) - TIM_CR2_OIS1_Pos)),
                 (TIM_OC_InitStruct->OCNIdleState << (ois_shift + 1U)));
    }
  }

  /* Compare value */
  WRITE_REG(*TIM_CCR_REG(TIMx, Channel), TIM_OC_InitStruct->CompareValue);

  /* Output stages last */
  if (TIM_OC_InitStruct->OCState != LL_TIM_OCSTATE_DISABLE)
  {
    SET_BIT(TIMx->CCER, (TIM_CCER_CC1E << ccer_shift));
  }

  if (TIM_OC_InitStruct->OCNState != LL_TIM_OCSTATE_DISABLE)
  {
    SET_BIT(TIMx->CCER, (TIM_CCER_CC1NE << ccer_shift));
  }

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_TIM_IC_InitTypeDef field to a default value.
  * @note   The defaults are the reset state: capture on a rising edge of the
  *         channel's own input, every edge, no filter.
  * @param  TIM_IC_InitStruct pointer to a @ref LL_TIM_IC_InitTypeDef structure
  * @retval None
  */
void LL_TIM_IC_StructInit(LL_TIM_IC_InitTypeDef *TIM_IC_InitStruct)
{
  TIM_IC_InitStruct->ICPolarity    = LL_TIM_IC_POLARITY_RISING;
  TIM_IC_InitStruct->ICActiveInput = LL_TIM_ACTIVEINPUT_DIRECTTI;
  TIM_IC_InitStruct->ICPrescaler   = LL_TIM_ICPSC_DIV1;
  TIM_IC_InitStruct->ICFilter      = LL_TIM_IC_FILTER_FDIV1;
}

/**
  * @brief  Configure one channel as an input from TIM_IC_InitStruct.
  * @note   The channel is left disabled, because CCxS only accepts a write with
  *         CCxE at 0. Start the capture with
  *         @ref LL_TIM_CC_EnableChannel().
  * @note   ICPrescaler is written with the channel disabled. It holds there
  *         and takes effect when the channel is enabled (measured on TIM4,
  *         2026-10-16; the manual says ICxPSC is reset while CCxE = 0, but
  *         only the 1 -> 0 change of CCxE cleared it). Disabling the channel
  *         later clears it.
  * @note   @ref LL_TIM_IC_POLARITY_BOTHEDGE does not go into TIM_CCER, where
  *         {CCxNP, CCxP} = 11 captures nothing extra on this part. It is built
  *         from the trigger path instead: TS = TI1F_ED (both edges of the
  *         filtered TI1), CCxS = TRC, CCxP = 0, and for channels 2 and 3
  *         TI1S = 1 so that their pin reaches TI1 through the exclusive-or of
  *         the CH1 / CH2 / CH3 pins, with the filter written into IC1F of a
  *         disabled channel 1. CCxS = TRC is written while TS still points
  *         at ITR0, because the hardware ignores that write under TI1F_ED
  *         (measured, see the "UM324xF specifics" of the header), and TS
  *         moves to TI1F_ED last. One channel per timer; channel 4 is
  *         refused; the slave mode must be off; the other two pins of the
  *         exclusive-or must hold still; ICActiveInput is ignored.
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @param  TIM_IC_InitStruct pointer to a @ref LL_TIM_IC_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the channel is configured
  *          - ERROR: the instance has no such channel; or both edges were asked
  *            for on channel 4, on a timer whose slave-mode controller is
  *            running (SMS != 000: the route writes TS, which is locked then),
  *            or on channel 2 or 3 while channel 1 is enabled
  */
ErrorStatus LL_TIM_IC_Init(TIM_TypeDef *TIMx, uint32_t Channel, const LL_TIM_IC_InitTypeDef *TIM_IC_InitStruct)
{
  /* Check the parameters */
  assert_param(IS_TIM_INSTANCE(TIMx));
  assert_param(IS_LL_TIM_CHANNEL(Channel));
  assert_param(IS_LL_TIM_IC_POLARITY(TIM_IC_InitStruct->ICPolarity));
  assert_param(IS_LL_TIM_ACTIVEINPUT(TIM_IC_InitStruct->ICActiveInput));
  assert_param(IS_LL_TIM_ICPSC(TIM_IC_InitStruct->ICPrescaler));
  assert_param(IS_LL_TIM_IC_FILTER(TIM_IC_InitStruct->ICFilter));

  if (IS_TIM_CCX_INSTANCE(TIMx, Channel) == 0)
  {
    return ERROR;
  }

  if (TIM_IC_InitStruct->ICPolarity == LL_TIM_IC_POLARITY_BOTHEDGE)
  {
    /* Both edges come from TI1F_ED through TRC, not from CCxNP */
    if (TIM_BothEdge_Check(TIMx, Channel) == ERROR)
    {
      return ERROR;
    }

    /* TS parked on ITR0 so that CCxS = TRC is accepted, then TI1S and the
       filter */
    TIM_BothEdge_Route(TIMx, Channel, TIM_IC_InitStruct->ICFilter);

    LL_TIM_CC_DisableChannel(TIMx, Channel);

    /* Channel 1 filters TI1 itself; for channels 2 and 3 the filter sits in
       IC1F (written by the route) and their own ICxF is not on the path */
    LL_TIM_IC_Config(TIMx, Channel,
                     LL_TIM_IC_POLARITY_RISING,
                     LL_TIM_ACTIVEINPUT_TRC,
                     TIM_IC_InitStruct->ICPrescaler,
                     (Channel == LL_TIM_CHANNEL_CH1) ? TIM_IC_InitStruct->ICFilter
                                                     : LL_TIM_IC_FILTER_FDIV1);

    /* Only now: TRC = TI1F_ED */
    TIM_BothEdge_Select(TIMx);

    return SUCCESS;
  }

  LL_TIM_CC_DisableChannel(TIMx, Channel);

  LL_TIM_IC_Config(TIMx, Channel,
                   TIM_IC_InitStruct->ICPolarity,
                   TIM_IC_InitStruct->ICActiveInput,
                   TIM_IC_InitStruct->ICPrescaler,
                   TIM_IC_InitStruct->ICFilter);

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_TIM_ENCODER_InitTypeDef field to a default value.
  * @note   The defaults describe the usual quadrature setup: encoder mode 3,
  *         both inputs direct, rising edges, no prescaler and no filter. Only
  *         the mode differs from the reset state.
  * @param  TIM_ENCODER_InitStruct pointer to a @ref LL_TIM_ENCODER_InitTypeDef structure
  * @retval None
  */
void LL_TIM_ENCODER_StructInit(LL_TIM_ENCODER_InitTypeDef *TIM_ENCODER_InitStruct)
{
  TIM_ENCODER_InitStruct->EncoderMode    = LL_TIM_ENCODERMODE_X4_TI12;
  TIM_ENCODER_InitStruct->IC1Polarity    = LL_TIM_IC_POLARITY_RISING;
  TIM_ENCODER_InitStruct->IC1ActiveInput = LL_TIM_ACTIVEINPUT_DIRECTTI;
  TIM_ENCODER_InitStruct->IC1Prescaler   = LL_TIM_ICPSC_DIV1;
  TIM_ENCODER_InitStruct->IC1Filter      = LL_TIM_IC_FILTER_FDIV1;
  TIM_ENCODER_InitStruct->IC2Polarity    = LL_TIM_IC_POLARITY_RISING;
  TIM_ENCODER_InitStruct->IC2ActiveInput = LL_TIM_ACTIVEINPUT_DIRECTTI;
  TIM_ENCODER_InitStruct->IC2Prescaler   = LL_TIM_ICPSC_DIV1;
  TIM_ENCODER_InitStruct->IC2Filter      = LL_TIM_IC_FILTER_FDIV1;
}

/**
  * @brief  Configure channels 1 and 2 as an encoder interface.
  * @note   The order is the one the relevant sections of the manual give: disable both
  *         channels, map and filter both inputs, set the capture polarities,
  *         select the encoder mode, then enable both channels. The input
  *         prescalers are written last, once CCxE is set. (Disabling the
  *         channels clears ICxPSC; a value written while they are disabled
  *         would also hold - measured.)
  * @note   Unlike the other Init functions of this driver this one leaves the
  *         two channels ENABLED, because an encoder interface with its channels
  *         off counts nothing and the manual's flow ends that way. The counter
  *         itself is still stopped.
  * @note   Once the encoder mode is selected, TIM_CR1.DIR is read-only and
  *         shows the direction the hardware has worked out.
  * @param  TIMx Timer instance
  * @param  TIM_ENCODER_InitStruct pointer to a @ref LL_TIM_ENCODER_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the encoder interface is configured
  *          - ERROR: the instance has no encoder interface, or a both-edge
  *            polarity was asked for, which TIM_CCER forbids here
  */
ErrorStatus LL_TIM_ENCODER_Init(TIM_TypeDef *TIMx, const LL_TIM_ENCODER_InitTypeDef *TIM_ENCODER_InitStruct)
{
  /* Check the parameters */
  assert_param(IS_TIM_INSTANCE(TIMx));
  assert_param(IS_LL_TIM_ENCODERMODE(TIM_ENCODER_InitStruct->EncoderMode));
  assert_param(IS_LL_TIM_ENCODER_POLARITY(TIM_ENCODER_InitStruct->IC1Polarity));
  assert_param(IS_LL_TIM_ACTIVEINPUT(TIM_ENCODER_InitStruct->IC1ActiveInput));
  assert_param(IS_LL_TIM_ICPSC(TIM_ENCODER_InitStruct->IC1Prescaler));
  assert_param(IS_LL_TIM_IC_FILTER(TIM_ENCODER_InitStruct->IC1Filter));
  assert_param(IS_LL_TIM_ENCODER_POLARITY(TIM_ENCODER_InitStruct->IC2Polarity));
  assert_param(IS_LL_TIM_ACTIVEINPUT(TIM_ENCODER_InitStruct->IC2ActiveInput));
  assert_param(IS_LL_TIM_ICPSC(TIM_ENCODER_InitStruct->IC2Prescaler));
  assert_param(IS_LL_TIM_IC_FILTER(TIM_ENCODER_InitStruct->IC2Filter));

  if (IS_TIM_ENCODER_INTERFACE_INSTANCE(TIMx) == 0)
  {
    return ERROR;
  }

  if ((TIM_ENCODER_InitStruct->IC1Polarity == LL_TIM_IC_POLARITY_BOTHEDGE)
      || (TIM_ENCODER_InitStruct->IC2Polarity == LL_TIM_IC_POLARITY_BOTHEDGE))
  {
    return ERROR;
  }

  /* Both channels off while CCxS is written */
  LL_TIM_CC_DisableChannel(TIMx, LL_TIM_CHANNEL_CH1);
  LL_TIM_CC_DisableChannel(TIMx, LL_TIM_CHANNEL_CH2);

  /* Input mapping and filtering; the prescalers come later */
  LL_TIM_IC_Config(TIMx, LL_TIM_CHANNEL_CH1,
                   TIM_ENCODER_InitStruct->IC1Polarity,
                   TIM_ENCODER_InitStruct->IC1ActiveInput,
                   LL_TIM_ICPSC_DIV1,
                   TIM_ENCODER_InitStruct->IC1Filter);
  LL_TIM_IC_Config(TIMx, LL_TIM_CHANNEL_CH2,
                   TIM_ENCODER_InitStruct->IC2Polarity,
                   TIM_ENCODER_InitStruct->IC2ActiveInput,
                   LL_TIM_ICPSC_DIV1,
                   TIM_ENCODER_InitStruct->IC2Filter);

  /* Hand the counter to the encoder */
  LL_TIM_SetEncoderMode(TIMx, TIM_ENCODER_InitStruct->EncoderMode);

  /* Enable the captures, then make the prescalers stick */
  LL_TIM_CC_EnableChannel(TIMx, LL_TIM_CHANNEL_CH1);
  LL_TIM_CC_EnableChannel(TIMx, LL_TIM_CHANNEL_CH2);

  LL_TIM_IC_SetPrescaler(TIMx, LL_TIM_CHANNEL_CH1, TIM_ENCODER_InitStruct->IC1Prescaler);
  LL_TIM_IC_SetPrescaler(TIMx, LL_TIM_CHANNEL_CH2, TIM_ENCODER_InitStruct->IC2Prescaler);

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_TIM_BDTR_InitTypeDef field to a default value.
  * @note   The defaults are the reset state: no dead time, no lock, no break
  *         input, disabled outputs left floating and no automatic output
  *         enable.
  * @param  TIM_BDTR_InitStruct pointer to a @ref LL_TIM_BDTR_InitTypeDef structure
  * @retval None
  */
void LL_TIM_BDTR_StructInit(LL_TIM_BDTR_InitTypeDef *TIM_BDTR_InitStruct)
{
  TIM_BDTR_InitStruct->OSSRState       = LL_TIM_OSSR_DISABLE;
  TIM_BDTR_InitStruct->OSSIState       = LL_TIM_OSSI_DISABLE;
  TIM_BDTR_InitStruct->LockLevel       = LL_TIM_LOCKLEVEL_OFF;
  TIM_BDTR_InitStruct->DeadTime        = 0U;
  TIM_BDTR_InitStruct->BreakState      = LL_TIM_BREAK_DISABLE;
  TIM_BDTR_InitStruct->BreakPolarity   = LL_TIM_BREAK_POLARITY_LOW;
  TIM_BDTR_InitStruct->AutomaticOutput = LL_TIM_AUTOMATICOUTPUT_DISABLE;
}

/**
  * @brief  Configure the break and dead-time block from TIM_BDTR_InitStruct.
  * @note   Everything lands in one write, which is the only way to set a lock
  *         level and the fields it protects at the same time: the manual
  *         makes LOCK unwritable once it has been written with any value, and
  *         freezes DTG, OISx, OISxN, BKE, BKP and AOE at level 1, CCxP, CCxNP,
  *         OSSR and OSSI at level 2 and OCxM and OCxPE at level 3.
  * @note   MOE is deliberately left as it was, so that calling this on a
  *         running timer does not switch the outputs on or off. Use
  *         @ref LL_TIM_EnableAllOutputs() for that.
  * @note   The write is read back. If a lock level was already in force the
  *         protected fields keep their old contents and the function reports
  *         ERROR instead of leaving the caller to believe the new settings took.
  * @param  TIMx Timer instance
  * @param  TIM_BDTR_InitStruct pointer to a @ref LL_TIM_BDTR_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: TIM_BDTR now holds what the structure asked for
  *          - ERROR: the instance has no break function, or the register did
  *            not take the value because it is already locked
  */
ErrorStatus LL_TIM_BDTR_Init(TIM_TypeDef *TIMx, const LL_TIM_BDTR_InitTypeDef *TIM_BDTR_InitStruct)
{
  uint32_t bdtr;

  /* Check the parameters */
  assert_param(IS_TIM_INSTANCE(TIMx));
  assert_param(IS_LL_TIM_OSSR(TIM_BDTR_InitStruct->OSSRState));
  assert_param(IS_LL_TIM_OSSI(TIM_BDTR_InitStruct->OSSIState));
  assert_param(IS_LL_TIM_LOCKLEVEL(TIM_BDTR_InitStruct->LockLevel));
  assert_param(IS_LL_TIM_DEADTIME(TIM_BDTR_InitStruct->DeadTime));
  assert_param(IS_LL_TIM_BREAK_STATE(TIM_BDTR_InitStruct->BreakState));
  assert_param(IS_LL_TIM_BREAK_POLARITY(TIM_BDTR_InitStruct->BreakPolarity));
  assert_param(IS_LL_TIM_AUTOMATICOUTPUT(TIM_BDTR_InitStruct->AutomaticOutput));

  if (IS_TIM_BREAK_INSTANCE(TIMx) == 0)
  {
    return ERROR;
  }

  bdtr = (TIM_BDTR_InitStruct->DeadTime << TIM_BDTR_DTG_Pos)
         | TIM_BDTR_InitStruct->LockLevel
         | TIM_BDTR_InitStruct->OSSIState
         | TIM_BDTR_InitStruct->OSSRState
         | TIM_BDTR_InitStruct->BreakState
         | TIM_BDTR_InitStruct->BreakPolarity
         | TIM_BDTR_InitStruct->AutomaticOutput;

  MODIFY_REG(TIMx->BDTR, TIM_BDTR_INIT_MASK, bdtr);

  if (READ_BIT(TIMx->BDTR, TIM_BDTR_INIT_MASK) != bdtr)
  {
    /* A lock level was already engaged, so part of the write was ignored */
    return ERROR;
  }

  return SUCCESS;
}

/**
  * @brief  Prepare one channel to flip between the output it is configured
  *         as now and a capture input, and fill @p Switch with the register
  *         words @ref LL_TIM_CC_SwitchToInput() / @ref LL_TIM_CC_SwitchToOutput()
  *         will write.
  * @note   Call it AFTER the output side is configured (@ref LL_TIM_OC_Init(),
  *         @ref LL_TIM_OC_EnablePreload(), ...): the output words are a copy
  *         of what the registers hold at that moment, OCxPE included, and the
  *         function leaves the channel exactly as it found it.
  * @note   The input side comes from @p TIM_IC_InitStruct. With
  *         @ref LL_TIM_IC_POLARITY_BOTHEDGE the capture goes through the
  *         trigger path (TS = TI1F_ED, CCxS = TRC, TI1S for channels 2 and 3,
  *         filter in IC1F of a disabled channel 1). TI1S and channel 1 are
  *         written ONCE here and never touched again; TS is written by every
  *         switch to input, because the hardware only accepts CCxS = TRC
  *         while TS points at an internal trigger (measured, see the
  *         "UM324xF specifics" of the header): the switch parks TS on ITR0,
  *         writes the channel, and puts TS back on TI1F_ED. With a rising or
  *         falling edge the words carry the direct or indirect input and the
  *         polarity, the two TS words are the current TIM_SMCR, and nothing
  *         is written now.
  * @note   The words cover the whole of TIM_CCER and of the TIM_CCMRx that
  *         holds the channel, so the other channels are frozen in the state
  *         they have now and must stay disabled.
  * @note   The input word carries the prescaler of @p TIM_IC_InitStruct.
  *         Every switch clears CCxE, which clears ICxPSC (measured), but the
  *         switch to input writes TIM_CCMRx while CCxE is 0, where a written
  *         ICxPSC holds, and enables the channel afterwards. Measured on TIM4
  *         channel 2 with both edges (2026-10-16): DIV2 / DIV4 / DIV8 through
  *         the switch keep every 2nd / 4th / 8th edge, and DIV1 after them
  *         every edge again.
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  *         (@ref LL_TIM_CHANNEL_CH4 only with a rising or falling edge)
  * @param  TIM_IC_InitStruct pointer to a @ref LL_TIM_IC_InitTypeDef structure
  *         describing the input phase
  * @param  CompareIdle TIM_CCRx value written on every switch to output, before
  *         the output is enabled: 0 keeps a PWM 1 output at its inactive level
  * @param  Switch pointer to the @ref LL_TIM_CC_SwitchTypeDef to fill
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: @p Switch is filled and the trigger path is set up
  *          - ERROR: the instance has no such channel; the channel is not an
  *            output, or has its complementary output enabled; another channel
  *            of the timer is enabled; the capture/compare preload (CCPC) is
  *            on or the lock level is 2 or 3, either of which would hold back
  *            part of the words; or the both-edge route is refused (see @ref LL_TIM_IC_Init(): channel 4, slave
  *            mode on, channel 1 enabled)
  */
ErrorStatus LL_TIM_CC_SwitchInit(TIM_TypeDef *TIMx, uint32_t Channel, const LL_TIM_IC_InitTypeDef *TIM_IC_InitStruct,
                                 uint32_t CompareIdle, LL_TIM_CC_SwitchTypeDef *Switch)
{
  __IO uint32_t *ccmr;
  uint32_t ccmr_shift;
  uint32_t ccer_shift;
  uint32_t ccmr_now;
  uint32_t ccer_now;
  uint32_t others_ccmr;
  uint32_t channel_in;
  uint32_t polarity_in;

  /* Check the parameters */
  assert_param(IS_TIM_INSTANCE(TIMx));
  assert_param(IS_LL_TIM_CHANNEL(Channel));
  assert_param(IS_LL_TIM_IC_POLARITY(TIM_IC_InitStruct->ICPolarity));
  assert_param(IS_LL_TIM_ACTIVEINPUT(TIM_IC_InitStruct->ICActiveInput));
  assert_param(IS_LL_TIM_ICPSC(TIM_IC_InitStruct->ICPrescaler));
  assert_param(IS_LL_TIM_IC_FILTER(TIM_IC_InitStruct->ICFilter));
  /* CompareIdle needs no check: TIM_CCRx is the full 32 bits on every instance */

  if (IS_TIM_CCX_INSTANCE(TIMx, Channel) == 0)
  {
    return ERROR;
  }

  ccmr = TIM_CCMR_REG(TIMx, Channel);
  ccmr_shift = TIM_CCMR_SHIFT(Channel);
  ccer_shift = TIM_CCER_SHIFT(Channel);
  ccmr_now = READ_REG(*ccmr);
  ccer_now = READ_REG(TIMx->CCER);

  /* The channel must be an output now, driving its own pin only */
  if ((READ_BIT(ccmr_now, (TIM_CCMR1_CC1S << ccmr_shift)) != 0U)
      || (READ_BIT(ccer_now, (TIM_CCER_CC1NE << ccer_shift)) != 0U))
  {
    return ERROR;
  }

  /* The words overwrite the whole registers: nothing else may be enabled */
  if (READ_BIT(ccer_now, (TIM_CCER_ALL_ENABLES & ~(TIM_CCER_CHANNEL_FIELD << ccer_shift))) != 0U)
  {
    return ERROR;
  }

  /* CCPC would hold CCxE back until a commutation event; lock level 2 freezes
     CCxP and level 3 adds OCxM and OCxPE, which the output word rewrites */
  if (IS_TIM_ADVANCED_INSTANCE(TIMx)
      && ((LL_TIM_CC_IsEnabledPreload(TIMx) != 0U)
          || (LL_TIM_GetLockLevel(TIMx) == LL_TIM_LOCKLEVEL_2)
          || (LL_TIM_GetLockLevel(TIMx) == LL_TIM_LOCKLEVEL_3)))
  {
    return ERROR;
  }

  others_ccmr = ccmr_now & ~(TIM_CCMR_CHANNEL_FIELD << ccmr_shift);

  if (TIM_IC_InitStruct->ICPolarity == LL_TIM_IC_POLARITY_BOTHEDGE)
  {
    if (TIM_BothEdge_Check(TIMx, Channel) == ERROR)
    {
      return ERROR;
    }

    /* Written once: TI1S and, for channels 2 and 3, the filter in IC1F; TS
       ends on TI1F_ED. CCxS = TRC itself is only written by the switch,
       between the two TS words below */
    TIM_BothEdge_Route(TIMx, Channel, TIM_IC_InitStruct->ICFilter);
    TIM_BothEdge_Select(TIMx);

    if (Channel == LL_TIM_CHANNEL_CH1)
    {
      channel_in = LL_TIM_ACTIVEINPUT_TRC | TIM_IC_InitStruct->ICPrescaler | TIM_IC_InitStruct->ICFilter;
    }
    else
    {
      channel_in = LL_TIM_ACTIVEINPUT_TRC | TIM_IC_InitStruct->ICPrescaler;
      if (Channel == LL_TIM_CHANNEL_CH2)
      {
        /* Channel 1 shares TIM_CCMR1 with channel 2: carry what the route
           just wrote into it, in both words */
        others_ccmr = READ_REG(*ccmr) & ~(TIM_CCMR_CHANNEL_FIELD << ccmr_shift);
      }
    }
    polarity_in = LL_TIM_IC_POLARITY_RISING;
  }
  else
  {
    channel_in = TIM_IC_InitStruct->ICActiveInput | TIM_IC_InitStruct->ICPrescaler
                 | TIM_IC_InitStruct->ICFilter;
    polarity_in = TIM_IC_InitStruct->ICPolarity;
  }

  Switch->Instance = TIMx;
  Switch->CCMRx = ccmr;
  Switch->CCRx = TIM_CCR_REG(TIMx, Channel);
  Switch->CCMROutput = others_ccmr | (ccmr_now & (TIM_CCMR_CHANNEL_FIELD << ccmr_shift));
  Switch->CCMROutputDirect = Switch->CCMROutput & ~(TIM_CCMR1_OC1PE << ccmr_shift);
  Switch->CCMRInput = others_ccmr | (channel_in << ccmr_shift);
  Switch->CCERDisabled = ccer_now & ~(TIM_CCER_CHANNEL_FIELD << ccer_shift);
  Switch->CCEROutput = Switch->CCERDisabled
                       | (ccer_now & ((TIM_CCER_CC1P | TIM_CCER_CC1NP) << ccer_shift))
                       | (TIM_CCER_CC1E << ccer_shift);
  Switch->CCERInput = Switch->CCERDisabled
                      | ((polarity_in | TIM_CCER_CC1E) << ccer_shift);
  Switch->CompareIdle = CompareIdle;
  Switch->SRClear = ~((TIM_SR_CC1IF | TIM_SR_CC1OF) << Channel);

  /* The hardware ignores a write of CCxS = 11 unless TS points at an
     internal trigger, so the switch to input parks TS on ITR0 around the
     TIM_CCMRx write. With a rising or falling edge both words are the
     current TIM_SMCR and the two writes change nothing */
  Switch->SMCRInput = READ_REG(TIMx->SMCR);
  if (TIM_IC_InitStruct->ICPolarity == LL_TIM_IC_POLARITY_BOTHEDGE)
  {
    Switch->SMCRTrigger = (Switch->SMCRInput & ~TIM_SMCR_TS) | LL_TIM_TS_ITR0;
  }
  else
  {
    Switch->SMCRTrigger = Switch->SMCRInput;
  }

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

#endif /* defined (TIM1) || ... || defined (TIM14) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
