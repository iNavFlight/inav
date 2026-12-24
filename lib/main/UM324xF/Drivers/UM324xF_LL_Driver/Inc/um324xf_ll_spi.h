/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_spi.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of SPI LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL SPI driver drives the four synchronous serial interfaces of the
    UM324xF (SPI1 at 0x46001000 on APB1, SPI2 at 0x47000000, SPI3 at
    0x47001000 and SPI4 at 0x47002000 on APB2). On this part the SPI block is
    SPI only: the two I2S interfaces are a peripheral of their own and are
    driven by um324xf_ll_i2s.h, so nothing here configures an audio mode.
      (+) Master or slave, Motorola or Texas Instruments frame timing
      (+) Full duplex, half duplex (one bidirectional data line) and simplex
          transmit or receive, in both master and slave mode
      (+) Character length freely selectable from 2 to 32 bit (1 bit gives
          no SCLK at all, board-tested; see "UM324xF specifics")
      (+) MSB first or LSB first
      (+) 16-bit clock divider, fSCLK = fPCLK / SPBRG with SPBRG in 2..65535
      (+) 8-word deep, 32-bit wide TXFIFO and RXFIFO, each with a three-level
          threshold, plus character stitching to fill a FIFO word with several
          short characters
      (+) Software or hardware slave select, and character counters that raise
          a "transfer finished" flag
      (+) DMA service for both FIFOs and the two data register addresses
      (+) Eight interrupt sources with a raw and a masked status register
          behind a global interrupt gate
      (+) Init / DeInit / StructInit, the kernel clock getter and the baud rate
          helpers (USE_FULL_LL_DRIVER)

    [..]
    Configuration order (master, full duplex or simplex
    transmit):
      (#) Enable the peripheral clock - LL_APB1_EnableClock(LL_APB1_PERIPH_SPI1)
          for SPI1, LL_APB2_EnableClock(LL_APB2_PERIPH_SPI2 ...) for SPI2..SPI4 -
          release the reset and configure the pins.
      (#) SPI_CCTL: frame timing and data format (LL_SPI_Init() or the unitary
          setters), while SPI_GCTL.EN is still 0.
      (#) SPI_SPBRG: the SCLK divider, master mode only.
      (#) SPI_INTCLR = 0xFF (LL_SPI_ClearFlag_ALL()) to drop whatever
          SPI_INTSTAT is holding.
      (#) SPI_INTEN: LL_SPI_EnableIT_xxx() for the sources that are needed,
          then LL_SPI_EnableIT_GLOBAL() to open the gate to the NVIC.
      (#) SPI_TXDNR / SPI_RXDNR when the character counters are used
          (LL_SPI_SetTransmitDataCount() / LL_SPI_SetReceiveDataCount()).
      (#) SPI_SCSR: pull the chip select of the addressed slave low
          (LL_SPI_SetSlaveSelectOutput(SPIx, LL_SPI_SLAVE_SELECT_0)) - in
          software chip select mode only.
      (#) LL_SPI_EnableTransmitter() and / or LL_SPI_EnableReceiver(), then
          LL_SPI_Enable(). With DMA transmission the order is different, see
          "DMA" below.
      (#) Move data with LL_SPI_TransmitData32() / LL_SPI_ReceiveData32() when
          the SPI_CSTAT flags allow it, or let the DMA do it.
      (#) End the transfer with the sequence below.

    [..]
    #### The safe end-of-transfer sequence ####
    This is where an SPI driver corrupts its last bytes. Writing SPI_TXREG only
    fills the TXFIFO; the shift register is still clocking bits out long after
    the last write returns, and both FIFOs are emptied the moment SPI_GCTL.EN
    goes to 0. The order that step 4 of the manual's master flow
    and of its slave transmit flows prescribes is:
      (#) Drain the RXFIFO first: read SPI_RXREG (LL_SPI_ReceiveData32()) while
          LL_SPI_IsActiveFlag_RXAVL() is 1. Data still in the RXFIFO is lost
          when the peripheral is disabled.
      (#) Wait for the transmitter to run dry: poll
          LL_SPI_IsActiveFlag_TXEPT() (SPI_CSTAT[0], the live bit) or
          LL_SPI_IsActiveFlag_TXEPT_INT() (SPI_INTSTAT[6], the latched one)
          until it is 1. That bit means "TXFIFO *and* the transmit shift
          register are empty", and it is the only bus-idle indication this
          block has - there is no separate BUSY bit.
          LL_SPI_IsActiveFlag_TXFULL() being 0 only means the FIFO has room.
      (#) Only now release the chip select: LL_SPI_SetSlaveSelectOutput(SPIx,
          LL_SPI_SLAVE_SELECT_NONE) in software chip select mode. With
          hardware chip select the block raises it by itself when the transfer
          ends, and this step is skipped.
      (#) LL_SPI_Disable() (SPI_GCTL.EN = 0), then gate the peripheral clock.
    Note that SPI_CSTAT[0] is 1 out of reset, so a poll loop that is entered
    before the first character was written falls straight through: enable the
    transmitter and write at least one character before waiting on it.

    [..]
    Motorola frame timing. The manual numbers
    the four modes the usual way, CKPL is the idle level of SCLK and CKPH
    selects the sampling edge:
      (+) mode 0: CKPL = 0, CKPH = 0 - idle low,  sampled on the 1st (rising) edge
      (+) mode 1: CKPL = 0, CKPH = 1 - idle low,  sampled on the 2nd (falling) edge
      (+) mode 2: CKPL = 1, CKPH = 0 - idle high, sampled on the 1st (falling) edge
      (+) mode 3: CKPL = 1, CKPH = 1 - idle high, sampled on the 2nd (rising) edge
    @ref LL_SPI_MOTOROLA_MODE_0 .. @ref LL_SPI_MOTOROLA_MODE_3 write that pair
    in one go. Careful: CKPH = 0 means "sample on the first edge", which is the
    opposite of the register description read on its own - the manual
    describes CKPH = 0 as "sample data on the first SPI clock edge, change it
    on the second", which agrees with the manual's Motorola timing table.

    [..]
    TI frame timing. Setting CCTL.TI_MOD
    inverts the meaning of CKPH: with TI_MOD = 1, CKPH = 0 now means "change
    the data on the first edge, sample on the second". The manual's TI mode
    table therefore pairs each mode number with the *other* CKPH value:
      (+) TI mode 0: CKPL = 0, CKPH = 1      (+) TI mode 2: CKPL = 1, CKPH = 1
      (+) TI mode 1: CKPL = 0, CKPH = 0      (+) TI mode 3: CKPL = 1, CKPH = 0
    In TI mode the chip select is pulsed high for one SCLK period before every
    character, whatever GCTL.CSN_SEL says, and only the single-transfer format
    is supported - there is no continuous TI format on this block.

    [..]
    Baud rate (master mode only)

        fSCLK = fPCLK / SPBRG,    2 <= SPBRG <= 65535

    SPBRG is a plain divider, not a power-of-two prescaler: any integer in that
    range is legal and the reset value is 2. Writing 0 or 1 has no effect.
    The ceiling is fPCLK / 2 in master mode; a slave
    cannot follow an SCLK faster than fPCLK / 4, so as a slave this part needs
    fPCLK >= 4 * fSCLK. SPI1 is clocked by PCLK1 (APB1), SPI2..SPI4 by PCLK2
    (APB2); both buses are HCLK / 2^n and are capped at 288 MHz.
    @ref __LL_SPI_CALC_PRESCALER and @ref __LL_SPI_CALC_BAUDRATE do the
    arithmetic, LL_SPI_GetPeriphClockFreq() reads fPCLK back from the RCM and
    LL_SPI_GetClockFrequency() reports the fSCLK actually programmed.

    [..]
    Worked table - divider and resulting SCLK for the APB frequencies this
    chip offers (PCLK1 / PCLK2 = HCLK / 2^n, HCLK <= 288 MHz):

      fPCLK      SPBRG=2    SPBRG=4   SPBRG=16   ~1 MHz        slowest
                 (fastest)                       (SPBRG)       (SPBRG=65535)
      ---------- ---------- --------- ---------- ------------- ------------
       24 MHz     12   MHz   6   MHz  1.5   MHz   24 -> 1 MHz     366 Hz
       48 MHz     24   MHz  12   MHz  3     MHz   48 -> 1 MHz     732 Hz
       72 MHz     36   MHz  18   MHz  4.5   MHz   72 -> 1 MHz    1099 Hz
      144 MHz     72   MHz  36   MHz  9     MHz  144 -> 1 MHz    2197 Hz
      168 MHz     84   MHz  42   MHz 10.5   MHz  168 -> 1 MHz    2564 Hz
      288 MHz    144   MHz  72   MHz 18     MHz  288 -> 1 MHz    4395 Hz

    24 MHz is the reset RCH_DIV output, 168 MHz the reset PLL0 output and
    288 MHz the datasheet maximum for HCLK, PCLK1 and PCLK2
    (UM3241F-LGU6).

    [..]
    Gap between characters (board-tested 2026-10-17 with a logic analyser,
    SPI1 master, Motorola mode 3, SPI_Flash_Poll / _IT / _DMA and a modified
    copy): the master keeps SCLK idle for one extra SCLK period after every
    character, so an 8-bit character takes 9 SCLK periods and the effective
    rate is fSCLK * 8 / 9. Measured extra idle time: 1.0 us at 1 MHz
    (SPBRG 288), 0.25 us at 4 MHz (SPBRG 72), 10 us at 100 kHz
    (SPBRG 2880). Polling, interrupts and DMA (TXFIFO kept filled) give the
    same gap, so it is not a software refill delay. There is no gap inside
    a character: with 32-bit characters the extra period only comes every
    32 bits. The manual does not mention it. Same with 2-, 3-, 4- and 16-bit
    characters (one extra period after each). The gap is the minimum: with
    PCLK1 lowered to 18 MHz (APB1 / 16, SPBRG 18, still 1 MHz) a polling
    loop gave two extra periods, because the CPU then writes TXREG too late
    for the next SCLK slot.

    [..]
    Chip select. There is no NSS input register on this block; what the four
    cases mean here is:
      (+) Software output (GCTL.CSN_SEL = 0, @ref LL_SPI_NSS_SOFT, reset
          value): the NSS pin follows SPI_SCSR bit by bit and the driver
          decides when it moves. Active low.
      (+) Hardware output (GCTL.CSN_SEL = 1, @ref LL_SPI_NSS_HARD_OUTPUT):
          the pin still tracks SPI_SCSR during a transfer, but the block
          raises it for the whole idle gap between characters and leaves it
          high once the transfer has finished. Board-tested 2026-10-17 (1 MHz,
          8-bit, polling): NSS high 1.0 us between characters with PCLK1
          288 MHz and 2.0 us with PCLK1 18 MHz - the length of the SCLK gap
          (see "Gap between characters"), not one PCLK period as assumed
          before. Every character is therefore a frame of its own: an SPI
          Flash sees "9F" and "FF FF FF" as separate commands and returns
          FF. The pulse cannot be switched off, so a slave that needs the
          chip select to stay low across a multi-character frame must be
          driven with the software mode. In TI mode the pulse is one SCLK period and happens before
          every character regardless of CSN_SEL.
      (+) Hardware input: slave mode. SPI_SCSR is master only
          and there is no bit to ignore the pin, so a
          slave always listens to the NSS pin the master drives. Nothing to
          configure beyond the pin multiplexer.
      (+) Software management of a slave's own select: not available. There is
          no SSI / SSM equivalent.

    [..]
    FIFOs. Both FIFOs are 8 entries of 32 bit.
    SPI_CSTAT gives the live state (TXEPT, TXFULL, RXAVL, RXAVL_4BYTE) and
    GCTL.TXTLF / GCTL.RXTLF set the level at which TX_INTF and RX_INTF - and
    the DMA burst requests - are raised: 1, 4 or 8 entries. The encoding 0x3
    (16 entries) exists in the register but the manual marks it unavailable,
    so this driver does not define it. Characters shorter than a word can be
    stitched so that one FIFO entry holds several of them
    (LL_SPI_EnableTxStitch() / LL_SPI_EnableRxStitch()):
    4 characters per word for a length of 1..8 bit, 2 per word for 9..16 bit
    and 1 per word for 17..32 bit, the lowest-numbered character in the least
    significant bits.

    [..]
    Character counters. SPI_TXDNR and SPI_RXDNR hold the number of *unstitched*
    characters of the next transfer; both reset
    to 1 and 0 must not be written. They are not a general-purpose length
    register: SPI_RXDNR is what generates the SCLK bursts of a master simplex
    receive, so it has to be right there, and in the other directions it only
    feeds the RXMATCH / TXMATCH flags and is only evaluated while character
    stitching is on. Which counter counts is direction dependent:
      (+) master: TXDNR in simplex transmit and in duplex, RXDNR in simplex
          receive
      (+) slave:  TXDNR in simplex transmit, RXDNR in simplex receive and in
          duplex

    [..]
    DMA. Set GCTL.DMAMODE (LL_SPI_EnableDMAReq()) so the FIFOs are served by
    the DMA instead of the CPU and point the channel at
    LL_SPI_DMA_GetTransmitRegAddr() / LL_SPI_DMA_GetReceiveRegAddr().
    When the DMA transmits, GCTL.EN and GCTL.DMAMODE must be set before
    GCTL.TXEN: LL_SPI_Enable(), LL_SPI_EnableDMAReq(), then
    LL_SPI_EnableTransmitter(). The manual says nothing about this; the
    vendor UM32G421 SPI2 DMA example does ("SPI使能、DMA访问模式使能
    必须在发送使能（TXEN）前面先配置好"), and the board confirms it
    (SPI_Flash_DMA, 2026-10-06): with TXEN set first and EN, DMAMODE
    after it, with only DMAMODE after it, or with only EN after it, the TX
    channel never got a request (CHENREG stayed 0x3, CSTAT 0x1, no SCLK),
    although GCTL ended at the same value 0x21D. Clearing TXEN and RXEN and
    setting them again, with EN and DMAMODE already 1, started the frame at
    once, and the following frames ran without touching TXEN again. So the
    TX request is armed when TXEN rises with EN and DMAMODE set (inference
    from these tests); a driver that finds the TX channel stuck can recover
    by clearing and setting TXEN (together with RXEN). Then LL_SPI_EnableReceiver() after the
    transmitter: once EN = 1, RXEN = 1 with TXEN = 0 is the master
    receive-only mode, which clocks SPI_RXDNR characters by itself (manual
    master simplex receive flow). The
    SPI_Flash_DMA example uses this order and keeps the four bits set
    between frames; each frame only re-arms the DMA channels. The
    requests are split across both controllers, and SPI1 is the odd one out -
    it sits on APB1 but its requests are on DMA2 (handshake tables reproduced in um324xf_ll_dma.h):
      (+) SPI1_RX: DMA2 handshake 0 or 2   (+) SPI1_TX: DMA2 handshake 3 or 5
      (+) SPI2_RX: DMA1 handshake 3        (+) SPI2_TX: DMA1 handshake 4
      (+) SPI3_RX: DMA1 handshake 0 or 2   (+) SPI3_TX: DMA1 handshake 5 or 7
      (+) SPI4_RX: DMA2 handshake 8        (+) SPI4_TX: DMA2 handshake 9
    Every one of those numbers is shared with other peripherals, so only one
    user of a number may be active at a time. A FIFO entry is 32 bit, so the
    transfer width on the SPI side must be 32 bit.

    [..]
    UM324xF specifics - read these before using the driver:
      (+) Lineage (inference from public headers, not stated by the vendor):
          the block is a modified MindMotion MM32 SPI. Offsets 0x00..0x0C
          (TXREG, RXREG, CSTAT, INTSTAT), CSTAT bits 3:0, INTSTAT bits 6:0
          and GCTL bits 10:0 match the MM32F327x reg_spi.h; this part adds
          MINTSTAT at 0x10 (so INTEN..RXDNR sit 4 bytes higher) and TXDNR at
          0x2C, and its CCTL is laid out differently. Do not port MM32 code
          by register name alone: the MM32 libraries define the clock phase
          the other way round (SPI_CPHA_1Edge = 1), while this manual and the
          vendor UM32G421 library (SPI2_CPHA_2Edge = 1) use CKPH = 1 for
          "sample on the second edge", which is what this driver follows.
      (+) SPI_CCTL does not reset to 0. Its reset value is 0x00000700,
          i.e. SPILEN = 0x7 = 8-bit characters. SPI_SPBRG
          resets to 2, SPI_RXDNR and SPI_TXDNR to 1, SPI_SCSR to 0xFF and
          SPI_CSTAT to 0x00000001. A driver that assumes zeroed registers gets
          a divider of 0 and an asserted chip select.
      (+) SPILEN encodes "length - 1": 8-bit characters are 0x7, 32-bit
          characters are 0x1F. Any value in 0..31 is legal, the length is not
          a fixed set of 8 / 16 / 32. The vendor HAL only offers 8, 16 and 32
          and calls the field SPI_SPILEN_BIT_n with n the real bit count, so
          its constants do not equal the register value.
      (+) The manual contradicts itself about the shortest character:
          the feature list, the TI timing section and SPI_CCTL all say 1 to 32 bits, while
          the SPI control logic overview opens with "4 to 32 bits". Neither
          is right on the board (2026-10-17, SPI1 master, 1 MHz, reading the
          JEDEC ID of the on-board Flash): 2-, 3-, 4- and 16-bit characters
          work and return the right ID; 1-bit characters (SPILEN = 0) give no
          SCLK at all, RXAVL never sets and CSTAT reads 0x01, so a polling
          loop waits forever. @ref LL_SPI_DATAWIDTH_1BIT is kept for the
          register encoding only - do not use it.
      (+) Two enables are needed for an interrupt to reach the NVIC:
          GCTL.INT_EN (bit 1) gates every SPI interrupt and the matching
          SPI_INTEN bit arms one source.
          LL_SPI_EnableIT_xxx() only touches SPI_INTEN;
          LL_SPI_EnableIT_GLOBAL() opens the gate.
      (+) SPI_INTSTAT is the *raw* status: a condition sets its flag whether or
          not SPI_INTEN allows the interrupt. SPI_MINTSTAT
          is the shadow of SPI_INTSTAT & SPI_INTEN; the
          manual's own usage flows read SPI_MINTSTAT inside the handler to find
          out what happened.
      (+) No flag on this peripheral is read-clear, and none needs a
          read-then-write sequence. SPI_INTSTAT and SPI_MINTSTAT are read-only
          and a flag is dropped by writing a 1 to the matching bit of the
          write-only SPI_INTCLR, which clears the raw and
          the masked copy together. Writing 0 there does nothing.
          SPI_CSTAT is read-only and has no clear bits at all: its four bits
          follow the FIFOs directly.
      (+) The one destructive read is SPI_RXREG: reading it pops the RXFIFO,
          which is what clears CSTAT.RXAVL. Never read it
          "just to look".
      (+) TX_INTF and RX_INTF describe a *level*, not an event: they come back
          as soon as the FIFO is at its threshold again. Clearing them through
          SPI_INTCLR while the condition holds is pointless; empty or fill the
          FIFO instead.
      (+) The manual says SPI_INTCLR bits 0 and 1 "are only valid when
          I2S_GCR[13] is 0". I2S_GCR belongs to the separate I2S peripheral of
          this chip (um324xf_ll_i2s.h) and no SPI register can see it; the
          sentence is left over from the combined SPI/I2S block of the source
          IP. On this part the SPI block has no audio mode at all, so the
          condition is always met. This is documentation, not silicon: the
          gating has not been confirmed here.
      (+) The manual describes GCTL.TXEN = 0 as "disable transmission
          *and flush the receiver FIFO*", with exactly the same wording as
          GCTL.RXEN = 0. The description of TXEPT_INTF in the manual
          contradicts it and says that disabling transmission empties the
          transmit FIFO and the shift register, which is the reading this
          driver documents. Either way, do not use TXEN as a pause: it throws
          data away.
      (+) SPI_SCSR is 8 bits wide but only bit 0 is wired;
          bits 7..1 are described as "not needed". The
          register-level reset value given there is 0xFF while the bit-field
          row of the same table gives 0x1 for the whole CS0 field; 0xFF - every
          slave deselected - is the value this driver restores, and it is the
          only one consistent with an active-low output.
      (+) In half duplex the direction is *not* taken from GCTL.HALF_DIR
          alone. The manual states the pin drives when "txen & !rxen",
          i.e. TXEN = 1 together with RXEN = 0; HALF_DIR selects the pin
          direction and must agree. The manual's half-duplex flows
          always set the three bits together
          and disable the peripheral before turning the line around.
      (+) Simplex is not a register setting. The manual says a simplex
          link is a full-duplex configuration whose unused pin is left as a
          GPIO; only TXEN / RXEN and the pin multiplexer differ.
          @ref LL_SPI_SIMPLEX_TX and @ref LL_SPI_SIMPLEX_RX therefore write the
          same GCTL bits as @ref LL_SPI_FULL_DUPLEX, and
          LL_SPI_GetTransferDirection() cannot tell the three apart.
      (+) CCTL.TXEDGE has a hard constraint in slave mode:
          when 2 * fSCLK <= fPCLK < 3 * fSCLK it *must* be
          written 1, and when fPCLK >= 3 * fSCLK it should be 0. Getting this
          wrong on a fast slave link shifts the transmitted data by an edge.
      (+) A slave has to have its first character in the TXFIFO before the
          master pulls the chip select low; otherwise the
          underrun flag is raised and an idle character goes out.
      (+) The vendor HAL writes 0x700 to SPI_CCTL and 0 to SPI_GCTL before
          programming them, which matches the reset values, but its
          HAL_SPI_Init() reads an identifier, SPI_SPBRG_SPBRG_DEFAULT, that is
          defined nowhere in the SDK - the branch taken when
          BaudRatePrescaler is 0 does not compile. Its HAL_SPI_DeInit() only
          clears GCTL.EN and never restores a register. This driver follows
          the manual's reset values instead.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_SPI_H
#define UM324XF_LL_SPI_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (SPI1) || defined (SPI2) || defined (SPI3) || defined (SPI4)

/** @defgroup SPI_LL SPI
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @defgroup SPI_LL_Private_Constants SPI Private Constants
  * @{
  */

/**
  * @brief  Every flag of SPI_INTSTAT, of SPI_MINTSTAT, every enable of
  *         SPI_INTEN and every clear bit of SPI_INTCLR.
  */
#define SPI_INTSTAT_ALL                    (SPI_INTSTAT_TX_INTF | SPI_INTSTAT_RX_INTF | \
                                            SPI_INTSTAT_UNDERRUN_INTF | SPI_INTSTAT_RXOERR_INTF | \
                                            SPI_INTSTAT_RXMATCH_INTF | SPI_INTSTAT_RXFIFO_FULL_INTF | \
                                            SPI_INTSTAT_TXEPT_INTF | SPI_INTSTAT_TXMATCH_INTF)
#define SPI_MINTSTAT_ALL                   (SPI_MINTSTAT_TX_MINTF | SPI_MINTSTAT_RX_MINTF | \
                                            SPI_MINTSTAT_UNDERRUN_MINTF | SPI_MINTSTAT_RXOERR_MINTF | \
                                            SPI_MINTSTAT_RXMATCH_MINTF | SPI_MINTSTAT_RXFIFO_FULL_MINTF | \
                                            SPI_MINTSTAT_TXEPT_MINTF | SPI_MINTSTAT_TXMATCH_MINTF)
#define SPI_INTEN_ALL                      (SPI_INTEN_TXIEN | SPI_INTEN_RXIEN | \
                                            SPI_INTEN_UNDERRUNEN | SPI_INTEN_RXOERREN | \
                                            SPI_INTEN_RXMATCHEN | SPI_INTEN_RXFIFO_FULL_IEN | \
                                            SPI_INTEN_TXEPT_IEN | SPI_INTEN_TXMATCHEN)
#define SPI_INTCLR_ALL                     (SPI_INTCLR_TXICLR | SPI_INTCLR_RXICLR | \
                                            SPI_INTCLR_UNDERRUNCLR | SPI_INTCLR_RXOERRCLR | \
                                            SPI_INTCLR_RXMATCHCLR | SPI_INTCLR_RXFIFO_FULL_ICLR | \
                                            SPI_INTCLR_TXEPT_ICLR | SPI_INTCLR_TXMATCHCLR)

/**
  * @brief  Every flag of SPI_CSTAT.
  */
#define SPI_CSTAT_ALL                      (SPI_CSTAT_TXEPT | SPI_CSTAT_RXAVL | \
                                            SPI_CSTAT_TXFULL | SPI_CSTAT_RXAVL_4BYTE)

/**
  * @brief  Every field LL_SPI_Init() owns in SPI_GCTL and in SPI_CCTL.
  * @note   The GCTL mask deliberately leaves EN, TXEN, RXEN, INT_EN and
  *         DMAMODE out: those are start / stop decisions, not format.
  */
#define SPI_GCTL_INIT_MASK                 (SPI_GCTL_MM | SPI_GCTL_RXTLF | SPI_GCTL_TXTLF | \
                                            SPI_GCTL_CSN_SEL | SPI_GCTL_BIDIRMODE | SPI_GCTL_HALF_DIR)
#define SPI_CCTL_INIT_MASK                 (SPI_CCTL_CKPH | SPI_CCTL_CKPL | SPI_CCTL_TI_MOD | \
                                            SPI_CCTL_TXEDGE | SPI_CCTL_RXEDGE | SPI_CCTL_LSBFE | \
                                            SPI_CCTL_TX_STITCH | SPI_CCTL_RX_STITCH | SPI_CCTL_SPILEN)

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup SPI_LL_ES_INIT SPI Exported Init structure
  * @{
  */

/**
  * @brief  LL SPI init structure definition
  */
typedef struct
{
  uint32_t Mode;                    /*!< Master (this block generates SCLK) or slave.
                                         This parameter can be a value of @ref SPI_LL_EC_MODE.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetMode(). */

  uint32_t TransferDirection;       /*!< Full duplex, half duplex or simplex. Only the two half-duplex
                                         values reach a register bit; see the header banner.
                                         This parameter can be a value of @ref SPI_LL_EC_TRANSFER_DIRECTION.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetTransferDirection(). */

  uint32_t DataWidth;               /*!< Number of bits in one SPI character, 2 to 32 (1 gives no SCLK on the board).
                                         This parameter can be a value of @ref SPI_LL_EC_DATAWIDTH.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetDataWidth(). */

  uint32_t Standard;                /*!< Motorola or Texas Instruments frame timing. TI mode inverts the
                                         meaning of ClockPhase.
                                         This parameter can be a value of @ref SPI_LL_EC_STANDARD.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetStandard(). */

  uint32_t ClockPolarity;           /*!< Idle level of SCLK.
                                         This parameter can be a value of @ref SPI_LL_EC_POLARITY.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetClockPolarity(). */

  uint32_t ClockPhase;              /*!< Edge on which the data is sampled.
                                         This parameter can be a value of @ref SPI_LL_EC_PHASE.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetClockPhase(). */

  uint32_t BitOrder;                /*!< MSB first or LSB first.
                                         This parameter can be a value of @ref SPI_LL_EC_BIT_ORDER.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetTransferBitOrder(). */

  uint32_t NSS;                     /*!< Chip select driven by SPI_SCSR alone, or by the hardware with a
                                         pulse between characters.
                                         This parameter can be a value of @ref SPI_LL_EC_NSS.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetNSSMode(). */

  uint32_t BaudRate;                /*!< Wanted SCLK frequency in Hz, master mode only. LL_SPI_Init()
                                         turns it into the SPI_SPBRG divider, rounding the frequency
                                         down; 0 leaves SPI_SPBRG untouched.
                                         This parameter must be 0 or a value between
                                         @ref LL_SPI_BAUDRATE_MIN_AT and fPCLK / 2.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetBaudRatePrescaler(). */

  uint32_t TransmitFIFOThreshold;   /*!< Number of free TXFIFO entries that raises TX_INTF and the
                                         transmit DMA request.
                                         This parameter can be a value of @ref SPI_LL_EC_TX_FIFO_THRESHOLD.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetTxFIFOThreshold(). */

  uint32_t ReceiveFIFOThreshold;    /*!< Number of filled RXFIFO entries that raises RX_INTF and the
                                         receive DMA request.
                                         This parameter can be a value of @ref SPI_LL_EC_RX_FIFO_THRESHOLD.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetRxFIFOThreshold(). */

  uint32_t TransmitStitch;          /*!< Pack several short characters into one TXFIFO word.
                                         This parameter can be a value of @ref SPI_LL_EC_STITCH.

                                         This field can be modified afterwards using unitary functions @ref LL_SPI_EnableTxStitch() and @ref LL_SPI_DisableTxStitch(). */

  uint32_t ReceiveStitch;           /*!< Pack several short characters into one RXFIFO word.
                                         This parameter can be a value of @ref SPI_LL_EC_STITCH.

                                         This field can be modified afterwards using unitary functions @ref LL_SPI_EnableRxStitch() and @ref LL_SPI_DisableRxStitch(). */

  uint32_t SlaveTransmitEdge;       /*!< Slave mode transmit phase. Must be @ref LL_SPI_SLAVE_TX_EDGE_PCLK
                                         when 2 * fSCLK <= fPCLK < 3 * fSCLK.
                                         This parameter can be a value of @ref SPI_LL_EC_SLAVE_TX_EDGE.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetSlaveTransmitEdge(). */

  uint32_t MasterReceiveEdge;       /*!< Master mode sampling phase, normal or delayed by one edge.
                                         This parameter can be a value of @ref SPI_LL_EC_MASTER_RX_EDGE.

                                         This field can be modified afterwards using unitary function @ref LL_SPI_SetMasterReceiveEdge(). */

} LL_SPI_InitTypeDef;

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/* Exported constants --------------------------------------------------------*/
/** @defgroup SPI_LL_Exported_Constants SPI Exported Constants
  * @{
  */

/** @defgroup SPI_LL_EC_GET_FLAG Raw interrupt flags, SPI_INTSTAT
  * @note   Read-only, set whatever SPI_INTEN says. Cleared
  *         only by writing the matching @ref SPI_LL_EC_CLEAR_FLAG bit.
  * @{
  */
#define LL_SPI_INTSTAT_TX                  SPI_INTSTAT_TX_INTF          /*!< TXFIFO has at least TXTLF free entries */
#define LL_SPI_INTSTAT_RX                  SPI_INTSTAT_RX_INTF          /*!< RXFIFO holds at least RXTLF entries */
#define LL_SPI_INTSTAT_UNDERRUN            SPI_INTSTAT_UNDERRUN_INTF    /*!< Slave transmitter underrun: a character was clocked out of an idle transmitter */
#define LL_SPI_INTSTAT_RXOERR              SPI_INTSTAT_RXOERR_INTF      /*!< Receiver overrun: a character arrived with the RXFIFO full and was dropped */
#define LL_SPI_INTSTAT_RXMATCH             SPI_INTSTAT_RXMATCH_INTF     /*!< As many characters received as SPI_RXDNR asked for */
#define LL_SPI_INTSTAT_RXFIFO_FULL         SPI_INTSTAT_RXFIFO_FULL_INTF /*!< RXFIFO is full */
#define LL_SPI_INTSTAT_TXEPT               SPI_INTSTAT_TXEPT_INTF       /*!< TXFIFO and the transmit shift register have run empty */
#define LL_SPI_INTSTAT_TXMATCH             SPI_INTSTAT_TXMATCH_INTF     /*!< As many characters sent as SPI_TXDNR asked for */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_GET_MFLAG Masked interrupt flags, SPI_MINTSTAT
  * @note   Read-only shadow of SPI_INTSTAT & SPI_INTEN.
  * @{
  */
#define LL_SPI_MINTSTAT_TX                 SPI_MINTSTAT_TX_MINTF          /*!< TXFIFO space available, interrupt armed */
#define LL_SPI_MINTSTAT_RX                 SPI_MINTSTAT_RX_MINTF          /*!< RXFIFO data available, interrupt armed */
#define LL_SPI_MINTSTAT_UNDERRUN           SPI_MINTSTAT_UNDERRUN_MINTF    /*!< Slave transmitter underrun, interrupt armed */
#define LL_SPI_MINTSTAT_RXOERR             SPI_MINTSTAT_RXOERR_MINTF      /*!< Receiver overrun, interrupt armed */
#define LL_SPI_MINTSTAT_RXMATCH            SPI_MINTSTAT_RXMATCH_MINTF     /*!< Receive count reached, interrupt armed */
#define LL_SPI_MINTSTAT_RXFIFO_FULL        SPI_MINTSTAT_RXFIFO_FULL_MINTF /*!< RXFIFO full, interrupt armed */
#define LL_SPI_MINTSTAT_TXEPT              SPI_MINTSTAT_TXEPT_MINTF       /*!< Transmitter empty, interrupt armed */
#define LL_SPI_MINTSTAT_TXMATCH            SPI_MINTSTAT_TXMATCH_MINTF     /*!< Transmit count reached, interrupt armed */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_CLEAR_FLAG Interrupt clear bits, SPI_INTCLR
  * @note   Write-only. Writing a 1 drops the flag in SPI_INTSTAT and in
  *         SPI_MINTSTAT, writing a 0 does nothing.
  * @{
  */
#define LL_SPI_INTCLR_TX                   SPI_INTCLR_TXICLR            /*!< Clear TX_INTF */
#define LL_SPI_INTCLR_RX                   SPI_INTCLR_RXICLR            /*!< Clear RX_INTF */
#define LL_SPI_INTCLR_UNDERRUN             SPI_INTCLR_UNDERRUNCLR       /*!< Clear UNDERRUN_INTF */
#define LL_SPI_INTCLR_RXOERR               SPI_INTCLR_RXOERRCLR         /*!< Clear RXOERR_INTF */
#define LL_SPI_INTCLR_RXMATCH              SPI_INTCLR_RXMATCHCLR        /*!< Clear RXMATCH_INTF */
#define LL_SPI_INTCLR_RXFIFO_FULL          SPI_INTCLR_RXFIFO_FULL_ICLR  /*!< Clear RXFIFO_FULL_INTF */
#define LL_SPI_INTCLR_TXEPT                SPI_INTCLR_TXEPT_ICLR        /*!< Clear TXEPT_INTF */
#define LL_SPI_INTCLR_TXMATCH              SPI_INTCLR_TXMATCHCLR        /*!< Clear TXMATCH_INTF */
#define LL_SPI_INTCLR_ALL                  SPI_INTCLR_ALL               /*!< The 0xFF the usage flows write while configuring the registers */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_STATUS Live status bits, SPI_CSTAT
  * @note   Read-only, no clear bits: they follow the FIFOs.
  *         Reset value 0x00000001.
  * @{
  */
#define LL_SPI_CSTAT_TXEPT                 SPI_CSTAT_TXEPT              /*!< TXFIFO and the transmit shift register are empty (set out of reset) */
#define LL_SPI_CSTAT_RXAVL                 SPI_CSTAT_RXAVL              /*!< RXFIFO holds at least one complete word */
#define LL_SPI_CSTAT_TXFULL                SPI_CSTAT_TXFULL             /*!< TXFIFO is full */
#define LL_SPI_CSTAT_RXAVL_4BYTE           SPI_CSTAT_RXAVL_4BYTE        /*!< RXFIFO holds at least four words */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_IT Interrupt enables, SPI_INTEN
  * @note   An armed source still needs GCTL.INT_EN (LL_SPI_EnableIT_GLOBAL())
  *         before it reaches the NVIC.
  * @{
  */
#define LL_SPI_INTEN_TX                    SPI_INTEN_TXIEN              /*!< TXFIFO space available interrupt */
#define LL_SPI_INTEN_RX                    SPI_INTEN_RXIEN              /*!< RXFIFO data available interrupt */
#define LL_SPI_INTEN_UNDERRUN              SPI_INTEN_UNDERRUNEN         /*!< Slave transmitter underrun interrupt */
#define LL_SPI_INTEN_RXOERR                SPI_INTEN_RXOERREN           /*!< Receiver overrun interrupt */
#define LL_SPI_INTEN_RXMATCH               SPI_INTEN_RXMATCHEN          /*!< Receive count reached interrupt */
#define LL_SPI_INTEN_RXFIFO_FULL           SPI_INTEN_RXFIFO_FULL_IEN    /*!< RXFIFO full interrupt */
#define LL_SPI_INTEN_TXEPT                 SPI_INTEN_TXEPT_IEN          /*!< Transmitter empty interrupt */
#define LL_SPI_INTEN_TXMATCH               SPI_INTEN_TXMATCHEN          /*!< Transmit count reached interrupt */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_MODE Master / slave selection
  * @{
  */
#define LL_SPI_MODE_SLAVE                  0x00000000U                 /*!< Slave: SCLK comes from the external master (reset value) */
#define LL_SPI_MODE_MASTER                 SPI_GCTL_MM                 /*!< Master: this block generates SCLK from SPI_SPBRG */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_TRANSFER_DIRECTION Full duplex / half duplex / simplex
  * @note   Only the half-duplex values set a register bit. A simplex link is a
  *         full-duplex configuration whose unused pin is left as a GPIO,
  *         so the three non-bidirectional values share the
  *         same encoding and differ only in the TXEN / RXEN the caller then
  *         sets.
  * @{
  */
#define LL_SPI_FULL_DUPLEX                 0x00000000U                                    /*!< MOSI and MISO both used (reset value) */
#define LL_SPI_SIMPLEX_TX                  0x00000000U                                    /*!< Transmit only; leave the unused pin as a GPIO and set TXEN alone */
#define LL_SPI_SIMPLEX_RX                  0x00000000U                                    /*!< Receive only; leave the unused pin as a GPIO and set RXEN alone */
#define LL_SPI_HALF_DUPLEX_RX              SPI_GCTL_BIDIRMODE                             /*!< One bidirectional line (MOSI as master, MISO as slave), set to input */
#define LL_SPI_HALF_DUPLEX_TX              (SPI_GCTL_BIDIRMODE | SPI_GCTL_HALF_DIR)       /*!< One bidirectional line, set to output */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_STANDARD Frame timing standard
  * @{
  */
#define LL_SPI_STANDARD_MOTOROLA           0x00000000U                 /*!< Motorola timing, the usual one (reset value) */
#define LL_SPI_STANDARD_TI                 SPI_CCTL_TI_MOD             /*!< Texas Instruments timing: chip select pulsed one SCLK period before each character, ClockPhase inverted */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_POLARITY SCLK polarity, CCTL.CKPL
  * @{
  */
#define LL_SPI_POLARITY_LOW                0x00000000U                 /*!< SCLK is low while idle (reset value) */
#define LL_SPI_POLARITY_HIGH               SPI_CCTL_CKPL               /*!< SCLK is high while idle */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_PHASE SCLK phase, CCTL.CKPH
  * @note   Motorola timing. In TI timing the two meanings swap.
  * @{
  */
#define LL_SPI_PHASE_1EDGE                 0x00000000U                 /*!< Data sampled on the first SCLK edge, changed on the second (reset value) */
#define LL_SPI_PHASE_2EDGE                 SPI_CCTL_CKPH               /*!< Data changed on the first SCLK edge, sampled on the second */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_MOTOROLA_MODE The four Motorola modes, as the manual numbers them
  * @{
  */
#define LL_SPI_MOTOROLA_MODE_0             (LL_SPI_POLARITY_LOW  | LL_SPI_PHASE_1EDGE)    /*!< Idle low,  sampled on the 1st (rising) edge (reset value) */
#define LL_SPI_MOTOROLA_MODE_1             (LL_SPI_POLARITY_LOW  | LL_SPI_PHASE_2EDGE)    /*!< Idle low,  sampled on the 2nd (falling) edge */
#define LL_SPI_MOTOROLA_MODE_2             (LL_SPI_POLARITY_HIGH | LL_SPI_PHASE_1EDGE)    /*!< Idle high, sampled on the 1st (falling) edge */
#define LL_SPI_MOTOROLA_MODE_3             (LL_SPI_POLARITY_HIGH | LL_SPI_PHASE_2EDGE)    /*!< Idle high, sampled on the 2nd (rising) edge */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_BIT_ORDER Bit order, CCTL.LSBFE
  * @{
  */
#define LL_SPI_MSB_FIRST                   0x00000000U                 /*!< Most significant bit first (reset value) */
#define LL_SPI_LSB_FIRST                   SPI_CCTL_LSBFE              /*!< Least significant bit first */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_NSS Chip select control
  * @{
  */
#define LL_SPI_NSS_SOFT                    0x00000000U                 /*!< NSS follows SPI_SCSR and nothing else (reset value) */
#define LL_SPI_NSS_HARD_OUTPUT             SPI_GCTL_CSN_SEL            /*!< NSS is driven by the hardware: high during the idle gap between characters (board-tested), released when the transfer ends */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_SLAVE_SELECT SPI_SCSR chip select outputs
  * @note   Active low, master mode only, and only bit 0 is wired.
  * @{
  */
#define LL_SPI_SLAVE_SELECT_NONE           0x000000FFU                 /*!< Every chip select high - nothing selected (reset value) */
#define LL_SPI_SLAVE_SELECT_0              0x000000FEU                 /*!< Chip select 0 low - the addressed slave is selected */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_TX_FIFO_THRESHOLD TXFIFO threshold, GCTL.TXTLF
  * @note   The fourth encoding (16 entries) is marked unavailable in
  *         SPI_GCTL - the FIFO is only 8 deep - and is not defined here.
  * @{
  */
#define LL_SPI_TX_FIFO_TH_1                (0x0UL << SPI_GCTL_TXTLF_Pos) /*!< Request raised while at least 1 of the 8 entries is free (reset value) */
#define LL_SPI_TX_FIFO_TH_4                (0x1UL << SPI_GCTL_TXTLF_Pos) /*!< Request raised while at least 4 entries are free */
#define LL_SPI_TX_FIFO_TH_8                (0x2UL << SPI_GCTL_TXTLF_Pos) /*!< Request raised while all 8 entries are free */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_RX_FIFO_THRESHOLD RXFIFO threshold, GCTL.RXTLF
  * @note   The fourth encoding (16 entries) is marked unavailable in
  *         SPI_GCTL and is not defined here.
  * @{
  */
#define LL_SPI_RX_FIFO_TH_1                (0x0UL << SPI_GCTL_RXTLF_Pos) /*!< Request raised once at least 1 entry has been received (reset value) */
#define LL_SPI_RX_FIFO_TH_4                (0x1UL << SPI_GCTL_RXTLF_Pos) /*!< Request raised once at least 4 entries have been received */
#define LL_SPI_RX_FIFO_TH_8                (0x2UL << SPI_GCTL_RXTLF_Pos) /*!< Request raised once all 8 entries have been received */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_STITCH Character stitching
  * @{
  */
#define LL_SPI_STITCH_DISABLE              0x00000000U                 /*!< One character per FIFO entry (reset value) */
#define LL_SPI_STITCH_ENABLE               0x00000001U                 /*!< Pack 4, 2 or 1 characters per FIFO entry, by character length */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_SLAVE_TX_EDGE Slave transmit phase, CCTL.TXEDGE
  * @{
  */
#define LL_SPI_SLAVE_TX_EDGE_SCLK          0x00000000U                 /*!< Transmit data changes on the SCLK transmit edge (reset value, use when fPCLK >= 3 * fSCLK) */
#define LL_SPI_SLAVE_TX_EDGE_PCLK          SPI_CCTL_TXEDGE             /*!< Transmit data changes early, on the PCLK rising edge (required when 2 * fSCLK <= fPCLK < 3 * fSCLK) */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_MASTER_RX_EDGE Master sampling phase, CCTL.RXEDGE
  * @{
  */
#define LL_SPI_MASTER_RX_EDGE_NORMAL       0x00000000U                 /*!< Sample on the SCLK receive edge (reset value) */
#define LL_SPI_MASTER_RX_EDGE_DELAYED      SPI_CCTL_RXEDGE             /*!< Sample one edge later, on the next transmit edge */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_DATAWIDTH Character length, CCTL.SPILEN
  * @note   The field holds "length - 1"; every value in
  *         0..31 is legal, so the length is not a fixed set.
  * @{
  */
#define LL_SPI_DATAWIDTH_1BIT              (0x00UL << SPI_CCTL_SPILEN_Pos) /*!< 1-bit characters: no SCLK on the board (2026-10-17), do not use */
#define LL_SPI_DATAWIDTH_2BIT              (0x01UL << SPI_CCTL_SPILEN_Pos) /*!< 2-bit characters */
#define LL_SPI_DATAWIDTH_3BIT              (0x02UL << SPI_CCTL_SPILEN_Pos) /*!< 3-bit characters */
#define LL_SPI_DATAWIDTH_4BIT              (0x03UL << SPI_CCTL_SPILEN_Pos) /*!< 4-bit characters */
#define LL_SPI_DATAWIDTH_5BIT              (0x04UL << SPI_CCTL_SPILEN_Pos) /*!< 5-bit characters */
#define LL_SPI_DATAWIDTH_6BIT              (0x05UL << SPI_CCTL_SPILEN_Pos) /*!< 6-bit characters */
#define LL_SPI_DATAWIDTH_7BIT              (0x06UL << SPI_CCTL_SPILEN_Pos) /*!< 7-bit characters */
#define LL_SPI_DATAWIDTH_8BIT              (0x07UL << SPI_CCTL_SPILEN_Pos) /*!< 8-bit characters (reset value) */
#define LL_SPI_DATAWIDTH_9BIT              (0x08UL << SPI_CCTL_SPILEN_Pos) /*!< 9-bit characters */
#define LL_SPI_DATAWIDTH_10BIT             (0x09UL << SPI_CCTL_SPILEN_Pos) /*!< 10-bit characters */
#define LL_SPI_DATAWIDTH_11BIT             (0x0AUL << SPI_CCTL_SPILEN_Pos) /*!< 11-bit characters */
#define LL_SPI_DATAWIDTH_12BIT             (0x0BUL << SPI_CCTL_SPILEN_Pos) /*!< 12-bit characters */
#define LL_SPI_DATAWIDTH_13BIT             (0x0CUL << SPI_CCTL_SPILEN_Pos) /*!< 13-bit characters */
#define LL_SPI_DATAWIDTH_14BIT             (0x0DUL << SPI_CCTL_SPILEN_Pos) /*!< 14-bit characters */
#define LL_SPI_DATAWIDTH_15BIT             (0x0EUL << SPI_CCTL_SPILEN_Pos) /*!< 15-bit characters */
#define LL_SPI_DATAWIDTH_16BIT             (0x0FUL << SPI_CCTL_SPILEN_Pos) /*!< 16-bit characters */
#define LL_SPI_DATAWIDTH_17BIT             (0x10UL << SPI_CCTL_SPILEN_Pos) /*!< 17-bit characters */
#define LL_SPI_DATAWIDTH_18BIT             (0x11UL << SPI_CCTL_SPILEN_Pos) /*!< 18-bit characters */
#define LL_SPI_DATAWIDTH_19BIT             (0x12UL << SPI_CCTL_SPILEN_Pos) /*!< 19-bit characters */
#define LL_SPI_DATAWIDTH_20BIT             (0x13UL << SPI_CCTL_SPILEN_Pos) /*!< 20-bit characters */
#define LL_SPI_DATAWIDTH_21BIT             (0x14UL << SPI_CCTL_SPILEN_Pos) /*!< 21-bit characters */
#define LL_SPI_DATAWIDTH_22BIT             (0x15UL << SPI_CCTL_SPILEN_Pos) /*!< 22-bit characters */
#define LL_SPI_DATAWIDTH_23BIT             (0x16UL << SPI_CCTL_SPILEN_Pos) /*!< 23-bit characters */
#define LL_SPI_DATAWIDTH_24BIT             (0x17UL << SPI_CCTL_SPILEN_Pos) /*!< 24-bit characters */
#define LL_SPI_DATAWIDTH_25BIT             (0x18UL << SPI_CCTL_SPILEN_Pos) /*!< 25-bit characters */
#define LL_SPI_DATAWIDTH_26BIT             (0x19UL << SPI_CCTL_SPILEN_Pos) /*!< 26-bit characters */
#define LL_SPI_DATAWIDTH_27BIT             (0x1AUL << SPI_CCTL_SPILEN_Pos) /*!< 27-bit characters */
#define LL_SPI_DATAWIDTH_28BIT             (0x1BUL << SPI_CCTL_SPILEN_Pos) /*!< 28-bit characters */
#define LL_SPI_DATAWIDTH_29BIT             (0x1CUL << SPI_CCTL_SPILEN_Pos) /*!< 29-bit characters */
#define LL_SPI_DATAWIDTH_30BIT             (0x1DUL << SPI_CCTL_SPILEN_Pos) /*!< 30-bit characters */
#define LL_SPI_DATAWIDTH_31BIT             (0x1EUL << SPI_CCTL_SPILEN_Pos) /*!< 31-bit characters */
#define LL_SPI_DATAWIDTH_32BIT             (0x1FUL << SPI_CCTL_SPILEN_Pos) /*!< 32-bit characters, the widest this block supports */
/**
  * @}
  */

/** @defgroup SPI_LL_EC_LIMITS FIFO geometry, divider and counter limits
  * @{
  */
#define LL_SPI_FIFO_DEPTH                  8U          /*!< Depth of the TXFIFO and of the RXFIFO, in 32-bit entries */
#define LL_SPI_DATAWIDTH_MIN               1U          /*!< Shortest SPI character, in bits */
#define LL_SPI_DATAWIDTH_MAX               32U         /*!< Longest SPI character, in bits */
#define LL_SPI_PRESCALER_MIN               2U          /*!< Smallest legal SPI_SPBRG; 0 and 1 are ignored by the hardware */
#define LL_SPI_PRESCALER_MAX               65535U      /*!< Largest SPI_SPBRG */
#define LL_SPI_PRESCALER_DEFAULT           2U          /*!< SPI_SPBRG reset value */
#define LL_SPI_BAUDRATE_MIN_AT             1U          /*!< Lowest baud rate LL_SPI_Init() will look at; the real floor is fPCLK / 65535 */
#define LL_SPI_DATACOUNT_MIN               1U          /*!< Smallest legal SPI_RXDNR / SPI_TXDNR; 0 must not be written */
#define LL_SPI_DATACOUNT_MAX               65535U      /*!< Largest SPI_RXDNR / SPI_TXDNR */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup SPI_LL_Exported_Macros SPI Exported Macros
  * @{
  */

/**
  * @brief  Write @p __VALUE__ to @p __REG__ of @p __INSTANCE__.
  */
#define LL_SPI_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG((__INSTANCE__)->__REG__, (__VALUE__))

/**
  * @brief  Read @p __REG__ of @p __INSTANCE__.
  */
#define LL_SPI_ReadReg(__INSTANCE__, __REG__) READ_REG((__INSTANCE__)->__REG__)

/**
  * @brief  SPI_CCTL.SPILEN encoding of a character length given in bits.
  * @note   The field holds "length - 1".
  * @param  __BITS__ Character length, 1 to 32
  * @retval Value to give to @ref LL_SPI_SetDataWidth()
  */
#define __LL_SPI_DATAWIDTH(__BITS__)       ((((uint32_t)(__BITS__) - 1U) << SPI_CCTL_SPILEN_Pos) & SPI_CCTL_SPILEN_Msk)

/**
  * @brief  Character length in bits from a @ref SPI_LL_EC_DATAWIDTH value.
  * @param  __VALUE__ Register value of CCTL.SPILEN, shifted into place
  * @retval Character length, 1 to 32
  */
#define __LL_SPI_DATAWIDTH_BITS(__VALUE__) ((((uint32_t)(__VALUE__) & SPI_CCTL_SPILEN_Msk) >> SPI_CCTL_SPILEN_Pos) + 1U)

/**
  * @brief  SPI_SPBRG divider that comes closest to @p __BAUDRATE__ without exceeding it.
  * @note   fSCLK = fPCLK / SPBRG. The division is rounded up
  *         so the resulting clock is never faster than asked for. The result is
  *         not clamped: check it against @ref LL_SPI_PRESCALER_MIN and
  *         @ref LL_SPI_PRESCALER_MAX, or let LL_SPI_Init() do it.
  * @param  __PCLKFREQ__ APB clock feeding the instance, in Hz
  * @param  __BAUDRATE__ Wanted SCLK frequency in Hz, must not be 0
  * @retval SPI_SPBRG value
  */
#define __LL_SPI_CALC_PRESCALER(__PCLKFREQ__, __BAUDRATE__) \
  (((uint32_t)(__PCLKFREQ__) + (uint32_t)(__BAUDRATE__) - 1U) / (uint32_t)(__BAUDRATE__))

/**
  * @brief  SCLK frequency a given SPI_SPBRG produces.
  * @note   fSCLK = fPCLK / SPBRG.
  * @param  __PCLKFREQ__  APB clock feeding the instance, in Hz
  * @param  __PRESCALER__ SPI_SPBRG value, 2 to 65535
  * @retval SCLK frequency in Hz, 0 when the divider is 0 or 1
  */
#define __LL_SPI_CALC_BAUDRATE(__PCLKFREQ__, __PRESCALER__) \
  (((uint32_t)(__PRESCALER__) < 2U) ? 0U : ((uint32_t)(__PCLKFREQ__) / (uint32_t)(__PRESCALER__)))

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup SPI_LL_Exported_Functions SPI Exported Functions
  * @{
  */

/** @defgroup SPI_LL_EF_Configuration Configuration
  * @{
  */

/**
  * @brief  Enable the SPI peripheral
  * @note   Most of the block is held in reset while EN is 0;
  *         write the format registers before this.
  * @rmtoll GCTL         EN            LL_SPI_Enable
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_Enable(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->GCTL, SPI_GCTL_EN);
}

/**
  * @brief  Disable the SPI peripheral
  * @note   Both FIFOs lose their contents. Read the
  *         RXFIFO empty and wait for LL_SPI_IsActiveFlag_TXEPT() first - see
  *         the end-of-transfer sequence in the header banner.
  * @rmtoll GCTL         EN            LL_SPI_Disable
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_Disable(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->GCTL, SPI_GCTL_EN);
}

/**
  * @brief  Check whether the SPI peripheral is enabled
  * @rmtoll GCTL         EN            LL_SPI_IsEnabled
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabled(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->GCTL, SPI_GCTL_EN) == SPI_GCTL_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set master or slave mode
  * @note   Writable only while the peripheral is disabled
  *         (GCTL.EN = 0).
  * @rmtoll GCTL         MM            LL_SPI_SetMode
  * @param  SPIx SPI Instance
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_SPI_MODE_SLAVE
  *         @arg @ref LL_SPI_MODE_MASTER
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetMode(SPI_TypeDef *SPIx, uint32_t Mode)
{
  MODIFY_REG(SPIx->GCTL, SPI_GCTL_MM, Mode);
}

/**
  * @brief  Get master or slave mode
  * @rmtoll GCTL         MM            LL_SPI_GetMode
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_MODE_SLAVE
  *         @arg @ref LL_SPI_MODE_MASTER
  */
__STATIC_INLINE uint32_t LL_SPI_GetMode(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->GCTL, SPI_GCTL_MM));
}

/**
  * @brief  Enable the transmitter
  * @note   TXEN = 1 lets characters written to SPI_TXREG leave the block. In
  *         half duplex it also turns the shared line into an output, together
  *         with RXEN = 0 and HALF_DIR = 1.
  * @rmtoll GCTL         TXEN          LL_SPI_EnableTransmitter
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableTransmitter(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->GCTL, SPI_GCTL_TXEN);
}

/**
  * @brief  Disable the transmitter
  * @note   This discards whatever is still in the transmit path: the manual says the TXFIFO and the shift register are emptied and
  *         TXEPT_INTF is raised. Do not use it to pause a transfer.
  * @rmtoll GCTL         TXEN          LL_SPI_DisableTransmitter
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableTransmitter(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->GCTL, SPI_GCTL_TXEN);
}

/**
  * @brief  Check whether the transmitter is enabled
  * @rmtoll GCTL         TXEN          LL_SPI_IsEnabledTransmitter
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledTransmitter(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->GCTL, SPI_GCTL_TXEN) == SPI_GCTL_TXEN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the receiver
  * @note   In master simplex receive this is what starts the SCLK burst, so
  *         SPI_RXDNR must already hold the character count
  *         before this is called.
  * @rmtoll GCTL         RXEN          LL_SPI_EnableReceiver
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableReceiver(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->GCTL, SPI_GCTL_RXEN);
}

/**
  * @brief  Disable the receiver
  * @note   RXEN = 0 flushes the RXFIFO: read the characters
  *         out with LL_SPI_ReceiveData32() first.
  * @rmtoll GCTL         RXEN          LL_SPI_DisableReceiver
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableReceiver(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->GCTL, SPI_GCTL_RXEN);
}

/**
  * @brief  Check whether the receiver is enabled
  * @rmtoll GCTL         RXEN          LL_SPI_IsEnabledReceiver
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledReceiver(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->GCTL, SPI_GCTL_RXEN) == SPI_GCTL_RXEN) ? 1UL : 0UL);
}

/**
  * @brief  Set the transfer direction
  * @note   Writes GCTL.BIDIRMODE and GCTL.HALF_DIR. @ref LL_SPI_FULL_DUPLEX,
  *         @ref LL_SPI_SIMPLEX_TX and @ref LL_SPI_SIMPLEX_RX share one
  *         encoding: a simplex link differs only in TXEN / RXEN and in the pin
  *         multiplexer.
  * @note   The manual's half-duplex flows disable the peripheral before turning
  *         a half-duplex line around, and set TXEN / RXEN to match: the
  *         hardware drives the line only while TXEN = 1 and RXEN = 0.
  * @rmtoll GCTL         BIDIRMODE     LL_SPI_SetTransferDirection\n
  *         GCTL         HALF_DIR      LL_SPI_SetTransferDirection
  * @param  SPIx SPI Instance
  * @param  TransferDirection This parameter can be one of the following values:
  *         @arg @ref LL_SPI_FULL_DUPLEX
  *         @arg @ref LL_SPI_SIMPLEX_TX
  *         @arg @ref LL_SPI_SIMPLEX_RX
  *         @arg @ref LL_SPI_HALF_DUPLEX_RX
  *         @arg @ref LL_SPI_HALF_DUPLEX_TX
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetTransferDirection(SPI_TypeDef *SPIx, uint32_t TransferDirection)
{
  MODIFY_REG(SPIx->GCTL, SPI_GCTL_BIDIRMODE | SPI_GCTL_HALF_DIR, TransferDirection);
}

/**
  * @brief  Get the transfer direction
  * @note   Returns @ref LL_SPI_FULL_DUPLEX for a full-duplex and for both
  *         simplex configurations: they have the same encoding.
  * @rmtoll GCTL         BIDIRMODE     LL_SPI_GetTransferDirection\n
  *         GCTL         HALF_DIR      LL_SPI_GetTransferDirection
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_FULL_DUPLEX
  *         @arg @ref LL_SPI_HALF_DUPLEX_RX
  *         @arg @ref LL_SPI_HALF_DUPLEX_TX
  */
__STATIC_INLINE uint32_t LL_SPI_GetTransferDirection(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->GCTL, SPI_GCTL_BIDIRMODE | SPI_GCTL_HALF_DIR));
}

/**
  * @brief  Set the chip select control mode
  * @note   Hardware control raises NSS during the idle gap after every
  *         character (one SCLK period or more, board-tested) and releases
  *         it at the end of the transfer;
  *         a slave that needs NSS to stay low across a
  *         multi-character frame needs @ref LL_SPI_NSS_SOFT. The bit has no
  *         effect in TI timing, where the pulse is always generated.
  * @rmtoll GCTL         CSN_SEL       LL_SPI_SetNSSMode
  * @param  SPIx SPI Instance
  * @param  NSS This parameter can be one of the following values:
  *         @arg @ref LL_SPI_NSS_SOFT
  *         @arg @ref LL_SPI_NSS_HARD_OUTPUT
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetNSSMode(SPI_TypeDef *SPIx, uint32_t NSS)
{
  MODIFY_REG(SPIx->GCTL, SPI_GCTL_CSN_SEL, NSS);
}

/**
  * @brief  Get the chip select control mode
  * @rmtoll GCTL         CSN_SEL       LL_SPI_GetNSSMode
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_NSS_SOFT
  *         @arg @ref LL_SPI_NSS_HARD_OUTPUT
  */
__STATIC_INLINE uint32_t LL_SPI_GetNSSMode(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->GCTL, SPI_GCTL_CSN_SEL));
}

/**
  * @brief  Drive the chip select outputs
  * @note   SPI_SCSR is active low and master only; only bit 0 is wired.
  *         Deassert only after
  *         LL_SPI_IsActiveFlag_TXEPT() reads 1.
  * @rmtoll SCSR         CS0           LL_SPI_SetSlaveSelectOutput
  * @param  SPIx SPI Instance
  * @param  SlaveSelect This parameter can be one of the following values:
  *         @arg @ref LL_SPI_SLAVE_SELECT_NONE
  *         @arg @ref LL_SPI_SLAVE_SELECT_0
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetSlaveSelectOutput(SPI_TypeDef *SPIx, uint32_t SlaveSelect)
{
  MODIFY_REG(SPIx->SCSR, SPI_SCSR_CS0, SlaveSelect);
}

/**
  * @brief  Get the state of the chip select outputs
  * @rmtoll SCSR         CS0           LL_SPI_GetSlaveSelectOutput
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_SLAVE_SELECT_NONE
  *         @arg @ref LL_SPI_SLAVE_SELECT_0
  */
__STATIC_INLINE uint32_t LL_SPI_GetSlaveSelectOutput(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->SCSR, SPI_SCSR_CS0));
}

/**
  * @brief  Set the frame timing standard
  * @note   TI timing inverts the meaning of CCTL.CKPH
  *         and pulses the chip select for one SCLK period before every
  *         character. Only the single-transfer TI format is supported.
  * @rmtoll CCTL         TI_MOD        LL_SPI_SetStandard
  * @param  SPIx SPI Instance
  * @param  Standard This parameter can be one of the following values:
  *         @arg @ref LL_SPI_STANDARD_MOTOROLA
  *         @arg @ref LL_SPI_STANDARD_TI
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetStandard(SPI_TypeDef *SPIx, uint32_t Standard)
{
  MODIFY_REG(SPIx->CCTL, SPI_CCTL_TI_MOD, Standard);
}

/**
  * @brief  Get the frame timing standard
  * @rmtoll CCTL         TI_MOD        LL_SPI_GetStandard
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_STANDARD_MOTOROLA
  *         @arg @ref LL_SPI_STANDARD_TI
  */
__STATIC_INLINE uint32_t LL_SPI_GetStandard(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->CCTL, SPI_CCTL_TI_MOD));
}

/**
  * @brief  Set the idle level of SCLK
  * @rmtoll CCTL         CKPL          LL_SPI_SetClockPolarity
  * @param  SPIx SPI Instance
  * @param  ClockPolarity This parameter can be one of the following values:
  *         @arg @ref LL_SPI_POLARITY_LOW
  *         @arg @ref LL_SPI_POLARITY_HIGH
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetClockPolarity(SPI_TypeDef *SPIx, uint32_t ClockPolarity)
{
  MODIFY_REG(SPIx->CCTL, SPI_CCTL_CKPL, ClockPolarity);
}

/**
  * @brief  Get the idle level of SCLK
  * @rmtoll CCTL         CKPL          LL_SPI_GetClockPolarity
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_POLARITY_LOW
  *         @arg @ref LL_SPI_POLARITY_HIGH
  */
__STATIC_INLINE uint32_t LL_SPI_GetClockPolarity(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->CCTL, SPI_CCTL_CKPL));
}

/**
  * @brief  Set the sampling edge
  * @note   Motorola timing: @ref LL_SPI_PHASE_1EDGE samples on the first edge
  *         of each character. TI timing swaps the two.
  * @rmtoll CCTL         CKPH          LL_SPI_SetClockPhase
  * @param  SPIx SPI Instance
  * @param  ClockPhase This parameter can be one of the following values:
  *         @arg @ref LL_SPI_PHASE_1EDGE
  *         @arg @ref LL_SPI_PHASE_2EDGE
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetClockPhase(SPI_TypeDef *SPIx, uint32_t ClockPhase)
{
  MODIFY_REG(SPIx->CCTL, SPI_CCTL_CKPH, ClockPhase);
}

/**
  * @brief  Get the sampling edge
  * @rmtoll CCTL         CKPH          LL_SPI_GetClockPhase
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_PHASE_1EDGE
  *         @arg @ref LL_SPI_PHASE_2EDGE
  */
__STATIC_INLINE uint32_t LL_SPI_GetClockPhase(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->CCTL, SPI_CCTL_CKPH));
}

/**
  * @brief  Set polarity and phase in one write, as one of the four Motorola modes
  * @note   The numbering is the one of the manual's Motorola timing table. It only describes
  *         Motorola timing; with @ref LL_SPI_STANDARD_TI the same register
  *         pair means a TI mode of the manual's TI timing table whose number is not the same.
  * @rmtoll CCTL         CKPL          LL_SPI_SetMotorolaMode\n
  *         CCTL         CKPH          LL_SPI_SetMotorolaMode
  * @param  SPIx SPI Instance
  * @param  MotorolaMode This parameter can be one of the following values:
  *         @arg @ref LL_SPI_MOTOROLA_MODE_0
  *         @arg @ref LL_SPI_MOTOROLA_MODE_1
  *         @arg @ref LL_SPI_MOTOROLA_MODE_2
  *         @arg @ref LL_SPI_MOTOROLA_MODE_3
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetMotorolaMode(SPI_TypeDef *SPIx, uint32_t MotorolaMode)
{
  MODIFY_REG(SPIx->CCTL, SPI_CCTL_CKPL | SPI_CCTL_CKPH, MotorolaMode);
}

/**
  * @brief  Get polarity and phase as one of the four Motorola modes
  * @rmtoll CCTL         CKPL          LL_SPI_GetMotorolaMode\n
  *         CCTL         CKPH          LL_SPI_GetMotorolaMode
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_MOTOROLA_MODE_0
  *         @arg @ref LL_SPI_MOTOROLA_MODE_1
  *         @arg @ref LL_SPI_MOTOROLA_MODE_2
  *         @arg @ref LL_SPI_MOTOROLA_MODE_3
  */
__STATIC_INLINE uint32_t LL_SPI_GetMotorolaMode(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->CCTL, SPI_CCTL_CKPL | SPI_CCTL_CKPH));
}

/**
  * @brief  Set the bit order
  * @rmtoll CCTL         LSBFE         LL_SPI_SetTransferBitOrder
  * @param  SPIx SPI Instance
  * @param  BitOrder This parameter can be one of the following values:
  *         @arg @ref LL_SPI_MSB_FIRST
  *         @arg @ref LL_SPI_LSB_FIRST
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetTransferBitOrder(SPI_TypeDef *SPIx, uint32_t BitOrder)
{
  MODIFY_REG(SPIx->CCTL, SPI_CCTL_LSBFE, BitOrder);
}

/**
  * @brief  Get the bit order
  * @rmtoll CCTL         LSBFE         LL_SPI_GetTransferBitOrder
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_MSB_FIRST
  *         @arg @ref LL_SPI_LSB_FIRST
  */
__STATIC_INLINE uint32_t LL_SPI_GetTransferBitOrder(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->CCTL, SPI_CCTL_LSBFE));
}

/**
  * @brief  Set the character length
  * @note   The register holds "length - 1"; the reset value
  *         0x7 is 8 bits. @ref __LL_SPI_DATAWIDTH converts a bit count.
  * @rmtoll CCTL         SPILEN        LL_SPI_SetDataWidth
  * @param  SPIx SPI Instance
  * @param  DataWidth This parameter can be one of the values of @ref SPI_LL_EC_DATAWIDTH,
  *         from @ref LL_SPI_DATAWIDTH_2BIT to @ref LL_SPI_DATAWIDTH_32BIT
  *         (@ref LL_SPI_DATAWIDTH_1BIT gives no SCLK on the board)
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetDataWidth(SPI_TypeDef *SPIx, uint32_t DataWidth)
{
  MODIFY_REG(SPIx->CCTL, SPI_CCTL_SPILEN, DataWidth);
}

/**
  * @brief  Get the character length
  * @rmtoll CCTL         SPILEN        LL_SPI_GetDataWidth
  * @param  SPIx SPI Instance
  * @retval One of the values of @ref SPI_LL_EC_DATAWIDTH; use
  *         @ref __LL_SPI_DATAWIDTH_BITS to turn it into a bit count
  */
__STATIC_INLINE uint32_t LL_SPI_GetDataWidth(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->CCTL, SPI_CCTL_SPILEN));
}

/**
  * @brief  Set the SCLK divider
  * @note   fSCLK = fPCLK / SPBRG, master mode only. Values
  *         0 and 1 are ignored by the hardware, so the
  *         usable range is @ref LL_SPI_PRESCALER_MIN to
  *         @ref LL_SPI_PRESCALER_MAX. @ref __LL_SPI_CALC_PRESCALER computes it
  *         from a wanted frequency.
  * @rmtoll SPBRG        SPBRG         LL_SPI_SetBaudRatePrescaler
  * @param  SPIx SPI Instance
  * @param  Prescaler Value between 2 and 65535
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetBaudRatePrescaler(SPI_TypeDef *SPIx, uint32_t Prescaler)
{
  MODIFY_REG(SPIx->SPBRG, SPI_SPBRG_SPBRG, Prescaler << SPI_SPBRG_SPBRG_Pos);
}

/**
  * @brief  Get the SCLK divider
  * @rmtoll SPBRG        SPBRG         LL_SPI_GetBaudRatePrescaler
  * @param  SPIx SPI Instance
  * @retval Value between 0 and 65535 (2 out of reset)
  */
__STATIC_INLINE uint32_t LL_SPI_GetBaudRatePrescaler(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->SPBRG, SPI_SPBRG_SPBRG) >> SPI_SPBRG_SPBRG_Pos);
}

/**
  * @brief  Set the TXFIFO threshold
  * @note   Picks how much room the TXFIFO must have before TX_INTF and the
  *         transmit DMA burst request are raised.
  * @rmtoll GCTL         TXTLF         LL_SPI_SetTxFIFOThreshold
  * @param  SPIx SPI Instance
  * @param  Threshold This parameter can be one of the following values:
  *         @arg @ref LL_SPI_TX_FIFO_TH_1
  *         @arg @ref LL_SPI_TX_FIFO_TH_4
  *         @arg @ref LL_SPI_TX_FIFO_TH_8
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetTxFIFOThreshold(SPI_TypeDef *SPIx, uint32_t Threshold)
{
  MODIFY_REG(SPIx->GCTL, SPI_GCTL_TXTLF, Threshold);
}

/**
  * @brief  Get the TXFIFO threshold
  * @rmtoll GCTL         TXTLF         LL_SPI_GetTxFIFOThreshold
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_TX_FIFO_TH_1
  *         @arg @ref LL_SPI_TX_FIFO_TH_4
  *         @arg @ref LL_SPI_TX_FIFO_TH_8
  */
__STATIC_INLINE uint32_t LL_SPI_GetTxFIFOThreshold(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->GCTL, SPI_GCTL_TXTLF));
}

/**
  * @brief  Set the RXFIFO threshold
  * @note   Picks how many entries the RXFIFO must hold before RX_INTF and the
  *         receive DMA burst request are raised.
  * @rmtoll GCTL         RXTLF         LL_SPI_SetRxFIFOThreshold
  * @param  SPIx SPI Instance
  * @param  Threshold This parameter can be one of the following values:
  *         @arg @ref LL_SPI_RX_FIFO_TH_1
  *         @arg @ref LL_SPI_RX_FIFO_TH_4
  *         @arg @ref LL_SPI_RX_FIFO_TH_8
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetRxFIFOThreshold(SPI_TypeDef *SPIx, uint32_t Threshold)
{
  MODIFY_REG(SPIx->GCTL, SPI_GCTL_RXTLF, Threshold);
}

/**
  * @brief  Get the RXFIFO threshold
  * @rmtoll GCTL         RXTLF         LL_SPI_GetRxFIFOThreshold
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_RX_FIFO_TH_1
  *         @arg @ref LL_SPI_RX_FIFO_TH_4
  *         @arg @ref LL_SPI_RX_FIFO_TH_8
  */
__STATIC_INLINE uint32_t LL_SPI_GetRxFIFOThreshold(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->GCTL, SPI_GCTL_RXTLF));
}

/**
  * @brief  Enable transmit character stitching
  * @note   Several short characters then share one TXFIFO entry: 4 per word
  *         for a length of 1..8 bit, 2 per word for 9..16 bit, 1 per word for
  *         17..32 bit, the first character in the least significant bits.
  *         SPI_TXDNR then has to hold the number of
  *         unstitched characters.
  * @rmtoll CCTL         TX_STITCH     LL_SPI_EnableTxStitch
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableTxStitch(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->CCTL, SPI_CCTL_TX_STITCH);
}

/**
  * @brief  Disable transmit character stitching
  * @rmtoll CCTL         TX_STITCH     LL_SPI_DisableTxStitch
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableTxStitch(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->CCTL, SPI_CCTL_TX_STITCH);
}

/**
  * @brief  Check whether transmit character stitching is enabled
  * @rmtoll CCTL         TX_STITCH     LL_SPI_IsEnabledTxStitch
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledTxStitch(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->CCTL, SPI_CCTL_TX_STITCH) == SPI_CCTL_TX_STITCH) ? 1UL : 0UL);
}

/**
  * @brief  Enable receive character stitching
  * @note   Same packing as the transmit side; SPI_RXDNR
  *         then has to hold the number of unstitched characters.
  * @rmtoll CCTL         RX_STITCH     LL_SPI_EnableRxStitch
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableRxStitch(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->CCTL, SPI_CCTL_RX_STITCH);
}

/**
  * @brief  Disable receive character stitching
  * @rmtoll CCTL         RX_STITCH     LL_SPI_DisableRxStitch
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableRxStitch(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->CCTL, SPI_CCTL_RX_STITCH);
}

/**
  * @brief  Check whether receive character stitching is enabled
  * @rmtoll CCTL         RX_STITCH     LL_SPI_IsEnabledRxStitch
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledRxStitch(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->CCTL, SPI_CCTL_RX_STITCH) == SPI_CCTL_RX_STITCH) ? 1UL : 0UL);
}

/**
  * @brief  Set the slave transmit phase
  * @warning The manual makes this mandatory, not cosmetic: when
  *         2 * fSCLK <= fPCLK < 3 * fSCLK the bit must be written 1
  *         (@ref LL_SPI_SLAVE_TX_EDGE_PCLK); when fPCLK >= 3 * fSCLK it should
  *         be 0. A slave configured the wrong way shifts its output by an edge.
  * @rmtoll CCTL         TXEDGE        LL_SPI_SetSlaveTransmitEdge
  * @param  SPIx SPI Instance
  * @param  Edge This parameter can be one of the following values:
  *         @arg @ref LL_SPI_SLAVE_TX_EDGE_SCLK
  *         @arg @ref LL_SPI_SLAVE_TX_EDGE_PCLK
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetSlaveTransmitEdge(SPI_TypeDef *SPIx, uint32_t Edge)
{
  MODIFY_REG(SPIx->CCTL, SPI_CCTL_TXEDGE, Edge);
}

/**
  * @brief  Get the slave transmit phase
  * @rmtoll CCTL         TXEDGE        LL_SPI_GetSlaveTransmitEdge
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_SLAVE_TX_EDGE_SCLK
  *         @arg @ref LL_SPI_SLAVE_TX_EDGE_PCLK
  */
__STATIC_INLINE uint32_t LL_SPI_GetSlaveTransmitEdge(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->CCTL, SPI_CCTL_TXEDGE));
}

