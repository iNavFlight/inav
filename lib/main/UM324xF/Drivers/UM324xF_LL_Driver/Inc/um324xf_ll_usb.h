/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_usb.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of USB LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL USB driver drives the USB 2.0 full-speed *device* controller of the
    UM324xF (single instance USB at 0x40900000):
      (+) Working mode: speed, PHY suspend, controller force-reset, automatic
          reset on a bus reset, the two DP pull-up (soft-connect) resistors,
          the DP / DM line state and the six selective-NAK options
      (+) Device address and the hardware-completed SET_ADDRESS notification
      (+) Five bidirectional endpoints EP0..EP4, their enable bit, their bus
          endpoint number, the send / received byte counters, the STALL
          controls and the IN / OUT data-toggle controls
      (+) The 5 x 64-byte packet memory (8 / 16 / 32-bit access) and the five
          32-bit-only FIFO windows
      (+) The SETUP packet registers, the frame number, the current PID and the
          CRC error counter
      (+) The suspend / resume detection threshold and remote wake-up
      (+) All 32 interrupt sources with raw status, enable and clear registers
      (+) Init / DeInit / StructInit and the block copy helpers
          (USE_FULL_LL_DRIVER)

    [..]
    This is a register-level driver for the *controller*. It deliberately
    contains no enumeration logic, no standard-request handler, no descriptors
    and no device state machine: those belong to a USB device stack written on
    top of this driver. The only protocol behaviour in the silicon itself is
    SET_ADDRESS, which the controller completes on its own.

    [..]
    Clock requirement - the controller needs 48 MHz:
      (+) The USB / SDIO kernel clock must be exactly 48 MHz. The manual
          states the unit of the suspend / resume / reset detection counter as
          "2.5 us (120 cycles of the 48M clock)", which fixes the kernel clock
          at 48 MHz; the chip only supports full speed (USB_WORKINGMODE
          bit 0).
      (+) On this part that 48 MHz comes from the PLL0 VCO clock divided by the
          USB / SDIO prescaler. With the reset PLL0 configuration the VCO runs
          at 336 MHz and the reset prescaler /7 gives 336 / 7 = 48 MHz exactly:
          @ref LL_RCM_SetUSBSDIOPrescaler(@ref LL_RCM_USB_SDIO_DIV_7).
      (+) @ref LL_RCM_GetUSBClockFreq() returns the resulting frequency.
          @ref LL_USB_Init() calls it and returns ERROR unless it reads exactly
          48000000, so a mis-programmed PLL is caught at init time rather than
          during enumeration.
      (+) The manual gives no tolerance figure of its own. The USB
          2.0 specification requires a full-speed source to stay within
          +/- 0.25 % (12.000 Mb/s +/- 0.25 %), so a PLL whose VCO is not an
          exact multiple of 48 MHz must not be used - the divider chain has no
          fractional part to make up the difference.
      (+) The AHB0 clock of the peripheral is separate and is enabled with
          @ref LL_AHB0_EnableClock(@ref LL_AHB0_PERIPH_USB).

    [..]
    Configuration order:
      (#) Enable the AHB0 clock of USB and program the 48 MHz kernel clock.
      (#) LL_USB_Init(), or the unitary setters. Init pulses USB_FORCE_RST,
          writes WORKINGMODE, EPADDR and STATUSDETECTCNT, disables every
          interrupt and clears every raw flag. It leaves the device
          *disconnected*: both pull-ups stay off.
      (#) LL_USB_SetEndpointAddress() for EP1..EP4 if the defaults 1/2/3/4 are
          not wanted, and LL_USB_EnableEndpoint() / LL_USB_DisableEndpoint().
      (#) LL_USB_EnableIT_xxx() for the interrupts that are needed, then enable
          USB_IRQn in the NVIC.
      (#) LL_USB_Connect() - this is the soft-connect step; the host only sees
          the device once the DP pull-up is on.

    [..]
    UM324xF specifics - read these before using the driver:
      (+) Soft connect needs TWO bits. The manual says to set
          USB_WORKINGMODE[4] (USB_DPPU, the 2.1 k pull-up) *and*
          USB_WORKINGMODE[6] (USB_DPPU_LO, the 2.8 k pull-up) to connect, and
          to clear both to disconnect. @ref LL_USB_Connect() /
          @ref LL_USB_Disconnect() do both in one write; the unitary
          @ref LL_USB_EnableDPPullUp() / @ref LL_USB_EnableDPPullUpLow() are
          there for experiments only. There is no separate transceiver power
          or PHY enable bit in this register map: the only PHY control the
          manual exposes is USB_SUSPEND (bit 1), which puts the PHY into its
          suspended state, so "power the transceiver" here means "make sure
          USB_SUSPEND is 0 and the 48 MHz clock is running".
      (+) WORKINGMODE does not reset to zero: its reset value is 0x00000009,
          that is SPEED_MODE = full speed and USB_BUS_AUTO_RST_EN = 1. A
          CLEAR-everything write would drop the part to low speed, which this
          chip does not support.
      (+) EPxCSR does not reset to zero either: 0x00000100, i.e. every one of
          the five endpoints is *already enabled* after reset.
      (+) EPADDR resets to 0x00004321: EP1..EP4 already answer to bus endpoint
          numbers 1..4. EP0 has no field - it is always bus endpoint 0.
      (+) USB_FORCE_RST (bit 2) is not self-clearing: the manual requires
          the software to write 0 after every reset pulse.
          @ref LL_USB_ForceReset() does both halves of the pulse.
      (+) EPxCSR mixes four kinds of bit in one word, and that makes a plain
          read-modify-write dangerous:
            (--) read-only status: RECEIVED_BYTE[7:0], OUT_TOGGLE_VALUE (16),
                 OUT_TOGGLE_STATE (19), RECEIVED_ACK (24);
            (--) ordinary read/write state: EPx_EN (8), IN_TOGGLE_VALUE (14),
                 OUT_TOGGLE_WANT (17);
            (--) write-1-to-act, always read back as 0: FIFOCLR (9),
                 DATA_START (10), RECEIVED_DONE (11), IN_TOGGLE_CTRL_EN (15),
                 OUT_TOGGLE_CTRL_En (18);
            (--) write-1-to-clear: SEND_STALL_DONE (13).
          SET_BIT() on such a register writes back whatever SEND_STALL_DONE
          happened to read, which silently clears it, and re-writes any action
          bit that happened to read as 1. Use
          @ref LL_USB_ModifyEndpointCSR(), which reads the register, strips
          every write-1-to-act and write-1-to-clear bit, applies the change and
          writes the word back in a single store. Every endpoint function in
          this driver is built on it. The recipe is:
            (--) tmp = READ_REG(EPxCSR) & ~ACTION_BITS;
            (--) tmp = (tmp & ~ClearMask) | SetMask;
            (--) WRITE_REG(EPxCSR, tmp);
      (+) EP0 and EP1..EP4 differ on SEND_STALL (bit 12). The manual
          makes it write-only on EP0 and says one write sends exactly one
          STALL; the EP1..EP4 register descriptions make it read/write there and
          say the endpoint keeps STALLing until the bit is cleared. The driver
          keeps that difference: on EP0 SEND_STALL is treated as an action bit
          and @ref LL_USB_ClearEndpointStall() has nothing to clear, on
          EP1..EP4 it is a level that @ref LL_USB_SendEndpointStall() sets and
          @ref LL_USB_ClearEndpointStall() removes.
      (+) SEND_STALL_DONE (bit 13) is listed as R/W on EP0 and as R on
          EP1..EP4, yet the description of all five says "write 1 to clear".
          The driver follows the description and offers
          @ref LL_USB_ClearFlag_EP_STALL_DONE() for every endpoint; on EP1..EP4
          the write may turn out to be ignored on silicon.
      (+) The data toggles are *not* toggle-on-write. Each direction has a
          value bit plus a separate write-1 "commit" bit, and the value only
          takes effect when both are written in the same store
          (USB_EP0CSR bits 14/15 and 17/18):
            (--) IN  direction: IN_TOGGLE_VALUE (14) + IN_TOGGLE_CTRL_EN (15);
            (--) OUT direction: OUT_TOGGLE_WANT (17) + OUT_TOGGLE_CTRL_En (18).
          Writing the value bit alone changes nothing. Reading bit 14 returns
          the toggle the controller will use for the next IN; reading bit 17
          returns the value the controller expects on the next OUT / SETUP;
          bit 16 (OUT_TOGGLE_VALUE) returns the toggle that was actually
          received and bit 19 (OUT_TOGGLE_STATE) is 1 when the two did not
          match. @ref LL_USB_SetEndpointDataINToggle() and
          @ref LL_USB_SetEndpointDataOUTToggle() write value and commit bit
          together.
      (+) The packet memory is not the usual halfword-only packet buffer.
          The manual says memory access supports 8, 16 and 32-bit
          accesses while the FIFO window supports 32-bit access *only*. Byte
          access to the memory window is therefore legal here; byte or halfword
          access to EPxFIFO is not.
      (+) Buffer addresses are not programmed anywhere. Each endpoint owns a
          fixed 64-byte window: EP0MEM 0x200, EP1MEM 0x240, EP2MEM 0x280,
          EP3MEM 0x2C0, EP4MEM 0x300. There is no
          buffer-descriptor table and no double buffering / ping-pong scheme:
          each endpoint has exactly one 64-byte buffer shared by both
          directions, so the software must drain an OUT packet before arming
          the next IN packet on the same endpoint.
      (+) Maximum packet size is 64 bytes on every endpoint, including EP0.
          It is not programmable. A received packet longer
          than 64 bytes raises DATA_BYTE_MORETHAN_64 and, if
          USB_MORETHAN64_NAK_EN is set, is answered with NAK.
      (+) Endpoint *type* is not configurable. The controller has four general
          purpose bidirectional endpoints plus EP0; control, bulk, interrupt
          and isochronous behaviour is whatever the descriptors of the stack
          above declare. The vendor HAL confirms this: its endpoint-type switch
          is commented out as unsupported.
      (+) The received byte count is read from the endpoint's own control
          register, EPxCSR[7:0], not from a separate counter.
          The transmit byte count has its own register,
          EPxSENDBN.
      (+) After reading an OUT packet the software must write RECEIVED_DONE,
          otherwise the next OUT / SETUP token is answered with NAK
          (USB_EP0CSR bit 11 and the manual's OUT transfer flow).
      (+) RECEIVED_ACK (bit 24) has no clear bit of its own: it is cleared by a
          bus reset or by the next write of DATA_START
          (USB_EP0CSR bit 24).
      (+) EPx_IN_HANDSHAKE_ERR latches an IN transaction that the host did not
          ACK and, while it is set, the controller NAKs every further IN on
          that endpoint. It must be cleared through INTCLR to restart the
          endpoint.
      (+) INTSTATRAW is raw status: a bit is set whether or not the matching
          INTEN bit is set. INTCLR is write-1-to-clear and self-clearing, so it
          is written, never read-modify-written.
      (+) CURRENTFRAMENUMBER resets to 0x3F, not 0, and is read-only.
          STATUSDETECTCNT resets to 0xFF, i.e. a 640 us
          detection threshold.
      (+) USB_ADDR is listed R/W but its description says "read only", because
          the controller writes it itself when the host completes SET_ADDRESS.
          @ref LL_USB_SetDeviceAddress() is provided for experiments only: no
          vendor demo or HAL writes the register (a bus reset clears it through
          USB_BUS_AUTO_RST_EN), and a stack has no reason to.
      (+) Remote wake-up is a manual K state: writing USB_REMOTE_WAKEUP starts
          it and writing 0 stops it, with the duration timed by software.
          USB 2.0 requires that K state to last between
          1 ms and 15 ms. It only works while the PHY is enabled and the
          48 MHz clock runs, so clear USB_SUSPEND before asking for it.
      (+) Where the vendor HAL disagrees with the manual, the manual wins:
          USB_StopDevice() in um324xF_ll_usb.c writes INTEN = all-ones under
          the comment "disable all interrupts", which enables them instead.
          @ref LL_USB_DeInit() writes INTEN = 0.
      (+) Device-header artefact: USB_TypeDef declares the packet memory as
          "__IO uint8_t EPxMEM[5]" although the window is 5 x 64 bytes. The
          following RESERVED field makes every later register land at the right
          offset, but the array itself must not be indexed past element 0. This
          driver never indexes it: the packet memory helpers compute their
          address from the peripheral base and the packet memory offsets in the manual.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_USB_H
#define UM324XF_LL_USB_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (USB)

/** @defgroup USB_LL USB
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @defgroup USB_LL_Private_Constants USB Private Constants
  * @{
  */

/**
  * @brief  Offset of the packet memory window of EP0 inside the peripheral.
  * @note   EP0MEM 0x200..0x23C, EP1MEM 0x240..0x27C,
  *         EP2MEM 0x280..0x2BC, EP3MEM 0x2C0..0x2FC, EP4MEM 0x300..0x33C.
  */
#define USB_PACKET_MEMORY_OFFSET           0x200U

/**
  * @brief  Distance in bytes between two endpoint packet memory windows.
  */
#define USB_PACKET_MEMORY_STRIDE           0x40U

/**
  * @brief  Distance in bit positions between the interrupt triplet
  *         (IN, OUT, ACK) of one endpoint and the triplet of the next.
  * @note   Derived from the device header so it follows the register map:
  *         EP0_IN is bit 6, EP1_IN bit 9, ... EP4_IN bit 18.
  */
#define USB_IT_EP_STRIDE                   (USB_INTEN_EP1_IN_EN_Pos - USB_INTEN_EP0_IN_EN_Pos)

/**
  * @brief  Width in bits of one EPx_ADDR field of the EPADDR register.
  */
#define USB_EPADDR_FIELD_WIDTH             (USB_EPADDR_EP2_ADDR_Pos - USB_EPADDR_EP1_ADDR_Pos)

/**
  * @brief  Bits of EPxCSR that act or clear a flag when a 1 is written and
  *         that must therefore never be written back by a read-modify-write.
  * @note   FIFOCLR, DATA_START, RECEIVED_DONE, IN_TOGGLE_CTRL_EN and
  *         OUT_TOGGLE_CTRL_En are write-1-to-act; SEND_STALL_DONE is
  *         write-1-to-clear.
  */
#define USB_EPxCSR_ACTION_Msk              (USB_EP0CSR_EP0_FIFOCLR_Msk \
                                          | USB_EP0CSR_EP0_DATA_START_Msk \
                                          | USB_EP0CSR_EP0_RECEIVED_DONE_Msk \
                                          | USB_EP0CSR_EP0_SEND_STALL_DONE_Msk \
                                          | USB_EP0CSR_EP0_IN_TOGGLE_CTRL_EN_Msk \
                                          | USB_EP0CSR_EP0_OUT_TOGGLE_CTRL_En_Msk)

/**
  * @brief  Action bits of EP0, which additionally counts SEND_STALL.
  * @note   USB_EP0CSR bit 12 is write-only on EP0 and one write sends
  *         exactly one STALL, while on the other endpoints bit 12 is a
  *         read/write level on EP1..EP4.
  */
#define USB_EP0CSR_ACTION_Msk              (USB_EPxCSR_ACTION_Msk | USB_EP0CSR_EP0_SEND_STALL_Msk)

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup USB_LL_Private_Macros USB Private Macros
  * @{
  */

/**
  * @brief  Address of byte @p __OFFSET__ of the packet memory of endpoint
  *         @p __EP__ of @p __USBx__, as a writable byte pointer.
  * @note   Computed from the peripheral base because the device header
  *         declares USB_TypeDef::EPxMEM one byte per endpoint instead of 64.
  */
#define __LL_USB_PMA(__USBx__, __EP__, __OFFSET__)                             \
  ((__IO uint8_t *)(void *)((uint8_t *)(void *)(__USBx__)                      \
                            + USB_PACKET_MEMORY_OFFSET                         \
                            + ((__EP__) * USB_PACKET_MEMORY_STRIDE)            \
                            + (__OFFSET__)))

/**
  * @brief  Same as @ref __LL_USB_PMA but for a read-only instance pointer.
  */
#define __LL_USB_PMA_RO(__USBx__, __EP__, __OFFSET__)                          \
  ((const __IO uint8_t *)(const void *)((const uint8_t *)(const void *)(__USBx__) \
                                        + USB_PACKET_MEMORY_OFFSET             \
                                        + ((__EP__) * USB_PACKET_MEMORY_STRIDE) \
                                        + (__OFFSET__)))

/**
  * @}
  */

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup USB_LL_ES_INIT USB Exported Init structure
  * @{
  */

/**
  * @brief  LL USB init structure definition
  */
typedef struct
{
  uint32_t SpeedMode;                 /*!< Bus speed. This chip only supports full speed (USB_WORKINGMODE bit 0).
                                           This parameter can be a value of @ref USB_LL_EC_SPEED.

                                           This field can be modified afterwards using unitary function @ref LL_USB_SetSpeedMode(). */

  uint32_t BusAutoReset;              /*!< Let a USB bus reset clear the device address, the transfer state machines and the FIFOs.
                                           This parameter can be a value of @ref USB_LL_EC_BUS_AUTO_RESET.

                                           This field can be modified afterwards using unitary functions @ref LL_USB_EnableBusAutoReset() and @ref LL_USB_DisableBusAutoReset(). */

  uint32_t CRCErrorNAK;               /*!< Answer a token or data packet with a CRC error by a NAK handshake.
                                           This parameter can be a value of @ref USB_LL_EC_NAK_OPTION.

                                           This field can be modified afterwards using unitary functions @ref LL_USB_EnableCRCErrorNAK() and @ref LL_USB_DisableCRCErrorNAK(). */

  uint32_t INTimeoutNAK;              /*!< NAK the next IN of an endpoint whose previous IN was not acknowledged.
                                           This parameter can be a value of @ref USB_LL_EC_NAK_OPTION.

                                           This field can be modified afterwards using unitary functions @ref LL_USB_EnableINTimeoutNAK() and @ref LL_USB_DisableINTimeoutNAK(). */

  uint32_t MoreThan64NAK;             /*!< NAK a received data packet longer than the 64-byte maximum packet size.
                                           This parameter can be a value of @ref USB_LL_EC_NAK_OPTION.

                                           This field can be modified afterwards using unitary functions @ref LL_USB_EnableMoreThan64NAK() and @ref LL_USB_DisableMoreThan64NAK(). */

  uint32_t TokenNoEOPDetect;          /*!< Detect a token packet that ran past 32 full-speed bit times without an EOP.
                                           This parameter can be a value of @ref USB_LL_EC_NOEOP_DETECT.

                                           This field can be modified afterwards using unitary functions @ref LL_USB_EnableTokenNoEOPDetect() and @ref LL_USB_DisableTokenNoEOPDetect(). */

  uint32_t TokenNoEOPNAK;             /*!< Answer such a token packet with a NAK handshake. Only has an effect when TokenNoEOPDetect is enabled.
                                           This parameter can be a value of @ref USB_LL_EC_NAK_OPTION.

                                           This field can be modified afterwards using unitary functions @ref LL_USB_EnableTokenNoEOPNAK() and @ref LL_USB_DisableTokenNoEOPNAK(). */

  uint32_t DataNoEOPDetect;           /*!< Detect a data packet that ran past 64+8 bytes without an EOP.
                                           This parameter can be a value of @ref USB_LL_EC_NOEOP_DETECT.

                                           This field can be modified afterwards using unitary functions @ref LL_USB_EnableDataNoEOPDetect() and @ref LL_USB_DisableDataNoEOPDetect(). */

  uint32_t DataNoEOPNAK;              /*!< Answer such a data packet with a NAK handshake. Only has an effect when DataNoEOPDetect is enabled.
                                           This parameter can be a value of @ref USB_LL_EC_NAK_OPTION.

                                           This field can be modified afterwards using unitary functions @ref LL_USB_EnableDataNoEOPNAK() and @ref LL_USB_DisableDataNoEOPNAK(). */

  uint32_t StatusDetectThreshold;     /*!< Reset / resume / suspend detection threshold, in units of 2.5 us, minus one.
                                           This parameter must be a value between @ref LL_USB_STATUS_DETECT_MIN and @ref LL_USB_STATUS_DETECT_MAX.

                                           This field can be modified afterwards using unitary function @ref LL_USB_SetStatusDetectThreshold(). */

  uint32_t EP1Address;                /*!< Bus endpoint number answered by EP1.
                                           This parameter must be a value between @ref LL_USB_EP_ADDRESS_MIN and @ref LL_USB_EP_ADDRESS_MAX.

                                           This field can be modified afterwards using unitary function @ref LL_USB_SetEndpointAddress(). */

  uint32_t EP2Address;                /*!< Bus endpoint number answered by EP2.
                                           This parameter must be a value between @ref LL_USB_EP_ADDRESS_MIN and @ref LL_USB_EP_ADDRESS_MAX.

                                           This field can be modified afterwards using unitary function @ref LL_USB_SetEndpointAddress(). */

  uint32_t EP3Address;                /*!< Bus endpoint number answered by EP3.
                                           This parameter must be a value between @ref LL_USB_EP_ADDRESS_MIN and @ref LL_USB_EP_ADDRESS_MAX.

                                           This field can be modified afterwards using unitary function @ref LL_USB_SetEndpointAddress(). */

  uint32_t EP4Address;                /*!< Bus endpoint number answered by EP4.
                                           This parameter must be a value between @ref LL_USB_EP_ADDRESS_MIN and @ref LL_USB_EP_ADDRESS_MAX.

                                           This field can be modified afterwards using unitary function @ref LL_USB_SetEndpointAddress(). */
} LL_USB_InitTypeDef;

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/* Exported constants --------------------------------------------------------*/
/** @defgroup USB_LL_Exported_Constants USB Exported Constants
  * @{
  */

/** @defgroup USB_LL_EC_ENDPOINT Endpoint index
  * @brief    Index of an endpoint in the EPxCSR / EPxSENDBN / EPxFIFO arrays
  *           and in the packet memory. This is *not* the bus endpoint number,
  *           which is programmed separately with @ref LL_USB_SetEndpointAddress().
  * @{
  */
#define LL_USB_ENDPOINT_0                  0U    /*!< EP0, the control endpoint, always bus endpoint 0 */
#define LL_USB_ENDPOINT_1                  1U    /*!< EP1, general purpose bidirectional endpoint */
#define LL_USB_ENDPOINT_2                  2U    /*!< EP2, general purpose bidirectional endpoint */
#define LL_USB_ENDPOINT_3                  3U    /*!< EP3, general purpose bidirectional endpoint */
#define LL_USB_ENDPOINT_4                  4U    /*!< EP4, general purpose bidirectional endpoint */
#define LL_USB_ENDPOINT_COUNT              5U    /*!< Number of endpoints of the controller */
/**
  * @}
  */

/** @defgroup USB_LL_EC_PACKET Packet size limits
  * @{
  */
#define LL_USB_MAX_PACKET_SIZE             64U   /*!< Maximum packet size of every endpoint, fixed */
#define LL_USB_PACKET_BUFFER_SIZE          64U   /*!< Size of the packet memory window of one endpoint */
/**
  * @}
  */

/** @defgroup USB_LL_EC_SPEED Bus speed
  * @{
  */
#define LL_USB_SPEED_LOW                   0x00000000U                     /*!< Low speed. NOT supported by this chip */
#define LL_USB_SPEED_FULL                  USB_WORKINGMODE_SPEED_MODE_Msk   /*!< Full speed, the reset value and the only supported mode */
/**
  * @}
  */

/** @defgroup USB_LL_EC_BUS_AUTO_RESET Automatic reset on a USB bus reset
  * @{
  */
#define LL_USB_BUS_AUTO_RESET_DISABLE      0x00000000U                            /*!< A bus reset leaves address, state machines and FIFOs alone */
#define LL_USB_BUS_AUTO_RESET_ENABLE       USB_WORKINGMODE_USB_BUS_AUTO_RST_EN_Msk /*!< A bus reset clears address, state machines and FIFOs (reset value) */
/**
  * @}
  */

/** @defgroup USB_LL_EC_NAK_OPTION Selective NAK options
  * @{
  */
#define LL_USB_NAK_DISABLE                 0x00000000U   /*!< Do not answer with a NAK handshake */
#define LL_USB_NAK_ENABLE                  0x00000001U   /*!< Answer with a NAK handshake */
/**
  * @}
  */

/** @defgroup USB_LL_EC_NOEOP_DETECT Missing-EOP detection options
  * @{
  */
#define LL_USB_NOEOP_DETECT_DISABLE        0x00000000U   /*!< Do not check the packet length against the protocol limit */
#define LL_USB_NOEOP_DETECT_ENABLE         0x00000001U   /*!< Flag NOEOP_ERR and reset the internal state machine on an over-long packet */
/**
  * @}
  */

/** @defgroup USB_LL_EC_LINE_STATE DP / DM line state
  * @brief    USB_WORKINGMODE[9:8], read-only: bit 8 is DM,
  *           bit 9 is DP. The four combinations are named after the full-speed
  *           signalling of the USB 2.0 specification, which the manual does not
  *           repeat.
  * @{
  */
#define LL_USB_LINE_STATE_DM               USB_WORKINGMODE_USB_LINE_STATE_0                                   /*!< State of the DM line */
#define LL_USB_LINE_STATE_DP               USB_WORKINGMODE_USB_LINE_STATE_1                                   /*!< State of the DP line */
#define LL_USB_LINE_STATE_SE0              0x00000000U                                                        /*!< DP = 0, DM = 0: single-ended zero, bus reset or EOP */
#define LL_USB_LINE_STATE_K                USB_WORKINGMODE_USB_LINE_STATE_0                                   /*!< DP = 0, DM = 1: full-speed K state */
#define LL_USB_LINE_STATE_J                USB_WORKINGMODE_USB_LINE_STATE_1                                   /*!< DP = 1, DM = 0: full-speed J state, the idle level */
#define LL_USB_LINE_STATE_SE1              (USB_WORKINGMODE_USB_LINE_STATE_1 | USB_WORKINGMODE_USB_LINE_STATE_0) /*!< DP = 1, DM = 1: illegal single-ended one */
/**
  * @}
  */

/** @defgroup USB_LL_EC_IN_TOGGLE IN data toggle
  * @{
  */
#define LL_USB_IN_TOGGLE_DATA0             0x00000000U                            /*!< Send the next IN packet as DATA0 */
#define LL_USB_IN_TOGGLE_DATA1             USB_EP0CSR_EP0_IN_TOGGLE_VALUE_Msk     /*!< Send the next IN packet as DATA1 */
/**
  * @}
  */

/** @defgroup USB_LL_EC_OUT_TOGGLE OUT / SETUP data toggle
  * @{
  */
#define LL_USB_OUT_TOGGLE_DATA0            0x00000000U                            /*!< Expect the next OUT / SETUP packet to be DATA0 */
#define LL_USB_OUT_TOGGLE_DATA1            USB_EP0CSR_EP0_OUT_TOGGLE_WANT_Msk     /*!< Expect the next OUT / SETUP packet to be DATA1 */
/**
  * @}
  */

/** @defgroup USB_LL_EC_EP_ADDRESS Bus endpoint number limits
  * @{
  */
#define LL_USB_EP_ADDRESS_MIN              0U    /*!< Smallest bus endpoint number an EPx_ADDR field can hold */
#define LL_USB_EP_ADDRESS_MAX              15U   /*!< Largest bus endpoint number an EPx_ADDR field can hold */
/**
  * @}
  */

/** @defgroup USB_LL_EC_STATUS_DETECT Reset / resume / suspend detection threshold
  * @brief    One unit is 2.5 us, that is 120 cycles of the 48 MHz clock, and
  *           the threshold is (value + 1) units.
  * @{
  */
#define LL_USB_STATUS_DETECT_MIN           0U      /*!< Threshold of 2.5 us */
#define LL_USB_STATUS_DETECT_MAX           255U    /*!< Threshold of 640 us (reset value) */
#define LL_USB_STATUS_DETECT_UNIT_NS       2500U   /*!< Duration of one unit, in nanoseconds */
/**
  * @}
  */

/** @defgroup USB_LL_EC_PID Packet identifier
  * @brief    USB_CURRENTPID[3:0] holds the PID of the packet the controller is
  *           handling. The manual does not list the
  *           encoding; the four bits are the PID field of the USB 2.0 packet
  *           identifier, so no named constants are given here.
  * @{
  */
#define LL_USB_PID_MASK                    USB_CURRENTPID_CURRENT_PID_Msk /*!< Mask of the PID field */
/**
  * @}
  */

/** @defgroup USB_LL_EC_IT Interrupt sources and status flags
  * @brief    The three registers INTSTATRAW, INTEN and INTCLR use the same bit
    *         numbering, so one constant addresses the raw flag, the enable and
    *         the clear bit of a source. These
    *         constants are for the mask functions @ref LL_USB_EnableIT(),
    *         @ref LL_USB_IsActiveFlag() and @ref LL_USB_ClearFlag(); every
    *         source also has its own named function.
  * @{
  */
#define LL_USB_IT_BUS_RESET                   USB_INTEN_BUS_RESET_EN_Msk                 /*!< Host issued a bus reset */
#define LL_USB_IT_SUSPEND                     USB_INTEN_SUSPEND_EN_Msk                   /*!< Host suspended the bus */
#define LL_USB_IT_RESUME                      USB_INTEN_RESUME_EN_Msk                    /*!< Host resumed the bus */
#define LL_USB_IT_SOF                         USB_INTEN_SOF_EN_Msk                       /*!< Start-of-frame packet received */
#define LL_USB_IT_SETUPTOK                    USB_INTEN_SETUPTOK_EN_Msk                  /*!< SETUP token packet received */
#define LL_USB_IT_SUDAV                       USB_INTEN_SUDAV_EN_Msk                     /*!< SETUP data packet received and available in SETUP03DATA / SETUP47DATA */
#define LL_USB_IT_TURNAROUND_ERROR            USB_INTEN_TURNAROUND_ERROR_EN_Msk          /*!< The ACK the host had to send timed out */
#define LL_USB_IT_SETADDR                     USB_INTEN_SETADDR_EN_Msk                   /*!< The host completed SET_ADDRESS and the controller took the new address */
#define LL_USB_IT_CRC_ERR                     USB_INTEN_CRC_ERR_EN_Msk                   /*!< CRC error in a received token or data packet */
#define LL_USB_IT_DATA_BYTE_MORETHAN_64       USB_INTEN_DATA_BYTE_MORETHAN_64_EN_Msk     /*!< Received data packet longer than the 64-byte maximum packet size */
#define LL_USB_IT_NOEOP_ERR                   USB_INTEN_NOEOP_ERR_EN_Msk                 /*!< A token or data packet ran past its length limit without an EOP */
#define LL_USB_IT_TOGGLE_STATE_ERR            USB_INTEN_TOGGLE_STATE_ERR_EN_Msk          /*!< Data toggle mismatch on an IN, OUT or SETUP transaction */
#define LL_USB_IT_EP0_IN                       USB_INTEN_EP0_IN_EN_Msk                    /*!< EP0 received an IN token */
#define LL_USB_IT_EP0_OUT                      USB_INTEN_EP0_OUT_EN_Msk                   /*!< EP0 received valid OUT data into its FIFO */
#define LL_USB_IT_EP0_ACK                      USB_INTEN_EP0_ACK_EN_Msk                   /*!< EP0 sent or received an ACK handshake */
#define LL_USB_IT_EP1_IN                       USB_INTEN_EP1_IN_EN_Msk                    /*!< EP1 received an IN token */
#define LL_USB_IT_EP1_OUT                      USB_INTEN_EP1_OUT_EN_Msk                   /*!< EP1 received valid OUT data into its FIFO */
#define LL_USB_IT_EP1_ACK                      USB_INTEN_EP1_ACK_EN_Msk                   /*!< EP1 sent or received an ACK handshake */
#define LL_USB_IT_EP2_IN                       USB_INTEN_EP2_IN_EN_Msk                    /*!< EP2 received an IN token */
#define LL_USB_IT_EP2_OUT                      USB_INTEN_EP2_OUT_EN_Msk                   /*!< EP2 received valid OUT data into its FIFO */
#define LL_USB_IT_EP2_ACK                      USB_INTEN_EP2_ACK_EN_Msk                   /*!< EP2 sent or received an ACK handshake */
#define LL_USB_IT_EP3_IN                       USB_INTEN_EP3_IN_EN_Msk                    /*!< EP3 received an IN token */
#define LL_USB_IT_EP3_OUT                      USB_INTEN_EP3_OUT_EN_Msk                   /*!< EP3 received valid OUT data into its FIFO */
#define LL_USB_IT_EP3_ACK                      USB_INTEN_EP3_ACK_EN_Msk                   /*!< EP3 sent or received an ACK handshake */
#define LL_USB_IT_EP4_IN                       USB_INTEN_EP4_IN_EN_Msk                    /*!< EP4 received an IN token */
#define LL_USB_IT_EP4_OUT                      USB_INTEN_EP4_OUT_EN_Msk                   /*!< EP4 received valid OUT data into its FIFO */
#define LL_USB_IT_EP4_ACK                      USB_INTEN_EP4_ACK_EN_Msk                   /*!< EP4 sent or received an ACK handshake */
#define LL_USB_IT_EP0_IN_HANDSHAKE_ERR         USB_INTEN_EP0_IN_HANDSHAKE_ERR_EN_Msk      /*!< EP0 IN transaction that the host did not ACK */
#define LL_USB_IT_EP1_IN_HANDSHAKE_ERR         USB_INTEN_EP1_IN_HANDSHAKE_ERR_EN_Msk      /*!< EP1 IN transaction that the host did not ACK */
#define LL_USB_IT_EP2_IN_HANDSHAKE_ERR         USB_INTEN_EP2_IN_HANDSHAKE_ERR_EN_Msk      /*!< EP2 IN transaction that the host did not ACK */
#define LL_USB_IT_EP3_IN_HANDSHAKE_ERR         USB_INTEN_EP3_IN_HANDSHAKE_ERR_EN_Msk      /*!< EP3 IN transaction that the host did not ACK */
#define LL_USB_IT_EP4_IN_HANDSHAKE_ERR         USB_INTEN_EP4_IN_HANDSHAKE_ERR_EN_Msk      /*!< EP4 IN transaction that the host did not ACK */
#define LL_USB_IT_ALL                       0xFFFFFFFFU                      /*!< Every interrupt source of the controller */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup USB_LL_Exported_Macros USB Exported Macros
  * @{
  */

/**
  * @brief  Write @p __VALUE__ to @p __REG__ of @p __INSTANCE__.
  */
#define LL_USB_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG((__INSTANCE__)->__REG__, (__VALUE__))

/**
  * @brief  Read @p __REG__ of @p __INSTANCE__.
  */
#define LL_USB_ReadReg(__INSTANCE__, __REG__) READ_REG((__INSTANCE__)->__REG__)

/**
  * @brief  Detection threshold register value that is at least @p __NS__
  *         nanoseconds long.
  * @note   One unit is 2.5 us and the threshold is (value + 1) units,
  *         so anything below 2500 ns gives 0.
  */
#define __LL_USB_CALC_STATUS_DETECT(__NS__)                                    \
  ((((uint32_t)(__NS__) + (LL_USB_STATUS_DETECT_UNIT_NS - 1U)) / LL_USB_STATUS_DETECT_UNIT_NS) == 0U ? 0U \
   : ((((uint32_t)(__NS__) + (LL_USB_STATUS_DETECT_UNIT_NS - 1U)) / LL_USB_STATUS_DETECT_UNIT_NS) - 1U))

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup USB_LL_Exported_Functions USB Exported Functions
  * @{
  */

/** @defgroup USB_LL_EF_Mode Working mode, connection and reset
  * @{
  */

/**
  * @brief  Enable put the USB PHY into its suspended state.
  * @note   USB_WORKINGMODE bit 1. The PHY must be out of suspend and the 48 MHz clock must run before a remote wake-up can be issued.
  * @rmtoll WORKINGMODE  USB_SUSPEND   LL_USB_EnableSuspendPHY
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableSuspendPHY(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_SUSPEND);
}

/**
  * @brief  Disable put the USB PHY into its suspended state.
  * @rmtoll WORKINGMODE  USB_SUSPEND   LL_USB_DisableSuspendPHY
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableSuspendPHY(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_SUSPEND);
}

/**
  * @brief  Check whether put the USB PHY into its suspended state is enabled.
  * @rmtoll WORKINGMODE  USB_SUSPEND   LL_USB_IsEnabledSuspendPHY
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledSuspendPHY(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_SUSPEND) == USB_WORKINGMODE_USB_SUSPEND) ? 1UL : 0UL);
}

/**
  * @brief  Enable let a USB bus reset clear the device address, the transfer state machines and the FIFOs.
  * @note   USB_WORKINGMODE bit 3. This bit is 1 after reset.
  * @rmtoll WORKINGMODE  USB_BUS_AUTO_RST_EN LL_USB_EnableBusAutoReset
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableBusAutoReset(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_BUS_AUTO_RST_EN);
}

/**
  * @brief  Disable let a USB bus reset clear the device address, the transfer state machines and the FIFOs.
  * @rmtoll WORKINGMODE  USB_BUS_AUTO_RST_EN LL_USB_DisableBusAutoReset
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableBusAutoReset(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_BUS_AUTO_RST_EN);
}

/**
  * @brief  Check whether let a USB bus reset clear the device address, the transfer state machines and the FIFOs is enabled.
  * @rmtoll WORKINGMODE  USB_BUS_AUTO_RST_EN LL_USB_IsEnabledBusAutoReset
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledBusAutoReset(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_BUS_AUTO_RST_EN) == USB_WORKINGMODE_USB_BUS_AUTO_RST_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the 2.1 k pull-up resistor on DP.
  * @note   USB_WORKINGMODE bit 4. Soft connect needs this bit *and* USB_DPPU_LO; use @ref LL_USB_Connect() unless you are deliberately driving one resistor alone.
  * @rmtoll WORKINGMODE  USB_DPPU      LL_USB_EnableDPPullUp
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableDPPullUp(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DPPU);
}

/**
  * @brief  Disable the 2.1 k pull-up resistor on DP.
  * @rmtoll WORKINGMODE  USB_DPPU      LL_USB_DisableDPPullUp
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableDPPullUp(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DPPU);
}

/**
  * @brief  Check whether the 2.1 k pull-up resistor on DP is enabled.
  * @rmtoll WORKINGMODE  USB_DPPU      LL_USB_IsEnabledDPPullUp
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledDPPullUp(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DPPU) == USB_WORKINGMODE_USB_DPPU) ? 1UL : 0UL);
}

/**
  * @brief  Enable the 2.8 k pull-up resistor on DP.
  * @note   USB_WORKINGMODE bit 6. Soft connect needs this bit *and* USB_DPPU; use @ref LL_USB_Connect() unless you are deliberately driving one resistor alone.
  * @rmtoll WORKINGMODE  USB_DPPU_LO   LL_USB_EnableDPPullUpLow
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableDPPullUpLow(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DPPU_LO);
}

/**
  * @brief  Disable the 2.8 k pull-up resistor on DP.
  * @rmtoll WORKINGMODE  USB_DPPU_LO   LL_USB_DisableDPPullUpLow
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableDPPullUpLow(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DPPU_LO);
}

/**
  * @brief  Check whether the 2.8 k pull-up resistor on DP is enabled.
  * @rmtoll WORKINGMODE  USB_DPPU_LO   LL_USB_IsEnabledDPPullUpLow
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledDPPullUpLow(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DPPU_LO) == USB_WORKINGMODE_USB_DPPU_LO) ? 1UL : 0UL);
}

/**
  * @brief  Enable answering a token or data packet that failed its CRC with a NAK handshake.
  * @note   When disabled the controller sends no handshake at all for such a packet.
  * @rmtoll WORKINGMODE  USB_CRCERR_NAK_EN LL_USB_EnableCRCErrorNAK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableCRCErrorNAK(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_CRCERR_NAK_EN);
}

/**
  * @brief  Disable answering a token or data packet that failed its CRC with a NAK handshake.
  * @rmtoll WORKINGMODE  USB_CRCERR_NAK_EN LL_USB_DisableCRCErrorNAK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableCRCErrorNAK(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_CRCERR_NAK_EN);
}

/**
  * @brief  Check whether answering a token or data packet that failed its CRC with a NAK handshake is enabled.
  * @rmtoll WORKINGMODE  USB_CRCERR_NAK_EN LL_USB_IsEnabledCRCErrorNAK
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledCRCErrorNAK(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_CRCERR_NAK_EN) == USB_WORKINGMODE_USB_CRCERR_NAK_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable NAKing the next IN of an endpoint whose previous IN was never acknowledged.
  * @note   The endpoint keeps NAKing until EPx_IN_HANDSHAKE_ERR is cleared with @ref LL_USB_ClearFlag_EP_IN_HANDSHAKE_ERR().
  * @rmtoll WORKINGMODE  USB_IN_TIMEOUT_NAK_EN LL_USB_EnableINTimeoutNAK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableINTimeoutNAK(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_IN_TIMEOUT_NAK_EN);
}

/**
  * @brief  Disable NAKing the next IN of an endpoint whose previous IN was never acknowledged.
  * @rmtoll WORKINGMODE  USB_IN_TIMEOUT_NAK_EN LL_USB_DisableINTimeoutNAK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableINTimeoutNAK(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_IN_TIMEOUT_NAK_EN);
}

/**
  * @brief  Check whether NAKing the next IN of an endpoint whose previous IN was never acknowledged is enabled.
  * @rmtoll WORKINGMODE  USB_IN_TIMEOUT_NAK_EN LL_USB_IsEnabledINTimeoutNAK
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledINTimeoutNAK(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_IN_TIMEOUT_NAK_EN) == USB_WORKINGMODE_USB_IN_TIMEOUT_NAK_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable answering a received data packet longer than 64 bytes with a NAK handshake.
  * @note   USB_WORKINGMODE bit 12.
  * @rmtoll WORKINGMODE  USB_MORETHAN64_NAK_EN LL_USB_EnableMoreThan64NAK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableMoreThan64NAK(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_MORETHAN64_NAK_EN);
}

/**
  * @brief  Disable answering a received data packet longer than 64 bytes with a NAK handshake.
  * @rmtoll WORKINGMODE  USB_MORETHAN64_NAK_EN LL_USB_DisableMoreThan64NAK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableMoreThan64NAK(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_MORETHAN64_NAK_EN);
}

/**
  * @brief  Check whether answering a received data packet longer than 64 bytes with a NAK handshake is enabled.
  * @rmtoll WORKINGMODE  USB_MORETHAN64_NAK_EN LL_USB_IsEnabledMoreThan64NAK
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledMoreThan64NAK(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_MORETHAN64_NAK_EN) == USB_WORKINGMODE_USB_MORETHAN64_NAK_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable driving a K state on the bus for remote wake-up.
  * @note   The duration is timed by the software: enable the bit, wait, then disable it. USB 2.0 requires the K state to last between 1 ms and 15 ms.
  * @note   The PHY must be enabled and the 48 MHz clock must be running, otherwise the controller cannot drive the K state at all.
  * @rmtoll WORKINGMODE  USB_REMOTE_WAKEUP LL_USB_EnableRemoteWakeup
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableRemoteWakeup(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_REMOTE_WAKEUP);
}

/**
  * @brief  Disable driving a K state on the bus for remote wake-up.
  * @rmtoll WORKINGMODE  USB_REMOTE_WAKEUP LL_USB_DisableRemoteWakeup
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableRemoteWakeup(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_REMOTE_WAKEUP);
}

/**
  * @brief  Check whether driving a K state on the bus for remote wake-up is enabled.
  * @rmtoll WORKINGMODE  USB_REMOTE_WAKEUP LL_USB_IsEnabledRemoteWakeup
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledRemoteWakeup(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_REMOTE_WAKEUP) == USB_WORKINGMODE_USB_REMOTE_WAKEUP) ? 1UL : 0UL);
}

/**
  * @brief  Enable answering a token packet that lost its EOP with a NAK handshake.
  * @note   Only has an effect while @ref LL_USB_EnableTokenNoEOPDetect() is on. The NAK is sent after bit 32+11 of the token.
  * @rmtoll WORKINGMODE  USB_TOKEN_NOEOP_NAK_EN LL_USB_EnableTokenNoEOPNAK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableTokenNoEOPNAK(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_TOKEN_NOEOP_NAK_EN);
}

/**
  * @brief  Disable answering a token packet that lost its EOP with a NAK handshake.
  * @rmtoll WORKINGMODE  USB_TOKEN_NOEOP_NAK_EN LL_USB_DisableTokenNoEOPNAK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableTokenNoEOPNAK(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_TOKEN_NOEOP_NAK_EN);
}

/**
  * @brief  Check whether answering a token packet that lost its EOP with a NAK handshake is enabled.
  * @rmtoll WORKINGMODE  USB_TOKEN_NOEOP_NAK_EN LL_USB_IsEnabledTokenNoEOPNAK
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledTokenNoEOPNAK(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_TOKEN_NOEOP_NAK_EN) == USB_WORKINGMODE_USB_TOKEN_NOEOP_NAK_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable answering a data packet that lost its EOP with a NAK handshake.
  * @note   Only has an effect while @ref LL_USB_EnableDataNoEOPDetect() is on. The NAK is sent after bit 64byte+8byte+11 of the packet.
  * @rmtoll WORKINGMODE  USB_DATA_NOEOP_NAK_EN LL_USB_EnableDataNoEOPNAK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableDataNoEOPNAK(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DATA_NOEOP_NAK_EN);
}

/**
  * @brief  Disable answering a data packet that lost its EOP with a NAK handshake.
  * @rmtoll WORKINGMODE  USB_DATA_NOEOP_NAK_EN LL_USB_DisableDataNoEOPNAK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableDataNoEOPNAK(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DATA_NOEOP_NAK_EN);
}

/**
  * @brief  Check whether answering a data packet that lost its EOP with a NAK handshake is enabled.
  * @rmtoll WORKINGMODE  USB_DATA_NOEOP_NAK_EN LL_USB_IsEnabledDataNoEOPNAK
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledDataNoEOPNAK(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DATA_NOEOP_NAK_EN) == USB_WORKINGMODE_USB_DATA_NOEOP_NAK_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable detection of a token packet that ran past 32 full-speed bit times without an EOP.
  * @note   On detection the controller resets its internal state machine so the next packet is received normally, and sets the NOEOP_ERR flag.
  * @rmtoll WORKINGMODE  USB_TOKEN_NOEOP_EN LL_USB_EnableTokenNoEOPDetect
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableTokenNoEOPDetect(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_TOKEN_NOEOP_EN);
}

/**
  * @brief  Disable detection of a token packet that ran past 32 full-speed bit times without an EOP.
  * @rmtoll WORKINGMODE  USB_TOKEN_NOEOP_EN LL_USB_DisableTokenNoEOPDetect
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableTokenNoEOPDetect(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_TOKEN_NOEOP_EN);
}

/**
  * @brief  Check whether detection of a token packet that ran past 32 full-speed bit times without an EOP is enabled.
  * @rmtoll WORKINGMODE  USB_TOKEN_NOEOP_EN LL_USB_IsEnabledTokenNoEOPDetect
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledTokenNoEOPDetect(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_TOKEN_NOEOP_EN) == USB_WORKINGMODE_USB_TOKEN_NOEOP_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable detection of a data packet that ran past 64+8 bytes without an EOP.
  * @note   On detection the controller resets its internal state machine so the next packet is received normally, and sets the NOEOP_ERR flag.
  * @rmtoll WORKINGMODE  USB_DATA_NOEOP_EN LL_USB_EnableDataNoEOPDetect
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableDataNoEOPDetect(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DATA_NOEOP_EN);
}

/**
  * @brief  Disable detection of a data packet that ran past 64+8 bytes without an EOP.
  * @rmtoll WORKINGMODE  USB_DATA_NOEOP_EN LL_USB_DisableDataNoEOPDetect
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableDataNoEOPDetect(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DATA_NOEOP_EN);
}

/**
  * @brief  Check whether detection of a data packet that ran past 64+8 bytes without an EOP is enabled.
  * @rmtoll WORKINGMODE  USB_DATA_NOEOP_EN LL_USB_IsEnabledDataNoEOPDetect
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledDataNoEOPDetect(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DATA_NOEOP_EN) == USB_WORKINGMODE_USB_DATA_NOEOP_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set the bus speed.
  * @note   USB_WORKINGMODE bit 0: this chip only supports full speed, and full speed is the reset value. @ref LL_USB_SPEED_LOW is listed because the field exists, not because it works here.
  * @rmtoll WORKINGMODE  SPEED_MODE    LL_USB_SetSpeedMode
  * @param  USBx USB instance
  * @param  SpeedMode This parameter can be one of the following values:
  *         @arg @ref LL_USB_SPEED_LOW
  *         @arg @ref LL_USB_SPEED_FULL
  * @retval None
  */
__STATIC_INLINE void LL_USB_SetSpeedMode(USB_TypeDef *USBx, uint32_t SpeedMode)
{
  MODIFY_REG(USBx->WORKINGMODE, USB_WORKINGMODE_SPEED_MODE, SpeedMode);
}

/**
  * @brief  Get the bus speed.
  * @rmtoll WORKINGMODE  SPEED_MODE    LL_USB_GetSpeedMode
  * @param  USBx USB instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_USB_SPEED_LOW
  *         @arg @ref LL_USB_SPEED_FULL
  */
__STATIC_INLINE uint32_t LL_USB_GetSpeedMode(const USB_TypeDef *USBx)
{
  return (uint32_t)(READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_SPEED_MODE));
}

/**
  * @brief  Connect the device to the bus by switching on both DP pull-up resistors.
  * @note   The device is disconnected out of reset; set USB_WORKINGMODE[4] and USB_WORKINGMODE[6] once the initialisation is finished to let the host see the device.
  * @note   This is the soft-connect control. There is no separate transceiver power bit: the PHY is running as long as USB_SUSPEND is clear and the 48 MHz clock is present.
  * @rmtoll WORKINGMODE  USB_DPPU      LL_USB_Connect\n
  *         WORKINGMODE  USB_DPPU_LO   LL_USB_Connect
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_Connect(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DPPU | USB_WORKINGMODE_USB_DPPU_LO);
}

/**
  * @brief  Disconnect the device from the bus by switching off both DP pull-up resistors.
  * @note   The host sees this as an unplug, which is the usual way to force a re-enumeration.
  * @rmtoll WORKINGMODE  USB_DPPU      LL_USB_Disconnect\n
  *         WORKINGMODE  USB_DPPU_LO   LL_USB_Disconnect
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_Disconnect(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DPPU | USB_WORKINGMODE_USB_DPPU_LO);
}

/**
  * @brief  Check whether the device is connected, that is whether both pull-ups are on.
  * @rmtoll WORKINGMODE  USB_DPPU      LL_USB_IsConnected\n
  *         WORKINGMODE  USB_DPPU_LO   LL_USB_IsConnected
  * @param  USBx USB instance
  * @retval State of the pair of bits (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsConnected(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_DPPU | USB_WORKINGMODE_USB_DPPU_LO)
           == (USB_WORKINGMODE_USB_DPPU | USB_WORKINGMODE_USB_DPPU_LO)) ? 1UL : 0UL);
}

/**
  * @brief  Reset the device address, the transfer state machines and the FIFOs.
  * @note   USB_WORKINGMODE bit 2. The bit is not self-clearing: the manual requires the software to write 0 after every reset operation, so this function writes the 1 and then the 0.
  * @note   The bit is held for 16 NOPs before it is cleared: the reset logic runs on the 48 MHz USB clock and two back-to-back stores from a 288 MHz core can be shorter than one of its periods. The vendor demos put 4..8 NOPs there.
  * @note   Everything else in WORKINGMODE is preserved.
  * @rmtoll WORKINGMODE  USB_FORCE_RST LL_USB_ForceReset
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ForceReset(USB_TypeDef *USBx)
{
  uint32_t hold;

  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_FORCE_RST);
  for (hold = 0U; hold < 16U; hold++)
  {
    __NOP();
  }
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_FORCE_RST);
}

/**
  * @brief  Check whether the controller is held in its software reset.
  * @note   A 1 here means a previous @ref LL_USB_ForceReset() did not complete, because the function always writes the bit back to 0.
  * @rmtoll WORKINGMODE  USB_FORCE_RST LL_USB_IsForceReset
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsForceReset(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_FORCE_RST) == USB_WORKINGMODE_USB_FORCE_RST) ? 1UL : 0UL);
}

/**
  * @brief  Get the state of the DP and DM lines.
  * @note   USB_WORKINGMODE bits 9:8, read-only: bit 8 is DM, bit 9 is DP.
  * @note   The named combinations come from the USB 2.0 full-speed signalling, not from the manual.
  * @rmtoll WORKINGMODE  USB_LINE_STATE LL_USB_GetLineState
  * @param  USBx USB instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_USB_LINE_STATE_SE0
  *         @arg @ref LL_USB_LINE_STATE_K
  *         @arg @ref LL_USB_LINE_STATE_J
  *         @arg @ref LL_USB_LINE_STATE_SE1
  */
__STATIC_INLINE uint32_t LL_USB_GetLineState(const USB_TypeDef *USBx)
{
  return (uint32_t)(READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_LINE_STATE));
}

/**
  * @}
  */

/** @defgroup USB_LL_EF_Device Device address, SETUP packet and bus information
  * @{
  */

/**
  * @brief  Set the device address.
  * @note   The controller completes the SET_ADDRESS request on its own and writes this register itself, which is why the manual describes the field as read-only even though it lists it R/W.
  * @note   A stack normally only uses this to force the address back to 0 after a bus reset. The vendor HAL writes the register for address 0 and for no other value.
  * @rmtoll ADDR         USB_ADDR      LL_USB_SetDeviceAddress
  * @param  USBx USB instance
  * @param  Address This parameter must be a number between 0 and 127
  * @retval None
  */
__STATIC_INLINE void LL_USB_SetDeviceAddress(USB_TypeDef *USBx, uint32_t Address)
{
  MODIFY_REG(USBx->ADDR, USB_ADDR_USB_ADDR, Address << USB_ADDR_USB_ADDR_Pos);
}

/**
  * @brief  Get the device address the controller currently answers to.
  * @note   Reading 0 after the SETADDR flag means the host addressed the device back to the default state.
  * @rmtoll ADDR         USB_ADDR      LL_USB_GetDeviceAddress
  * @param  USBx USB instance
  * @retval Value between 0 and 127
  */
__STATIC_INLINE uint32_t LL_USB_GetDeviceAddress(const USB_TypeDef *USBx)
{
  return (uint32_t)(READ_BIT(USBx->ADDR, USB_ADDR_USB_ADDR) >> USB_ADDR_USB_ADDR_Pos);
}

/**
  * @brief  Get bytes 0 to 3 of the last SETUP data packet.
  * @note   Read-only. Valid once the SUDAV flag is set. Byte 0 of the packet is in bits 7:0.
  * @rmtoll SETUP03DATA  SETUP_0_3_DATA LL_USB_GetSetupData0
  * @param  USBx USB instance
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_USB_GetSetupData0(const USB_TypeDef *USBx)
{
  return (uint32_t)(READ_REG(USBx->SETUP03DATA));
}

/**
  * @brief  Get bytes 4 to 7 of the last SETUP data packet.
  * @note   Read-only. Byte 4 of the packet is in bits 7:0.
  * @rmtoll SETUP47DATA  SETUP_4_7_DATA LL_USB_GetSetupData1
  * @param  USBx USB instance
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_USB_GetSetupData1(const USB_TypeDef *USBx)
{
  return (uint32_t)(READ_REG(USBx->SETUP47DATA));
}

/**
  * @brief  Copy the eight bytes of the last SETUP data packet into a buffer.
  * @note   The SETUP stage of every control transfer ends with the SUDAV interrupt, and the eight bytes are then in SETUP03DATA and SETUP47DATA. The data stage, if any, and the status stage follow on EP0 and are distinguished by the EP0_OUT and EP0_IN flags; the controller does not tag the stages itself, the stack tracks them.
  * @note   The bytes are written in bus order, so pData[0] is bmRequestType.
  * @rmtoll SETUP03DATA  SETUP_0_3_DATA LL_USB_ReadSetupPacket\n
  *         SETUP47DATA  SETUP_4_7_DATA LL_USB_ReadSetupPacket
  * @param  USBx USB instance
  * @param  pData Pointer to an array of at least 8 bytes
  * @retval None
  */
__STATIC_INLINE void LL_USB_ReadSetupPacket(const USB_TypeDef *USBx, uint8_t *pData)
{
  uint32_t low  = READ_REG(USBx->SETUP03DATA);
  uint32_t high = READ_REG(USBx->SETUP47DATA);

  pData[0] = (uint8_t)(low & 0xFFU);
  pData[1] = (uint8_t)((low >> 8) & 0xFFU);
  pData[2] = (uint8_t)((low >> 16) & 0xFFU);
  pData[3] = (uint8_t)((low >> 24) & 0xFFU);
  pData[4] = (uint8_t)(high & 0xFFU);
  pData[5] = (uint8_t)((high >> 8) & 0xFFU);
  pData[6] = (uint8_t)((high >> 16) & 0xFFU);
  pData[7] = (uint8_t)((high >> 24) & 0xFFU);
}

/**
  * @brief  Get the PID of the packet the controller is handling.
  * @note   Read-only. The manual gives no encoding table; the four bits are the PID field of the USB 2.0 packet identifier.
  * @rmtoll CURRENTPID   CURRENT_PID   LL_USB_GetCurrentPID
  * @param  USBx USB instance
  * @retval Value between 0 and 15
  */
__STATIC_INLINE uint32_t LL_USB_GetCurrentPID(const USB_TypeDef *USBx)
{
  return (uint32_t)(READ_BIT(USBx->CURRENTPID, USB_CURRENTPID_CURRENT_PID) >> USB_CURRENTPID_CURRENT_PID_Pos);
}

/**
  * @brief  Get the current frame number.
  * @note   Read-only, 11 bits, reset value 0x3F.
  * @rmtoll CURRENTFRAMENUMBER CURRENT_FRAME_NUMBER LL_USB_GetFrameNumber
  * @param  USBx USB instance
  * @retval Value between 0 and 0x7FF
  */
__STATIC_INLINE uint32_t LL_USB_GetFrameNumber(const USB_TypeDef *USBx)
{
  return (uint32_t)(READ_BIT(USBx->CURRENTFRAMENUMBER, USB_CURRENTFRAMENUMBER_CURRENT_FRAME_NUMBER)
                    >> USB_CURRENTFRAMENUMBER_CURRENT_FRAME_NUMBER_Pos);
}

/**
  * @brief  Get the number of packets received with a CRC error.
  * @note   Read-only, 8 bits. The counter is cleared by a USB bus reset and cannot be cleared by software.
  * @rmtoll CRCERRORCNT  CRC_ERROR_CNT LL_USB_GetCRCErrorCount
  * @param  USBx USB instance
  * @retval Value between 0 and 255
  */
__STATIC_INLINE uint32_t LL_USB_GetCRCErrorCount(const USB_TypeDef *USBx)
{
  return (uint32_t)(READ_BIT(USBx->CRCERRORCNT, USB_CRCERRORCNT_CRC_ERROR_CNT) >> USB_CRCERRORCNT_CRC_ERROR_CNT_Pos);
}

/**
  * @brief  Set the reset / resume / suspend detection threshold.
  * @note   One unit is 2.5 us, that is 120 cycles of the 48 MHz clock, and the threshold is (Threshold + 1) units: 0 gives 2.5 us, 1 gives 5.0 us and the reset value 0xFF gives 640 us.
  * @note   @ref __LL_USB_CALC_STATUS_DETECT() converts a duration in nanoseconds into this field.
  * @rmtoll STATUSDETECTCNT USB_STATUS_DETECT_CNT LL_USB_SetStatusDetectThreshold
  * @param  USBx USB instance
  * @param  Threshold This parameter must be a number between @ref LL_USB_STATUS_DETECT_MIN and @ref LL_USB_STATUS_DETECT_MAX
  * @retval None
  */
__STATIC_INLINE void LL_USB_SetStatusDetectThreshold(USB_TypeDef *USBx, uint32_t Threshold)
{
  MODIFY_REG(USBx->STATUSDETECTCNT, USB_STATUSDETECTCNT_USB_STATUS_DETECT_CNT,
             Threshold << USB_STATUSDETECTCNT_USB_STATUS_DETECT_CNT_Pos);
}

/**
  * @brief  Get the reset / resume / suspend detection threshold.
  * @rmtoll STATUSDETECTCNT USB_STATUS_DETECT_CNT LL_USB_GetStatusDetectThreshold
  * @param  USBx USB instance
  * @retval Value between 0 and 255
  */
__STATIC_INLINE uint32_t LL_USB_GetStatusDetectThreshold(const USB_TypeDef *USBx)
{
  return (uint32_t)(READ_BIT(USBx->STATUSDETECTCNT, USB_STATUSDETECTCNT_USB_STATUS_DETECT_CNT)
                    >> USB_STATUSDETECTCNT_USB_STATUS_DETECT_CNT_Pos);
}

/**
  * @}
  */

/** @defgroup USB_LL_EF_EP_CSR Endpoint control register, safe access
  * @{
  */

/**
  * @brief  Read the raw endpoint control register.
  * @note   This is the unfiltered word. Do not feed it back into the register: see @ref LL_USB_ModifyEndpointCSR().
  * @rmtoll EPxCSR       EPxCSR        LL_USB_GetEndpointCSR
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_USB_GetEndpointCSR(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  return (uint32_t)(READ_REG(USBx->EPxCSR[Endpoint]));
}

/**
  * @brief  Read the endpoint control register with every self-acting bit removed, ready to be written back.
  * @note   USB_EP0CSR mixes plain state bits with bits that act when a 1 is written (FIFOCLR, DATA_START, RECEIVED_DONE, IN_TOGGLE_CTRL_EN, OUT_TOGGLE_CTRL_En) and with SEND_STALL_DONE, which is cleared by writing a 1. Writing such a word back unchanged would re-trigger an action or silently clear the STALL-done flag, so this function masks all of them out.
  * @note   EP0 additionally has SEND_STALL as an action bit: USB_EP0CSR bit 12 is write-only there and one write sends one STALL, while on EP1..EP4 (bit 12) it is a read/write level that must be preserved.
  * @rmtoll EPxCSR       EPxCSR        LL_USB_GetEndpointCSRForModify
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_USB_GetEndpointCSRForModify(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t action = (Endpoint == LL_USB_ENDPOINT_0) ? USB_EP0CSR_ACTION_Msk : USB_EPxCSR_ACTION_Msk;

  return (uint32_t)(READ_REG(USBx->EPxCSR[Endpoint]) & ~action);
}

/**
  * @brief  Read-modify-write one endpoint control register safely.
  * @note   This is the recipe every endpoint function of this driver uses and the one a caller must use for any bit combination the driver does not already expose:
  * @note     (1) tmp = READ_REG(EPxCSR[ep]) & ~action bits;
  * @note     (2) tmp = (tmp & ~ClearMask) | SetMask;
  * @note     (3) WRITE_REG(EPxCSR[ep], tmp).
  * @note   The write is a single store, which is what the toggle-commit pairs need: IN_TOGGLE_VALUE only takes effect when IN_TOGGLE_CTRL_EN is 1 in the same word, and OUT_TOGGLE_WANT only when OUT_TOGGLE_CTRL_En is.
  * @rmtoll EPxCSR       EPxCSR        LL_USB_ModifyEndpointCSR
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  ClearMask Bits to clear in the preserved part of the register
  * @param  SetMask Bits to set, including any write-1-to-act bit that should fire
  * @retval None
  */
__STATIC_INLINE void LL_USB_ModifyEndpointCSR(USB_TypeDef *USBx, uint32_t Endpoint,
                                             uint32_t ClearMask, uint32_t SetMask)
{
  WRITE_REG(USBx->EPxCSR[Endpoint],
            (LL_USB_GetEndpointCSRForModify(USBx, Endpoint) & ~ClearMask) | SetMask);
}

/**
  * @}
  */

/** @defgroup USB_LL_EF_EP_Config Endpoint configuration
  * @{
  */

/**
  * @brief  Enable one endpoint.
  * @note   USB_EP0CSR bit 8. All five endpoints are already enabled after reset: EPxCSR resets to 0x00000100.
  * @note   Applied through @ref LL_USB_ModifyEndpointCSR(), so no action bit of EPxCSR is disturbed.
  * @rmtoll EPxCSR       EPx_EN        LL_USB_EnableEndpoint
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableEndpoint(USB_TypeDef *USBx, uint32_t Endpoint)
{
  LL_USB_ModifyEndpointCSR(USBx, Endpoint, 0U, USB_EP0CSR_EP0_EN_Msk);
}

/**
  * @brief  Disable one endpoint.
  * @note   A disabled endpoint does not answer its token packets at all.
  * @rmtoll EPxCSR       EPx_EN        LL_USB_DisableEndpoint
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableEndpoint(USB_TypeDef *USBx, uint32_t Endpoint)
{
  LL_USB_ModifyEndpointCSR(USBx, Endpoint, USB_EP0CSR_EP0_EN_Msk, 0U);
}

/**
  * @brief  Check whether one endpoint is enabled.
  * @rmtoll EPxCSR       EPx_EN        LL_USB_IsEnabledEndpoint
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledEndpoint(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  return ((READ_BIT(USBx->EPxCSR[Endpoint], USB_EP0CSR_EP0_EN_Msk) == USB_EP0CSR_EP0_EN_Msk) ? 1UL : 0UL);
}

/**
  * @brief  Set the bus endpoint number answered by EP1, EP2, EP3 or EP4.
  * @note   The register resets to 0x00004321, so EP1..EP4 already answer to bus endpoint numbers 1..4.
  * @note   EP0 has no field in this register: it is always bus endpoint 0. Calling this with @ref LL_USB_ENDPOINT_0 is a programming error and the function does nothing for it.
  * @rmtoll EPADDR       EPx_ADDR      LL_USB_SetEndpointAddress
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT except @ref LL_USB_ENDPOINT_0
  * @param  Address This parameter must be a number between @ref LL_USB_EP_ADDRESS_MIN and @ref LL_USB_EP_ADDRESS_MAX
  * @retval None
  */
__STATIC_INLINE void LL_USB_SetEndpointAddress(USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Address)
{
  uint32_t shift = (Endpoint - 1U) * USB_EPADDR_FIELD_WIDTH;

  MODIFY_REG(USBx->EPADDR, USB_EPADDR_EP1_ADDR_Msk << shift, Address << shift);
}

/**
  * @brief  Get the bus endpoint number answered by EP1, EP2, EP3 or EP4.
  * @note   EP0 has no field in this register; it always answers bus endpoint 0.
  * @rmtoll EPADDR       EPx_ADDR      LL_USB_GetEndpointAddress
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT except @ref LL_USB_ENDPOINT_0
  * @retval Value between 0 and 15
  */
__STATIC_INLINE uint32_t LL_USB_GetEndpointAddress(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t shift = (Endpoint - 1U) * USB_EPADDR_FIELD_WIDTH;

  return (uint32_t)((READ_REG(USBx->EPADDR) >> shift) & (USB_EPADDR_EP1_ADDR_Msk >> USB_EPADDR_EP1_ADDR_Pos));
}

/**
  * @}
  */

/** @defgroup USB_LL_EF_EP_Transfer Endpoint transfers
  * @{
  */

/**
  * @brief  Reset the FIFO pointer of one endpoint.
  * @note   USB_EP0CSR bit 9, write-1-to-act. Do this before filling the buffer for an IN packet if a previous transfer was abandoned.
  * @rmtoll EPxCSR       EPx_FIFOCLR   LL_USB_ClearEndpointFIFO
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearEndpointFIFO(USB_TypeDef *USBx, uint32_t Endpoint)
{
  LL_USB_ModifyEndpointCSR(USBx, Endpoint, 0U, USB_EP0CSR_EP0_FIFOCLR_Msk);
}

/**
  * @brief  Start the transmission of the data already in the endpoint buffer.
  * @note   The IN sequence: write the data to EPxFIFO or EPxMEM, write the byte count with @ref LL_USB_SetEndpointTransmitByteCount(), call this function, then poll @ref LL_USB_IsActiveFlag_EP_ACK() for completion.
  * @note   USB_EP0CSR bit 24: this write also clears the RECEIVED_ACK flag of the endpoint, which is why the flag has no clear bit of its own.
  * @rmtoll EPxCSR       EPx_DATA_START LL_USB_StartEndpointTransmit
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_StartEndpointTransmit(USB_TypeDef *USBx, uint32_t Endpoint)
{
  LL_USB_ModifyEndpointCSR(USBx, Endpoint, 0U, USB_EP0CSR_EP0_DATA_START_Msk);
}

/**
  * @brief  Declare the received packet read and re-arm the endpoint for the next OUT or SETUP.
  * @note   USB_EP0CSR bit 11 and the manual's OUT transfer flow: this write puts the FIFO back into its ready state. Until it is done the controller answers the next OUT or SETUP token with NAK.
  * @note   Call it after reading EPxCSR[7:0] and draining the buffer, never before.
  * @rmtoll EPxCSR       EPx_RECEIVED_DONE LL_USB_SetEndpointReceiveDone
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_SetEndpointReceiveDone(USB_TypeDef *USBx, uint32_t Endpoint)
{
  LL_USB_ModifyEndpointCSR(USBx, Endpoint, 0U, USB_EP0CSR_EP0_RECEIVED_DONE_Msk);
}

/**
  * @brief  Get the number of bytes the endpoint received in the last OUT or SETUP packet.
  * @note   The received length lives in the endpoint control register itself, EPxCSR[7:0], not in a separate counter. It is valid while the EPx_OUT flag is set and before @ref LL_USB_SetEndpointReceiveDone() is called.
  * @note   The value is always smaller than or equal to the 64-byte maximum packet size; a longer packet raises DATA_BYTE_MORETHAN_64 instead.
  * @rmtoll EPxCSR       EPx_RECEIVED_BYTE LL_USB_GetEndpointReceivedByteCount
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval Value between 0 and 64
  */
__STATIC_INLINE uint32_t LL_USB_GetEndpointReceivedByteCount(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  return (uint32_t)(READ_BIT(USBx->EPxCSR[Endpoint], USB_EP0CSR_EP0_RECEIVED_BYTE_Msk)
                    >> USB_EP0CSR_EP0_RECEIVED_BYTE_Pos);
}

/**
  * @brief  Set the number of bytes the endpoint will send on the next IN token.
  * @note   Write it after filling the buffer and before @ref LL_USB_StartEndpointTransmit().
  * @note   Write 0 to send a zero-length packet, which is how the status stage of a control transfer is answered.
  * @rmtoll EPxSENDBN    EPx_SEND_BYTE LL_USB_SetEndpointTransmitByteCount
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Size This parameter must be a number between 0 and @ref LL_USB_MAX_PACKET_SIZE
  * @retval None
  */
__STATIC_INLINE void LL_USB_SetEndpointTransmitByteCount(USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Size)
{
  MODIFY_REG(USBx->EPxSENDBN[Endpoint], USB_EP0SENDBN_EP0_SEND_BYTE_Msk,
             Size << USB_EP0SENDBN_EP0_SEND_BYTE_Pos);
}

/**
  * @brief  Get the number of bytes the endpoint is set to send.
  * @rmtoll EPxSENDBN    EPx_SEND_BYTE LL_USB_GetEndpointTransmitByteCount
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval Value between 0 and 255
  */
__STATIC_INLINE uint32_t LL_USB_GetEndpointTransmitByteCount(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  return (uint32_t)(READ_BIT(USBx->EPxSENDBN[Endpoint], USB_EP0SENDBN_EP0_SEND_BYTE_Msk)
                    >> USB_EP0SENDBN_EP0_SEND_BYTE_Pos);
}

/**
  * @}
  */

/** @defgroup USB_LL_EF_EP_Stall Endpoint STALL
  * @{
  */

/**
  * @brief  Make the endpoint answer with a STALL handshake.
  * @note   The two halves of the controller behave differently and the driver keeps the difference. On EP0 (bit 12) the bit is write-only and one write sends exactly one STALL, so this function must be called again for every transaction that has to be stalled. On EP1..EP4 (bit 12) the bit is a level: the endpoint keeps stalling until @ref LL_USB_ClearEndpointStall() removes it.
  * @note   Completion is reported by the SEND_STALL_DONE flag, @ref LL_USB_IsActiveFlag_EP_STALL_DONE().
  * @rmtoll EPxCSR       EPx_SEND_STALL LL_USB_SendEndpointStall
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_SendEndpointStall(USB_TypeDef *USBx, uint32_t Endpoint)
{
  LL_USB_ModifyEndpointCSR(USBx, Endpoint, 0U, USB_EP0CSR_EP0_SEND_STALL_Msk);
}

/**
  * @brief  Stop an endpoint from stalling.
  * @note   Clears SEND_STALL on EP1..EP4, where it is a level (bit 12). On EP0 the bit is write-only and one-shot, so there is nothing to clear and this call has no effect there.
  * @note   A CLEAR_FEATURE(ENDPOINT_HALT) must also put the data toggle back to DATA0 with @ref LL_USB_SetEndpointDataINToggle() / @ref LL_USB_SetEndpointDataOUTToggle(); the controller does not do that by itself.
  * @rmtoll EPxCSR       EPx_SEND_STALL LL_USB_ClearEndpointStall
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearEndpointStall(USB_TypeDef *USBx, uint32_t Endpoint)
{
  LL_USB_ModifyEndpointCSR(USBx, Endpoint, USB_EP0CSR_EP0_SEND_STALL_Msk, 0U);
}

/**
  * @brief  Check whether the endpoint is set to answer with a STALL handshake.
  * @note   Only meaningful on EP1..EP4, where SEND_STALL is a readable level. On EP0 the bit is write-only and always reads 0.
  * @rmtoll EPxCSR       EPx_SEND_STALL LL_USB_IsEndpointStalled
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEndpointStalled(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  return ((READ_BIT(USBx->EPxCSR[Endpoint], USB_EP0CSR_EP0_SEND_STALL_Msk) == USB_EP0CSR_EP0_SEND_STALL_Msk) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the endpoint finished sending a STALL handshake.
  * @note   USB_EP0CSR bit 13.
  * @rmtoll EPxCSR       EPx_SEND_STALL_DONE LL_USB_IsActiveFlag_EP_STALL_DONE
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_EP_STALL_DONE(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  return ((READ_BIT(USBx->EPxCSR[Endpoint], USB_EP0CSR_EP0_SEND_STALL_DONE_Msk)
           == USB_EP0CSR_EP0_SEND_STALL_DONE_Msk) ? 1UL : 0UL);
}

/**
  * @brief  Clear the STALL-sent flag of one endpoint.
  * @note   USB_EP0CSR bit 13 describes the bit as write-1-to-clear for all five endpoints, but lists it R/W on EP0 and R on EP1..EP4. The driver follows the description; on EP1..EP4 the write may be ignored by the silicon.
  * @note   @warning The read/write attribute of this bit is inconsistent inside the manual. Confirm on hardware that the flag really clears on EP1..EP4 before relying on it.
  * @rmtoll EPxCSR       EPx_SEND_STALL_DONE LL_USB_ClearFlag_EP_STALL_DONE
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_EP_STALL_DONE(USB_TypeDef *USBx, uint32_t Endpoint)
{
  LL_USB_ModifyEndpointCSR(USBx, Endpoint, 0U, USB_EP0CSR_EP0_SEND_STALL_DONE_Msk);
}

/**
  * @}
  */

/** @defgroup USB_LL_EF_EP_Toggle Endpoint data toggle
  * @{
  */

/**
  * @brief  Set the data toggle the endpoint will use for its next IN packet.
  * @note   USB_EP0CSR bits 14 and 15. The value bit alone does nothing: it is only taken when IN_TOGGLE_CTRL_EN is written 1 in the same store, which this function does.
  * @note   Set DATA0 after a CLEAR_FEATURE(ENDPOINT_HALT) and at the start of the data stage of a control transfer, where the first packet is DATA1.
  * @rmtoll EPxCSR       EPx_IN_TOGGLE_VALUE   LL_USB_SetEndpointDataINToggle\n
  *         EPxCSR       EPx_IN_TOGGLE_CTRL_EN LL_USB_SetEndpointDataINToggle
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Toggle This parameter can be one of the following values:
  *         @arg @ref LL_USB_IN_TOGGLE_DATA0
  *         @arg @ref LL_USB_IN_TOGGLE_DATA1
  * @retval None
  */
__STATIC_INLINE void LL_USB_SetEndpointDataINToggle(USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Toggle)
{
  LL_USB_ModifyEndpointCSR(USBx, Endpoint, USB_EP0CSR_EP0_IN_TOGGLE_VALUE_Msk,
                           Toggle | USB_EP0CSR_EP0_IN_TOGGLE_CTRL_EN_Msk);
}

/**
  * @brief  Get the data toggle the endpoint will use for its next IN packet.
  * @note   USB_EP0CSR bit 14: reading returns the current IN toggle, writing changes the comparison value.
  * @rmtoll EPxCSR       EPx_IN_TOGGLE_VALUE LL_USB_GetEndpointDataINToggle
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_USB_IN_TOGGLE_DATA0
  *         @arg @ref LL_USB_IN_TOGGLE_DATA1
  */
__STATIC_INLINE uint32_t LL_USB_GetEndpointDataINToggle(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  return (uint32_t)(READ_BIT(USBx->EPxCSR[Endpoint], USB_EP0CSR_EP0_IN_TOGGLE_VALUE_Msk));
}

/**
  * @brief  Flip the data toggle the endpoint will use for its next IN packet.
  * @note   Reads the current value, inverts it and commits it with IN_TOGGLE_CTRL_EN in one store. The hardware advances the toggle on its own for a normal transfer; this is for the cases where the software has to force it.
  * @rmtoll EPxCSR       EPx_IN_TOGGLE_VALUE   LL_USB_ToggleEndpointDataIN\n
  *         EPxCSR       EPx_IN_TOGGLE_CTRL_EN LL_USB_ToggleEndpointDataIN
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_ToggleEndpointDataIN(USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t csr = LL_USB_GetEndpointCSRForModify(USBx, Endpoint);

  WRITE_REG(USBx->EPxCSR[Endpoint],
            (csr ^ USB_EP0CSR_EP0_IN_TOGGLE_VALUE_Msk) | USB_EP0CSR_EP0_IN_TOGGLE_CTRL_EN_Msk);
}

/**
  * @brief  Set the data toggle the endpoint expects on its next OUT or SETUP packet.
  * @note   USB_EP0CSR bits 17 and 18. The value bit alone does nothing: it is only taken when OUT_TOGGLE_CTRL_En is written 1 in the same store, which this function does.
  * @note   A SETUP packet is always DATA0, so a stack resets the OUT toggle to DATA0 when it sees SUDAV.
  * @rmtoll EPxCSR       EPx_OUT_TOGGLE_WANT    LL_USB_SetEndpointDataOUTToggle\n
  *         EPxCSR       EPx_OUT_TOGGLE_CTRL_En LL_USB_SetEndpointDataOUTToggle
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Toggle This parameter can be one of the following values:
  *         @arg @ref LL_USB_OUT_TOGGLE_DATA0
  *         @arg @ref LL_USB_OUT_TOGGLE_DATA1
  * @retval None
  */
__STATIC_INLINE void LL_USB_SetEndpointDataOUTToggle(USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Toggle)
{
  LL_USB_ModifyEndpointCSR(USBx, Endpoint, USB_EP0CSR_EP0_OUT_TOGGLE_WANT_Msk,
                           Toggle | USB_EP0CSR_EP0_OUT_TOGGLE_CTRL_En_Msk);
}

/**
  * @brief  Get the data toggle the endpoint expects on its next OUT or SETUP packet.
  * @rmtoll EPxCSR       EPx_OUT_TOGGLE_WANT LL_USB_GetEndpointDataOUTToggle
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_USB_OUT_TOGGLE_DATA0
  *         @arg @ref LL_USB_OUT_TOGGLE_DATA1
  */
__STATIC_INLINE uint32_t LL_USB_GetEndpointDataOUTToggle(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  return (uint32_t)(READ_BIT(USBx->EPxCSR[Endpoint], USB_EP0CSR_EP0_OUT_TOGGLE_WANT_Msk));
}

/**
  * @brief  Flip the data toggle the endpoint expects on its next OUT or SETUP packet.
  * @note   Reads the current value, inverts it and commits it with OUT_TOGGLE_CTRL_En in one store.
  * @rmtoll EPxCSR       EPx_OUT_TOGGLE_WANT    LL_USB_ToggleEndpointDataOUT\n
  *         EPxCSR       EPx_OUT_TOGGLE_CTRL_En LL_USB_ToggleEndpointDataOUT
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_ToggleEndpointDataOUT(USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t csr = LL_USB_GetEndpointCSRForModify(USBx, Endpoint);

  WRITE_REG(USBx->EPxCSR[Endpoint],
            (csr ^ USB_EP0CSR_EP0_OUT_TOGGLE_WANT_Msk) | USB_EP0CSR_EP0_OUT_TOGGLE_CTRL_En_Msk);
}

/**
  * @brief  Get the data toggle that was actually carried by the last OUT or SETUP packet.
  * @note   USB_EP0CSR bit 16, read-only. Compare it with @ref LL_USB_GetEndpointDataOUTToggle() to see what the host sent.
  * @rmtoll EPxCSR       EPx_OUT_TOGGLE_VALUE LL_USB_GetEndpointReceivedToggle
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval Returned value can be 0 for DATA0 or @ref USB_EP0CSR_EP0_OUT_TOGGLE_VALUE_Msk for DATA1
  */
__STATIC_INLINE uint32_t LL_USB_GetEndpointReceivedToggle(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  return (uint32_t)(READ_BIT(USBx->EPxCSR[Endpoint], USB_EP0CSR_EP0_OUT_TOGGLE_VALUE_Msk));
}

/**
  * @brief  Check whether the last OUT or SETUP packet arrived with the wrong data toggle.
  * @note   USB_EP0CSR bit 19, read-only. The global TOGGLE_STATE_ERR interrupt covers the same condition for all endpoints.
  * @rmtoll EPxCSR       EPx_OUT_TOGGLE_STATE LL_USB_IsActiveFlag_EP_TOGGLE_ERROR
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_EP_TOGGLE_ERROR(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  return ((READ_BIT(USBx->EPxCSR[Endpoint], USB_EP0CSR_EP0_OUT_TOGGLE_STATE_Msk)
           == USB_EP0CSR_EP0_OUT_TOGGLE_STATE_Msk) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the host acknowledged the last IN packet of the endpoint.
  * @note   USB_EP0CSR bit 24, read-only. It is the completion poll of the IN sequence.
  * @note   There is no clear bit: the flag is cleared by a USB bus reset or by the next @ref LL_USB_StartEndpointTransmit().
  * @rmtoll EPxCSR       EPx_RECEIVED_ACK LL_USB_IsActiveFlag_EP_ACK_RECEIVED
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_EP_ACK_RECEIVED(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  return ((READ_BIT(USBx->EPxCSR[Endpoint], USB_EP0CSR_EP0_RECEIVED_ACK_Msk)
           == USB_EP0CSR_EP0_RECEIVED_ACK_Msk) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup USB_LL_EF_Data FIFO and packet memory access
  * @{
  */

/**
  * @brief  Write one word into the FIFO window of an endpoint.
  * @note   The FIFO window only supports 32-bit accesses. A byte or halfword access to EPxFIFO is not allowed; use the packet memory window instead when byte access is needed.
  * @note   The FIFO pointer advances on its own; reset it with @ref LL_USB_ClearEndpointFIFO().
  * @rmtoll EPxFIFO      EPxFIFO       LL_USB_WriteFIFO
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Data Word to push into the FIFO
  * @retval None
  */
__STATIC_INLINE void LL_USB_WriteFIFO(USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Data)
{
  WRITE_REG(USBx->EPxFIFO[Endpoint], Data);
}

/**
  * @brief  Read one word from the FIFO window of an endpoint.
  * @note   32-bit accesses only.
  * @rmtoll EPxFIFO      EPxFIFO       LL_USB_ReadFIFO
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_USB_ReadFIFO(USB_TypeDef *USBx, uint32_t Endpoint)
{
  return (uint32_t)(READ_REG(USBx->EPxFIFO[Endpoint]));
}

/**
  * @brief  Write one 8-bit value into the packet memory of an endpoint.
  * @note   The packet memory window supports 8, 16 and 32-bit accesses, unlike the FIFO window which is 32-bit only.
  * @note   Each endpoint owns a fixed 64-byte window and there is no buffer descriptor to program: EP0MEM 0x200, EP1MEM 0x240, EP2MEM 0x280, EP3MEM 0x2C0, EP4MEM 0x300.
  * @rmtoll EPxMEM       EPxMEM        LL_USB_WritePacketMemory8
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Offset Byte offset inside the 64-byte window of the endpoint
  * @param  Data Value to store
  * @retval None
  */
__STATIC_INLINE void LL_USB_WritePacketMemory8(USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Offset, uint8_t Data)
{
  *__LL_USB_PMA(USBx, Endpoint, Offset) = Data;
}

/**
  * @brief  Read one 8-bit value from the packet memory of an endpoint.
  * @note   8, 16 and 32-bit accesses are all allowed on this window.
  * @rmtoll EPxMEM       EPxMEM        LL_USB_ReadPacketMemory8
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Offset Byte offset inside the 64-byte window of the endpoint
  * @retval Stored value
  */
__STATIC_INLINE uint8_t LL_USB_ReadPacketMemory8(const USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Offset)
{
  return *__LL_USB_PMA_RO(USBx, Endpoint, Offset);
}

/**
  * @brief  Write one 16-bit value into the packet memory of an endpoint.
  * @note   The packet memory window supports 8, 16 and 32-bit accesses, unlike the FIFO window which is 32-bit only. @p Offset must be a multiple of 2.
  * @note   Each endpoint owns a fixed 64-byte window and there is no buffer descriptor to program: EP0MEM 0x200, EP1MEM 0x240, EP2MEM 0x280, EP3MEM 0x2C0, EP4MEM 0x300.
  * @rmtoll EPxMEM       EPxMEM        LL_USB_WritePacketMemory16
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Offset Byte offset inside the 64-byte window of the endpoint
  * @param  Data Value to store
  * @retval None
  */
__STATIC_INLINE void LL_USB_WritePacketMemory16(USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Offset, uint16_t Data)
{
  *(__IO uint16_t *)(void *)__LL_USB_PMA(USBx, Endpoint, Offset) = Data;
}

/**
  * @brief  Read one 16-bit value from the packet memory of an endpoint.
  * @note   8, 16 and 32-bit accesses are all allowed on this window. @p Offset must be a multiple of 2.
  * @rmtoll EPxMEM       EPxMEM        LL_USB_ReadPacketMemory16
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Offset Byte offset inside the 64-byte window of the endpoint
  * @retval Stored value
  */
__STATIC_INLINE uint16_t LL_USB_ReadPacketMemory16(const USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Offset)
{
  return *(const __IO uint16_t *)(const void *)__LL_USB_PMA_RO(USBx, Endpoint, Offset);
}

/**
  * @brief  Write one 32-bit value into the packet memory of an endpoint.
  * @note   The packet memory window supports 8, 16 and 32-bit accesses, unlike the FIFO window which is 32-bit only. @p Offset must be a multiple of 4.
  * @note   Each endpoint owns a fixed 64-byte window and there is no buffer descriptor to program: EP0MEM 0x200, EP1MEM 0x240, EP2MEM 0x280, EP3MEM 0x2C0, EP4MEM 0x300.
  * @rmtoll EPxMEM       EPxMEM        LL_USB_WritePacketMemory32
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Offset Byte offset inside the 64-byte window of the endpoint
  * @param  Data Value to store
  * @retval None
  */
__STATIC_INLINE void LL_USB_WritePacketMemory32(USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Offset, uint32_t Data)
{
  *(__IO uint32_t *)(void *)__LL_USB_PMA(USBx, Endpoint, Offset) = Data;
}

/**
  * @brief  Read one 32-bit value from the packet memory of an endpoint.
  * @note   8, 16 and 32-bit accesses are all allowed on this window. @p Offset must be a multiple of 4.
  * @rmtoll EPxMEM       EPxMEM        LL_USB_ReadPacketMemory32
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Offset Byte offset inside the 64-byte window of the endpoint
  * @retval Stored value
  */
__STATIC_INLINE uint32_t LL_USB_ReadPacketMemory32(const USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Offset)
{
  return *(const __IO uint32_t *)(const void *)__LL_USB_PMA_RO(USBx, Endpoint, Offset);
}

/**
  * @}
  */

/** @defgroup USB_LL_EF_IT Interrupt management
  * @{
  */

/**
  * @brief  Enable a set of interrupt sources.
  * @note   The bit numbering of INTEN, INTSTATRAW and INTCLR is the same, so one @ref USB_LL_EC_IT constant covers all three.
  * @rmtoll INTEN        INTEN         LL_USB_EnableIT
  * @param  USBx USB instance
  * @param  Sources Any combination of @ref USB_LL_EC_IT
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT(USB_TypeDef *USBx, uint32_t Sources)
{
  SET_BIT(USBx->INTEN, Sources);
}

/**
  * @brief  Disable a set of interrupt sources.
  * @rmtoll INTEN        INTEN         LL_USB_DisableIT
  * @param  USBx USB instance
  * @param  Sources Any combination of @ref USB_LL_EC_IT
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT(USB_TypeDef *USBx, uint32_t Sources)
{
  CLEAR_BIT(USBx->INTEN, Sources);
}

/**
  * @brief  Read the whole interrupt enable register.
  * @rmtoll INTEN        INTEN         LL_USB_ReadEnabledIT
  * @param  USBx USB instance
  * @retval Any combination of @ref USB_LL_EC_IT
  */
__STATIC_INLINE uint32_t LL_USB_ReadEnabledIT(const USB_TypeDef *USBx)
{
  return (uint32_t)(READ_REG(USBx->INTEN));
}

/**
  * @brief  Read the whole raw status register.
  * @note   INTSTATRAW shows a source whether or not its INTEN bit is set, so an interrupt handler must mask it with @ref LL_USB_ReadEnabledIT() itself if it only wants the enabled ones.
  * @rmtoll INTSTATRAW   INTSTATRAW    LL_USB_ReadFlag
  * @param  USBx USB instance
  * @retval Any combination of @ref USB_LL_EC_IT
  */
__STATIC_INLINE uint32_t LL_USB_ReadFlag(const USB_TypeDef *USBx)
{
  return (uint32_t)(READ_REG(USBx->INTSTATRAW));
}

/**
  * @brief  Check whether all the given raw flags are set.
  * @rmtoll INTSTATRAW   INTSTATRAW    LL_USB_IsActiveFlag
  * @param  USBx USB instance
  * @param  Flags Any combination of @ref USB_LL_EC_IT
  * @retval State of the flags (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag(const USB_TypeDef *USBx, uint32_t Flags)
{
  return ((READ_BIT(USBx->INTSTATRAW, Flags) == Flags) ? 1UL : 0UL);
}

/**
  * @brief  Clear a set of raw flags.
  * @note   INTCLR is write-1-to-clear and clears itself afterwards, so it is written and never read-modify-written. Writing a 0 to a bit leaves the matching raw flag untouched.
  * @rmtoll INTCLR       INTCLR        LL_USB_ClearFlag
  * @param  USBx USB instance
  * @param  Flags Any combination of @ref USB_LL_EC_IT
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag(USB_TypeDef *USBx, uint32_t Flags)
{
  WRITE_REG(USBx->INTCLR, Flags);
}

/**
  * @brief  Enable the BUS_RESET interrupt.
  * @note   Host issued a bus reset.
  * @rmtoll INTEN        BUS_RESET_EN  LL_USB_EnableIT_BUS_RESET
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_BUS_RESET(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_BUS_RESET_EN);
}

/**
  * @brief  Disable the BUS_RESET interrupt.
  * @rmtoll INTEN        BUS_RESET_EN  LL_USB_DisableIT_BUS_RESET
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_BUS_RESET(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_BUS_RESET_EN);
}

/**
  * @brief  Check whether the BUS_RESET interrupt is enabled.
  * @rmtoll INTEN        BUS_RESET_EN  LL_USB_IsEnabledIT_BUS_RESET
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_BUS_RESET(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_BUS_RESET_EN) == USB_INTEN_BUS_RESET_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the BUS_RESET raw flag.
  * @note   Host issued a bus reset.
  * @rmtoll INTSTATRAW   BUS_RESET_RAW LL_USB_IsActiveFlag_BUS_RESET
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_BUS_RESET(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_BUS_RESET_RAW) == USB_INTSTATRAW_BUS_RESET_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the BUS_RESET raw flag.
  * @rmtoll INTCLR       BUS_RESET_CLR LL_USB_ClearFlag_BUS_RESET
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_BUS_RESET(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_BUS_RESET_CLR);
}

/**
  * @brief  Enable the SUSPEND interrupt.
  * @note   Host suspended the bus.
  * @rmtoll INTEN        SUSPEND_EN    LL_USB_EnableIT_SUSPEND
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_SUSPEND(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_SUSPEND_EN);
}

/**
  * @brief  Disable the SUSPEND interrupt.
  * @rmtoll INTEN        SUSPEND_EN    LL_USB_DisableIT_SUSPEND
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_SUSPEND(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_SUSPEND_EN);
}

/**
  * @brief  Check whether the SUSPEND interrupt is enabled.
  * @rmtoll INTEN        SUSPEND_EN    LL_USB_IsEnabledIT_SUSPEND
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_SUSPEND(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_SUSPEND_EN) == USB_INTEN_SUSPEND_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the SUSPEND raw flag.
  * @note   Host suspended the bus.
  * @rmtoll INTSTATRAW   SUSPEND_RAW   LL_USB_IsActiveFlag_SUSPEND
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_SUSPEND(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_SUSPEND_RAW) == USB_INTSTATRAW_SUSPEND_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the SUSPEND raw flag.
  * @rmtoll INTCLR       SUSPEND_CLR   LL_USB_ClearFlag_SUSPEND
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_SUSPEND(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_SUSPEND_CLR);
}

/**
  * @brief  Enable the RESUME interrupt.
  * @note   Host resumed the bus.
  * @rmtoll INTEN        RESUME_EN     LL_USB_EnableIT_RESUME
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_RESUME(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_RESUME_EN);
}

/**
  * @brief  Disable the RESUME interrupt.
  * @rmtoll INTEN        RESUME_EN     LL_USB_DisableIT_RESUME
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_RESUME(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_RESUME_EN);
}

/**
  * @brief  Check whether the RESUME interrupt is enabled.
  * @rmtoll INTEN        RESUME_EN     LL_USB_IsEnabledIT_RESUME
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_RESUME(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_RESUME_EN) == USB_INTEN_RESUME_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the RESUME raw flag.
  * @note   Host resumed the bus.
  * @rmtoll INTSTATRAW   RESUME_RAW    LL_USB_IsActiveFlag_RESUME
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_RESUME(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_RESUME_RAW) == USB_INTSTATRAW_RESUME_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the RESUME raw flag.
  * @rmtoll INTCLR       RESUME_CLR    LL_USB_ClearFlag_RESUME
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_RESUME(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_RESUME_CLR);
}

/**
  * @brief  Enable the SOF interrupt.
  * @note   Start-of-frame packet received.
  * @rmtoll INTEN        SOF_EN        LL_USB_EnableIT_SOF
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_SOF(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_SOF_EN);
}

/**
  * @brief  Disable the SOF interrupt.
  * @rmtoll INTEN        SOF_EN        LL_USB_DisableIT_SOF
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_SOF(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_SOF_EN);
}

/**
  * @brief  Check whether the SOF interrupt is enabled.
  * @rmtoll INTEN        SOF_EN        LL_USB_IsEnabledIT_SOF
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_SOF(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_SOF_EN) == USB_INTEN_SOF_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the SOF raw flag.
  * @note   Start-of-frame packet received.
  * @rmtoll INTSTATRAW   SOF_RAW       LL_USB_IsActiveFlag_SOF
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_SOF(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_SOF_RAW) == USB_INTSTATRAW_SOF_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the SOF raw flag.
  * @rmtoll INTCLR       SOF_CLR       LL_USB_ClearFlag_SOF
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_SOF(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_SOF_CLR);
}

/**
  * @brief  Enable the SETUPTOK interrupt.
  * @note   SETUP token packet received.
  * @rmtoll INTEN        SETUPTOK_EN   LL_USB_EnableIT_SETUPTOK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_SETUPTOK(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_SETUPTOK_EN);
}

/**
  * @brief  Disable the SETUPTOK interrupt.
  * @rmtoll INTEN        SETUPTOK_EN   LL_USB_DisableIT_SETUPTOK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_SETUPTOK(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_SETUPTOK_EN);
}

/**
  * @brief  Check whether the SETUPTOK interrupt is enabled.
  * @rmtoll INTEN        SETUPTOK_EN   LL_USB_IsEnabledIT_SETUPTOK
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_SETUPTOK(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_SETUPTOK_EN) == USB_INTEN_SETUPTOK_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the SETUPTOK raw flag.
  * @note   SETUP token packet received.
  * @rmtoll INTSTATRAW   SETUPTOK_RAW  LL_USB_IsActiveFlag_SETUPTOK
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_SETUPTOK(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_SETUPTOK_RAW) == USB_INTSTATRAW_SETUPTOK_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the SETUPTOK raw flag.
  * @rmtoll INTCLR       SETUPTOK_CLR  LL_USB_ClearFlag_SETUPTOK
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_SETUPTOK(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_SETUPTOK_CLR);
}

/**
  * @brief  Enable the SUDAV interrupt.
  * @note   SETUP data packet received and available in SETUP03DATA / SETUP47DATA.
  * @rmtoll INTEN        SUDAV_EN      LL_USB_EnableIT_SUDAV
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_SUDAV(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_SUDAV_EN);
}

/**
  * @brief  Disable the SUDAV interrupt.
  * @rmtoll INTEN        SUDAV_EN      LL_USB_DisableIT_SUDAV
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_SUDAV(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_SUDAV_EN);
}

/**
  * @brief  Check whether the SUDAV interrupt is enabled.
  * @rmtoll INTEN        SUDAV_EN      LL_USB_IsEnabledIT_SUDAV
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_SUDAV(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_SUDAV_EN) == USB_INTEN_SUDAV_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the SUDAV raw flag.
  * @note   SETUP data packet received and available in SETUP03DATA / SETUP47DATA.
  * @rmtoll INTSTATRAW   SUDAV_RAW     LL_USB_IsActiveFlag_SUDAV
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_SUDAV(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_SUDAV_RAW) == USB_INTSTATRAW_SUDAV_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the SUDAV raw flag.
  * @rmtoll INTCLR       SUDAV_CLR     LL_USB_ClearFlag_SUDAV
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_SUDAV(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_SUDAV_CLR);
}

/**
  * @brief  Enable the TURNAROUND_ERROR interrupt.
  * @note   The ACK the host had to send timed out.
  * @rmtoll INTEN        TURNAROUND_ERROR_EN LL_USB_EnableIT_TURNAROUND_ERROR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_TURNAROUND_ERROR(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_TURNAROUND_ERROR_EN);
}

/**
  * @brief  Disable the TURNAROUND_ERROR interrupt.
  * @rmtoll INTEN        TURNAROUND_ERROR_EN LL_USB_DisableIT_TURNAROUND_ERROR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_TURNAROUND_ERROR(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_TURNAROUND_ERROR_EN);
}

/**
  * @brief  Check whether the TURNAROUND_ERROR interrupt is enabled.
  * @rmtoll INTEN        TURNAROUND_ERROR_EN LL_USB_IsEnabledIT_TURNAROUND_ERROR
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_TURNAROUND_ERROR(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_TURNAROUND_ERROR_EN) == USB_INTEN_TURNAROUND_ERROR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the TURNAROUND_ERROR raw flag.
  * @note   The ACK the host had to send timed out.
  * @rmtoll INTSTATRAW   TURNAROUND_ERROR_RAW LL_USB_IsActiveFlag_TURNAROUND_ERROR
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_TURNAROUND_ERROR(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_TURNAROUND_ERROR_RAW) == USB_INTSTATRAW_TURNAROUND_ERROR_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the TURNAROUND_ERROR raw flag.
  * @rmtoll INTCLR       TURNAROUND_ERROR_CLR LL_USB_ClearFlag_TURNAROUND_ERROR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_TURNAROUND_ERROR(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_TURNAROUND_ERROR_CLR);
}

/**
  * @brief  Enable the SETADDR interrupt.
  * @note   The host completed SET_ADDRESS and the controller took the new address.
  * @rmtoll INTEN        SETADDR_EN    LL_USB_EnableIT_SETADDR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_SETADDR(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_SETADDR_EN);
}

/**
  * @brief  Disable the SETADDR interrupt.
  * @rmtoll INTEN        SETADDR_EN    LL_USB_DisableIT_SETADDR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_SETADDR(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_SETADDR_EN);
}

/**
  * @brief  Check whether the SETADDR interrupt is enabled.
  * @rmtoll INTEN        SETADDR_EN    LL_USB_IsEnabledIT_SETADDR
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_SETADDR(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_SETADDR_EN) == USB_INTEN_SETADDR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the SETADDR raw flag.
  * @note   The host completed SET_ADDRESS and the controller took the new address.
  * @rmtoll INTSTATRAW   SETADDR_RAW   LL_USB_IsActiveFlag_SETADDR
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_SETADDR(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_SETADDR_RAW) == USB_INTSTATRAW_SETADDR_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the SETADDR raw flag.
  * @rmtoll INTCLR       SETADDR_CLR   LL_USB_ClearFlag_SETADDR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_SETADDR(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_SETADDR_CLR);
}

/**
  * @brief  Enable the CRC_ERR interrupt.
  * @note   CRC error in a received token or data packet.
  * @rmtoll INTEN        CRC_ERR_EN    LL_USB_EnableIT_CRC_ERR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_CRC_ERR(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_CRC_ERR_EN);
}

/**
  * @brief  Disable the CRC_ERR interrupt.
  * @rmtoll INTEN        CRC_ERR_EN    LL_USB_DisableIT_CRC_ERR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_CRC_ERR(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_CRC_ERR_EN);
}

/**
  * @brief  Check whether the CRC_ERR interrupt is enabled.
  * @rmtoll INTEN        CRC_ERR_EN    LL_USB_IsEnabledIT_CRC_ERR
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_CRC_ERR(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_CRC_ERR_EN) == USB_INTEN_CRC_ERR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the CRC_ERR raw flag.
  * @note   CRC error in a received token or data packet.
  * @rmtoll INTSTATRAW   CRC_ERR_RAW   LL_USB_IsActiveFlag_CRC_ERR
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_CRC_ERR(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_CRC_ERR_RAW) == USB_INTSTATRAW_CRC_ERR_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the CRC_ERR raw flag.
  * @rmtoll INTCLR       CRC_ERR_CLR   LL_USB_ClearFlag_CRC_ERR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_CRC_ERR(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_CRC_ERR_CLR);
}

/**
  * @brief  Enable the DATA_BYTE_MORETHAN_64 interrupt.
  * @note   Received data packet longer than the 64-byte maximum packet size.
  * @rmtoll INTEN        DATA_BYTE_MORETHAN_64_EN LL_USB_EnableIT_DATA_BYTE_MORETHAN_64
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_DATA_BYTE_MORETHAN_64(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_DATA_BYTE_MORETHAN_64_EN);
}

/**
  * @brief  Disable the DATA_BYTE_MORETHAN_64 interrupt.
  * @rmtoll INTEN        DATA_BYTE_MORETHAN_64_EN LL_USB_DisableIT_DATA_BYTE_MORETHAN_64
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_DATA_BYTE_MORETHAN_64(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_DATA_BYTE_MORETHAN_64_EN);
}

/**
  * @brief  Check whether the DATA_BYTE_MORETHAN_64 interrupt is enabled.
  * @rmtoll INTEN        DATA_BYTE_MORETHAN_64_EN LL_USB_IsEnabledIT_DATA_BYTE_MORETHAN_64
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_DATA_BYTE_MORETHAN_64(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_DATA_BYTE_MORETHAN_64_EN) == USB_INTEN_DATA_BYTE_MORETHAN_64_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the DATA_BYTE_MORETHAN_64 raw flag.
  * @note   Received data packet longer than the 64-byte maximum packet size.
  * @rmtoll INTSTATRAW   DATA_BYTE_MORETHAN_64_RAW LL_USB_IsActiveFlag_DATA_BYTE_MORETHAN_64
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_DATA_BYTE_MORETHAN_64(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_DATA_BYTE_MORETHAN_64_RAW) == USB_INTSTATRAW_DATA_BYTE_MORETHAN_64_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the DATA_BYTE_MORETHAN_64 raw flag.
  * @rmtoll INTCLR       DATA_BYTE_MORETHAN_64_CLR LL_USB_ClearFlag_DATA_BYTE_MORETHAN_64
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_DATA_BYTE_MORETHAN_64(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_DATA_BYTE_MORETHAN_64_CLR);
}

/**
  * @brief  Enable the NOEOP_ERR interrupt.
  * @note   A token or data packet ran past its length limit without an EOP.
  * @rmtoll INTEN        NOEOP_ERR_EN  LL_USB_EnableIT_NOEOP_ERR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_NOEOP_ERR(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_NOEOP_ERR_EN);
}

/**
  * @brief  Disable the NOEOP_ERR interrupt.
  * @rmtoll INTEN        NOEOP_ERR_EN  LL_USB_DisableIT_NOEOP_ERR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_NOEOP_ERR(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_NOEOP_ERR_EN);
}

/**
  * @brief  Check whether the NOEOP_ERR interrupt is enabled.
  * @rmtoll INTEN        NOEOP_ERR_EN  LL_USB_IsEnabledIT_NOEOP_ERR
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_NOEOP_ERR(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_NOEOP_ERR_EN) == USB_INTEN_NOEOP_ERR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the NOEOP_ERR raw flag.
  * @note   A token or data packet ran past its length limit without an EOP.
  * @rmtoll INTSTATRAW   NOEOP_ERR_RAW LL_USB_IsActiveFlag_NOEOP_ERR
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_NOEOP_ERR(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_NOEOP_ERR_RAW) == USB_INTSTATRAW_NOEOP_ERR_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the NOEOP_ERR raw flag.
  * @rmtoll INTCLR       NOEOP_ERR_CLR LL_USB_ClearFlag_NOEOP_ERR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_NOEOP_ERR(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_NOEOP_ERR_CLR);
}

/**
  * @brief  Enable the TOGGLE_STATE_ERR interrupt.
  * @note   Data toggle mismatch on an IN, OUT or SETUP transaction.
  * @rmtoll INTEN        TOGGLE_STATE_ERR_EN LL_USB_EnableIT_TOGGLE_STATE_ERR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_TOGGLE_STATE_ERR(USB_TypeDef *USBx)
{
  SET_BIT(USBx->INTEN, USB_INTEN_TOGGLE_STATE_ERR_EN);
}

/**
  * @brief  Disable the TOGGLE_STATE_ERR interrupt.
  * @rmtoll INTEN        TOGGLE_STATE_ERR_EN LL_USB_DisableIT_TOGGLE_STATE_ERR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_TOGGLE_STATE_ERR(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_TOGGLE_STATE_ERR_EN);
}

/**
  * @brief  Check whether the TOGGLE_STATE_ERR interrupt is enabled.
  * @rmtoll INTEN        TOGGLE_STATE_ERR_EN LL_USB_IsEnabledIT_TOGGLE_STATE_ERR
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_TOGGLE_STATE_ERR(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTEN, USB_INTEN_TOGGLE_STATE_ERR_EN) == USB_INTEN_TOGGLE_STATE_ERR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Check the TOGGLE_STATE_ERR raw flag.
  * @note   Data toggle mismatch on an IN, OUT or SETUP transaction.
  * @rmtoll INTSTATRAW   TOGGLE_STATE_ERR_RAW LL_USB_IsActiveFlag_TOGGLE_STATE_ERR
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_TOGGLE_STATE_ERR(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->INTSTATRAW, USB_INTSTATRAW_TOGGLE_STATE_ERR_RAW) == USB_INTSTATRAW_TOGGLE_STATE_ERR_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Clear the TOGGLE_STATE_ERR raw flag.
  * @rmtoll INTCLR       TOGGLE_STATE_ERR_CLR LL_USB_ClearFlag_TOGGLE_STATE_ERR
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_TOGGLE_STATE_ERR(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_TOGGLE_STATE_ERR_CLR);
}

/**
  * @brief  Enable the EP_IN interrupt of one endpoint.
  * @note   Set when the endpoint received an IN token (bits 6, 9, 12, 15, 18).
  * @rmtoll INTEN        EP_IN         LL_USB_EnableIT_EP_IN
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_EP_IN(USB_TypeDef *USBx, uint32_t Endpoint)
{
  SET_BIT(USBx->INTEN, USB_INTEN_EP0_IN_EN_Msk << (Endpoint * USB_IT_EP_STRIDE));
}

/**
  * @brief  Disable the EP_IN interrupt of one endpoint.
  * @rmtoll INTEN        EP_IN         LL_USB_DisableIT_EP_IN
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_EP_IN(USB_TypeDef *USBx, uint32_t Endpoint)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_EP0_IN_EN_Msk << (Endpoint * USB_IT_EP_STRIDE));
}

/**
  * @brief  Check whether the EP_IN interrupt of one endpoint is enabled.
  * @rmtoll INTEN        EP_IN         LL_USB_IsEnabledIT_EP_IN
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_EP_IN(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t mask = USB_INTEN_EP0_IN_EN_Msk << (Endpoint * USB_IT_EP_STRIDE);

  return ((READ_BIT(USBx->INTEN, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Check the EP_IN raw flag of one endpoint.
  * @note   Set when the endpoint received an IN token (bits 6, 9, 12, 15, 18).
  * @rmtoll INTSTATRAW   EP_IN         LL_USB_IsActiveFlag_EP_IN
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_EP_IN(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t mask = USB_INTSTATRAW_EP0_IN_RAW_Msk << (Endpoint * USB_IT_EP_STRIDE);

  return ((READ_BIT(USBx->INTSTATRAW, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Clear the EP_IN raw flag of one endpoint.
  * @rmtoll INTCLR       EP_IN         LL_USB_ClearFlag_EP_IN
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_EP_IN(USB_TypeDef *USBx, uint32_t Endpoint)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_EP0_IN_CLR_Msk << (Endpoint * USB_IT_EP_STRIDE));
}

/**
  * @brief  Enable the EP_OUT interrupt of one endpoint.
  * @note   Set when valid OUT data entered the endpoint FIFO (bits 7, 10, 13, 16, 19).
  * @rmtoll INTEN        EP_OUT        LL_USB_EnableIT_EP_OUT
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_EP_OUT(USB_TypeDef *USBx, uint32_t Endpoint)
{
  SET_BIT(USBx->INTEN, USB_INTEN_EP0_OUT_EN_Msk << (Endpoint * USB_IT_EP_STRIDE));
}

/**
  * @brief  Disable the EP_OUT interrupt of one endpoint.
  * @rmtoll INTEN        EP_OUT        LL_USB_DisableIT_EP_OUT
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_EP_OUT(USB_TypeDef *USBx, uint32_t Endpoint)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_EP0_OUT_EN_Msk << (Endpoint * USB_IT_EP_STRIDE));
}

/**
  * @brief  Check whether the EP_OUT interrupt of one endpoint is enabled.
  * @rmtoll INTEN        EP_OUT        LL_USB_IsEnabledIT_EP_OUT
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_EP_OUT(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t mask = USB_INTEN_EP0_OUT_EN_Msk << (Endpoint * USB_IT_EP_STRIDE);

  return ((READ_BIT(USBx->INTEN, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Check the EP_OUT raw flag of one endpoint.
  * @note   Set when valid OUT data entered the endpoint FIFO (bits 7, 10, 13, 16, 19).
  * @rmtoll INTSTATRAW   EP_OUT        LL_USB_IsActiveFlag_EP_OUT
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_EP_OUT(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t mask = USB_INTSTATRAW_EP0_OUT_RAW_Msk << (Endpoint * USB_IT_EP_STRIDE);

  return ((READ_BIT(USBx->INTSTATRAW, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Clear the EP_OUT raw flag of one endpoint.
  * @rmtoll INTCLR       EP_OUT        LL_USB_ClearFlag_EP_OUT
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_EP_OUT(USB_TypeDef *USBx, uint32_t Endpoint)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_EP0_OUT_CLR_Msk << (Endpoint * USB_IT_EP_STRIDE));
}

/**
  * @brief  Enable the EP_ACK interrupt of one endpoint.
  * @note   Set when the endpoint sent or received an ACK handshake (bits 8, 11, 14, 17, 20).
  * @rmtoll INTEN        EP_ACK        LL_USB_EnableIT_EP_ACK
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_EP_ACK(USB_TypeDef *USBx, uint32_t Endpoint)
{
  SET_BIT(USBx->INTEN, USB_INTEN_EP0_ACK_EN_Msk << (Endpoint * USB_IT_EP_STRIDE));
}

/**
  * @brief  Disable the EP_ACK interrupt of one endpoint.
  * @rmtoll INTEN        EP_ACK        LL_USB_DisableIT_EP_ACK
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_EP_ACK(USB_TypeDef *USBx, uint32_t Endpoint)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_EP0_ACK_EN_Msk << (Endpoint * USB_IT_EP_STRIDE));
}

/**
  * @brief  Check whether the EP_ACK interrupt of one endpoint is enabled.
  * @rmtoll INTEN        EP_ACK        LL_USB_IsEnabledIT_EP_ACK
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_EP_ACK(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t mask = USB_INTEN_EP0_ACK_EN_Msk << (Endpoint * USB_IT_EP_STRIDE);

  return ((READ_BIT(USBx->INTEN, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Check the EP_ACK raw flag of one endpoint.
  * @note   Set when the endpoint sent or received an ACK handshake (bits 8, 11, 14, 17, 20).
  * @rmtoll INTSTATRAW   EP_ACK        LL_USB_IsActiveFlag_EP_ACK
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_EP_ACK(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t mask = USB_INTSTATRAW_EP0_ACK_RAW_Msk << (Endpoint * USB_IT_EP_STRIDE);

  return ((READ_BIT(USBx->INTSTATRAW, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Clear the EP_ACK raw flag of one endpoint.
  * @rmtoll INTCLR       EP_ACK        LL_USB_ClearFlag_EP_ACK
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_EP_ACK(USB_TypeDef *USBx, uint32_t Endpoint)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_EP0_ACK_CLR_Msk << (Endpoint * USB_IT_EP_STRIDE));
}

/**
  * @brief  Enable the EP_IN_HANDSHAKE_ERR interrupt of one endpoint.
  * @note   Set when the host did not ACK an IN transaction of the endpoint (bits 25..29). While the flag is set the controller NAKs every further IN on that endpoint, so it must be cleared to restart it.
  * @rmtoll INTEN        EP_IN_HANDSHAKE_ERR LL_USB_EnableIT_EP_IN_HANDSHAKE_ERR
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_EP_IN_HANDSHAKE_ERR(USB_TypeDef *USBx, uint32_t Endpoint)
{
  SET_BIT(USBx->INTEN, USB_INTEN_EP0_IN_HANDSHAKE_ERR_EN_Msk << Endpoint);
}

/**
  * @brief  Disable the EP_IN_HANDSHAKE_ERR interrupt of one endpoint.
  * @rmtoll INTEN        EP_IN_HANDSHAKE_ERR LL_USB_DisableIT_EP_IN_HANDSHAKE_ERR
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_EP_IN_HANDSHAKE_ERR(USB_TypeDef *USBx, uint32_t Endpoint)
{
  CLEAR_BIT(USBx->INTEN, USB_INTEN_EP0_IN_HANDSHAKE_ERR_EN_Msk << Endpoint);
}

/**
  * @brief  Check whether the EP_IN_HANDSHAKE_ERR interrupt of one endpoint is enabled.
  * @rmtoll INTEN        EP_IN_HANDSHAKE_ERR LL_USB_IsEnabledIT_EP_IN_HANDSHAKE_ERR
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_EP_IN_HANDSHAKE_ERR(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t mask = USB_INTEN_EP0_IN_HANDSHAKE_ERR_EN_Msk << Endpoint;

  return ((READ_BIT(USBx->INTEN, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Check the EP_IN_HANDSHAKE_ERR raw flag of one endpoint.
  * @note   Set when the host did not ACK an IN transaction of the endpoint (bits 25..29). While the flag is set the controller NAKs every further IN on that endpoint, so it must be cleared to restart it.
  * @rmtoll INTSTATRAW   EP_IN_HANDSHAKE_ERR LL_USB_IsActiveFlag_EP_IN_HANDSHAKE_ERR
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsActiveFlag_EP_IN_HANDSHAKE_ERR(const USB_TypeDef *USBx, uint32_t Endpoint)
{
  uint32_t mask = USB_INTSTATRAW_EP0_IN_HANDSHAKE_ERR_RAW_Msk << Endpoint;

  return ((READ_BIT(USBx->INTSTATRAW, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Clear the EP_IN_HANDSHAKE_ERR raw flag of one endpoint.
  * @rmtoll INTCLR       EP_IN_HANDSHAKE_ERR LL_USB_ClearFlag_EP_IN_HANDSHAKE_ERR
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearFlag_EP_IN_HANDSHAKE_ERR(USB_TypeDef *USBx, uint32_t Endpoint)
{
  WRITE_REG(USBx->INTCLR, USB_INTCLR_EP0_IN_HANDSHAKE_ERR_CLR_Msk << Endpoint);
}

/**
  * @brief  Enable the interrupt on a zero-length OUT data packet on EP0.
  * @note   USB_WORKINGMODE bit 25. This enable does not live in INTEN but in WORKINGMODE, so it is not covered by @ref LL_USB_EnableIT().
  * @note   A zero-length OUT packet on EP0 is the status stage of an IN control transfer, so this is how a stack is told that a control transfer finished.
  * @rmtoll WORKINGMODE  USB_EP0_ZOD_INTR_EN LL_USB_EnableIT_EP0_ZLP_OUT
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_EnableIT_EP0_ZLP_OUT(USB_TypeDef *USBx)
{
  SET_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_EP0_ZOD_INTR_EN);
}

/**
  * @brief  Disable the interrupt on a zero-length OUT data packet on EP0.
  * @rmtoll WORKINGMODE  USB_EP0_ZOD_INTR_EN LL_USB_DisableIT_EP0_ZLP_OUT
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_DisableIT_EP0_ZLP_OUT(USB_TypeDef *USBx)
{
  CLEAR_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_EP0_ZOD_INTR_EN);
}

/**
  * @brief  Check whether the zero-length OUT interrupt on EP0 is enabled.
  * @rmtoll WORKINGMODE  USB_EP0_ZOD_INTR_EN LL_USB_IsEnabledIT_EP0_ZLP_OUT
  * @param  USBx USB instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_USB_IsEnabledIT_EP0_ZLP_OUT(const USB_TypeDef *USBx)
{
  return ((READ_BIT(USBx->WORKINGMODE, USB_WORKINGMODE_USB_EP0_ZOD_INTR_EN)
           == USB_WORKINGMODE_USB_EP0_ZOD_INTR_EN) ? 1UL : 0UL);
}

/**
  * @brief  Clear every raw flag of the controller.
  * @note   Writes all ones into INTCLR, which is write-1-to-clear and self-clearing.
  * @rmtoll INTCLR       INTCLR        LL_USB_ClearAllFlags
  * @param  USBx USB instance
  * @retval None
  */
__STATIC_INLINE void LL_USB_ClearAllFlags(USB_TypeDef *USBx)
{
  WRITE_REG(USBx->INTCLR, LL_USB_IT_ALL);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup USB_LL_EF_Init Initialization and de-initialization functions
  * @{
  */
ErrorStatus LL_USB_Init(USB_TypeDef *USBx, const LL_USB_InitTypeDef *USB_InitStruct);
ErrorStatus LL_USB_DeInit(USB_TypeDef *USBx);
void        LL_USB_StructInit(LL_USB_InitTypeDef *USB_InitStruct);
/**
  * @}
  */

/** @defgroup USB_LL_EF_Buffer Block transfers to and from the endpoint buffers
  * @{
  */
void     LL_USB_WritePacketMemory(USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Offset,
                                  const uint8_t *pData, uint32_t Size);
void     LL_USB_ReadPacketMemory(const USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Offset,
                                 uint8_t *pData, uint32_t Size);
void     LL_USB_WriteFIFOBuffer(USB_TypeDef *USBx, uint32_t Endpoint, const uint8_t *pData, uint32_t Size);
void     LL_USB_ReadFIFOBuffer(USB_TypeDef *USBx, uint32_t Endpoint, uint8_t *pData, uint32_t Size);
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

#endif /* defined (USB) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_USB_H */
