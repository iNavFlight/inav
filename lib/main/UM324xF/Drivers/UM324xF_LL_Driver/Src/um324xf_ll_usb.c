/**
  ******************************************************************************
  * @file    um324xf_ll_usb.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   USB LL module driver.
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
#include "um324xf_ll_usb.h"
#include "um324xf_ll_rcm.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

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
/** @addtogroup USB_LL_Private_Constants
  * @{
  */

/* Kernel clock the controller needs. The manual defines the detection
   counter unit as 2.5 us = 120 cycles of "the 48M clock", which fixes the
   kernel clock at exactly 48 MHz. The chip only supports full speed
   (USB_WORKINGMODE bit 0), and the USB / SDIO divider chain is integer only,
   so nothing but an exact 48 MHz is acceptable. */
#define USB_KERNEL_CLOCK_HZ                48000000U

/* Reset values. None of the first four is zero. */
#define USB_WORKINGMODE_RESET_VALUE        0x00000009U  /*!< full speed + USB_BUS_AUTO_RST_EN */
#define USB_EPxCSR_RESET_VALUE             0x00000100U  /*!< every endpoint enabled */
#define USB_ADDR_RESET_VALUE               0x00000000U
#define USB_EPADDR_RESET_VALUE             0x00004321U  /*!< EP1..EP4 answer bus endpoints 1..4 */
#define USB_STATUSDETECTCNT_RESET_VALUE    0x000000FFU  /*!< 640 us detection threshold */
#define USB_EPxSENDBN_RESET_VALUE          0x00000000U

/* Number of bytes moved by one FIFO access. The FIFO window
   only supports 32-bit accesses. */
#define USB_FIFO_ACCESS_SIZE               4U

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @addtogroup USB_LL_Private_Macros
  * @{
  */

#define IS_LL_USB_ALL_INSTANCE(__INSTANCE__)   ((__INSTANCE__) == USB)

#define IS_LL_USB_ENDPOINT(__VALUE__)          ((__VALUE__) <= LL_USB_ENDPOINT_4)

#define IS_LL_USB_DATA_ENDPOINT(__VALUE__)     (((__VALUE__) >= LL_USB_ENDPOINT_1) \
                                             && ((__VALUE__) <= LL_USB_ENDPOINT_4))

#define IS_LL_USB_SPEED(__VALUE__)             (((__VALUE__) == LL_USB_SPEED_LOW) \
                                             || ((__VALUE__) == LL_USB_SPEED_FULL))

#define IS_LL_USB_BUS_AUTO_RESET(__VALUE__)    (((__VALUE__) == LL_USB_BUS_AUTO_RESET_DISABLE) \
                                             || ((__VALUE__) == LL_USB_BUS_AUTO_RESET_ENABLE))

#define IS_LL_USB_NAK_OPTION(__VALUE__)        (((__VALUE__) == LL_USB_NAK_DISABLE) \
                                             || ((__VALUE__) == LL_USB_NAK_ENABLE))

#define IS_LL_USB_NOEOP_DETECT(__VALUE__)      (((__VALUE__) == LL_USB_NOEOP_DETECT_DISABLE) \
                                             || ((__VALUE__) == LL_USB_NOEOP_DETECT_ENABLE))

/* The lower bound of both ranges is 0, so it is carried by the unsigned type
   itself and must not be written out: "(uint32_t)x >= 0U" is always true, and
   armclang says so (warning #186-D, pointless comparison of unsigned integer
   with zero). Only the upper bound is testable. @ref LL_USB_STATUS_DETECT_MIN
   and @ref LL_USB_EP_ADDRESS_MIN stay in the header because the parameter
   documentation names them, and IS_LL_USB_PACKET_SIZE below has always been
   written this way for the same reason. */
#define IS_LL_USB_STATUS_DETECT(__VALUE__)     ((__VALUE__) <= LL_USB_STATUS_DETECT_MAX)