/**
  * @brief  Set the master sampling phase
  * @note   Master mode only. The delayed setting buys half
  *         a bit time of slave turnaround on a long or heavily loaded link.
  * @rmtoll CCTL         RXEDGE        LL_SPI_SetMasterReceiveEdge
  * @param  SPIx SPI Instance
  * @param  Edge This parameter can be one of the following values:
  *         @arg @ref LL_SPI_MASTER_RX_EDGE_NORMAL
  *         @arg @ref LL_SPI_MASTER_RX_EDGE_DELAYED
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetMasterReceiveEdge(SPI_TypeDef *SPIx, uint32_t Edge)
{
  MODIFY_REG(SPIx->CCTL, SPI_CCTL_RXEDGE, Edge);
}

/**
  * @brief  Get the master sampling phase
  * @rmtoll CCTL         RXEDGE        LL_SPI_GetMasterReceiveEdge
  * @param  SPIx SPI Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SPI_MASTER_RX_EDGE_NORMAL
  *         @arg @ref LL_SPI_MASTER_RX_EDGE_DELAYED
  */
__STATIC_INLINE uint32_t LL_SPI_GetMasterReceiveEdge(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->CCTL, SPI_CCTL_RXEDGE));
}

/**
  * @brief  Set the number of characters of the next receive
  * @note   Unstitched character count. It shapes the SCLK
  *         burst of a master simplex receive, so it must be right there; in
  *         the other directions it only feeds RXMATCH_INTF and is evaluated
  *         only while receive stitching is on. 0 must not be written.
  * @rmtoll RXDNR        RXDNR         LL_SPI_SetReceiveDataCount
  * @param  SPIx SPI Instance
  * @param  Count Value between 1 and 65535
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetReceiveDataCount(SPI_TypeDef *SPIx, uint32_t Count)
{
  MODIFY_REG(SPIx->RXDNR, SPI_RXDNR_RXDNR, Count << SPI_RXDNR_RXDNR_Pos);
}

/**
  * @brief  Get the number of characters of the next receive
  * @rmtoll RXDNR        RXDNR         LL_SPI_GetReceiveDataCount
  * @param  SPIx SPI Instance
  * @retval Value between 0 and 65535 (1 out of reset)
  */
