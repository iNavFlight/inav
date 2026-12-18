/**
  ******************************************************************************
  * @file    um324xf_ll_can.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of CAN LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL CAN driver drives the two CAN 2.0A / 2.0B bus controllers of the
    UM324xF (CAN1 at 0x40E00000, CAN2 at 0x40E01000, both on APB3):
      (+) Reset mode / normal mode / listen-only mode, and the acceptance
          filter mode (single or dual)
      (+) Bit timing: prescaler, synchronisation jump width, the two time
          segments and the one-or-three-samples selection
      (+) One transmit buffer written through the auto-incrementing CAN_TXBUF
          window, and a 64-byte receive FIFO read through CAN_RXBUF
      (+) Transmit request, single-shot transmit request and abort
      (+) Acceptance filter code (CAN_ACR) and mask (CAN_AMR), with the four
          bit layouts the hardware uses
      (+) Seven status bits, seven interrupt flags and seven interrupt enables
      (+) Error-code capture, receive / transmit error counters, arbitration
          lost capture, error-warning / error-passive / bus-off states
      (+) Init / DeInit / StructInit, the reset-mode handshake, bus-off
          recovery and the bit-rate solver (USE_FULL_LL_DRIVER)

    [..]
    Which CAN core this is. The register set - MR, CMR, SR, ISR, IMR, BTR0,
    BTR1, ACR, AMR, ECC, RXERR, TXERR, ALC - the bit-timing formulas, the
    single / dual acceptance filter and the frame layout in the message buffer
    are all the classic stand-alone CAN controller register model, that of
    the SJA1000 in its PeliCAN mode (inferred from the register set, the
    frame layout and the 64-byte receive FIFO; the manual does not name the
    IP). Here the byte registers are packed four to a 32-bit word and the
    message buffer is reached through two auto-incrementing windows; there is
    no self-test mode, no clock divider register and no error warning limit
    register. There is exactly one transmit buffer plus a receive FIFO;
    there is no array of transmit mailboxes and no mailbox index anywhere in
    the register map. Drivers written for a mailbox-based CAN
    peripheral do not port to this part.

    [..]
    Configuration order:
      (#) LL_APB3_EnableClock(LL_APB3_PERIPH_CANx) and release the reset, then
          put the CANx_TX / CANx_RX pins in their alternate function.
      (#) LL_CAN_EnterResetMode() - BTR0, BTR1, LOM and AFM are only writable
          while RM = 1.
      (#) LL_CAN_Init(), or LL_CAN_ConfigBitTiming() / LL_CAN_SetBitRate()
          plus LL_CAN_SetOperatingMode() / LL_CAN_SetFilterMode().
      (#) LL_CAN_ConfigFilter() - the reset value of CAN_AMR is 0, which means
          "compare every bit", so nothing at all is received until a mask is
          written. LL_CAN_FILTER_MASK_ALL accepts everything.
      (#) LL_CAN_ClearFlag_ALL() and LL_CAN_EnableIT_xxx() for the interrupts
          that are wanted.
      (#) LL_CAN_ExitResetMode() - this is what puts the node on the bus.
      (#) To transmit: LL_CAN_Transmit() with a @ref LL_CAN_MsgTypeDef. It
          checks TBS, rewinds the transmit write pointer (the TI write),
          writes the frame image word by word and sets TR. By hand:
          LL_CAN_ClearFlag_TI(), LL_CAN_WriteTxBuffer() once per 32-bit word
          of the frame, then LL_CAN_RequestTransmit(). Poll
          LL_CAN_IsActiveFlag_TBS() or wait for the TI interrupt before the
          next frame.
      (#) To receive: LL_CAN_Receive() while RI is set. It reads one frame and
          acknowledges it. By hand: wait for RI, read LL_CAN_ReadRxBuffer()
          once per word of the frame, then LL_CAN_ClearFlag_RI() - that write
          is the read acknowledge that decrements CAN_RMC.
          RI, not RBS, says that a whole frame is in the FIFO: the manual
          (25.5.10) has RMC count up when a frame has been received, RBS set
          after the first 32-bit word has been written into the FIFO and RI
          set after the last one. Its receive procedure (25.6.2) waits for
          RBS; this driver waits for RI.

    [..]
    UM324xF specifics - read these before using the driver:
      (+) CAN_CONFIG0 is four different 8-bit registers packed into one word:
          MR in [7:0] is read/write, CMR in [15:8] is
          write-only, SR in [23:16] is read-only and ISR in [31:24] is
          write-1-to-clear. A read-modify-write of the whole word therefore
          clears every pending interrupt flag that happens to be set, and a
          plain write of a command or a flag clears RM, LOM and AFM. Never use
          SET_BIT / CLEAR_BIT / MODIFY_REG on CAN_CONFIG0. Every function in
          this driver reads the word, keeps only RM / LOM / AFM, and writes
          that back together with the one bit it wants; the caller never has
          to think about it.
      (+) The vendor HAL does both of the things above: its
          __HAL_CAN_RESET_ENABLE()/__HAL_CAN_SINGLE_FILTER() use |= on
          CAN_CONFIG0 (losing pending flags) and its __HAL_CAN_CLEAR_ITFLAG()
          assigns the bare flag to CAN_CONFIG0, which silently drops the node
          out of listen-only mode and back to dual-filter mode on the first
          interrupt acknowledge.
      (+) CAN_CONFIG1 is safe to read-modify-write: IMR in [7:0] and BTR0 /
          BTR1 in [31:16] are read/write and CAN_RMC in [12:8] is read-only.
      (+) Reset values are not zero. MR resets to 0x04, so RM = 1: the
          controller comes out of chip reset in reset mode and stays off the
          bus until RM is cleared. SR resets to 0x20 (TBS = 1), so CAN_CONFIG0
          reads 0x00200004 at reset.
      (+) There is no separate "mode acknowledge" bit. RM is read/write and
          reads back what the core actually is, so reading RM is the
          acknowledge; LL_CAN_EnterResetMode() / LL_CAN_ExitResetMode() do
          that wait for you. Bus-off recovery has its own acknowledge: the
          hardware sets RM itself, and after the CPU clears RM the BS bit only
          drops once 128 occurrences of 11 recessive bits have been counted
          and LL_CAN_RecoverBusOff() waits for that.
      (+) Bit timing, with f_PCLK3 the APB3
          clock this peripheral runs from:
            t_q       = 2 x Prescaler / f_PCLK3, Prescaler = BRP + 1, 1..64
            t_SYNCSEG = 1 x t_q      (fixed)
            t_TSEG1   = (TSEG1 + 1) x t_q, TSEG1 = 0..15  ->  1..16 t_q
            t_TSEG2   = (TSEG2 + 1) x t_q, TSEG2 = 0..7   ->  1..8  t_q
            t_SJW     = (SJW + 1) x t_q,   SJW   = 0..3   ->  1..4  t_q
            N         = 1 + (TSEG1 + 1) + (TSEG2 + 1) = 3 + TSEG1 + TSEG2
            bit rate  = f_PCLK3 / (2 x Prescaler x N)
          The factor 2 in t_q is this core's own and is easy to lose: the same
          BRP on a part without it gives half the bit time. The sample point
          sits at the end of TSEG1:
            sample point = (1 + TSEG1 + 1) / N = (TSEG1 + 2) / N
          N ranges over 3..25, so with a 72 MHz APB3 clock the reachable
          bit rates run from 72e6 / (2 x 64 x 25) = 22.5 kbit/s upwards.
      (+) Worked bit timings for f_PCLK3 = 72 MHz, which is what the reset
          APB3 prescaler (HCLK / 4) gives on a 288 MHz HCLK. These are exactly
          what LL_CAN_SetBitRate() picks; "reg" columns are the raw register
          fields, Prescaler = BRP + 1:
            bit rate   BRP  TSEG1  TSEG2  SJW   N     sample point
            1000 kbit/s  1    14      1    1    18       88.9 %
             800 kbit/s  2    11      1    1    15       86.6 %
             500 kbit/s  3    14      1    1    18       88.9 %
             250 kbit/s  8    12      1    1    16       87.5 %
             125 kbit/s 17    12      1    1    16       87.5 %
             100 kbit/s 23    11      1    1    15       86.6 %
              50 kbit/s 44    12      1    1    16       87.5 %
              25 kbit/s 59    15      6    3    24       70.8 %
          25 kbit/s has exactly one exact solution at 72 MHz, N = 24 with
          BRP = 59, and TSEG1 tops out at 16 time quanta, so TSEG2 has to
          absorb the remaining 7 - that is what forces its poor sample point,
          not the solver. 20 kbit/s cannot be met from 72 MHz at all.
      (+) LL_CAN_SetPrescaler() takes the prescaler 1..64 and writes 1 less
          into BRP, so that the value you pass is the one the formula above
          uses. The vendor HAL documents its Prescaler field as 1..1024; BRP
          is six bits wide, so anything above 64 silently wraps.
      (+) Acceptance filter. CAN_ACR holds the bits a message must match and
          CAN_AMR says which of them to ignore - a mask bit set to 1 means
          "do not compare", which is the opposite of the
          convention on several other parts. Both are one 32-bit word made of
          four bytes ACR0..ACR3 / AMR0..AMR3, ACR0 in bits [7:0] up to ACR3 in
          bits [31:24]. The identifier is left-aligned, MSB first, in exactly
          the order it appears on the bus. The four layouts are:
            single filter, standard frame (AFM = 1, 11-bit ID)
              ACR0 [7:0]   = ID.10 .. ID.3
              ACR1 [7:5]   = ID.2 .. ID.0
              ACR1 [4]     = RTR
              ACR1 [3:0]   = not compared
              ACR2 [7:0]   = first data byte
              ACR3 [7:0]   = second data byte
            single filter, extended frame (AFM = 1, 29-bit ID)
              ACR0 [7:0]   = ID.28 .. ID.21
              ACR1 [7:0]   = ID.20 .. ID.13
              ACR2 [7:0]   = ID.12 .. ID.5
              ACR3 [7:3]   = ID.4 .. ID.0
              ACR3 [2]     = RTR
              ACR3 [1:0]   = not compared
            dual filter, standard frame (AFM = 0, two 11-bit filters)
              filter 1: ACR0 [7:0] = ID.10 .. ID.3
                        ACR1 [7:5] = ID.2 .. ID.0
                        ACR1 [4]   = RTR
                        ACR1 [3:0] = first data byte, high nibble
                        ACR3 [3:0] = first data byte, low nibble
              filter 2: ACR2 [7:0] = ID.10 .. ID.3
                        ACR3 [7:5] = ID.2 .. ID.0
                        ACR3 [4]   = RTR
            dual filter, extended frame (AFM = 0, two 29-bit filters)
              filter 1: ACR0 [7:0] = ID.28 .. ID.21
                        ACR1 [7:0] = ID.20 .. ID.13
              filter 2: ACR2 [7:0] = ID.28 .. ID.21
                        ACR3 [7:0] = ID.20 .. ID.13
              only the top 16 bits of the identifier are compared at all, and
              a message passes if either filter matches.
          Use @ref __LL_CAN_FILTER_SINGLE_STD, @ref __LL_CAN_FILTER_SINGLE_EXT,
          @ref __LL_CAN_FILTER_DUAL_STD and @ref __LL_CAN_FILTER_DUAL_EXT to
          build both the code and the mask word; the two registers share the
          layout, so the same macro builds either one.
      (+) Message buffer. CAN_TXBUF and CAN_RXBUF are not memory: they are
          32-bit windows onto an internal pointer that steps forward on every
          access. Reading CAN_RXBUF pops four
          bytes of the receive FIFO and cannot be undone; writing CAN_TXBUF
          appends four bytes to the transmit buffer. The transmit write
          pointer is rewound to offset 0 by writing 1 to the TI flag, so
          LL_CAN_ClearFlag_TI() must come before the first word of every new
          frame. The receive read pointer is rewound by LL_CAN_ClearRxFIFO(),
          which discards the whole FIFO.
      (+) Frame layout inside those windows, little-endian byte packing (byte 0
          of the frame in bits [7:0] of the first word), as the manual gives it:
            byte 0     bit 7 FF (1 = extended), bit 6 RTR, bits [3:0] DLC
            standard   byte 1 = ID.10..ID.3
                       byte 2 = ID.2..ID.0 in [7:5], RTR in [4]
                       byte 3.. = data
            extended   byte 1 = ID.28..ID.21
                       byte 2 = ID.20..ID.13
                       byte 3 = ID.12..ID.5
                       byte 4 = ID.4..ID.0 in [7:3], RTR in [2]
                       byte 5.. = data
          so a frame occupies ceil((3 or 5 + payload) / 4) words, and a remote
          frame carries no payload however large its DLC is (as on the
          SJA1000; the manual does not say, the vendor HAL assumes the
          opposite on receive, the CAN examples check it). The RTR bit
          appears twice in a standard frame and twice in an extended frame;
          both copies must be written. @ref __LL_CAN_TX_WORD0_STD,
          @ref __LL_CAN_TX_WORD0_EXT, @ref __LL_CAN_TX_WORD1_EXT and
          @ref __LL_CAN_DATA_WORD build the words, @ref __LL_CAN_RX_IDE and
          friends take them apart.
      (+) CAN_RMC counts frames, not bytes, and only decrements when the CPU
          writes 1 to RI. Forgetting that acknowledge
          leaves RMC stuck and eventually overflows the FIFO.
      (+) The receive FIFO is 64 bytes and the transmit buffer 16 bytes,
          so RMC saturates well before its 5-bit range: at
          most 64 / (3 + DLC) standard frames fit, with DLC counted as at
          least 1.
      (+) CAN_ECC is frozen: the core does not update it until the previous
          bus error has been acknowledged by clearing BEI.
          Read the error code before clearing the flag, not after.
      (+) CAN_ALC re-arms its capture when it is read, so
          LL_CAN_GetArbitrationLostPosition() has a side effect even though it
          only reads.
      (+) Going bus-off is not just a flag: the hardware puts the core back
          into reset mode, forces TXERR to 127 and clears RXERR.
          Counting TXERR down from 127 is how
          a caller watches the recovery progress.
      (+) EWI fires on every change of ES or BS, which means it fires twice
          per bus-off event - once going in, once coming out.
      (+) The ISR flags are set whether or not their IMR bits are set: IMR
          only decides which flags raise the interrupt. The manual does not
          say so; confirmed on the board (2026-09-30, CAN_Poll polls RI and
          TI with IMR at 0). This differs from the SJA1000, whose interrupt
          register bits are only set while enabled.
      (+) RI is a level, not an event: the manual sets it while the receive
          FIFO holds at least one frame, so after the read acknowledge it is
          expected to stay set as long as CAN_RMC is not 0, as the SJA1000's
          RI does. A receive loop "while RI: read one frame, acknowledge"
          drains the FIFO.
      (+) Listen-only mode is the only alternative to normal mode. The node
          receives but never sends an acknowledge and its error counters stop
          in that mode. There is no loopback and no self-test
          mode in this core: MR carries only RXF_CLR, RM, LOM and AFM, so a
          self-reception test needs a second node on the bus. Nothing in this
          driver pretends otherwise.
      (+) Only 32-bit accesses are defined for these registers; the device
          header declares every one of them as a single uint32_t word.

  @endverbatim
  ******************************************************************************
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
#ifndef UM324XF_LL_CAN_H
#define UM324XF_LL_CAN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (CAN1) || defined (CAN2)

/** @defgroup CAN_LL CAN
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @defgroup CAN_LL_Private_Constants CAN Private Constants
  * @{
  */

