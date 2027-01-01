/**
  ******************************************************************************
  * @file    um324xf_ll_adc.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   ADC LL module driver.
  * @note    The ADC clock has to be running before any of these functions is
  *          called: LL_APB2_EnableClock(LL_APB2_PERIPH_ADC1 / ADC2), step 2 of the manual's single-scan procedure.
  *          The input pins have to be in analog mode
  *          by the same step.
  * @note    None of the three init functions powers the analog block up or
  *          enables the controller. The manual puts POWER_ON first
  *          (step 3) and ADCC_EN last (step 11), so the caller decides when
  *          each of them happens - see LL_ADC_EnableAnalogPower() and
  *          LL_ADC_Enable().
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
#include "um324xf_ll_adc.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (ADC1) || defined (ADC2)

/** @defgroup ADC_LL ADC
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @defgroup ADC_LL_Private_Constants_Init ADC Private Constants
  * @{
  */

/**
  * @brief  Every ADC_DGCTRL field @ref LL_ADC_Init() owns.
  * @note   ADCC_EN is deliberately left out: step 11 of the manual's single-scan procedure enables
  *         the controller after everything else, so that write belongs to the
  *         caller. The regular and injected fields of the same register belong
  *         to @ref LL_ADC_REG_Init() and @ref LL_ADC_INJ_Init().
  */
#define ADC_DGCTRL_COMMON_MASK             (ADC_DGCTRL_RD_EDGE | ADC_DGCTRL_DATA_R_CLR | \
                                            ADC_DGCTRL_FIFO_EN | ADC_DGCTRL_WATERMARK | \
                                            ADC_DGCTRL_DMA_MOD | ADC_DGCTRL_COMPLEMNT_EN)

/**
  * @brief  Every ADC_DGCTRL field @ref LL_ADC_REG_Init() owns.
  */
#define ADC_DGCTRL_REG_MASK                (ADC_DGCTRL_RGL_MOD | ADC_DGCTRL_DUAL_RGL_MOD | \
                                            ADC_DGCTRL_RGL_RCV_SEL | ADC_DGCTRL_RGL_TRIG_SEL | \
                                            ADC_DGCTRL_RGL_TRIG_EDG)

/**
  * @brief  Every ADC_DGCTRL field @ref LL_ADC_INJ_Init() owns.
  */
#define ADC_DGCTRL_INJ_MASK                (ADC_DGCTRL_INJ_MOD | ADC_DGCTRL_DUAL_INJ_MOD | \
                                            ADC_DGCTRL_INJ_TRIG_SEL | ADC_DGCTRL_INJ_TRIG_EDG)

/**
  * @brief  Every ADC_CLKCTRL field @ref LL_ADC_Init() owns; SYNC_DELAY is the
  *         regular group's and is written by @ref LL_ADC_REG_Init().
  */
#define ADC_CLKCTRL_COMMON_MASK            (ADC_CLKCTRL_PCLK_DIV | ADC_CLKCTRL_ADCCLK_SEL | \
                                            ADC_CLKCTRL_STABL_TIME | ADC_CLKCTRL_SOC_WIDTH | \
                                            ADC_CLKCTRL_CH_SWITCH)

/**
  * @brief  Reset value of ADC_STAT, which differs between the two instances.
  * @note   0x03000000 on ADC1 and 0x02000000 on ADC2. The
  *         difference is INJ_IN_TURN, set on ADC1 because ADC1 takes the first
  *         injected trigger in alternate dual mode. Only
  *         WDG_CMPLT is writable, so @ref LL_ADC_DeInit() can restore the
  *         WDG_CMPLT part and nothing else.
  */
#define ADC_STAT_RESET_VALUE_ADC1          0x03000000U
#define ADC_STAT_RESET_VALUE_ADC2          0x02000000U

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup ADC_LL_Private_Macros_Init ADC Private Macros
  * @{
  */

#define IS_LL_ADC_ALL_INSTANCE(__INSTANCE__)     (((__INSTANCE__) == ADC1) \
                                               || ((__INSTANCE__) == ADC2))

