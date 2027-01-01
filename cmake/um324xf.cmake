# Unicmicro UM324xF (UM3241F at 288 MHz / UM3247F at 336 MHz, Cortex-M4F,
# 512 KB internal Flash + 512 KB in-package QSPI Flash,
# 128 KB SRAM1 + 32 KB SRAM2 + 32 KB SRAM3).

include(cortex-m4f)

set(UM324xF_LIB_DIR "${MAIN_LIB_DIR}/main/UM324xF")
set(UM324xF_LL_DIR "${UM324xF_LIB_DIR}/Drivers/UM324xF_LL_Driver")
set(UM324xF_CMSIS_DEVICE_DIR "${UM324xF_LIB_DIR}/Drivers/CMSIS/Device/UM/UM324xF")
set(UM324xF_USB_DIR "${UM324xF_LIB_DIR}/Middlewares/UM/CherryUSB-1.6.0")

set(UM324xF_LL_SRC
    um324xf_ll_adc.c
    um324xf_ll_can.c
    um324xf_ll_dma.c
    um324xf_ll_efc.c
    um324xf_ll_exti.c
    um324xf_ll_gpio.c
    um324xf_ll_i2c.c
    um324xf_ll_opa.c
    um324xf_ll_pmu.c
    um324xf_ll_qspi.c
    um324xf_ll_rcm.c
    um324xf_ll_rtc.c
    um324xf_ll_spi.c
    um324xf_ll_tim.c
    um324xf_ll_uart.c
    um324xf_ll_usb.c
    um324xf_ll_utils.c
)
list(TRANSFORM UM324xF_LL_SRC PREPEND "${UM324xF_LL_DIR}/Src/")

main_sources(UM324xF_SRC
    config/config_streamer_um324xf.c
    config/config_streamer_ram.c
    config/config_streamer_extflash.c
    drivers/adc_um324xf.c
    drivers/bus_i2c_um324xf.c
    drivers/bus_spi_um324xf.c
    drivers/dma_um324xf.c
    drivers/dronecan/libcanard/canard_um324xf_driver.c
    drivers/qspi_xip_um324xf.c
    drivers/serial_uart_um324xf.c
    drivers/system_um324xf.c
    target/system_um324xf.c
    drivers/timer.c
    drivers/timer_impl_um324xf.c
    drivers/timer_um324xf.c
    drivers/uart_inverter.c
)

# Cold/non-realtime code executed in place from the in-package QSPI Flash.
# Keep synchronized with src/main/target/link/um324xf_qspi_xip_objects.ld:
# LTO merges functions across translation units into anonymous partitions,
# so objects placed into .qspi_xip by filename are compiled with -fno-lto.
main_sources(UM324xF_QSPI_XIP_SRC
    drivers/usb_msc_um324xf.c
    fc/cli.c
    fc/fc_mavlink.c
    fc/fc_msp.c
    fc/fc_msp_box.c
    fc/settings.c
    io/dashboard.c
    io/frsky_osd.c
    io/smartport_master.c
    io/vtx_ffpv24g.c
    io/vtx_smartaudio.c
    io/vtx_tramp.c
    msp/msp_serial.c
    navigation/navigation_declination_gen.c
    navigation/navigation_geozone.c
)
file(GLOB UM324xF_QSPI_XIP_GLOB
    "${MAIN_SRC_DIR}/cms/*.c"
    "${MAIN_SRC_DIR}/io/osd*.c"
    "${MAIN_SRC_DIR}/io/osd/*.c"
    "${MAIN_SRC_DIR}/io/rcdevice*.c"
    "${MAIN_SRC_DIR}/io/serial_4way*.c"
    "${MAIN_SRC_DIR}/mavlink/*.c"
    "${MAIN_SRC_DIR}/msc/*.c"
    "${MAIN_SRC_DIR}/telemetry/*.c"
)
list(APPEND UM324xF_QSPI_XIP_SRC
    ${UM324xF_QSPI_XIP_GLOB}
    "${UM324xF_USB_DIR}/class/msc/usbd_msc.c"
)

set(UM324xF_INCLUDE_DIRS
    "${UM324xF_LL_DIR}/Inc"
    "${UM324xF_CMSIS_DEVICE_DIR}/Include"
)

