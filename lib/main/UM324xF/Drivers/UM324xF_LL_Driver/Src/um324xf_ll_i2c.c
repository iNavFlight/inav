/**
  ******************************************************************************
  * @file    um324xf_ll_i2c.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   I2C LL module driver.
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
#include "um324xf_ll_i2c.h"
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

#if defined (I2C1) || defined (I2C2) || defined (I2C3)

/** @defgroup I2C_LL I2C
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @addtogroup I2C_LL_Private_Constants
  * @{
  */

/* Reset values. None of the registers below
   resets to zero, which is why LL_I2C_DeInit() writes them one by one. */
#define I2C_CR_RESET_VALUE                 0x00000065U
#define I2C_TAR_RESET_VALUE                0x00000055U
#define I2C_SAR_RESET_VALUE                0x00000055U
#define I2C_SSSCLHCNT_RESET_VALUE          0x00000028U
#define I2C_SSSCLLCNT_RESET_VALUE          0x0000002FU
#define I2C_FSSCLHCNT_RESET_VALUE          0x00000006U
#define I2C_FSSCLLCNT_RESET_VALUE          0x0000000DU
#define I2C_INTMASK_RESET_VALUE            0x000008FFU
/* EN resets with TX_CMD_BLOCK set, which blocks every master transfer until
   it is cleared again (EN bit 2). */
#define I2C_EN_RESET_VALUE                 0x00000004U
#define I2C_SDAHOLD_RESET_VALUE            0x00000001U
#define I2C_SDASETUP_RESET_VALUE           0x00000064U
#define I2C_ACKGENERALCALL_RESET_VALUE     0x00000001U
#define I2C_FSSPKLEN_RESET_VALUE           0x00000001U
#define I2C_SMBUSCLOCKLOWSEXT_RESET_VALUE  0xFFFFFFFFU
#define I2C_SMBUSCLOCKLOWMEXT_RESET_VALUE  0xFFFFFFFFU
/* The manual gives 0x00000000 above the table and 0xFFFF for the only
   field inside it. The field value is the more specific of the two. */
#define I2C_SMBUSTHIGHMAXIDLECOUNT_RESET_VALUE 0x0000FFFFU
#define I2C_SMBUSINTMASK_RESET_VALUE       0x000001FFU
#define I2C_SMBUSUDIDLSB_RESET_VALUE       0xFFFFFFFFU

/* Protocol minima of the manual, in nanoseconds. */
#define I2C_SS_MIN_SCL_LOW_NS              4700U
#define I2C_SS_MIN_SCL_HIGH_NS             4000U
#define I2C_FS_MIN_SCL_LOW_NS              1300U
#define I2C_FS_MIN_SCL_HIGH_NS             600U
#define I2C_FSP_MIN_SCL_LOW_NS             500U
#define I2C_FSP_MIN_SCL_HIGH_NS            260U

/* Fall time added to the low count: the maximum t_f of the I2C specification
   for each mode. The counter starts when the controller pulls SCL low, not
   when the line has fallen; the Linux DesignWare driver adds t_f as well. */
#define I2C_SS_SCL_FALL_NS                 300U
#define I2C_FS_SCL_FALL_NS                 300U
#define I2C_FSP_SCL_FALL_NS                120U

/* Speed boundaries. */
#define I2C_STANDARD_MODE_MAX_FREQ         100000U
#define I2C_FAST_MODE_MAX_FREQ             400000U

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @addtogroup I2C_LL_Private_Macros
  * @{
  */

#define IS_LL_I2C_ALL_INSTANCE(__INSTANCE__)  (((__INSTANCE__) == I2C1) || \
                                               ((__INSTANCE__) == I2C2) || \
                                               ((__INSTANCE__) == I2C3))

#define IS_LL_I2C_MODE(__VALUE__)             (((__VALUE__) == LL_I2C_MODE_MASTER) || \
                                               ((__VALUE__) == LL_I2C_MODE_SLAVE))

