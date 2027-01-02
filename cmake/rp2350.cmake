include(cortex-m33)

set(PICO_SDK_DIR "${MAIN_LIB_DIR}/main/pico-sdk")
set(PICO_SDK_SRC_DIR "${PICO_SDK_DIR}/src")
set(TINYUSB_SRC_DIR "${PICO_SDK_DIR}/lib/tinyusb/src")
set(RP2350_STARTUP_DIR "${MAIN_SRC_DIR}/startup")
set(RP2350_LINKER_DIR "${MAIN_SRC_DIR}/target/link")

# CMSIS directories (shared with STM32/AT32)
set(RP2350_CMSIS_DIR "${MAIN_LIB_DIR}/main/CMSIS")
set(RP2350_CMSIS_INCLUDE_DIR "${RP2350_CMSIS_DIR}/Core/Include")
set(RP2350_CMSIS_DSP_DIR "${RP2350_CMSIS_DIR}/DSP")
set(RP2350_CMSIS_DSP_INCLUDE_DIR "${RP2350_CMSIS_DSP_DIR}/Include")

# NOTE: CMSIS DSP sources are NOT compiled for RP2350.
# The bundled CMSIS DSP (arm_math.h) predates ARMv8-M and conflicts with
# the newer CMSIS Core headers. DSP functions are stubbed in system_rp2350.c.
# The DSP include dir is still needed for arm_math.h type definitions.

# Sources to exclude from COMMON_SRC (same as SITL + additional STM32-specific)
main_sources(RP2350_COMMON_SRC_EXCLUDES
    drivers/system.c
    drivers/time.c
    drivers/timer.c
    drivers/rcc.c
    drivers/persistent.c
    drivers/io.c
    drivers/accgyro/accgyro_mpu.c
    drivers/display_ug2864hsweg01.c
    io/displayport_oled.c
    # LED strip: replaced by light_ws2811strip_rp2350.c (PWM slice + DMA)
    drivers/light_ws2811strip.c
    # I2C: replaced by bus_i2c_rp2350.c (Pico SDK blocking API; HAL version needs STM32 HAL)
    drivers/bus_i2c_hal.c
    # SPI: replaced by bus_spi_rp2350.c (Pico SDK blocking API; HAL/LL version needs STM32 HAL)
    drivers/bus_spi_hal_ll.c
)

# INAV platform-specific sources
main_sources(RP2350_SRC
    config/config_streamer_rp2350.c
    drivers/io_rp2350.c
    drivers/system_rp2350.c
    drivers/timer_rp2350.c
    drivers/serial_usb_vcp_rp2350.c
    drivers/serial_uart_rp2350.c
    drivers/uart_pio_rp2350.c
    drivers/pwm_output_rp2350.c
    drivers/adc_rp2350.c
    drivers/light_ws2811strip_rp2350.c
    drivers/bus_i2c_rp2350.c
    drivers/bus_spi_rp2350.c
    drivers/persistent_rp2350.c
    # USB mass storage mode, compiled in only with USE_USB_MSC
    drivers/usb_msc_rp2350.c
    # SD card over SPI and its FAT filesystem, compiled in only with USE_SDCARD
    drivers/sdcard/sdcard.c
    drivers/sdcard/sdcard_spi.c
    drivers/sdcard/sdcard_standard.c
    io/asyncfatfs/asyncfatfs.c
    io/asyncfatfs/fat_standard.c
)

