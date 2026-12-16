# Navigation

The navigation system in INAV is responsible for assisting the pilot allowing altitude and position hold, return-to-home and waypoint flight.

## NAV ALTHOLD mode - altitude hold

Altitude hold requires a valid source of altitude - barometer, GPS or rangefinder. The best source is chosen automatically.
In this mode THROTTLE stick controls climb rate (vertical velocity). When pilot moves stick up - aircraft goes up, pilot moves stick down -
aircraft descends, you keep stick at neutral position - aircraft maintains current altitude.


### CLI parameters affecting ALTHOLD mode:
* *nav_use_midthr_for_althold* - when set to "0", firmware will remember where your throttle stick was when ALTHOLD was activated - this will be considered neutral position. When set to "1" - 50% throttle will be considered neutral position.


### Related PIDs
PIDs affecting altitude hold: ALT & VEL
PID meaning:
* ALT - translates altitude error to desired climb rate and acceleration. Tune P for altitude-to-velocity regulator and I for velocity-to-acceleration regulator
* VEL - translated Z-acceleration error to throttle adjustment

## Throttle tilt compensation

Throttle tilt compensation attempts to maintain constant vertical thrust when copter is tilted giving additional throttle if tilt angle (pitch/roll) is not zero. Controlled by *throttle_tilt_comp_str* CLI variable.

## NAV POSHOLD mode - position hold

Position hold requires GPS, accelerometer and compass sensors. Multirotor requires barometer, unless is enabled. Flight modes that require a compass (POSHOLD, RTH) are locked until compass is properly calibrated.
When activated, this mode will attempt to keep copter where it is (based on GPS coordinates). From INAV 2.0, POSHOLD is a full 3D position hold. Heading hold in this mode is assumed and activated automatically.

### CLI parameters affecting POSHOLD mode:
* *nav_user_control_mode* - can be set to "0" (GPS_ATTI) or "1" (GPS_CRUISE), controls how firmware will respond to roll/pitch stick movement. When in GPS_ATTI mode, right stick controls attitude, when it is released, new position is recorded and held. When in GPS_CRUISE mode right stick controls velocity and firmware calculates required attitude on its own.


### Related PIDs
PIDs affecting position hold: POS, POSR
PID meaning:
* POS - translated position error to desired velocity, uses P term only
* POSR - translates velocity error to desired acceleration

## Marker Guidance Target Consumer (MSP)

INAV can consume externally computed marker offsets over MSP and use them for:
1. precision landing alignment
2. marker-relative position hold in POSHOLD
3. marker-relative containment (indoor limiter behavior)

### Build-time availability
This feature is compiled only when `USE_MARKER_GUIDANCE` is enabled for the target.
On flash-constrained targets, it can be excluded at build time to preserve headroom.

### Updating from the earlier PL branch

The maintenance-10.x merge changes the navigation configuration layout. Back up
`diff all` before flashing, then restore and verify NAV/PL settings: the old
navigation parameter group is reset rather than interpreted using the new layout.
The former `nav_fw_wp_turn_smoothing` setting is replaced by `nav_fw_wp_turn_mode`;
review it explicitly instead of replaying that obsolete CLI line. Re-select
`set debug_mode = MARKER_GUIDANCE` by name because upstream added debug modes.
The receiver also needs the command ID change described below.

After the next-10.1 merge, re-select `set debug_mode = MARKER_GUIDANCE`
and save again: upstream `I2C` now occupies its former numeric slot.
This merge does not change the marker MSP command ID or payload.

### MSP payload
`MSP2_INAV_SET_MARKER_GUIDANCE_TARGET` (`8757 / 0x2235`) has one fixed 20-byte little-endian request:

After merging maintenance-10.x, update the receiver command ID from `0x2232` to
`0x2235`. Upstream uses `0x2232` for `MSP2_INAV_MAG_UNALIGNED`; there is no legacy
PL alias. The 20-byte request and five-byte reply layouts are unchanged.

| Bytes | Type | Field | Meaning |
|---|---|---|---|
| 0..1 | `int16_t` | `offsetNorthCm` | Levelled horizontal offset from the vehicle to touchdown, North in INAV's local earth frame |
| 2..3 | `int16_t` | `offsetEastCm` | Levelled horizontal offset from the vehicle to touchdown, East in INAV's local earth frame |
| 4..5 | `int16_t` | `yawErrorDeciDeg` | Signed shortest turn from current heading to landing heading, from `-1800` to `1800` |
| 6..7 | `uint16_t` | `markerAglCm` | Positive distance from vehicle body origin to the landing reference plane |
| 8..15 | `uint64_t` | `captureTimeUs` | Nonzero original camera capture timestamp, microseconds on the producer's monotonic clock |
| 16..19 | `uint32_t` | `captureAgeMs` | Conservative frame age at receiver MSP transmission, milliseconds; includes processing and upstream transport/queue delay |

The old 4-byte and 8-byte requests and all other request sizes are rejected. There is no version, confidence, validity flag or marker identity field. North/East is the only supported XY frame. Update producer/receiver and FC together; do not auto-fallback to the old payload.

Example: North `-123 cm`, East `456 cm`, yaw error `-90.0 deg`, marker AGL `321 cm`, capture time `1000000 us` and age `40 ms` are encoded as `85 FF C8 01 7C FC 41 01 40 42 0F 00 00 00 00 00 28 00 00 00`.

Capture timestamps are never subtracted from the FC clock. A duplicate timestamp is rejected without refreshing the target or advancing confirmation. Backward timestamps are rejected while the previous accepted stream is fresh; after a receive gap longer than `nav_marker_guidance_max_target_age_ms`, a backward timestamp can seed a restarted producer, without computing velocity across the restart. The producer must flush old queued frames after a restart and must not reset the capture clock for each detection or tag. Timestamp zero and unknown age (`UINT32_MAX`) return `INVALID_TARGET`. Frames already older than `nav_marker_guidance_max_target_age_ms`, duplicates and out-of-order frames return `STALE`.

The receiver must preserve capture time and calculate age using correctly related clocks or a conservative transport-delay bound. Subtracting Pi time from receiver/FC uptime is invalid. Final UART/FC scheduling delay is not included in the reported age. PL uses the confirmed frame's reported age plus elapsed FC time since receipt for XY, heading and marker velocity freshness. An unconfirmed candidate cannot refresh that timestamp. Velocity fusion aligns the exposure interval with IMU history; it does not extrapolate the position target. CONTAINMENT retains its receipt-based target lifetime.

After transition capture, output settling, a position-estimate interruption or VTOL recovery, PL requires a new sample whose estimated capture time is at or after release. A queued frame predating both releases returns `STALE`. Roll/pitch and yaw stick takeovers apply this rule independently to XY and heading; altitude input does not block either. Retaining a previously latched heading or position on loss is distinct from accepting a new correction.

