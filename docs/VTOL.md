# Welcome to INAV VTOL

Thank you for trying the INAV VTOL. Read every line in this tutorial. Your patience can save both time and potential repair costs for the model.

## Who Should Use This Tutorial?

This tutorial is designed for individuals who 
- have prior experience with **both INAV multi-rotor and INAV fixed-wing configurations/operations.** 
- know how to create a custom mixer for their model. 
- know basic physics of vtol operation

## Firmware Status

The firmware is in a flyable state, but it hasn't undergone extensive testing yet. This means there may be potential issues that have not yet been discovered.

## Future Changes

Please be aware that both the setup procedure and firmware may change in response to user feedback and testing results. 
## Your Feedback Matters

We highly value your feedback as it plays a crucial role in the development and refinement of INAV VTOL capabilities. Please share your experiences, suggestions, and any issues you encounter during testing. Your insights are invaluable in making INAV VTOL better for everyone.

# VTOL Configuration Steps

### The VTOL functionality is achieved by switching/transitioning between two configurations stored in the FC. VTOL specific configurations are Mixer Profiles with associated control profiles. One profile set is for fixed-wing(FW) mode, One is for multi-copter(MC) mode. Configuration/Settings other than Mixer/control profiles are shared among two modes

This guide uses the long-standing VTOL setup order:
- Profile 1 = fixed-wing (FW)
- Profile 2 = multicopter (MC)

The firmware can work with the profiles swapped, but keeping one order in the guide makes the setup steps easier to follow.
![Alt text](Screenshots/mixerprofile_flow.png)

0. **Find a DIFF ALL file for your model and start from there if possible**
   - Be aware that `MIXER PROFILE 2` RC mode setting introduced by diff file can get your stuck in a mixer_profile. remove or change channel to proceed
1. **Setup Profile 1:**
   - Configure it as your normal fixed-wing setup.

2. **Setup Profile 2:**
   - Configure it as your normal multicopter setup.

3. **Mode Tab Settings:**
   - Set up switching in the mode tab.

4. *(Recommended)* **Transition Mixing (Multi-Rotor Profile):**
   - Configure transition mixing to gain airspeed in the multi-rotor profile.

5. *(Optional)* **Automated Switching (RTH):**
   - Optionally, set up automated switching in case of failsafe.

# STEP 0: Load parameter preset/templates
Find a working diff file if you can and start from there. If not, select keep current settings and apply following parameter in cli but read description about which one to apply.

```
set small_angle = 180
set gyro_main_lpf_hz = 80
set dynamic_gyro_notch_min_hz = 50
set dynamic_gyro_notch_mode = 3D
set motor_pwm_protocol = DSHOT300 #Try dshot first and see if it works
set airmode_type = STICK_CENTER_ONCE


set nav_disarm_on_landing = OFF  #Recommended for first VTOL tests; enable only after validating landing detection on your airframe
set nav_rth_allow_landing = FS_ONLY
set nav_wp_max_safe_distance = 500
set nav_fw_control_smoothness = 2
set nav_fw_launch_max_altitude = 5000

set servo_pwm_rate = 160 #If model using servo for stabilization in MC mode and servo can tolerate it 
set servo_lpf_hz = 30 #If model using servo for stabilization in MC mode


## profile 1 as airplane and profile 2 as multi rotor
mixer_profile 1

set platform_type = AIRPLANE
set model_preview_type = 26
set motorstop_on_low = ON
set mixer_pid_profile_linking = ON

mixer_profile 2

set platform_type = TRICOPTER
set model_preview_type = 1
set mixer_pid_profile_linking = ON

profile 1 #control profile
set dterm_lpf_hz = 10
set d_boost_min =  1.000
set d_boost_max =  1.000
set fw_level_pitch_trim =  5.000
set roll_rate = 18
set pitch_rate = 9
set yaw_rate = 3
set fw_turn_assist_pitch_gain = 0.4
set max_angle_inclination_rll = 450
set fw_ff_pitch = 80
set fw_ff_roll = 50
set fw_p_pitch = 15
set fw_p_roll = 15

profile 2
set dterm_lpf_hz = 60
set dterm_lpf_type = PT3
set d_boost_min =  0.800
set d_boost_max =  1.200
set d_boost_gyro_delta_lpf_hz = 60
set antigravity_gain =  2.000
set antigravity_accelerator =  5.000
set smith_predictor_delay =  1.500
set tpa_rate = 20
set tpa_breakpoint = 1200
set tpa_on_yaw = ON #If model using control surface/tilt mechanism for stabilization in MC mode
set roll_rate = 18
set pitch_rate = 18
set yaw_rate = 9
set mc_iterm_relax = RPY

save
```

# STEP 1: Configuring as a normal fixed-wing in Profile 1

1. **Select the first Mixer Profile and Control Profile:**
   - In the CLI, switch to the mixer_profile and control_profile you wish to set first. You can also switch
     mixer_profile/control_profile through gui with aforementioned presets loaded.
     ```
     mixer_profile 1 #in this example, we set profile 1 first
     set mixer_pid_profile_linking = ON  # Let the mixer_profile handle the control profile (formerly pid_profile) switch on this mixer_profile
     set platform_type = AIRPLANE
     save
     ```

2. **Configure the fixed-wing:**
   - Configure your fixed-wing as you normally would, or you can copy and paste default settings to speed things up.
   - Dshot esc protocol availability might be limited depends on outputs and fc board you are using. change the motor wiring or use oneshot/multishot esc protocol and calibrate throttle range.
   - You can use throttle = -1 as a placeholder for the motor you wish to stop if the motor isn't the last motor
   - Consider conducting a test flight to ensure that everything operates as expected. And tune the settings, trim the servos.

![Alt text](Screenshots/mixerprofile_fw_mixer.png)

You must also assign the tilting servos values using the Fixed Value values (formerly called "MAX").  If you don't do this the motors will point in the direction assigned by the transition mode.

# STEP 2: Configuring as a Multi-Copter in Profile 2

1. **Switch to Another Mixer Profile with Control Profile:**
   - In the CLI, switch to another mixer_profile along with the appropriate control profile. You can also switch
     mixer_profile/control_profile through gui with aforementioned presets loaded.
     ```
     mixer_profile 2
     set mixer_pid_profile_linking = ON
     set platform_type = MULTIROTOR/TRICOPTER
     save
     ```

2. **Configure the multicopter/tricopter:**
   - Set up your multicopter/tricopter as usual, this time for mixer_profile 2 and control_profile 2.
   - Utilize the Fixed Value input (formerly called "MAX") in the servo mixer to tilt the motors without altering the servo midpoint.
   - At this stage, focus on configuring profile-specific settings. You can streamline this process by copying and pasting the default PID settings.
   - you can set -1 in motor mixer throttle as a place holder: this will disable that motor but will load following the motor rules
   - compass is required to enable navigation modes for multi-rotor profile.
   - Consider conducting a test flight to ensure that everything operates as expected. And tune the settings.
   - It is advisable to have a certain degree of control surface (elevon / elevator) mapping for stabilization even in multi-copter mode. This helps improve control authority when airspeed is high. It might be unable to recover from a dive without them.

![Alt text](Screenshots/mixerprofile_mc_mixer.png)

5. **Tailsitters**
   - Configure the fixed-wing mode/profile sets normally. Use MultiCopter platform type for tail_sitting flying mode/profile sets. 
   - The baseline board aliment is FW mode (ROLL axis is the thrust axis). Set `tailsitter_orientation_offset = ON ` in the tail_sitting MC mode.
   - Configure mixer ROLL/YAW mixing according to tail_sitting orientation in the tail_sitting MC mode. YAW axis is the thrust axis.
   - Conduct a bench test and see the orientation of the model changes in inav-configurator setup tab

### Experimental manual tailsitter auto-transition

> **Tailsitter warning:** The auto-transition functionality is not yet fully adapted for tailsitters and has not been validated on a physical tailsitter in bench or flight testing. The limited implementation below is experimental and must not be treated as equivalent to the tested tilt-motor and pusher paths.

The first auto-transition implementation for a tailsitter is deliberately limited to manual switch requests. It is intended for supervised bench and initial flight testing only. It does not change the tilt-motor or pusher transition paths.

Use the normal two-profile arrangement:

- **FW profile:** `platform_type = AIRPLANE`, with `tailsitter_orientation_offset = OFF`.
- **MC profile:** a multirotor platform type, with `tailsitter_orientation_offset = ON`.
- Enable `mixer_vtol_manualswitch_autotransition_controller = ON` in both profiles.
- Leave `mixer_vtol_transition_dynamic_mixer = OFF` in both profiles for the original manual tailsitter behavior. The optional authority-only path described below is experimental; it does not enable quadplane propulsion blending.

Tailsitters use the same airspeed/timer selection as tilt-motor and pusher configurations in **both directions**:

- **MC -> FW:** `vtol_transition_to_fw_min_airspeed_cm_s = 0` explicitly selects timer-based profile switching. The timer comes from `mixer_switch_trans_timer` in the **MC/source profile**.
- **FW -> MC:** `vtol_transition_to_mc_max_airspeed_cm_s = 0` explicitly selects timer-based profile switching. The timer comes from `mixer_switch_trans_timer` in the **FW/source profile**.
- With a non-zero threshold and a usable real or virtual pitot, the configured airspeed condition controls switching instead. A virtual pitot without a valid estimate, including before its first valid wind estimate, is treated as unavailable and does not block timer fallback. Firmware validity does not guarantee that a pitot reading is physically accurate while the airframe rotates relative to the airflow.
- Virtual airspeed uses the wind-corrected velocity component along the physical airframe nose axis in both profiles. In the rotated tailsitter MC frame this is the Z axis, not the MC forward X axis. Changing profiles therefore does not change the physical axis used for the estimate. This remains a longitudinal estimate, not total 3D speed: lateral motion does not satisfy the forward-speed threshold. GPS/wind validity checks, speed confirmation, timer fallback and real-pitot measurements are unchanged.
- If no usable airspeed is available, the source profile's timer is used. A brief airspeed dropout is held for the existing 300 ms confirmation window; a persistent loss allows timer fallback. The timer is measured from the start of the transition, not restarted when airspeed is lost, so it may already have elapsed. Set the threshold for that direction to `0` if you want timer-only behavior even when airspeed is available or later becomes valid.
- `mixer_vtol_transition_airspeed_timeout_ms` only aborts an airspeed-controlled attempt that has not reached its speed condition; it does not abort a timer-only attempt. A manual airspeed timeout does not execute the navigation `FORCE_SWITCH` fail action.

For a propeller-free bench check, the following example selects timer-only switching in both directions. It assumes profile 1 is MC and profile 2 is FW; reverse the profile numbers if your setup is different. The five-second values are for observing bench behavior, **not recommended flight timings**:

```text
set vtol_transition_to_fw_min_airspeed_cm_s = 0
set vtol_transition_to_mc_max_airspeed_cm_s = 0
mixer_profile 1
set mixer_switch_trans_timer = 50
mixer_profile 2
set mixer_switch_trans_timer = 50
save
```

`mixer_switch_trans_timer` uses deciseconds: `50` means 5 seconds; `0` allows an immediate profile switch when using the timer path. This timer decides when to change the mixer profile, not whether the physical rotation has completed.

After the FW -> MC speed or timer condition is met, INAV switches to the MC profile and keeps the existing 45 degree tailsitter transition pitch target. OSD shows `VTOL TAILSITTER CAPTURE` until the MC-orientation pitch estimate stays within 35 to 55 degrees for 300 ms. It then clears the transition and reports completion. Capture has no automatic timeout: while the angle is not confirmed, the transition pitch offset remains active. If the pilot moves the switch back to the FW endpoint during this capture phase, INAV starts the ordinary MC-to-FW transition instead of direct-switching the profile. During the bench check, verify the profile switches after its timer and that moving the airframe through the expected capture attitude releases this phase; do not interpret a timer expiry alone as a successful physical transition.

#### Optional tailsitter authority scaling

No additional CLI settings are needed. For transitions starting from a profile with `mixer_vtol_transition_dynamic_mixer = ON`, the canonical tailsitter pair uses an **authority-only** path:

- **MC -> FW:** the active MC roll/pitch/yaw corrections decrease from full authority toward `vtol_transition_mc_authority_min_percent`, following the same confirmed airspeed/timer progress as the transition controller.
- **FW -> MC:** the active FW controller is not attenuated by this option before the profile switch. After the switch, MC corrections start at the configured minimum and recover to full authority over `mixer_vtol_transition_scale_ramp_time_ms` captured from the **FW/source profile**. Attitude capture and authority recovery finish independently: the attitude confirmation above releases the transition pitch offset, even if authority is still recovering. The remaining authority ramp continues from the original hot-switch time, without restarting its duration or jumping to full authority. Conversely, reaching full authority does not bypass attitude capture. A zero ramp time gives full MC authority immediately, but still requires attitude capture.
- The common scale affects MC motor PID corrections and stabilized roll/pitch/yaw servo inputs, including their positive/negative variants. It does **not** scale collective throttle, servo centers, `INPUT_MAX`, RC passthrough inputs, or the 45 degree transition attitude target. Existing servo limits and rule speeds still apply.
- `transition_pid_mmix_multiplier_roll/pitch/yaw` remain separate, signed, **motor-only** factors applied once. They do not change servo authority. Existing PID integration and anti-windup remain in place; the new scale attenuates the combined PID correction, including I, without resetting it. This is not an aerodynamic guarantee against saturation.
- `vtol_transition_mc_authority_min_percent = 100` keeps full authority. With either profile's dynamic mixer enabled, a zero minimum is rejected for tailsitter auto-transition requests: it would disable the only active MC controller. Start bench testing at `100`; any reduction requires airframe-specific validation.
- No target-profile PID preview, quadplane lift/pusher scaling, or cross-profile servo handoff is applied during a tailsitter auto-transition. The reference-frame change remains a real profile switch, not a blend of MC and FW PID outputs. `vtol_transition_lift_min_percent` and `vtol_transition_fw_authority_min_percent` do not control this tailsitter path.
- Reversing during capture starts MC -> FW from the current authority, rather than jumping to full authority first. Once capture completes, authority recovery does not block a new transition or an authorized direct switch: the normal switch policy applies (`vtol_autotransition_always` still selects a transition instead of a direct switch). A new MC -> FW transition starts from the current authority. Aborting back into the active MC profile restores reduced authority over the captured ramp time; repeated abort requests during recovery do not restart that timer. Disarming clears recovery. An authorized direct profile switch clears it immediately. Existing signed motor transition multipliers still end with transition mixing, as before.

For example, with a 20% minimum and a 2000 ms ramp, attitude confirmation at 400 ms after the MC hot-switch ends capture at 36% authority. Authority still reaches 100% at 2000 ms after that same hot-switch. `VTOL_TRANSITION` debug reports an idle transition phase with flag bit 31 set while this independent recovery remains active; `debug[6]` continues to report authority. This remains a time-based ramp, not an adaptive airspeed, vertical-speed or throttle-based gain schedule. Releasing the existing pitch offset is not additionally slewed by this change; bench validation and a controlled flight test remain necessary.

Enable the dynamic option in both source profiles to use this behavior in both directions. This does not provide low-throttle recovery, an automatic throttle boost, or an emergency forced FW switch. Those would require a separate, explicitly enabled and validated policy.

This first version intentionally does not support tailsitter auto-transition from missions, RTH, landing, failsafe, low-FW-airspeed protection, or VTOL MC protection. Those paths are rejected for the canonical tailsitter profile pair rather than running the unvalidated generic auto-transition sequence. Test without propellers first, verify the orientation change in the Configurator, and inspect a `DEBUG_VTOL_TRANSITION` log before attempting a flight.


# STEP 3: Mode Tab Settings:
### We recommend using an 3-pos switch on you radio to activate these modes, So the pilot can jump in or bail out at any moment.

### Here is a example, in the bottom of inav-configurator Modes tab:
![Alt text](Screenshots/mixer_profile.png)
|  1000~1300 |  1300~1700  | 1700~2000 |
| :-- | :-- | :-- |
| Profile1(FW) with transition off |  Profile2(MC) with transition on  | Profile2(MC) with transition off |

- This is one supported mapping, where one switch position turns ON both `MIXER PROFILE 2` and `MIXER TRANSITION`.
- With `mixer_vtol_manualswitch_autotransition_controller = OFF`, `MIXER TRANSITION` is used as a live transition input.
- With `mixer_vtol_manualswitch_autotransition_controller = ON`, that same overlap position is used as a controller-owned transition position.
- While both are ON, the smooth transition controller runs and direct `MIXER PROFILE 2` switching is deferred.
- When `MIXER TRANSITION` turns OFF again, `MIXER PROFILE 2` once more decides which stable mixer profile should be active.

- Profile file switching becomes available after completing the runtime sensor calibration (15-30s after booting). And It is **not available** when a navigation mode or position hold is active.

- By default, `mixer_profile 1` is used. `mixer_profile 2` is used when the `MIXER PROFILE 2` mode is activate. Once configured successfully, you will notice that the profiles and model preview changes accordingly when you refresh the relevant INAV Configurator tabs. 

- Use the `MIXER TRANSITION` mode to gain airspeed in MC profile, set `MIXER TRANSITION` accordingly.

Conduct a bench test on the model (without props attached). The model can now switch between fixed-wing and multi-copter modes while armed. Furthermore, it is capable of mid-air switching, resulting in an immediate stall upon entering fixed-wing profile


# STEP 4: Tilting Servo Setup (Recommended)
### Setting up the tilting servos to operate correctly is crucial for correct yaw control of the craft. Using the default setup works, but will most likely result in your craft crawling forward with evey yaw input.
The steps below describe how you can fine-tune the tilting servos to obtian the optimum result.