#define IS_LL_ADC_CLOCK_SOURCE(__VALUE__)        (((__VALUE__) == LL_ADC_CLOCK_PCLK_DIV) \
                                               || ((__VALUE__) == LL_ADC_CLOCK_EXTERNAL))

/* The register holds 0 to 65535 and the factor is that + 1 */
#define IS_LL_ADC_CLOCK_DIVIDER(__VALUE__)       ((__VALUE__) <= 0xFFFFUL)

/* STABL_TIME + 32, so 32 to 63 cycles */
#define IS_LL_ADC_STABILIZATION_TIME(__VALUE__)  (((__VALUE__) >= 32UL) && ((__VALUE__) <= 63UL))

/* ADC_CLKCTRL forbids 0 to 3: the converter is still sampling then */
#define IS_LL_ADC_CHANNEL_SWITCH_TIME(__VALUE__) (((__VALUE__) >= 4UL) && ((__VALUE__) <= 15UL))

#define IS_LL_ADC_SAMPLING_PULSE(__VALUE__)      (((__VALUE__) == LL_ADC_SAMPLING_PULSE_1CYCLE5) \
                                               || ((__VALUE__) == LL_ADC_SAMPLING_PULSE_2CYCLES5) \
                                               || ((__VALUE__) == LL_ADC_SAMPLING_PULSE_3CYCLES5) \
                                               || ((__VALUE__) == LL_ADC_SAMPLING_PULSE_4CYCLES5))

#define IS_LL_ADC_REFERENCE(__VALUE__)           (((__VALUE__) == LL_ADC_REFERENCE_VDDA) \
                                               || ((__VALUE__) == LL_ADC_REFERENCE_VREFP))

#define IS_LL_ADC_DATA_FORMAT(__VALUE__)         (((__VALUE__) == LL_ADC_DATA_FORMAT_DIRECT) \
                                               || ((__VALUE__) == LL_ADC_DATA_FORMAT_COMPLEMENT))

#define IS_LL_ADC_DATA_AUTO_CLEAR(__VALUE__)     (((__VALUE__) == LL_ADC_DATA_AUTO_CLEAR_DISABLE) \
                                               || ((__VALUE__) == LL_ADC_DATA_AUTO_CLEAR_ENABLE))

#define IS_LL_ADC_READ_EDGE(__VALUE__)           (((__VALUE__) == LL_ADC_READ_EDGE_RISING) \
                                               || ((__VALUE__) == LL_ADC_READ_EDGE_FALLING))

#define IS_LL_ADC_FIFO_MODE(__VALUE__)           (((__VALUE__) == LL_ADC_FIFO_DISABLE) \
                                               || ((__VALUE__) == LL_ADC_FIFO_ENABLE))

#define IS_LL_ADC_FIFO_WATERMARK(__VALUE__)      (((__VALUE__) == LL_ADC_FIFO_WATERMARK_1) \
                                               || ((__VALUE__) == LL_ADC_FIFO_WATERMARK_4) \
                                               || ((__VALUE__) == LL_ADC_FIFO_WATERMARK_8) \
                                               || ((__VALUE__) == LL_ADC_FIFO_WATERMARK_16))

#define IS_LL_ADC_DMA_TRANSFER(__VALUE__)        (((__VALUE__) == LL_ADC_DMA_TRANSFER_NONE) \
                                               || ((__VALUE__) == LL_ADC_DMA_TRANSFER_FIFO) \
                                               || ((__VALUE__) == LL_ADC_DMA_TRANSFER_DIRECT))

#define IS_LL_ADC_REG_CONV_MODE(__VALUE__)       (((__VALUE__) == LL_ADC_REG_CONV_NONE) \
                                               || ((__VALUE__) == LL_ADC_REG_CONV_SINGLE) \
                                               || ((__VALUE__) == LL_ADC_REG_CONV_CONTINUOUS) \
                                               || ((__VALUE__) == LL_ADC_REG_CONV_DISCONTINUOUS))

/* RGL_LENG + 1, and the manual tells software to stay at 20 */
#define IS_LL_ADC_REG_SEQ_LENGTH(__VALUE__)      (((__VALUE__) >= 1UL) && ((__VALUE__) <= 20UL))