/**
  * @brief  The read/write bits of the mode register inside CAN_CONFIG0.
  * @note   These three are the only bits of CAN_CONFIG0 that hold a value
  *         across a write. RXF_CLR is write-only and self-clearing, CMR is
  *         write-only, SR is read-only and ISR is write-1-to-clear, so a
  *         safe write to CAN_CONFIG0 is "these three bits, as they are, plus
  *         the one bit we want to act on".
  */
#define CAN_CONFIG0_MODE_Msk               (CAN_CONFIG0_RM | CAN_CONFIG0_LOM | CAN_CONFIG0_AFM)

/**
  * @brief  The bit-timing fields of CAN_CONFIG1 (BTR0 and BTR1 together).
  */
#define CAN_CONFIG1_BTR_Msk                (CAN_CONFIG1_BRP | CAN_CONFIG1_SJW | \
                                            CAN_CONFIG1_TSEG1 | CAN_CONFIG1_TSEG2 | \
                                            CAN_CONFIG1_SAM)

/**
  * @brief  Read-only status byte of CAN_CONFIG0 (CAN_SR).
  */
#define CAN_CONFIG0_SR_Msk                 (CAN_CONFIG0_RBS | CAN_CONFIG0_DSO | CAN_CONFIG0_TBS | \
                                            CAN_CONFIG0_RS | CAN_CONFIG0_TS | CAN_CONFIG0_ES | \
                                            CAN_CONFIG0_BS)

/**
  * @brief  Write-1-to-clear interrupt byte of CAN_CONFIG0 (CAN_ISR).
  */
#define CAN_CONFIG0_ISR_Msk                (CAN_CONFIG0_DOI | CAN_CONFIG0_BEI | CAN_CONFIG0_TI | \
                                            CAN_CONFIG0_RI | CAN_CONFIG0_EPI | CAN_CONFIG0_EWI | \
                                            CAN_CONFIG0_ALI)

/**
  * @brief  Interrupt mask byte of CAN_CONFIG1 (CAN_IMR).
  */
#define CAN_CONFIG1_IMR_Msk                (CAN_CONFIG1_DOIM | CAN_CONFIG1_BEIM | CAN_CONFIG1_TIM | \
                                            CAN_CONFIG1_RIM | CAN_CONFIG1_EPIM | CAN_CONFIG1_EWIM | \
                                            CAN_CONFIG1_ALIM)

/**
  * @brief  Error-code capture byte of CAN_ERRCR (CAN_ECC).
  */
