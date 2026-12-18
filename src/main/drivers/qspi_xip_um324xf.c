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
 * Execute-in-place setup for the UM324xF in-package 512 KB QSPI Flash (GT25Q40C).
 *
 * Objects listed in cmake/um324xf.cmake and link/um324xf_qspi_xip_objects.ld are
 * linked to the code-bus alias (0x00080000, cached via QSPICACHE) and loaded at
 * the AHB window (0x38000000) in the Intel HEX image.
 *
 * Memory-mapped reads use Quad Output Fast Read (0x6B, 8 dummy clocks) with
 * SYSCLK / 6 clock prescaler (48 MHz on UM3241F, 56 MHz on UM3247F); the read
 * capture delay is calibrated at boot against a 256-byte reference read
 * captured in single-line mode.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#include "um324xf_ll_qspi.h"

#include "drivers/qspi_xip_um324xf.h"

// Internal package routing to the co-packaged QSPI die (AF10)
#define QSPI_GPIO_D_PINS        (LL_GPIO_PIN_3 | LL_GPIO_PIN_4 | LL_GPIO_PIN_5 | LL_GPIO_PIN_6)  // CSN, DQ0..DQ2
#define QSPI_GPIO_E_PINS        (LL_GPIO_PIN_10 | LL_GPIO_PIN_15)                                // SCK, DQ3

#define CMD_READ_ID             0x9FU
#define CMD_READ_STATUS1        0x05U
#define CMD_READ_STATUS2        0x35U
#define CMD_VOLATILE_SR_ENABLE  0x50U
#define CMD_WRITE_STATUS        0x01U
#define CMD_QUAD_OUTPUT_READ    0x6BU
#define QUAD_READ_DUMMY         8U

#define STATUS1_WIP             0x01U
#define STATUS2_QE              0x02U

// Valid JEDEC capacity exponent range (2^16 = 64 KB .. 2^25 = 32 MB)
#define DENSITY_MIN             0x10U
#define DENSITY_MAX             0x19U

#define XIP_BAUDRATE            LL_QSPI_BAUDRATEPRESCALER_DIV6
// Keep CS deselect time tSHSL >= 50 ns at /6 up to 336 MHz (1 sclk + 12 ref_clk = 53.6 ns)
#define XIP_CS_DEASSERT_DELAY   11U
#define CALIBRATION_BYTES       256U

#define QSPI_IMAGE_MAGIC        0x50495851U   // "QXIP"

typedef struct qspiImageHeader_s {
    uint32_t magic;
    uint32_t xipEnd;
    uint32_t loadEnd;
} qspiImageHeader_t;

extern uint8_t __qspi_xip_start;
extern uint8_t __qspi_xip_end;
extern uint8_t __qspi_load_end;

static const qspiImageHeader_t qspiImageHeader __attribute__((section(".qspi_header"), used)) = {
    .magic   = QSPI_IMAGE_MAGIC,
    .xipEnd  = (uint32_t)&__qspi_xip_end,
    .loadEnd = (uint32_t)&__qspi_load_end,
};

static void qspiWaitIdle(void)
{
    while (!LL_QSPI_IsActiveFlag_IDLE(QSPI));
    // IDLE asserts a few cycles before the controller accepts new register writes
    for (int i = 0; i < 8; i++) {
        __NOP();
    }
}

static void qspiInit(const LL_QSPI_InitTypeDef *init)
{
    qspiWaitIdle();
    LL_QSPI_Init(QSPI, init);
    LL_QSPI_Enable(QSPI);
    qspiWaitIdle();
}

static void qspiCommand(uint32_t opcode, uint32_t phases, uint32_t dataSize, uint32_t writeData)
{
    while (LL_QSPI_IsActiveFlag_CMDBUSY(QSPI));
    if (phases & QSPI_FCR_WR_EN) {
        LL_QSPI_SetCommandWriteDataLow(QSPI, writeData);
    }
    LL_QSPI_ConfigCommand(QSPI, opcode, phases, 0, 0, dataSize);
    while (LL_QSPI_IsActiveFlag_CMDBUSY(QSPI));
}

static uint32_t qspiReadRegister(uint32_t opcode, uint32_t dataSize)
{
    qspiCommand(opcode, QSPI_FCR_RD_EN, dataSize, 0);
    return LL_QSPI_GetCommandReadDataLow(QSPI);
}

static void qspiEnableQuad(void)
{
    const uint32_t status1 = qspiReadRegister(CMD_READ_STATUS1, LL_QSPI_COMMAND_READ_1BYTE) & 0xFFU;
    const uint32_t status2 = qspiReadRegister(CMD_READ_STATUS2, LL_QSPI_COMMAND_READ_1BYTE) & 0xFFU;

    if (status2 & STATUS2_QE) {
        return;
    }

    // Use volatile status write (0x50) to avoid non-volatile status register wear
    qspiCommand(CMD_VOLATILE_SR_ENABLE, 0, 0, 0);
    qspiCommand(CMD_WRITE_STATUS, QSPI_FCR_WR_EN, LL_QSPI_COMMAND_WRITE_2BYTES,
                status1 | ((status2 | STATUS2_QE) << 8));
    while (qspiReadRegister(CMD_READ_STATUS1, LL_QSPI_COMMAND_READ_1BYTE) & STATUS1_WIP);
}

