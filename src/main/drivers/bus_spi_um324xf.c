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
 * UM324xF SPI master driver (8-entry TX/RX FIFOs, integer SPBRG divider 2..65535).
 * Frame format and baud-rate prescaler must only be modified while GCTL.EN == 0.
 * SPI1 sits on APB1 and SPI2..SPI4 sit on APB2; both buses run at HCLK.
 */

#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

#ifdef USE_SPI

#include "common/utils.h"
#include "drivers/bus_spi.h"
#include "drivers/exti.h"
#include "drivers/io.h"
#include "drivers/io_impl.h"
#include "drivers/rcc.h"
#include "drivers/time.h"

#ifndef SPI1_SCK_PIN
#define SPI1_NSS_PIN    PA4
#define SPI1_SCK_PIN    PA5
#define SPI1_MISO_PIN   PA6
#define SPI1_MOSI_PIN   PA7
#endif

#ifndef SPI2_SCK_PIN
#define SPI2_NSS_PIN    PB12
#define SPI2_SCK_PIN    PB13
#define SPI2_MISO_PIN   PB14
#define SPI2_MOSI_PIN   PB15
#endif

#ifndef SPI3_SCK_PIN
#define SPI3_NSS_PIN    PA15
#define SPI3_SCK_PIN    PC10
#define SPI3_MISO_PIN   PC11
#define SPI3_MOSI_PIN   PC12
#endif

#ifndef SPI4_SCK_PIN
#define SPI4_NSS_PIN    NONE
#define SPI4_SCK_PIN    PE3
#define SPI4_MISO_PIN   PE5
#define SPI4_MOSI_PIN   PE6
#endif

#ifndef SPI1_NSS_PIN
#define SPI1_NSS_PIN NONE
#endif
#ifndef SPI2_NSS_PIN
#define SPI2_NSS_PIN NONE
#endif
#ifndef SPI3_NSS_PIN
#define SPI3_NSS_PIN NONE
#endif
#ifndef SPI4_NSS_PIN
#define SPI4_NSS_PIN NONE
#endif

#ifndef SPI1_SCK_AF
#define SPI1_SCK_AF     5
#define SPI1_MISO_AF    5
#define SPI1_MOSI_AF    5
#endif
#ifndef SPI2_SCK_AF
#define SPI2_SCK_AF     5
#define SPI2_MISO_AF    5
#define SPI2_MOSI_AF    5
#endif
#ifndef SPI3_SCK_AF
#define SPI3_SCK_AF     6
#define SPI3_MISO_AF    6
#define SPI3_MOSI_AF    6
#endif
#ifndef SPI4_SCK_AF
#define SPI4_SCK_AF     6
#define SPI4_MISO_AF    6
#define SPI4_MOSI_AF    6
#endif

#define SPI_FIFO_DEPTH  8
#define SPI_TIMEOUT_US  10000

// SPBRG divisors for INITIALIZATION (~327 kHz), SLOW (1 MHz), STANDARD (~10.2 MHz),
// FAST (~19 MHz), and ULTRAFAST (24 MHz), matched to the MCU model's default PCLK.
#ifndef UM324XF_SPI_CLOCK_DIVISORS
#ifdef UM3247F
#define UM324XF_SPI_CLOCK_DIVISORS { 1027, 336, 33, 18, 14 } // 336 MHz PCLK
#else
#define UM324XF_SPI_CLOCK_DIVISORS { 880, 288, 28, 15, 12 }  // 288 MHz PCLK
#endif
#endif

static const uint32_t spiDivisorMap[] = UM324XF_SPI_CLOCK_DIVISORS;
STATIC_ASSERT(ARRAYLEN(spiDivisorMap) == SPI_CLOCK_ULTRAFAST + 1, um324xf_spi_divisor_count);

