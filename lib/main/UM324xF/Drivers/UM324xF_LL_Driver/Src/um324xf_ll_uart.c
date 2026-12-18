/**
  ******************************************************************************
  * @file    um324xf_ll_uart.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   UART LL module driver.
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
#include "um324xf_ll_uart.h"
#include "um324xf_ll_rcm.h"
#include "um324xf_ll_bus.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (UART1) || defined (UART2) || defined (UART3) || defined (UART4) || defined (UART5) || defined (UART6)

/** @addtogroup UART_LL
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/* Number of USR.BUSY polls LL_UART_Init() makes before it gives up. With the
   loopback on, BUSY only has to wait for the character in progress: one frame
   of the previous configuration (about 37ms at 300 bit/s, 11 bits). */
#ifndef LL_UART_IDLE_TIMEOUT
#define LL_UART_IDLE_TIMEOUT               1000000U
#endif /* LL_UART_IDLE_TIMEOUT */
/* Private macros ------------------------------------------------------------*/
/** @addtogroup UART_LL_Private_Macros
  * @{
  */

/* Highest baud rate for which the 16x divisor still fits: PCLK / 16 with a
   288 MHz bus is 18 MHz; the datasheet claims 10.5 Mbit/s at 204 MHz. */
#define IS_LL_UART_BAUDRATE(__BAUDRATE__)  (((__BAUDRATE__) > 0U) && ((__BAUDRATE__) <= 18000000U))

#define IS_LL_UART_DATAWIDTH(__VALUE__)    (((__VALUE__) == LL_UART_DATAWIDTH_5B) \
                                         || ((__VALUE__) == LL_UART_DATAWIDTH_6B) \
                                         || ((__VALUE__) == LL_UART_DATAWIDTH_7B) \
                                         || ((__VALUE__) == LL_UART_DATAWIDTH_8B))

#define IS_LL_UART_STOPBITS(__VALUE__)     (((__VALUE__) == LL_UART_STOPBITS_1) \
                                         || ((__VALUE__) == LL_UART_STOPBITS_2))

#define IS_LL_UART_PARITY(__VALUE__)       (((__VALUE__) == LL_UART_PARITY_NONE) \
                                         || ((__VALUE__) == LL_UART_PARITY_EVEN) \
                                         || ((__VALUE__) == LL_UART_PARITY_ODD)  \
                                         || ((__VALUE__) == LL_UART_PARITY_STICK_1) \
                                         || ((__VALUE__) == LL_UART_PARITY_STICK_0))

#define IS_LL_UART_HWCONTROL(__VALUE__)    (((__VALUE__) == LL_UART_HWCONTROL_NONE) \
                                         || ((__VALUE__) == LL_UART_HWCONTROL_RTS_CTS))

#define IS_LL_UART_FIFOCONFIG(__VALUE__)   (((__VALUE__) & ~(UART_FCR_FIFOE | UART_FCR_RT | UART_FCR_TET)) == 0U)

/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/

/* Exported functions --------------------------------------------------------*/
/** @addtogroup UART_LL_Exported_Functions
  * @{
  */

/** @addtogroup UART_LL_EF_Init
  * @{
  */

/**
  * @brief  De-initialize UART registers (Registers restored to their default values).
  * @note   Uses the APB peripheral reset of the RCM: the RCM must be unlocked
  *         (LL_RCM_Unlock()) or the reset pulse is silently ignored.
  * @param  UARTx UART Instance
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: UART registers are de-initialized
  *          - ERROR: UART instance is not valid
  */
ErrorStatus LL_UART_DeInit(UART_TypeDef *UARTx)
{
  ErrorStatus status = SUCCESS;

  /* Check the parameters */
  assert_param(IS_UART_INSTANCE(UARTx));

  if (UARTx == UART1)
  {
    LL_APB2_ForceReset(LL_APB2_PERIPH_UART1);
    LL_APB2_ReleaseReset(LL_APB2_PERIPH_UART1);
  }
  else if (UARTx == UART2)
  {
    LL_APB0_ForceReset(LL_APB0_PERIPH_UART2);
    LL_APB0_ReleaseReset(LL_APB0_PERIPH_UART2);
  }
  else if (UARTx == UART3)
  {
    LL_APB1_ForceReset(LL_APB1_PERIPH_UART3);
    LL_APB1_ReleaseReset(LL_APB1_PERIPH_UART3);
  }
  else if (UARTx == UART4)
  {
    LL_APB1_ForceReset(LL_APB1_PERIPH_UART4);
    LL_APB1_ReleaseReset(LL_APB1_PERIPH_UART4);
  }
  else if (UARTx == UART5)
  {
    LL_APB1_ForceReset(LL_APB1_PERIPH_UART5);
    LL_APB1_ReleaseReset(LL_APB1_PERIPH_UART5);
  }
  else if (UARTx == UART6)
  {
    LL_APB1_ForceReset(LL_APB1_PERIPH_UART6);
    LL_APB1_ReleaseReset(LL_APB1_PERIPH_UART6);
  }
  else
  {
    status = ERROR;
  }

  return (status);
}

