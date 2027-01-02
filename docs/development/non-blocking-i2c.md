# Non-blocking I2C transfers

How a driver starts an I2C transfer without waiting for it, how the platform
drivers carry it to the end, and what happens when it fails. This document
covers the bus layer, the barometer, the compass and the pitot, the first
sensors converted to it. The rangefinder follows in a later change.

## Why

An I2C register read of 6 bytes at 400 kHz keeps the wire busy for about
200 µs. Every `busReadBuf()` spins in the platform driver until the whole
transfer has finished, so a BARO task that needs a few microseconds of CPU
shows up as 100 to 300 µs in `tasks`, and the compass, pitot and
rangefinder tasks behave the same way.

With the calls below a task starts a transfer, returns, and picks up the
result on a later run. The wire time stays the same, the CPU time moves to a
handful of short interrupts. The model follows Betaflight: no bus queue, no
DMA, one outstanding transfer per bus, the owner polls for its completion.

## Platform drivers (`drivers/bus_i2c_*.c`)

Every platform implements the same `drivers/bus_i2c.h` API:

| Function | Behaviour |
|---|---|
| `i2cRead()`, `i2cWrite()`, `i2cWriteBuffer()` | Blocking, unchanged for callers. They first wait for a pending non-blocking transfer, so drivers that were not converted keep working on a shared bus. |
| `i2cReadStart()`, `i2cWriteStart()`, `i2cWriteBufferStart()` | Start a transfer and return at once. `false` means nothing was started (bus busy or start failed), try again later. |
| `i2cBusy(device, addr, &error)` | `true` while the given slave's non-blocking transfer runs. `error` reports the outcome of that slave's last completed transfer; the result is kept per address, so another device using the bus in between does not overwrite it. |

| Platform | Implementation |
|---|---|
| STM32F4 | Own interrupt-driven engine in `bus_i2c_stm32f40x.c`, ported from the Betaflight `bus_i2c_stm32f4xx.c` driver. Blocking calls use the same engine and wait for it. |
| STM32F7 | Own interrupt-driven engine on the I2C registers in `bus_i2c_stm32f7xx.c`, the ST HAL I2C module is not built. One CR2 write starts a transfer, the handler feeds TXDR / drains RXDR, issues the repeated START of a register read at TC and finishes at STOPF. Blocking calls use the same engine and wait for it. |
| STM32H7 | `HAL_I2C_Mem_Read_IT()` and friends in `bus_i2c_hal.c`, completion through the `HAL_I2C_*CpltCallback()` / `HAL_I2C_ErrorCallback()` hooks. |
| AT32F43x | The `i2c_application` interrupt handler for the data phase. Its `i2c_memory_*_int()` calls busy-wait for the slave and register address, so the driver does not use them: it sends the register byte from its own event interrupt wrapper and, for a read, issues the repeated START there at TDC (the register byte goes out with a software STOP). The start call only programs the peripheral and checks BUSYF once. |
| RP2350, software I2C, SITL | Synchronous: the start call completes the transfer and returns `true`, `i2cBusy()` is always `false` and carries the outcome. A NACK is a failed transfer, not a refused start. |

`i2cWriteStart()` copies the data byte into driver-owned storage, the caller
does not have to keep it alive. Buffers given to `i2cReadStart()` and
`i2cWriteBufferStart()` must stay valid until `i2cBusy()` reports idle, so
drivers use static buffers.

A write with a zero length sends the register byte alone (the HAL and AT32
blocking paths refuse zero-length transfers, the drivers wrap that). The F7
refuses a register write of 255 data bytes: with the register byte that is
256, one more than its NBYTES field holds.

## Bus layer (`drivers/bus.h`)

| Function | Behaviour |
|---|---|
| `busReadBufStart(dev, reg, buf, len)` | Non-blocking register read. On SPI the read completes inside the call. |
| `busWriteStart(dev, reg, data)` | Non-blocking single register write. |
| `busWriteBufStart(dev, reg, buf, len)` | Non-blocking multi-byte write, the buffer must stay valid until the bus is idle. A zero length sends the register byte alone. |
| `busIsBusy(dev, &error)` | Poll for completion of this device's transfer: `true` while it is on the bus, otherwise `error` carries its outcome. Another device's transfer on the same bus does not affect the result. SPI reports idle. |
| `busReadStepResult_e` | `BUS_READ_STEP_BUSY` (nothing started), `BUS_READ_STEP_NEXT` (intermediate transfer started), `BUS_READ_STEP_LAST` (final transfer started). Used by sensors whose sample needs several transfers. |

Raw access (`reg == 0xFF` with `DEVFLAGS_USE_RAW_REGISTERS`) works the same
way as for the blocking calls.

## Timeouts and recovery

A non-blocking transfer is abandoned when it makes no progress for
`I2C_TIMEOUT` (10 ms) while somebody looks at it: the peripheral is
reinitialised with `i2cInit()`, the error counter goes up and the failure is
recorded for the transfer's owner. Progress is the number of bytes still to
go (`XferCount` on the H7 HAL, `pcount` on the AT32, byte index and register
phase on the F4 and F7), not the time since the start:

* A gap between two looks longer than 1 ms counts as 1 ms. A main loop that
  was busy elsewhere for a while (a settings save) does not get a transfer
  that is merely late declared stuck, because the interrupts carried it on in
  the meantime and the next look sees the progress.
* A transfer that really is stuck still times out when looked at seldom:
  about ten looks at 1 ms intervals, or 10 ms of a blocking wait.

A NACK or a bus error ends a non-blocking transfer at once: the error is
recorded for its owner and the counter shown by `status` goes up. The
peripheral is not reinitialised for that, it is fine after a NACK, so an
unplugged sensor costs one short failed transfer per attempt and nothing
more. The F4 and F7 drivers
do not reinitialise on a NACK for blocking calls either; the H7 HAL and AT32
blocking calls keep reinitialising on failure, as before.

The F4 handlers never wait on the bus or reinitialise the peripheral
themselves. The I2C interrupts sit above the motor timers and an unstick
clocks the bus for up to a few ms, so a transfer the handler has to give up
on (a bus error with a START still pending) only flags the bus: the next
`i2cBusy()` or start call on that bus finishes the cycle with a STOP and
reinitialises the peripheral from task context. The repeated START after the
register address is programmed without waiting for it to go out: the handler
clears BTF with a DR read (the ChibiOS I2Cv1 sequence) so the event interrupt
does not re-enter until the START is on the bus and EV5 fires. A repeated
START that never goes out on a held bus shows up as a stuck transfer through
the progress timeout, like any other stalled phase.

The F7 handler follows the same rule. A NACK needs nothing from it: the
hardware sends the STOP itself and the transfer ends at STOPF with the error
recorded. A bus error or an arbitration loss leaves the peripheral anywhere
in the transfer, so the handler gives up on it and flags the bus; the next
`i2cBusy()` or start call reinitialises the peripheral from task context,
like on the F4.

A bus that refuses every start as busy with no transfer of ours in flight
(`HAL_BUSY` on the H7, `BUSYF` on the AT32) is a fault the stuck detection
cannot see, since nothing is in progress. The drivers count the refused
starts the same way as the stuck looks and reinitialise the peripheral after
`I2C_TIMEOUT` of them; the error counter goes up and the failure is recorded
for the address that asked, so the owner sees it on its next `busIsBusy()`.
The F4 and F7 engines do not check the busy flag before a start: the F7
peripheral sends the START once the bus is free, so a held bus shows up on
both as a stuck transfer.

A blocking call issued while a non-blocking transfer is on the bus waits for
it with the same stuck detection, then runs as before.

## Barometer (`sensors/barometer.c`, hooks in `drivers/barometer/barometer.h`)

```
start_ut -> (ut_delay) -> read_ut -> get_ut -> start_up -> (up_delay) -> read_up -> get_up -> calculate
```

* `start_*` triggers a measurement, usually a `busWriteStart()`. The
  matching `read_*` is only called once that write is over; a write that
  failed (NACK, bus error) restarts the phase, since the sensor's data
  registers would still hold the previous conversion.
* `read_*` starts the data transfer with `busReadBufStart()` and returns
  `false` when the bus is busy.
* `get_*` only parses the static buffer and returns `false` when the sample
  is unusable (the phase is restarted).
* `combined_read = true` skips the temperature phase for sensors that deliver
  both values in one read.
* Drivers without `read_*` hooks keep their blocking `get_*` and run exactly
  as before.

While a transfer is on the bus the task asks to be called again after 1 ms,
otherwise it returns to the sensor's delays. A delay of 0 keeps the current
task period. The position estimator is fed only when a new sample was
produced, the 1 ms steps bring it nothing.

Converted so far:

* **DPS310 / SPL07-003**: the sensor runs in continuous mode. The temperature
  phase reads `MEAS_CFG` every `ut_delay` and `get_ut` checks `PRS_RDY`; a
  clear flag restarts the phase, a set flag moves on to the pressure phase,
  which reads the six result bytes one scheduler step later. Same sample
  rate as before, the sensor's 32 per second.
* **SPL06-001**: command mode, two phases. `start_ut` fires the temperature
  command, the temperature bytes are read after `ut_delay`, then the same for
  the pressure. A sample takes `ut_delay + up_delay` plus two 1 ms steps,
  practically the previous cadence.
* **BMP280 / BME280**: forced mode. `start_up` fires the one-byte trigger
  write, the pressure phase reads the six-byte frame after `up_delay`, and
  the next trigger follows right after the parse. Note the cadence: a sample
  now takes `up_delay` plus one 1 ms step instead of `2 * up_delay`, because
  the blocking cycle spent its second half idle. For the default
  oversampling that is about 24 ms per sample instead of 46 ms.

The remaining barometer drivers are untouched and still block.

## Compass (`sensors/compass.c`, hooks in `drivers/compass/compass.h`)

`readStart(mag, firstStep)` returns a `busReadStepResult_e`. It is called with
`firstStep` set for the first transfer of a sample and again after every
completed transfer until it returns `BUS_READ_STEP_LAST`; `read()` then only
parses. `compassUpdate()` returns the delay until its next call: 1 ms while a
transfer is on the bus, the regular 100 ms period once the sample was
handled. Drivers without `readStart` keep their blocking `read()`.

