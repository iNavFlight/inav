/**
  ******************************************************************************
  * @file    um324xf_ll_dma.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   DMA LL module driver.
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
#include "um324xf_ll_dma.h"
#include "um324xf_ll_bus.h"
#include <stddef.h>
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (DMA1) || defined (DMA2)

/** @defgroup DMA_LL DMA
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @addtogroup DMA_LL_Private_Constants
  * @{
  */

/* Reset values of the per-channel registers. CFG also carries the channel number in CH_PRIOR. */
#define DMA_CTL_RESET_VALUE                0x00304801U
#define DMA_CTLH_RESET_VALUE               0x00000002U
#define DMA_CFG_RESET_VALUE                0x00000E00U
#define DMA_CFGH_RESET_VALUE               0x00000004U

/* CFG bits 29:20 are reserved in the manual; LL_DMA_Init() writes the value 1
   there (bit 20 set), as the vendor examples do. */
#define DMA_CFG_RESERVED_VALUE             (0x1UL << 20U)

/* Loop budget LL_DMA_DeInit() spends waiting for CH_EN to read back 0.
   A channel that is not moving anything drops the bit on the first read; this
   only has to cover a channel caught mid-burst, and the manual does not say
   how long that is (the manual only says the bit clears by itself when
   the transfer ends). Generous on purpose - it is a bounded wait, not a
   deadline anyone should tune. */
#define LL_DMA_DEINIT_TIMEOUT              0x00010000U

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @addtogroup DMA_LL_Private_Macros
  * @{
  */

#define IS_LL_DMA_ALL_INSTANCE(__INSTANCE__)     (((__INSTANCE__) == DMA1) || ((__INSTANCE__) == DMA2))

#define IS_LL_DMA_CHANNEL(__VALUE__)             ((__VALUE__) <= LL_DMA_CHANNEL_7)

#define IS_LL_DMA_DIRECTION(__VALUE__)           (((__VALUE__) == LL_DMA_DIRECTION_MEMORY_TO_MEMORY) \
                                               || ((__VALUE__) == LL_DMA_DIRECTION_MEMORY_TO_PERIPH) \
                                               || ((__VALUE__) == LL_DMA_DIRECTION_PERIPH_TO_MEMORY) \
                                               || ((__VALUE__) == LL_DMA_DIRECTION_PERIPH_TO_PERIPH))

#define IS_LL_DMA_MODE(__VALUE__)                (((__VALUE__) == LL_DMA_MODE_NORMAL) \
                                               || ((__VALUE__) == LL_DMA_MODE_CIRCULAR) \
                                               || ((__VALUE__) == DMA_CFG_RELOAD_SRC) \
                                               || ((__VALUE__) == DMA_CFG_RELOAD_DST))

#define IS_LL_DMA_SRC_INC_MODE(__VALUE__)        (((__VALUE__) == LL_DMA_SRC_INCREMENT) \
                                               || ((__VALUE__) == LL_DMA_SRC_DECREMENT) \
                                               || ((__VALUE__) == LL_DMA_SRC_NOCHANGE))

#define IS_LL_DMA_DST_INC_MODE(__VALUE__)        (((__VALUE__) == LL_DMA_DST_INCREMENT) \
                                               || ((__VALUE__) == LL_DMA_DST_DECREMENT) \
                                               || ((__VALUE__) == LL_DMA_DST_NOCHANGE))

#define IS_LL_DMA_SRC_DATA_WIDTH(__VALUE__)      (((__VALUE__) == LL_DMA_SRC_DATAWIDTH_BYTE) \
                                               || ((__VALUE__) == LL_DMA_SRC_DATAWIDTH_HALFWORD) \
                                               || ((__VALUE__) == LL_DMA_SRC_DATAWIDTH_WORD))

#define IS_LL_DMA_DST_DATA_WIDTH(__VALUE__)      (((__VALUE__) == LL_DMA_DST_DATAWIDTH_BYTE) \
                                               || ((__VALUE__) == LL_DMA_DST_DATAWIDTH_HALFWORD) \
                                               || ((__VALUE__) == LL_DMA_DST_DATAWIDTH_WORD))

