/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * INAV is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with INAV.  If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * Unicmicro UM324xF (UM3241F / UM3247F) SDIO host controller driver.
 *
 * Architecture: Synopsys DesignWare Mobile Storage Host Controller (DWC_mshc)
 * with an internal descriptor-chain DMA engine (IDMAC). Unlike STM32F4/F7 SDIO,
 * no external DMA1/DMA2 channel is consumed.
 *
 * Reference: UM3241F / UM3247F User Manual, Chapter 33 (SDIO).
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#if defined(UM324xF) && defined(USE_SDCARD_SDIO)

#include "build/build_config.h"
#include "common/time.h"
#include "common/utils.h"

#include "drivers/io.h"
#include "drivers/nvic.h"
#include "drivers/sdio.h"
#include "drivers/sdcard/sdcard_standard.h"
#include "drivers/sdcard/sdmmc_sdio.h"
#include "drivers/time.h"

#ifndef SDIO_HW
#define SDIO_HW                         SDIO
#endif

// SVD / um324xf.h omits RINTSTS bit 14 (Auto-Command Done) and bit 15 (End-Bit Error)
#ifndef SDIO_RINTSTS_OUTO_CMD_FINISH
#define SDIO_RINTSTS_OUTO_CMD_FINISH    (1UL << 14)
#endif
#ifndef SDIO_RINTSTS_FINISH_BIT_ERROR
#define SDIO_RINTSTS_FINISH_BIT_ERROR   (1UL << 15)
#endif

// Default UM324xF AF12 SDIO pinout; individual pins may be overridden in target.h
#ifndef SDCARD_SDIO_CK_PIN
#define SDCARD_SDIO_CK_PIN              PC12
#endif
#ifndef SDCARD_SDIO_CMD_PIN
#define SDCARD_SDIO_CMD_PIN             PD2
#endif
#ifndef SDCARD_SDIO_D0_PIN
#define SDCARD_SDIO_D0_PIN              PC8
#endif
#ifndef SDCARD_SDIO_D1_PIN
#define SDCARD_SDIO_D1_PIN              PC9
#endif
#ifndef SDCARD_SDIO_D2_PIN
#define SDCARD_SDIO_D2_PIN              PC10
#endif
#ifndef SDCARD_SDIO_D3_PIN
#define SDCARD_SDIO_D3_PIN              PC11
#endif

#if defined(USE_SDIO_PULLUP)
#define SDIO_IO_DATA_PULL               UM324xF_IO_PULL_UP
#else
#define SDIO_IO_DATA_PULL               UM324xF_IO_PULL_NONE
#endif

// High drive (12 mA) on unidirectional CLK; low drive (2 mA) on bidirectional CMD/DAT to limit ringing
#define IOCFG_UM324XF_SDIO_CLK          IO_CONFIG(UM324xF_IO_MODE_AF, UM324xF_IO_DRIVE_12MA, UM324xF_IO_PP, UM324xF_IO_PULL_NONE)
#define IOCFG_UM324XF_SDIO_DATA         IO_CONFIG(UM324xF_IO_MODE_AF, UM324xF_IO_DRIVE_2MA,  UM324xF_IO_PP, SDIO_IO_DATA_PULL)

#define BLOCK_SIZE                      512U

// System clock setup configures the USB/SDIO kernel clock to 48 MHz on both UM3241F (/6) and UM3247F (/7).
// CLKDIV = 0 bypasses the divider (48 MHz); CLKDIV = n divides by 2 * n.
#define SDIO_INIT_CLK_DIV               ((uint8_t)0x50)     // 300 kHz card identification (<= 400 kHz)
#define SDIO_TRANSFER_CLK_DIV           ((uint8_t)0x01)     // 24 MHz Default Speed transfer
#define SDIO_HIGH_SPEED_CLK_DIV         ((uint8_t)0x00)     // 48 MHz High Speed bypass

#define SD_SOFTWARE_COMMAND_TIMEOUT     0x00020000U
#define SD_INIT_TIMEOUT_MS              1000                // SD Phys Layer Spec 4.2.3: ACMD41 <= 1 s

#define SD_OCR_ADDR_OUT_OF_RANGE        0x80000000U
#define SD_OCR_ADDR_MISALIGNED          0x40000000U
#define SD_OCR_BLOCK_LEN_ERR            0x20000000U
#define SD_OCR_ERASE_SEQ_ERR            0x10000000U
#define SD_OCR_BAD_ERASE_PARAM          0x08000000U
#define SD_OCR_WRITE_PROT_VIOLATION     0x04000000U
#define SD_OCR_LOCK_UNLOCK_FAILED       0x01000000U
#define SD_OCR_COM_CRC_FAILED           0x00800000U
#define SD_OCR_ILLEGAL_CMD              0x00400000U
#define SD_OCR_CARD_ECC_FAILED          0x00200000U
#define SD_OCR_CC_ERROR                 0x00100000U
#define SD_OCR_GENERAL_UNKNOWN_ERROR    0x00080000U
#define SD_OCR_STREAM_READ_UNDERRUN     0x00040000U
#define SD_OCR_STREAM_WRITE_OVERRUN     0x00020000U
#define SD_OCR_CID_CSD_OVERWRITE        0x00010000U
#define SD_OCR_WP_ERASE_SKIP            0x00008000U
#define SD_OCR_CARD_ECC_DISABLED        0x00004000U
#define SD_OCR_ERASE_RESET              0x00002000U
#define SD_OCR_AKE_SEQ_ERROR            0x00000008U

#define SD_R6_GENERAL_UNKNOWN_ERROR     0x00002000U
#define SD_R6_ILLEGAL_CMD               0x00004000U
#define SD_R6_COM_CRC_FAILED            0x00008000U

#define SD_VOLTAGE_WINDOW_SD            0x80100000U
#define SD_RESP_HIGH_CAPACITY           0x40000000U
#define SD_RESP_STD_CAPACITY            0x00000000U
#define SD_CHECK_PATTERN                0x000001AAU
#define SD_ALLZERO                      0x00000000U

#define SD_WIDE_BUS_SUPPORT             0x00040000U
#define SD_SINGLE_BUS_SUPPORT           0x00010000U
#define SD_CARD_LOCKED                  0x02000000U

#define SD_0TO7BITS                     0x000000FFU
#define SD_8TO15BITS                    0x0000FF00U
#define SD_16TO23BITS                   0x00FF0000U
#define SD_24TO31BITS                   0xFF000000U

// Bus width definitions for UM324xF SDIO_WIDTH register
#define SD_BUS_WIDE_1B                  0x00000000U
#define SD_BUS_WIDE_4B                  0x00000001U
#define SD_BUS_WIDE_8B                  0x00010001U

// Response flags in SDIO_CMD
#define SD_CMD_RESPONSE_NO              0x00000000U
#define SD_CMD_RESPONSE_SHORT           SDIO_CMD_REP_EXPECT
#define SD_CMD_RESPONSE_LONG            (SDIO_CMD_REP_EXPECT | SDIO_CMD_REP_LONG)

// RINTSTS error masks
#define SDIO_RINTSTS_CMD_ERROR_FLAGS    (SDIO_RINTSTS_HARDLOCK_WRITE_ERROR | SDIO_RINTSTS_FINISH_BIT_ERROR | \
                                         SDIO_RINTSTS_START_BIT_ERROR_BUSY | SDIO_RINTSTS_ACK_TIMEOUT | \
                                         SDIO_RINTSTS_ACK_CRC_ERROR | SDIO_RINTSTS_ACK_ERROR)
#define SDIO_RINTSTS_DATA_ERROR_FLAGS   (SDIO_RINTSTS_DATA_CRC_ERROR | SDIO_RINTSTS_READ_DATA_TIMEOUT | \
                                         SDIO_RINTSTS_DATA_LOSS_TIMEOUT | SDIO_RINTSTS_FIFO_UNDER_OVER_RUN)

// IDMAC descriptor flags (DES0)
#define IDMA_DES0_OWN                   0x80000000U
#define IDMA_DES0_CES                   0x40000000U
#define IDMA_DES0_CH                    0x00000010U
#define IDMA_DES0_FS                    0x00000008U
#define IDMA_DES0_LD                    0x00000004U
#define IDMA_DES0_DIC                   0x00000002U

#define IDMA_DES1_BS1_POS               0U
#define IDMA_DES1_BS2_POS               13U

// Dual-buffer IDMA descriptors hold up to 4096 B + 4096 B = 8192 B per descriptor (BS1/BS2 are 13-bit fields)
#define SDIO_IDMA_DESCRIPTOR_BYTES      8192U
#define SDIO_IDMA_DESCRIPTOR_COUNT      8U
#define SDIO_IDMA_MAX_BLOCKS            (SDIO_IDMA_DESCRIPTOR_COUNT * SDIO_IDMA_DESCRIPTOR_BYTES / BLOCK_SIZE)
#define SDIO_RESET_POLL_LIMIT           100000U

