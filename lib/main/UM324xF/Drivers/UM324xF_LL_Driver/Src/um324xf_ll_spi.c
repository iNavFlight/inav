/**
  ******************************************************************************
  * @file    um324xf_ll_spi.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   SPI LL module driver.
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
#include "um324xf_ll_spi.h"
#include "um324xf_ll_rcm.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (SPI1) || defined (SPI2) || defined (SPI3) || defined (SPI4)

/** @addtogroup SPI_LL
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @addtogroup SPI_LL_Private_Constants
  * @{
  */

/* Reset values of the writable registers. Four of
   them are not zero: SPI_CCTL is 0x00000700 (SPILEN = 0x7, i.e. 8-bit
   characters), SPI_SPBRG is 2, SPI_RXDNR and SPI_TXDNR are 1 and SPI_SCSR is
   0xFF (every chip select released). SPI_CSTAT (0x00000001), SPI_INTSTAT and
   SPI_MINTSTAT are read-only, and writing SPI_TXREG would push a character
   into the TXFIFO, so LL_SPI_DeInit() writes none of those four. */
#define SPI_GCTL_RESET_VALUE               0x00000000U
#define SPI_CCTL_RESET_VALUE               0x00000700U
#define SPI_INTEN_RESET_VALUE              0x00000000U
#define SPI_SPBRG_RESET_VALUE              0x00000002U
#define SPI_RXDNR_RESET_VALUE              0x00000001U
#define SPI_TXDNR_RESET_VALUE              0x00000001U

/* The manual gives the register-level reset value of SPI_SCSR as 0xFF
   while the CS0 field row of the same table says 0x1. 0xFF is the one that
   matches an active-low output with nothing selected, and it is what this
   driver restores. */
#define SPI_SCSR_RESET_VALUE               0x000000FFU

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @addtogroup SPI_LL_Private_Macros
  * @{
  */

#define IS_LL_SPI_MODE(__VALUE__)            (((__VALUE__) == LL_SPI_MODE_SLAVE) \
                                           || ((__VALUE__) == LL_SPI_MODE_MASTER))

/* LL_SPI_SIMPLEX_TX and LL_SPI_SIMPLEX_RX share the encoding of
   LL_SPI_FULL_DUPLEX (a simplex link is a full-duplex
   configuration whose unused pin stays a GPIO), so they are covered by the
   first comparison. */
#define IS_LL_SPI_DIRECTION(__VALUE__)       (((__VALUE__) == LL_SPI_FULL_DUPLEX)     \
                                           || ((__VALUE__) == LL_SPI_HALF_DUPLEX_RX)  \
                                           || ((__VALUE__) == LL_SPI_HALF_DUPLEX_TX))

/* SPILEN holds "length - 1" and every value in 0..31 is legal,
   so the check is a range check, not a list. */
#define IS_LL_SPI_DATAWIDTH(__VALUE__)       (((__VALUE__) & ~SPI_CCTL_SPILEN_Msk) == 0U)

#define IS_LL_SPI_STANDARD(__VALUE__)        (((__VALUE__) == LL_SPI_STANDARD_MOTOROLA) \
                                           || ((__VALUE__) == LL_SPI_STANDARD_TI))

#define IS_LL_SPI_POLARITY(__VALUE__)        (((__VALUE__) == LL_SPI_POLARITY_LOW) \
                                           || ((__VALUE__) == LL_SPI_POLARITY_HIGH))

#define IS_LL_SPI_PHASE(__VALUE__)           (((__VALUE__) == LL_SPI_PHASE_1EDGE) \
                                           || ((__VALUE__) == LL_SPI_PHASE_2EDGE))

#define IS_LL_SPI_BIT_ORDER(__VALUE__)       (((__VALUE__) == LL_SPI_MSB_FIRST) \
                                           || ((__VALUE__) == LL_SPI_LSB_FIRST))

#define IS_LL_SPI_NSS(__VALUE__)             (((__VALUE__) == LL_SPI_NSS_SOFT) \
                                           || ((__VALUE__) == LL_SPI_NSS_HARD_OUTPUT))