#define CAN_ERRCR_ECC_Msk                  (CAN_ERRCR_BER | CAN_ERRCR_STFER | CAN_ERRCR_CRCER | \
                                            CAN_ERRCR_FRMER | CAN_ERRCR_ACKER | CAN_ERRCR_EDIR | \
                                            CAN_ERRCR_TXWRN | CAN_ERRCR_RXWRN)

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup CAN_LL_Private_Macros CAN Private Macros
  * @{
  */

/**
  * @brief  Current value of the three persistent mode bits of CAN_CONFIG0.
  * @note   Every write to CAN_CONFIG0 in this driver starts from this, so
  *         that the write neither clears RM / LOM / AFM nor acknowledges an
  *         interrupt flag that the caller has not looked at yet.
  */
#define __LL_CAN_MODE_BITS(__CANx__)       (READ_REG((__CANx__)->CONFIG0) & CAN_CONFIG0_MODE_Msk)

/**
  * @}
  */

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup CAN_LL_ES_INIT CAN Exported Init structure
  * @{
  */

/**
  * @brief  LL CAN init structure definition
  */
typedef struct
{
  uint32_t Prescaler;             /*!< Baud rate prescaler, the value the bit-timing formula uses.
                                       One time quantum lasts 2 x Prescaler periods of PCLK3.
                                       This parameter must be a number between 1 and 64; the register
                                       holds one less.

                                       This field can be modified afterwards using unitary function @ref LL_CAN_SetPrescaler(). */

  uint32_t SyncJumpWidth;         /*!< Longest resynchronisation step, in time quanta.
                                       This parameter can be a value of @ref CAN_LL_EC_SJW.

                                       This field can be modified afterwards using unitary function @ref LL_CAN_SetSyncJumpWidth(). */

  uint32_t TimeSeg1;              /*!< Length of time segment 1, in time quanta. The sample point sits
                                       at the end of it.
                                       This parameter can be a value of @ref CAN_LL_EC_TS1.

                                       This field can be modified afterwards using unitary function @ref LL_CAN_SetTimeSeg1(). */

  uint32_t TimeSeg2;              /*!< Length of time segment 2, in time quanta.
                                       This parameter can be a value of @ref CAN_LL_EC_TS2.

                                       This field can be modified afterwards using unitary function @ref LL_CAN_SetTimeSeg2(). */

  uint32_t SamplingMode;          /*!< Whether the bus level is sampled once or three times per bit.
                                       This parameter can be a value of @ref CAN_LL_EC_SAMPLING.

                                       This field can be modified afterwards using unitary function @ref LL_CAN_SetSamplingMode(). */

  uint32_t Mode;                  /*!< Normal or listen-only operation.
                                       This parameter can be a value of @ref CAN_LL_EC_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_CAN_SetOperatingMode(). */

  uint32_t FilterMode;            /*!< One long acceptance filter or two short ones.
                                       This parameter can be a value of @ref CAN_LL_EC_FILTER_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_CAN_SetFilterMode(). */
} LL_CAN_InitTypeDef;

/**
  * @brief  LL CAN message structure definition: one classic CAN frame as the
  *         application sees it. @ref LL_CAN_Transmit() builds the message
  *         buffer image from it and @ref LL_CAN_Receive() decodes one into it.
  */
typedef struct
{
  uint32_t StdId;                 /*!< Standard identifier, used when IDE = @ref LL_CAN_ID_STD.
                                       This parameter must be a number between 0 and 0x7FF.
                                       @ref LL_CAN_Receive() writes 0 here for an extended frame. */

  uint32_t ExtId;                 /*!< Extended identifier, used when IDE = @ref LL_CAN_ID_EXT.
                                       This parameter must be a number between 0 and 0x1FFFFFFF.
                                       @ref LL_CAN_Receive() writes 0 here for a standard frame. */

  uint32_t IDE;                   /*!< Identifier type.
                                       This parameter can be a value of @ref CAN_LL_EC_IDE. */

  uint32_t RTR;                   /*!< Data or remote frame.
                                       This parameter can be a value of @ref CAN_LL_EC_RTR. */

  uint32_t DLC;                   /*!< Data length code as sent on the bus.
                                       This parameter must be a number between 0 and 15. CAN 2.0 allows
                                       9..15 and treats them as 8 data bytes; a remote frame carries no
                                       data whatever its DLC. */

  uint8_t  Data[8];               /*!< Payload. Only the first min(DLC, 8) bytes are sent, none for a
                                       remote frame; @ref LL_CAN_Receive() writes 0 to the bytes the
                                       frame did not carry. */
} LL_CAN_MsgTypeDef;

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

/** @defgroup CAN_LL_Exported_Constants CAN Exported Constants
  * @{
  */

/** @defgroup CAN_LL_EC_MODE Operating mode
  * @{
  */
#define LL_CAN_MODE_NORMAL                 (0x00000000U)              /*!< Transmit, receive and acknowledge normally */
#define LL_CAN_MODE_LISTENONLY             (CAN_CONFIG0_LOM)          /*!< Receive only, never drive the bus, error counters frozen */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_FILTER_MODE Acceptance filter mode
  * @{
  */
#define LL_CAN_FILTER_MODE_DUAL            (0x00000000U)              /*!< Two short filters, a match on either one accepts */
#define LL_CAN_FILTER_MODE_SINGLE          (CAN_CONFIG0_AFM)          /*!< One 4-byte filter */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_SJW Synchronisation jump width
  * @{
  */
#define LL_CAN_SJW_1TQ                     (0x0UL << CAN_CONFIG1_SJW_Pos)   /*!< 1 time quantum */
#define LL_CAN_SJW_2TQ                     (0x1UL << CAN_CONFIG1_SJW_Pos)   /*!< 2 time quanta */
#define LL_CAN_SJW_3TQ                     (0x2UL << CAN_CONFIG1_SJW_Pos)   /*!< 3 time quanta */
#define LL_CAN_SJW_4TQ                     (0x3UL << CAN_CONFIG1_SJW_Pos)   /*!< 4 time quanta */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_TS1 Time segment 1
  * @{
  */
#define LL_CAN_TS1_1TQ                     (0x0UL << CAN_CONFIG1_TSEG1_Pos)  /*!< 1 time quantum */
#define LL_CAN_TS1_2TQ                     (0x1UL << CAN_CONFIG1_TSEG1_Pos)  /*!< 2 time quanta */
#define LL_CAN_TS1_3TQ                     (0x2UL << CAN_CONFIG1_TSEG1_Pos)  /*!< 3 time quanta */
#define LL_CAN_TS1_4TQ                     (0x3UL << CAN_CONFIG1_TSEG1_Pos)  /*!< 4 time quanta */
#define LL_CAN_TS1_5TQ                     (0x4UL << CAN_CONFIG1_TSEG1_Pos)  /*!< 5 time quanta */
#define LL_CAN_TS1_6TQ                     (0x5UL << CAN_CONFIG1_TSEG1_Pos)  /*!< 6 time quanta */
#define LL_CAN_TS1_7TQ                     (0x6UL << CAN_CONFIG1_TSEG1_Pos)  /*!< 7 time quanta */
#define LL_CAN_TS1_8TQ                     (0x7UL << CAN_CONFIG1_TSEG1_Pos)  /*!< 8 time quanta */
#define LL_CAN_TS1_9TQ                     (0x8UL << CAN_CONFIG1_TSEG1_Pos)  /*!< 9 time quanta */
#define LL_CAN_TS1_10TQ                    (0x9UL << CAN_CONFIG1_TSEG1_Pos)  /*!< 10 time quanta */
#define LL_CAN_TS1_11TQ                    (0xAUL << CAN_CONFIG1_TSEG1_Pos)  /*!< 11 time quanta */
#define LL_CAN_TS1_12TQ                    (0xBUL << CAN_CONFIG1_TSEG1_Pos)  /*!< 12 time quanta */
#define LL_CAN_TS1_13TQ                    (0xCUL << CAN_CONFIG1_TSEG1_Pos)  /*!< 13 time quanta */
#define LL_CAN_TS1_14TQ                    (0xDUL << CAN_CONFIG1_TSEG1_Pos)  /*!< 14 time quanta */
#define LL_CAN_TS1_15TQ                    (0xEUL << CAN_CONFIG1_TSEG1_Pos)  /*!< 15 time quanta */
#define LL_CAN_TS1_16TQ                    (0xFUL << CAN_CONFIG1_TSEG1_Pos)  /*!< 16 time quanta */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_TS2 Time segment 2
  * @{
  */
#define LL_CAN_TS2_1TQ                     (0x0UL << CAN_CONFIG1_TSEG2_Pos)  /*!< 1 time quantum */
#define LL_CAN_TS2_2TQ                     (0x1UL << CAN_CONFIG1_TSEG2_Pos)  /*!< 2 time quanta */
#define LL_CAN_TS2_3TQ                     (0x2UL << CAN_CONFIG1_TSEG2_Pos)  /*!< 3 time quanta */
#define LL_CAN_TS2_4TQ                     (0x3UL << CAN_CONFIG1_TSEG2_Pos)  /*!< 4 time quanta */
#define LL_CAN_TS2_5TQ                     (0x4UL << CAN_CONFIG1_TSEG2_Pos)  /*!< 5 time quanta */
#define LL_CAN_TS2_6TQ                     (0x5UL << CAN_CONFIG1_TSEG2_Pos)  /*!< 6 time quanta */
#define LL_CAN_TS2_7TQ                     (0x6UL << CAN_CONFIG1_TSEG2_Pos)  /*!< 7 time quanta */
#define LL_CAN_TS2_8TQ                     (0x7UL << CAN_CONFIG1_TSEG2_Pos)  /*!< 8 time quanta */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_SAMPLING Bus level sampling
  * @{
  */
#define LL_CAN_SAMPLING_ONCE               (0x00000000U)              /*!< One sample per bit, for high speed buses */
#define LL_CAN_SAMPLING_THRICE             (CAN_CONFIG1_SAM)          /*!< Three samples per bit, majority decision, for low and medium speed buses */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_PRESCALER Prescaler range
  * @{
  */
#define LL_CAN_PRESCALER_MIN               (1U)                       /*!< Smallest prescaler, BRP = 0 */
#define LL_CAN_PRESCALER_MAX               (64U)                      /*!< Largest prescaler, BRP = 63 */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_TQ Bit length range, in time quanta
  * @{
  */
#define LL_CAN_TQ_PER_BIT_MIN              (3U)                       /*!< 1 + 1 + 1, every segment at its shortest */
#define LL_CAN_TQ_PER_BIT_MAX              (25U)                      /*!< 1 + 16 + 8, every segment at its longest */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_IDE Identifier type
  * @{
  */
#define LL_CAN_ID_STD                      (0U)                       /*!< 11-bit identifier, FF = 0 */
#define LL_CAN_ID_EXT                      (1U)                       /*!< 29-bit identifier, FF = 1 */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_RTR Remote transmission request
  * @{
  */
#define LL_CAN_RTR_DATA                    (0U)                       /*!< Data frame, DLC data bytes follow */
#define LL_CAN_RTR_REMOTE                  (1U)                       /*!< Remote frame, no data bytes are carried */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_DLC Data length
  * @{
  */
#define LL_CAN_DLC_MAX                     (8U)                       /*!< Longest payload this controller carries */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_FILTER_MASK Ready-made acceptance filter masks
  * @{
  */
#define LL_CAN_FILTER_MASK_ALL             (0xFFFFFFFFU)              /*!< Every bit is "do not compare": accept every message */
#define LL_CAN_FILTER_MASK_NONE            (0x00000000U)              /*!< Compare every bit against CAN_ACR (the reset value) */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_GET_FLAG Status flags, CAN_SR
  * @{
  */
#define LL_CAN_SR_RBS                      (CAN_CONFIG0_RBS)          /*!< Receive FIFO holds at least one message */
#define LL_CAN_SR_DSO                      (CAN_CONFIG0_DSO)          /*!< Receive FIFO has overrun since the flag was last cleared */
#define LL_CAN_SR_TBS                      (CAN_CONFIG0_TBS)          /*!< Transmit buffer is free for the CPU to write */
#define LL_CAN_SR_RS                       (CAN_CONFIG0_RS)           /*!< A reception is in progress */
#define LL_CAN_SR_TS                       (CAN_CONFIG0_TS)           /*!< A transmission is in progress */
#define LL_CAN_SR_ES                       (CAN_CONFIG0_ES)           /*!< An error counter has reached the warning limit of 96 */
#define LL_CAN_SR_BS                       (CAN_CONFIG0_BS)           /*!< Bus off */
#define LL_CAN_SR_ALL                      (CAN_CONFIG0_SR_Msk)       /*!< Every status bit */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_IT_FLAG Interrupt flags, CAN_ISR
  * @{
  */
#define LL_CAN_FLAG_DOI                    (CAN_CONFIG0_DOI)          /*!< Receive FIFO overrun */
#define LL_CAN_FLAG_BEI                    (CAN_CONFIG0_BEI)          /*!< Bus error while transmitting or receiving */
#define LL_CAN_FLAG_TI                     (CAN_CONFIG0_TI)           /*!< Transmission completed; clearing it rewinds the transmit write pointer */
#define LL_CAN_FLAG_RI                     (CAN_CONFIG0_RI)           /*!< Receive FIFO holds a frame; clearing it is the read acknowledge that decrements CAN_RMC */
#define LL_CAN_FLAG_EPI                    (CAN_CONFIG0_EPI)          /*!< Error-passive level entered or left */
#define LL_CAN_FLAG_EWI                    (CAN_CONFIG0_EWI)          /*!< ES or BS changed */
#define LL_CAN_FLAG_ALI                    (CAN_CONFIG0_ALI)          /*!< Arbitration lost */
#define LL_CAN_FLAG_ALL                    (CAN_CONFIG0_ISR_Msk)      /*!< Every interrupt flag */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_IT Interrupt enables, CAN_IMR
  * @{
  */
#define LL_CAN_IT_DOI                      (CAN_CONFIG1_DOIM)         /*!< Receive FIFO overrun interrupt */
#define LL_CAN_IT_BEI                      (CAN_CONFIG1_BEIM)         /*!< Bus error interrupt */
#define LL_CAN_IT_TI                       (CAN_CONFIG1_TIM)          /*!< Transmit interrupt */
#define LL_CAN_IT_RI                       (CAN_CONFIG1_RIM)          /*!< Receive interrupt */
#define LL_CAN_IT_EPI                      (CAN_CONFIG1_EPIM)         /*!< Error-passive interrupt */
#define LL_CAN_IT_EWI                      (CAN_CONFIG1_EWIM)         /*!< Error-warning interrupt */
#define LL_CAN_IT_ALI                      (CAN_CONFIG1_ALIM)         /*!< Arbitration lost interrupt */
#define LL_CAN_IT_ALL                      (CAN_CONFIG1_IMR_Msk)      /*!< Every interrupt source */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_ERROR Error code capture, CAN_ECC
  * @{
  */
#define LL_CAN_ERROR_BIT                   (CAN_ERRCR_BER)            /*!< Bit error */
#define LL_CAN_ERROR_STUFF                 (CAN_ERRCR_STFER)          /*!< Stuff error */
#define LL_CAN_ERROR_CRC                   (CAN_ERRCR_CRCER)          /*!< CRC error */
#define LL_CAN_ERROR_FORM                  (CAN_ERRCR_FRMER)          /*!< Frame format error */
#define LL_CAN_ERROR_ACK                   (CAN_ERRCR_ACKER)          /*!< Acknowledge error */
#define LL_CAN_ERROR_ALL                   (CAN_ERRCR_ECC_Msk)        /*!< Every bit of CAN_ECC, direction and warning bits included */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_ERROR_DIRECTION Direction the last error happened in
  * @{
  */
#define LL_CAN_ERROR_DIRECTION_TX          (0x00000000U)              /*!< The error happened while transmitting */
#define LL_CAN_ERROR_DIRECTION_RX          (CAN_ERRCR_EDIR)           /*!< The error happened while receiving */
/**
  * @}
  */

/** @defgroup CAN_LL_EC_TIMEOUT Wait loop budgets
  * @{
  */
#define LL_CAN_MODE_TIMEOUT                (0x0000FFFFU)              /*!< Loop count LL_CAN_Init() spends on the reset-mode handshake */
#define LL_CAN_BUSOFF_TIMEOUT              (0x00FFFFFFU)              /*!< Loop count that covers 128 x 11 recessive bits at a low bit rate */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macros -----------------------------------------------------------*/
/** @defgroup CAN_LL_Exported_Macros CAN Exported Macros
  * @{
  */

/** @defgroup CAN_LL_EM_WRITE_READ Common write and read registers macros
  * @{
  */

/**
  * @brief  Write a value in a CAN register.
  * @param  __INSTANCE__ CAN instance
  * @param  __REG__ Register name
  * @param  __VALUE__ Value to be written in the register
  * @retval None
  */
#define LL_CAN_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG((__INSTANCE__)->__REG__, (__VALUE__))

/**
  * @brief  Read a value in a CAN register.
  * @param  __INSTANCE__ CAN instance
  * @param  __REG__ Register name
  * @retval Register value
  */
#define LL_CAN_ReadReg(__INSTANCE__, __REG__) READ_REG((__INSTANCE__)->__REG__)

/**
  * @}
  */

/** @defgroup CAN_LL_EM_TIMING Bit timing helpers
  * @{
  */

/**
  * @brief  Bit rate produced by a set of timing values.
  *         bit rate = f_PCLK3 / (2 x Prescaler x (1 + TQSeg1 + TQSeg2)).
  * @param  __PCLK3FREQ__ APB3 clock in Hz
  * @param  __PRESCALER__ Prescaler, 1 to 64 (the register holds one less)
  * @param  __TQSEG1__ Length of time segment 1 in time quanta, 1 to 16
  * @param  __TQSEG2__ Length of time segment 2 in time quanta, 1 to 8
  * @retval Bit rate in bit/s
  */
#define __LL_CAN_CALC_BITRATE(__PCLK3FREQ__, __PRESCALER__, __TQSEG1__, __TQSEG2__) \
  ((uint32_t)(__PCLK3FREQ__) /                                                 \
   (2UL * (uint32_t)(__PRESCALER__) *                                          \
    (1UL + (uint32_t)(__TQSEG1__) + (uint32_t)(__TQSEG2__))))

/**
  * @brief  Sample point of a set of timing values, in tenths of a percent.
  * @note   The sample point sits at the end of time segment 1, so it is
  *         (1 + TQSeg1) / (1 + TQSeg1 + TQSeg2). 875 means 87.5 %.
  * @param  __TQSEG1__ Length of time segment 1 in time quanta, 1 to 16
  * @param  __TQSEG2__ Length of time segment 2 in time quanta, 1 to 8
  * @retval Sample point in units of 0.1 %
  */
#define __LL_CAN_CALC_SAMPLE_POINT(__TQSEG1__, __TQSEG2__)                     \
  (((1UL + (uint32_t)(__TQSEG1__)) * 1000UL) /                                 \
   (1UL + (uint32_t)(__TQSEG1__) + (uint32_t)(__TQSEG2__)))

/**
  * @}
  */

/** @defgroup CAN_LL_EM_FILTER Acceptance filter word builders
  * @{
  */

/**
  * @brief  Build a single-filter word for standard (11-bit) identifiers.
  * @note   Layout, as the manual draws it: ACR0 = ID.10..ID.3,
  *         ACR1[7:5] = ID.2..ID.0, ACR1[4] = RTR, ACR1[3:0] not compared,
  *         ACR2 = first data byte, ACR3 = second data byte. The same macro
  *         builds the CAN_AMR word, where a 1 means "do not compare".
  * @param  __ID__ 11-bit identifier, or the identifier mask
  * @param  __RTR__ RTR bit, @ref LL_CAN_RTR_DATA or @ref LL_CAN_RTR_REMOTE
  * @param  __DATA0__ First data byte
  * @param  __DATA1__ Second data byte
  * @retval Value for CAN_ACR or CAN_AMR
  */
#define __LL_CAN_FILTER_SINGLE_STD(__ID__, __RTR__, __DATA0__, __DATA1__)      \
  (((((uint32_t)(__ID__)) & 0x000007F8UL) >> 3)                                \
   | ((((uint32_t)(__ID__)) & 0x00000007UL) << 13)                             \
   | ((((uint32_t)(__RTR__)) & 0x1UL) << 12)                                   \
   | ((((uint32_t)(__DATA0__)) & 0xFFUL) << 16)                                \
   | ((((uint32_t)(__DATA1__)) & 0xFFUL) << 24))

/**
  * @brief  Build a single-filter word for extended (29-bit) identifiers.
  * @note   Layout, as the manual draws it: ACR0 = ID.28..ID.21,
  *         ACR1 = ID.20..ID.13, ACR2 = ID.12..ID.5, ACR3[7:3] = ID.4..ID.0,
  *         ACR3[2] = RTR, ACR3[1:0] not compared.
  * @param  __ID__ 29-bit identifier, or the identifier mask
  * @param  __RTR__ RTR bit, @ref LL_CAN_RTR_DATA or @ref LL_CAN_RTR_REMOTE
  * @retval Value for CAN_ACR or CAN_AMR
  */
#define __LL_CAN_FILTER_SINGLE_EXT(__ID__, __RTR__)                            \
  (((((uint32_t)(__ID__)) & 0x1FE00000UL) >> 21)                               \
   | ((((uint32_t)(__ID__)) & 0x001FE000UL) >> 5)                              \
   | ((((uint32_t)(__ID__)) & 0x00001FE0UL) << 11)                             \
   | ((((uint32_t)(__ID__)) & 0x0000001FUL) << 27)                             \
   | ((((uint32_t)(__RTR__)) & 0x1UL) << 26))

/**
  * @brief  Build a dual-filter word for standard (11-bit) identifiers.
  * @note   Layout as the manual draws it. Filter 1 takes ACR0,
  *         ACR1[7:4] and the two data nibbles in ACR1[3:0] (high nibble) and
  *         ACR3[3:0] (low nibble); filter 2 takes ACR2 and ACR3[7:4]. Only
  *         filter 1 compares a data byte.
  * @param  __ID1__ 11-bit identifier of filter 1
  * @param  __RTR1__ RTR bit of filter 1
  * @param  __DATA1__ Data byte compared by filter 1
  * @param  __ID2__ 11-bit identifier of filter 2
  * @param  __RTR2__ RTR bit of filter 2
  * @retval Value for CAN_ACR or CAN_AMR
  */
#define __LL_CAN_FILTER_DUAL_STD(__ID1__, __RTR1__, __DATA1__, __ID2__, __RTR2__) \
  (((((uint32_t)(__ID1__)) & 0x000007F8UL) >> 3)                               \
   | ((((uint32_t)(__ID1__)) & 0x00000007UL) << 13)                            \
   | ((((uint32_t)(__RTR1__)) & 0x1UL) << 12)                                  \
   | (((((uint32_t)(__DATA1__)) & 0xF0UL) >> 4) << 8)                          \
   | ((((uint32_t)(__DATA1__)) & 0x0FUL) << 24)                                \
   | ((((uint32_t)(__ID2__)) & 0x000007F8UL) << 13)                            \
   | ((((uint32_t)(__ID2__)) & 0x00000007UL) << 29)                            \
   | ((((uint32_t)(__RTR2__)) & 0x1UL) << 28))

/**
  * @brief  Build a dual-filter word for extended (29-bit) identifiers.
  * @note   Layout, as the manual draws it: ACR0 / ACR1 hold
  *         ID.28..ID.13 of filter 1 and ACR2 / ACR3 hold ID.28..ID.13 of
  *         filter 2. The low 13 bits of an extended identifier take no part
  *         in dual-filter acceptance at all, and neither does RTR.
  * @param  __ID1__ 29-bit identifier of filter 1
  * @param  __ID2__ 29-bit identifier of filter 2
  * @retval Value for CAN_ACR or CAN_AMR
  */
#define __LL_CAN_FILTER_DUAL_EXT(__ID1__, __ID2__)                             \
  (((((uint32_t)(__ID1__)) & 0x1FE00000UL) >> 21)                              \
   | ((((uint32_t)(__ID1__)) & 0x001FE000UL) >> 5)                             \
   | ((((uint32_t)(__ID2__)) & 0x1FE00000UL) >> 5)                             \
   | ((((uint32_t)(__ID2__)) & 0x001FE000UL) << 11))

/**
  * @}
  */

/** @defgroup CAN_LL_EM_FRAME Message buffer word builders and decoders
  * @{
  */

/**
  * @brief  Number of 32-bit words a frame occupies in the message buffer.
  * @note   Three header bytes for a standard frame, five for an extended one,
  *         plus DLC data bytes, rounded up to whole words. A remote frame
  *         carries no data whatever its DLC says.
  * @param  __IDE__ @ref LL_CAN_ID_STD or @ref LL_CAN_ID_EXT
  * @param  __RTR__ @ref LL_CAN_RTR_DATA or @ref LL_CAN_RTR_REMOTE
  * @param  __DLC__ Data length code, 0 to 8
  * @retval Number of words to write or read
  */
#define __LL_CAN_FRAME_WORDS(__IDE__, __RTR__, __DLC__)                        \
  (((((((uint32_t)(__IDE__)) != 0UL) ? 5UL : 3UL)                              \
     + (((((uint32_t)(__RTR__)) != 0UL) ? 0UL :                                \
         ((((uint32_t)(__DLC__)) > 8UL) ? 8UL : ((uint32_t)(__DLC__))))))      \
    + 3UL) / 4UL)

/**
  * @brief  First word of a standard-frame transmit buffer image.
  * @note   Byte 0 = FF(0) / RTR / DLC, byte 1 = ID.10..ID.3,
  *         byte 2 = ID.2..ID.0 in [7:5] and RTR again in [4], byte 3 = the
  *         first data byte. RTR really does appear twice and both copies are
  *         written here.
  * @param  __ID__ 11-bit identifier
  * @param  __RTR__ @ref LL_CAN_RTR_DATA or @ref LL_CAN_RTR_REMOTE
  * @param  __DLC__ Data length code, 0 to 8
  * @param  __DATA0__ First data byte, ignored by the hardware on a remote frame
  * @retval Word to hand to @ref LL_CAN_WriteTxBuffer()
  */
#define __LL_CAN_TX_WORD0_STD(__ID__, __RTR__, __DLC__, __DATA0__)             \
  ((((uint32_t)(__DLC__)) & 0xFUL)                                             \
   | ((((uint32_t)(__RTR__)) & 0x1UL) << 6)                                    \
   | ((((uint32_t)(__ID__)) & 0x000007F8UL) << 5)                              \
   | ((((uint32_t)(__RTR__)) & 0x1UL) << 20)                                   \
   | ((((uint32_t)(__ID__)) & 0x00000007UL) << 21)                             \
   | ((((uint32_t)(__DATA0__)) & 0xFFUL) << 24))

/**
  * @brief  First word of an extended-frame transmit buffer image.
  * @note   Byte 0 = FF(1) / RTR / DLC, byte 1 = ID.28..ID.21,
  *         byte 2 = ID.20..ID.13, byte 3 = ID.12..ID.5. The remaining five
  *         identifier bits and the second RTR copy live in the next word,
  *         see @ref __LL_CAN_TX_WORD1_EXT.
  * @param  __ID__ 29-bit identifier
  * @param  __RTR__ @ref LL_CAN_RTR_DATA or @ref LL_CAN_RTR_REMOTE
  * @param  __DLC__ Data length code, 0 to 8
  * @retval Word to hand to @ref LL_CAN_WriteTxBuffer()
  */
#define __LL_CAN_TX_WORD0_EXT(__ID__, __RTR__, __DLC__)                        \
  ((0x00000080UL)                                                              \
   | (((uint32_t)(__DLC__)) & 0xFUL)                                           \
   | ((((uint32_t)(__RTR__)) & 0x1UL) << 6)                                    \
   | ((((uint32_t)(__ID__)) & 0x1FE00000UL) >> 13)                             \
   | ((((uint32_t)(__ID__)) & 0x001FE000UL) << 3)                              \
   | ((((uint32_t)(__ID__)) & 0x00001FE0UL) << 19))

/**
  * @brief  Second word of an extended-frame transmit buffer image.
  * @note   Byte 4 = ID.4..ID.0 in [7:3] and RTR in [2], bytes 5..7 = the
  *         first three data bytes.
  * @param  __ID__ 29-bit identifier
  * @param  __RTR__ @ref LL_CAN_RTR_DATA or @ref LL_CAN_RTR_REMOTE
  * @param  __DATA0__ First data byte
  * @param  __DATA1__ Second data byte
  * @param  __DATA2__ Third data byte
  * @retval Word to hand to @ref LL_CAN_WriteTxBuffer()
  */
#define __LL_CAN_TX_WORD1_EXT(__ID__, __RTR__, __DATA0__, __DATA1__, __DATA2__) \
  (((((uint32_t)(__RTR__)) & 0x1UL) << 2)                                      \
   | ((((uint32_t)(__ID__)) & 0x0000001FUL) << 3)                              \
   | ((((uint32_t)(__DATA0__)) & 0xFFUL) << 8)                                 \
   | ((((uint32_t)(__DATA1__)) & 0xFFUL) << 16)                                \
   | ((((uint32_t)(__DATA2__)) & 0xFFUL) << 24))

/**
  * @brief  Pack four consecutive payload bytes into one buffer word.
  * @note   The message buffer is byte oriented and little endian: the byte
  *         with the lowest buffer offset sits in bits [7:0]. Use this for
  *         every word of a frame after the header words.
  * @param  __B0__ Byte at the lowest offset
  * @param  __B1__ Next byte
  * @param  __B2__ Next byte
  * @param  __B3__ Byte at the highest offset
  * @retval Word to hand to @ref LL_CAN_WriteTxBuffer()
  */
#define __LL_CAN_DATA_WORD(__B0__, __B1__, __B2__, __B3__)                     \
  ((((uint32_t)(__B0__)) & 0xFFUL)                                             \
   | ((((uint32_t)(__B1__)) & 0xFFUL) << 8)                                    \
   | ((((uint32_t)(__B2__)) & 0xFFUL) << 16)                                   \
   | ((((uint32_t)(__B3__)) & 0xFFUL) << 24))

/**
  * @brief  Identifier type of a received frame, from its first word.
  * @param  __WORD0__ First word read from CAN_RXBUF
  * @retval @ref LL_CAN_ID_STD or @ref LL_CAN_ID_EXT
  */
#define __LL_CAN_RX_IDE(__WORD0__)         ((((uint32_t)(__WORD0__)) >> 7) & 0x1UL)

/**
  * @brief  RTR bit of a received frame, from its first word.
  * @param  __WORD0__ First word read from CAN_RXBUF
  * @retval @ref LL_CAN_RTR_DATA or @ref LL_CAN_RTR_REMOTE
  */
#define __LL_CAN_RX_RTR(__WORD0__)         ((((uint32_t)(__WORD0__)) >> 6) & 0x1UL)

/**
  * @brief  Data length code of a received frame, from its first word.
  * @param  __WORD0__ First word read from CAN_RXBUF
  * @retval 0 to 8
  */
#define __LL_CAN_RX_DLC(__WORD0__)         (((uint32_t)(__WORD0__)) & 0xFUL)

/**
  * @brief  Standard identifier of a received frame, from its first word.
  * @param  __WORD0__ First word read from CAN_RXBUF
  * @retval 11-bit identifier
  */
#define __LL_CAN_RX_STDID(__WORD0__)                                           \
  ((((((uint32_t)(__WORD0__)) >> 8) & 0xFFUL) << 3)                            \
   | ((((uint32_t)(__WORD0__)) >> 21) & 0x7UL))

/**
  * @brief  Extended identifier of a received frame.
  * @note   An extended identifier straddles two words: ID.28..ID.5 sit in
  *         bytes 1..3 of word 0 and ID.4..ID.0 in bits [7:3] of byte 4, which
  *         is the low byte of word 1. Both words are
  *         needed, which is the step the vendor HAL gets wrong - it reads
  *         ID.4..ID.0 out of word 0, where the DLC lives, and stores the
  *         result in the standard-identifier field of its header structure.
  * @param  __WORD0__ First word read from CAN_RXBUF
  * @param  __WORD1__ Second word read from CAN_RXBUF
  * @retval 29-bit identifier
  */
#define __LL_CAN_RX_EXTID(__WORD0__, __WORD1__)                                \
  ((((((uint32_t)(__WORD0__)) >> 8) & 0xFFUL) << 21)                           \
   | (((((uint32_t)(__WORD0__)) >> 16) & 0xFFUL) << 13)                        \
   | (((((uint32_t)(__WORD0__)) >> 24) & 0xFFUL) << 5)                         \
   | ((((uint32_t)(__WORD1__)) >> 3) & 0x1FUL))

/**
  * @brief  One payload byte out of a buffer word.
  * @param  __WORD__ Word read from CAN_RXBUF
  * @param  __INDEX__ Byte position inside the word, 0 to 3
  * @retval The byte
  */
#define __LL_CAN_DATA_BYTE(__WORD__, __INDEX__)                                \
  ((((uint32_t)(__WORD__)) >> (8UL * ((uint32_t)(__INDEX__) & 0x3UL))) & 0xFFUL)

/**
  * @}
  */

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup CAN_LL_Exported_Functions CAN Exported Functions
  * @{
  */

/** @defgroup CAN_LL_EF_Mode Mode configuration
  * @{
  */

/**
  * @brief  Request reset mode.
  * @note   In reset mode the controller neither transmits nor receives, and
  *         it is the only mode in which BTR0, BTR1, LOM and AFM may be
  *         written. The request is not instantaneous; use
  *         @ref LL_CAN_EnterResetMode() when the acknowledge matters.
  * @note   The write preserves LOM and AFM and does not acknowledge any
  *         pending interrupt flag, which a plain read-modify-write of
  *         CAN_CONFIG0 would.
  * @rmtoll CONFIG0      RM            LL_CAN_EnableResetMode
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_EnableResetMode(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_RM);
}

/**
  * @brief  Leave reset mode and join the bus.
  * @note   After RM is cleared the controller waits for 11 recessive bits
  *         before it takes part in bus traffic. If it got here through a
  *         bus-off event it waits for 128 of them and only then clears BS;
  *         @ref LL_CAN_RecoverBusOff() covers that case.
  * @rmtoll CONFIG0      RM            LL_CAN_DisableResetMode
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_DisableResetMode(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) & ~CAN_CONFIG0_RM);
}

/**
  * @brief  Check whether the controller is in reset mode.
  * @note   RM reads back the state the core is really in, so this is the
  *         acknowledge of both @ref LL_CAN_EnableResetMode() and
  *         @ref LL_CAN_DisableResetMode(). The hardware also sets RM by
  *         itself when the node goes bus-off.
  * @note   RM resets to 1, so this returns 1 on a
  *         controller that has only had its clock enabled.
  * @rmtoll CONFIG0      RM            LL_CAN_IsEnabledResetMode
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsEnabledResetMode(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_RM) == CAN_CONFIG0_RM) ? 1UL : 0UL);
}

/**
  * @brief  Select normal or listen-only operation.
  * @note   Only writable while RM = 1. In listen-only mode
  *         the node receives but never sends an acknowledge bit and its error
  *         counters stop where they are, which is what makes it usable for
  *         bit-rate detection and bus analysis.
  * @note   This core has no loopback and no self-test mode, so normal and
  *         listen-only are the only two choices.
  * @rmtoll CONFIG0      LOM           LL_CAN_SetOperatingMode
  * @param  CANx CAN instance
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_CAN_MODE_NORMAL
  *         @arg @ref LL_CAN_MODE_LISTENONLY
  * @retval None
  */
__STATIC_INLINE void LL_CAN_SetOperatingMode(CAN_TypeDef *CANx, uint32_t Mode)
{
  WRITE_REG(CANx->CONFIG0, (__LL_CAN_MODE_BITS(CANx) & ~CAN_CONFIG0_LOM) | Mode);
}

/**
  * @brief  Return the selected operating mode.
  * @rmtoll CONFIG0      LOM           LL_CAN_GetOperatingMode
  * @param  CANx CAN instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_CAN_MODE_NORMAL
  *         @arg @ref LL_CAN_MODE_LISTENONLY
  */
__STATIC_INLINE uint32_t LL_CAN_GetOperatingMode(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->CONFIG0, CAN_CONFIG0_LOM));
}

/**
  * @brief  Select one long acceptance filter or two short ones.
  * @note   Only writable while RM = 1. The mode changes
  *         what the bytes of CAN_ACR and CAN_AMR mean; see the filter layout
  *         block at the top of this file.
  * @rmtoll CONFIG0      AFM           LL_CAN_SetFilterMode
  * @param  CANx CAN instance
  * @param  FilterMode This parameter can be one of the following values:
  *         @arg @ref LL_CAN_FILTER_MODE_DUAL
  *         @arg @ref LL_CAN_FILTER_MODE_SINGLE
  * @retval None
  */
__STATIC_INLINE void LL_CAN_SetFilterMode(CAN_TypeDef *CANx, uint32_t FilterMode)
{
  WRITE_REG(CANx->CONFIG0, (__LL_CAN_MODE_BITS(CANx) & ~CAN_CONFIG0_AFM) | FilterMode);
}

/**
  * @brief  Return the acceptance filter mode.
  * @rmtoll CONFIG0      AFM           LL_CAN_GetFilterMode
  * @param  CANx CAN instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_CAN_FILTER_MODE_DUAL
  *         @arg @ref LL_CAN_FILTER_MODE_SINGLE
  */
__STATIC_INLINE uint32_t LL_CAN_GetFilterMode(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->CONFIG0, CAN_CONFIG0_AFM));
}

/**
  * @brief  Throw away the whole receive FIFO.
  * @note   RXF_CLR resets the read and the write pointer of the receive FIFO
  *         and clears itself again. Every frame still in
  *         the FIFO is lost, and CAN_RMC keeps whatever it held, so clear the
  *         RI flag as many times as CAN_RMC counts, or expect a stale count.
  * @rmtoll CONFIG0      RXF_CLR       LL_CAN_ClearRxFIFO
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ClearRxFIFO(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_RXF_CLR);
}

/**
  * @}
  */

/** @defgroup CAN_LL_EF_Command Transmit commands
  * @{
  */

/**
  * @brief  Start transmitting the frame in the transmit buffer.
  * @note   TR is write-only and reads back as 0; a transmission already
  *         started cannot be cancelled by writing 0 to it, only by
  *         @ref LL_CAN_RequestAbortTransmit().
  * @rmtoll CONFIG0      TR            LL_CAN_RequestTransmit
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_RequestTransmit(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_TR);
}

/**
  * @brief  Transmit the frame exactly once, with no automatic retry.
  * @note   Setting TR and AT together is the single-shot command: a frame
  *         lost to a bus error or to arbitration is not retransmitted.
  * @rmtoll CONFIG0      TR            LL_CAN_RequestSingleShotTransmit\n
  *         CONFIG0      AT            LL_CAN_RequestSingleShotTransmit
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_RequestSingleShotTransmit(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_TR | CAN_CONFIG0_AT);
}

/**
  * @brief  Abort a pending transmission.
  * @note   Only a frame that has not started going out can be aborted; one
  *         already on the wire runs to its end.
  * @rmtoll CONFIG0      AT            LL_CAN_RequestAbortTransmit
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_RequestAbortTransmit(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_AT);
}

/**
  * @}
  */

/** @defgroup CAN_LL_EF_BitTiming Bit timing
  * @{
  */

/**
  * @brief  Set the baud rate prescaler.
  * @note   One time quantum lasts 2 x Prescaler periods of PCLK3,
  *         so the value passed here is the Prescaler of
  *         the bit-rate formula, not the whole division ratio. The BRP field
  *         holds Prescaler - 1 and is six bits wide, so 64 is the largest
  *         value that fits.
  * @note   Only writable while RM = 1.
  * @rmtoll CONFIG1      BRP           LL_CAN_SetPrescaler
  * @param  CANx CAN instance
  * @param  Prescaler This parameter must be a value between 1 and 64
  * @retval None
  */
__STATIC_INLINE void LL_CAN_SetPrescaler(CAN_TypeDef *CANx, uint32_t Prescaler)
{
  MODIFY_REG(CANx->CONFIG1, CAN_CONFIG1_BRP, (Prescaler - 1U) << CAN_CONFIG1_BRP_Pos);
}

/**
  * @brief  Return the baud rate prescaler.
  * @rmtoll CONFIG1      BRP           LL_CAN_GetPrescaler
  * @param  CANx CAN instance
  * @retval A value between 1 and 64
  */
__STATIC_INLINE uint32_t LL_CAN_GetPrescaler(const CAN_TypeDef *CANx)
{
  return ((uint32_t)(READ_BIT(CANx->CONFIG1, CAN_CONFIG1_BRP) >> CAN_CONFIG1_BRP_Pos) + 1UL);
}

/**
  * @brief  Set the synchronisation jump width.
  * @note   t_SJW = (SJW + 1) x t_q. It must not exceed
  *         time segment 2, and the CAN standard caps it at 4 time quanta.
  * @note   Only writable while RM = 1.
  * @rmtoll CONFIG1      SJW           LL_CAN_SetSyncJumpWidth
  * @param  CANx CAN instance
  * @param  SyncJumpWidth This parameter can be one of the following values:
  *         @arg @ref LL_CAN_SJW_1TQ
  *         @arg @ref LL_CAN_SJW_2TQ
  *         @arg @ref LL_CAN_SJW_3TQ
  *         @arg @ref LL_CAN_SJW_4TQ
  * @retval None
  */
__STATIC_INLINE void LL_CAN_SetSyncJumpWidth(CAN_TypeDef *CANx, uint32_t SyncJumpWidth)
{
  MODIFY_REG(CANx->CONFIG1, CAN_CONFIG1_SJW, SyncJumpWidth);
}

/**
  * @brief  Return the synchronisation jump width.
  * @rmtoll CONFIG1      SJW           LL_CAN_GetSyncJumpWidth
  * @param  CANx CAN instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_CAN_SJW_1TQ
  *         @arg @ref LL_CAN_SJW_2TQ
  *         @arg @ref LL_CAN_SJW_3TQ
  *         @arg @ref LL_CAN_SJW_4TQ
  */
__STATIC_INLINE uint32_t LL_CAN_GetSyncJumpWidth(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->CONFIG1, CAN_CONFIG1_SJW));
}

/**
  * @brief  Set the length of time segment 1.
  * @note   t_TSEG1 = (TSEG1 + 1) x t_q. The sample point
  *         is at the end of this segment.
  * @note   Only writable while RM = 1.
  * @rmtoll CONFIG1      TSEG1         LL_CAN_SetTimeSeg1
  * @param  CANx CAN instance
  * @param  TimeSeg1 This parameter can be one of the values of @ref CAN_LL_EC_TS1
  * @retval None
  */
__STATIC_INLINE void LL_CAN_SetTimeSeg1(CAN_TypeDef *CANx, uint32_t TimeSeg1)
{
  MODIFY_REG(CANx->CONFIG1, CAN_CONFIG1_TSEG1, TimeSeg1);
}

/**
  * @brief  Return the length of time segment 1.
  * @rmtoll CONFIG1      TSEG1         LL_CAN_GetTimeSeg1
  * @param  CANx CAN instance
  * @retval Returned value can be one of the values of @ref CAN_LL_EC_TS1
  */
__STATIC_INLINE uint32_t LL_CAN_GetTimeSeg1(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->CONFIG1, CAN_CONFIG1_TSEG1));
}

/**
  * @brief  Set the length of time segment 2.
  * @note   t_TSEG2 = (TSEG2 + 1) x t_q.
  * @note   Only writable while RM = 1.
  * @rmtoll CONFIG1      TSEG2         LL_CAN_SetTimeSeg2
  * @param  CANx CAN instance
  * @param  TimeSeg2 This parameter can be one of the values of @ref CAN_LL_EC_TS2
  * @retval None
  */
__STATIC_INLINE void LL_CAN_SetTimeSeg2(CAN_TypeDef *CANx, uint32_t TimeSeg2)
{
  MODIFY_REG(CANx->CONFIG1, CAN_CONFIG1_TSEG2, TimeSeg2);
}

/**
  * @brief  Return the length of time segment 2.
  * @rmtoll CONFIG1      TSEG2         LL_CAN_GetTimeSeg2
  * @param  CANx CAN instance
  * @retval Returned value can be one of the values of @ref CAN_LL_EC_TS2
  */
__STATIC_INLINE uint32_t LL_CAN_GetTimeSeg2(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->CONFIG1, CAN_CONFIG1_TSEG2));
}

/**
  * @brief  Select one or three samples per bit.
  * @note   The manual recommends three samples on low and medium speed
  *         buses and one sample on high speed buses.
  * @note   Only writable while RM = 1.
  * @rmtoll CONFIG1      SAM           LL_CAN_SetSamplingMode
  * @param  CANx CAN instance
  * @param  SamplingMode This parameter can be one of the following values:
  *         @arg @ref LL_CAN_SAMPLING_ONCE
  *         @arg @ref LL_CAN_SAMPLING_THRICE
  * @retval None
  */
__STATIC_INLINE void LL_CAN_SetSamplingMode(CAN_TypeDef *CANx, uint32_t SamplingMode)
{
  MODIFY_REG(CANx->CONFIG1, CAN_CONFIG1_SAM, SamplingMode);
}

/**
  * @brief  Return the number of samples per bit.
  * @rmtoll CONFIG1      SAM           LL_CAN_GetSamplingMode
  * @param  CANx CAN instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_CAN_SAMPLING_ONCE
  *         @arg @ref LL_CAN_SAMPLING_THRICE
  */
__STATIC_INLINE uint32_t LL_CAN_GetSamplingMode(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->CONFIG1, CAN_CONFIG1_SAM));
}

/**
  * @brief  Write the whole bit timing in one go.
  * @note   BTR0 and BTR1 are only writable while RM = 1; the interrupt mask, which shares CAN_CONFIG1, is left
  *         alone.
  * @rmtoll CONFIG1      BRP           LL_CAN_ConfigBitTiming\n
  *         CONFIG1      SJW           LL_CAN_ConfigBitTiming\n
  *         CONFIG1      TSEG1         LL_CAN_ConfigBitTiming\n
  *         CONFIG1      TSEG2         LL_CAN_ConfigBitTiming\n
  *         CONFIG1      SAM           LL_CAN_ConfigBitTiming
  * @param  CANx CAN instance
  * @param  Prescaler This parameter must be a value between 1 and 64
  * @param  SyncJumpWidth This parameter can be one of the values of @ref CAN_LL_EC_SJW
  * @param  TimeSeg1 This parameter can be one of the values of @ref CAN_LL_EC_TS1
  * @param  TimeSeg2 This parameter can be one of the values of @ref CAN_LL_EC_TS2
  * @param  SamplingMode This parameter can be one of the values of @ref CAN_LL_EC_SAMPLING
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ConfigBitTiming(CAN_TypeDef *CANx, uint32_t Prescaler,
                                            uint32_t SyncJumpWidth, uint32_t TimeSeg1,
                                            uint32_t TimeSeg2, uint32_t SamplingMode)
{
  MODIFY_REG(CANx->CONFIG1, CAN_CONFIG1_BTR_Msk,
             ((Prescaler - 1U) << CAN_CONFIG1_BRP_Pos) | SyncJumpWidth |
             TimeSeg1 | TimeSeg2 | SamplingMode);
}

/**
  * @}
  */

/** @defgroup CAN_LL_EF_Filter Acceptance filter
  * @{
  */

/**
  * @brief  Write the acceptance code register.
  * @note   CAN_ACR holds the bits an incoming message must match. Its layout
  *         depends on @ref LL_CAN_SetFilterMode() and on whether the frame is
  *         standard or extended; build the word with
  *         @ref __LL_CAN_FILTER_SINGLE_STD, @ref __LL_CAN_FILTER_SINGLE_EXT,
  *         @ref __LL_CAN_FILTER_DUAL_STD or @ref __LL_CAN_FILTER_DUAL_EXT.
  * @note   The manual configures the filter in reset mode.
  * @rmtoll ACR          ACR           LL_CAN_SetFilterCode
  * @param  CANx CAN instance
  * @param  Code Value between 0 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_CAN_SetFilterCode(CAN_TypeDef *CANx, uint32_t Code)
{
  WRITE_REG(CANx->ACR, Code);
}

/**
  * @brief  Read the acceptance code register.
  * @rmtoll ACR          ACR           LL_CAN_GetFilterCode
  * @param  CANx CAN instance
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_CAN_GetFilterCode(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_REG(CANx->ACR));
}

/**
  * @brief  Write the acceptance mask register.
  * @note   A mask bit set to 1 means "do not compare this position".
  *         The reset value is 0, which compares every
  *         bit, so a controller that has only been reset accepts nothing but
  *         the all-zero identifier. @ref LL_CAN_FILTER_MASK_ALL accepts
  *         everything.
  * @rmtoll AMR          AMR           LL_CAN_SetFilterMask
  * @param  CANx CAN instance
  * @param  Mask Value between 0 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_CAN_SetFilterMask(CAN_TypeDef *CANx, uint32_t Mask)
{
  WRITE_REG(CANx->AMR, Mask);
}

/**
  * @brief  Read the acceptance mask register.
  * @rmtoll AMR          AMR           LL_CAN_GetFilterMask
  * @param  CANx CAN instance
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_CAN_GetFilterMask(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_REG(CANx->AMR));
}

/**
  * @brief  Write both acceptance filter registers.
  * @note   The code is written before the mask so that no window exists in
  *         which a wide mask is paired with a stale code.
  * @rmtoll ACR          ACR           LL_CAN_ConfigFilter\n
  *         AMR          AMR           LL_CAN_ConfigFilter
  * @param  CANx CAN instance
  * @param  Code Acceptance code, built with one of the filter macros
  * @param  Mask Acceptance mask, 1 = do not compare
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ConfigFilter(CAN_TypeDef *CANx, uint32_t Code, uint32_t Mask)
{
  WRITE_REG(CANx->ACR, Code);
  WRITE_REG(CANx->AMR, Mask);
}

/**
  * @}
  */

/** @defgroup CAN_LL_EF_Buffer Message buffer access
  * @{
  */

/**
  * @brief  Append one 32-bit word to the transmit buffer.
  * @note   CAN_TXBUF is a window, not storage: every write steps an internal
  *         pointer forward. Call
  *         @ref LL_CAN_ResetTxBufferPointer() before the first word of a
  *         frame, then call this once per word of the frame image.
  * @note   Writes are dropped while the transmit buffer is locked, which is
  *         what TBS = 0 reports. Check
  *         @ref LL_CAN_IsActiveFlag_TBS() first.
  * @rmtoll TXBUF        TXBUF         LL_CAN_WriteTxBuffer
  * @param  CANx CAN instance
  * @param  Word One word of the frame image
  * @retval None
  */
__STATIC_INLINE void LL_CAN_WriteTxBuffer(CAN_TypeDef *CANx, uint32_t Word)
{
  WRITE_REG(CANx->TXBUF, Word);
}

/**
  * @brief  Pop one 32-bit word from the receive FIFO.
  * @note   CAN_RXBUF is a window, not storage: every read steps the FIFO read
  *         pointer forward and the four bytes are gone.
  *         This is why the argument is not const.
  * @note   Read exactly @ref __LL_CAN_FRAME_WORDS() words per frame and then
  *         acknowledge with @ref LL_CAN_ClearFlag_RI(), or the FIFO and
  *         CAN_RMC drift apart.
  * @rmtoll RXBUF        RXBUF         LL_CAN_ReadRxBuffer
  * @param  CANx CAN instance
  * @retval One word of the frame image
  */
__STATIC_INLINE uint32_t LL_CAN_ReadRxBuffer(CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_REG(CANx->RXBUF));
}

/**
  * @brief  Rewind the transmit buffer write pointer to offset 0.
  * @note   The pointer is rewound by writing 1 to the TI flag,
  *         so this is the same register write
  *         as @ref LL_CAN_ClearFlag_TI() under the name that says what it is
  *         for. It must be done before the first word of every new frame.
  * @rmtoll CONFIG0      TI            LL_CAN_ResetTxBufferPointer
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ResetTxBufferPointer(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_TI);
}

/**
  * @brief  Number of complete frames waiting in the receive FIFO.
  * @note   CAN_RMC counts up when a frame has been stored and only counts
  *         down when the CPU writes 1 to RI.
  * @note   The 64-byte FIFO holds at most 64 / (3 + DLC) standard frames,
  *         with DLC treated as at least 1.
  * @rmtoll CONFIG1      RMC           LL_CAN_GetRxMessageCount
  * @param  CANx CAN instance
  * @retval A value between 0 and 31
  */
__STATIC_INLINE uint32_t LL_CAN_GetRxMessageCount(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->CONFIG1, CAN_CONFIG1_RMC) >> CAN_CONFIG1_RMC_Pos);
}

/**
  * @}
  */

/** @defgroup CAN_LL_EF_FLAG_Management Status flag management
  * @{
  */

/**
  * @brief  Read the whole status byte at once.
  * @rmtoll CONFIG0      RBS           LL_CAN_ReadStatus\n
  *         CONFIG0      DSO           LL_CAN_ReadStatus\n
  *         CONFIG0      TBS           LL_CAN_ReadStatus\n
  *         CONFIG0      RS            LL_CAN_ReadStatus\n
  *         CONFIG0      TS            LL_CAN_ReadStatus\n
  *         CONFIG0      ES            LL_CAN_ReadStatus\n
  *         CONFIG0      BS            LL_CAN_ReadStatus
  * @param  CANx CAN instance
  * @retval Any combination of @ref CAN_LL_EC_GET_FLAG
  */
__STATIC_INLINE uint32_t LL_CAN_ReadStatus(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->CONFIG0, CAN_CONFIG0_SR_Msk));
}

/**
  * @brief  Check whether the receive FIFO holds at least one message.
  * @note   The manual (25.5.10) sets RBS once the first 32-bit word of a
  *         frame has been written into the FIFO and RI once the whole frame
  *         is there. Use @ref LL_CAN_IsActiveFlag_RI() to decide whether a
  *         frame can be read.
  * @rmtoll CONFIG0      RBS           LL_CAN_IsActiveFlag_RBS
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_RBS(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_RBS) == CAN_CONFIG0_RBS) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the receive FIFO has overrun.
  * @note   The flag stays set until the DOI interrupt flag is cleared.
  * @rmtoll CONFIG0      DSO           LL_CAN_IsActiveFlag_DSO
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_DSO(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_DSO) == CAN_CONFIG0_DSO) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the transmit buffer may be written.
  * @note   TBS resets to 1. While it reads 0 the buffer is
  *         locked and every word written to CAN_TXBUF is discarded.
  * @rmtoll CONFIG0      TBS           LL_CAN_IsActiveFlag_TBS
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_TBS(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_TBS) == CAN_CONFIG0_TBS) ? 1UL : 0UL);
}

/**
  * @brief  Check whether a reception is in progress.
  * @rmtoll CONFIG0      RS            LL_CAN_IsActiveFlag_RS
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_RS(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_RS) == CAN_CONFIG0_RS) ? 1UL : 0UL);
}

/**
  * @brief  Check whether a transmission is in progress.
  * @rmtoll CONFIG0      TS            LL_CAN_IsActiveFlag_TS
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_TS(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_TS) == CAN_CONFIG0_TS) ? 1UL : 0UL);
}

/**
  * @brief  Check whether an error counter has reached the warning limit.
  * @note   The limit is 96. Which counter it was is told
  *         apart by @ref LL_CAN_IsActiveFlag_TXWRN() and
  *         @ref LL_CAN_IsActiveFlag_RXWRN().
  * @rmtoll CONFIG0      ES            LL_CAN_IsActiveFlag_ES
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_ES(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_ES) == CAN_CONFIG0_ES) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the node is bus-off.
  * @note   Going bus-off is not only a flag: the hardware puts the core into
  *         reset mode, sets the transmit error counter to 127 and clears the
  *         receive error counter. The node stays there
  *         until the CPU clears RM, and BS only drops once 128 occurrences of
  *         11 recessive bits have gone by. @ref LL_CAN_RecoverBusOff() does
  *         both steps.
  * @rmtoll CONFIG0      BS            LL_CAN_IsActiveFlag_BS
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_BS(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_BS) == CAN_CONFIG0_BS) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup CAN_LL_EF_IT_FLAG_Management Interrupt flag management
  * @{
  */

/**
  * @brief  Read the whole interrupt flag byte at once.
  * @note   Unlike on many other controllers, reading does not clear anything
  *         here; every flag is cleared by writing 1 to it.
  * @rmtoll CONFIG0      DOI           LL_CAN_ReadFlags\n
  *         CONFIG0      BEI           LL_CAN_ReadFlags\n
  *         CONFIG0      TI            LL_CAN_ReadFlags\n
  *         CONFIG0      RI            LL_CAN_ReadFlags\n
  *         CONFIG0      EPI           LL_CAN_ReadFlags\n
  *         CONFIG0      EWI           LL_CAN_ReadFlags\n
  *         CONFIG0      ALI           LL_CAN_ReadFlags
  * @param  CANx CAN instance
  * @retval Any combination of @ref CAN_LL_EC_IT_FLAG
  */
__STATIC_INLINE uint32_t LL_CAN_ReadFlags(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->CONFIG0, CAN_CONFIG0_ISR_Msk));
}