On receipt, INAV adds the relative North/East offset directly to the current local vehicle position and stores the resulting absolute marker position. No FC-side yaw rotation is applied to XY. The stored target does not rotate or move with the vehicle before the next packet. INAV converts the relative yaw error into one absolute heading target at receipt time. The same cached North/East reference is used by precision landing and containment. `markerAglCm` is the PL-provided height above the marker landing plane; INAV uses the last fresh value as an additional low-altitude reason to suppress a climb-and-retry.

In `PL` mode, the first target and any later target that jumps outside the consistency tolerance must be seen in three consecutive fresh packets before it can replace the navigation target. The tolerance is the largest of `10 cm`, `nav_marker_guidance_radius_cm`, or 5% of marker AGL. A non-matching packet restarts confirmation while the previous confirmed target remains active until it becomes stale. This rejects a single pose jump without adding tag identity or quality fields to MSP. `CONTAINMENT` keeps immediate packet application.

The five-byte reply is `accepted`, `used_now`, `nav_guidance_state`, `reason`, `retry_count`. `accepted = 1` means the complete sample passed wire/range/timing validation and entered the target confirmation path. It does not necessarily mean that this packet has already replaced the confirmed target. `used_now = 1` means this packet was committed and can currently affect an allowed navigation controller; a valid sample can be accepted with `used_now = 0` while confirmation is pending or outside an allowed mode.

ACK `reason` values are:

| Value | Reason |
|---|---|
| 0 | `OK` |
| 1 | `NOT_ENABLED` |
| 2 | `STALE` |
| 3 | `OFFSET_TOO_LARGE` |
| 4 | `NOT_MC_PROFILE` |
| 5 | `NOT_IN_POSHOLD_OR_LAND` |
| 6 | `FAILSAFE` |
| 7 | `INVALID_TARGET` |
| 8 | `NOT_ARMED` |
| 9 | `POSITION_UNAVAILABLE` |

Disabled guidance, zero marker AGL, yaw error outside `[-1800, 1800]`, an excessive horizontal offset, or an unavailable local XY estimate returns `accepted = 0` and does not change the previous confirmed target or its receive timestamp. A usable local XY estimate is required because INAV converts the relative North/East packet into one fixed local marker position at receipt time.

### Mode gating
Marker guidance can influence navigation only when:
* active profile is MC/VTOL-hover-capable
* `nav_marker_guidance_mode` is not `OFF`
* the local XY position estimate is usable

Outside those navigation contexts, updates may still be cached but do not affect navigation loops. A packet observed while the fixed-wing profile is active is never reused after switching to MC; a new MC observation is required. Disabling marker guidance clears its cached target, so re-enabling it also requires a new packet.

### POSHOLD behavior
When `nav_marker_guidance_mode = PL`:
* FC uses marker offsets to center above the target in POSHOLD.
* while a marker sample is fresh, its absolute XY position temporarily replaces the normal POSHOLD XY target; it is not added as a second velocity command
* the normal MC position controller converts that target into velocity and attitude commands using the configured navigation speed, acceleration and angle limits
* marker guidance does not replace the velocity PID or its wind/bias compensation. During continuous tracking of the same target, a persistent velocity error must continue accumulating I. A small commanded bank angle that is correctly followed by the aircraft is different from a large bank demand that the attitude controller cannot achieve. Diagnose desired versus measured velocity, commanded versus measured attitude and motor saturation separately before increasing gains
* when PL first takes XY control, takes it again after braking in place, or confirms a substantial target replacement, INAV can remove the part of inherited XY integral correction that makes the complete controller output oppose the newly required velocity correction. A brief missing pose does not trigger this adjustment when the same confirmed marker XY target remained owned throughout the loss and the existing lost-hold window has not expired. Normal reacquisition checks remain after that window, pilot takeover, recovery, or retry climb. During continuous tracking, simply crossing the same marker does not trigger this adjustment: the normal velocity PID integrates and brakes without marker-specific I trimming
* PL POSHOLD uses the same bounded XY position response as marker LAND: normal response near the center, increasing smoothly up to twice the normal response when the offset is large relative to marker height. For example, with a 5 cm alignment radius at 100 cm marker height, the factor is 1 at 10 cm offset, 1.5 at 20 cm, and 2 at 30 cm or more. This changes the requested horizontal velocity, not the velocity PID, and existing speed, acceleration and bank limits still apply. It does not affect ordinary GPS POSHOLD or CONTAINMENT mode. Manual roll/pitch and VTOL recovery retain priority
* roll/pitch input releases marker XY control and requires a newer marker packet before marker centering resumes
* altitude-stick input remains independent in POSHOLD and LAND, so vertical pilot control does not release marker XY or heading
* while the target is fresh, FC uses the marker heading immediately before the MC heading controller
* marker heading never overrides disarmed, failsafe, fixed-wing or manual yaw control
* marker yaw is independent of marker XY: roll/pitch does not release marker heading, while manual yaw releases only the stored heading and PL waits for a new marker packet before taking yaw control again
* POSHOLD automatic heading hold is enabled only while PL actually owns marker yaw; ordinary POSHOLD behavior is unchanged outside marker heading control
* when the target becomes stale, FC normally latches the current XY position and stops marker correction immediately; the normal position controller then brakes toward that position
* with `nav_marker_guidance_low_alt_lock_xy = ON`, a target lost at or below `nav_marker_guidance_retry_min_alt_cm` keeps the last confirmed marker XY target; this helps a pilot-controlled descent finish near the marker, while roll/pitch takeover remains available at all times

When `nav_marker_guidance_mode = CONTAINMENT`:
* FC uses marker-relative hold target:
  * `nav_marker_containment_hold_north_cm`
  * `nav_marker_containment_hold_east_cm`
* FC applies containment behavior with `nav_marker_guidance_radius_cm`:
  * inside radius: FC brakes at the current position and does not pull toward the center
  * outside radius: FC corrects back toward allowed boundary
* containment does not take yaw control

