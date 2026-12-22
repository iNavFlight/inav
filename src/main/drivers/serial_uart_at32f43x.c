/*
 * This file is part of Cleanflight.
 *
 * Cleanflight is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Cleanflight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Cleanflight.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

#include "common/utils.h"

#include "drivers/time.h"
#include "drivers/io.h"
#include "rcc.h"
#include "drivers/nvic.h"

#include "serial.h"
#include "serial_uart.h"
#include "serial_uart_impl.h"

#define UART_RX_BUFFER_SIZE UART1_RX_BUFFER_SIZE
#define UART_TX_BUFFER_SIZE UART1_RX_BUFFER_SIZE

typedef struct uartDevice_s {
    usart_type* dev;
    uartPort_t port;
    ioTag_t rx;
    uint8_t rx_af;
    ioTag_t tx;
    uint8_t tx_af;
    volatile uint8_t rxBuffer[UART_RX_BUFFER_SIZE];
    volatile uint8_t txBuffer[UART_TX_BUFFER_SIZE];
    uint32_t rcc_ahb1;
    rccPeriphTag_t rcc_apb2;
    rccPeriphTag_t rcc_apb1;
    uint8_t irq;
    uint32_t irqPriority;
    bool pinSwap;
} uartDevice_t;

#ifdef USE_UART1
static uartDevice_t uart1 = {
    .dev = USART1,
    .rx = IO_TAG(UART1_RX_PIN),
    .tx = IO_TAG(UART1_TX_PIN),
#if defined(UART1_RX_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART1_RX_AF),
#elif defined(UART1_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART1_AF),
#else
    .rx_af = GPIO_MUX_7,
#endif
#if defined(UART1_TX_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART1_TX_AF),
#elif defined(UART1_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART1_AF),
#else
    .tx_af = GPIO_MUX_7,
#endif
#ifdef UART1_AHB1_PERIPHERALS
    .rcc_ahb1 = UART1_AHB1_PERIPHERALS,
#endif
    .rcc_apb2 = RCC_APB2(USART1),
    .irq = USART1_IRQn,
    .irqPriority = NVIC_PRIO_SERIALUART,
#ifdef USE_UART1_PIN_SWAP
    .pinSwap = true,
#else
    .pinSwap = false,
#endif
};
#endif

#ifdef USE_UART2
static uartDevice_t uart2 =
{
    .dev = USART2,
    .rx = IO_TAG(UART2_RX_PIN),
    .tx = IO_TAG(UART2_TX_PIN),
#if defined(UART2_RX_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART2_RX_AF),
#elif defined(UART2_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART2_AF),
#else
    .rx_af = GPIO_MUX_7,
#endif
#if defined(UART2_TX_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART2_TX_AF),
#elif defined(UART2_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART2_AF),
#else
    .tx_af = GPIO_MUX_7,
#endif
#ifdef UART2_AHB1_PERIPHERALS
    .rcc_ahb1 = UART2_AHB1_PERIPHERALS,
#endif
    .rcc_apb1 = RCC_APB1(USART2),
    .irq = USART2_IRQn,
    .irqPriority = NVIC_PRIO_SERIALUART,
#ifdef USE_UART2_PIN_SWAP
    .pinSwap = true,
#else
    .pinSwap = false,
#endif
};
#endif

#ifdef USE_UART3
static uartDevice_t uart3 =
{
    .dev = USART3,
    .rx = IO_TAG(UART3_RX_PIN),
    .tx = IO_TAG(UART3_TX_PIN),
#if defined(UART3_RX_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART3_RX_AF),
#elif defined(UART3_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART3_AF),
#else
    .rx_af = GPIO_MUX_7,
#endif
#if defined(UART3_TX_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART3_TX_AF),
#elif defined(UART3_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART3_AF),
#else
    .tx_af = GPIO_MUX_7,
#endif
#ifdef UART3_AHB1_PERIPHERALS
    .rcc_ahb1 = UART3_AHB1_PERIPHERALS,
#endif
    .rcc_apb1 = RCC_APB1(USART3),
    .irq = USART3_IRQn,
    .irqPriority = NVIC_PRIO_SERIALUART,
#ifdef USE_UART3_PIN_SWAP
    .pinSwap = true,
#else
    .pinSwap = false,
#endif
};
#endif

#ifdef USE_UART4
static uartDevice_t uart4 =
{
    .dev = UART4,
    .rx = IO_TAG(UART4_RX_PIN),
    .tx = IO_TAG(UART4_TX_PIN),
#if defined(UART4_RX_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART4_RX_AF),
#elif defined(UART4_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART4_AF),
#else
    .rx_af = GPIO_MUX_8,
#endif
#if defined(UART4_TX_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART4_TX_AF),
#elif defined(UART4_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART4_AF),
#else
    .tx_af = GPIO_MUX_8,
#endif
#ifdef UART4_AHB1_PERIPHERALS
    .rcc_ahb1 = UART4_AHB1_PERIPHERALS,
#endif
    .rcc_apb1 = RCC_APB1(UART4),
    .irq = UART4_IRQn,
    .irqPriority = NVIC_PRIO_SERIALUART,
#ifdef USE_UART4_PIN_SWAP
    .pinSwap = true,
#else
    .pinSwap = false,
#endif
};
#endif

#ifdef USE_UART5
static uartDevice_t uart5 =
{
    .dev = UART5,
    .rx = IO_TAG(UART5_RX_PIN),
    .tx = IO_TAG(UART5_TX_PIN),
#if defined(UART5_RX_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART5_RX_AF),
#elif defined(UART5_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART5_AF),
#else
    .rx_af = GPIO_MUX_8,
#endif
#if defined(UART5_TX_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART5_TX_AF),
#elif defined(UART5_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART5_AF),
#else
    .tx_af = GPIO_MUX_8,
#endif
#ifdef UART5_AHB1_PERIPHERALS
    .rcc_ahb1 = UART5_AHB1_PERIPHERALS,
#endif
    .rcc_apb1 = RCC_APB1(UART5),
    .irq = UART5_IRQn,
    .irqPriority = NVIC_PRIO_SERIALUART,
#ifdef USE_UART5_PIN_SWAP
    .pinSwap = true,
#else
    .pinSwap = false,
#endif
};
#endif

#ifdef USE_UART6
static uartDevice_t uart6 =
{
    .dev = USART6,
    .rx = IO_TAG(UART6_RX_PIN),
    .tx = IO_TAG(UART6_TX_PIN),
#if defined(UART6_RX_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART6_RX_AF),
#elif defined(UART6_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART6_AF),
#else
    .rx_af = GPIO_MUX_8,
#endif
#if defined(UART6_TX_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART6_TX_AF),
#elif defined(UART6_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART6_AF),
#else
    .tx_af = GPIO_MUX_8,
#endif
#ifdef UART6_AHB1_PERIPHERALS
    .rcc_ahb1 = UART6_AHB1_PERIPHERALS,
#endif
    .rcc_apb2 = RCC_APB2(USART6),
    .irq = USART6_IRQn,
    .irqPriority = NVIC_PRIO_SERIALUART,
#ifdef USE_UART6_PIN_SWAP
    .pinSwap = true,
#else
    .pinSwap = false,
#endif
};
#endif

#ifdef USE_UART7
static uartDevice_t uart7 =
{
    .dev = UART7,
    .rx = IO_TAG(UART7_RX_PIN),
    .tx = IO_TAG(UART7_TX_PIN),
#if defined(UART7_RX_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART7_RX_AF),
#elif defined(UART7_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART7_AF),
#else
    .rx_af = GPIO_MUX_8,
#endif
#if defined(UART7_TX_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART7_TX_AF),
#elif defined(UART7_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART7_AF),
#else
    .tx_af = GPIO_MUX_8,
#endif
    .rcc_apb1 = RCC_APB1(UART7),
    .irq = UART7_IRQn,
    .irqPriority = NVIC_PRIO_SERIALUART,
#ifdef USE_UART7_PIN_SWAP
    .pinSwap = true,
#else
    .pinSwap = false,
#endif
};
#endif

#ifdef USE_UART8
static uartDevice_t uart8 =
{
    .dev = UART8,
    .rx = IO_TAG(UART8_RX_PIN),
    .tx = IO_TAG(UART8_TX_PIN),
#if defined(UART8_RX_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART8_RX_AF),
#elif defined(UART8_AF)
    .rx_af = CONCAT(GPIO_MUX_, UART8_AF),
#else
    .rx_af = GPIO_MUX_8,
#endif
#if defined(UART8_TX_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART8_TX_AF),
#elif defined(UART8_AF)
    .tx_af = CONCAT(GPIO_MUX_, UART8_AF),
#else
    .tx_af = GPIO_MUX_8,
#endif
    .rcc_apb1 = RCC_APB1(UART8),
    .irq = UART8_IRQn,
    .irqPriority = NVIC_PRIO_SERIALUART,
#ifdef USE_UART8_PIN_SWAP
    .pinSwap = true,
#else
    .pinSwap = false,
#endif
};
#endif

static uartDevice_t* uartHardwareMap[] = {
#ifdef USE_UART1
    &uart1,
#else
    NULL,
#endif
#ifdef USE_UART2
    &uart2,
#else
    NULL,
#endif
#ifdef USE_UART3
    &uart3,
#else
    NULL,
#endif
#ifdef USE_UART4
    &uart4,
#else
    NULL,
#endif
#ifdef USE_UART5
    &uart5,
#else
    NULL,
#endif
#ifdef USE_UART6
    &uart6,
#else
    NULL,
#endif
#ifdef USE_UART7
    &uart7,
#else
    NULL,
#endif
#ifdef USE_UART8
    &uart8,
#else
    NULL,
#endif
    };
 
#if defined(USE_UART_RX_DMA) || defined(USE_UART_TX_DMA)
static UARTDevice_e uartDeviceOf(const uartPort_t *s)
{
    for (int device = 0; device < UARTDEV_MAX; device++) {
        if (uartHardwareMap[device] && &uartHardwareMap[device]->port == s) {
            return device;
        }
    }
    return UARTDEV_MAX;
}

#endif

#ifdef USE_UART_RX_DMA
typedef struct {
    dmaTag_t tag;
    uint32_t request;               // this UART's receiver on the DMAMUX
} uartRxDmaConfig_t;

static const uartRxDmaConfig_t uartRxDmaConfig[UARTDEV_MAX] = {
#ifdef UART1_RX_DMA
    [UARTDEV_1] = { UART1_RX_DMA, DMAMUX_DMAREQ_ID_USART1_RX },
#endif
#ifdef UART2_RX_DMA
    [UARTDEV_2] = { UART2_RX_DMA, DMAMUX_DMAREQ_ID_USART2_RX },
#endif
#ifdef UART3_RX_DMA
    [UARTDEV_3] = { UART3_RX_DMA, DMAMUX_DMAREQ_ID_USART3_RX },
#endif
#ifdef UART4_RX_DMA
    [UARTDEV_4] = { UART4_RX_DMA, DMAMUX_DMAREQ_ID_UART4_RX },
#endif
#ifdef UART5_RX_DMA
    [UARTDEV_5] = { UART5_RX_DMA, DMAMUX_DMAREQ_ID_UART5_RX },
#endif
#ifdef UART6_RX_DMA
    [UARTDEV_6] = { UART6_RX_DMA, DMAMUX_DMAREQ_ID_USART6_RX },
#endif
#ifdef UART7_RX_DMA
    [UARTDEV_7] = { UART7_RX_DMA, DMAMUX_DMAREQ_ID_UART7_RX },
#endif
#ifdef UART8_RX_DMA
    [UARTDEV_8] = { UART8_RX_DMA, DMAMUX_DMAREQ_ID_UART8_RX },
#endif
};

#define UART_RX_DMA_FLAGS   (DMA_IT_TCIF | DMA_IT_HTIF | DMA_IT_DMEIF)

void uartRxDmaStop(uartPort_t *s)
{
    if (s->rxDma) {
        usart_dma_receiver_enable(s->USARTx, FALSE);
        usart_interrupt_enable(s->USARTx, USART_IDLE_INT, FALSE);
        dma_interrupt_enable(s->rxDma->ref, DMA_FDT_INT | DMA_HDT_INT, FALSE);
        dma_channel_enable(s->rxDma->ref, FALSE);
        DMA_CLEAR_FLAG(s->rxDma, UART_RX_DMA_FLAGS);
        uartDmaRelease(s->rxDma);
        s->rxDma = NULL;
        s->port.rxBursts = false;
    }
}

// Half and full ring: a burst longer than half the ring is handed over before the stream overwrites it
static void uartRxDmaHandler(DMA_t dma)
{
    DMA_CLEAR_FLAG(dma, UART_RX_DMA_FLAGS);
    uartRxDmaDeliver((uartPort_t *)dma->userParam, microsISR());
}

bool uartRxDmaStart(uartPort_t *s)
{
    uartRxDmaStop(s);

    const UARTDevice_e device = uartDeviceOf(s);
    if (device == UARTDEV_MAX || !(s->port.mode & MODE_RX) || uartRxDmaRefused(s)) {
        return false;
    }

    const dmaTag_t tag = uartDmaPick(uartRxDmaConfig[device].tag, NULL, device, &s->port, uartTxDmaOf(s));
    const DMA_t dma = dmaGetByTag(tag);
    if (!dma) {
        return false;
    }

    dmaInit(dma, OWNER_SERIAL, RESOURCE_INDEX(device));
    dma_reset(dma->ref);

    dma_init_type init;
    dma_default_para_init(&init);
    init.peripheral_base_addr = (uint32_t)&s->USARTx->dt;
    init.memory_base_addr = (uint32_t)s->port.rxBuffer;
    init.direction = DMA_DIR_PERIPHERAL_TO_MEMORY;
    init.buffer_size = s->port.rxBufferSize;
    init.peripheral_inc_enable = FALSE;
    init.memory_inc_enable = TRUE;
    init.peripheral_data_width = DMA_PERIPHERAL_DATA_WIDTH_BYTE;
    init.memory_data_width = DMA_MEMORY_DATA_WIDTH_BYTE;
    init.loop_mode_enable = TRUE;
    init.priority = DMA_PRIORITY_MEDIUM;
    dma_init(dma->ref, &init);
    dmaMuxEnable(dma, uartRxDmaConfig[device].request);

    s->port.rxBufferHead = s->port.rxBufferTail = 0;
    s->rxDma = dma;

    if (s->port.rxCallback) {
        // The UART's priority, so the two never hand bytes over at once
        dmaSetHandler(dma, uartRxDmaHandler, NVIC_PRIO_SERIALUART, (uint32_t)s);
        DMA_CLEAR_FLAG(dma, UART_RX_DMA_FLAGS);
        dma_interrupt_enable(dma->ref, DMA_FDT_INT | DMA_HDT_INT, TRUE);
        s->port.rxBursts = true;
        usart_interrupt_enable(s->USARTx, USART_IDLE_INT, TRUE);
    }

    dma_channel_enable(dma->ref, TRUE);

    usart_interrupt_enable(s->USARTx, USART_RDBF_INT, FALSE);
    usart_dma_receiver_enable(s->USARTx, TRUE);
    return true;
}
#endif

#ifdef USE_UART_TX_DMA
typedef struct {
    dmaTag_t tag;
    uint32_t request;               // this UART's transmitter on the DMAMUX
} uartTxDmaConfig_t;

static const uartTxDmaConfig_t uartTxDmaConfig[UARTDEV_MAX] = {
#ifdef UART1_TX_DMA
    [UARTDEV_1] = { UART1_TX_DMA, DMAMUX_DMAREQ_ID_USART1_TX },
#endif
#ifdef UART2_TX_DMA
    [UARTDEV_2] = { UART2_TX_DMA, DMAMUX_DMAREQ_ID_USART2_TX },
#endif
#ifdef UART3_TX_DMA
    [UARTDEV_3] = { UART3_TX_DMA, DMAMUX_DMAREQ_ID_USART3_TX },
#endif
#ifdef UART4_TX_DMA
    [UARTDEV_4] = { UART4_TX_DMA, DMAMUX_DMAREQ_ID_UART4_TX },
#endif
#ifdef UART5_TX_DMA
    [UARTDEV_5] = { UART5_TX_DMA, DMAMUX_DMAREQ_ID_UART5_TX },
#endif
#ifdef UART6_TX_DMA
    [UARTDEV_6] = { UART6_TX_DMA, DMAMUX_DMAREQ_ID_USART6_TX },
#endif
#ifdef UART7_TX_DMA
    [UARTDEV_7] = { UART7_TX_DMA, DMAMUX_DMAREQ_ID_UART7_TX },
#endif
#ifdef UART8_TX_DMA
    [UARTDEV_8] = { UART8_TX_DMA, DMAMUX_DMAREQ_ID_UART8_TX },
#endif
};

// Full, half transfer and error flags; the interrupt enables sit at the same bits
#define UART_TX_DMA_FLAGS   (DMA_IT_TCIF | DMA_IT_HTIF | DMA_IT_DMEIF)
#define UART_TX_DMA_ENDED   (DMA_IT_TCIF | DMA_IT_DMEIF)

void uartTxDmaStop(uartPort_t *s)
{
    if (s->txDma) {
        usart_dma_transmitter_enable(s->USARTx, FALSE);
        dma_interrupt_enable(s->txDma->ref, UART_TX_DMA_ENDED, FALSE);
        dma_channel_enable(s->txDma->ref, FALSE);
        DMA_CLEAR_FLAG(s->txDma, UART_TX_DMA_FLAGS);
        uartDmaRelease(s->txDma);
        s->txDma = NULL;
        s->txDmaCount = 0;
    }
}

void uartStartTxDMA(uartPort_t *s)
{
    // Masked: the end-of-transfer interrupt also starts the next one
    ATOMIC_BLOCK(NVIC_PRIO_SERIALUART) {
        const uint32_t head = s->port.txBufferHead;
        const uint32_t tail = s->port.txBufferTail;

        if (s->txDma && !s->txDmaCount && head != tail) {
            // Up to the head, or to the end of the ring if the queue wraps: the rest follows
            const uint32_t count = (head > tail) ? head - tail : s->port.txBufferSize - tail;

            s->txDmaCount = count;
            // Unlike an STM32 stream, a channel stays enabled after its transfer, and
            // takes a new count and address only while disabled
            dma_channel_enable(s->txDma->ref, FALSE);
            s->txDma->ref->maddr = (uint32_t)&s->port.txBuffer[tail];
            dma_data_number_set(s->txDma->ref, count);
            dma_channel_enable(s->txDma->ref, TRUE);
        }
    }
}

// An error ends the transfer too, or the port would wait for it forever
static void uartTxDmaHandler(DMA_t dma)
{
    uartPort_t *s = (uartPort_t *)dma->userParam;

    // Clear every flag: one left set re-raises the interrupt, starving USB at this priority
    const bool ended = DMA_GET_FLAG_STATUS(dma, UART_TX_DMA_ENDED);
    DMA_CLEAR_FLAG(dma, UART_TX_DMA_FLAGS);

    if (ended) {
        // After an error the rest goes again, unless nothing went: that error would only repeat
        const uint32_t sent = s->txDmaCount - dma_data_number_get(dma->ref);
        s->port.txBufferTail = (s->port.txBufferTail + (sent ? sent : s->txDmaCount)) % s->port.txBufferSize;
        s->txDmaCount = 0;
        uartStartTxDMA(s);
    }
}

bool uartTxDmaStart(uartPort_t *s)
{
    uartTxDmaStop(s);

    const UARTDevice_e device = uartDeviceOf(s);
    if (device == UARTDEV_MAX || !(s->port.mode & MODE_TX)) {
        return false;
    }

    const dmaTag_t tag = uartDmaPick(uartTxDmaConfig[device].tag, NULL, device, &s->port, uartRxDmaOf(s));
    const DMA_t dma = dmaGetByTag(tag);
    if (!dma) {
        return false;
    }
#ifdef USE_UART_RX_DMA
    // The channel this port receives on is this UART's too, so it looks free to it
    if (dma == s->rxDma) {
        return false;
    }
#endif

    dmaInit(dma, OWNER_SERIAL, RESOURCE_INDEX(device));
    dmaSetHandler(dma, uartTxDmaHandler, NVIC_PRIO_SERIALUART, (uint32_t)s);
    dma_reset(dma->ref);

    dma_init_type init;
    dma_default_para_init(&init);
    init.peripheral_base_addr = (uint32_t)&s->USARTx->dt;
    init.memory_base_addr = (uint32_t)s->port.txBuffer;
    init.direction = DMA_DIR_MEMORY_TO_PERIPHERAL;
    init.peripheral_inc_enable = FALSE;
    init.memory_inc_enable = TRUE;
    init.peripheral_data_width = DMA_PERIPHERAL_DATA_WIDTH_BYTE;
    init.memory_data_width = DMA_MEMORY_DATA_WIDTH_BYTE;
    init.loop_mode_enable = FALSE;
    init.priority = DMA_PRIORITY_MEDIUM;
    dma_init(dma->ref, &init);
    dmaMuxEnable(dma, uartTxDmaConfig[device].request);
    DMA_CLEAR_FLAG(dma, UART_TX_DMA_FLAGS);
    dma_interrupt_enable(dma->ref, UART_TX_DMA_ENDED, TRUE);

    s->txDmaCount = 0;
    s->txDma = dma;

    usart_interrupt_enable(s->USARTx, USART_TDBE_INT, FALSE);
    usart_dma_transmitter_enable(s->USARTx, TRUE);
    return true;
}
#endif

void uartIrqHandler(uartPort_t *s)
{
#ifdef USE_UART_RX_DMA
    // Clearing the flag reads dt: after a character of silence the stream has already taken the last byte
    if (s->USARTx->ctrl1_bit.idleien && usart_flag_get(s->USARTx, USART_IDLEF_FLAG) == SET) {
        uartClearIdleFlag(s);
        uartRxDmaIdle(s);
    }
#endif

    // With RX on DMA the interrupt still fires for TX: an RX byte is the stream's to take
    if (usart_flag_get(s->USARTx, USART_RDBF_FLAG) == SET && !uartRxDmaRunning(s)) {
        if (s->port.rxCallback) {
            s->port.rxCallback(s->USARTx->dt, s->port.rxCallbackData);
        } else {
            s->port.rxBuffer[s->port.rxBufferHead] = s->USARTx->dt;
            s->port.rxBufferHead = (s->port.rxBufferHead + 1) % s->port.rxBufferSize;
        }
    }

    // With TX on DMA the ring is the stream's to empty
    if (usart_flag_get(s->USARTx, USART_TDBE_FLAG) == SET && !uartTxDmaRunning(s)) {
        if (s->port.txBufferTail != s->port.txBufferHead) {
            usart_data_transmit(s->USARTx, s->port.txBuffer[s->port.txBufferTail]);
            s->port.txBufferTail = (s->port.txBufferTail + 1) % s->port.txBufferSize;
        } else {
            usart_interrupt_enable (s->USARTx, USART_TDBE_INT, FALSE);
        }
    }

    if (usart_flag_get(s->USARTx, USART_ROERR_FLAG) == SET)
    {
        usart_flag_clear(s->USARTx, USART_ROERR_FLAG);
    }
}

void uartGetPortPins(UARTDevice_e device, serialPortPins_t * pins)
{
    uartDevice_t *uart = uartHardwareMap[device];

    if (uart) {
        pins->txPin = uart->tx;
        pins->rxPin = uart->rx;
    }
    else {
        pins->txPin = IO_TAG(NONE);
        pins->rxPin = IO_TAG(NONE);
    }
}

#ifdef USE_SERIAL_PADS
static const uartAltPin_t uartAltPins[] = {
#ifdef USE_UART1
    UART_ALT_RX(1, PA10, GPIO_MUX_7),
    UART_ALT_RX(1, PB7,  GPIO_MUX_7),
    UART_ALT_RX(1, PB3,  GPIO_MUX_7),
    UART_ALT_TX(1, PA9,  GPIO_MUX_7),
    UART_ALT_TX(1, PA15, GPIO_MUX_7),
    UART_ALT_TX(1, PB6,  GPIO_MUX_7),
#endif
#ifdef USE_UART2
    UART_ALT_RX(2, PA3,  GPIO_MUX_7),
    UART_ALT_RX(2, PA15, GPIO_MUX_8),
    UART_ALT_RX(2, PB0,  GPIO_MUX_6),
    UART_ALT_TX(2, PA2,  GPIO_MUX_7),
    UART_ALT_TX(2, PA8,  GPIO_MUX_8),
    UART_ALT_TX(2, PA14, GPIO_MUX_8),
#endif
#ifdef USE_UART3
    UART_ALT_RX(3, PB11, GPIO_MUX_7),
    UART_ALT_RX(3, PC5,  GPIO_MUX_7),
    UART_ALT_RX(3, PC11, GPIO_MUX_7),
    UART_ALT_TX(3, PB10, GPIO_MUX_7),
    UART_ALT_TX(3, PC4,  GPIO_MUX_7),
    UART_ALT_TX(3, PC10, GPIO_MUX_7),
#endif
#ifdef USE_UART4
    UART_ALT_RX(4, PA1,  GPIO_MUX_8),
    UART_ALT_RX(4, PC11, GPIO_MUX_8),
    UART_ALT_RX(4, PH2,  GPIO_MUX_8),
    UART_ALT_TX(4, PA0,  GPIO_MUX_8),
    UART_ALT_TX(4, PC10, GPIO_MUX_8),
    UART_ALT_TX(4, PH3,  GPIO_MUX_8),
#endif
#ifdef USE_UART5
    UART_ALT_RX(5, PB5,  GPIO_MUX_8),
    UART_ALT_RX(5, PB8,  GPIO_MUX_8),
    UART_ALT_RX(5, PD2,  GPIO_MUX_8),
    UART_ALT_RX(5, PE11, GPIO_MUX_8),
    UART_ALT_TX(5, PB6,  GPIO_MUX_8),
    UART_ALT_TX(5, PB9,  GPIO_MUX_8),
    UART_ALT_TX(5, PC12, GPIO_MUX_8),
    UART_ALT_TX(5, PE10, GPIO_MUX_8),
#endif
#ifdef USE_UART6
    UART_ALT_RX(6, PA5,  GPIO_MUX_8),
    UART_ALT_RX(6, PA12, GPIO_MUX_8),
    UART_ALT_RX(6, PC7,  GPIO_MUX_8),
    UART_ALT_RX(6, PG9,  GPIO_MUX_8),
    UART_ALT_TX(6, PA4,  GPIO_MUX_8),
    UART_ALT_TX(6, PA11, GPIO_MUX_8),
    UART_ALT_TX(6, PC6,  GPIO_MUX_8),
    UART_ALT_TX(6, PG4,  GPIO_MUX_8),
#endif
#ifdef USE_UART7
    UART_ALT_RX(7, PB3,  GPIO_MUX_8),
    UART_ALT_RX(7, PC1,  GPIO_MUX_8),
    UART_ALT_RX(7, PE7,  GPIO_MUX_8),
    UART_ALT_RX(7, PF6,  GPIO_MUX_8),
    UART_ALT_TX(7, PB4,  GPIO_MUX_8),
    UART_ALT_TX(7, PC0,  GPIO_MUX_8),
    UART_ALT_TX(7, PE8,  GPIO_MUX_8),
    UART_ALT_TX(7, PF7,  GPIO_MUX_8),
#endif
#ifdef USE_UART8
    UART_ALT_RX(8, PC3,  GPIO_MUX_8),
    UART_ALT_RX(8, PC9,  GPIO_MUX_7),
    UART_ALT_RX(8, PD14, GPIO_MUX_8),
    UART_ALT_RX(8, PE0,  GPIO_MUX_8),
    UART_ALT_TX(8, PC2,  GPIO_MUX_8),
    UART_ALT_TX(8, PC8,  GPIO_MUX_7),
    UART_ALT_TX(8, PD13, GPIO_MUX_8),
    UART_ALT_TX(8, PE1,  GPIO_MUX_8),
#endif
};

bool uartRoutePin(UARTDevice_e device, bool tx, ioTag_t pin, bool apply)
{
    uartDevice_t *uart = uartHardwareMap[device];

    // a swapped port has its TX on the RX pin, which the table cannot express
    if (!uart || uart->pinSwap || !pin) {
        return false;
    }

    for (unsigned i = 0; i < ARRAYLEN(uartAltPins); i++) {
        const uartAltPin_t *alt = &uartAltPins[i];
        if (alt->device == device && alt->tx == tx && alt->pin == pin) {
            if (apply && tx) {
                uart->tx = pin;
                uart->tx_af = alt->af;
            } else if (apply) {
                uart->rx = pin;
                uart->rx_af = alt->af;
            }
            return true;
        }
    }

    return false;
}
#endif

void uartClearIdleFlag(uartPort_t *s)
{
    (void) s->USARTx->sts;
    (void) s->USARTx->dt;
}

static uartDevice_t *uartFindDevice(uartPort_t *uartPort)
{
    for (uint32_t i = 0; i < UARTDEV_MAX; i++) {
        uartDevice_t *pDevice = uartHardwareMap[i];

        if (pDevice->dev == uartPort->USARTx) {
            return pDevice;
        }
    }
    return NULL;
}

void uartConfigurePinSwap(uartPort_t *uartPort)
{
    uartDevice_t *uartDevice = uartFindDevice(uartPort);
    if (!uartDevice) {
        return;
    }

    if (uartDevice->pinSwap) {
        usart_transmit_receive_pin_swap(uartPort->USARTx, TRUE);
    }
}

uartPort_t *serialUART(UARTDevice_e device, uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    uartPort_t *s;

    uartDevice_t *uart = uartHardwareMap[device];
    if (!uart) return NULL;

    s = &(uart->port);
    s->port.vTable = uartVTable;

    s->port.baudRate = baudRate;

    s->port.rxBuffer = uart->rxBuffer;
    s->port.txBuffer = uart->txBuffer;
    s->port.rxBufferSize = sizeof(uart->rxBuffer);
    s->port.txBufferSize = sizeof(uart->txBuffer);

    s->USARTx = uart->dev;

    IO_t tx = IOGetByTag(uart->tx);
    IO_t rx = IOGetByTag(uart->rx);

    if (uart->rcc_apb2)
        RCC_ClockCmd(uart->rcc_apb2, ENABLE);

    if (uart->rcc_apb1)
        RCC_ClockCmd(uart->rcc_apb1, ENABLE);
    
    if (uart->rcc_ahb1)
        RCC_ClockCmd(uart->rcc_apb1, ENABLE);

    if (options & SERIAL_BIDIR) {
        IOInit(tx, OWNER_SERIAL, RESOURCE_UART_TXRX, RESOURCE_INDEX(device));
        if (options & SERIAL_BIDIR_PP) {
            IOConfigGPIOAF(tx, IOCFG_AF_PP, uart->tx_af);
        } else {
            IOConfigGPIOAF(tx,
                    (options & SERIAL_BIDIR_NOPULL) ? IOCFG_AF_OD : IOCFG_AF_OD_UP,
                    uart->tx_af);
        }
    }
    else {
        if (mode & MODE_TX) {
            IOInit(tx, OWNER_SERIAL, RESOURCE_UART_TX, RESOURCE_INDEX(device));
            IOConfigGPIOAF(tx, IOCFG_AF_PP, uart->tx_af);
        }

        if (mode & MODE_RX) {
            IOInit(rx, OWNER_SERIAL, RESOURCE_UART_RX, RESOURCE_INDEX(device));
            IOConfigGPIOAF(rx, IOCFG_AF_PP, uart->rx_af);
        }
    } 

     nvic_irq_enable(uart->irq, uart->irqPriority, 0);
 

    return s;
}

#ifdef USE_UART1
uartPort_t *serialUART1(uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    return serialUART(UARTDEV_1, baudRate, mode, options);
}

// USART1 Rx/Tx IRQ Handler
void USART1_IRQHandler(void)
{
    uartPort_t *s = &(uartHardwareMap[UARTDEV_1]->port);
    uartIrqHandler(s);
}

#endif

#ifdef USE_UART2
// USART2 (RX + TX by IRQ)
uartPort_t *serialUART2(uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    return serialUART(UARTDEV_2, baudRate, mode, options);
}

void USART2_IRQHandler(void)
{
    uartPort_t *s = &(uartHardwareMap[UARTDEV_2]->port);
    uartIrqHandler(s);
}
#endif

#ifdef USE_UART3
// USART3
uartPort_t *serialUART3(uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    return serialUART(UARTDEV_3, baudRate, mode, options);
}

void USART3_IRQHandler(void)
{
    uartPort_t *s = &(uartHardwareMap[UARTDEV_3]->port);
    uartIrqHandler(s);
}
#endif

#ifdef USE_UART4
// USART4
uartPort_t *serialUART4(uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    return serialUART(UARTDEV_4, baudRate, mode, options);
}

void UART4_IRQHandler(void)
{
    uartPort_t *s = &(uartHardwareMap[UARTDEV_4]->port);
    uartIrqHandler(s);
}
#endif

#ifdef USE_UART5
// USART5
uartPort_t *serialUART5(uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    return serialUART(UARTDEV_5, baudRate, mode, options);
}

void UART5_IRQHandler(void)
{
    uartPort_t *s = &(uartHardwareMap[UARTDEV_5]->port);
    uartIrqHandler(s);
}
#endif

#ifdef USE_UART6
// USART6
uartPort_t *serialUART6(uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    return serialUART(UARTDEV_6, baudRate, mode, options);
}

void USART6_IRQHandler(void)
{
    uartPort_t *s = &(uartHardwareMap[UARTDEV_6]->port);
    uartIrqHandler(s);
}
#endif

#ifdef USE_UART7
uartPort_t *serialUART7(uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    return serialUART(UARTDEV_7, baudRate, mode, options);
}

// UART7 Rx/Tx IRQ Handler
void UART7_IRQHandler(void)
{
    uartPort_t *s = &(uartHardwareMap[UARTDEV_7]->port);
    uartIrqHandler(s);
}
#endif

#ifdef USE_UART8
uartPort_t *serialUART8(uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    return serialUART(UARTDEV_8, baudRate, mode, options);
}

// UART8 Rx/Tx IRQ Handler
void UART8_IRQHandler(void)
{
    uartPort_t *s = &(uartHardwareMap[UARTDEV_8]->port);
    uartIrqHandler(s);
}
#endif
