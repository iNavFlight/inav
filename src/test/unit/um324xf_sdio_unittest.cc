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

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

extern "C" {
#include "platform.h"
#include "build/build_config.h"
#include "common/time.h"
#include "common/utils.h"
#include "drivers/io.h"
#include "drivers/nvic.h"
#include "drivers/time.h"

#define USE_SDCARD
#define USE_SDCARD_SDIO
#define SDCARD_SDIO_4BIT
#define SDCARD_SDIO_HIGH_SPEED
// Unit-test target.h does not enable TARGET_IO_PORTD, so map CMD to NONE for host tests
#define SDCARD_SDIO_CMD_PIN NONE

#include "drivers/sdcard/sdcard_standard.h"
#include "drivers/sdcard/sdmmc_sdio.h"

// Minimal UM324xF DWC_mshc SDIO register block and bit masks (from um324xf.h) for host simulation
typedef struct {
    volatile uint32_t CTRL;
    volatile uint32_t POWEN;
    volatile uint32_t CLKDIV;
    uint32_t RESERVED0;
    volatile uint32_t CLKENA;
    volatile uint32_t TIMEOUT;
    volatile uint32_t WIDTH;
    volatile uint32_t BLKSIZ;
    volatile uint32_t BYTCNT;
    volatile uint32_t INTMASK;
    volatile uint32_t CMDARG;
    volatile uint32_t CMD;
    volatile uint32_t RESP0;
    volatile uint32_t RESP1;
    volatile uint32_t RESP2;
    volatile uint32_t RESP3;
    volatile uint32_t MINTSTS;
    volatile uint32_t RINTSTS;
    volatile uint32_t STATUS;
    volatile uint32_t FIFOTH;
    volatile uint32_t CDETECT;
    volatile uint32_t WRTPRT;
    uint32_t RESERVED1;
    volatile uint32_t TCBCNT;
    volatile uint32_t TBBCNT;
    volatile uint32_t DEBOUNCE;
    uint32_t RESERVED2[4];
    volatile uint32_t RST;
    uint32_t RESERVED3;
    volatile uint32_t BMOD;
    volatile uint32_t PLDMND;
    volatile uint32_t DBADDR;
    volatile uint32_t IDSTS;
    volatile uint32_t IDINTEN;
    volatile uint32_t DSCADDR;
    volatile uint32_t BUFADDR;
    uint32_t RESERVED4[37];
    volatile uint32_t ENABLESHIFT;
    uint32_t RESERVED5[59];
    volatile uint32_t DATA;
} SDIO_TypeDef;

#define SDIO_CTRL_FIFO_RST                      (1UL << 1)
#define SDIO_CTRL_DMA_RST                       (1UL << 2)
#define SDIO_CTRL_INT_EN                        (1UL << 4)
#define SDIO_CTRL_USE_INTERNAL_DMAC             (1UL << 25)
#define SDIO_POWEN_POWER_ENABLE                 (1UL << 0)
#define SDIO_CLKENA_CLK_EN                      (1UL << 0)
#define SDIO_WIDTH_WIDTH0                       (1UL << 0)

#define SDIO_CMD_CMD_INDEX                      0x0000003FUL
#define SDIO_CMD_REP_EXPECT                     (1UL << 6)
#define SDIO_CMD_REP_LONG                       (1UL << 7)
#define SDIO_CMD_CHECK_REP_CRC                  (1UL << 8)
#define SDIO_CMD_DATA_TRANSFER_EXPECTED         (1UL << 9)
#define SDIO_CMD_READ_WRITE                     (1UL << 10)
#define SDIO_CMD_SEND_AUTO_STOP                 (1UL << 12)
#define SDIO_CMD_WAIT_PRV_DATA_FINISH           (1UL << 13)
#define SDIO_CMD_STOP_ABORT_CMD                 (1UL << 14)
#define SDIO_CMD_SEND_INI_SEQ                   (1UL << 15)
#define SDIO_CMD_UPDATE_CLK                     (1UL << 21)
#define SDIO_CMD_START_CMD                      (1UL << 31)

#define SDIO_RINTSTS_ACK_ERROR                  (1UL << 1)
#define SDIO_RINTSTS_CMD_FINISH                 (1UL << 2)
#define SDIO_RINTSTS_DATA_FINISH                (1UL << 3)
#define SDIO_RINTSTS_ACK_CRC_ERROR              (1UL << 6)
#define SDIO_RINTSTS_DATA_CRC_ERROR             (1UL << 7)
#define SDIO_RINTSTS_ACK_TIMEOUT                (1UL << 8)
#define SDIO_RINTSTS_READ_DATA_TIMEOUT          (1UL << 9)
#define SDIO_RINTSTS_DATA_LOSS_TIMEOUT          (1UL << 10)
#define SDIO_RINTSTS_FIFO_UNDER_OVER_RUN        (1UL << 11)
#define SDIO_RINTSTS_HARDLOCK_WRITE_ERROR       (1UL << 12)
#define SDIO_RINTSTS_START_BIT_ERROR_BUSY       (1UL << 13)
#define SDIO_RINTSTS_OUTO_CMD_FINISH            (1UL << 14)
#define SDIO_RINTSTS_FINISH_BIT_ERROR           (1UL << 15)

#define SDIO_STATUS_FIFO_RX_MATERMARK           (1UL << 0)
#define SDIO_STATUS_FIFO_EMPTY                  (1UL << 2)
#define SDIO_STATUS_DATA_BUSY                   (1UL << 9)
#define SDIO_STATUS_DATA_STATE_MACHINE_BUSY     (1UL << 10)
#define SDIO_STATUS_RESPONSE_INDEX_Pos          11U
#define SDIO_STATUS_RESPONSE_INDEX              (0x3FUL << SDIO_STATUS_RESPONSE_INDEX_Pos)

#define SDIO_FIFOTH_TX_WMARK_Pos                0U
#define SDIO_FIFOTH_RX_WMARK_Pos                16U
#define SDIO_FIFOTH_MULTI_TRANSACTION_SIZE_Pos  28U

#define SDIO_CDETECT_CARD_DETECT                (1UL << 0)
#define SDIO_BMOD_SWR                           (1UL << 0)
#define SDIO_BMOD_FB                            (1UL << 1)
#define SDIO_BMOD_DE                            (1UL << 7)

#define SDIO_IDSTS_TI                           (1UL << 0)
#define SDIO_IDSTS_RI                           (1UL << 1)
#define SDIO_IDSTS_FBE                          (1UL << 2)
#define SDIO_IDSTS_DU                           (1UL << 4)
#define SDIO_IDSTS_CES                          (1UL << 5)
#define SDIO_IDSTS_NIS                          (1UL << 8)
#define SDIO_IDSTS_AIS                          (1UL << 9)

#define SDIO_IDINTEN_TI                         (1UL << 0)
#define SDIO_IDINTEN_RI                         (1UL << 1)
#define SDIO_IDINTEN_FBE                        (1UL << 2)
#define SDIO_IDINTEN_NIS                        (1UL << 8)
#define SDIO_IDINTEN_AI                         (1UL << 9)

#define UM324xF_IO_MODE_AF                      2
#define UM324xF_IO_DRIVE_2MA                    0
#define UM324xF_IO_DRIVE_12MA                   3
#define UM324xF_IO_PP                           0
#define UM324xF_IO_PULL_NONE                    0
#define UM324xF_IO_PULL_UP                      1
#ifndef IO_CONFIG
#define IO_CONFIG(mode, drive, otype, pupd)     ((mode) | ((drive) << 2) | ((otype) << 4) | ((pupd) << 5))
#endif
#define LL_GPIO_AF_12                           12U
#define LL_AHB0_PERIPH_SDIO                     (1UL << 12)
#define SDIO_IRQn                               ((IRQn_Type)47)

#ifndef DMA_RAM
#define DMA_RAM
#endif

SDIO_TypeDef *mockSdioAccess(void);
#define SDIO_HW mockSdioAccess()
#define UM324xF

static uint32_t mockPrimask = 0;
static bool mockAhb0ResetAsserted = false;
static inline uint32_t __get_PRIMASK(void) { return mockPrimask; }
static inline void __set_PRIMASK(uint32_t p) { mockPrimask = p; }
static inline void __disable_irq(void) { mockPrimask = 1; }
static inline void __DSB(void) {}
static inline void LL_AHB0_EnableClock(uint32_t) {}
static inline void LL_AHB0_ForceReset(uint32_t) { mockAhb0ResetAsserted = true; }
static inline void LL_AHB0_ReleaseReset(uint32_t) { mockAhb0ResetAsserted = false; }
static inline void NVIC_SetPriority(IRQn_Type, uint32_t) {}
static inline void NVIC_EnableIRQ(IRQn_Type) {}

static timeMs_t mockTimeMs = 1000;
static timeUs_t mockTimeUs = 1000000;

IO_t IOGetByTag(ioTag_t) { return IO_NONE; }
void IOInit(IO_t, resourceOwner_e, resourceType_e, uint8_t) {}
void IOConfigGPIOAF(IO_t, ioConfig_t, uint8_t) {}
timeMs_t millis(void) { return mockTimeMs; }
timeUs_t micros(void) { return mockTimeUs; }
void delay(timeMs_t ms)
{
    mockTimeMs += ms;
    mockTimeUs += (timeUs_t)ms * 1000U;
}

#include "drivers/sdcard/sdmmc_sdio_um324xf.c"
}