#define IS_LL_SPI_TX_FIFO_TH(__VALUE__)      (((__VALUE__) == LL_SPI_TX_FIFO_TH_1) \
                                           || ((__VALUE__) == LL_SPI_TX_FIFO_TH_4) \
                                           || ((__VALUE__) == LL_SPI_TX_FIFO_TH_8))

#define IS_LL_SPI_RX_FIFO_TH(__VALUE__)      (((__VALUE__) == LL_SPI_RX_FIFO_TH_1) \
                                           || ((__VALUE__) == LL_SPI_RX_FIFO_TH_4) \
                                           || ((__VALUE__) == LL_SPI_RX_FIFO_TH_8))

#define IS_LL_SPI_STITCH(__VALUE__)          (((__VALUE__) == LL_SPI_STITCH_DISABLE) \
                                           || ((__VALUE__) == LL_SPI_STITCH_ENABLE))

#define IS_LL_SPI_SLAVE_TX_EDGE(__VALUE__)   (((__VALUE__) == LL_SPI_SLAVE_TX_EDGE_SCLK) \
                                           || ((__VALUE__) == LL_SPI_SLAVE_TX_EDGE_PCLK))

#define IS_LL_SPI_MASTER_RX_EDGE(__VALUE__)  (((__VALUE__) == LL_SPI_MASTER_RX_EDGE_NORMAL) \
                                           || ((__VALUE__) == LL_SPI_MASTER_RX_EDGE_DELAYED))

/* 0 is allowed: it tells LL_SPI_Init() to leave SPI_SPBRG alone, which is what
   a slave wants - the divider is a master-mode register. */
#define IS_LL_SPI_BAUDRATE(__VALUE__)        (((__VALUE__) == 0U) \
                                           || ((__VALUE__) >= LL_SPI_BAUDRATE_MIN_AT))

/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/

/* Exported functions --------------------------------------------------------*/
/** @addtogroup SPI_LL_Exported_Functions
  * @{
  */

/** @addtogroup SPI_LL_EF_Init
  * @{
  */

/**
  * @brief  Return the kernel clock frequency of an SPI instance (the APB clock
  *         of the bus it sits on)
  * @note   SPI1 hangs off APB1 and runs from PCLK1; SPI2, SPI3 and SPI4 hang
  *         off APB2 and run from PCLK2 (um324xf_ll_bus.h, the manual's
  *         base addresses). There is no clock mux and no kernel-clock divider
  *         in front of the block: fPCLK is what SPI_SPBRG divides.
  * @note   Do not confuse this with the DMA mapping - SPI1 is an APB1
  *         peripheral but its DMA requests are on DMA2.
  * @param  SPIx SPI Instance
  * @retval Kernel clock frequency in Hz, 0 for an unknown instance
  */
uint32_t LL_SPI_GetPeriphClockFreq(const SPI_TypeDef *SPIx)
{
  LL_RCM_ClocksTypeDef rcm_clocks;
  uint32_t periphclk = 0U;

  /* Check the parameters */
  assert_param(IS_SPI_ALL_INSTANCE(SPIx));

  if (IS_SPI_ALL_INSTANCE(SPIx))
  {
    LL_RCM_GetSystemClocksFreq(&rcm_clocks);

    if (SPIx == SPI1)
    {
      periphclk = rcm_clocks.PCLK1_Frequency;
    }
    else
    {
      periphclk = rcm_clocks.PCLK2_Frequency;
    }
  }

  return periphclk;
}

/**
  * @brief  Return the SCLK frequency the interface currently produces
  * @note   Master mode only: fSCLK = fPCLK / SPBRG. In
  *         slave mode SCLK comes from the external master and SPI_SPBRG is
  *         not used, so the frequency is not observable from the registers.
  * @param  SPIx SPI Instance
  * @retval SCLK frequency in Hz, 0 in slave mode, when SPI_SPBRG holds 0 or 1
  *         (both ignored by the hardware) or when the kernel clock is unknown
  */
