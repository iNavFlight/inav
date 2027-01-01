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

#include "platform.h"

#if defined(UM324xF) && defined(USE_DRONECAN)

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "build/atomic.h"
#include "common/log.h"
#include "common/time.h"
#include "common/utils.h"
#include "drivers/io.h"
#include "drivers/nvic.h"
#include "drivers/resource.h"
#include "drivers/time.h"

#include "canard.h"
#include "canard_stm32_driver.h"

#if defined(CAN1_TX) && defined(CAN1_RX)
#define DRONECAN_INSTANCE       CAN1
#define DRONECAN_APB3_PERIPH    LL_APB3_PERIPH_CAN1
#define DRONECAN_IRQn           CAN1_IRQn
#define DRONECAN_IRQHandler     CAN1_IRQHandler
#define DRONECAN_TX_PIN         CAN1_TX
#define DRONECAN_RX_PIN         CAN1_RX
#ifdef CAN1_STANDBY
#define DRONECAN_STANDBY_PIN    CAN1_STANDBY
#endif
#elif defined(CAN2_TX) && defined(CAN2_RX)
#define DRONECAN_INSTANCE       CAN2
#define DRONECAN_APB3_PERIPH    LL_APB3_PERIPH_CAN2
#define DRONECAN_IRQn           CAN2_IRQn
#define DRONECAN_IRQHandler     CAN2_IRQHandler
#define DRONECAN_TX_PIN         CAN2_TX
#define DRONECAN_RX_PIN         CAN2_RX
#ifdef CAN2_STANDBY
#define DRONECAN_STANDBY_PIN    CAN2_STANDBY
#endif
#else
#error "USE_DRONECAN on UM324xF requires CAN1_TX/CAN1_RX or CAN2_TX/CAN2_RX in target.h"
#endif

#define RX_BUFFER_SIZE          32U
// Abort an unacknowledged frame after 20 ms (>20 full-length frames at 125 kbps)
// so an unplugged bus does not hold the single TX buffer forever and exhaust libcanard's pool.
#define CAN_TX_TIMEOUT_US       20000U

typedef struct {
    volatile uint8_t writeIndex;
    volatile uint8_t readIndex;
    CanardCANFrame frames[RX_BUFFER_SIZE];
} canRxBuffer_t;

typedef struct {
    bool pending;
    bool aborted;
    timeUs_t deadlineUs;
} canTxState_t;

static canRxBuffer_t rxBuffer;
static canTxState_t txState;
static bool canInitialized = false;
static volatile uint32_t rxDropCount = 0;
static volatile uint32_t lastErrorCapture = 0;

static void canardUM324xFGPIOInit(void)
{
    const IO_t txPin = IOGetByTag(IO_TAG(DRONECAN_TX_PIN));
    const IO_t rxPin = IOGetByTag(IO_TAG(DRONECAN_RX_PIN));

    IOInit(txPin, OWNER_DRONECAN, RESOURCE_CAN_TX, 0);
    IOConfigGPIOAF(txPin, IOCFG_AF_PP_FAST_UP, LL_GPIO_AF_9);

    IOInit(rxPin, OWNER_DRONECAN, RESOURCE_CAN_RX, 0);
    IOConfigGPIOAF(rxPin, IOCFG_AF_PP_FAST_UP, LL_GPIO_AF_9);

#ifdef DRONECAN_STANDBY_PIN
    const IO_t standbyPin = IOGetByTag(IO_TAG(DRONECAN_STANDBY_PIN));
    IOInit(standbyPin, OWNER_DRONECAN, RESOURCE_CAN_STANDBY, 0);
    IOConfigGPIO(standbyPin, IOCFG_OUT_PP);
    IOLo(standbyPin);
#endif
}

static int8_t rxBufferPushFrame(canRxBuffer_t *rxBuf, const CanardCANFrame *frame)
{
    const uint8_t wi = rxBuf->writeIndex;
    uint8_t next = wi + 1U;
    if (next >= RX_BUFFER_SIZE) {
        next = 0U;
    }

    if (next == rxBuf->readIndex) {
        return -1;
    }

    memcpy(&rxBuf->frames[wi], frame, sizeof(*frame));
    __DMB();
    rxBuf->writeIndex = next;
    return 0;
}

static int8_t rxBufferPopFrame(canRxBuffer_t *rxBuf, CanardCANFrame *frame)
{
    const uint8_t ri = rxBuf->readIndex;
    if (rxBuf->writeIndex == ri) {
        return -1;
    }

    uint8_t next = ri + 1U;
    if (next >= RX_BUFFER_SIZE) {
        next = 0U;
    }

    __DMB();
    memcpy(frame, &rxBuf->frames[ri], sizeof(*frame));
    rxBuf->readIndex = next;
    return 0;
}

