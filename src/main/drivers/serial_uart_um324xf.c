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
 * UM324xF UART1..UART6 driver (DesignWare 16550 with 16-byte TX/RX FIFOs).
 *
 * Bus clocks: UART1 on APB2, UART2 on APB0, UART3..UART6 on APB1.
 *
 * Half-duplex (SERIAL_BIDIR): UM324xF has neither single-wire UART mode nor
 * open-drain GPIO outputs. Boards supporting half-duplex connect TX and an RX
 * pad externally (configurable via UARTn_BIDIR_RX_PIN). RX remains active at
 * all times; TX switches to AF push-pull while transmitting and returns to
 * pulled input once the echo of the final transmitted byte has been consumed.
 */

#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

#include "build/build_config.h"
#include "common/utils.h"

#include "drivers/io.h"
#include "drivers/nvic.h"
#include "drivers/rcc.h"
#include "drivers/serial.h"
#include "drivers/serial_uart.h"
#include "drivers/serial_uart_impl.h"
#include "drivers/uart_inverter.h"

#define UART_RX_BUFFER_SIZE UART1_RX_BUFFER_SIZE
#define UART_TX_BUFFER_SIZE UART1_TX_BUFFER_SIZE

#define UART_FIFO_CONFIG    LL_UART_FIFO_CONFIG(LL_UART_FIFO_ENABLE, LL_UART_RXFIFO_TRIG_1, LL_UART_TXFIFO_TRIG_EMPTY)
#define UART_IRQ_MAX_PASSES 8

#ifndef UART1_TX_AF
#define UART1_TX_AF 7
#endif
#ifndef UART1_RX_AF
#define UART1_RX_AF 7
#endif
#ifndef UART2_TX_AF
#define UART2_TX_AF 7
#endif
#ifndef UART2_RX_AF
#define UART2_RX_AF 7
#endif
#ifndef UART3_TX_AF
#define UART3_TX_AF 7
#endif
#ifndef UART3_RX_AF
#define UART3_RX_AF 7
#endif
#ifndef UART4_TX_AF
#define UART4_TX_AF 8
#endif
#ifndef UART4_RX_AF
#define UART4_RX_AF 8
#endif
#ifndef UART5_TX_AF
#define UART5_TX_AF 8
#endif
#ifndef UART5_RX_AF
#define UART5_RX_AF 8
#endif
#ifndef UART6_TX_AF
#define UART6_TX_AF 8
#endif
#ifndef UART6_RX_AF
#define UART6_RX_AF 8
#endif

#ifndef UART1_BIDIR_RX_PIN
#define UART1_BIDIR_RX_PIN UART1_RX_PIN
#endif
#ifndef UART2_BIDIR_RX_PIN
#define UART2_BIDIR_RX_PIN UART2_RX_PIN
#endif
#ifndef UART3_BIDIR_RX_PIN
#define UART3_BIDIR_RX_PIN UART3_RX_PIN
#endif
#ifndef UART4_BIDIR_RX_PIN
#define UART4_BIDIR_RX_PIN UART4_RX_PIN
#endif
#ifndef UART5_BIDIR_RX_PIN
#define UART5_BIDIR_RX_PIN UART5_RX_PIN
#endif
#ifndef UART6_BIDIR_RX_PIN
#define UART6_BIDIR_RX_PIN UART6_RX_PIN
#endif

#ifdef UART1_BIDIR_PULLUP
#define UART_FORCE_BIDIR_PULLUP_1 true
#else
#define UART_FORCE_BIDIR_PULLUP_1 false
#endif
#ifdef UART2_BIDIR_PULLUP
#define UART_FORCE_BIDIR_PULLUP_2 true
#else
#define UART_FORCE_BIDIR_PULLUP_2 false
#endif
#ifdef UART3_BIDIR_PULLUP
#define UART_FORCE_BIDIR_PULLUP_3 true
#else
#define UART_FORCE_BIDIR_PULLUP_3 false
#endif
#ifdef UART4_BIDIR_PULLUP
#define UART_FORCE_BIDIR_PULLUP_4 true
#else
#define UART_FORCE_BIDIR_PULLUP_4 false
#endif
#ifdef UART5_BIDIR_PULLUP
#define UART_FORCE_BIDIR_PULLUP_5 true
#else
#define UART_FORCE_BIDIR_PULLUP_5 false
#endif
#ifdef UART6_BIDIR_PULLUP
#define UART_FORCE_BIDIR_PULLUP_6 true
#else
#define UART_FORCE_BIDIR_PULLUP_6 false
#endif

