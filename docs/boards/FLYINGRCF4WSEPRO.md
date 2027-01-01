# Board - FlyingRC F4WSE Pro

Use target `FLYINGRCF4WSEPRO` (board ID `FR4W`) for the STM32F405RGT6 F4WSE Pro.
The board has six hardware UARTs, an external USB-C board, an SPA06-001 barometer
and an AT7456E analog OSD. The IMU and OSD share SPI1 with separate chip selects.
The optional external microSD (TF) module uses SPI2 for Blackbox logging.

## Board identification

| MCU side (earlier ICM42688P revision) | Power supply side |
|---|---|
| ![MCU and connectors](../assets/images/flyingrcf4wsepro_mcu.jpg) | ![BEC and pads](../assets/images/flyingrcf4wsepro_bec.jpg) |

The BMI270 and ICM versions use the same connector layout and INAV target.
Check the small IMU between the STM32 and the AT7456E. Current boards use a
BMI270. Earlier boards use an ICM42688P or, on some early units, an ICM42605.

[IMU identification guide: BMI270 and ICM42688P](../assets/images/flyingrcf4wsepro_imu.png).

## Connector and pad locations

Both wiring diagrams show the MCU side with the ESC socket at the bottom
and USB, CRSF and GPS at the top. Use the [socket diagram](#digital-video-receiver-and-gps)
for the six connectors and the [header diagram](#analog-video-and-servo-wiring)
for the three-column header. Read pin order from the board, not the cable plug.

The [power-side pad map](../assets/images/flyingrcf4wsepro_pads.jpg) shows
the BOOT button, battery and load pads, SBUS, S11 and S12. With the header
on the right, its top row is VTX on the power side and S10 on the MCU side.

## Outputs

INAV assigns **11 motor/servo outputs**. The S12 pad is the WS2812 LED strip
output, not a twelfth motor or servo output. Do not mix DShot and PWM on
outputs that share a timer.

| Output | MCU pins in order | Timer |
|---|---|---|
| S1–S2 | PC9, PC8 | TIM8 |
| S3–S4 | PB15, PA8 | TIM1 |
| S5–S8 | PB11, PB10, PB3, PA15 | TIM2 |
| S9 | PB14 | TIM12 |
| S10 | PA6 | TIM13 |
| S11 | PB6 | TIM4 |
| S12 (LED) | PB1 | TIM3 |

The passive buzzer uses PB9. USER1 and USER2 control PA4 and PB5 respectively.

## Serial ports and I2C

| Port | TX | RX | Connection |
|---|---|---|---|
| UART1 | PA9 | PA10 | Digital video connector |
| UART2 | PA2 | PA3 | CRSF receiver by default; inverted SBUS input shares RX2 |
| UART3 | PC10 | PC11 | R3 on the ESC connector |
| UART4 | PA0 | PA1 | General purpose |
| UART5 | PC12 | PD2 | GPS connector |
| UART6 | PC6 | PC7 | General purpose |

SoftSerial1 uses the TX2 pad (PA2) for both directions. Do not use it at the
same time as UART2 TX. I2C1 uses PB8 (SCL) and PB7 (SDA).

### Digital video, receiver and GPS

Connect T1 to the air unit's RX and R1 to its TX. The DJI socket supplies
**battery voltage**. Check the air unit's input range before using VBAT.
Use either the CRSF receiver on UART2 or the air unit's SBUS signal, never
both: they share RX2. For GPS, connect T5 to GPS RX and R5 to GPS TX.
Connect the compass to SCL and SDA.

![Digital video, receiver, GPS, USB, microSD and ESC connections](../assets/images/flyingrcf4wsepro_digital.svg)

## Analog video and servo wiring

With the MCU up and the ESC socket at the bottom, the right header runs
from the signal column nearest the MCU to power in the middle and ground
at the board edge. Read the rows from top to bottom:

| Signal | Center pin | Connection |
|---|---|---|
| S10, S9, S4, S3, S2, S1 | VX (5 V) | Servo or ESC signal |
| C1, C0 | VBAT | Video from the cameras |
| VTX | VBAT | Video with OSD to the transmitter's video input |

**The video rows supply full battery voltage, not 5 V.** Use a regulator
for any camera or transmitter that cannot accept the fully charged pack
voltage. Keep the grounds connected.

![Analog camera on C0, video transmitter on VTX and PWM servo on S3](../assets/images/flyingrcf4wsepro_analog.svg)

## Battery monitoring

With the MCU facing up and the SH1.0 8-pin ESC socket at the bottom, the
pins from left to right are **VBAT, GND, CURR, R3, S5, S6, S7, S8**.
The socket diagram labels VBAT and CURR as VBAT2 and CURR2 to distinguish
them from the main inputs. This socket does not power the flight controller.
Connect the ESC telemetry TX to R3. Check the ESC end of the harness
separately: pin order varies by model and revision.

| Source | Signal | Pin | INAV ADC channel |
|---|---|---|---|
| Main (default) | VBAT | PC4 | 1 |
| Main (default) | Current | PC5 | 2 |
| SH1.0 8-pin ESC connector | CURR2 | PB0 | 3 |
| SH1.0 8-pin ESC connector | VBAT2 | PC0 | 4 |

The main inputs default to `vbat_scale = 2100` and `current_meter_scale = 100`.
INAV selects one voltage input and one current input at a time. The ESC connector
inputs are alternatives, not analog RSSI or airspeed inputs. To switch to the
ESC connector, including when restoring a configuration with older ADC mappings:

```text
set rssi_adc_channel = 0
set airspeed_adc_channel = 0
set current_adc_channel = 3
set vbat_adc_channel = 4
save
```

Check voltage and current calibration for the selected sensor. To return to
the main pair, select voltage channel 1 and current channel 2.

## Specifications and references

- MCU: STM32F405RGT6, 168 MHz
- Battery input: 7–28 V, 2S–6S LiPo
- Onboard current sensor: 80 A continuous, 120 A peak
- BECs: 5 V / 3 A for peripherals, 5 V / 5 A for servos
- Dimensions: 22.6 × 42.8 × 9 mm; weight: 9.1 g

[Product page](https://flyingrc-official.github.io/product.html?p=f4wse-pro) ·
[Manufacturer manual](https://flyingrc-official.github.io/assets/downloads/manuals/f4wse-pro-manual.docx)