#define SDIO_DIR_TX                     1U
#define SDIO_DIR_RX                     0U

// Standard SD commands
#define SD_CMD_GO_IDLE_STATE            0U
#define SD_CMD_ALL_SEND_CID             2U
#define SD_CMD_SET_REL_ADDR             3U
#define SD_CMD_HS_SWITCH                6U
#define SD_CMD_SEL_DESEL_CARD           7U
#define SD_CMD_HS_SEND_EXT_CSD          8U
#define SD_CMD_SEND_CSD                 9U
#define SD_CMD_STOP_TRANSMISSION        12U
#define SD_CMD_SEND_STATUS              13U
#define SD_CMD_SET_BLOCKLEN             16U
#define SD_CMD_READ_SINGLE_BLOCK        17U
#define SD_CMD_READ_MULT_BLOCK          18U
#define SD_CMD_WRITE_SINGLE_BLOCK       24U
#define SD_CMD_WRITE_MULT_BLOCK         25U
#define SD_CMD_SD_ERASE_GRP_START       32U
#define SD_CMD_SD_ERASE_GRP_END         33U
#define SD_CMD_ERASE                    38U
#define SD_CMD_APP_CMD                  55U

// Application-specific SD commands (preceded by CMD55)
#define SD_CMD_APP_SD_SET_BUSWIDTH      6U
#define SD_CMD_SD_APP_OP_COND           41U
#define SD_CMD_SD_APP_SEND_SCR          51U
#define SD_CMD_SD_APP_STAUS             13U

typedef enum {
    SD_CARD_READY          = 0x00000001U,
    SD_CARD_IDENTIFICATION = 0x00000002U,
    SD_CARD_STANDBY        = 0x00000003U,
    SD_CARD_TRANSFER       = 0x00000004U,
    SD_CARD_SENDING        = 0x00000005U,
    SD_CARD_RECEIVING      = 0x00000006U,
    SD_CARD_PROGRAMMING    = 0x00000007U,
    SD_CARD_DISCONNECTED   = 0x00000008U,
    SD_CARD_ERROR          = 0x000000FFU
} sdCardState_e;

typedef struct {
    uint32_t des0;
    uint32_t des1;
    uint32_t des2;
    uint32_t des3;
} sdioIdmaDescriptor_t;

typedef struct {
    uint32_t csd[4];
    uint32_t cid[4];
    volatile bool dmaComplete;
    volatile SD_Error_t transferError;
    volatile bool transferNeedsReset;
    timeUs_t transferStartUs;
    volatile uint32_t rxPending;
    volatile uint32_t txPending;
    bool autoStop;
    bool readToEnd;
} sdHandle_t;

SD_CardInfo_t SD_CardInfo;
SD_CardType_t SD_CardType;

static sdHandle_t sdHandle;
static uint32_t sdCardRCA;
static bool sdHostResetRequired;
static bool sdPinsConfigured;

// Place the IDMAC descriptor table in dedicated DMA SRAM (SRAM3, 32-byte aligned)
static DMA_RAM sdioIdmaDescriptor_t sdDmaDescriptors[SDIO_IDMA_DESCRIPTOR_COUNT];

static bool sdWaitForReset(volatile const uint32_t *reg, uint32_t resetMask)
{
    for (uint32_t i = 0; i < SDIO_RESET_POLL_LIMIT; i++) {
        if ((*reg & resetMask) == 0) {
            return true;
        }
    }
    return false;
}

static bool sdioUpdateClockCommand(void)
{
    SDIO_HW->CMD = SDIO_CMD_START_CMD | SDIO_CMD_UPDATE_CLK | SDIO_CMD_WAIT_PRV_DATA_FINISH;
    return sdWaitForReset(&SDIO_HW->CMD, SDIO_CMD_START_CMD);
}

STATIC_UNIT_TESTED bool sdioSetClockDivider(uint8_t divider)
{
    // UM324xF User Manual Chapter 33: disable card clock & update, load CLKDIV & update, re-enable & update
    SDIO_HW->CLKENA &= ~SDIO_CLKENA_CLK_EN;
    if (!sdioUpdateClockCommand()) {
        return false;
    }

    SDIO_HW->CLKDIV = divider;
    if (!sdioUpdateClockCommand()) {
        return false;
    }

    SDIO_HW->CLKENA |= SDIO_CLKENA_CLK_EN;
    return sdioUpdateClockCommand();
}

static void sdDataTransferInitPio(uint32_t size, uint32_t blockSize)
{
    SDIO_HW->CTRL &= ~SDIO_CTRL_USE_INTERNAL_DMAC;
    SDIO_HW->BMOD &= ~SDIO_BMOD_DE;
    SDIO_HW->CTRL |= SDIO_CTRL_FIFO_RST;
    (void)sdWaitForReset(&SDIO_HW->CTRL, SDIO_CTRL_FIFO_RST);

    SDIO_HW->TIMEOUT = 0xFFFFFF40U;
    SDIO_HW->BLKSIZ  = blockSize;
    SDIO_HW->BYTCNT  = size;
}

static SD_Error_t checkOcrResponse(uint32_t responseR1)
{
    if (responseR1 & SD_OCR_ADDR_OUT_OF_RANGE)     return SD_ADDR_OUT_OF_RANGE;
    if (responseR1 & SD_OCR_ADDR_MISALIGNED)       return SD_ADDR_MISALIGNED;
    if (responseR1 & SD_OCR_BLOCK_LEN_ERR)         return SD_BLOCK_LEN_ERR;
    if (responseR1 & SD_OCR_ERASE_SEQ_ERR)         return SD_ERASE_SEQ_ERR;
    if (responseR1 & SD_OCR_BAD_ERASE_PARAM)       return SD_BAD_ERASE_PARAM;
    if (responseR1 & SD_OCR_WRITE_PROT_VIOLATION)  return SD_WRITE_PROT_VIOLATION;
    if (responseR1 & SD_OCR_LOCK_UNLOCK_FAILED)    return SD_LOCK_UNLOCK_FAILED;
    if (responseR1 & SD_OCR_COM_CRC_FAILED)        return SD_COM_CRC_FAILED;
    if (responseR1 & SD_OCR_ILLEGAL_CMD)           return SD_ILLEGAL_CMD;
    if (responseR1 & SD_OCR_CARD_ECC_FAILED)       return SD_CARD_ECC_FAILED;
    if (responseR1 & SD_OCR_CC_ERROR)              return SD_CC_ERROR;
    if (responseR1 & SD_OCR_GENERAL_UNKNOWN_ERROR) return SD_GENERAL_UNKNOWN_ERROR;
    if (responseR1 & SD_OCR_STREAM_READ_UNDERRUN)  return SD_STREAM_READ_UNDERRUN;
    if (responseR1 & SD_OCR_STREAM_WRITE_OVERRUN)  return SD_STREAM_WRITE_OVERRUN;
    if (responseR1 & SD_OCR_CID_CSD_OVERWRITE)     return SD_CID_CSD_OVERWRITE;
    if (responseR1 & SD_OCR_WP_ERASE_SKIP)         return SD_WP_ERASE_SKIP;
    if (responseR1 & SD_OCR_CARD_ECC_DISABLED)     return SD_CARD_ECC_DISABLED;
    if (responseR1 & SD_OCR_ERASE_RESET)           return SD_ERASE_RESET;
    if (responseR1 & SD_OCR_AKE_SEQ_ERROR)         return SD_AKE_SEQ_ERROR;

    return SD_OK;
}

