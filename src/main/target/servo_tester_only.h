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

/*
 * What a SERVO_TESTER=ONLY build leaves out. It reads the settings the regular
 * firmware stored and has to keep the same outputs free for motors. So nothing may go
 * that changes the layout or the validation of the parameter groups the outputs, the
 * ports or the battery depend on: USE_AUTO_TRANSITION, USE_PROGRAMMING_FRAMEWORK and
 * USE_MOTOR_SRXL2 stay for that. The gyro (except for the loop time), navigation and the
 * end of the receiver group do come out wrong, nothing uses them.
 */

// The fake IMU keeps the main loop running, also on a board whose own one fails
#undef USE_IMU_MPU6000
#undef USE_IMU_MPU6500
#undef USE_IMU_MPU9250
#undef USE_IMU_ICM20689
#undef USE_IMU_ICM40609D
#undef USE_IMU_ICM42605
#undef USE_IMU_ICM45686
#undef USE_IMU_ICM56686
#undef USE_IMU_BMI088
#undef USE_IMU_BMI160
#undef USE_IMU_BMI270
#undef USE_IMU_LSM6DXX
#undef USE_SPI_DATA_READY
#define USE_IMU_FAKE

// Sensors. Where the estimators or the targets need the sensor's own code, only its drivers go
#undef USE_BARO_ALL
#undef USE_BARO_BMP085
#undef USE_BARO_BMP280
#undef USE_BARO_BMP388
#undef USE_BARO_BMP390
#undef USE_BARO_DPS310
#undef USE_BARO_LPS25H
#undef USE_BARO_MS5607
#undef USE_BARO_MS5611
#undef USE_BARO_SPI_BMP280
#undef USE_BARO_SPL06
#undef USE_DUAL_MAG
#undef USE_MAG_ALL
#undef USE_MAG_AK8963
#undef USE_MAG_AK8975
#undef USE_MAG_HMC5883
#undef USE_MAG_IST8308
#undef USE_MAG_IST8310
#undef USE_MAG_LIS2MDL
#undef USE_MAG_LIS3MDL
#undef USE_MAG_MAG3110
#undef USE_MAG_MLX90393
#undef USE_MAG_MPU9250
#undef USE_MAG_QMC5883
#undef USE_MAG_QMC5883P
#undef USE_MAG_RM3100
#undef USE_MAG_VCM5883
#undef USE_GPS_PROTO_MSP
#undef USE_GPS_PROTO_UBLOX
#undef USE_ADSB
#undef USE_PITOT_ADC
#undef USE_PITOT_MS4525
#undef USE_PITOT_MS5525
#undef USE_PITOT_MSP
#undef USE_PITOT_DLVR
#undef USE_PITOT_VIRTUAL
#undef USE_RANGEFINDER_BENEWAKE
#undef USE_RANGEFINDER_MSP
#undef USE_RANGEFINDER_NANORADAR
#undef USE_RANGEFINDER_SRF10
#undef USE_RANGEFINDER_TERARANGER_EVO_I2C
#undef USE_RANGEFINDER_TOF10120_I2C
#undef USE_RANGEFINDER_US42
#undef USE_RANGEFINDER_USD1_V0
#undef USE_RANGEFINDER_VL53L0X
#undef USE_RANGEFINDER_VL53L1X
#undef USE_OPFLOW_CXOF
#undef USE_OPFLOW_MSP
#undef USE_1WIRE
#undef USE_TEMPERATURE_SENSOR
#undef USE_SMARTPORT_MASTER

// Receivers and telemetry
#undef USE_SERIALRX_CRSF
#undef USE_SERIALRX_FPORT
#undef USE_SERIALRX_FPORT2
#undef USE_SERIALRX_GHST
#undef USE_SERIALRX_IBUS
#undef USE_SERIALRX_JETIEXBUS
#undef USE_SERIALRX_MAVLINK
#undef USE_SERIALRX_SBUS
#undef USE_SERIALRX_SPEKTRUM
#undef USE_SERIALRX_SRXL2
#undef USE_SERIALRX_SUMD
#undef USE_RX_MSP
#undef USE_MSP_RC_OVERRIDE
#undef USE_MSP_OVER_TELEMETRY
#undef USE_TELEMETRY
#undef USE_TELEMETRY_CRSF
#undef USE_TELEMETRY_GHST
#undef USE_TELEMETRY_HOTT
#undef USE_TELEMETRY_IBUS
#undef USE_TELEMETRY_JETIEXBUS
#undef USE_TELEMETRY_LTM
#undef USE_TELEMETRY_MAVLINK
#undef USE_TELEMETRY_SBUS2
#undef USE_TELEMETRY_SIM
#undef USE_TELEMETRY_SMARTPORT
#undef USE_TELEMETRY_SRXL
#undef USE_HEADTRACKER
#undef USE_HEADTRACKER_MSP
#undef USE_HEADTRACKER_SERIAL
#undef USE_SERIAL_GIMBAL

// Displays and video
#undef USE_OSD
#undef USE_MAX7456
#undef USE_FRSKYOSD
#undef USE_DJI_HD_OSD
#undef USE_MSP_OSD
#undef USE_CMS
#undef USE_DASHBOARD
#undef USE_OLED_UG2864
#undef USE_VTX_CONTROL
#undef USE_VTX_COMMON
#undef USE_VTX_FFPV
#undef USE_VTX_MSP
#undef USE_VTX_SMARTAUDIO
#undef USE_VTX_TRAMP
#undef USE_RCDEVICE

// Logging
#undef USE_FLASHFS
#undef USE_USB_MSC
#undef USE_LOG
#undef USE_SERIAL_PASSTHROUGH
#undef USE_SERIAL_4WAY_BLHELI_INTERFACE

// Flight
#undef USE_GEOZONE
#undef USE_SAFE_HOME
#undef USE_FW_AUTOLAND
#undef USE_MULTI_MISSION
#undef USE_WIND_ESTIMATOR
#undef USE_DYNAMIC_FILTERS
#undef USE_SIMULATOR

// SITL links every file, also those that call into these
#ifndef SITL_BUILD
#undef USE_BLACKBOX
#undef USE_DRONECAN
#undef USE_RANGEFINDER_FAKE
#undef USE_RX_SIM
#undef USE_SDCARD
#endif
