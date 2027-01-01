/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_dma.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of DMA LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL DMA driver drives the two 8-channel DMA controllers of the UM324xF
    (DMA1 at 0x40700000, DMA2 at 0x40800000):
      (+) Per channel: source / destination address, block size, transfer type
          and flow control, address increment, transfer width, burst length,
          priority, auto reload, handshake selection and peripheral request
          number, FIFO mode, suspend
      (+) Software handshake (Req / Single / Last, source and destination)
      (+) Five interrupt sources per channel (TFR, BLOCK, SRCTRAN, DSTTRAN,
          ERR) with raw status, masked status and clear registers
      (+) Init / DeInit / StructInit functions (USE_FULL_LL_DRIVER)

    [..]
    Configuration order:
      (#) LL_DMA_Init() or the unitary setters - the channel must be disabled
          while any of SAR / DAR / CTL / CTLH / CFG / CFGH is written. The
          manual states that precondition as a *read* condition, CH_EN = 0
          (in the CTL description and the same note on every other channel
          register). @ref LL_DMA_DisableChannel() therefore does not return
          until CH_EN actually reads back 0, so on return the precondition
          holds and the configuration writes below may follow immediately.
          Callers that cannot afford an unbounded wait use
          @ref LL_DMA_DisableChannelAndWait(), which polls the same bit with a
          caller-supplied limit and reports failure instead of spinning. That
          is the one the examples use, because a channel whose source or
          destination side is answered with an AHB SPLIT or RETRY response is
          reported to be able to stay enabled for good - see the provenance
          note on LL_DMA_DisableChannel().
      (#) LL_DMA_EnableIT_xxx() for the interrupts that are needed.
      (#) LL_DMA_Enable() - the controller enable must come before the first
          channel enable.
      (#) LL_DMA_EnableChannel().
      (#) Wait for the interrupt or poll LL_DMA_IsEnabledChannel(): the
          hardware clears CH_EN itself when the transfer ends.
      (#) LL_DMA_ClearFlag_xxx().

    [..]
    UM324xF specifics - read these before using the driver:
      (+) Write-enable registers. CHENREG, the five MASKxxx registers and the
          six software handshake registers only take a bit when the matching
          write-enable bit (bit x + 8) is set in the same write.
          Every function of this driver that
          touches those registers adds the write-enable bits, so a caller
          never has to; the raw value of a *_WE field always reads back 0.
      (+) The increment fields are not booleans: 0 = increment,
          1 = decrement, 2 and 3 = address unchanged. A
          driver ported from a part where 0 means "fixed" will silently walk
          through memory.
      (+) BLOCK_TS counts *source* items, not bytes: the number of
          destination writes follows from the two transfer widths. The field
          holds the count itself, not "count - 1" (newer controllers of this
          family use count - 1; measured here, a block of 4095 moves 4095
          items). While a transfer runs, reading CTLH gives the number of
          items already FETCHED from the source - it counts UP, so the number
          still to be read is the programmed block size minus the value read
          (measured on silicon 2026-10-14: 2 -> 11 -> 4095 over a 4095-item
          block, and 4095 once CH_EN has cleared).
      (+) CH_EN clears itself at the end of a transfer, so
          LL_DMA_IsEnabledChannel() doubles as the "transfer finished" poll.
      (+) The CLEARxxx registers are write-only and the STATUSxxx registers
          are read-only; the driver never reads the former or writes the
          latter.
      (+) The RAWxxx registers are writable but the manual advises against
          writing them in normal use, so the driver only reads them.
      (+) Handshake numbers are fixed per controller and shared: several
          peripherals sit on the same number and only one of them may be
          selected at a time (the handshake tables are reproduced
          below). SRC_PER / DEST_PER are ignored when the matching side is
          memory.
      (+) Memory is not a handshake source: with SRAM on one side, that side
          must be declared memory in TT_FC.
      (+) Reset values are not neutral: CTL resets to 0x00304801
          (TT_FC = peripheral-to-peripheral, both burst lengths 4, interrupts
          enabled), CFG to 0x00000E00 + 0x20 * channel (software handshake on
          both sides, priority = channel number) and CFGH to 0x00000004.
          LL_DMA_StructInit() gives a memory-to-memory transfer instead.
      (+) CFG bits 29:20 are reserved in the manual. LL_DMA_Init() writes
          the value 1 there (bit 20 set), as the vendor examples do.
          Bit 20 reads back 1 on silicon (2026-09-26), so the bits are
          implemented; their effect on the bus is not confirmed.
      (+) BLOCK fires at the end of every block, TFR at the end of the
          whole transfer. In normal mode both fire together. In circular
          mode (both reloads on) the transfer never ends: BLOCK fires on
          every block and TFR never fires (confirmed on silicon,
          2026-09-26 and again 2026-10-14), so a circular transfer uses the
          BLOCK interrupt.
      (+) Mind the BLOCK rate of a circular transfer: a memory-to-memory
          block of 15 bytes with single transfers finishes in about 390ns
          (measured 2026-10-14), so an interrupt handler that calls library
          functions cannot keep up and the core never leaves the handler.
          Anything below it then stops - with a channel interrupt at
          preemption priority 0 the SysTick interrupt itself is starved, so a
          delay built on the SysTick interrupt never returns (LL_mDelay()
          polls the SysTick flag and still makes progress, a handler-based
          delay does not). Give a circular block enough items, or lower the
          channel's preemption priority.
      (+) A circular transfer with the BLOCK interrupt unmasked waits for the
          BLOCK status after every block. Measured 2026-10-16 (ADC1 FIFO to
          DMA2 channel 2, hardware handshake, 3 words a block every 100 us,
          NVIC line off so no handler ran): with CTL.INT_EN set
          (LL_DMA_EnableIT()) and BLOCK unmasked (LL_DMA_EnableIT_BLOCK())
          the channel moved one block and then stopped until
          LL_DMA_ClearFlag_BLOCK(); with INT_EN clear, or with BLOCK masked,
          it kept going (RAWBLOCK still sets). The BLOCK handler is then part
          of the data path: while it does not run - a debugger halt,
          interrupts disabled, a long handler of higher priority - the
          peripheral is not served. An ADC that overflowed meanwhile is not
          repaired by resetting DMA2; see the LL ADC driver.

    [..]
    DMA1 handshake numbers - one line per number, the
    peripherals that share it:
      (+)  0: SPI3_RX, I2C1_RX, TIM4_CH1, I2S2_RX, UART5_RX, TIM5_CH3, TIM5_UP
      (+)  1: TIM2_UP, TIM2_CH3, UART3_RX, TIM5_CH4, TIM5_TRIG, TIM6_UP
      (+)  2: SPI3_RX, TIM7_UP, I2S2_RX, I2C3_RX, UART4_RX, TIM3_CH4, TIM3_UP,
              TIM5_CH1, I2C2_RX
      (+)  3: SPI2_RX, TIM4_CH2, I2S1_RX, UART3_TX, TIM5_TRIG, TIM5_CH4,
              I2C2_RX, UART3_TX
      (+)  4: SPI2_TX, TIM7_UP, I2S1_TX, I2C3_TX, UART4_TX, TIM3_TRIG,
              TIM3_CH1, TIM5_CH2
      (+)  5: SPI3_TX, I2C1_RX, I2S2_TX, TIM2_CH1, UART2_RX, TIM3_CH2, DAC1
      (+)  6: I2C1_TX, TIM4_UP, TIM2_CH2, TIM2_CH4, UART2_TX, TIM5_UP, DAC2
      (+)  7: SPI3_TX, I2C1_RX, TIM4_CH3, TIM2_CH4, TIM2_UP, UART5_TX, TIM3_CH3
      (+)  8: QSPI_RX, TIM12_CH2, TIM13_CH1, TIM14_TRIG, TIM4_CH4
      (+)  9: QSPI_TX, TIM12_CH3, TIM13_CH2, TIM14_CH1, TIM4_TRIG
      (+) 10: TIM12_CH4, TIM13_CH3, TIM14_CH2, USART7_RX, TIM2_TRIG
      (+) 11: TIM12_UP, TIM13_CH4, TIM14_CH3, USART6_TX, USART7_TX
      (+) 12: TIM12_TRIG, TIM13_UP, TIM14_CH4
      (+) 13: TIM12_CH1, TIM13_TRIG, TIM14_UP

    [..]
    DMA2 handshake numbers:
      (+)  0: ADC1, SPI1_RX, TIM1_TRIG
      (+)  1: DCMI, UART6_RX, TIM1_CH1, TIM8_UP
      (+)  2: TIM8_CH1, TIM8_CH2, TIM8_CH3, ADC2, SPI1_RX, UART1_RX,
              UART6_RX, TIM1_CH2
      (+)  3: ADC2, SPI1_TX, TIM1_CH1, TIM8_CH2
      (+)  4: ADC1, TIM1_CH4, TIM1_TRIG, TIM1_COM, TIM8_CH3
      (+)  5: QSPI_TX, AES_OUT, SPI1_TX, UART1_RX, TIM1_UP
      (+)  6: TIM1_CH1, TIM1_CH2, TIM1_CH3, QSPI_RX, UART6_TX
      (+)  7: DCMI, SHA_IN, UART1_TX, UART6_TX, TIM8_CH4, TIM8_TRIG, TIM8_COM
      (+)  8: SPI4_RX, TIM9_UP, TIM10_CH4, TIM11_CH3
      (+)  9: SPI4_TX, TIM9_TRIG, TIM10_UP, TIM11_CH4
      (+) 10: TIM9_CH1, TIM10_TRIG, TIM11_UP, USART8_RX
      (+) 11: TIM9_CH2, TIM10_CH1, TIM11_TRIG, USART8_TX
      (+) 12: CORDIC_IN, TIM9_CH3, TIM10_CH2, TIM11_CH1
      (+) 13: CORDIC_OUT, TIM9_CH4, TIM10_CH3, TIM11_CH2

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_DMA_H
#define UM324XF_LL_DMA_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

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
/** @defgroup DMA_LL_Private_Constants DMA Private Constants
  * @{
  */

/**
  * @brief  Write-enable shift of the registers that need one.
  */
#define DMA_WE_SHIFT                       8U

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup DMA_LL_Private_Macros DMA Private Macros
  * @{
  */

/**
  * @brief  Channel register block of channel @p __CHANNEL__ of @p __DMAx__.
  */
#define __LL_DMA_CHANNEL(__DMAx__, __CHANNEL__)  (&((__DMAx__)->CH[(__CHANNEL__)]))

/**
  * @brief  Value that sets the bits of @p __MASK__ in a write-enable register.
  */
#define __LL_DMA_WE_SET(__MASK__)                                              \
  ((((uint32_t)(__MASK__)) << DMA_WE_SHIFT) | ((uint32_t)(__MASK__)))

/**
  * @brief  Value that clears the bits of @p __MASK__ in a write-enable register.
  */
#define __LL_DMA_WE_CLEAR(__MASK__)   (((uint32_t)(__MASK__)) << DMA_WE_SHIFT)

/**
  * @}
  */

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup DMA_LL_ES_INIT DMA Exported Init structure
  * @{
  */

/**
  * @brief  LL DMA init structure definition
  */
typedef struct
{
  uint32_t SrcAddress;            /*!< Source address of the transfer.
                                       This parameter must be a value between 0x00000000 and 0xFFFFFFFF.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetSourceAddress(). */

  uint32_t DstAddress;            /*!< Destination address of the transfer.
                                       This parameter must be a value between 0x00000000 and 0xFFFFFFFF.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetDestinationAddress(). */

  uint32_t Direction;             /*!< Transfer type and flow control.
                                       This parameter can be a value of @ref DMA_LL_EC_DIRECTION.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetDataTransferDirection(). */

  uint32_t Mode;                  /*!< Normal or auto-reload (circular) operation.
                                       This parameter can be a value of @ref DMA_LL_EC_MODE.

                                       This field can be modified afterwards using unitary functions @ref LL_DMA_EnableSourceReload() and @ref LL_DMA_EnableDestinationReload(). */

  uint32_t SrcIncMode;            /*!< Source address behaviour.
                                       This parameter can be a value of @ref DMA_LL_EC_SRC_INCREMENT_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetSourceIncMode(). */

  uint32_t DstIncMode;            /*!< Destination address behaviour.
                                       This parameter can be a value of @ref DMA_LL_EC_DST_INCREMENT_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetDestinationIncMode(). */

  uint32_t SrcDataWidth;          /*!< Width of one source item.
                                       This parameter can be a value of @ref DMA_LL_EC_SRC_DATA_WIDTH.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetSourceDataWidth(). */

  uint32_t DstDataWidth;          /*!< Width of one destination item.
                                       This parameter can be a value of @ref DMA_LL_EC_DST_DATA_WIDTH.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetDestinationDataWidth(). */

  uint32_t SrcBurstLength;        /*!< Number of source items moved per accepted request.
                                       This parameter can be a value of @ref DMA_LL_EC_SRC_BURST_LENGTH.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetSourceBurstLength(). */

  uint32_t DstBurstLength;        /*!< Number of destination items moved per accepted request.
                                       This parameter can be a value of @ref DMA_LL_EC_DST_BURST_LENGTH.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetDestinationBurstLength(). */

  uint32_t BlockSize;             /*!< Number of source items in one block.
                                       This parameter must be a value between 1 and 4095.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetBlockSize(). */

  uint32_t Priority;              /*!< Channel priority, 0 is the lowest.
                                       This parameter can be a value of @ref DMA_LL_EC_PRIORITY.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetChannelPriority(). */

  uint32_t SrcHandshake;          /*!< Source handshake source: hardware or software.
                                       This parameter can be a value of @ref DMA_LL_EC_SRC_HANDSHAKE.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetSourceHandshake(). */

  uint32_t DstHandshake;          /*!< Destination handshake source: hardware or software.
                                       This parameter can be a value of @ref DMA_LL_EC_DST_HANDSHAKE.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetDestinationHandshake(). */

  uint32_t SrcPeriphRequest;      /*!< Handshake number of the source peripheral, ignored when the source is memory.
                                       This parameter can be a value of @ref DMA_LL_EC_PERIPH_REQUEST.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetSourcePeriphRequest(). */

  uint32_t DstPeriphRequest;      /*!< Handshake number of the destination peripheral, ignored when the destination is memory.
                                       This parameter can be a value of @ref DMA_LL_EC_PERIPH_REQUEST.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetDestinationPeriphRequest(). */

  uint32_t FIFOMode;              /*!< How full the channel FIFO must be before a burst starts.
                                       This parameter can be a value of @ref DMA_LL_EC_FIFO_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetFIFOMode(). */

  uint32_t FlowControlMode;       /*!< Whether the source is prefetched.
                                       This parameter can be a value of @ref DMA_LL_EC_FLOW_CONTROL_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_DMA_SetFlowControlMode(). */
} LL_DMA_InitTypeDef;

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/* Exported constants --------------------------------------------------------*/
/**
  * @brief  Timeout value meaning "no timeout": the wait polls until the
  *         condition is met. Any other value is a poll budget (0 = check once).
  */
#ifndef LL_WAIT_FOREVER
#define LL_WAIT_FOREVER                    0xFFFFFFFFUL
#endif

/** @defgroup DMA_LL_Exported_Constants DMA Exported Constants
  * @{
  */

/** @defgroup DMA_LL_EC_CHANNEL CHANNEL
  * @{
  */
#define LL_DMA_CHANNEL_0                   0x00000000U /*!< DMA channel 0 */
#define LL_DMA_CHANNEL_1                   0x00000001U /*!< DMA channel 1 */
#define LL_DMA_CHANNEL_2                   0x00000002U /*!< DMA channel 2 */
#define LL_DMA_CHANNEL_3                   0x00000003U /*!< DMA channel 3 */
#define LL_DMA_CHANNEL_4                   0x00000004U /*!< DMA channel 4 */
#define LL_DMA_CHANNEL_5                   0x00000005U /*!< DMA channel 5 */
#define LL_DMA_CHANNEL_6                   0x00000006U /*!< DMA channel 6 */
#define LL_DMA_CHANNEL_7                   0x00000007U /*!< DMA channel 7 */
#define LL_DMA_CHANNEL_ALL                 0x000000FFU /*!< Mask of every channel, for the flag and enable functions */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_DIRECTION Transfer direction and flow control
  * @{
  */
#define LL_DMA_DIRECTION_MEMORY_TO_MEMORY  (0x0UL << DMA_CTL_TT_FC_Pos) /*!< Memory to memory, DMA is the flow controller */
#define LL_DMA_DIRECTION_MEMORY_TO_PERIPH  (0x1UL << DMA_CTL_TT_FC_Pos) /*!< Memory to peripheral */
#define LL_DMA_DIRECTION_PERIPH_TO_MEMORY  (0x2UL << DMA_CTL_TT_FC_Pos) /*!< Peripheral to memory */
#define LL_DMA_DIRECTION_PERIPH_TO_PERIPH  (0x3UL << DMA_CTL_TT_FC_Pos) /*!< Peripheral to peripheral (reset value) */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_MODE Transfer mode
  * @{
  */
#define LL_DMA_MODE_NORMAL                 0x00000000U                 /*!< The channel stops at the end of the block */
#define LL_DMA_MODE_CIRCULAR               (DMA_CFG_RELOAD_SRC | DMA_CFG_RELOAD_DST) /*!< Both addresses are reloaded and a new block starts;
                                                                                    BLOCK fires on every block, TFR never fires */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_SRC_INCREMENT_MODE Source increment mode
  * @{
  */
#define LL_DMA_SRC_INCREMENT               (0x0UL << DMA_CTL_SINC_Pos) /*!< Source address counts up */
#define LL_DMA_SRC_DECREMENT               (0x1UL << DMA_CTL_SINC_Pos) /*!< Source address counts down */
#define LL_DMA_SRC_NOCHANGE                (0x2UL << DMA_CTL_SINC_Pos) /*!< Source address stays put */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_DST_INCREMENT_MODE Destination increment mode
  * @{
  */
#define LL_DMA_DST_INCREMENT               (0x0UL << DMA_CTL_DINC_Pos) /*!< Destination address counts up */
#define LL_DMA_DST_DECREMENT               (0x1UL << DMA_CTL_DINC_Pos) /*!< Destination address counts down */
#define LL_DMA_DST_NOCHANGE                (0x2UL << DMA_CTL_DINC_Pos) /*!< Destination address stays put */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_SRC_DATA_WIDTH Source data width
  * @{
  */
#define LL_DMA_SRC_DATAWIDTH_BYTE          (0x0UL << DMA_CTL_SRC_TR_WIDTH_Pos) /*!< 8-bit source items */
#define LL_DMA_SRC_DATAWIDTH_HALFWORD      (0x1UL << DMA_CTL_SRC_TR_WIDTH_Pos) /*!< 16-bit source items */
#define LL_DMA_SRC_DATAWIDTH_WORD          (0x2UL << DMA_CTL_SRC_TR_WIDTH_Pos) /*!< 32-bit source items */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_DST_DATA_WIDTH Destination data width
  * @{
  */
#define LL_DMA_DST_DATAWIDTH_BYTE          (0x0UL << DMA_CTL_DST_TR_WIDTH_Pos) /*!< 8-bit destination items */
#define LL_DMA_DST_DATAWIDTH_HALFWORD      (0x1UL << DMA_CTL_DST_TR_WIDTH_Pos) /*!< 16-bit destination items */
#define LL_DMA_DST_DATAWIDTH_WORD          (0x2UL << DMA_CTL_DST_TR_WIDTH_Pos) /*!< 32-bit destination items */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_SRC_BURST_LENGTH Source burst length
  * @{
  */
#define LL_DMA_SRC_BURST_LENGTH_1          (0x0UL << DMA_CTL_SRC_MSIZE_Pos)  /*!< 1 item per accepted source request */
#define LL_DMA_SRC_BURST_LENGTH_4          (0x1UL << DMA_CTL_SRC_MSIZE_Pos)  /*!< 4 items per accepted source request (reset value) */
#define LL_DMA_SRC_BURST_LENGTH_8          (0x2UL << DMA_CTL_SRC_MSIZE_Pos)  /*!< 8 items per accepted source request */
#define LL_DMA_SRC_BURST_LENGTH_16         (0x3UL << DMA_CTL_SRC_MSIZE_Pos)  /*!< 16 items per accepted source request */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_DST_BURST_LENGTH Destination burst length
  * @{
  */
#define LL_DMA_DST_BURST_LENGTH_1          (0x0UL << DMA_CTL_DST_MSIZE_Pos)  /*!< 1 item per accepted destination request */
#define LL_DMA_DST_BURST_LENGTH_4          (0x1UL << DMA_CTL_DST_MSIZE_Pos)  /*!< 4 items per accepted destination request (reset value) */
#define LL_DMA_DST_BURST_LENGTH_8          (0x2UL << DMA_CTL_DST_MSIZE_Pos)  /*!< 8 items per accepted destination request */
#define LL_DMA_DST_BURST_LENGTH_16         (0x3UL << DMA_CTL_DST_MSIZE_Pos)  /*!< 16 items per accepted destination request */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_PRIORITY Channel priority
  * @{
  */
#define LL_DMA_PRIORITY_0                  (0x0UL << DMA_CFG_CH_PRIOR_Pos)   /*!< Lowest priority */
#define LL_DMA_PRIORITY_1                  (0x1UL << DMA_CFG_CH_PRIOR_Pos)   /*!< Priority 1 */
#define LL_DMA_PRIORITY_2                  (0x2UL << DMA_CFG_CH_PRIOR_Pos)   /*!< Priority 2 */
#define LL_DMA_PRIORITY_3                  (0x3UL << DMA_CFG_CH_PRIOR_Pos)   /*!< Priority 3 */
#define LL_DMA_PRIORITY_4                  (0x4UL << DMA_CFG_CH_PRIOR_Pos)   /*!< Priority 4 */
#define LL_DMA_PRIORITY_5                  (0x5UL << DMA_CFG_CH_PRIOR_Pos)   /*!< Priority 5 */
#define LL_DMA_PRIORITY_6                  (0x6UL << DMA_CFG_CH_PRIOR_Pos)   /*!< Priority 6 */
#define LL_DMA_PRIORITY_7                  (0x7UL << DMA_CFG_CH_PRIOR_Pos)   /*!< Highest priority */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_SRC_HANDSHAKE Source handshake selection
  * @{
  */
#define LL_DMA_SRC_HANDSHAKE_HARDWARE      0x00000000U                       /*!< The source peripheral drives the request */
#define LL_DMA_SRC_HANDSHAKE_SOFTWARE      DMA_CFG_HS_SEL_SRC                /*!< Software drives the request (reset value) */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_DST_HANDSHAKE Destination handshake selection
  * @{
  */
#define LL_DMA_DST_HANDSHAKE_HARDWARE      0x00000000U                       /*!< The destination peripheral drives the request */
#define LL_DMA_DST_HANDSHAKE_SOFTWARE      DMA_CFG_HS_SEL_DST                /*!< Software drives the request (reset value) */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_HANDSHAKE_POLARITY Handshake polarity
  * @{
  */
#define LL_DMA_HANDSHAKE_POLARITY_HIGH     0x00000000U                       /*!< Handshake active high - the only value the manual allows */
#define LL_DMA_HANDSHAKE_POLARITY_LOW      0x00000001U                       /*!< Handshake active low - the manual says to keep the polarity high */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_PERIPH_REQUEST Peripheral handshake number
  * @{
  */
#define LL_DMA_PERIPH_REQUEST_0            0x00000000U /*!< Handshake number 0 */
#define LL_DMA_PERIPH_REQUEST_1            0x00000001U /*!< Handshake number 1 */
#define LL_DMA_PERIPH_REQUEST_2            0x00000002U /*!< Handshake number 2 */
#define LL_DMA_PERIPH_REQUEST_3            0x00000003U /*!< Handshake number 3 */
#define LL_DMA_PERIPH_REQUEST_4            0x00000004U /*!< Handshake number 4 */
#define LL_DMA_PERIPH_REQUEST_5            0x00000005U /*!< Handshake number 5 */
#define LL_DMA_PERIPH_REQUEST_6            0x00000006U /*!< Handshake number 6 */
#define LL_DMA_PERIPH_REQUEST_7            0x00000007U /*!< Handshake number 7 */
#define LL_DMA_PERIPH_REQUEST_8            0x00000008U /*!< Handshake number 8 */
#define LL_DMA_PERIPH_REQUEST_9            0x00000009U /*!< Handshake number 9 */
#define LL_DMA_PERIPH_REQUEST_10           0x0000000AU /*!< Handshake number 10 */
#define LL_DMA_PERIPH_REQUEST_11           0x0000000BU /*!< Handshake number 11 */
#define LL_DMA_PERIPH_REQUEST_12           0x0000000CU /*!< Handshake number 12 */
#define LL_DMA_PERIPH_REQUEST_13           0x0000000DU /*!< Handshake number 13 */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_FIFO_MODE FIFO mode
  * @{
  */
#define LL_DMA_FIFO_MODE_SINGLE            0x00000000U /*!< One free item or one available item is enough to start a transfer */
#define LL_DMA_FIFO_MODE_HALF              DMA_CFGH_FIFO_MODE /*!< Wait for half the FIFO, except at the end of a burst or block */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_FLOW_CONTROL_MODE Flow control mode
  * @{
  */
#define LL_DMA_FLOW_CONTROL_PREFETCH       0x00000000U /*!< The source is read as soon as data is available */
#define LL_DMA_FLOW_CONTROL_NO_PREFETCH    DMA_CFGH_FCMODE /*!< No source read until the destination transfer of the previous data is done */
/**
  * @}
  */

/** @defgroup DMA_LL_EC_BLOCK_SIZE Block size limits
  * @{
  */
#define LL_DMA_BLOCK_SIZE_MIN              1U    /*!< Smallest number of source items in a block */
#define LL_DMA_BLOCK_SIZE_MAX              4095U /*!< Largest number of source items in a block */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup DMA_LL_Exported_Macros DMA Exported Macros
  * @{
  */

/**
  * @brief  Write @p __VALUE__ to @p __REG__ of @p __INSTANCE__.
  */
#define LL_DMA_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG((__INSTANCE__)->__REG__, (__VALUE__))

/**
  * @brief  Read @p __REG__ of @p __INSTANCE__.
  */
#define LL_DMA_ReadReg(__INSTANCE__, __REG__) READ_REG((__INSTANCE__)->__REG__)

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup DMA_LL_Exported_Functions DMA Exported Functions
  * @{
  */

/** @defgroup DMA_LL_EF_Controller Controller and channel enable
  * @{
  */

/**
  * @brief  Enable the DMA controller.
  * @note   The controller must be enabled before any
  *         channel of it is enabled.
  * @rmtoll CFGREG       DMA_EN        LL_DMA_Enable
  * @param  DMAx DMA instance
  * @retval None
  */
__STATIC_INLINE void LL_DMA_Enable(DMA_TypeDef *DMAx)
{
  SET_BIT(DMAx->CFGREG, DMA_CFGREG_DMA_EN);
}

/**
  * @brief  Disable the DMA controller.
  * @rmtoll CFGREG       DMA_EN        LL_DMA_Disable
  * @param  DMAx DMA instance
  * @retval None
  */
__STATIC_INLINE void LL_DMA_Disable(DMA_TypeDef *DMAx)
{
  CLEAR_BIT(DMAx->CFGREG, DMA_CFGREG_DMA_EN);
}

/**
  * @brief  Check whether the DMA controller is enabled.
  * @rmtoll CFGREG       DMA_EN        LL_DMA_IsEnabled
  * @param  DMAx DMA instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsEnabled(const DMA_TypeDef *DMAx)
{
  return ((READ_BIT(DMAx->CFGREG, DMA_CFGREG_DMA_EN) == DMA_CFGREG_DMA_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable one channel.
  * @note   The write-enable bit is added by this function. The hardware clears
  *         CH_EN again when the transfer ends.
  * @rmtoll CHENREG      CH_EN         LL_DMA_EnableChannel\n
  *         CHENREG      CH_EN_WE      LL_DMA_EnableChannel
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_EnableChannel(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->CHENREG, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @brief  Disable one channel and wait until CH_EN reads back 0.
  * @note   Data still held in the channel FIFO is lost. This stops a channel,
  *         it does not drain one; the orderly early stop is CH_SUSP plus the
  *         FIFO_EMPTY poll (CFG bits 8 and 9).
  * @note   **The poll is the point of this function, not a read-back.** Every
  *         channel register - SAR, DAR, CTL, CTLH, CFG, CFGH - carries the
  *         same note in the manual, "must be written while CH_EN = 0",
  *         and that is a condition on the
  *         value CH_EN *reads back* as, not on the fact that a 0 was written
  *         to it. Two separate things stand between the write and that
  *         condition: the write to an APB register is posted, so the core
  *         retires the store into the bus bridge and runs on; and the manual
  *         nowhere states how many cycles a channel that is mid-burst takes
  *         to actually drop CH_EN. A single dummy read-back would settle the
  *         first and say nothing about the second. Reading the bit until it
  *         is 0 settles both, and it is the only thing the caller can do
  *         without a number the manual does not give.
  * @note   On return the precondition of every channel register is satisfied,
  *         so LL_DMA_Init() or the unitary setters may follow immediately.
  * @warning This spins with **no upper bound**, and there is a reported case
  *          in which the bit never falls at all: when the source or the
  *          destination side of the transfer is answered with an AHB SPLIT or
  *          RETRY response, the channel can stay enabled indefinitely. Any
  *          code that must stay responsive, and any code running under a
  *          watchdog it cannot feed from here, uses
  *          @ref LL_DMA_DisableChannelAndWait() instead: same write, same
  *          poll, a caller-supplied limit and an ErrorStatus. All the
  *          examples in this package use the bounded one for exactly that
  *          reason.
  * @note    Provenance of the SPLIT/RETRY case, stated plainly because it is
  *          **not** from a document held here: it was supplied by the user as
  *          a quotation from the DesignWare DW_ahb_dmac databook (the IP this
  *          controller is built on), together with the observation that the
  *          Linux dw_dmac driver does the same thing - dwc_chan_disable()
  *          clears the bit and then spins on
  *          "while (readl(CH_EN) & mask)". Neither the databook nor that
  *          driver source has been read here, so this is corroboration of the
  *          approach, not a citation anyone should re-quote as verified.
  *          The manual does not mention SPLIT/RETRY, and it does not state any
  *          upper bound on how long CH_EN may stay set either - which is the
  *          whole reason the poll exists.
  * @warning Do not "optimise" the poll away. Skipping it is silent: @ref
  *          LL_DMA_Init() returns ERROR while CH_EN is still 1 and writes not
  *          one register, so a caller that ignores the return value goes on
  *          running the *previous* configuration with no flag, no interrupt
  *          and a channel that still looks alive.
  * @rmtoll CHENREG      CH_EN         LL_DMA_DisableChannel\n
  *         CHENREG      CH_EN_WE      LL_DMA_DisableChannel
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_DisableChannel(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->CHENREG, __LL_DMA_WE_CLEAR(1UL << Channel));

  /* Wait for the bit itself, not for the write. CH_EN_WE reads back as 0 by
     design, so only bit Channel is looked at. */
  while (READ_BIT(DMAx->CHENREG, 1UL << Channel) != 0UL)
  {
  }
}

/**
  * @brief  Check whether one channel is enabled.
  * @note   A channel that has finished its transfer reads back as disabled, so
  *         this is also the "transfer done" poll of step 8 of the manual's configuration procedure.
  * @rmtoll CHENREG      CH_EN         LL_DMA_IsEnabledChannel
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsEnabledChannel(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->CHENREG, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Read the enable state of every channel at once.
  * @rmtoll CHENREG      CH_EN         LL_DMA_ReadEnabledChannels
  * @param  DMAx DMA instance
  * @retval Bit x is channel x
  */
__STATIC_INLINE uint32_t LL_DMA_ReadEnabledChannels(const DMA_TypeDef *DMAx)
{
  return (READ_BIT(DMAx->CHENREG, DMA_CHENREG_CH_EN) >> DMA_CHENREG_CH_EN_Pos);
}

/**
  * @}
  */

/** @defgroup DMA_LL_EF_Configuration Channel configuration
  * @{
  */

/**
  * @brief  Write the whole CTL register of a channel.
  * @note   The channel must be disabled.
  * @rmtoll CTL          TT_FC         LL_DMA_ConfigTransfer\n
  *         CTL          SRC_MSIZE     LL_DMA_ConfigTransfer\n
  *         CTL          DST_MSIZE     LL_DMA_ConfigTransfer\n
  *         CTL          SINC          LL_DMA_ConfigTransfer\n
  *         CTL          DINC          LL_DMA_ConfigTransfer\n
  *         CTL          SRC_TR_WIDTH  LL_DMA_ConfigTransfer\n
  *         CTL          DST_TR_WIDTH  LL_DMA_ConfigTransfer\n
  *         CTL          INT_EN        LL_DMA_ConfigTransfer
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Configuration Any combination of one value of @ref DMA_LL_EC_DIRECTION,
  *         @ref DMA_LL_EC_SRC_INCREMENT_MODE, @ref DMA_LL_EC_DST_INCREMENT_MODE,
  *         @ref DMA_LL_EC_SRC_DATA_WIDTH, @ref DMA_LL_EC_DST_DATA_WIDTH,
  *         @ref DMA_LL_EC_SRC_BURST_LENGTH and @ref DMA_LL_EC_DST_BURST_LENGTH
  * @retval None
  */
__STATIC_INLINE void LL_DMA_ConfigTransfer(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Configuration)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CTL,
             DMA_CTL_TT_FC | DMA_CTL_SRC_MSIZE | DMA_CTL_DST_MSIZE | DMA_CTL_SINC |
             DMA_CTL_DINC | DMA_CTL_SRC_TR_WIDTH | DMA_CTL_DST_TR_WIDTH,
             Configuration);
}

/**
  * @brief  Set the transfer type and flow control.
  * @rmtoll CTL          TT_FC         LL_DMA_SetDataTransferDirection
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Direction This parameter can be one of @ref DMA_LL_EC_DIRECTION
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetDataTransferDirection(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Direction)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_TT_FC, Direction);
}

/**
  * @brief  Get the transfer type and flow control.
  * @rmtoll CTL          TT_FC         LL_DMA_GetDataTransferDirection
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_DIRECTION
  */
__STATIC_INLINE uint32_t LL_DMA_GetDataTransferDirection(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_TT_FC));
}

/**
  * @brief  Set how the source address moves.
  * @rmtoll CTL          SINC          LL_DMA_SetSourceIncMode
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  IncMode This parameter can be one of @ref DMA_LL_EC_SRC_INCREMENT_MODE
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetSourceIncMode(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t IncMode)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_SINC, IncMode);
}

/**
  * @brief  Get how the source address moves.
  * @rmtoll CTL          SINC          LL_DMA_GetSourceIncMode
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_SRC_INCREMENT_MODE, where the encoding 0x3 reads back as itself
  */
__STATIC_INLINE uint32_t LL_DMA_GetSourceIncMode(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_SINC));
}

/**
  * @brief  Set how the destination address moves.
  * @rmtoll CTL          DINC          LL_DMA_SetDestinationIncMode
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  IncMode This parameter can be one of @ref DMA_LL_EC_DST_INCREMENT_MODE
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetDestinationIncMode(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t IncMode)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_DINC, IncMode);
}

/**
  * @brief  Get how the destination address moves.
  * @rmtoll CTL          DINC          LL_DMA_GetDestinationIncMode
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_DST_INCREMENT_MODE, where the encoding 0x3 reads back as itself
  */
__STATIC_INLINE uint32_t LL_DMA_GetDestinationIncMode(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_DINC));
}

/**
  * @brief  Set the width of one source item.
  * @rmtoll CTL          SRC_TR_WIDTH  LL_DMA_SetSourceDataWidth
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  DataWidth This parameter can be one of @ref DMA_LL_EC_SRC_DATA_WIDTH
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetSourceDataWidth(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t DataWidth)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_SRC_TR_WIDTH, DataWidth);
}

/**
  * @brief  Get the width of one source item.
  * @rmtoll CTL          SRC_TR_WIDTH  LL_DMA_GetSourceDataWidth
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_SRC_DATA_WIDTH
  */
__STATIC_INLINE uint32_t LL_DMA_GetSourceDataWidth(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_SRC_TR_WIDTH));
}

/**
  * @brief  Set the width of one destination item.
  * @rmtoll CTL          DST_TR_WIDTH  LL_DMA_SetDestinationDataWidth
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  DataWidth This parameter can be one of @ref DMA_LL_EC_DST_DATA_WIDTH
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetDestinationDataWidth(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t DataWidth)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_DST_TR_WIDTH, DataWidth);
}

/**
  * @brief  Get the width of one destination item.
  * @rmtoll CTL          DST_TR_WIDTH  LL_DMA_GetDestinationDataWidth
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_DST_DATA_WIDTH
  */
__STATIC_INLINE uint32_t LL_DMA_GetDestinationDataWidth(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_DST_TR_WIDTH));
}

/**
  * @brief  Set how many source items one accepted request moves.
  * @rmtoll CTL          SRC_MSIZE     LL_DMA_SetSourceBurstLength
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  BurstLength This parameter can be one of @ref DMA_LL_EC_SRC_BURST_LENGTH
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetSourceBurstLength(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t BurstLength)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_SRC_MSIZE, BurstLength);
}

/**
  * @brief  Get how many source items one accepted request moves.
  * @rmtoll CTL          SRC_MSIZE     LL_DMA_GetSourceBurstLength
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_SRC_BURST_LENGTH
  */
__STATIC_INLINE uint32_t LL_DMA_GetSourceBurstLength(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_SRC_MSIZE));
}

/**
  * @brief  Set how many destination items one accepted request moves.
  * @rmtoll CTL          DST_MSIZE     LL_DMA_SetDestinationBurstLength
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  BurstLength This parameter can be one of @ref DMA_LL_EC_DST_BURST_LENGTH
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetDestinationBurstLength(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t BurstLength)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_DST_MSIZE, BurstLength);
}

/**
  * @brief  Get how many destination items one accepted request moves.
  * @rmtoll CTL          DST_MSIZE     LL_DMA_GetDestinationBurstLength
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_DST_BURST_LENGTH
  */
__STATIC_INLINE uint32_t LL_DMA_GetDestinationBurstLength(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_DST_MSIZE));
}

/**
  * @brief  Set the channel priority.
  * @rmtoll CFG          CH_PRIOR      LL_DMA_SetChannelPriority
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Priority This parameter can be one of @ref DMA_LL_EC_PRIORITY
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetChannelPriority(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Priority)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_CH_PRIOR, Priority);
}

/**
  * @brief  Get the channel priority.
  * @rmtoll CFG          CH_PRIOR      LL_DMA_GetChannelPriority
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_PRIORITY
  */
__STATIC_INLINE uint32_t LL_DMA_GetChannelPriority(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_CH_PRIOR));
}

/**
  * @brief  Set the number of source items in one block.
  * @note   BLOCK_TS counts source items; the number of destination writes
  *         follows from the two transfer widths.
  * @rmtoll CTLH         BLOCK_TS      LL_DMA_SetBlockSize
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  BlockSize Between @ref LL_DMA_BLOCK_SIZE_MIN and @ref LL_DMA_BLOCK_SIZE_MAX
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetBlockSize(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t BlockSize)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CTLH, DMA_CTLH_BLOCK_TS,
             BlockSize << DMA_CTLH_BLOCK_TS_Pos);
}

/**
  * @brief  Get the block size, or, once the transfer has started, the number of
  *         source items already fetched.
  * @rmtoll CTLH         BLOCK_TS      LL_DMA_GetBlockSize
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval Between 0 and @ref LL_DMA_BLOCK_SIZE_MAX
  */
__STATIC_INLINE uint32_t LL_DMA_GetBlockSize(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CTLH, DMA_CTLH_BLOCK_TS) >> DMA_CTLH_BLOCK_TS_Pos);
}

/**
  * @brief  Set both addresses at once.
  * @note   The channel must be disabled. Both registers move on during the
  *         transfer, so they have to be rewritten before a channel is restarted
  *         unless auto reload is on.
  * @rmtoll SAR          SAR           LL_DMA_ConfigAddresses\n
  *         DAR          DAR           LL_DMA_ConfigAddresses
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  SrcAddress Source address
  * @param  DstAddress Destination address
  * @retval None
  */
__STATIC_INLINE void LL_DMA_ConfigAddresses(DMA_TypeDef *DMAx, uint32_t Channel,
                                            uint32_t SrcAddress, uint32_t DstAddress)
{
  WRITE_REG(__LL_DMA_CHANNEL(DMAx, Channel)->SAR, SrcAddress);
  WRITE_REG(__LL_DMA_CHANNEL(DMAx, Channel)->DAR, DstAddress);
}

/**
  * @brief  Set the source address.
  * @rmtoll SAR          SAR           LL_DMA_SetSourceAddress
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Address Source address
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetSourceAddress(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Address)
{
  WRITE_REG(__LL_DMA_CHANNEL(DMAx, Channel)->SAR, Address);
}

/**
  * @brief  Get the source address, which the hardware updates during the transfer.
  * @rmtoll SAR          SAR           LL_DMA_GetSourceAddress
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval Source address
  */
__STATIC_INLINE uint32_t LL_DMA_GetSourceAddress(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_REG(__LL_DMA_CHANNEL(DMAx, Channel)->SAR));
}

/**
  * @brief  Set the destination address.
  * @rmtoll DAR          DAR           LL_DMA_SetDestinationAddress
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Address Destination address
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetDestinationAddress(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Address)
{
  WRITE_REG(__LL_DMA_CHANNEL(DMAx, Channel)->DAR, Address);
}

/**
  * @brief  Get the destination address, which the hardware updates during the transfer.
  * @rmtoll DAR          DAR           LL_DMA_GetDestinationAddress
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval Destination address
  */
__STATIC_INLINE uint32_t LL_DMA_GetDestinationAddress(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_REG(__LL_DMA_CHANNEL(DMAx, Channel)->DAR));
}

/**
  * @}
  */

/** @defgroup DMA_LL_EF_Reload Auto reload
  * @{
  */

/**
  * @brief  Reload the source address at the end of each block and start a new one.
  * @rmtoll CFG          RELOAD_SRC    LL_DMA_EnableSourceReload
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_EnableSourceReload(DMA_TypeDef *DMAx, uint32_t Channel)
{
  SET_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_RELOAD_SRC);
}

/**
  * @brief  Stop reloading the source address.
  * @rmtoll CFG          RELOAD_SRC    LL_DMA_DisableSourceReload
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_DisableSourceReload(DMA_TypeDef *DMAx, uint32_t Channel)
{
  CLEAR_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_RELOAD_SRC);
}

/**
  * @brief  Check whether the source address is reloaded.
  * @rmtoll CFG          RELOAD_SRC    LL_DMA_IsEnabledSourceReload
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsEnabledSourceReload(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_RELOAD_SRC) == DMA_CFG_RELOAD_SRC) ? 1UL : 0UL);
}

/**
  * @brief  Reload the destination address at the end of each block and start a new one.
  * @rmtoll CFG          RELOAD_DST    LL_DMA_EnableDestinationReload
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_EnableDestinationReload(DMA_TypeDef *DMAx, uint32_t Channel)
{
  SET_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_RELOAD_DST);
}

/**
  * @brief  Stop reloading the destination address.
  * @rmtoll CFG          RELOAD_DST    LL_DMA_DisableDestinationReload
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_DisableDestinationReload(DMA_TypeDef *DMAx, uint32_t Channel)
{
  CLEAR_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_RELOAD_DST);
}

/**
  * @brief  Check whether the destination address is reloaded.
  * @rmtoll CFG          RELOAD_DST    LL_DMA_IsEnabledDestinationReload
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsEnabledDestinationReload(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_RELOAD_DST) == DMA_CFG_RELOAD_DST) ? 1UL : 0UL);
}

/**
  * @brief  Set both reload bits at once.
  * @rmtoll CFG          RELOAD_SRC    LL_DMA_SetMode\n
  *         CFG          RELOAD_DST    LL_DMA_SetMode
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Mode This parameter can be one of @ref DMA_LL_EC_MODE
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetMode(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Mode)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CFG,
             DMA_CFG_RELOAD_SRC | DMA_CFG_RELOAD_DST, Mode);
}

/**
  * @brief  Get both reload bits.
  * @rmtoll CFG          RELOAD_SRC    LL_DMA_GetMode\n
  *         CFG          RELOAD_DST    LL_DMA_GetMode
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_MODE, or one reload bit alone
  */
__STATIC_INLINE uint32_t LL_DMA_GetMode(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG,
                   DMA_CFG_RELOAD_SRC | DMA_CFG_RELOAD_DST));
}