### LAND behavior
When `nav_marker_guidance_mode = PL` and target is fresh:
* during MC `RTH_LOITER_PRIOR_TO_LANDING`, INAV can use a confirmed marker target to center before descent instead of waiting until `RTH_LANDING`
* Before and during descent, unconfirmed candidates alone can pause RTH or mission LAND for at most `nav_marker_guidance_lost_hold_time_ms` from the first confirmation hold. Inconsistent candidates do not restart this timer. Confirmation continues afterwards, and a confirmed position update re-arms the timer for a future target change. This limit does not bypass alignment, stabilization, loss hold or retry requirements for a previously confirmed target.
* RTH holds its current altitude while confirmed XY is outside the current alignment region, while horizontal speed is above the settle limit, or while marker heading is not yet reached. The alignment region is the largest of `10 cm`, `nav_marker_guidance_radius_cm`, or 10% of marker AGL, so initial descent can begin from a proportionally wider region while the marker is high in the camera view; it tightens continuously during descent
* marker yaw is applied in this pre-landing phase only after confirmed marker XY is inside the current alignment region and trusted horizontal speed is no more than the lower of `nav_mc_braking_disengage_speed` or `75 cm/s`
* the complete marker XY, speed and heading condition is checked continuously and must remain settled for 500 ms before RTH starts descent
* if the marker is lost before `RTH_LANDING` and `nav_marker_guidance_low_alt_lock_xy = ON`, INAV keeps the last confirmed marker XY target instead of jumping to GPS Home; it waits at least `nav_marker_guidance_lost_hold_time_ms`, then still requires trusted horizontal speed, position alignment, heading, and the normal settle period before descent can start. A loss before LAND does not start a PL retry climb after LAND begins
* if the marker was never confirmed or `nav_marker_guidance_low_alt_lock_xy = OFF`, ordinary GPS Home behavior is retained. If the position estimate becomes unusable, marker ownership is released and the existing navigation sensor-failure handling applies. The loss timer bounds the pre-descent pause, not the lifetime of a confirmed marker XY target: with the lock ON, that target remains owned through landing or until the mode/pilot takes control. The timer is not restarted when RTH advances from pre-landing to LAND
* FC performs precision horizontal alignment to marker center during LAND
* the marker temporarily owns the XY target, while normal LAND continues to calculate the vertical descent target
* RTH landing and mission LAND use the same marker XY handover as POSHOLD. At initial PL takeover, reacquisition, or a confirmed substantial marker-target replacement, INAV checks both horizontal controller axes. Returning to the same continuously retained marker within its lost-hold window is not a new takeover and does not repeat that check. An axis that first develops a meaningful correction after acquisition is initialized separately. On a selected axis, INAV removes only enough inherited velocity-controller I-term to stop the complete output from opposing the newly required velocity correction; other axes and output already aligned with that correction are unchanged. Reconciliation is deferred while horizontal velocity is not trusted. Crossing an already tracked marker does not select an axis for reconciliation, including when following a retained target after marker loss. Normal PID integration and anti-windup remain active.
* VTOL recovery takes priority over marker pursuit. On recovery entry, PL holds the current XY position once, even if it previously held a different marker position after target loss. It does not continually move this recovery target. First acquisition is blocked during recovery; resuming marker pursuit requires a newer packet after recovery has finished.
* when marker XY first replaces Home/mission XY, is later moved substantially after confirmation, or is released, any previous VTOL landing-settle approval is discarded and evaluated again against the new active landing point
* FC uses the absolute marker heading calculated when the latest packet was accepted
* INAV uses the marker horizontal offset and marker AGL to keep the target in view while descending: normal LAND speed is retained near the image center, reduced continuously as the viewing angle grows, and paused at a horizontal offset of about 30% of marker AGL (about 17 degrees from straight down)
* the full-descent region is the larger of `nav_marker_guidance_radius_cm` or 10% of marker AGL; between that region and the pause boundary, the normal `nav_land_*` descent speed is scaled proportionally
* while a fresh marker is tracked and horizontal velocity is trusted, LAND also checks residual motion. It estimates the remaining descent time as marker height divided by the normal, unscaled LAND descent speed, and projects the current North/East velocity over that time. The more restrictive of the current-offset and projected-offset limits wins. Passing over the marker with sideways speed therefore does not automatically allow full descent. This is a conservative constant-velocity check, not a prediction of the airframe's braking performance; it can make landing slower. It introduces no new setting and does not increase XY PID gains
* for example, at 100 cm marker height and 50 cm/s normal descent, the check looks 2 seconds ahead. Being centered but still moving sideways at 10 cm/s projects a 20 cm offset: descent is reduced to half speed instead of immediately descending at 50 cm/s. At zero horizontal speed the original geometric limit is unchanged. Missing marker height or untrusted horizontal velocity retains the existing geometric check, not an indefinite new hold
* a PL descent pause captures one local altitude target rather than only requesting zero vertical velocity. The normal altitude position/velocity controllers and acceleration limits remain in use; correction speed is capped by `nav_land_minalt_vspd` and the normal automatic vertical-speed limit. The altitude target is not moved downward on every update. It is released on resumed descent, retry climb, pilot takeover, navigation-context exit, altitude-estimate loss, or when another controller takes Z ownership. VTOL recovery retains priority and uses its existing behavior instead of chasing a pre-recovery altitude. This still depends on the FC altitude estimate: marker height is not newly fused into the altitude estimator
* while descent is being reduced because of the current marker offset, marker LAND increases only the XY position response continuously from the normal NAV response up to twice that response at the pause boundary. Existing MC navigation speed, acceleration and bank-angle limits still apply. The extra response is removed as the marker returns toward the image center. PL POSHOLD uses the same position response, but ordinary GPS navigation is unchanged. The residual-motion descent check does not add another XY gain increase and remains active inside the alignment radius, where XY control is braking rather than requesting movement toward the marker
* this descent protection applies equally to RTH landing and mission LAND; descent also pauses while a substantially moved marker target is being confirmed, and it does not change POSHOLD altitude
* manual altitude-stick input releases this marker descent protection without releasing marker XY or heading control
* terrain-following altitude control retains its existing behavior and does not acquire this new local-altitude lock; changing altitude reference cannot restore an old PL pause target

