# Headtracker

INAV can use the head tracking of DJI Goggles 3 and N3, through the O4 air unit, to move a gimbal or servos. Set `headtracker_type` to:

* `SBUS`: a separate SBUS stream from the air unit, on its own UART. For ELRS or another radio link.
* `DJI_RC`: RC channels from the DJI FPV Remote Controller 3.

![Example: Headtracker type selector](assets/images/headtracker-type.png)

# Outputs

* **Servo mixer:** `Head Tracker Pan`, `Head Tracker Tilt` and `Head Tracker Roll` inputs, ±500 µs. 0 while `GIMBAL CENTER` is active.
* **Serial gimbal:** follows the head while `GIMBAL HEADTRACKER` is active. See [Serial Gimbal](Serial%20Gimbal.md).

Ratio 1: a ±180° head turn is full travel. Raise `headtracker_pan_ratio`, `headtracker_tilt_ratio` and `headtracker_roll_ratio` for more. The output holds at its ends.

## Gimbal requirements

* **3-axis:** pan, roll, tilt from the base to the camera, like the Walksnail GM series. Used when a mixer rule uses `Head Tracker Roll`, or a serial gimbal port is active and `GIMBAL HEADTRACKER` is assigned. Roll stops at 60° of head roll, as on these gimbals; the camera still looks where you look.
* **Roll on the camera** (pan, tilt, roll): use it as 2-axis, without a `Head Tracker Roll` rule.
* **2-axis and 1-axis:** any build. Tilt-only (for example the Caddx GM1): only a `Head Tracker Tilt` rule.
* **Tilt-only serial gimbal:** set `headtracker_yaw_channel` and `headtracker_roll_channel` to 0, even if the tracker sends them. A serial gimbal has no mixer rules to show it is tilt-only, so this keeps pan and roll at center and makes tilt follow the head's pitch.

# Safety

