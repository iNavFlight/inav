# Board - UMDEMO47F_V03

## Specification

* **MCU**: Unicmicro UM3247F (Cortex-M4F, 336 MHz, 512 KB internal Flash + 512 KB in-package QSPI XIP Flash, 128 KB SRAM1 + 32 KB SRAM2 + 32 KB SRAM3)
* **Board identifier**: `UMIC`
* **IMU**: Auto-detected on SPI1 (`MPU6000`, `ICM42605` / `ICM42688P`; `CW90_DEG`)
* **Barometer / Magnetometer**: Auto-detected on I2C1 (`PB8` SCL, `PB9` SDA)
* **OSD**: AT7456E / MAX7456 on SPI3
* **Blackbox**: SPI NOR Flash on SPI2
* **Serial ports**: USB VCP + 6 hardware UARTs (`UART1`–`UART6`)
* **CAN / DroneCAN**: `CAN2` (`PB12` RX, `PB13` TX) with onboard `SN65HVD230` transceiver
* **PINIO**: `USER1` on `PC13`, `USER2` on `PC15`
* **Outputs**: 8 motor/servo outputs (`S1`–`S8`)

## Pinout Summary

| Function | Pins / Configuration |
|---|---|
| Status LEDs / Beeper | `PB2`, `PB1` / `PC8` (active high) |
| SPI1 (IMU) | SCK `PA5`, MISO `PA6`, MOSI `PA7`, CS `PA4` (`CW90_DEG`) |
| SPI2 (Blackbox Flash) | SCK `PB10`, MISO `PB14`, MOSI `PB15`, CS `PB0` |
| SPI3 (MAX7456 OSD) | SCK `PB3`, MISO `PB4`, MOSI `PB5`, CS `PC9` |
| I2C1 (Baro / Mag / External) | SCL `PB8`, SDA `PB9` |
| UART1 | TX `PB6`, RX `PA10`; half-duplex RX companion `PB7` (internal pull-up) |
| UART2 | TX `PA2`, RX `PA3` |
| UART3 | TX `PC10`, RX `PC11` |
| UART4 | TX `PA0`, RX `PA1` |
| UART5 | TX `PC12`, RX `PD2` |
| UART6 | TX `PC6`, RX `PC7` (onboard fixed SBUS hardware inverter on RX) |
| CAN2 (DroneCAN) | RX `PB12`, TX `PB13` (onboard `SN65HVD230`, always enabled) |
| ADC (VBAT / Current) | `PC0` (`vbat_scale = 1100`) / `PC1` (`current_meter_scale = 170`) |
| PINIO (`USER1` / `USER2`) | `PC13` / `PC15` |

> **Note on UART1 Half-Duplex**: The UM324xF 16550 UART has no internal single-wire TX/RX mux. When `UART1` is used in half-duplex mode (e.g., SmartAudio / Tramp / SmartPort / SRXL2), `PB6` (TX) and `PB7` (`UART1_BIDIR_RX_PIN`) are bridged on the board: the driver disconnects `PB7` during TX and uses `LPTIM2` to poll `LSR.TEMT` before reconnecting `PB7` and releasing `PB6` back to input (pull-up bias via `UART1_BIDIR_PULLUP`).

## Motor and Servo Outputs

| Output | Pin | Timer | DMA | Notes |
|---|---|---|---|---|
| S1 | `PD7` | `TIM13` CH1 | DMA1 CH0 | Shares `TIM13` with S2–S4 |
| S2 | `PD8` | `TIM13` CH2 | DMA1 CH1 | Shares `TIM13` with S1, S3, S4 |
| S3 | `PD9` | `TIM13` CH3 | DMA1 CH2 | Shares `TIM13` with S1, S2, S4 |
| S4 | `PD10` | `TIM13` CH4 | DMA1 CH3 | Shares `TIM13` with S1–S3 |
| S5 | `PE3` | `TIM9` CH3 | DMA2 CH0 | Shares `TIM9` with S6–S8 |
| S6 | `PE4` | `TIM9` CH4 | DMA2 CH1 | Shares `TIM9` with S5, S7, S8 |
| S7 | `PE5` | `TIM9` CH1 | DMA2 CH2 | Shares `TIM9` with S5, S6, S8 |
| S8 | `PE6` | `TIM9` CH2 | DMA2 CH3 | Shares `TIM9` with S5–S7 |

* `S1`–`S4` share `TIM13` and `S5`–`S8` share `TIM9` (for example: 4 DShot motors on `S1`–`S4` and 4 servos on `S5`–`S8`, or 8 DShot motors across `S1`–`S8`).
* The `PC4` LED strip pad (`TIM10` CH1) shares DMA2 hardware handshake line 11 with `TIM9` CH2 (`S8`) and is omitted so all 8 outputs remain DShot-capable.

## Firmware Artifact Layout

Hot flight-control code resides in the 512 KB internal Flash (`0x08000000`) while cold code (CLI, CMS, MSP, telemetry, USB MSC, 4-way ESC passthrough) executes in place from the in-package 512 KB QSPI Flash (LMA `0x38000000`, XIP VMA `0x00080000`):

* `inav_<version>_UMDEMO47F_V03.hex` contains both regions for single-step flashing.
* `make UMDEMO47F_V03.bin` emits `inav_<version>_UMDEMO47F_V03.bin` (internal Flash) and `inav_<version>_UMDEMO47F_V03_qspi.bin` (QSPI Flash).