/**
  * @brief  Clear several interrupt flags at once.
  * @note   Only the bits passed in are written, so no flag the caller has not
  *         looked at is acknowledged by accident, and RM / LOM / AFM survive
  *         the write.
  * @rmtoll CONFIG0      DOI           LL_CAN_ClearFlags\n
  *         CONFIG0      BEI           LL_CAN_ClearFlags\n
  *         CONFIG0      TI            LL_CAN_ClearFlags\n
  *         CONFIG0      RI            LL_CAN_ClearFlags\n
  *         CONFIG0      EPI           LL_CAN_ClearFlags\n
  *         CONFIG0      EWI           LL_CAN_ClearFlags\n
  *         CONFIG0      ALI           LL_CAN_ClearFlags
  * @param  CANx CAN instance
  * @param  Flags Any combination of @ref CAN_LL_EC_IT_FLAG
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ClearFlags(CAN_TypeDef *CANx, uint32_t Flags)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | (Flags & CAN_CONFIG0_ISR_Msk));
}

/**
  * @brief  Clear every interrupt flag.
  * @rmtoll CONFIG0      DOI           LL_CAN_ClearFlag_ALL\n
  *         CONFIG0      BEI           LL_CAN_ClearFlag_ALL\n
  *         CONFIG0      TI            LL_CAN_ClearFlag_ALL\n
  *         CONFIG0      RI            LL_CAN_ClearFlag_ALL\n
  *         CONFIG0      EPI           LL_CAN_ClearFlag_ALL\n
  *         CONFIG0      EWI           LL_CAN_ClearFlag_ALL\n
  *         CONFIG0      ALI           LL_CAN_ClearFlag_ALL
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ClearFlag_ALL(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_ISR_Msk);
}

/**
  * @brief  Check the receive FIFO overrun flag.
  * @rmtoll CONFIG0      DOI           LL_CAN_IsActiveFlag_DOI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_DOI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_DOI) == CAN_CONFIG0_DOI) ? 1UL : 0UL);
}

/**
  * @brief  Clear the receive FIFO overrun flag.
  * @rmtoll CONFIG0      DOI           LL_CAN_ClearFlag_DOI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ClearFlag_DOI(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_DOI);
}

/**
  * @brief  Check the bus error flag.
  * @note   Read the error code with @ref LL_CAN_ReadErrorCode() before
  *         clearing this flag: CAN_ECC is frozen until the flag is
  *         acknowledged.
  * @rmtoll CONFIG0      BEI           LL_CAN_IsActiveFlag_BEI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_BEI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_BEI) == CAN_CONFIG0_BEI) ? 1UL : 0UL);
}

/**
  * @brief  Clear the bus error flag and re-arm the error code capture.
  * @rmtoll CONFIG0      BEI           LL_CAN_ClearFlag_BEI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ClearFlag_BEI(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_BEI);
}

/**
  * @brief  Check the transmit complete flag.
  * @rmtoll CONFIG0      TI            LL_CAN_IsActiveFlag_TI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_TI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_TI) == CAN_CONFIG0_TI) ? 1UL : 0UL);
}

/**
  * @brief  Clear the transmit complete flag.
  * @note   The same write rewinds the transmit buffer write pointer to offset
  *         0, which is why
  *         @ref LL_CAN_ResetTxBufferPointer() exists under a second name.
  * @rmtoll CONFIG0      TI            LL_CAN_ClearFlag_TI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ClearFlag_TI(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_TI);
}

/**
  * @brief  Check the receive flag.
  * @rmtoll CONFIG0      RI            LL_CAN_IsActiveFlag_RI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_RI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_RI) == CAN_CONFIG0_RI) ? 1UL : 0UL);
}

/**
  * @brief  Acknowledge one received frame.
  * @note   This write is the read acknowledge: CAN_RMC only counts down here,
  *         never by itself. Call it once per frame, after
  *         the last word of that frame has been read out of CAN_RXBUF.
  * @rmtoll CONFIG0      RI            LL_CAN_ClearFlag_RI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ClearFlag_RI(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_RI);
}

/**
  * @brief  Check the error-passive flag.
  * @note   It is set both when the node enters and when it leaves the
  *         error-passive level, so the flag alone does not
  *         say which way it went; read the error counters for that.
  * @rmtoll CONFIG0      EPI           LL_CAN_IsActiveFlag_EPI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_EPI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_EPI) == CAN_CONFIG0_EPI) ? 1UL : 0UL);
}

/**
  * @brief  Clear the error-passive flag.
  * @rmtoll CONFIG0      EPI           LL_CAN_ClearFlag_EPI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ClearFlag_EPI(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_EPI);
}

/**
  * @brief  Check the error-warning flag.
  * @note   It is set on every change of ES or BS, so a single bus-off event
  *         raises it twice, once going in and once coming out.
  *         Read ES and BS to find out which.
  * @rmtoll CONFIG0      EWI           LL_CAN_IsActiveFlag_EWI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_EWI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_EWI) == CAN_CONFIG0_EWI) ? 1UL : 0UL);
}

/**
  * @brief  Clear the error-warning flag.
  * @rmtoll CONFIG0      EWI           LL_CAN_ClearFlag_EWI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ClearFlag_EWI(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_EWI);
}

/**
  * @brief  Check the arbitration lost flag.
  * @note   Read @ref LL_CAN_GetArbitrationLostPosition() to find out which
  *         bit of the arbitration field was lost.
  * @rmtoll CONFIG0      ALI           LL_CAN_IsActiveFlag_ALI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_ALI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG0, CAN_CONFIG0_ALI) == CAN_CONFIG0_ALI) ? 1UL : 0UL);
}

/**
  * @brief  Clear the arbitration lost flag.
  * @rmtoll CONFIG0      ALI           LL_CAN_ClearFlag_ALI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_ClearFlag_ALI(CAN_TypeDef *CANx)
{
  WRITE_REG(CANx->CONFIG0, __LL_CAN_MODE_BITS(CANx) | CAN_CONFIG0_ALI);
}

/**
  * @}
  */

