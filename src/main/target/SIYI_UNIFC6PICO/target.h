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

/*
 * SIYI UniFC 6 PICO
 * STM32H743IIK6, 16 MHz HSE, no IO co-processor.
 * Pin mapping derived from the ArduPilot hwdef (SIYI-UniFC-6-PICO)
 * and the PX4 board support package (boards/siyi/unifc-6-pico).
 */

#pragma once

#define TARGET_BOARD_IDENTIFIER "SU6P"
#define USBD_PRODUCT_STRING     "SIYI UniFC 6 PICO"

// Sensor power rails must be switched on before the sensors are probed
#define USE_HARDWARE_PREBOOT_SETUP
#define USE_TARGET_CONFIG

// *************** LEDs (RGB, active low) ************
#define LED0                    PH4     // blue
#define LED1                    PH3     // green
#define LED2                    PH2     // red

// *************** Beeper (ALARM output, PWM) *******
#define BEEPER                  PF6
#define BEEPER_PWM_FREQUENCY    2500

// *************** IMU generic ***********************
// Two IMUs, selectable with "set gyro_to_use":
//   0 = BMI088 (default), 1 = ICM-45686
#define USE_TARGET_IMU_HARDWARE_DESCRIPTORS
#define USE_DUAL_GYRO

// *************** SPI1: BMI088 **********************
#define USE_SPI
#define USE_SPI_DEVICE_1
#define SPI1_SCK_PIN            PG11
#define SPI1_MISO_PIN           PG9
#define SPI1_MOSI_PIN           PD7

#define USE_IMU_BMI088
// Verified on hardware (ArduPilot rotation names are not directly comparable)
#define IMU_BMI088_ALIGN        CW270_DEG_FLIP
#define BMI088_SPI_BUS          BUS_SPI1
#define BMI088_GYRO_CS_PIN      PA10
#define BMI088_GYRO_EXTI_PIN    PG6
#define BMI088_ACC_CS_PIN       PG4
#define BMI088_ACC_EXTI_PIN     PG5

// *************** SPI4: ICM-45686 *******************
#define USE_SPI_DEVICE_4
#define SPI4_SCK_PIN            PE2
#define SPI4_MISO_PIN           PE5
#define SPI4_MOSI_PIN           PE6

#define USE_IMU_ICM45686
// Verified on hardware (ArduPilot rotation names are not directly comparable)
#define IMU_ICM45686_ALIGN      CW180_DEG
#define ICM45686_SPI_BUS        BUS_SPI4
#define ICM45686_CS_PIN         PE3
#define ICM45686_EXTI_PIN       PC13

// SPI5 carries a FRAM (FM25V02, PF10 CS) - not used by INAV

// *************** SDMMC1: Blackbox ******************
#define USE_SDCARD
#define USE_SDCARD_SDIO
#define SDCARD_SDIO_DEVICE      SDIODEV_1
#define SDCARD_SDIO_4BIT
#define ENABLE_BLACKBOX_LOGGING_ON_SDCARD_BY_DEFAULT

// *************** I2C *******************************
// I2C1: GPS1 connector (external compass)
// I2C2: "I2C" connector + onboard ICP-20100 #2 (0x64)
// I2C3: internal - ICP-20100 #1 (0x63) + IST8310 (0x0E)
// I2C4: GPS2 connector
#define USE_I2C
#define USE_I2C_DEVICE_1
#define I2C1_SCL                PB8
#define I2C1_SDA                PB7

#define USE_I2C_DEVICE_2
#define I2C2_SCL                PF1
#define I2C2_SDA                PF0

#define USE_I2C_DEVICE_3
#define I2C3_SCL                PH7
#define I2C3_SDA                PH8

#define USE_I2C_DEVICE_4
#define I2C4_SCL                PF14
#define I2C4_SDA                PF15