/**
  * @}
  */

/** @defgroup DMA_LL_EF_Handshake Handshake and request routing
  * @{
  */

/**
  * @brief  Choose whether the source request comes from hardware or software.
  * @rmtoll CFG          HS_SEL_SRC    LL_DMA_SetSourceHandshake
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Handshake This parameter can be one of @ref DMA_LL_EC_SRC_HANDSHAKE
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetSourceHandshake(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Handshake)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_HS_SEL_SRC, Handshake);
}

/**
  * @brief  Get where the source request comes from.
  * @rmtoll CFG          HS_SEL_SRC    LL_DMA_GetSourceHandshake
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_SRC_HANDSHAKE
  */
__STATIC_INLINE uint32_t LL_DMA_GetSourceHandshake(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_HS_SEL_SRC));
}

/**
  * @brief  Choose whether the destination request comes from hardware or software.
  * @rmtoll CFG          HS_SEL_DST    LL_DMA_SetDestinationHandshake
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Handshake This parameter can be one of @ref DMA_LL_EC_DST_HANDSHAKE
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetDestinationHandshake(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Handshake)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_HS_SEL_DST, Handshake);
}

/**
  * @brief  Get where the destination request comes from.
  * @rmtoll CFG          HS_SEL_DST    LL_DMA_GetDestinationHandshake
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_DST_HANDSHAKE
  */
