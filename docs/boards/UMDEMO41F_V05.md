# Board - UMDEMO41F_V05

## Specification

* **MCU**: Unicmicro UM3241F-RGT6 (Cortex-M4F, 288 MHz, 512 KB internal Flash + 512 KB in-package QSPI XIP Flash, 128 KB SRAM1 + 32 KB SRAM2 + 32 KB SRAM3)
* **Board identifier**: `UMIC`
* **IMU**: Auto-detected on SPI3 (`MPU6000`, `ICM42605` / `ICM42688P`, `BMI270`, `LSM6DXX`; `CW180_DEG`)
* **Barometer / Magnetometer**: Auto-detected on I2C2 (`PB14` SCL, `PB15` SDA)
* **OSD**: AT7456E / MAX7456 on SPI1
* **Blackbox**: SPI NOR Flash on SPI2
* **Serial ports**: USB VCP + 6 hardware UARTs (`UART1`–`UART6`)
* **Outputs**: 6 motor/servo outputs (`S1`–`S6`) + WS2811/WS2812 LED strip

## Pinout Summary

| Function | Pins / Configuration |
|---|---|
| Status LEDs / Beeper | `PC5`, `PC4` / `PE7` (active high) |
| SPI1 (MAX7456 OSD) | SCK `PA5`, MISO `PA6`, MOSI `PA7`, CS `PA4` |
| SPI2 (Blackbox Flash) | SCK `PB10`, MISO `PC2`, MOSI `PC3`, CS `PC15` |
| SPI3 (IMU) | SCK `PC10`, MISO `PC11`, MOSI `PB5`, CS `PC14` (`CW180_DEG`) |
| I2C2 (Baro / Mag / External) | SCL `PB14`, SDA `PB15` |
| UART1 | TX `PB6`, RX `PA10`; half-duplex RX companion `PB7` (internal pull-up) |
| UART2 | TX `PA2`, RX `PA3` |
| UART3 | TX `PD8`, RX `PB11` |
| UART4 | TX `PA0`, RX `PA1` |
| UART5 | TX `PC12`, RX `PD2` |
| UART6 | TX `PC6`, RX `PC7` (onboard fixed SBUS hardware inverter on RX) |
| ADC (VBAT / Current) | `PC0` (`vbat_scale = 1100`) / `PC1` (`current_meter_scale = 170`) |
| LED Strip | `PE5` (`TIM9` CH1, DMA2 CH1) |

> **Note on UART1 Half-Duplex**: The UM324xF 16550 UART has no internal single-wire TX/RX mux. When `UART1` is used in half-duplex mode (e.g., SmartAudio / Tramp / SmartPort / SRXL2), `PB6` (TX) and `PB7` (`UART1_BIDIR_RX_PIN`) are bridged on the board: the driver disconnects `PB7` during TX and uses `LPTIM2` to poll `LSR.TEMT` before reconnecting `PB7` and releasing `PB6` back to input (pull-up bias via `UART1_BIDIR_PULLUP`).

## Motor and Servo Outputs

| Output | Pin | Timer | DMA | Notes |
|---|---|---|---|---|
| S1 | `PB0` | `TIM13` CH3 | DMA1 CH0 | Shares `TIM13` with S2–S4 |
| S2 | `PB1` | `TIM13` CH4 | DMA1 CH1 | Shares `TIM13` with S1, S3, S4 |
| S3 | `PB2` | `TIM13` CH1 | DMA1 CH2 | Shares `TIM13` with S1, S2, S4 |
| S4 | `PB3` | `TIM13` CH2 | DMA1 CH3 | Shares `TIM13` with S1–S3 |
| S5 | `PB8` | `TIM10` CH1 | DMA2 CH2 | Independent timer |
| S6 | `PB9` | `TIM11` CH1 | DMA2 CH0 | Independent timer |

Because `S1`–`S4` share `TIM13`, they must be used in the same output class (e.g., 4 motors on `S1`–`S4`, with `S5` and `S6` available either as additional motors or as independent 50 Hz servo outputs).

## Firmware Artifact Layout

Hot flight-control code resides in the 512 KB internal Flash (`0x08000000`) while cold code (CLI, CMS, MSP, telemetry, USB MSC, 4-way ESC passthrough) executes in place from the in-package 512 KB QSPI Flash (LMA `0x38000000`, XIP VMA `0x00080000`):

* `inav_<version>_UMDEMO41F_V05.hex` contains both regions for single-step flashing.
* `make UMDEMO41F_V05.bin` emits `inav_<version>_UMDEMO41F_V05.bin` (internal Flash) and `inav_<version>_UMDEMO41F_V05_qspi.bin` (QSPI Flash).