/* SHORT_LENG + 1, at most 8 positions */
#define IS_LL_ADC_REG_DISCONT_LENGTH(__VALUE__)  (((__VALUE__) >= 1UL) && ((__VALUE__) <= 8UL))

#define IS_LL_ADC_REG_TRIG_SOURCE(__VALUE__)     ((((__VALUE__) & ~((uint32_t)ADC_DGCTRL_RGL_TRIG_SEL)) == 0UL))

#define IS_LL_ADC_REG_TRIG_EDGE(__VALUE__)       (((__VALUE__) == LL_ADC_REG_TRIG_EDGE_NONE) \
                                               || ((__VALUE__) == LL_ADC_REG_TRIG_EDGE_RISING) \
                                               || ((__VALUE__) == LL_ADC_REG_TRIG_EDGE_FALLING) \
                                               || ((__VALUE__) == LL_ADC_REG_TRIG_EDGE_BOTH))

#define IS_LL_ADC_REG_RESUME(__VALUE__)          (((__VALUE__) == LL_ADC_REG_RESUME_INTERRUPTED) \
                                               || ((__VALUE__) == LL_ADC_REG_RESUME_FIRST))

#define IS_LL_ADC_REG_DUAL_MODE(__VALUE__)       (((__VALUE__) == LL_ADC_REG_DUAL_INDEPENDENT) \
                                               || ((__VALUE__) == LL_ADC_REG_DUAL_SYNCHRONOUS) \
                                               || ((__VALUE__) == LL_ADC_REG_DUAL_DELAYED))

/* SYNC_DELAY + 6, so 6 to 21 cycles */
#define IS_LL_ADC_SYNC_DELAY(__VALUE__)          (((__VALUE__) >= 6UL) && ((__VALUE__) <= 21UL))

#define IS_LL_ADC_INJ_CONV_MODE(__VALUE__)       (((__VALUE__) == LL_ADC_INJ_CONV_NONE) \
                                               || ((__VALUE__) == LL_ADC_INJ_CONV_SINGLE))

/* INJ_LENG + 1, at most 4 positions */
#define IS_LL_ADC_INJ_SEQ_LENGTH(__VALUE__)      (((__VALUE__) >= 1UL) && ((__VALUE__) <= 4UL))

#define IS_LL_ADC_INJ_TRIG_SOURCE(__VALUE__)     ((((__VALUE__) & ~((uint32_t)ADC_DGCTRL_INJ_TRIG_SEL)) == 0UL))

#define IS_LL_ADC_INJ_TRIG_EDGE(__VALUE__)       (((__VALUE__) == LL_ADC_INJ_TRIG_EDGE_NONE) \
                                               || ((__VALUE__) == LL_ADC_INJ_TRIG_EDGE_RISING) \
                                               || ((__VALUE__) == LL_ADC_INJ_TRIG_EDGE_FALLING) \
                                               || ((__VALUE__) == LL_ADC_INJ_TRIG_EDGE_BOTH))

