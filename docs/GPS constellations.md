# GPS constellations

On a u-blox M8 or newer, INAV turns the constellations on and off by itself at every start, from these settings:

| Setting | Constellation | Default |
| --- | --- | --- |
| (always on) | GPS | on |
| `gps_ublox_use_galileo` | Galileo | ON |
| `gps_ublox_use_beidou` | BeiDou | ON |
| `gps_ublox_use_glonass` | GLONASS | OFF |

On an M10 or F10, QZSS goes on together with GPS.

Other GPS providers (MSP, CRSF, DroneCAN) and u-blox 7 or older keep their own configuration: the settings do nothing there.

## BeiDou has two signals, and GLONASS decides which one

BeiDou sends two civil signals in the band these receivers listen to:

| Signal | Frequency | Sent by |
| --- | --- | --- |
| B1I | 1561.098 MHz | all BeiDou satellites |
| B1C | 1575.42 MHz, the same as GPS L1 and Galileo E1 | the newer ones only (BeiDou-3) |

GLONASS L1 is on a third frequency, around 1602 MHz. On an M10 INAV picks the BeiDou signal from `gps_ublox_use_glonass`:

| GLONASS | BeiDou on an M10 |
| --- | --- |
| OFF | B1I |
| ON | B1C |

An M10 refuses the four constellations together with BeiDou on B1I, and runs them with BeiDou on B1C. The price is the older BeiDou satellites, which are mostly over Asia.

Other receivers:

- **M10 with firmware SPG 5.00:** it has no B1C, so BeiDou does not run while GLONASS is on.
- **F10:** BeiDou is always on B1C, with B2a as its second band. It has no GLONASS.
- **M8, M9 and F9:** BeiDou is always on B1I.

## How many at once

`status` shows, under the GPS, which constellations run (first number) and which are on from the factory (second number), and how many the receiver says it can run at once.

That count is not always a limit: M10 receivers with firmware SPG 5.10 say 3 and run all four. INAV asks for everything that is selected and lets the receiver decide. If the receiver refuses, it keeps the constellations it had, the settings stay as they are, and `status` says `The receiver runs other constellations than the settings`.

While disarmed, a change to one of the three settings above goes to the receiver at once, without a save or a reboot, so a selection can be tried first. The Configurator does that when the selection changes: it saves only if the receiver runs everything that was asked, otherwise the previous selection comes back.

Ground assistance (`gps_sbas_mode`) and QZSS do not take a place in the count.

More constellations also lower the highest update rate a receiver can keep, see its datasheet.