/**
  * @brief  Return the kernel clock frequency of a UART instance (the APB clock of its bus)
  * @note   UART1 -> PCLK2, UART2 -> PCLK0, UART3..UART6 -> PCLK1, computed from
  *         the RCM registers (LL_RCM_GetUARTClockFreq()).
  * @param  UARTx UART Instance
  * @retval Kernel clock frequency in Hz, 0 for an unknown instance
  */
uint32_t LL_UART_GetPeriphClockFreq(const UART_TypeDef *UARTx)
{
  uint32_t periphclk = 0U;

  if (UARTx == UART1)
  {
    periphclk = LL_RCM_GetUARTClockFreq(LL_RCM_UART1_CLKSOURCE);
  }
  else if (UARTx == UART2)
  {
    periphclk = LL_RCM_GetUARTClockFreq(LL_RCM_UART2_CLKSOURCE);
  }
  else if (UARTx == UART3)
  {
    periphclk = LL_RCM_GetUARTClockFreq(LL_RCM_UART3_CLKSOURCE);
  }
  else if (UARTx == UART4)
  {
    periphclk = LL_RCM_GetUARTClockFreq(LL_RCM_UART4_CLKSOURCE);
  }
  else if (UARTx == UART5)
  {
    periphclk = LL_RCM_GetUARTClockFreq(LL_RCM_UART5_CLKSOURCE);
  }
  else if (UARTx == UART6)
  {
    periphclk = LL_RCM_GetUARTClockFreq(LL_RCM_UART6_CLKSOURCE);
  }
  else
  {
    /* unknown instance: 0 */
  }

  return periphclk;
}

/**
  * @brief  Initialize UART registers according to the specified
  *         parameters in UART_InitStruct.
  * @note   The peripheral clock must be enabled (LL_APBx_EnableClock()) and
  *         the pins configured before. The kernel clock is read from the RCM
  *         registers, so the clock tree must be final.
  * @note   LCR and the divisor are writable only while USR.BUSY = 0. As in
  *         the usual DesignWare UART drivers, the function makes the UART
  *         idle first: interrupts off, internal loopback on (the receiver
  *         sees the internal TX line, not the RX pin, so data or a floating
  *         RX pin cannot keep it busy), both FIFOs flushed, RX data read, then
  *         at most LL_UART_IDLE_TIMEOUT polls of USR.BUSY. The loopback is
  *         off again on return. Pending TX data is discarded.
  * @note   A write dropped anyway (busy-detect interrupt, or LCR read back
  *         wrong) is undone: DLAB off, interrupts off, FIFOs flushed, busy
  *         detect cleared, and the function returns ERROR.
  * @param  UARTx UART Instance
  * @param  UART_InitStruct pointer to a @ref LL_UART_InitTypeDef structure
  *         that contains the configuration information for the specified UART peripheral.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: UART registers are initialized according to UART_InitStruct content
  *          - ERROR: UART still busy after LL_UART_IDLE_TIMEOUT polls, a
  *            configuration write dropped (busy detect), kernel clock
  *            unknown, or resulting divisor out of range
  */
