target_sitl(SITL)

if(SITL AND LEGACY_VTOL_TESTS)
    include(${MAIN_DIR}/src/test/integration/legacy_vtol.cmake)
endif()