#define IS_LL_ADC_INJ_DUAL_MODE(__VALUE__)       (((__VALUE__) == LL_ADC_INJ_DUAL_INDEPENDENT) \
                                               || ((__VALUE__) == LL_ADC_INJ_DUAL_PARALLEL) \
                                               || ((__VALUE__) == LL_ADC_INJ_DUAL_ALTERNATE))

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @addtogroup ADC_LL_Exported_Functions
  * @{
  */

/** @addtogroup ADC_LL_EF_Init
  * @{
  */

/**
  * @brief  Configure everything the two conversion groups share, from ADC_InitStruct.
  * @note   Writes the reference in ADC_ANCTRL, the whole clock and timing part
  *         of ADC_CLKCTRL except SYNC_DELAY, and the data-handling, FIFO and
  *         DMA part of ADC_DGCTRL. Each register is written in a single
  *         read-modify-write, so the regular and injected fields of ADC_DGCTRL
  *         and the differential and OPA bits of ADC_ANCTRL survive untouched
  *         and no intermediate combination is ever visible.
  * @note   ADC_ANCTRL.POWER_ON is left alone. Step 3 of the manual's single-scan procedure powers
  *         the analog block up before anything is configured, so that write is
  *         the caller's; call @ref LL_ADC_EnableAnalogPower() first, or after
  *         this function and before @ref LL_ADC_Enable(), and remember that the
  *         block then needs its stabilisation time.
  * @note   ADC_DGCTRL.ADCC_EN is left alone as well: step 11 of the manual's single-scan procedure
  *         makes enabling the controller the last step before the start.
  * @note   Per-channel averaging is not written here. It is a per-channel
  *         setting with no natural place in a converter-wide structure; use
  *         @ref LL_ADC_SetChannelAveraging() for step 9 of the manual's single-scan procedure.
  * @note   The manual's procedures configure every one of these fields
  *         while the controller is disabled and never change them afterwards,
  *         so this function refuses to run on an enabled converter. The vendor
  *         HAL performs the same writes with no state check.
  * @param  ADCx ADC Instance
  * @param  ADC_InitStruct pointer to a @ref LL_ADC_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the converter is configured and still disabled
  *          - ERROR: the controller is enabled, so nothing was written
  */
ErrorStatus LL_ADC_Init(ADC_TypeDef *ADCx, const LL_ADC_InitTypeDef *ADC_InitStruct)
{
  /* Check the parameters */
  assert_param(IS_LL_ADC_ALL_INSTANCE(ADCx));
  assert_param(IS_LL_ADC_CLOCK_SOURCE(ADC_InitStruct->ClockSource));
  assert_param(IS_LL_ADC_CLOCK_DIVIDER(ADC_InitStruct->ClockDivider));
  assert_param(IS_LL_ADC_STABILIZATION_TIME(ADC_InitStruct->StabilizationTime));
  assert_param(IS_LL_ADC_CHANNEL_SWITCH_TIME(ADC_InitStruct->ChannelSwitchTime));
  assert_param(IS_LL_ADC_SAMPLING_PULSE(ADC_InitStruct->SamplingPulseWidth));
  assert_param(IS_LL_ADC_REFERENCE(ADC_InitStruct->ReferenceVoltage));
  assert_param(IS_LL_ADC_DATA_FORMAT(ADC_InitStruct->DataFormat));
  assert_param(IS_LL_ADC_DATA_AUTO_CLEAR(ADC_InitStruct->DataAutoClear));
  assert_param(IS_LL_ADC_READ_EDGE(ADC_InitStruct->ReadEdge));
  assert_param(IS_LL_ADC_FIFO_MODE(ADC_InitStruct->FIFOMode));
  assert_param(IS_LL_ADC_FIFO_WATERMARK(ADC_InitStruct->FIFOWatermark));
  assert_param(IS_LL_ADC_DMA_TRANSFER(ADC_InitStruct->DMATransfer));

  if (LL_ADC_IsEnabled(ADCx) != 0UL)
  {
    return ERROR;
  }

  MODIFY_REG(ADCx->ANCTRL, ADC_ANCTRL_VREFP_SEL, ADC_InitStruct->ReferenceVoltage);

  MODIFY_REG(ADCx->CLKCTRL, ADC_CLKCTRL_COMMON_MASK,
             ((ADC_InitStruct->ClockDivider << ADC_CLKCTRL_PCLK_DIV_Pos)
              & ADC_CLKCTRL_PCLK_DIV_Msk)
             | ADC_InitStruct->ClockSource
             | (((ADC_InitStruct->StabilizationTime - ADC_STABILIZATION_MIN_CYCLES)
                 << ADC_CLKCTRL_STABL_TIME_Pos) & ADC_CLKCTRL_STABL_TIME_Msk)
             | ADC_InitStruct->SamplingPulseWidth
             | ((ADC_InitStruct->ChannelSwitchTime << ADC_CLKCTRL_CH_SWITCH_Pos)
                & ADC_CLKCTRL_CH_SWITCH_Msk));

  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_COMMON_MASK,
             ADC_InitStruct->ReadEdge
             | ADC_InitStruct->DataAutoClear
             | ADC_InitStruct->FIFOMode
             | ADC_InitStruct->FIFOWatermark
             | ADC_InitStruct->DMATransfer
             | ADC_InitStruct->DataFormat);

  return SUCCESS;
}

