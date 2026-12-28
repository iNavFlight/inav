# Unicmicro UM324xx family (Cortex-M4F) build rules.
# Variable names carry the UM324xx prefix because all MCU families share one CMake scope.

include(um324xf)

include(CMakeParseArguments)

set(UM324xx_CMSIS_DIR "${MAIN_LIB_DIR}/main/CMSIS")
set(UM324xx_CMSIS_INCLUDE_DIR "${UM324xx_CMSIS_DIR}/Core/Include")
set(UM324xx_CMSIS_DSP_DIR "${MAIN_LIB_DIR}/main/CMSIS/DSP")
set(UM324xx_CMSIS_DSP_INCLUDE_DIR "${UM324xx_CMSIS_DSP_DIR}/Include")

set(UM324xx_CMSIS_DSP_SRC
    BasicMathFunctions/arm_scale_f32.c
    BasicMathFunctions/arm_sub_f32.c
    BasicMathFunctions/arm_mult_f32.c
    BasicMathFunctions/arm_offset_f32.c
    TransformFunctions/arm_rfft_fast_f32.c
    TransformFunctions/arm_cfft_f32.c
    TransformFunctions/arm_rfft_fast_init_f32.c
    TransformFunctions/arm_cfft_radix8_f32.c
    TransformFunctions/arm_bitreversal2.S
    CommonTables/arm_common_tables.c
    ComplexMathFunctions/arm_cmplx_mag_f32.c
    StatisticsFunctions/arm_max_f32.c
    StatisticsFunctions/arm_rms_f32.c
    StatisticsFunctions/arm_std_f32.c
    StatisticsFunctions/arm_mean_f32.c
)
list(TRANSFORM UM324xx_CMSIS_DSP_SRC PREPEND "${UM324xx_CMSIS_DSP_DIR}/Source/")

set(UM324xx_STARTUP_DIR "${MAIN_SRC_DIR}/startup")

main_sources(UM324xx_VCP_SRC
    drivers/usb_cdc_acm_um324xf.c
    drivers/serial_usb_vcp_um324xf.c
    drivers/usb_io.c
)

main_sources(UM324xx_SDCARD_SRC
    drivers/sdcard/sdcard.c
    drivers/sdcard/sdcard_spi.c
    drivers/sdcard/sdcard_sdio.c
    drivers/sdcard/sdcard_standard.c
    drivers/sdcard/sdmmc_sdio_um324xf.c
)

main_sources(UM324xx_ASYNCFATFS_SRC
    io/asyncfatfs/asyncfatfs.c
    io/asyncfatfs/fat_standard.c
)

main_sources(UM324xx_MSC_FLASH_SRC
    msc/usbd_storage_emfat.c
    msc/emfat.c
    msc/emfat_file.c
)

main_sources(UM324xx_MSC_SDCARD_SRC
    msc/usbd_storage_sd_spi.c
)

set(UM324xx_INCLUDE_DIRS
    "${MAIN_SRC_DIR}/target"
)

set(UM324xx_SYSTEM_INCLUDE_DIRS
    "${UM324xx_CMSIS_INCLUDE_DIR}"
    "${UM324xx_CMSIS_DSP_INCLUDE_DIR}"
)

set(UM324xx_DEFINITIONS
)
set(UM324xx_DEFAULT_HSE_MHZ 8)
set(UM324xx_LINKER_DIR "${MAIN_SRC_DIR}/target/link")
set(UM324xx_COMPILE_OPTIONS
    -ffunction-sections
    -fdata-sections
    -fno-common
)

set(UM324xx_LINK_LIBRARIES
    -lm
    -lc
)

if(SEMIHOSTING)
    list(APPEND UM324xx_LINK_LIBRARIES --specs=rdimon.specs -lrdimon)
    list(APPEND UM324xx_DEFINITIONS SEMIHOSTING)
else()
    list(APPEND UM324xx_LINK_LIBRARIES -lnosys)
endif()

