# Accton Godwit GFH7 (FCS220 H7 R0A)

Build target `ACCTON_GFH7` uses the INAV STM32H743xI profile for the STM32H753VIH6
with 2 MiB of flash and a 16 MHz crystal.

## Sensors

| Bus | Device | Configuration |
| --- | --- | --- |
| SPI2 (IMU2) | LSM6DSK320X or ICM-42688-P | Default, `gyro_to_use = 1`, CW0 |
| SPI4 (IMU1) | LSM6DSK320X or ICM-42688-P | `gyro_to_use = 0`, CW270 |
| I2C1 | DPS368 | DPS310 driver at 0x77 |
| I2C1 | IST8310 (optional) | 0x0C, CW270 |
| I2C4 | External sensors | Shared by the GPS and I2C connectors |

Either footprint can be populated alone or in combination. At boot the board
checks the selected footprint first (normally an LSM6DSK320X on IMU2). If it
does not respond with a supported ID, the board checks the other footprint.
INAV saves the working selection and uses it for both gyro and accelerometer.

An automatic change of footprint or a mismatch with the saved accelerometer
driver clears the old IMU calibration and enables gyro calibration on startup.
`acc_hardware = NONE` is kept across boots, including when detection falls back
to the other socket. If a boot finds no IMU while `acc_hardware` is still
`AUTO`, the saved setting is left so a later boot can detect the sensor again.
Recalibrate the accelerometer after replacing or switching IMUs, including
manual changes between two sensors of the same type.

With two IMUs installed, `gyro_secondary_enabled` defaults to `OFF`. Enabling it
logs the other gyro to Blackbox as `gyroRaw2`. INAV does not switch IMUs in flight.

## Connections and defaults

| Port | Connection | Default assignment |
| --- | --- | --- |
| USB VCP | USB-C | MSP |
| UART1 | Main ESC telemetry (RX) | ESC sensor |
| UART2 | Pads | Unassigned |
| UART3 | GPS | GPS port, enable the GPS feature separately |
| UART4 | ELRS | CRSF receiver |
| UART5 | SBUS, shared with VTX connectors | Unassigned |
| UART7 | Telemetry | Unassigned |
| UART8 | Digital VTX | Unassigned |

- J5 carries outputs 1–4 (TIM1). J8 carries outputs 5–8 (TIM8). PB10 drives the LED strip.
- Blackbox uses the microSD card on SDMMC2. Analog OSD uses MAX7456-compatible firmware on the STM32G431 and is disabled by default.
- **USER1 cuts power to the 12 V VTX rail.** The rail is on at startup.
- The 160 kΩ / 10 kΩ divider gives `vbat_scale = 1700`. Check the value if reusing a saved configuration.
  Calibrate the current scale for the ESC connected to J5.
