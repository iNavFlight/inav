# Accton Godwit GFF4

Target `ACCTON_GFF4` covers the FCS220-1225-TW5 R0C with an STM32F405RGT6 and an 8 MHz crystal.
These defaults apply to a fresh configuration. Check saved port assignments when upgrading from an earlier build.

## Serial ports

| Port | Connector | Default assignment |
| --- | --- | --- |
| USB VCP | USB-C | MSP |
| UART1 | J5 main ESC, RX only at connector | ESC telemetry |
| UART2 | J4 GPS | GPS port, enable the GPS feature separately |
| UART3 | J13 D-VTX or J3 TELEM | MSP DisplayPort |
| UART4 | J6 ELRS | CRSF receiver |
| UART5 | J7 SBUS and J13 SBUS share one inverted RX input | Unassigned |

Use only one of J13 and J3 for UART3. To use the optional AT7456E analog OSD on SPI2,
remove MSP DisplayPort from UART3 and reboot. INAV gives the serial display priority.

**USER1 switches off the 9 V supply to J13, J9 and J11.** With battery power connected,
the supply turns on when INAV initializes PB2. USB alone does not power the 9 V regulator.

## Sensors and outputs

- Fit one IMU at U3 on SPI1 (PA4 chip select, PC15 INT1). The firmware polls the sensor
  and leaves PB14 (CLKIN or INT2) undriven. All three options default to CW0, assuming the
  same mounting orientation. Verify board orientation before flight.
  - ICM-42688-P appears as `ICM42605` in CLI `status`.
  - ICM-56686 appears as `ICM56686` for both GYRO and ACC. The driver reads 16-bit
    samples over 10.5 MHz SPI. It sets the gyro to 6.4 kHz (±2000 °/s) and the
    accelerometer to 1.6 kHz (±16 g).
  - ST LSM6DSK320X appears as `LSM6DXX`. Its SPI clock is 5.25 MHz on this board.
- When the detected IMU differs from the previously saved type among these three options,
  the board resets the previous IMU calibration. Recalibrate the accelerometer after replacement.
  An explicit `acc_hardware = NONE` stays disabled. If a boot finds no IMU while
  `acc_hardware` is still `AUTO`, a later boot can detect the sensor again.
- The DPS368 uses the DPS310 driver on I2C1. S1 open selects 0x77 and closed selects 0x76.
  Leave S1 open on 9.1 builds. INAV 10 probes both addresses.
- The optional IST8310 on I2C1 uses 0x0C with S2 open and 0x0D with S2 closed.
  Verify the default `align_mag = CW270` against the physical board before relying on heading.
- J5 carries outputs 1–4 on TIM8. Optional J8 carries outputs 5–8 on TIM3 and the PA8 LED strip signal.
- ADC1 reads VBAT on PC0 through an 11:1 divider and current on PC1. Calibrate current for the ESC on J5.
- Blackbox uses the 2 Gbit MX35LF2GE4AD NAND on SPI3 through the W25N driver.
- J1 is wired to CAN1. This STM32F4 build has no DroneCAN driver.