__STATIC_INLINE uint32_t LL_SPI_GetReceiveDataCount(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->RXDNR, SPI_RXDNR_RXDNR) >> SPI_RXDNR_RXDNR_Pos);
}

/**
  * @brief  Set the number of characters of the next transmit
  * @note   Unstitched character count; only evaluated
  *         while transmit stitching is on, and only feeds TXMATCH_INTF.
  *         0 must not be written.
  * @rmtoll TXDNR        TXDNR         LL_SPI_SetTransmitDataCount
  * @param  SPIx SPI Instance
  * @param  Count Value between 1 and 65535
  * @retval None
  */
__STATIC_INLINE void LL_SPI_SetTransmitDataCount(SPI_TypeDef *SPIx, uint32_t Count)
{
  MODIFY_REG(SPIx->TXDNR, SPI_TXDNR_TXDNR, Count << SPI_TXDNR_TXDNR_Pos);
}

/**
  * @brief  Get the number of characters of the next transmit
  * @rmtoll TXDNR        TXDNR         LL_SPI_GetTransmitDataCount
  * @param  SPIx SPI Instance
  * @retval Value between 0 and 65535 (1 out of reset)
  */
__STATIC_INLINE uint32_t LL_SPI_GetTransmitDataCount(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->TXDNR, SPI_TXDNR_TXDNR) >> SPI_TXDNR_TXDNR_Pos);
}