typedef struct uartDevice_s {
    UART_TypeDef *dev;
    uartPort_t port;
    rccPeriphTag_t rcc;
    uint32_t irqPriority;
    volatile uint16_t echoPending;
    IRQn_Type irq;
    ioTag_t rx;
    ioTag_t bidirRx;
    ioTag_t activeRx;
    ioTag_t tx;
    uint8_t rx_af;
    uint8_t tx_af;
    uint8_t resourceIndex;
    bool bidirPullup;
    volatile bool txDriven;
    volatile uint8_t rxBuffer[UART_RX_BUFFER_SIZE];
    volatile uint8_t txBuffer[UART_TX_BUFFER_SIZE];
} uartDevice_t;

#define UART_DEVICE(n, regs, rccTag)                            \
static uartDevice_t uart ## n = {                               \
    .dev = regs,                                                \
    .rcc = rccTag,                                              \
    .irqPriority = NVIC_PRIO_SERIALUART,                        \
    .irq = UART ## n ## _IRQn,                                  \
    .rx = IO_TAG(UART ## n ## _RX_PIN),                         \
    .bidirRx = IO_TAG(UART ## n ## _BIDIR_RX_PIN),              \
    .tx = IO_TAG(UART ## n ## _TX_PIN),                         \
    .rx_af = UART ## n ## _RX_AF,                               \
    .tx_af = UART ## n ## _TX_AF,                               \
    .resourceIndex = RESOURCE_INDEX(UARTDEV_ ## n),             \
    .bidirPullup = UART_FORCE_BIDIR_PULLUP_ ## n,               \
}

#ifdef USE_UART1
UART_DEVICE(1, UART1, RCC_APB2(UART1));
#endif
#ifdef USE_UART2
UART_DEVICE(2, UART2, RCC_APB0(UART2));
#endif
#ifdef USE_UART3
UART_DEVICE(3, UART3, RCC_APB1(UART3));
#endif
#ifdef USE_UART4
UART_DEVICE(4, UART4, RCC_APB1(UART4));
#endif
#ifdef USE_UART5
UART_DEVICE(5, UART5, RCC_APB1(UART5));
#endif
#ifdef USE_UART6
UART_DEVICE(6, UART6, RCC_APB1(UART6));
#endif

static uartDevice_t *uartHardwareMap[UARTDEV_MAX] = {
#ifdef USE_UART1
    [UARTDEV_1] = &uart1,
#endif
#ifdef USE_UART2
    [UARTDEV_2] = &uart2,
#endif
#ifdef USE_UART3
    [UARTDEV_3] = &uart3,
#endif
#ifdef USE_UART4
    [UARTDEV_4] = &uart4,
#endif
#ifdef USE_UART5
    [UARTDEV_5] = &uart5,
#endif
#ifdef USE_UART6
    [UARTDEV_6] = &uart6,
#endif
};

static uartDevice_t *uartFindDevice(const uartPort_t *uartPort)
{
    for (uint32_t i = 0; i < UARTDEV_MAX; i++) {
        uartDevice_t *pDevice = uartHardwareMap[i];
        if (pDevice && pDevice->dev == uartPort->USARTx) {
            return pDevice;
        }
    }
    return NULL;
}

static bool isBidirWithRx(const uartDevice_t *uart)
{
    return (uart->port.port.options & SERIAL_BIDIR) && uart->activeRx && uart->activeRx != uart->tx;
}

static uint8_t uartPull(const uartDevice_t *uart)
{
    return !uart->bidirPullup && (uart->port.port.options & SERIAL_BIDIR_NOPULL)
        ? UM324xF_IO_PULL_NONE : UM324xF_IO_PULL_UP;
}

static void uartDriveTxPin(uartDevice_t *uart)
{
    IOConfigGPIOAF(IOGetByTag(uart->tx), IO_CONFIG(UM324xF_IO_MODE_AF, UM324xF_IO_DRIVE_8MA, UM324xF_IO_PP, uartPull(uart)), uart->tx_af);
    uart->txDriven = true;
}

static void uartReleaseTxPin(uartDevice_t *uart)
{
    IOConfigGPIO(IOGetByTag(uart->tx), IO_CONFIG(UM324xF_IO_MODE_INPUT, UM324xF_IO_DRIVE_4MA, UM324xF_IO_PP, uartPull(uart)));
    uart->txDriven = false;
}

static void uartConfigurePins(uartDevice_t *uart)
{
    const portMode_t mode = uart->port.port.mode;
    const bool bidir = uart->port.port.options & SERIAL_BIDIR;
    const ioTag_t rxTag = bidir ? uart->bidirRx : uart->rx;

    if (uart->activeRx && uart->activeRx != rxTag && uart->activeRx != uart->tx) {
        IO_t oldRx = IOGetByTag(uart->activeRx);
        IOConfigGPIO(oldRx, IOCFG_IN_FLOATING);
        IOInit(oldRx, OWNER_FREE, RESOURCE_NONE, 0);
    }
    uart->activeRx = rxTag;

    IO_t tx = IOGetByTag(uart->tx);
    IO_t rx = IOGetByTag(rxTag);

    if (bidir) {
        IOInit(tx, OWNER_SERIAL, RESOURCE_UART_TXRX, uart->resourceIndex);
        uartReleaseTxPin(uart);
        if (rx && rx != tx) {
            IOInit(rx, OWNER_SERIAL, RESOURCE_UART_RX, uart->resourceIndex);
            IOConfigGPIOAF(rx, IO_CONFIG(UM324xF_IO_MODE_AF, UM324xF_IO_DRIVE_4MA, UM324xF_IO_PP, uartPull(uart)), uart->rx_af);
        }
        if ((mode & MODE_TX) && !isBidirWithRx(uart)) {
            uartDriveTxPin(uart);
        }
    } else {
        if ((mode & MODE_TX) && tx) {
            IOInit(tx, OWNER_SERIAL, RESOURCE_UART_TX, uart->resourceIndex);
            IOConfigGPIOAF(tx, IOCFG_AF_PP, uart->tx_af);
            uart->txDriven = true;
        } else if (uart->txDriven) {
            uartReleaseTxPin(uart);
        }

        if ((mode & MODE_RX) && rx) {
            IOInit(rx, OWNER_SERIAL, RESOURCE_UART_RX, uart->resourceIndex);
            IOConfigGPIOAF(rx, IO_CONFIG(UM324xF_IO_MODE_AF, UM324xF_IO_DRIVE_4MA, UM324xF_IO_PP, UM324xF_IO_PULL_UP), uart->rx_af);
        }
    }
}

static void usartConfigurePinInversion(uartPort_t *uartPort)
{
#if !defined(USE_UART_INVERTER)
    UNUSED(uartPort);
#else
    bool inverted = uartPort->port.options & SERIAL_INVERTED;

    uartInverterLine_e invertedLines = UART_INVERTER_LINE_NONE;
    if (uartPort->port.mode & MODE_RX) {
        invertedLines |= UART_INVERTER_LINE_RX;
    }
    if (uartPort->port.mode & MODE_TX) {
        invertedLines |= UART_INVERTER_LINE_TX;
    }
    uartInverterSet(uartPort->USARTx, invertedLines, inverted);
#endif
}

static bool uartReconfigure(uartPort_t *uartPort)
{
    uartDevice_t *uart = uartFindDevice(uartPort);
    if (!uart) {
        return false;
    }

    UART_TypeDef *UARTx = uartPort->USARTx;
    const portOptions_t options = uartPort->port.options;

    NVIC_DisableIRQ(uart->irq);

    LL_UART_InitTypeDef init;
    LL_UART_StructInit(&init);
    init.BaudRate = uartPort->port.baudRate;
    init.DataWidth = LL_UART_DATAWIDTH_8B;
    init.StopBits = (options & SERIAL_STOPBITS_2) ? LL_UART_STOPBITS_2 : LL_UART_STOPBITS_1;
    init.Parity = (options & SERIAL_PARITY_EVEN) ? LL_UART_PARITY_EVEN : LL_UART_PARITY_NONE;
    init.HardwareFlowControl = LL_UART_HWCONTROL_NONE;
    init.FIFOConfig = UART_FIFO_CONFIG;

    if (LL_UART_Init(UARTx, &init) != SUCCESS) {
        // Ensure peripheral interrupts remain masked if LL_UART_Init aborted early
        // (e.g. out-of-range divisor) before clearing IER.
        LL_UART_WriteReg(UARTx, IER, 0U);
        NVIC_ClearPendingIRQ(uart->irq);
        return false;
    }

    usartConfigurePinInversion(uartPort);

    uart->echoPending = 0;
    uartConfigurePins(uart);

    if ((uartPort->port.mode & MODE_RX) || isBidirWithRx(uart)) {
        LL_UART_EnableIT_RXNE(UARTx);
    }

    if ((uartPort->port.mode & MODE_TX) && (uartPort->port.txBufferHead != uartPort->port.txBufferTail)) {
        LL_UART_EnableIT_TXE(UARTx);
    }

    NVIC_ClearPendingIRQ(uart->irq);
    NVIC_EnableIRQ(uart->irq);
    return true;
}

static FAST_CODE void uartReceiveData(uartDevice_t *uart, UART_TypeDef *UARTx)
{
    uartPort_t *s = &uart->port;

    while (LL_UART_IsActiveFlag_RXNE(UARTx)) {
        const uint8_t ch = LL_UART_ReceiveData8(UARTx);

        if (uart->echoPending) {
            if (--uart->echoPending == 0 && s->port.txBufferTail == s->port.txBufferHead && !LL_UART_IsEnabledIT_TXE(UARTx)) {
                uartReleaseTxPin(uart);
            }
            continue;
        }

        if (s->port.rxCallback) {
            s->port.rxCallback(ch, s->port.rxCallbackData);
        } else {
            s->port.rxBuffer[s->port.rxBufferHead] = ch;
            s->port.rxBufferHead = (s->port.rxBufferHead + 1) % s->port.rxBufferSize;
        }
    }
}

static FAST_CODE void uartTransmitData(uartDevice_t *uart, UART_TypeDef *UARTx)
{
    uartPort_t *s = &uart->port;

    if (s->port.txBufferTail == s->port.txBufferHead) {
        LL_UART_DisableIT_TXE(UARTx);
        return;
    }

    const bool bidirWithRx = isBidirWithRx(uart);

    if (bidirWithRx && !uart->txDriven) {
        uartDriveTxPin(uart);
    }

    for (unsigned i = 0; i < LL_UART_FIFO_DEPTH && s->port.txBufferTail != s->port.txBufferHead; i++) {
        LL_UART_TransmitData8(UARTx, s->port.txBuffer[s->port.txBufferTail]);
        s->port.txBufferTail = (s->port.txBufferTail + 1) % s->port.txBufferSize;
        if (bidirWithRx) {
            uart->echoPending++;
        }
    }
}

static FAST_CODE void uartIrqHandler(uartDevice_t *uart)
{
    UART_TypeDef *UARTx = uart->dev;

    for (int pass = 0; pass < UART_IRQ_MAX_PASSES; pass++) {
        switch (LL_UART_GetInterruptID(UARTx)) {
        case LL_UART_IID_NONE:
            return;

        case LL_UART_IID_RXNE:
        case LL_UART_IID_TIMEOUT:
            uartReceiveData(uart, UARTx);
            break;

        case LL_UART_IID_TXE:
            uartTransmitData(uart, UARTx);
            break;

        case LL_UART_IID_LINE:
            (void)LL_UART_ReadLineStatus(UARTx);
            break;

        case LL_UART_IID_BUSY:
            LL_UART_ClearFlag_BUSY(UARTx);
            break;

        default:
            (void)UARTx->MSR;
            (void)LL_UART_ReadLineStatus(UARTx);
            LL_UART_ClearFlag_BUSY(UARTx);
            break;
        }
    }
}

void uartGetPortPins(UARTDevice_e device, serialPortPins_t *pins)
{
    uartDevice_t *uart = device < UARTDEV_MAX ? uartHardwareMap[device] : NULL;

    if (uart) {
        pins->txPin = uart->tx;
        pins->rxPin = (uart->port.port.options & SERIAL_BIDIR) ? uart->bidirRx : uart->rx;
    } else {
        pins->txPin = IO_TAG(NONE);
        pins->rxPin = IO_TAG(NONE);
    }
}

void uartClearIdleFlag(uartPort_t *s)
{
    UNUSED(s);
}

void uartConfigurePinSwap(uartPort_t *uartPort)
{
    UNUSED(uartPort);
}

static uartPort_t *serialUART(UARTDevice_e device, uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    uartDevice_t *uart = uartHardwareMap[device];
    if (!uart) {
        return NULL;
    }

    uartPort_t *s = &uart->port;
    s->port.vTable = uartVTable;

    s->port.baudRate = baudRate;
    s->port.mode = mode;
    s->port.options = options;

    s->port.rxBuffer = uart->rxBuffer;
    s->port.txBuffer = uart->txBuffer;
    s->port.rxBufferSize = sizeof(uart->rxBuffer);
    s->port.txBufferSize = sizeof(uart->txBuffer);

    s->USARTx = uart->dev;

    RCC_ClockCmd(uart->rcc, ENABLE);
    NVIC_SetPriority(uart->irq, uart->irqPriority);

    return s;
}

serialPort_t *uartOpen(UART_TypeDef *USARTx, serialReceiveCallbackPtr rxCallback, void *rxCallbackData, uint32_t baudRate, portMode_t mode, portOptions_t options)
{
    uartPort_t *s = NULL;

    if (false) {
#ifdef USE_UART1
    } else if (USARTx == UART1) {
        s = serialUART1(baudRate, mode, options);
#endif
#ifdef USE_UART2
    } else if (USARTx == UART2) {
        s = serialUART2(baudRate, mode, options);
#endif
#ifdef USE_UART3
    } else if (USARTx == UART3) {
        s = serialUART3(baudRate, mode, options);
#endif
#ifdef USE_UART4
    } else if (USARTx == UART4) {
        s = serialUART4(baudRate, mode, options);
#endif
#ifdef USE_UART5
    } else if (USARTx == UART5) {
        s = serialUART5(baudRate, mode, options);
#endif
#ifdef USE_UART6
    } else if (USARTx == UART6) {
        s = serialUART6(baudRate, mode, options);
#endif
    } else {
        return NULL;
    }

    if (!s) {
        return NULL;
    }

    s->port.rxBufferHead = s->port.rxBufferTail = 0;
    s->port.txBufferHead = s->port.txBufferTail = 0;
    s->port.rxCallback = rxCallback;
    s->port.rxCallbackData = rxCallbackData;
    s->port.mode = mode;
    s->port.baudRate = baudRate;
    s->port.options = options;

    if (!uartReconfigure(s)) {
        uartDevice_t *uart = uartFindDevice(s);
        if (uart) {
            RCC_ClockCmd(uart->rcc, DISABLE);
        }
        return NULL;
    }

    return (serialPort_t *)s;
}

void uartSetBaudRate(serialPort_t *instance, uint32_t baudRate)
{
    uartPort_t *uartPort = (uartPort_t *)instance;
    const uint32_t prevBaudRate = uartPort->port.baudRate;
    uartPort->port.baudRate = baudRate;
    if (!uartReconfigure(uartPort)) {
        uartPort->port.baudRate = prevBaudRate;
        (void)uartReconfigure(uartPort);
    }
}

void uartSetMode(serialPort_t *instance, portMode_t mode)
{
    uartPort_t *uartPort = (uartPort_t *)instance;
    const portMode_t prevMode = uartPort->port.mode;
    uartPort->port.mode = mode;
    if (!uartReconfigure(uartPort)) {
        uartPort->port.mode = prevMode;
        (void)uartReconfigure(uartPort);
    }
}

void uartSetOptions(serialPort_t *instance, portOptions_t options)
{
    uartPort_t *uartPort = (uartPort_t *)instance;
    const portOptions_t prevOptions = uartPort->port.options;
    uartPort->port.options = options;
    if (!uartReconfigure(uartPort)) {
        uartPort->port.options = prevOptions;
        (void)uartReconfigure(uartPort);
    }
}

uint32_t uartTotalRxBytesWaiting(const serialPort_t *instance)
{
    const uartPort_t *s = (const uartPort_t *)instance;

    if (s->port.rxBufferHead >= s->port.rxBufferTail) {
        return s->port.rxBufferHead - s->port.rxBufferTail;
    }
    return s->port.rxBufferSize + s->port.rxBufferHead - s->port.rxBufferTail;
}

uint32_t uartTotalTxBytesFree(const serialPort_t *instance)
{
    const uartPort_t *s = (const uartPort_t *)instance;
    uint32_t bytesUsed;

    if (s->port.txBufferHead >= s->port.txBufferTail) {
        bytesUsed = s->port.txBufferHead - s->port.txBufferTail;
    } else {
        bytesUsed = s->port.txBufferSize + s->port.txBufferHead - s->port.txBufferTail;
    }

    return (s->port.txBufferSize - 1) - bytesUsed;
}

bool isUartTransmitBufferEmpty(const serialPort_t *instance)
{
    const uartPort_t *s = (const uartPort_t *)instance;
    return s->port.txBufferTail == s->port.txBufferHead;
}

uint8_t uartRead(serialPort_t *instance)
{
    uartPort_t *s = (uartPort_t *)instance;
    uint8_t ch = s->port.rxBuffer[s->port.rxBufferTail];

    if (s->port.rxBufferTail + 1 >= s->port.rxBufferSize) {
        s->port.rxBufferTail = 0;
    } else {
        s->port.rxBufferTail++;
    }

    return ch;
}

void uartWrite(serialPort_t *instance, uint8_t ch)
{
    uartPort_t *s = (uartPort_t *)instance;
    s->port.txBuffer[s->port.txBufferHead] = ch;

    if (s->port.txBufferHead + 1 >= s->port.txBufferSize) {
        s->port.txBufferHead = 0;
    } else {
        s->port.txBufferHead++;
    }

    LL_UART_EnableIT_TXE(s->USARTx);
}

const struct serialPortVTable uartVTable[] = {
    {
        .serialWrite = uartWrite,
        .serialTotalRxWaiting = uartTotalRxBytesWaiting,
        .serialTotalTxFree = uartTotalTxBytesFree,
        .serialRead = uartRead,
        .serialSetBaudRate = uartSetBaudRate,
        .isSerialTransmitBufferEmpty = isUartTransmitBufferEmpty,
        .setMode = uartSetMode,
        .setOptions = uartSetOptions,
        .isConnected = NULL,
        .writeBuf = NULL,
        .beginWrite = NULL,
        .endWrite = NULL,
        .isIdle = NULL,
    }
};

#define UART_PORT_FUNCTIONS(n, handler)                                                         \
uartPort_t *serialUART ## n(uint32_t baudRate, portMode_t mode, portOptions_t options)          \
{                                                                                               \
    return serialUART(UARTDEV_ ## n, baudRate, mode, options);                                  \
}                                                                                               \
void handler(void);                                                                             \
FAST_CODE void handler(void)                                                                    \
{                                                                                               \
    uartIrqHandler(&uart ## n);                                                                 \
}

#ifdef USE_UART1
UART_PORT_FUNCTIONS(1, USART1_IRQHandler)
#endif
#ifdef USE_UART2
UART_PORT_FUNCTIONS(2, USART2_IRQHandler)
#endif
#ifdef USE_UART3
UART_PORT_FUNCTIONS(3, USART3_IRQHandler)
#endif
#ifdef USE_UART4
UART_PORT_FUNCTIONS(4, UART4_IRQHandler)
#endif
#ifdef USE_UART5
UART_PORT_FUNCTIONS(5, UART5_IRQHandler)
#endif
#ifdef USE_UART6
UART_PORT_FUNCTIONS(6, USART6_IRQHandler)
#endif