__STATIC_INLINE uint32_t LL_DMA_GetDestinationHandshake(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_HS_SEL_DST));
}

/**
  * @brief  Set the polarity of the source handshake signal.
  * @note   DMA_CFGx asks for @ref LL_DMA_HANDSHAKE_POLARITY_HIGH.
  * @rmtoll CFG          SRC_HS_POL    LL_DMA_SetSourceHandshakePolarity
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Polarity This parameter can be one of @ref DMA_LL_EC_HANDSHAKE_POLARITY
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetSourceHandshakePolarity(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Polarity)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_SRC_HS_POL,
             Polarity << DMA_CFG_SRC_HS_POL_Pos);
}

/**
  * @brief  Set the polarity of the destination handshake signal.
  * @note   DMA_CFGx asks for @ref LL_DMA_HANDSHAKE_POLARITY_HIGH.
  * @rmtoll CFG          DST_HS_POL    LL_DMA_SetDestinationHandshakePolarity
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Polarity This parameter can be one of @ref DMA_LL_EC_HANDSHAKE_POLARITY
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetDestinationHandshakePolarity(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Polarity)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_DST_HS_POL,
             Polarity << DMA_CFG_DST_HS_POL_Pos);
}

/**
  * @brief  Select the handshake number of the source peripheral.
  * @note   Ignored when the source is memory. The tables at the top of this
  *         file say which peripherals share each number.
  * @rmtoll CFGH         SRC_PER       LL_DMA_SetSourcePeriphRequest
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Request This parameter can be one of @ref DMA_LL_EC_PERIPH_REQUEST
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetSourcePeriphRequest(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Request)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CFGH, DMA_CFGH_SRC_PER,
             Request << DMA_CFGH_SRC_PER_Pos);
}

/**
  * @brief  Get the handshake number of the source peripheral.
  * @rmtoll CFGH         SRC_PER       LL_DMA_GetSourcePeriphRequest
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_PERIPH_REQUEST
  */
