/*
 * This file is part of INAV.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
*****************************************************************************
**
**  File        : um324xf_flash_split.ld
**
**  Abstract    : Output sections for Unicmicro UM324xF targets (memory
**                regions defined in um324xf_flash.ld).
**
*****************************************************************************
*/

ENTRY(Reset_Handler)

_Hot_Reboot_Flags_Size = 16;
_estack = ORIGIN(STACKRAM) + LENGTH(STACKRAM) - _Hot_Reboot_Flags_Size;

__config_start = ORIGIN(FLASH_CONFIG);
__config_end = ORIGIN(FLASH_CONFIG) + LENGTH(FLASH_CONFIG);

_Min_Heap_Size = 0x200;
_Min_Stack_Size = 0x2000;   /* 8 KB call + interrupt stack reservation */

SECTIONS
{
  _isr_vector_table_flash_base = LOADADDR(.isr_vector);
  PROVIDE (isr_vector_table_flash_base = _isr_vector_table_flash_base);

  .isr_vector :
  {
    . = ALIGN(4);
    PROVIDE (isr_vector_table_base = .);
    KEEP(*(.isr_vector))
    . = ALIGN(4);
    PROVIDE (isr_vector_table_end = .);
  } >FLASH

  .system_isr_vector (NOLOAD) :
  {
    . = ALIGN(4);
    PROVIDE (system_isr_vector_table_base = .);
    KEEP(*(.system_isr_vector))
    . = ALIGN(4);
  } >SYSTEM_MEMORY

  /*
    Cold code executed in place from the in-package QSPI Flash: linked to
    its code-area alias, loaded at its AHB window (see um324xf_flash.ld).
    The objects listed here are compiled with -fno-lto (UM324xF_QSPI_XIP_SRC
    in cmake/um324xf.cmake) so they can be matched by object name before .text.
  */
  .qspi_xip :
  {
    . = ALIGN(4);
    __qspi_xip_start = .;
    KEEP (*(.qspi_header))
    *(.qspi_text .qspi_text.*)
    INCLUDE "um324xf_qspi_xip_objects.ld"
    . = ALIGN(4);
    __qspi_xip_end = .;
  } >QSPI_XIP AT >QSPI_LOAD

  .text :
  {
    . = ALIGN(4);
    *(.text)
    *(.text*)
    *(.rodata)
    *(.rodata*)
    *(.glue_7)
    *(.glue_7t)
    *(.eh_frame)

    KEEP (*(.init))
    KEEP (*(.fini))

    . = ALIGN(4);
    _etext = .;
  } >FLASH

  /*
    Hot flight-loop code and high-rate ISR handlers execute from 0-wait-state
    CODERAM (top 32 KB of SRAM1). Their Flash load image follows .qspi_xip in
    the 512 KB QSPI Flash and is copied by initialiseMemorySections() right
    after qspiXipInit().
  */
  tcm_code = LOADADDR(.tcm_code);
  .tcm_code :
  {
    . = ALIGN(4);
    tcm_code_start = .;
    *(.tcm_code)
    *(.tcm_code*)
    . = ALIGN(4);
    tcm_code_end = .;
  } >CODERAM AT >QSPI_LOAD

  __qspi_load_end = LOADADDR(.tcm_code) + SIZEOF(.tcm_code);

  ASSERT(ADDR(.qspi_xip) - ORIGIN(QSPI_XIP) == LOADADDR(.qspi_xip) - ORIGIN(QSPI_LOAD),
         "UM324xF: QSPI execution/load alias offsets differ")
  ASSERT(SIZEOF(.tcm_code) == 0 || LOADADDR(.tcm_code) >= LOADADDR(.qspi_xip) + SIZEOF(.qspi_xip),
         "UM324xF: QSPI XIP and CODERAM load images overlap")
  ASSERT(__qspi_load_end <= ORIGIN(QSPI_LOAD) + LENGTH(QSPI_LOAD),
         "UM324xF: QSPI load images exceed physical 512 KB QSPI Flash")

  .ARM.extab   : { *(.ARM.extab* .gnu.linkonce.armextab.*) } >FLASH
  .ARM : {
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
  } >MOVABLE_FLASH

  .busdev_registry :
  {
    PROVIDE_HIDDEN (__busdev_registry_start = .);
    KEEP (*(.busdev_registry))
    KEEP (*(SORT(.busdev_registry.*)))
    PROVIDE_HIDDEN (__busdev_registry_end = .);
  } >MOVABLE_FLASH
  .preinit_array :
  {
    PROVIDE_HIDDEN (__preinit_array_start = .);
    KEEP (*(.preinit_array*))
    PROVIDE_HIDDEN (__preinit_array_end = .);
  } >MOVABLE_FLASH
  .init_array :
  {
    PROVIDE_HIDDEN (__init_array_start = .);
    KEEP (*(SORT(.init_array.*)))
    KEEP (*(.init_array*))
    PROVIDE_HIDDEN (__init_array_end = .);
  } >MOVABLE_FLASH
  .fini_array :
  {
    PROVIDE_HIDDEN (__fini_array_start = .);
    KEEP (*(.fini_array*))
    KEEP (*(SORT(.fini_array.*)))
    PROVIDE_HIDDEN (__fini_array_end = .);
  } >MOVABLE_FLASH
  .pg_registry :
  {
    PROVIDE_HIDDEN (__pg_registry_start = .);
    KEEP (*(.pg_registry))
    KEEP (*(SORT(.pg_registry.*)))
    PROVIDE_HIDDEN (__pg_registry_end = .);
  } >MOVABLE_FLASH
  .pg_resetdata :
  {
    PROVIDE_HIDDEN (__pg_resetdata_start = .);
    KEEP (*(.pg_resetdata))
    PROVIDE_HIDDEN (__pg_resetdata_end = .);
    . = ALIGN(8);
  } >FLASH

  /* 0-wait-state SRAM1 slot for the relocated interrupt vector table (135 entries -> 1024-byte VTOR alignment) */
  .ram_isr_vector (NOLOAD) :
  {
    . = ALIGN(1024);
    _ram_isr_vector_start = .;
    . = . + (isr_vector_table_end - isr_vector_table_base);
    . = ALIGN(4);
    _ram_isr_vector_end = .;
  } >RAM

  _sfastram_idata = LOADADDR(.fastram_data);

  /* FASTRAM (0-wait-state SRAM1): initialized hot data, copied by Reset_Handler */
  .fastram_data :
  {
    . = ALIGN(4);
    _sfastram_data = .;
    *(.fastram_data)
    *(.fastram_data*)

    . = ALIGN(4);
    _efastram_data = .;
  } >FASTRAM AT> FLASH

  /* FASTRAM (0-wait-state SRAM1): zero-initialized hot data, cleared by Reset_Handler */
  . = ALIGN(4);
  .fastram_bss (NOLOAD) :
  {
    _sfastram_bss = .;
    __fastram_bss_start__ = _sfastram_bss;
    *(.fastram_bss)
    *(SORT_BY_ALIGNMENT(.fastram_bss*))

    . = ALIGN(4);
    _efastram_bss = .;
    __fastram_bss_end__ = _efastram_bss;
  } >FASTRAM

  . = ALIGN(4);
  .bss (NOLOAD) :
  {
    _sbss = .;
    __bss_start__ = _sbss;
    *(.bss)
    *(SORT_BY_ALIGNMENT(.bss*))
    *(COMMON)

    . = ALIGN(4);
    _ebss = .;
    __bss_end__ = _ebss;
  } >RAM

  .persistent_data (NOLOAD) :
  {
    __persistent_data_start__ = .;
    *(.persistent_data)
    . = ALIGN(4);
    __persistent_data_end__ = .;
  } >RAM

  _sidata = LOADADDR(.data);

  /* SRAM2 (32 KB): initialized data and cold CPU-accessible .sram2_bss */
  .data :
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data)
    *(.data*)

    . = ALIGN(4);
    _edata = .;
  } >SRAM2 AT> MOVABLE_FLASH

  . = ALIGN(4);
  .sram2_bss (NOLOAD) :
  {
    _ssram2_bss = .;
    __sram2_bss_start__ = _ssram2_bss;
    *(.sram2_bss)
    *(SORT_BY_ALIGNMENT(.sram2_bss*))

    . = ALIGN(4);
    _esram2_bss = .;
    __sram2_bss_end__ = _esram2_bss;
  } >SRAM2

  /* SRAM3 (32 KB streaming DMA SRAM): pure DMA buffers, excluded from CPU startup zeroing */
  .DMA_RAM (NOLOAD) :
  {
    . = ALIGN(32);
    __dmaram_start__ = .;
    KEEP(*(.DMA_RAM))
    *(.DMA_RAM*)
    . = ALIGN(32);
    __dmaram_end__ = .;
  } >SRAM3

  /* Stack and heap reservation at top of STACKRAM (painted by Reset_Handler) */
  _heap_stack_end = ORIGIN(STACKRAM) + LENGTH(STACKRAM) - _Hot_Reboot_Flags_Size;
  _heap_stack_begin = _heap_stack_end - _Min_Stack_Size - _Min_Heap_Size;

  ASSERT(__persistent_data_end__ <= _heap_stack_begin, "UM324xF: static RAM overlaps the reserved stack/heap region - reduce .bss or free RAM headroom")

  . = _heap_stack_begin;
  ._user_heap_stack (NOLOAD) :
  {
    . = ALIGN(4);
    PROVIDE ( end = . );
    PROVIDE ( _end = . );
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(4);
  } >STACKRAM

  .memory_b1_text :
  {
    *(.mb1text)
    *(.mb1text*)
    *(.mb1rodata)
    *(.mb1rodata*)
  } >MEMORY_B1

  /DISCARD/ :
  {
    libc.a ( * )
    libm.a ( * )
    libgcc.a ( * )
  }

  .ARM.attributes 0 : { *(.ARM.attributes) }
}