# --- Pico SDK sources ---
set(PICO_SDK_SOURCES
    # Startup (SDK crt0 replaces our custom startup_rp2350.s)
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_crt0/crt0.S

    # Platform & runtime
    ${PICO_SDK_SRC_DIR}/rp2350/pico_platform/platform.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_platform_panic/panic.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_runtime/runtime.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_runtime_init/runtime_init.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_runtime_init/runtime_init_clocks.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_runtime_init/runtime_init_stack_guard.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_standard_binary_info/standard_binary_info.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_bootrom/bootrom.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_bootrom/bootrom_lock.c

    # Hardware drivers
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_gpio/gpio.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_clocks/clocks.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_pll/pll.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_xosc/xosc.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_ticks/ticks.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_timer/timer.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_watchdog/watchdog.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_irq/irq.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_irq/irq_handler_chain.S
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_sync/sync.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_sync_spin_lock/sync_spin_lock.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_vreg/vreg.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_xip_cache/xip_cache.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_uart/uart.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_pio/pio.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_adc/adc.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_dma/dma.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_i2c/i2c.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_spi/spi.c

    # Sync / time / util
    ${PICO_SDK_SRC_DIR}/common/hardware_claim/claim.c
    ${PICO_SDK_SRC_DIR}/common/pico_sync/mutex.c
    ${PICO_SDK_SRC_DIR}/common/pico_sync/lock_core.c
    ${PICO_SDK_SRC_DIR}/common/pico_sync/critical_section.c
    ${PICO_SDK_SRC_DIR}/common/pico_sync/sem.c
    ${PICO_SDK_SRC_DIR}/common/pico_time/time.c
    ${PICO_SDK_SRC_DIR}/common/pico_time/timeout_helper.c
    ${PICO_SDK_SRC_DIR}/common/pico_util/datetime.c
    ${PICO_SDK_SRC_DIR}/common/pico_util/pheap.c
    ${PICO_SDK_SRC_DIR}/common/pico_util/queue.c

    # C library interface / stdlib / atomic
    # NOTE: pico_malloc is excluded — it uses --wrap=malloc which conflicts with
    # INAV's existing allocation. newlib's malloc is used directly instead.
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_clib_interface/newlib_interface.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_stdlib/stdlib.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_atomic/atomic.c

    # stdio / printf / stdio_usb
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_stdio/stdio.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_printf/printf.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_stdio_usb/stdio_usb.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_stdio_usb/stdio_usb_descriptors.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_stdio_usb/reset_interface.c

    # Unique ID
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_unique_id/unique_id.c

    # Divider (compiler builtins)
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_divider/divider_compiler.c
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_divider/divider.c

    # Flash (needed for unique_id)
    ${PICO_SDK_SRC_DIR}/rp2_common/hardware_flash/flash.c
    ${PICO_SDK_SRC_DIR}/rp2_common/pico_flash/flash.c
)

# --- TinyUSB sources ---
set(TINYUSB_SOURCES
    ${TINYUSB_SRC_DIR}/tusb.c
    ${TINYUSB_SRC_DIR}/common/tusb_fifo.c
    ${TINYUSB_SRC_DIR}/device/usbd.c
    ${TINYUSB_SRC_DIR}/device/usbd_control.c
    ${TINYUSB_SRC_DIR}/class/cdc/cdc_device.c
    ${TINYUSB_SRC_DIR}/class/msc/msc_device.c
    ${TINYUSB_SRC_DIR}/portable/raspberrypi/rp2040/dcd_rp2040.c
    ${TINYUSB_SRC_DIR}/portable/raspberrypi/rp2040/rp2040_usb.c
)