__STATIC_INLINE uint32_t LL_DMA_GetSourcePeriphRequest(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFGH, DMA_CFGH_SRC_PER) >> DMA_CFGH_SRC_PER_Pos);
}

/**
  * @brief  Select the handshake number of the destination peripheral.
  * @note   Ignored when the destination is memory.
  * @rmtoll CFGH         DEST_PER      LL_DMA_SetDestinationPeriphRequest
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Request This parameter can be one of @ref DMA_LL_EC_PERIPH_REQUEST
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetDestinationPeriphRequest(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Request)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CFGH, DMA_CFGH_DEST_PER,
             Request << DMA_CFGH_DEST_PER_Pos);
}

/**
  * @brief  Get the handshake number of the destination peripheral.
  * @rmtoll CFGH         DEST_PER      LL_DMA_GetDestinationPeriphRequest
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_PERIPH_REQUEST
  */
__STATIC_INLINE uint32_t LL_DMA_GetDestinationPeriphRequest(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFGH, DMA_CFGH_DEST_PER) >> DMA_CFGH_DEST_PER_Pos);
}

/**
  * @}
  */

/** @defgroup DMA_LL_EF_FIFO FIFO, flow control and suspend
  * @{
  */

/**
  * @brief  Set how full the FIFO must be before a burst starts.
  * @rmtoll CFGH         FIFO_MODE     LL_DMA_SetFIFOMode
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Mode This parameter can be one of @ref DMA_LL_EC_FIFO_MODE
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetFIFOMode(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Mode)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CFGH, DMA_CFGH_FIFO_MODE, Mode);
}

/**
  * @brief  Get the FIFO mode.
  * @rmtoll CFGH         FIFO_MODE     LL_DMA_GetFIFOMode
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_FIFO_MODE
  */