static spiDevice_t spiHardwareMap[] = {
#ifdef USE_SPI_DEVICE_1
    { .dev = SPI1, .nss = IO_TAG(SPI1_NSS_PIN), .sck = IO_TAG(SPI1_SCK_PIN), .miso = IO_TAG(SPI1_MISO_PIN), .mosi = IO_TAG(SPI1_MOSI_PIN), .rcc = RCC_APB1(SPI1), .sckAF = SPI1_SCK_AF, .misoAF = SPI1_MISO_AF, .mosiAF = SPI1_MOSI_AF, .divisorMap = spiDivisorMap },
#else
    { .dev = NULL },
#endif
#ifdef USE_SPI_DEVICE_2
    { .dev = SPI2, .nss = IO_TAG(SPI2_NSS_PIN), .sck = IO_TAG(SPI2_SCK_PIN), .miso = IO_TAG(SPI2_MISO_PIN), .mosi = IO_TAG(SPI2_MOSI_PIN), .rcc = RCC_APB2(SPI2), .sckAF = SPI2_SCK_AF, .misoAF = SPI2_MISO_AF, .mosiAF = SPI2_MOSI_AF, .divisorMap = spiDivisorMap },
#else
    { .dev = NULL },
#endif
#ifdef USE_SPI_DEVICE_3
    { .dev = SPI3, .nss = IO_TAG(SPI3_NSS_PIN), .sck = IO_TAG(SPI3_SCK_PIN), .miso = IO_TAG(SPI3_MISO_PIN), .mosi = IO_TAG(SPI3_MOSI_PIN), .rcc = RCC_APB2(SPI3), .sckAF = SPI3_SCK_AF, .misoAF = SPI3_MISO_AF, .mosiAF = SPI3_MOSI_AF, .divisorMap = spiDivisorMap },
#else
    { .dev = NULL },
#endif
#ifdef USE_SPI_DEVICE_4
    { .dev = SPI4, .nss = IO_TAG(SPI4_NSS_PIN), .sck = IO_TAG(SPI4_SCK_PIN), .miso = IO_TAG(SPI4_MISO_PIN), .mosi = IO_TAG(SPI4_MOSI_PIN), .rcc = RCC_APB2(SPI4), .sckAF = SPI4_SCK_AF, .misoAF = SPI4_MISO_AF, .mosiAF = SPI4_MOSI_AF, .divisorMap = spiDivisorMap },
#else
    { .dev = NULL },
#endif
};

static void spiStart(SPI_TypeDef *instance)
{
    LL_SPI_Enable(instance);
    LL_SPI_EnableTransmitter(instance);
    LL_SPI_EnableReceiver(instance);
}

static void spiStop(SPI_TypeDef *instance)
{
    LL_SPI_DisableReceiver(instance);
    LL_SPI_DisableTransmitter(instance);
    LL_SPI_Disable(instance);
}

SPIDevice spiDeviceByInstance(SPI_TypeDef *instance)
{
    if (instance == SPI1) {
        return SPIDEV_1;
    }
    if (instance == SPI2) {
        return SPIDEV_2;
    }
    if (instance == SPI3) {
        return SPIDEV_3;
    }
    if (instance == SPI4) {
        return SPIDEV_4;
    }
    return SPIINVALID;
}

bool spiInitDevice(SPIDevice device, bool leadingEdge)
{
    spiDevice_t *spi = &spiHardwareMap[device];

    if (!spi->dev) {
        return false;
    }

    if (spi->initDone) {
        return true;
    }

    RCC_ClockCmd(spi->rcc, ENABLE);
    RCC_ResetCmd(spi->rcc, ENABLE);
    RCC_ResetCmd(spi->rcc, DISABLE);

    IOInit(IOGetByTag(spi->sck),  OWNER_SPI, RESOURCE_SPI_SCK,  device + 1);
    IOInit(IOGetByTag(spi->miso), OWNER_SPI, RESOURCE_SPI_MISO, device + 1);
    IOInit(IOGetByTag(spi->mosi), OWNER_SPI, RESOURCE_SPI_MOSI, device + 1);

    IOConfigGPIOAF(IOGetByTag(spi->sck),  SPI_IO_AF_SCK_CFG, spi->sckAF);
    IOConfigGPIOAF(IOGetByTag(spi->miso), SPI_IO_AF_MISO_CFG, spi->misoAF);
    IOConfigGPIOAF(IOGetByTag(spi->mosi), SPI_IO_AF_CFG, spi->mosiAF);

    if (spi->nss) {
        IOInit(IOGetByTag(spi->nss), OWNER_SPI, RESOURCE_SPI_CS, device + 1);
        IOConfigGPIO(IOGetByTag(spi->nss), SPI_IO_CS_CFG);
    }

    LL_SPI_InitTypeDef init;
    LL_SPI_StructInit(&init);
    init.Mode = LL_SPI_MODE_MASTER;
    init.TransferDirection = LL_SPI_FULL_DUPLEX;
    init.DataWidth = LL_SPI_DATAWIDTH_8BIT;
    init.Standard = LL_SPI_STANDARD_MOTOROLA;
    if (leadingEdge) {
        init.ClockPolarity = LL_SPI_POLARITY_LOW;
        init.ClockPhase = LL_SPI_PHASE_1EDGE;
    } else {
        init.ClockPolarity = LL_SPI_POLARITY_HIGH;
        init.ClockPhase = LL_SPI_PHASE_2EDGE;
    }
    init.BitOrder = LL_SPI_MSB_FIRST;
    init.NSS = LL_SPI_NSS_SOFT;
    init.BaudRate = 0;
    init.TransmitFIFOThreshold = LL_SPI_TX_FIFO_TH_1;
    init.ReceiveFIFOThreshold = LL_SPI_RX_FIFO_TH_1;
    init.TransmitStitch = LL_SPI_STITCH_DISABLE;
    init.ReceiveStitch = LL_SPI_STITCH_DISABLE;
    init.SlaveTransmitEdge = LL_SPI_SLAVE_TX_EDGE_SCLK;
    init.MasterReceiveEdge = LL_SPI_MASTER_RX_EDGE_NORMAL;

    spiStop(spi->dev);
    (void)LL_SPI_Init(spi->dev, &init);
    LL_SPI_SetBaudRatePrescaler(spi->dev, spi->divisorMap[SPI_CLOCK_INITIALIZATON]);

    LL_SPI_SetSlaveSelectOutput(spi->dev, LL_SPI_SLAVE_SELECT_NONE);
    LL_SPI_ClearFlag_ALL(spi->dev);

    spiStart(spi->dev);

    if (spi->nss) {
        IOHi(IOGetByTag(spi->nss));
    }

    spi->initDone = true;
    return true;
}

