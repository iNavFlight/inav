/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_uart.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of UART LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL UART driver contains a set of generic APIs that can be used to
    configure the UART1..UART6 instances of the UM324xF:
      (+) Baud rate with fractional divisor (DLF / DLL / DLH)
      (+) Character format (5..8 bits, 9-bit mode, stop bits, parity), break
      (+) FIFO control (write-only FCR handled through a caller-held value)
      (+) Data register access, status (USR, LSR snapshot, MSR)
      (+) Interrupt enables and interrupt identification (IIR)
      (+) Modem control: auto flow control, RTS, loopback, DMA, IrDA
      (+) 9-bit address matching (RAR / TAR / LCRE)
      (+) Init / DeInit / StructInit functions (USE_FULL_LL_DRIVER)

    [..]
    UM324xF specifics:
      (+) The UART is a 16550-compatible register file with extensions
          (USR at 0x7C, TFL / RFL, DLF at 0xC0, RAR / TAR / LCRE); RBR / THR /
          DLL share offset 0x00, DLH / IER offset 0x04, IIR / FCR offset 0x08.
      (+) Kernel clock: each instance runs from the APB bus it sits on and
          the instances are spread over three buses (UART1 -> PCLK2,
          UART2 -> PCLK0, UART3..UART6 -> PCLK1). LL_UART_SetBaudRate()
          therefore takes the clock as a parameter; LL_RCM_GetUARTClockFreq()
          returns the right one. Measured on silicon for UART1: dividing APB2
          by 2 doubles the frame time, dividing APB0 or APB1 changes nothing.
      (+) Baud rate: baud = fCLK / (16 x (DLL:DLH + DLF / 64)), DLF 6 bits,
          written BEFORE DLL / DLH. The formula printed in the manual uses
          "x 64" where "x 16" is meant. The driver rounds the divisor to the
          nearest 1/64: DLF = round(4 x (fCLK mod (16 x baud)) / baud), with
          a carry into DLL:DLH when DLF rounds up to 64.
      (+) Measured on silicon (UART1, PCLK2 = 288 MHz, 200 frames timed in
          loopback): DLL = 156 with DLF = 0 / 16 / 32 / 48 / 63 gives
          32000 x (156 + DLF / 64) CPU cycles within 13 cycles, so the
          DLF / 64 scaling holds; DLL = 19, DLF = 34 (921600 bit/s) gives
          625427 for 625000. A DLF written alone after DLL / DLH takes effect
          at once as well; the driver keeps the manual's order.
      (+) LCR is writable only while the UART is idle (USR.BUSY = 0); a write
          while busy is dropped and raises the busy-detect interrupt
          (IIR.IID = 0111). IER has no enable bit for it, so it cannot be
          masked in the UART, and reading IIR does not clear it: only a read
          of USR does (LL_UART_ClearFlag_BUSY()). Every UART interrupt handler
          must handle LL_UART_IID_BUSY, or the interrupt stays pending.
          Measured: USR.BUSY is 1 while a character is sent AND while
          received data sits unread in RBR / the RX FIFO, and an LCR write in
          either case is dropped; IIR reads 0xC7 on two reads in a row and
          0xC1 after one USR read.
      (+) LCRE (9-bit mode, address match, transmit mode) is also writable
          only while the UART is idle, but a write while busy is dropped
          WITHOUT a busy-detect interrupt (measured: LCRE reads back
          unchanged, IIR = 0xC1). Configure the 9-bit mode right after
          LL_UART_Init(), with the RX FIFO empty and nothing being sent, and
          read LCRE back if in doubt.
          LL_UART_Init() makes the UART idle first (internal loopback on,
          FIFOs flushed, bounded wait for USR.BUSY = 0, as the usual
          DesignWare UART drivers do), checks for a dropped write and returns
          ERROR instead of waiting forever. Measured with the standard
          library's UART_Init(), which runs the same sequence: called while
          12 characters were queued it returned SUCCESS after about one
          frame, with unread RX data after about 520 CPU cycles.
      (+) IIR is cleared by reading; LSR error bits are cleared by reading LSR
          (and PE / FE / BI also by reading RBR): read LSR once and test the
          snapshot with the LL_UART_IsActiveFlag_x(snapshot) functions.
      (+) FCR is write-only: build the value with LL_UART_FIFO_CONFIG() and
          keep it; every FCR write takes it as parameter.
      (+) LSR.THRE changes meaning with PTIME: use USR.TFNF / USR.TFE.
          Measured: with PTIME = 1 and the FIFOs on, THRE = 1 with the TX FIFO
          full and 0 once it is empty, as the manual says.
      (+) FIFO depth 16 (measured: 17 writes go in before USR.TFNF = 0, one
          goes straight to the shift register; TFL reads 16). A full RX FIFO
          keeps its 16 oldest characters, the next ones are lost and LSR.OE
          is set. Every LSR read clears OE, PE, FE, BI, so a loop polling
          LSR.TEMT (LL_UART_IsActiveFlag_TC()) also eats an overrun.
      (+) The RX timeout interrupt (IIR.IID = 1100) fires 4 frames after the
          last stop bit (measured 3.97 frames) and the count starts again
          after each RBR read.
      (+) A received break sets LSR.BI, FE and RFE and puts one 0 character
          in the RX FIFO (measured in loopback).
      (+) FIFOs disabled (LL_UART_FIFO_DISABLE, 16450 mode): one-byte RBR and
          THR, the FCR trigger levels do nothing, and there is no RX timeout
          interrupt (the manual ties it to the FIFOs). USR TFNF / TFE / RFNE /
          RFF are FIFO status flags: the IP documentation defines them for
          the FIFOs only ("only valid when FIFO_STAT == YES"), not for
          FCR.FIFOE = 0, so they are not used in this mode (measured: USR.TFE
          stays 1 while THR holds a character and USR.RFNE stays 0 with a
          character in RBR). LSR is defined
          for both modes: DR = a character in RBR or the RX FIFO, THRE
          (PTIME = 0) = THR or TX FIFO empty "regardless of FIFO's being
          implemented/enabled or not". Poll a line status snapshot: LSR.DR
          before reading RBR, LSR.THRE before writing THR (as the Linux
          8250_dw and Zephyr ns16550 drivers do; they use USR only for BUSY,
          or for the FIFO flags with the FIFOs always on). A received byte
          must be read within one frame (87us at 115200) or the next one
          overruns it.
      (+) USART7 / USART8 and LPUART are different IPs and have their own
          modules.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_UART_H
#define UM324XF_LL_UART_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (UART1) || defined (UART2) || defined (UART3) || defined (UART4) || defined (UART5) || defined (UART6)

/** @defgroup UART_LL UART
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/* Private macros ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup UART_LL_Private_Macros UART Private Macros
  * @{
  */
/**
  * @}
  */