With stale/lost target:
* with `nav_marker_guidance_low_alt_lock_xy = ON`, once LAND has acquired a confirmed marker, FC keeps that marker's last confirmed XY target after target loss instead of returning toward GPS Home or the mission LAND point
* while that confirmed marker target remains held, the normal velocity PID continues integrating and braking; crossing the held point does not trim its I-term
* with `nav_marker_guidance_low_alt_lock_xy = OFF`, FC latches the current XY position during the loss hold and restores the normal navigation target when fallback landing starts
* after a marker heading was acquired in this LAND context, FC keeps that last heading through lost hold, climb-and-retry and normal-landing fallback; manual yaw releases it until a new marker packet arrives
* `nav_marker_guidance_retry_min_alt_cm` controls only whether climb-and-retry is allowed; it does not decide whether a confirmed LAND marker target is retained
* at or below that threshold, either trusted INAV AGL (for example, a reliable rangefinder estimate) or the last fresh marker AGL suppresses retry and continues fallback LAND behavior. An AGL estimate marked only `EST_USABLE` can be based on global altitude and an old surface reference; it is not sufficient to declare proximity to the ground. For example, with a 50 cm threshold, a last fresh marker height of 95 cm and an untrusted AGL estimate of 40 cm, PL still enters the normal lost-target hold. A trusted AGL estimate of 40 cm or a last fresh marker height of 50 cm or less still enables low-altitude fallback. This applies to both RTH and mission LAND, including when retry count is zero
* after retry is suppressed, exhausted or disabled, descent may slow or pause for `nav_marker_guidance_lost_hold_time_ms` according to the remaining estimated XY error, then normal descent resumes if the marker remains lost
* the bounded extra LAND XY response remains available while this lost-target descent hold is active; it returns to the normal NAV response when the fallback correction window ends
* above the retry threshold, FC first enters lost-target hold for `nav_marker_guidance_lost_hold_time_ms`
* before climb-and-retry, FC must remain within 10 degrees of level and below the lower of `nav_mc_braking_disengage_speed` or `75 cm/s` horizontal speed for 500 ms; an untrusted horizontal velocity estimate also prevents retry
* optionally performs climb-and-retry up to `nav_marker_guidance_retry_count`; each climb ends when `nav_marker_guidance_retry_altitude_cm` is reached or `nav_marker_guidance_retry_timeout_ms` expires, whichever happens first
* a fresh marker packet cancels a pending hold or retry climb immediately
* if the settle conditions are not reached, FC remains in lost-target hold and does not start the retry climb
* then falls back to normal LAND behavior

While marker guidance is active, INAV retains the underlying LAND/POSHOLD XY target separately. If the navigation state refreshes that target, the saved value is updated before marker guidance writes its own target. A fresh marker replaces a temporary lost-target hold without reactivating the saved target. The saved navigation target is restored when normal landing fallback begins, roll/pitch takes XY control, the navigation context changes, the position estimate becomes unusable, or marker guidance is disabled/reset. After roll/pitch takeover or position-estimate loss, a new marker packet is required before PL can take XY ownership again. Manual yaw releases only marker heading. Altitude-stick input releases only marker Z hold/climb control and does not release marker XY or heading. This prevents a previously cached pose from unexpectedly restoring marker control while keeping the three pilot-control axes independent.

On a VTOL with `vtol_mc_protection_mode` enabled, the initial MC stopping/capture phase prevents PL from taking XY or marker-yaw ownership until the aircraft has settled. Marker guidance waits rather than pulling or turning toward the marker during that phase. A new marker packet after capture finishes is required before PL takes ownership. Movement requested by the active marker target does not restart the initial VTOL capture; capture becomes available again after marker guidance releases XY. During protected VTOL landing, the active PL XY target also becomes the reference used by the landing settle gate. The settle check and the position controller therefore agree on the same landing location instead of comparing the aircraft with the original GPS landing point while PL guides it elsewhere.

If the VTOL attitude reaches the protection bailout threshold while marker guidance is active, marker movement is paused instead of competing with recovery. During LAND, the same pause starts earlier after a substantial attitude excursion beyond the configured normal MC bank range, capped at the bailout threshold. This applies both before and after the initial landing settle is approved, while the margin above the normal command range prevents an ordinary bank requested by PL from repeatedly pausing itself. INAV holds the current XY position and current heading, gives the existing VTOL throttle reserve/bailout logic priority, pauses LAND descent, and does not advance the marker retry timers. Marker guidance resumes only after the existing VTOL settle check has continuously confirmed safe attitude and low horizontal/vertical speed. It then requires a new marker packet observed from the recovered attitude; until that packet arrives, recovered XY and yaw remain held and the normal lost-target policy applies. Pilot takeover, failsafe, disarm, fixed-wing mode, and `vtol_mc_protection_mode = OFF` keep their existing behavior.

Retry safety rule:
* retry is only entered if target was acquired at least once in the current LAND context
* if no target was ever acquired in that LAND context, no retry is performed
* set `nav_marker_guidance_retry_min_alt_cm = 0` to disable the low-altitude retry suppression
* set `nav_marker_guidance_low_alt_lock_xy = OFF` to restore the normal LAND XY target during fallback instead of holding the last confirmed marker target; this also disables the low-altitude POSH marker hold
* marker AGL is only an additional reason to suppress a climb; it never starts a retry and never replaces INAV altitude, AGL or rangefinder estimates

### Shared radius setting
`nav_marker_guidance_radius_cm` is used by both modes:
* `PL`: center-alignment deadband around marker center
* `CONTAINMENT`: allowed radius around marker-containment hold target
* `0`: continuous correction (no deadband/boundary allowance)

### Core safety semantics
* a valid packet refreshes the received sample, but PL takes a new or substantially moved XY target only after three consecutive, mutually consistent packets
* no packet inside timeout window == target lost
* marker guidance supplies one temporary XY position target, never a second velocity command
* the standard MC position controller applies the active navigation speed, acceleration, braking and attitude limits
* active MC CRUISE braking keeps ownership of XY until braking finishes; a still-fresh marker target can take ownership afterward
* active VTOL MC capture also keeps ownership of XY until its settle conditions pass
* no dynamic allocation in the runtime path

### Optical flow during PL

In `PL` mode, once marker guidance owns the XY target, a healthy optical flow
sensor can correct the INS horizontal velocity even with valid GPS. The marker
remains the position reference for centering; GPS still anchors the global
coordinate system and supplies position accuracy and fallback velocity. This is
not GPS-free precision landing and does not change vertical estimation or PID gains.

The local velocity path requires both optical flow and rangefinder support,
a fresh quality-valid flow sample (200 ms timeout), a fresh valid range sample,
range reliability at least 75%, height above 8 cm and no higher than
`inav_max_surface_altitude`, valid GPS XY, INS XY/Z and heading, and tilt no greater than
45 degrees. It rejects a horizontal velocity innovation over 200 cm/s (the
existing GPS glitch acceleration bound over the flow timeout). A zero
`inav_w_xy_flow_v` disables this correction. Flow-to-INS correction uses
`alpha = gain * dt / (1 + gain * dt)` once per new sample; a sample interval
over 200 ms is not integrated across the gap. No velocity or I-term is reset
on source changes. GPS XY velocity and acceleration-bias corrections are
suppressed while flow is selected, including between flow frames; GPS position
and all Z corrections are retained. Flow does not train the accelerometer bias.