static SD_Error_t sdCmdResponse(uint32_t command, int8_t responseType)
{
    uint32_t flag;
    if (responseType <= 0) {
        flag = SDIO_RINTSTS_CMD_FINISH;
    } else {
        flag = SDIO_RINTSTS_CMD_FINISH | SDIO_RINTSTS_ACK_ERROR |
               SDIO_RINTSTS_ACK_CRC_ERROR | SDIO_RINTSTS_ACK_TIMEOUT;
    }

    uint32_t hardwareErrors = SDIO_RINTSTS_HARDLOCK_WRITE_ERROR | SDIO_RINTSTS_FINISH_BIT_ERROR;
    // RINTSTS bit 13 indicates busy-clear on data writes, and start-bit error on reads/commands
    if ((command & (SDIO_CMD_DATA_TRANSFER_EXPECTED | SDIO_CMD_READ_WRITE))
        != (SDIO_CMD_DATA_TRANSFER_EXPECTED | SDIO_CMD_READ_WRITE)) {
        hardwareErrors |= SDIO_RINTSTS_START_BIT_ERROR_BUSY;
    }

    uint32_t status = 0;
    uint32_t timeout = SD_SOFTWARE_COMMAND_TIMEOUT;
    do {
        status = SDIO_HW->RINTSTS;
        if (status & hardwareErrors) {
            SDIO_HW->RINTSTS = SDIO_RINTSTS_CMD_ERROR_FLAGS;
            return SD_CMD_CRC_FAIL;
        }
        timeout--;
    } while (((status & flag) == 0) && (timeout > 0));

    if ((status & flag) == 0) {
        return SD_CMD_RSP_TIMEOUT;
    }

    if (responseType <= 0) {
        SDIO_HW->RINTSTS = SDIO_RINTSTS_CMD_FINISH;
        return SD_OK;
    }

    if (status & SDIO_RINTSTS_ACK_TIMEOUT) {
        SDIO_HW->RINTSTS = SDIO_RINTSTS_ACK_TIMEOUT;
        return SD_CMD_RSP_TIMEOUT;
    }

    if (status & SDIO_RINTSTS_ACK_ERROR) {
        SDIO_HW->RINTSTS = SDIO_RINTSTS_ACK_ERROR;
        return SD_CMD_CRC_FAIL;
    }

    if (responseType == 3) {
        // R3 (ACMD41 OCR) carries no CRC7
        SDIO_HW->RINTSTS = SDIO_RINTSTS_CMD_FINISH;
        return SD_OK;
    }

    if (status & SDIO_RINTSTS_ACK_CRC_ERROR) {
        SDIO_HW->RINTSTS = SDIO_RINTSTS_ACK_CRC_ERROR;
        return SD_CMD_CRC_FAIL;
    }

    if (responseType == 2) {
        // Long response (R2 CID/CSD) has no command index echo
        SDIO_HW->RINTSTS = SDIO_RINTSTS_CMD_FINISH;
        return SD_OK;
    }

    // Auto-stop can advance RESPONSE_INDEX to CMD12 while RESP0 retains the data command's R1 response
    const uint32_t responseIndex = (SDIO_HW->STATUS & SDIO_STATUS_RESPONSE_INDEX) >> SDIO_STATUS_RESPONSE_INDEX_Pos;
    const bool autoStopResponse = (command & SDIO_CMD_SEND_AUTO_STOP) &&
                                  (responseIndex == SD_CMD_STOP_TRANSMISSION) &&
                                  (SDIO_HW->RINTSTS & SDIO_RINTSTS_OUTO_CMD_FINISH);
    if (responseIndex != (command & SDIO_CMD_CMD_INDEX) && !autoStopResponse) {
        SDIO_HW->RINTSTS = SDIO_RINTSTS_CMD_FINISH;
        return SD_ILLEGAL_CMD;
    }

    const uint32_t responseR1 = SDIO_HW->RESP0;
    SDIO_HW->RINTSTS = SDIO_RINTSTS_CMD_FINISH;

    if (responseType == 1) {
        return checkOcrResponse(responseR1);
    } else if (responseType == 6) {
        if ((responseR1 & (SD_R6_GENERAL_UNKNOWN_ERROR | SD_R6_ILLEGAL_CMD | SD_R6_COM_CRC_FAILED)) == SD_ALLZERO) {
            sdCardRCA = responseR1;
        }
        if (responseR1 & SD_R6_GENERAL_UNKNOWN_ERROR) return SD_GENERAL_UNKNOWN_ERROR;
        if (responseR1 & SD_R6_ILLEGAL_CMD)           return SD_ILLEGAL_CMD;
        if (responseR1 & SD_R6_COM_CRC_FAILED)        return SD_COM_CRC_FAILED;
    }

    return SD_OK;
}

static SD_Error_t sdTransmitCommand(uint32_t command, uint32_t argument, int8_t responseType)
{
    SDIO_HW->RINTSTS = 0xFFFFFFFFU;
    SDIO_HW->CMDARG = argument;

    uint32_t cmdReg = command & (SDIO_CMD_CMD_INDEX |
                                 SDIO_CMD_REP_EXPECT |
                                 SDIO_CMD_REP_LONG |
                                 SDIO_CMD_CHECK_REP_CRC |
                                 SDIO_CMD_DATA_TRANSFER_EXPECTED |
                                 SDIO_CMD_READ_WRITE |
                                 SDIO_CMD_SEND_AUTO_STOP |
                                 SDIO_CMD_WAIT_PRV_DATA_FINISH |
                                 SDIO_CMD_STOP_ABORT_CMD |
                                 SDIO_CMD_SEND_INI_SEQ);

    if ((command & SDIO_CMD_CMD_INDEX) == SD_CMD_GO_IDLE_STATE) {
        cmdReg |= SDIO_CMD_SEND_INI_SEQ;
    }
    if ((command & SDIO_CMD_CMD_INDEX) == SD_CMD_SD_APP_OP_COND) {
        cmdReg &= ~SDIO_CMD_CHECK_REP_CRC;
    }
    if ((command & SDIO_CMD_CMD_INDEX) == SD_CMD_STOP_TRANSMISSION) {
        cmdReg &= ~SDIO_CMD_WAIT_PRV_DATA_FINISH;
    }

    cmdReg |= SDIO_CMD_START_CMD;

    uint32_t timeout = SD_SOFTWARE_COMMAND_TIMEOUT;
    while ((SDIO_HW->STATUS & SDIO_STATUS_DATA_BUSY) && (timeout > 0)) {
        timeout--;
    }

    SDIO_HW->CMD = cmdReg;

    if ((argument == 0) && (responseType == 0)) {
        responseType = -1;
    }

    return sdCmdResponse(command, responseType);
}

static void sdGetResponse128(uint32_t *response)
{
    response[0] = SDIO_HW->RESP3;
    response[1] = SDIO_HW->RESP2;
    response[2] = SDIO_HW->RESP1;
    response[3] = SDIO_HW->RESP0;
}

STATIC_UNIT_TESTED SD_Error_t sdPowerOn(void)
{
    SD_Error_t errorState;
    uint32_t response = 0;
    uint32_t sdType = SD_RESP_STD_CAPACITY;

    SDIO_HW->POWEN = SDIO_POWEN_POWER_ENABLE;
    if (!sdioSetClockDivider(SDIO_INIT_CLK_DIV)) {
        return SD_CMD_RSP_TIMEOUT;
    }

    delay(5);

    if ((errorState = sdTransmitCommand(SD_CMD_GO_IDLE_STATE, 0, 0)) != SD_OK) {
        return errorState;
    }

    // CMD8: verify SD v2.0+ operating voltage (2.7-3.6 V) and check pattern 0xAA
    if (sdTransmitCommand(SD_CMD_HS_SEND_EXT_CSD | SD_CMD_RESPONSE_SHORT, SD_CHECK_PATTERN, 7) == SD_OK) {
        SD_CardType = SD_STD_CAPACITY_V2_0;
        sdType = SD_RESP_HIGH_CAPACITY;
    }

    errorState = sdTransmitCommand(SD_CMD_APP_CMD | SD_CMD_RESPONSE_SHORT, 0, 1);
    if (errorState == SD_OK) {
        const timeMs_t startMs = millis();
        for (;;) {
            if ((errorState = sdTransmitCommand(SD_CMD_APP_CMD | SD_CMD_RESPONSE_SHORT, 0, 1)) != SD_OK) {
                return errorState;
            }
            if ((errorState = sdTransmitCommand(SD_CMD_SD_APP_OP_COND | SD_CMD_RESPONSE_SHORT,
                                                SD_VOLTAGE_WINDOW_SD | sdType, 3)) != SD_OK) {
                return errorState;
            }

            response = SDIO_HW->RESP0;
            if ((response >> 31) != 0) {
                break;
            }
            if ((int32_t)(millis() - startMs) >= SD_INIT_TIMEOUT_MS) {
                return SD_INVALID_VOLTRANGE;
            }
            delay(1);
        }

        if ((response & SD_RESP_HIGH_CAPACITY) == SD_RESP_HIGH_CAPACITY) {
            SD_CardType = SD_HIGH_CAPACITY;
        }
    }

    return errorState;
}

