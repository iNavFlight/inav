target_stm32f405xg(ACCTON_GFF4)

# Only this target's ST driver needs the intermediate SPI1 divider.
set_property(SOURCE "${MAIN_SRC_DIR}/drivers/accgyro/accgyro_lsm6dxx.c"
    APPEND PROPERTY COMPILE_DEFINITIONS busSetSpeed=gff4Lsm6dSetSpeed)