/** @defgroup CAN_LL_EF_IT_Management Interrupt management
  * @{
  */

/**
  * @brief  Enable the receive FIFO overrun interrupt.
  * @rmtoll CONFIG1      DOIM          LL_CAN_EnableIT_DOI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_EnableIT_DOI(CAN_TypeDef *CANx)
{
  SET_BIT(CANx->CONFIG1, CAN_CONFIG1_DOIM);
}

/**
  * @brief  Disable the receive FIFO overrun interrupt.
  * @rmtoll CONFIG1      DOIM          LL_CAN_DisableIT_DOI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_DisableIT_DOI(CAN_TypeDef *CANx)
{
  CLEAR_BIT(CANx->CONFIG1, CAN_CONFIG1_DOIM);
}

/**
  * @brief  Check whether the receive FIFO overrun interrupt is enabled.
  * @rmtoll CONFIG1      DOIM          LL_CAN_IsEnabledIT_DOI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsEnabledIT_DOI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG1, CAN_CONFIG1_DOIM) == CAN_CONFIG1_DOIM) ? 1UL : 0UL);
}

/**
  * @brief  Enable the bus error interrupt.
  * @rmtoll CONFIG1      BEIM          LL_CAN_EnableIT_BEI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_EnableIT_BEI(CAN_TypeDef *CANx)
{
  SET_BIT(CANx->CONFIG1, CAN_CONFIG1_BEIM);
}

/**
  * @brief  Disable the bus error interrupt.
  * @rmtoll CONFIG1      BEIM          LL_CAN_DisableIT_BEI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_DisableIT_BEI(CAN_TypeDef *CANx)
{
  CLEAR_BIT(CANx->CONFIG1, CAN_CONFIG1_BEIM);
}

/**
  * @brief  Check whether the bus error interrupt is enabled.
  * @rmtoll CONFIG1      BEIM          LL_CAN_IsEnabledIT_BEI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsEnabledIT_BEI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG1, CAN_CONFIG1_BEIM) == CAN_CONFIG1_BEIM) ? 1UL : 0UL);
}

/**
  * @brief  Enable the transmit interrupt.
  * @rmtoll CONFIG1      TIM           LL_CAN_EnableIT_TI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_EnableIT_TI(CAN_TypeDef *CANx)
{
  SET_BIT(CANx->CONFIG1, CAN_CONFIG1_TIM);
}

/**
  * @brief  Disable the transmit interrupt.
  * @rmtoll CONFIG1      TIM           LL_CAN_DisableIT_TI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_DisableIT_TI(CAN_TypeDef *CANx)
{
  CLEAR_BIT(CANx->CONFIG1, CAN_CONFIG1_TIM);
}

/**
  * @brief  Check whether the transmit interrupt is enabled.
  * @rmtoll CONFIG1      TIM           LL_CAN_IsEnabledIT_TI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsEnabledIT_TI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG1, CAN_CONFIG1_TIM) == CAN_CONFIG1_TIM) ? 1UL : 0UL);
}

/**
  * @brief  Enable the receive interrupt.
  * @rmtoll CONFIG1      RIM           LL_CAN_EnableIT_RI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_EnableIT_RI(CAN_TypeDef *CANx)
{
  SET_BIT(CANx->CONFIG1, CAN_CONFIG1_RIM);
}

/**
  * @brief  Disable the receive interrupt.
  * @rmtoll CONFIG1      RIM           LL_CAN_DisableIT_RI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_DisableIT_RI(CAN_TypeDef *CANx)
{
  CLEAR_BIT(CANx->CONFIG1, CAN_CONFIG1_RIM);
}

/**
  * @brief  Check whether the receive interrupt is enabled.
  * @rmtoll CONFIG1      RIM           LL_CAN_IsEnabledIT_RI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsEnabledIT_RI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG1, CAN_CONFIG1_RIM) == CAN_CONFIG1_RIM) ? 1UL : 0UL);
}

/**
  * @brief  Enable the error-passive interrupt.
  * @rmtoll CONFIG1      EPIM          LL_CAN_EnableIT_EPI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_EnableIT_EPI(CAN_TypeDef *CANx)
{
  SET_BIT(CANx->CONFIG1, CAN_CONFIG1_EPIM);
}

/**
  * @brief  Disable the error-passive interrupt.
  * @rmtoll CONFIG1      EPIM          LL_CAN_DisableIT_EPI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_DisableIT_EPI(CAN_TypeDef *CANx)
{
  CLEAR_BIT(CANx->CONFIG1, CAN_CONFIG1_EPIM);
}

/**
  * @brief  Check whether the error-passive interrupt is enabled.
  * @rmtoll CONFIG1      EPIM          LL_CAN_IsEnabledIT_EPI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsEnabledIT_EPI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG1, CAN_CONFIG1_EPIM) == CAN_CONFIG1_EPIM) ? 1UL : 0UL);
}

/**
  * @brief  Enable the error-warning interrupt.
  * @note   This is the one that reports entering and leaving bus-off.
  * @rmtoll CONFIG1      EWIM          LL_CAN_EnableIT_EWI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_EnableIT_EWI(CAN_TypeDef *CANx)
{
  SET_BIT(CANx->CONFIG1, CAN_CONFIG1_EWIM);
}

/**
  * @brief  Disable the error-warning interrupt.
  * @rmtoll CONFIG1      EWIM          LL_CAN_DisableIT_EWI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_DisableIT_EWI(CAN_TypeDef *CANx)
{
  CLEAR_BIT(CANx->CONFIG1, CAN_CONFIG1_EWIM);
}

/**
  * @brief  Check whether the error-warning interrupt is enabled.
  * @rmtoll CONFIG1      EWIM          LL_CAN_IsEnabledIT_EWI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsEnabledIT_EWI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG1, CAN_CONFIG1_EWIM) == CAN_CONFIG1_EWIM) ? 1UL : 0UL);
}

/**
  * @brief  Enable the arbitration lost interrupt.
  * @rmtoll CONFIG1      ALIM          LL_CAN_EnableIT_ALI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_EnableIT_ALI(CAN_TypeDef *CANx)
{
  SET_BIT(CANx->CONFIG1, CAN_CONFIG1_ALIM);
}

/**
  * @brief  Disable the arbitration lost interrupt.
  * @rmtoll CONFIG1      ALIM          LL_CAN_DisableIT_ALI
  * @param  CANx CAN instance
  * @retval None
  */