#define IS_LL_I2C_SPEED_MODE(__VALUE__)       (((__VALUE__) == LL_I2C_SPEED_MODE_STANDARD) || \
                                               ((__VALUE__) == LL_I2C_SPEED_MODE_FAST))

#define IS_LL_I2C_CLOCK_SPEED(__VALUE__)      (((__VALUE__) > 0U) && \
                                               ((__VALUE__) <= LL_I2C_MAX_SPEED_FREQ))

#define IS_LL_I2C_ADDRESSING_MODE(__VALUE__)  (((__VALUE__) == LL_I2C_ADDRESSING_MODE_7BIT) || \
                                               ((__VALUE__) == LL_I2C_ADDRESSING_MODE_10BIT))

#define IS_LL_I2C_ADDRESS(__VALUE__)          ((__VALUE__) <= 0x3FFU)

#define IS_LL_I2C_TARGET_MODE(__VALUE__)      (((__VALUE__) == LL_I2C_TARGET_NORMAL) || \
                                               ((__VALUE__) == LL_I2C_TARGET_GENERAL_CALL) || \
                                               ((__VALUE__) == LL_I2C_TARGET_START_BYTE) || \
                                               ((__VALUE__) == LL_I2C_TARGET_SMBUS_QUICK_CMD))

#define IS_LL_I2C_GENERAL_CALL_ACK(__VALUE__) (((__VALUE__) == LL_I2C_GENERAL_CALL_ACK_ENABLE) || \
                                               ((__VALUE__) == LL_I2C_GENERAL_CALL_ACK_DISABLE))

#define IS_LL_I2C_RESTART(__VALUE__)          (((__VALUE__) == LL_I2C_RESTART_ENABLE) || \
                                               ((__VALUE__) == LL_I2C_RESTART_DISABLE))

#define IS_LL_I2C_SPIKE_LENGTH(__VALUE__)     (((__VALUE__) >= 1U) && ((__VALUE__) <= 0xFFU))

#define IS_LL_I2C_SDA_HOLD_TIME(__VALUE__)    ((__VALUE__) <= 0xFFFFU)

#define IS_LL_I2C_FIFO_THRESHOLD(__VALUE__)   ((__VALUE__) <= LL_I2C_FIFO_THRESHOLD_3)

/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/
/** @defgroup I2C_LL_Private_Functions I2C Private Functions
  * @{
  */
