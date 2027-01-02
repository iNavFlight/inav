# XXX: This should come from main project once everything
# uses cmake
set(MAIN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../src/main")

# Keep these alphabetically sorted by test name

set_property(SOURCE accgyro_bmi160_unittest.cc PROPERTY depends
    "drivers/accgyro/accgyro_bmi160.c")
set_property(SOURCE accgyro_bmi160_unittest.cc PROPERTY definitions USE_IMU_BMI160)

set_property(SOURCE accgyro_icm56686_unittest.cc PROPERTY depends
    "drivers/accgyro/accgyro_icm56686.c")
set_property(SOURCE accgyro_icm56686_unittest.cc PROPERTY definitions USE_IMU_ICM56686)

set_property(SOURCE accgyro_lsm6dxx_unittest.cc PROPERTY depends
    "drivers/accgyro/accgyro_lsm6dxx.c")
set_property(SOURCE accgyro_lsm6dxx_unittest.cc PROPERTY definitions USE_IMU_LSM6DXX)

set_property(SOURCE accgyro_sample_queue_unittest.cc PROPERTY depends "drivers/accgyro/accgyro.c")
set_property(SOURCE accgyro_sample_queue_unittest.cc PROPERTY definitions USE_SPI_DATA_READY)

set_property(SOURCE adsb_unittest.cc PROPERTY depends "io/adsb.c" "common/maths.c")

set_property(SOURCE blackbox_encoding_unittest.cc PROPERTY depends "blackbox/blackbox_encoding.c" "common/encoding.c")
set_property(SOURCE blackbox_encoding_unittest.cc PROPERTY definitions USE_BLACKBOX)
set_property(SOURCE adsb_unittest.cc PROPERTY definitions USE_ADSB MAX_ADSB_VEHICLES=5 ADSB_LIMIT_CM=6400000)
set_property(SOURCE adsb_unittest.cc PROPERTY extra_includes "../../lib/main/MAVLink")

set_property(SOURCE alignsensor_unittest.cc PROPERTY depends
    "common/maths.c" "sensors/boardalignment.c")

set_property(SOURCE baro_bmp388_unittest.cc PROPERTY depends "drivers/barometer/barometer_bmp388.c")
set_property(SOURCE baro_bmp388_unittest.cc PROPERTY definitions USE_BARO_BMP388)

set_property(SOURCE battery_ina226_unittest.cc PROPERTY depends
    "sensors/battery.c" "drivers/ina226.c" "common/filter.c" "common/lulu.c" "common/maths.c")
set_property(SOURCE battery_ina226_unittest.cc PROPERTY definitions USE_INA226 USE_I2C USE_I2C_DEVICE_1 BATTERY_I2C_BUS=BUS_I2C1 INA226_I2C_ADDRESS=0x40 USE_HEADTRACKER USE_STATS USE_ADC)

set_property(SOURCE bitarray_unittest.cc PROPERTY depends "common/bitarray.c")

set_property(SOURCE compass_learn_unittest.cc PROPERTY depends
    "common/bitarray.c" "common/ellipsoid_fit.c" "common/maths.c" "sensors/compass_learn.c")
set_property(SOURCE compass_learn_unittest.cc PROPERTY definitions USE_MAG USE_MAG_LEARN)

set_property(SOURCE compass_orientation_unittest.cc PROPERTY depends
    "common/maths.c" "sensors/compass_orientation.c")
set_property(SOURCE compass_orientation_unittest.cc PROPERTY definitions USE_MAG USE_MAG_CALIBRATION_ORIENTATION)

set_property(SOURCE ellipsoid_fit_unittest.cc PROPERTY depends "common/ellipsoid_fit.c")

set_property(SOURCE compass_calibration_unittest.cc PROPERTY depends
    "sensors/compass_calibration.c" "common/ellipsoid_fit.c" "common/maths.c")
set_property(SOURCE compass_calibration_unittest.cc PROPERTY definitions USE_MAG USE_MAG_GUIDED_CAL)

set_property(SOURCE failsafe_gps_fix_estimation_unittest.cc PROPERTY depends
    "flight/failsafe.c")
set_property(SOURCE failsafe_gps_fix_estimation_unittest.cc PROPERTY definitions USE_GPS_FIX_ESTIMATION)

set_property(SOURCE filter_unittest.cc PROPERTY depends
    "common/filter.c" "common/lulu.c" "common/maths.c")

set_property(SOURCE flight_imu_unittest.cc PROPERTY depends     "build/debug.c"
    "common/maths.c" "common/calibration.c" "common/filter.c"
    "drivers/accgyro/accgyro_fake.c" "flight/imu.c" "sensors/boardalignment.c"
    "sensors/gyro.c")

set_property(SOURCE maths_unittest.cc PROPERTY depends "common/maths.c")

set_property(SOURCE mztc_camera_unittest.cc PROPERTY depends
    "io/mztc_camera.c" "io/osd/mztc_camera_osd.c" "common/maths.c")
set_property(SOURCE mztc_camera_unittest.cc PROPERTY definitions USE_MZTC)

set_property(SOURCE navigation_fixedwing_turn_math_unittest.cc PROPERTY depends
    "navigation/navigation_fixedwing_turn_math.c" "common/maths.c")

set_property(SOURCE olc_unittest.cc PROPERTY depends "common/olc.c")

set_property(SOURCE rcdevice_unittest.cc PROPERTY definitions USE_RCDEVICE)
set_property(SOURCE rcdevice_unittest.cc PROPERTY depends
    "common/bitarray.c" "common/crc.c" "io/rcdevice.c" "io/rcdevice_cam.c"
    "fc/rc_modes.c" "common/maths.c")

set_property(SOURCE sensor_gyro_unittest.cc PROPERTY depends
    "build/debug.c" "common/maths.c" "common/calibration.c" "common/filter.c"
    "drivers/accgyro/accgyro_fake.c" "sensors/gyro.c" "sensors/boardalignment.c")

set_property(SOURCE telemetry_hott_unittest.cc PROPERTY depends
    "telemetry/hott.c" "common/gps_conversion.c" "common/string_light.c")

set_property(SOURCE telemetry_msp_shared_unittest.cc PROPERTY depends
    "telemetry/msp_shared.c" "common/streambuf.c")

set_property(SOURCE time_unittest.cc PROPERTY depends "drivers/time.c")

set_property(SOURCE typeconversion_unittest.cc PROPERTY depends "common/typeconversion.c")

set_property(SOURCE rth_estimator_unittest.cc PROPERTY depends "flight/rth_estimator.c" "common/maths.c")
set_property(SOURCE rth_estimator_unittest.cc PROPERTY definitions USE_ADC USE_GPS USE_WIND_ESTIMATOR)

set_property(SOURCE uvarint_unittest.cc PROPERTY depends "common/uvarint.c")

set_property(SOURCE circular_queue_unittest.cc PROPERTY depends "common/circular_queue.c")

# DroneCAN tests - headers in separate include/ dir, no auto .h transform needed
set_property(SOURCE dronecan_messages_unittest.cc PROPERTY depends
    "drivers/dronecan/libcanard/canard.c")
set_property(SOURCE dronecan_messages_unittest.cc PROPERTY extra_sources
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.gnss.Fix2.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.gnss.Fix.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.gnss.Auxiliary.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.power.BatteryInfo.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.NodeStatus.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.Timestamp.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.gnss.ECEFPositionVelocity.c")
set_property(SOURCE dronecan_messages_unittest.cc PROPERTY extra_includes
    "../../lib/main/Dronecan/dsdlc_generated/include")
set_property(SOURCE dronecan_messages_unittest.cc PROPERTY definitions USE_DRONECAN CANARD_ENABLE_TAO_OPTION=0)

# GetNodeInfo, SoftwareVersion, HardwareVersion, RTCMStream tests
set_property(SOURCE dronecan_getnodeinfo_unittest.cc PROPERTY depends
    "drivers/dronecan/libcanard/canard.c")
set_property(SOURCE dronecan_getnodeinfo_unittest.cc PROPERTY extra_sources
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.GetNodeInfo_res.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.GetNodeInfo_req.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.SoftwareVersion.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.HardwareVersion.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.NodeStatus.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.gnss.RTCMStream.c")
set_property(SOURCE dronecan_getnodeinfo_unittest.cc PROPERTY extra_includes
    "../../lib/main/Dronecan/dsdlc_generated/include")
set_property(SOURCE dronecan_getnodeinfo_unittest.cc PROPERTY definitions USE_DRONECAN CANARD_ENABLE_TAO_OPTION=0)

# DroneCAN application-layer tests - compiles dronecan.c with INAV stubs.
# UNIT_TEST exposes activeNodeCount and nodeTable as non-static for SetUp reset.
set_property(SOURCE dronecan_application_unittest.cc PROPERTY depends
    "drivers/dronecan/dronecan.c"
    "drivers/dronecan/dronecan_async.c"
    "drivers/dronecan/dronecan_node_status.c"
    "drivers/dronecan/dronecan_dna_server.c"
    "drivers/dronecan/libcanard/canard.c")
set_property(SOURCE dronecan_application_unittest.cc PROPERTY extra_sources
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.NodeStatus.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.GetNodeInfo_res.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.GetNodeInfo_req.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.SoftwareVersion.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.HardwareVersion.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.gnss.Fix2.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.gnss.Fix.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.gnss.Auxiliary.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.power.BatteryInfo.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.gnss.RTCMStream.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.Timestamp.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.equipment.gnss.ECEFPositionVelocity.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.param.GetSet_req.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.param.GetSet_res.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.param.ExecuteOpcode_req.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.param.ExecuteOpcode_res.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.RestartNode_req.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.RestartNode_res.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.param.Value.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.param.NumericValue.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.param.Empty.c"
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.dynamic_node_id.Allocation.c")
set_property(SOURCE dronecan_application_unittest.cc PROPERTY extra_includes
    "../../lib/main/Dronecan/dsdlc_generated/include")
set_property(SOURCE dronecan_application_unittest.cc PROPERTY definitions
    USE_DRONECAN CANARD_ENABLE_TAO_OPTION=0
    FC_VERSION_MAJOR=10 FC_VERSION_MINOR=0 FC_VERSION_PATCH_LEVEL=0)

# PARAM_GETSET MSP payload parser - extracted from fc_msp.c's giant command
# switch (PR #11683 Qodo review Finding 2) specifically so it's unit testable.
set_property(SOURCE fc_msp_dronecan_unittest.cc PROPERTY depends
    "fc/fc_msp_dronecan.c" "common/streambuf.c")
set_property(SOURCE fc_msp_dronecan_unittest.cc PROPERTY definitions USE_DRONECAN)

# DroneCAN DNA server tests
set_property(SOURCE dronecan_dna_server_unittest.cc PROPERTY depends
    "drivers/dronecan/dronecan_dna_server.c"
    "drivers/dronecan/libcanard/canard.c")
set_property(SOURCE dronecan_dna_server_unittest.cc PROPERTY extra_sources
    "../../lib/main/Dronecan/dsdlc_generated/src/uavcan.protocol.dynamic_node_id.Allocation.c")
set_property(SOURCE dronecan_dna_server_unittest.cc PROPERTY extra_includes
    "../../lib/main/Dronecan/dsdlc_generated/include")
set_property(SOURCE dronecan_dna_server_unittest.cc PROPERTY definitions
    USE_DRONECAN CANARD_ENABLE_TAO_OPTION=0)

# CAN bit-timing solver tests - links the real, HAL-free timing core shared
# by the F7 (bxCAN) and H7 (FDCAN) drivers, so there is nothing to keep in sync
set_property(SOURCE bxcan_timing_unittest.cc PROPERTY depends
    "drivers/dronecan/libcanard/canard_stm32_timing.c")

# Libcanard core tests - CANARD_INTERNAL= makes static functions accessible
set_property(SOURCE canard_unittest.cc PROPERTY depends
    "drivers/dronecan/libcanard/canard.c")
set_property(SOURCE canard_unittest.cc PROPERTY extra_includes
    "drivers/dronecan/libcanard"
    "../../lib/main/Dronecan/dsdlc_generated/include")
set_property(SOURCE canard_unittest.cc PROPERTY definitions USE_DRONECAN CANARD_ENABLE_TAO_OPTION=0 CANARD_INTERNAL=)

set_property(SOURCE osd_null_displayport_unittest.cc PROPERTY depends
    "io/osd.c" "io/osd_utils.c" "common/maths.c" "common/filter.c" "common/lulu.c"
    "common/typeconversion.c" "common/string_light.c" "common/printf.c" "common/olc.c")
set_property(SOURCE osd_null_displayport_unittest.cc PROPERTY definitions
    USE_OSD FC_VERSION_MAJOR=10 FC_VERSION_MINOR=0 FC_VERSION_PATCH_LEVEL=0)

set_property(SOURCE osd_unittest.cc PROPERTY depends "io/osd_utils.c" "io/displayport_msp_osd.c" "common/typeconversion.c")
set_property(SOURCE osd_unittest.cc PROPERTY definitions OSD_UNIT_TEST USE_MSP_DISPLAYPORT)

set_property(SOURCE gps_ublox_unittest.cc PROPERTY depends "io/gps_ublox_utils.c")
set_property(SOURCE gps_ublox_unittest.cc PROPERTY definitions GPS_UBLOX_UNIT_TEST)

set_property(SOURCE gps_null_port_unittest.cc PROPERTY depends "io/gps.c")
set_property(SOURCE gps_null_port_unittest.cc PROPERTY definitions GPS_NULL_PORT_UNIT_TEST USE_GPS_PROTO_UBLOX)

set_property(SOURCE gps_heartbeat_unittest.cc PROPERTY depends "io/gps.c")
set_property(SOURCE gps_heartbeat_unittest.cc PROPERTY definitions GPS_NULL_PORT_UNIT_TEST USE_GPS_PROTO_UBLOX)

set_property(SOURCE gimbal_serial_unittest.cc PROPERTY depends "io/gimbal_serial.c" "drivers/gimbal_common.c" "common/maths.c" "drivers/headtracker_common.c")
set_property(SOURCE gimbal_serial_unittest.cc PROPERTY definitions USE_SERIAL_GIMBAL GIMBAL_UNIT_TEST USE_HEADTRACKER)

set_property(SOURCE serial_pads_unittest.cc PROPERTY depends "io/serial_pads.c" "common/streambuf.c")
set_property(SOURCE serial_pads_unittest.cc PROPERTY definitions USE_SERIAL_PADS
    SOFTSERIAL_1_TX_PIN=PA2 SOFTSERIAL_1_RX_PIN=NONE SOFTSERIAL_2_TX_PIN=NONE SOFTSERIAL_2_RX_PIN=NONE)
set_property(SOURCE mixer_battery_profile_throttle_rate_limit_unittest.cc PROPERTY depends
    "flight/mixer.c" "sensors/battery.c" "common/maths.c" "common/filter.c" "common/lulu.c")
set_property(SOURCE mixer_battery_profile_throttle_rate_limit_unittest.cc PROPERTY definitions USE_ADC)

set_property(SOURCE flight_failsafe_motor_stop_unittest.cc PROPERTY depends
    "flight/failsafe.c")

set_property(SOURCE pid_apa_iterm_update_unittest.cc PROPERTY depends
    "common/maths.c" "common/filter.c" "common/lulu.c")
# pid.c is #included by the access shim so the test can see its file-static state
set_property(SOURCE pid_apa_iterm_update_unittest.cc PROPERTY extra_sources
    "../test/unit/pid_apa_iterm_update_access.c")

set_property(SOURCE pid_fw_iterm_lock_fade_unittest.cc PROPERTY depends
    "common/maths.c" "common/filter.c" "common/lulu.c")
set_property(SOURCE pid_fw_iterm_lock_fade_unittest.cc PROPERTY extra_sources
    "../test/unit/pid_fw_iterm_lock_fade_access.c")

set_property(SOURCE mixer_transition_logic_unittest.cc PROPERTY definitions USE_AUTO_TRANSITION)
set_property(SOURCE mixer_transition_policy_unittest.cc PROPERTY definitions USE_AUTO_TRANSITION)
set_property(SOURCE mixer_transition_scenarios_unittest.cc PROPERTY definitions USE_AUTO_TRANSITION)
set_property(SOURCE mixer_transition_outputs_unittest.cc PROPERTY definitions USE_AUTO_TRANSITION MCU_FLASH_SIZE=512)
set_property(SOURCE mixer_transition_outputs_unittest.cc PROPERTY depends "common/maths.c")
set_property(SOURCE mixer_transition_outputs_unittest.cc PROPERTY extra_sources "../test/unit/mixer_transition_outputs_access.c")
set_property(SOURCE navigation_vtol_mission_logic_unittest.cc PROPERTY definitions USE_AUTO_TRANSITION)
set_property(SOURCE vtol_mc_protection_logic_unittest.cc PROPERTY definitions USE_AUTO_TRANSITION)

set_property(SOURCE pid_apa_fallback_filter_unittest.cc PROPERTY depends
    "common/maths.c" "common/filter.c" "common/lulu.c")
# pid.c is #included by the access shim so the test can see its file-static state
set_property(SOURCE pid_apa_fallback_filter_unittest.cc PROPERTY extra_sources
    "../test/unit/pid_apa_fallback_filter_access.c")

set_property(SOURCE terrain_unittest.cc PROPERTY depends "common/crc.c" "common/streambuf.c" "terrain/terrain_utils.c" "terrain/terrain_location.c" "drivers/time.c")
set_property(SOURCE terrain_unittest.cc PROPERTY definitions TERRAIN_UNIT_TEST USE_TERRAIN USE_SDCARD USE_SDCARD_SDIO TERRAIN_GRID_BLOCK_CACHE_SIZE=8)

set_property(SOURCE ina226_unittest.cc PROPERTY depends "drivers/ina226.c")
set_property(SOURCE ina226_unittest.cc PROPERTY definitions USE_INA226 USE_I2C USE_I2C_DEVICE_1 USE_I2C_DEVICE_2 USE_HEADTRACKER)

set_property(SOURCE max7456_unittest.cc PROPERTY depends "drivers/max7456.c" "common/bitarray.c")
set_property(SOURCE max7456_unittest.cc PROPERTY definitions USE_MAX7456)

set_property(SOURCE mavlink_unittest.cc PROPERTY depends
    "fc/fc_mavlink.c" "mavlink/mavlink_command.c" "mavlink/mavlink_guided.c" "mavlink/mavlink_mission.c" "mavlink/mavlink_modes.c" "mavlink/mavlink_ports.c"
    "mavlink/mavlink_routing.c" "mavlink/mavlink_runtime.c" "mavlink/mavlink_streams.c" "telemetry/mavlink.c"
    "common/crc.c" "common/maths.c" "common/streambuf.c" "common/string_light.c" "msp/msp_serial.c")
# mavlink_helpers.c has no sibling header in src/main (its header is the
# vendored lib/main/MAVLink/mavlink_helpers.h), so it goes in extra_sources
# to skip the depends .c -> .h transform.
set_property(SOURCE mavlink_unittest.cc PROPERTY extra_sources
    "mavlink/mavlink_helpers.c")
set_property(SOURCE mavlink_unittest.cc PROPERTY definitions USE_TELEMETRY USE_TELEMETRY_MAVLINK USE_MAVLINK_MSP_TUNNEL)
set_property(SOURCE mavlink_unittest.cc PROPERTY extra_includes
    "../../lib/main/MAVLink")

set_property(SOURCE pitotmeter_virtual_validity_unittest.cc PROPERTY depends "sensors/pitotmeter.c" "flight/imu.c" "common/maths.c" "common/filter.c" "common/calibration.c" "common/lulu.c")
set_property(SOURCE pitotmeter_virtual_validity_unittest.cc PROPERTY definitions USE_PITOT USE_PITOT_VIRTUAL USE_WIND_ESTIMATOR USE_GPS USE_AUTO_TRANSITION)

set_property(SOURCE pitotmeter_failed_hw_validity_unittest.cc PROPERTY depends "sensors/pitotmeter.c" "common/maths.c" "common/filter.c" "common/calibration.c" "common/lulu.c")
set_property(SOURCE pitotmeter_failed_hw_validity_unittest.cc PROPERTY definitions USE_PITOT USE_PITOT_VIRTUAL USE_WIND_ESTIMATOR USE_GPS)

set_property(SOURCE pitotmeter_msp_timeout_unittest.cc PROPERTY depends "sensors/pitotmeter.c" "drivers/pitotmeter/pitotmeter_msp.c" "common/maths.c" "common/filter.c" "common/calibration.c" "common/lulu.c")
set_property(SOURCE pitotmeter_msp_timeout_unittest.cc PROPERTY definitions USE_PITOT USE_PITOT_MSP USE_PITOT_VIRTUAL USE_WIND_ESTIMATOR)

set_property(SOURCE servos_swap_roll_yaw_unittest.cc PROPERTY depends
    "flight/servos.c" "common/maths.c" "common/filter.c" "common/lulu.c" "programming/logic_condition.c")

function(unit_test src)
    get_filename_component(basename ${src} NAME)
    string(REPLACE ".cc" "" name ${basename} )
    get_property(deps SOURCE ${src} PROPERTY depends)
    set(headers "${deps}")
    list(TRANSFORM headers REPLACE "\.c$" ".h")
    list(APPEND deps ${headers})
    get_property(defs SOURCE ${src} PROPERTY definitions)
    get_property(extra_includes SOURCE ${src} PROPERTY includes)
    set(test_definitions "UNIT_TEST")
    if (defs)
        list(APPEND test_definitions ${defs})
    endif()
    list(TRANSFORM deps PREPEND "${MAIN_DIR}/")
    # Handle extra_sources property for files that don't need .h transform (e.g., DSDL generated)
    get_property(extra_srcs SOURCE ${src} PROPERTY extra_sources)
    if (extra_srcs)
        list(TRANSFORM extra_srcs PREPEND "${MAIN_DIR}/")
        list(APPEND deps ${extra_srcs})
    endif()
    add_executable(${name} ${src} ${deps})
    set(gen_name ${name}_gen)
    get_generated_files_dir(gen ${gen_name})
    # Handle extra_includes property for additional include directories (e.g., DSDL generated headers)
    get_property(extra_incs SOURCE ${src} PROPERTY extra_includes)
    set(default_incs . ${MAIN_DIR} ${gen} "${MAIN_DIR}/../../lib/main/Dronecan/dsdlc_generated/include")
    if (extra_incs)
        list(TRANSFORM extra_incs PREPEND "${MAIN_DIR}/")
        target_include_directories(${name} PRIVATE ${default_incs} ${extra_incs})
    else()
        target_include_directories(${name} PRIVATE ${default_incs})
    endif()
    target_compile_definitions(${name} PRIVATE ${test_definitions})
    target_compile_options(${name} PRIVATE -pthread -Wall -Wextra -Wno-extern-c-compat -ggdb3 -O0)
    enable_settings(${name} ${gen_name} OUTPUTS setting_files SETTINGS_CXX g++)
    target_sources(${name} PRIVATE ${setting_files})
    target_link_libraries(${name} gtest_main)
    gtest_discover_tests(${name})
    add_custom_target("run-${name}" "${name}" DEPENDS ${name})
    set(test_targets ${test_targets} "${name}" PARENT_SCOPE)
endfunction()

file(GLOB TEST_PROGRAMS *_unittest.cc)
foreach(source ${TEST_PROGRAMS})
    unit_test(${source})
endforeach()

# Exercise real IMU frame changes without linking unrelated IMU sensor tasks.
target_compile_options(pitotmeter_virtual_validity_unittest PRIVATE -ffunction-sections -fdata-sections)
if(APPLE)
    target_link_options(pitotmeter_virtual_validity_unittest PRIVATE -Wl,-dead_strip)
else()
    target_link_options(pitotmeter_virtual_validity_unittest PRIVATE -Wl,--gc-sections)
endif()

add_custom_target(check COMMAND ${CMAKE_CTEST_COMMAND} DEPENDS ${test_targets})