ErrorStatus LL_UART_Init(UART_TypeDef *UARTx, LL_UART_InitTypeDef *UART_InitStruct)
{
  ErrorStatus status = ERROR;
  uint32_t periphclk;
  uint32_t divisor;
  uint32_t timeout = LL_UART_IDLE_TIMEOUT;

  /* Check the parameters */
  assert_param(IS_UART_INSTANCE(UARTx));
  assert_param(IS_LL_UART_BAUDRATE(UART_InitStruct->BaudRate));
  assert_param(IS_LL_UART_DATAWIDTH(UART_InitStruct->DataWidth));
  assert_param(IS_LL_UART_STOPBITS(UART_InitStruct->StopBits));
  assert_param(IS_LL_UART_PARITY(UART_InitStruct->Parity));
  assert_param(IS_LL_UART_HWCONTROL(UART_InitStruct->HardwareFlowControl));
  assert_param(IS_LL_UART_FIFOCONFIG(UART_InitStruct->FIFOConfig));

  /* Clear a busy-detect interrupt left from before (read USR) */
  LL_UART_ClearFlag_BUSY(UARTx);

  periphclk = LL_UART_GetPeriphClockFreq(UARTx);

  if ((periphclk != 0U) && (periphclk != LL_RCM_PERIPH_FREQUENCY_NA) && (UART_InitStruct->BaudRate != 0U))
  {
    divisor = __LL_UART_DIV_INT(periphclk, UART_InitStruct->BaudRate);
    if (__LL_UART_DIV_FRAC(periphclk, UART_InitStruct->BaudRate) >= 64U)
    {
      divisor++;                           /* DLF rounding carry, as in LL_UART_SetBaudRate() */
    }

    /* The rounded integer part must fit the 16-bit DLL:DLH and must not be 0
       (a 0 divisor stops the UART) */
    if ((divisor >= 1U) && (divisor <= 0xFFFFU))
    {
      /* All interrupts off */
      LL_UART_WriteReg(UARTx, IER, 0U);

      /* Loopback on: the receiver sees the internal TX line instead of the
         RX pin, so data on the line cannot keep the UART busy */
      LL_UART_EnableLoopback(UARTx);

      /* FIFOs configured (changing FIFOE resets both) and flushed */
      LL_UART_SetFIFOConfig(UARTx, UART_InitStruct->FIFOConfig);
      LL_UART_RequestTxDataFlush(UARTx, UART_InitStruct->FIFOConfig);
      LL_UART_RequestRxDataFlush(UARTx, UART_InitStruct->FIFOConfig);

      /* Wait for USR.BUSY = 0, bounded; unread RX data can hold BUSY */
      while ((LL_UART_IsBusy(UARTx) != 0U) && (timeout != 0U))
      {
        if (LL_UART_IsActiveFlag_DR(LL_UART_ReadLineStatus(UARTx)) != 0U)
        {
          (void)LL_UART_ReceiveData8(UARTx);
        }
        timeout--;
      }

      if (LL_UART_IsBusy(UARTx) == 0U)
      {
        /* Character format */
        LL_UART_ConfigCharacter(UARTx, UART_InitStruct->DataWidth, UART_InitStruct->Parity, UART_InitStruct->StopBits);

        /* Baud rate: DLF first, then DLL / DLH through DLAB */
        LL_UART_SetBaudRate(UARTx, periphclk, UART_InitStruct->BaudRate);

        /* Flow control */
        LL_UART_SetHWFlowCtrl(UARTx, UART_InitStruct->HardwareFlowControl);

        /* An LCR write while busy is dropped and raises the busy-detect
           interrupt (not maskable, the only one possible with IER = 0); also
           check the LCR value itself */
        if ((LL_UART_GetInterruptID(UARTx) != LL_UART_IID_BUSY) &&
            (READ_BIT(UARTx->LCR, UART_LCR_DLS | UART_LCR_STOP | UART_LCR_PEN | UART_LCR_EPS |
                      UART_LCR_SEPS | UART_LCR_DLAB) ==
             (UART_InitStruct->DataWidth | UART_InitStruct->Parity | UART_InitStruct->StopBits)))
        {
          status = SUCCESS;
        }
      }

      if (status != SUCCESS)
      {
        /* A dropped DLAB write sends DLL / DLH to THR / IER: DLAB off,
           interrupts off, TX FIFO flushed, busy detect cleared */
        CLEAR_BIT(UARTx->LCR, UART_LCR_DLAB);
        LL_UART_WriteReg(UARTx, IER, 0U);
        LL_UART_RequestTxDataFlush(UARTx, UART_InitStruct->FIFOConfig);
        LL_UART_ClearFlag_BUSY(UARTx);
      }

      /* RX FIFO flushed (a character in progress came back through the
         loopback), then loopback off */
      LL_UART_RequestRxDataFlush(UARTx, UART_InitStruct->FIFOConfig);
      LL_UART_DisableLoopback(UARTx);
    }
  }

  return (status);
}

/**
  * @brief  Set each @ref LL_UART_InitTypeDef field to default value.
  * @param  UART_InitStruct Pointer to a @ref LL_UART_InitTypeDef structure
  *                         whose fields will be set to default values.
  * @retval None
  */
void LL_UART_StructInit(LL_UART_InitTypeDef *UART_InitStruct)
{
  /* Set UART_InitStruct fields to default values */
  UART_InitStruct->BaudRate            = 115200U;
  UART_InitStruct->DataWidth           = LL_UART_DATAWIDTH_8B;
  UART_InitStruct->StopBits            = LL_UART_STOPBITS_1;
  UART_InitStruct->Parity              = LL_UART_PARITY_NONE;
  UART_InitStruct->HardwareFlowControl = LL_UART_HWCONTROL_NONE;
  UART_InitStruct->FIFOConfig          = LL_UART_FIFO_CONFIG(LL_UART_FIFO_ENABLE, LL_UART_RXFIFO_TRIG_1, LL_UART_TXFIFO_TRIG_EMPTY);
}

/**
  * @}
  */

/**
  * @}
  */

#endif /* UART1 || UART2 || UART3 || UART4 || UART5 || UART6 */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
