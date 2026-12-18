/*
 * This file is part of INAV.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
*****************************************************************************
**
**  File        : um324xf_flash.ld
**
**  Abstract    : Linker script for Unicmicro UM324xF (UM3241F / UM3247F):
**                512 KB internal Flash in 8 KB pages, 512 KB in-package
**                QSPI Flash, 128 KB SRAM1 + 32 KB SRAM2 + 32 KB SRAM3.
**
**                Images link at the 0x08000000 alias of internal Flash.
**                Cold code executes in place from the QSPI Flash through its
**                code-area alias 0x00080000 (qspi_xip_um324xf.c), loaded at
**                its AHB window 0x38000000 in the Intel HEX output alongside
**                the CODERAM (.tcm_code) load image.
**
**                0-wait-state SRAM1 is split into 96 KB RAM (relocated ISR
**                vector table, FASTRAM, .bss, and CPU stack) and 32 KB
**                CODERAM (FAST_CODE / .tcm_code).
**                SRAM2 holds .data and cold CPU-accessible data (.sram2_bss:
**                PG backup copies and USB MSC directory); the CPU stack must
**                remain in SRAM1 per UM324xF hardware errata.
**                SRAM3 (streaming DMA SRAM) is dedicated to .DMA_RAM buffers
**                and is excluded from CPU startup initialization.
**
*****************************************************************************
*/

/*
0x08000000 to 0x0807BFFF 496 KB code and constants (pages 0..61)
0x0807C000 to 0x0807FFFF  16 KB configuration (pages 62, 63)
0x04004000 to 0x04007FFF  16 KB USB DFU bootloader (system memory)
0x00080000 to 0x000FFFFF 512 KB QSPI Flash, code-area alias (VMA / execute)
0x38000000 to 0x3807FFFF 512 KB QSPI Flash, AHB window (LMA / load address)
0x20000000 to 0x20017FFF  96 KB SRAM1 (VECTAB, FASTRAM, .bss, stack/heap)
0x20018000 to 0x2001FFFF  32 KB SRAM1 CODERAM (FAST_CODE / .tcm_code)
0x20020000 to 0x20027FFF  32 KB SRAM2 (.data, cold .sram2_bss)
0x20028000 to 0x2002FFFF  32 KB SRAM3 (streaming DMA buffers: .DMA_RAM)
*/

MEMORY
{
    FLASH (rx)                  : ORIGIN = 0x08000000, LENGTH = 496K
    FLASH_CONFIG (r)            : ORIGIN = 0x0807C000, LENGTH = 16K
    SYSTEM_MEMORY (rx)          : ORIGIN = 0x04004000, LENGTH = 16K
    QSPI_XIP (rx)               : ORIGIN = 0x00080000, LENGTH = 512K
    QSPI_LOAD (r)               : ORIGIN = 0x38000000, LENGTH = 512K
    RAM (xrw)                   : ORIGIN = 0x20000000, LENGTH = 96K
    CODERAM (xrw)               : ORIGIN = 0x20018000, LENGTH = 32K
    SRAM2 (xrw)                 : ORIGIN = 0x20020000, LENGTH = 32K
    SRAM3 (rw)                  : ORIGIN = 0x20028000, LENGTH = 32K
    MEMORY_B1 (rx)              : ORIGIN = 0x60000000, LENGTH = 0K
}

REGION_ALIAS("STACKRAM", RAM)
REGION_ALIAS("FASTRAM", RAM)
REGION_ALIAS("MOVABLE_FLASH", FLASH)

INCLUDE "um324xf_flash_split.ld"