Losing local flow uses a qualified marker velocity observation next, otherwise
returns velocity correction to GPS when available. This change
does not replace the existing GPS-loss policy: when GPS XY becomes invalid,
the generic GPS-free FLOW/dead-reckoning path and its existing validity gates
still apply. The flow coordinate origin is kept current while the PL override
is active, so that handoff does not reuse an old flow position. With no usable
source, normal navigation validity/failure handling still applies.
Manual XY takeover, FW/auto-transition, emergency/failsafe, mode exit and VTOL
capture/recovery disable this PL override. Manual yaw or altitude input alone
does not disable the XY estimator. A retained PL target during marker loss can
continue using healthy flow while PL still owns XY; no stale marker-derived
velocity is used for control.

Rangefinder altitude scales flow velocity. The height limit is currently the
existing rangefinder limit, NOT automatic identification of the flow sensor's
optical range. Do not raise it for a long-range lidar and assume that the flow
camera will work at that height. No second-rangefinder support is added here.

Marker velocity fusion assumes a stationary marker and capture-aligned,
body-origin NE offsets. It uses non-overlapping displacement windows of about
200 ms (one 20 ms history tick of camera-clock tolerance), rather than each
1 cm/100 ms step. At 10 Hz this normally uses three poses and reduces velocity
quantization from 10 to about 5 cm/s. The actual capture interval is always the
denominator; slower or irregular frames are not treated as 10 Hz.

A 64-entry, 20 ms IMU history stores integrated horizontal acceleration,
independently of GPS corrections. The interval-average inertial velocity is
subtracted from the current inertial velocity and added to the marker's measured
interval-average velocity. This propagates the delayed observation to the present
instead of treating an old velocity as current. The complete exposure interval
must fit in history; there is no extrapolation before available history. History
is periodically rebased to prevent precision loss on long flights.

Healthy flow has priority. Marker fallback uses the same `inav_w_xy_flow_v` gain,
bounded complementary correction and 200 cm/s innovation gate. Only one correction
is applied per new displacement window, with no replay on flow loss. Between
observations IMU prediction continues. While marker velocity is selected, GPS XY
velocity and XY bias corrections are suppressed, but GPS position/EPE and all Z
corrections remain unchanged. Neither PID state nor I-term is reset.

Marker fusion additionally requires actual usable IMU prediction, valid GPS XY,
INS XY/Z and heading, tilt at most 45 degrees, and active PL XY ownership. Stale,
rejected or unconfirmed observations discard the velocity window; context loss,
manual XY takeover, VTOL capture/recovery, transition and estimator gaps also clear
inertial history. Reacquisition must build a new window. A retained landing target
does not authorize reusing expired marker velocity. With no qualified local
velocity, ordinary GPS/INS handling resumes. Yaw/Z pilot takeover alone does not
release XY. A zero `inav_w_xy_flow_v` disables both local velocity corrections.

This is experimental estimator fusion, not independent proof of camera accuracy.
Capture attitude/extrinsics, marker motion, upstream filtering and incorrect age
can still bias the observation. Validate on the bench before a controlled flight;
do not simultaneously increase navigation PID gains to assess this change.

### Marker guidance debugging

Set `debug_mode = MARKER_GUIDANCE` and enable Blackbox debug fields. The eight channels are:

| Channel | Value |
|---|---|
| `debug[0]` | State in bits 0..7; page in bits 8..15; capture status in bits 16..23; raw marker velocity valid in bit 24; marker fusion reason in bits 25..31 |
| `debug[1]` | Runtime flags bitmask described below |
| `debug[2]` | Packed bytes: context, runtime reason, retry count, last MSP reply reason |
| `debug[3]` | Cached target age in milliseconds, or `-1` when no valid target is cached |
| `debug[4]` | Signed `int16` received North offset in the low word and East offset in the high word, in cm |
| `debug[5]` | Page-dependent, see below |
| `debug[6]` | Page-dependent, see below |
| `debug[7]` | Marker AGL in the low unsigned word and absolute target heading in deci-degrees in the high unsigned word |

Pages rotate every 100 ms, so one complete cycle is 600 ms. There is no new debug
mode. Decode each row using `(debug[0] >> 8) & 255`; use
`debug[0] & 255` for the original PL state. Older analysis scripts must be updated
before interpreting channels 0, 5 and 6. All other channels retain their layout.

| Page | `debug[5]` | `debug[6]` |
|---|---|---|
| 0 | Pending/committed absolute marker position N/E, cm | Requested displacement N/E, cm |
| 1 | Flow observed velocity N/E, cm/s | GPS velocity N/E, cm/s |
| 2 | Marker-derived interval velocity N/E, cm/s | INS velocity N/E before this correction, cm/s |
| 3 | Unsigned words: cached range cm, age of last processed sensor sample ms (65535 if unknown or saturated) | Estimator status below |
| 4 | Interval between accepted camera captures, us (saturated to INT32_MAX; zero on first sample/restart) | Last accepted capture age: reported age plus FC time since receipt, ms (-1 unknown, saturated to INT32_MAX) |
| 5 | Windowed marker velocity propagated to present with IMU, N/E cm/s | Its innovation relative to current INS velocity, N/E cm/s |

Marker fusion reason is: 0 inactive/reference unavailable, 1 window warmup or
expired estimate, 2 no qualified fresh observation, 3 insufficient IMU history,
4 non-finite/excessive innovation, 5 qualified but flow has priority or gain is zero,
6 marker velocity selected. Decode the top bits as unsigned.

Capture status in `debug[0]` is: 0 no sample, 1 first sample, 2 continuous,
3 duplicate rejected, 4 out-of-order rejected, 5 old frame rejected,
6 receive/capture gap, 7 target confirmation/reference reset, 8 producer clock restart,
9 capture interval below 20 ms, 10 invalid capture time/unknown age.
Bit 24 reports validity on every page; page 3 also retains the same flag in bit 25
of `debug[6]`. Status 2 alone is not a validity flag.

Marker velocity is the negative difference of consecutive confirmed body-origin
North/East offsets divided by camera capture interval. It is a raw interval-average
diagnostic on page 2, not the windowed/propagated observation used by fusion on
page 5. After confirmation, a gap,
rejected timing or context reset, a new baseline is required. Intervals below 20 ms
or above the existing max-target-age window cannot produce a velocity observation.
For time-aligned log comparison, this average belongs approximately to the midpoint
of the two exposures, not to the arrival instant. Age on page 4 describes the newer
exposure. Capture-aligned attitude and camera-to-body lever-arm compensation are
producer responsibilities; camera motion during yaw must not masquerade as body
translation. Remaining pose noise, attitude latency and final link delay still
require validation; a valid timing flag alone does not prove measurement accuracy.

All N/E pairs use signed, saturated `int16`: North in the low word, East in the
high word. Zero values do not imply a valid stationary measurement; check the
status and sample ages. GPS values are last reported values and may be stale
without a valid GPS fix. Raw `surfaceRaw`, GPS fix/satellites and standard INS
fields should also be recorded. Page 3 reports:

- Bits 0..7: reason: 0 flow selected, 1 PL inactive, 2 flow/range support not compiled,
  3 flow invalid/stale, 4 range invalid/stale/unreliable/outside height limits,
  5 excessive tilt, 6 invalid GPS XY, heading or INS XY/Z, 7 invalid sample interval,
  8 non-finite/excessive flow innovation, 9 flow gain disabled.
- Bits 8..15: effective flow quality (MSP wire quality 0..255 is scaled to 0..100);
  bits 16..23: range reliability in percent. Flow quality is forced to zero on
  sensor timeout, so zero alone does not prove poor optical tracking.
- Bit 24: at least one flow correction applied since the previous page-3 report.
- Bit 25: raw adjacent-frame marker velocity currently valid (not the fusion validity flag).
- Bit 26: GPS XY currently valid; otherwise the displayed GPS velocity may be stale.
- Bit 27: flow driver healthy (receiving samples, independent of optical quality).
- Bit 28: flow quality accepted by the sensor layer's hysteresis gate.
- Bit 29: windowed marker velocity qualified for fusion.
- Bit 30: marker velocity selected instead of flow/GPS velocity.
- Bit 31: at least one marker velocity correction since the previous page-3 report.

Flow age uses the last successful **sensor update**, not the estimator topic's
scheduler timestamp. A fresh low-quality sample has a small age and bit 27 set,
but bit 28 cleared. No samples for more than 200 ms makes the flow driver unhealthy;
age keeps increasing while bits 27/28 clear. These flags are snapshots updated by
the flow task, not a UART error counter. On MSP, quality at or below 10 rejects
tracking; reacquisition requires at least 35. These are quality scores, not
probabilities. Older firmware logged estimator-topic age instead and cannot
reliably distinguish transport timeout from low optical quality using that field.

Reasons describe the first failed gate; even outside active PL, this mode evaluates
flow for diagnostics only. A valid flow observation then reports reason 1 without
changing navigation. Multiplexing is for comparing trends, not a replacement for
full-rate raw flow logging when investigating individual sensor spikes.

`debug[1]` flags:

| Bit | Meaning |
|---|---|
| 0..5 | enabled, armed, MC profile, target valid, target fresh, target acquired in current context |
| 6..9 | PL mode, containment mode, POSHOLD context, LAND context |
| 10..15 | axis-specific manual takeover (roll/pitch XY, yaw heading, or altitude Z), failsafe, calibration, landing detected, XY correction applied, heading applied |
| 16..22 | velocity trusted, retry speed acceptable, retry attitude acceptable, settle timer active, settle ready, state deadline reached, low-altitude retry suppressed |
| 23..25 | temporary lost-target XY hold active, retry-start altitude usable, low-altitude XY lock configured |
| 26..29 | horizontal position trusted, altitude usable, INAV AGL usable, marker XY target currently owns the position controller |
| 30..31 | marker heading latched, current marker packet rejected for heading after manual yaw until a newer packet arrives |

`debug[2]` runtime reason values:

| Value | Meaning |
|---|---|
| 0 | active/no blocking reason |
| 1..5 | disabled, invalid target, stale target, excessive offset, disarmed |
| 6..11 | failsafe, wrong profile, no supported NAV context, calibration, landing already detected, manual takeover |
| 12..17 | low altitude, lost-hold timer, untrusted velocity, excessive horizontal speed, excessive attitude, settle confirmation time |
| 18..24 | retry climb active, normal LAND fallback active, waiting for VTOL MC capture to finish, paused for VTOL attitude recovery, local XY estimate unavailable, waiting for a new marker packet, waiting for target confirmation |

The standard Blackbox attitude, velocity, desired position and navigation state fields should be logged with this mode. They provide the actual values behind the compact retry-condition flags.

## NAV RTH - return to home mode

Home for RTH is the position where vehicle was first armed. This position may be offset by the CLI settings `nav_rth_home_offset_distance` and `nav_rth_home_offset_direction`. This position may also be overridden with Safehomes. RTH requires accelerometer, compass and GPS sensors.

RTH requires barometer for multirotor.

RTH will maintain altitude during the return. When home is reached, a copter will attempt automated landing. An airplane will either loiter around the home position, or attempt an automated landing, depending on your settings.
When deciding what altitude to maintain, RTH has 6 different modes of operation (controlled by *nav_rth_alt_mode* and *nav_rth_altitude* cli variables):
* 0 (NAV_RTH_NO_ALT) - keep current altitude during whole RTH sequence (*nav_rth_altitude* is ignored)
* 1 (NAV_RTH_EXTRA_ALT) - climb to current altitude plus extra margin prior to heading home (*nav_rth_altitude* defines the extra altitude (cm))
* 2 (NAV_RTH_CONST_ALT) - climb/descend to predefined altitude before heading home (*nav_rth_altitude* defined altitude above launch point (cm))
* 3 (NAV_RTH_MAX_ALT) - track maximum altitude of the whole flight, climb to that altitude prior to the return (*nav_rth_altitude* is ignored)
* 4 (NAV_RTH_AT_LEAST_ALT) - same as 2 (NAV_RTH_CONST_ALT), but only climb, do not descend
* 5 (NAV_RTH_AT_LEAST_ALT_LINEAR_DESCENT) - Same as 4 (NAV_RTH_AT_LEAST_ALT). But, if above the RTH Altitude, the aircraft will gradually descend to the RTH Altitude. The target is to reach the RTH Altitude as it arrives at the home point. This is to save energy during the RTH.

## NAV WP - Waypoint mode

NAV WP allows the craft to autonomously navigate a set route defined by waypoints that are loaded into the FC as a predefined mission.

## CLI command `wp` to manage waypoints

`wp` - List all waypoints.

`wp load` - Load list of waypoints from EEPROM to FC.

`wp <n> <action> <lat> <lon> <alt> <p1> <p2> <p3> <flag>` - Set parameters of waypoint with index `<n>`. Note that prior to INAV 2.5, the `p2` and `p3` parameters were not required. From 2.5, INAV will accept either version but always saves and lists the later full version.