Converted so far: QMC5883L and QMC5883P, two transfers per sample. The status
byte is read first; the six data bytes only when `DRDY` confirms a fresh
sample, otherwise `read()` reports the miss as before. A sample costs three
task runs about 1 ms apart, then the task sleeps for the rest of the period.

## Pitot (`sensors/pitotmeter.c`, hooks in `drivers/pitotmeter/pitotmeter.h`)

Same `readStart(pitot, firstStep)` contract as the compass, driven from the
existing pitot protothread. It is called with `firstStep` set for the first
transfer of a sample and again after every completed transfer until it
returns `BUS_READ_STEP_LAST`; `get()` then only parses the static buffers
and `start()` triggers the next measurement. `start()` may be non-blocking
as well (`busReadBufStart()`, `busWriteStart()`). A start refused because
another device holds the bus is retried after 1 ms, and the sensor `delay`
runs from the accepted one. The outcome of an accepted start is not waited
for: a NACKed trigger shows up as a stale or zero reading that `get()`
rejects, as it did before. A new measurement is triggered after every
sample, also after one that `get()` rejected or that a bus error ended,
since the sensor has nothing left to deliver then.

`pitotUpdate(currentTimeUs)` returns the delay until its next call,
counted from `currentTimeUs`, the start of the run as the scheduler sees
it:

* 1 ms while a transfer is on the bus, or a start or transfer was refused.
  Refused starts and transfers and failed transfers are counted, and only
  a transfer that completes clears the count; an accepted start does not,
  since a device that stalls every transfer gets every start accepted.
  After 20 of them (about one period of 1 ms retries) a refused start or
  transfer is retried once per regular period, so a dead bus or a device
  that hangs every transfer does not keep the task at 1 kHz.
* After a trigger, the time until the first transfer of the next sample:
  once `delay` is over, and not before 20 ms since the previous sample
  began. Samples start at 50 Hz however long the transfers of the previous
  one took; a sensor whose `delay` is longer than the period sets the rate
  itself. The scheduler counts the delay from the start of its loop and
  the task gets the time only after the loop's own work, so a run can
  start a little early: 100 µs of slack go on top of `delay`, and a run
  that is earlier still is scheduled again for the rest of it. `delay`
  itself is never cut short.

Drivers without `readStart` keep their blocking `get()` and the regular
20 ms period; the MSP, ADC, fake and virtual pitots need no change.

Converted so far:

* **MS4525**: `start()` is the one byte measurement request, the sample is
  two four byte frames (`NEXT`, `LAST`) checked against each other as
  before. They are read one task run (about 1 ms) apart instead of back to
  back; the sensor keeps the result of a measurement until the next request,
  so both frames still carry the same measurement and the check still
  catches bus errors only.
* **MS5525**: `start()` writes the conversion command, the sample is one
  three byte ADC read. A zero result means the conversion has not finished
  or was never started, the same phase is repeated.
* **DLVR-L10D**: one four byte read, no trigger.

A sample costs two or three task runs about 1 ms apart, then the task sleeps
until the next sample is due. In `tasks` the PITOT rate is therefore not a
fixed 50 Hz, the average execution time is what matters.

## Converting a driver

1. Replace the bus access in the periodic measurement path with a static
   buffer and a `busReadBufStart()` / `busWriteStart()` call. Return "busy"
   to the caller when the start call refuses, and try again on the next run.
2. Pick up the result on a later run: `busIsBusy(dev, &error)` is `false`
   once the transfer is over, `error` says whether the buffer is valid.
3. Keep the parse step free of bus access.
4. Leave initialisation and detection on the blocking calls; they wait for a
   pending transfer first, so they are safe on a shared bus.
5. One outstanding transfer per device. A sample made of several transfers
   (status, then data) takes several runs.

Drivers for other buses (SPI gyros, MSP, fake sensors) need no change.

## Debugging

`set debug_mode = I2C`, then `showdebug` in the CLI:

| Field | Meaning |
|---|---|
| `debug[0]` | interrupts during the last transfer (about 10 for a 6 byte read on F4, 8 or 9 on F7) |
| `debug[1]` | error interrupts since boot |
| `debug[2]` | duration of the last transfer in µs (about 200 for 6 bytes at 400 kHz) |
| `debug[3]` | longest single interrupt handler run in µs (F4 and F7) |
| `debug[4]` | longest wait for a START / STOP bit release in µs (F4 only) |
| `debug[5]` | I2C error counter, also shown by `status` |
| `debug[6]` | F4: interrupt enables found at transfer start (1024 is normal). F7: ISR flags at the last error (16 NACK, 256 bus error, 512 arbitration lost) |
| `debug[7]` | time spent in the start call in µs, should be a few µs |

## Known limitations

* No bus arbitration queue: a device that finds the bus busy retries later.
  Fine at the 10 to 60 Hz rates the sensors use.
* The RP2350 driver is still blocking.
* SPI stays synchronous.