static uint8_t rxBufferNumMessages(const canRxBuffer_t *rxBuf)
{
    const uint8_t wi = rxBuf->writeIndex;
    const uint8_t ri = rxBuf->readIndex;
    if (wi < ri) {
        return (uint8_t)((wi + RX_BUFFER_SIZE) - ri);
    }
    return (uint8_t)(wi - ri);
}

// Must be called with DRONECAN_IRQn masked (ATOMIC_BLOCK(NVIC_PRIO_CAN) or ISR).
static void pollTxStateLocked(timeUs_t nowUs)
{
    if (!txState.pending) {
        return;
    }

    if (!txState.aborted && cmpTimeUs(nowUs, txState.deadlineUs) >= 0 &&
        !LL_CAN_IsActiveFlag_TI(DRONECAN_INSTANCE)) {
        LL_CAN_RequestAbortTransmit(DRONECAN_INSTANCE);
        txState.aborted = true;
    }

    if (txState.aborted) {
        // AT cannot stop a frame already on the wire; wait until TS=0 and TBS=1,
        // then clear any residual TI flag before accepting a new frame.
        const uint32_t status = LL_CAN_ReadStatus(DRONECAN_INSTANCE);
        if ((status & (CAN_CONFIG0_TS | CAN_CONFIG0_TBS)) == CAN_CONFIG0_TBS) {
            LL_CAN_ClearFlag_TI(DRONECAN_INSTANCE);
            txState.pending = false;
            txState.aborted = false;
        }
    }
}

static uint8_t decodeLastErrorCode(uint32_t ecc)
{
    if (ecc & LL_CAN_ERROR_STUFF) {
        return 1U;
    }
    if (ecc & LL_CAN_ERROR_FORM) {
        return 2U;
    }
    if (ecc & LL_CAN_ERROR_ACK) {
        return 3U;
    }
    if (ecc & LL_CAN_ERROR_BIT) {
        return 4U;
    }
    if (ecc & LL_CAN_ERROR_CRC) {
        return 6U;
    }
    return 0U;
}

int16_t canardSTM32CAN1_Init(uint32_t bitrate)
{
    if (bitrate == 0U || bitrate > 1000000U) {
        LOG_ERROR(CAN, "Invalid CAN bitrate %lu", (unsigned long)bitrate);
        return -CANARD_ERROR_INVALID_ARGUMENT;
    }

    NVIC_DisableIRQ(DRONECAN_IRQn);
    canInitialized = false;
    memset(&rxBuffer, 0, sizeof(rxBuffer));
    memset(&txState, 0, sizeof(txState));
    rxDropCount = 0U;
    lastErrorCapture = 0U;

    canardUM324xFGPIOInit();

    LL_APB3_EnableClock(DRONECAN_APB3_PERIPH);
    LL_APB3_ForceReset(DRONECAN_APB3_PERIPH);
    LL_APB3_ReleaseReset(DRONECAN_APB3_PERIPH);

    // Bit timing and acceptance filter registers are writable only in reset mode.
    bool ok = (LL_CAN_EnterResetMode(DRONECAN_INSTANCE, LL_CAN_MODE_TIMEOUT) == SUCCESS) &&
              (LL_CAN_SetBitRate(DRONECAN_INSTANCE, bitrate) == SUCCESS);

    if (ok) {
        LL_CAN_SetOperatingMode(DRONECAN_INSTANCE, LL_CAN_MODE_NORMAL);
        LL_CAN_SetFilterMode(DRONECAN_INSTANCE, LL_CAN_FILTER_MODE_SINGLE);
        LL_CAN_ConfigFilter(DRONECAN_INSTANCE, 0U, LL_CAN_FILTER_MASK_ALL);
        LL_CAN_ClearFlag_ALL(DRONECAN_INSTANCE);
        LL_CAN_EnableIT_RI(DRONECAN_INSTANCE);
        LL_CAN_EnableIT_TI(DRONECAN_INSTANCE);
        LL_CAN_EnableIT_DOI(DRONECAN_INSTANCE);
        LL_CAN_EnableIT_EWI(DRONECAN_INSTANCE);
        ok = (LL_CAN_ExitResetMode(DRONECAN_INSTANCE, LL_CAN_MODE_TIMEOUT) == SUCCESS);
    }

    if (!ok) {
        LL_APB3_ForceReset(DRONECAN_APB3_PERIPH);
        LL_APB3_ReleaseReset(DRONECAN_APB3_PERIPH);
        LL_APB3_DisableClock(DRONECAN_APB3_PERIPH);
        LOG_ERROR(CAN, "Failed UM324xF CAN init at %lu bps", (unsigned long)bitrate);
        return -CANARD_ERROR_INTERNAL;
    }

    canInitialized = true;
    NVIC_ClearPendingIRQ(DRONECAN_IRQn);
    NVIC_SetPriority(DRONECAN_IRQn, NVIC_PRIO_CAN);
    NVIC_EnableIRQ(DRONECAN_IRQn);

    return CANARD_OK;
}