#include "gtest/gtest.h"

namespace {

constexpr uint32_t WRITE_DETECT_BIT = 1U << 31;
constexpr uint32_t SD_CARD_STATE_TRANSFER = 4U << 9;
constexpr uint32_t OCR_POWER_UP_DONE = 1U << 31;
constexpr uint32_t OCR_HIGH_CAPACITY = 1U << 30;

struct ClockUpdate {
    uint32_t clkena;
    uint32_t clkdiv;
    uint32_t cmd;
};

struct CommandRecord {
    uint32_t index;
    uint32_t arg;
};

struct SdioModel {
    uint32_t rintstsRaw = 0;
    uint32_t idstsRaw = 0;
    uint32_t busy = 0;
    uint32_t responseIndex = 0;
    bool pioDataAvailable = false;
    bool acceptCommands = true;
    std::vector<uint32_t> commands;
    std::vector<CommandRecord> commandRecords;
    std::vector<ClockUpdate> clockUpdates;
    std::function<uint32_t(uint32_t index)> response;
};

SDIO_TypeDef mockSdio;
SdioModel model;

void syncWriteOneToClear(volatile uint32_t &reg, uint32_t &raw)
{
    if (reg != (raw | WRITE_DETECT_BIT)) {
        raw &= ~reg;
    }
    reg = raw | WRITE_DETECT_BIT;
}

void raiseRintsts(uint32_t flags)
{
    syncWriteOneToClear(mockSdio.RINTSTS, model.rintstsRaw);
    model.rintstsRaw |= flags;
    mockSdio.RINTSTS = model.rintstsRaw | WRITE_DETECT_BIT;
}

void raiseIdsts(uint32_t flags)
{
    syncWriteOneToClear(mockSdio.IDSTS, model.idstsRaw);
    model.idstsRaw |= flags;
    mockSdio.IDSTS = model.idstsRaw | WRITE_DETECT_BIT;
}

void executeCommand(uint32_t cmd)
{
    if (cmd & SDIO_CMD_UPDATE_CLK) {
        model.clockUpdates.push_back({ mockSdio.CLKENA, mockSdio.CLKDIV, cmd });
        return;
    }

    const uint32_t index = cmd & SDIO_CMD_CMD_INDEX;
    model.commands.push_back(index);
    model.commandRecords.push_back({ index, mockSdio.CMDARG });
    model.responseIndex = index;
    mockSdio.RESP0 = model.response ? model.response(index) : 0;

    uint32_t flags = SDIO_RINTSTS_CMD_FINISH;
    if ((cmd & SDIO_CMD_DATA_TRANSFER_EXPECTED) &&
        (index == SD_CMD_SD_APP_SEND_SCR || index == SD_CMD_HS_SWITCH)) {
        // Palindrome word: SCR reports SD_SPEC=1 with 1-bit & 4-bit support;
        // CMD6 status reports function group 1 switched to High Speed (1).
        mockSdio.DATA = 0x01050501U;
        model.pioDataAvailable = true;
        flags |= SDIO_RINTSTS_DATA_FINISH;
    }
    raiseRintsts(flags);
}

} // namespace