#endif /*USE_FULL_LL_DRIVER*/

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup UART_LL_ES_INIT UART Exported Init structures
  * @{
  */

/**
  * @brief LL UART Init Structure definition
  */
typedef struct
{
  uint32_t BaudRate;                  /*!< This field defines expected Usart communication baud rate.

                                           This feature can be modified afterwards using unitary function @ref LL_UART_SetBaudRate().*/

  uint32_t DataWidth;                 /*!< Specifies the number of data bits transmitted or received in a frame.
                                           This parameter can be a value of @ref UART_LL_EC_DATAWIDTH.

                                           This feature can be modified afterwards using unitary function @ref LL_UART_SetDataWidth().*/

  uint32_t StopBits;                  /*!< Specifies the number of stop bits transmitted.
                                           This parameter can be a value of @ref UART_LL_EC_STOPBITS.

                                           This feature can be modified afterwards using unitary function @ref LL_UART_SetStopBitsLength().*/

  uint32_t Parity;                    /*!< Specifies the parity mode.
                                           This parameter can be a value of @ref UART_LL_EC_PARITY.

                                           This feature can be modified afterwards using unitary function @ref LL_UART_SetParity().*/

  uint32_t HardwareFlowControl;       /*!< Specifies whether the hardware flow control mode is enabled or disabled.
                                           This parameter can be a value of @ref UART_LL_EC_HWCONTROL.

                                           This feature can be modified afterwards using unitary function @ref LL_UART_SetHWFlowCtrl().*/

  uint32_t FIFOConfig;                /*!< FCR value built with @ref LL_UART_FIFO_CONFIG (FIFO enable and trigger levels).

                                           This feature can be modified afterwards using unitary function @ref LL_UART_SetFIFOConfig().*/

} LL_UART_InitTypeDef;

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/* Exported constants --------------------------------------------------------*/
/** @defgroup UART_LL_Exported_Constants UART Exported Constants
  * @{
  */

/** @defgroup UART_LL_EC_GET_FLAG Get Flags Defines
  * @brief    Flags defines which can be used with LL_UART_ReadReg function
  * @{
  */
#define LL_UART_LSR_DR                     UART_LSR_DR          /*!< Data ready flag */
#define LL_UART_LSR_OE                     UART_LSR_OE          /*!< Overrun error flag */
#define LL_UART_LSR_PE                     UART_LSR_PE          /*!< Parity error flag */
#define LL_UART_LSR_FE                     UART_LSR_FE          /*!< Framing error flag */
#define LL_UART_LSR_BI                     UART_LSR_BI          /*!< Break interrupt flag */
#define LL_UART_LSR_THRE                   UART_LSR_THRE        /*!< Transmit holding register empty flag (meaning depends on PTIME) */
#define LL_UART_LSR_TEMT                   UART_LSR_TEMT        /*!< Transmitter empty flag */
#define LL_UART_LSR_RFE                    UART_LSR_RFE         /*!< Receive FIFO error flag */
#define LL_UART_LSR_ADDR_RCVD              UART_LSR_ADDR_RCVD   /*!< Address received flag */
#define LL_UART_USR_BUSY                   UART_USR_BUSY        /*!< UART busy flag */
#define LL_UART_USR_TFNF                   UART_USR_TFNF        /*!< Transmit FIFO not full flag */
#define LL_UART_USR_TFE                    UART_USR_TFE         /*!< Transmit FIFO empty flag */
#define LL_UART_USR_RFNE                   UART_USR_RFNE        /*!< Receive FIFO not empty flag */
#define LL_UART_USR_RFF                    UART_USR_RFF         /*!< Receive FIFO full flag */
/**
  * @}
  */

/** @defgroup UART_LL_EC_IT IT Defines
  * @brief    IT defines which can be used with LL_UART_ReadReg and  LL_UART_WriteReg functions
  * @{
  */
#define LL_UART_IER_ERBFI                  UART_IER_ERBFI       /*!< Received data available interrupt enable */
#define LL_UART_IER_ETBEI                  UART_IER_ETBEI       /*!< Transmit holding register empty interrupt enable */
#define LL_UART_IER_ELSI                   UART_IER_ELSI        /*!< Receiver line status interrupt enable */
#define LL_UART_IER_PTIME                  UART_IER_PTIME       /*!< Programmable THRE interrupt mode enable */
/**
  * @}
  */

/** @defgroup UART_LL_EC_DATAWIDTH Datawidth
  * @{
  */
#define LL_UART_DATAWIDTH_5B               0x00000000U                        /*!< 5 bits word length */
#define LL_UART_DATAWIDTH_6B               UART_LCR_DLS_0                     /*!< 6 bits word length */
#define LL_UART_DATAWIDTH_7B               UART_LCR_DLS_1                     /*!< 7 bits word length */
#define LL_UART_DATAWIDTH_8B               (UART_LCR_DLS_1 | UART_LCR_DLS_0)  /*!< 8 bits word length (reset value) */
/**
  * @}
  */

/** @defgroup UART_LL_EC_STOPBITS Stop Bits
  * @note   LCR.STOP = 1 means 1.5 stop bits with a 5-bit character and 2 stop bits otherwise.
  * @{
  */
#define LL_UART_STOPBITS_1                 0x00000000U          /*!< 1 stop bit */
#define LL_UART_STOPBITS_1_5               UART_LCR_STOP        /*!< 1.5 stop bits (5-bit characters only) */
#define LL_UART_STOPBITS_2                 UART_LCR_STOP        /*!< 2 stop bits (6, 7 and 8-bit characters) */
/**
  * @}
  */

/** @defgroup UART_LL_EC_PARITY Parity Control
  * @{
  */
#define LL_UART_PARITY_NONE                0x00000000U                                       /*!< Parity control disabled */
#define LL_UART_PARITY_ODD                 UART_LCR_PEN                                      /*!< Parity control enabled and Odd Parity is selected */
#define LL_UART_PARITY_EVEN                (UART_LCR_PEN | UART_LCR_EPS)                     /*!< Parity control enabled and Even Parity is selected */
#define LL_UART_PARITY_STICK_1             (UART_LCR_PEN | UART_LCR_SEPS)                    /*!< Parity bit forced to 1 */
#define LL_UART_PARITY_STICK_0             (UART_LCR_PEN | UART_LCR_EPS | UART_LCR_SEPS)     /*!< Parity bit forced to 0 */
/**
  * @}
  */

/** @defgroup UART_LL_EC_HWCONTROL Hardware Control
  * @{
  */
#define LL_UART_HWCONTROL_NONE             0x00000000U          /*!< CTS and RTS hardware flow control disabled */
#define LL_UART_HWCONTROL_RTS_CTS          UART_MCR_AFCE        /*!< Auto flow control (RTS and CTS) enabled */
/**
  * @}
  */

/** @defgroup UART_LL_EC_RXFIFO_TRIG Receive FIFO trigger level
  * @{
  */
#define LL_UART_RXFIFO_TRIG_1              (0x0U << UART_FCR_RT_Pos)   /*!< RX interrupt with 1 character */
#define LL_UART_RXFIFO_TRIG_4              (0x1U << UART_FCR_RT_Pos)   /*!< RX interrupt with 4 characters */
#define LL_UART_RXFIFO_TRIG_8              (0x2U << UART_FCR_RT_Pos)   /*!< RX interrupt with 8 characters */
#define LL_UART_RXFIFO_TRIG_14             (0x3U << UART_FCR_RT_Pos)   /*!< RX interrupt with 14 characters */
/**
  * @}
  */

/** @defgroup UART_LL_EC_TXFIFO_TRIG Transmit FIFO trigger level
  * @{
  */
#define LL_UART_TXFIFO_TRIG_EMPTY          (0x0U << UART_FCR_TET_Pos)  /*!< TX interrupt when the FIFO is empty */
#define LL_UART_TXFIFO_TRIG_2              (0x1U << UART_FCR_TET_Pos)  /*!< TX interrupt with 2 characters or less */
#define LL_UART_TXFIFO_TRIG_4              (0x2U << UART_FCR_TET_Pos)  /*!< TX interrupt with 4 characters or less */
#define LL_UART_TXFIFO_TRIG_8              (0x3U << UART_FCR_TET_Pos)  /*!< TX interrupt with 8 characters or less */
/**
  * @}
  */

/** @defgroup UART_LL_EC_FIFO FIFO
  * @{
  */
#define LL_UART_FIFO_DISABLE               0x00000000U          /*!< FIFOs disabled (16450 mode) */
#define LL_UART_FIFO_ENABLE                UART_FCR_FIFOE       /*!< FIFOs enabled */
#define LL_UART_FIFO_DEPTH                 16U                  /*!< TX and RX FIFO depth */
/**
  * @}
  */

/** @defgroup UART_LL_EC_IID Interrupt identification
  * @{
  */
#define LL_UART_IID_NONE                   (0x1U << UART_IIR_IID_Pos)  /*!< No interrupt pending */
#define LL_UART_IID_TXE                    (0x2U << UART_IIR_IID_Pos)  /*!< Transmit FIFO at or below its trigger level */
#define LL_UART_IID_RXNE                   (0x4U << UART_IIR_IID_Pos)  /*!< Receive FIFO at or above its trigger level */
#define LL_UART_IID_LINE                   (0x6U << UART_IIR_IID_Pos)  /*!< Receiver line status (OE / PE / FE / BI) */
#define LL_UART_IID_BUSY                   (0x7U << UART_IIR_IID_Pos)  /*!< Busy detect: LCR written while busy */
#define LL_UART_IID_TIMEOUT                (0xCU << UART_IIR_IID_Pos)  /*!< Character timeout: data in the RX FIFO not read for 4 frames */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup UART_LL_Exported_Macros UART Exported Macros
  * @{
  */

/** @defgroup UART_LL_EM_WRITE_READ Common Write and read registers Macros
  * @{
  */

/**
  * @brief  Write a value in UART register
  * @param  __INSTANCE__ UART Instance
  * @param  __REG__ Register to be written
  * @param  __VALUE__ Value to be written in the register
  * @retval None
  */
#define LL_UART_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG(__INSTANCE__->__REG__, (__VALUE__))

/**
  * @brief  Read a value in UART register
  * @param  __INSTANCE__ UART Instance
  * @param  __REG__ Register to be read
  * @retval Register value
  */
#define LL_UART_ReadReg(__INSTANCE__, __REG__) READ_REG(__INSTANCE__->__REG__)
/**
  * @}
  */

/** @defgroup UART_LL_EM_Exported_Macros_Helper Exported_Macros_Helper
  * @{
  */

/**
  * @brief  Build a value for the write-only FCR register
  * @note   FCR cannot be read back: keep the value and pass it to every function
  *         that writes FCR (LL_UART_SetFIFOConfig(), LL_UART_RequestRxDataFlush(),
  *         LL_UART_RequestTxDataFlush()).
  * @param  __FIFO__ @ref LL_UART_FIFO_ENABLE or @ref LL_UART_FIFO_DISABLE
  * @param  __RXTRIG__ One of @ref UART_LL_EC_RXFIFO_TRIG
  * @param  __TXTRIG__ One of @ref UART_LL_EC_TXFIFO_TRIG
  * @retval FCR value
  */
#define LL_UART_FIFO_CONFIG(__FIFO__, __RXTRIG__, __TXTRIG__) ((__FIFO__) | (__RXTRIG__) | (__TXTRIG__))

/**
  * @brief  Compute the integer part of the baud rate divisor
  * @param  __PERIPHCLK__ UART kernel clock frequency (Hz)
  * @param  __BAUDRATE__ Baud rate
  * @retval DLL:DLH value
  */
#define __LL_UART_DIV_INT(__PERIPHCLK__, __BAUDRATE__) ((__PERIPHCLK__) / ((__BAUDRATE__) * 16U))

/**
  * @brief  Compute the fractional part of the baud rate divisor (DLF, 1/64 units, rounded)
  * @note   round(64 x rem / (16 x baud)) = round(4 x rem / baud), rem = fCLK mod (16 x baud).
  * @note   The result is 64 when rounding carries: the divisor is then
  *         __LL_UART_DIV_INT() + 1 with DLF = 0. LL_UART_SetBaudRate() and
  *         LL_UART_Init() handle that.
  * @param  __PERIPHCLK__ UART kernel clock frequency (Hz)
  * @param  __BAUDRATE__ Baud rate
  * @retval DLF value (0..64)
  */
#define __LL_UART_DIV_FRAC(__PERIPHCLK__, __BAUDRATE__) \
  (((((__PERIPHCLK__) % ((__BAUDRATE__) * 16U)) * 4U) + ((__BAUDRATE__) / 2U)) / (__BAUDRATE__))

/**
  * @}
  */

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup UART_LL_Exported_Functions UART Exported Functions
  * @{
  */

/** @defgroup UART_LL_EF_Configuration Configuration functions
  * @{
  */

/**
  * @brief  Check if the UART is idle: LCR (and the divisor) may only be written when it is
  * @rmtoll USR          BUSY          LL_UART_IsBusy
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsBusy(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->USR, UART_USR_BUSY) == UART_USR_BUSY) ? 1UL : 0UL);
}

/**
  * @brief  Set Word length (number of data bits in a frame)
  * @note   Only while the UART is idle (LL_UART_IsBusy() == 0). 9-bit frames
  *         are enabled separately with LL_UART_Enable9BitMode().
  * @rmtoll LCR          DLS           LL_UART_SetDataWidth
  * @param  UARTx UART Instance
  * @param  DataWidth This parameter can be one of the following values:
  *         @arg @ref LL_UART_DATAWIDTH_5B
  *         @arg @ref LL_UART_DATAWIDTH_6B
  *         @arg @ref LL_UART_DATAWIDTH_7B
  *         @arg @ref LL_UART_DATAWIDTH_8B
  * @retval None
  */
__STATIC_INLINE void LL_UART_SetDataWidth(UART_TypeDef *UARTx, uint32_t DataWidth)
{
  MODIFY_REG(UARTx->LCR, UART_LCR_DLS, DataWidth);
}

/**
  * @brief  Return Word length
  * @rmtoll LCR          DLS           LL_UART_GetDataWidth
  * @param  UARTx UART Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_UART_DATAWIDTH_5B
  *         @arg @ref LL_UART_DATAWIDTH_6B
  *         @arg @ref LL_UART_DATAWIDTH_7B
  *         @arg @ref LL_UART_DATAWIDTH_8B
  */
__STATIC_INLINE uint32_t LL_UART_GetDataWidth(const UART_TypeDef *UARTx)
{
  return (uint32_t)(READ_BIT(UARTx->LCR, UART_LCR_DLS));
}

/**
  * @brief  Set the length of the stop bits
  * @note   Only while the UART is idle.
  * @rmtoll LCR          STOP          LL_UART_SetStopBitsLength
  * @param  UARTx UART Instance
  * @param  StopBits This parameter can be one of the following values:
  *         @arg @ref LL_UART_STOPBITS_1
  *         @arg @ref LL_UART_STOPBITS_1_5
  *         @arg @ref LL_UART_STOPBITS_2
  * @retval None
  */
__STATIC_INLINE void LL_UART_SetStopBitsLength(UART_TypeDef *UARTx, uint32_t StopBits)
{
  MODIFY_REG(UARTx->LCR, UART_LCR_STOP, StopBits);
}

/**
  * @brief  Retrieve the length of the stop bits
  * @rmtoll LCR          STOP          LL_UART_GetStopBitsLength
  * @param  UARTx UART Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_UART_STOPBITS_1
  *         @arg @ref LL_UART_STOPBITS_2 (= @ref LL_UART_STOPBITS_1_5 with 5-bit characters)
  */
__STATIC_INLINE uint32_t LL_UART_GetStopBitsLength(const UART_TypeDef *UARTx)
{
  return (uint32_t)(READ_BIT(UARTx->LCR, UART_LCR_STOP));
}

/**
  * @brief  Configure Parity (enabled / disabled and parity mode if enabled)
  * @note   Only while the UART is idle.
  * @rmtoll LCR          PEN           LL_UART_SetParity\n
  *         LCR          EPS           LL_UART_SetParity\n
  *         LCR          SEPS          LL_UART_SetParity
  * @param  UARTx UART Instance
  * @param  Parity This parameter can be one of the following values:
  *         @arg @ref LL_UART_PARITY_NONE
  *         @arg @ref LL_UART_PARITY_EVEN
  *         @arg @ref LL_UART_PARITY_ODD
  *         @arg @ref LL_UART_PARITY_STICK_1
  *         @arg @ref LL_UART_PARITY_STICK_0
  * @retval None
  */
__STATIC_INLINE void LL_UART_SetParity(UART_TypeDef *UARTx, uint32_t Parity)
{
  MODIFY_REG(UARTx->LCR, UART_LCR_PEN | UART_LCR_EPS | UART_LCR_SEPS, Parity);
}

/**
  * @brief  Return Parity configuration
  * @rmtoll LCR          PEN           LL_UART_GetParity\n
  *         LCR          EPS           LL_UART_GetParity\n
  *         LCR          SEPS          LL_UART_GetParity
  * @param  UARTx UART Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_UART_PARITY_NONE
  *         @arg @ref LL_UART_PARITY_EVEN
  *         @arg @ref LL_UART_PARITY_ODD
  *         @arg @ref LL_UART_PARITY_STICK_1
  *         @arg @ref LL_UART_PARITY_STICK_0
  */
__STATIC_INLINE uint32_t LL_UART_GetParity(const UART_TypeDef *UARTx)
{
  return (uint32_t)(READ_BIT(UARTx->LCR, UART_LCR_PEN | UART_LCR_EPS | UART_LCR_SEPS));
}

/**
  * @brief  Configure Character frame format (Datawidth, Parity control, Stop Bits)
  * @note   Only while the UART is idle.
  * @rmtoll LCR          DLS           LL_UART_ConfigCharacter\n
  *         LCR          STOP          LL_UART_ConfigCharacter\n
  *         LCR          PEN           LL_UART_ConfigCharacter\n
  *         LCR          EPS           LL_UART_ConfigCharacter\n
  *         LCR          SEPS          LL_UART_ConfigCharacter
  * @param  UARTx UART Instance
  * @param  DataWidth This parameter can be one of the following values:
  *         @arg @ref LL_UART_DATAWIDTH_5B
  *         @arg @ref LL_UART_DATAWIDTH_6B
  *         @arg @ref LL_UART_DATAWIDTH_7B
  *         @arg @ref LL_UART_DATAWIDTH_8B
  * @param  Parity This parameter can be one of the following values:
  *         @arg @ref LL_UART_PARITY_NONE
  *         @arg @ref LL_UART_PARITY_EVEN
  *         @arg @ref LL_UART_PARITY_ODD
  *         @arg @ref LL_UART_PARITY_STICK_1
  *         @arg @ref LL_UART_PARITY_STICK_0
  * @param  StopBits This parameter can be one of the following values:
  *         @arg @ref LL_UART_STOPBITS_1
  *         @arg @ref LL_UART_STOPBITS_1_5
  *         @arg @ref LL_UART_STOPBITS_2
  * @retval None
  */
__STATIC_INLINE void LL_UART_ConfigCharacter(UART_TypeDef *UARTx, uint32_t DataWidth, uint32_t Parity, uint32_t StopBits)
{
  MODIFY_REG(UARTx->LCR, UART_LCR_DLS | UART_LCR_STOP | UART_LCR_PEN | UART_LCR_EPS | UART_LCR_SEPS,
             DataWidth | Parity | StopBits);
}

/**
  * @brief  Configure the baud rate (fractional divisor)
  * @note   Only while the UART is idle. DLF is written before DLL / DLH as the
  *         manual requires (a DLF written afterwards also takes effect at
  *         once, measured). The rounding of the fractional part may carry into
  *         the integer part; that case is handled.
  * @note   The DLF / 64 scaling is confirmed on silicon (see the header).
  * @note   No range check: the rounded integer part must be 1..0xFFFF, or
  *         DLL:DLH is written as 0 (UART stopped). LL_UART_Init() checks it.
  * @rmtoll DLF          DLF           LL_UART_SetBaudRate\n
  *         LCR          DLAB          LL_UART_SetBaudRate\n
  *         DLL          DLL           LL_UART_SetBaudRate\n
  *         DLH          DLH           LL_UART_SetBaudRate
  * @param  UARTx UART Instance
  * @param  PeriphClk Kernel clock of the instance in Hz (see LL_RCM_GetUARTClockFreq())
  * @param  BaudRate Baud Rate
  * @retval None
  */
__STATIC_INLINE void LL_UART_SetBaudRate(UART_TypeDef *UARTx, uint32_t PeriphClk, uint32_t BaudRate)
{
  uint32_t intdiv = __LL_UART_DIV_INT(PeriphClk, BaudRate);
  uint32_t frac   = __LL_UART_DIV_FRAC(PeriphClk, BaudRate);

  if (frac >= 64U)
  {
    frac = 0U;
    intdiv++;
  }

  WRITE_REG(UARTx->DLF, frac & UART_DLF_DLF);
  SET_BIT(UARTx->LCR, UART_LCR_DLAB);
  WRITE_REG(UARTx->DLL, intdiv & UART_DLL_DLL);
  WRITE_REG(UARTx->DLH, (intdiv >> 8U) & UART_DLH_DLH);
  CLEAR_BIT(UARTx->LCR, UART_LCR_DLAB);
}

/**
  * @brief  Return current baud rate value, according to the divisor registers
  * @note   Toggles LCR.DLAB to read DLL / DLH: only while the UART is idle.
  * @rmtoll DLF          DLF           LL_UART_GetBaudRate\n
  *         LCR          DLAB          LL_UART_GetBaudRate\n
  *         DLL          DLL           LL_UART_GetBaudRate\n
  *         DLH          DLH           LL_UART_GetBaudRate
  * @param  UARTx UART Instance
  * @param  PeriphClk Kernel clock of the instance in Hz
  * @retval Baud Rate (rounded down), or 0 when the divisor is 0
  */
__STATIC_INLINE uint32_t LL_UART_GetBaudRate(UART_TypeDef *UARTx, uint32_t PeriphClk)
{
  uint32_t intdiv;
  uint32_t div64;

  SET_BIT(UARTx->LCR, UART_LCR_DLAB);
  intdiv = ((READ_BIT(UARTx->DLH, UART_DLH_DLH)) << 8U) | READ_BIT(UARTx->DLL, UART_DLL_DLL);
  CLEAR_BIT(UARTx->LCR, UART_LCR_DLAB);

  div64 = (intdiv * 64U) + READ_BIT(UARTx->DLF, UART_DLF_DLF);   /* divisor scaled by 64 */
  if (div64 == 0U)
  {
    return 0U;
  }
  /* baud = fclk / (16 * div64 / 64) = fclk * 4 / div64 */
  return (uint32_t)(((uint64_t)PeriphClk * 4U) / div64);
}

/**
  * @brief  Set the FIFO configuration (enable and trigger levels)
  * @note   FCR is write-only; changing FIFOE also resets both FIFOs.
  * @rmtoll FCR          FIFOE         LL_UART_SetFIFOConfig\n
  *         FCR          RT            LL_UART_SetFIFOConfig\n
  *         FCR          TET           LL_UART_SetFIFOConfig
  * @param  UARTx UART Instance
  * @param  FIFOConfig Value built with @ref LL_UART_FIFO_CONFIG
  * @retval None
  */
__STATIC_INLINE void LL_UART_SetFIFOConfig(UART_TypeDef *UARTx, uint32_t FIFOConfig)
{
  WRITE_REG(UARTx->FCR, FIFOConfig);
}

/**
  * @brief  Check if the FIFOs are enabled
  * @note   IIR.FIFOSE reads 11 when FIFOE is set; reading IIR also clears the
  *         interrupt identification, so do not call this inside an interrupt
  *         handler before LL_UART_GetInterruptID().
  * @rmtoll IIR          FIFOSE        LL_UART_IsEnabledFIFO
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsEnabledFIFO(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->IIR, UART_IIR_FIFOSE) == UART_IIR_FIFOSE) ? 1UL : 0UL);
}

/**
  * @brief  Configure HW Flow Control mode (auto RTS / CTS)
  * @rmtoll MCR          AFCE          LL_UART_SetHWFlowCtrl
  * @param  UARTx UART Instance
  * @param  HardwareFlowControl This parameter can be one of the following values:
  *         @arg @ref LL_UART_HWCONTROL_NONE
  *         @arg @ref LL_UART_HWCONTROL_RTS_CTS
  * @retval None
  */
__STATIC_INLINE void LL_UART_SetHWFlowCtrl(UART_TypeDef *UARTx, uint32_t HardwareFlowControl)
{
  MODIFY_REG(UARTx->MCR, UART_MCR_AFCE, HardwareFlowControl);
}

/**
  * @brief  Return HW Flow Control configuration
  * @rmtoll MCR          AFCE          LL_UART_GetHWFlowCtrl
  * @param  UARTx UART Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_UART_HWCONTROL_NONE
  *         @arg @ref LL_UART_HWCONTROL_RTS_CTS
  */
__STATIC_INLINE uint32_t LL_UART_GetHWFlowCtrl(const UART_TypeDef *UARTx)
{
  return (uint32_t)(READ_BIT(UARTx->MCR, UART_MCR_AFCE));
}

/**
  * @brief  Assert the RTS output (drive it active)
  * @note   With auto flow control the hardware controls RTS from the RX FIFO level.
  * @rmtoll MCR          RTS           LL_UART_SetRTS
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_SetRTS(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->MCR, UART_MCR_RTS);
}

/**
  * @brief  De-assert the RTS output
  * @rmtoll MCR          RTS           LL_UART_ClearRTS
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_ClearRTS(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->MCR, UART_MCR_RTS);
}

/**
  * @brief  Enable the internal loopback (TX connected to RX, RTS to CTS)
  * @note   A loopback test cannot detect a wrong baud rate: both ends share the clock.
  * @rmtoll MCR          LB            LL_UART_EnableLoopback
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_EnableLoopback(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->MCR, UART_MCR_LB);
}

/**
  * @brief  Disable the internal loopback
  * @rmtoll MCR          LB            LL_UART_DisableLoopback
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_DisableLoopback(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->MCR, UART_MCR_LB);
}

/**
  * @brief  Check if the internal loopback is enabled
  * @rmtoll MCR          LB            LL_UART_IsEnabledLoopback
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsEnabledLoopback(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->MCR, UART_MCR_LB) == UART_MCR_LB) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup UART_LL_EF_Configuration_IRDA IrDA Configuration functions
  * @{
  */

/**
  * @brief  Enable IrDA SIR mode
  * @rmtoll MCR          SIRE          LL_UART_EnableIrda
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_EnableIrda(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->MCR, UART_MCR_SIRE);
}

/**
  * @brief  Disable IrDA SIR mode
  * @rmtoll MCR          SIRE          LL_UART_DisableIrda
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_DisableIrda(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->MCR, UART_MCR_SIRE);
}

/**
  * @brief  Check if IrDA SIR mode is enabled
  * @rmtoll MCR          SIRE          LL_UART_IsEnabledIrda
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsEnabledIrda(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->MCR, UART_MCR_SIRE) == UART_MCR_SIRE) ? 1UL : 0UL);
}

/**
  * @brief  Set the IrDA low power divisor (LPDLH:LPDLL, 16 bit)
  * @note   The manual does not describe the relation between this divisor and
  *         the SIR pulse width beyond the register names.
  * @rmtoll LPDLL        LPDLL         LL_UART_SetIrdaLowPowerDivisor\n
  *         LPDLH        LPDLH         LL_UART_SetIrdaLowPowerDivisor
  * @param  UARTx UART Instance
  * @param  Divisor Value between 0 and 0xFFFF
  * @retval None
  */
__STATIC_INLINE void LL_UART_SetIrdaLowPowerDivisor(UART_TypeDef *UARTx, uint32_t Divisor)
{
  WRITE_REG(UARTx->LPDLL, Divisor & UART_LPDLL_LPDLL);
  WRITE_REG(UARTx->LPDLH, (Divisor >> 8U) & UART_LPDLH_LPDLH);
}

/**
  * @brief  Get the IrDA low power divisor
  * @rmtoll LPDLL        LPDLL         LL_UART_GetIrdaLowPowerDivisor\n
  *         LPDLH        LPDLH         LL_UART_GetIrdaLowPowerDivisor
  * @param  UARTx UART Instance
  * @retval Value between 0 and 0xFFFF
  */
__STATIC_INLINE uint32_t LL_UART_GetIrdaLowPowerDivisor(const UART_TypeDef *UARTx)
{
  return (uint32_t)((READ_BIT(UARTx->LPDLH, UART_LPDLH_LPDLH) << 8U) | READ_BIT(UARTx->LPDLL, UART_LPDLL_LPDLL));
}

/**
  * @}
  */

/** @defgroup UART_LL_EF_Configuration_9BIT 9-bit mode and address matching
  * @note   LCRE is writable only while the UART is idle. A write while busy is
  *         dropped without a busy-detect interrupt (measured), so call these
  *         functions with nothing being sent and the RX FIFO empty, e.g.
  *         right after LL_UART_Init().
  * @note   Measured in loopback: with LL_UART_Enable9BitFIFOTransmit() the 9th
  *         bit is THR bit 8 (0x155 is received as 0x155 with LSR.ADDR_RCVD);
  *         with TAR, LL_UART_RequestSendAddress() sends TAR with the 9th bit
  *         set and SEND_ADDR clears itself, and THR bit 8 is ignored; with the
  *         address match on, only the address equal to RAR and the data after
  *         it are received.
  * @{
  */

/**
  * @brief  Enable 9-bit characters (DLS_E); the 9th bit is the address / data bit
  * @rmtoll LCRE         DLS_E         LL_UART_Enable9BitMode
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_Enable9BitMode(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->LCRE, UART_LCRE_DLS_E);
}

/**
  * @brief  Disable 9-bit characters
  * @rmtoll LCRE         DLS_E         LL_UART_Disable9BitMode
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_Disable9BitMode(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->LCRE, UART_LCRE_DLS_E);
}

/**
  * @brief  Check if 9-bit characters are enabled
  * @rmtoll LCRE         DLS_E         LL_UART_IsEnabled9BitMode
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsEnabled9BitMode(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->LCRE, UART_LCRE_DLS_E) == UART_LCRE_DLS_E) ? 1UL : 0UL);
}

/**
  * @brief  Enable the receive address match (only characters following the RAR address are received)
  * @rmtoll LCRE         ADDR_MATCH    LL_UART_EnableAddressMatch
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_EnableAddressMatch(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->LCRE, UART_LCRE_ADDR_MATCH);
}

/**
  * @brief  Disable the receive address match
  * @rmtoll LCRE         ADDR_MATCH    LL_UART_DisableAddressMatch
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_DisableAddressMatch(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->LCRE, UART_LCRE_ADDR_MATCH);
}

/**
  * @brief  Check if the receive address match is enabled
  * @rmtoll LCRE         ADDR_MATCH    LL_UART_IsEnabledAddressMatch
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsEnabledAddressMatch(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->LCRE, UART_LCRE_ADDR_MATCH) == UART_LCRE_ADDR_MATCH) ? 1UL : 0UL);
}

/**
  * @brief  Send the TAR address character (9th bit set) before the next data
  * @note   SEND_ADDR clears itself once the address is sent (measured).
  * @rmtoll LCRE         SEND_ADDR     LL_UART_RequestSendAddress
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_RequestSendAddress(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->LCRE, UART_LCRE_SEND_ADDR);
}

/**
  * @brief  Select the 9-bit transmit mode where the 9th bit comes with each character written to THR
  * @note   TRANSMIT_MODE = 1: the 9th bit of each character is taken from THR bit 8;
  *         TRANSMIT_MODE = 0: TAR / SEND_ADDR provide the address character.
  * @rmtoll LCRE         TRANSMIT_MODE LL_UART_Enable9BitFIFOTransmit
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_Enable9BitFIFOTransmit(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->LCRE, UART_LCRE_TRANSMIT_MODE);
}

/**
  * @brief  Select the 9-bit transmit mode where TAR / SEND_ADDR provide the address character
  * @rmtoll LCRE         TRANSMIT_MODE LL_UART_Disable9BitFIFOTransmit
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_Disable9BitFIFOTransmit(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->LCRE, UART_LCRE_TRANSMIT_MODE);
}

/**
  * @brief  Set the receive address compared by the address match
  * @rmtoll RAR          RAR           LL_UART_SetReceiveAddress
  * @param  UARTx UART Instance
  * @param  Address Value between 0 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_UART_SetReceiveAddress(UART_TypeDef *UARTx, uint32_t Address)
{
  WRITE_REG(UARTx->RAR, Address & UART_RAR_RAR);
}

/**
  * @brief  Get the receive address
  * @rmtoll RAR          RAR           LL_UART_GetReceiveAddress
  * @param  UARTx UART Instance
  * @retval Value between 0 and 0xFF
  */
__STATIC_INLINE uint32_t LL_UART_GetReceiveAddress(const UART_TypeDef *UARTx)
{
  return (uint32_t)(READ_BIT(UARTx->RAR, UART_RAR_RAR));
}

/**
  * @brief  Set the transmit address sent by LL_UART_RequestSendAddress()
  * @rmtoll TAR          TAR           LL_UART_SetTransmitAddress
  * @param  UARTx UART Instance
  * @param  Address Value between 0 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_UART_SetTransmitAddress(UART_TypeDef *UARTx, uint32_t Address)
{
  WRITE_REG(UARTx->TAR, Address & UART_TAR_TAR);
}

/**
  * @brief  Get the transmit address
  * @rmtoll TAR          TAR           LL_UART_GetTransmitAddress
  * @param  UARTx UART Instance
  * @retval Value between 0 and 0xFF
  */
__STATIC_INLINE uint32_t LL_UART_GetTransmitAddress(const UART_TypeDef *UARTx)
{
  return (uint32_t)(READ_BIT(UARTx->TAR, UART_TAR_TAR));
}

/**
  * @}
  */

/** @defgroup UART_LL_EF_FLAG_Management FLAG_Management
  * @{
  */

/**
  * @brief  Read the line status register once (snapshot)
  * @note   Reading LSR clears OE / PE / FE / BI / RFE / ADDR_RCVD; reading RBR
  *         also clears PE / FE / BI. Take one snapshot per event and test it
  *         with the LL_UART_IsActiveFlag_x(Snapshot) functions below.
  * @rmtoll LSR          DR            LL_UART_ReadLineStatus\n
  *         LSR          OE            LL_UART_ReadLineStatus\n
  *         LSR          PE            LL_UART_ReadLineStatus\n
  *         LSR          FE            LL_UART_ReadLineStatus\n
  *         LSR          BI            LL_UART_ReadLineStatus\n
  *         LSR          THRE          LL_UART_ReadLineStatus\n
  *         LSR          TEMT          LL_UART_ReadLineStatus\n
  *         LSR          RFE           LL_UART_ReadLineStatus\n
  *         LSR          ADDR_RCVD     LL_UART_ReadLineStatus
  * @param  UARTx UART Instance
  * @retval LSR value
  */
__STATIC_INLINE uint32_t LL_UART_ReadLineStatus(const UART_TypeDef *UARTx)
{
  return (uint32_t)(READ_REG(UARTx->LSR));
}

/**
  * @brief  Check if a receive error (OE, PE, FE or BI) is set in a line status snapshot
  * @param  Snapshot Value returned by LL_UART_ReadLineStatus()
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_ERR(uint32_t Snapshot)
{
  return (((Snapshot & (UART_LSR_OE | UART_LSR_PE | UART_LSR_FE | UART_LSR_BI)) != 0U) ? 1UL : 0UL);
}

/**
  * @brief  Check if the data ready flag is set in a line status snapshot
  * @param  Snapshot Value returned by LL_UART_ReadLineStatus()
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_DR(uint32_t Snapshot)
{
  return (((Snapshot & UART_LSR_DR) == UART_LSR_DR) ? 1UL : 0UL);
}

/**
  * @brief  Check if the overrun error flag is set in a line status snapshot
  * @param  Snapshot Value returned by LL_UART_ReadLineStatus()
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_OE(uint32_t Snapshot)
{
  return (((Snapshot & UART_LSR_OE) == UART_LSR_OE) ? 1UL : 0UL);
}

/**
  * @brief  Check if the parity error flag is set in a line status snapshot
  * @param  Snapshot Value returned by LL_UART_ReadLineStatus()
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_PE(uint32_t Snapshot)
{
  return (((Snapshot & UART_LSR_PE) == UART_LSR_PE) ? 1UL : 0UL);
}

/**
  * @brief  Check if the framing error flag is set in a line status snapshot
  * @param  Snapshot Value returned by LL_UART_ReadLineStatus()
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_FE(uint32_t Snapshot)
{
  return (((Snapshot & UART_LSR_FE) == UART_LSR_FE) ? 1UL : 0UL);
}

/**
  * @brief  Check if the break flag is set in a line status snapshot
  * @param  Snapshot Value returned by LL_UART_ReadLineStatus()
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_BI(uint32_t Snapshot)
{
  return (((Snapshot & UART_LSR_BI) == UART_LSR_BI) ? 1UL : 0UL);
}

/**
  * @brief  Check if the receive FIFO error flag (an erroneous character somewhere in the FIFO) is set in a snapshot
  * @param  Snapshot Value returned by LL_UART_ReadLineStatus()
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_RFE(uint32_t Snapshot)
{
  return (((Snapshot & UART_LSR_RFE) == UART_LSR_RFE) ? 1UL : 0UL);
}

/**
  * @brief  Check if the transmit holding register empty flag is set in a line status snapshot
  * @note   With the FIFOs disabled (or PTIME = 0): THR is empty, one character
  *         may be written. With the FIFOs and PTIME both enabled it means
  *         "TX FIFO full" instead (manual LSR.THRE).
  * @param  Snapshot Value returned by LL_UART_ReadLineStatus()
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_THRE(uint32_t Snapshot)
{
  return (((Snapshot & UART_LSR_THRE) == UART_LSR_THRE) ? 1UL : 0UL);
}

/**
  * @brief  Check if the address received flag (9-bit mode) is set in a line status snapshot
  * @param  Snapshot Value returned by LL_UART_ReadLineStatus()
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_ADDR(uint32_t Snapshot)
{
  return (((Snapshot & UART_LSR_ADDR_RCVD) == UART_LSR_ADDR_RCVD) ? 1UL : 0UL);
}

/**
  * @brief  Check if the transmission is complete (TX FIFO and shift register empty)
  * @note   Reading LSR clears its error flags: use it only when no error
  *         accounting is in progress, or take a snapshot with LL_UART_ReadLineStatus().
  * @rmtoll LSR          TEMT          LL_UART_IsActiveFlag_TC
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_TC(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->LSR, UART_LSR_TEMT) == UART_LSR_TEMT) ? 1UL : 0UL);
}

/**
  * @brief  Check if the transmit FIFO can accept a character (poll this before writing THR)
  * @note   USR FIFO flag: defined for the FIFOs only (IP documentation:
  *         "only valid when FIFO_STAT == YES"), not with the FIFOs disabled.
  *         With LL_UART_FIFO_DISABLE use a line status snapshot instead
  *         (LL_UART_IsActiveFlag_DR() / LL_UART_IsActiveFlag_THRE()).
  * @rmtoll USR          TFNF          LL_UART_IsActiveFlag_TXE
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_TXE(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->USR, UART_USR_TFNF) == UART_USR_TFNF) ? 1UL : 0UL);
}

/**
  * @brief  Check if the transmit FIFO is empty (the shift register may still be busy)
  * @note   USR FIFO flag: defined for the FIFOs only (IP documentation:
  *         "only valid when FIFO_STAT == YES"), not with the FIFOs disabled.
  *         With LL_UART_FIFO_DISABLE use a line status snapshot instead
  *         (LL_UART_IsActiveFlag_DR() / LL_UART_IsActiveFlag_THRE()).
  * @rmtoll USR          TFE           LL_UART_IsActiveFlag_TFE
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_TFE(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->USR, UART_USR_TFE) == UART_USR_TFE) ? 1UL : 0UL);
}

/**
  * @brief  Check if the receive FIFO holds at least one character (poll this before reading RBR)
  * @note   USR FIFO flag: defined for the FIFOs only (IP documentation:
  *         "only valid when FIFO_STAT == YES"), not with the FIFOs disabled.
  *         With LL_UART_FIFO_DISABLE use a line status snapshot instead
  *         (LL_UART_IsActiveFlag_DR() / LL_UART_IsActiveFlag_THRE()).
  * @rmtoll USR          RFNE          LL_UART_IsActiveFlag_RXNE
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_RXNE(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->USR, UART_USR_RFNE) == UART_USR_RFNE) ? 1UL : 0UL);
}

/**
  * @brief  Check if the receive FIFO is full (the next character overruns)
  * @note   USR FIFO flag: defined for the FIFOs only (IP documentation:
  *         "only valid when FIFO_STAT == YES"), not with the FIFOs disabled.
  *         With LL_UART_FIFO_DISABLE use a line status snapshot instead
  *         (LL_UART_IsActiveFlag_DR() / LL_UART_IsActiveFlag_THRE()).
  * @rmtoll USR          RFF           LL_UART_IsActiveFlag_RFF
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_RFF(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->USR, UART_USR_RFF) == UART_USR_RFF) ? 1UL : 0UL);
}

/**
  * @brief  Check if the CTS input is asserted
  * @rmtoll MSR          CTS           LL_UART_IsActiveFlag_CTS
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsActiveFlag_CTS(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->MSR, UART_MSR_CTS) == UART_MSR_CTS) ? 1UL : 0UL);
}

/**
  * @brief  Get the number of characters in the transmit FIFO
  * @rmtoll TFL          TFL           LL_UART_GetTxFIFOLevel
  * @param  UARTx UART Instance
  * @retval Value between 0 and 16
  */
__STATIC_INLINE uint32_t LL_UART_GetTxFIFOLevel(const UART_TypeDef *UARTx)
{
  return (uint32_t)(READ_BIT(UARTx->TFL, UART_TFL_TFL));
}

/**
  * @brief  Get the number of characters in the receive FIFO
  * @rmtoll RFL          RFL           LL_UART_GetRxFIFOLevel
  * @param  UARTx UART Instance
  * @retval Value between 0 and 16
  */
__STATIC_INLINE uint32_t LL_UART_GetRxFIFOLevel(const UART_TypeDef *UARTx)
{
  return (uint32_t)(READ_BIT(UARTx->RFL, UART_RFL_RFL));
}

/**
  * @brief  Read the interrupt identification (clears it, except busy detect)
  * @note   Read IIR once per interrupt and dispatch on the returned value.
  * @note   LL_UART_IID_BUSY is not cleared by this read: call
  *         @ref LL_UART_ClearFlag_BUSY().
  * @rmtoll IIR          IID           LL_UART_GetInterruptID
  * @param  UARTx UART Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_UART_IID_NONE
  *         @arg @ref LL_UART_IID_TXE
  *         @arg @ref LL_UART_IID_RXNE
  *         @arg @ref LL_UART_IID_LINE
  *         @arg @ref LL_UART_IID_BUSY
  *         @arg @ref LL_UART_IID_TIMEOUT
  */
__STATIC_INLINE uint32_t LL_UART_GetInterruptID(const UART_TypeDef *UARTx)
{
  return (uint32_t)(READ_BIT(UARTx->IIR, UART_IIR_IID));
}

/**
  * @brief  Clear the busy-detect interrupt (IIR.IID = 0111) by reading USR
  * @note   Raised when LCR is written while USR.BUSY = 1 (the write is
  *         dropped). IER has no enable bit for it and reading IIR does not
  *         clear it: a UART interrupt handler must call this function for
  *         LL_UART_IID_BUSY, or the interrupt stays pending.
  * @rmtoll USR          BUSY          LL_UART_ClearFlag_BUSY
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_ClearFlag_BUSY(UART_TypeDef *UARTx)
{
  (void)READ_REG(UARTx->USR);
}

/**
  * @}
  */

/** @defgroup UART_LL_EF_IT_Management IT_Management
  * @{
  */

/**
  * @brief  Enable the received data available interrupt (RX FIFO trigger level reached, and character timeout)
  * @rmtoll IER          ERBFI         LL_UART_EnableIT_RXNE
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_EnableIT_RXNE(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->IER, UART_IER_ERBFI);
}

/**
  * @brief  Enable the transmit holding register empty interrupt (TX FIFO at or below its trigger level)
  * @rmtoll IER          ETBEI         LL_UART_EnableIT_TXE
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_EnableIT_TXE(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->IER, UART_IER_ETBEI);
}

/**
  * @brief  Enable the receiver line status interrupt (OE / PE / FE / BI)
  * @rmtoll IER          ELSI          LL_UART_EnableIT_ERROR
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_EnableIT_ERROR(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->IER, UART_IER_ELSI);
}

/**
  * @brief  Enable the programmable THRE interrupt mode (TX interrupt follows the TET trigger level)
  * @note   With PTIME and FIFOs enabled LSR.THRE reads "TX FIFO full".
  * @rmtoll IER          PTIME         LL_UART_EnableIT_PTIME
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_EnableIT_PTIME(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->IER, UART_IER_PTIME);
}

/**
  * @brief  Disable the received data available interrupt
  * @rmtoll IER          ERBFI         LL_UART_DisableIT_RXNE
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_DisableIT_RXNE(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->IER, UART_IER_ERBFI);
}

/**
  * @brief  Disable the transmit holding register empty interrupt
  * @rmtoll IER          ETBEI         LL_UART_DisableIT_TXE
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_DisableIT_TXE(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->IER, UART_IER_ETBEI);
}

/**
  * @brief  Disable the receiver line status interrupt
  * @rmtoll IER          ELSI          LL_UART_DisableIT_ERROR
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_DisableIT_ERROR(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->IER, UART_IER_ELSI);
}

/**
  * @brief  Disable the programmable THRE interrupt mode
  * @rmtoll IER          PTIME         LL_UART_DisableIT_PTIME
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_DisableIT_PTIME(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->IER, UART_IER_PTIME);
}

/**
  * @brief  Check if the received data available interrupt is enabled
  * @rmtoll IER          ERBFI         LL_UART_IsEnabledIT_RXNE
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsEnabledIT_RXNE(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->IER, UART_IER_ERBFI) == UART_IER_ERBFI) ? 1UL : 0UL);
}

/**
  * @brief  Check if the transmit holding register empty interrupt is enabled
  * @rmtoll IER          ETBEI         LL_UART_IsEnabledIT_TXE
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsEnabledIT_TXE(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->IER, UART_IER_ETBEI) == UART_IER_ETBEI) ? 1UL : 0UL);
}

/**
  * @brief  Check if the receiver line status interrupt is enabled
  * @rmtoll IER          ELSI          LL_UART_IsEnabledIT_ERROR
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsEnabledIT_ERROR(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->IER, UART_IER_ELSI) == UART_IER_ELSI) ? 1UL : 0UL);
}

/**
  * @brief  Check if the programmable THRE interrupt mode is enabled
  * @rmtoll IER          PTIME         LL_UART_IsEnabledIT_PTIME
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsEnabledIT_PTIME(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->IER, UART_IER_PTIME) == UART_IER_PTIME) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup UART_LL_EF_DMA_Management DMA_Management
  * @{
  */

/**
  * @brief  Enable the DMA mode (DMAE): RX / TX requests follow the FIFO trigger levels
  * @rmtoll MCR          DMAE          LL_UART_EnableDMAReq
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_EnableDMAReq(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->MCR, UART_MCR_DMAE);
}

/**
  * @brief  Disable the DMA mode
  * @rmtoll MCR          DMAE          LL_UART_DisableDMAReq
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_DisableDMAReq(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->MCR, UART_MCR_DMAE);
}

/**
  * @brief  Check if the DMA mode is enabled
  * @rmtoll MCR          DMAE          LL_UART_IsEnabledDMAReq
  * @param  UARTx UART Instance
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_UART_IsEnabledDMAReq(const UART_TypeDef *UARTx)
{
  return ((READ_BIT(UARTx->MCR, UART_MCR_DMAE) == UART_MCR_DMAE) ? 1UL : 0UL);
}

/**
  * @brief  Get the data register address used for DMA transfer (RBR / THR at offset 0)
  * @rmtoll RBR          RBR           LL_UART_DMA_GetRegAddr\n
  *         THR          THR           LL_UART_DMA_GetRegAddr
  * @param  UARTx UART Instance
  * @retval Address of data register
  */
__STATIC_INLINE uint32_t LL_UART_DMA_GetRegAddr(UART_TypeDef *UARTx)
{
  return (uint32_t)(uintptr_t)&(UARTx->THR);
}

/**
  * @}
  */

/** @defgroup UART_LL_EF_Data_Management Data_Management
  * @{
  */

/**
  * @brief  Read Receiver Data register (Receive Data value, 8 bits)
  * @note   Reading RBR clears the PE / FE / BI flags of that character.
  * @rmtoll RBR          RBR           LL_UART_ReceiveData8
  * @param  UARTx UART Instance
  * @retval Value between 0 and 0xFF
  */
__STATIC_INLINE uint8_t LL_UART_ReceiveData8(const UART_TypeDef *UARTx)
{
  return (uint8_t)(READ_REG(UARTx->RBR) & 0xFFU);
}

/**
  * @brief  Read Receiver Data register (Receive Data value, 9 bits)
  * @rmtoll RBR          RBR           LL_UART_ReceiveData9
  * @param  UARTx UART Instance
  * @retval Value between 0 and 0x1FF
  */
__STATIC_INLINE uint16_t LL_UART_ReceiveData9(const UART_TypeDef *UARTx)
{
  return (uint16_t)(READ_REG(UARTx->RBR) & 0x1FFU);
}

/**
  * @brief  Write in Transmitter Data Register (Transmit Data value, 8 bits)
  * @note   Poll LL_UART_IsActiveFlag_TXE() first.
  * @rmtoll THR          THR           LL_UART_TransmitData8
  * @param  UARTx UART Instance
  * @param  Value between 0 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_UART_TransmitData8(UART_TypeDef *UARTx, uint8_t Value)
{
  WRITE_REG(UARTx->THR, (uint32_t)Value);
}

/**
  * @brief  Write in Transmitter Data Register (Transmit Data value, 9 bits)
  * @rmtoll THR          THR           LL_UART_TransmitData9
  * @param  UARTx UART Instance
  * @param  Value between 0 and 0x1FF
  * @retval None
  */
__STATIC_INLINE void LL_UART_TransmitData9(UART_TypeDef *UARTx, uint16_t Value)
{
  WRITE_REG(UARTx->THR, (uint32_t)Value & 0x1FFU);
}

/**
  * @}
  */

/** @defgroup UART_LL_EF_Execution Execution
  * @{
  */

/**
  * @brief  Request Break sending (TX held low until LL_UART_RequestBreakStop())
  * @rmtoll LCR          BC            LL_UART_RequestBreakSending
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_RequestBreakSending(UART_TypeDef *UARTx)
{
  SET_BIT(UARTx->LCR, UART_LCR_BC);
}

/**
  * @brief  Stop sending the Break
  * @rmtoll LCR          BC            LL_UART_RequestBreakStop
  * @param  UARTx UART Instance
  * @retval None
  */
__STATIC_INLINE void LL_UART_RequestBreakStop(UART_TypeDef *UARTx)
{
  CLEAR_BIT(UARTx->LCR, UART_LCR_BC);
}

/**
  * @brief  Request the receive FIFO to be flushed
  * @rmtoll FCR          RFIFOR        LL_UART_RequestRxDataFlush
  * @param  UARTx UART Instance
  * @param  FIFOConfig Current FCR value built with @ref LL_UART_FIFO_CONFIG (FCR is write-only)
  * @retval None
  */
__STATIC_INLINE void LL_UART_RequestRxDataFlush(UART_TypeDef *UARTx, uint32_t FIFOConfig)
{
  WRITE_REG(UARTx->FCR, FIFOConfig | UART_FCR_RFIFOR);
}

/**
  * @brief  Request the transmit FIFO to be flushed
  * @rmtoll FCR          XFIFOR        LL_UART_RequestTxDataFlush
  * @param  UARTx UART Instance
  * @param  FIFOConfig Current FCR value built with @ref LL_UART_FIFO_CONFIG (FCR is write-only)
  * @retval None
  */
__STATIC_INLINE void LL_UART_RequestTxDataFlush(UART_TypeDef *UARTx, uint32_t FIFOConfig)
{
  WRITE_REG(UARTx->FCR, FIFOConfig | UART_FCR_XFIFOR);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup UART_LL_EF_Init Initialization and de-initialization functions
  * @{
  */
ErrorStatus LL_UART_DeInit(UART_TypeDef *UARTx);
ErrorStatus LL_UART_Init(UART_TypeDef *UARTx, LL_UART_InitTypeDef *UART_InitStruct);
void        LL_UART_StructInit(LL_UART_InitTypeDef *UART_InitStruct);
uint32_t    LL_UART_GetPeriphClockFreq(const UART_TypeDef *UARTx);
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

#endif /* UART1 || UART2 || UART3 || UART4 || UART5 || UART6 */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_UART_H */
