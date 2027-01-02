/*
 * This file is part of Cleanflight.
 *
 * Cleanflight is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Cleanflight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Cleanflight.  If not, see <http://www.gnu.org/licenses/>.
 */

// Touch up configuration

#pragma once

// MSP-over-MAVLink is independently removable from MAVLink targets that cannot
// afford its reply buffer. Define DISABLE_MAVLINK_MSP_TUNNEL in a target to
// retain normal MAVLink without the tunnel RAM/code cost.
#if defined(USE_TELEMETRY_MAVLINK) && !defined(DISABLE_MAVLINK_MSP_TUNNEL)
#define USE_MAVLINK_MSP_TUNNEL
#endif

// Config storage in memory-mapped flash
extern uint8_t __config_start;
extern uint8_t __config_end;

// HoTT text mode is part of HoTT telemetry
#if !defined(USE_TELEMETRY_HOTT)
# undef USE_HOTT_TEXTMODE
#endif

// Backward compatibility for I2C OLED display
#if !defined(USE_I2C)
# undef USE_DASHBOARD
# undef USE_OLED_UG2864
#endif

// HoTT text mode is part of HoTT telemetry
#if !defined(USE_TELEMETRY_HOTT)
# undef USE_HOTT_TEXTMODE
#endif


// Make sure DEFAULT_I2C_BUS is valid
#ifndef DEFAULT_I2C_BUS

#if defined(USE_I2C_DEVICE_1)
#define DEFAULT_I2C_BUS BUS_I2C1
#elif defined(USE_I2C_DEVICE_2)
#define DEFAULT_I2C_BUS BUS_I2C2
#elif defined(USE_I2C_DEVICE_3)
#define DEFAULT_I2C_BUS BUS_I2C3
#elif defined(USE_I2C_DEVICE_4)
#define DEFAULT_I2C_BUS BUS_I2C4
#endif

#endif

// Compile INA226 support for every target with a usable hardware I2C bus.
#if defined(USE_I2C) && defined(DEFAULT_I2C_BUS)
#define USE_INA226

#ifndef BATTERY_I2C_BUS
#define BATTERY_I2C_BUS DEFAULT_I2C_BUS
#endif

#ifndef INA226_I2C_ADDRESS
#define INA226_I2C_ADDRESS 0x40
#endif
#endif

// Airspeed sensors
#if defined(USE_PITOT) && defined(DEFAULT_I2C_BUS)

#ifndef PITOT_I2C_BUS
#define PITOT_I2C_BUS DEFAULT_I2C_BUS
#endif

#endif

// Temperature sensors
#if !defined(TEMPERATURE_I2C_BUS) && defined(DEFAULT_I2C_BUS)
#define TEMPERATURE_I2C_BUS DEFAULT_I2C_BUS
#endif

// Rangefinder sensors
#if !defined(RANGEFINDER_I2C_BUS) && defined(DEFAULT_I2C_BUS)
#define RANGEFINDER_I2C_BUS DEFAULT_I2C_BUS
#endif

// Enable MSP_DISPLAYPORT for F3 targets without builtin OSD,
// since it's used to display CMS on MWOSD
#if !defined(USE_MSP_DISPLAYPORT) && !defined(USE_OSD)
#define USE_MSP_DISPLAYPORT
#endif

#if defined(USE_OSD)
#define USE_CANVAS
#endif

// Enable MSP BARO & MAG drivers if BARO and MAG sensors are compiled in
#if defined(USE_MAG)
#define USE_MAG_MSP

#if defined(USE_MAG_ALL)

#define USE_MAG_HMC5883
#define USE_MAG_IST8310
#define USE_MAG_LIS2MDL
#define USE_MAG_LIS3MDL
#define USE_MAG_MAG3110
#define USE_MAG_QMC5883
#define USE_MAG_QMC5883P

#define USE_MAG_AK8963
#define USE_MAG_AK8975
#define USE_MAG_IST8308
#define USE_MAG_MLX90393

#if defined(USE_IMU_MPU9250)
#define USE_MAG_MPU9250
#endif

#define USE_MAG_RM3100
#define USE_MAG_VCM5883

#endif // USE_MAG_ALL

#if defined(DEFAULT_I2C_BUS) && !defined(MAG_I2C_BUS)
#define MAG_I2C_BUS DEFAULT_I2C_BUS
#endif

#endif // USE_MAG

#if defined(USE_BARO)
#define USE_BARO_MSP

#if defined(USE_BARO_ALL)
#define USE_BARO_BMP085
#define USE_BARO_BMP280
#define USE_BARO_BMP388
#define USE_BARO_BMP390
#define USE_BARO_DPS310
#define USE_BARO_LPS25H
#define USE_BARO_MS5607
#define USE_BARO_MS5611
//#define USE_BARO_SPI_BMP280
#define USE_BARO_SPL06
#endif

#if defined(DEFAULT_I2C_BUS) && !defined(BARO_I2C_BUS)
#define BARO_I2C_BUS DEFAULT_I2C_BUS
#endif

#endif