extern "C" SDIO_TypeDef *mockSdioAccess(void)
{
    syncWriteOneToClear(mockSdio.RINTSTS, model.rintstsRaw);
    syncWriteOneToClear(mockSdio.IDSTS, model.idstsRaw);
    mockSdio.CTRL &= ~(SDIO_CTRL_FIFO_RST | SDIO_CTRL_DMA_RST);
    mockSdio.BMOD &= ~SDIO_BMOD_SWR;

    const uint32_t cmd = mockSdio.CMD;
    if ((cmd & SDIO_CMD_START_CMD) && model.acceptCommands) {
        mockSdio.CMD = cmd & ~SDIO_CMD_START_CMD;
        executeCommand(cmd);
    }

    const uint32_t fifoFlags = model.pioDataAvailable ? 0U : SDIO_STATUS_FIFO_EMPTY;
    mockSdio.STATUS = model.busy | fifoFlags |
                      (model.responseIndex << SDIO_STATUS_RESPONSE_INDEX_Pos);
    return &mockSdio;
}

class Um324xfSdioTest : public ::testing::Test {
protected:
    alignas(32) uint32_t buffer[2 * 512 / sizeof(uint32_t)];
    unsigned busyReplies = 0;

    void SetUp() override
    {
        std::memset(&mockSdio, 0, sizeof(mockSdio));
        model = SdioModel{};
        mockTimeMs = 1000;
        mockTimeUs = 1000000;
        mockAhb0ResetAsserted = false;
        SD_CardType = SD_HIGH_CAPACITY;
        SD_CardInfo.CardCapacity = 1000;
        std::memset(buffer, 0, sizeof(buffer));
        busyReplies = 0;

        model.response = [this](uint32_t index) -> uint32_t {
            if (index == SD_CMD_HS_SEND_EXT_CSD) {
                return 0x1AAU;
            }
            if (index == SD_CMD_SD_APP_OP_COND) {
                if (busyReplies == 0) {
                    return OCR_POWER_UP_DONE | OCR_HIGH_CAPACITY;
                }
                busyReplies--;
                return 0;
            }
            if (index == SD_CMD_SEND_STATUS) {
                return SD_CARD_STATE_TRANSFER;
            }
            return 0;
        };
    }