# --- Pico SDK include directories ---
set(PICO_SDK_INCLUDE_DIRS
    # Common headers
    "${PICO_SDK_SRC_DIR}/common/pico_base_headers/include"
    "${PICO_SDK_SRC_DIR}/common/pico_binary_info/include"
    "${PICO_SDK_SRC_DIR}/common/pico_bit_ops_headers/include"
    "${PICO_SDK_SRC_DIR}/common/pico_stdlib_headers/include"
    "${PICO_SDK_SRC_DIR}/common/pico_sync/include"
    "${PICO_SDK_SRC_DIR}/common/pico_time/include"
    "${PICO_SDK_SRC_DIR}/common/pico_util/include"
    "${PICO_SDK_SRC_DIR}/common/pico_usb_reset_interface_headers/include"
    "${PICO_SDK_SRC_DIR}/common/hardware_claim/include"
    "${PICO_SDK_SRC_DIR}/common/boot_picobin_headers/include"
    "${PICO_SDK_SRC_DIR}/common/boot_picoboot_headers/include"
    "${PICO_SDK_SRC_DIR}/common/boot_uf2_headers/include"
    "${PICO_SDK_SRC_DIR}/common/pico_divider_headers/include"

    # RP2350-specific headers
    "${PICO_SDK_SRC_DIR}/rp2350/hardware_regs/include"
    "${PICO_SDK_SRC_DIR}/rp2350/hardware_structs/include"
    "${PICO_SDK_SRC_DIR}/rp2350/pico_platform/include"
    "${PICO_SDK_SRC_DIR}/rp2350/boot_stage2/include"

    # rp2_common hardware
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_base/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_gpio/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_clocks/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_irq/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_pll/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_sync/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_sync_spin_lock/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_ticks/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_timer/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_uart/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_resets/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_watchdog/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_xosc/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_vreg/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_xip_cache/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_divider/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_flash/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_boot_lock/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_exception/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_dma/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_spi/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_i2c/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_adc/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_pwm/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_pio/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/hardware_powman/include"

    # rp2_common pico libraries
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_platform_compiler/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_platform_panic/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_platform_sections/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_stdio/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_stdio_usb/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_printf/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_runtime/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_runtime_init/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_bootrom/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_unique_id/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_clib_interface/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_malloc/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_atomic/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_flash/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_float/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_double/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_int64_ops/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_mem_ops/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_multicore/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_rand/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_aon_timer/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/pico_time_adapter/include"
    "${PICO_SDK_SRC_DIR}/rp2_common/boot_bootrom_headers/include"

    # CMSIS
    "${PICO_SDK_SRC_DIR}/rp2_common/cmsis/include"

    # TinyUSB
    "${TINYUSB_SRC_DIR}"
    "${PICO_SDK_SRC_DIR}/rp2_common/tinyusb/include"
)

set(RP2350_DEFINITIONS
    RP2350
    SERVO_TESTER_UNSUPPORTED
    PICO_RP2350=1
    PICO_32BIT=1
    # Do NOT define PICO_RP2040 at all — even PICO_RP2040=0 counts as "defined"
    # for #ifdef/#elif defined() checks in the Pico SDK assembly (embedded_start_block.inc.S),
    # which would cause the IMAGE_DEF to declare RP2040 chip type instead of RP2350.
    PICO_CONFIG_HEADER=pico_sdk_config.h
    PICO_NO_FPGA_CHECK=1
    MCU_RAM_SIZE=520
    # Tell pico_stdio_usb that TinyUSB device mode is already linked by the application.
    # Without this, stdio_usb_init() would call tusb_init() a second time AND set up its
    # own low-priority IRQ + alarm to call tud_task(), racing with INAV's own 1ms timer.
    # The race corrupts TinyUSB internal state, causing USB CDC to drop after a few seconds.
    LIB_TINYUSB_DEVICE=1
    ${CORTEX_M33_DEFINITIONS}
)

set(RP2350_COMPILE_OPTIONS
    ${CORTEX_M33_COMMON_OPTIONS}
    -ffunction-sections
    -fdata-sections
    -fno-common
    -fno-builtin-memcpy
    -funsigned-char
)

set(RP2350_LINK_LIBRARIES
    -lm
    -lc
    -lnosys
)

set(RP2350_LINK_OPTIONS
    ${CORTEX_M33_COMMON_OPTIONS}
    -nostartfiles
    --specs=nano.specs
    -static
    -Wl,-gc-sections
    -Wl,-L${RP2350_LINKER_DIR}
    -Wl,--cref
    -Wl,--no-wchar-size-warning
    -Wl,--print-memory-usage
)

set(RP2350_INCLUDE_DIRS
    "${RP2350_CMSIS_INCLUDE_DIR}"
    "${RP2350_CMSIS_DSP_INCLUDE_DIR}"
    "${MAIN_SRC_DIR}/target"
    ${PICO_SDK_INCLUDE_DIRS}
)

