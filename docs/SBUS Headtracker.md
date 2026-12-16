# SBUS Head Tracker

INAV can read head tracking from an SBUS stream, for example the head tracker or trainer output of FPV goggles or a radio, or from three channels of the normal receiver, and use it to point a camera gimbal.

The decoded pan, tilt and roll are used in two ways:

* As the INAV **head tracker device**, so a [Serial Gimbal](Serial%20Gimbal.md) follows them while the `GIMBAL HEADTRACKER` mode is active.
* As **SBUS output**: when `servo_protocol` is `SBUS` (or `SBUS_PWM`), the three head tracker channels are written into the SBUS servo frame. A port set up as `SBUS Output` is used if there is one. If not, the frame is sent on the TX pin of the head tracker UART, so one UART can take the goggle SBUS on RX and drive an SBUS gimbal on TX. Each axis goes out on the same channel number it is read from, so this needs channels 1-16.

## Setup

1. In the **Ports** tab, enable `SBUS Headtracker` on one free hardware UART, with no other function on it. Software serial and USB VCP cannot receive SBUS, and on RP2350 neither can the PIO UARTs (UART3 and UART4); the CLI refuses them and a second port with the function, and the head tracker does not start on such a port. The UART needs its RX pin, and its TX pin too for SBUS output on the same UART: check the board's pinout, as a few boards bring out only one of them on some UARTs. The baud rate shown there is not used.
2. In the **Configuration** tab, set the head tracker type to `SBUS` and pick the SBUS channels that carry pan, tilt and roll (1-16: an SBUS frame has 16 channels, and the Sensors tab says so if one is set higher).
3. Save and reboot. The head tracker type is taken at boot: after changing it, the head tracker gives no input until the next reboot.
4. Optional: in the **Modes** tab, assign `HEADTRACKER CENTER` to a switch. Each change of the mode, on or off, makes the current head position the center, so every flip of a toggle switch recenters; a momentary button recenters on press and again on release. If the input is lost at that moment, the center is taken as soon as it returns.

## Head tracking from receiver channels

If the head tracking already reaches the flight controller through the normal receiver (for example a radio that mixes the head tracker into its channels, or a receiver whose SBUS already carries it), set the head tracker type to `RX_CHANNELS` instead of `SBUS`. Pan, tilt and roll are then read from three receiver channels, with any receiver protocol INAV supports, and no UART of its own is needed.