/**
  * @}
  */

/** @defgroup SPI_LL_EF_DMA_Management DMA management
  * @{
  */

/**
  * @brief  Hand the FIFOs to the DMA
  * @note   GCTL.DMAMODE selects who moves the data: 0 is the CPU, 1 is the DMA.
  *         It does not start anything by itself - the DMA
  *         channel still has to be configured and enabled.
  * @rmtoll GCTL         DMAMODE       LL_SPI_EnableDMAReq
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableDMAReq(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->GCTL, SPI_GCTL_DMAMODE);
}

/**
  * @brief  Give the FIFOs back to the CPU
  * @rmtoll GCTL         DMAMODE       LL_SPI_DisableDMAReq
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableDMAReq(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->GCTL, SPI_GCTL_DMAMODE);
}

/**
  * @brief  Check whether the FIFOs are served by the DMA
  * @rmtoll GCTL         DMAMODE       LL_SPI_IsEnabledDMAReq
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledDMAReq(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->GCTL, SPI_GCTL_DMAMODE) == SPI_GCTL_DMAMODE) ? 1UL : 0UL);
}

/**
  * @brief  Get the address of SPI_TXREG, the destination of a transmit DMA channel
  * @note   Handshake numbers: SPI1_TX is DMA2 3 or 5, SPI2_TX is DMA1 4,
  *         SPI3_TX is DMA1 5 or 7, SPI4_TX is DMA2 9. A FIFO entry is 32 bits, so the DMA transfer width on
  *         this side must be 32 bit.
  * @rmtoll TXREG        TXREG         LL_SPI_DMA_GetTransmitRegAddr
  * @param  SPIx SPI Instance
  * @retval Address of the transmit data register
  */
