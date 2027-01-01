# Board - FlyingRC H7Wlite V2

Use `FLYINGRCH7WLITEV2` (board ID `H7W2`) for the STM32H743-based H7Wlite V2.
Check the board revision and IMU markings before flashing. Support for the
ICM parts below does not imply that every H7Wlite revision has the same pinout.

## IMUs

| `gyro_to_use` | SPI bus | CS | V2 | Earlier sensor option |
|---|---|---|---|---|
| 0 (default) | SPI1 | PC15 | BMI270 | ICM42688P |
| 1 | SPI4 | PC13 | BMI270 | ICM42605 |

INAV uses the selected IMU for flight control. The optional
`gyro_secondary_enabled` setting records the other gyro in Blackbox;
it does not fuse both sensors. Verify orientation in the Configurator
after changing the selected IMU.

## Ports and peripherals

| Interface | Pins | Function |
|---|---|---|
| I2C1 | PB6 SCL, PB7 SDA | CL1/DA1 on the GPS connector |
| I2C2 | PB10 SCL, PB11 SDA | CL2/DA2, shared with the SPA06-003 barometer and QMC5883P compass |
| CAN1 | PD0 RX, PD1 TX, PD3 standby | DroneCAN; PD3 is driven low for normal operation |
| SPI2 | PB12 CS | MAX7456-compatible analog OSD |
| SDMMC1 | 4-bit mode | microSD Blackbox logging |
| PINIO | PD10, PD11 | USER1, USER2 |
| LEDs | PE3, PE4 | Status LEDs |
| LED strip | PA8 | S13 (LED), 5V, G for WS2812 |
| Buzzer | PA15 | PWM beeper |

## Serial ports

| Port | TX | RX | Board labels and typical use |
|---|---|---|---|
| UART1 | PA9 | PA10 | T1/R1, digital VTX (9V, G) |
| UART2 | PD5 | PD6 | T2/R2, GPS |
| UART3 | PD8 | PD9 | T3/R3 |
| UART4 | PB9 | PB8 | R4 beside S1/S2 is the UART4 RX pad |
| UART6 | PC6 | PC7 | T6/R6, ExpressLRS receiver (4V5, G) |
| UART7 | PE8 | PE7 | T7/R7 (5V, G) |
| UART8 | PE1 | PE0 | R8, optional SBUS from the digital VTX |

The default receiver is CRSF on UART6. Connect receiver TX to R6 and RX to T6.
SoftSerial1 shares T6 (PC6); do not enable it while UART6 is in use.

## Wiring example

The H7Wlite MK2 manual shows both video options and the power distribution
board (PDB). Use the drawing to trace signals, not to identify the board
revision. Check the labels on your board and PDB before connecting power.

![H7Wlite wiring example with GPS, ExpressLRS, video, ESC and PDB](../assets/images/flyingrch7wlitev2_wiring.png)

- **Analog video:** Connect the camera's video output to C0 or C1 and the
  transmitter's video input to VTX. The three video rows use 9V and G.
- **Digital video:** Connect T1 to the air unit's RX and R1 to its TX.
  If using the air unit as the receiver, connect its SBUS output to R8
  and configure serial RX on UART8 instead of UART6.
- **Power:** Connect the battery to BAT+ and BAT- on the PDB and the ESC
  to ESC+ and ESC-. The ESC signal in this example goes to S1.

## CAN and GPS connectors

I2C2 and CAN use separate GH1.25 connectors. Check pin 1 on the board before
wiring: the manual shows the CAN connector in order 4, 3, 2, 1 from left to
right. The table lists pin numbers, not cable orientation.

| Pin | CAN | GPS with I2C1 |
|---|---|---|
| 1 | GND | 4V5 |
| 2 | CAN_L | GND |
| 3 | CAN_H | T2 to GPS RX |
| 4 | 5V | R2 from GPS TX |
| 5 | — | DA1 (SDA) |
| 6 | — | CL1 (SCL) |

Use CAN_H and CAN_L for DroneCAN, not the MCU's RX and TX signals.
Match the bus speed using `dronecan_bitrate_kbps` and assign a unique
`dronecan_node_id`.

The USB extension and buzzer share a separate six-pin connector.

## Motor and servo outputs

| Output | MCU pins in order | Timer | Channel DMA |
|---|---|---|---|
| S1–S2 | PB0, PB1 | TIM3 CH3–4 | DMA1 streams 0–1 |
| S3–S6 | PA0, PA1, PA2, PA3 | TIM5 | DMA1 streams 2–5 |
| S7–S8 | PD12, PD13 | TIM4 | DMA1 streams 6–7 |
| S9 | PD14 | TIM4 | DMA2 stream 4 |
| S10 | PD15 | TIM4 | None |
| S11 | PE5 | TIM15 | DMA2 stream 5 |
| S12 | PE6 | TIM15 | None |

INAV provides 12 motor/servo outputs. For a typical fixed-wing setup, use
S1/S2 for DShot ESCs and S3–S12 for PWM servos. The three rows of the
center header are S3–S10 (signal), VX (servo power) and G (ground).
S11/S12 also use VX and G. S13 is the LED output, not a thirteenth servo
output.

S10 and S12 support PWM but not DShot. Use the same protocol and PWM rate
within each timer group. For example, if S10 drives a PWM servo, do not
assign a DShot ESC to S7, S8 or S9: all four share TIM4.

## Analog inputs

| Input | MCU pin | INAV ADC channel |
|---|---|---|
| Main voltage | PC0 | 1 |
| Main current | PC1 | 2 |
| RSSI | PC5 | 3 |
| Analog airspeed (AirS) | PC4 | 4 |
| Alternate voltage (VLT2) | PA4 | 5 |
| Alternate current (CURR2) | PA7 | 6 |

The default current scale is 250. The alternate inputs share G on the
CURR2/VLT2/G connector. Select the desired voltage and current sources using
`vbat_adc_channel` and `current_adc_channel`. Verify the readings with the
actual power module before use.