__STATIC_INLINE uint32_t LL_DMA_GetFIFOMode(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFGH, DMA_CFGH_FIFO_MODE));
}

/**
  * @brief  Set whether the source is prefetched.
  * @rmtoll CFGH         FCMODE        LL_DMA_SetFlowControlMode
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Mode This parameter can be one of @ref DMA_LL_EC_FLOW_CONTROL_MODE
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetFlowControlMode(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Mode)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CFGH, DMA_CFGH_FCMODE, Mode);
}

/**
  * @brief  Get whether the source is prefetched.
  * @rmtoll CFGH         FCMODE        LL_DMA_GetFlowControlMode
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval One of @ref DMA_LL_EC_FLOW_CONTROL_MODE
  */
__STATIC_INLINE uint32_t LL_DMA_GetFlowControlMode(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFGH, DMA_CFGH_FCMODE));
}

/**
  * @brief  Set the value driven on the bus protection signals.
  * @rmtoll CFGH         PROTCTL       LL_DMA_SetProtectionControl
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @param  Protection Between 0 and 7, reset value 1
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SetProtectionControl(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Protection)
{
  MODIFY_REG(__LL_DMA_CHANNEL(DMAx, Channel)->CFGH, DMA_CFGH_PROTCTL,
             Protection << DMA_CFGH_PROTCTL_Pos);
}

/**
  * @brief  Get the value driven on the bus protection signals.
  * @rmtoll CFGH         PROTCTL       LL_DMA_GetProtectionControl
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval Between 0 and 7
  */