__STATIC_INLINE uint32_t LL_SPI_DMA_GetTransmitRegAddr(SPI_TypeDef *SPIx)
{
  return (uint32_t)(uintptr_t)&(SPIx->TXREG);
}

/**
  * @brief  Get the address of SPI_RXREG, the source of a receive DMA channel
  * @note   Handshake numbers: SPI1_RX is DMA2 0 or 2, SPI2_RX is DMA1 3,
  *         SPI3_RX is DMA1 0 or 2, SPI4_RX is DMA2 8. A FIFO entry is 32 bits, so the DMA transfer width on
  *         this side must be 32 bit.
  * @rmtoll RXREG        RXREG         LL_SPI_DMA_GetReceiveRegAddr
  * @param  SPIx SPI Instance
  * @retval Address of the receive data register
  */
__STATIC_INLINE uint32_t LL_SPI_DMA_GetReceiveRegAddr(SPI_TypeDef *SPIx)
{
  return (uint32_t)(uintptr_t)&(SPIx->RXREG);
}

/**
  * @}
  */

/** @defgroup SPI_LL_EF_Data_Management Data management
  * @{
  */

/**
  * @brief  Push a character into the TXFIFO
  * @note   Only the low SPILEN + 1 bits are sent, unless character stitching
  *         packs several characters into the word.
  *         Check LL_SPI_IsActiveFlag_TXFULL() first: a write to a full TXFIFO
  *         is lost.
  * @rmtoll TXREG        TXREG         LL_SPI_TransmitData32
  * @param  SPIx SPI Instance
  * @param  TxData Value between 0 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_SPI_TransmitData32(SPI_TypeDef *SPIx, uint32_t TxData)
{
  WRITE_REG(SPIx->TXREG, TxData);
}

/**
  * @brief  Push a character of at most 16 bits into the TXFIFO
  * @rmtoll TXREG        TXREG         LL_SPI_TransmitData16
  * @param  SPIx SPI Instance
  * @param  TxData Value between 0 and 0xFFFF
  * @retval None
  */