static void qspiSetReadCaptureDelay(uint32_t delay)
{
    qspiWaitIdle();
    LL_QSPI_DisableDirectAccess(QSPI);
    qspiWaitIdle();
    LL_QSPI_Disable(QSPI);
    LL_QSPI_SetReadCaptureDelay(QSPI, delay);
    LL_QSPI_Enable(QSPI);
    LL_QSPI_EnableDirectAccess(QSPI);
    qspiWaitIdle();
}

static bool qspiCalibrateReadDelay(const uint8_t *reference, uint32_t length)
{
    const uint8_t *image = (const uint8_t *)LL_QSPI_MEMORY_BASE;
    uint32_t bestStart = 0;
    uint32_t bestLength = 0;
    uint32_t runStart = 0;
    uint32_t runLength = 0;

    for (uint32_t delay = 0; delay <= LL_QSPI_READ_CAPTURE_DELAY_MAX; delay++) {
        qspiSetReadCaptureDelay(delay);
        if (memcmp(image, reference, length) == 0) {
            if (runLength == 0) {
                runStart = delay;
            }
            runLength++;
            if (runLength > bestLength) {
                bestStart = runStart;
                bestLength = runLength;
            }
        } else {
            runLength = 0;
        }
    }

    if (bestLength == 0) {
        return false;
    }

    qspiSetReadCaptureDelay(bestStart + (bestLength - 1) / 2);
    return true;
}

bool qspiXipInit(void)
{
    LL_GPIO_InitTypeDef gpio = {
        .Mode      = LL_GPIO_MODE_ALTERNATE,
        .Speed     = LL_GPIO_SPEED_HIGH,
        .Drive     = LL_GPIO_DRIVE_12MA,
        .Pull      = LL_GPIO_PULL_UP,
        .InputType = LL_GPIO_INPUT_SCHMITT,
        .Alternate = LL_GPIO_AF_10,
    };
    LL_QSPI_InitTypeDef qspi;

    LL_AHB_EnableClock(LL_AHB_PERIPH_QSPI);
    LL_AHB_ReleaseReset(LL_AHB_PERIPH_QSPI);
    LL_AHB1_EnableClock(LL_AHB1_PERIPH_GPIOD | LL_AHB1_PERIPH_GPIOE);
    LL_AHB1_ReleaseReset(LL_AHB1_PERIPH_GPIOD | LL_AHB1_PERIPH_GPIOE);

    gpio.Pin = QSPI_GPIO_D_PINS;
    LL_GPIO_Init(GPIOD, &gpio);
    gpio.Pin = QSPI_GPIO_E_PINS;
    LL_GPIO_Init(GPIOE, &gpio);

    // Disable cache during image validation and capture-delay calibration
    LL_QSPI_DisableCache(QSPICACHE);

    LL_QSPI_StructInit(&qspi);
    qspiInit(&qspi);
    LL_QSPI_ClearFlag(QSPI, LL_QSPI_FLAG_ALL);

    const uint32_t density = (qspiReadRegister(CMD_READ_ID, LL_QSPI_COMMAND_READ_3BYTES) >> 16) & 0xFFU;
    if (density < DENSITY_MIN || density > DENSITY_MAX) {
        return false;
    }

    const qspiImageHeader_t *header = (const qspiImageHeader_t *)LL_QSPI_MEMORY_BASE;
    if (header->magic != QSPI_IMAGE_MAGIC ||
        header->xipEnd != (uint32_t)&__qspi_xip_end ||
        header->loadEnd != (uint32_t)&__qspi_load_end) {
        return false;
    }

    uint8_t reference[CALIBRATION_BYTES];
    const uint32_t imageLength = (uint32_t)(&__qspi_xip_end - &__qspi_xip_start);
    const uint32_t referenceLength = imageLength < sizeof(reference) ? imageLength : sizeof(reference);
    memcpy(reference, (const void *)LL_QSPI_MEMORY_BASE, referenceLength);

    qspiEnableQuad();

    LL_QSPI_StructInit(&qspi);
    qspi.ClockPrescaler          = XIP_BAUDRATE;
    qspi.ReadInstruction         = CMD_QUAD_OUTPUT_READ;
    qspi.ReadAddressMode         = LL_QSPI_READ_ADDRESS_1_LINE;
    qspi.ReadDataMode            = LL_QSPI_READ_DATA_4_LINES;
    qspi.ReadDummyCycles         = QUAD_READ_DUMMY;
    qspi.ChipSelectDeassertDelay = XIP_CS_DEASSERT_DELAY;
    qspiInit(&qspi);

    if (!qspiCalibrateReadDelay(reference, referenceLength)) {
        return false;
    }

    LL_QSPI_EnableCache(QSPICACHE);

    return true;
}