// Terrain keeps a sizeable grid cache in RAM, so restrict it to MCUs with enough of it.
// MCU_RAM_SIZE is in KiB, defined per MCU next to MCU_FLASH_SIZE in cmake/.
#if defined(USE_BARO) && defined(USE_SDCARD) && !defined(USE_TERRAIN) && (MCU_RAM_SIZE > 256)
#define USE_TERRAIN

// number of grid blocks held in the RAM cache; each entry is a gridCache_t
// wrapping one packed gridBlock_t (~1.1 KB), no longer the old 2048-byte block
#if (MCU_RAM_SIZE >= 512)
#define TERRAIN_GRID_BLOCK_CACHE_SIZE 8
#else
#define TERRAIN_GRID_BLOCK_CACHE_SIZE 4
#endif

#endif

// Compass mounting-orientation auto-detection keeps a ~1.8 KB sample buffer
// (128 raw mag + attitude samples) for the duration of a calibration spin;
// restrict it to MCUs with enough RAM headroom, same threshold as USE_TERRAIN
// above. Falls back to manual mag_align configuration where undefined.
#if defined(USE_MAG) && !defined(USE_MAG_CALIBRATION_ORIENTATION) && (MCU_RAM_SIZE > 256)
#define USE_MAG_CALIBRATION_ORIENTATION
#endif

// CRSF sensor input on a dedicated UART
#if defined(USE_SERIALRX_CRSF)
#define USE_CRSF_SENSOR_INPUT
#define USE_BATTERY_SENSOR_CRSF
#if defined(USE_GPS)
#define USE_GPS_PROTO_CRSF
#endif
#if defined(USE_BARO)
#define USE_BARO_CRSF
#endif
#endif

// A port with no stream named gets a free one at runtime; DMA_NONE keeps it on the interrupt
#if defined(STM32F4) || defined(STM32F7) || defined(STM32H7) || defined(AT32F43x)
#if defined(USE_UART1) && !defined(UART1_RX_DMA)
#define UART1_RX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART1) && !defined(UART1_TX_DMA)
#define UART1_TX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART2) && !defined(UART2_RX_DMA)
#define UART2_RX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART2) && !defined(UART2_TX_DMA)
#define UART2_TX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART3) && !defined(UART3_RX_DMA)
#define UART3_RX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART3) && !defined(UART3_TX_DMA)
#define UART3_TX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART4) && !defined(UART4_RX_DMA)
#define UART4_RX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART4) && !defined(UART4_TX_DMA)
#define UART4_TX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART5) && !defined(UART5_RX_DMA)
#define UART5_RX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART5) && !defined(UART5_TX_DMA)
#define UART5_TX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART6) && !defined(UART6_RX_DMA)
#define UART6_RX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART6) && !defined(UART6_TX_DMA)
#define UART6_TX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART7) && !defined(UART7_RX_DMA)
#define UART7_RX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART7) && !defined(UART7_TX_DMA)
#define UART7_TX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART8) && !defined(UART8_RX_DMA)
#define UART8_RX_DMA DMA_TAG_AUTO
#endif
#if defined(USE_UART8) && !defined(UART8_TX_DMA)
#define UART8_TX_DMA DMA_TAG_AUTO
#endif
#endif

// Which stream is free depends on the board: the timers, the ADC and the SD card share them
#if defined(UART1_RX_DMA) || defined(UART2_RX_DMA) || defined(UART3_RX_DMA) || defined(UART4_RX_DMA) || \
    defined(UART5_RX_DMA) || defined(UART6_RX_DMA) || defined(UART7_RX_DMA) || defined(UART8_RX_DMA)
#define USE_UART_RX_DMA
#endif

// The same for sending (UARTx_TX_DMA): one interrupt per transfer instead of one per byte
#if defined(UART1_TX_DMA) || defined(UART2_TX_DMA) || defined(UART3_TX_DMA) || defined(UART4_TX_DMA) || \
    defined(UART5_TX_DMA) || defined(UART6_TX_DMA) || defined(UART7_TX_DMA) || defined(UART8_TX_DMA)
#define USE_UART_TX_DMA
#endif

#ifdef USE_ESC_SENSOR
    #define USE_RPM_FILTER
#endif

#ifndef BEEPER_PWM_FREQUENCY
#define BEEPER_PWM_FREQUENCY    2500
#endif

#define USE_ARM_MATH // try to use FPU functions

#if defined(SITL_BUILD) || defined(UNIT_TEST)
// This feature uses 'arm_math.h', which does not exist for x86.
#undef USE_DYNAMIC_FILTERS
#undef USE_ARM_MATH
#endif

#if defined(CONFIG_IN_RAM) || defined(CONFIG_IN_FILE) || defined(CONFIG_IN_EXTERNAL_FLASH)
#ifndef EEPROM_SIZE
#define EEPROM_SIZE     8192
#endif
extern uint8_t eepromData[EEPROM_SIZE];
#define __config_start (*eepromData)
#define __config_end (*ARRAYEND(eepromData))
#else
#ifndef CONFIG_IN_FLASH
#define CONFIG_IN_FLASH
#endif
extern uint8_t __config_start;   // configured via linker script when building binaries.
extern uint8_t __config_end;
#endif