Parameters:

  * `<action>` - The action to be taken at the WP. The following are enumerations are available in INAV 2.6 and later:
      *  0 - Unused / Unassigned
      *  1 - WAYPOINT
      *  3 - POSHOLD_TIME
      *  4 - RTH
	  *  5 - SET_POI
      *  6 - JUMP
      *  7 - SET_HEAD
      *  8 - LAND

  * `<lat>` - Latitude (WGS84), in degrees * 1E7 (for example 123456789 means 12.3456789).

  * `<lon>` - Longitude.

  * `<alt>` - Altitude in cm. See `p3` bit 0 for datum definition.

  * `<p1>` - For a RTH waypoint, p1 > 0 enables landing. For a normal waypoint it is the speed to this waypoint (cm/s). For multicopters it works for speeds > 0.5 m/s and < nav_auto_speed. The speed setting also applies for fixed wing from V10.0, where a non-zero value requests fixed-wing Auto Speed for that waypoint. Auto Speed remains disabled while the VTOL transition controller owns a transition, including the short completion phase after the mixer profile changes. For POSHOLD TIME waypoint it is time to loiter in seconds. For JUMP it is the target WP **index** (not number). For SET_HEAD, it is the desired heading (0-359) or -1 to cancel a previous SET_HEAD or SET_POI.

  * `<p2>` - For a POSHOLD TIME it is the speed to this waypoint (cm/s). For multicopters it works for speeds > 0.5 m/s and < nav_auto_speed. For fixed wing from V10.0, a non-zero value requests fixed-wing Auto Speed for that hold waypoint, with the same VTOL transition exclusion described for `p1`. For JUMP it is the number of iterations of the JUMP.

  * `<p3>` - A  bitfield with four bits reserved for user specified actions. It is anticipated that these actions will be exposed through the logic conditions.
      * Bit 0 - Altitude (`alt`) : Relative (to home altitude) (0) or Absolute (AMSL) (1).
	  * Bit 1 - WP Action 1
	  * Bit 2 - WP Action 2
      * Bit 3 - WP Action 3
      * Bit 4 - WP Action 4
	  * Bits 5 - 15 : undefined / reserved.

      Note:

	  * If `p2` is specified, then `p3` is also required.
	  * `p3` is only defined for navigable WP types (WAYPOINT, POSHOLD_TIME, LAND). The affect of specifying a non-zero `p3` for other WP types is undefined.

  * `<flag>` - Last waypoint must have `flag` set to 165 (0xA5).

### Mission VTOL transition using existing User Actions

Mission VTOL transition can be requested.
This is available only on targets with more than 512 KB flash, compiled with `USE_AUTO_TRANSITION`.
Targets with 512 KB flash do not include these mission VTOL transition settings.

Configuration:

- `nav_vtol_mission_transition_user_action` selects which waypoint User Action (`USER1..USER4`) is used as the mission VTOL target selector.
- `nav_vtol_mission_transition_min_altitude_cm` optionally enforces a minimum altitude before transition start (`0` disables check).
- During MC->FW mission transition, INAV uses a built-in straight run-up target to help the model build speed before switching to fixed-wing.
- VTOL transition completion logic is shared with manual MIXER TRANSITION and uses mixer transition settings:
  - preferred MC->FW threshold: `vtol_transition_to_fw_min_airspeed_cm_s`
  - FW->MC threshold: `vtol_transition_to_mc_max_airspeed_cm_s`

Behavior on each navigable mission waypoint (`WAYPOINT`, `POSHOLD_TIME`, `LAND`):

- The configured USER bit is an **absolute target selector**:
  - `0`: transition to MC / MULTIROTOR profile
  - `1`: transition to FW / AIRPLANE profile
- When `nav_vtol_mission_transition_user_action != OFF`, each navigable waypoint always encodes target state via that selected USER bit.
- This means every navigable waypoint implicitly declares desired VTOL platform state when this feature is enabled; users must intentionally set/clear that bit on each waypoint.
- This command is **not** a toggle.
- The command is idempotent: if already in the requested target profile type, the mission continues immediately.
- If a transition is needed, mission progression pauses while automated transition runs, then resumes only after completion.

Transition behavior in this MVP:

- MC -> FW: straight-line acceleration segment (no loiter), heading from the next waypoint bearing when available, otherwise current heading.
- MC -> FW and FW -> MC completion uses pitot airspeed thresholds when healthy/available (`vtol_transition_to_fw_min_airspeed_cm_s`, `vtol_transition_to_mc_max_airspeed_cm_s`).
- If pitot is unavailable/unhealthy (or threshold is `0`), timer fallback (`mixer_switch_trans_timer`) is used.
- Ground speed is not used for transition progress/completion.
- FW -> MC: mission pauses during automated transition, then resumes after switching back to MC profile.
- Strict altitude hold is not enforced during MC -> FW transition; natural climb is allowed.
- If an airspeed-controlled MC -> FW transition times out, `nav_vtol_transition_retry_on_airspeed_timeout` can run one heading scan/retry before the configured fail action is used.

Safety and scope:

- This path uses authorized automated transition state handling; it does not permit manual mixer profile switching during normal waypoint navigation.
- It still depends on valid mixer profile switching infrastructure (two configured mixer profiles and a valid `MIXER PROFILE 2` mode activation condition).

RTH and failsafe VTOL transitions:

- RTH may request MC -> FW before flying home if the aircraft is in MC and far enough from home.
- RTH landing may request FW -> MC before using the MC landing controller.
- Failsafe RTH/LAND is allowed to continue those navigation-owned `RTH` and `LAND` transition requests.
- `vtol_fw_to_mc_auto_switch_airspeed_cm_s` can also request a navigation-owned FW -> MC safety transition during mission, RTH, or failsafe RTH when trusted pitot airspeed falls too low.
- This low-speed safety transition requires `mixer_automated_switch = ON` and a valid MC target profile.
- After the low-speed safety transition switches to MC, INAV keeps the current navigation task in MC and blocks automatic MC -> FW RTH or mission re-entry for that navigation session.
- Manual and mission transition requests are not allowed to continue just because failsafe became active; they are aborted unless the target profile has already been selected and INAV is only finishing the remaining safe output movement.
- `vtol_transition_to_mc_max_airspeed_cm_s` controls when an already-requested FW -> MC transition is considered safe to complete.

### VTOL MC navigation protection and landing detection

Targets with more than 512 KB flash can enable extra protection for VTOL aircraft flying in MC mode:

- `vtol_mc_protection_mode = OFF`: NAV capture, throttle reserve, landing settle, bailout, and command shaping are disabled. The independent VTOL MC touchdown confirmation described below remains active.
- `vtol_mc_protection_mode = NAV`: protects VTOL MC navigation and altitude-control behavior.
- `vtol_mc_protection_mode = NAV_AND_STABILIZED`: also shapes ANGLE/HORIZON roll, pitch, and yaw commands at higher horizontal speed.

The protection only activates when the current mixer profile is multicopter-like and another configured mixer profile is fixed-wing. Normal multirotors and fixed-wing mode are not changed.

In NAV modes, VTOL MC protection adds:

- throttle reserve before altitude PID anti-windup, controlled by `vtol_mc_thr_reserve_percent`,
- capture/settle when entering position-holding navigation with horizontal speed,
- soft altitude capture while horizontal speed is being bled off,
- a stricter RTH/WP landing settle gate before descent starts,
- a conservative bailout path if attitude becomes excessive while automatic throttle is active.

The landing settle gate uses `min(nav_wp_radius, 100 cm)` as the capture radius for the landing point. It also requires low horizontal speed, low vertical speed, and safe attitude to be held for the internal settle time. This prevents a large `nav_wp_radius` from starting landing descent after only briefly touching the waypoint radius while still moving.

ANGLE/HORIZON shaping in `NAV_AND_STABILIZED` only runs when armed, VTOL MC mode is detected, velocity estimate is trusted, and horizontal speed is above the shaping threshold. It continuously scales roll, pitch, and yaw commands as speed increases, preserving command sign and small deadband behavior.

#### Landing detector sensitivity

`nav_land_detect_sensitivity` scales the generic landing detector velocity and gyro thresholds. The default `5` is nominal sensitivity. For multirotors, this corresponds to about:

- `100 cm/s` horizontal speed,
- `100 cm/s` vertical speed,
- `4 deg/s` average pitch/roll gyro rate.

Higher values relax these thresholds and can make landing detection faster, but also increase false-detect risk. VTOL MC landing detection adds additional safety gates that `nav_land_detect_sensitivity` does not bypass:

- vertical speed must be near zero when altitude/vertical-speed estimate is available,
- NAV landing must be in the final slow-descent context,
- trusted surface/AGL data, if available, must show near-ground,
- all VTOL MC landing candidates must pass touchdown confirmation before `LANDING_DETECTED`.

When automatic throttle control is active, the VTOL MC throttle probe gently reduces lift throttle for a short confirmation window. If the aircraft starts descending, shows unloading acceleration, or trusted AGL drops, the candidate is rejected and the detector waits again. In a manual-throttle mode INAV does not alter pilot throttle for this test, so touchdown cannot be confirmed from a passive timeout unless trusted AGL also shows near-ground. This avoids false disarm while still airborne without adding an unexpected motor command to ANGLE, HORIZON, or manual flight.

`nav_landing_bump_detection = ON` allows G-bump touchdown detection to create a landing candidate. For VTOL MC it is not an immediate disarm shortcut: trusted high AGL blocks it, and accepted candidates still go through touchdown confirmation. For non-VTOL multirotors it keeps the existing landing detector behavior.

Automatic disarm still requires `nav_disarm_on_landing = ON`. `nav_auto_disarm_delay` is applied after a landing candidate is detected; in VTOL MC mode the additional touchdown confirmation must also pass before the global `LANDING_DETECTED` state is set.

Debugging:

- `debug_mode = VTOL_MC_PROTECT` shows protection flags, safe throttle range, protected throttle, speed, attitude, and settle/command-scale progress.
- `debug_mode = LANDING` shows normal landing detector status and candidate state.

`wp save` - Checks list of waypoints and save from FC to EEPROM (warning: it also saves all unsaved CLI settings like normal `save`).

`wp reset` - Resets the list, sets the number of waypoints to 0 and marks the list as invalid (but doesn't delete the waypoint definitions).

### `wp` example

```
# wp load

# wp
# wp 11 valid
wp 0 1 543533193 -45179273 3500 0 0 0 0
wp 1 1 543535723 -45193913 3500 0 0 0 0
wp 2 1 543544541 -45196617 5000 0 0 0 0
wp 3 1 543546578 -45186895 5000 0 0 0 0
wp 4 6 0 0 0 1 2 0 0
wp 5 1 543546688 -45176009 3500 0 0 0 0
wp 6 1 543541225 -45172673 3500 0 0 0 0
wp 7 6 0 0 0 0 1 0 0
wp 8 3 543531383 -45190405 3500 45 0 0 0
wp 9 1 543548470 -45182104 3500 0 0 0 0
wp 10 8 543540521 -45178091 6000 0 0 0 165
wp 11 0 0 0 0 0 0 0 0
...
wp 59 0 0 0 0 0 0 0 0
```

Note that the `wp` CLI command shows waypoint list indices, while the MW-XML definition used by mwp, ezgui and the configurator use WP numbers.

## Multi-missions

Multi-missions allows up to 9 missions to be stored in the FC at the same time. It is possible to load them into the FC using the CLI. This is acheived by entering single missions into the CLI followed by `wp save` **after** the final mission has been entered (the single missions can be entered one after the other or as a single block entry, it doesn't matter). All missions will then be saved as a Multi Mission in the FC. Saved multi missions display consecutive WP indices from 0 to the last WP in the last mission when displayed using the `wp` command.

E.g. to enter 3 missions in the CLI enter each mission as a single mission (start WP index for each mission must be 0).
```
wp 0 1 545722109 -32869291 5000 0 0 0 0
wp 1 1 545708178 -32642698 5000 0 0 0 0
wp 2 1 545698227 -32385206 5000 0 0 0 165
...
wp 0 1 545599696 -32958555 5000 0 0 0 0
wp 1 1 545537978 -32958555 5000 0 0 0 0
wp 2 1 545547933 -32864141 5000 0 0 0 0
wp 3 1 545597705 -32695913 5000 0 0 0 0
wp 4 1 545552910 -32598066 5000 0 0 0 0
wp 5 6 0 0 0 0 0 0 165
...
wp 0 1 545714148 -32501936 5000 0 0 0 165

# wp save
```

Multi Mission after saving:
```
# wp
# wp 10 valid
wp 0 1 545722109 -32869291 5000 0 0 0 0
wp 1 1 545708178 -32642698 5000 0 0 0 0
wp 2 1 545698227 -32385206 5000 0 0 0 165
wp 3 1 545599696 -32958555 5000 0 0 0 0
wp 4 1 545537978 -32958555 5000 0 0 0 0
wp 5 1 545547933 -32864141 5000 0 0 0 0
wp 6 1 545597705 -32695913 5000 0 0 0 0
wp 7 1 545552910 -32598066 5000 0 0 0 0
wp 8 6 0 0 0 0 0 0 165
wp 9 1 545714148 -32501936 5000 0 0 0 165
wp 10 0 0 0 0 0 0 0 0
wp 11 0 0 0 0 0 0 0 0
wp 12 0 0 0 0 0 0 0 0
...
wp 59 0 0 0 0 0 0 0 0
```
### Changing Mission-Index in flight
The MISSION CHANGE mode allows to switch between multiple stored missions in flight. With mode active the required mission index can be selected by cycling through missions using the WP mode switch. Selected mission is loaded when mission change mode is switched off. Mission index can also be changed through addition of a new Mission Index adjustment function which should be useful for DJI users unable to use the normal OSD mission related fields.
