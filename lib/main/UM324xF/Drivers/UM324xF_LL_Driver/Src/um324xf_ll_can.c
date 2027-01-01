/**
  ******************************************************************************
  * @file    um324xf_ll_can.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   CAN LL module driver.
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
#if defined(USE_FULL_LL_DRIVER)

/* Includes ------------------------------------------------------------------*/
#include "um324xf_ll_can.h"
#include "um324xf_ll_bus.h"
#include "um324xf_ll_rcm.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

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
/** @addtogroup CAN_LL_Private_Constants
  * @{
  */

/* Reset values. CAN_CONFIG0 does not reset to
   zero: MR resets to 0x04 (RM = 1, the controller starts off the bus) and the
   read-only SR byte resets to 0x20 (TBS = 1), so the word reads 0x00200004.
   Only the MR byte and the write-1-to-clear ISR byte can be written back, so
   CAN_DEINIT_CONFIG0 is what LL_CAN_DeInit() writes and CAN_CONFIG0_RESET_VALUE
   is what the register then reads on an idle controller. */
#define CAN_CONFIG0_RESET_VALUE            0x00200004U
#define CAN_CONFIG1_RESET_VALUE            0x00000000U
#define CAN_ACR_RESET_VALUE                0x00000000U
#define CAN_AMR_RESET_VALUE                0x00000000U

/* RM back on, LOM and AFM off, the receive FIFO flushed and every interrupt
   flag acknowledged. Acknowledging TI also rewinds the transmit write
   pointer. */
#define CAN_DEINIT_CONFIG0                 (CAN_CONFIG0_RM | CAN_CONFIG0_RXF_CLR | CAN_CONFIG0_ISR_Msk)

/* Longest frame image in the message buffer: 5 header bytes of an extended
   frame plus 8 data bytes, rounded up to whole 32-bit words. */
#define CAN_FRAME_WORDS_MAX                4U
#define CAN_FRAME_BYTES_MAX                (CAN_FRAME_WORDS_MAX * 4U)

/* Header length of the frame image: FF / RTR / DLC byte plus 2 identifier
   bytes (standard) or 4 (extended). */
#define CAN_HEADER_BYTES_STD               3U
#define CAN_HEADER_BYTES_EXT               5U

/* Sample point the bit-rate solver aims at, in units of 0.1 %. */
#define CAN_TARGET_SAMPLE_POINT            875U

/* The solver first looks for a solution with at least this many time quanta
   per bit, so that resynchronisation has something to work with, and only
   falls back to shorter bit times when no such solution exists. */
#define CAN_PREFERRED_TQ_PER_BIT           12U

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @addtogroup CAN_LL_Private_Macros
  * @{
  */

#define IS_LL_CAN_ALL_INSTANCE(__INSTANCE__)   (((__INSTANCE__) == CAN1) || ((__INSTANCE__) == CAN2))

#define IS_LL_CAN_PRESCALER(__VALUE__)         (((__VALUE__) >= LL_CAN_PRESCALER_MIN) \
                                             && ((__VALUE__) <= LL_CAN_PRESCALER_MAX))

#define IS_LL_CAN_SJW(__VALUE__)               ((((__VALUE__) & ~CAN_CONFIG1_SJW) == 0U))

#define IS_LL_CAN_TS1(__VALUE__)               ((((__VALUE__) & ~CAN_CONFIG1_TSEG1) == 0U))

#define IS_LL_CAN_TS2(__VALUE__)               ((((__VALUE__) & ~CAN_CONFIG1_TSEG2) == 0U))

#define IS_LL_CAN_SAMPLING(__VALUE__)          (((__VALUE__) == LL_CAN_SAMPLING_ONCE) \
                                             || ((__VALUE__) == LL_CAN_SAMPLING_THRICE))

#define IS_LL_CAN_MODE(__VALUE__)              (((__VALUE__) == LL_CAN_MODE_NORMAL) \
                                             || ((__VALUE__) == LL_CAN_MODE_LISTENONLY))

#define IS_LL_CAN_FILTER_MODE(__VALUE__)       (((__VALUE__) == LL_CAN_FILTER_MODE_DUAL) \
                                             || ((__VALUE__) == LL_CAN_FILTER_MODE_SINGLE))

#define IS_LL_CAN_BIT_RATE(__VALUE__)          (((__VALUE__) > 0U) && ((__VALUE__) <= 1000000U))