__STATIC_INLINE uint32_t LL_DMA_GetProtectionControl(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return (READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFGH, DMA_CFGH_PROTCTL) >> DMA_CFGH_PROTCTL_Pos);
}

/**
  * @brief  Suspend the transfer of a channel.
  * @note   The channel stays enabled; drain the FIFO with
  *         @ref LL_DMA_IsFIFOEmpty() before disabling the channel if the data
  *         already fetched matters.
  * @rmtoll CFG          CH_SUSP       LL_DMA_SuspendChannel
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_SuspendChannel(DMA_TypeDef *DMAx, uint32_t Channel)
{
  SET_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_CH_SUSP);
}

/**
  * @brief  Resume a suspended channel.
  * @rmtoll CFG          CH_SUSP       LL_DMA_ResumeChannel
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_ResumeChannel(DMA_TypeDef *DMAx, uint32_t Channel)
{
  CLEAR_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_CH_SUSP);
}

/**
  * @brief  Check whether a channel is suspended.
  * @rmtoll CFG          CH_SUSP       LL_DMA_IsSuspendedChannel
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsSuspendedChannel(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_CH_SUSP) == DMA_CFG_CH_SUSP) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the FIFO of a channel is empty.
  * @rmtoll CFG          FIFO_EMPTY    LL_DMA_IsFIFOEmpty
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsFIFOEmpty(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CFG, DMA_CFG_FIFO_EMPTY) == DMA_CFG_FIFO_EMPTY) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup DMA_LL_EF_SoftwareRequest Software handshake
  * @{
  */

