/*
 * This file is part of INAV.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
  Objects of the cold code executed in place from the in-package QSPI Flash
  (included by um324xf_flash_split.ld inside .qspi_xip). Keep synchronized with
  UM324xF_QSPI_XIP_SRC in cmake/um324xf.cmake: these objects are compiled with
  -fno-lto so the linker can match their .text and .rodata sections by name.
*/
*/cms/*.c.o* (.text .text.* .rodata .rodata.*)
*/drivers/usb_msc_um324xf.c.o* (.text .text.* .rodata .rodata.*)
*/class/msc/usbd_msc.c.o* (.text .text.* .rodata .rodata.*)
*/fc/cli.c.o* (.text .text.* .rodata .rodata.*)
*/fc/fc_mavlink.c.o* (.text .text.* .rodata .rodata.*)
*/fc/fc_msp.c.o* (.text .text.* .rodata .rodata.*)
*/fc/fc_msp_box.c.o* (.text .text.* .rodata .rodata.*)
*/fc/settings.c.o* (.text .text.* .rodata .rodata.*)
*/io/dashboard.c.o* (.text .text.* .rodata .rodata.*)
*/io/frsky_osd.c.o* (.text .text.* .rodata .rodata.*)
*/io/osd*.c.o* (.text .text.* .rodata .rodata.*)
*/io/osd/*.c.o* (.text .text.* .rodata .rodata.*)
*/io/rcdevice*.c.o* (.text .text.* .rodata .rodata.*)
*/io/serial_4way*.c.o* (.text .text.* .rodata .rodata.*)
*/io/smartport_master.c.o* (.text .text.* .rodata .rodata.*)
*/io/vtx_ffpv24g.c.o* (.text .text.* .rodata .rodata.*)
*/io/vtx_smartaudio.c.o* (.text .text.* .rodata .rodata.*)
*/io/vtx_tramp.c.o* (.text .text.* .rodata .rodata.*)
*/mavlink/*.c.o* (.text .text.* .rodata .rodata.*)
*/msc/*.c.o* (.text .text.* .rodata .rodata.*)
*/msp/msp_serial.c.o* (.text .text.* .rodata .rodata.*)
*/navigation/navigation_declination_gen.c.o* (.text .text.* .rodata .rodata.*)
*/navigation/navigation_geozone.c.o* (.text .text.* .rodata .rodata.*)
*/telemetry/*.c.o* (.text .text.* .rodata .rodata.*)