# target_rp2350(<name> [VARIANT A|B] [FLASH_SIZE_KB <KiB>] [COMPILE_DEFINITIONS <def>...]
#               [<setup_firmware_target args>...])
#
#   VARIANT        RP2350 package: A = QFN-60, GPIO 0-29, ADC on GPIO 26-29 (default)
#                                  B = QFN-80, GPIO 0-47, ADC on GPIO 40-47
#   FLASH_SIZE_KB  size of the QSPI flash in KiB (default 4096). The last
#                  RP2350_CONFIG_SIZE_KB of it hold the settings.
#   COMPILE_DEFINITIONS  extra definitions that must be visible before
#                  target/common.h is read.
#                  USE_USB_MSC enables the CLI `msc` (SD card as a USB disk),
#                  the target also sets CFG_TUD_MSC in its tusb_config.h
set(RP2350_CONFIG_SIZE_KB 64)

# RUN_FROM_RAM (on by default) copies the code to SRAM at boot instead of
# executing it in place from the QSPI flash, where every miss of the 16 kB XIP
# cache costs a flash read.  The whole image does not fit in the 520 kB of
# SRAM, so the sources matching RP2350_RUN_FROM_RAM_FLASH_SRC_REGEX stay in
# flash: code that only runs on the ground, once at boot or at a low rate.
# All read-only data stays in flash as well.
# With RUN_FROM_RAM=0 only FAST_CODE runs from RAM.
# A file listed here must not hold small helpers that RAM code calls often
# (feature(), getters): every such call is a jump into XIP flash.  Check with
# `arm-none-eabi-nm <elf> | grep _veneer` after changing the list.
# A weak default and the strong definition that overrides it must not end up
# on different sides either: LTO inlines the weak default it sees and the
# strong one in a file built without LTO is dropped.  That is why all of
# TinyUSB is listed (usbd.c holds weak defaults of the dcd_*() functions in
# dcd_rp2040.c) - with only a part of it listed USB did not enumerate.
option(RUN_FROM_RAM "RP2350: run most of the code from RAM instead of XIP flash" ON)

# Matched against the full path of every source of the target
set(RP2350_RUN_FROM_RAM_FLASH_SRC_REGEX
    "/fc/cli\\.c$"
    "/fc/settings\\.c$"
    "/fc/fc_init\\.c$"
    "/fc/fc_msp\\.c$"
    "/fc/fc_mavlink\\.c$"
    "/mavlink/[^/]+\\.c$"
    "/config/config_eeprom\\.c$"
    "/config/config_streamer[^/]*\\.c$"
    "/sensors/initialisation\\.c$"
    "/cms/[^/]+\\.c$"
    "/io/osd[^/]*\\.c$"
    "/io/osd/[^/]+\\.c$"
    "/io/displayport_[^/]+\\.c$"
    "/io/frsky_osd\\.c$"
    "/io/serial_4way[^/]*\\.c$"
    "/io/rcdevice[^/]*\\.c$"
    "/drivers/usb_msc[^/]*\\.c$"
    "/drivers/rangefinder/[^/]+\\.c$"
    "/drivers/1-wire/ds2482\\.c$"
    "/tinyusb/src/.+\\.c$"
    "/drivers/serial_usb_vcp[^/]*\\.c$"
    "/io/vtx[^/]*\\.c$"
    "/io/ledstrip\\.c$"
    "/drivers/light_ws2811strip[^/]*\\.c$"
    "/programming/programming_task\\.c$"
    "/terrain/[^/]+\\.c$"
    "/navigation/navigation_geozone\\.c$"
)

# Warnings that only show up because the sources above are built without LTO,
# as "<source regex>=<option>".  Both are false positives:
#  - MAVLink char fields (STATUSTEXT text[50]) are not NUL terminated by design
#  - osdDrawPointGetGrid() sets gx/gy for every osdDrawPointType_e value
set(RP2350_RUN_FROM_RAM_FLASH_SRC_NOWARN
    "/mavlink/[^/]+\\.c$=-Wno-stringop-truncation"
    "/io/osd_common\\.c$=-Wno-maybe-uninitialized"
)