/**
  * @brief  Configure the regular group from ADC_REG_InitStruct.
  * @note   Writes RGL_MOD, DUAL_RGL_MOD, RGL_RCV_SEL, RGL_TRIG_SEL and
  *         RGL_TRIG_EDG of ADC_DGCTRL, RGL_LENG and SHORT_LENG of
  *         ADC_RGLCHCFG3, and SYNC_DELAY of ADC_CLKCTRL, each register in one
  *         read-modify-write.
  * @note   The twenty channel selectors are NOT written: which channel a
  *         position converts is a per-position setting, so use
  *         @ref LL_ADC_REG_SetSequencerChannel() for step 10 of the manual's single-scan procedure.
  *         The twenty selectors reset to channel 0, so a sequence that is left
  *         unconfigured converts channel 0 in every position.
  * @note   SequencerDiscontLength is written whatever the conversion mode is;
  *         ADC_RGLCHCFG3.SHORT_LENG has no effect outside
  *         @ref LL_ADC_REG_CONV_DISCONTINUOUS.
  * @note   SyncDelay is written whatever the dual mode is; ADC_CLKCTRL.
  *         SYNC_DELAY has no effect outside @ref LL_ADC_REG_DUAL_DELAYED.
  * @note   In a dual mode both converters take ADC1's trigger and ADC1's
  *         ADCCLK, so give both instances the same DualMode and configure
  *         ADC1's trigger.
  * @param  ADCx ADC Instance
  * @param  ADC_REG_InitStruct pointer to a @ref LL_ADC_REG_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the regular group is configured
  *          - ERROR: the controller is enabled, so nothing was written
  */
ErrorStatus LL_ADC_REG_Init(ADC_TypeDef *ADCx, const LL_ADC_REG_InitTypeDef *ADC_REG_InitStruct)
{
  /* Check the parameters */
  assert_param(IS_LL_ADC_ALL_INSTANCE(ADCx));
  assert_param(IS_LL_ADC_REG_CONV_MODE(ADC_REG_InitStruct->ConversionMode));
  assert_param(IS_LL_ADC_REG_SEQ_LENGTH(ADC_REG_InitStruct->SequencerLength));
  assert_param(IS_LL_ADC_REG_DISCONT_LENGTH(ADC_REG_InitStruct->SequencerDiscontLength));
  assert_param(IS_LL_ADC_REG_TRIG_SOURCE(ADC_REG_InitStruct->TriggerSource));
  assert_param(IS_LL_ADC_REG_TRIG_EDGE(ADC_REG_InitStruct->TriggerEdge));
  assert_param(IS_LL_ADC_REG_RESUME(ADC_REG_InitStruct->ResumeMode));
  assert_param(IS_LL_ADC_REG_DUAL_MODE(ADC_REG_InitStruct->DualMode));
  assert_param(IS_LL_ADC_SYNC_DELAY(ADC_REG_InitStruct->SyncDelay));

  if (LL_ADC_IsEnabled(ADCx) != 0UL)
  {
    return ERROR;
  }

  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_REG_MASK,
             ADC_REG_InitStruct->ConversionMode
             | ADC_REG_InitStruct->DualMode
             | ADC_REG_InitStruct->ResumeMode
             | ADC_REG_InitStruct->TriggerSource
             | ADC_REG_InitStruct->TriggerEdge);

  MODIFY_REG(ADCx->RGLCHCFG3, ADC_RGLCHCFG3_RGL_LENG | ADC_RGLCHCFG3_SHORT_LENG,
             (((ADC_REG_InitStruct->SequencerLength - 1UL) << ADC_RGLCHCFG3_RGL_LENG_Pos)
              & ADC_RGLCHCFG3_RGL_LENG_Msk)
             | (((ADC_REG_InitStruct->SequencerDiscontLength - 1UL) << ADC_RGLCHCFG3_SHORT_LENG_Pos)
                & ADC_RGLCHCFG3_SHORT_LENG_Msk));

  MODIFY_REG(ADCx->CLKCTRL, ADC_CLKCTRL_SYNC_DELAY,
             ((ADC_REG_InitStruct->SyncDelay - ADC_SYNC_DELAY_MIN_CYCLES)
              << ADC_CLKCTRL_SYNC_DELAY_Pos) & ADC_CLKCTRL_SYNC_DELAY_Msk);

  return SUCCESS;
}