#define IS_LL_DMA_SRC_BURST_LENGTH(__VALUE__)    (((__VALUE__) == LL_DMA_SRC_BURST_LENGTH_1) \
                                               || ((__VALUE__) == LL_DMA_SRC_BURST_LENGTH_4) \
                                               || ((__VALUE__) == LL_DMA_SRC_BURST_LENGTH_8) \
                                               || ((__VALUE__) == LL_DMA_SRC_BURST_LENGTH_16))

#define IS_LL_DMA_DST_BURST_LENGTH(__VALUE__)    (((__VALUE__) == LL_DMA_DST_BURST_LENGTH_1) \
                                               || ((__VALUE__) == LL_DMA_DST_BURST_LENGTH_4) \
                                               || ((__VALUE__) == LL_DMA_DST_BURST_LENGTH_8) \
                                               || ((__VALUE__) == LL_DMA_DST_BURST_LENGTH_16))

#define IS_LL_DMA_BLOCK_SIZE(__VALUE__)          (((__VALUE__) >= LL_DMA_BLOCK_SIZE_MIN) \
                                               && ((__VALUE__) <= LL_DMA_BLOCK_SIZE_MAX))

#define IS_LL_DMA_PRIORITY(__VALUE__)            ((__VALUE__) <= LL_DMA_PRIORITY_7)

#define IS_LL_DMA_SRC_HANDSHAKE(__VALUE__)       (((__VALUE__) == LL_DMA_SRC_HANDSHAKE_HARDWARE) \
                                               || ((__VALUE__) == LL_DMA_SRC_HANDSHAKE_SOFTWARE))

#define IS_LL_DMA_DST_HANDSHAKE(__VALUE__)       (((__VALUE__) == LL_DMA_DST_HANDSHAKE_HARDWARE) \
                                               || ((__VALUE__) == LL_DMA_DST_HANDSHAKE_SOFTWARE))

#define IS_LL_DMA_PERIPH_REQUEST(__VALUE__)      ((__VALUE__) <= LL_DMA_PERIPH_REQUEST_13)

#define IS_LL_DMA_FIFO_MODE(__VALUE__)           (((__VALUE__) == LL_DMA_FIFO_MODE_SINGLE) \
                                               || ((__VALUE__) == LL_DMA_FIFO_MODE_HALF))

#define IS_LL_DMA_FLOW_CONTROL_MODE(__VALUE__)   (((__VALUE__) == LL_DMA_FLOW_CONTROL_PREFETCH) \
                                               || ((__VALUE__) == LL_DMA_FLOW_CONTROL_NO_PREFETCH))

/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/
/** @defgroup DMA_LL_Private_Functions DMA Private Functions
  * @{
  */
