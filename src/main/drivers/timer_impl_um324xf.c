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
 * UM324xF timer backend with DesignWare DMA support (DShot, DShot DMAR burst,
 * circular keep-alive during Flash writes, and double-buffered circular refill
 * for WS2811 LED strip).
 */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

#include "build/atomic.h"
#include "build/debug.h"
#include "common/utils.h"

#include "drivers/dma.h"
#include "drivers/io.h"
#include "drivers/nvic.h"
#include "drivers/rcc.h"
#include "drivers/time.h"
#include "drivers/timer.h"
#include "drivers/timer_impl.h"

static volatile uint32_t *timerCCMR(TIM_TypeDef *tim, uint8_t channelIndex)
{
    return channelIndex < 2 ? &tim->CCMR1 : &tim->CCMR2;
}

static uint32_t timerCCMRShift(uint8_t channelIndex)
{
    return (channelIndex & 1) ? 8 : 0;
}

void impl_timerInitContext(timHardwareContext_t *timCtx)
{
    UNUSED(timCtx);
}

void impl_timerNVICConfigure(TCH_t *tch, int irqPriority)
{
    if (tch->timCtx->timDef->irq) {
        NVIC_SetPriority(tch->timCtx->timDef->irq, irqPriority);
        NVIC_EnableIRQ(tch->timCtx->timDef->irq);
    }

    if (tch->timCtx->timDef->secondIrq) {
        NVIC_SetPriority(tch->timCtx->timDef->secondIrq, irqPriority);
        NVIC_EnableIRQ(tch->timCtx->timDef->secondIrq);
    }
}

void impl_timerConfigBase(TCH_t *tch, uint16_t period, uint32_t hz)
{
    TIM_TypeDef *tim = tch->timCtx->timDef->tim;

    CLEAR_BIT(tim->CR1, TIM_CR1_CMS | TIM_CR1_DIR | TIM_CR1_CKD);
    tim->ARR = (period - 1) & 0xffff;
    tim->PSC = lrintf((float)timerGetBaseClock(tch) / hz + 0.01f) - 1;
    if (IS_TIM_REPETITION_COUNTER_INSTANCE(tim)) {
        tim->RCR = 0;
    }
    SET_BIT(tim->CR1, TIM_CR1_URS);
    tim->EGR = TIM_EGR_UG;
    CLEAR_BIT(tim->CR1, TIM_CR1_URS);
}

void impl_enableTimer(TCH_t *tch)
{
    SET_BIT(tch->timHw->tim->CR1, TIM_CR1_CEN);
}

void impl_timerPWMStart(TCH_t *tch)
{
    if (IS_TIM_BREAK_INSTANCE(tch->timHw->tim)) {
        SET_BIT(tch->timHw->tim->BDTR, TIM_BDTR_MOE);
    }
}

void impl_timerEnableIT(TCH_t *tch, uint32_t interrupt)
{
    SET_BIT(tch->timHw->tim->DIER, interrupt);
}

void impl_timerDisableIT(TCH_t *tch, uint32_t interrupt)
{
    CLEAR_BIT(tch->timHw->tim->DIER, interrupt);
}

void impl_timerClearFlag(TCH_t *tch, uint32_t flag)
{
    tch->timHw->tim->SR = ~flag;
}

static unsigned getFilter(unsigned ticks)
{
    static const unsigned ftab[16] = {
        1 * 1,
        1 * 2, 1 * 4, 1 * 8,
        2 * 6, 2 * 8,
        4 * 6, 4 * 8,
        8 * 6, 8 * 8,
        16 * 5, 16 * 6, 16 * 8,
        32 * 5, 32 * 6, 32 * 8
    };

    for (unsigned i = 1; i < ARRAYLEN(ftab); i++) {
        if (ftab[i] > ticks) {
            return i - 1;
        }
    }

    return 0x0f;
}