/**
  * @brief  Configure the injected group from ADC_INJ_InitStruct.
  * @note   Writes INJ_MOD, DUAL_INJ_MOD, INJ_TRIG_SEL and INJ_TRIG_EDG of
  *         ADC_DGCTRL and INJ_LENG of ADC_INJCHCFG, each register in one
  *         read-modify-write, so the four channel selectors of ADC_INJCHCFG
  *         are preserved.
  * @note   The four channel selectors are NOT written: use
  *         @ref LL_ADC_INJ_SetSequencerChannel() for step 10 of the manual's injected single-trigger procedure.
  * @note   There is no injected offset to configure. The manual defines
  *         no offset register and the result lands unmodified in the channel's
  *         own ADC_CHDATn.
  * @param  ADCx ADC Instance
  * @param  ADC_INJ_InitStruct pointer to a @ref LL_ADC_INJ_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the injected group is configured
  *          - ERROR: the controller is enabled, so nothing was written
  */
ErrorStatus LL_ADC_INJ_Init(ADC_TypeDef *ADCx, const LL_ADC_INJ_InitTypeDef *ADC_INJ_InitStruct)
{
  /* Check the parameters */
  assert_param(IS_LL_ADC_ALL_INSTANCE(ADCx));
  assert_param(IS_LL_ADC_INJ_CONV_MODE(ADC_INJ_InitStruct->ConversionMode));
  assert_param(IS_LL_ADC_INJ_SEQ_LENGTH(ADC_INJ_InitStruct->SequencerLength));
  assert_param(IS_LL_ADC_INJ_TRIG_SOURCE(ADC_INJ_InitStruct->TriggerSource));
  assert_param(IS_LL_ADC_INJ_TRIG_EDGE(ADC_INJ_InitStruct->TriggerEdge));
  assert_param(IS_LL_ADC_INJ_DUAL_MODE(ADC_INJ_InitStruct->DualMode));

  if (LL_ADC_IsEnabled(ADCx) != 0UL)
  {
    return ERROR;
  }

  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_INJ_MASK,
             ADC_INJ_InitStruct->ConversionMode
             | ADC_INJ_InitStruct->DualMode
             | ADC_INJ_InitStruct->TriggerSource
             | ADC_INJ_InitStruct->TriggerEdge);

  MODIFY_REG(ADCx->INJCHCFG, ADC_INJCHCFG_INJ_LENG,
             (((ADC_INJ_InitStruct->SequencerLength - 1UL) << ADC_INJCHCFG_INJ_LENG_Pos)
              & ADC_INJCHCFG_INJ_LENG_Msk));

  return SUCCESS;
}

/**
  * @brief  Put every ADC register back into its reset state.
  * @note   Two of the reset values are not zero:
  *         ADC_CLKCTRL is 0x0A400003, which is a channel switch count of 0xA, a
  *         2.5-cycle sampling pulse and a clock divider of 4, and ADC_WDGCOND
  *         is 0x0FFF0000, the full-scale window that never alarms.
  * @note   The order matters. A stop command goes first so that no conversion
  *         is in flight, then ADC_DGCTRL is cleared - which disables the
  *         controller and, through FIFO_EN, empties the receive FIFO -
  *         and only then is the analog block powered down
  *         through ADC_ANCTRL.
  * @note   ADC_INTSTAT is write-1-to-clear. Writing 0 would
  *         leave every latched flag standing, so all seven are written as ones
  *         to reach the reset value 0.
  * @note   ADC_STAT is read only apart from WDG_CMPLT, which is
  *         write-1-to-clear, so that one bit is written and the rest is left to
  *         the hardware. The reset value of the register itself differs between
  *         the instances, 0x03000000 on ADC1 and 0x02000000 on ADC2, and
  *         neither can be written.
  * @note   ADC_CHDAT0 to ADC_CHDAT16, ADC_DUALDAT and ADC_FIFO_OUT are read
  *         only and are not written. Their data
  *         is dropped by the FIFO clear and by ADCC_EN going to 0, which also
  *         clears every DATA_VALID bit.
  * @note   This is a register-level reset only. The clock keeps running - use
  *         LL_APB2_ForceReset(LL_APB2_PERIPH_ADC1) followed by
  *         LL_APB2_ReleaseReset() for a hardware reset and
  *         LL_APB2_DisableClock() to stop the clock.
  * @note   The vendor HAL's HAL_ADC_DeInit() resets none of these registers; it
  *         only tears down its own handle.
  * @param  ADCx ADC Instance
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the registers are back to their reset values
  *          - ERROR: not applicable
  */