* `headtracker_pan_channel`, `headtracker_tilt_channel` and `headtracker_roll_channel` select the receiver channels (1 up to the receiver's channel count).
* Receiver values are converted to the SBUS scale, so 1000 to 2000 us is a full turn of pan and roll. Everything else works as with `SBUS`: the center mode, the DJI G3 Deviation Fix, the scale and the ratios.
* The input counts as lost as soon as the receiver has no signal or is in failsafe.
* `headtracker_sbus_fast` is not used. For the SBUS output, set up a port as `SBUS Output`, since there is no head tracker UART to share. The SBUS output has 16 channels, so an axis read from a receiver channel above 16 is not in it; it still reaches a serial gimbal and the servo mixer.
* The resolution is that of the radio link: 1 us is about 0.36 degrees. Use a full-resolution channel mode; some links send the higher channels with only a few bits.

The UART is set up as inverted SBUS (100000 baud, 8E2). Turn on `headtracker_sbus_fast` if the source sends SBUS Fast (200000 baud). Turn off `headtracker_sbus_inverted` if the signal reaches the UART non-inverted, for example through an external inverter on a UART that cannot invert (F4 and AT32 boards); this also makes the SBUS output on that UART's TX non-inverted.

The **Sensors** tab can show the incoming values and link statistics (frames received, accepted, failsafe and signal-loss frames) to check wiring and channel assignment.

## Behaviour

* **Pan and roll** are treated as wrapping (continuous 360 degree) inputs. Each is taken relative to its center and unwrapped, so the output follows the head through the point where the input wraps, and is back at center whenever the head is.
* **Tilt** is taken relative to its center the same way (the SBUS middle value until a center is captured).
* **Scale:** a head turn of 180° from center is full travel on every axis, the same scale as the Walksnail head tracker. That is ±2048 for the serial gimbal and the mixer inputs (1000 to 2000 us on a servo), and 192 to 1791 in the SBUS output. The DJI Goggles 3 send a full turn of pan and roll as 192 to 1791, so at ratio 1 the SBUS output carries the goggles' own values, taken from the captured center.
* `headtracker_pan_ratio`, `headtracker_tilt_ratio` and `headtracker_roll_ratio` scale the movement around the center, once on each path, and the result is held at full travel. A ratio of 180 divided by the head angle that should give full travel works well:

| Head angle for full travel | Ratio | Typical use |
| --- | --- | --- |
| 360° | 0.5 | Gimbal with more than ±180° of pan, followed 1:1 |
| 180° | 1.0 | Serial gimbal or 360° servo, followed 1:1 |
| 90° | 2.0 | Full travel at a comfortable head turn |
| 60° | 3.0 | Full travel with little head movement |

* When a channel setting is changed while running, the first frame of the new channels is taken as the center.
* Pan and roll are Euler angles, which are poorly defined when you look nearly straight up or down, and are reported mirrored by 180° when the goggles are turned past vertical. Head trackers such as the DJI Goggles 3 then flip pan and roll by about 180° in one frame, which swings the gimbal to an end stop. Turn on `headtracker_sbus_dji_g3_fix` (**DJI G3 Deviation Fix** in the Configurator) to prevent that:
  * above 75° of pitch, the goggles may send the same head pose in its twin form: pan and roll half a turn on and pitch mirrored. Of the two forms, the one nearer the current output is used, so pan keeps following the head and does not swing round;
  * tilt stays within 90° up or down: the camera never goes over the top;
  * a pan or roll change of more than 45° between two samples is ignored, since no head turns that fast. A jump that lasts longer than 100 ms is real (the goggles were turned past vertical, or the input was lost for a moment) and is followed, with pan taken the short way from center;
  * coming back down from near vertical, pan is also taken the short way from center.
* Roll is always taken the short way from center: no head rolls further than half a turn.
* Frames that have the failsafe or signal-loss flag set, or an unknown end byte, are ignored. If no valid frame arrives for 100 ms, the head tracker is reported as invalid and the SBUS output goes back to the mixer servo values, with 1500 us on channels the mixer does not use.

## HEADTRACKER CENTER mode

Each time this mode changes, when it is switched on and when it is switched off, the current head position becomes the new center: pan and roll restart from center and the current tilt is used as the tilt center. A toggle switch recenters on every flip; a momentary button recenters on press and again on release.

## Settings

| Setting | Default | Description |
| --- | --- | --- |
| `headtracker_type` | `NONE` | Set to `SBUS`, or `RX_CHANNELS` for receiver channels |
| `headtracker_pan_channel` | 15 | Channel used for pan (SBUS: 1-16; RX_CHANNELS: receiver channel) |
| `headtracker_tilt_channel` | 14 | Channel used for tilt (SBUS: 1-16; RX_CHANNELS: receiver channel) |
| `headtracker_roll_channel` | 16 | Channel used for roll (SBUS: 1-16; RX_CHANNELS: receiver channel) |
| `headtracker_pan_ratio` | 1.0 | Scales pan movement around the center |
| `headtracker_tilt_ratio` | 1.0 | Scales tilt movement around the center |
| `headtracker_roll_ratio` | 1.0 | Scales roll movement around the center |
| `headtracker_sbus_fast` | `OFF` | Read SBUS Fast (200000 baud). `SBUS` only |
| `headtracker_sbus_inverted` | `ON` | Inverted (standard) SBUS on the head tracker UART. `SBUS` only |
| `headtracker_sbus_dji_g3_fix` | `OFF` | Handle the twin pan/roll form near straight up/down, keep tilt within 90° and ignore short jumps |

Example CLI setup with the head tracker on UART3:

```
serial 2 1073741824 115200 115200 0 115200
set headtracker_type = SBUS
set headtracker_pan_channel = 15
set headtracker_tilt_channel = 14
set headtracker_roll_channel = 16
save
```

Example CLI setup with head tracking on receiver channels 14 to 16:

```
set headtracker_type = RX_CHANNELS
set headtracker_pan_channel = 15
set headtracker_tilt_channel = 14
set headtracker_roll_channel = 16
save
```