void impl_timerChConfigIC(TCH_t *tch, bool polarityRising, unsigned inputFilterTicks)
{
    TIM_TypeDef *tim = tch->timHw->tim;
    const uint8_t ch = tch->timHw->channelIndex;
    const uint32_t ccerShift = ch * 4;

    CLEAR_BIT(tim->CCER, TIM_CCER_CC1E << ccerShift);

    volatile uint32_t *ccmr = timerCCMR(tim, ch);
    const uint32_t shift = timerCCMRShift(ch);
    MODIFY_REG(*ccmr, (TIM_CCMR1_CC1S | TIM_CCMR1_IC1PSC | TIM_CCMR1_IC1F) << shift,
               ((0x1U << TIM_CCMR1_CC1S_Pos) | (getFilter(inputFilterTicks) << TIM_CCMR1_IC1F_Pos)) << shift);

    MODIFY_REG(tim->CCER, (TIM_CCER_CC1P | TIM_CCER_CC1NP) << ccerShift,
               (polarityRising ? 0 : TIM_CCER_CC1P) << ccerShift);
    SET_BIT(tim->CCER, TIM_CCER_CC1E << ccerShift);
}

void impl_timerCaptureCompareHandler(TIM_TypeDef *tim, timHardwareContext_t *timerCtx)
{
    unsigned tim_status = tim->SR & tim->DIER;

    while (tim_status) {
        unsigned bit = __builtin_clz(tim_status);
        unsigned mask = ~(0x80000000U >> bit);
        tim->SR = mask;
        tim_status &= mask;

        if (timerCtx) {
            switch (bit) {
            case __builtin_clz(TIM_SR_UIF): {
                const uint16_t capture = tim->ARR;
                for (int i = 0; i < CC_CHANNELS_PER_TIMER; i++) {
                    if (timerCtx->ch[i].cb && timerCtx->ch[i].cb->callbackOvr) {
                        timerCtx->ch[i].cb->callbackOvr(&timerCtx->ch[i], capture);
                    }
                }
                break;
            }
            case __builtin_clz(TIM_SR_CC1IF):
                timerCtx->ch[0].cb->callbackEdge(&timerCtx->ch[0], tim->CCR1);
                break;
            case __builtin_clz(TIM_SR_CC2IF):
                timerCtx->ch[1].cb->callbackEdge(&timerCtx->ch[1], tim->CCR2);
                break;
            case __builtin_clz(TIM_SR_CC3IF):
                timerCtx->ch[2].cb->callbackEdge(&timerCtx->ch[2], tim->CCR3);
                break;
            case __builtin_clz(TIM_SR_CC4IF):
                timerCtx->ch[3].cb->callbackEdge(&timerCtx->ch[3], tim->CCR4);
                break;
            }
        } else {
            volatile uint32_t tmp;
            switch (bit) {
            case __builtin_clz(TIM_SR_UIF):
                tmp = tim->ARR;
                break;
            case __builtin_clz(TIM_SR_CC1IF):
                tmp = tim->CCR1;
                break;
            case __builtin_clz(TIM_SR_CC2IF):
                tmp = tim->CCR2;
                break;
            case __builtin_clz(TIM_SR_CC3IF):
                tmp = tim->CCR3;
                break;
            case __builtin_clz(TIM_SR_CC4IF):
                tmp = tim->CCR4;
                break;
            }
            (void)tmp;
        }
    }
}