static SD_Error_t sdInitializeCard(void)
{
    if ((SDIO_HW->POWEN & SDIO_POWEN_POWER_ENABLE) == 0) {
        return SD_REQUEST_NOT_APPLICABLE;
    }

    SD_Error_t errorState = SD_OK;

    if (SD_CardType != SD_SECURE_DIGITAL_IO) {
        if ((errorState = sdTransmitCommand(SD_CMD_ALL_SEND_CID | SD_CMD_RESPONSE_LONG, 0, 2)) != SD_OK) {
            return errorState;
        }
        sdGetResponse128(sdHandle.cid);
    }

    if (SD_CardType == SD_STD_CAPACITY_V1_1 ||
        SD_CardType == SD_STD_CAPACITY_V2_0 ||
        SD_CardType == SD_SECURE_DIGITAL_IO_COMBO ||
        SD_CardType == SD_HIGH_CAPACITY) {
        if ((errorState = sdTransmitCommand(SD_CMD_SET_REL_ADDR | SD_CMD_RESPONSE_SHORT, 0, 6)) != SD_OK) {
            return errorState;
        }
    }

    if (SD_CardType != SD_SECURE_DIGITAL_IO) {
        if ((errorState = sdTransmitCommand(SD_CMD_SEND_CSD | SD_CMD_RESPONSE_LONG, sdCardRCA, 2)) == SD_OK) {
            sdGetResponse128(sdHandle.csd);
        }
    }

    return errorState;
}

static SD_Error_t sdFindSCR(uint32_t *scr)
{
    SD_Error_t errorState;
    uint32_t index = 0;
    uint32_t tempScr[2] = { 0, 0 };

    if ((errorState = sdTransmitCommand(SD_CMD_SET_BLOCKLEN | SD_CMD_RESPONSE_SHORT, 8, 1)) != SD_OK) {
        return errorState;
    }
    if ((errorState = sdTransmitCommand(SD_CMD_APP_CMD | SD_CMD_RESPONSE_SHORT, sdCardRCA, 1)) != SD_OK) {
        return errorState;
    }

    sdDataTransferInitPio(8, 8);

    errorState = sdTransmitCommand(SD_CMD_SD_APP_SEND_SCR | SD_CMD_RESPONSE_SHORT |
                                   SDIO_CMD_DATA_TRANSFER_EXPECTED | SDIO_CMD_WAIT_PRV_DATA_FINISH |
                                   SDIO_CMD_CHECK_REP_CRC, 0, 1);
    if (errorState != SD_OK) {
        return errorState;
    }

    const timeUs_t startUs = micros();
    const timeDelta_t timeoutUs = (timeDelta_t)(SDCARD_TIMEOUT_READ_MSEC * 1000U);
    while ((SDIO_HW->RINTSTS & (SDIO_RINTSTS_FIFO_UNDER_OVER_RUN | SDIO_RINTSTS_DATA_CRC_ERROR |
                                SDIO_RINTSTS_READ_DATA_TIMEOUT | SDIO_RINTSTS_DATA_FINISH)) == 0) {
        if ((SDIO_HW->STATUS & SDIO_STATUS_FIFO_RX_MATERMARK) != 0 && index < ARRAYLEN(tempScr)) {
            tempScr[index++] = SDIO_HW->DATA;
        }
        if (cmpTimeUs(micros(), startUs) >= timeoutUs) {
            return SD_DATA_TIMEOUT;
        }
    }

    while ((SDIO_HW->STATUS & SDIO_STATUS_FIFO_EMPTY) == 0 && index < ARRAYLEN(tempScr)) {
        tempScr[index++] = SDIO_HW->DATA;
    }

    if (SDIO_HW->RINTSTS & SDIO_RINTSTS_READ_DATA_TIMEOUT) {
        return SD_DATA_TIMEOUT;
    }
    if (SDIO_HW->RINTSTS & SDIO_RINTSTS_DATA_CRC_ERROR) {
        return SD_DATA_CRC_FAIL;
    }
    if (SDIO_HW->RINTSTS & SDIO_RINTSTS_FIFO_UNDER_OVER_RUN) {
        return SD_RX_OVERRUN;
    }

    scr[1] = ((tempScr[0] & SD_0TO7BITS) << 24)  | ((tempScr[0] & SD_8TO15BITS) << 8) |
             ((tempScr[0] & SD_16TO23BITS) >> 8) | ((tempScr[0] & SD_24TO31BITS) >> 24);
    scr[0] = ((tempScr[1] & SD_0TO7BITS) << 24)  | ((tempScr[1] & SD_8TO15BITS) << 8) |
             ((tempScr[1] & SD_16TO23BITS) >> 8) | ((tempScr[1] & SD_24TO31BITS) >> 24);

    return SD_OK;
}

static SD_Error_t sdWideBusOperationConfig(uint32_t wideMode)
{
    if (SD_CardType != SD_STD_CAPACITY_V1_1 &&
        SD_CardType != SD_STD_CAPACITY_V2_0 &&
        SD_CardType != SD_HIGH_CAPACITY) {
        return SD_UNSUPPORTED_FEATURE;
    }

    if (wideMode == SD_BUS_WIDE_8B) {
        return SD_UNSUPPORTED_FEATURE;
    }
    if (wideMode != SD_BUS_WIDE_4B && wideMode != SD_BUS_WIDE_1B) {
        return SD_INVALID_PARAMETER;
    }
    if (SDIO_HW->RESP0 & SD_CARD_LOCKED) {
        return SD_LOCK_UNLOCK_FAILED;
    }

    uint32_t scr[2] = { 0, 0 };
    SD_Error_t errorState = sdFindSCR(scr);
    if (errorState != SD_OK) {
        return errorState;
    }

    const uint32_t busMask = (wideMode == SD_BUS_WIDE_4B) ? SD_WIDE_BUS_SUPPORT : SD_SINGLE_BUS_SUPPORT;
    if ((scr[1] & busMask) == SD_ALLZERO) {
        return SD_REQUEST_NOT_APPLICABLE;
    }

    errorState = sdTransmitCommand(SD_CMD_APP_CMD | SD_CMD_RESPONSE_SHORT, sdCardRCA, 1);
    if (errorState != SD_OK) {
        return errorState;
    }

    const uint32_t arg = (wideMode == SD_BUS_WIDE_4B) ? 2U : 0U;
    errorState = sdTransmitCommand(SD_CMD_APP_SD_SET_BUSWIDTH | SD_CMD_RESPONSE_SHORT, arg, 1);
    if (errorState == SD_OK) {
        SDIO_HW->WIDTH = (wideMode == SD_BUS_WIDE_4B) ? SDIO_WIDTH_WIDTH0 : 0U;
    }

    return errorState;
}

#if defined(SDCARD_SDIO_HIGH_SPEED) || defined(UNIT_TEST)
STATIC_UNIT_TESTED SD_Error_t sdSwitchHighSpeed(void)
{
    uint32_t scr[2] = { 0, 0 };
    SD_Error_t errorState = sdFindSCR(scr);
    if (errorState != SD_OK) {
        return errorState;
    }

    // SWITCH_FUNC (CMD6) requires SD Physical Layer v1.10 or later
    const uint32_t sdSpec = (scr[1] >> 24) & 0x0FU;
    if (sdSpec == 0) {
        return SD_UNSUPPORTED_FEATURE;
    }

    if ((errorState = sdTransmitCommand(SD_CMD_SET_BLOCKLEN | SD_CMD_RESPONSE_SHORT, 64, 1)) != SD_OK) {
        return errorState;
    }

    sdDataTransferInitPio(64, 64);
    errorState = sdTransmitCommand(SD_CMD_HS_SWITCH | SD_CMD_RESPONSE_SHORT |
                                   SDIO_CMD_DATA_TRANSFER_EXPECTED | SDIO_CMD_CHECK_REP_CRC,
                                   0x80FFFFF1U, 1);
    if (errorState != SD_OK) {
        return errorState;
    }

    uint32_t switchStatus[16];
    unsigned words = 0;
    const timeUs_t startUs = micros();
    const timeDelta_t timeoutUs = (timeDelta_t)(SDCARD_TIMEOUT_READ_MSEC * 1000U);
    for (;;) {
        const uint32_t flags = SDIO_HW->RINTSTS;
        if (flags & (SDIO_RINTSTS_DATA_ERROR_FLAGS | SDIO_RINTSTS_START_BIT_ERROR_BUSY | SDIO_RINTSTS_FINISH_BIT_ERROR)) {
            return SD_ERROR;
        }
        while (words < ARRAYLEN(switchStatus) && !(SDIO_HW->STATUS & SDIO_STATUS_FIFO_EMPTY)) {
            switchStatus[words++] = SDIO_HW->DATA;
        }
        if (flags & SDIO_RINTSTS_DATA_FINISH) {
            if (words != ARRAYLEN(switchStatus)) {
                return SD_ERROR;
            }
            break;
        }
        if (cmpTimeUs(micros(), startUs) >= timeoutUs) {
            return SD_DATA_TIMEOUT;
        }
    }

    // Byte 16 (low byte of word 4) holds function group 1 selection
    return ((switchStatus[4] & 0x0FU) == 1U) ? SD_OK : SD_UNSUPPORTED_FEATURE;
}
#endif