    unsigned commandCount(uint32_t index) const
    {
        return static_cast<unsigned>(std::count(model.commands.begin(), model.commands.end(), index));
    }
};

TEST_F(Um324xfSdioTest, StatusPollReturnsBusyWithoutCmd13WhileDat0LowOrFsmBusy)
{
    model.busy = SDIO_STATUS_DATA_BUSY;
    EXPECT_EQ(SD_BUSY, sdGetStatus());
    EXPECT_TRUE(model.commands.empty());

    model.busy = SDIO_STATUS_DATA_STATE_MACHINE_BUSY;
    EXPECT_EQ(SD_BUSY, sdGetStatus());
    EXPECT_TRUE(model.commands.empty());

    model.busy = 0;
    EXPECT_EQ(SD_OK, sdGetStatus());
    EXPECT_EQ(std::vector<uint32_t>{ SD_CMD_SEND_STATUS }, model.commands);
}

TEST_F(Um324xfSdioTest, ReadCompletesOnlyAfterIdmaDataFinishAndHostIdle)
{
    ASSERT_EQ(SD_OK, SD_ReadBlocks_DMA(5, buffer, 512, 1));
    EXPECT_EQ(std::vector<uint32_t>{ SD_CMD_READ_SINGLE_BLOCK }, model.commands);

    raiseIdsts(SDIO_IDSTS_RI);
    SDIO_IRQHandler();
    raiseRintsts(SDIO_RINTSTS_DATA_FINISH);
    model.busy = SDIO_STATUS_DATA_STATE_MACHINE_BUSY;

    EXPECT_EQ(SD_BUSY, SD_CheckRead());

    model.busy = 0;
    EXPECT_EQ(SD_OK, SD_CheckRead());
}

TEST_F(Um324xfSdioTest, WriteReportsTimeoutAndRecoversCleanlyOnSubsequentSdInit)
{
    ASSERT_EQ(SD_OK, SD_WriteBlocks_DMA(12, buffer, 512, 1));
    EXPECT_EQ(std::vector<uint32_t>{ SD_CMD_WRITE_SINGLE_BLOCK }, model.commands);
    EXPECT_EQ(SD_BUSY, SD_CheckWrite());

    delay(SDCARD_TIMEOUT_WRITE_MSEC);
    EXPECT_EQ(SD_DATA_TIMEOUT, SD_CheckWrite());

    // INAV sdcardSdio_reset() calls SD_Init() (expects 0 / false on success)
    EXPECT_FALSE(SD_Init());
    EXPECT_FALSE(mockAhb0ResetAsserted);
    EXPECT_EQ(0U, mockSdio.CLKDIV);
    EXPECT_EQ(SDIO_WIDTH_WIDTH0, mockSdio.WIDTH);
    ASSERT_FALSE(model.commandRecords.empty());
    EXPECT_EQ(SD_CMD_SET_BLOCKLEN, model.commandRecords.back().index);
    EXPECT_EQ(512U, model.commandRecords.back().arg);
}

TEST_F(Um324xfSdioTest, ClockDividerUpdateFollowsThreeStepSequence)
{
    mockSdio.CLKENA = SDIO_CLKENA_CLK_EN;
    mockSdio.CLKDIV = 1;

    EXPECT_TRUE(sdioSetClockDivider(0));
    ASSERT_EQ(3U, model.clockUpdates.size());
    EXPECT_EQ(0U, model.clockUpdates[0].clkena);
    EXPECT_EQ(1U, model.clockUpdates[0].clkdiv);
    EXPECT_EQ(0U, model.clockUpdates[1].clkena);
    EXPECT_EQ(0U, model.clockUpdates[1].clkdiv);
    EXPECT_EQ(SDIO_CLKENA_CLK_EN, model.clockUpdates[2].clkena);
    EXPECT_EQ(0U, model.clockUpdates[2].clkdiv);
}

TEST_F(Um324xfSdioTest, Acmd41PollingStopsAfterOneSecondTimeout)
{
    SD_CardType = SD_STD_CAPACITY_V1_1;
    busyReplies = UINT32_MAX;
    const timeMs_t start = mockTimeMs;

    EXPECT_EQ(SD_INVALID_VOLTRANGE, sdPowerOn());
    EXPECT_GE(mockTimeMs - start, 1000U);
    EXPECT_LE(mockTimeMs - start, 1010U);
}