1. **Set the tilt servos at 45 degrees:**
   - Connect and power the tilting servos with your flight controller.
   - Enter transition mode (your switch should be in the mid-position).
   - Check the Outputs tab and make sure that the tilt servo channels are exactly at 1500μs.
   - In this mode, your tilt servos should be at the 45-degree position and you can now mount the motor and prop to your tilt servo such that the angle of the motor mounting plate is at 45 degrees upwards.
   - NOTE 1: If you have dedicated tilt servos, you may have engraved indices on the servos and tilting motor assembly to help you with this step. If the servos don't end up exactly at 45 degrees due to the teeth on the servo and the control arm/plate, don't worry, this will be automatically adjusted after completing the other steps below.
   - NOTE 2: If you are using control rods to adjust the tilt of the servos, adjust the lenth of your control rod and the position of the control arm to position the control arm as close as possible to the mid position. It will depend on the oriatation of the servo, but generally speaking, the control arm of the servo should be pointed perpendicular to the fuselage when the motor mounts are at the 45 degree setting.

2. **Switch to Multicopter/Tricopter:**
   - Assuming that you have set up your mixer similar to STEP1 and STEP2, you can now switch to the tricopter/multicopter mode and your servos should be tilting the motors upwards. If this is not the case, reverse the servo(s) in the Outputs tab such that the servo(s) is/are pointed upwards.
   - It is OK for the servos not to point exactly 90 degrees upwards, but they should be as close as possible to that position.
   - Also, ensure that your Fixed Value values (formerly called "MAX") values in the Mixer tab are at 100 and -100, so that your servo will move to the maximum position, as shown in the screenshots in STEP1 and STEP2.

3. **Adjust the maximum throws for the Multicopter/Tricopter mode:**
   - While in tricopter mode, navigate to the Outputs tab and adjust the MIN and MAX endpoint values to position the motors slightly backward.
   - Rotate the prop such that it is pointed backwards towards the wing/motor mount and ensure that the gap is the same on both sides by adjusting the MIN and MAX values for the tilt servo channels.
   - NOTE: You can check the distance with calipers or gauge blocks. Alternatively, you can adjust the MIN and MAX for your tilting servos such that the props are just touching the top of the wing or motor mount, and then you can increase/decrease the MIN and MAX values for each channel by the same ammount for both servos. This should ensure that you have the same gap between the tip of the prop and the wing or motor mount for both sides.

4. **Adjust the minimum position for the Fixed-wing mode:**
   - Repeat the same step as point 3 with the model in fixed-wing mode, where the servos are tilted forwards.
   - For this step, you just have to make sure that the motors are pointed exactly forwards.
   - You can do this by adjusting the respective MIN and MAX values in the Output tab for the tilt servo channels while in fixed-wing mode.
   - NOTE: Ensuring that your servos are tilted exactly forward is a crucial step as it can cause the plane to roll slightly if that it is not the case. However, ensuring the exact aligment will depend on your specific setup. If you are using dedicated tilting motor servos rather than standard servos with control arms and pushrods, you can make sure that you are exact by measuring the distance between the front edge of the tilting servo and the of the motor mounting plate. If the disances are the uniform across each mount and same on both motors, your servos are pointed forwads correctly.

5. **Adjsut the vertival position of the tilt servos:**
   - Switch back to multicopter/tricopter mode and open the Mixer tab.
   - Start adjusting the `Fixed Value` mixer lines from STEP2 such that the servos are pointed exactly upwards. In other words, start reducing the values of 100 and -100 to something like 80 and -80 until the motors are are pointed exaxctly upwards.
   - You will have to `Save & reboot` for adjustement for the changes to take effect, so be patient, take your time and don't forget to `Save & reboot`.
   - Move the YAW stick to either extreme position and ensure that the servos are tilting the motors both forwards and backwards.
   - NOTE: When yawing fully left, the left motor should tilt backwards and the right motor should tilt forwards. 
  
6. **Adjsut the throws of the tilt servos:**
   - The final step is to adjust the throws of the servos such that they are the same in both directions.
   - To do this, move back to the Mixer tab while in multicopter/tricopter mode and start adjusting the previously set up 50 and -50 values from the Stabilised Yaw lines.
   - You can try with lower values of about 30 and -30 and then increase the values until you reach the maximum travel point.
   - NOTE: The maximum is reached when both servos are moving the same ammount in oposite directions and one servo does not continue to move after the other has stopped. 

7. **Check correct operation and direction:**
   - Cycle back and forth between the plane, transition and tricopter modes to make sure that your servos are maintaining the same setting.
   - For the fixed wing setting, your tilt servos should point the motors exactly forwards.
   - For the multicoper/tricopter mode, the tilt servos should point the motors exactly upwards and when moving the yaw stick, both servos should tilt the motors the same ammount in opposite directions.

Optional Setup Step for Tilt Servos:

8. **Reversing tilt servos and mixer signs:**
If you have set up the mixer as suggested in STEP1 and STEP2, you may have to deal with negative values for the mixer. You may wish to reverese a servo so that you don't have to deal with the negative signs. In that case, you may have to adjust the MIN and MAX values from point 4 again, so that your tilt servos are operating correctly. Check the operation of the servos once again for the YAW control in multicopter/tricipter mode as well as the horizontal position of the tilt servos in fixed-wing mode.


# STEP 5: Transition Mixing (Multi-Rotor Profile)(Recommended)
### Transition Mixing is typically useful in multi-copter profile to gain airspeed in prior to entering the fixed-wing profile. When the `MIXER TRANSITION` mode is activated, the associated motor or servo will move according to your configured Transition Mixing. 

Please note that manual transition input is disabled when a navigation mode is active. Mission-authorized VTOL transition (via configured waypoint User Action) still works through the automated transition state.
## Servo 'Transition Mixing': Tilting rotor configuration.
Add new servo mixer rules, and select 'Mixer Transition' in input. Set the weight/rate according to your desired angle. This will allow tilting the motor for tilting rotor model.

![Alt text](Screenshots/mixerprofile_servo_transition_mix.png)

## Motor 'Transition Mixing': Dedicated forward motor configuration
In motor mixer set:
- -2.0 <= throttle <= -1.05: The motor will spin regardless of the radio's throttle position at a speed of `abs(throttle) - 1` multiplied by throttle range only when Mixer Transition is activated. Use exactly `-1.000` only as a placeholder, not as a transition helper motor.
- Airmode type should be set to "STICK_CENTER". Airmode type must NOT be set to "THROTTLE_THRESHOLD". If set to throttle threshold the (-) motor will spin until the throttle threshold is passed.
  
![Alt text](Screenshots/mixerprofile_4puls1_mix.png)

## TailSitter 'Transition Mixing': 
No additional settings needed, 45 deg offset will be added to target pitch angle for angle mode in the firmware.

### With aforementioned settings, your model should be able to enter fixed-wing profile without stalling.

# Smooth VTOL Auto-Transition Setup

This section describes the new VTOL auto-transition features as a practical setup path. It is written as a sequence of small steps:

> **Tailsitter warning:** This setup guide describes the tested tilt-motor and pusher workflows. Auto-transition is not yet fully adapted for tailsitters and has not been validated on a physical tailsitter in bench or flight testing. Do not apply the mission, RTH, failsafe, dynamic-scaling, low-speed protection, or VTOL MC protection examples in this section to a tailsitter. See [Experimental manual tailsitter auto-transition](#experimental-manual-tailsitter-auto-transition) for the deliberately limited implementation, starting with propeller-free bench checks.

1. Manual switch auto transition
2. Manual switch auto transition with dynamic scaling
3. Automated mission transition
4. Adding VTOL MC stabilisation protection
5. Landing detection setup

The examples assume:

- mixer profile 1 is the fixed-wing profile (`FW`, usually `platform_type = AIRPLANE`)
- mixer profile 2 is the multicopter profile (`MC`, for example `MULTIROTOR` or `TRICOPTER`)
- `MIXER PROFILE 2` mode selects the MC profile when you fly manually
- the model has been bench-tested without propellers before flight

The smooth auto-transition controller is available only on targets with more than 512 KB flash. Smaller targets keep the older VTOL transition behavior and do not include these new settings.

### Fixed-wing Auto Speed mode is separate from VTOL transition

`AUTO SPEED` is an optional fixed-wing mode. It is not a VTOL transition setting and it never decides when an MC -> FW or FW -> MC transition starts or completes.

When the aircraft is in a normal fixed-wing flight state and `AUTO SPEED` is enabled, INAV uses a separate PID controller to adjust throttle toward the speed requested by `fw_auto_speed_channel`. With a valid pitot source it controls airspeed. Without a valid pitot source it controls ground speed and keeps a conservative minimum throttle that is adjusted for pitch, reducing the chance of a downwind stall.

**INAV intentionally disables Auto Speed for the entire time that the VTOL auto-transition controller owns the transition.** This applies to manual, mission, RTH, failsafe, retry, abort, and post-switch completion phases. The transition's own pusher, lift, motor-authority, and servo logic remains the only logic that can change transition power or control scaling.

After the controller has finished and the aircraft is in its normal FW navigation or flight state, Auto Speed can become active again if its RC mode is enabled and its usual sensor and safety conditions are met. It starts from the throttle command that was actually present at the end of the transition, clears the previous Auto Speed controller state, and waits for a fresh velocity update. This prevents an earlier Auto Speed command from returning immediately after the mixer change. Leave the `AUTO SPEED` mode disabled while validating a new VTOL configuration. Test it separately in stable FW flight before deliberately combining it with an established VTOL mission.

## 1. Manual switch auto transition

Manual switch auto transition means that `MIXER TRANSITION` starts one complete transition. You no longer need to manually time the exact profile switch point. INAV starts the transition, waits for the configured speed or timer condition, then changes to the target mixer profile.

This does not remove the older behavior. If `mixer_vtol_manualswitch_autotransition_controller = OFF`, manual transition stays as close as possible to the older INAV behavior.

### Recommended first setup

Configure both mixer profiles. This makes MC -> FW and FW -> MC behave consistently.

Per-mixer-profile settings:

```
mixer_profile 1
set mixer_vtol_manualswitch_autotransition_controller = ON
set mixer_vtol_transition_dynamic_mixer = OFF
set mixer_switch_trans_timer = 50
set mixer_vtol_transition_airspeed_timeout_ms = 0
set mixer_vtol_transition_scale_ramp_time_ms = 0

mixer_profile 2
set mixer_vtol_manualswitch_autotransition_controller = ON
set mixer_vtol_transition_dynamic_mixer = OFF
set mixer_switch_trans_timer = 50
set mixer_vtol_transition_airspeed_timeout_ms = 0
set mixer_vtol_transition_scale_ramp_time_ms = 0
```

Global settings:

```
set vtol_transition_to_fw_min_airspeed_cm_s = 0
set vtol_transition_to_mc_max_airspeed_cm_s = 0
set nav_vtol_mission_transition_user_action = OFF
save
```

What this setup does:

- `MIXER TRANSITION` starts one transition each time it moves from OFF to ON.
- Leaving `MIXER TRANSITION` ON does not restart the transition repeatedly.
- To request another transition, turn `MIXER TRANSITION` OFF, then ON again.
- If you turn `MIXER TRANSITION` OFF before the profile switch happens, INAV cancels that transition request.
- `mixer_vtol_transition_dynamic_mixer = OFF` keeps transition motor/servo behavior close to the older setup while the new controller only manages the timing of the profile switch.
- `mixer_switch_trans_timer = 50` means `5.0s`, because this setting is in deciseconds.

Value direction notes:

- Lower `mixer_switch_trans_timer`: timer-based transitions complete sooner, but may switch before the aircraft has enough speed.
- Higher `mixer_switch_trans_timer`: gives more time to accelerate or slow down, but keeps the aircraft in transition longer when pitot is not used.
- `mixer_vtol_transition_airspeed_timeout_ms = 0`: disables airspeed timeout aborts. Higher values wait longer before aborting an airspeed-controlled attempt; lower values abort sooner.
- `mixer_vtol_transition_scale_ramp_time_ms = 0`: no extra smooth motor/servo movement in this legacy-compatible baseline. Higher values are useful only when dynamic scaling is ON.
- `vtol_transition_to_fw_min_airspeed_cm_s = 0` and `vtol_transition_to_mc_max_airspeed_cm_s = 0`: use timer completion. Higher non-zero values enable pitot-based completion and make the speed condition stricter.
- `nav_vtol_mission_transition_user_action = OFF`: mission transition is disabled. Set it to `USER1`..`USER4` only after manual transition is validated.

Typical 3-position switch layout:

- Position 1: FW (`MIXER PROFILE 2` OFF, `MIXER TRANSITION` OFF)
- Position 2: transition request (`MIXER PROFILE 2` ON, `MIXER TRANSITION` ON)
- Position 3: MC (`MIXER PROFILE 2` ON, `MIXER TRANSITION` OFF)

Workflow:

- Start in MC.
- Move to the transition position.
- INAV starts MC -> FW and changes profile after the configured condition is met.
- Move the switch to the FW position after the transition completes.
- Reverse the process for FW -> MC.

In the standard layout above, the transition position deliberately has both `MIXER PROFILE 2` and `MIXER TRANSITION` ON. While the auto-transition controller is enabled, the controller owns the profile switching until `MIXER TRANSITION` is turned OFF again.

Optional two-position desired-mode layout:

```text
set vtol_autotransition_always = ON
```

With this global option enabled, an armed manual switch from one VTOL mixer profile to the other does not switch profiles directly. Instead, it starts the auto-transition controller:

- Switch to FW: INAV starts MC -> FW and ends in FW after the configured speed or timer condition.
- Switch to MC: INAV starts FW -> MC and ends in MC after the configured speed or timer condition.
- No middle transition position is required.
- If you move the switch back to the current profile before the profile switch happens, INAV aborts the transition and remains in the current profile.
- After a manual transition completes, selecting the opposite endpoint can request the reverse transition immediately; no extra switch-processing tick is needed to acknowledge the old endpoint. This applies in both directions. It preserves the existing rules for interrupting capture and completing output fade, and does not bypass failsafe or the NAV handback protection below. A held middle `MIXER TRANSITION` position is not treated as a new endpoint request.
- When disarmed, direct profile switching still works for bench and preflight checks.
- Turn this option OFF if you want direct VTOL MC/FW profile switching while armed.

Leave `vtol_autotransition_always = OFF` if you want the pilot to keep the explicit choice between a direct profile switch and a separate `MIXER TRANSITION` request.

In ALTHOLD, a controller-managed manual transition or a low-speed FW -> MC protection request can complete without leaving ALTHOLD. The new profile initializes its own altitude controller. A fixed altitude target carries over when the altitude reference stays the same. When the reference changes (for example, leaving MC terrain following for FW), the new controller captures the current altitude in its own reference. Direct profile switches remain blocked in ALTHOLD.

After leaving a mission, RTH, or automatic landing while armed, the physical switch may disagree with the actual mixer profile. INAV keeps the actual profile until you move the switch to its matching endpoint with `MIXER TRANSITION` OFF. Passing through the middle position does not start a transition or confirm the switch, even if the profile bit happens to match there. This also applies if you interrupt an automatic transition: match the profile that is actually active, not the one the transition intended to reach. Output completion still in progress does not bypass this protection.

Once the endpoint matches, subsequent switch movements work normally, including `vtol_autotransition_always = ON`. Starting another mission/RTH gives control back to navigation; disarming releases the switch-matching requirement for preflight checks. Active Modes reports the actual mixer profile and actual transition/mixing activity, not simply the physical switch position.

Optional two-position layout with instant FW -> MC:

Some pilots want an automated MC -> FW transition, but want FW -> MC to switch almost immediately when they request multicopter mode. This can still be done with `vtol_autotransition_always = ON` by making the FW -> MC transition complete by timer with a zero timer.

Example:

```text
set vtol_autotransition_always = ON
set vtol_transition_to_fw_min_airspeed_cm_s = 1300
set vtol_transition_to_mc_max_airspeed_cm_s = 0

mixer_profile 1
# FW profile: FW -> MC should switch immediately when MC is requested
set mixer_switch_trans_timer = 0
set mixer_vtol_transition_scale_ramp_time_ms = 0

mixer_profile 2
# MC profile: MC -> FW still waits for speed or the backup timer
set mixer_switch_trans_timer = 50
set mixer_vtol_transition_scale_ramp_time_ms = 1200
```

Behavior:

- In MC, selecting FW starts MC -> FW and waits for `vtol_transition_to_fw_min_airspeed_cm_s`, or the MC profile's `mixer_switch_trans_timer` fallback if no usable airspeed source is available.
- In FW, selecting MC starts the controller, but `vtol_transition_to_mc_max_airspeed_cm_s = 0` chooses timer completion and the FW profile's `mixer_switch_trans_timer = 0` makes the profile switch happen immediately.
- `mixer_vtol_transition_scale_ramp_time_ms = 0` in the FW profile avoids extra smooth output movement after the immediate FW -> MC switch. Use a non-zero value only if you want outputs to continue moving smoothly after the switch.

### Which mixer profile controls each direction

Some transition settings are stored inside each mixer profile. For those settings, INAV uses the profile where the transition starts. Think of them as source-profile settings, not target-profile settings.

With the example profile order used in this guide:

| Direction | Starts from | Switches to | Put direction-specific mixer settings in |
| --- | --- | --- | --- |
| MC -> FW | `mixer_profile 2` / MC | `mixer_profile 1` / FW | `mixer_profile 2` |
| FW -> MC | `mixer_profile 1` / FW | `mixer_profile 2` / MC | `mixer_profile 1` |

If your model uses the opposite profile order, keep the same rule: configure the transition in the profile where that transition starts.

These settings are per-mixer-profile and follow the source-profile rule:

- `mixer_vtol_manualswitch_autotransition_controller`: enables the manual auto-transition controller for transitions that start from that profile.
- `mixer_vtol_transition_dynamic_mixer`: enables smooth power/control/transition-servo movement for transitions that start from that profile.
- `mixer_switch_trans_timer`: backup timer for transitions that start from that profile.
- `mixer_vtol_transition_airspeed_timeout_ms`: airspeed wait limit for transitions that start from that profile.
- `mixer_vtol_transition_scale_ramp_time_ms`: time used for smooth output movement for transitions that start from that profile.
- `mixer_automated_switch`: allows navigation-owned profile changes that start from that profile, such as RTH MC -> FW, landing FW -> MC, and low-speed FW -> MC protection. Mission USER transitions use the mission transition settings and target profile checks, so they do not depend on this flag in the same way.

Global transition settings are not stored per mixer profile. They apply by direction wherever that direction starts:

- `vtol_transition_to_fw_min_airspeed_cm_s`: MC -> FW completion speed. This is only for MC -> FW.
- `vtol_transition_to_mc_max_airspeed_cm_s`: FW -> MC completion speed. This is only for FW -> MC.
- `vtol_fw_to_mc_auto_switch_airspeed_cm_s`: fixed-wing low-speed safety trigger. This can start FW -> MC from FW mode.
- `vtol_autotransition_always`: optional manual workflow. When armed, selecting the other VTOL profile starts the matching transition instead of directly switching profile.
- `vtol_transition_lift_min_percent`: lift motor power floor used by dynamic scaling in both directions.
- `vtol_transition_mc_authority_min_percent`: MC motor stabilisation floor used by dynamic scaling in both directions.
- `vtol_transition_fw_authority_min_percent`: FW control floor used by dynamic scaling in both directions.

Servo mixer transition rules are profile rules too. Normal servo rules from the current active profile own the output while that profile is active, and normal servo rules from the target profile own it after the profile switch. The auto-transition controller can also use a narrow target-profile helper before the switch: if the target profile has a transition-linked rule for a servo output and the current profile does not, INAV can move that output smoothly from its current real position toward the target transition/static position. This is useful for tilt servos that are defined only in the MC profile during FW -> MC.

Examples:

- To make MC -> FW slow and speed-based, put the longer `mixer_switch_trans_timer`, non-zero `mixer_vtol_transition_scale_ramp_time_ms`, and MC -> FW dynamic mixer setup in the MC/source profile.
- To make FW -> MC switch immediately, put `mixer_switch_trans_timer = 0` and usually `mixer_vtol_transition_scale_ramp_time_ms = 0` in the FW/source profile, and set `vtol_transition_to_mc_max_airspeed_cm_s = 0`.
- To make FW -> MC move tilt servos before the MC profile becomes active, add the needed `INPUT_MIXER_TRANSITION`/`INPUT_MAX` tilt rules to the target MC profile. The controller can use those target rules during the transition even if the RC `MIXER TRANSITION` mode does not overlap the MC profile at that moment.

### Timer, pitot, and timeout examples

`mixer_switch_trans_timer` is the backup completion timer. It is used when no usable transition airspeed source is configured, trusted, or available.

Examples:

- `mixer_switch_trans_timer = 30`: transition completes by timer after `3.0s` if pitot is not used.
- `mixer_switch_trans_timer = 50`: transition completes by timer after `5.0s` if pitot is not used.
- `vtol_transition_to_fw_min_airspeed_cm_s = 1300`: MC -> FW waits for `13 m/s` airspeed when a usable transition airspeed source is available.
- `vtol_transition_to_mc_max_airspeed_cm_s = 850`: FW -> MC waits until airspeed falls to `8.5 m/s` or lower when a usable transition airspeed source is available.
- `mixer_vtol_transition_airspeed_timeout_ms = 6500`: if the airspeed source remains usable but the requested airspeed is not reached and confirmed within `6.5s`, that airspeed-controlled transition attempt is aborted.

Important pitot behavior:

- If a usable transition airspeed source is available and a non-zero airspeed threshold is configured, INAV prefers airspeed for transition completion.
- A usable transition airspeed source is either a valid real pitot sensor or `pitot_hardware = VIRTUAL` with a valid virtual airspeed estimate.
- The configured airspeed must be reached and remain on the safe side of the threshold for the internal `300ms` confirmation before `mixer_vtol_transition_airspeed_timeout_ms` expires. For example, with `vtol_transition_to_fw_min_airspeed_cm_s = 1300` and `mixer_vtol_transition_airspeed_timeout_ms = 6500`, MC -> FW must reach and confirm `13 m/s` within the total `6.5s` timeout.
- If that timeout expires during a manual transition, the transition attempt is aborted and INAV does not force the target profile switch from that timeout.
- If that timeout expires during a mission transition, mission retry/failure handling is used: retry can run if `nav_vtol_transition_retry_on_airspeed_timeout = ON`; otherwise the configured mission fail action is used.
- If the airspeed source becomes unavailable during the transition, INAV ignores a dropout shorter than the internal `300ms` confirmation window. If the source remains unavailable, INAV falls back to `mixer_switch_trans_timer`.
- With dynamic scaling enabled, a single high or low airspeed sample does not immediately change lift or stabilisation authority. INAV checks the direction of the airspeed-linked progress over an internal `300ms` confirmation window. Lift and MC/FW authority move forward only after a sustained increase in transition progress, and can move back together only after a sustained decrease. This allows real loss of airspeed to restore lift and MC authority during MC -> FW without reacting to short sensor steps.
- The same `300ms` airspeed window validates the final speed condition before the profile switch, including when dynamic scaling is OFF. There is no second independent airspeed confirmation timer.
- The airspeed confirmation does not delay the time-based forward-motor or tilt-servo movement. Those outputs still use `mixer_vtol_transition_scale_ramp_time_ms`, which avoids a tiltrotor waiting for airspeed before it starts tilting.
- If `pitot_hardware = VIRTUAL` is selected but virtual airspeed is not valid, for example no usable GPS/estimate, INAV falls back to `mixer_switch_trans_timer`.
- Transition and low-speed protection keep the stricter trusted-source policy: virtual pitot requires a GPS fix, valid horizontal/vertical GPS velocity and a valid wind estimate. A hardware pitot rejected by its plausibility checks is not automatically replaced by GPS-based speed for these decisions. The normal source-loss handling and timer fallback still apply where supported.
- Upstream also exposes a degraded airspeed estimate for consumers such as APA. Its availability alone does not authorize a VTOL profile switch. Even a validated virtual estimate has uncertainty in wind; the `300ms` confirmation rejects short spikes, not a sustained estimation bias.
- `mixer_vtol_transition_airspeed_timeout_ms` does not complete a transition. It only stops an airspeed-controlled attempt that is taking too long.

Optional low-speed protection:

```
set vtol_fw_to_mc_auto_switch_airspeed_cm_s = 750
```

With this set, fixed-wing flight automatically starts FW -> MC after the usable transition airspeed source remains at `7.5 m/s` or lower continuously for 300 ms. A sample above the threshold or an invalid sample restarts confirmation, so one short sensor dip cannot trigger the fallback. Set it to `0` to disable this protection.

This is a safety fallback for cases where fixed-wing flight no longer looks safe, for example a pusher problem or another failure that prevents the aircraft from keeping enough airspeed.

It can be used in two contexts:

- During manual FW flight, it requires `mixer_vtol_manualswitch_autotransition_controller = ON`. After the switch, INAV stays in MC until you deliberately command another manual profile change.
- During mission, RTH, and failsafe RTH, it is a navigation-owned safety transition. It requires `mixer_automated_switch = ON` and a valid MC target profile. After it switches to MC, INAV keeps the current navigation task in MC and does not automatically start another MC -> FW transition for that navigation session, even if a later mission waypoint requests FW.

This setting decides when the emergency FW -> MC fallback starts. `vtol_transition_to_mc_max_airspeed_cm_s` still decides when the FW -> MC profile switch is safe to complete during an airspeed-controlled FW -> MC transition.

### Early FW -> MC start during RTH

When RTH is allowed to land and the armed aircraft is approaching the active Home or SafeHome in FW mode, INAV can start FW -> MC before the aircraft reaches the landing point. No additional radius setting is required.

INAV estimates the distance needed from information that is already available:

1. It projects the current trusted GPS ground velocity toward Home. This produces the **closing speed**: only the part of the ground movement that is actually reducing the remaining distance. A crosswind therefore does not incorrectly count all sideways speed as approach speed.
2. It builds a time budget from the FW/source profile. `mixer_switch_trans_timer` contributes its value in `100ms` units. If `mixer_vtol_transition_dynamic_mixer = ON`, `mixer_vtol_transition_scale_ramp_time_ms` is added because the target MC outputs can still be moving after the profile switch.
3. It multiplies closing speed by that time budget. For example, `mixer_switch_trans_timer = 50`, `mixer_vtol_transition_scale_ramp_time_ms = 1200`, and dynamic scaling ON produce a `6.2s` planning budget. At a closing speed of `20m/s`, the predicted start distance is about `124m`.
4. The result is never smaller than `nav_fw_loiter_radius`. If ground velocity is not trusted, the aircraft is moving sideways, or it is moving away from Home, `nav_fw_loiter_radius` becomes the conservative staging distance.
5. The aircraft must remain inside the calculated start distance for `300ms` before INAV starts the transition. This prevents one noisy GPS velocity sample from starting FW -> MC far from Home.

For the example above, with the global `nav_fw_loiter_radius = 7500` (`75m`):

| Ground movement toward Home | Time budget | Start boundary |
| --- | --- | --- |
| `20m/s` | `6.2s` | `124m` |
| `10m/s`, for example with more headwind | `6.2s` | `75m`, because the calculated `62m` is inside the staging boundary |
| `25m/s`, for example with more tailwind | `6.2s` | `155m` |
| No trusted velocity, purely sideways movement, or movement away from Home | Staging fallback | `75m` |

The boundary is recalculated during the approach; the extra `300ms` confirmation means the actual start can be slightly inside it. Ground velocity already reflects the aircraft's movement in the prevailing wind, so this calculation does not require a separate wind estimate. It cannot predict a later gust.

The mixer timers above belong to the **FW/source mixer profile**. A longer timer or a longer enabled output ramp moves the calculated boundary farther out; a shorter value moves it closer, down to the loiter-radius boundary. With dynamic scaling OFF, the output ramp is excluded from the calculation. With both times at zero, only `nav_fw_loiter_radius` is used. Setting that radius to zero also removes the minimum staging distance; the original arrival/landing path remains available if the early trigger has not fired.

For an airspeed-controlled transition, this time budget is only a planning estimate. The configured backup timer does not measure how long this airframe actually needs to slow down. In particular, a zero backup timer with a valid pitot does not imply an immediate transition: the airspeed condition can still take several seconds to satisfy. The estimate does not include the later time needed to stop and turn in MC, and cannot guarantee that the aircraft will stop before Home.

Ground speed only decides **when the procedure starts**. It does not bypass the configured transition safety condition. If `vtol_transition_to_mc_max_airspeed_cm_s` is non-zero and a usable real or virtual pitot source is available, airspeed still decides when the FW -> MC profile switch is safe. If no usable airspeed source is available, the normal `mixer_switch_trans_timer` fallback completes the transition. `mixer_vtol_transition_airspeed_timeout_ms` remains a failure timeout and is not treated as expected transition time.

This early start is used only for an RTH that is allowed to land. It does not change mission waypoint transitions, manual transitions, RTH configured to loiter without landing, or the separate low-speed FW -> MC safety protection. The source FW profile must have `mixer_automated_switch = ON`, and the paired target profile must be a supported MC profile.

It runs on the direct Home/SafeHome approach after the RTH climb/trackback stages. While following geozone avoidance waypoints, the early trigger is suspended. Loss of usable position, a route interruption, or a NAV state change clears its confirmation timer. Returning to the approach requires a fresh confirmation.

Failsafe RTH uses the same approach when landing is allowed. `nav_rth_fs_landing_delay` still delays landing at Home; the earlier profile change can already have happened before this delay starts. Existing transition failure actions still apply if FW -> MC fails. Tailsitter autonomous-transition restrictions also remain in force.

An RTH-owned transition, including its retry wait/scan, is still part of the same RTH procedure even when the OSD shows altitude hold during the transition. An already selected SafeHome is not replaced with the arming point just because the transition starts. The established RTH altitude plan is retained too: EXTRA altitude is not added again, and the linear-descent plan is not recalculated as though RTH had been switched off. Normal SafeHome permissions and trackback restrictions still apply.

A brief loss of the position estimate does not by itself deselect an RTH-owned transition. If the existing navigation position-failure timeout expires, or the heading estimate becomes unavailable, INAV aborts the transition and enters its existing emergency-landing procedure. A disabled position-failure timeout keeps its existing meaning; this change adds no new timeout. Pilot cancellation and higher-priority emergency requests still take precedence.

RC `HOME RESET` is blocked during navigation-owned RTH, mission and LAND transitions, including retry, just as it is blocked during normal RTH/mission flight. This does not block Home reset solely because a manual transition is active, and does not change the separate rules for changing Home through other interfaces.

### RTH behavior after FW -> MC

An airplane can pass Home or SafeHome while FW -> MC is still completing. INAV does not immediately command the new MC profile to fly backwards or sideways toward the landing point.

After a navigation-owned FW -> MC switch during the RTH approach, INAV now performs these steps:

1. It commands zero climb/descent and keeps the post-switch heading while the MC controller removes the remaining fixed-wing ground speed. The altitude target follows the current altitude during this step to avoid chasing a pre-transition height. The XY target follows the current position, so the aircraft is not pulled back toward the point where the profile switch happened.
2. Before the transition, INAV takes one horizontal wind snapshot using the wind estimator's validity, with a real GPS fix and valid GPS velocity (not the estimated-fix exception). Wind below `1m/s` is not used to select a direction. There is no additional 10-second or 60-second expiry. After horizontal/vertical speed, roll/pitch and yaw rate settle, INAV holds position and turns into the captured wind direction. Without a usable snapshot, it retains the post-switch heading unless experimental active weathervaning supplies a qualified MC direction.
3. The heading and settle conditions must then remain acceptable continuously before normal RTH approach resumes.
4. The aircraft approaches Home with the selected heading, even when it differs from the direction of travel. It retains that heading through the existing landing settle gate and descent, instead of turning to the stored Home heading. The stored Home heading itself is not modified.
5. Outside `nav_wp_radius`, an attitude bailout or a sustained yaw error can select a fallback: stop, settle, slowly face the actual route target, settle again, then resume travel. This fallback requires VTOL NAV protection; normal travel speed alone never triggers it. Once selected, route-facing remains selected for that procedure rather than alternating with wind-facing. A subsequent large route-heading change also waits for braking/alignment. Instability during alignment returns to braking, not to an unconditional turn.

The FW snapshot is a one-time decision, not a live wind tracker. A valid estimate can still be old or inappropriate for a local gust. With active weathervaning OFF, automatic alignment uses the lower of `heading_hold_rate_limit` and `15deg/s`. With it ON, wind alignment uses `vtol_weathervane_rate` instead of 15deg/s. Route recovery keeps its old limit. The commanded heading cannot lead actual yaw by more than the existing 15deg approach tolerance. A substantial increase in horizontal speed or excessive roll/pitch returns alignment to braking. The existing position-sensor timeout and `nav_rth_abort_threshold` checks remain active. There is no timer that forces an approach while settle/heading conditions fail.

No fallback turn starts inside `nav_wp_radius`. Once final landing/landing loiter begins, drifting outside that radius does not re-enable route-facing turns. This heading rule does not alter waypoint acceptance or the stricter `min(nav_wp_radius, 100cm)` landing-settle radius. Avoidance routes use the active avoidance waypoint, not a bearing directly through an obstacle to Home.

The same captured heading persists through subsequent MC mission waypoints, holds and mission landing, not just the first point after FW -> MC. Accepted transition waypoints advance only after capture completes; capture does not pull the aircraft back to an already accepted waypoint. Explicit `SET_HEAD`/`SET_POI` takes precedence. MC-only missions and manual profile transitions do not acquire this heading policy. Pilot yaw cancels the pending wind turn and retains the pilot's new heading; accepted mode changes, disarm, emergency and a new transition release the old heading policy. A held mode switch whose request is ignored by NAV does not release it.

Starting RTH while a VTOL is already in MC captures its **current** heading for that new RTH procedure, including after a pilot interruption or a manual profile switch. It does not restore the previous RTH heading, wind snapshot, capture stage or recovery state, and does not initiate a new wind-alignment turn. This heading overrides both the stored Home landing heading and SafeHome's default north heading throughout approach, landing loiter and descent. Internal reinitialization within the same RTH preserves the selected heading. Pilot yaw and the existing instability recovery rules still apply. The normal RTH altitude, trackback and automatic profile-switch rules are unchanged; a new transition releases this heading policy.

This MC-entry rule requires an armed multirotor-type VTOL with a separate airplane mixer profile, using the existing VTOL detection. It does not require `vtol_mc_protection_mode` to be enabled. Ordinary multicopters without a paired airplane profile, fixed-wing RTH and MC-only waypoint missions retain their existing heading behavior. The stored Home/SafeHome data and their global handling are not changed.

On builds with precision landing, an accepted marker heading takes priority over the retained VTOL heading once PL is eligible to control yaw. RTH's pre-landing heading check uses the same PL heading as the heading controller, including the temporary heading held during VTOL stabilization recovery. Before PL acquisition, the VTOL heading remains in effect; post-transition braking/alignment blocks marker XY/yaw takeover and requires a new pose after capture finishes. This also applies to a mission LAND immediately after FW -> MC.

After PL takes yaw control, the retained VTOL fallback follows the accepted PL heading rather than remembering the old wind direction. Marker loss therefore follows the existing PL heading latch policy, without a turn back to wind/Home/SafeHome heading. An accepted marker heading does not trigger the route-facing recovery fallback. Pilot yaw, mode changes, disarm and failsafe retain their existing PL takeover/reset rules; a later RTH in MC captures the current heading anew. No marker yaw-rate limit, position PID, descent speed or retry setting is changed by this heading arbitration.

Braking and ordinary VTOL position capture also block marker yaw, not just marker XY, and require a new pose after release. Recovery before the first marker acquisition and loss of usable position similarly invalidate the old heading sample. Pilot yaw during stabilization recovery clears the old recovery heading: if recovery is still active after the stick is released, it holds the pilot's current heading; otherwise PL waits for a new pose. Roll/pitch or throttle input alone does not revoke marker yaw. Leaving POSH also clears the old PL context immediately, even if another navigation mode is entered before the next PL update.

During capture/recovery, accepted pilot position/altitude input also cancels the automatic turn. Cancelling a turn with the sticks does not bypass braking/settling or automatically restart the turn when the sticks are released; changing navigation mode still exits the procedure immediately. Failsafe or geozone-locked sticks do not cancel it. While attitude bailout is active during capture/recovery, the heading command follows actual yaw instead of accumulating an opposing yaw error; the intended automatic heading is retained for a gradual turn after settling. An explicit mission heading suppresses wind alignment, but braking keeps the captured heading until normal mission heading control resumes.

The braking/alignment stages pause ordinary RTH altitude targeting, including EXTRA climb or linear descent. After they finish, normal RTH altitude management resumes on the approach to Home. If the RTH safe altitude has not yet been reached, it may command a climb again. Changing to another navigation mode clears the old braking/alignment target.

Keeping the RTH switch selected does not cancel this capture while post-switch motor smoothing is still active. The same applies to a held WP switch during mission capture. Requests ignored by the navigation state machine do not abort the transition or clear capture. Accepted mode changes, commanded LAND, and the existing manual exit/emergency paths still interrupt the procedure; they do not force a switch back to the previous mixer profile after hot-switch.

After RTH selects MC for the landing approach, it stays in MC for that RTH procedure rather than requesting FW again just because Home is still far away. Leaving RTH clears this normal landing choice: for example, RTH -> POSH -> mission can request FW again at a waypoint. This is separate from a genuine low-speed safety switch, whose existing protection continues to prevent automatic FW requests until navigation returns to idle. Changing to POSH alone does not clear that safety protection.

This sequence uses the existing VTOL settle limits and does not add another CLI setting. It is applied after the successful navigation-owned profile switch even when `vtol_mc_protection_mode = OFF`. When VTOL MC protection is `NAV` or `NAV_AND_STABILIZED`, its throttle reserve, altitude anti-windup bounds, and bailout protection remain active throughout the MC braking, alignment, approach, and landing states.

The early prediction is intended to reduce overshoot. This post-switch sequence handles an inaccurate prediction by stopping and facing Home before the return approach. Validate the chosen timer values and the resulting stopping distance on the actual airframe; these calculations are not a model of its braking performance.

## 2. Manual switch auto transition with dynamic scaling

Dynamic scaling is the optional smooth part of the new transition system. It lets INAV change motor power and stabilisation strength gradually instead of making one large step at the profile switch.

Enable it in both VTOL profiles:

Per-mixer-profile settings:

```
mixer_profile 1
set mixer_vtol_manualswitch_autotransition_controller = ON
set mixer_vtol_transition_dynamic_mixer = ON
set mixer_switch_trans_timer = 50
set mixer_vtol_transition_airspeed_timeout_ms = 6500
set mixer_vtol_transition_scale_ramp_time_ms = 1200

mixer_profile 2
set mixer_vtol_manualswitch_autotransition_controller = ON
set mixer_vtol_transition_dynamic_mixer = ON
set mixer_switch_trans_timer = 50
set mixer_vtol_transition_airspeed_timeout_ms = 6500
set mixer_vtol_transition_scale_ramp_time_ms = 1200
```

Global settings:

```
set vtol_transition_to_fw_min_airspeed_cm_s = 1300
set vtol_transition_to_mc_max_airspeed_cm_s = 850
set vtol_transition_lift_min_percent = 30
set vtol_transition_mc_authority_min_percent = 20
set vtol_transition_fw_authority_min_percent = 20
save
```

What dynamic scaling changes:

- MC -> FW can smoothly bring in the forward motor before the profile switch.
- MC -> FW can reduce lift motor power and MC motor stabilisation while fixed-wing control is increased. These three airspeed-linked changes use the same confirmed progress, so they stay synchronised and do not react independently to an airspeed spike.
- FW -> MC can remove the forward motor while lift motors and MC motor stabilisation come back.
- FW -> MC can reduce fixed-wing control as MC control comes back.
- Transition-linked servos continue from their current output if the profile switch would otherwise cause a step.

What it does not change:

- It does not decide by itself when the transition is complete.
- Completion still uses a usable transition airspeed source first, or `mixer_switch_trans_timer` when no usable source is available.
- With `mixer_vtol_transition_dynamic_mixer = OFF`, the old transition input behavior is preserved and the auto-controller only manages the profile switch timing.

Value direction notes:

- Lower `mixer_vtol_transition_scale_ramp_time_ms`: pusher, lift return, and tilt servo movement happen faster. Too low can still look abrupt.
- Higher `mixer_vtol_transition_scale_ramp_time_ms`: movement is gentler, but the aircraft spends longer with partial pusher/lift/servo authority.
- Lower `vtol_transition_lift_min_percent`: lift motors reduce more during MC -> FW. This can reduce drag/power use but gives less lift reserve.
- Higher `vtol_transition_lift_min_percent`: more lift is kept through transition. `100` keeps full lift power.
- Lower `vtol_transition_mc_authority_min_percent`: MC motor stabilisation is reduced more during MC -> FW. Use carefully on large VTOLs.
- Higher `vtol_transition_mc_authority_min_percent`: more MC stabilisation stays available. `100` keeps full MC stabilisation.
- Lower `vtol_transition_fw_authority_min_percent`: fixed-wing control starts more gently. Higher values bring fixed-wing control in more strongly from the start.
- Lower airspeed thresholds complete sooner; higher thresholds wait for more airspeed before switching profile.

### `mixer_vtol_transition_scale_ramp_time_ms`

This setting controls the time-based smooth movement for:

- MC -> FW forward motor power increase
- FW -> MC forward motor power removal
- FW -> MC lift motor and MC motor stabilisation return
- `INPUT_MIXER_TRANSITION` movement when `mixer_vtol_transition_dynamic_mixer = ON`
- servo output continuation after a direct profile switch or transition abort changes the active mixer output

Example:

- `mixer_vtol_transition_scale_ramp_time_ms = 1200`
- `mixer_switch_trans_timer = 50`

Result:

- The forward motor moves from idle to requested power over `1.2s` during MC -> FW.
- A tilt servo using `INPUT_MIXER_TRANSITION` moves over `1.2s` while dynamic scaling is ON.
- If the profile switch changes the final servo output, the servo continues from its current output and moves toward the new output over a fresh `1.2s`.
- If pitot is not used, the profile switch still happens after `5.0s`.
- If pitot is trusted, the profile switch waits for the configured pitot threshold instead of the `5.0s` timer.

This separation is intentional. Tilt servos should not wait for airspeed to build before they start moving; otherwise the aircraft may need tilt to gain speed but also need speed before it is allowed to tilt. The tilt servo source uses `mixer_vtol_transition_scale_ramp_time_ms` when dynamic scaling is ON.

### How the transition timers work together

Several transition-related movements can happen during one transition. They are not all controlled by the same setting. Time-based motor ramp and post-switch fade outputs are refreshed in the control loop, independently of the 10 Hz manual switch/Programming Framework task. Transition progress is also sampled at 100 Hz, whether the request is manual or navigation-owned. The switch decision, timeout/abort handling, and navigation ownership remain in their existing tasks; smoother outputs do not shorten the configured transition time.

A true direct VTOL profile switch (when allowed by `vtol_autotransition_always` and navigation ownership) does not inherit transition ramp, motor fade, or servo handoff. The target profile's own servo rule speed and output limits still apply. With `vtol_autotransition_always = ON` while armed, changing the profile switch is an automatic transition request, **not** an emergency direct switch.

`mixer_switch_trans_timer`

- Unit: deciseconds. `50` means `5.0s`.
- Decides when a timer-based transition is allowed to switch to the target mixer profile.
- Used when there is no usable transition airspeed source, when the airspeed threshold for that direction is `0`, or when virtual airspeed is configured but not valid.
- Also gives the fallback progress used by airspeed-linked authority scaling when an airspeed source is not being used.
- Lower values switch profile sooner. Higher values keep the aircraft in the transition profile relationship longer.

`mixer_vtol_transition_airspeed_timeout_ms`

- Unit: milliseconds.
- Used only while INAV is actually waiting for a usable airspeed threshold.
- It does not complete a transition.
- If the threshold is not reached before this timeout, the transition attempt is aborted and manual or mission failure handling decides what happens next.
- If virtual pitot is configured but not valid, this timeout is not the normal completion timer; the transition is timer-based and uses `mixer_switch_trans_timer`.

`mixer_vtol_transition_scale_ramp_time_ms`

- Unit: milliseconds.
- Controls time-based smooth movement of power and transition-linked servo outputs.
- Does not decide when the profile switch happens.
- In MC -> FW it brings the forward motor in over this time.
- In MC -> FW it can move lift power down toward `vtol_transition_lift_min_percent` over the active transition progress.
- In FW -> MC it moves the forward motor down, and brings target MC lift power and MC motor stabilisation back over this time.
- In FW -> MC, if a lift motor exists only in the target MC profile, its real output starts from the current motor output and moves toward the target MC lift output over this time.
- `INPUT_MIXER_TRANSITION` uses this time when `mixer_vtol_transition_dynamic_mixer = ON`.
- After an automatic tilt/pusher profile switch changes a transition-linked servo output, the servo continues from its current output toward the new output over a fresh window of this length. An authorized direct VTOL switch clears this handoff instead.
- After a profile switch changes which motors exist in the active mixer, old propulsion outputs that must go to idle are moved toward idle over this time.

Servo mixer `Speed`

- This is the per-servo-rule speed column in the Servo Mixer table, in `10us/s`.
- It is separate from the VTOL transition timers.
- If set to `0`, that servo rule is not additionally slowed by the servo mixer speed limiter.
- If set to a non-zero value, it can slow that rule even if `mixer_vtol_transition_scale_ramp_time_ms` is shorter.

Example with no usable airspeed source:

- `mixer_switch_trans_timer = 50`
- `mixer_vtol_transition_scale_ramp_time_ms = 1200`
- `mixer_vtol_transition_dynamic_mixer = ON`

Result:

- The target profile switch happens after about `5.0s`.
- Time-based power and transition-servo movement use about `1.2s`.
- In FW -> MC, target MC lift power can return much earlier than the final profile switch.
- If a target MC lift motor was idle in the FW profile, its real output starts from idle and moves toward the target MC lift output over the same `1.2s` instead of jumping immediately to the configured lift minimum.
- If the tilt servos are configured only in the MC profile, they cannot start moving during the FW-profile part of FW -> MC. They will only become active after the profile switch, because the FW profile does not own those servo rules.

This timing relationship is important for tilt-rotor tricopter setups. If the tail rotor exists only in the MC profile, dynamic scaling can start applying target MC lift before the final MC profile switch. INAV therefore has a narrow safety helper for FW -> MC: when the target MC profile has `INPUT_MIXER_TRANSITION` rules for a servo output and the current FW profile does not, INAV can move that servo output from its current real position toward the target profile's transition/static position during the transition. This helper only uses `INPUT_MIXER_TRANSITION` and `INPUT_MAX` from the target profile; it does not apply target yaw, roll, pitch, or PID stabilisation before the MC profile is active.

For target MC lift motors that exist only in the MC profile, INAV also captures the current real motor output and moves from that value toward the target MC lift output over `mixer_vtol_transition_scale_ramp_time_ms`. This prevents a tail/lift motor from jumping immediately from idle to `vtol_transition_lift_min_percent` at the start of FW -> MC.

This means the auto-transition controller can use transition rules from the target mixer profile even when the RC `MIXER TRANSITION` mode is not active for that profile yet. The controller owns the transition while it is running. For example, a normal 3-position switch may have `MIXER TRANSITION` active only in the middle switch position while the aircraft is still using the FW profile. If the target MC profile contains tilt-servo `INPUT_MIXER_TRANSITION` rules, INAV can still use those target rules to move the tilt servos smoothly toward the MC transition position before the MC profile is finally selected.

### Percentage settings

These settings are active only when `mixer_vtol_transition_dynamic_mixer = ON`.

`vtol_transition_lift_min_percent`

- Current purpose: sets the lowest lift motor base throttle used during transition.
- This is the throttle/lift part of the MC lift motor output, not the roll/pitch/yaw stabilisation correction.
- MC -> FW: lift motor base throttle is reduced toward this value.
- FW -> MC: target MC lift motor base throttle starts from this value and returns to full power.
- `100` keeps full lift base throttle for the whole transition.
- This is one shared value for both directions. A high value keeps lift during MC -> FW, but it also makes FW -> MC start with stronger target MC lift. On tricopter or tail-rotor VTOLs this can make the tail rotor active early while the aircraft is still in FW geometry.
- If a lift motor exists only in the target MC profile, the real motor output is still smoothed from its current value toward this target lift output when dynamic scaling and `mixer_vtol_transition_scale_ramp_time_ms` are enabled.

Example:

- `vtol_transition_lift_min_percent = 30`
- At halfway through the lift-power change, lift power is about `65%`.
- At the lowest point, lift power is `30%`, not zero.

For timer-based FW -> MC tilt-rotor tuning:

- Lower values reduce early tail/lift motor power, but give less tail support during the transition.
- Higher values keep more lift support, but can push the tail strongly before the front motors are tilted for MC flight.
- `100` is useful if you need full lift retained during MC -> FW, but it also means FW -> MC starts from full target lift. If you need full lift in MC -> FW but a gentle tail rotor start in FW -> MC, this single setting may not be enough and the setup may need a direction-specific lift-start option in a future firmware change.

`vtol_transition_mc_authority_min_percent`

- Current purpose: sets the lowest MC roll/pitch/yaw stabilisation correction during transition.
- This is the stabilisation correction mixed into MC motors, not the lift motor base throttle.
- MC -> FW: active MC motor stabilisation correction is reduced toward this value.
- FW -> MC: target MC motor stabilisation correction starts from this value and returns to full strength.
- During FW -> MC, this target MC stabilisation correction comes from the MC mixer profile and target MC PID preview, not from the active FW controller.

Example:

- `vtol_transition_mc_authority_min_percent = 20`
- MC roll/pitch/yaw correction never goes below `20%` during the transition.

`vtol_transition_fw_authority_min_percent`

- Current purpose: sets the lowest fixed-wing stabilisation strength during transition.
- MC -> FW: fixed-wing control starts from this value and increases to full strength.
- FW -> MC: fixed-wing control is reduced toward this value.
- When `INPUT_AUTOTRANSITION_TARGET_STABILIZED_*` servo rules are configured in the MC profile, this setting also controls how strongly those target fixed-wing servo corrections are applied during MC -> FW.

Example:

- `vtol_transition_fw_authority_min_percent = 20`
- Fixed-wing control starts gently, then increases as the transition progresses.
- `100` means fixed-wing control is full strength for the whole transition.

### Manual throttle during transition

The smooth transition controller does not automatically reinterpret the pilot throttle stick as hover throttle in all modes. It scales the motor outputs that the current control mode is already producing.

During FW -> MC, `nav_mc_althold_throttle = STICK` can be helpful when ALTHOLD/NAV is engaged after the transition. It lets INAV treat the current throttle stick position as the neutral altitude-hold point, so the aircraft is less likely to jump up or sink when MC altitude hold takes over.

During MC -> FW, the pilot throttle position still matters. If the aircraft enters transition with very low MC throttle, it may lose altitude before the wing and forward motor are carrying the aircraft. If it enters transition while the pilot is commanding a strong vertical climb, the lift motors may keep trying to climb while the aircraft is also accelerating forward. Dynamic scaling can reduce this effect by reducing lift motor base throttle toward `vtol_transition_lift_min_percent`, but it does not replace careful throttle management.

When MC altitude hold is active, `nav_mc_manual_climb_rate` still limits the climb/descent rate requested by pilot throttle input. This can help prevent an accidental large manual climb command from carrying too much vertical lift into MC -> FW transition. In pure manual throttle modes, use pilot technique and transition tuning instead: start MC -> FW near hover throttle, avoid commanding a strong vertical climb into transition, tune `vtol_transition_lift_min_percent`, and choose a `mixer_vtol_transition_scale_ramp_time_ms` that gives the aircraft enough time to transfer lift from the rotors to the wing.

### Pusher configuration example

For a pusher VTOL, the preferred smooth setup is:

- In the FW profile, configure the pusher as a normal positive-throttle motor.
- In the MC profile, reserve the same motor index with a placeholder rule if that motor is not used in MC flight.
- Use `throttle = -1.000`, `roll = 0`, `pitch = 0`, `yaw = 0` for the placeholder if Configurator removes zero-throttle motor rules.

Example shape:

```
# MC profile: reserve motor 5 as a placeholder
mixer_profile 2
mmix 4 -1.000 0.000 0.000 0.000

# FW profile: motor 5 is the real forward motor
mixer_profile 1
mmix 4  1.000 0.000 0.000 0.000
```

What happens with dynamic scaling ON:

- MC -> FW: motor 5 starts from idle and smoothly reaches the requested FW throttle over `mixer_vtol_transition_scale_ramp_time_ms`.
- FW -> MC: motor 5 smoothly moves back to idle over `mixer_vtol_transition_scale_ramp_time_ms`.
- If motor 5 is not used by the destination profile after the switch, INAV keeps moving it toward idle instead of stopping it in one step.

The older helper rule still works:

```
mmix 4 -1.200 0.000 0.000 0.000
```

That older style spins the pusher at a fixed helper power only while `MIXER TRANSITION` is active. It can still be useful for legacy setups, but it is not the recommended setup for the smooth auto-transition controller.

### Tilt servo configuration example

Tilt servos commonly use:

- `INPUT_MAX` (`29`) as a fixed offset
- `INPUT_MIXER_TRANSITION` (`38`) as the transition movement
- `INPUT_STABILIZED_YAW` (`2`) for tricopter/tiltmotor yaw correction

Example based on a tricopter/tiltmotor style setup:

```
mixer_profile 2
set platform_type = TRICOPTER

smix reset
smix 0 4 2  -50 0 -1   # yaw correction on servo 4
smix 1 5 2  -50 0 -1   # yaw correction on servo 5
smix 2 4 29  87 0 -1   # fixed tilt offset on servo 4
smix 3 5 29 -87 0 -1   # fixed tilt offset on servo 5
smix 4 4 38 -45 0 -1   # transition tilt movement on servo 4
smix 5 5 38  45 0 -1   # transition tilt movement on servo 5
```

Behavior:

- `INPUT_MAX` stays constant.
- With dynamic scaling OFF, `INPUT_MIXER_TRANSITION` keeps the older fixed transition value while transition mode is active.
- With dynamic scaling ON, `INPUT_MIXER_TRANSITION` moves from `0` to `500` over `mixer_vtol_transition_scale_ramp_time_ms`.
- During FW -> MC, the value moves back from `500` toward `0` over `mixer_vtol_transition_scale_ramp_time_ms`.
- During MC -> FW, `INPUT_MIXER_TRANSITION` must not move backwards when the FW profile is selected.
- During FW -> MC, it must also continue smoothly if the transition is aborted or reversed.
- If the destination profile does not own the same tilt servo output, INAV keeps the current servo output and moves it toward the destination output instead of briefly jumping through a middle/default position.

If the front tilt servos use `INPUT_MIXER_TRANSITION` only in the MC profile, INAV can preview only the static transition movement during FW -> MC. This is useful when the FW profile has no tilt-servo rules, but the MC profile defines the physical tilt positions. The preview is intentionally limited: INAV uses the target profile's `INPUT_MIXER_TRANSITION` rule and any `INPUT_MAX` fixed offset for that same servo output. It does not apply target yaw correction, roll/pitch correction, or other stabilised corrections until the MC profile is active.

`INPUT_MIXER_TRANSITION + INPUT_MAX` in this context means INAV adds the target transition movement and the target fixed offset if both rules exist. A servo can have both rules, or only the transition rule. A `MAX` rule alone is not enough to identify a transition servo, because many normal servos use fixed offsets.

For tilt-rotor aircraft with a tail lift motor, this matters because target MC lift can be introduced before the final MC profile switch when dynamic scaling is ON. If the front motors are still held in FW tilt position, too much early tail motor power can push the tail up and the nose down. Typical tuning options are:

- Increase `mixer_vtol_transition_scale_ramp_time_ms` so target MC lift returns more slowly.
- Lower `vtol_transition_lift_min_percent` so FW -> MC starts with less target lift, then test carefully for tail drop.
- Keep `mixer_switch_trans_timer` long enough for the aircraft to slow down and for the mechanical tilt movement to be in a safe range before the profile switch.

Example:

- MC tilt position: `90 degrees`
- transition tilt position from source 38: `45 degrees`
- FW profile final position: `0 degrees`
- `mixer_vtol_transition_scale_ramp_time_ms = 1200`

Expected movement:

- The servo moves from `90` toward `45` over about `1.2s`.
- If the profile switch then changes the final target from `45` to `0`, the servo continues from its current output and moves toward `0` over a fresh `1.2s`.

### Optional fixed-wing control preview on MC profile

If your aircraft has control surfaces that should start helping before the profile switch, add `INPUT_AUTOTRANSITION_TARGET_STABILIZED_*` rules in the MC mixer profile.

Useful inputs:

- `INPUT_AUTOTRANSITION_TARGET_STABILIZED_ROLL` (`61`)
- `INPUT_AUTOTRANSITION_TARGET_STABILIZED_PITCH` (`62`)
- `INPUT_AUTOTRANSITION_TARGET_STABILIZED_YAW` (`63`)
- positive-only and negative-only variants `64..69`

During MC -> FW, these rules let the MC profile apply a preview of the target fixed-wing stabilisation. The preview uses the target fixed-wing PID bank, rates, angle limits, heading-hold limits, and turn-assist gains. During FW -> MC, the same MC profile rules mark which FW servo outputs should reduce their fixed-wing correction while MC motor control comes back.

If you do not configure these rules, pusher and tilt transition can still work. This preview is optional and mainly helps aircraft where control surfaces should start contributing before the final profile switch.

## 3. Automated mission transition (fully autonomous flight)

Mission transition lets a waypoint request MC or FW mode. The mission pauses while INAV performs the transition, then resumes after the transition completes.

### Required setup

Enable navigation-requested profile changes in profiles where NAV is allowed to change mode:

```
mixer_profile 1
set mixer_automated_switch = ON

mixer_profile 2
set mixer_automated_switch = ON
save
```

Enable the waypoint USER flag that will select the VTOL mode:

```
set nav_vtol_mission_transition_user_action = USER1
set nav_vtol_mission_transition_min_altitude_cm = 1200
set nav_vtol_transition_retry_on_airspeed_timeout = ON
set nav_vtol_transition_fail_action_mc_to_fw = POSH
set nav_vtol_transition_fail_action_fw_to_mc = LOITER
save
```

How waypoint USER selection works:

- selected USER bit clear (`0`) means target MC profile
- selected USER bit set (`1`) means target FW profile
- every navigable waypoint should intentionally set or clear that USER bit
- if the aircraft is already in the requested profile, INAV continues without starting a transition

The USER bit selects the platform mode required at that waypoint. It does not start or stop the mission itself. The WP mode still controls mission activation. A transition request is processed only after the aircraft reaches that waypoint and the position, altitude, and transition safety conditions allow it.

### Recommended mission start: climb in MC, then transition

For initial setup and normal autonomous VTOL missions, the recommended layout separates the MC climb from the transition request:

- WP1: place it near or directly above the takeoff area, set the required safe altitude, and leave USER1 clear (`0`)
- WP2: place it at the same altitude, either at the same location or slightly ahead in the intended departure direction, and set USER1 to `1`
- WP3: place it well ahead on the first fixed-wing leg and keep USER1 set to `1`

The resulting sequence is:

1. The mission starts while the aircraft is in MC.
2. INAV flies and climbs to WP1 in MC without requesting a transition.
3. After WP1 is accepted, the mission proceeds to WP2.
4. When WP2 is accepted, INAV starts MC -> FW on the actual heading, not the bearing to WP3.
5. After the target FW profile is reached, the mission continues toward WP3 in FW.

This layout is recommended because the climb and transition are two explicit mission steps. It is easier to verify that the aircraft reached a safe altitude in MC before acceleration begins, and WP3 provides a clear fixed-wing departure direction. WP1 and WP2 may share the same coordinates when no horizontal MC segment is required, but both must use a safe transition altitude.

### Compact alternative: transition at WP1

The first waypoint can request FW directly. This is the simplest layout when the required sequence is vertical MC takeoff, climb to a safe altitude, and immediate MC -> FW transition:

- WP1: place it near or directly above the takeoff area, set a safe transition altitude, and set USER1 to `1`
- WP2: place it well ahead in the intended fixed-wing departure direction and keep USER1 set to `1`
- following fixed-wing waypoints: keep USER1 set to `1`

The resulting sequence is:

1. The mission starts while the aircraft is in MC.
2. INAV flies and climbs to WP1 in MC.
3. After WP1 is accepted and the transition altitude conditions are satisfied, INAV starts MC -> FW.
4. After the target FW profile is reached, WP1 is complete and the mission continues toward WP2 in FW.

This does not require a separate USER1=`0` waypoint unless the aircraft must perform an MC action before transitioning. It is a valid compact alternative, but the separate WP1=`0`, WP2=`1` layout above is recommended for first tests and when an explicit MC climb stage is preferred. WP1 should normally be close to the takeoff position. If WP1 is tens or hundreds of metres away, the aircraft will travel to it in MC and will not begin MC -> FW when the mission switch is first activated.

Use `nav_wp_enforce_altitude` together with `nav_vtol_mission_transition_min_altitude_cm` so a WP1 located directly above the aircraft cannot be accepted while it is still too low. For example:

```
set nav_wp_enforce_altitude = 100
set nav_vtol_mission_transition_min_altitude_cm = 1200
save
```

In this example, WP1 must be within about `1m` of its requested altitude and the aircraft must be at least `12m` above the navigation altitude reference before MC -> FW can start.

During mission or RTH MC -> FW, INAV holds the actual heading at the start of
acceleration, with or without weathervaning. ANGLE and altitude control remain
active. Neither the wind controller nor the next waypoint steers the aircraft
during this run. XY position control is off. Plan clearance **ahead of the
aircraft**: if WP3 is 180 degrees behind, the turn starts in FW, not in MC.
The first mission attempt does not require a stop. Manual transitions, including
those requested through `vtol_autotransition_always`, retain pilot yaw and the
separately selected HEADING HOLD behaviour. They do not enter NAV retry.

During automatic MC -> FW acceleration for a mission or RTH, the controller
checks the motor range needed for roll, pitch and the current FW mixer preview.
If returning to the departure heading would saturate the mix, it reduces the
automatic yaw rate request for that control cycle. The heading target stays
fixed. With enough motor range, heading hold runs normally.

The rate controller keeps its gyro feedback and integrator history, including
across an interrupted departure. Motor saturation can still occur when braking
a rotation or when roll and pitch alone need the available range. The limiter
does not apply during braking, wind alignment, XY release, FW -> MC, manual
transitions or yaw overrides. Tailsitters and reversible motor configurations
retain their existing behaviour. There is no new setting.

A waypoint whose configured USER bit requests a different MC/FW platform does not
anticipate a turn onto the following leg. This prevents the FW FLY_BY/FLY_INTO
planner from declaring that transition point reached ahead of the normal waypoint
arrival check. Ordinary same-platform waypoints retain the configured FW turn mode;
the transition altitude checks and post-transition waypoint advancement still apply.
If an explicit waypoint jump selects such a point during an existing FLY_INTO
approach S-turn, the old preliminary arc is released into the normal bank-slewed
capture of the current leg. Its stale pickup cannot mark the new point reached.
The normal radius and passed-waypoint checks still apply; this is not a guarantee
of crossing the exact waypoint coordinates or stopping there during transition.

### Holding in MC before MC -> FW

If the aircraft must reach a location, remain there in MC with `HOLD_TIME`, and only then transition to FW, use two waypoint actions:

- WP1: `HOLD_TIME`, USER1 clear (`0`), at the required MC hold position and altitude
- WP2: ordinary `WAYPOINT`, USER1 set (`1`), at the same location or slightly ahead in the intended departure direction
- WP3: USER1 set (`1`), well ahead on the first fixed-wing leg

WP1 explicitly requires MC while the hold action is running. WP2 explicitly requests FW after that hold has completed. Two actions are necessary because one USER bit describes one target platform for one waypoint; a single waypoint cannot unambiguously mean both "arrive and hold in MC" and "depart in FW". Keeping those operations separate also avoids hidden timing rules when waypoints are close together or the transition needs more time than expected.

### Complete mission example

- WP1: USER1 not set, climb in MC near the takeoff area
- WP2: USER1 set, request MC -> FW transition
- WP3: USER1 set, continue fixed-wing navigation
- waypoint before `HOLD_TIME` or `LAND`: USER1 not set, request FW -> MC
- `HOLD_TIME` or `LAND`: USER1 not set, perform the action in MC
- waypoint after an MC hold: USER1 set only if another MC -> FW transition is required

For MC -> FW mission transition, INAV uses a straight acceleration segment. It does not try to loiter to build airspeed. Normal waypoint advancement is paused until the transition is finished.

To interrupt and reselect WP during a transition, the controller must process at least one RC update with WP off. The first such update counts even while the transition still controls navigation. Reselecting WP follows `nav_wp_mission_restart`. Holding WP throughout an explicit RTH request cannot restart the mission by itself. The usual fallback to RTH still applies when the mission is invalid.

For either direction, a successful transition requested by an ordinary `WAYPOINT` finishes that waypoint and proceeds directly to the next one. This avoids an unwanted return to a point that the aircraft already reached before transition. For example, if MC -> FW starts at a `120m` waypoint and the aircraft temporarily climbs to `127m` or descends to `116m` while accelerating, INAV continues toward the next waypoint instead of commanding a high-speed turn back to the transition point.

- Waypoint acceptance is recorded when the transition starts. At that moment the normal horizontal waypoint test, `nav_wp_enforce_altitude`, and the mission transition minimum altitude must already allow the transition.
- Once recorded, temporary altitude movement during the transition does not cancel that acceptance. The next waypoint takes responsibility for the following altitude target.
- The last accepted waypoint finishes the selected mission, even when the transition still displays ALTHOLD. A retry must pass the minimum altitude check again.
- The waypoint advances after the requested target profile is reached. Motor and servo outputs may still be completing their configured smooth movement.
- It applies to ordinary `WAYPOINT` actions in both MC -> FW and FW -> MC directions.
- `HOLD_TIME` and `LAND` actions always keep their requested behavior.
- Abort or an ultimately failed retry that leaves the aircraft in the original profile does not mark the waypoint complete. A configured `FORCE_SWITCH` may advance an already accepted ordinary waypoint only when the requested target profile was actually activated.

### Altitude settings that matter in missions

`nav_vtol_mission_transition_min_altitude_cm`

- Current purpose: minimum altitude before a mission-requested VTOL transition may start.
- New transition use: prevents a mission from starting MC -> FW too low.
- `0` disables this gate.

Example:

- `nav_vtol_mission_transition_min_altitude_cm = 1200`
- Mission MC -> FW transition waits until current altitude is at least `12m` above the navigation reference.

`nav_wp_enforce_altitude`

- Existing purpose: controls whether a waypoint is considered reached only by horizontal distance, or also by altitude.
- New VTOL mission use: helps prevent the aircraft from accepting a transition waypoint horizontally while still far below the requested waypoint altitude.

Examples:

- `nav_wp_enforce_altitude = 0`: waypoint can be accepted by horizontal radius even if altitude is still not reached. This is faster, but can be risky for VTOL transition missions.
- Example with `nav_wp_enforce_altitude = 0`: if WP1 is directly above home at `120m`, the aircraft can be inside the horizontal waypoint radius immediately after takeoff. The waypoint may be accepted before the aircraft climbs to `120m`, so the mission can continue to the next action too early.
- `nav_wp_enforce_altitude = 100`: waypoint must be within about `1m` of the target altitude before it is considered reached.
- `nav_wp_enforce_altitude = 300`: waypoint must be within about `3m`; this is more relaxed and can be useful when altitude estimates are noisy.

`nav_wp_radius`

- Existing purpose: horizontal radius used to decide whether a normal waypoint has been reached.
- VTOL mission impact: if this is very large, a waypoint can be accepted early. Use `nav_wp_enforce_altitude` and `nav_vtol_mission_transition_min_altitude_cm` to avoid starting a transition before the aircraft is high enough.
- Landing safety use: VTOL MC landing settle uses a stricter internal landing capture radius based on `min(nav_wp_radius, 100cm)`.

Examples:

- `nav_wp_radius = 200`: waypoint accepted within `2m` horizontally.
- `nav_wp_radius = 1000`: waypoint accepted within `10m`; useful for fast FW navigation, but too loose by itself for deciding that a VTOL has settled at a landing point.

### Mission transition failure behavior

If transition cannot start because of temporary runtime conditions, INAV waits instead of immediately failing the mission. Temporary conditions include sensor calibration still in progress, navigation position temporarily unusable, heading temporarily unusable, or another transition already active.

Hard safety/configuration problems are treated as errors or use the configured fail action where applicable. Examples include disarmed state, failsafe, missing mixer-profile mode setup, or no valid profile switch path.

MC -> FW fail action:

- `IDLE`: stop mission navigation and leave the pilot to recover
- `POSH`: enter position hold if possible
- `RTH`: return to home
- `EMERGENCY_LANDING`: start emergency landing behavior

FW -> MC fail action:

- `IDLE`: stop mission navigation and leave the pilot to recover
- `LOITER`: loiter in fixed-wing if possible
- `RTH`: return to home
- `EMERGENCY_LANDING`: start emergency landing behavior
- `FORCE_SWITCH`: force the target mixer switch even though the normal transition condition failed

Use `FORCE_SWITCH` only when you have tested the airframe carefully. It is intended as a last-resort choice for setups where staying in FW is more dangerous than switching.

### MC departure, retry and failsafe

These procedures apply to supported autonomous VTOL pairs, not the manual-only
tailsitter transition. Switched and failsafe RTH can both fly **MC -> FW -> MC**
when the profiles permit automated switching and landing is allowed. At HEAD_HOME,
the outbound switch requires more than three FW loiter radii to the selected Home
or SafeHome. For example, with a 75 m radius a return from 800 m can use FW;
one from 200 m stays in MC. A fresh, confirmed MC direction from the RTH climb
can be aligned before departure. No direction means no wait for wind. Near Home
the normal FW approach predictor and MC landing capture take over. Neither a
landing capture nor low-speed protection should send the aircraft back into FW.

`nav_vtol_transition_retry_on_airspeed_timeout = ON` allows **one** further
attempt after a mission or RTH airspeed timeout while still in MC. A zero
`mixer_vtol_transition_airspeed_timeout_ms` disables the timeout. A timer-based
switch is not a timeout. Usable airspeed is required at retry entry and again
before restarting. The existing switch criteria apply to the second run.

- **Weathervaning OFF:** scan 360 degrees in 20-degree steps, align to the best
  measured airspeed heading, then retry. The scan and alignment share 45 s.
- **ON:** brake and settle in MC. Observe compensation without commanding a turn.
  If there is no direction and sustained saturation meets the release conditions
  below, briefly release XY once. **Recapture XY and settle before turning**.
  A confirmed direction permits rate-limited alignment. In calm air a stable
  aircraft can retry on its actual heading without a scan. Instability interrupts
  alignment and requires settling again. Final alignment requires actual yaw
  within 5 degrees and a settled aircraft. The recovery budget is 45 s plus
  nominal turn time at the allowed rate, capped at 90 s total, not per interruption.

An accepted mode change cancels the previous procedure without its failure
action. Ignored switch requests do not cancel it. A missed retry or exhausted
budget uses `nav_vtol_transition_fail_action_mc_to_fw`. RTH fallback in MC
inhibits further automatic departures for this return, not for the next one.
Forced RTH does not hand a failed MC departure to an absent pilot via IDLE or
POSH. It continues in MC unless emergency landing was selected. Failsafe RTH
can observe wind and align, but **never** initiates experimental XY release.

Before a new acceleration run, both wind recovery and the heading scan check
the current departure conditions again.

- A mission below `nav_vtol_mission_transition_min_altitude_cm` uses the configured
  MC → FW failure action. Zero disables this minimum. The controller does not
  chase the original waypoint to regain altitude.
- RTH within three FW loiter radii of Home or SafeHome continues in MC. This
  check also applies after alignment before the first acceleration.
- During MC departure, loss of heading or altitude, or expiry of the configured
  position timeout, triggers emergency landing. A brief position dropout
  delays a retry while navigation waits for a usable estimate.

After an unsuccessful MC → FW procedure, holding the same WP or RTH switch
does not restart the procedure or cancel the selected IDLE, POSH or emergency
landing action. A forced RTH also respects the selected emergency landing.
Releasing the switch and selecting RTH again starts a new request.

## 4. Adding VTOL stabilisation

A VTOL in MC mode is not always equivalent to a normal multicopter. Large wings can still create lift and drag while the aircraft is braking, yawing, descending, or correcting altitude. That can turn normal MC commands into unexpected climb, sink, roll, pitch, or yaw coupling.

The VTOL MC protection feature is disabled by default:

```
set vtol_mc_protection_mode = OFF
```

This means the optional navigation and command-shaping protection is disabled:

- normal multicopters do not change
- fixed-wing mode does not change
- VTOL NAV capture, throttle reserve, landing settle, bailout, and ANGLE/HORIZON command shaping do not run

The independent VTOL MC touchdown confirmation remains active even with this setting OFF. It prevents the general landing detector from treating a calm airborne VTOL as landed.

### Protection modes

`vtol_mc_protection_mode = OFF`

- No VTOL NAV capture, throttle reserve, landing settle, bailout, or command shaping.
- The independent VTOL MC touchdown confirmation remains active.

`vtol_mc_protection_mode = NAV`

- Adds VTOL MC protections during navigation and automatic-throttle operation.
- Applies only when INAV detects an active multicopter-like profile and another configured profile is fixed-wing-like.
- Does not affect fixed-wing flight.
- Does not affect normal non-VTOL multicopters.

With `NAV`, INAV can:

- reserve throttle range for attitude stabilisation before altitude controller anti-windup limits are applied
- keep hover throttle inside the safe range, shrinking the reserve if necessary
- let the existing MC position controller reduce horizontal speed before fully locking the final position-hold point
- relax altitude target capture while the aircraft is bleeding speed or transitioning in MC
- require a more stable landing condition before starting/describing landing as complete
- use a conservative recovery path if attitude becomes excessive during automatic-throttle VTOL MC navigation

`vtol_mc_protection_mode = NAV_AND_STABILIZED`

- Includes everything from `NAV`.
- Also shapes pilot roll, pitch, and yaw commands in ANGLE and HORIZON mode when the aircraft is armed, in VTOL MC mode, not fixed-wing, velocity estimate is trusted, and horizontal speed is high enough.
- This is the mode to use when large wings make manual ANGLE/HORIZON MC flight feel too aggressive at forward speed.

### Roll, pitch, and yaw command shaping

The amount of shaping changes continuously with horizontal speed:

- below about `300 cm/s`, commands are unchanged
- between about `300 cm/s` and `800 cm/s`, commands are gradually reduced
- above about `800 cm/s`, commands are limited to about 50% of the original command

Example:

- At `250 cm/s`, yaw/roll/pitch stick response is normal.
- At `550 cm/s`, the same stick movement commands a smaller rate/angle than usual.
- At `900 cm/s`, the same stick movement commands about half of the normal response.

This is intended to reduce wing-driven surprises during fast MC-mode flight, not to make the aircraft unresponsive. If velocity estimate is not trusted, this shaping is not applied.

### Throttle reserve for attitude authority

`vtol_mc_thr_reserve_percent`

- Current purpose: reserves throttle range so altitude control cannot consume all motor authority.
- Applies when VTOL MC protection is active.
- The reserve is applied before altitude controller anti-windup bounds, not only as a final output clamp.
- Hover throttle is kept inside the safe range. If the configured reserve would exclude hover throttle, INAV shrinks the reserve and sets a debug flag.

The safe range describes collective throttle **after** compensation for aircraft tilt, before individual motor attitude corrections. The altitude PID uses the corresponding limits before compensation, so its anti-windup does not request unavailable headroom. A final upper limit also covers attitude changes between navigation updates. Recovery aims toward the protected hover throttle without multiplying that hover target by the tilt compensation again. This does not guarantee recovery from an inverted attitude or a failed motor.

The final guard does not raise low throttle: the landing confirmation probe can still reduce lift below the normal reserve floor. These changes apply only while enabled VTOL MC protection and automatic altitude control own throttle, not to manual throttle, fixed-wing flight or protection OFF. `VTOL_MC_PROTECT` debug channel 3 reports the protected collective command after tilt compensation; later power limiting and per-motor mixing can still change the motor outputs.

Example:

- `nav_mc_hover_thr = 1500`
- `vtol_mc_thr_reserve_percent = 15`
- altitude control is not allowed to command all the way to minimum throttle, because very low base throttle can leave roll, pitch, and yaw corrections with little effective motor authority
- altitude control is not allowed to command all the way to maximum throttle, because saturated motors have no upward headroom left for attitude correction
- roll, pitch, and yaw still have headroom for correction

If `vtol_mc_thr_reserve_percent = 0`, the throttle range is not narrowed, but the other enabled VTOL MC protections can still run.

### Altitude tolerance while braking or transitioning

During VTOL MC braking, wing lift can make the aircraft climb even when the pilot or NAV only intended to slow down. If altitude hold reacts too aggressively, it can reduce throttle too far, then later command too much throttle, leaving less room for attitude stabilisation.

With VTOL MC protection enabled, INAV is more tolerant while the aircraft is still settling:

- NAV capture lets the existing MC position controller reduce velocity first instead of immediately forcing a hard final hold point.
- Soft altitude capture follows current altitude more gently while horizontal speed is being reduced.
- During auto transition while the active side is MC, the same protection can reduce altitude-control aggression.
- Once the aircraft is stable, normal altitude/position behavior resumes.

This is meant to cover the case where the wings affect MC behavior during braking, yawing, and transition.

## 5. Landing detection setup

Landing detection is safety-critical for VTOL. A large VTOL wing can make the aircraft bounce in ground effect, and barometric altitude alone cannot prove that the aircraft is on the ground.

The new VTOL MC landing logic keeps the normal INAV landing detector, but adds extra checks before VTOL MC can report `LANDING_DETECTED`.

### Basic landing settings

`nav_rth_allow_landing`

- Existing purpose: controls whether RTH is allowed to land.
- Values are `NEVER`, `ALWAYS`, and `FS_ONLY`.
- If landing is not allowed, RTH will not intentionally descend to land.

`nav_disarm_on_landing`

- Existing purpose: allows automatic disarm after landing detection.
- If OFF, landing may be detected but the FC will not automatically disarm because of landing.

`nav_auto_disarm_delay`

- Existing purpose: delay after landing detection before automatic disarm.
- VTOL MC use: delay still applies, but VTOL MC must first pass its additional landing confirmation checks.

`nav_land_detect_sensitivity`

- Existing purpose: scales the generic landing detector velocity and gyro thresholds.
- At default `5`, MC landing detection uses about `100 cm/s` horizontal speed, `100 cm/s` vertical speed, and `4 deg/s` average pitch/roll gyro threshold.
- Higher values make detection easier and earlier, but increase false-detect risk.
- VTOL MC use: this setting can create a landing candidate, but it cannot bypass VTOL MC vertical-speed and throttle-probe confirmation.

Examples:

- `nav_land_detect_sensitivity = 5`: conservative default.
- `nav_land_detect_sensitivity = 7`: detects more easily, useful if the craft bounces on touchdown, but test carefully.
- `nav_land_detect_sensitivity = 10`: much more relaxed; not recommended for initial VTOL testing because it can create landing candidates while still airborne.

`nav_landing_bump_detection`

- Existing purpose: allows a touchdown acceleration bump to become a landing candidate.
- VTOL MC use: a bump is not an immediate disarm shortcut. Trusted high AGL blocks it, and accepted candidates must still pass throttle-probe confirmation.

### Descent speed and final landing behavior

`nav_land_maxalt_vspd`

- Existing purpose: requested vertical descent speed above `nav_land_slowdown_maxalt` during RTH landing.

`nav_land_minalt_vspd`

- Existing purpose: requested vertical descent speed under `nav_land_slowdown_minalt` during RTH landing.
- VTOL MC use: also provides the conservative vertical-speed reference for final landing settle checks, capped internally so it cannot become too loose.
- This is used because it represents the descent speed you already consider acceptable near the ground.

`nav_land_slowdown_maxalt`

- Existing purpose: altitude where RTH landing starts slowing from `nav_land_maxalt_vspd` toward `nav_land_minalt_vspd`.

`nav_land_slowdown_minalt`

- Existing purpose: altitude where RTH landing should already be using `nav_land_minalt_vspd`.

Examples:

- `nav_land_minalt_vspd = 50`: final descent target is `0.5 m/s`; VTOL final landing checks stay conservative.
- `nav_land_minalt_vspd = 100`: final descent target is `1.0 m/s`; VTOL final landing checks allow a faster near-ground descent, but remain internally capped.
- `nav_land_maxalt_vspd = 200`: descent above the slowdown window can be `2.0 m/s`.
- `nav_land_slowdown_maxalt = 2000` and `nav_land_slowdown_minalt = 500`: descent slows between `20m` and `5m` above the landing reference.

### VTOL MC throttle-probe confirmation

VTOL MC landing candidates must pass an additional touchdown confirmation.

In plain language:

- INAV sees a possible landing.
- Instead of immediately reporting landed, it gently reduces lift throttle for a short confirmation window.
- If the aircraft starts falling away, AGL drops, low-G/unloading is detected, or vertical speed changes toward a stronger descent, the landing candidate is rejected.
- If that small throttle reduction does not produce airborne-response evidence during the confirmation window, landing can be reported.

This avoids a common false positive: the aircraft is still high in the air, vertical speed is temporarily low, and gyro rates are calm, so the generic detector thinks it might be landed. A real airborne VTOL should react to a small lift-throttle reduction; a landed aircraft should not fall away like an airborne one.

The confirmation is not meant to reject every bounce, rocking motion, or pitch/roll wobble by itself. A VTOL can bounce in ground effect shortly before real touchdown. The important question for this check is whether reducing lift throttle causes the aircraft to continue descending like it is still flying. If it does, INAV rejects the candidate and waits for another landing opportunity.

The confirmation does not rely on barometric altitude as proof of AGL. If a trusted surface/AGL sensor is available, it is used as an additional safety input. Without trusted AGL, vertical motion and acceleration are more important than baro altitude.

The active throttle reduction is available when INAV owns throttle, such as NAV/RTH/WP landing or another automatic-throttle state. In ANGLE, HORIZON, or another manual-throttle mode, INAV does not change the pilot's throttle just to test for landing. Without trusted AGL, a passive timeout in those modes is therefore not accepted as proof of touchdown; automatic disarm waits instead of risking a false landing report in the air.

`nav_mc_hover_thr` matters here, but the probe does not assume that landing throttle is equal to hover throttle. It starts from the current adjusted throttle at the moment of the landing candidate, which during descent may already be below `nav_mc_hover_thr`. `nav_mc_hover_thr` is used to size a small bounded throttle reduction relative to idle/hover range. If the current landing throttle is already below that probe limit, INAV does not raise it just to run the probe. Tune hover throttle before relying on automatic VTOL landing because it still affects throttle reserve and the probe reduction size.

### Landing settle before descent

VTOL MC landing should not start descent just because the aircraft briefly touches a large waypoint radius.

For VTOL MC landing settle:

- INAV uses a tighter landing capture radius based on `min(nav_wp_radius, 100cm)`.
- Horizontal speed must be low.
- Vertical speed must be low when a vertical estimate is available.
- Roll/pitch attitude must be within a safe range.
- Conditions must stay stable long enough before landing descent/landing detection is allowed to proceed.

Examples:

- `nav_wp_radius = 500`: normal waypoint acceptance is `5m`, but VTOL landing settle uses `1m`.
- `nav_wp_radius = 80`: VTOL landing settle uses `80cm`.
- `nav_wp_radius = 1500`: normal waypoint acceptance is `15m`, but VTOL landing settle still uses `1m`.

This lets fixed-wing missions keep a larger waypoint radius while preventing VTOL landing from starting just because the aircraft briefly crossed a loose radius.

### Practical landing setup

Conservative starting point:

```
set nav_rth_allow_landing = ALWAYS
set nav_disarm_on_landing = ON
set nav_auto_disarm_delay = 1000
set nav_land_detect_sensitivity = 5
set nav_landing_bump_detection = ON
set nav_land_minalt_vspd = 50
set nav_land_maxalt_vspd = 150
set nav_land_slowdown_maxalt = 2000
set nav_land_slowdown_minalt = 500
set vtol_mc_protection_mode = NAV
save
```

If the aircraft bounces on landing:

- Do not immediately raise `nav_land_detect_sensitivity` a lot.
- First reduce final descent energy: lower `nav_land_minalt_vspd` if possible, tune hover throttle, and verify `nav_mc_hover_thr`.
- Keep `nav_landing_bump_detection = ON` so a real touchdown bump can help create a candidate.
- Increase `nav_land_detect_sensitivity` only in small steps, and verify with blackbox logs.

## Debugging and setting scope

Useful debug modes:

- `set debug_mode = VTOL_TRANSITION`: transition phase, transition direction, progress, motor scaling, servo transition progress, and profile-switch smoothing state.
- `set debug_mode = VTOL_MC_PROTECT`: VTOL MC protection flags, safe throttle min/max, protected throttle, speed, attitude, and command-shaping/settle progress.
- `set debug_mode = VTOL_WEATHERVANE`: passive candidates with `vtol_weathervane = OFF`, or active controller status with it ON. Selecting a debug mode never enables control.
- `set debug_mode = LANDING`: normal landing detector path and landing candidate state.

### Weathervaning diagnostics (no automatic yaw control)

Keep `vtol_weathervane = OFF`, select `debug_mode = VTOL_WEATHERVANE` and record Blackbox. No other setting is
needed. After upgrading from a build predating the `next-10.1` merge, select this
mode again by name and save: upstream `I2C` occupies its former numeric slot
in the standalone VTOL branch. In the PL branch, `MARKER_GUIDANCE` moves instead;
re-select that mode by name when recording PL diagnostics.
`VTOL_TRANSITION` and `VTOL_MC_PROTECT` keep their existing IDs.
This observer requires a build with `USE_AUTO_TRANSITION`; it is not
available on small-flash builds without that feature. Before flight, check task
load and unchanged outputs on the bench with diagnostics off/on. Hardware timing
has not been validated by the host tests. This mode does not modify heading targets, motor/servo commands, PID
integrators, throttle, the wind estimator or virtual airspeed. It does not enable
weathervaning on ordinary copters. The existing transition, capture and retained
heading behaviour remains unchanged when `vtol_weathervane = OFF`.

### Experimental active VTOL weathervaning

This is opt-in flight control, **not flight-validated by the unit tests**. Start
with propellers removed and verify heading ownership, signs and cancellation.
Only then consider controlled flight testing with a familiar manual bailout.
Do not enable it for a first tailsitter transition test. The first implementation
targets a conventional 4+1 (vertical MC thrust) and a tailsitter using INAV's
standard `tailsitter_orientation_offset`. Unusual wing geometry, hover trim or
asymmetric propwash can cause persistent tilt unrelated to ambient wind.

```text
set vtol_weathervane = ON
set vtol_weathervane_rate = 5
set vtol_weathervane_deadband = 1
set debug_mode = VTOL_WEATHERVANE
save
```

These are experimental starting defaults, not proven safe values for all
airframes. `vtol_weathervane` defaults to OFF. The independent parameter group
does not reset existing mixer, system, PID or navigation settings on upgrade.
The earlier experimental `vtol_weathervane_gain` setting has been removed. This
parameter group's version is bumped: upgrading from that experimental layout
resets only the weathervane settings to their defaults, including OFF.

There are just two tuning settings:

- `vtol_weathervane_rate`: maximum heading-target movement (1-90 deg/s, default 5) for both initial wind alignment and continued assistance, also
  bounded by `heading_hold_rate_limit`. It does not increase yaw torque or PID gains.
- `vtol_weathervane_deadband`: minimum **navigation-requested tilt in degrees**,
  not measured yaw error, actual bank angle or equivalent acceleration. One filtered
  degree beyond this threshold requests one degree/s of heading-target movement.
  For example, 3 degrees of filtered roll with a 1-degree deadband requests 2 deg/s
  on a 4+1, capped by the rate setting. The same tilt threshold avoids ambiguous
  tailsitter side changes caused by small lateral corrections.

Use `vtol_weathervane = OFF` to disable the active policy and restore passive
diagnostics. No `vtol_weathervane_min_accel_cm_s2` setting is used.

The controller works in POSH, RTH (Home or SafeHome), and waypoint missions,
including MC-only missions without a previous FW flight or a wind estimate.
It requires the same MC/FW profile pairing used to recognize VTOL MC protection;
it is independent of whether that protection is enabled. Ordinary single-profile
copters, FW flight, ANGLE alone, ACRO and cruise/course hold are excluded.

**ANGLE with ALTHOLD:** there is no automatic XY hold. At low speed with
centred sticks only a corroborated change of velocity can steer yaw, never
the pilot's roll/pitch command. Constant drift alone is insufficient. Roll or
pitch input suspends assistance until fresh confirmation. Yaw input cancels
it for this mode session. Explicit HEADING HOLD takes priority. Moving the
altitude stick does not itself cancel the observer. No assistance is applied
in the altitude-only mode displayed during an actual mixer transition.

The tilt follower on a 4+1 or tiltrotor uses navigation roll compensation to reduce
sideways lean. A purely longitudinal load is invisible to this follower alone.
For a tailsitter, physical nose is MC Z and wing
plane is MC Y-Z. Pitch compensation drives yaw to reduce wing-normal lean; the
sign of significant roll selects the nearer side. Around zero roll the previous
side is retained; with no prior side, right-side flow is the deterministic tie
choice. This aims to let airflow pass approximately **in the wing plane**. It is
not a compass bearing measurement, and does not rotate the aligned MC frame again.

When available, the existing FW wind snapshot seeds the post-transition direction.
STOP keeps its original heading and ALIGN remains owned by the existing capture
controller. With active weathervaning enabled, that wind alignment also uses the
configured slew cap and the tailsitter wing-plane geometry. On handoff its last
heading command is preserved, but braking/capture tilt is cleared. Transition and
output recovery also clear the tilt filter. Weathervaning neither switches profiles
nor completes/skips a WP.

Without capture, the controller starts at actual heading. Limited navigation
roll/pitch demands pass through a causal 500 ms PT1 filter. Entering the deadband
stops that axis immediately; reversal clears its old filter sign and builds the
new response smoothly. This follower can respond to navigation maneuvers, not only wind.

**Local direction.** At low speed, subtract measured horizontal acceleration
from the acceleration implied by actual tilt and vertical acceleration. Compare
the result in North/East axes against the change in INS velocity over the same
500 ms window. These estimates share sensors; agreement does not prove wind.
Require two consistent windows, horizontal speed at most 1.5 m/s, demand at
most 1 m/s, low acceleration and agreement within 20 degrees. Reject weak
compensation (below the tilt deadband equivalent or 35 cm/s^2). Hover trim,
propwash and asymmetric drag can still bias this direction.

STOP only observes. At the existing STOP to ALIGN boundary the MC direction
can fill in a missing FW snapshot or refine one within 20 degrees. A conflicting
FW snapshot wins at this boundary. Do not start a new vector turn in LAND or
emergency landing. In ordinary low-speed MC navigation a confirmed large change can
replace the follower rate, never add to it. The selected bearing is held across
north and 180-degree ties while supported. This includes MC-only POSH, RTH
and missions. It does not force a stop or estimate wind from fast cruise.

**Experimental XY release.** Enabling this feature permits one brief release
per post-transition RTH or mission STOP without a wind target, during a wind
retry STOP after the mixer has returned to MC, or per stationary
mission hold, including MC-only missions. Require motor mix saturation AND yaw
error over 15 degrees for a continuous second at horizontal speed at most 1 m/s,
VTOL NAV protection, trusted navigation and GPS. Time alone never triggers release.

For a mission hold, the wind controller must own yaw. Remain inside `nav_wp_radius`
with speed demand at most 1 m/s and satisfy any enforced WP altitude. Only timed
holds with more than 1 s remaining and final holds at a WP or HOLD_TIME qualify.
Do not pause the mission clock or rearm relief when the last timed hold becomes
the final hold. Flying a leg, crossing a WP or waiting only for altitude does not qualify.

Use reliable AGL above both 5 m and `nav_land_slowdown_minalt` when available.
A low range return vetoes release even before AGL converges. A failed configured
rangefinder also blocks release. Without a rangefinder, or without reliable AGL
(e.g. beyond sensor range), require valid height above Home exceeding both 20 m
and `nav_land_slowdown_maxalt`, with no GPS/estimator altitude mismatch flag.
A source change restarts confirmation or ends an active release.
**Height above Home is not terrain clearance.** Do not enable this on routes
where rising ground, obstacles or insufficient lateral space make drift unsafe.

The XY controller resets on entry and stops integrating. Its tilt demand ramps
to level in 250 ms. Altitude control and the held heading remain active. Do not use
drift course as a compass or turn while freely drifting. Return to ordinary
braking after at most 1 s, 1 m measured displacement, 1.5 m/s horizontal speed,
1 m/s vertical speed, recovered heading or loss of eligibility, whichever comes
first. These are **exit thresholds, not bounds on total travel**. Allow clearance
for sensing delay and braking. Re-settle before ALIGN; never move Home or a WP.
During a capture or retry release, two consistent 250 ms windows after the
level ramp compare the change in velocity against the tilt-compensated IMU
residual. A candidate can bridge up to 2 s of recapture. A new stationary
observation takes priority. This measures a disturbance, not absolute wind.
No release in normal POSH, LAND, failsafe, geozone-enabled
flight, terrain follow, during pilot takeover, transition, Z protection or
route recovery. Attitude bailout including its entry condition takes priority.

Further target advance cannot increase heading lead beyond 15 degrees. If an
external yaw deflection creates a larger existing error, movement that reduces
it remains allowed; the target is not snapped back. **Total rotation is not limited
to 15 degrees**.
An update gap over 250 ms clears the filter, preventing integration of stale tilt.

Ownership and interruptions:

- WP arrival, HOLD_TIME, NEXT, JUMP and final mission hold retain the same owner.
  Position targets, acceptance radius, altitude and waypoint progression are unchanged.
- Accepted yaw input cancels weathervaning for the whole current navigation
  procedure. Releasing the stick does not revive it. Only an actual exit/change
  of procedure resets cancellation; an ignored mode-switch request does not.
- Accepted XY input suspends control and reacquires from actual yaw with a cleared
  tilt filter on release, once navigation estimates are valid again. Neither
  partial sensor recovery nor attitude recovery restores the pre-intervention
  heading after ownership was released. Altitude-only input does not cancel XY/yaw ownership.
- Mission SET_HEAD/SET_POI and route-facing safety recovery take priority and cancel
  weathervaning for the remaining procedure, even if SET_HEAD is later cleared.
- Attitude recovery does not accumulate a wind turn. If weathervaning already
  owned heading, it follows actual yaw (zero lead); an existing capture controller
  retains priority. Temporary navigation-estimate loss holds the last heading rather
  than exposing a different mission bearing. Invalid heading defers to normal NAV.
- Transition/output recovery suspends the controller and clears filtered tilt.
  Accepted yaw cancellation survives internal abort/retry or profile changes while
  the navigation procedure remains the same. Actual manual abort/exiting NAV clears
  the whole session. Re-entering RTH in MC starts from current yaw, not an old target.
- Emergency/forced landing, disarm and detected touchdown clear ownership. Failsafe
  RTH uses the ordinary RTH policy; stale RX values are not accepted pilot input.

In this PL branch, marker heading is applied before active weathervaning checks
ownership. While the marker owns XY but yaw is still pending, suspend wind turns,
discard wind samples and keep any previously held heading. Neither marker XY nor
marker yaw ownership permits XY relief. An actually applied PL heading cancels weathervaning for the remainder
of the current navigation procedure. Tag loss, fallback, reacquisition and a
temporary release of PL do not revive the old wind turn. PL retains its existing
heading-hold and fresh-packet rules, including after pilot yaw or recovery.
Manual mixer transitions and post-switch output recovery block PL XY/heading even
without a NAV transition state; a new pose is required after the last block ends.
Unconfirmed poses and CONTAINMENT mode do not claim heading and do not by
themselves cancel weathervaning. VTOL guidance recovery blocks wind turns even
before the first accepted marker. Actual mode exit resets both sessions; re-entry
starts from current heading, and PL must meet its normal acquisition rules again.
The MARKER_GUIDANCE debug layout is unchanged; VTOL_WEATHERVANE remains a separate
debug selection. No new PL setting is required for this arbitration.

With `vtol_weathervane = ON`, `VTOL_WEATHERVANE` debug fields are:

| Field | Meaning |
| --- | --- |
| `debug[0]` | Status in bits 0..3: 0 inactive, 1 observing, 2 hold, 3 turning, 4 cancelled, 5 recovery, 6 local vector. Bit 4 tailsitter, bit 5 heading owned, bit 6 transition/output recovery, bit 7 capture, bit 8 mixer saturation, bit 9 vector ready, bit 10 XY released, bit 11 release pending. |
| `debug[1..2]` | Navigation roll/pitch demands, decidegrees. |
| `debug[3]` | Slewed heading command, decidegrees. |
| `debug[4]` | Applied heading-target rate, degrees/s times 100. Zero when capture, pilot, recovery or the lead limit prevents movement. |
| `debug[5..6]` | Filtered navigation roll/pitch demands, decidegrees. |
| `debug[7]` | When bit 9 is set: signed local compensation bearing in decidegrees. Otherwise tailsitter side: 0 unselected, +1 right, -1 left. |

During pending or active release, bit 12 of `debug[0]` selects the height
source (1 = Home-relative, 0 = AGL). Mixer saturation in bit 8 alone does not trigger a release. These
active fields differ from the earlier experimental residual-controller layout.
With the feature OFF, the original passive debug layout below is unchanged.

### Passive observer details

The calculation observes the MC navigation roll/pitch demands, rather than
assuming every measured lean is wind. Like the feedback principle described in
[ArduPilot's weathervaning documentation](https://ardupilot.org/plane/docs/quadplane-weathervaning.html),
it proposes turning into the compensating navigation lean; it does not first
identify an absolute wind bearing. This is not a port of ArduPilot's controller:
INAV ownership, horizontal-motion screening, rate cap and time-based filtering
remain specific to this diagnostic.

It requires trusted position, horizontal velocity, altitude and heading, an armed
VTOL MC profile, and POSH/RTH/WP XY and altitude control. Both measured and demanded
horizontal speeds must be at or below `nav_mc_braking_disengage_speed` (75 cm/s
when zero or without braking support). This coarse translation/braking screen
does not distinguish slow position corrections from wind. There is no gyro-rate,
tilt-tracking, vertical-speed or small-tilt calmness requirement: those would
suppress the candidate while the aircraft is compensating for wind. Explicit
attitude recovery remains a blocker.

Transition mixing and pending output handoff/recovery (also after abort),
stop/capture/alignment, attitude recovery, explicit mission
SET_HEAD/SET_POI and retained-heading recovery's follow-target policy block the
candidate. Detected touchdown and forced landing block it too, but ordinary
RTH pre-landing loiter and descent do not. Landing-settle waiting and soft altitude
hold alone are not treated as XY capture; the underlying protections are unchanged.
Accepted XY stick adjustments restart
activation. Altitude-only stick adjustments do not block the candidate while XY
navigation retains control. Accepted yaw input
cancels it until the actual navigation owner changes or navigation/MC mode exits;
releasing yaw does not restart it. Ignored mode-switch requests do not reset it.
Failsafe ignores stale stick values, as navigation normally does. Disarm and
changing debug mode clear the diagnostic state.

The diagnostic uses a 1-degree tilt deadband and unity gain (1 deg/s per degree
outside it), capped by `heading_hold_rate_limit`. It computes both hypothetical
nose and side yaw rates without selecting either for flight. Only the nose rate
is currently recorded in debug fields; the side fields were replaced by the
independent force observation described below. Side selection is
ambiguous near zero roll demand and its raw candidate is zero there. Neither
candidate is an absolute wind bearing. Positive rates mean increasing compass
heading (clockwise viewed from above), not a direct RC/PID yaw command. Trim, asymmetric thrust, navigation error
and acceleration can resemble wind; tailsitter axis/sign interpretation still
needs validation in logs. Do not tune a flight controller from these rates alone.

A time-based PT1 filter has a 1-second time constant. Filtered candidates are
published after a 2-second activation delay with the context/motion gates met,
not after two seconds of calm attitude. Each blocker or an update gap over 250 ms
clears the filter and activation timer. The first valid sample after a reset
does not credit the preceding interval. A zero raw candidate or a direction
reversal clears that axis's previous filter value, avoiding a stale opposite-sign
diagnostic after the desired lean changes. No additional gyro filter is applied.
The previous settle timer, gyro interruption budget and calmness gates have been
removed, not layered underneath this observer. These fixed diagnostic assumptions
introduce no new persistent parameters and must be reviewed before active use.

An additional observer records aligned IMU body-Y specific force in cm/s^2,
before earth-frame rotation or gravity subtraction. It uses the existing
accelerometer filtering plus a diagnostic-only 500 ms PT1 time constant. It is
not a wind bearing, wind speed or yaw-rate command. Positive body Y corresponds
to the positive-roll compensation direction in the checked 4+1 logs; this is not
a validated yaw policy for tailsitters or tilted/canted thrust axes. Board
alignment must be correct, and asymmetric thrust, own-motion drag, rotation and
vibration can also produce this signal. The observer does not compensate these
effects or subtract a learned offset.

Force agreement is NOT an eligibility gate and force is never added to the tilt
candidate. Missing/not-ready/calibrating or clipped acceleration, nonfinite
components, or body-Y magnitude above 32767 cm/s^2 invalidate only this observation.
The magnitude bound protects the diagnostic representation, not wind quality.
Invalid force clears its own filter; reacquisition starts from the new sample.
All existing context/motion blockers and update gaps clear both observers.
During the 2-second activation delay, force is recorded but the filtered yaw
candidate remains suppressed. Force filtering retains normal lag across zero;
unlike the hypothetical yaw command, its history is not erased on a sign reversal.
It uses the IMU's available readiness checks, not a new sensor freshness monitor;
finite values or an unflagged stuck sensor are not proof of a trustworthy wind
measurement. With marker guidance compiled in, the live PL heading target also
blocks the candidate, including retained heading during tag loss and recovery.
The diagnostic queries ownership without applying an override or modifying PL state.

| Channel | Meaning |
| --- | --- |
| `debug[0]` | Blocker/status bitmask below; bits 12..22 are observation status, NOT extra eligibility gates |
| `debug[1]` | Navigation roll demand, 0.1 degree (may be stale outside XY control) |
| `debug[2]` | Navigation pitch demand, 0.1 degree (may be stale outside XY control) |
| `debug[3]` | Raw hypothetical nose yaw rate, 0.01 deg/s |
| `debug[4]` | Filtered/activated nose yaw rate, 0.01 deg/s |
| `debug[5]` | Body-Y specific force before the extra diagnostic PT1, cm/s^2; zero if unavailable |
| `debug[6]` | Body-Y specific force after the 500 ms PT1, cm/s^2; zero if unavailable |
| `debug[7]` | Continuous eligible-context time, ms, capped at 2000; NOT a calmness score |

Blocker bits: `0` ineligible context/disarmed/not VTOL MC; `1` transition;
`2` capture; `3` recovery; `4` explicit heading owner; `5` touchdown/forced landing;
`6` pilot adjustment or latched yaw cancellation; `7` untrusted/nonfinite input
or invalid diagnostic limits; `8` measured/demanded horizontal motion; `9` reserved
(old tilt/tracking/rate gate removed); `10` activation delay; `11` update gap.
Observation status bits (zero-based):

| Bit | Meaning |
| --- | --- |
| `12` | Force observation unavailable, including suppression by context/motion blockers |
| `13` | Current FW wind-estimator snapshot is qualified and horizontal components are finite |
| `14` | IMU not ready or accelerometer calibration incomplete |
| `15` | Accelerometer clipping flagged by the existing sensor path |
| `16` | At least one aligned accelerometer component is nonfinite |
| `17` | Finite body-Y force exceeds the diagnostic representation bound |
| `18` | RTH transition capture is non-idle |
| `19` | Mission transition capture is active |
| `20` | VTOL protection position capture is active |
| `21` | Wind estimator is compiled into this build |
| `22` | PL applied the current cycle's heading target (also sets the existing heading-owner blocker, bit 4) |

These statuses are recomputed each update, not latched. Multiple capture sources
or sensor faults may coexist; all are recorded. They are composed separately from
the observer's blockers and never add gates to the tilt candidate or flight control.
Use `(debug[0] & 0x0FFF) == 0` for tilt-candidate eligibility, not `debug[0] == 0`.
For example, bit 12 plus capture bits without sensor fault bits means that a
context blocker suppressed the observation, not that the accelerometer failed.
A valid zero force has bit 12 clear.

Wind validity uses `getEstimatedWindSnapshot()`: the existing estimator validity,
a real GPS fix and valid horizontal/vertical GPS velocity, excluding estimated
GPS fixes. There is no new age limit. Bit 13 refers to the current estimator
snapshot, not to the heading frozen before a previous transition. It does not
prove accuracy or a strong enough vector to select a heading; a valid zero vector
can have it set. Bit 21 clear means no estimator; bit 21 set with bit 13 clear
means no qualified finite snapshot. Blackbox `wind[]` is recorded separately in
slow frames, so its sampling time need not exactly match this status.
The meaning of channels 5/6 differs from earlier experimental WEATHERVANE builds;
do not decode them as side yaw rates. No Blackbox field count or MSP format changes.
Raw rates are zero under blockers other than activation delay.
Standard Blackbox attitude, gyro and navigation velocity
fields provide the complementary inputs.

A favourable candidate sign in an old log does not prove that applying it would
stabilize the aircraft: yaw changes the subsequent roll/pitch demands, motor
authority and trajectory. Historical logs without capture/recovery/ownership
flags can only support an observable-state replay, not an exact reproduction of
eligibility. Persistent trim, navigation corrections and low-speed acceleration
can still produce a misleading candidate. Do not interpret an eligible status as
verified wind direction or a flight-ready recovery command.

PL integration reads `markerGuidanceOwnsHeading()` after the marker update and
navigation controllers. The applied-heading flag is cleared/recomputed in that
same cycle, not retained as a stale indication. The diagnostic does not call
`markerGuidanceGetHeadingTarget()`: that query can expire target confirmation
during prelanding. Tag loss does not release the
diagnostic heading-owner block while PL retains its heading. Recovery/capture
and pilot cancellation retain their existing priority. The PL guidance-recovery
signal, including landing recovery before first acquisition, also blocks the
observer without treating ordinary landing-settle waiting as recovery.
A real mode exit, disarm,
failsafe or PL disable is evaluated by the existing PL ownership rules; no old
marker target is restored by this observer. Marker packets alone, containment
mode and a released heading do not falsely claim heading ownership. PL control
and its target-loss/reacquisition behaviour are unchanged.

`MARKER_GUIDANCE` retains its existing numeric debug ID in the PL branch;
`VTOL_WEATHERVANE` is appended after it. When moving firmware between the VTOL-only
and PL branches, select `debug_mode` by name again rather than relying on its
stored numeric ID. These remain separate debug modes; the diagnostic does not
replace or overwrite `MARKER_GUIDANCE` fields while that mode is selected.

`VTOL_TRANSITION` debug channels:

- `debug[0]`: transition phase (`0=IDLE`, `1=TRANSITION_INITIALIZE`, `2=TRANSITIONING`, `3=after-switch smoothing`, `4=tailsitter MC capture`).
- `debug[1]`: active transition request, with direction packed in bits `8..15` and wait reason packed in bits `16..23`.
  - wait reason `0`: none.
  - wait reason `1`: FW -> MC is close to the MC speed threshold, but is still waiting.
  - wait reason `2`: no usable transition airspeed source is available, so timer-based completion is being used.
  - wait reason `3`: FW -> MC is waiting because the usable airspeed source is still clearly above `vtol_transition_to_mc_max_airspeed_cm_s`.
- `debug[2]`: packed flags. Important bits include direction, controller active, transition input active, airspeed path active, profile switch done, abort state, current/next profile index, mission active, failsafe active, direct profile switch active, target preview mode, after-switch smoothing active, and legacy manual session active. Bit `31` indicates tailsitter authority recovery after abort or reversal into a source profile with dynamic scaling OFF.
- `debug[3]`: main transition progress x1000 (`0..1000`).
- `debug[4]`: pusher/forward motor scale x1000 (`0..1000`).
- `debug[5]`: lift motor scale x1000 (`0..1000`).
- `debug[6]`: while transition or tailsitter authority recovery is active, packed MC/FW stabilisation scales. Low 16 bits are MC stabilisation scale x1000, high 16 bits are FW control scale x1000. When the transition controller is idle and `debug[2]` bit `31` is clear, this becomes servo diagnostic slot 0.
- `debug[7]`: while transition or tailsitter authority recovery is active, packed progress values. Bits `0..9` are airspeed-linked scaling progress, bits `10..19` are motor ramp progress, and bits `20..29` are after-switch smoothing progress. When the transition controller is idle and `debug[2]` bit `31` is clear, this becomes servo diagnostic slot 1.

When dynamic scaling and airspeed are used, `debug[3]` is the immediate raw progress and the low 10 bits of `debug[7]` are the confirmed progress actually used for airspeed-linked scaling. A short pitot step can therefore appear in `debug[3]` without moving lift or authority in `debug[5]`/`debug[6]`. A real sustained airspeed decrease can move the confirmed progress back after the confirmation window.

Idle servo diagnostic slots are intended for bench/debug logs after a transition has finished. They help determine whether a servo output is already wrong in the servo mixer, is changed by transition preview/smoothing, or is changed later by the output/filter path.

Decode `debug[6]` or `debug[7]` in idle state as:

- servo index: `debug & 0x0f`.
- servo output before transition preview/smoothing: `((debug >> 4) & 0x7ff) + 900` microseconds.
- servo output after transition preview/smoothing: `((debug >> 15) & 0x7ff) + 900` microseconds.
- flags: `(debug >> 26) & 0x3f`.
- flag bit `0`: transition preview/smoothing changed this servo output.
- flag bit `1`: after-switch servo smoothing still owns this servo.
- flag bit `2`: target-profile transition preview captured this servo.

`VTOL_MC_PROTECT` debug channels:

- `debug[0]`: flags bitmask. Bits show protection configured, VTOL MC detected, NAV protection active, ANGLE/HORIZON protection active, NAV capture active, landing settle active, bailout active, throttle reserve shrunk, soft altitude capture active, roll/pitch/yaw command shaped, velocity fallback used, marker guidance paused for attitude recovery, and RTH yaw blocked (bit 12).
- `debug[1]`: safe throttle minimum.
- `debug[2]`: safe throttle maximum.
- `debug[3]`: protected throttle.
- `debug[4]`: horizontal speed [cm/s].
- `debug[5]`: vertical speed [cm/s].
- `debug[6]`: max absolute roll/pitch attitude [deci-degrees].
- `debug[7]`: capture/landing/bailout settle elapsed time [ms], or command scale x1000 when command shaping is active, otherwise `1000`.

During VTOL MC RTH before landing, INAV reports `RTH YAW BLOCKED` if the aircraft makes less than 5 degrees of progress toward a stable requested landing heading over 2 seconds while the heading error remains at least 15 degrees. A changed heading target restarts the observation. This does not force a landing or a mode change: the existing heading and landing-settle checks continue to prevent descent. Only when the aircraft is already settled over the landing point and yaw remains blocked does the horizontal velocity controller stop growing its stored correction; it can still reduce that correction naturally, and normal wind compensation resumes when yaw starts responding or the aircraft drifts outside the landing capture area. This warning is available on INAV OSD and in `VTOL_MC_PROTECT` bit 12; it is not yet a separate polled MSP status for a Remote application.

OSD system messages:

INAV shows VTOL transition progress in the normal OSD system message field, including analog/MSP DisplayPort OSD and DJI HD OSD message output.

Typical messages include:

- `VTOL MANUAL TO FW` or `VTOL MANUAL TO MC`: manual switch transition is running.
- `VTOL MISSION TO FW` or `VTOL MISSION TO MC`: waypoint USER action requested a mission transition.
- `VTOL RTH TO FW`: RTH requested MC -> FW before flying home.
- `VTOL LAND TO MC`: RTH or mission landing requested FW -> MC before MC landing.
- `VTOL LOW SPD TO MC`: low-speed protection requested FW -> MC as a safety fallback.
- `WAIT MC SPEED`: FW -> MC is close to the MC speed threshold, but is still waiting.
- `NO SPEED`: no usable transition airspeed source is available for this transition, so INAV is using the timer path.
- `MC SPEED HIGH`: FW -> MC is waiting because the usable airspeed source is still clearly above `vtol_transition_to_mc_max_airspeed_cm_s`.

For display only, `MC SPEED HIGH` means the usable airspeed value is more than about `1 m/s` above the MC switch threshold. Inside that final `1 m/s` band, INAV shows `WAIT MC SPEED` until the actual threshold is reached. The real profile-switch condition remains `airspeed <= vtol_transition_to_mc_max_airspeed_cm_s`.
- `VTOL RETRY SCAN`: mission/RTH MC -> FW timed out on airspeed and INAV is scanning headings for a better airspeed direction.
- `VTOL RETRY ALIGN`: best-heading alignment after a scan, or wind retry recovery including braking and settling.
- `VTOL FINISHING SWITCH`: the target profile is already active and old propulsion output is being moved to its safe final value.
- `VTOL AIRSPEED TIMEOUT`: the requested pitot airspeed was not reached before `mixer_vtol_transition_airspeed_timeout_ms`.
- `VTOL TRANSITION ABORTED`: the transition was cancelled before the profile switch.
- `VTOL ABORTED IN FW`: the transition was cancelled and the active profile remains fixed-wing.
- `VTOL ABORTED IN MC`: the transition was cancelled and the active profile remains multicopter.
- `VTOL TRANSITION DONE`: the transition finished.

Per-mixer-profile settings:

These values are read from the source mixer profile, meaning the profile where the transition starts. In the standard setup in this document, MC -> FW uses the MC profile values and FW -> MC uses the FW profile values.

- `mixer_automated_switch`: existing RTH use is to allow NAV to switch from MC to FW for return and from FW to MC for landing. New safety use is to allow navigation-owned low-speed FW -> MC protection. This flag is checked in the source profile for those navigation-owned transitions. Mission USER transitions are controlled by the mission VTOL settings and target profile checks instead.
- `mixer_switch_trans_timer`: existing legacy transition timer in deciseconds. New auto-transition use is the fallback completion timer for transitions starting from this profile when pitot airspeed is not used or not trusted.
- `mixer_vtol_transition_dynamic_mixer`: new optional smooth power/control scaling for transitions starting from this profile. OFF keeps old transition motor/servo behavior; ON allows smooth pusher, lift, MC stabilisation, FW control, and transition-servo movement.
- `mixer_vtol_manualswitch_autotransition_controller`: new manual switch controller for transitions starting from this profile. OFF keeps older manual behavior; ON makes `MIXER TRANSITION` start one complete transition.
- `mixer_vtol_transition_airspeed_timeout_ms`: new airspeed wait limit for transitions starting from this profile. It does not complete transition; it aborts an airspeed-controlled attempt that takes too long while pitot remains trusted.
- `mixer_vtol_transition_scale_ramp_time_ms`: new time used for smooth pusher/lift/transition-servo movement in transitions starting from this profile. It also controls how long transition-linked servo outputs continue from their current position after a direct switch or abort.

Global VTOL transition settings:

- `vtol_transition_to_fw_min_airspeed_cm_s`: new preferred MC -> FW completion threshold when pitot is trusted. `0` uses the timer path.
- `vtol_transition_to_mc_max_airspeed_cm_s`: new preferred FW -> MC completion threshold when pitot is trusted. `0` uses the timer path.
- `vtol_fw_to_mc_auto_switch_airspeed_cm_s`: new low-speed fixed-wing safety fallback. When non-zero, FW flight can automatically start FW -> MC after usable transition airspeed remains below the threshold continuously for 300 ms. In manual FW flight it requires the manual auto-transition controller. In mission/RTH/failsafe it requires `mixer_automated_switch = ON` and keeps the current navigation task in MC after the switch.
- `vtol_autotransition_always`: new optional two-position manual workflow. When ON and armed, selecting the other VTOL mixer profile starts the auto-transition controller instead of switching profiles directly. Disarmed direct profile switching remains available for bench/preflight checks. OFF keeps direct manual profile switching available when `MIXER TRANSITION` is not active.
- `vtol_transition_lift_min_percent`: new lowest lift motor power during dynamic transition scaling. `100` keeps full lift power.
- `vtol_transition_mc_authority_min_percent`: new lowest MC motor stabilisation strength during dynamic transition scaling. `100` keeps full MC stabilisation.
- `vtol_transition_fw_authority_min_percent`: new lowest FW control strength during dynamic transition scaling. It also scales optional target fixed-wing servo preview rules.
- `nav_vtol_mission_transition_user_action`: new mission selector. OFF disables mission transition; USER1..USER4 chooses which waypoint USER bit requests MC or FW.
- `nav_vtol_mission_transition_min_altitude_cm`: new minimum-altitude gate before mission-requested transition may start. `0` disables this gate.
- `nav_vtol_transition_retry_on_airspeed_timeout`: new mission retry option after an airspeed timeout. If retry also fails, the configured fail action is used.
- `nav_vtol_transition_fail_action_mc_to_fw`: new MC -> FW mission failure action after transition cannot complete safely.
- `nav_vtol_transition_fail_action_fw_to_mc`: new FW -> MC mission failure action after transition cannot complete safely.

Global VTOL MC protection and landing settings:

- `vtol_mc_protection_mode`: master switch for VTOL MC navigation and command-shaping protection. OFF disables capture, throttle reserve, landing settle, bailout, and command shaping; the independent VTOL MC touchdown confirmation remains active. NAV enables navigation/altitude protection; NAV_AND_STABILIZED also shapes ANGLE/HORIZON roll, pitch, and yaw commands at speed.
- `vtol_mc_thr_reserve_percent`: new throttle reserve for attitude authority while altitude/NAV owns throttle. Applied before altitude anti-windup bounds.
- `nav_mc_hover_thr`: existing MC hover throttle hint. New VTOL protection use is to keep hover throttle inside the protected range and to make landing throttle confirmation more accurate.
- `nav_wp_radius`: existing normal waypoint acceptance radius. New VTOL landing use is capped internally for landing settle so a large waypoint radius cannot by itself start landing too early.
- `nav_wp_enforce_altitude`: existing waypoint altitude acceptance tolerance. New VTOL mission use is to keep transition waypoints from being accepted horizontally while still far from target altitude.
- `nav_rth_allow_landing`: existing RTH landing permission. VTOL landing logic only matters when navigation is actually allowed to land.
- `nav_disarm_on_landing`: existing automatic disarm permission. New VTOL MC landing confirmation must pass before this can lead to disarm.
- `nav_auto_disarm_delay`: existing delay after landing detection. VTOL MC adds its own confirmation before landing is reported.
- `nav_land_detect_sensitivity`: existing generic landing detector sensitivity. New VTOL MC use allows it to create candidates, but not to bypass vertical-speed and throttle confirmation.
- `nav_landing_bump_detection`: existing touchdown-bump candidate detection. New VTOL MC use treats bumps as candidates only, not immediate proof of landing.
- `nav_land_minalt_vspd`: existing final RTH landing descent speed. New VTOL MC use is a conservative vertical-speed reference for final settle/landing checks.
- `nav_land_maxalt_vspd`: existing higher-altitude RTH landing descent speed. It controls descent energy before the final slowdown region.
- `nav_land_slowdown_minalt`: existing lower boundary of the RTH landing slowdown window. Below this, RTH landing should be using `nav_land_minalt_vspd`.
- `nav_land_slowdown_maxalt`: existing upper boundary of the RTH landing slowdown window. Above this, RTH landing may use `nav_land_maxalt_vspd`.

Mission profile-switch dependency:

- Mission VTOL transition uses the existing profile-change path.
- Configure two valid mixer profiles.
- Configure a valid `MIXER PROFILE 2` mode activation condition.
- Enable `mixer_automated_switch` in profiles where NAV is allowed to request VTOL profile changes.

# Notes and Experiences 
## General
- VTOL model operating in multi-copter (MC) mode may encounter challenges in windy conditions. Please exercise caution when testing in such conditions.
- Make sure you can recover from a complete stall before trying the mid air transition
- It will be much safer if you can understand every line in diff all, read your diff all before maiden

## Tilting-rotor
- In some tilting motor models, you may experience roll/yaw coupled oscillations when `MIXER TRANSITION` is activated. To address this issue, you can try the following:
    1. Use prop blade meets at top/rear prop direction for tilting motors to balance the effects of torque and P-factor. 
    2. In addition to 1. Add a little yaw mixing(about 0.2) in tilt motors.
- There will be a time window that tilting motors is providing up lift but rear motor isn't. Result in a sudden pitch raise on the entering of the mode. Use the max speed or faster speed in tiling servo to reduce the time window. OR lower the throttle on the entering of the FW mode to mitigate the effect.
## Dedicated forward motor 
- Easiest way to setup a vtol. and efficiency can be improved by using different motor/prop for hover and forward flight

## Airspeed-based transition logic (reference)

When a usable transition airspeed source is available, transition progress is airspeed-driven, not timer-driven. A usable source is either a valid real pitot sensor or `pitot_hardware = VIRTUAL` with a valid virtual airspeed estimate. If no usable airspeed source is available, INAV uses `mixer_switch_trans_timer`.

- MC -> FW:
  - progress = `constrain(airspeed / to_fw_threshold, 0..1)`
  - completion condition = `airspeed >= to_fw_threshold`

- FW -> MC:
  - capture `startAirspeed` when transition starts
  - progress = `constrain((startAirspeed - airspeed) / (startAirspeed - to_mc_threshold), 0..1)`
  - completion condition = `airspeed <= to_mc_threshold`

Smooth transition power changes (`mixer_vtol_transition_dynamic_mixer = ON`) use this progress when a usable airspeed source is being used:

- MC -> FW:
  - forward motor power ramps `0 -> 1`
  - lift motor power ramps `1 -> vtol_transition_lift_min_percent`
  - MC stabilisation ramps `1 -> vtol_transition_mc_authority_min_percent`
  - FW control ramps `vtol_transition_fw_authority_min_percent -> 1`

- FW -> MC:
  - forward motor power ramps `1 -> 0`
  - lift motor power ramps `vtol_transition_lift_min_percent -> 1`
  - MC stabilisation ramps `vtol_transition_mc_authority_min_percent -> 1`
  - FW control ramps `1 -> vtol_transition_fw_authority_min_percent`

After the profile switch, INAV keeps only the old propulsion output alive for a short smooth shutdown:

- MC -> FW: lift motors that are not used by the FW profile move to idle.
- FW -> MC: a forward motor that is not used by the MC profile keeps moving to idle.
- This after-switch smoothing uses `mixer_vtol_transition_scale_ramp_time_ms` and does not keep the old PID/controller active.

Forward motor power increase, transition servo movement, and airspeed-linked control scaling are related but separate.
For MC->FW, forward motor power uses `mixer_vtol_transition_scale_ramp_time_ms`; if this is `0`, the motor goes to full power immediately.
For FW->MC, the same timer ramps the forward motor down to idle while lift power and MC stabilisation rise back from their configured minimums; if this is `0`, those changes happen immediately.
For `INPUT_MIXER_TRANSITION`, the same timer is used only when `mixer_vtol_transition_dynamic_mixer = ON`. With dynamic mixer OFF, source 38 keeps the older fixed transition endpoint behavior.
If an automatic tilt/pusher profile switch affects servos that use transition-linked inputs, INAV captures the current servo output and moves from that captured output toward the new profile output using a fresh `mixer_vtol_transition_scale_ramp_time_ms` window. A true direct VTOL switch clears this handoff; tailsitter auto-transition does not blend servo outputs across the two reference frames.
This timer does not decide when the transition completes.
In MC->FW, lift power reduction, MC stabilisation reduction, and FW control increase still prefer airspeed-based transition progress whenever a usable airspeed source is available.
In FW->MC, FW control reduction still prefers airspeed-based transition progress, while forward motor removal, lift power return, and MC motor stabilisation return use the time-based motor ramp.
If no usable transition airspeed source is available, the airspeed-linked changes fall back to the normal transition timer/progress behavior (`mixer_switch_trans_timer`).

For legacy/helper transition motors (`-2.0 <= throttle <= -1.05`), output is interpolated from idle to target:

`motor = idle + (target - idle) * pusherScale`

where:
- `target = -mixerThrottle * 1000`
- `idle = throttleRangeMin`

If no usable transition airspeed source is available, timer fallback is used (`mixer_switch_trans_timer`).

For smooth auto-transition, the preferred forward motor setup is a normal positive-throttle rule in the FW mixer profile, with a placeholder on the same motor index in the MC mixer profile. Use `throttle = -1.000` for that placeholder if Configurator removes zero-throttle motor rules. If a helper such as `throttle = -1.200` is used, INAV moves from that helper output to the real FW mixer output after the profile switch.