#define IS_LL_CAN_IDE(__VALUE__)               (((__VALUE__) == LL_CAN_ID_STD) \
                                             || ((__VALUE__) == LL_CAN_ID_EXT))

#define IS_LL_CAN_RTR(__VALUE__)               (((__VALUE__) == LL_CAN_RTR_DATA) \
                                             || ((__VALUE__) == LL_CAN_RTR_REMOTE))

#define IS_LL_CAN_DLC(__VALUE__)               ((__VALUE__) <= 15U)

#define IS_LL_CAN_STDID(__VALUE__)             ((__VALUE__) <= 0x7FFU)

#define IS_LL_CAN_EXTID(__VALUE__)             ((__VALUE__) <= 0x1FFFFFFFU)

/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/
/** @defgroup CAN_LL_Private_Functions CAN Private Functions
  * @{
  */
static ErrorStatus CAN_SolveBitTiming(uint32_t PclkFreq, uint32_t BitRate, uint32_t MinTq,
                                      uint32_t *Brp, uint32_t *Tseg1, uint32_t *Tseg2);
/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @addtogroup CAN_LL_Exported_Functions
  * @{
  */

/** @addtogroup CAN_LL_EF_Init
  * @{
  */

/**
  * @brief  Find the bit timing that comes closest to a bit rate.
  * @note   Only exact solutions are accepted: a bit rate that PCLK3 cannot
  *         produce without rounding is refused rather than approximated,
  *         because a CAN node that is a few per cent off is worse than one
  *         that never starts. Among the exact solutions the one whose sample
  *         point is closest to 87.5 % wins, and a longer bit time breaks a
  *         tie.
  * @note   bit rate = f_PCLK3 / (2 x (BRP + 1) x (3 + TSEG1 + TSEG2)).
  * @param  PclkFreq APB3 clock in Hz
  * @param  BitRate Wanted bit rate in bit/s
  * @param  MinTq Smallest number of time quanta per bit that is acceptable
  * @param  Brp where to store the BRP register field (0 to 63)
  * @param  Tseg1 where to store the TSEG1 register field (0 to 15)
  * @param  Tseg2 where to store the TSEG2 register field (0 to 7)
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: a solution was found and stored
  *          - ERROR: no exact solution exists under these constraints
  */
static ErrorStatus CAN_SolveBitTiming(uint32_t PclkFreq, uint32_t BitRate, uint32_t MinTq,
                                      uint32_t *Brp, uint32_t *Tseg1, uint32_t *Tseg2)
{
  ErrorStatus status = ERROR;
  uint32_t bestError = 0xFFFFFFFFU;
  uint32_t bestTq = 0U;
  uint32_t prescaler;

  for (prescaler = LL_CAN_PRESCALER_MIN; prescaler <= LL_CAN_PRESCALER_MAX; prescaler++)
  {
    uint32_t divider = 2U * prescaler * BitRate;
    uint32_t tq;
    uint32_t seg1;

    if (divider == 0U)
    {
      continue;
    }

    tq = PclkFreq / divider;
    if ((tq * divider) != PclkFreq)
    {
      /* Not an exact division, so this prescaler cannot hit the bit rate. */
      continue;
    }
    if ((tq < MinTq) || (tq < LL_CAN_TQ_PER_BIT_MIN) || (tq > LL_CAN_TQ_PER_BIT_MAX))
    {
      continue;
    }

    /* tq = 3 + TSEG1 + TSEG2, so walking TSEG1 fixes TSEG2. */
    for (seg1 = 0U; seg1 <= 15U; seg1++)
    {
      uint32_t seg2;
      uint32_t samplePoint;
      uint32_t error;

      if ((seg1 + 3U) > tq)
      {
        break;
      }
      seg2 = tq - 3U - seg1;
      if (seg2 > 7U)
      {
        continue;
      }

      /* The sample point sits at the end of time segment 1. */
      samplePoint = ((seg1 + 2U) * 1000U) / tq;
      error = (samplePoint > CAN_TARGET_SAMPLE_POINT)
              ? (samplePoint - CAN_TARGET_SAMPLE_POINT)
              : (CAN_TARGET_SAMPLE_POINT - samplePoint);

      if ((error < bestError) || ((error == bestError) && (tq > bestTq)))
      {
        bestError = error;
        bestTq = tq;
        *Brp = prescaler - 1U;
        *Tseg1 = seg1;
        *Tseg2 = seg2;
        status = SUCCESS;
      }
    }
  }

  return status;
}

/**
  * @brief  Put the controller into reset mode and wait for the acknowledge.
  * @note   Reset mode is the only mode in which BTR0, BTR1, LOM and AFM may
  *         be written. The core has no dedicated
  *         acknowledge bit: RM is read/write and reads back the state the
  *         core is really in, so reading RM back is the acknowledge.
  * @note   The write keeps LOM and AFM and acknowledges no interrupt flag,
  *         which a read-modify-write of CAN_CONFIG0 would.
  * @param  CANx CAN instance
  * @param  Timeout Number of polls to spend on the acknowledge,
  *         or @ref LL_WAIT_FOREVER to wait without limit
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the controller is in reset mode
  *          - ERROR: RM did not read back as 1 within Timeout polls
  */
ErrorStatus LL_CAN_EnterResetMode(CAN_TypeDef *CANx, uint32_t Timeout)
{
  uint32_t count = Timeout;

  /* Check the parameters */
  assert_param(IS_LL_CAN_ALL_INSTANCE(CANx));

  LL_CAN_EnableResetMode(CANx);

  while (LL_CAN_IsEnabledResetMode(CANx) == 0UL)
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
  * @brief  Leave reset mode and wait for the acknowledge.
  * @note   Clearing RM is what puts the node on the bus. The core then
  *         synchronises on 11 recessive bits before it takes part in traffic;
  *         that wait is not visible in any register, so a caller that needs
  *         to know when the node is really live should watch for the first
  *         successful transfer.
  * @note   If the controller is in reset mode because it went bus-off, use
  *         @ref LL_CAN_RecoverBusOff() instead: leaving reset mode alone does
  *         not clear BS.
  * @param  CANx CAN instance
  * @param  Timeout Number of polls to spend on the acknowledge,
  *         or @ref LL_WAIT_FOREVER to wait without limit
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the controller has left reset mode
  *          - ERROR: RM did not read back as 0 within Timeout polls
  */
ErrorStatus LL_CAN_ExitResetMode(CAN_TypeDef *CANx, uint32_t Timeout)
{
  uint32_t count = Timeout;

  /* Check the parameters */
  assert_param(IS_LL_CAN_ALL_INSTANCE(CANx));

  LL_CAN_DisableResetMode(CANx);

  while (LL_CAN_IsEnabledResetMode(CANx) != 0UL)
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
  * @brief  Bring a bus-off controller back onto the bus.
  * @note   When the node goes bus-off the hardware sets RM
  *         itself, forces the transmit error counter to 127 and clears the
  *         receive error counter. The node stays in reset mode until the CPU
  *         clears RM; the core then counts 128 occurrences of 11 recessive
  *         bits, counting the transmit error counter down as it goes, and
  *         only then clears BS and raises the error-warning interrupt again.
  *         BS going low is therefore the acknowledge this function waits for.
  * @note   On a controller that is not bus-off this returns SUCCESS without
  *         touching anything, so it is safe to call from an error handler
  *         that has not worked out which error it is looking at yet.
  * @note   The recovery takes 1408 bit times, which is 141 ms at 10 kbit/s;
  *         size Timeout for the bit rate in use.
  * @param  CANx CAN instance
  * @param  Timeout Number of polls to spend waiting for BS to clear,
  *         or @ref LL_WAIT_FOREVER to wait without limit
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the node is not bus-off any more
  *          - ERROR: BS was still set after Timeout polls
  */
ErrorStatus LL_CAN_RecoverBusOff(CAN_TypeDef *CANx, uint32_t Timeout)
{
  uint32_t count = Timeout;

  /* Check the parameters */
  assert_param(IS_LL_CAN_ALL_INSTANCE(CANx));

  if (LL_CAN_IsActiveFlag_BS(CANx) == 0UL)
  {
    return SUCCESS;
  }

  /* The hardware put us in reset mode; only the CPU can take us out again. */
  LL_CAN_DisableResetMode(CANx);

  while (LL_CAN_IsActiveFlag_BS(CANx) != 0UL)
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
  * @brief  Clock this controller counts its time quanta from.
  * @note   CAN1 and CAN2 sit at 0x40E00000 and 0x40E01000, which is the APB3
  *         peripheral area, and their clock and reset bits are
  *         RCM_APB3CKENR_CANxEN / RCM_APB3RSTR_CANxRST. There is no clock mux
  *         in front of them, so the f_PCLK in the manual's bit-rate formula is PCLK3.
  * @note   PCLK3 is capped at HCLK / 4: 84 MHz at the 336 MHz maximum HCLK,
  *         72 MHz at the examples' 288 MHz.
  * @param  CANx CAN instance
  * @retval PCLK3 frequency in Hz
  */
uint32_t LL_CAN_GetClockFreq(const CAN_TypeDef *CANx)
{
  LL_RCM_ClocksTypeDef clocks;

  /* Check the parameters */
  assert_param(IS_LL_CAN_ALL_INSTANCE(CANx));
  (void)CANx;

  LL_RCM_GetSystemClocksFreq(&clocks);

  return clocks.PCLK3_Frequency;
}

/**
  * @brief  Bit rate the current timing registers produce.
  * @note   bit rate = f_PCLK3 / (2 x (BRP + 1) x (3 + TSEG1 + TSEG2)).
  *         The factor 2 belongs to this core's time quantum and is not a
  *         rounding fudge.
  * @param  CANx CAN instance
  * @retval Bit rate in bit/s, 0 when PCLK3 is not running
  */
uint32_t LL_CAN_GetBitRate(const CAN_TypeDef *CANx)
{
  uint32_t timing;
  uint32_t prescaler;
  uint32_t tqSeg1;
  uint32_t tqSeg2;

  /* Check the parameters */
  assert_param(IS_LL_CAN_ALL_INSTANCE(CANx));

  timing = READ_REG(CANx->CONFIG1);
  prescaler = ((timing & CAN_CONFIG1_BRP) >> CAN_CONFIG1_BRP_Pos) + 1U;
  tqSeg1 = ((timing & CAN_CONFIG1_TSEG1) >> CAN_CONFIG1_TSEG1_Pos) + 1U;
  tqSeg2 = ((timing & CAN_CONFIG1_TSEG2) >> CAN_CONFIG1_TSEG2_Pos) + 1U;

  return __LL_CAN_CALC_BITRATE(LL_CAN_GetClockFreq(CANx), prescaler, tqSeg1, tqSeg2);
}

/**
  * @brief  Sample point the current timing registers produce.
  * @note   The sample point is at the end of time segment 1, so it is
  *         (1 + TSEG1 + 1) / (3 + TSEG1 + TSEG2). The prescaler does not
  *         enter into it.
  * @param  CANx CAN instance
  * @retval Sample point in units of 0.1 %, so 875 means 87.5 %
  */
uint32_t LL_CAN_GetSamplePoint(const CAN_TypeDef *CANx)
{
  uint32_t timing;
  uint32_t tqSeg1;
  uint32_t tqSeg2;

  /* Check the parameters */
  assert_param(IS_LL_CAN_ALL_INSTANCE(CANx));

  timing = READ_REG(CANx->CONFIG1);
  tqSeg1 = ((timing & CAN_CONFIG1_TSEG1) >> CAN_CONFIG1_TSEG1_Pos) + 1U;
  tqSeg2 = ((timing & CAN_CONFIG1_TSEG2) >> CAN_CONFIG1_TSEG2_Pos) + 1U;

  return __LL_CAN_CALC_SAMPLE_POINT(tqSeg1, tqSeg2);
}

/**
  * @brief  Program the bit timing for a bit rate.
  * @note   The controller must already be in reset mode: BTR0 and BTR1 are
  *         read-only anywhere else. The
  *         function checks that and refuses rather than writing into the
  *         void.
  * @note   Only bit rates PCLK3 can produce exactly are accepted. The timing
  *         chosen is the one whose sample point is nearest 87.5 %, preferring
  *         at least 12 time quanta per bit and falling back to shorter bit
  *         times only when nothing else fits. The synchronisation jump width
  *         is set to the largest legal value, which is the smaller of 4 time
  *         quanta and the length of time segment 2.
  * @note   The sampling mode is left as it was; set it with
  *         @ref LL_CAN_SetSamplingMode() if the bus needs three samples.
  * @param  CANx CAN instance
  * @param  BitRate Wanted bit rate in bit/s, at most 1000000
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the timing registers are programmed
  *          - ERROR: the controller is not in reset mode, or PCLK3 cannot
  *            produce this bit rate exactly
  */
ErrorStatus LL_CAN_SetBitRate(CAN_TypeDef *CANx, uint32_t BitRate)
{
  uint32_t brp = 0U;
  uint32_t seg1 = 0U;
  uint32_t seg2 = 0U;
  uint32_t sjw;
  uint32_t pclk3;

  /* Check the parameters */
  assert_param(IS_LL_CAN_ALL_INSTANCE(CANx));
  assert_param(IS_LL_CAN_BIT_RATE(BitRate));

  if (LL_CAN_IsEnabledResetMode(CANx) == 0UL)
  {
    return ERROR;
  }
  if (BitRate == 0U)
  {
    return ERROR;
  }

  pclk3 = LL_CAN_GetClockFreq(CANx);

  if (CAN_SolveBitTiming(pclk3, BitRate, CAN_PREFERRED_TQ_PER_BIT, &brp, &seg1, &seg2) != SUCCESS)
  {
    if (CAN_SolveBitTiming(pclk3, BitRate, LL_CAN_TQ_PER_BIT_MIN, &brp, &seg1, &seg2) != SUCCESS)
    {
      return ERROR;
    }
  }

  /* SJW must not be longer than time segment 2, and the protocol caps it at
     4 time quanta; both fields hold one less than their length. */
  sjw = (seg2 < 3U) ? seg2 : 3U;

  MODIFY_REG(CANx->CONFIG1,
             CAN_CONFIG1_BRP | CAN_CONFIG1_SJW | CAN_CONFIG1_TSEG1 | CAN_CONFIG1_TSEG2,
             (brp << CAN_CONFIG1_BRP_Pos) |
             (sjw << CAN_CONFIG1_SJW_Pos) |
             (seg1 << CAN_CONFIG1_TSEG1_Pos) |
             (seg2 << CAN_CONFIG1_TSEG2_Pos));

  return SUCCESS;
}

/**
  * @brief  Configure one CAN controller according to CAN_InitStruct.
  * @note   The function enters reset mode first, because the bit timing, LOM
  *         and AFM are only writable there, and it leaves the controller in reset mode. That is
  *         deliberate: clearing RM is what puts the node on the bus, and that
  *         should happen after the acceptance filter and the interrupt mask
  *         have been set up. Call @ref LL_CAN_ExitResetMode() when ready.
  * @note   The interrupt mask is not touched, so enabling interrupts before
  *         or after Init both work. Every pending interrupt flag is cleared,
  *         which step 3 of the manual's initialisation procedure asks for, and clearing TI also
  *         rewinds the transmit buffer write pointer.
  * @note   The acceptance filter is not touched either. Its reset value
  *         accepts nothing, so @ref LL_CAN_ConfigFilter() still has to be
  *         called before the first frame can be received.
  * @param  CANx CAN instance
  * @param  CAN_InitStruct pointer to a @ref LL_CAN_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the registers are initialised and the controller is in
  *            reset mode
  *          - ERROR: reset mode was not acknowledged, so nothing was written
  */
ErrorStatus LL_CAN_Init(CAN_TypeDef *CANx, const LL_CAN_InitTypeDef *CAN_InitStruct)
{
  /* Check the parameters */
  assert_param(IS_LL_CAN_ALL_INSTANCE(CANx));
  assert_param(IS_LL_CAN_PRESCALER(CAN_InitStruct->Prescaler));
  assert_param(IS_LL_CAN_SJW(CAN_InitStruct->SyncJumpWidth));
  assert_param(IS_LL_CAN_TS1(CAN_InitStruct->TimeSeg1));
  assert_param(IS_LL_CAN_TS2(CAN_InitStruct->TimeSeg2));
  assert_param(IS_LL_CAN_SAMPLING(CAN_InitStruct->SamplingMode));
  assert_param(IS_LL_CAN_MODE(CAN_InitStruct->Mode));
  assert_param(IS_LL_CAN_FILTER_MODE(CAN_InitStruct->FilterMode));

  if (LL_CAN_EnterResetMode(CANx, LL_CAN_MODE_TIMEOUT) != SUCCESS)
  {
    return ERROR;
  }

  /* BTR0 and BTR1. MODIFY_REG is safe on CAN_CONFIG1: the interrupt mask is
     read/write and survives, and CAN_RMC is read-only so writing it back is
     ignored. */
  MODIFY_REG(CANx->CONFIG1, CAN_CONFIG1_BTR_Msk,
             ((CAN_InitStruct->Prescaler - 1U) << CAN_CONFIG1_BRP_Pos) |
             CAN_InitStruct->SyncJumpWidth |
             CAN_InitStruct->TimeSeg1 |
             CAN_InitStruct->TimeSeg2 |
             CAN_InitStruct->SamplingMode);

  /* MR, with RM still set, and every interrupt flag acknowledged in the same
     write. A read-modify-write here would be wrong twice over: it would put
     back whatever ISR bits were set (clearing them behind the caller's back)
     and it would keep a stale LOM or AFM. */
  WRITE_REG(CANx->CONFIG0,
            CAN_CONFIG0_RM |
            CAN_InitStruct->Mode |
            CAN_InitStruct->FilterMode |
            CAN_CONFIG0_ISR_Msk);

  return SUCCESS;
}

/**
  * @brief  Put one CAN controller back into its reset state.
  * @note   The reset values are the ones the manual lists. CAN_CONFIG0 does
  *         not reset to zero: MR resets to 0x04 and the read-only status byte
  *         to 0x20, so an idle controller reads back 0x00200004 afterwards.
  *         The write itself is 0x7F000084 - RM set, LOM and AFM cleared, the
  *         receive FIFO flushed and all seven interrupt flags acknowledged.
  * @note   CAN_ERRCR is read-only in its entirety, so the error counters, the
  *         error code capture and the arbitration lost capture cannot be
  *         written here. They are cleared by the peripheral reset; use
  *         LL_APB3_ForceReset(LL_APB3_PERIPH_CANx) followed by
  *         LL_APB3_ReleaseReset() for that.
  * @note   CAN_AMR goes back to 0, which means "compare every bit", so the
  *         controller accepts nothing until a new mask is written.
  * @param  CANx CAN instance
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the registers are back at their reset values
  *          - ERROR: not applicable
  */
ErrorStatus LL_CAN_DeInit(CAN_TypeDef *CANx)
{
  /* Check the parameters */
  assert_param(IS_LL_CAN_ALL_INSTANCE(CANx));

  /* Stop the node first, then drop the interrupt mask and the timing. */
  WRITE_REG(CANx->CONFIG0, CAN_DEINIT_CONFIG0);
  WRITE_REG(CANx->CONFIG1, CAN_CONFIG1_RESET_VALUE);
  WRITE_REG(CANx->ACR, CAN_ACR_RESET_VALUE);
  WRITE_REG(CANx->AMR, CAN_AMR_RESET_VALUE);

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_CAN_InitTypeDef field to a default value.
  * @note   The defaults describe a 16 time quantum bit with the sample point
  *         at 87.5 %, one sample per bit, normal mode and a single acceptance
  *         filter. Together with a prescaler of 9 that is 250 kbit/s from a
  *         72 MHz PCLK3; change the prescaler alone to move to another rate
  *         on the same scale, or call @ref LL_CAN_SetBitRate().
  * @note   This is deliberately not the reset state of the registers. The
  *         timing registers reset to all zeroes, which is a three time
  *         quantum bit sampled at 66.7 % - a legal register value but not a
  *         usable CAN node - and AFM resets to the dual filter.
  * @param  CAN_InitStruct pointer to a @ref LL_CAN_InitTypeDef structure
  * @retval None
  */
void LL_CAN_StructInit(LL_CAN_InitTypeDef *CAN_InitStruct)
{
  CAN_InitStruct->Prescaler     = 9U;
  CAN_InitStruct->SyncJumpWidth = LL_CAN_SJW_2TQ;
  CAN_InitStruct->TimeSeg1      = LL_CAN_TS1_13TQ;
  CAN_InitStruct->TimeSeg2      = LL_CAN_TS2_2TQ;
  CAN_InitStruct->SamplingMode  = LL_CAN_SAMPLING_ONCE;
  CAN_InitStruct->Mode          = LL_CAN_MODE_NORMAL;
  CAN_InitStruct->FilterMode    = LL_CAN_FILTER_MODE_SINGLE;
}

/**
  * @}
  */

/** @addtogroup CAN_LL_EF_Frame
  * @{
  */

/**
  * @brief  Load one frame into the transmit buffer and request its transmission.
  * @note   There is one transmit buffer and no mailbox. While it is locked
  *         (TBS = 0: a frame is waiting or going out) the hardware drops
  *         every word written to CAN_TXBUF, so nothing is written and ERROR
  *         is returned; call again once TBS is 1 or the TI interrupt came.
  * @note   Frame image, byte 0 in bits [7:0] of the first word: FF / RTR /
  *         DLC, then ID.10..ID.3 and ID.2..ID.0 + RTR (standard) or
  *         ID.28..ID.21, ID.20..ID.13, ID.12..ID.5 and ID.4..ID.0 + RTR
  *         (extended), then min(DLC, 8) data bytes, none for a remote frame.
  *         RTR goes into both places. The image is written as
  *         @ref __LL_CAN_FRAME_WORDS() words, 1 to 4.
  * @note   The write pointer is rewound first with the TI write-1-to-clear,
  *         so a pending TI flag is acknowledged here. To count completed
  *         transmissions, read TI before calling this function.
  * @note   The transmission is retried automatically after a lost
  *         arbitration or a bus error; use @ref LL_CAN_RequestAbortTransmit()
  *         to drop a frame that is not acknowledged.
  * @param  CANx CAN instance
  * @param  pMsg pointer to a @ref LL_CAN_MsgTypeDef holding the frame
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the frame is in the transmit buffer and TR is set
  *          - ERROR: the transmit buffer is locked, nothing was written
  */
ErrorStatus LL_CAN_Transmit(CAN_TypeDef *CANx, const LL_CAN_MsgTypeDef *pMsg)
{
  uint8_t  image[CAN_FRAME_BYTES_MAX] = {0U};
  uint32_t offset;
  uint32_t length;
  uint32_t words;
  uint32_t i;

  /* Check the parameters */
  assert_param(IS_LL_CAN_ALL_INSTANCE(CANx));
  assert_param(IS_LL_CAN_IDE(pMsg->IDE));
  assert_param(IS_LL_CAN_RTR(pMsg->RTR));
  assert_param(IS_LL_CAN_DLC(pMsg->DLC));

  if (LL_CAN_IsActiveFlag_TBS(CANx) == 0UL)
  {
    return ERROR;
  }

  /* Payload length: min(DLC, 8), none for a remote frame */
  if (pMsg->RTR != LL_CAN_RTR_DATA)
  {
    length = 0U;
  }
  else
  {
    length = ((pMsg->DLC & 0xFU) > LL_CAN_DLC_MAX) ? LL_CAN_DLC_MAX : (pMsg->DLC & 0xFU);
  }

  /* Byte 0: FF (bit 7), RTR (bit 6), DLC (bits 3:0) */
  image[0] = (uint8_t)(((pMsg->IDE & 0x1U) << 7) | ((pMsg->RTR & 0x1U) << 6) | (pMsg->DLC & 0xFU));

  if (pMsg->IDE == LL_CAN_ID_STD)
  {
    assert_param(IS_LL_CAN_STDID(pMsg->StdId));
    image[1] = (uint8_t)((pMsg->StdId & 0x7F8U) >> 3);
    image[2] = (uint8_t)(((pMsg->StdId & 0x7U) << 5) | ((pMsg->RTR & 0x1U) << 4));
    offset = CAN_HEADER_BYTES_STD;
  }
  else
  {
    assert_param(IS_LL_CAN_EXTID(pMsg->ExtId));
    image[1] = (uint8_t)((pMsg->ExtId & 0x1FE00000U) >> 21);
    image[2] = (uint8_t)((pMsg->ExtId & 0x001FE000U) >> 13);
    image[3] = (uint8_t)((pMsg->ExtId & 0x00001FE0U) >> 5);
    image[4] = (uint8_t)(((pMsg->ExtId & 0x1FU) << 3) | ((pMsg->RTR & 0x1U) << 2));
    offset = CAN_HEADER_BYTES_EXT;
  }

  for (i = 0U; i < length; i++)
  {
    image[offset + i] = pMsg->Data[i];
  }
  words = (offset + length + 3U) / 4U;

  /* Rewind the write pointer (TI write), then append the image word by word */
  LL_CAN_ResetTxBufferPointer(CANx);
  for (i = 0U; i < words; i++)
  {
    LL_CAN_WriteTxBuffer(CANx, __LL_CAN_DATA_WORD(image[4U * i], image[(4U * i) + 1U],
                                                  image[(4U * i) + 2U], image[(4U * i) + 3U]));
  }

  LL_CAN_RequestTransmit(CANx);

  return SUCCESS;
}

/**
  * @brief  Read the oldest frame out of the receive FIFO and acknowledge it.
  * @note   Nothing is read unless RI is set, i.e. unless a whole frame is in
  *         the FIFO; RBS already rises after the first word (manual 25.5.10).
  * @note   Reads exactly @ref __LL_CAN_FRAME_WORDS() words, taken from byte
  *         0 of the frame, then writes 1 to RI: that is the read acknowledge
  *         that decrements CAN_RMC. RI stays set while more frames are
  *         waiting, so "while (LL_CAN_Receive() == SUCCESS)" drains the FIFO.
  * @note   RTR is taken from byte 0; the second copy in the identifier bytes
  *         is not used. Data bytes the frame did not carry read as 0, and so
  *         does the identifier field of the other type.
  * @note   A remote frame is taken to occupy only its 3 or 5 header bytes in
  *         the FIFO, whatever its DLC: no data bytes are received for it
  *         (SJA1000 data sheet: the RTR bit forces the number of data bytes
  *         to 0). The vendor HAL reads DLC data bytes for it as well. Not in
  *         the manual; the CAN examples check it (a remote frame with DLC 8
  *         followed by a data frame must come back unchanged).
  * @param  CANx CAN instance
  * @param  pMsg pointer to a @ref LL_CAN_MsgTypeDef that receives the frame
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: one frame was read and acknowledged
  *          - ERROR: RI is 0, nothing was read
  */
ErrorStatus LL_CAN_Receive(CAN_TypeDef *CANx, LL_CAN_MsgTypeDef *pMsg)
{
  uint32_t word[CAN_FRAME_WORDS_MAX] = {0U};
  uint32_t words;
  uint32_t offset;
  uint32_t length;
  uint32_t index;
  uint32_t i;

  /* Check the parameters */
  assert_param(IS_LL_CAN_ALL_INSTANCE(CANx));

  if (LL_CAN_IsActiveFlag_RI(CANx) == 0UL)
  {
    return ERROR;
  }

  /* Word 0 holds FF / RTR / DLC and tells how many words follow */
  word[0] = LL_CAN_ReadRxBuffer(CANx);
  pMsg->IDE = __LL_CAN_RX_IDE(word[0]);
  pMsg->RTR = __LL_CAN_RX_RTR(word[0]);
  pMsg->DLC = __LL_CAN_RX_DLC(word[0]);
  words = __LL_CAN_FRAME_WORDS(pMsg->IDE, pMsg->RTR, pMsg->DLC);
  for (i = 1U; i < words; i++)
  {
    word[i] = LL_CAN_ReadRxBuffer(CANx);
  }

  /* Read acknowledge: CAN_RMC counts down only here */
  LL_CAN_ClearFlag_RI(CANx);

  if (pMsg->IDE == LL_CAN_ID_STD)
  {
    pMsg->StdId = __LL_CAN_RX_STDID(word[0]);
    pMsg->ExtId = 0U;
    offset = CAN_HEADER_BYTES_STD;
  }
  else
  {
    pMsg->StdId = 0U;
    pMsg->ExtId = __LL_CAN_RX_EXTID(word[0], word[1]);
    offset = CAN_HEADER_BYTES_EXT;
  }

  if (pMsg->RTR != LL_CAN_RTR_DATA)
  {
    length = 0U;
  }
  else
  {
    length = (pMsg->DLC > LL_CAN_DLC_MAX) ? LL_CAN_DLC_MAX : pMsg->DLC;
  }

  for (i = 0U; i < LL_CAN_DLC_MAX; i++)
  {
    index = offset + i;
    pMsg->Data[i] = (i < length) ? (uint8_t)__LL_CAN_DATA_BYTE(word[index / 4U], index) : 0U;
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

/**
  * @}
  */

#endif /* CAN1 || CAN2 */

#endif /* USE_FULL_LL_DRIVER */
