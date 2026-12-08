# Servo configuration

Servos can be configured from the graphical user interface's `Outputs` tab.

* MID: middle/neutral point of the servo
* MIN: the minimum value that can be sent to the servo is MIN * Rate
* MAX: the maximum value that can be sent to the servo is MAX * Rate
* Rate: servo command = servo rate * mixer output
* Reverse: if enabled the servo output is reversed

CLI commands to configure servos:

The `servo` command is used to list or modify servo's configuration. To list the current servo's configuration run the `servo` command without parameters.

To change the configuration of a servo use the `servo` command with the following syntax: `servo <n> <min> <max> <mid> <rate>`. `<n>` is representing the index of the servo output defined by a servo mixer (See (mixer documentation)[https://github.com/iNavFlight/inav/blob/master/docs/Mixer.md]). The other parameters must be positive integers apart from the rate wich valid range is [-125, 125].

## Servo tester

The `Servo Tester` button next to `Connect` in the Configurator turns the flight controller into a simple servo tester, to center servos and set up linkages before anything is configured. It needs a firmware file that contains the tester, see [Firmware variants](#firmware-variants).

**Remove all propellers first.** An ESC connected to one of the driven outputs receives the pulses.

* The board reboots into the tester. It ends with the next reboot or power cycle, `Disconnect` reboots it. No setting is changed and no position is stored.
* Servo-capable outputs from S3 on are driven at 50 Hz. Left out are outputs that share a timer with a motor of the mixer or with an enabled LED strip, outputs used by a serial port or ADC, and timers set to another function on the Outputs tab. With an empty motor mixer no output is kept free for motors.
* S.Bus servos are driven as well when `servo_protocol` is `SBUS` or `SBUS_PWM` and a port has the servo serial function.
* An output stays without pulses until its slider is moved. S.Bus channels start at 1500 us. Positions are held when the connection is lost.
* Pulses go from 500 to 2500 us, past the servo limits. S.Bus is limited to about 988 to 2012 us.
* Arming and motor commands are blocked, the CLI shows `SERVOTEST` as the arming reason.

### Firmware variants

| File | CMake option | Content |
| --- | --- | --- |
| `inav_<version>_<target>.hex` | `-DSERVO_TESTER=OFF` (default) | The regular firmware, without the tester |
| `inav-with-servotester_<version>_<target>.hex` | `-DSERVO_TESTER=ON` | The regular firmware with the tester |
| `inav-servotester-only_<version>_<target>.hex` | `-DSERVO_TESTER=ONLY` | The tester alone, it cannot fly |

With the tester alone:

* The board is always in the tester, also after a reboot or power cycle.
* The stored settings are used but never written. Flash it **without** a full chip erase, then the regular firmware of the same version finds them unchanged afterwards. Without valid settings, for example on a new board or with those of another major version, the tester runs on the defaults of the board. It then knows no motors and drives every servo output from S3 on, so disconnect the ESCs.
* The Configurator flashes the regular firmware again without the boot button. Make a backup of the settings with the regular firmware: in this CLI there are only `dfu`, `exit`, `help`, `status` and `version`.
* Sensors, receivers, telemetry, OSD, VTX and logging are left out. The battery voltage is shown if it is measured by the board itself or reported by the ESCs.

Boards with an RP2350 have no servo tester, for them only the regular firmware can be built.

## Servo filtering

A low-pass filter can be enabled for the servos.  It may be useful for avoiding structural modes in the airframe, for example.

### Configuration

Currently, it can only be configured via the CLI:

Use `set servo_lpf_hz=20` to enable filtering. This will set servo low pass filter to 20Hz.

### Tuning

One method for tuning the filter cutoff is as follows:

1. Ensure your vehicle can move at least somewhat freely in the troublesome axis.  For example, if you are having yaw oscillations on a tricopter, ensure that the copter is supported in a way that allows it to rotate left and right to at least some degree.  Suspension near the CG is ideal.  Alternatively, you can just fly the vehicle and trigger the problematic condition you are trying to eliminate, although tuning will be more tedious.

2. Tap the vehicle at its end in the axis under evaluation.  Directly commanding the servo in question to move may also be used. In the tricopter example, tap the end of the tail boom from the side, or command a yaw using your transmitter.

3. If your vehicle oscillates for several seconds or even continues oscillating indefinitely, then the filter cutoff frequency should be reduced. Reduce the value of `servo_lowpass_freq` by half its current value and repeat the previous step.

4. If the oscillations are dampened within roughly a second or are no longer present, then you are done.  Be sure to run `save`.