uint32_t LL_SPI_GetClockFrequency(const SPI_TypeDef *SPIx)
{
  uint32_t clockfreq = 0U;
  uint32_t periphclk;
  uint32_t prescaler;

  /* Check the parameters */
  assert_param(IS_SPI_ALL_INSTANCE(SPIx));

  if (LL_SPI_GetMode(SPIx) == LL_SPI_MODE_MASTER)
  {
    periphclk = LL_SPI_GetPeriphClockFreq(SPIx);
    prescaler = LL_SPI_GetBaudRatePrescaler(SPIx);

    if ((periphclk != 0U) && (periphclk != LL_RCM_PERIPH_FREQUENCY_NA))
    {
      clockfreq = __LL_SPI_CALC_BAUDRATE(periphclk, prescaler);
    }
  }

  return clockfreq;
}

/**
  * @brief  De-initialize SPI registers (registers restored to their reset values)
  * @note   The reset values come from the manual: SPI_GCTL = 0x00000000,
  *         SPI_CCTL = 0x00000700 (8-bit characters, not 0), SPI_INTEN = 0,
  *         SPI_SPBRG = 2, SPI_RXDNR = 1, SPI_TXDNR = 1 and SPI_SCSR = 0xFF.
  *         SPI_CSTAT (0x00000001), SPI_INTSTAT and SPI_MINTSTAT are read-only
  *         and SPI_TXREG would push a character into the TXFIFO, so none of
  *         them is written; the flags are dropped through SPI_INTCLR instead.
  * @note   SPI_GCTL is cleared first, which disables the block and throws away
  *         whatever is still in the FIFOs. Drain the
  *         RXFIFO and wait for LL_SPI_IsActiveFlag_TXEPT() before calling this
  *         on a live link.
  * @note   An alternative that also resets the FIFO pointers is the APB
  *         peripheral reset - LL_APB1_ForceReset(LL_APB1_PERIPH_SPI1) for SPI1
  *         and LL_APB2_ForceReset(LL_APB2_PERIPH_SPIx) for SPI2..SPI4 in
  *         um324xf_ll_bus.h - which needs the RCM to be unlocked.
  * @param  SPIx SPI Instance
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: SPI registers are de-initialized
  *          - ERROR: SPI instance is not valid
  */
ErrorStatus LL_SPI_DeInit(SPI_TypeDef *SPIx)
{
  /* Check the parameters */
  assert_param(IS_SPI_ALL_INSTANCE(SPIx));

  if (IS_SPI_ALL_INSTANCE(SPIx) == 0)
  {
    return ERROR;
  }

  /* SPI_GCTL first: this disables the block, stops the transmitter and the
     receiver, closes the interrupt gate and gives the FIFOs back to the CPU */
  WRITE_REG(SPIx->GCTL, SPI_GCTL_RESET_VALUE);

  /* Mask the eight sources, then drop whatever they had already latched */
  WRITE_REG(SPIx->INTEN, SPI_INTEN_RESET_VALUE);
  WRITE_REG(SPIx->INTCLR, SPI_INTCLR_ALL);

  /* Back to Motorola mode 0, MSB first, 8-bit characters, no stitching */
  WRITE_REG(SPIx->CCTL, SPI_CCTL_RESET_VALUE);

  /* Divider 2, one character in each direction, no slave selected */
  WRITE_REG(SPIx->SPBRG, SPI_SPBRG_RESET_VALUE);
  WRITE_REG(SPIx->RXDNR, SPI_RXDNR_RESET_VALUE);
  WRITE_REG(SPIx->TXDNR, SPI_TXDNR_RESET_VALUE);
  WRITE_REG(SPIx->SCSR, SPI_SCSR_RESET_VALUE);

  return SUCCESS;
}