set(UM324xF_USBD_SRC
    "${UM324xF_USB_DIR}/core/usbd_core.c"
    "${UM324xF_USB_DIR}/class/cdc/usbd_cdc_acm.c"
    "${UM324xF_USB_DIR}/port/um/usb_dc_um324xf.c"
)

set(UM324xF_USB_INCLUDE_DIRS
    "${UM324xF_USB_DIR}/core"
    "${UM324xF_USB_DIR}/class/cdc"
    "${UM324xF_USB_DIR}/common"
    "${UM324xF_USB_DIR}/port/um"
)

set(UM324xF_MSC_SRC
    "${UM324xF_USB_DIR}/class/msc/usbd_msc.c"
    "${MAIN_SRC_DIR}/drivers/usb_msc_um324xf.c"
)

set(UM324xF_MSC_INCLUDE_DIRS
    "${UM324xF_USB_DIR}/class/msc"
)

set(UM324xF_DEFINITIONS
    ${CORTEX_M4F_DEFINITIONS}
    UM324xF
    USE_UM324xF_LL_DRIVER
    USE_FULL_LL_DRIVER
    MCU_FLASH_SIZE=512
    MCU_RAM_SIZE=192
)

function(target_um324xf name)
    set_source_files_properties(${UM324xF_QSPI_XIP_SRC}
        DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        PROPERTIES COMPILE_OPTIONS "-fno-lto"
    )
    # Vendored lib/main/MAVLink/protocol.h uses strncpy(dest, src, 50) for fixed-width
    # STATUSTEXT payloads, which trips -Werror=stringop-truncation when compiled -fno-lto.
    set_property(SOURCE "${MAIN_SRC_DIR}/mavlink/mavlink_streams.c"
        DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        APPEND PROPERTY COMPILE_OPTIONS "-Wno-stringop-truncation"
    )
    # osdDrawPointGetGrid() switches on all enum values without a default branch, which
    # trips -Werror=maybe-uninitialized when inlined at -O2 -fno-lto.
    set_property(SOURCE "${MAIN_SRC_DIR}/io/osd_common.c"
        DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        APPEND PROPERTY COMPILE_OPTIONS "-Wno-maybe-uninitialized"
    )
    target_um324xx(
        NAME ${name}
        SOURCES ${UM324xF_LL_SRC} ${UM324xF_SRC}
        COMPILE_OPTIONS ${CORTEX_M4F_COMMON_OPTIONS} ${CORTEX_M4F_COMPILE_OPTIONS}
        SYSTEM_INCLUDE_DIRECTORIES ${UM324xF_INCLUDE_DIRS}
        LINK_OPTIONS ${CORTEX_M4F_COMMON_OPTIONS} ${CORTEX_M4F_LINK_OPTIONS}

        VCP_SOURCES ${UM324xF_USBD_SRC}
        VCP_INCLUDE_DIRECTORIES ${UM324xF_USB_INCLUDE_DIRS}

        MSC_SOURCES ${UM324xF_MSC_SRC}
        MSC_INCLUDE_DIRECTORIES ${UM324xF_MSC_INCLUDE_DIRS}

        OPTIMIZATION -O2
        SVD UM324xF

        ${ARGN}
    )
endfunction()

set(um3241f_COMPILE_DEFINITIONS
    ${UM324xF_DEFINITIONS}
    UM3241F
)

function(target_um3241f name)
    target_um324xf(
        ${name}
        STARTUP startup_um324xf.s
        COMPILE_DEFINITIONS ${um3241f_COMPILE_DEFINITIONS}
        LINKER_SCRIPT um324xf_flash
        ${ARGN}
    )
endfunction()

set(um3247f_COMPILE_DEFINITIONS
    ${UM324xF_DEFINITIONS}
    UM3247F
)

function(target_um3247f name)
    target_um324xf(
        ${name}
        STARTUP startup_um324xf.s
        COMPILE_DEFINITIONS ${um3247f_COMPILE_DEFINITIONS}
        LINKER_SCRIPT um324xf_flash
        ${ARGN}
    )
endfunction()