static uint32_t DMA_BuildCTL(const LL_DMA_InitTypeDef *DMA_InitStruct);
/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @addtogroup DMA_LL_Exported_Functions
  * @{
  */

/** @addtogroup DMA_LL_EF_Init
  * @{
  */

/**
  * @brief  Build the CTL word that matches an init structure.
  * @param  DMA_InitStruct pointer to a @ref LL_DMA_InitTypeDef structure
  * @retval Value to write into CTL, interrupts left enabled
  */
static uint32_t DMA_BuildCTL(const LL_DMA_InitTypeDef *DMA_InitStruct)
{
  return (DMA_InitStruct->Direction |
          DMA_InitStruct->SrcIncMode |
          DMA_InitStruct->DstIncMode |
          DMA_InitStruct->SrcDataWidth |
          DMA_InitStruct->DstDataWidth |
          DMA_InitStruct->SrcBurstLength |
          DMA_InitStruct->DstBurstLength |
          DMA_CTL_INT_EN);
}

/**
  * @brief  Configure one channel according to DMA_InitStruct.
  * @note   The channel is left disabled and the controller is left as it was;
  *         call @ref LL_DMA_Enable() and @ref LL_DMA_EnableChannel() to start
  *         the transfer, after unmasking the interrupts that are wanted.
  * @note   The function refuses to touch a channel that is still enabled,
  *         because the manual requires every one of these registers to be
  *         written with the channel disabled.
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  DMA_InitStruct pointer to a @ref LL_DMA_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the channel registers are initialized
  *          - ERROR: the channel is enabled, so nothing was written
  */
ErrorStatus LL_DMA_Init(DMA_TypeDef *DMAx, uint32_t Channel, const LL_DMA_InitTypeDef *DMA_InitStruct)
{
  DMA_Channel_TypeDef *chan;

  /* Check the parameters */
  assert_param(IS_LL_DMA_ALL_INSTANCE(DMAx));
  assert_param(IS_LL_DMA_CHANNEL(Channel));
  assert_param(IS_LL_DMA_DIRECTION(DMA_InitStruct->Direction));
  assert_param(IS_LL_DMA_MODE(DMA_InitStruct->Mode));
  assert_param(IS_LL_DMA_SRC_INC_MODE(DMA_InitStruct->SrcIncMode));
  assert_param(IS_LL_DMA_DST_INC_MODE(DMA_InitStruct->DstIncMode));
  assert_param(IS_LL_DMA_SRC_DATA_WIDTH(DMA_InitStruct->SrcDataWidth));
  assert_param(IS_LL_DMA_DST_DATA_WIDTH(DMA_InitStruct->DstDataWidth));
  assert_param(IS_LL_DMA_SRC_BURST_LENGTH(DMA_InitStruct->SrcBurstLength));
  assert_param(IS_LL_DMA_DST_BURST_LENGTH(DMA_InitStruct->DstBurstLength));
  assert_param(IS_LL_DMA_BLOCK_SIZE(DMA_InitStruct->BlockSize));
  assert_param(IS_LL_DMA_PRIORITY(DMA_InitStruct->Priority));
  assert_param(IS_LL_DMA_SRC_HANDSHAKE(DMA_InitStruct->SrcHandshake));
  assert_param(IS_LL_DMA_DST_HANDSHAKE(DMA_InitStruct->DstHandshake));
  assert_param(IS_LL_DMA_PERIPH_REQUEST(DMA_InitStruct->SrcPeriphRequest));
  assert_param(IS_LL_DMA_PERIPH_REQUEST(DMA_InitStruct->DstPeriphRequest));
  assert_param(IS_LL_DMA_FIFO_MODE(DMA_InitStruct->FIFOMode));
  assert_param(IS_LL_DMA_FLOW_CONTROL_MODE(DMA_InitStruct->FlowControlMode));

  if (LL_DMA_IsEnabledChannel(DMAx, Channel) != 0UL)
  {
    return ERROR;
  }

  chan = &DMAx->CH[Channel];

  /* Addresses and block size */
  WRITE_REG(chan->SAR, DMA_InitStruct->SrcAddress);
  WRITE_REG(chan->DAR, DMA_InitStruct->DstAddress);
  WRITE_REG(chan->CTLH, DMA_InitStruct->BlockSize << DMA_CTLH_BLOCK_TS_Pos);

  /* Transfer description */
  WRITE_REG(chan->CTL, DMA_BuildCTL(DMA_InitStruct));

  /* Channel setup. CFG bits 29:20 are reserved in the manual; they are
     written as 1 (bit 20 set, bits 29:21 clear), as in the vendor examples. */
  WRITE_REG(chan->CFG,
            DMA_InitStruct->Mode |
            DMA_InitStruct->Priority |
            DMA_InitStruct->SrcHandshake |
            DMA_InitStruct->DstHandshake |
            DMA_CFG_RESERVED_VALUE);

  WRITE_REG(chan->CFGH,
            (DMA_InitStruct->SrcPeriphRequest << DMA_CFGH_SRC_PER_Pos) |
            (DMA_InitStruct->DstPeriphRequest << DMA_CFGH_DEST_PER_Pos) |
            DMA_InitStruct->FIFOMode |
            DMA_InitStruct->FlowControlMode |
            (DMA_CFGH_RESET_VALUE & DMA_CFGH_PROTCTL));

  return SUCCESS;
}

/**
  * @brief  Disable one channel and wait, with a bound, until CH_EN reads back 0.
  * @note   This is the bounded twin of @ref LL_DMA_DisableChannel(). Both
  *         write CH_EN = 0 and then poll the bit until it reads back 0,
  *         because that read value - not the fact that a 0 was written - is
  *         what every channel register's precondition is stated against
  *         (SAR, DAR, CTL, CTLH, CFG, CFGH),
  *         and the manual nowhere says how many cycles a channel that is
  *         mid-burst takes to drop it. The difference is only what happens
  *         when the bit never falls: LL_DMA_DisableChannel() spins for ever,
  *         this one gives up after Timeout polls and says so.
  * @note   Prefer this one. "The bit always falls eventually" is not a safe
  *         assumption: a channel whose source or destination side is answered
  *         with an AHB SPLIT or RETRY response is reported to be able to stay
  *         enabled indefinitely (provenance for that claim is spelled out on
  *         @ref LL_DMA_DisableChannel() - it comes from the DW_ahb_dmac
  *         databook by way of the user, not from the manual, which says
  *         nothing about it). Every example in this package uses this
  *         function. @ref LL_DMA_DisableChannel() is there for code that
  *         genuinely has nothing useful to do with the failure and would only
  *         wrap it in an empty if.
  * @note   It deliberately does **not** call LL_DMA_DisableChannel(): that
  *         function's own wait is unbounded, so the Timeout here would never
  *         be reached. The write is repeated instead - one write, one extra
  *         line, and the bound actually means something.
  * @note   What goes wrong if neither is used: @ref LL_DMA_Init() checks
  *         CH_EN and returns ERROR without writing anything while the bit is
  *         still set. A caller that disables and immediately re-initialises
  *         therefore keeps running the *previous* configuration, and the only
  *         visible symptom is wrong data - there is no error flag for it.
  * @note   Data still held in the channel FIFO is lost, exactly as with
  *         @ref LL_DMA_DisableChannel(). This function stops a channel, it
  *         does not drain one. The orderly way to end a transfer early is
  *         CH_SUSP plus the FIFO_EMPTY poll (CFG bits 8 and 9),
  *         which this driver leaves to the caller.
  * @note   Calling it on a channel that is already disabled costs one write
  *         and one read, so it is safe to use as the "make sure it is off"
  *         step before a first configuration.
  * @note   Timeout is a poll count, not a time. There is no time base in an
  *         LL driver, and the number of core cycles per poll depends on the
  *         compiler and on the AHB/APB ratio in force, so a caller that wants
  *         a real deadline layers its own tick check on top and passes a
  *         generous count here.
  * @rmtoll CHENREG      CH_EN         LL_DMA_DisableChannelAndWait\n
  *         CHENREG      CH_EN_WE      LL_DMA_DisableChannelAndWait
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Timeout Number of polls to spend waiting for CH_EN to read 0,
  *         or @ref LL_WAIT_FOREVER to wait without limit (see the SPLIT/RETRY
  *         warning: it may then never return)
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: CH_EN reads back 0, the channel registers may be written
  *          - ERROR: CH_EN was still 1 after Timeout polls; do NOT write the
  *            channel registers, the write would be against the manual's own
  *            precondition
  */
ErrorStatus LL_DMA_DisableChannelAndWait(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Timeout)
{
  uint32_t count = Timeout;

  /* Check the parameters */
  assert_param(IS_LL_DMA_ALL_INSTANCE(DMAx));
  assert_param(IS_LL_DMA_CHANNEL(Channel));

  /* Same write as LL_DMA_DisableChannel(); that function is not called here
     because its own wait has no upper bound (see the note above). */
  WRITE_REG(DMAx->CHENREG, __LL_DMA_WE_CLEAR(1UL << Channel));

  while (LL_DMA_IsEnabledChannel(DMAx, Channel) != 0UL)
  {
    if (count != LL_WAIT_FOREVER)
    {
      if (count == 0U)
      {
        return ERROR;
      }
      count--;
    }
  }

  return SUCCESS;
}

/**
  * @brief  Put one channel back into its reset state.
  * @note   Only the channel is reset, not the controller: the interrupt masks
  *         and pending flags of the channel are cleared as well, but the other
  *         channels and the DMA_EN bit are left alone. Use
  *         LL_AHB0_ForceReset(LL_AHB0_PERIPH_DMAx) for a full controller reset.
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @note   The channel is stopped with @ref LL_DMA_DisableChannelAndWait(),
  *         because every register written below needs CH_EN to *read back* 0.
  *         LL_DMA_DEINIT_TIMEOUT polls (a private constant of this file)
  *         is the budget; on a channel that is not moving anything the bit
  *         falls on the first read.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the channel is de-initialized
  *          - ERROR: CH_EN did not fall within LL_DMA_DEINIT_TIMEOUT
  *            polls, so **nothing was written** and the channel keeps its
  *            previous configuration
  */
ErrorStatus LL_DMA_DeInit(DMA_TypeDef *DMAx, uint32_t Channel)
{
  DMA_Channel_TypeDef *chan;

  /* Check the parameters */
  assert_param(IS_LL_DMA_ALL_INSTANCE(DMAx));
  assert_param(IS_LL_DMA_CHANNEL(Channel));

  /* Stop the channel first: every register below needs CH_EN to READ BACK 0.
     Bailing out here is the honest thing to do - writing the registers anyway
     would be a write the manual forbids, and it would leave the caller with a
     SUCCESS that means nothing. */
  if (LL_DMA_DisableChannelAndWait(DMAx, Channel, LL_DMA_DEINIT_TIMEOUT) != SUCCESS)
  {
    return ERROR;
  }

  /* Mask the five interrupt sources of this channel */
  LL_DMA_DisableIT_TFR(DMAx, Channel);
  LL_DMA_DisableIT_BLOCK(DMAx, Channel);
  LL_DMA_DisableIT_SRCTRAN(DMAx, Channel);
  LL_DMA_DisableIT_DSTTRAN(DMAx, Channel);
  LL_DMA_DisableIT_ERR(DMAx, Channel);

  /* Drop anything already pending */
  LL_DMA_ClearFlag_ALL(DMAx, Channel);

  chan = &DMAx->CH[Channel];
  WRITE_REG(chan->SAR, 0x00000000U);
  WRITE_REG(chan->DAR, 0x00000000U);
  WRITE_REG(chan->CTL, DMA_CTL_RESET_VALUE);
  WRITE_REG(chan->CTLH, DMA_CTLH_RESET_VALUE);
  WRITE_REG(chan->CFG, DMA_CFG_RESET_VALUE | (Channel << DMA_CFG_CH_PRIOR_Pos));
  WRITE_REG(chan->CFGH, DMA_CFGH_RESET_VALUE);

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_DMA_InitTypeDef field to a default value.
  * @note   The defaults describe a plain memory-to-memory block of one byte,
  *         which is deliberately not the reset state of the registers: the
  *         reset state is a peripheral-to-peripheral transfer on software
  *         handshake and would move nothing.
  * @param  DMA_InitStruct pointer to a @ref LL_DMA_InitTypeDef structure
  * @retval None
  */
void LL_DMA_StructInit(LL_DMA_InitTypeDef *DMA_InitStruct)
{
  DMA_InitStruct->SrcAddress       = 0x00000000U;
  DMA_InitStruct->DstAddress       = 0x00000000U;
  DMA_InitStruct->Direction        = LL_DMA_DIRECTION_MEMORY_TO_MEMORY;
  DMA_InitStruct->Mode             = LL_DMA_MODE_NORMAL;
  DMA_InitStruct->SrcIncMode       = LL_DMA_SRC_INCREMENT;
  DMA_InitStruct->DstIncMode       = LL_DMA_DST_INCREMENT;
  DMA_InitStruct->SrcDataWidth     = LL_DMA_SRC_DATAWIDTH_BYTE;
  DMA_InitStruct->DstDataWidth     = LL_DMA_DST_DATAWIDTH_BYTE;
  DMA_InitStruct->SrcBurstLength   = LL_DMA_SRC_BURST_LENGTH_1;
  DMA_InitStruct->DstBurstLength   = LL_DMA_DST_BURST_LENGTH_1;
  DMA_InitStruct->BlockSize        = LL_DMA_BLOCK_SIZE_MIN;
  DMA_InitStruct->Priority         = LL_DMA_PRIORITY_0;
  DMA_InitStruct->SrcHandshake     = LL_DMA_SRC_HANDSHAKE_HARDWARE;
  DMA_InitStruct->DstHandshake     = LL_DMA_DST_HANDSHAKE_HARDWARE;
  DMA_InitStruct->SrcPeriphRequest = LL_DMA_PERIPH_REQUEST_0;
  DMA_InitStruct->DstPeriphRequest = LL_DMA_PERIPH_REQUEST_0;
  DMA_InitStruct->FIFOMode         = LL_DMA_FIFO_MODE_SINGLE;
  DMA_InitStruct->FlowControlMode  = LL_DMA_FLOW_CONTROL_PREFETCH;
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

#endif /* defined (DMA1) || defined (DMA2) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