int16_t canardSTM32Receive(CanardCANFrame *const rx_frame)
{
    if (rx_frame == NULL) {
        return -CANARD_ERROR_INVALID_ARGUMENT;
    }

    if (rxBufferPopFrame(&rxBuffer, rx_frame) == 0) {
        return 1;
    }
    return 0;
}

int16_t canardSTM32Transmit(const CanardCANFrame *const tx_frame)
{
    if (tx_frame == NULL) {
        return -CANARD_ERROR_INVALID_ARGUMENT;
    }
    if ((tx_frame->id & CANARD_CAN_FRAME_ERR) != 0U ||
        tx_frame->data_len > CANARD_CAN_FRAME_MAX_DATA_LEN) {
        return -CANARD_ERROR_INVALID_ARGUMENT;
    }
    if (!canInitialized) {
        return -CANARD_ERROR_INTERNAL;
    }

    LL_CAN_MsgTypeDef msg = {0};
    if ((tx_frame->id & CANARD_CAN_FRAME_EFF) != 0U) {
        msg.IDE = LL_CAN_ID_EXT;
        msg.ExtId = tx_frame->id & CANARD_CAN_EXT_ID_MASK;
    } else {
        msg.IDE = LL_CAN_ID_STD;
        msg.StdId = tx_frame->id & CANARD_CAN_STD_ID_MASK;
    }
    msg.RTR = ((tx_frame->id & CANARD_CAN_FRAME_RTR) != 0U) ? LL_CAN_RTR_REMOTE : LL_CAN_RTR_DATA;
    msg.DLC = tx_frame->data_len;
    memcpy(msg.Data, tx_frame->data, tx_frame->data_len);

    const timeUs_t nowUs = micros();
    int16_t result = 0;

    ATOMIC_BLOCK(NVIC_PRIO_CAN) {
        pollTxStateLocked(nowUs);
        if (!txState.pending &&
            !LL_CAN_IsActiveFlag_BS(DRONECAN_INSTANCE) &&
            LL_CAN_IsActiveFlag_TBS(DRONECAN_INSTANCE)) {
            if (LL_CAN_Transmit(DRONECAN_INSTANCE, &msg) == SUCCESS) {
                txState.pending = true;
                txState.aborted = false;
                txState.deadlineUs = nowUs + CAN_TX_TIMEOUT_US;
                result = 1;
            }
        }
    }

    return result;
}

void canardSTM32GetProtocolStatus(canardProtocolStatus_t *pProtocolStat)
{
    if (pProtocolStat == NULL) {
        return;
    }
    if (!canInitialized) {
        memset(pProtocolStat, 0, sizeof(*pProtocolStat));
        return;
    }

    const timeUs_t nowUs = micros();
    ATOMIC_BLOCK(NVIC_PRIO_CAN) {
        pollTxStateLocked(nowUs);
        if (LL_CAN_IsActiveFlag_BEI(DRONECAN_INSTANCE)) {
            lastErrorCapture = LL_CAN_ReadErrorCode(DRONECAN_INSTANCE);
            LL_CAN_ClearFlag_BEI(DRONECAN_INSTANCE);
        }
    }

    const uint32_t tec = LL_CAN_GetTransmitErrorCounter(DRONECAN_INSTANCE);
    const uint32_t rec = LL_CAN_GetReceiveErrorCounter(DRONECAN_INSTANCE);
    const uint32_t busOff = LL_CAN_IsActiveFlag_BS(DRONECAN_INSTANCE);

    pProtocolStat->BusOff = busOff;
    pProtocolStat->ErrorPassive = (!busOff && (tec >= 128U || rec >= 128U)) ? 1U : 0U;
    pProtocolStat->tec = (uint8_t)tec;
    pProtocolStat->rec = (uint8_t)rec;
    pProtocolStat->lec = decodeLastErrorCode(lastErrorCapture);
}