/**
  * @brief  Initialize SPI registers according to the specified parameters in
  *         SPI_InitStruct
  * @note   The peripheral clock must be enabled and the pins configured
  *         before - LL_APB1_EnableClock(LL_APB1_PERIPH_SPI1) for SPI1,
  *         LL_APB2_EnableClock(LL_APB2_PERIPH_SPIx) for SPI2..SPI4.
  * @note   Follows the register order of step 1 of the manual's configuration procedure: SPI_GCTL, then
  *         SPI_CCTL, then SPI_SPBRG, then SPI_INTCLR, but with the peripheral
  *         still disabled: the manual's step 1B sets GCTL.EN together with MM
  *         and TXEN, before CCTL and SPBRG; this function writes the format
  *         first and leaves EN to the caller. The interrupt configuration (step 1F), the
  *         character counts (step 1G), the chip select (step 1H) and the start
  *         bits (step 1B / 2) are left to the caller, so this function touches
  *         neither SPI_INTEN nor SPI_SCSR, SPI_RXDNR, SPI_TXDNR, GCTL.EN,
  *         GCTL.TXEN, GCTL.RXEN, GCTL.INT_EN and GCTL.DMAMODE.
  * @note   It does write SPI_INTCLR = 0xFF, which is step 1E of the same flow:
  *         SPI_INTSTAT is not cleared by a reset of the configuration
  *         registers and a stale flag would fire as soon as the gate opens.
  * @note   BaudRate is in Hz and master mode only. The divider is rounded up,
  *         so the SCLK actually produced is never faster than requested; the
  *         residual error is reported by LL_SPI_GetClockFrequency(). A
  *         BaudRate of 0 leaves SPI_SPBRG untouched, which is what a slave
  *         wants.
  * @param  SPIx SPI Instance
  * @param  SPI_InitStruct pointer to a @ref LL_SPI_InitTypeDef structure that
  *         contains the configuration information for the specified SPI peripheral.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: SPI registers are initialized according to SPI_InitStruct content
  *          - ERROR: the instance is not valid, the peripheral is still
  *            enabled, the kernel clock is unknown, or the requested baud rate
  *            needs a divider outside 2..65535 (faster than fPCLK / 2 or
  *            slower than fPCLK / 65535)
  */