set(UM324xx_LINK_OPTIONS
    --specs=nano.specs
    -static
    -Wl,-gc-sections
    -Wl,-L${UM324xx_LINKER_DIR}
    -Wl,--cref
    -Wl,--no-wchar-size-warning
    -Wl,--print-memory-usage
    -Wl,--no-warn-rwx-segments
)

macro(get_um324xx_target_features output_var dir target_name)
    execute_process(COMMAND "${CMAKE_C_COMPILER}" -E -dD -D${ARGV2} "${ARGV1}/target.h"
        ERROR_VARIABLE _errors
        RESULT_VARIABLE _result
        OUTPUT_STRIP_TRAILING_WHITESPACE
        OUTPUT_VARIABLE _contents)

    if(NOT _result EQUAL 0)
        message(FATAL_ERROR "error extracting features for UM324xx target ${ARGV2}: ${_errors}")
    endif()

    string(REGEX MATCH "#define[\t ]+USE_VCP" HAS_VCP ${_contents})
    if(HAS_VCP)
        list(APPEND ${ARGV0} VCP)
    endif()
    string(REGEX MATCH "define[\t ]+USE_FLASHFS" HAS_FLASHFS ${_contents})
    if(HAS_FLASHFS)
        list(APPEND ${ARGV0} FLASHFS)
    endif()
    string(REGEX MATCH "define[\t ]+USE_SDCARD" HAS_SDCARD ${_contents})
    if (HAS_SDCARD)
        list(APPEND ${ARGV0} SDCARD)
        string(REGEX MATCH "define[\t ]+USE_SDCARD_SDIO" HAS_SDIO ${_contents})
        if (HAS_SDIO)
            list(APPEND ${ARGV0} SDIO)
        endif()
    endif()
    if(HAS_VCP AND (HAS_FLASHFS OR HAS_SDCARD))
        list(APPEND ${ARGV0} MSC)
    endif()
endmacro()

function(set_um324xx_linker_script target script)
    set(script_path ${UM324xx_LINKER_DIR}/${script}.ld)
    if(NOT EXISTS ${script_path})
        message(FATAL_ERROR "linker script ${script_path} doesn't exist")
    endif()
    set(link_deps
        ${script_path}
        ${UM324xx_LINKER_DIR}/um324xf_flash_split.ld
        ${UM324xx_LINKER_DIR}/um324xf_qspi_xip_objects.ld
    )
    set_target_properties(${target} PROPERTIES LINK_DEPENDS "${link_deps}")
    target_link_options(${target} PRIVATE -T${script_path})
endfunction()

# Internal Flash is at 0x08000000 and QSPI LMA (.qspi_xip + .tcm_code) is at
# 0x38000000; emit separate raw binaries for each region so objcopy -Obinary
# does not zero-pad the 768 MB gap.
function(add_um324xx_bin_target name exe bin qspi_bin)
    escape_env(escaped_path PATH)
    add_custom_target(${name}
        COMMAND ${CMAKE_COMMAND} -E env PATH="${escaped_path}"
            ${CMAKE_OBJCOPY} -Obinary -R .qspi_xip -R .tcm_code $<TARGET_FILE:${exe}> ${bin}
        COMMAND ${CMAKE_COMMAND} -E env PATH="${escaped_path}"
            ${CMAKE_OBJCOPY} -Obinary -j .qspi_xip -j .tcm_code $<TARGET_FILE:${exe}> ${qspi_bin}
        BYPRODUCTS ${bin} ${qspi_bin}
    )
endfunction()