static bool sdValidBlockTransfer(const uint32_t *buffer, uint32_t blockSize, uint32_t blockCount)
{
    return buffer != NULL &&
           (((uintptr_t)buffer & 3U) == 0) &&
           blockSize == BLOCK_SIZE &&
           blockCount > 0 &&
           blockCount <= SDIO_IDMA_MAX_BLOCKS;
}

static bool sdResetBlockDMA(void)
{
    SDIO_HW->IDINTEN = 0;
    SDIO_HW->BMOD &= ~SDIO_BMOD_DE;
    SDIO_HW->CTRL |= SDIO_CTRL_FIFO_RST | SDIO_CTRL_DMA_RST;
    if (!sdWaitForReset(&SDIO_HW->CTRL, SDIO_CTRL_FIFO_RST | SDIO_CTRL_DMA_RST)) {
        return false;
    }
    SDIO_HW->BMOD = SDIO_BMOD_SWR;
    return sdWaitForReset(&SDIO_HW->BMOD, SDIO_BMOD_SWR);
}

static void sdRecordTransferFailure(SD_Error_t error)
{
    SDIO_HW->IDINTEN = 0;
    SDIO_HW->BMOD &= ~SDIO_BMOD_DE;
    if (sdHandle.transferError == SD_OK) {
        sdHandle.transferError = error;
    }
    sdHandle.transferNeedsReset = true;
    sdHandle.rxPending = 0;
    sdHandle.txPending = 0;
}

static SD_Error_t sdTransferResult(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    const bool needsReset = sdHandle.transferNeedsReset;
    sdHandle.transferNeedsReset = false;
    const SD_Error_t result = sdHandle.transferError;
    __set_PRIMASK(primask);

    if (needsReset) {
        if (!sdResetBlockDMA()) {
            // Hold the SDIO host in reset so IDMA cannot touch a released caller buffer
            LL_AHB0_ForceReset(LL_AHB0_PERIPH_SDIO);
            __DSB();
            sdHostResetRequired = true;
        }
    }
    return result;
}

static SD_Error_t sdFinishBlockCommand(SD_Error_t commandResult)
{
    if (commandResult != SD_OK) {
        const uint32_t primask = __get_PRIMASK();
        __disable_irq();
        sdRecordTransferFailure(commandResult);
        __set_PRIMASK(primask);
    }
    return sdTransferResult();
}

static bool sdStartBlockTransfer(uint32_t *buffer, uint32_t blockCount, uint8_t dir)
{
    if (!sdResetBlockDMA()) {
        return false;
    }

    const uint32_t totalBytes = BLOCK_SIZE * blockCount;

    SDIO_HW->BLKSIZ = BLOCK_SIZE;
    SDIO_HW->BYTCNT = totalBytes;
    sdHandle.dmaComplete = false;
    sdHandle.transferError = SD_OK;
    sdHandle.transferNeedsReset = false;
    sdHandle.rxPending = (dir == SDIO_DIR_RX);
    sdHandle.txPending = (dir == SDIO_DIR_TX);
    sdHandle.autoStop = (blockCount > 1);
    sdHandle.readToEnd = false;

    SDIO_HW->RINTSTS = 0xFFFFFFFFU;
    SDIO_HW->IDSTS = SDIO_IDSTS_TI | SDIO_IDSTS_RI | SDIO_IDSTS_FBE | SDIO_IDSTS_DU |
                     SDIO_IDSTS_CES | SDIO_IDSTS_NIS | SDIO_IDSTS_AIS;
    // MTS = 8 words, RX watermark = 7, TX watermark = 8
    SDIO_HW->FIFOTH = (2UL << SDIO_FIFOTH_MULTI_TRANSACTION_SIZE_Pos) |
                      (0x07UL << SDIO_FIFOTH_RX_WMARK_Pos) |
                      (0x08UL << SDIO_FIFOTH_TX_WMARK_Pos);

    // BS1/BS2 are 13-bit fields (max 4096 B each); interrupt only on the final descriptor
    uint32_t offset = 0;
    for (uint32_t i = 0; offset < totalBytes; i++) {
        const uint32_t remaining = totalBytes - offset;
        const uint32_t length = (remaining > SDIO_IDMA_DESCRIPTOR_BYTES) ? SDIO_IDMA_DESCRIPTOR_BYTES : remaining;
        const bool last = (length == remaining);
        sdioIdmaDescriptor_t *desc = &sdDmaDescriptors[i];

        if (length == SDIO_IDMA_DESCRIPTOR_BYTES) {
            const uint32_t half = SDIO_IDMA_DESCRIPTOR_BYTES / 2U;
            desc->des1 = (half << IDMA_DES1_BS2_POS) | (half << IDMA_DES1_BS1_POS);
            desc->des2 = (uint32_t)(uintptr_t)buffer + offset;
            desc->des3 = (uint32_t)(uintptr_t)buffer + offset + half;
        } else {
            desc->des1 = length;
            desc->des2 = (uint32_t)(uintptr_t)buffer + offset;
            desc->des3 = 0;
        }
        desc->des0 = IDMA_DES0_OWN |
                     (i == 0 ? IDMA_DES0_FS : 0U) |
                     (last ? IDMA_DES0_LD : IDMA_DES0_DIC);

        offset += length;
    }

    __DSB();

    SDIO_HW->DBADDR = (uint32_t)(uintptr_t)sdDmaDescriptors;
    sdHandle.transferStartUs = micros();

    SDIO_HW->IDINTEN = SDIO_IDINTEN_TI | SDIO_IDINTEN_RI | SDIO_IDINTEN_NIS |
                       SDIO_IDINTEN_FBE | SDIO_IDINTEN_AI;
    SDIO_HW->CTRL |= SDIO_CTRL_INT_EN | SDIO_CTRL_USE_INTERNAL_DMAC;
    SDIO_HW->BMOD = SDIO_BMOD_DE | SDIO_BMOD_FB;
    SDIO_HW->PLDMND = 0x1U;

    return true;
}

static SD_Error_t sdCheckBlockTransfer(volatile const uint32_t *pending, uint32_t timeoutMs)
{
    if (!*pending) {
        return sdTransferResult();
    }

    const uint32_t dataErrors = SDIO_RINTSTS_DATA_ERROR_FLAGS | SDIO_RINTSTS_FINISH_BIT_ERROR |
                                (pending == &sdHandle.rxPending ? SDIO_RINTSTS_START_BIT_ERROR_BUSY : 0U);
    const uint32_t stopErrors = SDIO_RINTSTS_ACK_ERROR | SDIO_RINTSTS_ACK_CRC_ERROR | SDIO_RINTSTS_ACK_TIMEOUT;
    const uint32_t doneFlags  = SDIO_RINTSTS_DATA_FINISH |
                                (sdHandle.autoStop ? SDIO_RINTSTS_OUTO_CMD_FINISH : 0U);
    const uint32_t errorFlags = dataErrors | (sdHandle.autoStop ? stopErrors : 0U);
    const timeUs_t nowUs      = micros();
    const timeDelta_t limitUs = (timeDelta_t)(timeoutMs * 1000U);

    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (*pending) {
        const uint32_t status = SDIO_HW->RINTSTS;
        const bool hostIdle = (pending != &sdHandle.rxPending) ||
                              ((SDIO_HW->STATUS & (SDIO_STATUS_DATA_BUSY | SDIO_STATUS_DATA_STATE_MACHINE_BUSY)) == 0);
        if ((status & errorFlags) || (SDIO_HW->IDSTS & (SDIO_IDSTS_FBE | SDIO_IDSTS_CES))) {
            sdRecordTransferFailure(SD_ERROR);
        } else if (sdHandle.dmaComplete && ((status & doneFlags) == doneFlags) && hostIdle) {
            SD_Error_t stopResponse = SD_OK;
            if (sdHandle.autoStop) {
                uint32_t response = SDIO_HW->RESP1;
                if (sdHandle.readToEnd) {
                    response &= ~SD_OCR_ADDR_OUT_OF_RANGE;
                }
                stopResponse = checkOcrResponse(response);
            }
            if (stopResponse != SD_OK) {
                sdRecordTransferFailure(stopResponse);
            } else {
                SDIO_HW->IDINTEN = 0;
                SDIO_HW->RINTSTS = doneFlags;
                sdHandle.rxPending = 0;
                sdHandle.txPending = 0;
            }
        } else if (cmpTimeUs(nowUs, sdHandle.transferStartUs) >= limitUs) {
            sdRecordTransferFailure(SD_DATA_TIMEOUT);
        }
    }
    const bool busy = (*pending != 0);
    __set_PRIMASK(primask);

    return busy ? SD_BUSY : sdTransferResult();
}