#define IS_LL_USB_EP_ADDRESS(__VALUE__)        ((__VALUE__) <= LL_USB_EP_ADDRESS_MAX)

#define IS_LL_USB_PACKET_SIZE(__VALUE__)       ((__VALUE__) <= LL_USB_MAX_PACKET_SIZE)

#define IS_LL_USB_BUFFER_RANGE(__OFFSET__, __SIZE__) \
  (((__OFFSET__) + (__SIZE__)) <= LL_USB_PACKET_BUFFER_SIZE)

/* Hold USB_FORCE_RST for a few kernel-clock periods before the 0 is written
   back. The reset logic runs on the 48 MHz USB clock; two back-to-back stores
   from a 288 MHz core can be shorter than one of its periods (20.8 ns). The
   vendor demos put 4..8 NOPs between the two writes; 16 NOPs at 288 MHz are
   about 55 ns, more than two periods. */
#define USB_FORCE_RST_HOLD()                                                   \
  do                                                                           \
  {                                                                            \
    uint32_t hold;                                                             \
    for (hold = 0U; hold < 16U; hold++)                                        \
    {                                                                          \
      __NOP();                                                                 \
    }                                                                          \
  } while (0)

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @addtogroup USB_LL_Exported_Functions
  * @{
  */

/** @addtogroup USB_LL_EF_Init
  * @{
  */

/**
  * @brief  Initialize the USB device controller from an init structure.
  * @note   The AHB0 clock of the peripheral must already be on
  *         (@ref LL_AHB0_EnableClock with @ref LL_AHB0_PERIPH_USB) and the
  *         USB / SDIO kernel clock must already be programmed to 48 MHz
  *         (@ref LL_RCM_SetUSBSDIOPrescaler, @ref LL_RCM_USB_SDIO_DIV_7 with
  *         the reset PLL0 VCO of 336 MHz). The function reads
  *         @ref LL_RCM_GetUSBClockFreq() and refuses to touch the peripheral
  *         unless it reads exactly 48000000: the divider chain is integer only
  *         and full speed has no room for an approximate clock.
  * @note   The function starts with a USB_FORCE_RST pulse, which resets the
  *         device address, the transfer state machines and the FIFOs, and
  *         writes the 0 back that the manual requires for USB_WORKINGMODE bit 2.
  * @note   Every endpoint is left in its reset state, that is *enabled*, with
  *         its FIFO pointer reset and its send counter zeroed. Every interrupt
  *         is disabled and every raw flag cleared.
  * @note   The device is left disconnected: neither pull-up is switched on.
  *         Call @ref LL_USB_Connect() when the stack above is ready to
  *         enumerate.
  * @param  USBx USB instance
  * @param  USB_InitStruct pointer to a @ref LL_USB_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the USB registers are initialized
  *          - ERROR: the USB kernel clock is not 48 MHz
  */
ErrorStatus LL_USB_Init(USB_TypeDef *USBx, const LL_USB_InitTypeDef *USB_InitStruct)
{
  ErrorStatus status = SUCCESS;
  uint32_t workingmode;
  uint32_t endpoint;

  /* Check the parameters */
  assert_param(IS_LL_USB_ALL_INSTANCE(USBx));
  assert_param(IS_LL_USB_SPEED(USB_InitStruct->SpeedMode));
  assert_param(IS_LL_USB_BUS_AUTO_RESET(USB_InitStruct->BusAutoReset));
  assert_param(IS_LL_USB_NAK_OPTION(USB_InitStruct->CRCErrorNAK));
  assert_param(IS_LL_USB_NAK_OPTION(USB_InitStruct->INTimeoutNAK));
  assert_param(IS_LL_USB_NAK_OPTION(USB_InitStruct->MoreThan64NAK));
  assert_param(IS_LL_USB_NOEOP_DETECT(USB_InitStruct->TokenNoEOPDetect));
  assert_param(IS_LL_USB_NAK_OPTION(USB_InitStruct->TokenNoEOPNAK));
  assert_param(IS_LL_USB_NOEOP_DETECT(USB_InitStruct->DataNoEOPDetect));
  assert_param(IS_LL_USB_NAK_OPTION(USB_InitStruct->DataNoEOPNAK));
  assert_param(IS_LL_USB_STATUS_DETECT(USB_InitStruct->StatusDetectThreshold));
  assert_param(IS_LL_USB_EP_ADDRESS(USB_InitStruct->EP1Address));
  assert_param(IS_LL_USB_EP_ADDRESS(USB_InitStruct->EP2Address));
  assert_param(IS_LL_USB_EP_ADDRESS(USB_InitStruct->EP3Address));
  assert_param(IS_LL_USB_EP_ADDRESS(USB_InitStruct->EP4Address));

  if (LL_RCM_GetUSBClockFreq() != USB_KERNEL_CLOCK_HZ)
  {
    status = ERROR;
  }
  else
  {
    /* Reset the address, the state machines and the FIFOs. USB_WORKINGMODE
       bit 2 is not self-clearing, so the 0 has to be written back; the hold
       in between lets the 48 MHz domain see the pulse (vendor demos). */
    WRITE_REG(USBx->WORKINGMODE, USB_WORKINGMODE_USB_FORCE_RST);
    USB_FORCE_RST_HOLD();
    WRITE_REG(USBx->WORKINGMODE, 0U);
    USB_FORCE_RST_HOLD();

    workingmode = USB_InitStruct->SpeedMode | USB_InitStruct->BusAutoReset;

    if (USB_InitStruct->CRCErrorNAK == LL_USB_NAK_ENABLE)
    {
      workingmode |= USB_WORKINGMODE_USB_CRCERR_NAK_EN;
    }
    if (USB_InitStruct->INTimeoutNAK == LL_USB_NAK_ENABLE)
    {
      workingmode |= USB_WORKINGMODE_USB_IN_TIMEOUT_NAK_EN;
    }
    if (USB_InitStruct->MoreThan64NAK == LL_USB_NAK_ENABLE)
    {
      workingmode |= USB_WORKINGMODE_USB_MORETHAN64_NAK_EN;
    }
    if (USB_InitStruct->TokenNoEOPDetect == LL_USB_NOEOP_DETECT_ENABLE)
    {
      workingmode |= USB_WORKINGMODE_USB_TOKEN_NOEOP_EN;
    }
    if (USB_InitStruct->TokenNoEOPNAK == LL_USB_NAK_ENABLE)
    {
      workingmode |= USB_WORKINGMODE_USB_TOKEN_NOEOP_NAK_EN;
    }
    if (USB_InitStruct->DataNoEOPDetect == LL_USB_NOEOP_DETECT_ENABLE)
    {
      workingmode |= USB_WORKINGMODE_USB_DATA_NOEOP_EN;
    }
    if (USB_InitStruct->DataNoEOPNAK == LL_USB_NAK_ENABLE)
    {
      workingmode |= USB_WORKINGMODE_USB_DATA_NOEOP_NAK_EN;
    }

    /* Neither USB_DPPU nor USB_DPPU_LO is set: the device stays disconnected
       until LL_USB_Connect() is called. */
    WRITE_REG(USBx->WORKINGMODE, workingmode);

    WRITE_REG(USBx->ADDR, USB_ADDR_RESET_VALUE);

    WRITE_REG(USBx->EPADDR,
              (USB_InitStruct->EP1Address << USB_EPADDR_EP1_ADDR_Pos)
              | (USB_InitStruct->EP2Address << USB_EPADDR_EP2_ADDR_Pos)
              | (USB_InitStruct->EP3Address << USB_EPADDR_EP3_ADDR_Pos)
              | (USB_InitStruct->EP4Address << USB_EPADDR_EP4_ADDR_Pos));

    WRITE_REG(USBx->STATUSDETECTCNT,
              USB_InitStruct->StatusDetectThreshold << USB_STATUSDETECTCNT_USB_STATUS_DETECT_CNT_Pos);

    for (endpoint = 0U; endpoint < LL_USB_ENDPOINT_COUNT; endpoint++)
    {
      /* Reset value plus the two write-1 bits that put the endpoint into a
         known state: FIFOCLR resets the FIFO pointer and SEND_STALL_DONE is
         write-1-to-clear. Writing 0 into the other action bits does nothing,
         so the register reads back its 0x00000100 reset value. */
      WRITE_REG(USBx->EPxCSR[endpoint],
                USB_EPxCSR_RESET_VALUE
                | USB_EP0CSR_EP0_FIFOCLR_Msk
                | USB_EP0CSR_EP0_SEND_STALL_DONE_Msk);
      WRITE_REG(USBx->EPxSENDBN[endpoint], USB_EPxSENDBN_RESET_VALUE);
    }

    /* Mask every source, then clear every raw flag. INTCLR is
       write-1-to-clear and self-clearing. */
    WRITE_REG(USBx->INTEN, 0U);
    WRITE_REG(USBx->INTCLR, LL_USB_IT_ALL);
  }

  return status;
}

/**
  * @brief  De-initialize the USB device controller.
  * @note   The registers are put back to their reset values,
  *         which are not all zero: WORKINGMODE 0x00000009 (full speed,
  *         automatic reset on a bus reset), EPxCSR 0x00000100 (endpoint
  *         enabled), EPADDR 0x00004321 and STATUSDETECTCNT 0x000000FF.
  * @note   Writing the reset value of WORKINGMODE clears both DP pull-ups, so
  *         the device disconnects from the bus.
  * @note   SETUP03DATA, SETUP47DATA, CURRENTPID, CURRENTFRAMENUMBER and
  *         CRCERRORCNT are read-only and keep whatever the bus left in them;
  *         CRCERRORCNT is only cleared by a USB bus reset.
  * @note   The vendor HAL disagrees here: USB_StopDevice() in
  *         um324xF_ll_usb.c writes INTEN = all-ones under the comment
  *         "disable all interrupts", which enables every source instead. This
  *         function writes INTEN = 0, its reset value.
  * @param  USBx USB instance
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the USB registers are de-initialized
  *          - ERROR: not applicable
  */
ErrorStatus LL_USB_DeInit(USB_TypeDef *USBx)
{
  uint32_t endpoint;

  /* Check the parameters */
  assert_param(IS_LL_USB_ALL_INSTANCE(USBx));

  /* Mask every source first so nothing fires while the rest is torn down */
  WRITE_REG(USBx->INTEN, 0U);

  /* Reset the address, the state machines and the FIFOs, then release */
  WRITE_REG(USBx->WORKINGMODE, USB_WORKINGMODE_USB_FORCE_RST);
  USB_FORCE_RST_HOLD();
  WRITE_REG(USBx->WORKINGMODE, USB_WORKINGMODE_RESET_VALUE);
  USB_FORCE_RST_HOLD();

  for (endpoint = 0U; endpoint < LL_USB_ENDPOINT_COUNT; endpoint++)
  {
    /* SEND_STALL_DONE is write-1-to-clear, so the word written here is the
       reset value plus that one bit; the register reads back 0x00000100. */
    WRITE_REG(USBx->EPxCSR[endpoint],
              USB_EPxCSR_RESET_VALUE | USB_EP0CSR_EP0_SEND_STALL_DONE_Msk);
    WRITE_REG(USBx->EPxSENDBN[endpoint], USB_EPxSENDBN_RESET_VALUE);
  }

  WRITE_REG(USBx->ADDR, USB_ADDR_RESET_VALUE);
  WRITE_REG(USBx->EPADDR, USB_EPADDR_RESET_VALUE);
  WRITE_REG(USBx->STATUSDETECTCNT, USB_STATUSDETECTCNT_RESET_VALUE);

  WRITE_REG(USBx->INTCLR, LL_USB_IT_ALL);

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_USB_InitTypeDef field to a default value.
  * @note   The defaults reproduce the reset state of the registers: full
  *         speed, automatic reset on a USB bus reset, every selective-NAK and
  *         missing-EOP option off, a 640 us detection threshold and EP1..EP4
  *         answering bus endpoints 1..4.
  * @note   The selective-NAK options are left off on purpose. They change what
  *         the controller puts on the wire when a packet is malformed, and a
  *         stack should only switch them on once it knows it wants that
  *         behaviour.
  * @param  USB_InitStruct pointer to a @ref LL_USB_InitTypeDef structure
  * @retval None
  */
void LL_USB_StructInit(LL_USB_InitTypeDef *USB_InitStruct)
{
  USB_InitStruct->SpeedMode             = LL_USB_SPEED_FULL;
  USB_InitStruct->BusAutoReset          = LL_USB_BUS_AUTO_RESET_ENABLE;
  USB_InitStruct->CRCErrorNAK           = LL_USB_NAK_DISABLE;
  USB_InitStruct->INTimeoutNAK          = LL_USB_NAK_DISABLE;
  USB_InitStruct->MoreThan64NAK         = LL_USB_NAK_DISABLE;
  USB_InitStruct->TokenNoEOPDetect      = LL_USB_NOEOP_DETECT_DISABLE;
  USB_InitStruct->TokenNoEOPNAK         = LL_USB_NAK_DISABLE;
  USB_InitStruct->DataNoEOPDetect       = LL_USB_NOEOP_DETECT_DISABLE;
  USB_InitStruct->DataNoEOPNAK          = LL_USB_NAK_DISABLE;
  USB_InitStruct->StatusDetectThreshold = LL_USB_STATUS_DETECT_MAX;
  USB_InitStruct->EP1Address            = 1U;
  USB_InitStruct->EP2Address            = 2U;
  USB_InitStruct->EP3Address            = 3U;
  USB_InitStruct->EP4Address            = 4U;
}

/**
  * @}
  */

/** @addtogroup USB_LL_EF_Buffer
  * @{
  */

/**
  * @brief  Copy a buffer into the packet memory of an endpoint.
  * @note   The packet memory window accepts 8, 16
  *         and 32-bit accesses, so this copy uses byte stores and needs no
  *         alignment from either side. The FIFO window does not - see
  *         @ref LL_USB_WriteFIFOBuffer().
  * @note   Each endpoint owns one fixed 64-byte window and there is no buffer
  *         descriptor to program. The window is shared
  *         by both directions: there is no double buffering.
  * @note   Follow this with @ref LL_USB_SetEndpointTransmitByteCount() and
  *         @ref LL_USB_StartEndpointTransmit().
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Offset Byte offset inside the 64-byte window
  * @param  pData Pointer to the bytes to copy
  * @param  Size Number of bytes to copy, at most 64 minus @p Offset
  * @retval None
  */
void LL_USB_WritePacketMemory(USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Offset,
                              const uint8_t *pData, uint32_t Size)
{
  __IO uint8_t *buffer;
  uint32_t index;

  /* Check the parameters */
  assert_param(IS_LL_USB_ALL_INSTANCE(USBx));
  assert_param(IS_LL_USB_ENDPOINT(Endpoint));
  assert_param(IS_LL_USB_BUFFER_RANGE(Offset, Size));

  buffer = __LL_USB_PMA(USBx, Endpoint, Offset);

  for (index = 0U; index < Size; index++)
  {
    buffer[index] = pData[index];
  }
}

/**
  * @brief  Copy the packet memory of an endpoint into a buffer.
  * @note   Read @ref LL_USB_GetEndpointReceivedByteCount()
  *         first to learn how many bytes arrived, then call this, then call
  *         @ref LL_USB_SetEndpointReceiveDone() so the endpoint stops NAKing
  *         the next OUT token.
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  Offset Byte offset inside the 64-byte window
  * @param  pData Pointer to the destination buffer
  * @param  Size Number of bytes to copy, at most 64 minus @p Offset
  * @retval None
  */
void LL_USB_ReadPacketMemory(const USB_TypeDef *USBx, uint32_t Endpoint, uint32_t Offset,
                             uint8_t *pData, uint32_t Size)
{
  const __IO uint8_t *buffer;
  uint32_t index;

  /* Check the parameters */
  assert_param(IS_LL_USB_ALL_INSTANCE(USBx));
  assert_param(IS_LL_USB_ENDPOINT(Endpoint));
  assert_param(IS_LL_USB_BUFFER_RANGE(Offset, Size));

  buffer = __LL_USB_PMA_RO(USBx, Endpoint, Offset);

  for (index = 0U; index < Size; index++)
  {
    pData[index] = buffer[index];
  }
}

/**
  * @brief  Push a buffer into the FIFO window of an endpoint.
  * @note   The FIFO window only supports 32-bit
  *         accesses, so the bytes are assembled into words, little end first,
  *         and a trailing partial word is padded with zeroes. The padding is
  *         harmless because the length actually sent comes from
  *         @ref LL_USB_SetEndpointTransmitByteCount(), not from the number of
  *         words that were written.
  * @note   @p pData needs no alignment: it is read byte by byte.
  * @note   Reset the FIFO pointer with @ref LL_USB_ClearEndpointFIFO() before
  *         refilling an endpoint whose previous transfer was abandoned.
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  pData Pointer to the bytes to copy
  * @param  Size Number of bytes to copy, at most @ref LL_USB_MAX_PACKET_SIZE
  * @retval None
  */
void LL_USB_WriteFIFOBuffer(USB_TypeDef *USBx, uint32_t Endpoint, const uint8_t *pData, uint32_t Size)
{
  uint32_t index = 0U;
  uint32_t shift;
  uint32_t word;

  /* Check the parameters */
  assert_param(IS_LL_USB_ALL_INSTANCE(USBx));
  assert_param(IS_LL_USB_ENDPOINT(Endpoint));
  assert_param(IS_LL_USB_PACKET_SIZE(Size));

  while (index < Size)
  {
    word = 0U;

    for (shift = 0U; shift < (USB_FIFO_ACCESS_SIZE * 8U); shift += 8U)
    {
      if (index < Size)
      {
        word |= ((uint32_t)pData[index]) << shift;
        index++;
      }
    }

    WRITE_REG(USBx->EPxFIFO[Endpoint], word);
  }
}

/**
  * @brief  Pop a buffer out of the FIFO window of an endpoint.
  * @note   32-bit accesses only, so whole words are read and
  *         the bytes past @p Size of the last word are discarded.
  * @note   @p pData needs no alignment: it is written byte by byte.
  * @param  USBx USB instance
  * @param  Endpoint This parameter can be one of @ref USB_LL_EC_ENDPOINT
  * @param  pData Pointer to the destination buffer
  * @param  Size Number of bytes to copy, at most @ref LL_USB_MAX_PACKET_SIZE
  * @retval None
  */
void LL_USB_ReadFIFOBuffer(USB_TypeDef *USBx, uint32_t Endpoint, uint8_t *pData, uint32_t Size)
{
  uint32_t index = 0U;
  uint32_t shift;
  uint32_t word;

  /* Check the parameters */
  assert_param(IS_LL_USB_ALL_INSTANCE(USBx));
  assert_param(IS_LL_USB_ENDPOINT(Endpoint));
  assert_param(IS_LL_USB_PACKET_SIZE(Size));

  while (index < Size)
  {
    word = READ_REG(USBx->EPxFIFO[Endpoint]);

    for (shift = 0U; shift < (USB_FIFO_ACCESS_SIZE * 8U); shift += 8U)
    {
      if (index < Size)
      {
        pData[index] = (uint8_t)((word >> shift) & 0xFFU);
        index++;
      }
    }
  }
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

#endif /* defined (USB) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
