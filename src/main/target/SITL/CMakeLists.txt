target_sitl(SITL)

if(SITL AND VTOL_INTEGRATION_TESTS)
    include(${MAIN_DIR}/src/test/integration/vtol.cmake)
endif()