static uint32_t spiTimeoutUserCallback(SPI_TypeDef *instance)
{
    SPIDevice device = spiDeviceByInstance(instance);
    if (device == SPIINVALID) {
        return (uint32_t)-1;
    }
    spiHardwareMap[device].errorCount++;
    return spiHardwareMap[device].errorCount;
}

// Keep TX at most SPI_FIFO_DEPTH bytes ahead of RX so the RX FIFO never overflows
static FAST_CODE bool spiReadWritePolled(SPI_TypeDef *instance, uint8_t *rxData, const uint8_t *txData, int len)
{
    int txRemaining = len;
    int rxRemaining = len;
    timeUs_t lastProgress = micros();

    while (rxRemaining) {
        while (txRemaining && (rxRemaining - txRemaining) < SPI_FIFO_DEPTH && !LL_SPI_IsActiveFlag_TXFULL(instance)) {
            LL_SPI_TransmitData8(instance, txData ? *txData++ : 0xFF);
            txRemaining--;
        }

        if (LL_SPI_IsActiveFlag_RXAVL(instance)) {
            const uint8_t b = LL_SPI_ReceiveData8(instance);
            if (rxData) {
                *rxData++ = b;
            }
            rxRemaining--;
            lastProgress = micros();
        } else if (cmpTimeUs(micros(), lastProgress) > SPI_TIMEOUT_US) {
            spiTimeoutUserCallback(instance);
            return false;
        }
    }

    return true;
}

uint8_t spiTransferByte(SPI_TypeDef *instance, uint8_t data)
{
    uint8_t rx;
    if (!spiReadWritePolled(instance, &rx, &data, 1)) {
        return 0xFF;
    }
    return rx;
}

bool spiIsBusBusy(SPI_TypeDef *instance)
{
    return !LL_SPI_IsActiveFlag_TXEPT(instance);
}

bool spiTransfer(SPI_TypeDef *instance, uint8_t *rxData, const uint8_t *txData, int len)
{
    return spiReadWritePolled(instance, rxData, txData, len);
}

void spiSetSpeed(SPI_TypeDef *instance, SPIClockSpeed_e speed)
{
    SPIDevice device = spiDeviceByInstance(instance);
    if (device == SPIINVALID) {
        return;
    }

    spiStop(instance);
    LL_SPI_SetBaudRatePrescaler(instance, spiHardwareMap[device].divisorMap[speed]);
    spiStart(instance);
}

uint16_t spiGetErrorCounter(SPI_TypeDef *instance)
{
    SPIDevice device = spiDeviceByInstance(instance);
    if (device == SPIINVALID) {
        return 0;
    }
    return spiHardwareMap[device].errorCount;
}

void spiResetErrorCounter(SPI_TypeDef *instance)
{
    SPIDevice device = spiDeviceByInstance(instance);
    if (device != SPIINVALID) {
        spiHardwareMap[device].errorCount = 0;
    }
}

SPI_TypeDef *spiInstanceByDevice(SPIDevice device)
{
    return spiHardwareMap[device].dev;
}

#endif // USE_SPI
