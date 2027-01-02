# Terrain
```
┌─────────────────────────────────────────────────┐
│  ===Experimental===                             │
│  This feature is experimental. Use it with      │
│  caution.                                       │
└─────────────────────────────────────────────────┘
```

This feature is available **only on flight controllers with enough RAM (over 256 KB) and an SD card**. In practice this means
H7-based flight controllers and select F7-based flight controllers (STM32F745, STM32F746, STM32F765). F4-based and AT32-based
flight controllers do not have enough RAM and are not supported.

This feature in iNav determines the model’s altitude above ground level using preloaded elevation maps
(terrain / SRTM data) stored on an SD card, without requiring a physical rangefinder. Based on the current GPS position, the
flight controller identifies the corresponding point in the terrain map, calculates the ground elevation, and derives the
altitude above terrain.

In this first implementation, the calculated value is used **only for informational display in the OSD**. It is indicative
only, does not yet behave as a true virtual rangefinder, and is not used for navigation or automatic altitude control. If the
terrain data are unavailable or a read error occurs, the feature is automatically disabled.

# SD Card Preparation

Use only quality SD cards from reputable brands. Note that some combinations of flight controllers and SD cards can cause issues, 
so if you experience any problems, try a different card before troubleshooting further.

For proper operation, the SD card must be prepared in advance. Format it as **FAT32** with the official
[SD Memory Card Formatter](https://www.sdcard.org/downloads/formatter/) from the SD Association. Use a card of **32 GB or
smaller** (SDHC) — the formatter gives larger (SDXC) cards exFAT, which iNav cannot read.

# Data Generation and Copying

To generate elevation maps, use the terrain generator web tool available at https://martinovem.github.io/High-Resolution-Map-Generator/

The generated `.TER` files use an iNav-specific format and are **not compatible with ArduPilot terrain data**. Do not use files from https://terrain.ardupilot.org/ or copy `.DAT` files from an ArduPilot setup — they will not be read correctly.

**Before copying any terrain data files, the SD card must be formatted. Always format the card before each new terrain data
installation to avoid file system errors.**

The generator always produces **30 m resolution** data, which is the only resolution iNav supports — there is no resolution setting to choose.
The generated files are then copied into the root directory of the **freshly formatted card**.

For example
```
SDCARD:\
├── N47E014.TER
├── N47E015.TER
├── N47E016.TER
├── N49E015.TER
├── N49E016.TER
├── N49E017.TER
└── N50E016.TER
```

Copying via **iNav MSC (Mass Storage Class)** is not recommended.

> **Important:** The `.TER` file covering your **home position** (the location where you arm) must always be present on the SD
> card. The terrain system first reads the ground elevation at the home position to establish an altitude reference. Until this
> succeeds, terrain data will not be displayed for any position — even if tiles for your entire flight area are present. Make
> sure the tile for your take-off site is included when generating and copying terrain files.

# Enabling and Displaying Terrain Data

There are two OSD elements that can display altitude above terrain:

- **“Terrain AGL”** — a dedicated element that shows the altitude above ground level calculated **exclusively by the terrain
  subsystem**. Rangefinder measurements are never shown by this element. If no valid terrain value is available, dashes are
  displayed. Use this element if you want to see the terrain-derived value regardless of whether a rangefinder is fitted.
- **“Rangefinder distance”** — behaves as before. If a rangefinder is present and providing valid data, its measurements
  always take priority and the actual distance to the ground is shown. Only when no valid rangefinder data are available and
  terrain data are present on the SD card is the value calculated by the terrain system displayed instead.

Loading terrain data from the SD card is enabled via the CLI using the following command:

```text
set terrain_enabled = ON
save
```

After restarting the flight controller, iNav will automatically start loading terrain data and, when conditions are met, use
them to display altitude above terrain.

Finally, it is **strongly recommended to use only high-quality, branded SD cards** from reputable manufacturers. The terrain
system is sensitive to SD card read speed and reliability, and low-quality or counterfeit cards may cause read errors,
display dropouts, or automatic disabling of the feature during flight. Using a quality SD card significantly improves the
stability and reliability of the terrain feature.

# Troubleshooting
- OSD shows no terrain value / "Terrain AGL" or "Rangefinder distance" is dash:
  - Verify `terrain_enabled = ON` is set and saved (`set terrain_enabled = ON` → `save` → reboot)
  - Confirm the SD card is mounted: check `status` in the CLI for SD card state
  - Confirm a valid GPS fix is present before expecting any terrain value to appear
  - Terrain data is only loaded **after the first valid GPS fix**. If the fix is acquired after a long wait, allow a few seconds for the first read to complete
  - Check that the `.TER` file covering your **home position** exists on the SD card — see note in *Data Generation and Copying* above
- Feature disables itself mid-flight:
  - The terrain subsystem disables itself on any SD card read failure. This is most commonly caused by a slow or low-quality SD card. Replace the card with a branded, high-speed card
  - Ensure the SD card is formatted FAT32 — exFAT is not supported. Reformat it with the [SD Memory Card Formatter](https://www.sdcard.org/downloads/formatter/) and recopy the terrain files
- Value appears but is clearly wrong:
  - Reformat the SD card and recopy the terrain files. A corrupted or partially overwritten FAT32 filesystem can produce plausible but incorrect altitude values
  - The displayed value is altitude **above terrain at the current GPS position**, not distance to the nearest object below the aircraft. Trees, buildings, and local obstacles are not accounted for
- Terrain data was not loaded before arming:
  - If the flight controller is armed before terrain data for the home position is successfully read from the SD card, the system will not attempt to load data during the flight (to avoid SD card access latency while airborne). Disarm, wait for the OSD value to appear, then arm