* **Signal loss:** the outputs go to center. `SBUS`: no frame for 100 ms, or the failsafe flag. `DJI_RC`: no signal, invalid flight channels, or failsafe. Both: 1000 µs on the pitch channel for more than 0.3 s. DJI goggles send that for about 10 s after you switch them on, until head tracking runs. Where you look when it runs is then the center of pan. Tilt and roll keep their centers, and after any other signal loss pan does too.
* **Channel 0:** axis off, outputs 0 (1500 µs). Only set 0 if your tracker does NOT send that axis (then 0 is required), or for a tilt-only serial gimbal (see [Gimbal requirements](#gimbal-requirements)). A 3-axis tracker gives the best tracking on every gimbal, including 1- and 2-axis gimbals and pan servos. With an axis at 0, the camera can swing:
  * when you look near straight up or down
  * when you turn more than 270° (e.g. a swivel chair). It then swings back to the other side.
* **Full turns** (e.g. a swivel chair): after more than 270°, a 3-axis gimbal swings back once, fast, when your head is level. Other gimbals wait at their end until you turn back or recenter.

Check servo directions and end points on the bench, propeller removed.

# Setup with SBUS

Wire the air unit's SBUS output to the RX pin of a free hardware UART. Set the goggles speed (Settings > Control > Protocol) and the same in `headtracker_sbus_mode`. Default channels: pitch 14, yaw 15, roll 16.

1. Ports tab: `SBUS Headtracker` on a free hardware UART, with no other function.

   ![Example: Ports tab with SBUS Headtracker on UART1](assets/images/headtracker-ports.png)

2. Configuration tab, Headtracker: type `SBUS`, SBUS mode the same as the goggles (`STANDARD` or `FAST`).

   ![Example: Headtracker section with SBUS](assets/images/headtracker-config-sbus.png)

3. Modes tab: assign `HEADTRACKER RECENTER`.
4. Add `Head Tracker` mixer rules, or assign `GIMBAL HEADTRACKER` for a serial gimbal.

CLI: `serial N HEADTRACKER_SBUS` (`N` is the UART index, `0` is UART1), then for example:

```
set headtracker_type = SBUS
set headtracker_pitch_channel = 14
set headtracker_yaw_channel = 15
set headtracker_roll_channel = 16
set headtracker_sbus_mode = FAST
set headtracker_reverse = NONE
save
```

## UART requirements

* Hardware UART, `UART1` to `UART8`, with an RX pin. No software serial. On RP2350, not `UART3` or `UART4`.
* `SBUS Headtracker` is the only function on that UART, and on one UART only.
* The signal is inverted. F7 and H7: any UART. RP2350: `UART1` and `UART2`. F4 and AT32: a hardware inverter, or a non-inverted signal with `STANDARD_INVERTED` or `FAST_INVERTED`.

## Other SBUS head trackers

Tested only with DJI Goggles 3 / N3. Others need standard SBUS (8E2, 100000 or 200000 baud) and the [Tracker angle requirements](#tracker-angle-requirements).

## Tracker angle requirements

For `SBUS` and `DJI_RC`, one channel per axis:

* **Angles:** yaw, pitch, roll (Z-Y-X), pitch within ±90°.
* **Scale:** 1500 µs straight ahead, 1000 - 2000 µs for one full turn.
* **Direction:** right, up and right tilt raise the value. Otherwise set `headtracker_reverse` (`SBUS` only), not a servo reverse.

DJI Goggles 3 / N3: leave `headtracker_reverse` on `NONE`.

# Setup with DJI_RC

Set up the air unit as the receiver (see [Rx](Rx.md)). Default channels: pitch 14, yaw 15, roll 16.

1. Configuration tab, Headtracker: type `DJI_RC`.
2. Receiver tab: the three channels must move with your head.

   ![Example: Headtracker section with DJI_RC](assets/images/headtracker-config-rc.png)

3. Modes tab: assign `HEADTRACKER RECENTER`.
4. Add `Head Tracker` mixer rules, or assign `GIMBAL HEADTRACKER` for a serial gimbal.

CLI, for example:

```
set headtracker_type = DJI_RC
set headtracker_pitch_channel = 14
set headtracker_yaw_channel = 15
set headtracker_roll_channel = 16
save
```

# HEADTRACKER RECENTER mode

Each change of the mode, on or off, sets the current head position as center. Use a momentary button.

![Example: HEADTRACKER RECENTER in the Modes tab](assets/images/headtracker-modes-recenter.png)

# Settings

| Setting | Default | Range | Description |
| --- | --- | --- | --- |
| `headtracker_type` | `NONE` | `NONE`, `SERIAL`, `MSP`, `DJI_RC`, `SBUS` | Headtracker source |
| `headtracker_pitch_channel` | 14 | 0 - 32 | Head pitch (tilt). 0 = off |
| `headtracker_yaw_channel` | 15 | 0 - 32 | Head yaw (pan). 0 = off |
| `headtracker_roll_channel` | 16 | 0 - 32 | Head roll. 0 = off |
| `headtracker_sbus_mode` | `FAST` | `STANDARD`, `FAST`, `STANDARD_INVERTED`, `FAST_INVERTED` | Goggles speed: `STANDARD` 100000, `FAST` 200000 baud. `_INVERTED` for a non-inverted signal |
| `headtracker_reverse` | `NONE` | `NONE`, `PAN`, `TILT`, `PAN_TILT`, `ROLL`, `PAN_ROLL`, `TILT_ROLL`, `ALL` | Tracker axes that go the other way. `NONE` for DJI Goggles 3 / N3 |
| `headtracker_pan_ratio`, `headtracker_tilt_ratio`, `headtracker_roll_ratio` | 1 | 0 - 5 | Output per head movement |

# Troubleshooting

* **`HEADTRACKER RECENTER` is not in the Modes tab.** Set `headtracker_type` to `SBUS` or `DJI_RC`, save and reconnect.
* **SBUS: the outputs stay at center.** Check the UART, the RX wire, `headtracker_sbus_mode` and the inverter. With `debug_mode = HEADTRACKER`, debug 0 to 2 are pan, tilt and roll as received, debug 3 the SBUS flags.
* **`HEADTRACKER_SBUS needs its own hardware UART with an RX pin and 8E2` in the CLI.** Pick another UART.
* **A head channel moves the wrong way.** Debug 0 to 2 (`SBUS`): right, up and right tilt must raise the value. If not, set `headtracker_reverse`.
* **A servo moves the wrong way.** Use a negative mixer weight, or reverse it in the gimbal.
* **Another head tracker.** Set its scale and directions to the [Tracker angle requirements](#tracker-angle-requirements), in the tracker or with a radio mix (then use `DJI_RC`).