SD_Error_t SD_ReadBlocks_DMA(uint64_t ReadAddress, uint32_t *buffer, uint32_t BlockSize, uint32_t NumberOfBlocks)
{
    if (!sdValidBlockTransfer(buffer, BlockSize, NumberOfBlocks)) {
        return SD_INVALID_PARAMETER;
    }
    if (sdHostResetRequired) {
        return SD_INTERNAL_ERROR;
    }

    const bool readToEnd = (ReadAddress < SD_CardInfo.CardCapacity) &&
                           (NumberOfBlocks == (SD_CardInfo.CardCapacity - ReadAddress));
    if (SD_CardType != SD_HIGH_CAPACITY) {
        ReadAddress *= BLOCK_SIZE;
    }

    if (!sdStartBlockTransfer(buffer, NumberOfBlocks, SDIO_DIR_RX)) {
        return SD_INTERNAL_ERROR;
    }
    sdHandle.readToEnd = readToEnd;

    const uint32_t cmdIndex = (NumberOfBlocks > 1) ? SD_CMD_READ_MULT_BLOCK : SD_CMD_READ_SINGLE_BLOCK;
    uint32_t cmd = cmdIndex | SD_CMD_RESPONSE_SHORT | SDIO_CMD_DATA_TRANSFER_EXPECTED |
                   SDIO_CMD_CHECK_REP_CRC | SDIO_CMD_WAIT_PRV_DATA_FINISH;
    if (NumberOfBlocks > 1) {
        cmd |= SDIO_CMD_SEND_AUTO_STOP;
    }

    SD_Error_t errorState;
    uint8_t retries = 10;
    do {
        errorState = sdTransmitCommand(cmd, (uint32_t)ReadAddress, 1);
        retries--;
    } while (errorState != SD_OK && sdHandle.transferError == SD_OK && retries > 0);

    return sdFinishBlockCommand(errorState);
}

SD_Error_t SD_WriteBlocks_DMA(uint64_t WriteAddress, uint32_t *buffer, uint32_t BlockSize, uint32_t NumberOfBlocks)
{
    if (!sdValidBlockTransfer(buffer, BlockSize, NumberOfBlocks)) {
        return SD_INVALID_PARAMETER;
    }
    if (sdHostResetRequired) {
        return SD_INTERNAL_ERROR;
    }

    if (SD_CardType != SD_HIGH_CAPACITY) {
        WriteAddress *= BLOCK_SIZE;
    }

    // Arm IDMA descriptors (OWN = 1) before issuing CMD24/CMD25 so FIFO data is ready on card response
    if (!sdStartBlockTransfer(buffer, NumberOfBlocks, SDIO_DIR_TX)) {
        return SD_INTERNAL_ERROR;
    }

    const uint32_t cmdIndex = (NumberOfBlocks > 1) ? SD_CMD_WRITE_MULT_BLOCK : SD_CMD_WRITE_SINGLE_BLOCK;
    uint32_t cmd = cmdIndex | SD_CMD_RESPONSE_SHORT | SDIO_CMD_CHECK_REP_CRC |
                   SDIO_CMD_DATA_TRANSFER_EXPECTED | SDIO_CMD_READ_WRITE |
                   SDIO_CMD_WAIT_PRV_DATA_FINISH;
    if (NumberOfBlocks > 1) {
        cmd |= SDIO_CMD_SEND_AUTO_STOP;
    }

    SD_Error_t errorState;
    uint8_t retries = 10;
    do {
        errorState = sdTransmitCommand(cmd, (uint32_t)WriteAddress, 1);
        retries--;
    } while (errorState != SD_OK && sdHandle.transferError == SD_OK && retries > 0);

    return sdFinishBlockCommand(errorState);
}

SD_Error_t SD_CheckWrite(void)
{
    return sdCheckBlockTransfer(&sdHandle.txPending, SDCARD_TIMEOUT_WRITE_MSEC);
}

SD_Error_t SD_CheckRead(void)
{
    return sdCheckBlockTransfer(&sdHandle.rxPending, SDCARD_TIMEOUT_READ_MSEC);
}

SD_Error_t SD_Erase(uint64_t StartAddress, uint64_t EndAddress)
{
    SD_Error_t errorState;

    if (SD_CardType != SD_HIGH_CAPACITY) {
        StartAddress *= BLOCK_SIZE;
        EndAddress   *= BLOCK_SIZE;
    }

    if ((errorState = sdTransmitCommand(SD_CMD_SD_ERASE_GRP_START | SD_CMD_RESPONSE_SHORT, (uint32_t)StartAddress, 1)) != SD_OK) {
        return errorState;
    }
    if ((errorState = sdTransmitCommand(SD_CMD_SD_ERASE_GRP_END | SD_CMD_RESPONSE_SHORT, (uint32_t)EndAddress, 1)) != SD_OK) {
        return errorState;
    }
    return sdTransmitCommand(SD_CMD_ERASE | SD_CMD_RESPONSE_SHORT, 0, 1);
}