int32_t canardSTM32GetTxQueueFillLevel(void)
{
    return txState.pending ? 1 : 0;
}

int32_t canardSTM32GetRxFifoFillLevel(void)
{
    return rxBufferNumMessages(&rxBuffer);
}

uint32_t canardSTM32GetAndClearRxDropCount(void)
{
    uint32_t count;
    ATOMIC_BLOCK(NVIC_PRIO_CAN) {
        count = rxDropCount;
        rxDropCount = 0U;
    }
    return count;
}

void canardSTM32RecoverFromBusOff(void)
{
    if (!canInitialized) {
        return;
    }

    // On bus-off the UM324xF CAN core automatically sets RM=1. Clearing RM starts
    // the hardware 128x11 recessive-bit recovery sequence in the background while
    // dronecanUpdate() polls BusOff at 20 ms intervals without blocking the FC loop.
    ATOMIC_BLOCK(NVIC_PRIO_CAN) {
        txState.pending = false;
        txState.aborted = false;
        if (LL_CAN_IsActiveFlag_BS(DRONECAN_INSTANCE) &&
            LL_CAN_IsEnabledResetMode(DRONECAN_INSTANCE)) {
            LL_CAN_DisableResetMode(DRONECAN_INSTANCE);
        }
    }
}

void canardSTM32GetUniqueID(uint8_t id[16])
{
    uint32_t uidWords[3];
    memset(id, 0, 16);
    uidWords[0] = U_ID_0;
    uidWords[1] = U_ID_1;
    uidWords[2] = U_ID_2;
    memcpy(id, uidWords, sizeof(uidWords));
}

void DRONECAN_IRQHandler(void)
{
    const uint32_t flags = LL_CAN_ReadFlags(DRONECAN_INSTANCE);

    // BEI latches even while masked and freezes CAN_ECC until acknowledged.
    if ((flags & LL_CAN_FLAG_BEI) != 0U) {
        lastErrorCapture = LL_CAN_ReadErrorCode(DRONECAN_INSTANCE);
    }

    // Never clear RI here: only LL_CAN_Receive() may acknowledge RI after draining a frame.
    LL_CAN_ClearFlags(DRONECAN_INSTANCE, flags & ~LL_CAN_FLAG_RI);

    if ((flags & LL_CAN_FLAG_DOI) != 0U) {
        rxDropCount++;
    }

    if ((flags & LL_CAN_FLAG_EWI) != 0U && LL_CAN_IsActiveFlag_BS(DRONECAN_INSTANCE)) {
        // Hardware entered reset mode (RM=1) on bus-off; leave RM=1 until
        // dronecanUpdate() invokes canardSTM32RecoverFromBusOff().
        txState.pending = false;
        txState.aborted = false;
    } else if ((flags & LL_CAN_FLAG_TI) != 0U) {
        const bool shouldRefill = !txState.aborted;
        txState.pending = false;
        txState.aborted = false;
        if (shouldRefill) {
            canardUM324xFTxCompleteCallback();
        }
    }

    if ((flags & LL_CAN_FLAG_RI) != 0U) {
        const uint32_t count = LL_CAN_GetRxMessageCount(DRONECAN_INSTANCE);
        for (uint32_t i = 0U; i < count; i++) {
            LL_CAN_MsgTypeDef msg;
            if (LL_CAN_Receive(DRONECAN_INSTANCE, &msg) != SUCCESS) {
                break;
            }

            CanardCANFrame frame = {0};
            if (msg.IDE == LL_CAN_ID_EXT) {
                frame.id = (msg.ExtId & CANARD_CAN_EXT_ID_MASK) | CANARD_CAN_FRAME_EFF;
            } else {
                frame.id = msg.StdId & CANARD_CAN_STD_ID_MASK;
            }
            if (msg.RTR == LL_CAN_RTR_REMOTE) {
                frame.id |= CANARD_CAN_FRAME_RTR;
            }
            frame.data_len = (msg.DLC > CANARD_CAN_FRAME_MAX_DATA_LEN)
                             ? CANARD_CAN_FRAME_MAX_DATA_LEN
                             : (uint8_t)msg.DLC;
            memcpy(frame.data, msg.Data, frame.data_len);
            frame.iface_id = 0U;

            if (rxBufferPushFrame(&rxBuffer, &frame) != 0) {
                rxDropCount++;
            }
        }
    }
}

#endif /* defined(UM324xF) && defined(USE_DRONECAN) */