ErrorStatus LL_SPI_Init(SPI_TypeDef *SPIx, const LL_SPI_InitTypeDef *SPI_InitStruct)
{
  uint32_t periphclk;
  uint32_t prescaler = 0U;

  /* Check the parameters */
  assert_param(IS_SPI_ALL_INSTANCE(SPIx));
  assert_param(IS_LL_SPI_MODE(SPI_InitStruct->Mode));
  assert_param(IS_LL_SPI_DIRECTION(SPI_InitStruct->TransferDirection));
  assert_param(IS_LL_SPI_DATAWIDTH(SPI_InitStruct->DataWidth));
  assert_param(IS_LL_SPI_STANDARD(SPI_InitStruct->Standard));
  assert_param(IS_LL_SPI_POLARITY(SPI_InitStruct->ClockPolarity));
  assert_param(IS_LL_SPI_PHASE(SPI_InitStruct->ClockPhase));
  assert_param(IS_LL_SPI_BIT_ORDER(SPI_InitStruct->BitOrder));
  assert_param(IS_LL_SPI_NSS(SPI_InitStruct->NSS));
  assert_param(IS_LL_SPI_BAUDRATE(SPI_InitStruct->BaudRate));
  assert_param(IS_LL_SPI_TX_FIFO_TH(SPI_InitStruct->TransmitFIFOThreshold));
  assert_param(IS_LL_SPI_RX_FIFO_TH(SPI_InitStruct->ReceiveFIFOThreshold));
  assert_param(IS_LL_SPI_STITCH(SPI_InitStruct->TransmitStitch));
  assert_param(IS_LL_SPI_STITCH(SPI_InitStruct->ReceiveStitch));
  assert_param(IS_LL_SPI_SLAVE_TX_EDGE(SPI_InitStruct->SlaveTransmitEdge));
  assert_param(IS_LL_SPI_MASTER_RX_EDGE(SPI_InitStruct->MasterReceiveEdge));

  if (IS_SPI_ALL_INSTANCE(SPIx) == 0)
  {
    return ERROR;
  }

  /* The format is programmed with GCTL.EN = 0 (the manual's step 1B would
     set EN first; enabling is left to the caller) */
  if (LL_SPI_IsEnabled(SPIx) != 0U)
  {
    return ERROR;
  }

  /* The divider is a master-mode register; work it out and
     reject an impossible request before any register is touched */
  if ((SPI_InitStruct->Mode == LL_SPI_MODE_MASTER) && (SPI_InitStruct->BaudRate != 0U))
  {
    periphclk = LL_SPI_GetPeriphClockFreq(SPIx);

    if ((periphclk == 0U) || (periphclk == LL_RCM_PERIPH_FREQUENCY_NA))
    {
      return ERROR;
    }

    prescaler = __LL_SPI_CALC_PRESCALER(periphclk, SPI_InitStruct->BaudRate);

    /* fSCLK <= fPCLK / 2 in master mode, and SPI_SPBRG is 16 bits wide */
    if ((prescaler < LL_SPI_PRESCALER_MIN) || (prescaler > LL_SPI_PRESCALER_MAX))
    {
      return ERROR;
    }
  }

  /* Step 1B: the global control register, without the start bits */
  MODIFY_REG(SPIx->GCTL, SPI_GCTL_INIT_MASK,
             SPI_InitStruct->Mode | SPI_InitStruct->TransferDirection |
             SPI_InitStruct->NSS | SPI_InitStruct->TransmitFIFOThreshold |
             SPI_InitStruct->ReceiveFIFOThreshold);

  /* Step 1C: frame timing and data format */
  MODIFY_REG(SPIx->CCTL, SPI_CCTL_INIT_MASK,
             SPI_InitStruct->Standard | SPI_InitStruct->ClockPolarity |
             SPI_InitStruct->ClockPhase | SPI_InitStruct->BitOrder |
             SPI_InitStruct->DataWidth | SPI_InitStruct->SlaveTransmitEdge |
             SPI_InitStruct->MasterReceiveEdge |
             ((SPI_InitStruct->TransmitStitch == LL_SPI_STITCH_ENABLE) ? SPI_CCTL_TX_STITCH : 0U) |
             ((SPI_InitStruct->ReceiveStitch == LL_SPI_STITCH_ENABLE) ? SPI_CCTL_RX_STITCH : 0U));

  /* Step 1D: the SCLK divider */
  if (prescaler != 0U)
  {
    LL_SPI_SetBaudRatePrescaler(SPIx, prescaler);
  }

  /* Step 1E: drop the stale interrupt flags */
  LL_SPI_ClearFlag_ALL(SPIx);

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_SPI_InitTypeDef field to default value.
  * @note   The defaults describe a full-duplex Motorola mode 0 master, MSB
  *         first, 8-bit characters, software chip select and a 1 MHz SCLK.
  *         That is not the reset state of the registers: SPI_GCTL resets to
  *         slave mode and SPI_SPBRG to 2, which on a 168 MHz APB bus would be
  *         an 84 MHz SCLK.
  * @param  SPI_InitStruct pointer to a @ref LL_SPI_InitTypeDef structure whose
  *         fields will be set to default values.
  * @retval None
  */
void LL_SPI_StructInit(LL_SPI_InitTypeDef *SPI_InitStruct)
{
  /* Set SPI_InitStruct fields to default values */
  SPI_InitStruct->Mode                  = LL_SPI_MODE_MASTER;
  SPI_InitStruct->TransferDirection     = LL_SPI_FULL_DUPLEX;
  SPI_InitStruct->DataWidth             = LL_SPI_DATAWIDTH_8BIT;
  SPI_InitStruct->Standard              = LL_SPI_STANDARD_MOTOROLA;
  SPI_InitStruct->ClockPolarity         = LL_SPI_POLARITY_LOW;
  SPI_InitStruct->ClockPhase            = LL_SPI_PHASE_1EDGE;
  SPI_InitStruct->BitOrder              = LL_SPI_MSB_FIRST;
  SPI_InitStruct->NSS                   = LL_SPI_NSS_SOFT;
  SPI_InitStruct->BaudRate              = 1000000U;
  SPI_InitStruct->TransmitFIFOThreshold = LL_SPI_TX_FIFO_TH_1;
  SPI_InitStruct->ReceiveFIFOThreshold  = LL_SPI_RX_FIFO_TH_1;
  SPI_InitStruct->TransmitStitch        = LL_SPI_STITCH_DISABLE;
  SPI_InitStruct->ReceiveStitch         = LL_SPI_STITCH_DISABLE;
  SPI_InitStruct->SlaveTransmitEdge     = LL_SPI_SLAVE_TX_EDGE_SCLK;
  SPI_InitStruct->MasterReceiveEdge     = LL_SPI_MASTER_RX_EDGE_NORMAL;
}

/**
  * @}
  */

/**
  * @}
  */

#endif /* SPI1 || SPI2 || SPI3 || SPI4 */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