# Writes rp2350_flash_text.ld, the fragment rp2350_flash.ld includes to pick the
# code that executes from flash.  The sources that stay in flash are built
# without LTO: the linker script can select code by object file only, and LTO
# would merge them into anonymous partitions.
function(rp2350_setup_code_placement exe_target)
    set(fragment "${CMAKE_CURRENT_BINARY_DIR}/rp2350_flash_text.ld")
    if(RUN_FROM_RAM)
        set(content "/* Generated by cmake/rp2350.cmake (RUN_FROM_RAM=1): code kept in flash */\n")
        foreach(src ${ARGN})
            foreach(regex ${RP2350_RUN_FROM_RAM_FLASH_SRC_REGEX})
                if(src MATCHES "${regex}")
                    get_filename_component(src_name "${src}" NAME)
                    get_filename_component(src_dir "${src}" DIRECTORY)
                    get_filename_component(src_dir "${src_dir}" NAME)
                    string(APPEND content "*/${src_dir}/${src_name}.obj(.text .text*)\n")
                    set_property(SOURCE "${src}"
                        DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
                        APPEND PROPERTY COMPILE_OPTIONS "-fno-lto")
                    foreach(nowarn ${RP2350_RUN_FROM_RAM_FLASH_SRC_NOWARN})
                        string(REPLACE "=" ";" nowarn "${nowarn}")
                        list(GET nowarn 0 nowarn_regex)
                        list(GET nowarn 1 nowarn_option)
                        if(src MATCHES "${nowarn_regex}")
                            set_property(SOURCE "${src}"
                                DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
                                APPEND PROPERTY COMPILE_OPTIONS "${nowarn_option}")
                        endif()
                    endforeach()
                    break()
                endif()
            endforeach()
        endforeach()
    else()
        set(content "/* Generated by cmake/rp2350.cmake (RUN_FROM_RAM=0): all code executes from flash */\n*(.text .text*)\n")
    endif()
    file(GENERATE OUTPUT "${fragment}" CONTENT "${content}")
    set_property(TARGET ${exe_target} APPEND PROPERTY LINK_DEPENDS "${fragment}")
    target_link_options(${exe_target} PRIVATE "-Wl,-L${CMAKE_CURRENT_BINARY_DIR}")
endfunction()