__STATIC_INLINE void LL_CAN_DisableIT_ALI(CAN_TypeDef *CANx)
{
  CLEAR_BIT(CANx->CONFIG1, CAN_CONFIG1_ALIM);
}

/**
  * @brief  Check whether the arbitration lost interrupt is enabled.
  * @rmtoll CONFIG1      ALIM          LL_CAN_IsEnabledIT_ALI
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsEnabledIT_ALI(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->CONFIG1, CAN_CONFIG1_ALIM) == CAN_CONFIG1_ALIM) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup CAN_LL_EF_Error Error counters and error capture
  * @{
  */

/**
  * @brief  Read the whole error code capture byte.
  * @note   CAN_ECC is read-only and is not updated again until the bus error
  *         interrupt flag has been cleared, so read it
  *         before @ref LL_CAN_ClearFlag_BEI().
  * @rmtoll ERRCR        BER           LL_CAN_ReadErrorCode\n
  *         ERRCR        STFER         LL_CAN_ReadErrorCode\n
  *         ERRCR        CRCER         LL_CAN_ReadErrorCode\n
  *         ERRCR        FRMER         LL_CAN_ReadErrorCode\n
  *         ERRCR        ACKER         LL_CAN_ReadErrorCode\n
  *         ERRCR        EDIR          LL_CAN_ReadErrorCode\n
  *         ERRCR        TXWRN         LL_CAN_ReadErrorCode\n
  *         ERRCR        RXWRN         LL_CAN_ReadErrorCode
  * @param  CANx CAN instance
  * @retval Any combination of @ref CAN_LL_EC_ERROR plus the direction and
  *         warning bits
  */