function(add_um324xx_executable)
    cmake_parse_arguments(
        args
        ""
        "FILENAME;LINKER_SCRIPT;NAME;OPTIMIZATION;OUTPUT_BIN_FILENAME;OUTPUT_HEX_FILENAME;OUTPUT_QSPI_BIN_FILENAME;OUTPUT_TARGET_NAME"
        "COMPILE_DEFINITIONS;COMPILE_OPTIONS;INCLUDE_DIRECTORIES;SYSTEM_INCLUDE_DIRECTORIES;LINK_OPTIONS;SOURCES"
        ${ARGN}
    )
    set(elf_target ${args_NAME}.elf)
    add_executable(${elf_target})
    target_sources(${elf_target} PRIVATE ${args_SOURCES})
    target_include_directories(${elf_target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${args_INCLUDE_DIRECTORIES} ${UM324xx_INCLUDE_DIRS})
    target_include_directories(${elf_target} SYSTEM PRIVATE ${args_SYSTEM_INCLUDE_DIRECTORIES} ${UM324xx_SYSTEM_INCLUDE_DIRS})
    target_compile_definitions(${elf_target} PRIVATE ${args_COMPILE_DEFINITIONS})
    target_compile_options(${elf_target} PRIVATE ${UM324xx_COMPILE_OPTIONS} ${args_COMPILE_OPTIONS})
    if(WARNINGS_AS_ERRORS)
        target_compile_options(${elf_target} PRIVATE -Werror)
    endif()
    if (IS_RELEASE_BUILD)
        target_compile_options(${elf_target} PRIVATE ${args_OPTIMIZATION})
        target_link_options(${elf_target} PRIVATE ${args_OPTIMIZATION})
    endif()
    target_link_libraries(${elf_target} PRIVATE ${UM324xx_LINK_LIBRARIES})
    target_link_options(${elf_target} PRIVATE ${UM324xx_LINK_OPTIONS} ${args_LINK_OPTIONS})
    generate_map_file(${elf_target})
    set_um324xx_linker_script(${elf_target} ${args_LINKER_SCRIPT})
    if(args_FILENAME)
        set(basename ${CMAKE_BINARY_DIR}/${args_FILENAME})
        set(hex_filename ${basename}.hex)
        add_hex_target(${args_NAME} ${elf_target} ${hex_filename})
        set(bin_filename ${basename}.bin)
        set(qspi_bin_filename ${basename}_qspi.bin)
        add_um324xx_bin_target(${args_NAME}.bin ${elf_target} ${bin_filename} ${qspi_bin_filename})
    endif()
    if(args_OUTPUT_BIN_FILENAME)
        set(${args_OUTPUT_BIN_FILENAME} ${bin_filename} PARENT_SCOPE)
    endif()
    if(args_OUTPUT_QSPI_BIN_FILENAME)
        set(${args_OUTPUT_QSPI_BIN_FILENAME} ${qspi_bin_filename} PARENT_SCOPE)
    endif()
    if(args_OUTPUT_TARGET_NAME)
        set(${args_OUTPUT_TARGET_NAME} ${elf_target} PARENT_SCOPE)
    endif()
    if(args_OUTPUT_HEX_FILENAME)
        set(${args_OUTPUT_HEX_FILENAME} ${hex_filename} PARENT_SCOPE)
    endif()
endfunction()

function(target_um324xx)
    if(NOT arm-none-eabi STREQUAL TOOLCHAIN)
        return()
    endif()
    cmake_parse_arguments(
        args
        "DISABLE_MSC"
        "HSE_MHZ;LINKER_SCRIPT;NAME;OPENOCD_TARGET;OPTIMIZATION;STARTUP;SVD"
        "COMPILE_DEFINITIONS;COMPILE_OPTIONS;INCLUDE_DIRECTORIES;SYSTEM_INCLUDE_DIRECTORIES;LINK_OPTIONS;SOURCES;MSC_SOURCES;MSC_INCLUDE_DIRECTORIES;VCP_SOURCES;VCP_INCLUDE_DIRECTORIES"
        ${ARGN}
    )
    set(name ${args_NAME})

    if (args_HSE_MHZ)
        set(hse_mhz ${args_HSE_MHZ})
    else()
        set(hse_mhz ${UM324xx_DEFAULT_HSE_MHZ})
    endif()

    set(target_sources ${UM324xx_STARTUP_DIR}/${args_STARTUP})
    list(APPEND target_sources ${args_SOURCES})
    file(GLOB target_c_sources "${CMAKE_CURRENT_SOURCE_DIR}/*.c")
    file(GLOB target_h_sources "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
    list(APPEND target_sources ${target_c_sources} ${target_h_sources})

    set(target_include_directories ${args_INCLUDE_DIRECTORIES})
    set(target_system_include_directories ${args_SYSTEM_INCLUDE_DIRECTORIES})
    set(target_definitions ${UM324xx_DEFINITIONS} ${COMMON_COMPILE_DEFINITIONS})

    get_um324xx_target_features(features "${CMAKE_CURRENT_SOURCE_DIR}" ${name})

    if(VCP IN_LIST features)
        list(APPEND target_sources ${UM324xx_VCP_SRC} ${args_VCP_SOURCES})
        list(APPEND target_system_include_directories ${args_VCP_INCLUDE_DIRECTORIES})
    endif()
    if(SDCARD IN_LIST features)
        list(APPEND target_sources ${UM324xx_SDCARD_SRC} ${UM324xx_ASYNCFATFS_SRC})
    endif()

    set(msc_sources)
    if(NOT args_DISABLE_MSC AND MSC IN_LIST features)
        list(APPEND target_system_include_directories ${args_MSC_INCLUDE_DIRECTORIES})
        list(APPEND msc_sources ${args_MSC_SOURCES})
        list(APPEND target_definitions USE_USB_MSC)
        if(FLASHFS IN_LIST features)
            list(APPEND msc_sources ${UM324xx_MSC_FLASH_SRC})
        endif()
        if(SDCARD IN_LIST features)
            list(APPEND msc_sources ${UM324xx_MSC_SDCARD_SRC})
        endif()
    endif()

    math(EXPR hse_value "${hse_mhz} * 1000000")
    # UM324xF LL headers name the external high-speed crystal XTH_VALUE
    list(APPEND target_definitions "HSE_VALUE=${hse_value}" "XTH_VALUE=${hse_value}U")

    if (MSP_UART)
        list(APPEND target_definitions "MSP_UART=${MSP_UART}")
    endif()

    if(args_COMPILE_DEFINITIONS)
        list(APPEND target_definitions ${args_COMPILE_DEFINITIONS})
    endif()
    if(DEBUG_HARDFAULTS)
        list(APPEND target_definitions DEBUG_HARDFAULTS)
    endif()

    string(TOLOWER ${PROJECT_NAME} lowercase_project_name)
    set(binary_name ${lowercase_project_name}_${FIRMWARE_VERSION}_${name})
    if(DEFINED BUILD_SUFFIX AND NOT "" STREQUAL "${BUILD_SUFFIX}")
        set(binary_name "${binary_name}_${BUILD_SUFFIX}")
    endif()

    add_um324xx_executable(
        NAME ${name}
        FILENAME ${binary_name}
        SOURCES ${target_sources} ${msc_sources} ${UM324xx_CMSIS_DSP_SRC} ${COMMON_SRC}
        COMPILE_DEFINITIONS ${target_definitions}
        COMPILE_OPTIONS ${args_COMPILE_OPTIONS}
        INCLUDE_DIRECTORIES ${target_include_directories}
        SYSTEM_INCLUDE_DIRECTORIES ${target_system_include_directories}
        LINK_OPTIONS ${args_LINK_OPTIONS}
        LINKER_SCRIPT ${args_LINKER_SCRIPT}
        OPTIMIZATION ${args_OPTIMIZATION}

        OUTPUT_BIN_FILENAME main_bin_filename
        OUTPUT_QSPI_BIN_FILENAME main_qspi_bin_filename
        OUTPUT_HEX_FILENAME main_hex_filename
        OUTPUT_TARGET_NAME main_target_name
    )

    set_property(TARGET ${main_target_name} PROPERTY FEATURES ${features})
    set_property(TARGET ${main_target_name} PROPERTY OPENOCD_TARGET ${args_OPENOCD_TARGET})
    set_property(TARGET ${main_target_name} PROPERTY SVD ${args_SVD})

    setup_firmware_target(${main_target_name} ${name} ${ARGN})

    add_clean_target(${name}
        EXECUTABLES ${main_target_name}
        FILES ${main_hex_filename} ${main_bin_filename} ${main_qspi_bin_filename}
    )
endfunction()
