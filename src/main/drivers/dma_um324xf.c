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
 * UM324xF DMA: two DesignWare AHB DMA controllers (DMA1 / DMA2 on AHB0) with
 * channels 0..7 and one interrupt vector per channel. There is no DMAMUX; the
 * peripheral handshake index is encoded in the DMA tag's channel field and
 * programmed into the channel configuration register by the consumer driver.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#include "common/utils.h"

#include "drivers/dma.h"
#include "drivers/nvic.h"
#include "drivers/rcc.h"

static dmaChannelDescriptor_t dmaDescriptors[] = {
    [0]  = DEFINE_DMA_CHANNEL(1, 0),
    [1]  = DEFINE_DMA_CHANNEL(1, 1),
    [2]  = DEFINE_DMA_CHANNEL(1, 2),
    [3]  = DEFINE_DMA_CHANNEL(1, 3),
    [4]  = DEFINE_DMA_CHANNEL(1, 4),
    [5]  = DEFINE_DMA_CHANNEL(1, 5),
    [6]  = DEFINE_DMA_CHANNEL(1, 6),
    [7]  = DEFINE_DMA_CHANNEL(1, 7),
    [8]  = DEFINE_DMA_CHANNEL(2, 0),
    [9]  = DEFINE_DMA_CHANNEL(2, 1),
    [10] = DEFINE_DMA_CHANNEL(2, 2),
    [11] = DEFINE_DMA_CHANNEL(2, 3),
    [12] = DEFINE_DMA_CHANNEL(2, 4),
    [13] = DEFINE_DMA_CHANNEL(2, 5),
    [14] = DEFINE_DMA_CHANNEL(2, 6),
    [15] = DEFINE_DMA_CHANNEL(2, 7),
};

DEFINE_DMA_IRQ_HANDLER(1, 0, 0)
DEFINE_DMA_IRQ_HANDLER(1, 1, 1)
DEFINE_DMA_IRQ_HANDLER(1, 2, 2)
DEFINE_DMA_IRQ_HANDLER(1, 3, 3)
DEFINE_DMA_IRQ_HANDLER(1, 4, 4)
DEFINE_DMA_IRQ_HANDLER(1, 5, 5)
DEFINE_DMA_IRQ_HANDLER(1, 6, 6)
DEFINE_DMA_IRQ_HANDLER(1, 7, 7)
DEFINE_DMA_IRQ_HANDLER(2, 0, 8)
DEFINE_DMA_IRQ_HANDLER(2, 1, 9)
DEFINE_DMA_IRQ_HANDLER(2, 2, 10)
DEFINE_DMA_IRQ_HANDLER(2, 3, 11)
DEFINE_DMA_IRQ_HANDLER(2, 4, 12)
DEFINE_DMA_IRQ_HANDLER(2, 5, 13)
DEFINE_DMA_IRQ_HANDLER(2, 6, 14)
DEFINE_DMA_IRQ_HANDLER(2, 7, 15)

DMA_t dmaGetByTag(dmaTag_t tag)
{
    for (unsigned i = 0; i < ARRAYLEN(dmaDescriptors); i++) {
        if (DMATAG_GET_DMA(dmaDescriptors[i].tag) == DMATAG_GET_DMA(tag) &&
            DMATAG_GET_STREAM(dmaDescriptors[i].tag) == DMATAG_GET_STREAM(tag)) {
            return (DMA_t)&dmaDescriptors[i];
        }
    }
    return (DMA_t)NULL;
}

DMA_t dmaGetByChannel(const DMA_TypeDef *dma, uint32_t channel)
{
    for (unsigned i = 0; i < ARRAYLEN(dmaDescriptors); i++) {
        if (dmaDescriptors[i].dma == dma && dmaDescriptors[i].channel == channel) {
            return &dmaDescriptors[i];
        }
    }
    return NULL;
}

// DesignWare DMA shares fixed hardware handshake lines across all 8 channels of a
// controller; reject simultaneous claims of the same handshake on one controller.
bool dmaClaimHandshake(DMA_t dma, uint8_t handshake)
{
    if (dma == NULL || handshake >= 16U) {
        return false;
    }

    for (unsigned i = 0; i < ARRAYLEN(dmaDescriptors); i++) {
        if (&dmaDescriptors[i] != dma &&
            dmaDescriptors[i].dma == dma->dma &&
            dmaDescriptors[i].owner != OWNER_FREE &&
            dmaDescriptors[i].handshake == (int8_t)handshake) {
            return false;
        }
    }

    dma->handshake = (int8_t)handshake;
    return true;
}

uint32_t dmaGetChannelByTag(dmaTag_t tag)
{
    return DMATAG_GET_CHANNEL(tag);
}

void dmaEnableClock(DMA_t dma)
{
    RCC_ClockCmd(dma->dma == DMA1 ? RCC_AHB0(DMA1) : RCC_AHB0(DMA2), ENABLE);
    // DesignWare DMA requires the controller-level enable before any channel enable
    LL_DMA_Enable(dma->dma);
}

resourceOwner_e dmaGetOwner(DMA_t dma)
{
    return dma->owner;
}

void dmaInit(DMA_t dma, resourceOwner_e owner, uint8_t resourceIndex)
{
    dmaEnableClock(dma);
    dma->owner = owner;
    dma->resourceIndex = resourceIndex;
}

void dmaSetHandler(DMA_t dma, dmaCallbackHandlerFuncPtr callback, uint32_t priority, uint32_t userParam)
{
    dmaEnableClock(dma);
    dma->irqHandlerCallback = callback;
    dma->userParam = userParam;

    NVIC_SetPriority(dma->irqNumber, priority);
    NVIC_EnableIRQ(dma->irqNumber);
}

void dmaCleanInterrupts(DMA_t dma)
{
    LL_DMA_ClearFlag_ALL(dma->dma, dma->channel);
}