__STATIC_INLINE uint32_t LL_CAN_ReadErrorCode(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->ERRCR, CAN_ERRCR_ECC_Msk));
}

/**
  * @brief  Check whether the last bus error was a bit error.
  * @rmtoll ERRCR        BER           LL_CAN_IsActiveFlag_BER
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_BER(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->ERRCR, CAN_ERRCR_BER) == CAN_ERRCR_BER) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the last bus error was a stuff error.
  * @rmtoll ERRCR        STFER         LL_CAN_IsActiveFlag_STFER
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_STFER(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->ERRCR, CAN_ERRCR_STFER) == CAN_ERRCR_STFER) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the last bus error was a CRC error.
  * @rmtoll ERRCR        CRCER         LL_CAN_IsActiveFlag_CRCER
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_CRCER(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->ERRCR, CAN_ERRCR_CRCER) == CAN_ERRCR_CRCER) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the last bus error was a form error.
  * @rmtoll ERRCR        FRMER         LL_CAN_IsActiveFlag_FRMER
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_FRMER(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->ERRCR, CAN_ERRCR_FRMER) == CAN_ERRCR_FRMER) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the last bus error was an acknowledge error.
  * @rmtoll ERRCR        ACKER         LL_CAN_IsActiveFlag_ACKER
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_ACKER(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->ERRCR, CAN_ERRCR_ACKER) == CAN_ERRCR_ACKER) ? 1UL : 0UL);
}

/**
  * @brief  Direction the last bus error happened in.
  * @rmtoll ERRCR        EDIR          LL_CAN_GetErrorDirection
  * @param  CANx CAN instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_CAN_ERROR_DIRECTION_TX
  *         @arg @ref LL_CAN_ERROR_DIRECTION_RX
  */
