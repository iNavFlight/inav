# Head tracking: SBUS and DJI_RC

INAV can use the head tracking of DJI Goggles 3 and Goggles N3 to move a camera gimbal or any servo. The goggles send the head position through the DJI O4 air unit. INAV reads it in one of two ways, selected with `headtracker_type`:

* `SBUS`: the head position arrives as a second SBUS stream from the air unit, on its own UART. Use it when you fly with another radio link, such as ELRS. The receiver stays on its own UART and is not changed.

  The `SBUS` type reads any SBUS stream that carries head angles, but it has only been tested with the DJI O4 air unit and Goggles 3 / N3. Another SBUS head tracker may work, but check it on the bench first.
* `DJI_RC`: the head position arrives as normal RC channels, on the same link as the sticks. Use it with the DJI FPV Remote Controller 3, where the air unit is the receiver.

Only one headtracker type is active at a time. Both types produce the same pan, tilt and roll outputs and both use the [HEADTRACKER RECENTER](#headtracker-recenter-mode) mode.

![Headtracker type selector](assets/images/dji-headtracker-type.png)

# Outputs

The head position is available in two places, like any other INAV headtracker:

* **Servo mixer.** The `Head Tracker Pan`, `Head Tracker Tilt` and `Head Tracker Roll` inputs in the Mixer tab. Each moves at most ±500 µs around the servo center. Use the mixer weight to scale or reverse the movement. The inputs are 0 (servo center) while `GIMBAL CENTER` is active.
* **Serial gimbal.** While the `GIMBAL HEADTRACKER` mode is active, the serial gimbal follows the head instead of its RC channels. See [Serial Gimbal](Serial%20Gimbal.md).

The driver treats the full 1000 - 2000 µs span of a goggles channel as one full turn of the head. With a ratio of 1, a turn of ±180° moves the output to its ends. To get more servo travel for a smaller head movement, raise `headtracker_pan_ratio`, `headtracker_tilt_ratio` and `headtracker_roll_ratio`. Past either end of the range the output holds. It does not jump to the opposite side.

The output moves at most a fixed step per new sample, so a sudden jump in the input, or a recenter, takes about 0.3 s to cross the full range.

# Safety

* **Loss of signal.** The outputs go to neutral (servo center) when the head position cannot be trusted:
  * `SBUS`: no SBUS frame for 100 ms, or the air unit flags failsafe.
  * `DJI_RC`: the receiver reports no signal, the flight channels are invalid, or failsafe is active.

  The `Head Tracker` mixer inputs go to 0. A serial gimbal set to `GIMBAL HEADTRACKER` goes to its center plus `gimbal_pan_trim`, `gimbal_tilt_trim` and `gimbal_roll_trim`, so with a nonzero trim it holds that trimmed position instead of exact center.

  When the signal returns, the output starts from neutral and moves to the head position at the normal rate.
* **Channel 0 turns an axis off.** An axis with channel 0, or with a channel above the number of channels the link provides (16 for `SBUS`, the receiver's channel count for `DJI_RC`), stays exactly at neutral.
* **Nothing else is changed.** The headtracker only feeds the mixer inputs and the serial gimbal listed above. It does not take over motor or servo outputs on its own: a servo moves only if you add a mixer rule for it.
* **SBUS uses only the UART you assign.** The firmware does not claim a port by itself. The port must be a hardware UART with no other function. The `serial` CLI command refuses any other port.

Always check the direction and the end points of every servo that the headtracker drives on the bench, with the propeller removed, before flight.

# Setup with SBUS

Use this with another radio link, such as ELRS. Connect the SBUS output of the O4 air unit to the RX pin of a free hardware UART. Do not connect it to the UART of your receiver.

The DJI SBUS link is 8E2 and inverted. Its speed is set in the goggles under Settings > Control > Protocol: Standard (100000 baud) or Fast (200000 baud). Set `headtracker_sbus_mode` to match. Head pitch, yaw and roll default to SBUS channels 14, 15 and 16.

1. In the Ports tab, select `SBUS Headtracker` in the Peripherals column of a free hardware UART. Leave every other function on that UART off. The baud rate shown is not used: the speed comes from `headtracker_sbus_mode`.

   ![Ports tab with SBUS Headtracker on UART3](assets/images/dji-headtracker-ports.png)

2. In the Configuration tab, in the Headtracker section, set **Headtracker type** to `SBUS`. Set **Head tracker SBUS mode** to the same speed as the goggles: `STANDARD` or `FAST`. Use `STANDARD_INVERTED` or `FAST_INVERTED` only if your hardware needs it (see below).

   ![Headtracker section with SBUS](assets/images/dji-headtracker-config-sbus.png)

3. In the Modes tab, assign `HEADTRACKER RECENTER` to a switch or button.
4. Add mixer rules with the `Head Tracker` inputs, or assign `GIMBAL HEADTRACKER` for a serial gimbal.

CLI. Run `serial` first and pick a hardware UART that has no function yet. In each line it prints, the number right after `serial` is the port index (`0` is UART1). Type `serial` followed by that index and `HEADTRACKER_SBUS`. This replaces every function on that port, so never use it on the UART of your receiver. Then set `headtracker_sbus_mode` to the same speed as the goggles, `STANDARD` or `FAST` (for example `set headtracker_sbus_mode = STANDARD`), and set the rest:

```
set headtracker_type = SBUS
set headtracker_pitch_channel = 14
set headtracker_yaw_channel = 15
set headtracker_roll_channel = 16
save
```

Adding `+HEADTRACKER_SBUS` or `-HEADTRACKER_SBUS` after the index also works.

## UART requirements

* A hardware UART, `UART1` to `UART8`, with an RX pin on your board. Software serial is not supported. Some boards wire a UART for TX only; those cannot be used. On RP2350 boards, `UART3` and `UART4` cannot be used, as they do not support 8E2.
* `SBUS Headtracker` must be the only function on that UART, and only one UART can have it.
* The signal is standard inverted SBUS. F7 and H7 flight controllers can invert it internally on any UART, and RP2350 flight controllers on UART1 and UART2. F4 and AT32 flight controllers need a hardware inverter on that UART. Without one, feed a non-inverted signal (for example through an external inverter) and set `headtracker_sbus_mode` to `STANDARD_INVERTED` or `FAST_INVERTED`. The `_INVERTED` values work the same way as `serialrx_inverted = ON` for an SBUS receiver.

## Requirements for other SBUS head trackers

The `SBUS` type has only been tested with DJI Goggles 3 / N3 through the DJI O4 air unit. Another head tracker that sends SBUS as described below should work, but it hasn't been verified. Check every servo's direction and end points on the bench before flight.

**Signal and wiring**
* Standard SBUS framing: 8 data bits, even parity, 2 stop bits (8E2).
* Speed: 100000 baud (`STANDARD`) or 200000 baud (`FAST`). Set `headtracker_sbus_mode` to match.
* Polarity: standard inverted SBUS uses `STANDARD` or `FAST`. A non-inverted signal uses `STANDARD_INVERTED` or `FAST_INVERTED`, like `serialrx_inverted = ON`.
* Wiring: tracker signal to the RX pin of a free hardware UART, plus ground. INAV only receives on this port, so the tracker's input is not used. See [UART requirements](#uart-requirements) for which boards invert internally.

**Frame**
* 25 bytes: start byte `0x0F`, 22 bytes with 16 channels of 11 bits (least significant bit first, as in standard SBUS), one flags byte, and an end byte.
* The end byte must be `0x00`, `0x04`, `0x08`, `0x14`, `0x24` or `0x34`, the same values the INAV SBUS receiver accepts. A frame with any other end byte is dropped.
* There must be a quiet line of at least 4 byte times between frames: 480 µs at 100000 baud, 240 µs at 200000 baud. Within a frame, a gap that long restarts the search for a start byte.

**Channels and values**
* Up to 16 channels. Set `headtracker_pitch_channel`, `headtracker_yaw_channel` and `headtracker_roll_channel` to the channels that carry each axis, or 0 for an axis the tracker doesn't send. A channel above 16 also keeps that axis at center.
* Values are decoded like any SBUS receiver channel. Raw 992 is 1500 µs, the center (head straight ahead). Raw 192 to 1792 is 1000 to 2000 µs. Values outside that range are held at the end.
* The full 1000 - 2000 µs span is one full turn of the head, and 1000 and 2000 µs are the same angle. When a value jumps by more than half the span between frames, INAV takes it as the short way round across the end, not as a fast move the other way. A tracker that covers a smaller angle over the span still works: raise `headtracker_*_ratio` for more servo travel.

**Frame rate and signal loss**
* INAV reads the head tracker 50 times a second. Each read takes the first valid frame that arrived since the previous read; later frames in the same interval are skipped. A tracker that sends at least 50 frames per second gives the smoothest movement. A faster tracker works too, and the frame used is then at most one read interval (20 ms) old.
* No valid frame for 100 ms counts as signal loss. The outputs go to neutral (a serial gimbal to its trim, see Safety). When frames return, the first frame only restarts tracking and the outputs stay at neutral for that read; from the next frame on they move to the head position at the normal rate.
* Failsafe flag (flags bit 3) set: the outputs go to neutral, even for a single flagged frame. The first frame without it only restarts tracking; the outputs move again from the frame after it.
* Frame-lost flag (flags bit 2) set: tracking continues, but a flagged frame moves the output only if a mapped channel changed. A tracker that repeats its last values while the link is lost then holds the camera still.
* The digital channel bits (flags bits 0 and 1) are ignored.

# Setup with DJI_RC

Use this with the DJI FPV Remote Controller 3. The receiver is the air unit, normally connected as SBUS from its HD connector and set up like any other receiver (see [Rx](Rx.md)). By default, pitch, yaw and roll of the head come in on channels 14, 15 and 16.

1. In the Configuration tab, in the Headtracker section, set **Headtracker type** to `DJI_RC`.
2. Check the pitch, yaw and roll channel numbers. In the Receiver tab, the three channels should move with your head.

   ![Headtracker section with DJI_RC](assets/images/dji-headtracker-config-rc.png)

3. In the Modes tab, assign `HEADTRACKER RECENTER` to a switch or button.
4. Add mixer rules with the `Head Tracker` inputs, or assign `GIMBAL HEADTRACKER` for a serial gimbal.

CLI:

```
set headtracker_type = DJI_RC
set headtracker_pitch_channel = 14
set headtracker_yaw_channel = 15
set headtracker_roll_channel = 16
save
```

# HEADTRACKER RECENTER mode

The mode is listed in the Modes tab when `headtracker_type` is `SBUS` or `DJI_RC`.

Every change of the mode, on and off, stores the current head position as the new zero. Movement after that is relative to this zero. A momentary button or a spring loaded switch works well: one press recenters, and the release recenters again at the same position.

![HEADTRACKER RECENTER in the Modes tab](assets/images/dji-headtracker-modes-recenter.png)

A recenter made while the signal is lost is applied when the signal returns.

# Settings

The three channel settings are shared by `SBUS` and `DJI_RC`: they are channels of the headtracker SBUS stream with `SBUS` and receiver channels with `DJI_RC`.

| Setting | Default | Range | Description |
| --- | --- | --- | --- |
| `headtracker_type` | `NONE` | `NONE`, `SERIAL`, `MSP`, `DJI_RC`, `SBUS` | Headtracker source |
| `headtracker_pitch_channel` | 14 | 0 - 32 | Channel for head pitch (tilt). 0 = off |
| `headtracker_yaw_channel` | 15 | 0 - 32 | Channel for head yaw (pan). 0 = off |
| `headtracker_roll_channel` | 16 | 0 - 32 | Channel for head roll. 0 = off |
| `headtracker_sbus_mode` | `FAST` | `STANDARD`, `FAST`, `STANDARD_INVERTED`, `FAST_INVERTED` | Same speed as the goggles: `STANDARD` = 100000 baud, `FAST` = 200000 baud. `_INVERTED` is for a non-inverted signal, like `serialrx_inverted = ON`. See [UART requirements](#uart-requirements) |
| `headtracker_pan_ratio`, `headtracker_tilt_ratio`, `headtracker_roll_ratio` | 1 | 0 - 5 | Head movement vs output movement |

See [Settings](Settings.md) for the full list.

# Troubleshooting

* **`HEADTRACKER RECENTER` is not in the Modes tab.** Set `headtracker_type` to `SBUS` or `DJI_RC`, save and reconnect.
* **SBUS: the outputs stay at center.** Check that `SBUS Headtracker` is on the UART that the air unit is wired to, that the wire goes to RX, that the speed in `headtracker_sbus_mode` matches the goggles (Standard or Fast), and the inverter note above. Set `debug_mode = HEADTRACKER` and watch the debug values in the Sensors tab or a blackbox log: values 0 to 2 are pan, tilt and roll, value 3 is the SBUS flags byte.
* **`HEADTRACKER_SBUS needs its own hardware UART with an RX pin and 8E2` in the CLI.** The port has another function, is a software serial port, has no RX pin on your board, or cannot do 8E2. Pick another UART.
* **An axis moves the wrong way.** Use a negative weight in the mixer rule, or reverse it in the gimbal.
