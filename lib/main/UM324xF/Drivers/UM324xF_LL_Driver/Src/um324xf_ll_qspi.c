/**
  ******************************************************************************
  * @file    um324xf_ll_qspi.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   QSPI LL module driver.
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
#include "um324xf_ll_qspi.h"
#include "um324xf_ll_rcm.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (QSPI)

/** @defgroup QSPI_LL QSPI
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/* Private macros ------------------------------------------------------------*/
/** @addtogroup QSPI_LL_Private_Macros
  * @{
  */

#define IS_LL_QSPI_ALL_INSTANCE(__INSTANCE__)     ((__INSTANCE__) == QSPI)

#define IS_LL_QSPI_PRESCALER(__VALUE__)           (((__VALUE__) & ~QSPI_CR_BAUD_Msk) == 0U)

#define IS_LL_QSPI_CLOCK_MODE(__VALUE__)          (((__VALUE__) == LL_QSPI_CLOCK_MODE_0) \
                                                || ((__VALUE__) == LL_QSPI_CLOCK_MODE_1) \
                                                || ((__VALUE__) == LL_QSPI_CLOCK_MODE_2) \
                                                || ((__VALUE__) == LL_QSPI_CLOCK_MODE_3))

#define IS_LL_QSPI_ACCESS_MODE(__VALUE__)         (((__VALUE__) == LL_QSPI_ACCESS_MODE_INDIRECT) \
                                                || ((__VALUE__) == LL_QSPI_ACCESS_MODE_DIRECT) \
                                                || ((__VALUE__) == LL_QSPI_ACCESS_MODE_LEGACY))

#define IS_LL_QSPI_INSTRUCTION_MODE(__VALUE__)    (((__VALUE__) == LL_QSPI_INSTRUCTION_1_LINE) \
                                                || ((__VALUE__) == LL_QSPI_INSTRUCTION_2_LINES) \
                                                || ((__VALUE__) == LL_QSPI_INSTRUCTION_4_LINES))

#define IS_LL_QSPI_INSTRUCTION(__VALUE__)         ((__VALUE__) <= 0xFFU)

#define IS_LL_QSPI_READ_ADDRESS_MODE(__VALUE__)   (((__VALUE__) == LL_QSPI_READ_ADDRESS_1_LINE) \
                                                || ((__VALUE__) == LL_QSPI_READ_ADDRESS_2_LINES) \
                                                || ((__VALUE__) == LL_QSPI_READ_ADDRESS_4_LINES))

#define IS_LL_QSPI_READ_DATA_MODE(__VALUE__)      (((__VALUE__) == LL_QSPI_READ_DATA_1_LINE) \
                                                || ((__VALUE__) == LL_QSPI_READ_DATA_2_LINES) \
                                                || ((__VALUE__) == LL_QSPI_READ_DATA_4_LINES))

#define IS_LL_QSPI_WRITE_ADDRESS_MODE(__VALUE__)  (((__VALUE__) == LL_QSPI_WRITE_ADDRESS_1_LINE) \
                                                || ((__VALUE__) == LL_QSPI_WRITE_ADDRESS_2_LINES) \
                                                || ((__VALUE__) == LL_QSPI_WRITE_ADDRESS_4_LINES))

#define IS_LL_QSPI_WRITE_DATA_MODE(__VALUE__)     (((__VALUE__) == LL_QSPI_WRITE_DATA_1_LINE) \
                                                || ((__VALUE__) == LL_QSPI_WRITE_DATA_2_LINES) \
                                                || ((__VALUE__) == LL_QSPI_WRITE_DATA_4_LINES))

#define IS_LL_QSPI_DUMMY_CYCLES(__VALUE__)        ((__VALUE__) <= LL_QSPI_DUMMY_CYCLES_MAX)

#define IS_LL_QSPI_ADDRESS_SIZE(__VALUE__)        (((__VALUE__) & ~QSPI_DSCR_AD_SIZE_Msk) == 0U)