ErrorStatus LL_ADC_DeInit(ADC_TypeDef *ADCx)
{
  /* Check the parameters */
  assert_param(IS_LL_ADC_ALL_INSTANCE(ADCx));

  /* Stop any conversion first: a write-1 command accepted in every state
 */
  WRITE_REG(ADCx->ANCTRL, ADC_ANCTRL_ADC_STOP);

  /* Controller off, FIFO cleared, DMA and triggers off */
  WRITE_REG(ADCx->DGCTRL, 0x00000000U);

  /* Analog block powered down, reference back to VDDA, no differential pair,
     no OPA buffer; bits 2:0 are write-1 commands and writing 0 is a no-op */
  WRITE_REG(ADCx->ANCTRL, 0x00000000U);

  /* Not zero: CH_SWITCH = 0xA, SOC_WIDTH = 2.5 cycles, PCLK_DIV = 3 */
  WRITE_REG(ADCx->CLKCTRL, ADC_CLKCTRL_RESET_VALUE);

  WRITE_REG(ADCx->CHAVGCFG0, 0x00000000U);
  WRITE_REG(ADCx->CHAVGCFG1, 0x00000000U);
  WRITE_REG(ADCx->RGLCHCFG0, 0x00000000U);
  WRITE_REG(ADCx->RGLCHCFG1, 0x00000000U);
  WRITE_REG(ADCx->RGLCHCFG2, 0x00000000U);
  WRITE_REG(ADCx->RGLCHCFG3, 0x00000000U);
  WRITE_REG(ADCx->INJCHCFG, 0x00000000U);
  WRITE_REG(ADCx->WDGEN, 0x00000000U);

  /* Not zero: full-scale high threshold, zero low threshold, alarm outside */
  WRITE_REG(ADCx->WDGCOND, ADC_WDGCOND_RESET_VALUE);

  /* Write-1-to-clear, so the reset value 0 is reached by writing ones */
  WRITE_REG(ADCx->STAT, ADC_STAT_WDG_CMPLT);
  WRITE_REG(ADCx->INTSTAT, ADC_INTSTAT_ALL_FLAGS);

  WRITE_REG(ADCx->INTEN, 0x00000000U);

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_ADC_InitTypeDef field to a default value.
  * @note   The defaults describe the plain converter of the manual's single-scan procedure: the
  *         VDDA reference, which needs no VREF module set-up, the internal
  *         clock generator, the shortest stabilisation the manual allows and
  *         uncomplemented results read straight out of the channel data
  *         registers with no FIFO and no DMA.
  * @note   ClockDivider is 3 (PCLK / 4) and the channel switch count 0xA,
  *         both the reset values. One field differs from the reset state of
  *         the registers: DataAutoClear is turned ON, where ADC_DGCTRL resets
  *         it off: every flow in the manual sets DATA_R_CLR at step 6, so
  *         a first-time caller almost always wants it. Set DataAutoClear to
  *         @ref LL_ADC_DATA_AUTO_CLEAR_DISABLE to get the reset behaviour back.
  * @note   ChannelSwitchTime is 0xA, the reset value, which is legal
  *         (the manual only forbids 0 to 3). Raise it to 0xE or 0xF
  *         before using differential inputs.
  * @param  ADC_InitStruct pointer to a @ref LL_ADC_InitTypeDef structure
  * @retval None
  */
void LL_ADC_StructInit(LL_ADC_InitTypeDef *ADC_InitStruct)
{
  ADC_InitStruct->ClockSource        = LL_ADC_CLOCK_PCLK_DIV;
  ADC_InitStruct->ClockDivider       = 3UL;
  ADC_InitStruct->StabilizationTime  = 32UL;
  ADC_InitStruct->ChannelSwitchTime  = 0xAUL;
  ADC_InitStruct->SamplingPulseWidth = LL_ADC_SAMPLING_PULSE_2CYCLES5;
  ADC_InitStruct->ReferenceVoltage   = LL_ADC_REFERENCE_VDDA;
  ADC_InitStruct->DataFormat         = LL_ADC_DATA_FORMAT_DIRECT;
  ADC_InitStruct->DataAutoClear      = LL_ADC_DATA_AUTO_CLEAR_ENABLE;
  ADC_InitStruct->ReadEdge           = LL_ADC_READ_EDGE_RISING;
  ADC_InitStruct->FIFOMode           = LL_ADC_FIFO_DISABLE;
  ADC_InitStruct->FIFOWatermark      = LL_ADC_FIFO_WATERMARK_1;
  ADC_InitStruct->DMATransfer        = LL_ADC_DMA_TRANSFER_NONE;
}

/**
  * @brief  Set each @ref LL_ADC_REG_InitTypeDef field to a default value.
  * @note   The defaults describe one single scan of a
  *         one-position sequence started by software, the two converters
  *         independent.
  * @note   ConversionMode differs from the reset state: ADC_DGCTRL.RGL_MOD
  *         resets to @ref LL_ADC_REG_CONV_NONE, in which the regular group
  *         never converts, and the default here is
  *         @ref LL_ADC_REG_CONV_SINGLE instead.
  * @param  ADC_REG_InitStruct pointer to a @ref LL_ADC_REG_InitTypeDef structure
  * @retval None
  */
void LL_ADC_REG_StructInit(LL_ADC_REG_InitTypeDef *ADC_REG_InitStruct)
{
  ADC_REG_InitStruct->ConversionMode         = LL_ADC_REG_CONV_SINGLE;
  ADC_REG_InitStruct->SequencerLength        = 1UL;
  ADC_REG_InitStruct->SequencerDiscontLength = 1UL;
  ADC_REG_InitStruct->TriggerSource          = LL_ADC_REG_TRIG_TIM1_CC1;
  ADC_REG_InitStruct->TriggerEdge            = LL_ADC_REG_TRIG_EDGE_NONE;
  ADC_REG_InitStruct->ResumeMode             = LL_ADC_REG_RESUME_INTERRUPTED;
  ADC_REG_InitStruct->DualMode               = LL_ADC_REG_DUAL_INDEPENDENT;
  ADC_REG_InitStruct->SyncDelay              = 6UL;
}

/**
  * @brief  Set each @ref LL_ADC_INJ_InitTypeDef field to a default value.
  * @note   The defaults describe one single-trigger scan of a
  *         one-position sequence started by software, the two converters
  *         independent.
  * @note   ConversionMode differs from the reset state: ADC_DGCTRL.INJ_MOD
  *         resets to @ref LL_ADC_INJ_CONV_NONE and the default here is
  *         @ref LL_ADC_INJ_CONV_SINGLE, the only conversion mode the injected
  *         group has.
  * @param  ADC_INJ_InitStruct pointer to a @ref LL_ADC_INJ_InitTypeDef structure
  * @retval None
  */
void LL_ADC_INJ_StructInit(LL_ADC_INJ_InitTypeDef *ADC_INJ_InitStruct)
{
  ADC_INJ_InitStruct->ConversionMode  = LL_ADC_INJ_CONV_SINGLE;
  ADC_INJ_InitStruct->SequencerLength = 1UL;
  ADC_INJ_InitStruct->TriggerSource   = LL_ADC_INJ_TRIG_TIM1_CC4;
  ADC_INJ_InitStruct->TriggerEdge     = LL_ADC_INJ_TRIG_EDGE_NONE;
  ADC_INJ_InitStruct->DualMode        = LL_ADC_INJ_DUAL_INDEPENDENT;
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

#endif /* defined (ADC1) || defined (ADC2) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