function(target_rp2350 name)
    if(NOT arm-none-eabi STREQUAL TOOLCHAIN)
        return()
    endif()

    # pwm_output_rp2350.c has no tester path
    if(NOT SERVO_TESTER STREQUAL "OFF")
        set(refusal "${name}: no servo tester for the RP2350, not built with SERVO_TESTER=${SERVO_TESTER}")
        message("-- ${refusal}")
        add_custom_target(${name}
            COMMAND ${CMAKE_COMMAND} -E echo "${refusal}"
            COMMAND ${CMAKE_COMMAND} -E false
            VERBATIM)
        return()
    endif()

    cmake_parse_arguments(
        args
        # Boolean arguments
        ""
        # Single value arguments
        "VARIANT;FLASH_SIZE_KB"
        # Multi-value arguments
        "COMPILE_DEFINITIONS"
        # Start parsing after the known arguments
        ${ARGN}
    )

    if(NOT args_VARIANT)
        set(args_VARIANT A)
    endif()
    if(args_VARIANT STREQUAL "A")
        set(pico_rp2350a 1)
    elseif(args_VARIANT STREQUAL "B")
        set(pico_rp2350a 0)
    else()
        message(FATAL_ERROR "${name}: unknown RP2350 VARIANT '${args_VARIANT}', expected A or B")
    endif()

    if(NOT args_FLASH_SIZE_KB)
        set(args_FLASH_SIZE_KB 4096)
    endif()
    if(NOT args_FLASH_SIZE_KB GREATER RP2350_CONFIG_SIZE_KB)
        message(FATAL_ERROR "${name}: invalid FLASH_SIZE_KB '${args_FLASH_SIZE_KB}'")
    endif()
    math(EXPR flash_size_bytes "${args_FLASH_SIZE_KB} * 1024")
    math(EXPR config_size_bytes "${RP2350_CONFIG_SIZE_KB} * 1024")

    exclude(COMMON_SRC "${RP2350_COMMON_SRC_EXCLUDES}")

    set(target_sources)
    # Pico SDK startup (crt0.S) and SDK sources
    list(APPEND target_sources ${PICO_SDK_SOURCES})
    # TinyUSB sources
    list(APPEND target_sources ${TINYUSB_SOURCES})
    # Boot2 stage 2 bootloader
    list(APPEND target_sources
        ${RP2350_STARTUP_DIR}/boot2_rp2350.S
    )
    # INAV platform sources
    list(APPEND target_sources ${RP2350_SRC})
    # Target directory sources
    file(GLOB target_c_sources "${CMAKE_CURRENT_SOURCE_DIR}/*.c")
    file(GLOB target_h_sources "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
    list(APPEND target_sources ${target_c_sources} ${target_h_sources})

    set(target_definitions ${RP2350_DEFINITIONS} ${COMMON_COMPILE_DEFINITIONS})
    # The SDK derives the GPIO count, the ADC pins and the PIO gpio-base
    # support from PICO_RP2350A, so it has to match the soldered package.
    list(APPEND target_definitions
        "PICO_RP2350A=${pico_rp2350a}"
        "PICO_FLASH_SIZE_BYTES=${flash_size_bytes}"
        # target/common.h picks the feature set by it, in KiB
        "MCU_FLASH_SIZE=${args_FLASH_SIZE_KB}"
    )
    if(args_COMPILE_DEFINITIONS)
        list(APPEND target_definitions ${args_COMPILE_DEFINITIONS})
    endif()

    math(EXPR hse_value "12 * 1000000")
    list(APPEND target_definitions "HSE_VALUE=${hse_value}")

    if (MSP_UART)
        list(APPEND target_definitions "MSP_UART=${MSP_UART}")
    endif()

    string(TOLOWER ${PROJECT_NAME} lowercase_project_name)
    set(binary_name ${lowercase_project_name}${FIRMWARE_VARIANT}_${FIRMWARE_VERSION}_${name})
    if(DEFINED BUILD_SUFFIX AND NOT "" STREQUAL "${BUILD_SUFFIX}")
        set(binary_name "${binary_name}_${BUILD_SUFFIX}")
    endif()

    set(exe_target ${name}.elf)
    add_executable(${exe_target})
    target_sources(${exe_target} PRIVATE ${target_sources} ${COMMON_SRC})
    target_include_directories(${exe_target} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${RP2350_INCLUDE_DIRS}
    )
    target_compile_definitions(${exe_target} PRIVATE ${target_definitions})
    target_compile_options(${exe_target} PRIVATE ${RP2350_COMPILE_OPTIONS})

    # Suppress -Wdouble-promotion in the vendored Pico SDK printf.c: its
    # float formatting promotes float → double (e.g. "%f" handling), which
    # trips INAV's -Wdouble-promotion (from MAIN_COMPILE_OPTIONS) under CI's
    # WARNINGS_AS_ERRORS. We don't control this third-party file; mirror the
    # per-file suppression pattern used for vendor HAL sources (stm32f7.cmake).
    set_source_files_properties(
        "${PICO_SDK_SRC_DIR}/rp2_common/pico_printf/printf.c"
        DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        PROPERTIES COMPILE_OPTIONS "-Wno-double-promotion"
    )

    # Pico SDK requires C11 (static_assert). Override INAV's global C99 setting.
    set_target_properties(${exe_target} PROPERTIES C_STANDARD 11)

    if(WARNINGS_AS_ERRORS)
        target_compile_options(${exe_target} PRIVATE -Werror)
    endif()

    # RP2350 targets are built unoptimised by default (no -O flag) — same
    # release/debug split as STM32 (see stm32.cmake OPTIMIZATION -O2 under
    # IS_RELEASE_BUILD).  -O2 is required for LTO to drop unreferenced
    # sections (e.g. the always-compiled DroneCAN DSDL objects that no
    # RP2350 target references): at -O0 they are retained and the link
    # fails with undefined canardEncodeScalar/canardDecodeScalar.
    # Release-only fix: LTO is enabled for release builds only (see
    # setup_executable), so Debug (-O0, no LTO) never hits this — plain
    # --gc-sections already drops the unreferenced DSDL objects there.
    if (IS_RELEASE_BUILD)
        target_compile_options(${exe_target} PRIVATE -O2)
        target_link_options(${exe_target} PRIVATE -O2)
    endif()

    target_link_libraries(${exe_target} PRIVATE ${RP2350_LINK_LIBRARIES})
    target_link_options(${exe_target} PRIVATE ${RP2350_LINK_OPTIONS})

    # Linker script
    set(script_path ${RP2350_LINKER_DIR}/rp2350_flash.ld)
    if(NOT EXISTS ${script_path})
        message(FATAL_ERROR "linker script ${script_path} doesn't exist")
    endif()
    set_target_properties(${exe_target} PROPERTIES LINK_DEPENDS ${script_path})
    target_link_options(${exe_target} PRIVATE -T${script_path})
    rp2350_setup_code_placement(${exe_target} ${target_sources} ${COMMON_SRC})
    # The script is shared by all flash sizes; it lays out FLASH and
    # FLASH_CONFIG from these two symbols.
    target_link_options(${exe_target} PRIVATE
        "-Wl,--defsym=__rp2350_flash_size=${flash_size_bytes}"
        "-Wl,--defsym=__rp2350_config_size=${config_size_bytes}"
    )

    # Map file
    if(CMAKE_VERSION VERSION_LESS 3.15)
        set(map "$<TARGET_FILE:${exe_target}>.map")
    else()
        set(map "$<TARGET_FILE_DIR:${exe_target}>/$<TARGET_FILE_BASE_NAME:${exe_target}>.map")
    endif()
    target_link_options(${exe_target} PRIVATE "-Wl,-Map,${map}")

    # Generate .hex output
    set(hex_filename ${CMAKE_BINARY_DIR}/${binary_name}.hex)
    add_custom_target(${name} ALL
        cmake -E env PATH="$ENV{PATH}"
        ${CMAKE_OBJCOPY} -Oihex $<TARGET_FILE:${exe_target}> ${hex_filename}
        BYPRODUCTS ${hex_filename}
    )

    # Generate .bin output
    set(bin_filename ${CMAKE_BINARY_DIR}/${binary_name}.bin)
    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E env PATH="$ENV{PATH}"
            ${CMAKE_OBJCOPY} -Obinary $<TARGET_FILE:${exe_target}> ${bin_filename}
        BYPRODUCTS ${bin_filename}
        COMMENT "Generating ${binary_name}.bin"
    )

    # Generate .uf2 output (for BOOTSEL drag-and-drop flashing).
    # Best-effort, never fails the build: the .uf2 is a convenience artifact
    # for BOOTSEL drag-and-drop, while .hex/.bin are the primary deliverables
    # and are what CI uploads. RP2350_PICO builds inside a `ninja ci` slice
    # shared with other targets, so a hard failure here would drop that slice's
    # .hex uploads too. cmake/rp2350_uf2.cmake tries picotool first (correctly
    # handles the RP2350 IMAGE_DEF block), falls back to python3 + the in-tree
    # elf2uf2.py (byte-identical output for this image), skips when there is no
    # ELF/.bin to convert, and only warns if every path fails.
    find_program(PICOTOOL_EXECUTABLE picotool)
    find_program(PYTHON3_EXECUTABLE python3)
    set(uf2_filename ${CMAKE_BINARY_DIR}/${binary_name}.uf2)
    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            -DELF=$<TARGET_FILE:${exe_target}>
            -DBIN=${bin_filename}
            -DOUT=${uf2_filename}
            -DPICOTOOL=${PICOTOOL_EXECUTABLE}
            -DPYTHON3=${PYTHON3_EXECUTABLE}
            -P ${MAIN_DIR}/cmake/rp2350_uf2.cmake
        BYPRODUCTS ${uf2_filename}
        COMMENT "Generating ${binary_name}.uf2 (best-effort)"
    )

    setup_firmware_target(${exe_target} ${name} ${args_UNPARSED_ARGUMENTS})

    # clean_<target>
    add_clean_target(${name}
        EXECUTABLES ${exe_target}
        FILES ${hex_filename} ${bin_filename} ${uf2_filename})
endfunction()
