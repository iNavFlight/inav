/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * INAV is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with INAV.  If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#define TARGET_BOARD_IDENTIFIER "GFH7"
#define USBD_PRODUCT_STRING     "ACCTON_GFH7"

// Both LEDs sink current (active low).
#define LED0                    PC13
#define LED1                    PE10

// *************** Beeper *************************
// PE12 drives the base of an NPN transistor (active high).
#define BEEPER                  PE12
#define BEEPER_INVERTED

// *************** SPI ****************************
#define USE_SPI
// LSM6DSK320X is rated for 10 MHz. On H7, FAST can reach 15 MHz and STANDARD reaches 7.5 MHz.
#define BUS_SPI_SPEED_MAX       BUS_SPEED_STANDARD

#define USE_SPI_DEVICE_1
#define SPI1_SCK_PIN            PA5
#define SPI1_MISO_PIN           PA6
#define SPI1_MOSI_PIN           PD7

#define USE_SPI_DEVICE_2
#define SPI2_SCK_PIN            PD3
#define SPI2_MISO_PIN           PC2
#define SPI2_MOSI_PIN           PC3

#define USE_SPI_DEVICE_4
#define SPI4_SCK_PIN            PE2
#define SPI4_MISO_PIN           PE5
#define SPI4_MOSI_PIN           PE6

// *************** IMUs ***************************
#define USE_DUAL_GYRO
#define USE_HARDWARE_PREBOOT_SETUP
#define USE_TARGET_IMU_HARDWARE_DESCRIPTORS

#define USE_IMU_ICM42605
#define USE_IMU_LSM6DXX

// Both footprints accept ICM-42688-P or LSM6DSK320X. Leave PD14 (CLKIN / INT2) undriven.
#define GYRO_1_SPI_BUS          BUS_SPI4
#define GYRO_1_CS_PIN           PE4
#define GYRO_1_EXTI_PIN         PD10
#define GYRO_1_ALIGN            CW270_DEG

#define GYRO_2_SPI_BUS          BUS_SPI2
#define GYRO_2_CS_PIN           PB9
#define GYRO_2_EXTI_PIN         PD11
#define GYRO_2_ALIGN            CW0_DEG

// *************** I2C ****************************
#define USE_I2C

#define USE_I2C_DEVICE_1
#define I2C1_SCL                PB8
#define I2C1_SDA                PB7

#define USE_I2C_DEVICE_4
#define I2C4_SCL                PD12
#define I2C4_SDA                PD13
// Only I2C4 is routed to the external connectors.
#define DEFAULT_I2C_BUS         BUS_I2C4

// The onboard DPS368 uses the DPS310 driver.
#define USE_BARO
#define BARO_I2C_BUS            BUS_I2C1
#define USE_BARO_DPS310
#define DPS310_I2C_ADDR         (0x77)

#define USE_MAG
#define USE_MAG_IST8310
#define IST8310_I2C_BUS         BUS_I2C1

// *************** SD card ************************
#define USE_SDCARD
#define USE_SDCARD_SDIO
#define SDCARD_SDIO_DEVICE      SDIODEV_2
#define SDCARD_SDIO_4BIT
#define SDCARD_SDIO2_CK_ALT     // PD6 for CK, keep CMD on PA0 as PD7 is SPI1 MOSI.
#define SDCARD_DETECT_PIN       PA15
#define SDCARD_DETECT_INVERTED
#define ENABLE_BLACKBOX_LOGGING_ON_SDCARD_BY_DEFAULT

// *************** OSD (STM32G431) ****************
#define USE_MAX7456
#define MAX7456_SPI_BUS         BUS_SPI1
#define MAX7456_CS_PIN          PA4
#define MAX7456_SPI_FLAGS       DEVFLAGS_NONE   // SPI mode 3

// *************** Serial ports *******************
#define USE_VCP

#define USE_UART1
#define UART1_TX_PIN            PA9  // Test point only. The ESC connector carries RX.
#define UART1_RX_PIN            PA10

#define USE_UART2
#define UART2_TX_PIN            PD5
#define UART2_RX_PIN            PA3

#define USE_UART3
#define UART3_TX_PIN            PD8
#define UART3_RX_PIN            PD9

#define USE_UART4
#define UART4_TX_PIN            PC10
#define UART4_RX_PIN            PC11

#define USE_UART5
#define UART5_TX_PIN            PB6
#define UART5_RX_PIN            PD2

#define USE_UART7
#define UART7_TX_PIN            PE8
#define UART7_RX_PIN            PE7

#define USE_UART8
#define UART8_TX_PIN            PE1
#define UART8_RX_PIN            PE0

#define SERIAL_PORT_COUNT       8   // Seven UARTs and USB VCP

#define GPS_UART                SERIAL_PORT_USART3
#define DEFAULT_RX_TYPE         RX_TYPE_SERIAL
#define SERIALRX_UART           SERIAL_PORT_USART4
#define SERIALRX_PROVIDER       SERIALRX_CRSF

// *************** ADC ****************************
#define USE_ADC
#define ADC_INSTANCE            ADC1

#define ADC_CHANNEL_1_PIN       PC0
#define ADC_CHANNEL_2_PIN       PB0
#define ADC_CHANNEL_3_PIN       PB1

#define VBAT_ADC_CHANNEL        ADC_CHN_1
#define CURRENT_METER_ADC_CHANNEL ADC_CHN_2
#define RSSI_ADC_CHANNEL        ADC_CHN_3

#define VBAT_SCALE_DEFAULT      1700  // R44 (160 kOhm) and R46 (10 kOhm) form a 17:1 divider.

// *************** CAN (TLE9251VLE) ***************
#define USE_DRONECAN
#define CAN1_RX                 PD0
#define CAN1_TX                 PD1

// *************** LED strip **********************
#define USE_LED_STRIP
#define WS2811_PIN              PB10

// *************** VTX / 12V BEC power ************
// Q3 inverts PC12. Leave PINIO non-inverted so the 12 V rail is on at boot.
#define USE_PINIO
#define USE_PINIOBOX
#define PINIO1_PIN              PC12

// *************** Features ***********************
#define DEFAULT_FEATURES        (FEATURE_TELEMETRY | FEATURE_CURRENT_METER | FEATURE_VBAT | FEATURE_BLACKBOX)

#define USE_SERIAL_4WAY_BLHELI_INTERFACE
#define USE_ESC_SENSOR
#define USE_DSHOT

#define TARGET_IO_PORTA         (0xffff & ~(BIT(13) | BIT(14)))
#define TARGET_IO_PORTB         0xffff
#define TARGET_IO_PORTC         0xffff
#define TARGET_IO_PORTD         0xffff
#define TARGET_IO_PORTE         0xffff

#define MAX_PWM_OUTPUT_PORTS    8