static uint32_t I2C_CyclesFromNs(uint32_t PCLK1Freq, uint32_t Nanoseconds);
/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @addtogroup I2C_LL_Exported_Functions
  * @{
  */

/** @addtogroup I2C_LL_EF_Init
  * @{
  */

/**
  * @brief  Number of PCLK1 cycles that covers a duration, rounded up.
  * @note   The product is formed in whole MHz so that it stays inside 32 bits
  *         at the 288 MHz the APB1 bus allows; the truncation costs at most one
  *         cycle. A PCLK1 below 1 MHz yields 0, which the callers reject.
  * @param  PCLK1Freq APB1 clock in Hz
  * @param  Nanoseconds duration to cover
  * @retval Number of cycles
  */
static uint32_t I2C_CyclesFromNs(uint32_t PCLK1Freq, uint32_t Nanoseconds)
{
  return (((PCLK1Freq / 1000000U) * Nanoseconds) + 999U) / 1000U;
}

/**
  * @brief  Return the kernel clock of an I2C instance.
  * @note   I2C1, I2C2 and I2C3 all sit on APB1 (base addresses
  *         and the RCM_APB1CKENR bits the bus module lists), and there is no
  *         clock mux in front of them, so every count in the timing registers
  *         is a PCLK1 cycle. The relevant sections of the manual say "APB1 clock
  *         cycle" in as many words.
  * @param  I2Cx I2C instance
  * @retval PCLK1 frequency in Hz
  */
uint32_t LL_I2C_GetClockFreq(const I2C_TypeDef *I2Cx)
{
  LL_RCM_ClocksTypeDef clocks;

  /* Check the parameters */
  assert_param(IS_LL_I2C_ALL_INSTANCE(I2Cx));
  (void)I2Cx;

  LL_RCM_GetSystemClocksFreq(&clocks);

  return clocks.PCLK1_Frequency;
}

/**
  * @brief  Return the SCL frequency the current counts produce.
  * @note   f_SCL = f_PCLK1 / (HCNT + LCNT), using the pair
  *         of counters the current speed mode selects. The hardware adds a few
  *         internal cycles per half period, so the measured rate is a little
  *         lower than this; the manual's own worked example ignores that.
  * @param  I2Cx I2C instance
  * @retval SCL frequency in Hz, or 0 when the two counts are both 0
  */
uint32_t LL_I2C_GetClockSpeed(const I2C_TypeDef *I2Cx)
{
  uint32_t total;

  /* Check the parameters */
  assert_param(IS_LL_I2C_ALL_INSTANCE(I2Cx));

  if (LL_I2C_GetSpeedMode(I2Cx) == LL_I2C_SPEED_MODE_STANDARD)
  {
    total = LL_I2C_GetStandardModeSCLHighCount(I2Cx) + LL_I2C_GetStandardModeSCLLowCount(I2Cx);
  }
  else
  {
    total = LL_I2C_GetFastModeSCLHighCount(I2Cx) + LL_I2C_GetFastModeSCLLowCount(I2Cx);
  }

  if (total == 0U)
  {
    return 0U;
  }

  return LL_I2C_GetClockFreq(I2Cx) / total;
}

/**
  * @brief  Select the speed mode and compute the SCL counts for a bit rate.
  * @note   The low count covers the protocol minimum low time of the mode plus
  *         the maximum fall time t_f of the I2C specification (300 ns in
  *         standard and fast mode, 120 ns in fast mode plus, as the Linux
  *         DesignWare driver does), the high count is whatever
  *         is left of the period and must still cover the minimum high time,
  *         so the bit rate stays f_PCLK1 / (HCNT + LCNT). The minimum counts
  *         of the manual, LCNT > FSSPKLEN + 7 and HCNT > FSSPKLEN + 5, are
  *         enforced, so FSSPKLEN must already hold its final value.
  * @note   With t_f the period no longer fits at a few low PCLK1 values
  *         (7 MHz at 400 kHz, 16..21 MHz at 1 MHz): the function returns
  *         ERROR there.
  * @note   Write it while the peripheral is disabled.
  * @param  I2Cx I2C instance
  * @param  ClockSpeed Wanted SCL frequency in Hz, at most
  *         @ref LL_I2C_MAX_SPEED_FREQ
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the speed mode and both counts are programmed
  *          - ERROR: PCLK1 is too low or too high for this bit rate, or the
  *            resulting counts break a minimum or do not fit in 16 bits
  */
ErrorStatus LL_I2C_ConfigSpeed(I2C_TypeDef *I2Cx, uint32_t ClockSpeed)
{
  uint32_t pclk1;
  uint32_t total;
  uint32_t lcnt;
  uint32_t hcnt;
  uint32_t min_low_ns;
  uint32_t min_high_ns;
  uint32_t spklen;
  uint32_t min_lcnt;
  uint32_t min_hcnt;

  /* Check the parameters */
  assert_param(IS_LL_I2C_ALL_INSTANCE(I2Cx));
  assert_param(IS_LL_I2C_CLOCK_SPEED(ClockSpeed));

  if ((ClockSpeed == 0U) || (ClockSpeed > LL_I2C_MAX_SPEED_FREQ))
  {
    return ERROR;
  }

  pclk1 = LL_I2C_GetClockFreq(I2Cx);
  if (pclk1 < 1000000U)
  {
    return ERROR;
  }

  if (ClockSpeed <= I2C_STANDARD_MODE_MAX_FREQ)
  {
    min_low_ns  = I2C_SS_MIN_SCL_LOW_NS + I2C_SS_SCL_FALL_NS;
    min_high_ns = I2C_SS_MIN_SCL_HIGH_NS;
  }
  else if (ClockSpeed <= I2C_FAST_MODE_MAX_FREQ)
  {
    min_low_ns  = I2C_FS_MIN_SCL_LOW_NS + I2C_FS_SCL_FALL_NS;
    min_high_ns = I2C_FS_MIN_SCL_HIGH_NS;
  }
  else
  {
    min_low_ns  = I2C_FSP_MIN_SCL_LOW_NS + I2C_FSP_SCL_FALL_NS;
    min_high_ns = I2C_FSP_MIN_SCL_HIGH_NS;
  }

  /* Strictly greater than, so the smallest legal value is
     one more than the sum. */
  spklen   = LL_I2C_GetSpikeLength(I2Cx);
  min_lcnt = spklen + 8U;
  min_hcnt = spklen + 6U;

  total = pclk1 / ClockSpeed;

  lcnt = I2C_CyclesFromNs(pclk1, min_low_ns);
  if (lcnt < min_lcnt)
  {
    lcnt = min_lcnt;
  }

  if (total <= lcnt)
  {
    /* The period is not long enough to hold the low time the protocol asks
       for: PCLK1 is too low for this bit rate. */
    return ERROR;
  }

  hcnt = total - lcnt;

  if (hcnt < I2C_CyclesFromNs(pclk1, min_high_ns))
  {
    return ERROR;
  }
  if (hcnt < min_hcnt)
  {
    return ERROR;
  }
  if ((lcnt > LL_I2C_SCL_COUNT_MAX) || (hcnt > LL_I2C_SCL_COUNT_MAX))
  {
    return ERROR;
  }

  if (ClockSpeed <= I2C_STANDARD_MODE_MAX_FREQ)
  {
    if (hcnt > LL_I2C_SS_SCL_HCNT_MAX)
    {
      return ERROR;
    }
    LL_I2C_SetSpeedMode(I2Cx, LL_I2C_SPEED_MODE_STANDARD);
    LL_I2C_ConfigStandardModeTiming(I2Cx, hcnt, lcnt);
  }
  else
  {
    LL_I2C_SetSpeedMode(I2Cx, LL_I2C_SPEED_MODE_FAST);
    LL_I2C_ConfigFastModeTiming(I2Cx, hcnt, lcnt);
  }

  return SUCCESS;
}

/**
  * @brief  Configure one I2C instance according to I2C_InitStruct.
  * @note   The instance is left disabled: unmask the interrupts that are
  *         wanted, then call @ref LL_I2C_Enable() and poll
  *         @ref LL_I2C_IsEnabledStatus().
  * @note   The function refuses to touch an instance that is still enabled,
  *         because CR, the SCL counts, SDAHOLD and FSSPKLEN are only writable
  *         while it is disabled (see their register descriptions and the
  *         configuration order of the manual).
  * @note   In master mode it also clears EN.TX_CMD_BLOCK, which is set by the
  *         reset value 0x00000004 and would otherwise stop the master from
  *         ever starting a transfer.
  * @note   AddressingMode goes to CR bit 4 for a master and CR bit 3 for a
  *         slave; only the one that matches PeripheralMode is written, the
  *         other is left at its reset value.
  * @note   Every SMBus interrupt source is masked (SMBUSINTMASK = 0) and the
  *         SMBus status is cleared, in either mode. SMBUSINTMASK resets to
  *         0x000001FF, i.e. all nine sources unmasked, and nothing in an I2C
  *         interrupt handler services them; the two clock extension timeouts
  *         are live whenever CR bit 0 (MASTER_MODE) is 1 (SMBUSRAWISR
  *         bits 1:0). The Linux DesignWare I2C driver masks them in its init
  *         for the same reason (i2c_dw_init(), "Mask SMBus interrupts to
  *         block storms").
  *         For SMBus, unmask the sources wanted with
  *         @ref LL_I2C_EnableSMBusIT() after this function.
  * @note   INTMASK bit 14 (@ref LL_I2C_IT_SCL_STUCK_AT_LOW) is cleared too,
  *         in either mode. The manual lists it as reserved, but it reads 1
  *         out of reset on this silicon (board, 2026-10-06), and
  *         LL_I2C_IT_ALL does not cover it. In the DesignWare I2C controller
  *         whose register map this one matches it is the SCL stuck-at-low
  *         interrupt (Zephyr i2c_dw_registers.h); the manual gives no way to
  *         clear it. The other INTMASK bits are left as they are.
  * @param  I2Cx I2C instance
  * @param  I2C_InitStruct pointer to a @ref LL_I2C_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the registers are initialized
  *          - ERROR: the instance is still enabled, or the bit rate cannot be
  *            produced from PCLK1
  */
ErrorStatus LL_I2C_Init(I2C_TypeDef *I2Cx, const LL_I2C_InitTypeDef *I2C_InitStruct)
{
  /* Check the parameters */
  assert_param(IS_LL_I2C_ALL_INSTANCE(I2Cx));
  assert_param(IS_LL_I2C_MODE(I2C_InitStruct->PeripheralMode));
  assert_param(IS_LL_I2C_CLOCK_SPEED(I2C_InitStruct->ClockSpeed));
  assert_param(IS_LL_I2C_ADDRESSING_MODE(I2C_InitStruct->AddressingMode));
  assert_param(IS_LL_I2C_ADDRESS(I2C_InitStruct->OwnAddress));
  assert_param(IS_LL_I2C_ADDRESS(I2C_InitStruct->TargetAddress));
  assert_param(IS_LL_I2C_TARGET_MODE(I2C_InitStruct->TargetMode));
  assert_param(IS_LL_I2C_GENERAL_CALL_ACK(I2C_InitStruct->GeneralCallAck));
  assert_param(IS_LL_I2C_RESTART(I2C_InitStruct->Restart));
  assert_param(IS_LL_I2C_SPIKE_LENGTH(I2C_InitStruct->SpikeLength));
  assert_param(IS_LL_I2C_SDA_HOLD_TIME(I2C_InitStruct->SDATxHoldTime));
  assert_param(IS_LL_I2C_FIFO_THRESHOLD(I2C_InitStruct->TxFIFOThreshold));
  assert_param(IS_LL_I2C_FIFO_THRESHOLD(I2C_InitStruct->RxFIFOThreshold));

  if (LL_I2C_IsEnabledStatus(I2Cx) != 0UL)
  {
    return ERROR;
  }

  /* SMBus interrupts: all unmasked at reset (SMBUSINTMASK 0x000001FF) and
     serviced by no I2C handler. Mask them and drop anything pending, as the
     Linux DesignWare I2C driver does in its init. */
  LL_I2C_DisableSMBusIT(I2Cx, LL_I2C_SMBUS_IT_ALL);
  LL_I2C_ClearSMBusFlag(I2Cx, LL_I2C_SMBUS_FLAG_ALL);

  /* INTMASK bit 14: not in the manual, set out of reset on this silicon and
     outside LL_I2C_IT_ALL. SCL stuck-at-low in the DesignWare controller. */
  LL_I2C_DisableIT(I2Cx, LL_I2C_IT_SCL_STUCK_AT_LOW);

  /* Spike filter first: it raises the minimum SCL counts, so LL_I2C_ConfigSpeed()
     has to see its final value. */
  LL_I2C_SetSpikeLength(I2Cx, I2C_InitStruct->SpikeLength);
  LL_I2C_SetSDATxHoldTime(I2Cx, I2C_InitStruct->SDATxHoldTime);

  /* Role and address format */
  LL_I2C_SetMode(I2Cx, I2C_InitStruct->PeripheralMode);

  if (I2C_InitStruct->PeripheralMode == LL_I2C_MODE_MASTER)
  {
    LL_I2C_SetMasterAddressingMode(I2Cx, I2C_InitStruct->AddressingMode);
    LL_I2C_ConfigTarget(I2Cx, I2C_InitStruct->TargetAddress, I2C_InitStruct->TargetMode);

    if (LL_I2C_ConfigSpeed(I2Cx, I2C_InitStruct->ClockSpeed) != SUCCESS)
    {
      return ERROR;
    }

    /* Reset value 0x00000004 blocks every master transfer until this goes */
    LL_I2C_DisableTxCommandBlock(I2Cx);
  }
  else
  {
    LL_I2C_SetSlaveAddressingMode(I2Cx, I2C_InitStruct->AddressingMode);
    LL_I2C_SetOwnAddress(I2Cx, I2C_InitStruct->OwnAddress);
  }

  /* RESTART permission and general call acknowledge */
  MODIFY_REG(I2Cx->CR, I2C_CR_RESTART_EN, I2C_InitStruct->Restart);
  MODIFY_REG(I2Cx->ACKGENERALCALL, I2C_ACKGENERALCALL_ACK_GEN_CALL, I2C_InitStruct->GeneralCallAck);

  /* FIFO watermarks */
  LL_I2C_SetTXFIFOThreshold(I2Cx, I2C_InitStruct->TxFIFOThreshold);
  LL_I2C_SetRXFIFOThreshold(I2Cx, I2C_InitStruct->RxFIFOThreshold);

  return SUCCESS;
}

/**
  * @brief  Put one I2C instance back into its reset state.
  * @note   The registers are written with the values the manual lists,
  *         which for most of them is not zero. DATACMD is deliberately left
  *         alone: writing it is not a configuration change, it pushes a
  *         command into the TX FIFO.
  * @note   The status registers cannot be written, so the pending flags are
  *         dropped by reading CLR and CLRSMBUSISR is written with every bit
  *         instead; the SMBus set is write-1-to-clear.
  * @note   This resets the instance registers only. Use
  *         LL_APB1_ForceReset(LL_APB1_PERIPH_I2Cx) followed by
  *         LL_APB1_ReleaseReset() for a real peripheral reset.
  * @param  I2Cx I2C instance
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the instance is de-initialized
  *          - ERROR: not applicable
  */
ErrorStatus LL_I2C_DeInit(I2C_TypeDef *I2Cx)
{
  /* Check the parameters */
  assert_param(IS_LL_I2C_ALL_INSTANCE(I2Cx));

  /* Stop the peripheral first; everything below needs it disabled */
  LL_I2C_Disable(I2Cx);

  /* Drop whatever is pending. CLRTXABRT first: only reading it releases the
     TX FIFO from the flush state a previous abort left it in; reading CLR
     clears the flag but not the flush (seen on the board, 2026-10-05). */
  LL_I2C_ClearFlag_TX_ABRT(I2Cx);
  LL_I2C_ClearFlag_ALL(I2Cx);
  LL_I2C_ClearSMBusFlag(I2Cx, LL_I2C_SMBUS_FLAG_ALL);

  WRITE_REG(I2Cx->CR, I2C_CR_RESET_VALUE);
  WRITE_REG(I2Cx->TAR, I2C_TAR_RESET_VALUE);
  WRITE_REG(I2Cx->SAR, I2C_SAR_RESET_VALUE);
  WRITE_REG(I2Cx->SSSCLHCNT, I2C_SSSCLHCNT_RESET_VALUE);
  WRITE_REG(I2Cx->SSSCLLCNT, I2C_SSSCLLCNT_RESET_VALUE);
  WRITE_REG(I2Cx->FSSCLHCNT, I2C_FSSCLHCNT_RESET_VALUE);
  WRITE_REG(I2Cx->FSSCLLCNT, I2C_FSSCLLCNT_RESET_VALUE);
  /* The manual's value: leaves bit 14 (LL_I2C_IT_SCL_STUCK_AT_LOW) at 0,
     although the silicon resets it to 1 */
  WRITE_REG(I2Cx->INTMASK, I2C_INTMASK_RESET_VALUE);
  WRITE_REG(I2Cx->RXTL, 0x00000000U);
  WRITE_REG(I2Cx->TXTL, 0x00000000U);
  WRITE_REG(I2Cx->SDAHOLD, I2C_SDAHOLD_RESET_VALUE);
  WRITE_REG(I2Cx->SLVDATANACKONLY, 0x00000000U);
  WRITE_REG(I2Cx->DMACR, 0x00000000U);
  WRITE_REG(I2Cx->DMATDLR, 0x00000000U);
  WRITE_REG(I2Cx->DMARDLR, 0x00000000U);
  WRITE_REG(I2Cx->SDASETUP, I2C_SDASETUP_RESET_VALUE);
  WRITE_REG(I2Cx->ACKGENERALCALL, I2C_ACKGENERALCALL_RESET_VALUE);
  WRITE_REG(I2Cx->FSSPKLEN, I2C_FSSPKLEN_RESET_VALUE);
  WRITE_REG(I2Cx->SMBUSCLOCKLOWSEXT, I2C_SMBUSCLOCKLOWSEXT_RESET_VALUE);
  WRITE_REG(I2Cx->SMBUSCLOCKLOWMEXT, I2C_SMBUSCLOCKLOWMEXT_RESET_VALUE);
  WRITE_REG(I2Cx->SMBUSTHIGHMAXIDLECOUNT, I2C_SMBUSTHIGHMAXIDLECOUNT_RESET_VALUE);
  WRITE_REG(I2Cx->SMBUSINTMASK, I2C_SMBUSINTMASK_RESET_VALUE);
  WRITE_REG(I2Cx->SMBUSUDIDLSB, I2C_SMBUSUDIDLSB_RESET_VALUE);

  /* Last, because it carries TX_CMD_BLOCK and the enable bit */
  WRITE_REG(I2Cx->EN, I2C_EN_RESET_VALUE);

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_I2C_InitTypeDef field to a default value.
  * @note   The defaults describe a 100 kHz 7-bit master with RESTART allowed
  *         and both FIFO watermarks at 0, which is the configuration
  *         the manual walks through.
  * @note   Two of the defaults deliberately differ from the reset state: the
  *         speed mode of a 100 kHz master is standard while CR resets to fast,
  *         and @ref LL_I2C_Init() clears TX_CMD_BLOCK, which the reset value of
  *         EN sets.
  * @param  I2C_InitStruct pointer to a @ref LL_I2C_InitTypeDef structure
  * @retval None
  */
void LL_I2C_StructInit(LL_I2C_InitTypeDef *I2C_InitStruct)
{
  I2C_InitStruct->PeripheralMode  = LL_I2C_MODE_MASTER;
  I2C_InitStruct->ClockSpeed      = I2C_STANDARD_MODE_MAX_FREQ;
  I2C_InitStruct->AddressingMode  = LL_I2C_ADDRESSING_MODE_7BIT;
  I2C_InitStruct->OwnAddress      = I2C_SAR_RESET_VALUE;
  I2C_InitStruct->TargetAddress   = I2C_TAR_RESET_VALUE;
  I2C_InitStruct->TargetMode      = LL_I2C_TARGET_NORMAL;
  I2C_InitStruct->GeneralCallAck  = LL_I2C_GENERAL_CALL_ACK_ENABLE;
  I2C_InitStruct->Restart         = LL_I2C_RESTART_ENABLE;
  I2C_InitStruct->SpikeLength     = I2C_FSSPKLEN_RESET_VALUE;
  I2C_InitStruct->SDATxHoldTime   = I2C_SDAHOLD_RESET_VALUE;
  I2C_InitStruct->TxFIFOThreshold = LL_I2C_FIFO_THRESHOLD_0;
  I2C_InitStruct->RxFIFOThreshold = LL_I2C_FIFO_THRESHOLD_0;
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

#endif /* defined (I2C1) || defined (I2C2) || defined (I2C3) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