SD_Error_t SD_GetCardInfo(void)
{
    SD_Error_t errorState = SD_OK;
    uint32_t temp = 0;

    // CSD parsing
    temp = (sdHandle.csd[0] & 0xFF000000U) >> 24;
    SD_CardInfo.SD_csd.CSDStruct      = (uint8_t)((temp & 0xC0U) >> 6);
    SD_CardInfo.SD_csd.SysSpecVersion = (uint8_t)((temp & 0x3CU) >> 2);
    SD_CardInfo.SD_csd.Reserved1      = (uint8_t)(temp & 0x03U);

    SD_CardInfo.SD_csd.TAAC           = (uint8_t)((sdHandle.csd[0] & 0x00FF0000U) >> 16);
    SD_CardInfo.SD_csd.NSAC           = (uint8_t)((sdHandle.csd[0] & 0x0000FF00U) >> 8);
    SD_CardInfo.SD_csd.MaxBusClkFrec  = (uint8_t)(sdHandle.csd[0] & 0x000000FFU);

    temp = (sdHandle.csd[1] & 0xFF000000U) >> 24;
    SD_CardInfo.SD_csd.CardComdClasses = (uint16_t)(temp << 4);

    temp = (sdHandle.csd[1] & 0x00FF0000U) >> 16;
    SD_CardInfo.SD_csd.CardComdClasses |= (uint16_t)((temp & 0xF0U) >> 4);
    SD_CardInfo.SD_csd.RdBlockLen       = (uint8_t)(temp & 0x0FU);

    temp = (sdHandle.csd[1] & 0x0000FF00U) >> 8;
    SD_CardInfo.SD_csd.PartBlockRead   = (uint8_t)((temp & 0x80U) >> 7);
    SD_CardInfo.SD_csd.WrBlockMisalign = (uint8_t)((temp & 0x40U) >> 6);
    SD_CardInfo.SD_csd.RdBlockMisalign = (uint8_t)((temp & 0x20U) >> 5);
    SD_CardInfo.SD_csd.DSRImpl         = (uint8_t)((temp & 0x10U) >> 4);
    SD_CardInfo.SD_csd.Reserved2       = 0;

    if (SD_CardType == SD_STD_CAPACITY_V1_1 || SD_CardType == SD_STD_CAPACITY_V2_0) {
        SD_CardInfo.SD_csd.DeviceSize = (temp & 0x03U) << 10;

        temp = sdHandle.csd[1] & 0x000000FFU;
        SD_CardInfo.SD_csd.DeviceSize |= temp << 2;

        temp = (sdHandle.csd[2] & 0xFF000000U) >> 24;
        SD_CardInfo.SD_csd.DeviceSize |= (temp & 0xC0U) >> 6;
        SD_CardInfo.SD_csd.MaxRdCurrentVDDMin = (uint8_t)((temp & 0x38U) >> 3);
        SD_CardInfo.SD_csd.MaxRdCurrentVDDMax = (uint8_t)(temp & 0x07U);

        temp = (sdHandle.csd[2] & 0x00FF0000U) >> 16;
        SD_CardInfo.SD_csd.MaxWrCurrentVDDMin = (uint8_t)((temp & 0xE0U) >> 5);
        SD_CardInfo.SD_csd.MaxWrCurrentVDDMax = (uint8_t)((temp & 0x1CU) >> 2);
        SD_CardInfo.SD_csd.DeviceSizeMul      = (uint8_t)((temp & 0x03U) << 1);

        temp = (sdHandle.csd[2] & 0x0000FF00U) >> 8;
        SD_CardInfo.SD_csd.DeviceSizeMul |= (uint8_t)((temp & 0x80U) >> 7);

        SD_CardInfo.CardCapacity  = (uint64_t)(SD_CardInfo.SD_csd.DeviceSize + 1U);
        SD_CardInfo.CardCapacity *= (1ULL << (SD_CardInfo.SD_csd.DeviceSizeMul + 2U));
        SD_CardInfo.CardBlockSize = 1U << SD_CardInfo.SD_csd.RdBlockLen;
        SD_CardInfo.CardCapacity  = (SD_CardInfo.CardCapacity * SD_CardInfo.CardBlockSize) / BLOCK_SIZE;
    } else if (SD_CardType == SD_HIGH_CAPACITY) {
        temp = sdHandle.csd[1] & 0x000000FFU;
        SD_CardInfo.SD_csd.DeviceSize = (temp & 0x3FU) << 16;

        temp = (sdHandle.csd[2] & 0xFF000000U) >> 24;
        SD_CardInfo.SD_csd.DeviceSize |= temp << 8;

        temp = (sdHandle.csd[2] & 0x00FF0000U) >> 16;
        SD_CardInfo.SD_csd.DeviceSize |= temp;

        temp = (sdHandle.csd[2] & 0x0000FF00U) >> 8;

        SD_CardInfo.CardCapacity  = ((uint64_t)SD_CardInfo.SD_csd.DeviceSize + 1ULL) * 1024ULL;
        SD_CardInfo.CardBlockSize = BLOCK_SIZE;
    } else {
        errorState = SD_ERROR;
    }

    SD_CardInfo.SD_csd.EraseGrSize = (uint8_t)((temp & 0x40U) >> 6);
    SD_CardInfo.SD_csd.EraseGrMul  = (uint8_t)((temp & 0x3FU) << 1);

    temp = sdHandle.csd[2] & 0x000000FFU;
    SD_CardInfo.SD_csd.EraseGrMul     |= (uint8_t)((temp & 0x80U) >> 7);
    SD_CardInfo.SD_csd.WrProtectGrSize = (uint8_t)(temp & 0x7FU);

    temp = (sdHandle.csd[3] & 0xFF000000U) >> 24;
    SD_CardInfo.SD_csd.WrProtectGrEnable = (uint8_t)((temp & 0x80U) >> 7);
    SD_CardInfo.SD_csd.ManDeflECC        = (uint8_t)((temp & 0x60U) >> 5);
    SD_CardInfo.SD_csd.WrSpeedFact       = (uint8_t)((temp & 0x1CU) >> 2);
    SD_CardInfo.SD_csd.MaxWrBlockLen     = (uint8_t)((temp & 0x03U) << 2);

    temp = (sdHandle.csd[3] & 0x00FF0000U) >> 16;
    SD_CardInfo.SD_csd.MaxWrBlockLen      |= (uint8_t)((temp & 0xC0U) >> 6);
    SD_CardInfo.SD_csd.WriteBlockPaPartial = (uint8_t)((temp & 0x20U) >> 5);
    SD_CardInfo.SD_csd.Reserved3           = 0;
    SD_CardInfo.SD_csd.ContentProtectAppli = (uint8_t)(temp & 0x01U);

    temp = (sdHandle.csd[3] & 0x0000FF00U) >> 8;
    SD_CardInfo.SD_csd.FileFormatGrouop = (uint8_t)((temp & 0x80U) >> 7);
    SD_CardInfo.SD_csd.CopyFlag         = (uint8_t)((temp & 0x40U) >> 6);
    SD_CardInfo.SD_csd.PermWrProtect    = (uint8_t)((temp & 0x20U) >> 5);
    SD_CardInfo.SD_csd.TempWrProtect    = (uint8_t)((temp & 0x10U) >> 4);
    SD_CardInfo.SD_csd.FileFormat       = (uint8_t)((temp & 0x0CU) >> 2);
    SD_CardInfo.SD_csd.ECC              = (uint8_t)(temp & 0x03U);

    temp = sdHandle.csd[3] & 0x000000FFU;
    SD_CardInfo.SD_csd.CSD_CRC   = (uint8_t)((temp & 0xFEU) >> 1);
    SD_CardInfo.SD_csd.Reserved4 = 1;

    // CID parsing
    SD_CardInfo.SD_cid.ManufacturerID = (uint8_t)((sdHandle.cid[0] & 0xFF000000U) >> 24);
    SD_CardInfo.SD_cid.OEM_AppliID    = (uint16_t)(((sdHandle.cid[0] & 0x00FFFF00U) >> 8));
    SD_CardInfo.SD_cid.ProdName1      = ((sdHandle.cid[0] & 0x000000FFU) << 24) |
                                        ((sdHandle.cid[1] & 0xFFFFFF00U) >> 8);
    SD_CardInfo.SD_cid.ProdName2      = (uint8_t)(sdHandle.cid[1] & 0x000000FFU);
    SD_CardInfo.SD_cid.ProdRev        = (uint8_t)((sdHandle.cid[2] & 0xFF000000U) >> 24);
    SD_CardInfo.SD_cid.ProdSN         = ((sdHandle.cid[2] & 0x00FFFFFFU) << 8) |
                                        ((sdHandle.cid[3] & 0xFF000000U) >> 24);

    temp = (sdHandle.cid[3] & 0x00FF0000U) >> 16;
    SD_CardInfo.SD_cid.Reserved1    = (uint8_t)((temp & 0xF0U) >> 4);
    SD_CardInfo.SD_cid.ManufactDate = (uint16_t)((temp & 0x0FU) << 8);
    SD_CardInfo.SD_cid.ManufactDate |= (uint16_t)((sdHandle.cid[3] & 0x0000FF00U) >> 8);

    temp = sdHandle.cid[3] & 0x000000FFU;
    SD_CardInfo.SD_cid.CID_CRC   = (uint8_t)((temp & 0xFEU) >> 1);
    SD_CardInfo.SD_cid.Reserved2 = 1;

    return errorState;
}

SD_Error_t SD_GetCardStatus(SD_CardStatus_t *pCardStatus)
{
    if (!pCardStatus) {
        return SD_INVALID_PARAMETER;
    }

    SD_Error_t errorState;
    uint32_t sdStatus[16] = { 0 };

    if ((errorState = sdTransmitCommand(SD_CMD_SET_BLOCKLEN | SD_CMD_RESPONSE_SHORT, 64, 1)) != SD_OK) {
        return errorState;
    }
    if ((errorState = sdTransmitCommand(SD_CMD_APP_CMD | SD_CMD_RESPONSE_SHORT, sdCardRCA, 1)) != SD_OK) {
        return errorState;
    }

    sdDataTransferInitPio(64, 64);
    errorState = sdTransmitCommand(SD_CMD_SD_APP_STAUS | SD_CMD_RESPONSE_SHORT |
                                   SDIO_CMD_DATA_TRANSFER_EXPECTED | SDIO_CMD_WAIT_PRV_DATA_FINISH |
                                   SDIO_CMD_CHECK_REP_CRC, 0, 1);
    if (errorState != SD_OK) {
        return errorState;
    }

    unsigned words = 0;
    const timeUs_t startUs = micros();
    const timeDelta_t timeoutUs = (timeDelta_t)(SDCARD_TIMEOUT_READ_MSEC * 1000U);
    for (;;) {
        const uint32_t flags = SDIO_HW->RINTSTS;
        if (flags & (SDIO_RINTSTS_DATA_ERROR_FLAGS | SDIO_RINTSTS_START_BIT_ERROR_BUSY | SDIO_RINTSTS_FINISH_BIT_ERROR)) {
            errorState = SD_ERROR;
            break;
        }
        while (words < ARRAYLEN(sdStatus) && !(SDIO_HW->STATUS & SDIO_STATUS_FIFO_EMPTY)) {
            sdStatus[words++] = SDIO_HW->DATA;
        }
        if (flags & SDIO_RINTSTS_DATA_FINISH) {
            if (words != ARRAYLEN(sdStatus)) {
                errorState = SD_ERROR;
            }
            break;
        }
        if (cmpTimeUs(micros(), startUs) >= timeoutUs) {
            errorState = SD_DATA_TIMEOUT;
            break;
        }
    }

    // Restore 512-byte block length for normal block transfers
    (void)sdTransmitCommand(SD_CMD_SET_BLOCKLEN | SD_CMD_RESPONSE_SHORT |
                            SDIO_CMD_WAIT_PRV_DATA_FINISH | SDIO_CMD_CHECK_REP_CRC, BLOCK_SIZE, 1);

    if (errorState != SD_OK) {
        return errorState;
    }

    memset(pCardStatus, 0, sizeof(*pCardStatus));
    pCardStatus->DAT_BUS_WIDTH          = (uint8_t)((sdStatus[0] & 0xC0U) >> 6);
    pCardStatus->SECURED_MODE           = (uint8_t)((sdStatus[0] & 0x20U) >> 5);
    pCardStatus->SD_CARD_TYPE           = (uint16_t)(((sdStatus[0] & 0x00FF0000U) >> 8) | ((sdStatus[0] & 0xFF000000U) >> 24));
    pCardStatus->SIZE_OF_PROTECTED_AREA = ((sdStatus[1] & 0x000000FFU) << 24) | ((sdStatus[1] & 0x0000FF00U) << 8) |
                                          ((sdStatus[1] & 0x00FF0000U) >> 8)  | ((sdStatus[1] & 0xFF000000U) >> 24);
    pCardStatus->SPEED_CLASS            = (uint8_t)(sdStatus[2] & 0xFFU);
    pCardStatus->PERFORMANCE_MOVE       = (uint8_t)((sdStatus[2] & 0xFF00U) >> 8);
    pCardStatus->AU_SIZE                = (uint8_t)((sdStatus[2] & 0xF00000U) >> 20);
    pCardStatus->ERASE_SIZE             = (uint16_t)(((sdStatus[2] & 0xFF000000U) >> 16) | (sdStatus[3] & 0xFFU));
    pCardStatus->ERASE_TIMEOUT          = (uint8_t)((sdStatus[3] & 0xFC00U) >> 10);
    pCardStatus->ERASE_OFFSET           = (uint8_t)((sdStatus[3] & 0x0300U) >> 8);

    return SD_OK;
}

