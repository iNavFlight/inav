# SIYI UniFC 6 PICO

STM32H743IIK6 autopilot in an aluminium case with 14 PWM outputs, dual IMU and a separately powered servo rail. There is no IO co-processor: all outputs are driven directly by the H743.

Target: `SIYI_UNIFC6PICO`

## Flashing

Hold the **BOOT** button (next to the TF card slot) while plugging in USB. The board enters STM32 DFU mode and can be flashed with the INAV Configurator. Use **Full chip erase** for the first flash.

To go back to ArduPilot/PX4, flash the bootloader contained in SIYI's ArduPilot firmware package via DFU, then load ArduPilot/PX4 as usual.

## Hardware

| Function | Device | Bus |
|---|---|---|
| IMU 0 (default) | BMI088 | SPI1 |
| IMU 1 | ICM-45686 | SPI4 |
| Compass | IST8310 | I2C3 (internal) |
| Barometer | ICP-20100 (0x63) | I2C3 (internal) - a second ICP-20100 (0x64) on I2C2 is not used |
| Blackbox | microSD | SDMMC1 |

### Selecting the IMU

INAV uses one IMU at a time. Select it in the CLI:

```
set gyro_to_use = 0        # 0 = BMI088, 1 = ICM-45686
set acc_hardware = AUTO
save
```

`acc_hardware` must be set back to `AUTO` when switching, because INAV stores the detected accelerometer type. Recalibrate the accelerometer afterwards (INAV keeps only one set of calibration values).

### Barometer

The onboard ICP-20100 is supported by the `ICP201XX` driver. Select it explicitly to avoid probing the external I2C port for other barometer types:

```
set baro_hardware = ICP201XX
save
```

External barometers (BMP280, BMP388, DPS310, SPL06, MS5611) on the **I2C** port are still supported.

## Serial ports

| Case label | INAV port | Notes |
|---|---|---|
| TELEM1 | UART2 | MSP by default |
| TELEM2 | UART6 | |
| GPS1 | UART1 | GPS by default; I2C1 for external compass |
| GPS2 | UART4 | I2C4 |
| SERIAL5 | UART3 | |
| RC IN | UART8 | RX only - SBUS by default |

For CRSF/ELRS use a full UART (TX + RX), e.g. TELEM2 or SERIAL5, instead of RC IN.

5 V supply: TELEM1 up to 1.5 A; all other ports share 1.5 A in total, RC IN max. 0.6 A.

## Outputs

| Outputs | Timer | Use |
|---|---|---|
| M1-M4 | TIM1 | motors (PWM/DShot) or servos |
| M5-M7 | TIM4 | motors (PWM/DShot) or servos |
| M8 | TIM4 | servo only (no DMA) |
| M9-M12 | TIM5 | motors (PWM/DShot) or servos |
| M13-M14 | TIM12 | servo only (no DMA) |

All outputs of one timer group run with the same protocol and rate - put motors and servos on different groups.

The servo rail is powered separately (0-9.5 V) and not from the FC.

The PWM signal level is 3.3 V by default. Activating the **USER1** mode switches all outputs to 5 V.

## CAN (DroneCAN)

The **CAN1** port is supported with DroneCAN (INAV 10 and later): GPS and battery monitors. CAN2 is not supported. See [DroneCAN](../DroneCAN.md).

```
set gps_provider = DRONECAN
save
```

## Battery monitoring

SIYI power module (analog): defaults `vbat_scale = 1853`, `current_meter_scale = 275` (36.364 A/V).

## Not supported in INAV

CAN2, Ethernet, IMU heater, FRAM, second ICP-20100 barometer.