/**
  * @brief  Raise the burst request of the source side by software.
  * @note   Only has an effect with @ref LL_DMA_SRC_HANDSHAKE_SOFTWARE.
  * @rmtoll REQSRCREG    SRC_REQ       LL_DMA_RequestSourceTransfer\n
  *         REQSRCREG    SRC_REQ_WE    LL_DMA_RequestSourceTransfer
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_RequestSourceTransfer(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->REQSRCREG, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @brief  Raise the burst request of the destination side by software.
  * @rmtoll REQDSTREG    DST_REQ       LL_DMA_RequestDestinationTransfer\n
  *         REQDSTREG    DST_REQ_WE    LL_DMA_RequestDestinationTransfer
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_RequestDestinationTransfer(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->REQDSTREG, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @brief  Raise the single-item request of the source side by software.
  * @rmtoll SGLREQSRCREG SRC_SGLREQ    LL_DMA_RequestSourceSingleTransfer\n
  *         SGLREQSRCREG SRC_SGLREQ_WE LL_DMA_RequestSourceSingleTransfer
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_RequestSourceSingleTransfer(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->SGLREQSRCREG, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @brief  Raise the single-item request of the destination side by software.
  * @rmtoll SGLREQDSTREG DST_SGLREQ    LL_DMA_RequestDestinationSingleTransfer\n
  *         SGLREQDSTREG DST_SGLREQ_WE LL_DMA_RequestDestinationSingleTransfer
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_RequestDestinationSingleTransfer(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->SGLREQDSTREG, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @brief  Mark the current source request as the last one of the block.
  * @rmtoll LSTSRCREG    LSTSRC        LL_DMA_RequestSourceLastTransfer\n
  *         LSTSRCREG    LSTSRC_WE     LL_DMA_RequestSourceLastTransfer
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_RequestSourceLastTransfer(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->LSTSRCREG, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @brief  Mark the current destination request as the last one of the block.
  * @rmtoll LSTDSTREG    LSTDST        LL_DMA_RequestDestinationLastTransfer\n
  *         LSTDSTREG    LSTDST_WE     LL_DMA_RequestDestinationLastTransfer
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_RequestDestinationLastTransfer(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->LSTDSTREG, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @}
  */

/** @defgroup DMA_LL_EF_IT_Management Interrupt management
  * @{
  */

/**
  * @brief  Allow this channel to raise interrupts at all.
  * @note   INT_EN is the master gate of the five interrupt sources; the five
  *         MASKxxx registers pick which of them reach the NVIC.
  * @rmtoll CTL          INT_EN        LL_DMA_EnableIT
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_EnableIT(DMA_TypeDef *DMAx, uint32_t Channel)
{
  SET_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_INT_EN);
}

/**
  * @brief  Stop this channel from raising any interrupt.
  * @rmtoll CTL          INT_EN        LL_DMA_DisableIT
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_DisableIT(DMA_TypeDef *DMAx, uint32_t Channel)
{
  CLEAR_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_INT_EN);
}

/**
  * @brief  Check the master interrupt gate of this channel.
  * @rmtoll CTL          INT_EN        LL_DMA_IsEnabledIT
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsEnabledIT(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(__LL_DMA_CHANNEL(DMAx, Channel)->CTL, DMA_CTL_INT_EN) == DMA_CTL_INT_EN) ? 1UL : 0UL);
}

/**
  * @brief  Let the end-of-transfer interrupt of this channel through.
  * @note   In circular mode the transfer never ends and TFR never fires
  *         (confirmed on silicon); use @ref LL_DMA_EnableIT_BLOCK() there.
  * @rmtoll MASKTFR      MASKTFR       LL_DMA_EnableIT_TFR\n
  *         MASKTFR      MASKTFR_WE    LL_DMA_EnableIT_TFR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_EnableIT_TFR(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->MASKTFR, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @brief  Mask the end-of-transfer interrupt of this channel.
  * @rmtoll MASKTFR      MASKTFR       LL_DMA_DisableIT_TFR\n
  *         MASKTFR      MASKTFR_WE    LL_DMA_DisableIT_TFR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_DisableIT_TFR(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->MASKTFR, __LL_DMA_WE_CLEAR(1UL << Channel));
}

/**
  * @brief  Check the end-of-transfer interrupt mask of this channel.
  * @rmtoll MASKTFR      MASKTFR       LL_DMA_IsEnabledIT_TFR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsEnabledIT_TFR(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->MASKTFR, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Let the end-of-block interrupt of this channel through.
  * @rmtoll MASKBLOCK    MASKBLOCK     LL_DMA_EnableIT_BLOCK\n
  *         MASKBLOCK    MASKBLOCK_WE  LL_DMA_EnableIT_BLOCK
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_EnableIT_BLOCK(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->MASKBLOCK, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @brief  Mask the end-of-block interrupt of this channel.
  * @rmtoll MASKBLOCK    MASKBLOCK     LL_DMA_DisableIT_BLOCK\n
  *         MASKBLOCK    MASKBLOCK_WE  LL_DMA_DisableIT_BLOCK
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_DisableIT_BLOCK(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->MASKBLOCK, __LL_DMA_WE_CLEAR(1UL << Channel));
}

/**
  * @brief  Check the end-of-block interrupt mask of this channel.
  * @rmtoll MASKBLOCK    MASKBLOCK     LL_DMA_IsEnabledIT_BLOCK
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsEnabledIT_BLOCK(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->MASKBLOCK, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Let the source-transaction interrupt of this channel through.
  * @rmtoll MASKSRCTRAN  MASKSRCTRAN   LL_DMA_EnableIT_SRCTRAN\n
  *         MASKSRCTRAN  MASKSRCTRAN_WE LL_DMA_EnableIT_SRCTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_EnableIT_SRCTRAN(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->MASKSRCTRAN, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @brief  Mask the source-transaction interrupt of this channel.
  * @rmtoll MASKSRCTRAN  MASKSRCTRAN   LL_DMA_DisableIT_SRCTRAN\n
  *         MASKSRCTRAN  MASKSRCTRAN_WE LL_DMA_DisableIT_SRCTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_DisableIT_SRCTRAN(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->MASKSRCTRAN, __LL_DMA_WE_CLEAR(1UL << Channel));
}

/**
  * @brief  Check the source-transaction interrupt mask of this channel.
  * @rmtoll MASKSRCTRAN  MASKSRCTRAN   LL_DMA_IsEnabledIT_SRCTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsEnabledIT_SRCTRAN(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->MASKSRCTRAN, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Let the destination-transaction interrupt of this channel through.
  * @rmtoll MASKDSTTRAN  MASKDSTTRAN   LL_DMA_EnableIT_DSTTRAN\n
  *         MASKDSTTRAN  MASKDSTTRAN_WE LL_DMA_EnableIT_DSTTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_EnableIT_DSTTRAN(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->MASKDSTTRAN, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @brief  Mask the destination-transaction interrupt of this channel.
  * @rmtoll MASKDSTTRAN  MASKDSTTRAN   LL_DMA_DisableIT_DSTTRAN\n
  *         MASKDSTTRAN  MASKDSTTRAN_WE LL_DMA_DisableIT_DSTTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_DisableIT_DSTTRAN(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->MASKDSTTRAN, __LL_DMA_WE_CLEAR(1UL << Channel));
}

/**
  * @brief  Check the destination-transaction interrupt mask of this channel.
  * @rmtoll MASKDSTTRAN  MASKDSTTRAN   LL_DMA_IsEnabledIT_DSTTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsEnabledIT_DSTTRAN(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->MASKDSTTRAN, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Let the bus-error interrupt of this channel through.
  * @rmtoll MASKERR      MASKERR       LL_DMA_EnableIT_ERR\n
  *         MASKERR      MASKERR_WE    LL_DMA_EnableIT_ERR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_EnableIT_ERR(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->MASKERR, __LL_DMA_WE_SET(1UL << Channel));
}

/**
  * @brief  Mask the bus-error interrupt of this channel.
  * @rmtoll MASKERR      MASKERR       LL_DMA_DisableIT_ERR\n
  *         MASKERR      MASKERR_WE    LL_DMA_DisableIT_ERR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_DisableIT_ERR(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->MASKERR, __LL_DMA_WE_CLEAR(1UL << Channel));
}

/**
  * @brief  Check the bus-error interrupt mask of this channel.
  * @rmtoll MASKERR      MASKERR       LL_DMA_IsEnabledIT_ERR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsEnabledIT_ERR(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->MASKERR, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup DMA_LL_EF_FLAG_Management Flag management
  * @{
  */

/**
  * @brief  Check the masked end-of-transfer flag of one channel.
  * @note   A masked interrupt never sets the STATUSxxx bit, so this is the
  *         flag to test in an interrupt handler.
  * @rmtoll STATUSTFR    STATUSTFR     LL_DMA_IsActiveFlag_TFR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveFlag_TFR(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->STATUSTFR, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked end-of-block flag of one channel.
  * @rmtoll STATUSBLOCK  STATUSBLOCK   LL_DMA_IsActiveFlag_BLOCK
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveFlag_BLOCK(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->STATUSBLOCK, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked source-transaction flag of one channel.
  * @rmtoll STATUSSRCTRAN STATUSSRCTRAN LL_DMA_IsActiveFlag_SRCTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveFlag_SRCTRAN(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->STATUSSRCTRAN, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked destination-transaction flag of one channel.
  * @rmtoll STATUSDSTTRAN STATUSDSTTRAN LL_DMA_IsActiveFlag_DSTTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveFlag_DSTTRAN(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->STATUSDSTTRAN, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked bus-error flag of one channel.
  * @note   A bus error cancels the transfer and disables the channel.
  * @rmtoll STATUSERR    STATUSERR     LL_DMA_IsActiveFlag_ERR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveFlag_ERR(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->STATUSERR, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Read the masked end-of-transfer flags of every channel at once.
  * @rmtoll STATUSTFR    STATUSTFR     LL_DMA_ReadFlag_TFR
  * @param  DMAx DMA instance
  * @retval Bit x is channel x
  */