__STATIC_INLINE void LL_SPI_TransmitData16(SPI_TypeDef *SPIx, uint16_t TxData)
{
  WRITE_REG(SPIx->TXREG, (uint32_t)TxData);
}

/**
  * @brief  Push a character of at most 8 bits into the TXFIFO
  * @rmtoll TXREG        TXREG         LL_SPI_TransmitData8
  * @param  SPIx SPI Instance
  * @param  TxData Value between 0 and 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_SPI_TransmitData8(SPI_TypeDef *SPIx, uint8_t TxData)
{
  WRITE_REG(SPIx->TXREG, (uint32_t)TxData);
}

/**
  * @brief  Pop a character from the RXFIFO
  * @note   The read is destructive: it removes one entry from the RXFIFO and
  *         is what clears CSTAT.RXAVL. Call it only after
  *         LL_SPI_IsActiveFlag_RXAVL() reads 1.
  * @rmtoll RXREG        RXREG         LL_SPI_ReceiveData32
  * @param  SPIx SPI Instance
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_SPI_ReceiveData32(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_REG(SPIx->RXREG));
}

/**
  * @brief  Pop a character from the RXFIFO and keep its low 16 bits
  * @note   The read is destructive, exactly like LL_SPI_ReceiveData32().
  * @rmtoll RXREG        RXREG         LL_SPI_ReceiveData16
  * @param  SPIx SPI Instance
  * @retval Value between 0 and 0xFFFF
  */
