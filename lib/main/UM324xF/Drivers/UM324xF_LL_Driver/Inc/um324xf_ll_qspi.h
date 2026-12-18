/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_qspi.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of QSPI LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL QSPI driver drives the single quad SPI flash controller of the
    UM324xF (QSPI at 0x40E02000, APB3, one chip select, one external device).
    The controller reaches the flash through four different paths, all of them
    exposed here:
      (+) Direct Access Controller (DAC) - the memory-mapped path. Any AHB
          access to the QSPI window at @ref LL_QSPI_MEMORY_BASE is turned into
          a flash read or a flash page program. This is the path that executes
          code in place.
      (+) Indirect Access Controller (INDAC) - a register-driven bulk path.
          Software programs a flash start address and a byte count, triggers
          the transfer and then pushes or pops the data through the
          controller's own SRAM, either by hand or with DMA.
      (+) Software Triggered Instruction Generator (STIG) - one arbitrary
          flash instruction at a time (up to eight data bytes), built field by
          field in QSPI_FCR. This is how erases, status reads and configuration
          writes are issued.
      (+) Legacy mode - raw access to the TX and RX FIFOs, bypassing all three
          controllers above.
    [..]
    Also covered: the baud rate generator, chip-select timing, read data
    capture, device geometry, the mode (alternate) byte, XIP entry and exit,
    AHB address remapping, hardware write protection, the automatic write
    completion polling engine, the DMA peripheral interface and the thirteen
    interrupt sources.

    [..]
    Configuration order:
      (#) Wait for the controller to be idle - @ref LL_QSPI_IsActiveFlag_IDLE().
      (#) @ref LL_QSPI_DisableDirectAccess(). The whole controller does not
          have to be disabled, but nothing may be in flight.
      (#) @ref LL_QSPI_Init(), or the unitary setters: the read and write
          instruction registers, the mode byte, the device geometry, the
          chip-select delays, the address remap, the write protection.
      (#) @ref LL_QSPI_EnableIT_xxx() for the interrupts that are needed.
      (#) @ref LL_QSPI_SetBaudRatePrescaler().
      (#) @ref LL_QSPI_SetReadCaptureDelay().
      (#) @ref LL_QSPI_Enable() and @ref LL_QSPI_EnableDirectAccess().

    [..]
    UM324xF specifics - read these before using the driver:
      (+) The reset state is *running*. QSPI_CR resets to 0x80780081, that is
          EN = 1, DAC_EN = 1, BAUD = 0xF (/32). The
          controller comes out of reset able to read a 3-byte-address SIO
          device with opcode 0x03 and to program it with opcode 0x02. Several
          other registers also reset to non-zero values: QSPI_DRIR = 0x00000003,
          QSPI_DWIR = 0x00000002, QSPI_RDCR = 0x00000001, QSPI_DSCR =
          0x00101002, QSPI_SPR = 0x00000080, QSPI_TXHR = QSPI_RXHR = 1,
          QSPI_WCR = 0x00010005, QSPI_PER = 0xFFFFFFFF, QSPI_IWTWR =
          0xFFFFFFFF, QSPI_ITARR = 0x00000004.
      (+) QSPI_CR[31] IDLES is an *idle* flag, not a busy flag: it reads 1 when
          the serial interface and the pipeline are quiet. Configuration fields
          may only be changed once it reads 1, and the manual asks for a
          further wait of at least four ref_clk periods after that, because the
          bit is a retimed signal. @ref LL_QSPI_IsActiveFlag_IDLE() reads it;
          there is no "busy" bit anywhere else.
      (+) QSPI_RDCR bit 0 is reserved but its reset value is 1 and the manual
          says software must write 1. Every function of this
          driver that touches QSPI_RDCR uses read-modify-write and never clears
          it; @ref LL_QSPI_DeInit() writes it back as 1.
      (+) QSPI_IRTR and QSPI_IWTR mix write-1-to-trigger bits (RDST/WR_ST,
          RDDIS/WR_DIS), read-only status bits (RDPS/WRPS, RDQS/WRQS,
          IND_RNUM/IND_WNUM) and write-1-to-clear bits (RDCS/WRCS, SRAMFS) in
          one word. A read-modify-write on either register would clear a
          completion status that happened to be pending, or retrigger a
          transfer. This driver only ever WRITE_REGs a single bit into them.
      (+) QSPI_IFR is write-1-to-clear. Clearing one flag
          with a read-modify-write would clear every other flag that is set at
          that moment. @ref LL_QSPI_ClearFlag_xxx() writes the bare mask.
      (+) QSPI_IMR: 1 unmasks, 0 masks. The prose of
          the manual says the opposite ("write 0 to enable"); the
          register table and the vendor HAL agree on 1 = enabled and this
          driver follows them.
      (+) Six of the thirteen interrupt flags are live FIFO level indications,
          not events: STFNFF, STFFF, SRFNEF, SRFFF report the current state of
          the legacy-mode FIFOs and re-assert as soon as they are cleared.
          They only mean anything while legacy mode is on.
      (+) QSPI_SFLR counts *words*, while QSPI_IRTWR and QSPI_IWTWR count
          *bytes*. Comparing the fill
          level against a watermark in software needs the factor of four.
      (+) The two watermarks disable in opposite directions: QSPI_IRTWR is
          disabled by writing 0 (its reset value), QSPI_IWTWR by writing
          0xFFFFFFFF (its reset value).
      (+) QSPI_DRIR.IMODE is global. The manual states it affects DAC
          reads, DAC writes, both indirect controllers and every STIG command,
          even though it lives in the *read* instruction register. When it is
          non-zero the per-phase address and data line counts of both QSPI_DRIR
          and QSPI_DWIR are ignored and all phases use the instruction line
          count.
      (+) The address width is one field, not a 24/32-bit switch:
          QSPI_DSCR.AD_SIZE holds (number of address bytes - 1) in four bits,
          so 2 means the 3-byte addressing the controller resets to and 3 means
          4-byte addressing. The STIG path has its
          own two-bit copy in QSPI_FCR.AD_NUM with the same "minus one"
          encoding. Changing one does not change the other.
      (+) QSPI_DSCR.BK_SIZE is a log2: the block is 2^BK_SIZE bytes. Its reset
          value 16 therefore means 64 KB, although the manual prints
          "65535bytes" for it. Block size only feeds the write protection
          logic.
      (+) The controller sends WREN (0x06) by itself before every DAC or INDAC
          write and then polls the flash status register with QSPI_WCR.OPCODE
          (0x05 out of reset) until the write-in-progress bit clears.
          This is the "wait for an erase without burning
          CPU cycles" mechanism, and it is on by default; QSPI_DWIR.WELD turns
          the automatic WREN off and QSPI_WCR.PDIS turns the polling off. An
          erase issued through STIG is *not* followed by automatic polling
          unless a DAC/INDAC write follows it.
          Board measured (2026-10-17, W25Q256JV, INDAC page program): the
          polling does not start when the write ends but with the next flash
          access (STIG command, INDAC or DAC read), which it holds until WIP
          clears; until then WRCS and QSPI_CR.IDLES both read 1.
          LL_QSPI_Init() or @ref LL_QSPI_Disable() in between drops the
          polling: the flash is still programming and ignores the commands
          that follow. WRCS therefore does not mean "programmed"; start the
          next access first (or poll 0x05 by STIG) before reconfiguring.
      (+) There is no separate "abort" bit for the memory-mapped path. Leaving
          memory-mapped mode is @ref LL_QSPI_DisableDirectAccess() followed by
          a wait on @ref LL_QSPI_IsActiveFlag_IDLE(). An indirect transfer, in
          contrast, is cancelled with @ref LL_QSPI_CancelIndirectRead() /
          @ref LL_QSPI_CancelIndirectWrite(), and the cancel also drops the
          queued transfer behind it.
      (+) Two indirect transfers may be queued at a time. QSPI_IRTR.IND_RNUM /
          QSPI_IWTR.IND_WNUM count the completed ones and decrement by one for
          every 1 written to RDCS / WRCS, so a completion must be acknowledged
          once per transfer.
      (+) The minimum chip-select deselect time is 1 sclk_out + 1 ref_clk even
          with QSPI_DDLR.CSDA = 0; CSDA adds whole ref_clk periods on top.
          Devices that need, say, 50 ns of deselect time at
          a 100 MHz sclk_out need the difference programmed here - see the
          worked example in step 6 of the manual's reconfiguration sequence.
          Board example (2026-10-17): W25Q256JV tSHSL2 >= 50 ns at ref_clk / 6
          (288 MHz) is 20.8 + 3.5 = 24.3 ns + 8 ref_clk = 52 ns; measured
          30 ns with CSDA = 0 and 55 ns with CSDA = 8.
      (+) QSPI_SPR splits the internal SRAM: indirect read gets SRAMPS + 1
          addresses, indirect write gets 256 - SRAMPS. Neither 0x00 nor 0xFF
          may be programmed.
      (+) QSPI_TXHR / QSPI_RXHR only matter in legacy mode, and the two FIFO
          "not full" / "not empty" flags are threshold comparisons, not true
          emptiness: STFNFF is set when the TX level is <= the threshold and
          SRFNEF when the RX level is >= the threshold.
      (+) QSPI_WPLR, QSPI_WPHR and QSPI_WPCR.WPINV may only be changed while
          QSPI_WPCR.WP_EN is 0.
          @ref LL_QSPI_ConfigWriteProtect() does the three writes in that order.
      (+) The memory-mapped window has two aliases (UM324xF manual table
          3-1): 0x38000000 (@ref LL_QSPI_MEMORY_BASE) and 0x00080000 in the
          code area (@ref LL_QSPI_MEMORY_CODE_BASE); both start at flash
          offset 0. Code executed in place is linked to the code-area alias.
      (+) The QSPI cache is a separate register block, QSPICACHE at
          0x3CFFFC00 (table 3-1 gives only the address ranges of its
          registers, data and tag memories). CACHE_EN is bit 0 and CACHE_CLR
          (write 1 to clear the whole cache) bit 1, as in the UM321xF user
          manual 14.3.1, which also asks for CACHE_CLR = 1 every time the
          cache is enabled; the vendor QSPI XIP example enables it with
          CACHE_CR |= 0x3. See @ref LL_QSPI_EnableCache().
      (+) The clock: the serial clock is derived from ref_clk, and the manual says in as many words that ref_clk comes from clk_sys_pre -
          the system clock upstream of the AHB prescaler, not from the APB3
          clock that times the register block. sclk_out = ref_clk /
          (2 * (BAUD + 1)), so /2 at BAUD = 0 and /32 at the reset value
          BAUD = 0xF. @ref LL_QSPI_GetKernelClockFreq() returns ref_clk and
          @ref LL_QSPI_GetClockFrequency() the sclk_out currently programmed.
          The vendor HAL structure comment calls the source "the AHB clock",
          which contradicts both the manual and the HAL's own prescaler note;
          the manual wins.

    [..]
    Serial clock, ref_clk = 288 MHz (the examples' system clock; 336 MHz maximum) and 144 MHz:
      (+) BAUD  0 : /2  -> 144.00 MHz / 72.00 MHz
      (+) BAUD  1 : /4  ->  72.00 MHz / 36.00 MHz
      (+) BAUD  2 : /6  ->  48.00 MHz / 24.00 MHz
      (+) BAUD  3 : /8  ->  36.00 MHz / 18.00 MHz
      (+) BAUD  4 : /10 ->  28.80 MHz / 14.40 MHz
      (+) BAUD  5 : /12 ->  24.00 MHz / 12.00 MHz
      (+) BAUD  6 : /14 ->  20.57 MHz / 10.29 MHz
      (+) BAUD  7 : /16 ->  18.00 MHz /  9.00 MHz
      (+) BAUD  8 : /18 ->  16.00 MHz /  8.00 MHz
      (+) BAUD  9 : /20 ->  14.40 MHz /  7.20 MHz
      (+) BAUD 10 : /22 ->  13.09 MHz /  6.55 MHz
      (+) BAUD 11 : /24 ->  12.00 MHz /  6.00 MHz
      (+) BAUD 12 : /26 ->  11.08 MHz /  5.54 MHz
      (+) BAUD 13 : /28 ->  10.29 MHz /  5.14 MHz
      (+) BAUD 14 : /30 ->   9.60 MHz /  4.80 MHz
      (+) BAUD 15 : /32 ->   9.00 MHz /  4.50 MHz  (reset value)

    [..]
    DMA. The DMA peripheral interface only serves the two indirect
    controllers, never DAC and never STIG, and it must be off when a bus
    master other than the DMA drives the indirect transfer.
    The DMA does not read a data register in the APB block: it reads and
    writes the AHB indirect trigger window, so the address to give the DMA
    channel is the one programmed into QSPI_IATR, which
    @ref LL_QSPI_DMA_GetRegAddr() returns. Handshake numbers
    (um324xf_ll_dma.h):
      (+) DMA1 number 8 = QSPI_RX, DMA1 number 9 = QSPI_TX
      (+) DMA2 number 6 = QSPI_RX, DMA2 number 5 = QSPI_TX
    Several peripherals share each of those numbers, so only one of them may
    be selected at a time.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_QSPI_H
#define UM324XF_LL_QSPI_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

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
/** @defgroup QSPI_LL_Private_Constants QSPI Private Constants
  * @{
  */

/**
  * @brief  Reset values of the QSPI registers.
  * @note   QSPI_CR resets to 0x80780081, but bit 31 (IDLES) is read only, so
  *         the value software writes back is 0x00780081 - which is also the
  *         value the manual recommends writing to bring the controller
  *         up with its default 3-byte-address SIO configuration.
  */
#define LL_QSPI_CR_RESET_VALUE             0x00780081U
#define LL_QSPI_DRIR_RESET_VALUE           0x00000003U
#define LL_QSPI_DWIR_RESET_VALUE           0x00000002U
#define LL_QSPI_RDCR_RESET_VALUE           0x00000001U
#define LL_QSPI_DSCR_RESET_VALUE           0x00101002U
#define LL_QSPI_SPR_RESET_VALUE            0x00000080U
#define LL_QSPI_TXHR_RESET_VALUE           0x00000001U
#define LL_QSPI_RXHR_RESET_VALUE           0x00000001U
#define LL_QSPI_WCR_RESET_VALUE            0x00010005U
#define LL_QSPI_PER_RESET_VALUE            0xFFFFFFFFU
#define LL_QSPI_IWTWR_RESET_VALUE          0xFFFFFFFFU
#define LL_QSPI_ITARR_RESET_VALUE          0x00000004U

/**
  * @brief  Bit 0 of QSPI_RDCR: reserved, reset value 1, software writes 1.
  *         Preserved by every access in this driver.
  */
#define LL_QSPI_RDCR_RESERVED0             0x00000001U

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup QSPI_LL_Private_Macros QSPI Private Macros
  * @{
  */

/**
  * @brief  Mask of every write-1-to-clear bit of QSPI_IFR.
  */
#define __LL_QSPI_IFR_ALL_FLAGS            0x00003FFEU

/**
  * @}
  */

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup QSPI_LL_ES_INIT QSPI Exported Init structure
  * @{
  */

/**
  * @brief  LL QSPI init structure definition
  */
typedef struct
{
  uint32_t ClockPrescaler;          /*!< Serial clock divider applied to ref_clk.
                                         This parameter can be a value of @ref QSPI_LL_EC_BAUDRATE_PRESCALER.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetBaudRatePrescaler(). */

  uint32_t ClockMode;               /*!< Serial clock polarity and phase.
                                         This parameter can be a value of @ref QSPI_LL_EC_CLOCK_MODE.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetClockMode(). */

  uint32_t AccessMode;              /*!< Which of the access controllers is armed when the driver returns.
                                         This parameter can be a value of @ref QSPI_LL_EC_ACCESS_MODE.

                                         This field can be modified afterwards using unitary functions @ref LL_QSPI_EnableDirectAccess() and @ref LL_QSPI_EnableLegacyMode(). */

  uint32_t InstructionMode;         /*!< Number of lines the instruction phase uses. Global: it also forces
                                         the address and data line counts when it is not 1 line.
                                         This parameter can be a value of @ref QSPI_LL_EC_INSTRUCTION_MODE.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetInstructionMode(). */

  uint32_t ReadInstruction;         /*!< Opcode the direct and indirect read paths send.
                                         This parameter must be a value between 0x00 and 0xFF.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetReadInstruction(). */

  uint32_t ReadAddressMode;         /*!< Number of lines the address phase of a read uses.
                                         This parameter can be a value of @ref QSPI_LL_EC_READ_ADDRESS_MODE.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetReadAddressMode(). */

  uint32_t ReadDataMode;            /*!< Number of lines the data phase of a read uses.
                                         This parameter can be a value of @ref QSPI_LL_EC_READ_DATA_MODE.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetReadDataMode(). */

  uint32_t ReadDummyCycles;         /*!< Dummy clock cycles inserted before the data phase of a read.
                                         This parameter must be a value between 0 and 31.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetReadDummyCycles(). */

  uint32_t WriteInstruction;        /*!< Opcode the direct and indirect write paths send.
                                         This parameter must be a value between 0x00 and 0xFF.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetWriteInstruction(). */

  uint32_t WriteAddressMode;        /*!< Number of lines the address phase of a write uses.
                                         This parameter can be a value of @ref QSPI_LL_EC_WRITE_ADDRESS_MODE.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetWriteAddressMode(). */

  uint32_t WriteDataMode;           /*!< Number of lines the data phase of a write uses.
                                         This parameter can be a value of @ref QSPI_LL_EC_WRITE_DATA_MODE.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetWriteDataMode(). */

  uint32_t WriteDummyCycles;        /*!< Dummy clock cycles inserted before the data phase of a write.
                                         This parameter must be a value between 0 and 31.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetWriteDummyCycles(). */

  uint32_t AddressSize;             /*!< Number of address bytes the DAC and INDAC paths send.
                                         This parameter can be a value of @ref QSPI_LL_EC_ADDRESS_SIZE.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetAddressSize(). */

  uint32_t PageSize;                /*!< Bytes per flash page, used to split writes at page boundaries.
                                         This parameter must be a value between 0 and 4095.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetPageSize(). */

  uint32_t BlockSize;               /*!< Bytes per flash block, used by the write protection logic only.
                                         This parameter can be a value of @ref QSPI_LL_EC_BLOCK_SIZE.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetBlockSize(). */

  uint32_t ChipSelectStartDelay;    /*!< ref_clk periods added between chip select going low and the first bit.
                                         This parameter must be a value between 0 and 255.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetChipSelectStartDelay(). */

  uint32_t ChipSelectEndDelay;      /*!< ref_clk periods added between the last bit and chip select going high.
                                         This parameter must be a value between 0 and 255.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetChipSelectEndDelay(). */

  uint32_t ChipSelectDeassertDelay; /*!< ref_clk periods added to the minimum chip select deselect time of
                                         1 sclk_out + 1 ref_clk.
                                         This parameter must be a value between 0 and 255.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetChipSelectDeassertDelay(). */

  uint32_t ReadCaptureDelay;        /*!< ref_clk periods the read data capture point is pushed back by.
                                         This parameter must be a value between 0 and 15.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetReadCaptureDelay(). */

  uint32_t SamplingEdge;            /*!< ref_clk edge the flash data output is sampled on.
                                         This parameter can be a value of @ref QSPI_LL_EC_SAMPLING_EDGE.

                                         This field can be modified afterwards using unitary function @ref LL_QSPI_SetSamplingEdge(). */
} LL_QSPI_InitTypeDef;

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/* Exported constants --------------------------------------------------------*/
/** @defgroup QSPI_LL_Exported_Constants QSPI Exported Constants
  * @{
  */

/** @defgroup QSPI_LL_EC_MEMORY Memory-mapped window
  * @{
  */
#define LL_QSPI_MEMORY_BASE                QSPI_MEM_BASE  /*!< Base of the AHB window the direct access controller serves (UM324xF memory map) */
#define LL_QSPI_MEMORY_CODE_BASE           QSPI_MEM_CODE_BASE /*!< Same window in the code area (table 3-1), for code executed in place */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_GET_FLAG Get flags defines
  * @brief    Flags of QSPI_IFR, all write-1-to-clear.
  * @{
  */
#define LL_QSPI_FLAG_UDF                   QSPI_IFR_UDFF     /*!< Underflow: the legacy TX FIFO was empty when data was due */
#define LL_QSPI_FLAG_INDCMP                QSPI_IFR_IND_CF   /*!< An indirect operation completed */
#define LL_QSPI_FLAG_INDREJ                QSPI_IFR_IND_RRF  /*!< An indirect request was refused, two are already queued */
#define LL_QSPI_FLAG_WPA                   QSPI_IFR_WPAF     /*!< A write into the protected region was denied */
#define LL_QSPI_FLAG_AHBERR                QSPI_IFR_AHB_AEF  /*!< Illegal AHB access (wrapping write burst, SPLIT/RETRY, or any access while DAC is off) */
#define LL_QSPI_FLAG_INDWTR                QSPI_IFR_IND_TWF  /*!< The indirect transfer watermark was crossed */
#define LL_QSPI_FLAG_ROVF                  QSPI_IFR_ROVF     /*!< Receive overflow, legacy mode only */
#define LL_QSPI_FLAG_TXFNF                 QSPI_IFR_STFNFF   /*!< Legacy TX FIFO level is at or below the QSPI_TXHR threshold */
#define LL_QSPI_FLAG_TXFF                  QSPI_IFR_STFFF    /*!< Legacy TX FIFO is full */
#define LL_QSPI_FLAG_RXFNE                 QSPI_IFR_SRFNEF   /*!< Legacy RX FIFO level is at or above the QSPI_RXHR threshold */
#define LL_QSPI_FLAG_RXFF                  QSPI_IFR_SRFFF    /*!< Legacy RX FIFO is full */
#define LL_QSPI_FLAG_INDRSF                QSPI_IFR_IND_RSFF /*!< The indirect read region of the SRAM is full */
#define LL_QSPI_FLAG_POLLEXP               QSPI_IFR_POLLF    /*!< The automatic polling cycle count of QSPI_PER expired */
#define LL_QSPI_FLAG_ALL                   __LL_QSPI_IFR_ALL_FLAGS /*!< Every flag of QSPI_IFR */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_IT IT defines
  * @brief    Unmask bits of QSPI_IMR. 1 unmasks, 0 masks.
  * @{
  */
#define LL_QSPI_IT_UDF                     QSPI_IMR_UDFF     /*!< Underflow interrupt */
#define LL_QSPI_IT_INDCMP                  QSPI_IMR_IND_CF   /*!< Indirect operation complete interrupt */
#define LL_QSPI_IT_INDREJ                  QSPI_IMR_IND_RRF  /*!< Indirect request refused interrupt */
#define LL_QSPI_IT_WPA                     QSPI_IMR_WPAF     /*!< Write protection violation interrupt */
#define LL_QSPI_IT_AHBERR                  QSPI_IMR_AHB_AEF  /*!< Illegal AHB access interrupt */
#define LL_QSPI_IT_INDWTR                  QSPI_IMR_IND_TWF  /*!< Indirect transfer watermark interrupt */
#define LL_QSPI_IT_ROVF                    QSPI_IMR_ROVF     /*!< Receive overflow interrupt */
#define LL_QSPI_IT_TXFNF                   QSPI_IMR_STFNFF   /*!< Legacy TX FIFO below threshold interrupt */
#define LL_QSPI_IT_TXFF                    QSPI_IMR_STFFF    /*!< Legacy TX FIFO full interrupt */
#define LL_QSPI_IT_RXFNE                   QSPI_IMR_SRFNEF   /*!< Legacy RX FIFO above threshold interrupt */
#define LL_QSPI_IT_RXFF                    QSPI_IMR_SRFFF    /*!< Legacy RX FIFO full interrupt */
#define LL_QSPI_IT_INDRSF                  QSPI_IMR_IND_RSFF /*!< Indirect read SRAM full interrupt */
#define LL_QSPI_IT_POLLEXP                 QSPI_IMR_POLLF    /*!< Automatic polling expiry interrupt */
#define LL_QSPI_IT_ALL                     __LL_QSPI_IFR_ALL_FLAGS /*!< Every interrupt source */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_BAUDRATE_PRESCALER Serial clock prescaler
  * @note   sclk_out = ref_clk / (2 * (BAUD + 1)); ref_clk is clk_sys_pre.
  * @{
  */
#define LL_QSPI_BAUDRATEPRESCALER_DIV2     (0x0UL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 2 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV4     (0x1UL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 4 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV6     (0x2UL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 6 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV8     (0x3UL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 8 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV10    (0x4UL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 10 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV12    (0x5UL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 12 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV14    (0x6UL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 14 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV16    (0x7UL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 16 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV18    (0x8UL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 18 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV20    (0x9UL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 20 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV22    (0xAUL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 22 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV24    (0xBUL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 24 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV26    (0xCUL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 26 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV28    (0xDUL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 28 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV30    (0xEUL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 30 */
#define LL_QSPI_BAUDRATEPRESCALER_DIV32    (0xFUL << QSPI_CR_BAUD_Pos)  /*!< ref_clk / 32 (reset value) */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_CLOCK_MODE Clock polarity and phase
  * @note   Both bits must stay 0 in DDR mode and under the DTR protocol.
  * @{
  */
#define LL_QSPI_CLOCK_MODE_0               0x00000000U                          /*!< CPOL = 0, CPHA = 0 (reset value) */
#define LL_QSPI_CLOCK_MODE_1               QSPI_CR_CPHA                         /*!< CPOL = 0, CPHA = 1 */
#define LL_QSPI_CLOCK_MODE_2               QSPI_CR_CPOL                         /*!< CPOL = 1, CPHA = 0 */
#define LL_QSPI_CLOCK_MODE_3               (QSPI_CR_CPOL | QSPI_CR_CPHA)        /*!< CPOL = 1, CPHA = 1 */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_ACCESS_MODE Access controller selection
  * @{
  */
#define LL_QSPI_ACCESS_MODE_INDIRECT       0x00000000U                          /*!< Neither DAC nor legacy mode: the indirect controllers and STIG serve every transfer */
#define LL_QSPI_ACCESS_MODE_DIRECT         QSPI_CR_DAC_EN                       /*!< Memory-mapped access through the direct access controller (reset value) */
#define LL_QSPI_ACCESS_MODE_LEGACY         (QSPI_CR_LIM_EN | QSPI_CR_DAC_EN)    /*!< Legacy mode: raw TX / RX FIFO access, every other controller bypassed */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_INSTRUCTION_MODE Instruction phase line count
  * @note   Global setting: the manual states it applies to DAC and
  *         INDAC reads and writes and to every STIG command, and when it is
  *         not 1 line it overrides the address and data line counts.
  * @{
  */
#define LL_QSPI_INSTRUCTION_1_LINE         (0x0UL << QSPI_DRIR_IMODE_Pos)  /*!< Standard SPI: opcode on DQ0 only (reset value) */
#define LL_QSPI_INSTRUCTION_2_LINES        (0x1UL << QSPI_DRIR_IMODE_Pos)  /*!< DIO-SPI: opcode, address and data on DQ0 and DQ1 */
#define LL_QSPI_INSTRUCTION_4_LINES        (0x2UL << QSPI_DRIR_IMODE_Pos)  /*!< QIO-SPI: opcode, address and data on DQ0..DQ3 */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_READ_ADDRESS_MODE Read address phase line count
  * @{
  */
#define LL_QSPI_READ_ADDRESS_1_LINE        (0x0UL << QSPI_DRIR_AD_MODE_Pos) /*!< Address on DQ0 only (reset value) */
#define LL_QSPI_READ_ADDRESS_2_LINES       (0x1UL << QSPI_DRIR_AD_MODE_Pos) /*!< Address on DQ0 and DQ1 */
#define LL_QSPI_READ_ADDRESS_4_LINES       (0x2UL << QSPI_DRIR_AD_MODE_Pos) /*!< Address on DQ0..DQ3 */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_READ_DATA_MODE Read data phase line count
  * @{
  */
#define LL_QSPI_READ_DATA_1_LINE           (0x0UL << QSPI_DRIR_DMODE_Pos)   /*!< SIO: data out on DQ0, data in on DQ1 (reset value) */
#define LL_QSPI_READ_DATA_2_LINES          (0x1UL << QSPI_DRIR_DMODE_Pos)   /*!< Dual I/O: data on DQ0 and DQ1 */
#define LL_QSPI_READ_DATA_4_LINES          (0x2UL << QSPI_DRIR_DMODE_Pos)   /*!< Quad I/O: data on DQ0..DQ3 */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_WRITE_ADDRESS_MODE Write address phase line count
  * @{
  */
#define LL_QSPI_WRITE_ADDRESS_1_LINE       (0x0UL << QSPI_DWIR_AD_MODE_Pos) /*!< Address on DQ0 only (reset value) */
#define LL_QSPI_WRITE_ADDRESS_2_LINES      (0x1UL << QSPI_DWIR_AD_MODE_Pos) /*!< Address on DQ0 and DQ1 */
#define LL_QSPI_WRITE_ADDRESS_4_LINES      (0x2UL << QSPI_DWIR_AD_MODE_Pos) /*!< Address on DQ0..DQ3 */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_WRITE_DATA_MODE Write data phase line count
  * @{
  */
#define LL_QSPI_WRITE_DATA_1_LINE          (0x0UL << QSPI_DWIR_DMODE_Pos)   /*!< SIO: data on DQ0 (reset value) */
#define LL_QSPI_WRITE_DATA_2_LINES         (0x1UL << QSPI_DWIR_DMODE_Pos)   /*!< Dual input: data on DQ0 and DQ1 */
#define LL_QSPI_WRITE_DATA_4_LINES         (0x2UL << QSPI_DWIR_DMODE_Pos)   /*!< Quad input: data on DQ0..DQ3 */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_ADDRESS_SIZE Address phase width of the DAC and INDAC paths
  * @note   QSPI_DSCR.AD_SIZE holds (bytes - 1) in four bits, so the field also
  *         accepts widths above four bytes; only 1 to 4 make sense for a SPI
  *         flash.
  * @{
  */
#define LL_QSPI_ADDRESS_SIZE_1BYTE         (0x0UL << QSPI_DSCR_AD_SIZE_Pos) /*!< 1 address byte */
#define LL_QSPI_ADDRESS_SIZE_2BYTES        (0x1UL << QSPI_DSCR_AD_SIZE_Pos) /*!< 2 address bytes, 16-bit addressing */
#define LL_QSPI_ADDRESS_SIZE_3BYTES        (0x2UL << QSPI_DSCR_AD_SIZE_Pos) /*!< 3 address bytes, 24-bit addressing (reset value) */
#define LL_QSPI_ADDRESS_SIZE_4BYTES        (0x3UL << QSPI_DSCR_AD_SIZE_Pos) /*!< 4 address bytes, 32-bit addressing */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_BLOCK_SIZE Flash block size
  * @note   QSPI_DSCR.BK_SIZE is a log2 exponent; the block is 2^BK_SIZE bytes.
  *         Only the write protection logic uses it.
  * @{
  */
#define LL_QSPI_BLOCK_SIZE_1BYTE           (0x0UL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 1 byte per block */
#define LL_QSPI_BLOCK_SIZE_2BYTES          (0x1UL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 2 bytes per block */
#define LL_QSPI_BLOCK_SIZE_4BYTES          (0x2UL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 4 bytes per block */
#define LL_QSPI_BLOCK_SIZE_8BYTES          (0x3UL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 8 bytes per block */
#define LL_QSPI_BLOCK_SIZE_16BYTES         (0x4UL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 16 bytes per block */
#define LL_QSPI_BLOCK_SIZE_32BYTES         (0x5UL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 32 bytes per block */
#define LL_QSPI_BLOCK_SIZE_64BYTES         (0x6UL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 64 bytes per block */
#define LL_QSPI_BLOCK_SIZE_128BYTES        (0x7UL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 128 bytes per block */
#define LL_QSPI_BLOCK_SIZE_256BYTES        (0x8UL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 256 bytes per block */
#define LL_QSPI_BLOCK_SIZE_512BYTES        (0x9UL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 512 bytes per block */
#define LL_QSPI_BLOCK_SIZE_1KBYTE          (0xAUL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 1 KB per block */
#define LL_QSPI_BLOCK_SIZE_2KBYTES         (0xBUL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 2 KB per block */
#define LL_QSPI_BLOCK_SIZE_4KBYTES         (0xCUL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 4 KB per block */
#define LL_QSPI_BLOCK_SIZE_8KBYTES         (0xDUL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 8 KB per block */
#define LL_QSPI_BLOCK_SIZE_16KBYTES        (0xEUL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 16 KB per block */
#define LL_QSPI_BLOCK_SIZE_32KBYTES        (0xFUL  << QSPI_DSCR_BK_SIZE_Pos) /*!< 32 KB per block */
#define LL_QSPI_BLOCK_SIZE_64KBYTES        (0x10UL << QSPI_DSCR_BK_SIZE_Pos) /*!< 64 KB per block (reset value) */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_DEVICE_SIZE Device size seen by the AHB decoder
  * @note   Only used when the AHB decoder is enabled; the manual adds
  *         that the AHB decoder is not supported on this chip, so the field is
  *         inert here.
  * @{
  */
#define LL_QSPI_DEVICE_SIZE_512MB          (0x0UL << QSPI_DSCR_CS_SIZE_Pos) /*!< 512 MB (reset value) */
#define LL_QSPI_DEVICE_SIZE_1GB            (0x1UL << QSPI_DSCR_CS_SIZE_Pos) /*!< 1 GB */
#define LL_QSPI_DEVICE_SIZE_2GB            (0x2UL << QSPI_DSCR_CS_SIZE_Pos) /*!< 2 GB */
#define LL_QSPI_DEVICE_SIZE_4GB            (0x3UL << QSPI_DSCR_CS_SIZE_Pos) /*!< 4 GB */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_SAMPLING_EDGE Read data sampling edge
  * @{
  */
#define LL_QSPI_SAMPLING_EDGE_FALLING      0x00000000U   /*!< Sample the flash data output on the falling edge of ref_clk (reset value) */
#define LL_QSPI_SAMPLING_EDGE_RISING       QSPI_RDCR_SMES /*!< Sample the flash data output on the rising edge of ref_clk */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_POLLING_BIT Polled bit of the flash status byte
  * @{
  */
#define LL_QSPI_POLLING_BIT_0              (0x0UL << QSPI_WCR_PBIND_Pos) /*!< Poll bit 0 of QSPI_PFSR, the write-in-progress bit of a standard device (reset value) */
#define LL_QSPI_POLLING_BIT_1              (0x1UL << QSPI_WCR_PBIND_Pos) /*!< Poll bit 1 of QSPI_PFSR */
#define LL_QSPI_POLLING_BIT_2              (0x2UL << QSPI_WCR_PBIND_Pos) /*!< Poll bit 2 of QSPI_PFSR */
#define LL_QSPI_POLLING_BIT_3              (0x3UL << QSPI_WCR_PBIND_Pos) /*!< Poll bit 3 of QSPI_PFSR */
#define LL_QSPI_POLLING_BIT_4              (0x4UL << QSPI_WCR_PBIND_Pos) /*!< Poll bit 4 of QSPI_PFSR */
#define LL_QSPI_POLLING_BIT_5              (0x5UL << QSPI_WCR_PBIND_Pos) /*!< Poll bit 5 of QSPI_PFSR */
#define LL_QSPI_POLLING_BIT_6              (0x6UL << QSPI_WCR_PBIND_Pos) /*!< Poll bit 6 of QSPI_PFSR */
#define LL_QSPI_POLLING_BIT_7              (0x7UL << QSPI_WCR_PBIND_Pos) /*!< Poll bit 7 of QSPI_PFSR */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_POLLING_MATCH Polarity the polled bit must reach
  * @{
  */
#define LL_QSPI_POLLING_MATCH_0            0x00000000U  /*!< The write is complete when the polled bit reads 0 (reset value) */
#define LL_QSPI_POLLING_MATCH_1            QSPI_WCR_PPLT /*!< The write is complete when the polled bit reads 1 */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_COMMAND_ADDRESS_SIZE STIG address phase width
  * @{
  */
#define LL_QSPI_COMMAND_ADDRESS_1BYTE      (0x0UL << QSPI_FCR_AD_NUM_Pos) /*!< 1 address byte */
#define LL_QSPI_COMMAND_ADDRESS_2BYTES     (0x1UL << QSPI_FCR_AD_NUM_Pos) /*!< 2 address bytes */
#define LL_QSPI_COMMAND_ADDRESS_3BYTES     (0x2UL << QSPI_FCR_AD_NUM_Pos) /*!< 3 address bytes */
#define LL_QSPI_COMMAND_ADDRESS_4BYTES     (0x3UL << QSPI_FCR_AD_NUM_Pos) /*!< 4 address bytes */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_COMMAND_READ_SIZE STIG read data length
  * @{
  */
#define LL_QSPI_COMMAND_READ_1BYTE         (0x0UL << QSPI_FCR_RD_NUM_Pos) /*!< Read 1 byte into QSPI_FCRLR */
#define LL_QSPI_COMMAND_READ_2BYTES        (0x1UL << QSPI_FCR_RD_NUM_Pos) /*!< Read 2 bytes */
#define LL_QSPI_COMMAND_READ_3BYTES        (0x2UL << QSPI_FCR_RD_NUM_Pos) /*!< Read 3 bytes */
#define LL_QSPI_COMMAND_READ_4BYTES        (0x3UL << QSPI_FCR_RD_NUM_Pos) /*!< Read 4 bytes */
#define LL_QSPI_COMMAND_READ_5BYTES        (0x4UL << QSPI_FCR_RD_NUM_Pos) /*!< Read 5 bytes, one of them in QSPI_FCRHR */
#define LL_QSPI_COMMAND_READ_6BYTES        (0x5UL << QSPI_FCR_RD_NUM_Pos) /*!< Read 6 bytes */
#define LL_QSPI_COMMAND_READ_7BYTES        (0x6UL << QSPI_FCR_RD_NUM_Pos) /*!< Read 7 bytes */
#define LL_QSPI_COMMAND_READ_8BYTES        (0x7UL << QSPI_FCR_RD_NUM_Pos) /*!< Read 8 bytes, the maximum */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_COMMAND_WRITE_SIZE STIG write data length
  * @{
  */
#define LL_QSPI_COMMAND_WRITE_1BYTE        (0x0UL << QSPI_FCR_WD_NUM_Pos) /*!< Send 1 byte from QSPI_FCWLR */
#define LL_QSPI_COMMAND_WRITE_2BYTES       (0x1UL << QSPI_FCR_WD_NUM_Pos) /*!< Send 2 bytes */
#define LL_QSPI_COMMAND_WRITE_3BYTES       (0x2UL << QSPI_FCR_WD_NUM_Pos) /*!< Send 3 bytes */
#define LL_QSPI_COMMAND_WRITE_4BYTES       (0x3UL << QSPI_FCR_WD_NUM_Pos) /*!< Send 4 bytes */
#define LL_QSPI_COMMAND_WRITE_5BYTES       (0x4UL << QSPI_FCR_WD_NUM_Pos) /*!< Send 5 bytes, one of them from QSPI_FCWHR */
#define LL_QSPI_COMMAND_WRITE_6BYTES       (0x5UL << QSPI_FCR_WD_NUM_Pos) /*!< Send 6 bytes */
#define LL_QSPI_COMMAND_WRITE_7BYTES       (0x6UL << QSPI_FCR_WD_NUM_Pos) /*!< Send 7 bytes */
#define LL_QSPI_COMMAND_WRITE_8BYTES       (0x7UL << QSPI_FCR_WD_NUM_Pos) /*!< Send 8 bytes, the maximum */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_TRIGGER_RANGE Indirect AHB trigger window width
  * @note   QSPI_ITARR.RNGW is a log2 exponent: the window covers 2^RNGW bytes
  *         starting at QSPI_IATR.
  * @{
  */
#define LL_QSPI_TRIGGER_RANGE_1BYTE        (0x0UL << QSPI_ITARR_RNGW_Pos)  /*!< 1 byte */
#define LL_QSPI_TRIGGER_RANGE_2BYTES       (0x1UL << QSPI_ITARR_RNGW_Pos)  /*!< 2 bytes */
#define LL_QSPI_TRIGGER_RANGE_4BYTES       (0x2UL << QSPI_ITARR_RNGW_Pos)  /*!< 4 bytes */
#define LL_QSPI_TRIGGER_RANGE_8BYTES       (0x3UL << QSPI_ITARR_RNGW_Pos)  /*!< 8 bytes */
#define LL_QSPI_TRIGGER_RANGE_16BYTES      (0x4UL << QSPI_ITARR_RNGW_Pos)  /*!< 16 bytes, enough for a 16-beat burst (reset value) */
#define LL_QSPI_TRIGGER_RANGE_32BYTES      (0x5UL << QSPI_ITARR_RNGW_Pos)  /*!< 32 bytes */
#define LL_QSPI_TRIGGER_RANGE_64BYTES      (0x6UL << QSPI_ITARR_RNGW_Pos)  /*!< 64 bytes */
#define LL_QSPI_TRIGGER_RANGE_128BYTES     (0x7UL << QSPI_ITARR_RNGW_Pos)  /*!< 128 bytes */
#define LL_QSPI_TRIGGER_RANGE_256BYTES     (0x8UL << QSPI_ITARR_RNGW_Pos)  /*!< 256 bytes */
#define LL_QSPI_TRIGGER_RANGE_512BYTES     (0x9UL << QSPI_ITARR_RNGW_Pos)  /*!< 512 bytes */
#define LL_QSPI_TRIGGER_RANGE_1KBYTE       (0xAUL << QSPI_ITARR_RNGW_Pos)  /*!< 1 KB */
#define LL_QSPI_TRIGGER_RANGE_2KBYTES      (0xBUL << QSPI_ITARR_RNGW_Pos)  /*!< 2 KB */
#define LL_QSPI_TRIGGER_RANGE_4KBYTES      (0xCUL << QSPI_ITARR_RNGW_Pos)  /*!< 4 KB */
#define LL_QSPI_TRIGGER_RANGE_8KBYTES      (0xDUL << QSPI_ITARR_RNGW_Pos)  /*!< 8 KB */
#define LL_QSPI_TRIGGER_RANGE_16KBYTES     (0xEUL << QSPI_ITARR_RNGW_Pos)  /*!< 16 KB */
#define LL_QSPI_TRIGGER_RANGE_32KBYTES     (0xFUL << QSPI_ITARR_RNGW_Pos)  /*!< 32 KB */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_DMA_SINGLE_SIZE Bytes per DMA single request
  * @note   QSPI_DMACR.SNUMB is a log2 exponent. Set it to a
  *         whole number of words, and make sure the total byte count divides
  *         exactly into bursts plus singles.
  * @{
  */
#define LL_QSPI_DMA_SINGLE_1BYTE           (0x0UL << QSPI_DMACR_SNUMB_Pos) /*!< 1 byte per single request (reset value) */
#define LL_QSPI_DMA_SINGLE_2BYTES          (0x1UL << QSPI_DMACR_SNUMB_Pos) /*!< 2 bytes per single request */
#define LL_QSPI_DMA_SINGLE_4BYTES          (0x2UL << QSPI_DMACR_SNUMB_Pos) /*!< 4 bytes (one word) per single request */
#define LL_QSPI_DMA_SINGLE_8BYTES          (0x3UL << QSPI_DMACR_SNUMB_Pos) /*!< 8 bytes per single request */
#define LL_QSPI_DMA_SINGLE_16BYTES         (0x4UL << QSPI_DMACR_SNUMB_Pos) /*!< 16 bytes per single request */
#define LL_QSPI_DMA_SINGLE_32BYTES         (0x5UL << QSPI_DMACR_SNUMB_Pos) /*!< 32 bytes per single request */
#define LL_QSPI_DMA_SINGLE_64BYTES         (0x6UL << QSPI_DMACR_SNUMB_Pos) /*!< 64 bytes per single request */
#define LL_QSPI_DMA_SINGLE_128BYTES        (0x7UL << QSPI_DMACR_SNUMB_Pos) /*!< 128 bytes per single request */
#define LL_QSPI_DMA_SINGLE_256BYTES        (0x8UL << QSPI_DMACR_SNUMB_Pos) /*!< 256 bytes per single request */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_DMA_BURST_SIZE Bytes per DMA burst request
  * @note   QSPI_DMACR.BNUMB is a log2 exponent. When the
  *         SRAM cannot offer that many bytes, or when fewer than that many
  *         bytes remain, the controller falls back to single requests.
  * @{
  */
#define LL_QSPI_DMA_BURST_1BYTE            (0x0UL << QSPI_DMACR_BNUMB_Pos) /*!< 1 byte per burst request (reset value) */
#define LL_QSPI_DMA_BURST_2BYTES           (0x1UL << QSPI_DMACR_BNUMB_Pos) /*!< 2 bytes per burst request */
#define LL_QSPI_DMA_BURST_4BYTES           (0x2UL << QSPI_DMACR_BNUMB_Pos) /*!< 4 bytes per burst request */
#define LL_QSPI_DMA_BURST_8BYTES           (0x3UL << QSPI_DMACR_BNUMB_Pos) /*!< 8 bytes per burst request */
#define LL_QSPI_DMA_BURST_16BYTES          (0x4UL << QSPI_DMACR_BNUMB_Pos) /*!< 16 bytes per burst request */
#define LL_QSPI_DMA_BURST_32BYTES          (0x5UL << QSPI_DMACR_BNUMB_Pos) /*!< 32 bytes per burst request */
#define LL_QSPI_DMA_BURST_64BYTES          (0x6UL << QSPI_DMACR_BNUMB_Pos) /*!< 64 bytes per burst request */
#define LL_QSPI_DMA_BURST_128BYTES         (0x7UL << QSPI_DMACR_BNUMB_Pos) /*!< 128 bytes per burst request */
#define LL_QSPI_DMA_BURST_256BYTES         (0x8UL << QSPI_DMACR_BNUMB_Pos) /*!< 256 bytes per burst request */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_DMA_REQUEST DMA handshake numbers
  * @note   See um324xf_ll_dma.h and the manual's DMA handshake tables. Pass them to
  *         LL_DMA_SetSourcePeriphRequest() / LL_DMA_SetDestinationPeriphRequest().
  *         Other peripherals share each number; only one may be selected.
  * @{
  */
#define LL_QSPI_DMA1_REQUEST_RX            8U  /*!< DMA1 handshake number of the indirect read (QSPI_RX) channel */
#define LL_QSPI_DMA1_REQUEST_TX            9U  /*!< DMA1 handshake number of the indirect write (QSPI_TX) channel */
#define LL_QSPI_DMA2_REQUEST_TX            5U  /*!< DMA2 handshake number of the indirect write (QSPI_TX) channel */
#define LL_QSPI_DMA2_REQUEST_RX            6U  /*!< DMA2 handshake number of the indirect read (QSPI_RX) channel */
/**
  * @}
  */

/** @defgroup QSPI_LL_EC_LIMITS Field limits
  * @{
  */
#define LL_QSPI_PAGE_SIZE_MAX              4095U  /*!< Largest value QSPI_DSCR.PA_SIZE takes (12 bits) */
#define LL_QSPI_DUMMY_CYCLES_MAX           31U    /*!< Largest value QSPI_DRIR.DCYC / QSPI_DWIR.DCYC take (5 bits) */
#define LL_QSPI_COMMAND_DUMMY_CYCLES_MAX   31U    /*!< Largest value QSPI_FCR.DUM_NUM takes (5 bits) */
#define LL_QSPI_DELAY_MAX                  255U   /*!< Largest value each QSPI_DDLR delay field takes (8 bits) */
#define LL_QSPI_READ_CAPTURE_DELAY_MAX     15U    /*!< Largest value QSPI_RDCR.DLYR takes (4 bits) */
#define LL_QSPI_TRANSFER_DELAY_MAX         15U    /*!< Largest value QSPI_RDCR.DLYT takes (4 bits) */
#define LL_QSPI_FIFO_THRESHOLD_MAX         31U    /*!< Largest value QSPI_TXHR.TXTH / QSPI_RXHR.RXTH take (5 bits) */
#define LL_QSPI_POLLING_COUNT_MAX          255U   /*!< Largest value QSPI_WCR.PCNT takes (8 bits) */
#define LL_QSPI_POLLING_REPEAT_DELAY_MAX   255U   /*!< Largest value QSPI_WCR.PREPD takes (8 bits) */
#define LL_QSPI_SRAM_PARTITION_MIN         1U     /*!< Smallest legal QSPI_SPR.SRAMPS: 0x00 is forbidden */
#define LL_QSPI_SRAM_PARTITION_MAX         254U   /*!< Largest legal QSPI_SPR.SRAMPS: 0xFF is forbidden */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macros -----------------------------------------------------------*/
/** @defgroup QSPI_LL_Exported_Macros QSPI Exported Macros
  * @{
  */

/** @defgroup QSPI_LL_EM_WRITE_READ Common write and read registers macros
  * @{
  */

/**
  * @brief  Write a value in a QSPI register
  * @param  __INSTANCE__ QSPI Instance
  * @param  __REG__ Register to be written
  * @param  __VALUE__ Value to be written in the register
  * @retval None
  */
#define LL_QSPI_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG((__INSTANCE__)->__REG__, (__VALUE__))

/**
  * @brief  Read a value in a QSPI register
  * @param  __INSTANCE__ QSPI Instance
  * @param  __REG__ Register to be read
  * @retval Register value
  */
#define LL_QSPI_ReadReg(__INSTANCE__, __REG__) READ_REG((__INSTANCE__)->__REG__)

/**
  * @}
  */

/** @defgroup QSPI_LL_EM_HELPER Helper macros
  * @{
  */

/**
  * @brief  Serial clock frequency produced by a prescaler setting.
  * @note   sclk_out = ref_clk / (2 * (BAUD + 1)).
  * @param  __REFCLK__ ref_clk frequency in Hz, see @ref LL_QSPI_GetKernelClockFreq()
  * @param  __PRESCALER__ This parameter can be one of @ref QSPI_LL_EC_BAUDRATE_PRESCALER
  * @retval Serial clock frequency in Hz
  */
#define __LL_QSPI_CALC_SCLK_FREQ(__REFCLK__, __PRESCALER__)                    \
  ((__REFCLK__) / (2UL * ((((uint32_t)(__PRESCALER__) & QSPI_CR_BAUD_Msk) >> QSPI_CR_BAUD_Pos) + 1UL)))

/**
  * @brief  Number of address bytes a @ref QSPI_LL_EC_ADDRESS_SIZE value stands for.
  * @param  __ADDRESSSIZE__ This parameter can be one of @ref QSPI_LL_EC_ADDRESS_SIZE
  * @retval Number of address bytes
  */
#define __LL_QSPI_ADDRESS_BYTES(__ADDRESSSIZE__)                               \
  (((((uint32_t)(__ADDRESSSIZE__)) & QSPI_DSCR_AD_SIZE_Msk) >> QSPI_DSCR_AD_SIZE_Pos) + 1UL)

/**
  * @brief  Number of indirect read addresses a QSPI_SPR.SRAMPS value reserves.
  * @note   Indirect read gets SRAMPS + 1 addresses, indirect write the
  *         remaining 256 - SRAMPS.
  * @param  __SRAMPS__ Value between @ref LL_QSPI_SRAM_PARTITION_MIN and @ref LL_QSPI_SRAM_PARTITION_MAX
  * @retval Number of SRAM addresses given to the indirect read controller
  */
#define __LL_QSPI_SRAM_READ_ADDRESSES(__SRAMPS__)   (((uint32_t)(__SRAMPS__)) + 1UL)

/**
  * @brief  Number of indirect write addresses a QSPI_SPR.SRAMPS value reserves.
  * @param  __SRAMPS__ Value between @ref LL_QSPI_SRAM_PARTITION_MIN and @ref LL_QSPI_SRAM_PARTITION_MAX
  * @retval Number of SRAM addresses given to the indirect write controller
  */
#define __LL_QSPI_SRAM_WRITE_ADDRESSES(__SRAMPS__)  (256UL - ((uint32_t)(__SRAMPS__)))

/**
  * @}
  */

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup QSPI_LL_Exported_Functions QSPI Exported Functions
  * @{
  */

/** @defgroup QSPI_LL_EF_Configuration Controller configuration
  * @{
  */

/**
  * @brief  Enable the QSPI controller.
  * @note   Reset value is 1: the controller is already running after reset.
  *         Every static configuration field must be
  *         written before this bit is set, because the paths those fields feed
  *         have no metastability protection.
  * @rmtoll CR           EN            LL_QSPI_Enable
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_Enable(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->CR, QSPI_CR_EN);
}

/**
  * @brief  Disable the QSPI controller.
  * @note   The controller stops once the data word in flight has been
  *         transferred; every output enable then goes away and the pins become
  *         inputs. Wait for
  *         @ref LL_QSPI_IsActiveFlag_IDLE() before assuming the bus is quiet.
  * @rmtoll CR           EN            LL_QSPI_Disable
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_Disable(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->CR, QSPI_CR_EN);
}

/**
  * @brief  Check whether the QSPI controller is enabled.
  * @rmtoll CR           EN            LL_QSPI_IsEnabled
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabled(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->CR, QSPI_CR_EN) == QSPI_CR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the serial interface and the pipeline are idle.
  * @note   This is the only "safe to reconfigure" indication the controller
  *         offers, and it is active high: 1 means idle. It is a retimed
  *         signal, so the manual asks for a further wait of at least
  *         four ref_clk periods after it reads 1 before any configuration
  *         field is changed. The manual makes polling it step 1 of the
  *         reconfiguration sequence.
  * @rmtoll CR           IDLES         LL_QSPI_IsActiveFlag_IDLE
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_IDLE(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->CR, QSPI_CR_IDLES) == QSPI_CR_IDLES) ? 1UL : 0UL);
}

/**
  * @brief  Set the serial clock prescaler.
  * @note   sclk_out = ref_clk / (2 * (BAUD + 1)); ref_clk is clk_sys_pre, not
  *         the APB3 clock. Program it before the controller
  *         is enabled.
  * @rmtoll CR           BAUD          LL_QSPI_SetBaudRatePrescaler
  * @param  QSPIx QSPI Instance
  * @param  Prescaler This parameter can be one of @ref QSPI_LL_EC_BAUDRATE_PRESCALER
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetBaudRatePrescaler(QSPI_TypeDef *QSPIx, uint32_t Prescaler)
{
  MODIFY_REG(QSPIx->CR, QSPI_CR_BAUD, Prescaler);
}

/**
  * @brief  Get the serial clock prescaler.
  * @rmtoll CR           BAUD          LL_QSPI_GetBaudRatePrescaler
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_BAUDRATE_PRESCALER
  */
__STATIC_INLINE uint32_t LL_QSPI_GetBaudRatePrescaler(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->CR, QSPI_CR_BAUD));
}

/**
  * @brief  Set the serial clock polarity and phase together.
  * @note   Both must be 0 when a DDR read command or the DTR protocol is in
  *         use.
  * @rmtoll CR           CPOL          LL_QSPI_SetClockMode\n
  *         CR           CPHA          LL_QSPI_SetClockMode
  * @param  QSPIx QSPI Instance
  * @param  ClockMode This parameter can be one of @ref QSPI_LL_EC_CLOCK_MODE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetClockMode(QSPI_TypeDef *QSPIx, uint32_t ClockMode)
{
  MODIFY_REG(QSPIx->CR, QSPI_CR_CPOL | QSPI_CR_CPHA, ClockMode);
}

/**
  * @brief  Get the serial clock polarity and phase.
  * @rmtoll CR           CPOL          LL_QSPI_GetClockMode\n
  *         CR           CPHA          LL_QSPI_GetClockMode
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_CLOCK_MODE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetClockMode(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->CR, QSPI_CR_CPOL | QSPI_CR_CPHA));
}

/**
  * @brief  Enable the direct access controller, that is the memory-mapped path.
  * @note   Reset value is 1. While it is set, every AHB access to the QSPI
  *         window that does not fall in the indirect trigger range becomes a
  *         flash read or page program. With both DAC and
  *         the indirect controllers off, an AHB access raises an error
  *         response and the AHBERR flag.
  * @rmtoll CR           DAC_EN        LL_QSPI_EnableDirectAccess
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableDirectAccess(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->CR, QSPI_CR_DAC_EN);
}

/**
  * @brief  Disable the direct access controller.
  * @note   This is how the driver leaves memory-mapped mode: there is no abort
  *         bit for this path. The controller finishes the data word in flight
  *         and then stops, so poll @ref LL_QSPI_IsActiveFlag_IDLE() before
  *         changing anything.
  * @rmtoll CR           DAC_EN        LL_QSPI_DisableDirectAccess
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableDirectAccess(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->CR, QSPI_CR_DAC_EN);
}

/**
  * @brief  Check whether the direct access controller is enabled.
  * @rmtoll CR           DAC_EN        LL_QSPI_IsEnabledDirectAccess
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledDirectAccess(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->CR, QSPI_CR_DAC_EN) == QSPI_CR_DAC_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable legacy mode, raw access to the TX and RX FIFOs.
  * @note   In legacy mode every AHB write to any address of the QSPI window is
  *         pushed into the TX FIFO and every AHB read pops the RX FIFO,
  *         bypassing the direct, indirect and STIG controllers.
  *         The core is bidirectional: to read n bytes,
  *         n dummy bytes must also be written, and the same number of bytes
  *         comes back.
  * @rmtoll CR           LIM_EN        LL_QSPI_EnableLegacyMode
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableLegacyMode(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->CR, QSPI_CR_LIM_EN);
}

/**
  * @brief  Disable legacy mode.
  * @rmtoll CR           LIM_EN        LL_QSPI_DisableLegacyMode
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableLegacyMode(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->CR, QSPI_CR_LIM_EN);
}

/**
  * @brief  Check whether legacy mode is enabled.
  * @rmtoll CR           LIM_EN        LL_QSPI_IsEnabledLegacyMode
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledLegacyMode(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->CR, QSPI_CR_LIM_EN) == QSPI_CR_LIM_EN) ? 1UL : 0UL);
}

/**
  * @brief  Select which access controller serves the transfers.
  * @note   Convenience wrapper over DAC_EN and LIM_EN; the indirect
  *         controllers and STIG are always available and are not gated by a
  *         bit of their own.
  * @rmtoll CR           DAC_EN        LL_QSPI_SetAccessMode\n
  *         CR           LIM_EN        LL_QSPI_SetAccessMode
  * @param  QSPIx QSPI Instance
  * @param  AccessMode This parameter can be one of @ref QSPI_LL_EC_ACCESS_MODE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetAccessMode(QSPI_TypeDef *QSPIx, uint32_t AccessMode)
{
  MODIFY_REG(QSPIx->CR, QSPI_CR_DAC_EN | QSPI_CR_LIM_EN, AccessMode);
}

/**
  * @brief  Get the selected access controller.
  * @rmtoll CR           DAC_EN        LL_QSPI_GetAccessMode\n
  *         CR           LIM_EN        LL_QSPI_GetAccessMode
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_ACCESS_MODE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetAccessMode(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->CR, QSPI_CR_DAC_EN | QSPI_CR_LIM_EN));
}

/**
  * @brief  Enable the DMA peripheral request interface.
  * @note   The interface only serves the two indirect controllers. It must be
  *         off whenever a bus master other than the DMA drives the indirect
  *         transfer, or the requests will fight for the SRAM.
  * @rmtoll CR           DMA_EN        LL_QSPI_EnableDMAReq
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableDMAReq(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->CR, QSPI_CR_DMA_EN);
}

/**
  * @brief  Disable the DMA peripheral request interface.
  * @rmtoll CR           DMA_EN        LL_QSPI_DisableDMAReq
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableDMAReq(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->CR, QSPI_CR_DMA_EN);
}

/**
  * @brief  Check whether the DMA peripheral request interface is enabled.
  * @rmtoll CR           DMA_EN        LL_QSPI_IsEnabledDMAReq
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledDMAReq(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->CR, QSPI_CR_DMA_EN) == QSPI_CR_DMA_EN) ? 1UL : 0UL);
}

/**
  * @brief  Drive the write protect pin of the flash device.
  * @note   The pin only exists in single and dual transfer modes; in quad mode
  *         it carries data and this bit is ignored.
  * @rmtoll CR           SWPP          LL_QSPI_EnableWriteProtectPin
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableWriteProtectPin(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->CR, QSPI_CR_SWPP);
}

/**
  * @brief  Release the write protect pin of the flash device.
  * @rmtoll CR           SWPP          LL_QSPI_DisableWriteProtectPin
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableWriteProtectPin(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->CR, QSPI_CR_SWPP);
}

/**
  * @brief  Check whether the write protect pin is driven.
  * @rmtoll CR           SWPP          LL_QSPI_IsEnabledWriteProtectPin
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledWriteProtectPin(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->CR, QSPI_CR_SWPP) == QSPI_CR_SWPP) ? 1UL : 0UL);
}

/**
  * @brief  Enable AHB address remapping.
  * @note   Direct access path only: the received AHB address is sent to the
  *         flash as address + QSPI_RAR. The
  *         manual recommends disabling the controller before QSPI_RAR is
  *         changed.
  * @rmtoll CR           AR_EN         LL_QSPI_EnableAddressRemap
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableAddressRemap(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->CR, QSPI_CR_AR_EN);
}

/**
  * @brief  Disable AHB address remapping, back to a 1:1 mapping.
  * @rmtoll CR           AR_EN         LL_QSPI_DisableAddressRemap
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableAddressRemap(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->CR, QSPI_CR_AR_EN);
}

/**
  * @brief  Check whether AHB address remapping is enabled.
  * @rmtoll CR           AR_EN         LL_QSPI_IsEnabledAddressRemap
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledAddressRemap(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->CR, QSPI_CR_AR_EN) == QSPI_CR_AR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enter XIP mode on the next read instruction.
  * @note   Set this once the attached device is known to be ready for XIP: the
  *         controller then sends the command sequence including the mode bits
  *         of QSPI_MBR. Clearing the bit is not
  *         enough to leave XIP mode - the device only notices at the next read
  *         instruction, so at least one read must follow the clear.
  * @rmtoll CR           XIPNX         LL_QSPI_EnableXIPNext
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableXIPNext(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->CR, QSPI_CR_XIPNX);
}

/**
  * @brief  Ask the controller to leave XIP mode after the next read instruction.
  * @note   See @ref LL_QSPI_EnableXIPNext() for the exit sequence.
  * @rmtoll CR           XIPNX         LL_QSPI_DisableXIPNext
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableXIPNext(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->CR, QSPI_CR_XIPNX);
}

/**
  * @brief  Check whether XIP entry at the next read instruction is armed.
  * @rmtoll CR           XIPNX         LL_QSPI_IsEnabledXIPNext
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledXIPNext(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->CR, QSPI_CR_XIPNX) == QSPI_CR_XIPNX) ? 1UL : 0UL);
}

/**
  * @brief  Enter XIP mode immediately.
  * @note   Use this when the device wakes up already in XIP, for example
  *         because XIP is enabled in its non-volatile configuration. The
  *         controller assumes the next read is an XIP read and does not send a
  *         read opcode at all.
  * @rmtoll CR           XIPIM         LL_QSPI_EnableXIPImmediate
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableXIPImmediate(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->CR, QSPI_CR_XIPIM);
}

/**
  * @brief  Stop assuming the device is already in XIP mode.
  * @note   As with @ref LL_QSPI_DisableXIPNext(), one more read instruction
  *         must be issued before the device itself is out of XIP.
  * @rmtoll CR           XIPIM         LL_QSPI_DisableXIPImmediate
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableXIPImmediate(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->CR, QSPI_CR_XIPIM);
}

/**
  * @brief  Check whether immediate XIP mode is selected.
  * @rmtoll CR           XIPIM         LL_QSPI_IsEnabledXIPImmediate
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledXIPImmediate(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->CR, QSPI_CR_XIPIM) == QSPI_CR_XIPIM) ? 1UL : 0UL);
}

/**
  * @brief  Enable the AHB address decoder.
  * @warning The manual states that the AHB decoder is not supported on
  *          this chip and that QSPI_DSCR.CS_SIZE, the field it would use, has
  *          no effect. The bit is exposed because the manual documents it, but
  *          it has no known use here.
  * @rmtoll CR           AD_EN         LL_QSPI_EnableAHBDecoder
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableAHBDecoder(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->CR, QSPI_CR_AD_EN);
}

/**
  * @brief  Disable the AHB address decoder.
  * @rmtoll CR           AD_EN         LL_QSPI_DisableAHBDecoder
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableAHBDecoder(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->CR, QSPI_CR_AD_EN);
}

/**
  * @brief  Check whether the AHB address decoder is enabled.
  * @rmtoll CR           AD_EN         LL_QSPI_IsEnabledAHBDecoder
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledAHBDecoder(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->CR, QSPI_CR_AD_EN) == QSPI_CR_AD_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the DTR protocol.
  * @note   Set this only for devices that run *every* command in DTR, so that
  *         the device takes the edge mode from its own configuration registers
  *         instead of from the opcode. A DTR read command that has to be sent
  *         as STR needs this bit clear and QSPI_DRIR.DDRM set instead.
  * @rmtoll CR           DTRM          LL_QSPI_EnableDTRProtocol
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableDTRProtocol(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->CR, QSPI_CR_DTRM);
}

/**
  * @brief  Disable the DTR protocol.
  * @rmtoll CR           DTRM          LL_QSPI_DisableDTRProtocol
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableDTRProtocol(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->CR, QSPI_CR_DTRM);
}

/**
  * @brief  Check whether the DTR protocol is enabled.
  * @rmtoll CR           DTRM          LL_QSPI_IsEnabledDTRProtocol
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledDTRProtocol(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->CR, QSPI_CR_DTRM) == QSPI_CR_DTRM) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_ReadInstruction Read instruction and its phases
  * @{
  */

/**
  * @brief  Set the opcode the read paths send.
  * @note   Reset value is 0x03, the basic read every device supports.
  *         Not used while the device is in XIP mode.
  * @rmtoll DRIR         RINST         LL_QSPI_SetReadInstruction
  * @param  QSPIx QSPI Instance
  * @param  Instruction Between 0x00 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetReadInstruction(QSPI_TypeDef *QSPIx, uint32_t Instruction)
{
  MODIFY_REG(QSPIx->DRIR, QSPI_DRIR_RINST, Instruction << QSPI_DRIR_RINST_Pos);
}

/**
  * @brief  Get the opcode the read paths send.
  * @rmtoll DRIR         RINST         LL_QSPI_GetReadInstruction
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00 and 0xFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetReadInstruction(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DRIR, QSPI_DRIR_RINST) >> QSPI_DRIR_RINST_Pos);
}

/**
  * @brief  Set the number of lines the instruction phase uses.
  * @note   Although the field lives in the read instruction register, it is a
  *         global setting that also covers direct and indirect writes and
  *         every STIG command. A non-zero value makes the
  *         address and data phases use the same number of lines and the
  *         per-phase settings of QSPI_DRIR and QSPI_DWIR are then ignored.
  * @rmtoll DRIR         IMODE         LL_QSPI_SetInstructionMode
  * @param  QSPIx QSPI Instance
  * @param  Mode This parameter can be one of @ref QSPI_LL_EC_INSTRUCTION_MODE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetInstructionMode(QSPI_TypeDef *QSPIx, uint32_t Mode)
{
  MODIFY_REG(QSPIx->DRIR, QSPI_DRIR_IMODE, Mode);
}

/**
  * @brief  Get the number of lines the instruction phase uses.
  * @rmtoll DRIR         IMODE         LL_QSPI_GetInstructionMode
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_INSTRUCTION_MODE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetInstructionMode(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DRIR, QSPI_DRIR_IMODE));
}

/**
  * @brief  Set the number of lines the address phase of a read uses.
  * @note   Ignored when @ref LL_QSPI_SetInstructionMode() is not 1 line.
  * @rmtoll DRIR         AD_MODE       LL_QSPI_SetReadAddressMode
  * @param  QSPIx QSPI Instance
  * @param  Mode This parameter can be one of @ref QSPI_LL_EC_READ_ADDRESS_MODE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetReadAddressMode(QSPI_TypeDef *QSPIx, uint32_t Mode)
{
  MODIFY_REG(QSPIx->DRIR, QSPI_DRIR_AD_MODE, Mode);
}

/**
  * @brief  Get the number of lines the address phase of a read uses.
  * @rmtoll DRIR         AD_MODE       LL_QSPI_GetReadAddressMode
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_READ_ADDRESS_MODE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetReadAddressMode(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DRIR, QSPI_DRIR_AD_MODE));
}

/**
  * @brief  Set the number of lines the data phase of a read uses.
  * @rmtoll DRIR         DMODE         LL_QSPI_SetReadDataMode
  * @param  QSPIx QSPI Instance
  * @param  Mode This parameter can be one of @ref QSPI_LL_EC_READ_DATA_MODE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetReadDataMode(QSPI_TypeDef *QSPIx, uint32_t Mode)
{
  MODIFY_REG(QSPIx->DRIR, QSPI_DRIR_DMODE, Mode);
}

/**
  * @brief  Get the number of lines the data phase of a read uses.
  * @rmtoll DRIR         DMODE         LL_QSPI_GetReadDataMode
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_READ_DATA_MODE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetReadDataMode(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DRIR, QSPI_DRIR_DMODE));
}

/**
  * @brief  Set the dummy clock cycles a read instruction needs.
  * @note   The dummy phase is skipped entirely when this is 0. The cycles are
  *         inserted after the address and after the mode byte, if any.
  * @rmtoll DRIR         DCYC          LL_QSPI_SetReadDummyCycles
  * @param  QSPIx QSPI Instance
  * @param  Cycles Between 0 and @ref LL_QSPI_DUMMY_CYCLES_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetReadDummyCycles(QSPI_TypeDef *QSPIx, uint32_t Cycles)
{
  MODIFY_REG(QSPIx->DRIR, QSPI_DRIR_DCYC, Cycles << QSPI_DRIR_DCYC_Pos);
}

/**
  * @brief  Get the dummy clock cycles a read instruction needs.
  * @rmtoll DRIR         DCYC          LL_QSPI_GetReadDummyCycles
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_DUMMY_CYCLES_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetReadDummyCycles(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DRIR, QSPI_DRIR_DCYC) >> QSPI_DRIR_DCYC_Pos);
}

/**
  * @brief  Send the mode byte of QSPI_MBR after the address of a read.
  * @note   The mode (alternate) byte phase exists only when this is set; the
  *         byte itself comes from @ref LL_QSPI_SetModeBits().
  * @rmtoll DRIR         MB_EN         LL_QSPI_EnableReadModeBits
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableReadModeBits(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->DRIR, QSPI_DRIR_MB_EN);
}

/**
  * @brief  Skip the mode byte phase of a read.
  * @rmtoll DRIR         MB_EN         LL_QSPI_DisableReadModeBits
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableReadModeBits(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->DRIR, QSPI_DRIR_MB_EN);
}

/**
  * @brief  Check whether the mode byte phase of a read is enabled.
  * @rmtoll DRIR         MB_EN         LL_QSPI_IsEnabledReadModeBits
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledReadModeBits(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->DRIR, QSPI_DRIR_MB_EN) == QSPI_DRIR_MB_EN) ? 1UL : 0UL);
}

/**
  * @brief  Declare that the read opcode is a DDR command.
  * @note   Set this when the opcode in QSPI_DRIR.RINST is one the device
  *         handles at double data rate while the rest of the protocol stays
  *         STR. Keep CPOL and CPHA at 0 and expect to need
  *         @ref LL_QSPI_SetTransferDelay().
  * @rmtoll DRIR         DDRM          LL_QSPI_EnableReadDDRMode
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableReadDDRMode(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->DRIR, QSPI_DRIR_DDRM);
}

/**
  * @brief  Declare that the read opcode is an ordinary SDR command.
  * @rmtoll DRIR         DDRM          LL_QSPI_DisableReadDDRMode
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableReadDDRMode(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->DRIR, QSPI_DRIR_DDRM);
}

/**
  * @brief  Check whether the read opcode is declared as a DDR command.
  * @rmtoll DRIR         DDRM          LL_QSPI_IsEnabledReadDDRMode
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledReadDDRMode(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->DRIR, QSPI_DRIR_DDRM) == QSPI_DRIR_DDRM) ? 1UL : 0UL);
}

/**
  * @brief  Describe a whole read instruction in one write.
  * @note   Leaves IMODE, DDRM and MB_EN as they are, because those three are
  *         not per-instruction settings. To skip the dummy phase pass 0
  *         cycles; the address phase cannot be skipped on this path, its width
  *         comes from @ref LL_QSPI_SetAddressSize().
  * @rmtoll DRIR         RINST         LL_QSPI_ConfigReadInstruction\n
  *         DRIR         AD_MODE       LL_QSPI_ConfigReadInstruction\n
  *         DRIR         DMODE         LL_QSPI_ConfigReadInstruction\n
  *         DRIR         DCYC          LL_QSPI_ConfigReadInstruction
  * @param  QSPIx QSPI Instance
  * @param  Instruction Between 0x00 and 0xFF
  * @param  AddressMode This parameter can be one of @ref QSPI_LL_EC_READ_ADDRESS_MODE
  * @param  DataMode This parameter can be one of @ref QSPI_LL_EC_READ_DATA_MODE
  * @param  DummyCycles Between 0 and @ref LL_QSPI_DUMMY_CYCLES_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ConfigReadInstruction(QSPI_TypeDef *QSPIx, uint32_t Instruction,
                                                   uint32_t AddressMode, uint32_t DataMode,
                                                   uint32_t DummyCycles)
{
  MODIFY_REG(QSPIx->DRIR,
             QSPI_DRIR_RINST | QSPI_DRIR_AD_MODE | QSPI_DRIR_DMODE | QSPI_DRIR_DCYC,
             (Instruction << QSPI_DRIR_RINST_Pos) | AddressMode | DataMode |
             (DummyCycles << QSPI_DRIR_DCYC_Pos));
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_WriteInstruction Write instruction and its phases
  * @{
  */

/**
  * @brief  Set the opcode the write paths send.
  * @note   Reset value is 0x02, the basic page program.
  * @rmtoll DWIR         WINST         LL_QSPI_SetWriteInstruction
  * @param  QSPIx QSPI Instance
  * @param  Instruction Between 0x00 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetWriteInstruction(QSPI_TypeDef *QSPIx, uint32_t Instruction)
{
  MODIFY_REG(QSPIx->DWIR, QSPI_DWIR_WINST, Instruction << QSPI_DWIR_WINST_Pos);
}

/**
  * @brief  Get the opcode the write paths send.
  * @rmtoll DWIR         WINST         LL_QSPI_GetWriteInstruction
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00 and 0xFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetWriteInstruction(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DWIR, QSPI_DWIR_WINST) >> QSPI_DWIR_WINST_Pos);
}

/**
  * @brief  Set the number of lines the address phase of a write uses.
  * @note   There is no instruction-mode field in QSPI_DWIR: the write path
  *         takes its instruction line count from QSPI_DRIR.IMODE, and this
  *         field is ignored when that one is not 1 line.
  * @rmtoll DWIR         AD_MODE       LL_QSPI_SetWriteAddressMode
  * @param  QSPIx QSPI Instance
  * @param  Mode This parameter can be one of @ref QSPI_LL_EC_WRITE_ADDRESS_MODE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetWriteAddressMode(QSPI_TypeDef *QSPIx, uint32_t Mode)
{
  MODIFY_REG(QSPIx->DWIR, QSPI_DWIR_AD_MODE, Mode);
}

/**
  * @brief  Get the number of lines the address phase of a write uses.
  * @rmtoll DWIR         AD_MODE       LL_QSPI_GetWriteAddressMode
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_WRITE_ADDRESS_MODE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetWriteAddressMode(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DWIR, QSPI_DWIR_AD_MODE));
}

/**
  * @brief  Set the number of lines the data phase of a write uses.
  * @rmtoll DWIR         DMODE         LL_QSPI_SetWriteDataMode
  * @param  QSPIx QSPI Instance
  * @param  Mode This parameter can be one of @ref QSPI_LL_EC_WRITE_DATA_MODE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetWriteDataMode(QSPI_TypeDef *QSPIx, uint32_t Mode)
{
  MODIFY_REG(QSPIx->DWIR, QSPI_DWIR_DMODE, Mode);
}

/**
  * @brief  Get the number of lines the data phase of a write uses.
  * @rmtoll DWIR         DMODE         LL_QSPI_GetWriteDataMode
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_WRITE_DATA_MODE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetWriteDataMode(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DWIR, QSPI_DWIR_DMODE));
}

/**
  * @brief  Set the dummy clock cycles a write instruction needs.
  * @rmtoll DWIR         DCYC          LL_QSPI_SetWriteDummyCycles
  * @param  QSPIx QSPI Instance
  * @param  Cycles Between 0 and @ref LL_QSPI_DUMMY_CYCLES_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetWriteDummyCycles(QSPI_TypeDef *QSPIx, uint32_t Cycles)
{
  MODIFY_REG(QSPIx->DWIR, QSPI_DWIR_DCYC, Cycles << QSPI_DWIR_DCYC_Pos);
}

/**
  * @brief  Get the dummy clock cycles a write instruction needs.
  * @rmtoll DWIR         DCYC          LL_QSPI_GetWriteDummyCycles
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_DUMMY_CYCLES_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetWriteDummyCycles(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DWIR, QSPI_DWIR_DCYC) >> QSPI_DWIR_DCYC_Pos);
}

/**
  * @brief  Let the controller send WREN by itself before every write.
  * @note   This is the default. The controller sends opcode 0x06 ahead of any
  *         direct or indirect write and afterwards polls the device status
  *         register until the write cycle finishes.
  * @note   The register bit is inverted: WELD = 1 *disables* the automatic
  *         WREN, so this function clears it.
  * @rmtoll DWIR         WELD          LL_QSPI_EnableAutoWREN
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableAutoWREN(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->DWIR, QSPI_DWIR_WELD);
}

/**
  * @brief  Stop the controller from sending WREN before every write.
  * @note   The write enable latch of the device must then be set by hand,
  *         typically with a STIG command, or the write will be dropped by the
  *         flash.
  * @rmtoll DWIR         WELD          LL_QSPI_DisableAutoWREN
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableAutoWREN(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->DWIR, QSPI_DWIR_WELD);
}

/**
  * @brief  Check whether the controller sends WREN by itself.
  * @note   Inverted with respect to the register bit: returns 1 when
  *         QSPI_DWIR.WELD reads 0.
  * @rmtoll DWIR         WELD          LL_QSPI_IsEnabledAutoWREN
  * @param  QSPIx QSPI Instance
  * @retval State of the feature (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledAutoWREN(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->DWIR, QSPI_DWIR_WELD) == QSPI_DWIR_WELD) ? 0UL : 1UL);
}

/**
  * @brief  Describe a whole write instruction in one write.
  * @note   Leaves WELD as it is.
  * @rmtoll DWIR         WINST         LL_QSPI_ConfigWriteInstruction\n
  *         DWIR         AD_MODE       LL_QSPI_ConfigWriteInstruction\n
  *         DWIR         DMODE         LL_QSPI_ConfigWriteInstruction\n
  *         DWIR         DCYC          LL_QSPI_ConfigWriteInstruction
  * @param  QSPIx QSPI Instance
  * @param  Instruction Between 0x00 and 0xFF
  * @param  AddressMode This parameter can be one of @ref QSPI_LL_EC_WRITE_ADDRESS_MODE
  * @param  DataMode This parameter can be one of @ref QSPI_LL_EC_WRITE_DATA_MODE
  * @param  DummyCycles Between 0 and @ref LL_QSPI_DUMMY_CYCLES_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ConfigWriteInstruction(QSPI_TypeDef *QSPIx, uint32_t Instruction,
                                                    uint32_t AddressMode, uint32_t DataMode,
                                                    uint32_t DummyCycles)
{
  MODIFY_REG(QSPIx->DWIR,
             QSPI_DWIR_WINST | QSPI_DWIR_AD_MODE | QSPI_DWIR_DMODE | QSPI_DWIR_DCYC,
             (Instruction << QSPI_DWIR_WINST_Pos) | AddressMode | DataMode |
             (DummyCycles << QSPI_DWIR_DCYC_Pos));
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_ModeBits Mode (alternate) byte
  * @{
  */

/**
  * @brief  Set the eight mode bits sent after the address phase.
  * @note   They are only sent when the phase is enabled, by
  *         @ref LL_QSPI_EnableReadModeBits() for the read paths or by
  *         @ref LL_QSPI_EnableCommandModeBits() for a STIG command.
  *         The same byte is the XIP signature: 0x80 for
  *         Micron basic XIP, 0x10 for Winbond, 0xA0 for Spansion, 0x00 for
  *         Micron parts that need a volatile configuration register write
  *         instead.
  * @rmtoll MBR          MODEB         LL_QSPI_SetModeBits
  * @param  QSPIx QSPI Instance
  * @param  ModeBits Between 0x00 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetModeBits(QSPI_TypeDef *QSPIx, uint32_t ModeBits)
{
  MODIFY_REG(QSPIx->MBR, QSPI_MBR_MODEB, ModeBits << QSPI_MBR_MODEB_Pos);
}

/**
  * @brief  Get the eight mode bits sent after the address phase.
  * @rmtoll MBR          MODEB         LL_QSPI_GetModeBits
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00 and 0xFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetModeBits(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->MBR, QSPI_MBR_MODEB) >> QSPI_MBR_MODEB_Pos);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_ChipSelect Chip select timing
  * @{
  */

/**
  * @brief  Set the delay between chip select going low and the first bit.
  * @note   With 0, chip select is asserted half an sclk_out period before the
  *         first rising edge of sclk_out; the field adds whole ref_clk periods
  *         on top.
  * @rmtoll DDLR         CSSOT         LL_QSPI_SetChipSelectStartDelay
  * @param  QSPIx QSPI Instance
  * @param  Delay Between 0 and @ref LL_QSPI_DELAY_MAX, in ref_clk periods
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetChipSelectStartDelay(QSPI_TypeDef *QSPIx, uint32_t Delay)
{
  MODIFY_REG(QSPIx->DDLR, QSPI_DDLR_CSSOT, Delay << QSPI_DDLR_CSSOT_Pos);
}

/**
  * @brief  Get the delay between chip select going low and the first bit.
  * @rmtoll DDLR         CSSOT         LL_QSPI_GetChipSelectStartDelay
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_DELAY_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetChipSelectStartDelay(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DDLR, QSPI_DDLR_CSSOT) >> QSPI_DDLR_CSSOT_Pos);
}

/**
  * @brief  Set the delay between the last bit and chip select going high.
  * @note   With 0, chip select is released on the last falling edge of
  *         sclk_out; the field adds whole ref_clk periods on top.
  * @rmtoll DDLR         CSEOT         LL_QSPI_SetChipSelectEndDelay
  * @param  QSPIx QSPI Instance
  * @param  Delay Between 0 and @ref LL_QSPI_DELAY_MAX, in ref_clk periods
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetChipSelectEndDelay(QSPI_TypeDef *QSPIx, uint32_t Delay)
{
  MODIFY_REG(QSPIx->DDLR, QSPI_DDLR_CSEOT, Delay << QSPI_DDLR_CSEOT_Pos);
}

/**
  * @brief  Get the delay between the last bit and chip select going high.
  * @rmtoll DDLR         CSEOT         LL_QSPI_GetChipSelectEndDelay
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_DELAY_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetChipSelectEndDelay(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DDLR, QSPI_DDLR_CSEOT) >> QSPI_DDLR_CSEOT_Pos);
}

/**
  * @brief  Extend the minimum chip select deselect time between two transfers.
  * @note   The hardware guarantees 1 sclk_out + 1 ref_clk of deselect time on
  *         its own, so that chip select cannot go active again within one
  *         sclk_out period; this field adds X further ref_clk periods.
  *         Worked example from step 6 of the manual's reconfiguration sequence: a
  *         device that needs 50 ns with sclk_out at 100 MHz is 40 ns short,
  *         which at a 2.5 ns ref_clk period means programming at least 16 here.
  * @rmtoll DDLR         CSDA          LL_QSPI_SetChipSelectDeassertDelay
  * @param  QSPIx QSPI Instance
  * @param  Delay Between 0 and @ref LL_QSPI_DELAY_MAX, in ref_clk periods
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetChipSelectDeassertDelay(QSPI_TypeDef *QSPIx, uint32_t Delay)
{
  MODIFY_REG(QSPIx->DDLR, QSPI_DDLR_CSDA, Delay << QSPI_DDLR_CSDA_Pos);
}

/**
  * @brief  Get the added chip select deselect time.
  * @rmtoll DDLR         CSDA          LL_QSPI_GetChipSelectDeassertDelay
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_DELAY_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetChipSelectDeassertDelay(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DDLR, QSPI_DDLR_CSDA) >> QSPI_DDLR_CSDA_Pos);
}

/**
  * @brief  Set all three chip select delays in one write.
  * @note   QSPI_DDLR bits 23:16 are reserved and are written as 0 here; the
  *         manual gives them a reset value of 0.
  * @rmtoll DDLR         CSSOT         LL_QSPI_ConfigChipSelectTiming\n
  *         DDLR         CSEOT         LL_QSPI_ConfigChipSelectTiming\n
  *         DDLR         CSDA          LL_QSPI_ConfigChipSelectTiming
  * @param  QSPIx QSPI Instance
  * @param  StartDelay Between 0 and @ref LL_QSPI_DELAY_MAX
  * @param  EndDelay Between 0 and @ref LL_QSPI_DELAY_MAX
  * @param  DeassertDelay Between 0 and @ref LL_QSPI_DELAY_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ConfigChipSelectTiming(QSPI_TypeDef *QSPIx, uint32_t StartDelay,
                                                    uint32_t EndDelay, uint32_t DeassertDelay)
{
  WRITE_REG(QSPIx->DDLR,
            (StartDelay << QSPI_DDLR_CSSOT_Pos) |
            (EndDelay << QSPI_DDLR_CSEOT_Pos) |
            (DeassertDelay << QSPI_DDLR_CSDA_Pos));
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_ReadCapture Read data capture
  * @{
  */

/**
  * @brief  Set the read data capture delay.
  * @note   Pushes the point at which the controller latches the data coming
  *         back from the flash by that many ref_clk periods. It is the knob to
  *         turn when the round trip delay of a fast device makes reads
  *         unreliable.
  * @note   QSPI_RDCR bit 0 is reserved with a reset value of 1 and is
  *         preserved by this read-modify-write.
  * @rmtoll RDCR         DLYR          LL_QSPI_SetReadCaptureDelay
  * @param  QSPIx QSPI Instance
  * @param  Delay Between 0 and @ref LL_QSPI_READ_CAPTURE_DELAY_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetReadCaptureDelay(QSPI_TypeDef *QSPIx, uint32_t Delay)
{
  MODIFY_REG(QSPIx->RDCR, QSPI_RDCR_DLYR, Delay << QSPI_RDCR_DLYR_Pos);
}

/**
  * @brief  Get the read data capture delay.
  * @rmtoll RDCR         DLYR          LL_QSPI_GetReadCaptureDelay
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_READ_CAPTURE_DELAY_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetReadCaptureDelay(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->RDCR, QSPI_RDCR_DLYR) >> QSPI_RDCR_DLYR_Pos);
}

/**
  * @brief  Set the ref_clk edge the flash data output is sampled on.
  * @rmtoll RDCR         SMES          LL_QSPI_SetSamplingEdge
  * @param  QSPIx QSPI Instance
  * @param  Edge This parameter can be one of @ref QSPI_LL_EC_SAMPLING_EDGE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetSamplingEdge(QSPI_TypeDef *QSPIx, uint32_t Edge)
{
  MODIFY_REG(QSPIx->RDCR, QSPI_RDCR_SMES, Edge);
}

/**
  * @brief  Get the ref_clk edge the flash data output is sampled on.
  * @rmtoll RDCR         SMES          LL_QSPI_GetSamplingEdge
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_SAMPLING_EDGE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetSamplingEdge(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->RDCR, QSPI_RDCR_SMES));
}

/**
  * @brief  Set the transmit data delay used in DDR mode.
  * @note   Only has an effect while a DDR read command is running; it is there
  *         to keep the hold time positive. The actual delay is
  *         1 ref_clk + field ref_clk periods, so the default of 0 still shifts
  *         the data by one period.
  * @rmtoll RDCR         DLYT          LL_QSPI_SetTransferDelay
  * @param  QSPIx QSPI Instance
  * @param  Delay Between 0 and @ref LL_QSPI_TRANSFER_DELAY_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetTransferDelay(QSPI_TypeDef *QSPIx, uint32_t Delay)
{
  MODIFY_REG(QSPIx->RDCR, QSPI_RDCR_DLYT, Delay << QSPI_RDCR_DLYT_Pos);
}

/**
  * @brief  Get the transmit data delay used in DDR mode.
  * @rmtoll RDCR         DLYT          LL_QSPI_GetTransferDelay
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_TRANSFER_DELAY_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetTransferDelay(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->RDCR, QSPI_RDCR_DLYT) >> QSPI_RDCR_DLYT_Pos);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_Device Device geometry
  * @{
  */

/**
  * @brief  Set the number of address bytes the DAC and INDAC paths send.
  * @note   This is the 24-bit / 32-bit addressing switch for the memory-mapped
  *         and indirect paths. The field holds (bytes - 1), and the reset
  *         value of 2 therefore means three address bytes.
  *         A STIG command carries its own copy of
  *         the width in QSPI_FCR.AD_NUM and is not affected.
  * @rmtoll DSCR         AD_SIZE       LL_QSPI_SetAddressSize
  * @param  QSPIx QSPI Instance
  * @param  AddressSize This parameter can be one of @ref QSPI_LL_EC_ADDRESS_SIZE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetAddressSize(QSPI_TypeDef *QSPIx, uint32_t AddressSize)
{
  MODIFY_REG(QSPIx->DSCR, QSPI_DSCR_AD_SIZE, AddressSize);
}

/**
  * @brief  Get the number of address bytes the DAC and INDAC paths send.
  * @rmtoll DSCR         AD_SIZE       LL_QSPI_GetAddressSize
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_ADDRESS_SIZE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetAddressSize(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DSCR, QSPI_DSCR_AD_SIZE));
}

/**
  * @brief  Set the flash page size in bytes.
  * @note   The controller needs it to stop a write burst at a page boundary
  *         and start a new self-timed page program cycle.
  *         Reset value is 256.
  * @rmtoll DSCR         PA_SIZE       LL_QSPI_SetPageSize
  * @param  QSPIx QSPI Instance
  * @param  PageSize Between 0 and @ref LL_QSPI_PAGE_SIZE_MAX, in bytes
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetPageSize(QSPI_TypeDef *QSPIx, uint32_t PageSize)
{
  MODIFY_REG(QSPIx->DSCR, QSPI_DSCR_PA_SIZE, PageSize << QSPI_DSCR_PA_SIZE_Pos);
}

/**
  * @brief  Get the flash page size in bytes.
  * @rmtoll DSCR         PA_SIZE       LL_QSPI_GetPageSize
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_PAGE_SIZE_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetPageSize(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DSCR, QSPI_DSCR_PA_SIZE) >> QSPI_DSCR_PA_SIZE_Pos);
}

/**
  * @brief  Set the flash block size.
  * @note   Only the write protection logic uses it, to turn an AHB address
  *         into a block number. The field is a log2 exponent, so the reset
  *         value 16 means 64 KB.
  * @rmtoll DSCR         BK_SIZE       LL_QSPI_SetBlockSize
  * @param  QSPIx QSPI Instance
  * @param  BlockSize This parameter can be one of @ref QSPI_LL_EC_BLOCK_SIZE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetBlockSize(QSPI_TypeDef *QSPIx, uint32_t BlockSize)
{
  MODIFY_REG(QSPIx->DSCR, QSPI_DSCR_BK_SIZE, BlockSize);
}

/**
  * @brief  Get the flash block size.
  * @rmtoll DSCR         BK_SIZE       LL_QSPI_GetBlockSize
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_BLOCK_SIZE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetBlockSize(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DSCR, QSPI_DSCR_BK_SIZE));
}

/**
  * @brief  Set the device size seen by the AHB decoder.
  * @warning The manual says the AHB decoder is not supported on this
  *          chip and this field has no effect. Kept for completeness.
  * @rmtoll DSCR         CS_SIZE       LL_QSPI_SetDeviceSize
  * @param  QSPIx QSPI Instance
  * @param  DeviceSize This parameter can be one of @ref QSPI_LL_EC_DEVICE_SIZE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetDeviceSize(QSPI_TypeDef *QSPIx, uint32_t DeviceSize)
{
  MODIFY_REG(QSPIx->DSCR, QSPI_DSCR_CS_SIZE, DeviceSize);
}

/**
  * @brief  Get the device size seen by the AHB decoder.
  * @rmtoll DSCR         CS_SIZE       LL_QSPI_GetDeviceSize
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_DEVICE_SIZE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetDeviceSize(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DSCR, QSPI_DSCR_CS_SIZE));
}

/**
  * @brief  Set address width, page size and block size in one write.
  * @note   Leaves CS_SIZE as it is.
  * @rmtoll DSCR         AD_SIZE       LL_QSPI_ConfigDevice\n
  *         DSCR         PA_SIZE       LL_QSPI_ConfigDevice\n
  *         DSCR         BK_SIZE       LL_QSPI_ConfigDevice
  * @param  QSPIx QSPI Instance
  * @param  AddressSize This parameter can be one of @ref QSPI_LL_EC_ADDRESS_SIZE
  * @param  PageSize Between 0 and @ref LL_QSPI_PAGE_SIZE_MAX
  * @param  BlockSize This parameter can be one of @ref QSPI_LL_EC_BLOCK_SIZE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ConfigDevice(QSPI_TypeDef *QSPIx, uint32_t AddressSize,
                                          uint32_t PageSize, uint32_t BlockSize)
{
  MODIFY_REG(QSPIx->DSCR,
             QSPI_DSCR_AD_SIZE | QSPI_DSCR_PA_SIZE | QSPI_DSCR_BK_SIZE,
             AddressSize | (PageSize << QSPI_DSCR_PA_SIZE_Pos) | BlockSize);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_Remap AHB address remapping
  * @{
  */

/**
  * @brief  Set the offset added to every direct access address.
  * @note   Only takes effect while @ref LL_QSPI_EnableAddressRemap() is on,
  *         and only on the direct access path. The manual recommends
  *         disabling the controller before writing this register.
  * @rmtoll RAR          READDR        LL_QSPI_SetRemapAddress
  * @param  QSPIx QSPI Instance
  * @param  Offset Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetRemapAddress(QSPI_TypeDef *QSPIx, uint32_t Offset)
{
  WRITE_REG(QSPIx->RAR, Offset);
}

/**
  * @brief  Get the offset added to every direct access address.
  * @rmtoll RAR          READDR        LL_QSPI_GetRemapAddress
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetRemapAddress(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->RAR));
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_Cache QSPI cache
  * @note   The cache has its own register block: pass @ref QSPICACHE, not
  *         QSPI. Register CACHE_CR (offset 0x00): CACHE_EN bit 0 (R/W, reset
  *         0), CACHE_CLR bit 1 (W, reset 0), UM321xF user manual 14.3.1; the
  *         UM324xF manual only lists the address (0x3CFFFC00, table 3-1).
  * @note   The cache does not see flash contents change: after an erase or a
  *         program of an address range read through the memory-mapped window,
  *         call @ref LL_QSPI_InvalidateCache() (inferred, not documented).
  * @{
  */

/**
  * @brief  Enable the QSPI cache and clear its content in the same write.
  * @note   The manual asks for CACHE_CLR = 1 every time the cache is enabled;
  *         the vendor QSPI XIP example writes both bits at once as well
  *         (CACHE_CR |= 0x3).
  * @rmtoll CR           CACHE_EN      LL_QSPI_EnableCache\n
  *         CR           CACHE_CLR     LL_QSPI_EnableCache
  * @param  QSPICACHEx QSPI cache Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableCache(QSPICACHE_TypeDef *QSPICACHEx)
{
  SET_BIT(QSPICACHEx->CR, QSPICACHE_CR_CACHE_EN | QSPICACHE_CR_CACHE_CLR);
}

/**
  * @brief  Disable the QSPI cache.
  * @note   Writes CACHE_CLR as 0: the content is not cleared here, the next
  *         @ref LL_QSPI_EnableCache() clears it.
  * @rmtoll CR           CACHE_EN      LL_QSPI_DisableCache
  * @param  QSPICACHEx QSPI cache Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableCache(QSPICACHE_TypeDef *QSPICACHEx)
{
  CLEAR_BIT(QSPICACHEx->CR, QSPICACHE_CR_CACHE_EN | QSPICACHE_CR_CACHE_CLR);
}

/**
  * @brief  Check whether the QSPI cache is enabled.
  * @rmtoll CR           CACHE_EN      LL_QSPI_IsEnabledCache
  * @param  QSPICACHEx QSPI cache Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledCache(const QSPICACHE_TypeDef *QSPICACHEx)
{
  return ((READ_BIT(QSPICACHEx->CR, QSPICACHE_CR_CACHE_EN) == QSPICACHE_CR_CACHE_EN) ? 1UL : 0UL);
}

/**
  * @brief  Clear the whole content of the QSPI cache, CACHE_EN unchanged.
  * @note   Use after the flash behind cached addresses was erased or
  *         programmed, so that the next memory-mapped read fetches the flash.
  * @rmtoll CR           CACHE_CLR     LL_QSPI_InvalidateCache
  * @param  QSPICACHEx QSPI cache Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_InvalidateCache(QSPICACHE_TypeDef *QSPICACHEx)
{
  SET_BIT(QSPICACHEx->CR, QSPICACHE_CR_CACHE_CLR);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_SRAM Internal SRAM
  * @{
  */

/**
  * @brief  Split the internal SRAM between the two indirect controllers.
  * @note   Indirect read gets SRAMPS + 1 addresses, indirect write gets
  *         256 - SRAMPS. Neither 0x00 nor 0xFF may be programmed, because only
  *         the bottom eight bits of the fill level are visible to software and
  *         a depth of 256 would read back as 0. Reset value
  *         is 0x80, an even split.
  * @rmtoll SPR          SRAMPS        LL_QSPI_SetSRAMPartition
  * @param  QSPIx QSPI Instance
  * @param  Partition Between @ref LL_QSPI_SRAM_PARTITION_MIN and @ref LL_QSPI_SRAM_PARTITION_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetSRAMPartition(QSPI_TypeDef *QSPIx, uint32_t Partition)
{
  MODIFY_REG(QSPIx->SPR, QSPI_SPR_SRAMPS, Partition << QSPI_SPR_SRAMPS_Pos);
}

/**
  * @brief  Get the SRAM split point.
  * @rmtoll SPR          SRAMPS        LL_QSPI_GetSRAMPartition
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and 255
  */
__STATIC_INLINE uint32_t LL_QSPI_GetSRAMPartition(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->SPR, QSPI_SPR_SRAMPS) >> QSPI_SPR_SRAMPS_Pos);
}

/**
  * @brief  Get how much data is waiting in the indirect read region.
  * @note   The unit is *words*, four bytes each, while the watermark register
  *         QSPI_IRTWR counts bytes.
  * @rmtoll SFLR         IND_RSFL      LL_QSPI_GetIndirectReadFillLevel
  * @param  QSPIx QSPI Instance
  * @retval Fill level in words
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectReadFillLevel(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->SFLR, QSPI_SFLR_IND_RSFL) >> QSPI_SFLR_IND_RSFL_Pos);
}

/**
  * @brief  Get how much data is waiting in the indirect write region.
  * @note   The unit is *words*, four bytes each, while the watermark register
  *         QSPI_IWTWR counts bytes.
  * @rmtoll SFLR         IND_WSFL      LL_QSPI_GetIndirectWriteFillLevel
  * @param  QSPIx QSPI Instance
  * @retval Fill level in words
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectWriteFillLevel(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->SFLR, QSPI_SFLR_IND_WSFL) >> QSPI_SFLR_IND_WSFL_Pos);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_FIFO Legacy mode FIFO thresholds
  * @{
  */

/**
  * @brief  Set the transmit FIFO threshold.
  * @note   Legacy mode only; ignored on every other path.
  *         The TXFNF flag is raised while the TX level is at or below it.
  * @rmtoll TXHR         TXTH          LL_QSPI_SetTxThreshold
  * @param  QSPIx QSPI Instance
  * @param  Threshold Between 0 and @ref LL_QSPI_FIFO_THRESHOLD_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetTxThreshold(QSPI_TypeDef *QSPIx, uint32_t Threshold)
{
  MODIFY_REG(QSPIx->TXHR, QSPI_TXHR_TXTH, Threshold << QSPI_TXHR_TXTH_Pos);
}

/**
  * @brief  Get the transmit FIFO threshold.
  * @rmtoll TXHR         TXTH          LL_QSPI_GetTxThreshold
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_FIFO_THRESHOLD_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetTxThreshold(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->TXHR, QSPI_TXHR_TXTH) >> QSPI_TXHR_TXTH_Pos);
}

/**
  * @brief  Set the receive FIFO threshold.
  * @note   Legacy mode only. The RXFNE flag is raised
  *         while the RX level is at or above it.
  * @rmtoll RXHR         RXTH          LL_QSPI_SetRxThreshold
  * @param  QSPIx QSPI Instance
  * @param  Threshold Between 0 and @ref LL_QSPI_FIFO_THRESHOLD_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetRxThreshold(QSPI_TypeDef *QSPIx, uint32_t Threshold)
{
  MODIFY_REG(QSPIx->RXHR, QSPI_RXHR_RXTH, Threshold << QSPI_RXHR_RXTH_Pos);
}

/**
  * @brief  Get the receive FIFO threshold.
  * @rmtoll RXHR         RXTH          LL_QSPI_GetRxThreshold
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_FIFO_THRESHOLD_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetRxThreshold(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->RXHR, QSPI_RXHR_RXTH) >> QSPI_RXHR_RXTH_Pos);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_AutoPolling Automatic write completion polling
  * @{
  */

/**
  * @brief  Let the controller poll the flash status register after every write.
  * @note   This is the feature that lets software wait for a page program or
  *         an erase without touching the bus: once the last write request has
  *         been issued the controller sends QSPI_WCR.OPCODE on its own and
  *         holds any further access in wait states until the polled bit
  *         matches. It is on out of reset.
  * @note   Board measured (2026-10-17): the polling goes out with the NEXT
  *         flash access (STIG command, INDAC or DAC read), not when the
  *         write ends; LL_QSPI_Init() / LL_QSPI_Disable() before that access
  *         drops it.
  * @note   The register bit is inverted: PDIS = 1 *disables* polling, so this
  *         function clears it.
  * @rmtoll WCR          PDIS          LL_QSPI_EnableAutoPolling
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableAutoPolling(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->WCR, QSPI_WCR_PDIS);
}

/**
  * @brief  Stop the controller polling the flash status register after writes.
  * @warning With polling off, nothing holds back an access issued while the
  *          device is still running a program or erase cycle.
  * @rmtoll WCR          PDIS          LL_QSPI_DisableAutoPolling
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableAutoPolling(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->WCR, QSPI_WCR_PDIS);
}

/**
  * @brief  Check whether automatic polling is on.
  * @note   Inverted with respect to the register bit: returns 1 when
  *         QSPI_WCR.PDIS reads 0.
  * @rmtoll WCR          PDIS          LL_QSPI_IsEnabledAutoPolling
  * @param  QSPIx QSPI Instance
  * @retval State of the feature (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledAutoPolling(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->WCR, QSPI_WCR_PDIS) == QSPI_WCR_PDIS) ? 0UL : 1UL);
}

/**
  * @brief  Set the opcode used to read the flash status during polling.
  * @note   Reset value is 0x05, the standard read status register command.
  * @rmtoll WCR          OPCODE        LL_QSPI_SetPollingOpcode
  * @param  QSPIx QSPI Instance
  * @param  Opcode Between 0x00 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetPollingOpcode(QSPI_TypeDef *QSPIx, uint32_t Opcode)
{
  MODIFY_REG(QSPIx->WCR, QSPI_WCR_OPCODE, Opcode << QSPI_WCR_OPCODE_Pos);
}

/**
  * @brief  Get the opcode used to read the flash status during polling.
  * @rmtoll WCR          OPCODE        LL_QSPI_GetPollingOpcode
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00 and 0xFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetPollingOpcode(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->WCR, QSPI_WCR_OPCODE) >> QSPI_WCR_OPCODE_Pos);
}

/**
  * @brief  Select which bit of the returned status byte is polled.
  * @note   The index refers to QSPI_PFSR: 2 means bit 2, 7 means bit 7.
  *         Bit 0 is the write-in-progress bit of a
  *         standard device and is the reset value.
  * @rmtoll WCR          PBIND         LL_QSPI_SetPollingBitIndex
  * @param  QSPIx QSPI Instance
  * @param  BitIndex This parameter can be one of @ref QSPI_LL_EC_POLLING_BIT
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetPollingBitIndex(QSPI_TypeDef *QSPIx, uint32_t BitIndex)
{
  MODIFY_REG(QSPIx->WCR, QSPI_WCR_PBIND, BitIndex);
}

/**
  * @brief  Get the polled bit index.
  * @rmtoll WCR          PBIND         LL_QSPI_GetPollingBitIndex
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_POLLING_BIT
  */
__STATIC_INLINE uint32_t LL_QSPI_GetPollingBitIndex(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->WCR, QSPI_WCR_PBIND));
}

/**
  * @brief  Select the level the polled bit must reach for the write to count
  *         as finished.
  * @rmtoll WCR          PPLT          LL_QSPI_SetPollingMatchPolarity
  * @param  QSPIx QSPI Instance
  * @param  Polarity This parameter can be one of @ref QSPI_LL_EC_POLLING_MATCH
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetPollingMatchPolarity(QSPI_TypeDef *QSPIx, uint32_t Polarity)
{
  MODIFY_REG(QSPIx->WCR, QSPI_WCR_PPLT, Polarity);
}

/**
  * @brief  Get the level the polled bit must reach.
  * @rmtoll WCR          PPLT          LL_QSPI_GetPollingMatchPolarity
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_POLLING_MATCH
  */
__STATIC_INLINE uint32_t LL_QSPI_GetPollingMatchPolarity(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->WCR, QSPI_WCR_PPLT));
}

/**
  * @brief  Set how many times the status is read before the result is trusted.
  * @note   Extra reads are needed when the controller throughput is high.
  *         Reset value is 1.
  * @rmtoll WCR          PCNT          LL_QSPI_SetPollingCount
  * @param  QSPIx QSPI Instance
  * @param  Count Between 0 and @ref LL_QSPI_POLLING_COUNT_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetPollingCount(QSPI_TypeDef *QSPIx, uint32_t Count)
{
  MODIFY_REG(QSPIx->WCR, QSPI_WCR_PCNT, Count << QSPI_WCR_PCNT_Pos);
}

/**
  * @brief  Get how many times the status is read before the result is trusted.
  * @rmtoll WCR          PCNT          LL_QSPI_GetPollingCount
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_POLLING_COUNT_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetPollingCount(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->WCR, QSPI_WCR_PCNT) >> QSPI_WCR_PCNT_Pos);
}

/**
  * @brief  Set how long chip select stays inactive between two polling reads.
  * @note   Frees SPI bandwidth for other traffic while a long erase runs.
  * @rmtoll WCR          PREPD         LL_QSPI_SetPollingRepeatDelay
  * @param  QSPIx QSPI Instance
  * @param  Delay Between 0 and @ref LL_QSPI_POLLING_REPEAT_DELAY_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetPollingRepeatDelay(QSPI_TypeDef *QSPIx, uint32_t Delay)
{
  MODIFY_REG(QSPIx->WCR, QSPI_WCR_PREPD, Delay << QSPI_WCR_PREPD_Pos);
}

/**
  * @brief  Get the delay between two polling reads.
  * @rmtoll WCR          PREPD         LL_QSPI_GetPollingRepeatDelay
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_POLLING_REPEAT_DELAY_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetPollingRepeatDelay(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->WCR, QSPI_WCR_PREPD) >> QSPI_WCR_PREPD_Pos);
}

/**
  * @brief  Raise an event when polling has gone on for too long.
  * @note   The event appears as @ref LL_QSPI_FLAG_POLLEXP once the cycle count
  *         of @ref LL_QSPI_SetPollingExpirationCycles() is reached; it still
  *         has to be unmasked with @ref LL_QSPI_EnableIT_POLLEXP() to reach the
  *         NVIC.
  * @rmtoll WCR          POLL_EXP_EN   LL_QSPI_EnablePollingExpiration
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnablePollingExpiration(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->WCR, QSPI_WCR_POLL_EXP_EN);
}

/**
  * @brief  Stop raising the polling expiry event.
  * @rmtoll WCR          POLL_EXP_EN   LL_QSPI_DisablePollingExpiration
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisablePollingExpiration(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->WCR, QSPI_WCR_POLL_EXP_EN);
}

/**
  * @brief  Check whether the polling expiry event is enabled.
  * @rmtoll WCR          POLL_EXP_EN   LL_QSPI_IsEnabledPollingExpiration
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledPollingExpiration(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->WCR, QSPI_WCR_POLL_EXP_EN) == QSPI_WCR_POLL_EXP_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set the number of polling cycles after which the expiry event fires.
  * @note   Reset value is 0xFFFFFFFF, effectively never.
  * @rmtoll PER          PCYCN         LL_QSPI_SetPollingExpirationCycles
  * @param  QSPIx QSPI Instance
  * @param  Cycles Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetPollingExpirationCycles(QSPI_TypeDef *QSPIx, uint32_t Cycles)
{
  WRITE_REG(QSPIx->PER, Cycles);
}

/**
  * @brief  Get the number of polling cycles after which the expiry event fires.
  * @rmtoll PER          PCYCN         LL_QSPI_GetPollingExpirationCycles
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetPollingExpirationCycles(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->PER));
}

/**
  * @brief  Get the flash status byte the polling engine last read back.
  * @note   Only meaningful while @ref LL_QSPI_IsActiveFlag_PSV() reads 1.
  * @rmtoll PFSR         FLSS          LL_QSPI_GetFlashStatus
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00 and 0xFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetFlashStatus(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->PFSR, QSPI_PFSR_FLSS) >> QSPI_PFSR_FLSS_Pos);
}

/**
  * @brief  Check whether the polled flash status is valid.
  * @note   The bit also says that the controller is in the automatic polling
  *         state, which changes how a STIG request is served: the opcode goes
  *         out immediately but the address and dummy phases are suppressed.
  * @rmtoll PFSR         PSV           LL_QSPI_IsActiveFlag_PSV
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_PSV(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->PFSR, QSPI_PFSR_PSV) == QSPI_PFSR_PSV) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_WriteProtect Hardware write protection
  * @{
  */

/**
  * @brief  Set the first protected block.
  * @note   Block numbers, not addresses: the block size comes from
  *         @ref LL_QSPI_SetBlockSize(). The register may only be changed while
  *         write protection is disabled.
  * @rmtoll WPLR         LBLK_NUM      LL_QSPI_SetWriteProtectLowerBlock
  * @param  QSPIx QSPI Instance
  * @param  Block Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetWriteProtectLowerBlock(QSPI_TypeDef *QSPIx, uint32_t Block)
{
  WRITE_REG(QSPIx->WPLR, Block);
}

/**
  * @brief  Get the first protected block.
  * @rmtoll WPLR         LBLK_NUM      LL_QSPI_GetWriteProtectLowerBlock
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetWriteProtectLowerBlock(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->WPLR));
}

/**
  * @brief  Set the last protected block.
  * @note   May only be changed while write protection is disabled.
  * @rmtoll WPHR         HBLK_NUM      LL_QSPI_SetWriteProtectUpperBlock
  * @param  QSPIx QSPI Instance
  * @param  Block Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetWriteProtectUpperBlock(QSPI_TypeDef *QSPIx, uint32_t Block)
{
  WRITE_REG(QSPIx->WPHR, Block);
}

/**
  * @brief  Get the last protected block.
  * @rmtoll WPHR         HBLK_NUM      LL_QSPI_GetWriteProtectUpperBlock
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetWriteProtectUpperBlock(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->WPHR));
}

/**
  * @brief  Enable hardware write protection.
  * @note   A direct-access write inside the protected range is dropped, gets
  *         an AHB error response and raises @ref LL_QSPI_FLAG_WPA.
  * @rmtoll WPCR         WP_EN         LL_QSPI_EnableWriteProtect
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableWriteProtect(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->WPCR, QSPI_WPCR_WP_EN);
}

/**
  * @brief  Disable hardware write protection.
  * @note   The bounds and the inversion bit may only be changed while this is
  *         off.
  * @rmtoll WPCR         WP_EN         LL_QSPI_DisableWriteProtect
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableWriteProtect(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->WPCR, QSPI_WPCR_WP_EN);
}

/**
  * @brief  Check whether hardware write protection is enabled.
  * @rmtoll WPCR         WP_EN         LL_QSPI_IsEnabledWriteProtect
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledWriteProtect(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->WPCR, QSPI_WPCR_WP_EN) == QSPI_WPCR_WP_EN) ? 1UL : 0UL);
}

/**
  * @brief  Invert the protected region.
  * @note   With inversion on, the range between the two bounds is the only
  *         writable region instead of the only protected one.
  *         May only be changed while write protection is
  *         disabled.
  * @rmtoll WPCR         WPINV         LL_QSPI_EnableWriteProtectInversion
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableWriteProtectInversion(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->WPCR, QSPI_WPCR_WPINV);
}

/**
  * @brief  Stop inverting the protected region.
  * @rmtoll WPCR         WPINV         LL_QSPI_DisableWriteProtectInversion
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableWriteProtectInversion(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->WPCR, QSPI_WPCR_WPINV);
}

/**
  * @brief  Check whether the protected region is inverted.
  * @rmtoll WPCR         WPINV         LL_QSPI_IsEnabledWriteProtectInversion
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledWriteProtectInversion(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->WPCR, QSPI_WPCR_WPINV) == QSPI_WPCR_WPINV) ? 1UL : 0UL);
}

/**
  * @brief  Program the protected region and enable protection, in the required
  *         order.
  * @note   QSPI_WPCR.WP_EN is cleared first, because the manual only allows the bounds and the inversion bit to change while
  *         it is low; protection is turned back on in the last write.
  * @rmtoll WPCR         WP_EN         LL_QSPI_ConfigWriteProtect\n
  *         WPLR         LBLK_NUM      LL_QSPI_ConfigWriteProtect\n
  *         WPHR         HBLK_NUM      LL_QSPI_ConfigWriteProtect\n
  *         WPCR         WPINV         LL_QSPI_ConfigWriteProtect
  * @param  QSPIx QSPI Instance
  * @param  LowerBlock First block of the range
  * @param  UpperBlock Last block of the range
  * @param  Inversion 1 to make the range the only writable region, 0 to make
  *         it the only protected one
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ConfigWriteProtect(QSPI_TypeDef *QSPIx, uint32_t LowerBlock,
                                                uint32_t UpperBlock, uint32_t Inversion)
{
  WRITE_REG(QSPIx->WPCR, 0x00000000U);
  WRITE_REG(QSPIx->WPLR, LowerBlock);
  WRITE_REG(QSPIx->WPHR, UpperBlock);
  WRITE_REG(QSPIx->WPCR,
            QSPI_WPCR_WP_EN | ((Inversion != 0UL) ? QSPI_WPCR_WPINV : 0UL));
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_Indirect Indirect access controllers
  * @{
  */

/**
  * @brief  Set the AHB address that steers an access to the indirect
  *         controllers.
  * @note   An AHB access between this address and this address + the window
  *         width is served from the controller SRAM instead of the flash
  *         array; anything outside goes to the direct access controller. The
  *         address has nothing to do with the flash address of the transfer
  *         and must lie inside the QSPI window,
  *         see @ref LL_QSPI_MEMORY_BASE.
  * @rmtoll IATR         IND_TAD       LL_QSPI_SetIndirectTriggerAddress
  * @param  QSPIx QSPI Instance
  * @param  Address Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetIndirectTriggerAddress(QSPI_TypeDef *QSPIx, uint32_t Address)
{
  WRITE_REG(QSPIx->IATR, Address);
}

/**
  * @brief  Get the indirect trigger address.
  * @rmtoll IATR         IND_TAD       LL_QSPI_GetIndirectTriggerAddress
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectTriggerAddress(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->IATR));
}

/**
  * @brief  Set the width of the indirect trigger window.
  * @rmtoll ITARR        RNGW          LL_QSPI_SetIndirectTriggerRange
  * @param  QSPIx QSPI Instance
  * @param  Range This parameter can be one of @ref QSPI_LL_EC_TRIGGER_RANGE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetIndirectTriggerRange(QSPI_TypeDef *QSPIx, uint32_t Range)
{
  MODIFY_REG(QSPIx->ITARR, QSPI_ITARR_RNGW, Range);
}

/**
  * @brief  Get the width of the indirect trigger window.
  * @rmtoll ITARR        RNGW          LL_QSPI_GetIndirectTriggerRange
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_TRIGGER_RANGE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectTriggerRange(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->ITARR, QSPI_ITARR_RNGW));
}

/**
  * @brief  Set the flash address an indirect read starts at.
  * @note   Program this and the byte count before every trigger: the hardware
  *         resamples both registers for the second queued transfer.
  * @rmtoll IRTSAR       ADDR          LL_QSPI_SetIndirectReadStartAddress
  * @param  QSPIx QSPI Instance
  * @param  Address Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetIndirectReadStartAddress(QSPI_TypeDef *QSPIx, uint32_t Address)
{
  WRITE_REG(QSPIx->IRTSAR, Address);
}

/**
  * @brief  Get the flash address an indirect read starts at.
  * @rmtoll IRTSAR       ADDR          LL_QSPI_GetIndirectReadStartAddress
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectReadStartAddress(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->IRTSAR));
}

/**
  * @brief  Set how many bytes an indirect read transfers.
  * @note   May be larger than the controller SRAM.
  * @rmtoll IRTNR        NUM           LL_QSPI_SetIndirectReadCount
  * @param  QSPIx QSPI Instance
  * @param  Bytes Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetIndirectReadCount(QSPI_TypeDef *QSPIx, uint32_t Bytes)
{
  WRITE_REG(QSPIx->IRTNR, Bytes);
}

/**
  * @brief  Get how many bytes an indirect read transfers.
  * @rmtoll IRTNR        NUM           LL_QSPI_GetIndirectReadCount
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectReadCount(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->IRTNR));
}

/**
  * @brief  Set the indirect read watermark, in bytes.
  * @note   The watermark interrupt fires once the SRAM holds more than this
  *         many bytes, and also once the very last byte of the transfer has
  *         landed even if the level never reaches the watermark - which is
  *         what saves software from tracking the tail of a transfer. Writing 0
  *         disables it; with DMA enabled the same register instead throttles
  *         the request rate.
  * @note   The fill level in QSPI_SFLR is counted in words, this register in
  *         bytes.
  * @rmtoll IRTWR        VALUE         LL_QSPI_SetIndirectReadWatermark
  * @param  QSPIx QSPI Instance
  * @param  Bytes Between 0x00000000 and 0xFFFFFFFF, 0 to disable
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetIndirectReadWatermark(QSPI_TypeDef *QSPIx, uint32_t Bytes)
{
  WRITE_REG(QSPIx->IRTWR, Bytes);
}

/**
  * @brief  Get the indirect read watermark, in bytes.
  * @rmtoll IRTWR        VALUE         LL_QSPI_GetIndirectReadWatermark
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectReadWatermark(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->IRTWR));
}

/**
  * @brief  Trigger an indirect read.
  * @note   QSPI_IRTR mixes trigger, status and write-1-to-clear bits, so this
  *         is a plain write of the one bit and never a read-modify-write: a
  *         read-modify-write would clear a pending completion status.
  *         Set the start address and the byte count
  *         first. Two transfers may be queued.
  * @rmtoll IRTR         RDST          LL_QSPI_StartIndirectRead
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_StartIndirectRead(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IRTR, QSPI_IRTR_RDST);
}

/**
  * @brief  Cancel the indirect read in progress.
  * @note   This is the abort of the indirect path. It also drops the queued
  *         transfer behind the one that is running. The
  *         memory-mapped path has no equivalent; see
  *         @ref LL_QSPI_DisableDirectAccess().
  * @rmtoll IRTR         RDDIS         LL_QSPI_CancelIndirectRead
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_CancelIndirectRead(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IRTR, QSPI_IRTR_RDDIS);
}

/**
  * @brief  Check whether an indirect read is running.
  * @note   Set and cleared by hardware only.
  * @rmtoll IRTR         RDPS          LL_QSPI_IsActiveFlag_INDRD_BUSY
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_INDRD_BUSY(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IRTR, QSPI_IRTR_RDPS) == QSPI_IRTR_RDPS) ? 1UL : 0UL);
}

/**
  * @brief  Check whether two indirect reads are already queued.
  * @rmtoll IRTR         RDQS          LL_QSPI_IsActiveFlag_INDRD_QUEUED
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_INDRD_QUEUED(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IRTR, QSPI_IRTR_RDQS) == QSPI_IRTR_RDQS) ? 1UL : 0UL);
}

/**
  * @brief  Check whether an indirect read has completed.
  * @note   This is the poll of the indirect read sequence.
  *         Acknowledge it with
  *         @ref LL_QSPI_ClearFlag_INDRD_DONE(), once per completed transfer.
  * @rmtoll IRTR         RDCS          LL_QSPI_IsActiveFlag_INDRD_DONE
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_INDRD_DONE(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IRTR, QSPI_IRTR_RDCS) == QSPI_IRTR_RDCS) ? 1UL : 0UL);
}

/**
  * @brief  Acknowledge one completed indirect read.
  * @note   Writing 1 clears the status and decrements the completion counter
  *         of @ref LL_QSPI_GetIndirectReadCompletedCount().
  * @rmtoll IRTR         RDCS          LL_QSPI_ClearFlag_INDRD_DONE
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_INDRD_DONE(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IRTR, QSPI_IRTR_RDCS);
}

/**
  * @brief  Check whether the indirect read region of the SRAM filled up.
  * @rmtoll IRTR         SRAMFS        LL_QSPI_IsActiveFlag_INDRD_SRAMFULL
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_INDRD_SRAMFULL(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IRTR, QSPI_IRTR_SRAMFS) == QSPI_IRTR_SRAMFS) ? 1UL : 0UL);
}

/**
  * @brief  Clear the indirect read SRAM full status.
  * @rmtoll IRTR         SRAMFS        LL_QSPI_ClearFlag_INDRD_SRAMFULL
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_INDRD_SRAMFULL(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IRTR, QSPI_IRTR_SRAMFS);
}

/**
  * @brief  Get the number of completed but not yet acknowledged indirect reads.
  * @rmtoll IRTR         IND_RNUM      LL_QSPI_GetIndirectReadCompletedCount
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and 3
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectReadCompletedCount(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->IRTR, QSPI_IRTR_IND_RNUM) >> QSPI_IRTR_IND_RNUM_Pos);
}

/**
  * @brief  Set the flash address an indirect write starts at.
  * @rmtoll IWTSAR       ADDR          LL_QSPI_SetIndirectWriteStartAddress
  * @param  QSPIx QSPI Instance
  * @param  Address Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetIndirectWriteStartAddress(QSPI_TypeDef *QSPIx, uint32_t Address)
{
  WRITE_REG(QSPIx->IWTSAR, Address);
}

/**
  * @brief  Get the flash address an indirect write starts at.
  * @rmtoll IWTSAR       ADDR          LL_QSPI_GetIndirectWriteStartAddress
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectWriteStartAddress(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->IWTSAR));
}

/**
  * @brief  Set how many bytes an indirect write transfers.
  * @rmtoll IWTNR        NUM           LL_QSPI_SetIndirectWriteCount
  * @param  QSPIx QSPI Instance
  * @param  Bytes Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetIndirectWriteCount(QSPI_TypeDef *QSPIx, uint32_t Bytes)
{
  WRITE_REG(QSPIx->IWTNR, Bytes);
}

/**
  * @brief  Get how many bytes an indirect write transfers.
  * @rmtoll IWTNR        NUM           LL_QSPI_GetIndirectWriteCount
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectWriteCount(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->IWTNR));
}

/**
  * @brief  Set the indirect write watermark, in bytes.
  * @note   This one works the other way round from the read watermark: the
  *         interrupt fires when the fill level drops *below* the value, and
  *         the register is disabled by writing 0xFFFFFFFF, which is also its
  *         reset value. With DMA enabled it must be at
  *         least one flash page, because the controller does not start a write
  *         burst before a page is buffered.
  * @rmtoll IWTWR        VALUE         LL_QSPI_SetIndirectWriteWatermark
  * @param  QSPIx QSPI Instance
  * @param  Bytes Between 0x00000000 and 0xFFFFFFFF, 0xFFFFFFFF to disable
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetIndirectWriteWatermark(QSPI_TypeDef *QSPIx, uint32_t Bytes)
{
  WRITE_REG(QSPIx->IWTWR, Bytes);
}

/**
  * @brief  Get the indirect write watermark, in bytes.
  * @rmtoll IWTWR        VALUE         LL_QSPI_GetIndirectWriteWatermark
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectWriteWatermark(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->IWTWR));
}

/**
  * @brief  Trigger an indirect write.
  * @note   Plain write of the one bit, for the same reason as
  *         @ref LL_QSPI_StartIndirectRead(). An indirect write outranks an
  *         indirect read in the arbiter.
  * @rmtoll IWTR         WR_ST         LL_QSPI_StartIndirectWrite
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_StartIndirectWrite(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IWTR, QSPI_IWTR_WR_ST);
}

/**
  * @brief  Cancel the indirect write in progress.
  * @note   Also drops the queued transfer behind it.
  * @rmtoll IWTR         WR_DIS        LL_QSPI_CancelIndirectWrite
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_CancelIndirectWrite(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IWTR, QSPI_IWTR_WR_DIS);
}

/**
  * @brief  Check whether an indirect write is running.
  * @rmtoll IWTR         WRPS          LL_QSPI_IsActiveFlag_INDWR_BUSY
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_INDWR_BUSY(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IWTR, QSPI_IWTR_WRPS) == QSPI_IWTR_WRPS) ? 1UL : 0UL);
}

/**
  * @brief  Check whether two indirect writes are already queued.
  * @rmtoll IWTR         WRQS          LL_QSPI_IsActiveFlag_INDWR_QUEUED
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_INDWR_QUEUED(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IWTR, QSPI_IWTR_WRQS) == QSPI_IWTR_WRQS) ? 1UL : 0UL);
}

/**
  * @brief  Check whether an indirect write has completed.
  * @rmtoll IWTR         WRCS          LL_QSPI_IsActiveFlag_INDWR_DONE
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_INDWR_DONE(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IWTR, QSPI_IWTR_WRCS) == QSPI_IWTR_WRCS) ? 1UL : 0UL);
}

/**
  * @brief  Acknowledge one completed indirect write.
  * @note   Writing 1 clears the status and decrements the completion counter
  *         of @ref LL_QSPI_GetIndirectWriteCompletedCount().
  * @rmtoll IWTR         WRCS          LL_QSPI_ClearFlag_INDWR_DONE
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_INDWR_DONE(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IWTR, QSPI_IWTR_WRCS);
}

/**
  * @brief  Get the number of completed but not yet acknowledged indirect writes.
  * @rmtoll IWTR         IND_WNUM      LL_QSPI_GetIndirectWriteCompletedCount
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and 3
  */
__STATIC_INLINE uint32_t LL_QSPI_GetIndirectWriteCompletedCount(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->IWTR, QSPI_IWTR_IND_WNUM) >> QSPI_IWTR_IND_WNUM_Pos);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_DMA DMA peripheral interface
  * @{
  */

/**
  * @brief  Set the number of bytes the controller asks for per DMA single
  *         request.
  * @note   Program it before the indirect transfer is triggered, and make sure
  *         the total byte count splits into whole bursts plus whole singles -
  *         the hardware does not handle a remainder.
  * @rmtoll DMACR        SNUMB         LL_QSPI_SetDMASingleSize
  * @param  QSPIx QSPI Instance
  * @param  Size This parameter can be one of @ref QSPI_LL_EC_DMA_SINGLE_SIZE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetDMASingleSize(QSPI_TypeDef *QSPIx, uint32_t Size)
{
  MODIFY_REG(QSPIx->DMACR, QSPI_DMACR_SNUMB, Size);
}

/**
  * @brief  Get the number of bytes per DMA single request.
  * @rmtoll DMACR        SNUMB         LL_QSPI_GetDMASingleSize
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_DMA_SINGLE_SIZE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetDMASingleSize(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DMACR, QSPI_DMACR_SNUMB));
}

/**
  * @brief  Set the number of bytes the controller asks for per DMA burst
  *         request.
  * @note   The controller falls back to single requests when the SRAM cannot
  *         supply or absorb that many bytes, or when fewer remain.
  * @rmtoll DMACR        BNUMB         LL_QSPI_SetDMABurstSize
  * @param  QSPIx QSPI Instance
  * @param  Size This parameter can be one of @ref QSPI_LL_EC_DMA_BURST_SIZE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetDMABurstSize(QSPI_TypeDef *QSPIx, uint32_t Size)
{
  MODIFY_REG(QSPIx->DMACR, QSPI_DMACR_BNUMB, Size);
}

/**
  * @brief  Get the number of bytes per DMA burst request.
  * @rmtoll DMACR        BNUMB         LL_QSPI_GetDMABurstSize
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_DMA_BURST_SIZE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetDMABurstSize(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->DMACR, QSPI_DMACR_BNUMB));
}

/**
  * @brief  Get the address a DMA channel must read from or write to.
  * @note   The QSPI has no data register in its APB block: the DMA moves data
  *         through the AHB indirect trigger window, so the address to give the
  *         DMA channel is the one programmed with
  *         @ref LL_QSPI_SetIndirectTriggerAddress(), for both directions.
  *         Set the channel to keep
  *         that address unchanged, and use the handshake numbers of
  *         @ref QSPI_LL_EC_DMA_REQUEST.
  * @rmtoll IATR         IND_TAD       LL_QSPI_DMA_GetRegAddr
  * @param  QSPIx QSPI Instance
  * @retval Address the DMA channel must be pointed at
  */
__STATIC_INLINE uint32_t LL_QSPI_DMA_GetRegAddr(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->IATR));
}

/**
  * @brief  Get the address of the SRAM fill level register.
  * @note   Handy when a DMA or another master is asked to sample the fill
  *         level. The address is taken from the register itself and widened
  *         through uintptr_t, never by casting the pointer straight to
  *         uint32_t, so the driver also builds on a 64-bit host.
  * @rmtoll SFLR         IND_RSFL      LL_QSPI_GetFillLevelRegAddr\n
  *         SFLR         IND_WSFL      LL_QSPI_GetFillLevelRegAddr
  * @param  QSPIx QSPI Instance
  * @retval Address of QSPI_SFLR
  */
__STATIC_INLINE uint32_t LL_QSPI_GetFillLevelRegAddr(const QSPI_TypeDef *QSPIx)
{
  return (uint32_t)(uintptr_t)&(QSPIx->SFLR);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_Command Software triggered instruction generator (STIG)
  * @{
  */

/**
  * @brief  Set the opcode of the next STIG command.
  * @note   The instruction line count comes from
  *         @ref LL_QSPI_SetInstructionMode(), and with two or four lines the
  *         opcode, address, dummy and data phases all go out in parallel on
  *         that many lines.
  * @rmtoll FCR          OPCODE        LL_QSPI_SetCommandOpcode
  * @param  QSPIx QSPI Instance
  * @param  Opcode Between 0x00 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetCommandOpcode(QSPI_TypeDef *QSPIx, uint32_t Opcode)
{
  MODIFY_REG(QSPIx->FCR, QSPI_FCR_OPCODE, Opcode << QSPI_FCR_OPCODE_Pos);
}

/**
  * @brief  Get the opcode of the next STIG command.
  * @rmtoll FCR          OPCODE        LL_QSPI_GetCommandOpcode
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00 and 0xFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetCommandOpcode(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->FCR, QSPI_FCR_OPCODE) >> QSPI_FCR_OPCODE_Pos);
}

/**
  * @brief  Give the next STIG command an address phase.
  * @note   The address phase is skipped entirely when this is clear; when it
  *         is set the width comes from @ref LL_QSPI_SetCommandAddressSize()
  *         and the value from @ref LL_QSPI_SetCommandAddress().
  * @rmtoll FCR          ADDR_EN       LL_QSPI_EnableCommandAddress
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableCommandAddress(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->FCR, QSPI_FCR_ADDR_EN);
}

/**
  * @brief  Skip the address phase of the next STIG command.
  * @rmtoll FCR          ADDR_EN       LL_QSPI_DisableCommandAddress
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableCommandAddress(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->FCR, QSPI_FCR_ADDR_EN);
}

/**
  * @brief  Check whether the next STIG command has an address phase.
  * @rmtoll FCR          ADDR_EN       LL_QSPI_IsEnabledCommandAddress
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledCommandAddress(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->FCR, QSPI_FCR_ADDR_EN) == QSPI_FCR_ADDR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set how many address bytes the next STIG command sends.
  * @note   Independent of @ref LL_QSPI_SetAddressSize(), which only covers the
  *         direct and indirect paths.
  * @rmtoll FCR          AD_NUM        LL_QSPI_SetCommandAddressSize
  * @param  QSPIx QSPI Instance
  * @param  AddressSize This parameter can be one of @ref QSPI_LL_EC_COMMAND_ADDRESS_SIZE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetCommandAddressSize(QSPI_TypeDef *QSPIx, uint32_t AddressSize)
{
  MODIFY_REG(QSPIx->FCR, QSPI_FCR_AD_NUM, AddressSize);
}

/**
  * @brief  Get how many address bytes the next STIG command sends.
  * @rmtoll FCR          AD_NUM        LL_QSPI_GetCommandAddressSize
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_COMMAND_ADDRESS_SIZE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetCommandAddressSize(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->FCR, QSPI_FCR_AD_NUM));
}

/**
  * @brief  Send the mode byte after the address of the next STIG command.
  * @note   The byte comes from @ref LL_QSPI_SetModeBits().
  * @rmtoll FCR          MODB_EN       LL_QSPI_EnableCommandModeBits
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableCommandModeBits(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->FCR, QSPI_FCR_MODB_EN);
}

/**
  * @brief  Skip the mode byte of the next STIG command.
  * @rmtoll FCR          MODB_EN       LL_QSPI_DisableCommandModeBits
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableCommandModeBits(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->FCR, QSPI_FCR_MODB_EN);
}

/**
  * @brief  Check whether the next STIG command sends the mode byte.
  * @rmtoll FCR          MODB_EN       LL_QSPI_IsEnabledCommandModeBits
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledCommandModeBits(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->FCR, QSPI_FCR_MODB_EN) == QSPI_FCR_MODB_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set the dummy clock cycles of the next STIG command.
  * @note   0 skips the dummy phase.
  * @rmtoll FCR          DUM_NUM       LL_QSPI_SetCommandDummyCycles
  * @param  QSPIx QSPI Instance
  * @param  Cycles Between 0 and @ref LL_QSPI_COMMAND_DUMMY_CYCLES_MAX
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetCommandDummyCycles(QSPI_TypeDef *QSPIx, uint32_t Cycles)
{
  MODIFY_REG(QSPIx->FCR, QSPI_FCR_DUM_NUM, Cycles << QSPI_FCR_DUM_NUM_Pos);
}

/**
  * @brief  Get the dummy clock cycles of the next STIG command.
  * @rmtoll FCR          DUM_NUM       LL_QSPI_GetCommandDummyCycles
  * @param  QSPIx QSPI Instance
  * @retval Between 0 and @ref LL_QSPI_COMMAND_DUMMY_CYCLES_MAX
  */
__STATIC_INLINE uint32_t LL_QSPI_GetCommandDummyCycles(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->FCR, QSPI_FCR_DUM_NUM) >> QSPI_FCR_DUM_NUM_Pos);
}

/**
  * @brief  Give the next STIG command a write data phase.
  * @note   Up to eight bytes, taken from QSPI_FCWLR and QSPI_FCWHR.
  * @rmtoll FCR          WR_EN         LL_QSPI_EnableCommandWriteData
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableCommandWriteData(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->FCR, QSPI_FCR_WR_EN);
}

/**
  * @brief  Skip the write data phase of the next STIG command.
  * @rmtoll FCR          WR_EN         LL_QSPI_DisableCommandWriteData
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableCommandWriteData(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->FCR, QSPI_FCR_WR_EN);
}

/**
  * @brief  Check whether the next STIG command has a write data phase.
  * @rmtoll FCR          WR_EN         LL_QSPI_IsEnabledCommandWriteData
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledCommandWriteData(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->FCR, QSPI_FCR_WR_EN) == QSPI_FCR_WR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set how many bytes the write data phase sends.
  * @rmtoll FCR          WD_NUM        LL_QSPI_SetCommandWriteDataSize
  * @param  QSPIx QSPI Instance
  * @param  Size This parameter can be one of @ref QSPI_LL_EC_COMMAND_WRITE_SIZE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetCommandWriteDataSize(QSPI_TypeDef *QSPIx, uint32_t Size)
{
  MODIFY_REG(QSPIx->FCR, QSPI_FCR_WD_NUM, Size);
}

/**
  * @brief  Get how many bytes the write data phase sends.
  * @rmtoll FCR          WD_NUM        LL_QSPI_GetCommandWriteDataSize
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_COMMAND_WRITE_SIZE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetCommandWriteDataSize(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->FCR, QSPI_FCR_WD_NUM));
}

/**
  * @brief  Give the next STIG command a read data phase.
  * @note   Up to eight bytes, returned in QSPI_FCRLR and QSPI_FCRHR.
  * @rmtoll FCR          RD_EN         LL_QSPI_EnableCommandReadData
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableCommandReadData(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->FCR, QSPI_FCR_RD_EN);
}

/**
  * @brief  Skip the read data phase of the next STIG command.
  * @rmtoll FCR          RD_EN         LL_QSPI_DisableCommandReadData
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableCommandReadData(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->FCR, QSPI_FCR_RD_EN);
}

/**
  * @brief  Check whether the next STIG command has a read data phase.
  * @rmtoll FCR          RD_EN         LL_QSPI_IsEnabledCommandReadData
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledCommandReadData(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->FCR, QSPI_FCR_RD_EN) == QSPI_FCR_RD_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set how many bytes the read data phase collects.
  * @rmtoll FCR          RD_NUM        LL_QSPI_SetCommandReadDataSize
  * @param  QSPIx QSPI Instance
  * @param  Size This parameter can be one of @ref QSPI_LL_EC_COMMAND_READ_SIZE
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetCommandReadDataSize(QSPI_TypeDef *QSPIx, uint32_t Size)
{
  MODIFY_REG(QSPIx->FCR, QSPI_FCR_RD_NUM, Size);
}

/**
  * @brief  Get how many bytes the read data phase collects.
  * @rmtoll FCR          RD_NUM        LL_QSPI_GetCommandReadDataSize
  * @param  QSPIx QSPI Instance
  * @retval One of @ref QSPI_LL_EC_COMMAND_READ_SIZE
  */
__STATIC_INLINE uint32_t LL_QSPI_GetCommandReadDataSize(const QSPI_TypeDef *QSPIx)
{
  return (READ_BIT(QSPIx->FCR, QSPI_FCR_RD_NUM));
}

/**
  * @brief  Set the address a STIG command uses.
  * @note   Write it before triggering the command.
  * @rmtoll FCAR         CMD_ADR       LL_QSPI_SetCommandAddress
  * @param  QSPIx QSPI Instance
  * @param  Address Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetCommandAddress(QSPI_TypeDef *QSPIx, uint32_t Address)
{
  WRITE_REG(QSPIx->FCAR, Address);
}

/**
  * @brief  Get the address a STIG command uses.
  * @rmtoll FCAR         CMD_ADR       LL_QSPI_GetCommandAddress
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetCommandAddress(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->FCAR));
}

/**
  * @brief  Set the low four bytes of the STIG write data.
  * @note   Write them before triggering the command.
  * @rmtoll FCWLR        CMD_DL        LL_QSPI_SetCommandWriteDataLow
  * @param  QSPIx QSPI Instance
  * @param  Data Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetCommandWriteDataLow(QSPI_TypeDef *QSPIx, uint32_t Data)
{
  WRITE_REG(QSPIx->FCWLR, Data);
}

/**
  * @brief  Get the low four bytes of the STIG write data.
  * @rmtoll FCWLR        CMD_DL        LL_QSPI_GetCommandWriteDataLow
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetCommandWriteDataLow(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->FCWLR));
}

/**
  * @brief  Set the high four bytes of the STIG write data.
  * @rmtoll FCWHR        CMD_DH        LL_QSPI_SetCommandWriteDataHigh
  * @param  QSPIx QSPI Instance
  * @param  Data Between 0x00000000 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_SetCommandWriteDataHigh(QSPI_TypeDef *QSPIx, uint32_t Data)
{
  WRITE_REG(QSPIx->FCWHR, Data);
}

/**
  * @brief  Get the high four bytes of the STIG write data.
  * @rmtoll FCWHR        CMD_DH        LL_QSPI_GetCommandWriteDataHigh
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetCommandWriteDataHigh(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->FCWHR));
}

/**
  * @brief  Get the low four bytes returned by a STIG command.
  * @note   Valid once @ref LL_QSPI_IsActiveFlag_CMDBUSY() has gone back to 0.
  * @rmtoll FCRLR        CMD_DL        LL_QSPI_GetCommandReadDataLow
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetCommandReadDataLow(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->FCRLR));
}

/**
  * @brief  Get the high four bytes returned by a STIG command.
  * @rmtoll FCRHR        CMD_DH        LL_QSPI_GetCommandReadDataHigh
  * @param  QSPIx QSPI Instance
  * @retval Between 0x00000000 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_QSPI_GetCommandReadDataHigh(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->FCRHR));
}

/**
  * @brief  Execute the STIG command described by the other fields of QSPI_FCR.
  * @note   Every other field of QSPI_FCR, plus QSPI_FCAR and the write data
  *         registers, must already hold their values: the trigger is the last
  *         write. QSPI_FCR.CMDS is read only and the
  *         remaining fields are read-write, so setting the single trigger bit
  *         with a read-modify-write is safe here, unlike on QSPI_IRTR and
  *         QSPI_IWTR.
  * @note   A STIG command outranks every AHB read in the arbiter.
  * @rmtoll FCR          CMDT          LL_QSPI_StartCommand
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_StartCommand(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->FCR, QSPI_FCR_CMDT);
}

/**
  * @brief  Check whether a STIG command is still executing.
  * @note   The controller sets it when it starts serving the request and
  *         clears it when the command is done; the read data registers are
  *         valid on the 1 to 0 transition. Another STIG
  *         command may be triggered as soon as it reads 0.
  * @rmtoll FCR          CMDS          LL_QSPI_IsActiveFlag_CMDBUSY
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_CMDBUSY(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->FCR, QSPI_FCR_CMDS) == QSPI_FCR_CMDS) ? 1UL : 0UL);
}

/**
  * @brief  Describe a whole STIG command and trigger it in one write.
  * @note   Phases are skipped by leaving the matching enable out of @p Phases:
  *         no address phase without @ref QSPI_FCR_ADDR_EN, no mode byte
  *         without @ref QSPI_FCR_MODB_EN, no write data without
  *         @ref QSPI_FCR_WR_EN, no read data without @ref QSPI_FCR_RD_EN, no
  *         dummy phase with 0 cycles. The address and the write data must
  *         already be in QSPI_FCAR / QSPI_FCWLR / QSPI_FCWHR.
  * @note   Writing the whole register at once also writes CMDT, which is the
  *         trigger, so this call starts the command.
  * @rmtoll FCR          OPCODE        LL_QSPI_ConfigCommand\n
  *         FCR          AD_NUM        LL_QSPI_ConfigCommand\n
  *         FCR          DUM_NUM       LL_QSPI_ConfigCommand\n
  *         FCR          WD_NUM        LL_QSPI_ConfigCommand\n
  *         FCR          RD_NUM        LL_QSPI_ConfigCommand\n
  *         FCR          CMDT          LL_QSPI_ConfigCommand
  * @param  QSPIx QSPI Instance
  * @param  Opcode Between 0x00 and 0xFF
  * @param  Phases Any combination of QSPI_FCR_ADDR_EN, QSPI_FCR_MODB_EN,
  *         QSPI_FCR_WR_EN and QSPI_FCR_RD_EN, or 0 for an opcode-only command
  * @param  AddressSize One of @ref QSPI_LL_EC_COMMAND_ADDRESS_SIZE, ignored
  *         without QSPI_FCR_ADDR_EN
  * @param  DummyCycles Between 0 and @ref LL_QSPI_COMMAND_DUMMY_CYCLES_MAX
  * @param  DataSize One of @ref QSPI_LL_EC_COMMAND_WRITE_SIZE and/or one of
  *         @ref QSPI_LL_EC_COMMAND_READ_SIZE, ignored without the matching
  *         enable
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ConfigCommand(QSPI_TypeDef *QSPIx, uint32_t Opcode, uint32_t Phases,
                                           uint32_t AddressSize, uint32_t DummyCycles,
                                           uint32_t DataSize)
{
  WRITE_REG(QSPIx->FCR,
            (Opcode << QSPI_FCR_OPCODE_Pos) | Phases | AddressSize |
            (DummyCycles << QSPI_FCR_DUM_NUM_Pos) | DataSize | QSPI_FCR_CMDT);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_FLAG_Management Flag management
  * @{
  */

/**
  * @brief  Read the whole interrupt flag register.
  * @note   The manual mentions that the controller can be configured so
  *         that reading QSPI_IFR clears the sources; the register table
  *         gives every bit the attribute R/W1C and calls
  *         write-to-clear the default, and no register in this chapter selects
  *         the other behaviour. Treat a read as non-destructive but clear the
  *         flags explicitly.
  * @rmtoll IFR          IFR           LL_QSPI_ReadFlag
  * @param  QSPIx QSPI Instance
  * @retval Combination of @ref QSPI_LL_EC_GET_FLAG
  */
__STATIC_INLINE uint32_t LL_QSPI_ReadFlag(const QSPI_TypeDef *QSPIx)
{
  return (READ_REG(QSPIx->IFR));
}

/**
  * @brief  Clear one or more flags.
  * @note   QSPI_IFR is write-1-to-clear, so this writes the bare mask. A
  *         read-modify-write would clear every flag that happened to be set.
  * @rmtoll IFR          IFR           LL_QSPI_ClearFlag
  * @param  QSPIx QSPI Instance
  * @param  Flags Combination of @ref QSPI_LL_EC_GET_FLAG
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag(QSPI_TypeDef *QSPIx, uint32_t Flags)
{
  WRITE_REG(QSPIx->IFR, Flags);
}

/**
  * @brief  Clear every flag of QSPI_IFR.
  * @note   The four legacy FIFO level flags re-assert immediately if the
  *         condition still holds; they are level indications, not events.
  * @rmtoll IFR          IFR           LL_QSPI_ClearFlag_ALL
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_ALL(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, LL_QSPI_FLAG_ALL);
}

/**
  * @brief  Check the transmit FIFO underflow flag.
  * @note   Legacy mode: the TX FIFO ran dry while a transfer was under way.
  * @rmtoll IFR          UDFF          LL_QSPI_IsActiveFlag_UDF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_UDF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_UDFF) == QSPI_IFR_UDFF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the transmit FIFO underflow flag.
  * @rmtoll IFR          UDFF          LL_QSPI_ClearFlag_UDF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_UDF(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_UDFF);
}

/**
  * @brief  Check the indirect operation complete flag.
  * @rmtoll IFR          IND_CF        LL_QSPI_IsActiveFlag_INDCMP
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_INDCMP(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_IND_CF) == QSPI_IFR_IND_CF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the indirect operation complete flag.
  * @rmtoll IFR          IND_CF        LL_QSPI_ClearFlag_INDCMP
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_INDCMP(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_IND_CF);
}

/**
  * @brief  Check the indirect request refused flag.
  * @note   Two indirect operations are already queued.
  * @rmtoll IFR          IND_RRF       LL_QSPI_IsActiveFlag_INDREJ
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_INDREJ(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_IND_RRF) == QSPI_IFR_IND_RRF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the indirect request refused flag.
  * @rmtoll IFR          IND_RRF       LL_QSPI_ClearFlag_INDREJ
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_INDREJ(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_IND_RRF);
}

/**
  * @brief  Check the write protection violation flag.
  * @rmtoll IFR          WPAF          LL_QSPI_IsActiveFlag_WPA
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_WPA(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_WPAF) == QSPI_IFR_WPAF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the write protection violation flag.
  * @rmtoll IFR          WPAF          LL_QSPI_ClearFlag_WPA
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_WPA(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_WPAF);
}

/**
  * @brief  Check the illegal AHB access flag.
  * @note   Raised by a wrapping AHB write burst, by a SPLIT or RETRY access,
  *         and by any AHB access made while the direct access controller is
  *         disabled.
  * @rmtoll IFR          AHB_AEF       LL_QSPI_IsActiveFlag_AHBERR
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_AHBERR(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_AHB_AEF) == QSPI_IFR_AHB_AEF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the illegal AHB access flag.
  * @rmtoll IFR          AHB_AEF       LL_QSPI_ClearFlag_AHBERR
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_AHBERR(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_AHB_AEF);
}

/**
  * @brief  Check the indirect transfer watermark flag.
  * @rmtoll IFR          IND_TWF       LL_QSPI_IsActiveFlag_INDWTR
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_INDWTR(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_IND_TWF) == QSPI_IFR_IND_TWF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the indirect transfer watermark flag.
  * @rmtoll IFR          IND_TWF       LL_QSPI_ClearFlag_INDWTR
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_INDWTR(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_IND_TWF);
}

/**
  * @brief  Check the receive overflow flag.
  * @note   Legacy mode only.
  * @rmtoll IFR          ROVF          LL_QSPI_IsActiveFlag_ROVF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_ROVF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_ROVF) == QSPI_IFR_ROVF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the receive overflow flag.
  * @rmtoll IFR          ROVF          LL_QSPI_ClearFlag_ROVF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_ROVF(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_ROVF);
}

/**
  * @brief  Check whether the legacy transmit FIFO is at or below its threshold.
  * @note   A live level indication, not an event: it comes back as soon as it
  *         is cleared while the condition holds. Meaningless outside legacy
  *         mode.
  * @rmtoll IFR          STFNFF        LL_QSPI_IsActiveFlag_TXFNF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_TXFNF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_STFNFF) == QSPI_IFR_STFNFF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the legacy transmit FIFO threshold flag.
  * @rmtoll IFR          STFNFF        LL_QSPI_ClearFlag_TXFNF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_TXFNF(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_STFNFF);
}

/**
  * @brief  Check whether the legacy transmit FIFO is full.
  * @rmtoll IFR          STFFF         LL_QSPI_IsActiveFlag_TXFF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_TXFF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_STFFF) == QSPI_IFR_STFFF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the legacy transmit FIFO full flag.
  * @rmtoll IFR          STFFF         LL_QSPI_ClearFlag_TXFF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_TXFF(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_STFFF);
}

/**
  * @brief  Check whether the legacy receive FIFO is at or above its threshold.
  * @rmtoll IFR          SRFNEF        LL_QSPI_IsActiveFlag_RXFNE
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_RXFNE(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_SRFNEF) == QSPI_IFR_SRFNEF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the legacy receive FIFO threshold flag.
  * @rmtoll IFR          SRFNEF        LL_QSPI_ClearFlag_RXFNE
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_RXFNE(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_SRFNEF);
}

/**
  * @brief  Check whether the legacy receive FIFO is full.
  * @rmtoll IFR          SRFFF         LL_QSPI_IsActiveFlag_RXFF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_RXFF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_SRFFF) == QSPI_IFR_SRFFF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the legacy receive FIFO full flag.
  * @rmtoll IFR          SRFFF         LL_QSPI_ClearFlag_RXFF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_RXFF(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_SRFFF);
}

/**
  * @brief  Check the indirect read SRAM full flag.
  * @rmtoll IFR          IND_RSFF      LL_QSPI_IsActiveFlag_INDRSF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_INDRSF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_IND_RSFF) == QSPI_IFR_IND_RSFF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the indirect read SRAM full flag.
  * @rmtoll IFR          IND_RSFF      LL_QSPI_ClearFlag_INDRSF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_INDRSF(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_IND_RSFF);
}

/**
  * @brief  Check the automatic polling expiry flag.
  * @rmtoll IFR          POLLF         LL_QSPI_IsActiveFlag_POLLEXP
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsActiveFlag_POLLEXP(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IFR, QSPI_IFR_POLLF) == QSPI_IFR_POLLF) ? 1UL : 0UL);
}

/**
  * @brief  Clear the automatic polling expiry flag.
  * @rmtoll IFR          POLLF         LL_QSPI_ClearFlag_POLLEXP
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_ClearFlag_POLLEXP(QSPI_TypeDef *QSPIx)
{
  WRITE_REG(QSPIx->IFR, QSPI_IFR_POLLF);
}

/**
  * @}
  */

/** @defgroup QSPI_LL_EF_IT_Management Interrupt management
  * @{
  */

/**
  * @brief  Unmask one or more interrupt sources.
  * @note   QSPI_IMR uses 1 for unmasked, the opposite of
  *         what the prose in the manual says.
  * @rmtoll IMR          IMR           LL_QSPI_EnableIT
  * @param  QSPIx QSPI Instance
  * @param  Sources Combination of @ref QSPI_LL_EC_IT
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT(QSPI_TypeDef *QSPIx, uint32_t Sources)
{
  SET_BIT(QSPIx->IMR, Sources);
}

/**
  * @brief  Mask one or more interrupt sources.
  * @rmtoll IMR          IMR           LL_QSPI_DisableIT
  * @param  QSPIx QSPI Instance
  * @param  Sources Combination of @ref QSPI_LL_EC_IT
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT(QSPI_TypeDef *QSPIx, uint32_t Sources)
{
  CLEAR_BIT(QSPIx->IMR, Sources);
}

/**
  * @brief  Check whether all of the given interrupt sources are unmasked.
  * @rmtoll IMR          IMR           LL_QSPI_IsEnabledIT
  * @param  QSPIx QSPI Instance
  * @param  Sources Combination of @ref QSPI_LL_EC_IT
  * @retval State of the sources (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT(const QSPI_TypeDef *QSPIx, uint32_t Sources)
{
  return ((READ_BIT(QSPIx->IMR, Sources) == Sources) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the transmit FIFO underflow interrupt.
  * @rmtoll IMR          UDFF          LL_QSPI_EnableIT_UDF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_UDF(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_UDFF);
}

/**
  * @brief  Mask the transmit FIFO underflow interrupt.
  * @rmtoll IMR          UDFF          LL_QSPI_DisableIT_UDF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_UDF(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_UDFF);
}

/**
  * @brief  Check whether the transmit FIFO underflow interrupt is unmasked.
  * @rmtoll IMR          UDFF          LL_QSPI_IsEnabledIT_UDF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_UDF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_UDFF) == QSPI_IMR_UDFF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the indirect operation complete interrupt.
  * @rmtoll IMR          IND_CF        LL_QSPI_EnableIT_INDCMP
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_INDCMP(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_IND_CF);
}

/**
  * @brief  Mask the indirect operation complete interrupt.
  * @rmtoll IMR          IND_CF        LL_QSPI_DisableIT_INDCMP
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_INDCMP(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_IND_CF);
}

/**
  * @brief  Check whether the indirect operation complete interrupt is unmasked.
  * @rmtoll IMR          IND_CF        LL_QSPI_IsEnabledIT_INDCMP
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_INDCMP(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_IND_CF) == QSPI_IMR_IND_CF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the indirect request refused interrupt.
  * @rmtoll IMR          IND_RRF       LL_QSPI_EnableIT_INDREJ
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_INDREJ(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_IND_RRF);
}

/**
  * @brief  Mask the indirect request refused interrupt.
  * @rmtoll IMR          IND_RRF       LL_QSPI_DisableIT_INDREJ
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_INDREJ(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_IND_RRF);
}

/**
  * @brief  Check whether the indirect request refused interrupt is unmasked.
  * @rmtoll IMR          IND_RRF       LL_QSPI_IsEnabledIT_INDREJ
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_INDREJ(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_IND_RRF) == QSPI_IMR_IND_RRF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the write protection violation interrupt.
  * @rmtoll IMR          WPAF          LL_QSPI_EnableIT_WPA
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_WPA(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_WPAF);
}

/**
  * @brief  Mask the write protection violation interrupt.
  * @rmtoll IMR          WPAF          LL_QSPI_DisableIT_WPA
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_WPA(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_WPAF);
}

/**
  * @brief  Check whether the write protection violation interrupt is unmasked.
  * @rmtoll IMR          WPAF          LL_QSPI_IsEnabledIT_WPA
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_WPA(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_WPAF) == QSPI_IMR_WPAF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the illegal AHB access interrupt.
  * @rmtoll IMR          AHB_AEF       LL_QSPI_EnableIT_AHBERR
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_AHBERR(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_AHB_AEF);
}

/**
  * @brief  Mask the illegal AHB access interrupt.
  * @rmtoll IMR          AHB_AEF       LL_QSPI_DisableIT_AHBERR
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_AHBERR(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_AHB_AEF);
}

/**
  * @brief  Check whether the illegal AHB access interrupt is unmasked.
  * @rmtoll IMR          AHB_AEF       LL_QSPI_IsEnabledIT_AHBERR
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_AHBERR(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_AHB_AEF) == QSPI_IMR_AHB_AEF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the indirect transfer watermark interrupt.
  * @rmtoll IMR          IND_TWF       LL_QSPI_EnableIT_INDWTR
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_INDWTR(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_IND_TWF);
}

/**
  * @brief  Mask the indirect transfer watermark interrupt.
  * @rmtoll IMR          IND_TWF       LL_QSPI_DisableIT_INDWTR
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_INDWTR(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_IND_TWF);
}

/**
  * @brief  Check whether the indirect transfer watermark interrupt is unmasked.
  * @rmtoll IMR          IND_TWF       LL_QSPI_IsEnabledIT_INDWTR
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_INDWTR(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_IND_TWF) == QSPI_IMR_IND_TWF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the receive overflow interrupt.
  * @rmtoll IMR          ROVF          LL_QSPI_EnableIT_ROVF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_ROVF(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_ROVF);
}

/**
  * @brief  Mask the receive overflow interrupt.
  * @rmtoll IMR          ROVF          LL_QSPI_DisableIT_ROVF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_ROVF(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_ROVF);
}

/**
  * @brief  Check whether the receive overflow interrupt is unmasked.
  * @rmtoll IMR          ROVF          LL_QSPI_IsEnabledIT_ROVF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_ROVF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_ROVF) == QSPI_IMR_ROVF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the legacy transmit FIFO threshold interrupt.
  * @rmtoll IMR          STFNFF        LL_QSPI_EnableIT_TXFNF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_TXFNF(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_STFNFF);
}

/**
  * @brief  Mask the legacy transmit FIFO threshold interrupt.
  * @rmtoll IMR          STFNFF        LL_QSPI_DisableIT_TXFNF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_TXFNF(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_STFNFF);
}

/**
  * @brief  Check whether the legacy transmit FIFO threshold interrupt is unmasked.
  * @rmtoll IMR          STFNFF        LL_QSPI_IsEnabledIT_TXFNF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_TXFNF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_STFNFF) == QSPI_IMR_STFNFF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the legacy transmit FIFO full interrupt.
  * @rmtoll IMR          STFFF         LL_QSPI_EnableIT_TXFF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_TXFF(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_STFFF);
}

/**
  * @brief  Mask the legacy transmit FIFO full interrupt.
  * @rmtoll IMR          STFFF         LL_QSPI_DisableIT_TXFF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_TXFF(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_STFFF);
}

/**
  * @brief  Check whether the legacy transmit FIFO full interrupt is unmasked.
  * @rmtoll IMR          STFFF         LL_QSPI_IsEnabledIT_TXFF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_TXFF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_STFFF) == QSPI_IMR_STFFF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the legacy receive FIFO threshold interrupt.
  * @rmtoll IMR          SRFNEF        LL_QSPI_EnableIT_RXFNE
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_RXFNE(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_SRFNEF);
}

/**
  * @brief  Mask the legacy receive FIFO threshold interrupt.
  * @rmtoll IMR          SRFNEF        LL_QSPI_DisableIT_RXFNE
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_RXFNE(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_SRFNEF);
}

/**
  * @brief  Check whether the legacy receive FIFO threshold interrupt is unmasked.
  * @rmtoll IMR          SRFNEF        LL_QSPI_IsEnabledIT_RXFNE
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_RXFNE(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_SRFNEF) == QSPI_IMR_SRFNEF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the legacy receive FIFO full interrupt.
  * @rmtoll IMR          SRFFF         LL_QSPI_EnableIT_RXFF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_RXFF(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_SRFFF);
}

/**
  * @brief  Mask the legacy receive FIFO full interrupt.
  * @rmtoll IMR          SRFFF         LL_QSPI_DisableIT_RXFF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_RXFF(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_SRFFF);
}

/**
  * @brief  Check whether the legacy receive FIFO full interrupt is unmasked.
  * @rmtoll IMR          SRFFF         LL_QSPI_IsEnabledIT_RXFF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_RXFF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_SRFFF) == QSPI_IMR_SRFFF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the indirect read SRAM full interrupt.
  * @rmtoll IMR          IND_RSFF      LL_QSPI_EnableIT_INDRSF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_INDRSF(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_IND_RSFF);
}

/**
  * @brief  Mask the indirect read SRAM full interrupt.
  * @rmtoll IMR          IND_RSFF      LL_QSPI_DisableIT_INDRSF
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_INDRSF(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_IND_RSFF);
}

/**
  * @brief  Check whether the indirect read SRAM full interrupt is unmasked.
  * @rmtoll IMR          IND_RSFF      LL_QSPI_IsEnabledIT_INDRSF
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_INDRSF(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_IND_RSFF) == QSPI_IMR_IND_RSFF) ? 1UL : 0UL);
}

/**
  * @brief  Unmask the automatic polling expiry interrupt.
  * @note   The event itself still has to be armed with
  *         @ref LL_QSPI_EnablePollingExpiration().
  * @rmtoll IMR          POLLF         LL_QSPI_EnableIT_POLLEXP
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_EnableIT_POLLEXP(QSPI_TypeDef *QSPIx)
{
  SET_BIT(QSPIx->IMR, QSPI_IMR_POLLF);
}

/**
  * @brief  Mask the automatic polling expiry interrupt.
  * @rmtoll IMR          POLLF         LL_QSPI_DisableIT_POLLEXP
  * @param  QSPIx QSPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_QSPI_DisableIT_POLLEXP(QSPI_TypeDef *QSPIx)
{
  CLEAR_BIT(QSPIx->IMR, QSPI_IMR_POLLF);
}

/**
  * @brief  Check whether the automatic polling expiry interrupt is unmasked.
  * @rmtoll IMR          POLLF         LL_QSPI_IsEnabledIT_POLLEXP
  * @param  QSPIx QSPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_QSPI_IsEnabledIT_POLLEXP(const QSPI_TypeDef *QSPIx)
{
  return ((READ_BIT(QSPIx->IMR, QSPI_IMR_POLLF) == QSPI_IMR_POLLF) ? 1UL : 0UL);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup QSPI_LL_EF_Init Initialization and de-initialization functions
  * @{
  */
ErrorStatus LL_QSPI_Init(QSPI_TypeDef *QSPIx, const LL_QSPI_InitTypeDef *QSPI_InitStruct);
ErrorStatus LL_QSPI_DeInit(QSPI_TypeDef *QSPIx);
void        LL_QSPI_StructInit(LL_QSPI_InitTypeDef *QSPI_InitStruct);
/**
  * @}
  */

/** @defgroup QSPI_LL_EF_Get_Freq Clock frequency functions
  * @{
  */
uint32_t    LL_QSPI_GetKernelClockFreq(const QSPI_TypeDef *QSPIx);
uint32_t    LL_QSPI_GetClockFrequency(const QSPI_TypeDef *QSPIx);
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

#endif /* defined (QSPI) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_QSPI_H */
