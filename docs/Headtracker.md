# Head tracking: SBUS and DJI_RC

INAV can use the head tracking of DJI Goggles 3 / N3 (through the DJI O4 air unit) to move a camera gimbal or any servo. Pick the source with `headtracker_type`:

* `SBUS`: the air unit sends the head position as a second SBUS stream, on its own UART. Use it with another radio link, such as ELRS. Tested only with DJI; other SBUS head trackers may work (see [requirements](#requirements-for-other-sbus-head-trackers)).
* `DJI_RC`: the head position comes in as normal RC channels. Use it with the DJI FPV Remote Controller 3, where the air unit is the receiver.

![Headtracker type selector](assets/images/dji-headtracker-type.png)

# Outputs

* **Servo mixer:** `Head Tracker Pan`, `Head Tracker Tilt` and `Head Tracker Roll` inputs, ±500 µs around servo center. Use the mixer weight to scale or reverse. They are 0 while `GIMBAL CENTER` is active.
* **Serial gimbal:** follows the head while `GIMBAL HEADTRACKER` is active. See [Serial Gimbal](Serial%20Gimbal.md).

With a ratio of 1, a head turn of ±180° reaches the ends of travel. Raise `headtracker_pan_ratio`, `headtracker_tilt_ratio` and `headtracker_roll_ratio` for more travel. Past the ends the output holds; it never jumps to the other side. A sudden jump, or a recenter, takes about 0.3 s across the full range at ratio 1, and proportionally less at higher ratios (about 0.06 s at 5).

# Safety

* **Signal loss** puts the outputs at neutral: for `SBUS`, no frame for 100 ms or a failsafe flag; for `DJI_RC`, no receiver signal, invalid flight channels or failsafe. A serial gimbal goes to its center plus `gimbal_*_trim`, so with a nonzero trim it jumps by the trim when tracking stops or returns. When the signal returns, the output moves back to the head position at the normal rate.
* **Channel 0** (or a channel the link doesn't have) keeps that axis at neutral.
* **Nothing else is taken over.** A servo moves only through a mixer rule you add.
* **Check every servo's direction and end points on the bench, propeller off, before flight.**

# Setup with SBUS

Wire the air unit's SBUS output to the **RX** pin of a free hardware UART, never the receiver's UART. Set the speed in the goggles (Settings > Control > Protocol): Standard or Fast.

1. Ports tab: select `SBUS Headtracker` on that UART, with no other function. The baud rate shown there is ignored.

   ![Ports tab with SBUS Headtracker on UART3](assets/images/dji-headtracker-ports.png)

2. Configuration tab: set **Headtracker type** to `SBUS` and **Head tracker SBUS mode** to the goggles' speed, `STANDARD` or `FAST`. Use the `_INVERTED` modes only if your board needs them (see below). Head pitch, yaw and roll default to channels 14, 15 and 16.

   ![Headtracker section with SBUS](assets/images/dji-headtracker-config-sbus.png)

3. Modes tab: assign `HEADTRACKER RECENTER` to a switch or button.
4. Add mixer rules with the `Head Tracker` inputs, or use `GIMBAL HEADTRACKER` for a serial gimbal.

CLI: run `serial` and find a UART with no function. The number after `serial` on each line is its index (`0` is UART1). Type `serial`, that index and `HEADTRACKER_SBUS` (this replaces every function on that port). Set `headtracker_sbus_mode` to `STANDARD` or `FAST` to match the goggles, then:

```
set headtracker_type = SBUS
set headtracker_pitch_channel = 14
set headtracker_yaw_channel = 15
set headtracker_roll_channel = 16
save
```

## UART requirements

* A hardware UART (`UART1` to `UART8`) with an RX pin. No software serial, no TX-only UARTs, and not `UART3`/`UART4` on RP2350 (no 8E2).
* `SBUS Headtracker` must be the only function on it, on one UART only.
* On some boards UART3 shares its pins with an I²C bus (compass, barometer). Using that UART turns the bus off, so pick another UART if you use those sensors.
* F7, H7, and RP2350 on UART1/UART2 invert the signal internally. F4 and AT32 need a hardware inverter; without one, feed a non-inverted signal and use `STANDARD_INVERTED` or `FAST_INVERTED` (like `serialrx_inverted = ON`).

## Requirements for other SBUS head trackers

Untested, but should work if the tracker sends:

* Standard SBUS: 8E2, 100000 baud (`STANDARD`) or 200000 baud (`FAST`), inverted (or non-inverted with an `_INVERTED` mode).
* 25-byte frames: `0x0F`, 16 channels of 11 bits, flags byte, end byte `0x00`, `0x04`, `0x08`, `0x14`, `0x24` or `0x34`. At least 4 byte times of silence between frames.
* Head angles on any of channels 1 to 16. Center is 1500 µs (raw 992). The full 1000 - 2000 µs span is one full turn; INAV takes a jump of more than half the span as crossing that end. A tracker that covers a smaller angle must stop at its ends, not wrap; then raise the ratio for more travel.
* At least 50 frames per second for smooth movement.
* Failsafe flag (bit 3) puts the outputs at neutral. Frame-lost flag (bit 2): repeated values hold the camera still.

Known limitation: if you turn your head more than half a turn while the signal is lost, yaw can come back stuck at an end of travel. Press `HEADTRACKER RECENTER` to fix it.

# Setup with DJI_RC

Set up the air unit as your receiver (see [Rx](Rx.md)). Head pitch, yaw and roll default to channels 14, 15 and 16.

1. Configuration tab: set **Headtracker type** to `DJI_RC`. In the Receiver tab, check that those three channels move with your head.

   ![Headtracker section with DJI_RC](assets/images/dji-headtracker-config-rc.png)

2. Modes tab: assign `HEADTRACKER RECENTER`.
3. Add mixer rules with the `Head Tracker` inputs, or use `GIMBAL HEADTRACKER`.

CLI:

```
set headtracker_type = DJI_RC
set headtracker_pitch_channel = 14
set headtracker_yaw_channel = 15
set headtracker_roll_channel = 16
save
```

# HEADTRACKER RECENTER mode

Listed when `headtracker_type` is `SBUS` or `DJI_RC`. Every change of the mode, on or off, makes the current head position the new center. A momentary button works well. If only the head tracker signal is lost (`SBUS`, radio link still working), a recenter made meanwhile is applied when tracking returns.

![HEADTRACKER RECENTER in the Modes tab](assets/images/dji-headtracker-modes-recenter.png)

# Settings

| Setting | Default | Values |
| --- | --- | --- |
| `headtracker_type` | `NONE` | `NONE`, `SERIAL`, `MSP`, `DJI_RC`, `SBUS` |
| `headtracker_pitch_channel`, `_yaw_channel`, `_roll_channel` | 14, 15, 16 | 0 - 32, 0 = off. SBUS stream channels for `SBUS`, receiver channels for `DJI_RC` |
| `headtracker_sbus_mode` | `FAST` | `STANDARD` (100000 baud), `FAST` (200000 baud), `STANDARD_INVERTED`, `FAST_INVERTED` |
| `headtracker_pan_ratio`, `_tilt_ratio`, `_roll_ratio` | 1 | 0 - 5 |

# Troubleshooting

* **No `HEADTRACKER RECENTER` in Modes:** set `headtracker_type` to `SBUS` or `DJI_RC`, save, reconnect.
* **SBUS outputs stay centered:** check the UART, that the wire goes to RX, the speed, and the inverter note. With `debug_mode = HEADTRACKER`, debug 0 to 2 are pan, tilt, roll and debug 3 is the SBUS flags byte.
* **CLI says `HEADTRACKER_SBUS needs its own hardware UART with an RX pin and 8E2`:** pick another UART.
* **Axis moves the wrong way:** use a negative mixer weight, or reverse it in the gimbal.