#define IS_LL_QSPI_PAGE_SIZE(__VALUE__)           ((__VALUE__) <= LL_QSPI_PAGE_SIZE_MAX)

#define IS_LL_QSPI_BLOCK_SIZE(__VALUE__)          (((__VALUE__) & ~QSPI_DSCR_BK_SIZE_Msk) == 0U)

#define IS_LL_QSPI_DELAY(__VALUE__)               ((__VALUE__) <= LL_QSPI_DELAY_MAX)

#define IS_LL_QSPI_READ_CAPTURE_DELAY(__VALUE__)  ((__VALUE__) <= LL_QSPI_READ_CAPTURE_DELAY_MAX)

#define IS_LL_QSPI_SAMPLING_EDGE(__VALUE__)       (((__VALUE__) == LL_QSPI_SAMPLING_EDGE_FALLING) \
                                                || ((__VALUE__) == LL_QSPI_SAMPLING_EDGE_RISING))

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @addtogroup QSPI_LL_Exported_Functions
  * @{
  */

/** @addtogroup QSPI_LL_EF_Init
  * @{
  */

/**
  * @brief  Configure the QSPI controller according to QSPI_InitStruct.
  * @note   The configuration order of the manual is followed: the direct
  *         access controller and the controller enable are dropped first, then
  *         the instruction registers, the device geometry, the chip-select
  *         delays and the read data capture are written, and the prescaler and
  *         the access mode go into QSPI_CR last.
  * @note   The controller is left *disabled*. The manual requires every
  *         static configuration field to be settled before QSPI_CR.EN is set,
  *         because those paths have no metastability protection, so the caller
  *         finishes with @ref LL_QSPI_Enable(). This is the one way the result
  *         differs from the reset state, in which the controller is running.
  * @note   Registers this function does not touch: the mode byte, the SRAM
  *         partition, the DMA sizes, the indirect transfer registers, the
  *         address remap, the write protection, the automatic polling settings
  *         and the interrupt mask. They all have usable reset values and have
  *         their own setters.
  * @param  QSPIx QSPI Instance
  * @param  QSPI_InitStruct pointer to a @ref LL_QSPI_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the registers are initialized
  *          - ERROR: the controller is enabled and not idle, so nothing was
  *            written
  */
ErrorStatus LL_QSPI_Init(QSPI_TypeDef *QSPIx, const LL_QSPI_InitTypeDef *QSPI_InitStruct)
{
  /* Check the parameters */
  assert_param(IS_LL_QSPI_ALL_INSTANCE(QSPIx));
  assert_param(IS_LL_QSPI_PRESCALER(QSPI_InitStruct->ClockPrescaler));
  assert_param(IS_LL_QSPI_CLOCK_MODE(QSPI_InitStruct->ClockMode));
  assert_param(IS_LL_QSPI_ACCESS_MODE(QSPI_InitStruct->AccessMode));
  assert_param(IS_LL_QSPI_INSTRUCTION_MODE(QSPI_InitStruct->InstructionMode));
  assert_param(IS_LL_QSPI_INSTRUCTION(QSPI_InitStruct->ReadInstruction));
  assert_param(IS_LL_QSPI_READ_ADDRESS_MODE(QSPI_InitStruct->ReadAddressMode));
  assert_param(IS_LL_QSPI_READ_DATA_MODE(QSPI_InitStruct->ReadDataMode));
  assert_param(IS_LL_QSPI_DUMMY_CYCLES(QSPI_InitStruct->ReadDummyCycles));
  assert_param(IS_LL_QSPI_INSTRUCTION(QSPI_InitStruct->WriteInstruction));
  assert_param(IS_LL_QSPI_WRITE_ADDRESS_MODE(QSPI_InitStruct->WriteAddressMode));
  assert_param(IS_LL_QSPI_WRITE_DATA_MODE(QSPI_InitStruct->WriteDataMode));
  assert_param(IS_LL_QSPI_DUMMY_CYCLES(QSPI_InitStruct->WriteDummyCycles));
  assert_param(IS_LL_QSPI_ADDRESS_SIZE(QSPI_InitStruct->AddressSize));
  assert_param(IS_LL_QSPI_PAGE_SIZE(QSPI_InitStruct->PageSize));
  assert_param(IS_LL_QSPI_BLOCK_SIZE(QSPI_InitStruct->BlockSize));
  assert_param(IS_LL_QSPI_DELAY(QSPI_InitStruct->ChipSelectStartDelay));
  assert_param(IS_LL_QSPI_DELAY(QSPI_InitStruct->ChipSelectEndDelay));
  assert_param(IS_LL_QSPI_DELAY(QSPI_InitStruct->ChipSelectDeassertDelay));
  assert_param(IS_LL_QSPI_READ_CAPTURE_DELAY(QSPI_InitStruct->ReadCaptureDelay));
  assert_param(IS_LL_QSPI_SAMPLING_EDGE(QSPI_InitStruct->SamplingEdge));

  /* Nothing may be in flight. A controller that is
     still enabled and not idle would lose these writes. */
  if ((LL_QSPI_IsEnabled(QSPIx) != 0UL) && (LL_QSPI_IsActiveFlag_IDLE(QSPIx) == 0UL))
  {
    return ERROR;
  }

  /* Step 2: stop the direct access controller and the controller itself. */
  CLEAR_BIT(QSPIx->CR, QSPI_CR_EN | QSPI_CR_DAC_EN | QSPI_CR_LIM_EN);

  /* Step 3: the two device instruction registers. IMODE lives in QSPI_DRIR but
     is global, so it is written here together with the read instruction.
     MB_EN and DDRM keep their current value; they are not per-instruction. */
  MODIFY_REG(QSPIx->DRIR,
             QSPI_DRIR_RINST | QSPI_DRIR_IMODE | QSPI_DRIR_AD_MODE |
             QSPI_DRIR_DMODE | QSPI_DRIR_DCYC,
             (QSPI_InitStruct->ReadInstruction << QSPI_DRIR_RINST_Pos) |
             QSPI_InitStruct->InstructionMode |
             QSPI_InitStruct->ReadAddressMode |
             QSPI_InitStruct->ReadDataMode |
             (QSPI_InitStruct->ReadDummyCycles << QSPI_DRIR_DCYC_Pos));

  /* WELD keeps its current value, so that a caller who turned the automatic
     WREN off does not silently get it back. */
  MODIFY_REG(QSPIx->DWIR,
             QSPI_DWIR_WINST | QSPI_DWIR_AD_MODE | QSPI_DWIR_DMODE | QSPI_DWIR_DCYC,
             (QSPI_InitStruct->WriteInstruction << QSPI_DWIR_WINST_Pos) |
             QSPI_InitStruct->WriteAddressMode |
             QSPI_InitStruct->WriteDataMode |
             (QSPI_InitStruct->WriteDummyCycles << QSPI_DWIR_DCYC_Pos));

  /* Step 5: device geometry. CS_SIZE is left alone, the AHB decoder that uses
     it is not supported on this chip. */
  MODIFY_REG(QSPIx->DSCR,
             QSPI_DSCR_AD_SIZE | QSPI_DSCR_PA_SIZE | QSPI_DSCR_BK_SIZE,
             QSPI_InitStruct->AddressSize |
             (QSPI_InitStruct->PageSize << QSPI_DSCR_PA_SIZE_Pos) |
             QSPI_InitStruct->BlockSize);

  /* Step 6: chip select timing. */
  WRITE_REG(QSPIx->DDLR,
            (QSPI_InitStruct->ChipSelectStartDelay << QSPI_DDLR_CSSOT_Pos) |
            (QSPI_InitStruct->ChipSelectEndDelay << QSPI_DDLR_CSEOT_Pos) |
            (QSPI_InitStruct->ChipSelectDeassertDelay << QSPI_DDLR_CSDA_Pos));

  /* Step 11: read data capture. MODIFY_REG keeps QSPI_RDCR bit 0, which is
     reserved with a reset value of 1 and which software must write as 1. */
  MODIFY_REG(QSPIx->RDCR, QSPI_RDCR_DLYR | QSPI_RDCR_SMES,
             (QSPI_InitStruct->ReadCaptureDelay << QSPI_RDCR_DLYR_Pos) |
             QSPI_InitStruct->SamplingEdge);

  /* Step 10 and 12, all but the enable: prescaler, clock mode, access mode. */
  MODIFY_REG(QSPIx->CR,
             QSPI_CR_BAUD | QSPI_CR_CPOL | QSPI_CR_CPHA | QSPI_CR_DAC_EN | QSPI_CR_LIM_EN,
             QSPI_InitStruct->ClockPrescaler |
             QSPI_InitStruct->ClockMode |
             QSPI_InitStruct->AccessMode);

  return SUCCESS;
}

/**
  * @brief  Put the QSPI registers back into their reset state.
  * @note   The reset state of this peripheral is not "off": the manual
  *         gives QSPI_CR the reset value 0x80780081, so after this call the
  *         controller is enabled, the direct access controller is enabled and
  *         the prescaler is /32. Bit 31 of that value is the read-only IDLES
  *         flag, so the value written back is 0x00780081, which is also the
  *         value the manual recommends for bringing the controller up.
  * @note   Several other registers also have non-zero reset values, which are
  *         written here rather than zero: QSPI_DRIR 0x00000003,
  *         QSPI_DWIR 0x00000002, QSPI_RDCR 0x00000001 (bit 0 reserved but
  *         written as 1), QSPI_DSCR 0x00101002, QSPI_SPR 0x00000080,
  *         QSPI_TXHR and QSPI_RXHR 1, QSPI_WCR 0x00010005,
  *         QSPI_PER 0xFFFFFFFF, QSPI_IWTWR 0xFFFFFFFF, QSPI_ITARR 0x00000004.
  * @note   Any indirect transfer still running is cancelled first, and the
  *         status bits of QSPI_IRTR and QSPI_IWTR are then acknowledged with
  *         single-bit writes, because those registers must never be
  *         read-modify-written.
  * @note   Write protection is switched off before the two bound registers are
  *         cleared, because they only accept writes while QSPI_WPCR.WP_EN is 0.
  * @param  QSPIx QSPI Instance
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the registers are de-initialized
  *          - ERROR: not applicable
  */
ErrorStatus LL_QSPI_DeInit(QSPI_TypeDef *QSPIx)
{
  /* Check the parameters */
  assert_param(IS_LL_QSPI_ALL_INSTANCE(QSPIx));

  /* Stop everything before touching the configuration */
  CLEAR_BIT(QSPIx->CR, QSPI_CR_EN | QSPI_CR_DAC_EN | QSPI_CR_LIM_EN);

  /* Cancel and acknowledge the indirect controllers */
  WRITE_REG(QSPIx->IRTR, QSPI_IRTR_RDDIS);
  WRITE_REG(QSPIx->IRTR, QSPI_IRTR_RDCS | QSPI_IRTR_SRAMFS);
  WRITE_REG(QSPIx->IWTR, QSPI_IWTR_WR_DIS);
  WRITE_REG(QSPIx->IWTR, QSPI_IWTR_WRCS);

  /* Mask every interrupt and drop everything pending. QSPI_IFR is
     write-1-to-clear, so the mask is written as is. */
  WRITE_REG(QSPIx->IMR, 0x00000000U);
  WRITE_REG(QSPIx->IFR, LL_QSPI_FLAG_ALL);

  /* Write protection: disable first, then clear the bounds */
  WRITE_REG(QSPIx->WPCR, 0x00000000U);
  WRITE_REG(QSPIx->WPLR, 0x00000000U);
  WRITE_REG(QSPIx->WPHR, 0x00000000U);

  /* Indirect transfer description */
  WRITE_REG(QSPIx->IRTWR, 0x00000000U);
  WRITE_REG(QSPIx->IRTSAR, 0x00000000U);
  WRITE_REG(QSPIx->IRTNR, 0x00000000U);
  WRITE_REG(QSPIx->IWTWR, LL_QSPI_IWTWR_RESET_VALUE);
  WRITE_REG(QSPIx->IWTSAR, 0x00000000U);
  WRITE_REG(QSPIx->IWTNR, 0x00000000U);
  WRITE_REG(QSPIx->IATR, 0x00000000U);
  WRITE_REG(QSPIx->ITARR, LL_QSPI_ITARR_RESET_VALUE);

  /* Flash command (STIG) registers */
  WRITE_REG(QSPIx->FCR, 0x00000000U);
  WRITE_REG(QSPIx->FCAR, 0x00000000U);
  WRITE_REG(QSPIx->FCWLR, 0x00000000U);
  WRITE_REG(QSPIx->FCWHR, 0x00000000U);

  /* Device description, timing and the rest */
  WRITE_REG(QSPIx->DRIR, LL_QSPI_DRIR_RESET_VALUE);
  WRITE_REG(QSPIx->DWIR, LL_QSPI_DWIR_RESET_VALUE);
  WRITE_REG(QSPIx->DDLR, 0x00000000U);
  WRITE_REG(QSPIx->RDCR, LL_QSPI_RDCR_RESET_VALUE);
  WRITE_REG(QSPIx->DSCR, LL_QSPI_DSCR_RESET_VALUE);
  WRITE_REG(QSPIx->SPR, LL_QSPI_SPR_RESET_VALUE);
  WRITE_REG(QSPIx->DMACR, 0x00000000U);
  WRITE_REG(QSPIx->RAR, 0x00000000U);
  WRITE_REG(QSPIx->MBR, 0x00000000U);
  WRITE_REG(QSPIx->TXHR, LL_QSPI_TXHR_RESET_VALUE);
  WRITE_REG(QSPIx->RXHR, LL_QSPI_RXHR_RESET_VALUE);
  WRITE_REG(QSPIx->WCR, LL_QSPI_WCR_RESET_VALUE);
  WRITE_REG(QSPIx->PER, LL_QSPI_PER_RESET_VALUE);

  /* Last, because it re-enables the controller and the direct access path */
  WRITE_REG(QSPIx->CR, LL_QSPI_CR_RESET_VALUE);

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_QSPI_InitTypeDef field to a default value.
  * @note   The defaults describe the configuration the controller wakes up in:
  *         the slowest serial clock, mode 0, single-line
  *         read 0x03 and page program 0x02 with no dummy cycles, three address
  *         bytes, 256-byte pages, 64 KB blocks, no added chip-select delay and
  *         no read capture delay. That configuration works with any device;
  *         raise the clock and switch to a quad instruction only once the
  *         device has been identified.
  * @param  QSPI_InitStruct pointer to a @ref LL_QSPI_InitTypeDef structure
  * @retval None
  */
void LL_QSPI_StructInit(LL_QSPI_InitTypeDef *QSPI_InitStruct)
{
  QSPI_InitStruct->ClockPrescaler          = LL_QSPI_BAUDRATEPRESCALER_DIV32;
  QSPI_InitStruct->ClockMode               = LL_QSPI_CLOCK_MODE_0;
  QSPI_InitStruct->AccessMode              = LL_QSPI_ACCESS_MODE_DIRECT;
  QSPI_InitStruct->InstructionMode         = LL_QSPI_INSTRUCTION_1_LINE;
  QSPI_InitStruct->ReadInstruction         = 0x03U;
  QSPI_InitStruct->ReadAddressMode         = LL_QSPI_READ_ADDRESS_1_LINE;
  QSPI_InitStruct->ReadDataMode            = LL_QSPI_READ_DATA_1_LINE;
  QSPI_InitStruct->ReadDummyCycles         = 0U;
  QSPI_InitStruct->WriteInstruction        = 0x02U;
  QSPI_InitStruct->WriteAddressMode        = LL_QSPI_WRITE_ADDRESS_1_LINE;
  QSPI_InitStruct->WriteDataMode           = LL_QSPI_WRITE_DATA_1_LINE;
  QSPI_InitStruct->WriteDummyCycles        = 0U;
  QSPI_InitStruct->AddressSize             = LL_QSPI_ADDRESS_SIZE_3BYTES;
  QSPI_InitStruct->PageSize                = 256U;
  QSPI_InitStruct->BlockSize               = LL_QSPI_BLOCK_SIZE_64KBYTES;
  QSPI_InitStruct->ChipSelectStartDelay    = 0U;
  QSPI_InitStruct->ChipSelectEndDelay      = 0U;
  QSPI_InitStruct->ChipSelectDeassertDelay = 0U;
  QSPI_InitStruct->ReadCaptureDelay        = 0U;
  QSPI_InitStruct->SamplingEdge            = LL_QSPI_SAMPLING_EDGE_FALLING;
}

/**
  * @}
  */

/** @addtogroup QSPI_LL_EF_Get_Freq
  * @{
  */

/**
  * @brief  Return the kernel clock frequency of the QSPI, that is ref_clk.
  * @note   The manual states that the QSPI communication clock comes
  *         from clk_sys_pre, the system clock taken upstream of the AHB
  *         prescaler and optionally sourced from the PLL output.
  *         So ref_clk is SYSCLK, *not* the APB3 clock
  *         that times the register block and not HCLK either: changing the AHB
  *         or APB3 prescaler does not change the serial clock.
  * @note   The vendor HAL structure comment describes the prescaler as being
  *         "based on the AHB clock", which contradicts both the manual and the
  *         note the HAL itself puts on its prescaler constants. The manual is
  *         followed here.
  * @param  QSPIx QSPI Instance
  * @retval ref_clk frequency in Hz, 0 for an unknown instance
  */
uint32_t LL_QSPI_GetKernelClockFreq(const QSPI_TypeDef *QSPIx)
{
  LL_RCM_ClocksTypeDef rcm_clocks;
  uint32_t refclk = 0U;

  /* Check the parameters */
  assert_param(IS_LL_QSPI_ALL_INSTANCE(QSPIx));

  if (IS_LL_QSPI_ALL_INSTANCE(QSPIx))
  {
    LL_RCM_GetSystemClocksFreq(&rcm_clocks);
    refclk = rcm_clocks.SYSCLK_Frequency;
  }

  return refclk;
}

/**
  * @brief  Return the serial clock frequency the controller currently produces.
  * @note   sclk_out = ref_clk / (2 * (BAUD + 1)), so the
  *         range is ref_clk / 2 down to ref_clk / 32. At the maximum system
  *         clock of 288 MHz that is 144 MHz down to 9 MHz; the reset value
  *         BAUD = 0xF gives the slowest setting.
  * @param  QSPIx QSPI Instance
  * @retval sclk_out frequency in Hz, 0 when the kernel clock is unknown
  */
uint32_t LL_QSPI_GetClockFrequency(const QSPI_TypeDef *QSPIx)
{
  uint32_t clockfreq = 0U;
  uint32_t refclk;

  /* Check the parameters */
  assert_param(IS_LL_QSPI_ALL_INSTANCE(QSPIx));

  refclk = LL_QSPI_GetKernelClockFreq(QSPIx);

  if ((refclk != 0U) && (refclk != LL_RCM_PERIPH_FREQUENCY_NA))
  {
    clockfreq = __LL_QSPI_CALC_SCLK_FREQ(refclk, LL_QSPI_GetBaudRatePrescaler(QSPIx));
  }

  return clockfreq;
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

#endif /* defined (QSPI) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