__STATIC_INLINE uint16_t LL_SPI_ReceiveData16(const SPI_TypeDef *SPIx)
{
  return (uint16_t)(READ_REG(SPIx->RXREG) & 0xFFFFU);
}

/**
  * @brief  Pop a character from the RXFIFO and keep its low 8 bits
  * @note   The read is destructive, exactly like LL_SPI_ReceiveData32().
  * @rmtoll RXREG        RXREG         LL_SPI_ReceiveData8
  * @param  SPIx SPI Instance
  * @retval Value between 0 and 0xFF
  */
__STATIC_INLINE uint8_t LL_SPI_ReceiveData8(const SPI_TypeDef *SPIx)
{
  return (uint8_t)(READ_REG(SPIx->RXREG) & 0xFFU);
}

/**
  * @}
  */

/** @defgroup SPI_LL_EF_FLAG_Management FLAG management
  * @{
  */

/**
  * @brief  Check whether the transmitter has run empty
  * @note   SPI_CSTAT[0] is 1 when the TXFIFO *and* the transmit shift register
  *         are empty. This is the bus-idle test to make
  *         before releasing the chip select or disabling the peripheral
  *         (see step 4 of the manual's master flow). It reads 1 out of reset, so make sure
  *         a character has actually been written before waiting on it.
  * @rmtoll CSTAT        TXEPT         LL_SPI_IsActiveFlag_TXEPT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_TXEPT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->CSTAT, SPI_CSTAT_TXEPT) == SPI_CSTAT_TXEPT) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the RXFIFO holds a complete word
  * @note   Cleared by reading SPI_RXREG until the RXFIFO is empty; there is no
  *         clear bit.
  * @rmtoll CSTAT        RXAVL         LL_SPI_IsActiveFlag_RXAVL
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_RXAVL(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->CSTAT, SPI_CSTAT_RXAVL) == SPI_CSTAT_RXAVL) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the TXFIFO is full
  * @note   A write to SPI_TXREG while this is 1 is lost. It says nothing about
  *         the shift register: it is not an end-of-transfer test.
  * @rmtoll CSTAT        TXFULL        LL_SPI_IsActiveFlag_TXFULL
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_TXFULL(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->CSTAT, SPI_CSTAT_TXFULL) == SPI_CSTAT_TXFULL) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the RXFIFO holds at least four words
  * @rmtoll CSTAT        RXAVL_4BYTE   LL_SPI_IsActiveFlag_RXAVL4BYTE
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_RXAVL4BYTE(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->CSTAT, SPI_CSTAT_RXAVL_4BYTE) == SPI_CSTAT_RXAVL_4BYTE) ? 1UL : 0UL);
}

/**
  * @brief  Read SPI_CSTAT in one go
  * @rmtoll CSTAT        -             LL_SPI_GetStatusFlags
  * @param  SPIx SPI Instance
  * @retval A combination of @ref SPI_LL_EC_STATUS values
  */
__STATIC_INLINE uint32_t LL_SPI_GetStatusFlags(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->CSTAT, SPI_CSTAT_ALL));
}

/**
  * @brief  Check the raw TXFIFO-space flag
  * @note   A level, not an event: it comes back as soon as the TXFIFO is at
  *         its threshold again.
  * @rmtoll INTSTAT      TX_INTF       LL_SPI_IsActiveFlag_TX_INT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_TX_INT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTSTAT, SPI_INTSTAT_TX_INTF) == SPI_INTSTAT_TX_INTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw RXFIFO-data flag
  * @note   A level, not an event, like TX_INTF.
  * @rmtoll INTSTAT      RX_INTF       LL_SPI_IsActiveFlag_RX_INT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_RX_INT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTSTAT, SPI_INTSTAT_RX_INTF) == SPI_INTSTAT_RX_INTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw slave underrun flag
  * @note   Raised when a slave is clocked while its transmitter is idle.
  * @rmtoll INTSTAT      UNDERRUN_INTF LL_SPI_IsActiveFlag_UNDERRUN_INT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_UNDERRUN_INT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTSTAT, SPI_INTSTAT_UNDERRUN_INTF) == SPI_INTSTAT_UNDERRUN_INTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw receiver overrun flag
  * @note   The character that arrived while the RXFIFO was full is gone; the
  *         ones already in the FIFO are not.
  * @rmtoll INTSTAT      RXOERR_INTF   LL_SPI_IsActiveFlag_RXOERR_INT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_RXOERR_INT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTSTAT, SPI_INTSTAT_RXOERR_INTF) == SPI_INTSTAT_RXOERR_INTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw receive-count-reached flag
  * @note   Raised in master simplex receive, slave simplex receive and slave
  *         duplex only.
  * @rmtoll INTSTAT      RXMATCH_INTF  LL_SPI_IsActiveFlag_RXMATCH_INT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_RXMATCH_INT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTSTAT, SPI_INTSTAT_RXMATCH_INTF) == SPI_INTSTAT_RXMATCH_INTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw RXFIFO-full flag
  * @rmtoll INTSTAT      RXFIFO_FULL_INTF LL_SPI_IsActiveFlag_RXFIFO_FULL_INT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_RXFIFO_FULL_INT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTSTAT, SPI_INTSTAT_RXFIFO_FULL_INTF) == SPI_INTSTAT_RXFIFO_FULL_INTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw transmitter-empty flag
  * @note   Latched version of CSTAT.TXEPT, and the other half of the
  *         end-of-transfer test in step 4 of the manual's master flow. It is also
  *         raised when disabling the transmitter flushes the transmit path.
  * @rmtoll INTSTAT      TXEPT_INTF    LL_SPI_IsActiveFlag_TXEPT_INT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_TXEPT_INT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTSTAT, SPI_INTSTAT_TXEPT_INTF) == SPI_INTSTAT_TXEPT_INTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw transmit-count-reached flag
  * @note   Raised in master simplex transmit, master duplex and slave simplex
  *         transmit only.
  * @rmtoll INTSTAT      TXMATCH_INTF  LL_SPI_IsActiveFlag_TXMATCH_INT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_TXMATCH_INT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTSTAT, SPI_INTSTAT_TXMATCH_INTF) == SPI_INTSTAT_TXMATCH_INTF) ? 1UL : 0UL);
}

/**
  * @brief  Read SPI_INTSTAT in one go
  * @note   Raw status: bits are set whether or not SPI_INTEN allows the
  *         interrupt.
  * @rmtoll INTSTAT      -             LL_SPI_GetFlags
  * @param  SPIx SPI Instance
  * @retval A combination of @ref SPI_LL_EC_GET_FLAG values
  */
__STATIC_INLINE uint32_t LL_SPI_GetFlags(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->INTSTAT, SPI_INTSTAT_ALL));
}

/**
  * @brief  Check the masked TXFIFO-space flag
  * @rmtoll MINTSTAT     TX_MINTF      LL_SPI_IsActiveFlag_TX_MINT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_TX_MINT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->MINTSTAT, SPI_MINTSTAT_TX_MINTF) == SPI_MINTSTAT_TX_MINTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked RXFIFO-data flag
  * @rmtoll MINTSTAT     RX_MINTF      LL_SPI_IsActiveFlag_RX_MINT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_RX_MINT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->MINTSTAT, SPI_MINTSTAT_RX_MINTF) == SPI_MINTSTAT_RX_MINTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked slave underrun flag
  * @rmtoll MINTSTAT     UNDERRUN_MINTF LL_SPI_IsActiveFlag_UNDERRUN_MINT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_UNDERRUN_MINT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->MINTSTAT, SPI_MINTSTAT_UNDERRUN_MINTF) == SPI_MINTSTAT_UNDERRUN_MINTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked receiver overrun flag
  * @rmtoll MINTSTAT     RXOERR_MINTF  LL_SPI_IsActiveFlag_RXOERR_MINT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_RXOERR_MINT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->MINTSTAT, SPI_MINTSTAT_RXOERR_MINTF) == SPI_MINTSTAT_RXOERR_MINTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked receive-count-reached flag
  * @rmtoll MINTSTAT     RXMATCH_MINTF LL_SPI_IsActiveFlag_RXMATCH_MINT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_RXMATCH_MINT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->MINTSTAT, SPI_MINTSTAT_RXMATCH_MINTF) == SPI_MINTSTAT_RXMATCH_MINTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked RXFIFO-full flag
  * @rmtoll MINTSTAT     RXFIFO_FULL_MINTF LL_SPI_IsActiveFlag_RXFIFO_FULL_MINT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_RXFIFO_FULL_MINT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->MINTSTAT, SPI_MINTSTAT_RXFIFO_FULL_MINTF) == SPI_MINTSTAT_RXFIFO_FULL_MINTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked transmitter-empty flag
  * @rmtoll MINTSTAT     TXEPT_MINTF   LL_SPI_IsActiveFlag_TXEPT_MINT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_TXEPT_MINT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->MINTSTAT, SPI_MINTSTAT_TXEPT_MINTF) == SPI_MINTSTAT_TXEPT_MINTF) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked transmit-count-reached flag
  * @rmtoll MINTSTAT     TXMATCH_MINTF LL_SPI_IsActiveFlag_TXMATCH_MINT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsActiveFlag_TXMATCH_MINT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->MINTSTAT, SPI_MINTSTAT_TXMATCH_MINTF) == SPI_MINTSTAT_TXMATCH_MINTF) ? 1UL : 0UL);
}

/**
  * @brief  Read SPI_MINTSTAT in one go
  * @note   This is the register the manual's interrupt handlers read to find
  *         out what happened: it only shows
  *         sources that SPI_INTEN has armed.
  * @rmtoll MINTSTAT     -             LL_SPI_GetMaskedFlags
  * @param  SPIx SPI Instance
  * @retval A combination of @ref SPI_LL_EC_GET_MFLAG values
  */
__STATIC_INLINE uint32_t LL_SPI_GetMaskedFlags(const SPI_TypeDef *SPIx)
{
  return (uint32_t)(READ_BIT(SPIx->MINTSTAT, SPI_MINTSTAT_ALL));
}

