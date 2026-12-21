# Separate host executable with real NAV, mixer, controller and settings code.
# Run each scenario in a fresh process so static firmware state starts at boot.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "VTOL integration tests require Linux with linker --wrap support")
endif()

list(REMOVE_ITEM COMMON_SRC "${MAIN_SRC_DIR}/main.c")
list(APPEND SITL_SRC "${CMAKE_CURRENT_LIST_DIR}/vtol_navigation.c")
list(APPEND SITL_DEFINITIONS SITL USE_AUTO_TRANSITION USE_MARKER_GUIDANCE)
list(APPEND SITL_COMPILE_OPTIONS -fsanitize=bounds -fno-sanitize-recover=bounds)
list(APPEND SITL_LINK_OPTIONS -fsanitize=bounds)
foreach(symbol millis micros isImuReady accIsCalibrationComplete navIsCalibrationComplete
        accIsClipped pitotIsValidForAirspeed pitotHardwareHasFailed getAirspeedEstimate
        areSensorsCalibrating mixerIsOutputSaturated navigationApplyVtolDrift navVtolAccelerationNEU)
    list(APPEND SITL_LINK_OPTIONS "-Wl,--wrap=${symbol}")
endforeach()
target_sitl(vtol_navigation_test)
# Keep the linker interception points even in optimized build configurations.
set_property(TARGET vtol_navigation_test.elf PROPERTY INTERPROCEDURAL_OPTIMIZATION OFF)

foreach(scenario marker_priority mission last sub_mission full_mission wind retry scan release failsafe_release bailout
        pilot_yaw distance_limit speed_limit vertical_limit low_height short_saturation
        forced_landing held_landing held_idle held_posh lost_heading lost_position brief_loss
        lost_altitude lost_scan low_retry low_scan near_retry near_scan
        alt_endpoints alt_transition alt_terrain alt_protection alt_abort
        yaw_rth_roll yaw_wp_pitch yaw_free yaw_rate yaw_abort yaw_mixer yaw_dterm yaw_shared yaw_pilot
        wp_restart wp_restart_posh wp_restart_release wp_restart_capture wp_held_rth wp_invalid)
    add_test(NAME vtol.${scenario} COMMAND vtol_navigation_test.elf ${scenario})
    set_tests_properties(vtol.${scenario} PROPERTIES TIMEOUT 5)
endforeach()