__STATIC_INLINE uint32_t LL_DMA_ReadFlag_TFR(const DMA_TypeDef *DMAx)
{
  return (READ_BIT(DMAx->STATUSTFR, DMA_STATUSTFR_STATUSTFR));
}

/**
  * @brief  Read the masked end-of-block flags of every channel at once.
  * @rmtoll STATUSBLOCK  STATUSBLOCK   LL_DMA_ReadFlag_BLOCK
  * @param  DMAx DMA instance
  * @retval Bit x is channel x
  */
__STATIC_INLINE uint32_t LL_DMA_ReadFlag_BLOCK(const DMA_TypeDef *DMAx)
{
  return (READ_BIT(DMAx->STATUSBLOCK, DMA_STATUSBLOCK_STATUSBLOCK));
}

/**
  * @brief  Read the masked bus-error flags of every channel at once.
  * @rmtoll STATUSERR    STATUSERR     LL_DMA_ReadFlag_ERR
  * @param  DMAx DMA instance
  * @retval Bit x is channel x
  */
__STATIC_INLINE uint32_t LL_DMA_ReadFlag_ERR(const DMA_TypeDef *DMAx)
{
  return (READ_BIT(DMAx->STATUSERR, DMA_STATUSERR_STATUSERR));
}

/**
  * @brief  Check the raw end-of-transfer flag of one channel.
  * @note   The raw flags are set whether or not the interrupt is masked.
  * @rmtoll RAWTFR       RAWTFR        LL_DMA_IsActiveRawFlag_TFR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveRawFlag_TFR(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->RAWTFR, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw end-of-block flag of one channel.
  * @rmtoll RAWBLOCK     RAWBLOCK      LL_DMA_IsActiveRawFlag_BLOCK
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveRawFlag_BLOCK(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->RAWBLOCK, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw source-transaction flag of one channel.
  * @rmtoll RAWSRCTRAN   RAWSRCTRAN    LL_DMA_IsActiveRawFlag_SRCTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveRawFlag_SRCTRAN(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->RAWSRCTRAN, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw destination-transaction flag of one channel.
  * @rmtoll RAWDSTTRAN   RAWDSTTRAN    LL_DMA_IsActiveRawFlag_DSTTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveRawFlag_DSTTRAN(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->RAWDSTTRAN, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw bus-error flag of one channel.
  * @rmtoll RAWERR       RAWERR        LL_DMA_IsActiveRawFlag_ERR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveRawFlag_ERR(const DMA_TypeDef *DMAx, uint32_t Channel)
{
  return ((READ_BIT(DMAx->RAWERR, 1UL << Channel) == (1UL << Channel)) ? 1UL : 0UL);
}

/**
  * @brief  Check whether any channel has a pending end-of-transfer interrupt.
  * @rmtoll STATUSINT    TFR           LL_DMA_IsActiveGlobalFlag_TFR
  * @param  DMAx DMA instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveGlobalFlag_TFR(const DMA_TypeDef *DMAx)
{
  return ((READ_BIT(DMAx->STATUSINT, DMA_STATUSINT_TFR) == DMA_STATUSINT_TFR) ? 1UL : 0UL);
}

/**
  * @brief  Check whether any channel has a pending end-of-block interrupt.
  * @rmtoll STATUSINT    BLOCK         LL_DMA_IsActiveGlobalFlag_BLOCK
  * @param  DMAx DMA instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveGlobalFlag_BLOCK(const DMA_TypeDef *DMAx)
{
  return ((READ_BIT(DMAx->STATUSINT, DMA_STATUSINT_BLOCK) == DMA_STATUSINT_BLOCK) ? 1UL : 0UL);
}

/**
  * @brief  Check whether any channel has a pending source-transaction interrupt.
  * @rmtoll STATUSINT    SRCTRAN       LL_DMA_IsActiveGlobalFlag_SRCTRAN
  * @param  DMAx DMA instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveGlobalFlag_SRCTRAN(const DMA_TypeDef *DMAx)
{
  return ((READ_BIT(DMAx->STATUSINT, DMA_STATUSINT_SRCTRAN) == DMA_STATUSINT_SRCTRAN) ? 1UL : 0UL);
}

/**
  * @brief  Check whether any channel has a pending destination-transaction interrupt.
  * @rmtoll STATUSINT    DSTTRAN       LL_DMA_IsActiveGlobalFlag_DSTTRAN
  * @param  DMAx DMA instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveGlobalFlag_DSTTRAN(const DMA_TypeDef *DMAx)
{
  return ((READ_BIT(DMAx->STATUSINT, DMA_STATUSINT_DSTTRAN) == DMA_STATUSINT_DSTTRAN) ? 1UL : 0UL);
}

/**
  * @brief  Check whether any channel has a pending bus-error interrupt.
  * @rmtoll STATUSINT    ERR           LL_DMA_IsActiveGlobalFlag_ERR
  * @param  DMAx DMA instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_DMA_IsActiveGlobalFlag_ERR(const DMA_TypeDef *DMAx)
{
  return ((READ_BIT(DMAx->STATUSINT, DMA_STATUSINT_ERR) == DMA_STATUSINT_ERR) ? 1UL : 0UL);
}

/**
  * @brief  Clear the end-of-transfer flag of one channel.
  * @note   The CLEARxxx registers are write-only, so this is a plain write of
  *         the channel bit and it leaves the other channels alone.
  * @rmtoll CLEARTFR     CLEARTFR      LL_DMA_ClearFlag_TFR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL, or a mask of several
  * @retval None
  */
__STATIC_INLINE void LL_DMA_ClearFlag_TFR(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->CLEARTFR, 1UL << Channel);
}

/**
  * @brief  Clear the end-of-block flag of one channel.
  * @rmtoll CLEARBLOCK   CLEARBLOCK    LL_DMA_ClearFlag_BLOCK
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_ClearFlag_BLOCK(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->CLEARBLOCK, 1UL << Channel);
}

/**
  * @brief  Clear the source-transaction flag of one channel.
  * @rmtoll CLEARSRCTRAN CLEARSRCTRAN  LL_DMA_ClearFlag_SRCTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_ClearFlag_SRCTRAN(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->CLEARSRCTRAN, 1UL << Channel);
}

/**
  * @brief  Clear the destination-transaction flag of one channel.
  * @rmtoll CLEARDSTTRAN CLEARDSTTRAN  LL_DMA_ClearFlag_DSTTRAN
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_ClearFlag_DSTTRAN(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->CLEARDSTTRAN, 1UL << Channel);
}

/**
  * @brief  Clear the bus-error flag of one channel.
  * @rmtoll CLEARERR     CLEARERR      LL_DMA_ClearFlag_ERR
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_ClearFlag_ERR(DMA_TypeDef *DMAx, uint32_t Channel)
{
  WRITE_REG(DMAx->CLEARERR, 1UL << Channel);
}

/**
  * @brief  Clear all five flags of one channel.
  * @rmtoll CLEARTFR     CLEARTFR      LL_DMA_ClearFlag_ALL\n
  *         CLEARBLOCK   CLEARBLOCK    LL_DMA_ClearFlag_ALL\n
  *         CLEARSRCTRAN CLEARSRCTRAN  LL_DMA_ClearFlag_ALL\n
  *         CLEARDSTTRAN CLEARDSTTRAN  LL_DMA_ClearFlag_ALL\n
  *         CLEARERR     CLEARERR      LL_DMA_ClearFlag_ALL
  * @param  DMAx DMA instance
  * @param  Channel This parameter can be one of @ref DMA_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_DMA_ClearFlag_ALL(DMA_TypeDef *DMAx, uint32_t Channel)
{
  uint32_t mask = 1UL << Channel;
  WRITE_REG(DMAx->CLEARTFR, mask);
  WRITE_REG(DMAx->CLEARBLOCK, mask);
  WRITE_REG(DMAx->CLEARSRCTRAN, mask);
  WRITE_REG(DMAx->CLEARDSTTRAN, mask);
  WRITE_REG(DMAx->CLEARERR, mask);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup DMA_LL_EF_Init Initialization and de-initialization functions
  * @{
  */
ErrorStatus LL_DMA_Init(DMA_TypeDef *DMAx, uint32_t Channel, const LL_DMA_InitTypeDef *DMA_InitStruct);
ErrorStatus LL_DMA_DeInit(DMA_TypeDef *DMAx, uint32_t Channel);
ErrorStatus LL_DMA_DisableChannelAndWait(DMA_TypeDef *DMAx, uint32_t Channel, uint32_t Timeout);
void        LL_DMA_StructInit(LL_DMA_InitTypeDef *DMA_InitStruct);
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

#endif /* defined (DMA1) || defined (DMA2) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_DMA_H */