// Onboard baro: ICP-20100 #1 on the internal I2C3 (0x63).
// External baros (I2C connector) are probed on I2C2.
#define USE_BARO
#define BARO_I2C_BUS            BUS_I2C2
#define USE_BARO_ICP201XX
#define ICP201XX_I2C_BUS        BUS_I2C3
#define ICP201XX_I2C_ADDR       0x63
#define USE_BARO_BMP280
#define USE_BARO_BMP388
#define USE_BARO_DPS310
#define USE_BARO_SPL06
#define USE_BARO_MS5611

#define USE_MAG
#define MAG_I2C_BUS             BUS_I2C1    // external compass on GPS1
#define IST8310_I2C_BUS         BUS_I2C3    // onboard IST8310
#define USE_MAG_ALL

#define TEMPERATURE_I2C_BUS     BUS_I2C2
#define PITOT_I2C_BUS           BUS_I2C2

#define USE_RANGEFINDER
#define RANGEFINDER_I2C_BUS     BUS_I2C2

// *************** UART ******************************
#define USE_VCP

#define USE_UART1                       // GPS1
#define UART1_TX_PIN            PB14
#define UART1_RX_PIN            PB15

#define USE_UART2                       // TELEM1
#define UART2_TX_PIN            PD5
#define UART2_RX_PIN            PD6

#define USE_UART3                       // SERIAL5
#define UART3_TX_PIN            PD8
#define UART3_RX_PIN            PD9

#define USE_UART4                       // GPS2
#define UART4_TX_PIN            PB9
#define UART4_RX_PIN            PI9

#define USE_UART6                       // TELEM2
#define UART6_TX_PIN            PC6
#define UART6_RX_PIN            PC7

#define USE_UART8                       // RC IN (RX only on connector)
#define UART8_TX_PIN            PE1
#define UART8_RX_PIN            PE0

#define SERIAL_PORT_COUNT       7       // VCP + 6 UARTs

#define DEFAULT_RX_TYPE         RX_TYPE_SERIAL
#define SERIALRX_PROVIDER       SERIALRX_SBUS
#define SERIALRX_UART           SERIAL_PORT_USART8

// *************** ADC *******************************
#define USE_ADC
#define ADC_INSTANCE            ADC1

#define ADC_CHANNEL_1_PIN       PF12    // VBAT  (ADC1_INP6)
#define ADC_CHANNEL_2_PIN       PF11    // CURR  (ADC1_INP2)

#define VBAT_ADC_CHANNEL            ADC_CHN_1
#define CURRENT_METER_ADC_CHANNEL   ADC_CHN_2

#define VBAT_SCALE_DEFAULT          1853    // calibrated on hardware (ArduPilot BATT_VOLT_MULT 18.182)
#define CURRENT_METER_SCALE         275     // 36.364 A/V (ArduPilot BATT_AMP_PERVLT)

// *************** CAN (DroneCAN) ********************
// CAN1 = "CAN1" connector. CAN2 (PB5/PB6) is not supported by INAV.
#define USE_DRONECAN
#define CAN1_RX                 PD0
#define CAN1_TX                 PD1
#define CAN1_STANDBY            PG15    // transceiver silent pin, driven low by the driver

// *************** PINIO *****************************
// PE12 selects the PWM signal level: low = 3.3 V (default), high = 5 V
#define USE_PINIO
#define USE_PINIOBOX
#define PINIO1_PIN              PE12

#define DEFAULT_FEATURES        (FEATURE_TELEMETRY | FEATURE_CURRENT_METER | FEATURE_VBAT | FEATURE_BLACKBOX | FEATURE_GPS)

#define USE_SERIAL_4WAY_BLHELI_INTERFACE

#define TARGET_IO_PORTA 0xffff
#define TARGET_IO_PORTB 0xffff
#define TARGET_IO_PORTC 0xffff
#define TARGET_IO_PORTD 0xffff
#define TARGET_IO_PORTE 0xffff
#define TARGET_IO_PORTF 0xffff
#define TARGET_IO_PORTG 0xffff
#define TARGET_IO_PORTH 0xffff
#define TARGET_IO_PORTI 0xffff

#define MAX_PWM_OUTPUT_PORTS    14
#define USE_DSHOT
#define USE_ESC_SENSOR