void impl_timerPWMConfigChannel(TCH_t *tch, uint16_t value)
{
    TIM_TypeDef *tim = tch->timHw->tim;
    const uint8_t ch = tch->timHw->channelIndex;
    const uint32_t ccerShift = ch * 4;
    const bool inverted = tch->timHw->output & TIMER_OUTPUT_INVERTED;
    const bool nChannel = tch->timHw->output & TIMER_OUTPUT_N_CHANNEL;

    CLEAR_BIT(tim->CCER, (TIM_CCER_CC1E | TIM_CCER_CC1NE) << ccerShift);

    volatile uint32_t *ccmr = timerCCMR(tim, ch);
    const uint32_t shift = timerCCMRShift(ch);
    MODIFY_REG(*ccmr, (TIM_CCMR1_CC1S | TIM_CCMR1_OC1M | TIM_CCMR1_OC1PE | TIM_CCMR1_OC1FE) << shift,
               ((0x6U << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE) << shift);

    *impl_timerCCR(tch) = value;

    if (IS_TIM_BREAK_INSTANCE(tim)) {
        const uint32_t ois = TIM_CR2_OIS1 << (ch * 2);
        const uint32_t oisn = TIM_CR2_OIS1N << (ch * 2);
        MODIFY_REG(tim->CR2, ois | oisn, nChannel ? 0 : ois);
    }

    if (nChannel) {
        MODIFY_REG(tim->CCER, (TIM_CCER_CC1NP | TIM_CCER_CC1NE | TIM_CCER_CC1P | TIM_CCER_CC1E) << ccerShift,
                   ((inverted ? TIM_CCER_CC1NP : 0) | TIM_CCER_CC1NE) << ccerShift);
    } else {
        MODIFY_REG(tim->CCER, (TIM_CCER_CC1NP | TIM_CCER_CC1NE | TIM_CCER_CC1P | TIM_CCER_CC1E) << ccerShift,
                   ((inverted ? TIM_CCER_CC1P : 0) | TIM_CCER_CC1E) << ccerShift);
    }
}

volatile timCCR_t *impl_timerCCR(TCH_t *tch)
{
    switch (tch->timHw->channelIndex) {
    case 0:
        return &tch->timHw->tim->CCR1;
    case 1:
        return &tch->timHw->tim->CCR2;
    case 2:
        return &tch->timHw->tim->CCR3;
    case 3:
        return &tch->timHw->tim->CCR4;
    }
    return NULL;
}

void impl_timerChCaptureCompareEnable(TCH_t *tch, bool enable)
{
    const uint32_t ccxe = TIM_CCER_CC1E << (tch->timHw->channelIndex * 4);
    if (enable) {
        SET_BIT(tch->timHw->tim->CCER, ccxe);
    } else {
        CLEAR_BIT(tch->timHw->tim->CCER, ccxe);
    }
}

/*
 * UM324xF DesignWare DMA quirks for timer channels:
 * 1. A compare request raised while the DMA channel is disabled stays latched
 *    at the DMA handshake input even after CCxDE is cleared; before arming a
 *    new frame, drain any latched handshake via a 1-word dummy RAM-to-RAM
 *    transfer (timerDmaConsumeRequest).
 * 2. DesignWare DMA has no half-transfer (HT) interrupt:
 *    - Circular consumers without a refill callback (e.g. DShot keep-alive
 *      during Flash erase/write while CPU interrupts are masked) use hardware
 *      RELOAD_SRC | RELOAD_DST circular mode with interrupts disabled.
 *    - Circular consumers with a refill callback (e.g. WS2811 LED strip) run
 *      ping-pong half-buffer blocks in normal mode, re-arming the alternate
 *      half at the start of the TFR ISR before invoking dmaRefillCallback().
 */

#define TIMER_DMA_CONSUME_READS     32
#define UM324XF_TOTAL_DMA_CHANNELS  16

typedef struct timerDmaRefillState_s {
    uint16_t halfCount;
    uint8_t activeHalf;
    uint8_t elementSize;
} timerDmaRefillState_t;

static uint32_t timerDmaDummy[2];
static timerDmaRefillState_t timerDmaRefillState[UM324XF_TOTAL_DMA_CHANNELS];

static unsigned timerDmaSlotIndex(const DMA_t dma)
{
    return (dma->dma == DMA2 ? 8U : 0U) + dma->channel;
}

static DMA_Channel_TypeDef *timerDmaRegs(const DMA_t dma)
{
    return &dma->dma->CH[dma->channel];
}

static uint32_t timerDmaSource(const TCH_t *tch)
{
    return TIM_DIER_CC1DE << tch->timHw->channelIndex;
}

#ifdef USE_DSHOT_DMAR
static uint32_t timerDmaUpHandshake(const TIM_TypeDef *tim)
{
    if (tim == TIM1)  return 5;
    if (tim == TIM2)  return 1;
    if (tim == TIM3)  return 2;
    if (tim == TIM4)  return 6;
    if (tim == TIM5)  return 6;
    if (tim == TIM8)  return 1;
    if (tim == TIM9)  return 8;
    if (tim == TIM10) return 9;
    if (tim == TIM11) return 10;
    if (tim == TIM12) return 11;
    if (tim == TIM13) return 12;
    if (tim == TIM14) return 13;
    return 0;
}
#endif

static void timerDmaConsumeRequestCh(DMA_TypeDef *dma, uint32_t channel)
{
    DMA_Channel_TypeDef *regs = &dma->CH[channel];

    regs->SAR = (uint32_t)&timerDmaDummy[0];
    regs->DAR = (uint32_t)&timerDmaDummy[1];
    regs->CTLH = 1U << DMA_CTLH_BLOCK_TS_Pos;
    LL_DMA_EnableChannel(dma, channel);
    for (int i = 0; i < TIMER_DMA_CONSUME_READS && LL_DMA_IsEnabledChannel(dma, channel); i++) {
    }
    LL_DMA_DisableChannel(dma, channel);
    LL_DMA_ClearFlag_ALL(dma, channel);
}

static void timerDmaConsumeRequest(const DMA_t dma)
{
    timerDmaConsumeRequestCh(dma->dma, dma->channel);
}

static void timerDmaArm(TCH_t *tch, const void *buffer, uint32_t count, bool circular)
{
    DMA_Channel_TypeDef *regs = timerDmaRegs(tch->dma);

    timerDmaConsumeRequest(tch->dma);

    regs->SAR = (uint32_t)buffer;
    regs->DAR = (uint32_t)impl_timerCCR(tch);
    regs->CTLH = count << DMA_CTLH_BLOCK_TS_Pos;
    if (circular) {
        LL_DMA_SetMode(tch->dma->dma, tch->dma->channel, LL_DMA_MODE_CIRCULAR);
    }
    LL_DMA_ClearFlag_ALL(tch->dma->dma, tch->dma->channel);
    LL_DMA_EnableChannel(tch->dma->dma, tch->dma->channel);
}

static FAST_CODE void impl_timerDMA_IRQHandler(DMA_t descriptor)
{
    if (LL_DMA_IsActiveFlag_TFR(descriptor->dma, descriptor->channel)) {
        TCH_t *tch = (TCH_t *)descriptor->userParam;

        if (tch->dmaState == TCH_DMA_CIRCULAR && tch->dmaRefillCallback) {
            timerDmaRefillState_t *refill = &timerDmaRefillState[timerDmaSlotIndex(descriptor)];
            const uint8_t finishedHalf = refill->activeHalf;
            const uint8_t nextHalf = finishedHalf ^ 1U;
            refill->activeHalf = nextHalf;

            // CH_EN already cleared itself at end of block; arm the alternate half
            // immediately so the next compare request is served without a gap
            DMA_Channel_TypeDef *regs = timerDmaRegs(descriptor);
            regs->SAR = (uint32_t)tch->dmaBuffer + (nextHalf ? (uint32_t)refill->halfCount * refill->elementSize : 0U);
            regs->DAR = (uint32_t)impl_timerCCR(tch);
            regs->CTLH = (uint32_t)refill->halfCount << DMA_CTLH_BLOCK_TS_Pos;
            LL_DMA_ClearFlag_TFR(descriptor->dma, descriptor->channel);
            LL_DMA_EnableChannel(descriptor->dma, descriptor->channel);

            tch->dmaRefillCallback(tch, finishedHalf == 1U);
            return;
        }

        CLEAR_BIT(tch->timHw->tim->DIER, timerDmaSource(tch));
        LL_DMA_ClearFlag_TFR(descriptor->dma, descriptor->channel);

        if (tch->dmaState != TCH_DMA_CIRCULAR) {
            tch->dmaState = TCH_DMA_IDLE;
        }
    }
}

void impl_timerPWMSetDMARefillCallback(TCH_t *tch, timerDmaRefillFn *callback)
{
    tch->dmaRefillCallback = callback;
}

#ifdef USE_DSHOT_DMAR
static FAST_CODE void impl_timerBurstDMA_IRQHandler(DMA_t descriptor)
{
    if (LL_DMA_IsActiveFlag_TFR(descriptor->dma, descriptor->channel)) {
        TCH_t *tch = (TCH_t *)descriptor->userParam;

        CLEAR_BIT(tch->timHw->tim->DIER, TIM_DIER_UDE);
        LL_DMA_ClearFlag_TFR(descriptor->dma, descriptor->channel);

        if (tch->dmaState != TCH_DMA_CIRCULAR) {
            tch->dmaState = TCH_DMA_IDLE;
        }
    }
}
#endif

bool impl_timerPWMConfigChannelDMA(TCH_t *tch, void *dmaBuffer, uint8_t dmaBufferElementSize, uint32_t dmaBufferElementCount)
{
    tch->dma = dmaGetByTag(tch->timHw->dmaTag);
    tch->dmaBuffer = dmaBuffer;
    if (tch->dma == NULL) {
        return false;
    }

    const uint8_t handshake = dmaGetChannelByTag(tch->timHw->dmaTag);
    if (tch->dma->owner != OWNER_FREE || !dmaClaimHandshake(tch->dma, handshake)) {
        tch->dma = NULL;
        return false;
    }

    uint32_t srcWidth;
    uint32_t dstWidth;
    switch (dmaBufferElementSize) {
    case 1:
        srcWidth = LL_DMA_SRC_DATAWIDTH_BYTE;
        dstWidth = LL_DMA_DST_DATAWIDTH_BYTE;
        break;
    case 2:
        srcWidth = LL_DMA_SRC_DATAWIDTH_HALFWORD;
        dstWidth = LL_DMA_DST_DATAWIDTH_HALFWORD;
        break;
    case 4:
        srcWidth = LL_DMA_SRC_DATAWIDTH_WORD;
        dstWidth = LL_DMA_DST_DATAWIDTH_WORD;
        break;
    default:
        while (1) {
        }
    }

    timerDmaRefillState[timerDmaSlotIndex(tch->dma)].elementSize = dmaBufferElementSize;

    TIM_TypeDef *tim = tch->timHw->tim;
    const uint32_t ccerShift = tch->timHw->channelIndex * 4;

    if (IS_TIM_BREAK_INSTANCE(tim)) {
        SET_BIT(tim->BDTR, TIM_BDTR_MOE);
    }
    SET_BIT(tim->CR1, TIM_CR1_ARPE);
    if (tch->timHw->output & TIMER_OUTPUT_N_CHANNEL) {
        SET_BIT(tim->CCER, TIM_CCER_CC1NE << ccerShift);
    } else {
        SET_BIT(tim->CCER, TIM_CCER_CC1E << ccerShift);
    }
    SET_BIT(tim->CR1, TIM_CR1_CEN);

    dmaInit(tch->dma, OWNER_TIMER, 0);
    dmaSetHandler(tch->dma, impl_timerDMA_IRQHandler, NVIC_PRIO_TIMER_DMA, (uint32_t)tch);

    CLEAR_BIT(tch->timHw->tim->DIER, timerDmaSource(tch));
    LL_DMA_DisableChannel(tch->dma->dma, tch->dma->channel);

    LL_DMA_InitTypeDef init;
    LL_DMA_StructInit(&init);
    init.SrcAddress = (uint32_t)dmaBuffer;
    init.DstAddress = (uint32_t)impl_timerCCR(tch);
    init.Direction = LL_DMA_DIRECTION_MEMORY_TO_PERIPH;
    init.Mode = LL_DMA_MODE_NORMAL;
    init.SrcIncMode = LL_DMA_SRC_INCREMENT;
    init.DstIncMode = LL_DMA_DST_NOCHANGE;
    init.SrcDataWidth = srcWidth;
    init.DstDataWidth = dstWidth;
    init.SrcBurstLength = LL_DMA_SRC_BURST_LENGTH_1;
    init.DstBurstLength = LL_DMA_DST_BURST_LENGTH_1;
    init.BlockSize = dmaBufferElementCount;
    init.Priority = LL_DMA_PRIORITY_7;
    init.SrcHandshake = LL_DMA_SRC_HANDSHAKE_SOFTWARE;
    init.DstHandshake = LL_DMA_DST_HANDSHAKE_HARDWARE;
    init.SrcPeriphRequest = 0;
    init.DstPeriphRequest = handshake;
    if (LL_DMA_Init(tch->dma->dma, tch->dma->channel, &init) != SUCCESS) {
        return false;
    }

    LL_DMA_ClearFlag_ALL(tch->dma->dma, tch->dma->channel);
    LL_DMA_EnableIT_TFR(tch->dma->dma, tch->dma->channel);
    LL_DMA_EnableIT(tch->dma->dma, tch->dma->channel);

    tch->dmaState = TCH_DMA_IDLE;

    return true;
}

FAST_CODE void impl_timerPWMPrepareDMA(TCH_t *tch, uint32_t dmaBufferElementCount)
{
    ATOMIC_BLOCK(NVIC_PRIO_MAX) {
        CLEAR_BIT(tch->timHw->tim->DIER, timerDmaSource(tch));
        LL_DMA_DisableChannel(tch->dma->dma, tch->dma->channel);
        LL_DMA_ClearFlag_ALL(tch->dma->dma, tch->dma->channel);

        timerDmaArm(tch, tch->dmaBuffer, dmaBufferElementCount, false);
        tch->dmaState = TCH_DMA_READY;
    }
}

FAST_CODE void impl_timerPWMStartDMA(TCH_t *tch)
{
    uint32_t dmaSources = 0;
    timHardwareContext_t *timCtx = tch->timCtx;

    for (int i = 0; i < CC_CHANNELS_PER_TIMER; i++) {
        if (timCtx->ch[i].dmaState == TCH_DMA_READY) {
            timCtx->ch[i].dmaState = TCH_DMA_ACTIVE;
            dmaSources |= TIM_DIER_CC1DE << i;
        }
    }

    if (dmaSources) {
        tch->timHw->tim->CNT = 0;
        SET_BIT(tch->timHw->tim->DIER, dmaSources);
    }
}

void impl_timerPWMStopDMA(TCH_t *tch)
{
    CLEAR_BIT(tch->timHw->tim->DIER, timerDmaSource(tch));
    LL_DMA_DisableChannel(tch->dma->dma, tch->dma->channel);
    LL_DMA_ClearFlag_ALL(tch->dma->dma, tch->dma->channel);
    tch->dmaState = TCH_DMA_IDLE;
    SET_BIT(tch->timHw->tim->CR1, TIM_CR1_CEN);
}

void impl_timerPWMSetDMACircular(TCH_t *tch, bool circular, void *dmaBuffer, uint32_t dmaBufferSize)
{
    if (!tch->dma) {
        return;
    }

    ATOMIC_BLOCK(NVIC_PRIO_MAX) {
        CLEAR_BIT(tch->timHw->tim->DIER, timerDmaSource(tch));
        LL_DMA_DisableChannel(tch->dma->dma, tch->dma->channel);
        LL_DMA_ClearFlag_ALL(tch->dma->dma, tch->dma->channel);
        LL_DMA_SetMode(tch->dma->dma, tch->dma->channel, LL_DMA_MODE_NORMAL);

        if (circular) {
            tch->dmaBuffer = dmaBuffer;
            if (tch->dmaRefillCallback) {
                timerDmaRefillState_t *refill = &timerDmaRefillState[timerDmaSlotIndex(tch->dma)];
                refill->halfCount = dmaBufferSize / 2U;
                refill->activeHalf = 0U;
                LL_DMA_EnableIT_TFR(tch->dma->dma, tch->dma->channel);
                timerDmaArm(tch, dmaBuffer, refill->halfCount, false);
            } else {
                LL_DMA_DisableIT_TFR(tch->dma->dma, tch->dma->channel);
                timerDmaArm(tch, dmaBuffer, dmaBufferSize, true);
            }
            tch->dmaState = TCH_DMA_CIRCULAR;
            SET_BIT(tch->timHw->tim->DIER, timerDmaSource(tch));
        } else {
            LL_DMA_EnableIT_TFR(tch->dma->dma, tch->dma->channel);
            DMA_Channel_TypeDef *regs = timerDmaRegs(tch->dma);
            regs->SAR = (uint32_t)dmaBuffer;
            regs->CTLH = dmaBufferSize << DMA_CTLH_BLOCK_TS_Pos;
            tch->dmaState = TCH_DMA_IDLE;
        }
    }
}

#ifdef USE_DSHOT_DMAR

bool impl_timerPWMConfigDMABurst(burstDmaTimer_t *burstDmaTimer, TCH_t *tch, void *dmaBuffer, uint8_t dmaBufferElementSize, uint32_t dmaBufferElementCount)
{
    tch->dma = dmaGetByTag(tch->timHw->dmaTag);
    tch->dmaBuffer = dmaBuffer;
    if (tch->dma == NULL) {
        return false;
    }

    if (!tch->timCtx->dmaBurstRef) {
        const uint8_t handshake = timerDmaUpHandshake(tch->timHw->tim);
        if (tch->dma->owner != OWNER_FREE || !dmaClaimHandshake(tch->dma, handshake)) {
            tch->dma = NULL;
            return false;
        }

        uint32_t srcWidth;
        uint32_t dstWidth;
        switch (dmaBufferElementSize) {
        case 1:
            srcWidth = LL_DMA_SRC_DATAWIDTH_BYTE;
            dstWidth = LL_DMA_DST_DATAWIDTH_BYTE;
            break;
        case 2:
            srcWidth = LL_DMA_SRC_DATAWIDTH_HALFWORD;
            dstWidth = LL_DMA_DST_DATAWIDTH_HALFWORD;
            break;
        case 4:
            srcWidth = LL_DMA_SRC_DATAWIDTH_WORD;
            dstWidth = LL_DMA_DST_DATAWIDTH_WORD;
            break;
        default:
            while (1) {
            }
        }

        TIM_TypeDef *tim = tch->timHw->tim;
        const uint32_t ccerShift = tch->timHw->channelIndex * 4;

        if (IS_TIM_BREAK_INSTANCE(tim)) {
            SET_BIT(tim->BDTR, TIM_BDTR_MOE);
        }
        SET_BIT(tim->CR1, TIM_CR1_ARPE);
        if (tch->timHw->output & TIMER_OUTPUT_N_CHANNEL) {
            SET_BIT(tim->CCER, TIM_CCER_CC1NE << ccerShift);
        } else {
            SET_BIT(tim->CCER, TIM_CCER_CC1E << ccerShift);
        }
        SET_BIT(tim->CR1, TIM_CR1_CEN);

        dmaInit(tch->dma, OWNER_TIMER, 0);
        dmaSetHandler(tch->dma, impl_timerBurstDMA_IRQHandler, NVIC_PRIO_TIMER_DMA, (uint32_t)tch);

        CLEAR_BIT(tim->DIER, TIM_DIER_UDE);
        LL_DMA_DisableChannel(tch->dma->dma, tch->dma->channel);

        LL_DMA_InitTypeDef init;
        LL_DMA_StructInit(&init);
        init.SrcAddress = (uint32_t)dmaBuffer;
        init.DstAddress = LL_TIM_DMA_GetRegAddr(tim, LL_TIM_DMA_REG_DMAR);
        init.Direction = LL_DMA_DIRECTION_MEMORY_TO_PERIPH;
        init.Mode = LL_DMA_MODE_NORMAL;
        init.SrcIncMode = LL_DMA_SRC_INCREMENT;
        init.DstIncMode = LL_DMA_DST_NOCHANGE;
        init.SrcDataWidth = srcWidth;
        init.DstDataWidth = dstWidth;
        // Set burst length equal to the 4-register CCR1..CCR4 burst window
        init.SrcBurstLength = LL_DMA_SRC_BURST_LENGTH_4;
        init.DstBurstLength = LL_DMA_DST_BURST_LENGTH_4;
        init.BlockSize = dmaBufferElementCount;
        init.Priority = LL_DMA_PRIORITY_7;
        init.SrcHandshake = LL_DMA_SRC_HANDSHAKE_SOFTWARE;
        init.DstHandshake = LL_DMA_DST_HANDSHAKE_HARDWARE;
        init.SrcPeriphRequest = 0;
        init.DstPeriphRequest = handshake;
        init.FlowControlMode = LL_DMA_FLOW_CONTROL_NO_PREFETCH;
        if (LL_DMA_Init(tch->dma->dma, tch->dma->channel, &init) != SUCCESS) {
            return false;
        }

        LL_DMA_ClearFlag_ALL(tch->dma->dma, tch->dma->channel);
        LL_DMA_EnableIT_TFR(tch->dma->dma, tch->dma->channel);
        LL_DMA_EnableIT(tch->dma->dma, tch->dma->channel);

        tch->timCtx->dmaBurstRef = tch->dma;
        tch->timCtx->DMASource = TIM_DIER_UDE;
        burstDmaTimer->dma = tch->dma->dma;
        burstDmaTimer->channel = tch->dma->channel;
        burstDmaTimer->burstRequestSource = tch->timCtx->DMASource;

        tch->dmaState = TCH_DMA_READY;
    }

    return true;
}

static void timerBurstDmaArm(burstDmaTimer_t *burstDmaTimer, const void *buffer, uint32_t count, bool circular)
{
    DMA_Channel_TypeDef *regs = &burstDmaTimer->dma->CH[burstDmaTimer->channel];

    timerDmaConsumeRequestCh(burstDmaTimer->dma, burstDmaTimer->channel);

    regs->SAR = (uint32_t)buffer;
    regs->DAR = LL_TIM_DMA_GetRegAddr(burstDmaTimer->timer, LL_TIM_DMA_REG_DMAR);
    regs->CTLH = count << DMA_CTLH_BLOCK_TS_Pos;
    if (circular) {
        LL_DMA_SetMode(burstDmaTimer->dma, burstDmaTimer->channel, LL_DMA_MODE_CIRCULAR);
    }
    LL_DMA_ClearFlag_ALL(burstDmaTimer->dma, burstDmaTimer->channel);
    LL_DMA_EnableChannel(burstDmaTimer->dma, burstDmaTimer->channel);
}

void impl_pwmBurstDMAStart(burstDmaTimer_t *burstDmaTimer, uint32_t BurstLength)
{
    CLEAR_BIT(burstDmaTimer->timer->DIER, burstDmaTimer->burstRequestSource);
    LL_DMA_DisableChannel(burstDmaTimer->dma, burstDmaTimer->channel);
    LL_DMA_ClearFlag_ALL(burstDmaTimer->dma, burstDmaTimer->channel);

    timerBurstDmaArm(burstDmaTimer, burstDmaTimer->dmaBurstBuffer, BurstLength, false);

    LL_TIM_ConfigDMABurst(burstDmaTimer->timer, LL_TIM_DMABURST_BASEADDR_CCR1, LL_TIM_DMABURST_LENGTH_4TRANSFERS);
    SET_BIT(burstDmaTimer->timer->DIER, burstDmaTimer->burstRequestSource);
}

void impl_pwmBurstDMASetCircular(burstDmaTimer_t *burstDmaTimer, TCH_t *tch, bool circular, void *dmaBuffer, uint32_t dmaBufferSize)
{
    ATOMIC_BLOCK(NVIC_PRIO_MAX) {
        CLEAR_BIT(burstDmaTimer->timer->DIER, burstDmaTimer->burstRequestSource);
        LL_DMA_DisableChannel(burstDmaTimer->dma, burstDmaTimer->channel);
        LL_DMA_ClearFlag_ALL(burstDmaTimer->dma, burstDmaTimer->channel);
        LL_DMA_SetMode(burstDmaTimer->dma, burstDmaTimer->channel, LL_DMA_MODE_NORMAL);

        if (circular) {
            LL_DMA_DisableIT_TFR(burstDmaTimer->dma, burstDmaTimer->channel);
            timerBurstDmaArm(burstDmaTimer, dmaBuffer, dmaBufferSize, true);
            LL_TIM_ConfigDMABurst(burstDmaTimer->timer, LL_TIM_DMABURST_BASEADDR_CCR1, LL_TIM_DMABURST_LENGTH_4TRANSFERS);
            tch->dmaState = TCH_DMA_CIRCULAR;
            SET_BIT(burstDmaTimer->timer->DIER, burstDmaTimer->burstRequestSource);
        } else {
            LL_DMA_EnableIT_TFR(burstDmaTimer->dma, burstDmaTimer->channel);
            DMA_Channel_TypeDef *regs = &burstDmaTimer->dma->CH[burstDmaTimer->channel];
            regs->SAR = (uint32_t)dmaBuffer;
            regs->CTLH = dmaBufferSize << DMA_CTLH_BLOCK_TS_Pos;
            tch->dmaState = TCH_DMA_IDLE;
        }
    }
}

#endif /* USE_DSHOT_DMAR */
