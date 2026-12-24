/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_i2c.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of I2C LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL I2C driver drives the three I2C interfaces of the UM324xF
    (I2C1 at 0x46007000, I2C2 at 0x46008000, I2C3 at 0x46009000). All three sit on APB1, so the register clock and every count in the
    timing registers is a PCLK1 cycle:
      (+) Master and slave, transmitter and receiver, 7-bit and 10-bit
          addressing, general call and START byte
      (+) Programmable SCL high / low counts per speed mode, spike suppression,
          SDA hold and SDA setup time
      (+) One command / data register for both directions, with the read-write
          bit, the STOP request and the RESTART request in the same word
      (+) Twelve interrupt sources with separate raw and masked status, plus the
          nine SMBus sources
      (+) DMA transmit and receive requests with their own watermarks
      (+) Init / DeInit / StructInit, a PCLK1 getter and a bit-rate calculator
          (USE_FULL_LL_DRIVER)

    [..]
    Interrupt vectors: I2C1_IRQn = 31, I2C2_IRQn = 32, I2C3_IRQn = 72.

    [..]
    Master configuration order:
      (#) Enable the instance clock with LL_APB1_EnableClock(LL_APB1_PERIPH_I2Cx)
          and set the pins up in the GPIO module.
      (#) LL_I2C_Disable() - every register below is only writable while the
          peripheral is disabled.
      (#) LL_I2C_SetMode(LL_I2C_MODE_MASTER).
      (#) LL_I2C_SetMasterAddressingMode() - 7 or 10 bit.
      (#) LL_I2C_SetSpeedMode() and the SCL counts of that mode, or
          LL_I2C_ConfigSpeed() / LL_I2C_Init() which compute them.
      (#) LL_I2C_SetRXFIFOThreshold() / LL_I2C_SetTXFIFOThreshold().
      (#) LL_I2C_DisableTxCommandBlock() - see the trap list, the reset value
          of that bit blocks every master transfer.
      (#) LL_I2C_EnableIT_xxx() for the sources that are wanted.
      (#) LL_I2C_Enable(), then poll LL_I2C_IsEnabledStatus().
      (#) LL_I2C_SetTargetAddress(), then push commands with
          LL_I2C_TransmitData8() / LL_I2C_RequestReadData().

    [..]
    Slave configuration order:
      (#) LL_I2C_Disable().
      (#) LL_I2C_SetSlaveAddressingMode() and LL_I2C_SetOwnAddress().
      (#) LL_I2C_SetMode(LL_I2C_MODE_SLAVE).
      (#) LL_I2C_EnableStopDetectIfAddressed() when only addressed transfers
          should raise STOP_DET.
      (#) Thresholds, interrupts, LL_I2C_Enable().

    [..]
    The command / data register, the part that is easiest to get wrong:
      (+) DATACMD is one register for both directions. Bits 7:0 are the data,
          bit 8 (CMD) is 0 for a write and 1 for a read, bit 9 (STOP) asks for
          a STOP after this byte and bit 10 (RESTART) asks for a RESTART before
          it. Bits 10:8 are write-only; reading DATACMD gives only the received
          byte and the value last written to bits 7:0 does not read back.
      (+) A master read is *requested*, not performed: every write of CMD = 1
          queues one read command in the TX FIFO and produces exactly one byte
          in the RX FIFO later. The data field is ignored for a read command,
          so N bytes need N writes of CMD = 1 and N reads of DATACMD. That is
          what @ref LL_I2C_RequestReadData() does.
      (+) STOP = 1 ends the transfer after the current byte whether or not the
          TX FIFO still holds commands. STOP = 0 keeps the transfer open, and
          if the TX FIFO runs empty the master holds SCL low (clock stretching)
          until software or DMA feeds it - it does not release the bus.
      (+) RESTART = 1 forces a RESTART before this byte even without a
          direction change; RESTART = 0 still gives one when the direction
          changes. Both need RESTART_EN in CR. With RESTART_EN = 0 the
          hardware issues STOP followed by START instead, and a 10-bit read, a
          START byte or a direction change inside a combined transfer sets
          TX_ABRT (RESTART_EN is CR bit 5).
      (+) In slave transmitter mode CMD is ignored except that CMD = 0 marks
          the byte in DATA as the one to send.

    [..]
    UM324xF specifics - read these before using the driver:
      (+) Read-to-clear status. This is the signature trap of this IP: most
          RAWISR bits are *not* cleared by writing anything, they are cleared by
          *reading* a dedicated register, and the value read is meaningless.
          RX_UNDER -> CLRRXUNDER, RX_OVER -> CLRRXOVER, TX_OVER -> CLRTXOVER,
          RD_REQ -> CLRRDREQ, TX_ABRT -> CLRTXABRT, RX_DONE -> CLRRXDONE,
          ACTIVITY -> CLRACTIVITY, STOP_DET -> CLRSTOPDET,
          START_DET -> CLRSTARTDET, GEN_CALL -> CLRGENCALL, and CLR for all of
          them at once. The LL_I2C_ClearFlag_xxx
          functions do that read and throw the value away.
      (+) Only TX_EMPTY and RX_FULL clear themselves: TX_EMPTY drops when the
          TX FIFO is written, RX_FULL when the RX FIFO is drained
          (RAWISR bits 4 and 2). There is no clear register for them
          and this driver offers no ClearFlag for them.
      (+) The SMBus status register uses the opposite convention: CLRSMBUSISR
          is write-only and a bit is cleared by writing 1 to it.
          Mixing the two conventions up is silent.
      (+) SMBUSINTMASK resets to 0x000001FF: all nine SMBus sources are
          unmasked out of reset, and an I2C interrupt handler that does not
          know about them never clears them. The two clock extension
          timeouts (SMBUSRAWISR bits 1:0) are live whenever MASTER_MODE is 1,
          so a master is exposed even without any SMBus use (their thresholds
          reset to 0xFFFFFFFF; the manual gives no unit). The manual does not
          say whether these sources share the I2Cx_IRQn line. The Linux
          DesignWare I2C driver masks them all in its init to stop interrupt
          storms (i2c_dw_init(), drivers/i2c/busses/i2c-designware-common.c),
          which suggests they do on that IP. LL_I2C_Init() does the same:
          SMBUSINTMASK = 0 and CLRSMBUSISR written with every bit; use
          LL_I2C_EnableSMBusIT() afterwards for SMBus.
      (+) Reading CLRTXABRT does more than clear a flag: TX_ABRT puts the TX
          FIFO into a flush state and holds it there, and only that read
          releases it, so a driver that skips it will never transmit again
          (RAWISR bit 6 and the CLRTXABRT description). Reading CLR is not
          enough: it clears the TX_ABRT bit but leaves the FIFO flushed, and
          the commands written next are dropped without a START (seen on the
          board, 2026-10-05). Call LL_I2C_ClearFlag_TX_ABRT() after an abort,
          before or instead of LL_I2C_ClearFlag_ALL().
      (+) ACTIVITY latches. Once set it stays set even on an idle bus until it
          is cleared, and reading CLRACTIVITY only clears it if the bus is
          really idle (RAWISR bit 8).
      (+) INTMASK is inverted with respect to its name: 1 means *not* masked,
          0 means masked, and the reset value is 0x000008FF, so RX_UNDER,
          RX_OVER, RX_FULL, TX_OVER, TX_EMPTY, RD_REQ, TX_ABRT, RX_DONE and
          GEN_CALL are already enabled out of reset while ACTIVITY, STOP_DET
          and START_DET are not.
      (+) INTMASK bit 14 is missing from the manual (bits 31:12 reserved,
          reset value 0x000008FF), yet it is set on this silicon:
          I2C1 INTMASK read 0x00004664 on the board after an example
          had cleared LL_I2C_IT_ALL and set exactly 0x00000664, both with
          read-modify-write calls (2026-10-06), so it comes out of reset as 1.
          Source of the meaning: the register map matches the Synopsys
          DesignWare I2C controller (inference from the layout, the manual
          names no IP), and there bit 14 is the SCL stuck-at-low interrupt
          (Zephyr drivers/i2c/i2c_dw_registers.h, DW_INTR_STAT_SCL_STUCK_LOW
          BIT(14)). The manual describes neither the source nor how to clear
          it, and LL_I2C_IT_ALL covers bits 11:0 only, so LL_I2C_Init() masks
          it (@ref LL_I2C_IT_SCL_STUCK_AT_LOW). The bit is writable: with that
          change the same example reads INTMASK 0x00000664 (board,
          2026-10-06). The Linux and Zephyr drivers
          never leave it set either: they write INTR_MASK as a whole (0, then
          only the sources they handle; i2c-designware-common.c,
          i2c-designware-master.c, i2c_dw.c). A vendor SPL header defining
          RAWISR bit 14 is quoted by a third-party report
          (um324xf_i2c.h:544-578); that file was not seen here.
      (+) EN resets to 0x00000004, which means TX_CMD_BLOCK = 1: the master is
          blocked from starting a transfer even with data in the TX FIFO until
          that bit is cleared (EN bit 2). LL_I2C_Init() clears
          it for a master; anyone configuring by hand must call
          LL_I2C_DisableTxCommandBlock(). The vendor HAL never touches it.
      (+) Disabling is not immediate. EN bit 0 is the request; ENSR bit 0
          (IC_EN) is the state. Poll LL_I2C_IsEnabledStatus() after
          LL_I2C_Disable() before writing any configuration register.
          ENSR also reports the two ways a disable can
          damage a slave transfer: SLV_DISABLED_WHILE_BUSY and
          SLV_RX_DATA_LOST.
      (+) CR bit 11 is inverted with respect to its name: BUS_CLEAR_FEATURE_CTRL
          = 0 *enables* bus clear, 1 disables it, and the reset value 0 leaves
          it enabled.
      (+) SR bit 1 is named TFNF ("TX FIFO not full") but the manual's own
          description of it reads "0: not full / 1: full", which contradicts
          both the name and the reset value 0x00000006 that the same section
          gives for an empty FIFO. Treat TFNF = 1 as "there is room for another
          command", which is what the name, the reset value and the vendor HAL
          all say.
      (+) CR bit 4 (10ADDR_MASTER) is listed as read-only in the register table
          of the manual, yet step 4 of the master configuration order in the same manual tells you to
          write it and the vendor HAL writes it. This driver writes it and the
          getter is there to confirm it took.
      (+) Mode is two bits that must agree. SLAVE_DISABLE = 1 with
          MASTER_MODE = 1 is master, both 0 is slave, and the two mixed
          combinations are listed as configuration errors in the manual. Use
          @ref LL_I2C_SetMode(), which writes both at once.
      (+) Reset values that are not zero: CR 0x00000065, TAR 0x00000055,
          SAR 0x00000055, SSSCLHCNT 0x0028, SSSCLLCNT 0x002F, FSSCLHCNT 0x0006,
          FSSCLLCNT 0x000D, INTMASK 0x000008FF (bit 14 also set on the
          silicon, see above), EN 0x00000004, SR 0x00000006,
          SDAHOLD 0x00000001, SDASETUP 0x00000064, ACKGENERALCALL 0x00000001,
          FSSPKLEN 0x00000001, SMBUSCLOCKLOWSEXT and SMBUSCLOCKLOWMEXT
          0xFFFFFFFF, SMBUSINTMASK 0x000001FF, SMBUSUDIDLSB 0xFFFFFFFF.
      (+) LL_I2C_DeInit() deliberately does not write DATACMD. A write to that
          register is not a configuration change, it pushes a command into the
          TX FIFO.
      (+) The TX FIFO holds four entries and the RX FIFO four bytes. The
          manual's feature list says "8-byte transmit and receive buffer";
          the vendor has confirmed that this is wrong and that the buffers
          are 4 bytes for transmit and 4 bytes for receive (2026-10-05). A
          probe of the identification register on this silicon gave the
          same depth (2026-09-16). The DMA watermark fields DMATDL and DMARDL are
          two bits wide, which only makes sense for a four-entry FIFO, while
          TXFLR / RXFLR carry a three-bit count. RX_TL and TX_TL are eight-bit
          fields but only the values 0..3 mean anything.
      (+) Four bytes at 400 kHz drain in about 90 us, so polling has almost no
          margin and interrupt or DMA operation is the normal way to drive this
          peripheral. Set the thresholds so that the interrupt arrives with
          bytes still in flight: TX_TL = 0 or 1 and RX_TL = 0 for the shortest
          transfers, higher only when the latency is known.
      (+) There is no high-speed (3.4 Mbit/s) mode on this chip; the maximum is
          1 Mbit/s. The two registers at offsets 0x24 and 0x28 that would hold
          the high-speed SCL counts are absent from the register list of
          the manual, and a probe confirmed that writes to them do not
          stick (2026-09-16). This driver does not expose them, and the SPEED
          encoding 3 that would select high speed is not offered.
      (+) The SCL high and low counts are programmable on this silicon - the
          identification register says the counts are not hard-coded - so the
          driver exposes SSSCLHCNT / SSSCLLCNT / FSSCLHCNT / FSSCLLCNT directly
          rather than only offering fixed presets.
      (+) The vendor HAL hard-codes SS 772 / 908 and FS 113 / 267 with no
          reference to the APB clock at all. Those totals correspond to about
          168 MHz for 100 kHz and about 152 MHz for 400 kHz, so they cannot
          both be right and neither matches the 48 MHz worked example of
          the manual. This driver computes the counts from the real
          PCLK1 instead.
      (+) SDAHOLD and FSSPKLEN are only writable while the peripheral is
          disabled. I2C_FSSPKLEN words the FSSPKLEN restriction as
          "I2C_CR[0] = 0", but CR[0] is MASTER_MODE, and the manual words the same
          restriction on SDAHOLD as "I2C_EN[0] = 0". Treat both as "write it
          while disabled", which is the only reading that is consistent.
      (+) SDASETUP counts one more cycle than it delays: I2C_SDASETUP asks
          for 11 to obtain 1000 ns at 10 MHz, that is setup = (value - 1) APB
          cycles. The minimum legal value is 2.
      (+) Clock stretching is not something this peripheral switches on. It
          stretches whenever it has to: as a master with STOP = 0 and an empty
          TX FIFO, and as a slave from the moment RD_REQ is raised until
          software writes the byte (RAWISR bit 5). The SMBus timeout
          registers are the only way to bound how long the other side may
          stretch.

    [..]
    Bit rate. The manual gives
        f_SCL = f_PCLK1 / (HCNT + LCNT)
        LCNT  = ceil(t_LOW_min x f_PCLK1)
        HCNT  = (HCNT + LCNT) - LCNT
    with t_LOW_min / t_HIGH_min of 4700 / 4000 ns in standard mode,
    1300 / 600 ns in fast mode and 500 / 260 ns in fast mode plus, and requires
    LCNT > FS_SPKLEN + 7 and HCNT > FS_SPKLEN + 5. This driver
    puts the maximum fall time t_f of the I2C specification on top of the
    minimum low time, as the Linux DesignWare driver does (300 ns in
    standard and fast mode, 120 ns in fast mode plus):
        LCNT  = ceil((t_LOW_min + t_f) x f_PCLK1)
    HCNT is still the rest of the period, so the bit rate does not change,
    and it must still cover t_HIGH_min. The real hardware adds a few
    internal cycles to each half period, so the measured rate is a little
    below the computed one; the manual's own worked example ignores that and
    so does this driver. Worked examples with FS_SPKLEN = 1:

      PCLK1    100 kHz (SS)      400 kHz (FS)      1 MHz (FS+)
              HCNT / LCNT       HCNT / LCNT       HCNT / LCNT
       48 MHz  240 / 240          43 /  77          18 /  30
       96 MHz  480 / 480          86 / 154          36 /  60
      144 MHz  720 / 720         129 / 231          54 /  90
      288 MHz 1440 / 1440        259 / 461         109 / 179

    Without t_f the 48 MHz fast-mode row would be 57 / 63, the manual's
    own worked example (the manual rounds 20.83 ns to 20.8 ns and so arrives
    at 58 / 63). With t_f the period no longer fits at a few low PCLK1
    values (7 MHz at 400 kHz, 16..21 MHz at 1 MHz); LL_I2C_ConfigSpeed()
    returns ERROR there.
    Measured without t_f on UM324X_EVB_PLUS (I2C3 master, PCLK1 288
    MHz, 100 kHz asked, 4.7k pull-ups, logic analyser at 200 MSa/s,
    2026-10-17): SCL 97.6 kHz, high 5.345 us, low 4.905 us, START hold 5.385
    us, repeated START setup 4.745 us, STOP setup 5.50 us, bus free time 4.81
    us, SDA driven low 300-305 ns after the SCL falling edge (SDA hold set to
    300 ns). Every value meets the standard-mode minimum of the I2C
    specification, but low time, repeated START setup and bus free time are
    only 0.05-0.2 us above the 4.7 us minimum, which is why the driver adds
    t_f. (The Linux driver adds t_f to t_HIGH as well; here the high count
    stays the rest of the period, otherwise 400 kHz would no longer fit.)
    Measured with t_f on the same board (2026-10-17, LL and SPL
    I2C_EEPROM_Poll pass): 100 kHz counts 1440 / 1440, SCL still 97.6 kHz,
    low 5.205 us, high 5.045 us, repeated START setup 5.050 us, bus free
    5.105 us, START hold 5.080 us, STOP setup 5.205 us: the low count
    governs low time, repeated START setup and bus free time (each +0.30 us),
    the high count governs high time, START hold and STOP setup (each
    -0.30 us, still 1 us above 4.0 us). 400 kHz (probe): counts 259 / 461,
    SCL 363 kHz, high 0.955 us, low 1.80 us, START hold 0.98 us, repeated
    START setup 1.03 us, STOP setup 1.11 us, bus free 1.705 us, all above
    the fast-mode minimum; the EEPROM test passes.

    [..]
    DMA. A transmit request is raised when the TX FIFO holds
    DMATDL entries or fewer, a receive request when the RX FIFO holds
    DMARDL + 1 entries or more. Point the DMA channel at
    @ref LL_I2C_DMA_GetRegAddr(), which returns the address of DATACMD for both
    directions. The handshake numbers on DMA1 are:
      (+) I2C1_TX: 6
      (+) I2C1_RX: 0, 5 or 7
      (+) I2C2_RX: 2 or 3
      (+) I2C3_TX: 4
      (+) I2C3_RX: 2
    The DMA1 handshake table lists no I2C2_TX entry, so I2C2 has no transmit handshake and
    its transmit side must be driven by the TX_EMPTY interrupt. Each number is
    shared with other peripherals and only one of them may use it at a time.
    A transmit descriptor must carry the full command word, not just the data
    byte, if it has to set STOP or RESTART on the last transfer.

    [..]
    Transfer abort. TX_ABRT tells you that the transfer failed but not why.
    The reason lives in a 32-bit register at offset 0x80, the word that
    the manual skips between SDAHOLD (0x7C) and SLVDATANACKONLY (0x84).
    The manual names one of its bits, SLV_ARB_LOST, in step 15 of its slave-mode ARP flow, but
    never describes the register, and the device header marks the word
    reserved. The bit assignment this driver publishes comes from the
    controller family the I2C was identified as. On this silicon only the
    offset and bit 0 are confirmed (2026-10-05: a read addressed to 0x57 with
    no device there gave 0x00000001, ADDR_NOACK_7B); the other bits are
    **not confirmed** - see @ref LL_I2C_GetAbortSource(). Every source it can report:
      (+) ADDR_NOACK_7B     : the 7-bit address was not acknowledged
      (+) ADDR1_NOACK_10B   : the first byte of a 10-bit address was not acked
      (+) ADDR2_NOACK_10B   : the second byte of a 10-bit address was not acked
      (+) DATA_NOACK        : a data byte was not acknowledged
      (+) GCALL_NOACK       : nobody acknowledged the general call
      (+) GCALL_READ        : a read was requested after a general call, which
                              the protocol does not allow
      (+) SBYTE_ACKDET      : a START byte was acknowledged, which is illegal
      (+) SBYTE_NORSTRT     : a START byte was asked for with RESTART disabled
      (+) RD_NORSTRT_10B    : a 10-bit read was asked for with RESTART disabled
      (+) MASTER_DIS        : a master operation was attempted with
                              MASTER_MODE = 0
      (+) ARB_LOST          : arbitration lost as a master
      (+) SLVFLUSH_TXFIFO   : a read request arrived with stale data still in
                              the slave TX FIFO, which was flushed
      (+) SLV_ARB_LOST      : arbitration lost as a slave transmitter
      (+) SLVRD_INTX        : software queued a read command while in slave
                              transmit mode
      (+) USER_ABRT         : the transfer was stopped by LL_I2C_Abort()
      (+) SDA_STUCK_AT_LOW  : SDA could not be released
    Two further sources of the family, the high-speed master code ack and the
    high-speed restart refusal, cannot occur here because the chip has no
    high-speed mode, and this driver gives them no constants.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_I2C_H
#define UM324XF_LL_I2C_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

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
/** @defgroup I2C_LL_Private_Constants I2C Private Constants
  * @{
  */

/**
  * @brief  Offset of the transfer abort source register inside an instance.
  * @note   The manual lists no register at 0x80 and the device header
  *         marks the word reserved, but the manual names one of its bits
  *         (SLV_ARB_LOST) and TX_ABRT is unusable without it. The offset and
  *         the bit assignment below come from the controller family this I2C
  *         was identified as. Confirmed on this silicon: the offset and bit 0
  *         (ADDR_NOACK_7B, 2026-10-05); the other bits are not.
  */
#define I2C_TXABRTSOURCE_OFFSET            0x80U

/**
  * @brief  Depth of the transmit and receive FIFOs, in entries.
  * @note   Four for each FIFO, confirmed by the vendor (2026-10-05) and by
  *         probing the identification register on this silicon
  *         (2026-09-16). The manual's "8-byte transmit and receive buffer"
  *         is wrong.
  */
#define I2C_FIFO_DEPTH                     4U

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup I2C_LL_Private_Macros I2C Private Macros
  * @{
  */

/**
  * @brief  The transfer abort source word of @p __INSTANCE__ as an rvalue.
  * @note   Pointer arithmetic on the instance, never a cast of an integer to a
  *         pointer, so the expression also works in a host build.
  */
#define __LL_I2C_ABRT_SOURCE(__INSTANCE__)                                     \
  (*(const __IO uint32_t *)(const void *)((const uint8_t *)(__INSTANCE__)      \
                                          + I2C_TXABRTSOURCE_OFFSET))

/**
  * @}
  */

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup I2C_LL_ES_INIT I2C Exported Init structure
  * @{
  */

/**
  * @brief  LL I2C init structure definition
  */
typedef struct
{
  uint32_t PeripheralMode;        /*!< Master or slave. The two CR bits that select it must agree, so they are written together.
                                       This parameter can be a value of @ref I2C_LL_EC_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_I2C_SetMode(). */

  uint32_t ClockSpeed;            /*!< Wanted SCL frequency in Hz. Init picks the speed mode and computes the SCL counts from PCLK1.
                                       This parameter must be a value between 1 and @ref LL_I2C_MAX_SPEED_FREQ. Ignored in slave mode.

                                       This field can be modified afterwards using unitary function @ref LL_I2C_ConfigSpeed(). */

  uint32_t AddressingMode;        /*!< 7-bit or 10-bit addressing. Init applies it to the master or the slave CR bit according to PeripheralMode.
                                       This parameter can be a value of @ref I2C_LL_EC_ADDRESSING_MODE.

                                       This field can be modified afterwards using unitary functions @ref LL_I2C_SetMasterAddressingMode() and @ref LL_I2C_SetSlaveAddressingMode(). */

  uint32_t OwnAddress;            /*!< Address this instance answers to as a slave. Only bits 6:0 are compared in 7-bit mode.
                                       This parameter must be a value between 0 and 0x3FF.

                                       This field can be modified afterwards using unitary function @ref LL_I2C_SetOwnAddress(). */

  uint32_t TargetAddress;         /*!< Address this instance drives as a master. Ignored when TargetMode is a general call.
                                       This parameter must be a value between 0 and 0x3FF.

                                       This field can be modified afterwards using unitary function @ref LL_I2C_SetTargetAddress(). */

  uint32_t TargetMode;            /*!< Plain addressed transfer, general call, START byte or SMBus quick command.
                                       This parameter can be a value of @ref I2C_LL_EC_TARGET_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_I2C_SetTargetMode(). */

  uint32_t GeneralCallAck;        /*!< Whether this instance acknowledges a general call addressed to it as a slave.
                                       This parameter can be a value of @ref I2C_LL_EC_GENERAL_CALL_ACK.

                                       This field can be modified afterwards using unitary functions @ref LL_I2C_EnableGeneralCallAck() and @ref LL_I2C_DisableGeneralCallAck(). */

  uint32_t Restart;               /*!< Whether the master may issue a RESTART. Without it a 10-bit read, a START byte and a direction change all abort.
                                       This parameter can be a value of @ref I2C_LL_EC_RESTART.

                                       This field can be modified afterwards using unitary functions @ref LL_I2C_EnableRestart() and @ref LL_I2C_DisableRestart(). */

  uint32_t SpikeLength;           /*!< Spike suppression limit in PCLK1 cycles. It also raises the minimum legal SCL counts.
                                       This parameter must be a value between 1 and 0xFF.

                                       This field can be modified afterwards using unitary function @ref LL_I2C_SetSpikeLength(). */

  uint32_t SDATxHoldTime;         /*!< SDA hold time while transmitting, in PCLK1 cycles.
                                       This parameter must be a value between 0 and 0xFFFF.

                                       This field can be modified afterwards using unitary function @ref LL_I2C_SetSDATxHoldTime(). */

  uint32_t TxFIFOThreshold;       /*!< TX FIFO level at or below which TX_EMPTY is raised.
                                       This parameter can be a value of @ref I2C_LL_EC_FIFO_THRESHOLD.

                                       This field can be modified afterwards using unitary function @ref LL_I2C_SetTXFIFOThreshold(). */

  uint32_t RxFIFOThreshold;       /*!< RX FIFO level at or above which RX_FULL is raised, counted from one.
                                       This parameter can be a value of @ref I2C_LL_EC_FIFO_THRESHOLD.

                                       This field can be modified afterwards using unitary function @ref LL_I2C_SetRXFIFOThreshold(). */
} LL_I2C_InitTypeDef;

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/* Exported constants --------------------------------------------------------*/
/** @defgroup I2C_LL_Exported_Constants I2C Exported Constants
  * @{
  */

/** @defgroup I2C_LL_EC_GET_FLAG Masked interrupt status flags
  * @note   Read from ISR, which shows a source only when INTMASK lets it
  *         through. The same names read from RAWISR with the
  *         LL_I2C_IsActiveRawFlag_xxx functions show it either way.
  * @{
  */
#define LL_I2C_ISR_RX_UNDER                I2C_ISR_RX_UNDER   /*!< DATACMD was read with an empty RX FIFO */
#define LL_I2C_ISR_RX_OVER                 I2C_ISR_RX_OVER    /*!< A byte arrived with a full RX FIFO and was lost */
#define LL_I2C_ISR_RX_FULL                 I2C_ISR_RX_FULL    /*!< RX FIFO reached the RX_TL threshold */
#define LL_I2C_ISR_TX_OVER                 I2C_ISR_TX_OVER    /*!< DATACMD was written with a full TX FIFO */
#define LL_I2C_ISR_TX_EMPTY                I2C_ISR_TX_EMPTY   /*!< TX FIFO fell to the TX_TL threshold */
#define LL_I2C_ISR_RD_REQ                  I2C_ISR_RD_REQ     /*!< A master is reading from this slave, SCL is held low */
#define LL_I2C_ISR_TX_ABRT                 I2C_ISR_TX_ABRT    /*!< The transfer was aborted, see LL_I2C_GetAbortSource() */
#define LL_I2C_ISR_RX_DONE                 I2C_ISR_RX_DONE    /*!< The master did not acknowledge the last byte this slave sent */
#define LL_I2C_ISR_ACTIVITY                I2C_ISR_ACTIVITY   /*!< Bus activity, latched until cleared */
#define LL_I2C_ISR_STOP_DET                I2C_ISR_STOP_DET   /*!< STOP condition seen */
#define LL_I2C_ISR_START_DET               I2C_ISR_START_DET  /*!< START or RESTART condition seen */
#define LL_I2C_ISR_GEN_CALL                I2C_ISR_GEN_CALL   /*!< General call address received */
#define LL_I2C_ISR_ALL                     (I2C_ISR_RX_UNDER | I2C_ISR_RX_OVER | I2C_ISR_RX_FULL | \
                                            I2C_ISR_TX_OVER | I2C_ISR_TX_EMPTY | I2C_ISR_RD_REQ | \
                                            I2C_ISR_TX_ABRT | I2C_ISR_RX_DONE | I2C_ISR_ACTIVITY | \
                                            I2C_ISR_STOP_DET | I2C_ISR_START_DET | I2C_ISR_GEN_CALL) /*!< Every status bit */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_IT Interrupt sources
  * @note   INTMASK is inverted with respect to its name: a bit set here means
  *         the source is *not* masked. Reset value 0x000008FF.
  * @{
  */
#define LL_I2C_IT_RX_UNDER                 I2C_INTMASK_RX_UNDER  /*!< RX FIFO underflow */
#define LL_I2C_IT_RX_OVER                  I2C_INTMASK_RX_OVER   /*!< RX FIFO overflow */
#define LL_I2C_IT_RX_FULL                  I2C_INTMASK_RX_FULL   /*!< RX FIFO threshold reached */
#define LL_I2C_IT_TX_OVER                  I2C_INTMASK_TX_OVER   /*!< TX FIFO overflow */
#define LL_I2C_IT_TX_EMPTY                 I2C_INTMASK_TX_EMPTY  /*!< TX FIFO threshold reached */
#define LL_I2C_IT_RD_REQ                   I2C_INTMASK_RD_REQ    /*!< Slave read request */
#define LL_I2C_IT_TX_ABRT                  I2C_INTMASK_TX_ABRT   /*!< Transfer abort */
#define LL_I2C_IT_RX_DONE                  I2C_INTMASK_RX_DONE   /*!< Slave transmit finished on a NACK */
#define LL_I2C_IT_ACTIVITY                 I2C_INTMASK_ACTIVITY  /*!< Bus activity */
#define LL_I2C_IT_STOP_DET                 I2C_INTMASK_STOP_DET  /*!< STOP detected */
#define LL_I2C_IT_START_DET                I2C_INTMASK_START_DET /*!< START detected */
#define LL_I2C_IT_GEN_CALL                 I2C_INTMASK_GEN_CALL  /*!< General call received */
#define LL_I2C_IT_ALL                      (I2C_INTMASK_RX_UNDER | I2C_INTMASK_RX_OVER | I2C_INTMASK_RX_FULL | \
                                            I2C_INTMASK_TX_OVER | I2C_INTMASK_TX_EMPTY | I2C_INTMASK_RD_REQ | \
                                            I2C_INTMASK_TX_ABRT | I2C_INTMASK_RX_DONE | I2C_INTMASK_ACTIVITY | \
                                            I2C_INTMASK_STOP_DET | I2C_INTMASK_START_DET | I2C_INTMASK_GEN_CALL) /*!< Every source */
#define LL_I2C_IT_RESET_MASK               0x000008FFU           /*!< Reset value of INTMASK */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_IT_UNDOC Interrupt mask bit not in the manual
  * @note   INTMASK bit 14. The manual lists bits 31:12 as reserved, but the
  *         bit reads 1 on this silicon out of reset (I2C1 INTMASK 0x00004664
  *         with 0x00000664 enabled, board 2026-10-06). In the DesignWare I2C
  *         controller whose register map this one matches (inference) it is
  *         the SCL stuck-at-low interrupt (Zephyr i2c_dw_registers.h,
  *         DW_INTR_STAT_SCL_STUCK_LOW BIT(14)). Not part of LL_I2C_IT_ALL;
  *         LL_I2C_Init() clears it. No function here enables it.
  * @{
  */
#define LL_I2C_IT_SCL_STUCK_AT_LOW         0x00004000U           /*!< INTMASK bit 14, SCL stuck at low (not in the manual) */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_STATUS Bus and FIFO status flags of SR
  * @{
  */
#define LL_I2C_SR_ACTIVITY                 I2C_SR_ACTIVITY                    /*!< Master or slave state machine busy */
#define LL_I2C_SR_TFNF                     I2C_SR_TFNF                        /*!< TX FIFO not full, room for another command */
#define LL_I2C_SR_TFE                      I2C_SR_TFE                         /*!< TX FIFO empty */
#define LL_I2C_SR_RFNE                     I2C_SR_RFNE                        /*!< RX FIFO not empty */
#define LL_I2C_SR_RFF                      I2C_SR_RFF                         /*!< RX FIFO full */
#define LL_I2C_SR_MST_ACTIVITY             I2C_SR_MST_ACTIVITY                /*!< Master state machine not idle */
#define LL_I2C_SR_SLV_ACTIVITY             I2C_SR_SLV_ACTIVITY                /*!< Slave state machine not idle */
#define LL_I2C_SR_SDA_STUCK_NOT_RECOVERED  I2C_SR_SDA_STUCK_NOT_RECOVERED     /*!< SDA still low after the recovery attempt */
#define LL_I2C_SR_SMBUS_QUICK_CMD          I2C_SR_SMBUS_QUICK_CMD             /*!< The R/W bit of a received SMBus quick command */
#define LL_I2C_SR_SMBUS_SLAVE_ADDR_VALID   I2C_SR_SMBUS_SLAVE_ADDR_VALID      /*!< SAR holds a valid SMBus slave address */
#define LL_I2C_SR_SMBUS_SLAVE_ADDR_RESOLVED I2C_SR_SMBUS_SLAVE_ADDR_RESOLVED  /*!< SAR was resolved by an ARP master */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_MODE Peripheral mode
  * @note   Only these two combinations of MASTER_MODE and
  *         SLAVE_DISABLE are legal, the other two are configuration errors.
  * @{
  */
#define LL_I2C_MODE_SLAVE                  0x00000000U                                  /*!< Slave enabled, master disabled */
#define LL_I2C_MODE_MASTER                 (I2C_CR_MASTER_MODE | I2C_CR_SLAVE_DISABLE)  /*!< Master enabled, slave disabled (reset value) */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_SPEED_MODE Speed mode
  * @note   The encoding is not a bit pattern of the speed: 1 is standard and 2
  *         covers both fast and fast plus. Encodings 0 and 3 are not offered;
  *         3 would be high speed, which this chip does not have.
  * @{
  */
#define LL_I2C_SPEED_MODE_STANDARD         (0x1UL << I2C_CR_SPEED_Pos) /*!< Standard mode, up to 100 kbit/s, uses SSSCLHCNT / SSSCLLCNT */
#define LL_I2C_SPEED_MODE_FAST             (0x2UL << I2C_CR_SPEED_Pos) /*!< Fast and fast plus, up to 1 Mbit/s, uses FSSCLHCNT / FSSCLLCNT (reset value) */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_ADDRESSING_MODE Addressing mode
  * @note   The value is the same for master and slave; the setters place it in
  *         the CR bit that belongs to the role.
  * @{
  */
#define LL_I2C_ADDRESSING_MODE_7BIT        0x00000000U /*!< 7-bit addressing (reset value) */
#define LL_I2C_ADDRESSING_MODE_10BIT       0x00000001U /*!< 10-bit addressing */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_TARGET_MODE Target address mode
  * @{
  */
#define LL_I2C_TARGET_NORMAL               0x00000000U                                     /*!< Ordinary addressed transfer to TAR.ADDR (reset value) */
#define LL_I2C_TARGET_GENERAL_CALL         I2C_TAR_SPECIAL                                 /*!< General call; writes only, and it stays in force until the mode is set back */
#define LL_I2C_TARGET_START_BYTE           (I2C_TAR_SPECIAL | I2C_TAR_GC_OR_START)         /*!< START byte command */
#define LL_I2C_TARGET_SMBUS_QUICK_CMD      (I2C_TAR_SPECIAL | I2C_TAR_SMBUS_QUICK_CMD)     /*!< SMBus quick command */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_RESTART Master RESTART permission
  * @{
  */
#define LL_I2C_RESTART_DISABLE             0x00000000U        /*!< STOP followed by START instead of a RESTART; aborts a 10-bit read, a START byte and any direction change */
#define LL_I2C_RESTART_ENABLE              I2C_CR_RESTART_EN  /*!< RESTART allowed (reset value) */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_GENERAL_CALL_ACK General call acknowledge
  * @{
  */
#define LL_I2C_GENERAL_CALL_ACK_DISABLE    0x00000000U                        /*!< A general call is neither acknowledged nor reported */
#define LL_I2C_GENERAL_CALL_ACK_ENABLE     I2C_ACKGENERALCALL_ACK_GEN_CALL    /*!< A general call is acknowledged and raises GEN_CALL (reset value) */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_DIRECTION Command direction
  * @{
  */
#define LL_I2C_DIRECTION_WRITE             0x00000000U        /*!< The command carries a byte to send */
#define LL_I2C_DIRECTION_READ              I2C_DATACMD_CMD    /*!< The command asks for one byte to be received; the data field is ignored */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_CONTROL Command bus control
  * @note   Combine with a bitwise or. Both bits are write-only.
  * @{
  */
#define LL_I2C_CONTROL_NONE                0x00000000U          /*!< Keep the transfer open; an empty TX FIFO stretches SCL */
#define LL_I2C_CONTROL_STOP                I2C_DATACMD_STOP     /*!< Issue a STOP after this byte, even with commands still queued */
#define LL_I2C_CONTROL_RESTART             I2C_DATACMD_RESTART  /*!< Issue a RESTART before this byte, even without a direction change */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_FIFO_THRESHOLD FIFO threshold
  * @note   The FIFOs hold four entries, so only these four values mean
  *         anything even though the fields are eight bits wide.
  * @{
  */
#define LL_I2C_FIFO_THRESHOLD_0            0x00000000U /*!< TX: raise TX_EMPTY when the TX FIFO is empty. RX: raise RX_FULL on the first byte (reset value) */
#define LL_I2C_FIFO_THRESHOLD_1            0x00000001U /*!< TX: one entry or fewer left. RX: two bytes or more */
#define LL_I2C_FIFO_THRESHOLD_2            0x00000002U /*!< TX: two entries or fewer left. RX: three bytes or more */
#define LL_I2C_FIFO_THRESHOLD_3            0x00000003U /*!< TX: three entries or fewer left. RX: four bytes, a full FIFO */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_DMA_LEVEL DMA watermark
  * @note   Both fields are two bits wide, which is the width a four-entry FIFO
  *         needs.
  * @{
  */
#define LL_I2C_DMA_LEVEL_0                 0x00000000U /*!< TX: request when the TX FIFO holds 0 entries. RX: request on the first byte (reset value) */
#define LL_I2C_DMA_LEVEL_1                 0x00000001U /*!< TX: 1 entry or fewer. RX: 2 bytes or more */
#define LL_I2C_DMA_LEVEL_2                 0x00000002U /*!< TX: 2 entries or fewer. RX: 3 bytes or more */
#define LL_I2C_DMA_LEVEL_3                 0x00000003U /*!< TX: 3 entries or fewer. RX: 4 bytes or more */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_ABORT_SOURCE Transfer abort sources
  * @warning Not confirmed on this silicon: the manual documents no
  *          register at offset 0x80. These positions come from the controller
  *          family the I2C was identified as. Only SLV_ARB_LOST is named by
  *          the manual at all, and even that without a
  *          register or a bit number.
  * @{
  */
#define LL_I2C_ABORT_ADDR_NOACK_7B         0x00000001U /*!< bit 0: the 7-bit address was not acknowledged */
#define LL_I2C_ABORT_ADDR1_NOACK_10B       0x00000002U /*!< bit 1: the first byte of a 10-bit address was not acknowledged */
#define LL_I2C_ABORT_ADDR2_NOACK_10B       0x00000004U /*!< bit 2: the second byte of a 10-bit address was not acknowledged */
#define LL_I2C_ABORT_DATA_NOACK            0x00000008U /*!< bit 3: a transmitted data byte was not acknowledged */
#define LL_I2C_ABORT_GCALL_NOACK           0x00000010U /*!< bit 4: nobody acknowledged the general call */
#define LL_I2C_ABORT_GCALL_READ            0x00000020U /*!< bit 5: a read was queued after a general call, which is not allowed */
#define LL_I2C_ABORT_SBYTE_ACKDET          0x00000080U /*!< bit 7: a START byte was acknowledged, which is illegal */
#define LL_I2C_ABORT_SBYTE_NORSTRT         0x00000200U /*!< bit 9: a START byte was asked for while RESTART is disabled */
#define LL_I2C_ABORT_RD_NORSTRT_10B        0x00000400U /*!< bit 10: a 10-bit read was asked for while RESTART is disabled */
#define LL_I2C_ABORT_MASTER_DIS            0x00000800U /*!< bit 11: a master operation was attempted with MASTER_MODE = 0 */
#define LL_I2C_ABORT_ARB_LOST              0x00001000U /*!< bit 12: arbitration lost as a master */
#define LL_I2C_ABORT_SLVFLUSH_TXFIFO       0x00002000U /*!< bit 13: a read request arrived with stale data in the slave TX FIFO, which was flushed */
#define LL_I2C_ABORT_SLV_ARB_LOST          0x00004000U /*!< bit 14: arbitration lost as a slave transmitter */
#define LL_I2C_ABORT_SLVRD_INTX            0x00008000U /*!< bit 15: a read command was queued while in slave transmit mode */
#define LL_I2C_ABORT_USER_ABRT             0x00010000U /*!< bit 16: the transfer was stopped by LL_I2C_Abort() */
#define LL_I2C_ABORT_SDA_STUCK_AT_LOW      0x00020000U /*!< bit 17: SDA could not be released */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_SMBUS_IT SMBus interrupt sources
  * @note   SMBUSINTMASK follows the same inverted convention as INTMASK: a bit
  *         set means the source is not masked. Reset value 0x000001FF;
  *         LL_I2C_Init() writes 0 (all masked).
  * @{
  */
#define LL_I2C_SMBUS_IT_SLV_CLOCK_EXTND_TIMEOUT  I2C_SMBUSINTMASK_M_SLV_CLOCK_EXTND_TIMEOUT  /*!< A slave stretched a transfer past SMBUSCLOCKLOWSEXT */
#define LL_I2C_SMBUS_IT_MST_CLOCK_EXTND_TIMEOUT  I2C_SMBUSINTMASK_M_MST_CLOCK_EXTND_TIMEOUT  /*!< A master phase ran past SMBUSCLOCKLOWMEXT */
#define LL_I2C_SMBUS_IT_QUICK_CMD_DET            I2C_SMBUSINTMASK_M_QUICK_CMD_DET            /*!< Quick command received */
#define LL_I2C_SMBUS_IT_HOST_NOTIFY_MST_DET      I2C_SMBUSINTMASK_M_HOST_NOTIFY_MST_DET      /*!< Host notify command received */
#define LL_I2C_SMBUS_IT_ARP_PREPARE_CMD_DET      I2C_SMBUSINTMASK_M_ARP_PREPARE_CMD_DET      /*!< Prepare to ARP command received */
#define LL_I2C_SMBUS_IT_ARP_RST_CMD_DET          I2C_SMBUSINTMASK_M_ARP_RST_CMD_DET          /*!< General or directed Reset Device command received */
#define LL_I2C_SMBUS_IT_ARP_GET_UDID_CMD_DET     I2C_SMBUSINTMASK_M_ARP_GET_UDID_CMD_DET     /*!< General or directed Get UDID command received */
#define LL_I2C_SMBUS_IT_ARP_ASSGN_ADDR_CMD_DET   I2C_SMBUSINTMASK_M_ARP_ASSGN_ADDM_CMD_DET   /*!< Assign Address command received */
#define LL_I2C_SMBUS_IT_SLV_RX_PEC_NACK          I2C_SMBUSINTMASK_M_SLV_RX_PEC_NACK          /*!< This slave answered an ARP PEC byte with a NACK */
#define LL_I2C_SMBUS_IT_ALL                      0x000001FFU                                 /*!< Every SMBus source, which is also the reset value of SMBUSINTMASK */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_SMBUS_FLAG SMBus status flags
  * @note   The bit positions of SMBUSISR, SMBUSRAWISR and CLRSMBUSISR line up,
  *         so one set of constants serves all three. CLRSMBUSISR is
  *         write-1-to-clear, the opposite of the read-to-clear registers of
  *         the ordinary status set.
  * @{
  */
#define LL_I2C_SMBUS_FLAG_SLV_CLOCK_EXTND_TIMEOUT I2C_SMBUSRAWISR_SLV_CLOCK_EXTND_TIMEOUT /*!< Slave clock extension timeout */
#define LL_I2C_SMBUS_FLAG_MST_CLOCK_EXTND_TIMEOUT I2C_SMBUSRAWISR_MST_CLOCK_EXTND_TIMEOUT /*!< Master clock extension timeout */
#define LL_I2C_SMBUS_FLAG_QUICK_CMD_DET           I2C_SMBUSRAWISR_QUICK_CMD_DET           /*!< Quick command received */
#define LL_I2C_SMBUS_FLAG_HOST_NOTIFY_MST_DET     I2C_SMBUSRAWISR_HOST_NOTIFY_MST_DET     /*!< Host notify command received */
#define LL_I2C_SMBUS_FLAG_ARP_PREPARE_CMD_DET     I2C_SMBUSRAWISR_ARP_PREPARE_CMD_DET     /*!< Prepare to ARP command received */
#define LL_I2C_SMBUS_FLAG_ARP_RST_CMD_DET         I2C_SMBUSRAWISR_ARP_RST_CMD_DET         /*!< Reset Device command received */
#define LL_I2C_SMBUS_FLAG_ARP_GET_UDID_CMD_DET    I2C_SMBUSRAWISR_ARP_GET_UDID_CMD_DET    /*!< Get UDID command received */
#define LL_I2C_SMBUS_FLAG_ARP_ASSGN_ADDR_CMD_DET  I2C_SMBUSRAWISR_ARP_ASSGN_ADDCMD_DET    /*!< Assign Address command received */
#define LL_I2C_SMBUS_FLAG_SLV_RX_PEC_NACK         I2C_SMBUSRAWISR_SLV_RX_PEC_NACK         /*!< ARP PEC byte answered with a NACK */
#define LL_I2C_SMBUS_FLAG_ALL                     0x000001FFU                             /*!< Every SMBus status bit */
/**
  * @}
  */

/** @defgroup I2C_LL_EC_LIMITS Programming limits
  * @{
  */
#define LL_I2C_MAX_SPEED_FREQ              1000000U /*!< Highest SCL frequency, 1 Mbit/s; there is no high-speed mode on this chip */
#define LL_I2C_SCL_COUNT_MAX               0xFFFFU  /*!< SCL count registers are 16 bits wide */
#define LL_I2C_SS_SCL_HCNT_MAX             65525U   /*!< Largest usable SSSCLHCNT: the idle detector counts to SSSCLHCNT + 10 */
#define LL_I2C_SDA_SETUP_MIN               2U       /*!< Smallest legal SDASETUP value */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup I2C_LL_Exported_Macros I2C Exported Macros
  * @{
  */

/**
  * @brief  Write @p __VALUE__ to @p __REG__ of @p __INSTANCE__.
  */
#define LL_I2C_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG((__INSTANCE__)->__REG__, (__VALUE__))

/**
  * @brief  Read @p __REG__ of @p __INSTANCE__.
  */
#define LL_I2C_ReadReg(__INSTANCE__, __REG__) READ_REG((__INSTANCE__)->__REG__)

/**
  * @brief  Number of PCLK1 cycles that covers @p __NS__ nanoseconds, rounded up.
  * @note   The product is formed in MHz so that it stays inside 32 bits at the
  *         288 MHz the APB1 bus allows. @p __PCLK1FREQ__ is therefore truncated
  *         to whole MHz, which costs at most one count.
  * @param  __PCLK1FREQ__ APB1 clock in Hz
  * @param  __NS__ duration in nanoseconds
  * @retval Number of cycles
  */
#define __LL_I2C_CALC_CYCLES_FROM_NS(__PCLK1FREQ__, __NS__)                    \
  (((((__PCLK1FREQ__) / 1000000U) * (uint32_t)(__NS__)) + 999U) / 1000U)

/**
  * @brief  Sum of the two SCL counts that gives @p __SCLFREQ__.
  * @note   f_SCL = f_PCLK1 / (HCNT + LCNT).
  * @param  __PCLK1FREQ__ APB1 clock in Hz
  * @param  __SCLFREQ__ wanted SCL frequency in Hz
  * @retval HCNT + LCNT
  */
#define __LL_I2C_CALC_SCL_TOTAL_COUNT(__PCLK1FREQ__, __SCLFREQ__)              \
  ((__PCLK1FREQ__) / (__SCLFREQ__))

/**
  * @brief  SCL frequency that a pair of counts produces.
  * @param  __PCLK1FREQ__ APB1 clock in Hz
  * @param  __HCNT__ SCL high count
  * @param  __LCNT__ SCL low count
  * @retval SCL frequency in Hz
  */
#define __LL_I2C_CALC_SCL_FREQ(__PCLK1FREQ__, __HCNT__, __LCNT__)              \
  ((__PCLK1FREQ__) / ((uint32_t)(__HCNT__) + (uint32_t)(__LCNT__)))

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup I2C_LL_Exported_Functions I2C Exported Functions
  * @{
  */

/** @defgroup I2C_LL_EF_Enable Peripheral enable, disable and abort
  * @{
  */

/**
  * @brief  Enable the I2C peripheral.
  * @note   Everything that has to be written while the peripheral is disabled
  *         must already be in place: CR, the SCL counts, SDAHOLD, SDASETUP and
  *         FSSPKLEN.
  * @rmtoll EN           ENABLE        LL_I2C_Enable
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_Enable(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->EN, I2C_EN_ENABLE);
}

/**
  * @brief  Disable the I2C peripheral.
  * @note   The request is not honoured at once. Poll
  *         @ref LL_I2C_IsEnabledStatus() until it reads 0 before writing any
  *         configuration register.
  * @note   Disabling also clears the two FIFOs and drops the GEN_CALL status.
  * @rmtoll EN           ENABLE        LL_I2C_Disable
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_Disable(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->EN, I2C_EN_ENABLE);
}

/**
  * @brief  Check whether the I2C peripheral has been asked to be enabled.
  * @note   This is the request, not the state. @ref LL_I2C_IsEnabledStatus()
  *         is the state.
  * @rmtoll EN           ENABLE        LL_I2C_IsEnabled
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabled(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->EN, I2C_EN_ENABLE) == I2C_EN_ENABLE) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the enable or disable has actually taken effect.
  * @note   ENSR bit 0 follows EN bit 0 only once the
  *         hardware has finished. This is the bit to poll after
  *         @ref LL_I2C_Disable().
  * @rmtoll ENSR         IC_EN         LL_I2C_IsEnabledStatus
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledStatus(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ENSR, I2C_ENSR_IC_EN) == I2C_ENSR_IC_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check whether a slave was disabled in the middle of a transfer.
  * @rmtoll ENSR         SLV_DISABLED_WHILE_BUSY  LL_I2C_IsActiveFlag_SLV_DISABLED_WHILE_BUSY
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_SLV_DISABLED_WHILE_BUSY(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ENSR, I2C_ENSR_SLV_DISABLED_WHILE_BUSY) == I2C_ENSR_SLV_DISABLED_WHILE_BUSY) ? 1UL : 0UL);
}

/**
  * @brief  Check whether a slave receive lost data when the peripheral was disabled.
  * @note   I2C_ENSR bit 2: set when the transfer had already reached
  *         the data phase, so the byte that was NACKed is gone.
  * @rmtoll ENSR         SLV_RX_DATA_LOST  LL_I2C_IsActiveFlag_SLV_RX_DATA_LOST
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_SLV_RX_DATA_LOST(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ENSR, I2C_ENSR_SLV_RX_DATA_LOST) == I2C_ENSR_SLV_RX_DATA_LOST) ? 1UL : 0UL);
}

/**
  * @brief  Ask the master to abort the transfer in progress.
  * @note   I2C_EN bit 1: the bit cannot be cleared by software. The
  *         controller finishes the byte it is on, sends a STOP, flushes the TX
  *         FIFO, raises TX_ABRT and clears the bit itself. Poll
  *         @ref LL_I2C_IsActiveAbort() for the end of it.
  * @rmtoll EN           ABORT         LL_I2C_Abort
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_Abort(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->EN, I2C_EN_ABORT);
}

/**
  * @brief  Check whether an abort is still running.
  * @rmtoll EN           ABORT         LL_I2C_IsActiveAbort
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveAbort(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->EN, I2C_EN_ABORT) == I2C_EN_ABORT) ? 1UL : 0UL);
}

/**
  * @brief  Block the master from starting a transfer.
  * @rmtoll EN           TX_CMD_BLOCK  LL_I2C_EnableTxCommandBlock
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableTxCommandBlock(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->EN, I2C_EN_TX_CMD_BLOCK);
}

/**
  * @brief  Let the master start as soon as the TX FIFO has a command.
  * @note   EN resets to 0x00000004, so this bit is set out of reset and a
  *         master that never clears it will sit on a full TX FIFO and do
  *         nothing (EN bit 2). The vendor HAL does not clear it.
  * @rmtoll EN           TX_CMD_BLOCK  LL_I2C_DisableTxCommandBlock
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableTxCommandBlock(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->EN, I2C_EN_TX_CMD_BLOCK);
}

/**
  * @brief  Check whether the master is blocked from starting a transfer.
  * @rmtoll EN           TX_CMD_BLOCK  LL_I2C_IsEnabledTxCommandBlock
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledTxCommandBlock(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->EN, I2C_EN_TX_CMD_BLOCK) == I2C_EN_TX_CMD_BLOCK) ? 1UL : 0UL);
}

/**
  * @brief  Start the SDA recovery sequence.
  * @note   I2C_EN bit 3: only meaningful while TX_ABRT is pending
  *         with SDA held low. The bit clears itself. Check the outcome with
  *         @ref LL_I2C_IsActiveFlag_SDA_STUCK_NOT_RECOVERED().
  * @rmtoll EN           SDA_STUCK_RECOVERY_ENABLE  LL_I2C_EnableSDAStuckRecovery
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableSDAStuckRecovery(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->EN, I2C_EN_SDA_STUCK_RECOVERY_ENABLE);
}

/**
  * @brief  Check whether the SDA recovery sequence is still running.
  * @rmtoll EN           SDA_STUCK_RECOVERY_ENABLE  LL_I2C_IsEnabledSDAStuckRecovery
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledSDAStuckRecovery(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->EN, I2C_EN_SDA_STUCK_RECOVERY_ENABLE) == I2C_EN_SDA_STUCK_RECOVERY_ENABLE) ? 1UL : 0UL);
}

/**
  * @brief  Issue an SMBus master clock reset.
  * @rmtoll EN           SMBUS_CLK_RESET  LL_I2C_EnableSMBusClockReset
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableSMBusClockReset(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->EN, I2C_EN_SMBUS_CLK_RESET);
}

/**
  * @brief  Stop issuing an SMBus master clock reset.
  * @rmtoll EN           SMBUS_CLK_RESET  LL_I2C_DisableSMBusClockReset
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableSMBusClockReset(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->EN, I2C_EN_SMBUS_CLK_RESET);
}

/**
  * @brief  Check whether the SMBus master clock reset is asserted.
  * @rmtoll EN           SMBUS_CLK_RESET  LL_I2C_IsEnabledSMBusClockReset
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledSMBusClockReset(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->EN, I2C_EN_SMBUS_CLK_RESET) == I2C_EN_SMBUS_CLK_RESET) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup I2C_LL_EF_Configuration Peripheral configuration
  * @{
  */

/**
  * @brief  Select master or slave.
  * @note   MASTER_MODE and SLAVE_DISABLE must agree; the manual's CR register
  *         description lists the mixed combinations as configuration
  *         errors, so this function always writes both.
  * @note   Write it while the peripheral is disabled.
  * @rmtoll CR           MASTER_MODE   LL_I2C_SetMode\n
  *         CR           SLAVE_DISABLE LL_I2C_SetMode
  * @param  I2Cx I2C instance
  * @param  Mode This parameter can be one of @ref I2C_LL_EC_MODE
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetMode(I2C_TypeDef *I2Cx, uint32_t Mode)
{
  MODIFY_REG(I2Cx->CR, I2C_CR_MASTER_MODE | I2C_CR_SLAVE_DISABLE, Mode);
}

/**
  * @brief  Get the master / slave selection.
  * @rmtoll CR           MASTER_MODE   LL_I2C_GetMode\n
  *         CR           SLAVE_DISABLE LL_I2C_GetMode
  * @param  I2Cx I2C instance
  * @retval One of @ref I2C_LL_EC_MODE, or a mixed value if an illegal pair was written
  */
__STATIC_INLINE uint32_t LL_I2C_GetMode(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->CR, I2C_CR_MASTER_MODE | I2C_CR_SLAVE_DISABLE));
}

/**
  * @brief  Select the speed mode, which also selects the pair of SCL counters.
  * @note   Master only. Standard mode uses SSSCLHCNT / SSSCLLCNT, fast mode
  *         uses FSSCLHCNT / FSSCLLCNT for both fast and fast plus
  *         (CR bits 2:1).
  * @rmtoll CR           SPEED         LL_I2C_SetSpeedMode
  * @param  I2Cx I2C instance
  * @param  SpeedMode This parameter can be one of @ref I2C_LL_EC_SPEED_MODE
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetSpeedMode(I2C_TypeDef *I2Cx, uint32_t SpeedMode)
{
  MODIFY_REG(I2Cx->CR, I2C_CR_SPEED, SpeedMode);
}

/**
  * @brief  Get the speed mode.
  * @rmtoll CR           SPEED         LL_I2C_GetSpeedMode
  * @param  I2Cx I2C instance
  * @retval One of @ref I2C_LL_EC_SPEED_MODE
  */
__STATIC_INLINE uint32_t LL_I2C_GetSpeedMode(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->CR, I2C_CR_SPEED));
}

/**
  * @brief  Select 7-bit or 10-bit addressing for master transfers.
  * @note   The register table of the manual marks CR bit 4 read-only,
  *         but step 4 of the manual's master configuration order tells you to write it and the
  *         vendor HAL writes it. Read it back with
  *         @ref LL_I2C_GetMasterAddressingMode() to confirm it took.
  * @rmtoll CR           10ADDR_MASTER LL_I2C_SetMasterAddressingMode
  * @param  I2Cx I2C instance
  * @param  AddressingMode This parameter can be one of @ref I2C_LL_EC_ADDRESSING_MODE
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetMasterAddressingMode(I2C_TypeDef *I2Cx, uint32_t AddressingMode)
{
  MODIFY_REG(I2Cx->CR, I2C_CR_10ADDR_MASTER, AddressingMode << I2C_CR_10ADDR_MASTER_Pos);
}

/**
  * @brief  Get the master addressing mode.
  * @rmtoll CR           10ADDR_MASTER LL_I2C_GetMasterAddressingMode
  * @param  I2Cx I2C instance
  * @retval One of @ref I2C_LL_EC_ADDRESSING_MODE
  */
__STATIC_INLINE uint32_t LL_I2C_GetMasterAddressingMode(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->CR, I2C_CR_10ADDR_MASTER) >> I2C_CR_10ADDR_MASTER_Pos);
}

/**
  * @brief  Select 7-bit or 10-bit addressing for slave operation.
  * @note   I2C_CR bit 3: in 7-bit mode only SAR bits 6:0 are
  *         compared and 10-bit addressing is ignored altogether; in 10-bit
  *         mode the instance answers only to 10-bit addressing.
  * @rmtoll CR           10ADDR_SLAVE  LL_I2C_SetSlaveAddressingMode
  * @param  I2Cx I2C instance
  * @param  AddressingMode This parameter can be one of @ref I2C_LL_EC_ADDRESSING_MODE
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetSlaveAddressingMode(I2C_TypeDef *I2Cx, uint32_t AddressingMode)
{
  MODIFY_REG(I2Cx->CR, I2C_CR_10ADDR_SLAVE, AddressingMode << I2C_CR_10ADDR_SLAVE_Pos);
}

/**
  * @brief  Get the slave addressing mode.
  * @rmtoll CR           10ADDR_SLAVE  LL_I2C_GetSlaveAddressingMode
  * @param  I2Cx I2C instance
  * @retval One of @ref I2C_LL_EC_ADDRESSING_MODE
  */
__STATIC_INLINE uint32_t LL_I2C_GetSlaveAddressingMode(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->CR, I2C_CR_10ADDR_SLAVE) >> I2C_CR_10ADDR_SLAVE_Pos);
}

/**
  * @brief  Allow the master to issue a RESTART.
  * @rmtoll CR           RESTART_EN    LL_I2C_EnableRestart
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableRestart(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->CR, I2C_CR_RESTART_EN);
}

/**
  * @brief  Forbid the master from issuing a RESTART.
  * @note   I2C_CR bit 5: with RESTART disabled a START byte, a
  *         direction change inside a combined transfer and a 10-bit read all
  *         set TX_ABRT, and what would have been a RESTART becomes a STOP
  *         followed by a START.
  * @rmtoll CR           RESTART_EN    LL_I2C_DisableRestart
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableRestart(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->CR, I2C_CR_RESTART_EN);
}

/**
  * @brief  Check whether the master may issue a RESTART.
  * @rmtoll CR           RESTART_EN    LL_I2C_IsEnabledRestart
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledRestart(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->CR, I2C_CR_RESTART_EN) == I2C_CR_RESTART_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the bus clear feature of the master.
  * @note   The control bit is inverted: enabling means clearing
  *         BUS_CLEAR_FEATURE_CTRL (CR bit 11). The reset value 0
  *         already leaves the feature enabled.
  * @rmtoll CR           BUS_CLEAR_FEATURE_CTRL  LL_I2C_EnableBusClear
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableBusClear(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->CR, I2C_CR_BUS_CLEAR_FEATURE_CTRL);
}

/**
  * @brief  Disable the bus clear feature of the master.
  * @rmtoll CR           BUS_CLEAR_FEATURE_CTRL  LL_I2C_DisableBusClear
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableBusClear(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->CR, I2C_CR_BUS_CLEAR_FEATURE_CTRL);
}

/**
  * @brief  Check whether the bus clear feature is enabled.
  * @rmtoll CR           BUS_CLEAR_FEATURE_CTRL  LL_I2C_IsEnabledBusClear
  * @param  I2Cx I2C instance
  * @retval State of the feature (1 = enabled), which is the inverse of the bit
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledBusClear(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->CR, I2C_CR_BUS_CLEAR_FEATURE_CTRL) == 0UL) ? 1UL : 0UL);
}

/**
  * @brief  Raise TX_EMPTY only once the shift register has also emptied.
  * @note   I2C_RAWISR bit 4: with this bit set TX_EMPTY means "the last
  *         byte is on the wire", which is what a transmitter needs before it
  *         issues a STOP; with it clear TX_EMPTY only means the FIFO drained.
  * @rmtoll CR           TX_EMPTY_CTRL LL_I2C_EnableTXEmptyOnShiftEmpty
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableTXEmptyOnShiftEmpty(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->CR, I2C_CR_TX_EMPTY_CTRL);
}

/**
  * @brief  Raise TX_EMPTY as soon as the TX FIFO reaches its threshold.
  * @rmtoll CR           TX_EMPTY_CTRL LL_I2C_DisableTXEmptyOnShiftEmpty
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableTXEmptyOnShiftEmpty(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->CR, I2C_CR_TX_EMPTY_CTRL);
}

/**
  * @brief  Check how TX_EMPTY is generated.
  * @rmtoll CR           TX_EMPTY_CTRL LL_I2C_IsEnabledTXEmptyOnShiftEmpty
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledTXEmptyOnShiftEmpty(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->CR, I2C_CR_TX_EMPTY_CTRL) == I2C_CR_TX_EMPTY_CTRL) ? 1UL : 0UL);
}

/**
  * @brief  Raise STOP_DET only for transfers addressed to this slave.
  * @note   Slave only. I2C_CR bit 7 also warns that with this bit
  *         set a general call produces no STOP_DET at all, because the address
  *         does not match SAR.
  * @rmtoll CR           STOP_DET_IFADDRESSED  LL_I2C_EnableStopDetectIfAddressed
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableStopDetectIfAddressed(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->CR, I2C_CR_STOP_DET_IFADDRESSED);
}

/**
  * @brief  Raise STOP_DET for every STOP on the bus.
  * @rmtoll CR           STOP_DET_IFADDRESSED  LL_I2C_DisableStopDetectIfAddressed
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableStopDetectIfAddressed(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->CR, I2C_CR_STOP_DET_IFADDRESSED);
}

/**
  * @brief  Check whether STOP_DET is restricted to addressed transfers.
  * @rmtoll CR           STOP_DET_IFADDRESSED  LL_I2C_IsEnabledStopDetectIfAddressed
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledStopDetectIfAddressed(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->CR, I2C_CR_STOP_DET_IFADDRESSED) == I2C_CR_STOP_DET_IFADDRESSED) ? 1UL : 0UL);
}

/**
  * @brief  Acknowledge a general call addressed to this slave.
  * @note   Reset value. With it cleared a general call is neither acknowledged
  *         nor reported.
  * @rmtoll ACKGENERALCALL ACK_GEN_CALL  LL_I2C_EnableGeneralCallAck
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableGeneralCallAck(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->ACKGENERALCALL, I2C_ACKGENERALCALL_ACK_GEN_CALL);
}

/**
  * @brief  Ignore a general call addressed to this slave.
  * @rmtoll ACKGENERALCALL ACK_GEN_CALL  LL_I2C_DisableGeneralCallAck
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableGeneralCallAck(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->ACKGENERALCALL, I2C_ACKGENERALCALL_ACK_GEN_CALL);
}

/**
  * @brief  Check whether a general call is acknowledged.
  * @rmtoll ACKGENERALCALL ACK_GEN_CALL  LL_I2C_IsEnabledGeneralCallAck
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledGeneralCallAck(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ACKGENERALCALL, I2C_ACKGENERALCALL_ACK_GEN_CALL) == I2C_ACKGENERALCALL_ACK_GEN_CALL) ? 1UL : 0UL);
}

/**
  * @brief  Make the slave receiver answer every data byte with a NACK.
  * @note   Address bytes are still acknowledged, only data
  *         bytes are refused. Used to push a master away while the application
  *         cannot take data.
  * @rmtoll SLVDATANACKONLY NACK         LL_I2C_EnableSlaveDataNackOnly
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableSlaveDataNackOnly(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->SLVDATANACKONLY, I2C_SLVDATANACKONLY_NACK);
}

/**
  * @brief  Let the slave receiver acknowledge normally.
  * @rmtoll SLVDATANACKONLY NACK         LL_I2C_DisableSlaveDataNackOnly
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableSlaveDataNackOnly(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->SLVDATANACKONLY, I2C_SLVDATANACKONLY_NACK);
}

/**
  * @brief  Check whether the slave receiver refuses every data byte.
  * @rmtoll SLVDATANACKONLY NACK         LL_I2C_IsEnabledSlaveDataNackOnly
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledSlaveDataNackOnly(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SLVDATANACKONLY, I2C_SLVDATANACKONLY_NACK) == I2C_SLVDATANACKONLY_NACK) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup I2C_LL_EF_Addressing Own and target address
  * @{
  */

/**
  * @brief  Set the address this instance answers to as a slave.
  * @note   Only bits 6:0 are compared when the slave addressing mode is 7-bit.
  *         Reset value 0x55.
  * @rmtoll SAR          ADDR          LL_I2C_SetOwnAddress
  * @param  I2Cx I2C instance
  * @param  OwnAddress Value between 0 and 0x3FF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetOwnAddress(I2C_TypeDef *I2Cx, uint32_t OwnAddress)
{
  MODIFY_REG(I2Cx->SAR, I2C_SAR_ADDR, OwnAddress);
}

/**
  * @brief  Get the slave address of this instance.
  * @rmtoll SAR          ADDR          LL_I2C_GetOwnAddress
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0x3FF
  */
__STATIC_INLINE uint32_t LL_I2C_GetOwnAddress(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->SAR, I2C_SAR_ADDR));
}

/**
  * @brief  Set the address this instance drives as a master.
  * @note   Ignored while the target mode is a general call.
  *         Reset value 0x55.
  * @note   The manual's master flow writes TAR after enabling the instance,
  *         but does not say whether a change made while it is enabled takes
  *         effect. The I2C_EEPROM examples change it only between transfers,
  *         with the instance disabled (LL_I2C_Disable(), poll
  *         LL_I2C_IsEnabledStatus()), as open-source drivers for this
  *         controller family do.
  * @rmtoll TAR          ADDR          LL_I2C_SetTargetAddress
  * @param  I2Cx I2C instance
  * @param  TargetAddress Value between 0 and 0x3FF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetTargetAddress(I2C_TypeDef *I2Cx, uint32_t TargetAddress)
{
  MODIFY_REG(I2Cx->TAR, I2C_TAR_ADDR, TargetAddress);
}

/**
  * @brief  Get the master target address.
  * @rmtoll TAR          ADDR          LL_I2C_GetTargetAddress
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0x3FF
  */
__STATIC_INLINE uint32_t LL_I2C_GetTargetAddress(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->TAR, I2C_TAR_ADDR));
}

/**
  * @brief  Choose between a plain transfer, a general call, a START byte and an SMBus quick command.
  * @note   General call mode stays in force until SPECIAL is
  *         cleared again, and only writes are allowed while it is. The START
  *         byte command needs a single write of TAR.ADDR.
  * @rmtoll TAR          SPECIAL       LL_I2C_SetTargetMode\n
  *         TAR          GC_OR_START   LL_I2C_SetTargetMode\n
  *         TAR          SMBUS_QUICK_CMD LL_I2C_SetTargetMode
  * @param  I2Cx I2C instance
  * @param  TargetMode This parameter can be one of @ref I2C_LL_EC_TARGET_MODE
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetTargetMode(I2C_TypeDef *I2Cx, uint32_t TargetMode)
{
  MODIFY_REG(I2Cx->TAR, I2C_TAR_SPECIAL | I2C_TAR_GC_OR_START | I2C_TAR_SMBUS_QUICK_CMD, TargetMode);
}

/**
  * @brief  Get the target mode.
  * @rmtoll TAR          SPECIAL       LL_I2C_GetTargetMode\n
  *         TAR          GC_OR_START   LL_I2C_GetTargetMode\n
  *         TAR          SMBUS_QUICK_CMD LL_I2C_GetTargetMode
  * @param  I2Cx I2C instance
  * @retval One of @ref I2C_LL_EC_TARGET_MODE
  */
__STATIC_INLINE uint32_t LL_I2C_GetTargetMode(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->TAR, I2C_TAR_SPECIAL | I2C_TAR_GC_OR_START | I2C_TAR_SMBUS_QUICK_CMD));
}

/**
  * @brief  Write the whole target register in one access.
  * @rmtoll TAR          ADDR          LL_I2C_ConfigTarget\n
  *         TAR          SPECIAL       LL_I2C_ConfigTarget\n
  *         TAR          GC_OR_START   LL_I2C_ConfigTarget\n
  *         TAR          SMBUS_QUICK_CMD LL_I2C_ConfigTarget
  * @param  I2Cx I2C instance
  * @param  TargetAddress Value between 0 and 0x3FF
  * @param  TargetMode This parameter can be one of @ref I2C_LL_EC_TARGET_MODE
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ConfigTarget(I2C_TypeDef *I2Cx, uint32_t TargetAddress, uint32_t TargetMode)
{
  MODIFY_REG(I2Cx->TAR,
             I2C_TAR_ADDR | I2C_TAR_SPECIAL | I2C_TAR_GC_OR_START | I2C_TAR_SMBUS_QUICK_CMD,
             TargetAddress | TargetMode);
}

/**
  * @}
  */

/** @defgroup I2C_LL_EF_Timing SCL timing, spike filter and SDA timing
  * @{
  */

/**
  * @brief  Set the standard mode SCL high count.
  * @note   The manual requires it to be greater than FSSPKLEN + 5, and
  *         I2C_SSSCLHCNT caps the useful range at 65525 because the bus idle detector
  *         counts to this value plus 10. Reset value 0x28.
  * @rmtoll SSSCLHCNT    SS_SCL_HCNT   LL_I2C_SetStandardModeSCLHighCount
  * @param  I2Cx I2C instance
  * @param  Count Value between 6 and @ref LL_I2C_SS_SCL_HCNT_MAX
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetStandardModeSCLHighCount(I2C_TypeDef *I2Cx, uint32_t Count)
{
  MODIFY_REG(I2Cx->SSSCLHCNT, I2C_SSSCLHCNT_SS_SCL_HCNT, Count);
}

/**
  * @brief  Get the standard mode SCL high count.
  * @rmtoll SSSCLHCNT    SS_SCL_HCNT   LL_I2C_GetStandardModeSCLHighCount
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFFFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetStandardModeSCLHighCount(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->SSSCLHCNT, I2C_SSSCLHCNT_SS_SCL_HCNT));
}

/**
  * @brief  Set the standard mode SCL low count.
  * @note   Minimum 8, and greater than FSSPKLEN + 7. Reset value 0x2F.
  * @rmtoll SSSCLLCNT    SS_SCL_LCNT   LL_I2C_SetStandardModeSCLLowCount
  * @param  I2Cx I2C instance
  * @param  Count Value between 8 and 0xFFFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetStandardModeSCLLowCount(I2C_TypeDef *I2Cx, uint32_t Count)
{
  MODIFY_REG(I2Cx->SSSCLLCNT, I2C_SSSCLLCNT_SS_SCL_LCNT, Count);
}

/**
  * @brief  Get the standard mode SCL low count.
  * @rmtoll SSSCLLCNT    SS_SCL_LCNT   LL_I2C_GetStandardModeSCLLowCount
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFFFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetStandardModeSCLLowCount(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->SSSCLLCNT, I2C_SSSCLLCNT_SS_SCL_LCNT));
}

/**
  * @brief  Set the fast mode SCL high count.
  * @note   Used for both fast mode and fast mode plus. Minimum 6, and greater
  *         than FSSPKLEN + 5. Reset value 0x6.
  * @rmtoll FSSCLHCNT    FS_SCL_HCNT   LL_I2C_SetFastModeSCLHighCount
  * @param  I2Cx I2C instance
  * @param  Count Value between 6 and 0xFFFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetFastModeSCLHighCount(I2C_TypeDef *I2Cx, uint32_t Count)
{
  MODIFY_REG(I2Cx->FSSCLHCNT, I2C_FSSCLHCNT_FS_SCL_HCNT, Count);
}

/**
  * @brief  Get the fast mode SCL high count.
  * @rmtoll FSSCLHCNT    FS_SCL_HCNT   LL_I2C_GetFastModeSCLHighCount
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFFFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetFastModeSCLHighCount(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->FSSCLHCNT, I2C_FSSCLHCNT_FS_SCL_HCNT));
}

/**
  * @brief  Set the fast mode SCL low count.
  * @note   Minimum 8, and greater than FSSPKLEN + 7.
  *         Reset value 0xD.
  * @rmtoll FSSCLLCNT    FS_SCL_LCNT   LL_I2C_SetFastModeSCLLowCount
  * @param  I2Cx I2C instance
  * @param  Count Value between 8 and 0xFFFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetFastModeSCLLowCount(I2C_TypeDef *I2Cx, uint32_t Count)
{
  MODIFY_REG(I2Cx->FSSCLLCNT, I2C_FSSCLLCNT_FS_SCL_LCNT, Count);
}

/**
  * @brief  Get the fast mode SCL low count.
  * @rmtoll FSSCLLCNT    FS_SCL_LCNT   LL_I2C_GetFastModeSCLLowCount
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFFFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetFastModeSCLLowCount(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->FSSCLLCNT, I2C_FSSCLLCNT_FS_SCL_LCNT));
}

/**
  * @brief  Write both standard mode SCL counts.
  * @rmtoll SSSCLHCNT    SS_SCL_HCNT   LL_I2C_ConfigStandardModeTiming\n
  *         SSSCLLCNT    SS_SCL_LCNT   LL_I2C_ConfigStandardModeTiming
  * @param  I2Cx I2C instance
  * @param  HighCount SCL high count
  * @param  LowCount SCL low count
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ConfigStandardModeTiming(I2C_TypeDef *I2Cx, uint32_t HighCount, uint32_t LowCount)
{
  WRITE_REG(I2Cx->SSSCLHCNT, HighCount);
  WRITE_REG(I2Cx->SSSCLLCNT, LowCount);
}

/**
  * @brief  Write both fast mode SCL counts.
  * @rmtoll FSSCLHCNT    FS_SCL_HCNT   LL_I2C_ConfigFastModeTiming\n
  *         FSSCLLCNT    FS_SCL_LCNT   LL_I2C_ConfigFastModeTiming
  * @param  I2Cx I2C instance
  * @param  HighCount SCL high count
  * @param  LowCount SCL low count
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ConfigFastModeTiming(I2C_TypeDef *I2Cx, uint32_t HighCount, uint32_t LowCount)
{
  WRITE_REG(I2Cx->FSSCLHCNT, HighCount);
  WRITE_REG(I2Cx->FSSCLLCNT, LowCount);
}

/**
  * @brief  Set the spike suppression limit, in PCLK1 cycles.
  * @note   This register has to be set before any bus
  *         transaction, and it is only writable while the peripheral is
  *         disabled. It also raises the minimum SCL counts by the same amount.
  *         Reset value 1.
  * @rmtoll FSSPKLEN     I2C_FS_SPKLEN LL_I2C_SetSpikeLength
  * @param  I2Cx I2C instance
  * @param  SpikeLength Value between 1 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetSpikeLength(I2C_TypeDef *I2Cx, uint32_t SpikeLength)
{
  MODIFY_REG(I2Cx->FSSPKLEN, I2C_FSSPKLEN_I2C_FS_SPKLEN, SpikeLength);
}

/**
  * @brief  Get the spike suppression limit.
  * @rmtoll FSSPKLEN     I2C_FS_SPKLEN LL_I2C_GetSpikeLength
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetSpikeLength(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->FSSPKLEN, I2C_FSSPKLEN_I2C_FS_SPKLEN));
}

/**
  * @brief  Set the SDA hold time used while transmitting, in PCLK1 cycles.
  * @note   As a master the hold is at least one cycle, so
  *         0 and 1 behave the same; as a slave the floor is FSSPKLEN + 7
  *         cycles and any smaller value is raised to it by the hardware.
  * @note   Only writable while the peripheral is disabled.
  * @rmtoll SDAHOLD      TX_HOLD       LL_I2C_SetSDATxHoldTime
  * @param  I2Cx I2C instance
  * @param  HoldTime Value between 0 and 0xFFFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetSDATxHoldTime(I2C_TypeDef *I2Cx, uint32_t HoldTime)
{
  MODIFY_REG(I2Cx->SDAHOLD, I2C_SDAHOLD_TX_HOLD, HoldTime << I2C_SDAHOLD_TX_HOLD_Pos);
}

/**
  * @brief  Get the transmit SDA hold time.
  * @rmtoll SDAHOLD      TX_HOLD       LL_I2C_GetSDATxHoldTime
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFFFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetSDATxHoldTime(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->SDAHOLD, I2C_SDAHOLD_TX_HOLD) >> I2C_SDAHOLD_TX_HOLD_Pos);
}

/**
  * @brief  Set the SDA hold time used while receiving, in PCLK1 cycles.
  * @note   The manual caps it at SS_SCL_HCNT - FSSPKLEN - 3 in every
  *         speed mode. It only extends the SDA transition while the receiving
  *         side still sees SCL high.
  * @rmtoll SDAHOLD      RX_HOLD       LL_I2C_SetSDARxHoldTime
  * @param  I2Cx I2C instance
  * @param  HoldTime Value between 0 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetSDARxHoldTime(I2C_TypeDef *I2Cx, uint32_t HoldTime)
{
  MODIFY_REG(I2Cx->SDAHOLD, I2C_SDAHOLD_RX_HOLD, HoldTime << I2C_SDAHOLD_RX_HOLD_Pos);
}

/**
  * @brief  Get the receive SDA hold time.
  * @rmtoll SDAHOLD      RX_HOLD       LL_I2C_GetSDARxHoldTime
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetSDARxHoldTime(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->SDAHOLD, I2C_SDAHOLD_RX_HOLD) >> I2C_SDAHOLD_RX_HOLD_Pos);
}

/**
  * @brief  Write both SDA hold times in one access.
  * @note   The register has to be rewritten whenever the speed mode changes if
  *         the two modes want different hold times.
  * @rmtoll SDAHOLD      TX_HOLD       LL_I2C_ConfigSDAHoldTime\n
  *         SDAHOLD      RX_HOLD       LL_I2C_ConfigSDAHoldTime
  * @param  I2Cx I2C instance
  * @param  TxHoldTime Value between 0 and 0xFFFF
  * @param  RxHoldTime Value between 0 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ConfigSDAHoldTime(I2C_TypeDef *I2Cx, uint32_t TxHoldTime, uint32_t RxHoldTime)
{
  WRITE_REG(I2Cx->SDAHOLD,
            (TxHoldTime << I2C_SDAHOLD_TX_HOLD_Pos) | (RxHoldTime << I2C_SDAHOLD_RX_HOLD_Pos));
}

/**
  * @brief  Set the SDA setup time.
  * @note   The register counts one cycle more than it delays: I2C_SDASETUP
  *         asks for 11 to obtain 1000 ns at 10 MHz, so the setup time is
  *         (value - 1) PCLK1 cycles. The minimum legal value is 2 and the
  *         reset value is 0x64.
  * @rmtoll SDASETUP     SDA_SETUP     LL_I2C_SetSDASetupTime
  * @param  I2Cx I2C instance
  * @param  SetupTime Value between @ref LL_I2C_SDA_SETUP_MIN and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetSDASetupTime(I2C_TypeDef *I2Cx, uint32_t SetupTime)
{
  MODIFY_REG(I2Cx->SDASETUP, I2C_SDASETUP_SDA_SETUP, SetupTime);
}

/**
  * @brief  Get the SDA setup time register value.
  * @rmtoll SDASETUP     SDA_SETUP     LL_I2C_GetSDASetupTime
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetSDASetupTime(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->SDASETUP, I2C_SDASETUP_SDA_SETUP));
}

/**
  * @}
  */

/** @defgroup I2C_LL_EF_FIFO FIFO thresholds and levels
  * @{
  */

/**
  * @brief  Set the RX FIFO threshold that raises RX_FULL.
  * @note   The field is eight bits wide but the FIFO holds four entries, so
  *         only 0..3 mean anything. The threshold counts from one: 0 raises
  *         RX_FULL on the first byte.
  * @rmtoll RXTL         RX_TL         LL_I2C_SetRXFIFOThreshold
  * @param  I2Cx I2C instance
  * @param  Threshold This parameter can be one of @ref I2C_LL_EC_FIFO_THRESHOLD
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetRXFIFOThreshold(I2C_TypeDef *I2Cx, uint32_t Threshold)
{
  MODIFY_REG(I2Cx->RXTL, I2C_RXTL_RX_TL, Threshold);
}

/**
  * @brief  Get the RX FIFO threshold.
  * @rmtoll RXTL         RX_TL         LL_I2C_GetRXFIFOThreshold
  * @param  I2Cx I2C instance
  * @retval One of @ref I2C_LL_EC_FIFO_THRESHOLD
  */
__STATIC_INLINE uint32_t LL_I2C_GetRXFIFOThreshold(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->RXTL, I2C_RXTL_RX_TL));
}

/**
  * @brief  Set the TX FIFO threshold that raises TX_EMPTY.
  * @note   TX_EMPTY is raised when the TX FIFO holds this many entries or
  *         fewer, so 0 means "completely empty". With only four entries, a
  *         threshold above 1 leaves very little time to refill: four bytes at
  *         400 kHz are gone in about 90 us.
  * @rmtoll TXTL         TX_TL         LL_I2C_SetTXFIFOThreshold
  * @param  I2Cx I2C instance
  * @param  Threshold This parameter can be one of @ref I2C_LL_EC_FIFO_THRESHOLD
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetTXFIFOThreshold(I2C_TypeDef *I2Cx, uint32_t Threshold)
{
  MODIFY_REG(I2Cx->TXTL, I2C_TXTL_TX_TL, Threshold);
}

/**
  * @brief  Get the TX FIFO threshold.
  * @rmtoll TXTL         TX_TL         LL_I2C_GetTXFIFOThreshold
  * @param  I2Cx I2C instance
  * @retval One of @ref I2C_LL_EC_FIFO_THRESHOLD
  */
__STATIC_INLINE uint32_t LL_I2C_GetTXFIFOThreshold(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->TXTL, I2C_TXTL_TX_TL));
}

/**
  * @brief  Number of commands still waiting in the TX FIFO.
  * @note   The counter is three bits wide but the FIFO holds four entries, so
  *         it never exceeds 4.
  * @rmtoll TXFLR        CNT           LL_I2C_GetTXFIFOLevel
  * @param  I2Cx I2C instance
  * @retval Value between 0 and @ref I2C_FIFO_DEPTH
  */
__STATIC_INLINE uint32_t LL_I2C_GetTXFIFOLevel(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->TXFLR, I2C_TXFLR_CNT));
}

/**
  * @brief  Number of bytes waiting in the RX FIFO.
  * @rmtoll RXFLR        CNT           LL_I2C_GetRXFIFOLevel
  * @param  I2Cx I2C instance
  * @retval Value between 0 and @ref I2C_FIFO_DEPTH
  */
__STATIC_INLINE uint32_t LL_I2C_GetRXFIFOLevel(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->RXFLR, I2C_RXFLR_CNT));
}

/**
  * @}
  */

/** @defgroup I2C_LL_EF_Data Command and data register
  * @{
  */

/**
  * @brief  Queue one byte to transmit.
  * @note   The command lands in the TX FIFO. With @p Control set to
  *         @ref LL_I2C_CONTROL_NONE and an empty FIFO afterwards, the master
  *         holds SCL low until the next command arrives; pass
  *         @ref LL_I2C_CONTROL_STOP on the last byte to release the bus
  *         (DATACMD bit 9 and step 5 of the manual's master transmit sequence).
  * @note   Check @ref LL_I2C_IsActiveFlag_TFNF() first; writing a full FIFO
  *         sets TX_OVER and loses the byte.
  * @rmtoll DATACMD      DATA          LL_I2C_TransmitData8\n
  *         DATACMD      CMD           LL_I2C_TransmitData8\n
  *         DATACMD      STOP          LL_I2C_TransmitData8\n
  *         DATACMD      RESTART       LL_I2C_TransmitData8
  * @param  I2Cx I2C instance
  * @param  Data Byte to send
  * @param  Control Any combination of @ref I2C_LL_EC_CONTROL
  * @retval None
  */
__STATIC_INLINE void LL_I2C_TransmitData8(I2C_TypeDef *I2Cx, uint8_t Data, uint32_t Control)
{
  WRITE_REG(I2Cx->DATACMD, (uint32_t)Data | LL_I2C_DIRECTION_WRITE | Control);
}

/**
  * @brief  Queue one read command.
  * @note   A master read is requested, not performed: this write puts a read
  *         command in the TX FIFO and one byte turns up in the RX FIFO later,
  *         to be collected with @ref LL_I2C_ReceiveData8(). N bytes need N
  *         calls. The data field is not used.
  * @rmtoll DATACMD      CMD           LL_I2C_RequestReadData\n
  *         DATACMD      STOP          LL_I2C_RequestReadData\n
  *         DATACMD      RESTART       LL_I2C_RequestReadData
  * @param  I2Cx I2C instance
  * @param  Control Any combination of @ref I2C_LL_EC_CONTROL
  * @retval None
  */
__STATIC_INLINE void LL_I2C_RequestReadData(I2C_TypeDef *I2Cx, uint32_t Control)
{
  WRITE_REG(I2Cx->DATACMD, LL_I2C_DIRECTION_READ | Control);
}

/**
  * @brief  Read one received byte.
  * @note   Reading an empty RX FIFO sets RX_UNDER and returns nothing useful,
  *         so check @ref LL_I2C_IsActiveFlag_RFNE() first. What was last
  *         written to the data field never reads back.
  * @rmtoll DATACMD      DATA          LL_I2C_ReceiveData8
  * @param  I2Cx I2C instance
  * @retval Received byte
  */
__STATIC_INLINE uint8_t LL_I2C_ReceiveData8(I2C_TypeDef *I2Cx)
{
  return (uint8_t)(READ_BIT(I2Cx->DATACMD, I2C_DATACMD_DATA));
}

/**
  * @brief  Write a complete command word.
  * @note   The escape hatch for sequences that build the word themselves, such
  *         as the SMBus and ARP protocols of the manual, where the command
  *         tables give the value of bits 9 and 8 for every command.
  * @rmtoll DATACMD      DATA          LL_I2C_WriteDataCommand\n
  *         DATACMD      CMD           LL_I2C_WriteDataCommand\n
  *         DATACMD      STOP          LL_I2C_WriteDataCommand\n
  *         DATACMD      RESTART       LL_I2C_WriteDataCommand
  * @param  I2Cx I2C instance
  * @param  DataCommand Data in bits 7:0 plus any combination of
  *         @ref I2C_LL_EC_DIRECTION and @ref I2C_LL_EC_CONTROL
  * @retval None
  */
__STATIC_INLINE void LL_I2C_WriteDataCommand(I2C_TypeDef *I2Cx, uint32_t DataCommand)
{
  WRITE_REG(I2Cx->DATACMD, DataCommand);
}

/**
  * @brief  Address of the command / data register, for a DMA channel.
  * @note   The same address serves both directions. A transmit descriptor has
  *         to carry the whole command word when it needs STOP or RESTART on
  *         the last transfer, so a 32-bit transfer width is the useful one
  *         there; a receive descriptor only needs the low byte.
  * @note   Handshake numbers on DMA1: I2C1_TX 6, I2C1_RX 0 / 5 / 7,
  *         I2C2_RX 2 / 3, I2C3_TX 4, I2C3_RX 2. The manual's DMA1 handshake table lists
  *         no I2C2_TX entry.
  * @rmtoll DATACMD      DATA          LL_I2C_DMA_GetRegAddr
  * @param  I2Cx I2C instance
  * @retval Address of DATACMD
  */
__STATIC_INLINE uint32_t LL_I2C_DMA_GetRegAddr(const I2C_TypeDef *I2Cx)
{
  return (uint32_t)(uintptr_t)&(I2Cx->DATACMD);
}

/**
  * @}
  */

/** @defgroup I2C_LL_EF_DMA DMA requests
  * @{
  */

/**
  * @brief  Enable the transmit DMA request.
  * @rmtoll DMACR        TDMAE         LL_I2C_EnableDMAReq_TX
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableDMAReq_TX(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->DMACR, I2C_DMACR_TDMAE);
}

/**
  * @brief  Disable the transmit DMA request.
  * @rmtoll DMACR        TDMAE         LL_I2C_DisableDMAReq_TX
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableDMAReq_TX(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->DMACR, I2C_DMACR_TDMAE);
}

/**
  * @brief  Check whether the transmit DMA request is enabled.
  * @rmtoll DMACR        TDMAE         LL_I2C_IsEnabledDMAReq_TX
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledDMAReq_TX(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->DMACR, I2C_DMACR_TDMAE) == I2C_DMACR_TDMAE) ? 1UL : 0UL);
}

/**
  * @brief  Enable the receive DMA request.
  * @rmtoll DMACR        RDMAE         LL_I2C_EnableDMAReq_RX
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableDMAReq_RX(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->DMACR, I2C_DMACR_RDMAE);
}

/**
  * @brief  Disable the receive DMA request.
  * @rmtoll DMACR        RDMAE         LL_I2C_DisableDMAReq_RX
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableDMAReq_RX(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->DMACR, I2C_DMACR_RDMAE);
}

/**
  * @brief  Check whether the receive DMA request is enabled.
  * @rmtoll DMACR        RDMAE         LL_I2C_IsEnabledDMAReq_RX
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledDMAReq_RX(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->DMACR, I2C_DMACR_RDMAE) == I2C_DMACR_RDMAE) ? 1UL : 0UL);
}

/**
  * @brief  Set the TX FIFO level at or below which a transmit DMA request is raised.
  * @note   The request has to be served before the byte in
  *         flight finishes, which at 1 Mbit/s is about 9 us.
  * @rmtoll DMATDLR      DMATDL        LL_I2C_SetDMATransmitDataLevel
  * @param  I2Cx I2C instance
  * @param  Level This parameter can be one of @ref I2C_LL_EC_DMA_LEVEL
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetDMATransmitDataLevel(I2C_TypeDef *I2Cx, uint32_t Level)
{
  MODIFY_REG(I2Cx->DMATDLR, I2C_DMATDLR_DMATDL, Level);
}

/**
  * @brief  Get the transmit DMA watermark.
  * @rmtoll DMATDLR      DMATDL        LL_I2C_GetDMATransmitDataLevel
  * @param  I2Cx I2C instance
  * @retval One of @ref I2C_LL_EC_DMA_LEVEL
  */
__STATIC_INLINE uint32_t LL_I2C_GetDMATransmitDataLevel(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->DMATDLR, I2C_DMATDLR_DMATDL));
}

/**
  * @brief  Set the RX FIFO level at or above which a receive DMA request is raised.
  * @note   I2C_DMARDLR words the comparison as "DMARDL + 1 or more", so
  *         level 0 requests on the first byte.
  * @rmtoll DMARDLR      DMARDL        LL_I2C_SetDMAReceiveDataLevel
  * @param  I2Cx I2C instance
  * @param  Level This parameter can be one of @ref I2C_LL_EC_DMA_LEVEL
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetDMAReceiveDataLevel(I2C_TypeDef *I2Cx, uint32_t Level)
{
  MODIFY_REG(I2Cx->DMARDLR, I2C_DMARDLR_DMARDL, Level);
}

/**
  * @brief  Get the receive DMA watermark.
  * @rmtoll DMARDLR      DMARDL        LL_I2C_GetDMAReceiveDataLevel
  * @param  I2Cx I2C instance
  * @retval One of @ref I2C_LL_EC_DMA_LEVEL
  */
__STATIC_INLINE uint32_t LL_I2C_GetDMAReceiveDataLevel(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->DMARDLR, I2C_DMARDLR_DMARDL));
}

/**
  * @}
  */

/** @defgroup I2C_LL_EF_FLAG_Status Bus and FIFO status
  * @{
  */
/**
  * @brief  Check whether the master or the slave state machine is busy; it is the or of the two activity bits.
  * @note   SR bit 0 is a live status bit, not the latched ACTIVITY interrupt
  *         flag of RAWISR bit 8; this one follows the bus.
  * @rmtoll SR           ACTIVITY      LL_I2C_IsActiveFlag_BUSY
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_BUSY(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SR, I2C_SR_ACTIVITY) == I2C_SR_ACTIVITY) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the master state machine is not idle.
  * @rmtoll SR           MST_ACTIVITY  LL_I2C_IsActiveFlag_MASTER_ACTIVITY
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_MASTER_ACTIVITY(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SR, I2C_SR_MST_ACTIVITY) == I2C_SR_MST_ACTIVITY) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the slave state machine is not idle.
  * @rmtoll SR           SLV_ACTIVITY  LL_I2C_IsActiveFlag_SLAVE_ACTIVITY
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_SLAVE_ACTIVITY(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SR, I2C_SR_SLV_ACTIVITY) == I2C_SR_SLV_ACTIVITY) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the TX FIFO has room for another command.
  * @note   The description of SR bit 1 in the manual reads "0: not
  *         full / 1: full", which contradicts the name of the bit and the
  *         reset value 0x00000006 that the same section gives for an empty
  *         FIFO. 1 means there is room, which is what the vendor HAL assumes
  *         too.
  * @rmtoll SR           TFNF          LL_I2C_IsActiveFlag_TFNF
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_TFNF(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SR, I2C_SR_TFNF) == I2C_SR_TFNF) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the TX FIFO is empty.
  * @rmtoll SR           TFE           LL_I2C_IsActiveFlag_TFE
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_TFE(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SR, I2C_SR_TFE) == I2C_SR_TFE) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the RX FIFO holds at least one byte.
  * @rmtoll SR           RFNE          LL_I2C_IsActiveFlag_RFNE
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_RFNE(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SR, I2C_SR_RFNE) == I2C_SR_RFNE) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the RX FIFO is full.
  * @rmtoll SR           RFF           LL_I2C_IsActiveFlag_RFF
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_RFF(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SR, I2C_SR_RFF) == I2C_SR_RFF) ? 1UL : 0UL);
}

/**
  * @brief  Check whether SDA is still low after the recovery attempt.
  * @rmtoll SR           SDA_STUCK_NOT_RECOVERED LL_I2C_IsActiveFlag_SDA_STUCK_NOT_RECOVERED
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_SDA_STUCK_NOT_RECOVERED(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SR, I2C_SR_SDA_STUCK_NOT_RECOVERED) == I2C_SR_SDA_STUCK_NOT_RECOVERED) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the R/W bit of the SMBus quick command that was received.
  * @rmtoll SR           SMBUS_QUICK_CMD LL_I2C_IsActiveFlag_SMBUS_QUICK_CMD
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_SMBUS_QUICK_CMD(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SR, I2C_SR_SMBUS_QUICK_CMD) == I2C_SR_SMBUS_QUICK_CMD) ? 1UL : 0UL);
}

/**
  * @brief  Check whether SAR holds a valid SMBus slave address.
  * @rmtoll SR           SMBUS_SLAVE_ADDR_VALID LL_I2C_IsActiveFlag_SMBUS_SLAVE_ADDR_VALID
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_SMBUS_SLAVE_ADDR_VALID(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SR, I2C_SR_SMBUS_SLAVE_ADDR_VALID) == I2C_SR_SMBUS_SLAVE_ADDR_VALID) ? 1UL : 0UL);
}

/**
  * @brief  Check whether SAR was resolved by an ARP master.
  * @rmtoll SR           SMBUS_SLAVE_ADDR_RESOLVED LL_I2C_IsActiveFlag_SMBUS_SLAVE_ADDR_RESOLVED
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_SMBUS_SLAVE_ADDR_RESOLVED(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->SR, I2C_SR_SMBUS_SLAVE_ADDR_RESOLVED) == I2C_SR_SMBUS_SLAVE_ADDR_RESOLVED) ? 1UL : 0UL);
}

/**
  * @brief  Read the whole status register.
  * @rmtoll SR           SR            LL_I2C_ReadStatus
  * @param  I2Cx I2C instance
  * @retval Any combination of @ref I2C_LL_EC_STATUS
  */
__STATIC_INLINE uint32_t LL_I2C_ReadStatus(const I2C_TypeDef *I2Cx)
{
  return (READ_REG(I2Cx->SR));
}

/**
  * @}
  */

/** @defgroup I2C_LL_EF_IT_Management Interrupt management
  * @note   INTMASK is inverted: setting a bit unmasks the source.
  * @{
  */
/**
  * @brief  Enable the RX_UNDER interrupt (DATACMD was read while the RX FIFO was empty).
  * @rmtoll INTMASK      RX_UNDER      LL_I2C_EnableIT_RX_UNDER
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_RX_UNDER(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_UNDER);
}

/**
  * @brief  Disable the RX_UNDER interrupt.
  * @rmtoll INTMASK      RX_UNDER      LL_I2C_DisableIT_RX_UNDER
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_RX_UNDER(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_UNDER);
}

/**
  * @brief  Check whether the RX_UNDER interrupt is enabled.
  * @rmtoll INTMASK      RX_UNDER      LL_I2C_IsEnabledIT_RX_UNDER
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_RX_UNDER(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_UNDER) == I2C_INTMASK_RX_UNDER) ? 1UL : 0UL);
}

/**
  * @brief  Enable the RX_OVER interrupt (a byte arrived while the RX FIFO was full and was lost).
  * @rmtoll INTMASK      RX_OVER       LL_I2C_EnableIT_RX_OVER
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_RX_OVER(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_OVER);
}

/**
  * @brief  Disable the RX_OVER interrupt.
  * @rmtoll INTMASK      RX_OVER       LL_I2C_DisableIT_RX_OVER
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_RX_OVER(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_OVER);
}

/**
  * @brief  Check whether the RX_OVER interrupt is enabled.
  * @rmtoll INTMASK      RX_OVER       LL_I2C_IsEnabledIT_RX_OVER
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_RX_OVER(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_OVER) == I2C_INTMASK_RX_OVER) ? 1UL : 0UL);
}

/**
  * @brief  Enable the RX_FULL interrupt (the RX FIFO reached the RX_TL threshold).
  * @rmtoll INTMASK      RX_FULL       LL_I2C_EnableIT_RX_FULL
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_RX_FULL(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_FULL);
}

/**
  * @brief  Disable the RX_FULL interrupt.
  * @rmtoll INTMASK      RX_FULL       LL_I2C_DisableIT_RX_FULL
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_RX_FULL(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_FULL);
}

/**
  * @brief  Check whether the RX_FULL interrupt is enabled.
  * @rmtoll INTMASK      RX_FULL       LL_I2C_IsEnabledIT_RX_FULL
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_RX_FULL(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_FULL) == I2C_INTMASK_RX_FULL) ? 1UL : 0UL);
}

/**
  * @brief  Enable the TX_OVER interrupt (DATACMD was written while the TX FIFO was full).
  * @rmtoll INTMASK      TX_OVER       LL_I2C_EnableIT_TX_OVER
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_TX_OVER(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_TX_OVER);
}

/**
  * @brief  Disable the TX_OVER interrupt.
  * @rmtoll INTMASK      TX_OVER       LL_I2C_DisableIT_TX_OVER
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_TX_OVER(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_TX_OVER);
}

/**
  * @brief  Check whether the TX_OVER interrupt is enabled.
  * @rmtoll INTMASK      TX_OVER       LL_I2C_IsEnabledIT_TX_OVER
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_TX_OVER(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_TX_OVER) == I2C_INTMASK_TX_OVER) ? 1UL : 0UL);
}

/**
  * @brief  Enable the TX_EMPTY interrupt (the TX FIFO fell to the TX_TL threshold).
  * @note   What TX_EMPTY means depends on CR.TX_EMPTY_CTRL, see
  *         @ref LL_I2C_EnableTXEmptyOnShiftEmpty().
  * @rmtoll INTMASK      TX_EMPTY      LL_I2C_EnableIT_TX_EMPTY
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_TX_EMPTY(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_TX_EMPTY);
}

/**
  * @brief  Disable the TX_EMPTY interrupt.
  * @rmtoll INTMASK      TX_EMPTY      LL_I2C_DisableIT_TX_EMPTY
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_TX_EMPTY(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_TX_EMPTY);
}

/**
  * @brief  Check whether the TX_EMPTY interrupt is enabled.
  * @rmtoll INTMASK      TX_EMPTY      LL_I2C_IsEnabledIT_TX_EMPTY
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_TX_EMPTY(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_TX_EMPTY) == I2C_INTMASK_TX_EMPTY) ? 1UL : 0UL);
}

/**
  * @brief  Enable the RD_REQ interrupt (a master is reading from this slave and SCL is held low).
  * @rmtoll INTMASK      RD_REQ        LL_I2C_EnableIT_RD_REQ
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_RD_REQ(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_RD_REQ);
}

/**
  * @brief  Disable the RD_REQ interrupt.
  * @rmtoll INTMASK      RD_REQ        LL_I2C_DisableIT_RD_REQ
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_RD_REQ(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_RD_REQ);
}

/**
  * @brief  Check whether the RD_REQ interrupt is enabled.
  * @rmtoll INTMASK      RD_REQ        LL_I2C_IsEnabledIT_RD_REQ
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_RD_REQ(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_RD_REQ) == I2C_INTMASK_RD_REQ) ? 1UL : 0UL);
}

/**
  * @brief  Enable the TX_ABRT interrupt (the transfer was aborted).
  * @rmtoll INTMASK      TX_ABRT       LL_I2C_EnableIT_TX_ABRT
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_TX_ABRT(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_TX_ABRT);
}

/**
  * @brief  Disable the TX_ABRT interrupt.
  * @rmtoll INTMASK      TX_ABRT       LL_I2C_DisableIT_TX_ABRT
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_TX_ABRT(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_TX_ABRT);
}

/**
  * @brief  Check whether the TX_ABRT interrupt is enabled.
  * @rmtoll INTMASK      TX_ABRT       LL_I2C_IsEnabledIT_TX_ABRT
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_TX_ABRT(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_TX_ABRT) == I2C_INTMASK_TX_ABRT) ? 1UL : 0UL);
}

/**
  * @brief  Enable the RX_DONE interrupt (the master did not acknowledge the last byte this slave sent).
  * @rmtoll INTMASK      RX_DONE       LL_I2C_EnableIT_RX_DONE
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_RX_DONE(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_DONE);
}

/**
  * @brief  Disable the RX_DONE interrupt.
  * @rmtoll INTMASK      RX_DONE       LL_I2C_DisableIT_RX_DONE
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_RX_DONE(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_DONE);
}

/**
  * @brief  Check whether the RX_DONE interrupt is enabled.
  * @rmtoll INTMASK      RX_DONE       LL_I2C_IsEnabledIT_RX_DONE
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_RX_DONE(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_RX_DONE) == I2C_INTMASK_RX_DONE) ? 1UL : 0UL);
}

/**
  * @brief  Enable the ACTIVITY interrupt (the bus became active).
  * @note   Masked out of reset, unlike most of the other sources
  *         (INTMASK resets to 0x000008FF).
  * @rmtoll INTMASK      ACTIVITY      LL_I2C_EnableIT_ACTIVITY
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_ACTIVITY(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_ACTIVITY);
}

/**
  * @brief  Disable the ACTIVITY interrupt.
  * @rmtoll INTMASK      ACTIVITY      LL_I2C_DisableIT_ACTIVITY
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_ACTIVITY(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_ACTIVITY);
}

/**
  * @brief  Check whether the ACTIVITY interrupt is enabled.
  * @rmtoll INTMASK      ACTIVITY      LL_I2C_IsEnabledIT_ACTIVITY
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_ACTIVITY(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_ACTIVITY) == I2C_INTMASK_ACTIVITY) ? 1UL : 0UL);
}

/**
  * @brief  Enable the STOP_DET interrupt (a STOP condition was seen).
  * @note   Masked out of reset, unlike most of the other sources
  *         (INTMASK resets to 0x000008FF).
  * @rmtoll INTMASK      STOP_DET      LL_I2C_EnableIT_STOP_DET
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_STOP_DET(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_STOP_DET);
}

/**
  * @brief  Disable the STOP_DET interrupt.
  * @rmtoll INTMASK      STOP_DET      LL_I2C_DisableIT_STOP_DET
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_STOP_DET(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_STOP_DET);
}

/**
  * @brief  Check whether the STOP_DET interrupt is enabled.
  * @rmtoll INTMASK      STOP_DET      LL_I2C_IsEnabledIT_STOP_DET
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_STOP_DET(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_STOP_DET) == I2C_INTMASK_STOP_DET) ? 1UL : 0UL);
}

/**
  * @brief  Enable the START_DET interrupt (a START or RESTART condition was seen).
  * @note   Masked out of reset, unlike most of the other sources
  *         (INTMASK resets to 0x000008FF).
  * @rmtoll INTMASK      START_DET     LL_I2C_EnableIT_START_DET
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_START_DET(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_START_DET);
}

/**
  * @brief  Disable the START_DET interrupt.
  * @rmtoll INTMASK      START_DET     LL_I2C_DisableIT_START_DET
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_START_DET(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_START_DET);
}

/**
  * @brief  Check whether the START_DET interrupt is enabled.
  * @rmtoll INTMASK      START_DET     LL_I2C_IsEnabledIT_START_DET
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_START_DET(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_START_DET) == I2C_INTMASK_START_DET) ? 1UL : 0UL);
}

/**
  * @brief  Enable the GEN_CALL interrupt (the general call address was received).
  * @rmtoll INTMASK      GEN_CALL      LL_I2C_EnableIT_GEN_CALL
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT_GEN_CALL(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->INTMASK, I2C_INTMASK_GEN_CALL);
}

/**
  * @brief  Disable the GEN_CALL interrupt.
  * @rmtoll INTMASK      GEN_CALL      LL_I2C_DisableIT_GEN_CALL
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT_GEN_CALL(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->INTMASK, I2C_INTMASK_GEN_CALL);
}

/**
  * @brief  Check whether the GEN_CALL interrupt is enabled.
  * @rmtoll INTMASK      GEN_CALL      LL_I2C_IsEnabledIT_GEN_CALL
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledIT_GEN_CALL(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->INTMASK, I2C_INTMASK_GEN_CALL) == I2C_INTMASK_GEN_CALL) ? 1UL : 0UL);
}

/**
  * @brief  Unmask several interrupt sources at once.
  * @rmtoll INTMASK      INTMASK       LL_I2C_EnableIT
  * @param  I2Cx I2C instance
  * @param  Sources Any combination of @ref I2C_LL_EC_IT
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableIT(I2C_TypeDef *I2Cx, uint32_t Sources)
{
  SET_BIT(I2Cx->INTMASK, Sources);
}

/**
  * @brief  Mask several interrupt sources at once.
  * @rmtoll INTMASK      INTMASK       LL_I2C_DisableIT
  * @param  I2Cx I2C instance
  * @param  Sources Any combination of @ref I2C_LL_EC_IT
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableIT(I2C_TypeDef *I2Cx, uint32_t Sources)
{
  CLEAR_BIT(I2Cx->INTMASK, Sources);
}

/**
  * @brief  Read the interrupt mask register.
  * @rmtoll INTMASK      INTMASK       LL_I2C_ReadITMask
  * @param  I2Cx I2C instance
  * @retval Any combination of @ref I2C_LL_EC_IT, where a bit set means unmasked
  */
__STATIC_INLINE uint32_t LL_I2C_ReadITMask(const I2C_TypeDef *I2Cx)
{
  return (READ_REG(I2Cx->INTMASK));
}

/**
  * @}
  */

/** @defgroup I2C_LL_EF_FLAG_Management Interrupt flag management
  * @{
  */
/**
  * @brief  Check the masked RX_UNDER status (DATACMD was read while the RX FIFO was empty).
  * @rmtoll ISR          RX_UNDER      LL_I2C_IsActiveFlag_RX_UNDER
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_RX_UNDER(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_RX_UNDER) == I2C_ISR_RX_UNDER) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw RX_UNDER status, whether or not the source is masked.
  * @rmtoll RAWISR       RX_UNDER      LL_I2C_IsActiveRawFlag_RX_UNDER
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_RX_UNDER(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_RX_UNDER) == I2C_RAWISR_RX_UNDER) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked RX_OVER status (a byte arrived while the RX FIFO was full and was lost).
  * @rmtoll ISR          RX_OVER       LL_I2C_IsActiveFlag_RX_OVER
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_RX_OVER(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_RX_OVER) == I2C_ISR_RX_OVER) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw RX_OVER status, whether or not the source is masked.
  * @rmtoll RAWISR       RX_OVER       LL_I2C_IsActiveRawFlag_RX_OVER
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_RX_OVER(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_RX_OVER) == I2C_RAWISR_RX_OVER) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked RX_FULL status (the RX FIFO reached the RX_TL threshold).
  * @rmtoll ISR          RX_FULL       LL_I2C_IsActiveFlag_RX_FULL
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_RX_FULL(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_RX_FULL) == I2C_ISR_RX_FULL) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw RX_FULL status, whether or not the source is masked.
  * @rmtoll RAWISR       RX_FULL       LL_I2C_IsActiveRawFlag_RX_FULL
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_RX_FULL(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_RX_FULL) == I2C_RAWISR_RX_FULL) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked TX_OVER status (DATACMD was written while the TX FIFO was full).
  * @rmtoll ISR          TX_OVER       LL_I2C_IsActiveFlag_TX_OVER
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_TX_OVER(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_TX_OVER) == I2C_ISR_TX_OVER) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw TX_OVER status, whether or not the source is masked.
  * @rmtoll RAWISR       TX_OVER       LL_I2C_IsActiveRawFlag_TX_OVER
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_TX_OVER(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_TX_OVER) == I2C_RAWISR_TX_OVER) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked TX_EMPTY status (the TX FIFO fell to the TX_TL threshold).
  * @rmtoll ISR          TX_EMPTY      LL_I2C_IsActiveFlag_TX_EMPTY
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_TX_EMPTY(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_TX_EMPTY) == I2C_ISR_TX_EMPTY) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw TX_EMPTY status, whether or not the source is masked.
  * @rmtoll RAWISR       TX_EMPTY      LL_I2C_IsActiveRawFlag_TX_EMPTY
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_TX_EMPTY(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_TX_EMPTY) == I2C_RAWISR_TX_EMPTY) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked RD_REQ status (a master is reading from this slave and SCL is held low).
  * @rmtoll ISR          RD_REQ        LL_I2C_IsActiveFlag_RD_REQ
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_RD_REQ(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_RD_REQ) == I2C_ISR_RD_REQ) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw RD_REQ status, whether or not the source is masked.
  * @rmtoll RAWISR       RD_REQ        LL_I2C_IsActiveRawFlag_RD_REQ
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_RD_REQ(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_RD_REQ) == I2C_RAWISR_RD_REQ) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked TX_ABRT status (the transfer was aborted).
  * @rmtoll ISR          TX_ABRT       LL_I2C_IsActiveFlag_TX_ABRT
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_TX_ABRT(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_TX_ABRT) == I2C_ISR_TX_ABRT) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw TX_ABRT status, whether or not the source is masked.
  * @rmtoll RAWISR       TX_ABRT       LL_I2C_IsActiveRawFlag_TX_ABRT
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_TX_ABRT(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_TX_ABRT) == I2C_RAWISR_TX_ABRT) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked RX_DONE status (the master did not acknowledge the last byte this slave sent).
  * @rmtoll ISR          RX_DONE       LL_I2C_IsActiveFlag_RX_DONE
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_RX_DONE(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_RX_DONE) == I2C_ISR_RX_DONE) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw RX_DONE status, whether or not the source is masked.
  * @rmtoll RAWISR       RX_DONE       LL_I2C_IsActiveRawFlag_RX_DONE
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_RX_DONE(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_RX_DONE) == I2C_RAWISR_RX_DONE) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked ACTIVITY status (the bus became active).
  * @rmtoll ISR          ACTIVITY      LL_I2C_IsActiveFlag_ACTIVITY
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_ACTIVITY(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_ACTIVITY) == I2C_ISR_ACTIVITY) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw ACTIVITY status, whether or not the source is masked.
  * @rmtoll RAWISR       ACTIVITY      LL_I2C_IsActiveRawFlag_ACTIVITY
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_ACTIVITY(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_ACTIVITY) == I2C_RAWISR_ACTIVITY) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked STOP_DET status (a STOP condition was seen).
  * @rmtoll ISR          STOP_DET      LL_I2C_IsActiveFlag_STOP_DET
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_STOP_DET(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_STOP_DET) == I2C_ISR_STOP_DET) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw STOP_DET status, whether or not the source is masked.
  * @rmtoll RAWISR       STOP_DET      LL_I2C_IsActiveRawFlag_STOP_DET
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_STOP_DET(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_STOP_DET) == I2C_RAWISR_STOP_DET) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked START_DET status (a START or RESTART condition was seen).
  * @rmtoll ISR          START_DET     LL_I2C_IsActiveFlag_START_DET
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_START_DET(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_START_DET) == I2C_ISR_START_DET) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw START_DET status, whether or not the source is masked.
  * @rmtoll RAWISR       START_DET     LL_I2C_IsActiveRawFlag_START_DET
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_START_DET(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_START_DET) == I2C_RAWISR_START_DET) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked GEN_CALL status (the general call address was received).
  * @rmtoll ISR          GEN_CALL      LL_I2C_IsActiveFlag_GEN_CALL
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveFlag_GEN_CALL(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->ISR, I2C_ISR_GEN_CALL) == I2C_ISR_GEN_CALL) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw GEN_CALL status, whether or not the source is masked.
  * @rmtoll RAWISR       GEN_CALL      LL_I2C_IsActiveRawFlag_GEN_CALL
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveRawFlag_GEN_CALL(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->RAWISR, I2C_RAWISR_GEN_CALL) == I2C_RAWISR_GEN_CALL) ? 1UL : 0UL);
}

/**
  * @brief  Read every masked status bit at once.
  * @rmtoll ISR          ISR           LL_I2C_ReadFlags
  * @param  I2Cx I2C instance
  * @retval Any combination of @ref I2C_LL_EC_GET_FLAG
  */
__STATIC_INLINE uint32_t LL_I2C_ReadFlags(const I2C_TypeDef *I2Cx)
{
  return (READ_REG(I2Cx->ISR));
}

/**
  * @brief  Read every raw status bit at once.
  * @note   The polling sequences of the manual all watch
  *         RAWISR, because the sources they wait on are masked in ISR unless
  *         INTMASK lets them through.
  * @rmtoll RAWISR       RAWISR        LL_I2C_ReadRawFlags
  * @param  I2Cx I2C instance
  * @retval Any combination of @ref I2C_LL_EC_GET_FLAG
  */
__STATIC_INLINE uint32_t LL_I2C_ReadRawFlags(const I2C_TypeDef *I2Cx)
{
  return (READ_REG(I2Cx->RAWISR));
}

/**
  * @brief  Clear the RX_UNDER flag.
  * @note   Cleared by *reading* CLRRXUNDER; the value read means nothing.
  *         Writing the flag has no effect.
  * @rmtoll CLRRXUNDER   CLR_RX_UNDER  LL_I2C_ClearFlag_RX_UNDER
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearFlag_RX_UNDER(I2C_TypeDef *I2Cx)
{
  __IO uint32_t tmpreg;

  tmpreg = READ_REG(I2Cx->CLRRXUNDER);
  (void)tmpreg;
}

/**
  * @brief  Clear the RX_OVER flag.
  * @note   Cleared by *reading* CLRRXOVER; the value read means nothing.
  *         Writing the flag has no effect.
  * @rmtoll CLRRXOVER    CLR_RX_OVER   LL_I2C_ClearFlag_RX_OVER
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearFlag_RX_OVER(I2C_TypeDef *I2Cx)
{
  __IO uint32_t tmpreg;

  tmpreg = READ_REG(I2Cx->CLRRXOVER);
  (void)tmpreg;
}

/**
  * @brief  Clear the TX_OVER flag.
  * @note   Cleared by *reading* CLRTXOVER; the value read means nothing.
  *         Writing the flag has no effect.
  * @rmtoll CLRTXOVER    CLR_TX_OVER   LL_I2C_ClearFlag_TX_OVER
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearFlag_TX_OVER(I2C_TypeDef *I2Cx)
{
  __IO uint32_t tmpreg;

  tmpreg = READ_REG(I2Cx->CLRTXOVER);
  (void)tmpreg;
}

/**
  * @brief  Clear the RD_REQ flag.
  * @note   Cleared by *reading* CLRRDREQ; the value read means nothing.
  *         Writing the flag has no effect.
  * @rmtoll CLRRDREQ     CLR_RD_REQ    LL_I2C_ClearFlag_RD_REQ
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearFlag_RD_REQ(I2C_TypeDef *I2Cx)
{
  __IO uint32_t tmpreg;

  tmpreg = READ_REG(I2Cx->CLRRDREQ);
  (void)tmpreg;
}

/**
  * @brief  Clear the TX_ABRT flag.
  * @note   Cleared by *reading* CLRTXABRT; the value read means nothing.
  *         Writing the flag has no effect.
  * @note   This read does more than clear the flag: TX_ABRT holds the TX
  *         FIFO in a flush state and only this read releases it, so a driver
  *         that skips it will never transmit again.
  * @rmtoll CLRTXABRT    CLR_TX_ABRT   LL_I2C_ClearFlag_TX_ABRT
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearFlag_TX_ABRT(I2C_TypeDef *I2Cx)
{
  __IO uint32_t tmpreg;

  tmpreg = READ_REG(I2Cx->CLRTXABRT);
  (void)tmpreg;
}

/**
  * @brief  Clear the RX_DONE flag.
  * @note   Cleared by *reading* CLRRXDONE; the value read means nothing.
  *         Writing the flag has no effect.
  * @rmtoll CLRRXDONE    CLR_RX_DONE   LL_I2C_ClearFlag_RX_DONE
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearFlag_RX_DONE(I2C_TypeDef *I2Cx)
{
  __IO uint32_t tmpreg;

  tmpreg = READ_REG(I2Cx->CLRRXDONE);
  (void)tmpreg;
}

/**
  * @brief  Clear the ACTIVITY flag.
  * @note   Cleared by *reading* CLRACTIVITY; the value read means nothing.
  *         Writing the flag has no effect.
  * @note   The flag only goes away if the bus is really idle; while there is
  *         still activity it stays set and this read has no effect.
  * @rmtoll CLRACTIVITY  CLR_ACTIVITY  LL_I2C_ClearFlag_ACTIVITY
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearFlag_ACTIVITY(I2C_TypeDef *I2Cx)
{
  __IO uint32_t tmpreg;

  tmpreg = READ_REG(I2Cx->CLRACTIVITY);
  (void)tmpreg;
}

/**
  * @brief  Clear the STOP_DET flag.
  * @note   Cleared by *reading* CLRSTOPDET; the value read means nothing.
  *         Writing the flag has no effect.
  * @rmtoll CLRSTOPDET   CLR_STOP_DET  LL_I2C_ClearFlag_STOP_DET
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearFlag_STOP_DET(I2C_TypeDef *I2Cx)
{
  __IO uint32_t tmpreg;

  tmpreg = READ_REG(I2Cx->CLRSTOPDET);
  (void)tmpreg;
}

/**
  * @brief  Clear the START_DET flag.
  * @note   Cleared by *reading* CLRSTARTDET; the value read means nothing.
  *         Writing the flag has no effect.
  * @rmtoll CLRSTARTDET  CLR_START_DET LL_I2C_ClearFlag_START_DET
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearFlag_START_DET(I2C_TypeDef *I2Cx)
{
  __IO uint32_t tmpreg;

  tmpreg = READ_REG(I2Cx->CLRSTARTDET);
  (void)tmpreg;
}

/**
  * @brief  Clear the GEN_CALL flag.
  * @note   Cleared by *reading* CLRGENCALL; the value read means nothing.
  *         Writing the flag has no effect.
  * @note   Disabling the peripheral clears this flag as well
  *         (RAWISR bit 11).
  * @rmtoll CLRGENCALL   CLR_GEN_CALL  LL_I2C_ClearFlag_GEN_CALL
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearFlag_GEN_CALL(I2C_TypeDef *I2Cx)
{
  __IO uint32_t tmpreg;

  tmpreg = READ_REG(I2Cx->CLRGENCALL);
  (void)tmpreg;
}

/**
  * @brief  Clear every software-clearable flag in one read.
  * @note   Cleared by reading CLR. TX_EMPTY and RX_FULL are not touched: they
  *         are hardware-driven and clear themselves when the FIFO moves.
  * @note   This clears the TX_ABRT bit but does NOT release the TX FIFO from
  *         the flush state an abort leaves it in: commands written afterwards
  *         are dropped (seen on the board, 2026-10-05). After an abort call
  *         @ref LL_I2C_ClearFlag_TX_ABRT() first.
  * @rmtoll CLR          CLR_INTR      LL_I2C_ClearFlag_ALL
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearFlag_ALL(I2C_TypeDef *I2Cx)
{
  __IO uint32_t tmpreg;

  tmpreg = READ_REG(I2Cx->CLR);
  (void)tmpreg;
}

/**
  * @}
  */

/** @defgroup I2C_LL_EF_Abort Transfer abort source
  * @{
  */

/**
  * @brief  Read why the last transfer was aborted.
  * @note   The register lives at offset 0x80, the word the manual skips
  *         between SDAHOLD and SLVDATANACKONLY. It is cleared together with
  *         TX_ABRT by @ref LL_I2C_ClearFlag_TX_ABRT(), so read it first.
  * @warning The register is NOT documented for this silicon. Its offset and
  *          the bit assignment of @ref I2C_LL_EC_ABORT_SOURCE come from the
  *          controller family the I2C was identified as; the manual names only
  *          one of the bits, SLV_ARB_LOST, and only in prose. Seen on the
  *          board (2026-10-05): the offset, and bit 0 (ADDR_NOACK_7B) for an
  *          address nobody acknowledged.
  *          Confirm the decoding on hardware
  *          before a design depends on telling one source from another; the
  *          fact that a transfer aborted is reliable, the reason is not.
  * @rmtoll TXABRTSOURCE TX_ABRT_SOURCE LL_I2C_GetAbortSource
  * @param  I2Cx I2C instance
  * @retval Any combination of @ref I2C_LL_EC_ABORT_SOURCE
  */
__STATIC_INLINE uint32_t LL_I2C_GetAbortSource(const I2C_TypeDef *I2Cx)
{
  return (__LL_I2C_ABRT_SOURCE(I2Cx) & 0x0003FFFFU);
}

/**
  * @brief  Number of commands the abort threw out of the TX FIFO.
  * @warning Same reservation as @ref LL_I2C_GetAbortSource(): the count sits
  *          in the upper bits of an undocumented register and is NOT confirmed
  *          on this silicon.
  * @rmtoll TXABRTSOURCE TX_FLUSH_CNT  LL_I2C_GetAbortFlushCount
  * @param  I2Cx I2C instance
  * @retval Number of flushed commands
  */
__STATIC_INLINE uint32_t LL_I2C_GetAbortFlushCount(const I2C_TypeDef *I2Cx)
{
  return (__LL_I2C_ABRT_SOURCE(I2Cx) >> 23U);
}

/**
  * @}
  */

/** @defgroup I2C_LL_EF_SMBUS SMBus and ARP
  * @note   The SMBus status set uses a different clear convention from the
  *         ordinary one: CLRSMBUSISR is write-1-to-clear, not read-to-clear.
  * @{
  */

/**
  * @brief  Answer only SMBus quick commands as a slave.
  * @note   With this bit set the slave refuses every other
  *         bus protocol and raises the quick command status on each one it
  *         receives.
  * @rmtoll CR           SMBUS_SLAVE_QUICK_CMD_EN  LL_I2C_EnableSMBusQuickCommandOnly
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableSMBusQuickCommandOnly(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->CR, I2C_CR_SMBUS_SLAVE_QUICK_CMD_EN);
}

/**
  * @brief  Answer every SMBus protocol as a slave.
  * @rmtoll CR           SMBUS_SLAVE_QUICK_CMD_EN  LL_I2C_DisableSMBusQuickCommandOnly
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableSMBusQuickCommandOnly(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->CR, I2C_CR_SMBUS_SLAVE_QUICK_CMD_EN);
}

/**
  * @brief  Check whether the slave only answers quick commands.
  * @rmtoll CR           SMBUS_SLAVE_QUICK_CMD_EN  LL_I2C_IsEnabledSMBusQuickCommandOnly
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledSMBusQuickCommandOnly(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->CR, I2C_CR_SMBUS_SLAVE_QUICK_CMD_EN) == I2C_CR_SMBUS_SLAVE_QUICK_CMD_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the address resolution protocol logic.
  * @note   With ARP enabled the slave decodes the ARP
  *         commands itself and reports the outcome in
  *         @ref LL_I2C_IsActiveFlag_SMBUS_SLAVE_ADDR_VALID() and
  *         @ref LL_I2C_IsActiveFlag_SMBUS_SLAVE_ADDR_RESOLVED().
  * @rmtoll CR           SMBUS_ARP_EN  LL_I2C_EnableSMBusARP
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableSMBusARP(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->CR, I2C_CR_SMBUS_ARP_EN);
}

/**
  * @brief  Disable the address resolution protocol logic.
  * @rmtoll CR           SMBUS_ARP_EN  LL_I2C_DisableSMBusARP
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableSMBusARP(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->CR, I2C_CR_SMBUS_ARP_EN);
}

/**
  * @brief  Check whether the address resolution protocol logic is enabled.
  * @rmtoll CR           SMBUS_ARP_EN  LL_I2C_IsEnabledSMBusARP
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledSMBusARP(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->CR, I2C_CR_SMBUS_ARP_EN) == I2C_CR_SMBUS_ARP_EN) ? 1UL : 0UL);
}

/**
  * @brief  Declare the slave address persistent.
  * @note   A persistent slave keeps its
  *         address valid across a Reset Device command, a non-persistent one
  *         clears the address valid flag.
  * @rmtoll CR           SMBUS_PERSISTANT_SLV_ADDR_EN  LL_I2C_EnableSMBusPersistentSlaveAddress
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableSMBusPersistentSlaveAddress(I2C_TypeDef *I2Cx)
{
  SET_BIT(I2Cx->CR, I2C_CR_SMBUS_PERSISTANT_SLV_ADDR_EN);
}

/**
  * @brief  Declare the slave address non-persistent.
  * @rmtoll CR           SMBUS_PERSISTANT_SLV_ADDR_EN  LL_I2C_DisableSMBusPersistentSlaveAddress
  * @param  I2Cx I2C instance
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableSMBusPersistentSlaveAddress(I2C_TypeDef *I2Cx)
{
  CLEAR_BIT(I2Cx->CR, I2C_CR_SMBUS_PERSISTANT_SLV_ADDR_EN);
}

/**
  * @brief  Check whether the slave address is declared persistent.
  * @rmtoll CR           SMBUS_PERSISTANT_SLV_ADDR_EN  LL_I2C_IsEnabledSMBusPersistentSlaveAddress
  * @param  I2Cx I2C instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledSMBusPersistentSlaveAddress(const I2C_TypeDef *I2Cx)
{
  return ((READ_BIT(I2Cx->CR, I2C_CR_SMBUS_PERSISTANT_SLV_ADDR_EN) == I2C_CR_SMBUS_PERSISTANT_SLV_ADDR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set how long a slave may stretch a transfer before the master complains.
  * @note   Counted from START to STOP, in PCLK1 cycles. Reset value
  *         0xFFFFFFFF, which is effectively no timeout.
  * @rmtoll SMBUSCLOCKLOWSEXT SMBUS_CLK_LOW_SEXT_TIMEOUT  LL_I2C_SetSMBusSlaveClockExtendTimeout
  * @param  I2Cx I2C instance
  * @param  Timeout Value between 0 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetSMBusSlaveClockExtendTimeout(I2C_TypeDef *I2Cx, uint32_t Timeout)
{
  WRITE_REG(I2Cx->SMBUSCLOCKLOWSEXT, Timeout);
}

/**
  * @brief  Get the slave clock extension timeout.
  * @rmtoll SMBUSCLOCKLOWSEXT SMBUS_CLK_LOW_SEXT_TIMEOUT  LL_I2C_GetSMBusSlaveClockExtendTimeout
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetSMBusSlaveClockExtendTimeout(const I2C_TypeDef *I2Cx)
{
  return (READ_REG(I2Cx->SMBUSCLOCKLOWSEXT));
}

/**
  * @brief  Set how long one master phase may last before it times out.
  * @note   Applies to each START to ACK, ACK to ACK and ACK to STOP phase, in
  *         PCLK1 cycles. Reset value 0xFFFFFFFF.
  * @rmtoll SMBUSCLOCKLOWMEXT SMBUS_CLK_LOW_MEXT_TIMEOUT  LL_I2C_SetSMBusMasterClockExtendTimeout
  * @param  I2Cx I2C instance
  * @param  Timeout Value between 0 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetSMBusMasterClockExtendTimeout(I2C_TypeDef *I2Cx, uint32_t Timeout)
{
  WRITE_REG(I2Cx->SMBUSCLOCKLOWMEXT, Timeout);
}

/**
  * @brief  Get the master clock extension timeout.
  * @rmtoll SMBUSCLOCKLOWMEXT SMBUS_CLK_LOW_MEXT_TIMEOUT  LL_I2C_GetSMBusMasterClockExtendTimeout
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetSMBusMasterClockExtendTimeout(const I2C_TypeDef *I2Cx)
{
  return (READ_REG(I2Cx->SMBUSCLOCKLOWMEXT));
}

/**
  * @brief  Set the bus idle time a newly added master waits for.
  * @note   The manual gives 0x00000000 as the reset value of the
  *         register and 0xFFFF as the reset value of the only field in it.
  *         The two disagree; @ref LL_I2C_DeInit() restores the field value.
  * @rmtoll SMBUSTHIGHMAXIDLECOUNT SMBUS_THIGH_MAX_BUS_IDLE_CNT  LL_I2C_SetSMBusMaxBusIdleCount
  * @param  I2Cx I2C instance
  * @param  Count Value between 0 and 0xFFFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetSMBusMaxBusIdleCount(I2C_TypeDef *I2Cx, uint32_t Count)
{
  MODIFY_REG(I2Cx->SMBUSTHIGHMAXIDLECOUNT, I2C_SMBUSTHIGHMAXIDLECOUNT_SMBUS_THIGH_MAX_BUS_IDLE_CNT, Count);
}

/**
  * @brief  Get the maximum bus idle count.
  * @rmtoll SMBUSTHIGHMAXIDLECOUNT SMBUS_THIGH_MAX_BUS_IDLE_CNT  LL_I2C_GetSMBusMaxBusIdleCount
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFFFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetSMBusMaxBusIdleCount(const I2C_TypeDef *I2Cx)
{
  return (READ_BIT(I2Cx->SMBUSTHIGHMAXIDLECOUNT, I2C_SMBUSTHIGHMAXIDLECOUNT_SMBUS_THIGH_MAX_BUS_IDLE_CNT));
}

/**
  * @brief  Set the low 32 bits of the unique device identifier used by ARP.
  * @note   The upper 96 bits of the UDID are zero and only
  *         these 32 are programmable. Reset value 0xFFFFFFFF.
  * @rmtoll SMBUSUDIDLSB IC_SMBUS_ARP_UDID_LSB  LL_I2C_SetSMBusARPUDID
  * @param  I2Cx I2C instance
  * @param  UDID Value between 0 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_I2C_SetSMBusARPUDID(I2C_TypeDef *I2Cx, uint32_t UDID)
{
  WRITE_REG(I2Cx->SMBUSUDIDLSB, UDID);
}

/**
  * @brief  Get the low 32 bits of the ARP unique device identifier.
  * @rmtoll SMBUSUDIDLSB IC_SMBUS_ARP_UDID_LSB  LL_I2C_GetSMBusARPUDID
  * @param  I2Cx I2C instance
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_I2C_GetSMBusARPUDID(const I2C_TypeDef *I2Cx)
{
  return (READ_REG(I2Cx->SMBUSUDIDLSB));
}

/**
  * @brief  Unmask SMBus interrupt sources.
  * @rmtoll SMBUSINTMASK SMBUSINTMASK  LL_I2C_EnableSMBusIT
  * @param  I2Cx I2C instance
  * @param  Sources Any combination of @ref I2C_LL_EC_SMBUS_IT
  * @retval None
  */
__STATIC_INLINE void LL_I2C_EnableSMBusIT(I2C_TypeDef *I2Cx, uint32_t Sources)
{
  SET_BIT(I2Cx->SMBUSINTMASK, Sources);
}

/**
  * @brief  Mask SMBus interrupt sources.
  * @rmtoll SMBUSINTMASK SMBUSINTMASK  LL_I2C_DisableSMBusIT
  * @param  I2Cx I2C instance
  * @param  Sources Any combination of @ref I2C_LL_EC_SMBUS_IT
  * @retval None
  */
__STATIC_INLINE void LL_I2C_DisableSMBusIT(I2C_TypeDef *I2Cx, uint32_t Sources)
{
  CLEAR_BIT(I2Cx->SMBUSINTMASK, Sources);
}

/**
  * @brief  Check whether every source of @p Sources is unmasked.
  * @rmtoll SMBUSINTMASK SMBUSINTMASK  LL_I2C_IsEnabledSMBusIT
  * @param  I2Cx I2C instance
  * @param  Sources Any combination of @ref I2C_LL_EC_SMBUS_IT
  * @retval State of the sources (1 when all of them are unmasked)
  */
__STATIC_INLINE uint32_t LL_I2C_IsEnabledSMBusIT(const I2C_TypeDef *I2Cx, uint32_t Sources)
{
  return ((READ_BIT(I2Cx->SMBUSINTMASK, Sources) == Sources) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked SMBus status.
  * @rmtoll SMBUSISR     SMBUSISR      LL_I2C_IsActiveSMBusFlag
  * @param  I2Cx I2C instance
  * @param  Flags Any combination of @ref I2C_LL_EC_SMBUS_FLAG
  * @retval State of the flags (1 when all of them are set)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveSMBusFlag(const I2C_TypeDef *I2Cx, uint32_t Flags)
{
  return ((READ_BIT(I2Cx->SMBUSISR, Flags) == Flags) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw SMBus status, whether or not the source is masked.
  * @note   The two clock extension timeout bits are only
  *         meaningful while CR bit 0 is 1, that is in master mode.
  * @rmtoll SMBUSRAWISR  SMBUSRAWISR   LL_I2C_IsActiveSMBusRawFlag
  * @param  I2Cx I2C instance
  * @param  Flags Any combination of @ref I2C_LL_EC_SMBUS_FLAG
  * @retval State of the flags (1 when all of them are set)
  */
__STATIC_INLINE uint32_t LL_I2C_IsActiveSMBusRawFlag(const I2C_TypeDef *I2Cx, uint32_t Flags)
{
  return ((READ_BIT(I2Cx->SMBUSRAWISR, Flags) == Flags) ? 1UL : 0UL);
}

/**
  * @brief  Read every masked SMBus status bit at once.
  * @rmtoll SMBUSISR     SMBUSISR      LL_I2C_ReadSMBusFlags
  * @param  I2Cx I2C instance
  * @retval Any combination of @ref I2C_LL_EC_SMBUS_FLAG
  */
__STATIC_INLINE uint32_t LL_I2C_ReadSMBusFlags(const I2C_TypeDef *I2Cx)
{
  return (READ_REG(I2Cx->SMBUSISR));
}

/**
  * @brief  Read every raw SMBus status bit at once.
  * @rmtoll SMBUSRAWISR  SMBUSRAWISR   LL_I2C_ReadSMBusRawFlags
  * @param  I2Cx I2C instance
  * @retval Any combination of @ref I2C_LL_EC_SMBUS_FLAG
  */
__STATIC_INLINE uint32_t LL_I2C_ReadSMBusRawFlags(const I2C_TypeDef *I2Cx)
{
  return (READ_REG(I2Cx->SMBUSRAWISR));
}

/**
  * @brief  Clear SMBus status flags.
  * @note   CLRSMBUSISR is write-only and write-1-to-clear,
  *         the opposite of the read-to-clear convention
  *         the ordinary status registers use. Never read it.
  * @rmtoll CLRSMBUSISR  CLRSMBUSISR   LL_I2C_ClearSMBusFlag
  * @param  I2Cx I2C instance
  * @param  Flags Any combination of @ref I2C_LL_EC_SMBUS_FLAG
  * @retval None
  */
__STATIC_INLINE void LL_I2C_ClearSMBusFlag(I2C_TypeDef *I2Cx, uint32_t Flags)
{
  WRITE_REG(I2Cx->CLRSMBUSISR, Flags);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup I2C_LL_EF_Init Initialization and de-initialization functions
  * @{
  */
ErrorStatus LL_I2C_Init(I2C_TypeDef *I2Cx, const LL_I2C_InitTypeDef *I2C_InitStruct);
ErrorStatus LL_I2C_DeInit(I2C_TypeDef *I2Cx);
void        LL_I2C_StructInit(LL_I2C_InitTypeDef *I2C_InitStruct);
ErrorStatus LL_I2C_ConfigSpeed(I2C_TypeDef *I2Cx, uint32_t ClockSpeed);
uint32_t    LL_I2C_GetClockFreq(const I2C_TypeDef *I2Cx);
uint32_t    LL_I2C_GetClockSpeed(const I2C_TypeDef *I2Cx);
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

#endif /* defined (I2C1) || defined (I2C2) || defined (I2C3) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_I2C_H */