STATIC_UNIT_TESTED SD_Error_t sdGetStatus(void)
{
    // Report busy without blocking on CMD13 while DAT0 is low (DATA_BUSY) or the data FSM is active
    if (SDIO_HW->STATUS & (SDIO_STATUS_DATA_BUSY | SDIO_STATUS_DATA_STATE_MACHINE_BUSY)) {
        return SD_BUSY;
    }

    if (sdTransmitCommand(SD_CMD_SEND_STATUS | SD_CMD_RESPONSE_SHORT, sdCardRCA, 1) != SD_OK) {
        return SD_ERROR;
    }

    const sdCardState_e cardState = (sdCardState_e)((SDIO_HW->RESP0 >> 9) & 0x0FU);
    if (cardState == SD_CARD_TRANSFER) {
        return SD_OK;
    }
    if (cardState == SD_CARD_ERROR) {
        return SD_ERROR;
    }
    return SD_BUSY;
}

bool SD_GetState(void)
{
    return !sdHostResetRequired && (sdGetStatus() == SD_OK);
}

bool SD_IsDetected(void)
{
    return (SDIO_HW->CDETECT & SDIO_CDETECT_CARD_DETECT) != 0;
}

static void sdioConfigurePin(ioTag_t tag, ioConfig_t cfg, bool claimOwner)
{
    const IO_t io = IOGetByTag(tag);
    if (!io) {
        return;
    }
    if (claimOwner) {
        IOInit(io, OWNER_SDCARD, RESOURCE_NONE, 0);
    }
    IOConfigGPIOAF(io, cfg, LL_GPIO_AF_12);
}

static bool sdioHardwareResetAndInit(void)
{
#ifdef SDCARD_SDIO_DEVICE
    if (SDCARD_SDIO_DEVICE != SDIODEV_1) {
        return false;
    }
#endif

    const bool claimOwner = !sdPinsConfigured;
    sdioConfigurePin(IO_TAG(SDCARD_SDIO_D0_PIN), IOCFG_UM324XF_SDIO_DATA, claimOwner);
#ifdef SDCARD_SDIO_4BIT
    sdioConfigurePin(IO_TAG(SDCARD_SDIO_D1_PIN), IOCFG_UM324XF_SDIO_DATA, claimOwner);
    sdioConfigurePin(IO_TAG(SDCARD_SDIO_D2_PIN), IOCFG_UM324XF_SDIO_DATA, claimOwner);
    sdioConfigurePin(IO_TAG(SDCARD_SDIO_D3_PIN), IOCFG_UM324XF_SDIO_DATA, claimOwner);
#endif
    sdioConfigurePin(IO_TAG(SDCARD_SDIO_CK_PIN),  IOCFG_UM324XF_SDIO_CLK,  claimOwner);
    sdioConfigurePin(IO_TAG(SDCARD_SDIO_CMD_PIN), IOCFG_UM324XF_SDIO_DATA, claimOwner);
    sdPinsConfigured = true;

    LL_AHB0_EnableClock(LL_AHB0_PERIPH_SDIO);
    LL_AHB0_ForceReset(LL_AHB0_PERIPH_SDIO);
    __DSB();
    LL_AHB0_ReleaseReset(LL_AHB0_PERIPH_SDIO);
    delay(1);

    memset(&sdHandle, 0, sizeof(sdHandle));
    memset((void *)&SD_CardInfo, 0, sizeof(SD_CardInfo));
    memset(sdDmaDescriptors, 0, sizeof(sdDmaDescriptors));
    SD_CardType = SD_STD_CAPACITY_V1_1;
    sdCardRCA = 0;
    sdHostResetRequired = false;

    SDIO_HW->WIDTH = 0;
    if (!sdioSetClockDivider(SDIO_INIT_CLK_DIV)) {
        return false;
    }

    SDIO_HW->RINTSTS = 0xFFFFFFFFU;
    // Mask RINTSTS interrupts (0 = masked); SDIO_IRQHandler is driven solely by IDMA IDINTEN
    SDIO_HW->INTMASK = 0;

    NVIC_SetPriority(SDIO_IRQn, NVIC_PRIO_SDIO);
    NVIC_EnableIRQ(SDIO_IRQn);

    return true;
}

STATIC_UNIT_TESTED SD_Error_t sdDoInit(void)
{
    SD_Error_t errorState = sdPowerOn();
    if (errorState != SD_OK) {
        return errorState;
    }

    errorState = sdInitializeCard();
    if (errorState != SD_OK) {
        return errorState;
    }

    errorState = SD_GetCardInfo();
    if (errorState != SD_OK) {
        return errorState;
    }

    // Select card (CMD7)
    errorState = sdTransmitCommand(SD_CMD_SEL_DESEL_CARD | SD_CMD_RESPONSE_SHORT, sdCardRCA, 1);
    if (errorState != SD_OK) {
        return errorState;
    }

    if (!sdioSetClockDivider(SDIO_TRANSFER_CLK_DIV)) {
        return SD_CMD_RSP_TIMEOUT;
    }

#ifdef SDCARD_SDIO_4BIT
    errorState = sdWideBusOperationConfig(SD_BUS_WIDE_4B);
#else
    errorState = sdWideBusOperationConfig(SD_BUS_WIDE_1B);
#endif

#ifdef SDCARD_SDIO_HIGH_SPEED
    if (errorState == SD_OK) {
        const SD_Error_t hsResult = sdSwitchHighSpeed();
        if (hsResult != SD_OK && hsResult != SD_UNSUPPORTED_FEATURE) {
            return hsResult;
        }
        if (hsResult == SD_OK && !sdioSetClockDivider(SDIO_HIGH_SPEED_CLK_DIV)) {
            return SD_CMD_RSP_TIMEOUT;
        }
    }
#endif

    // Set 512-byte block length once after SCR / CMD6 transfers
    if (errorState == SD_OK) {
        errorState = sdTransmitCommand(SD_CMD_SET_BLOCKLEN | SD_CMD_RESPONSE_SHORT |
                                       SDIO_CMD_WAIT_PRV_DATA_FINISH | SDIO_CMD_CHECK_REP_CRC,
                                       BLOCK_SIZE, 1);
    }

    return errorState;
}

bool SD_Initialize_LL(DMA_t dma)
{
    UNUSED(dma);
    return true;
}

// INAV sdcard_sdio.c checks `SD_Init() != SD_OK` (0 = success, non-zero = error)
bool SD_Init(void)
{
    if (!sdioHardwareResetAndInit()) {
        return true;
    }
    return sdDoInit() != SD_OK;
}

void SDIO_IRQHandler(void)
{
    const uint32_t idsts = SDIO_HW->IDSTS;
    if (SDIO_HW->IDINTEN == 0) {
        return;
    }

    if (idsts & (SDIO_IDSTS_FBE | SDIO_IDSTS_CES)) {
        sdRecordTransferFailure(SD_ERROR);
        SDIO_HW->IDSTS = idsts & (SDIO_IDSTS_FBE | SDIO_IDSTS_CES | SDIO_IDSTS_TI |
                                  SDIO_IDSTS_RI | SDIO_IDSTS_DU | SDIO_IDSTS_NIS | SDIO_IDSTS_AIS);
        return;
    }

    if (((idsts & SDIO_IDSTS_TI) && sdHandle.txPending) ||
        ((idsts & SDIO_IDSTS_RI) && sdHandle.rxPending)) {
        sdHandle.dmaComplete = true;
    }

    SDIO_HW->IDSTS = idsts & (SDIO_IDSTS_TI | SDIO_IDSTS_RI | SDIO_IDSTS_DU |
                              SDIO_IDSTS_NIS | SDIO_IDSTS_AIS);
}

#endif // defined(UM324xF) && defined(USE_SDCARD_SDIO)