__STATIC_INLINE uint32_t LL_CAN_GetErrorDirection(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->ERRCR, CAN_ERRCR_EDIR));
}

/**
  * @brief  Check whether the transmit error counter is at or above 96.
  * @rmtoll ERRCR        TXWRN         LL_CAN_IsActiveFlag_TXWRN
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_TXWRN(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->ERRCR, CAN_ERRCR_TXWRN) == CAN_ERRCR_TXWRN) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the receive error counter is at or above 96.
  * @rmtoll ERRCR        RXWRN         LL_CAN_IsActiveFlag_RXWRN
  * @param  CANx CAN instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_CAN_IsActiveFlag_RXWRN(const CAN_TypeDef *CANx)
{
  return ((READ_BIT(CANx->ERRCR, CAN_ERRCR_RXWRN) == CAN_ERRCR_RXWRN) ? 1UL : 0UL);
}

/**
  * @brief  Read the receive error counter.
  * @note   A bus-off event clears it to 0.
  * @rmtoll ERRCR        RXERR         LL_CAN_GetReceiveErrorCounter
  * @param  CANx CAN instance
  * @retval A value between 0 and 255
  */
__STATIC_INLINE uint32_t LL_CAN_GetReceiveErrorCounter(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->ERRCR, CAN_ERRCR_RXERR) >> CAN_ERRCR_RXERR_Pos);
}

/**
  * @brief  Read the transmit error counter.
  * @note   A bus-off event sets it to 127 and it then counts down once per
  *         occurrence of 11 recessive bits, so reading it during recovery
  *         tells how far the 128 occurrences have got.
  * @rmtoll ERRCR        TXERR         LL_CAN_GetTransmitErrorCounter
  * @param  CANx CAN instance
  * @retval A value between 0 and 255
  */
__STATIC_INLINE uint32_t LL_CAN_GetTransmitErrorCounter(const CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->ERRCR, CAN_ERRCR_TXERR) >> CAN_ERRCR_TXERR_Pos);
}

/**
  * @brief  Read the position in the arbitration field where arbitration was lost.
  * @note   Reading re-arms the capture for the next arbitration loss,
  *         so this read has a side effect even though it
  *         writes nothing. Read it once per ALI interrupt.
  * @rmtoll ERRCR        ALC           LL_CAN_GetArbitrationLostPosition
  * @param  CANx CAN instance
  * @retval A value between 0 and 31, counting bits of the arbitration field
  */
__STATIC_INLINE uint32_t LL_CAN_GetArbitrationLostPosition(CAN_TypeDef *CANx)
{
  return (uint32_t)(READ_BIT(CANx->ERRCR, CAN_ERRCR_ALC) >> CAN_ERRCR_ALC_Pos);
}

/**
  * @}
  */

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup CAN_LL_EF_Init Initialisation and de-initialisation
  * @{
  */

ErrorStatus LL_CAN_Init(CAN_TypeDef *CANx, const LL_CAN_InitTypeDef *CAN_InitStruct);
ErrorStatus LL_CAN_DeInit(CAN_TypeDef *CANx);
void        LL_CAN_StructInit(LL_CAN_InitTypeDef *CAN_InitStruct);
ErrorStatus LL_CAN_EnterResetMode(CAN_TypeDef *CANx, uint32_t Timeout);
ErrorStatus LL_CAN_ExitResetMode(CAN_TypeDef *CANx, uint32_t Timeout);
ErrorStatus LL_CAN_RecoverBusOff(CAN_TypeDef *CANx, uint32_t Timeout);
uint32_t    LL_CAN_GetClockFreq(const CAN_TypeDef *CANx);
uint32_t    LL_CAN_GetBitRate(const CAN_TypeDef *CANx);
uint32_t    LL_CAN_GetSamplePoint(const CAN_TypeDef *CANx);
ErrorStatus LL_CAN_SetBitRate(CAN_TypeDef *CANx, uint32_t BitRate);

/**
  * @}
  */

/** @defgroup CAN_LL_EF_Frame Frame transmit and receive
  * @{
  */

ErrorStatus LL_CAN_Transmit(CAN_TypeDef *CANx, const LL_CAN_MsgTypeDef *pMsg);
ErrorStatus LL_CAN_Receive(CAN_TypeDef *CANx, LL_CAN_MsgTypeDef *pMsg);

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/**
  * @}
  */

#endif /* CAN1 || CAN2 */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_CAN_H */
