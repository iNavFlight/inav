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

#define TARGET_BOARD_IDENTIFIER "GFF4"
#define USBD_PRODUCT_STRING     "ACCTON_GFF4"

// ******** Board LEDs **********************
#define LED0                    PB3
#define LED1                    PC4

// ******* Beeper ***********
#define BEEPER                          PB15
#define BEEPER_INVERTED

// ******* SPI ********
#define USE_SPI

#define USE_SPI_DEVICE_1
#define SPI1_SCK_PIN                    PA5
#define SPI1_MISO_PIN                   PA6
#define SPI1_MOSI_PIN                   PA7

#define USE_SPI_DEVICE_2
#define SPI2_SCK_PIN                    PB13
#define SPI2_MISO_PIN                   PC2
#define SPI2_MOSI_PIN                   PC3

#define USE_SPI_DEVICE_3
#define SPI3_SCK_PIN                    PC10
#define SPI3_MISO_PIN                   PC11
#define SPI3_MOSI_PIN                   PC12

// ************ IMU ******************************
#define USE_HARDWARE_PREBOOT_SETUP
#define USE_TARGET_IMU_HARDWARE_DESCRIPTORS
#define USE_IMU_ICM42605
#define USE_IMU_ICM56686
#define USE_IMU_LSM6DXX

// U3 accepts ICM-42688-P, ICM-56686 or LSM6DSK320X. Leave PB14 (CLKIN / INT2) undriven.
#define GYRO_1_SPI_BUS                  BUS_SPI1
#define GYRO_1_CS_PIN                   PA4
#define GYRO_1_EXTI_PIN                 PC15
#define GYRO_1_ALIGN                    CW0_DEG

// ************** OSD ****************************
#define USE_MAX7456
#define MAX7456_SPI_BUS                 BUS_SPI2
#define MAX7456_CS_PIN                  PB12

// *************** I2C ***************************
#define USE_I2C

#define USE_I2C_DEVICE_1
#define I2C1_SCL                        PB6
#define I2C1_SDA                        PB7

#define USE_BARO
#define BARO_I2C_BUS                    BUS_I2C1
#define USE_BARO_DPS310
#if FC_VERSION_MAJOR < 10
// The original 9.1 driver probes only one address. Use the S1-open default.
#define DPS310_I2C_ADDR                 0x77
#endif

#define USE_MAG
#define USE_TARGET_MAG_HARDWARE_DESCRIPTORS
#define MAG_I2C_BUS                     BUS_I2C1
#define USE_MAG_IST8310

// *************** Serial ports *******************
#define USE_VCP

#define USE_UART1
#define UART1_TX_PIN                    PA9     // TP7 only
#define UART1_RX_PIN                    PA10

#define USE_UART2
#define UART2_TX_PIN                    PA2
#define UART2_RX_PIN                    PA3

#define USE_UART3
#define UART3_TX_PIN                    PB10
#define UART3_RX_PIN                    PB11

#define USE_UART4
#define UART4_TX_PIN                    PA0
#define UART4_RX_PIN                    PA1

#define USE_UART5
#define UART5_RX_PIN                    PD2
#define UART5_TX_PIN                    NONE

#define SERIAL_PORT_COUNT               6       // USB VCP, UART1-4 and UART5 RX

#define GPS_UART                SERIAL_PORT_USART2
#define DEFAULT_RX_TYPE         RX_TYPE_SERIAL
#define SERIALRX_UART           SERIAL_PORT_USART4
#define SERIALRX_PROVIDER       SERIALRX_CRSF

// *************** ADC ****************************
#define USE_ADC
// PC0/PC1 are shared by ADC1 and ADC3. The F4 driver uses ADC1 on DMA2 stream 0.
#define ADC_INSTANCE                    ADC1
#define ADC_CHANNEL_1_PIN               PC0
#define ADC_CHANNEL_2_PIN               PC1

#define VBAT_ADC_CHANNEL                ADC_CHN_1
#define CURRENT_METER_ADC_CHANNEL       ADC_CHN_2

// *************** LED strip **********************
#define USE_LED_STRIP
#define WS2811_PIN              PA8

// ******* FLASH ********
#define USE_FLASHFS
// The W25N driver also detects the 2 Gbit Macronix MX35LF2GE4AD.
#define USE_FLASH_W25N01G
#define W25N01G_SPI_BUS                 BUS_SPI3
#define W25N01G_CS_PIN                  PA15
#define ENABLE_BLACKBOX_LOGGING_ON_SPIFLASH_BY_DEFAULT

// ******* FEATURES ********
#define TARGET_IO_PORTA         (0xffff & ~(BIT(13) | BIT(14)))
#define TARGET_IO_PORTB         0xffff
#define TARGET_IO_PORTC         0xffff
#define TARGET_IO_PORTD         BIT(2)

#define MAX_PWM_OUTPUT_PORTS            8

#define DEFAULT_FEATURES        (FEATURE_OSD | FEATURE_TELEMETRY | FEATURE_CURRENT_METER | FEATURE_VBAT | FEATURE_BLACKBOX)

// ESC-related features
#define USE_DSHOT
#define USE_ESC_SENSOR
#define USE_SERIAL_4WAY_BLHELI_INTERFACE

// *************** VTX ************
#define USE_PINIO
#define USE_PINIOBOX
// U12 EN is active high. Keep 9 V on until USER1 is activated.
#define PINIO1_PIN              PB2
#define PINIO1_FLAGS            PINIO_FLAGS_INVERTED