/**
  * @brief  Clear the TXFIFO-space flag
  * @note   Pointless while the TXFIFO is still at its threshold: the flag is a
  *         level and comes straight back.
  * @rmtoll INTCLR       TXICLR        LL_SPI_ClearFlag_TX
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_ClearFlag_TX(SPI_TypeDef *SPIx)
{
  WRITE_REG(SPIx->INTCLR, SPI_INTCLR_TXICLR);
}

/**
  * @brief  Clear the RXFIFO-data flag
  * @note   Pointless while the RXFIFO is still at its threshold; read
  *         SPI_RXREG instead.
  * @rmtoll INTCLR       RXICLR        LL_SPI_ClearFlag_RX
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_ClearFlag_RX(SPI_TypeDef *SPIx)
{
  WRITE_REG(SPIx->INTCLR, SPI_INTCLR_RXICLR);
}

/**
  * @brief  Clear the slave underrun flag
  * @rmtoll INTCLR       UNDERRUNCLR   LL_SPI_ClearFlag_UNDERRUN
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_ClearFlag_UNDERRUN(SPI_TypeDef *SPIx)
{
  WRITE_REG(SPIx->INTCLR, SPI_INTCLR_UNDERRUNCLR);
}

/**
  * @brief  Clear the receiver overrun flag
  * @rmtoll INTCLR       RXOERRCLR     LL_SPI_ClearFlag_RXOERR
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_ClearFlag_RXOERR(SPI_TypeDef *SPIx)
{
  WRITE_REG(SPIx->INTCLR, SPI_INTCLR_RXOERRCLR);
}

/**
  * @brief  Clear the receive-count-reached flag
  * @rmtoll INTCLR       RXMATCHCLR    LL_SPI_ClearFlag_RXMATCH
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_ClearFlag_RXMATCH(SPI_TypeDef *SPIx)
{
  WRITE_REG(SPIx->INTCLR, SPI_INTCLR_RXMATCHCLR);
}

/**
  * @brief  Clear the RXFIFO-full flag
  * @rmtoll INTCLR       RXFIFO_FULL_ICLR LL_SPI_ClearFlag_RXFIFO_FULL
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_ClearFlag_RXFIFO_FULL(SPI_TypeDef *SPIx)
{
  WRITE_REG(SPIx->INTCLR, SPI_INTCLR_RXFIFO_FULL_ICLR);
}

/**
  * @brief  Clear the transmitter-empty flag
  * @note   Clears the latched SPI_INTSTAT[6] only. The live CSTAT.TXEPT bit
  *         has no clear and stays 1 while the transmitter is idle.
  * @rmtoll INTCLR       TXEPT_ICLR    LL_SPI_ClearFlag_TXEPT
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_ClearFlag_TXEPT(SPI_TypeDef *SPIx)
{
  WRITE_REG(SPIx->INTCLR, SPI_INTCLR_TXEPT_ICLR);
}

/**
  * @brief  Clear the transmit-count-reached flag
  * @rmtoll INTCLR       TXMATCHCLR    LL_SPI_ClearFlag_TXMATCH
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_ClearFlag_TXMATCH(SPI_TypeDef *SPIx)
{
  WRITE_REG(SPIx->INTCLR, SPI_INTCLR_TXMATCHCLR);
}

/**
  * @brief  Clear every flag of SPI_INTSTAT and SPI_MINTSTAT at once
  * @note   This is the 0xFF that the manual's master flow writes to SPI_INTCLR during
  *         configuration.
  * @rmtoll INTCLR       TXICLR        LL_SPI_ClearFlag_ALL\n
  *         INTCLR       RXICLR        LL_SPI_ClearFlag_ALL\n
  *         INTCLR       UNDERRUNCLR   LL_SPI_ClearFlag_ALL\n
  *         INTCLR       RXOERRCLR     LL_SPI_ClearFlag_ALL\n
  *         INTCLR       RXMATCHCLR    LL_SPI_ClearFlag_ALL\n
  *         INTCLR       RXFIFO_FULL_ICLR LL_SPI_ClearFlag_ALL\n
  *         INTCLR       TXEPT_ICLR    LL_SPI_ClearFlag_ALL\n
  *         INTCLR       TXMATCHCLR    LL_SPI_ClearFlag_ALL
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_ClearFlag_ALL(SPI_TypeDef *SPIx)
{
  WRITE_REG(SPIx->INTCLR, SPI_INTCLR_ALL);
}

/**
  * @}
  */

/** @defgroup SPI_LL_EF_IT_Management IT management
  * @{
  */

/**
  * @brief  Open the global interrupt gate
  * @note   GCTL.INT_EN must be 1 as well as the SPI_INTEN bit of the source
  *         before anything reaches the NVIC. Neither bit
  *         stops SPI_INTSTAT from being updated.
  * @rmtoll GCTL         INT_EN        LL_SPI_EnableIT_GLOBAL
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableIT_GLOBAL(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->GCTL, SPI_GCTL_INT_EN);
}

/**
  * @brief  Close the global interrupt gate
  * @rmtoll GCTL         INT_EN        LL_SPI_DisableIT_GLOBAL
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableIT_GLOBAL(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->GCTL, SPI_GCTL_INT_EN);
}

/**
  * @brief  Check whether the global interrupt gate is open
  * @rmtoll GCTL         INT_EN        LL_SPI_IsEnabledIT_GLOBAL
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledIT_GLOBAL(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->GCTL, SPI_GCTL_INT_EN) == SPI_GCTL_INT_EN) ? 1UL : 0UL);
}

/**
  * @brief  Arm the TXFIFO-space interrupt
  * @rmtoll INTEN        TXIEN         LL_SPI_EnableIT_TX
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableIT_TX(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->INTEN, SPI_INTEN_TXIEN);
}

/**
  * @brief  Mask the TXFIFO-space interrupt
  * @rmtoll INTEN        TXIEN         LL_SPI_DisableIT_TX
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableIT_TX(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->INTEN, SPI_INTEN_TXIEN);
}

/**
  * @brief  Check whether the TXFIFO-space interrupt is armed
  * @rmtoll INTEN        TXIEN         LL_SPI_IsEnabledIT_TX
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledIT_TX(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTEN, SPI_INTEN_TXIEN) == SPI_INTEN_TXIEN) ? 1UL : 0UL);
}

/**
  * @brief  Arm the RXFIFO-data interrupt
  * @rmtoll INTEN        RXIEN         LL_SPI_EnableIT_RX
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableIT_RX(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->INTEN, SPI_INTEN_RXIEN);
}

/**
  * @brief  Mask the RXFIFO-data interrupt
  * @rmtoll INTEN        RXIEN         LL_SPI_DisableIT_RX
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableIT_RX(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->INTEN, SPI_INTEN_RXIEN);
}

/**
  * @brief  Check whether the RXFIFO-data interrupt is armed
  * @rmtoll INTEN        RXIEN         LL_SPI_IsEnabledIT_RX
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledIT_RX(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTEN, SPI_INTEN_RXIEN) == SPI_INTEN_RXIEN) ? 1UL : 0UL);
}

/**
  * @brief  Arm the slave underrun interrupt
  * @rmtoll INTEN        UNDERRUNEN    LL_SPI_EnableIT_UNDERRUN
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableIT_UNDERRUN(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->INTEN, SPI_INTEN_UNDERRUNEN);
}

/**
  * @brief  Mask the slave underrun interrupt
  * @rmtoll INTEN        UNDERRUNEN    LL_SPI_DisableIT_UNDERRUN
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableIT_UNDERRUN(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->INTEN, SPI_INTEN_UNDERRUNEN);
}

/**
  * @brief  Check whether the slave underrun interrupt is armed
  * @rmtoll INTEN        UNDERRUNEN    LL_SPI_IsEnabledIT_UNDERRUN
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledIT_UNDERRUN(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTEN, SPI_INTEN_UNDERRUNEN) == SPI_INTEN_UNDERRUNEN) ? 1UL : 0UL);
}

/**
  * @brief  Arm the receiver overrun interrupt
  * @rmtoll INTEN        RXOERREN      LL_SPI_EnableIT_RXOERR
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableIT_RXOERR(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->INTEN, SPI_INTEN_RXOERREN);
}

/**
  * @brief  Mask the receiver overrun interrupt
  * @rmtoll INTEN        RXOERREN      LL_SPI_DisableIT_RXOERR
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableIT_RXOERR(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->INTEN, SPI_INTEN_RXOERREN);
}

/**
  * @brief  Check whether the receiver overrun interrupt is armed
  * @rmtoll INTEN        RXOERREN      LL_SPI_IsEnabledIT_RXOERR
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledIT_RXOERR(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTEN, SPI_INTEN_RXOERREN) == SPI_INTEN_RXOERREN) ? 1UL : 0UL);
}

/**
  * @brief  Arm the receive-count-reached interrupt
  * @rmtoll INTEN        RXMATCHEN     LL_SPI_EnableIT_RXMATCH
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableIT_RXMATCH(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->INTEN, SPI_INTEN_RXMATCHEN);
}

/**
  * @brief  Mask the receive-count-reached interrupt
  * @rmtoll INTEN        RXMATCHEN     LL_SPI_DisableIT_RXMATCH
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableIT_RXMATCH(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->INTEN, SPI_INTEN_RXMATCHEN);
}

/**
  * @brief  Check whether the receive-count-reached interrupt is armed
  * @rmtoll INTEN        RXMATCHEN     LL_SPI_IsEnabledIT_RXMATCH
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledIT_RXMATCH(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTEN, SPI_INTEN_RXMATCHEN) == SPI_INTEN_RXMATCHEN) ? 1UL : 0UL);
}

/**
  * @brief  Arm the RXFIFO-full interrupt
  * @rmtoll INTEN        RXFIFO_FULL_IEN LL_SPI_EnableIT_RXFIFO_FULL
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableIT_RXFIFO_FULL(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->INTEN, SPI_INTEN_RXFIFO_FULL_IEN);
}

/**
  * @brief  Mask the RXFIFO-full interrupt
  * @rmtoll INTEN        RXFIFO_FULL_IEN LL_SPI_DisableIT_RXFIFO_FULL
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableIT_RXFIFO_FULL(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->INTEN, SPI_INTEN_RXFIFO_FULL_IEN);
}

/**
  * @brief  Check whether the RXFIFO-full interrupt is armed
  * @rmtoll INTEN        RXFIFO_FULL_IEN LL_SPI_IsEnabledIT_RXFIFO_FULL
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledIT_RXFIFO_FULL(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTEN, SPI_INTEN_RXFIFO_FULL_IEN) == SPI_INTEN_RXFIFO_FULL_IEN) ? 1UL : 0UL);
}

/**
  * @brief  Arm the transmitter-empty interrupt
  * @rmtoll INTEN        TXEPT_IEN     LL_SPI_EnableIT_TXEPT
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableIT_TXEPT(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->INTEN, SPI_INTEN_TXEPT_IEN);
}

/**
  * @brief  Mask the transmitter-empty interrupt
  * @rmtoll INTEN        TXEPT_IEN     LL_SPI_DisableIT_TXEPT
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableIT_TXEPT(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->INTEN, SPI_INTEN_TXEPT_IEN);
}

/**
  * @brief  Check whether the transmitter-empty interrupt is armed
  * @rmtoll INTEN        TXEPT_IEN     LL_SPI_IsEnabledIT_TXEPT
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledIT_TXEPT(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTEN, SPI_INTEN_TXEPT_IEN) == SPI_INTEN_TXEPT_IEN) ? 1UL : 0UL);
}

/**
  * @brief  Arm the transmit-count-reached interrupt
  * @rmtoll INTEN        TXMATCHEN     LL_SPI_EnableIT_TXMATCH
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_EnableIT_TXMATCH(SPI_TypeDef *SPIx)
{
  SET_BIT(SPIx->INTEN, SPI_INTEN_TXMATCHEN);
}

/**
  * @brief  Mask the transmit-count-reached interrupt
  * @rmtoll INTEN        TXMATCHEN     LL_SPI_DisableIT_TXMATCH
  * @param  SPIx SPI Instance
  * @retval None
  */
__STATIC_INLINE void LL_SPI_DisableIT_TXMATCH(SPI_TypeDef *SPIx)
{
  CLEAR_BIT(SPIx->INTEN, SPI_INTEN_TXMATCHEN);
}

/**
  * @brief  Check whether the transmit-count-reached interrupt is armed
  * @rmtoll INTEN        TXMATCHEN     LL_SPI_IsEnabledIT_TXMATCH
  * @param  SPIx SPI Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_SPI_IsEnabledIT_TXMATCH(const SPI_TypeDef *SPIx)
{
  return ((READ_BIT(SPIx->INTEN, SPI_INTEN_TXMATCHEN) == SPI_INTEN_TXMATCHEN) ? 1UL : 0UL);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup SPI_LL_EF_Init Initialization and de-initialization functions
  * @{
  */
ErrorStatus LL_SPI_Init(SPI_TypeDef *SPIx, const LL_SPI_InitTypeDef *SPI_InitStruct);
ErrorStatus LL_SPI_DeInit(SPI_TypeDef *SPIx);
void        LL_SPI_StructInit(LL_SPI_InitTypeDef *SPI_InitStruct);
uint32_t    LL_SPI_GetPeriphClockFreq(const SPI_TypeDef *SPIx);
uint32_t    LL_SPI_GetClockFrequency(const SPI_TypeDef *SPIx);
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

#endif /* defined (SPI1) || defined (SPI2) || defined (SPI3) || defined (SPI4) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_SPI_H */
