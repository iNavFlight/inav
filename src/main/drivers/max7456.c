/*
 * This file is part of Cleanflight.
 *
 * Cleanflight is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Cleanflight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Cleanflight.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "platform.h"

#ifdef USE_MAX7456

#if defined(MAX7456_USE_BOUNDS_CHECKS)
#define BOUNDS_CHECK_FAILED() __asm("BKPT #0")
#else
#define BOUNDS_CHECK_FAILED() do {} while(0)
#endif

#include "build/debug.h"

#include "common/bitarray.h"
#include "common/printf.h"
#include "common/utils.h"

#include "drivers/bus.h"
#include "drivers/dma.h"
#include "drivers/io.h"
#include "drivers/light_led.h"
#include "drivers/nvic.h"
#include "drivers/time.h"

#include "max7456.h"

// VM0 bits
#define VIDEO_BUFFER_DISABLE        0x01
#define MAX7456_RESET               0x02
#define VERTICAL_SYNC_NEXT_VSYNC    0x04
#define OSD_ENABLE                  0x08

#define SYNC_MODE_AUTO              0x00
#define SYNC_MODE_INTERNAL          0x30
#define SYNC_MODE_EXTERNAL          0x20

#define VIDEO_MODE_PAL              0x40
#define VIDEO_MODE_NTSC             0x00
#define VIDEO_MODE_MASK             0x40
#define VIDEO_MODE_IS_PAL(val)      (((val) & VIDEO_MODE_MASK) == VIDEO_MODE_PAL)
#define VIDEO_MODE_IS_NTSC(val)     (((val) & VIDEO_MODE_MASK) == VIDEO_MODE_NTSC)

#define VIDEO_SIGNAL_DEBOUNCE_MS    100 // Time to wait for input to stabilize

// VM1 bits

// duty cycle is on_off
#define BLINK_DUTY_CYCLE_50_50 0x00
#define BLINK_DUTY_CYCLE_33_66 0x01
#define BLINK_DUTY_CYCLE_25_75 0x02
#define BLINK_DUTY_CYCLE_75_25 0x03

// blinking time
#define BLINK_TIME_0 0x00
#define BLINK_TIME_1 0x04
#define BLINK_TIME_2 0x08
#define BLINK_TIME_3 0x0C

// background mode brightness (percent)
#define BACKGROUND_BRIGHTNESS_0  (0x00 << 4)
#define BACKGROUND_BRIGHTNESS_7  (0x01 << 4)
#define BACKGROUND_BRIGHTNESS_14 (0x02 << 4)
#define BACKGROUND_BRIGHTNESS_21 (0x03 << 4)
#define BACKGROUND_BRIGHTNESS_28 (0x04 << 4)
#define BACKGROUND_BRIGHTNESS_35 (0x05 << 4)
#define BACKGROUND_BRIGHTNESS_42 (0x06 << 4)
#define BACKGROUND_BRIGHTNESS_49 (0x07 << 4)

#define BACKGROUND_MODE_GRAY    0x80

// STAT register bits

#define STAT_PAL      0x01
#define STAT_NTSC     0x02
#define STAT_LOS      0x04
#define STAT_NVR_BUSY 0x20

#define STAT_IS_PAL(val)  ((val) & STAT_PAL)
#define STAT_IS_NTSC(val) ((val) & STAT_NTSC)
#define STAT_IS_LOS(val)  ((val) & STAT_LOS)

#define VIN_IS_PAL(val)  (!STAT_IS_LOS(val) && STAT_IS_PAL(val))
#define VIN_IS_NTSC(val)  (!STAT_IS_LOS(val) && STAT_IS_NTSC(val))

// Kluege warning!
// There are occasions that NTSC is not detected even with !LOS (AB7456 specific?)
// When this happens, lower 3 bits of STAT register is read as zero.
// To cope with this case, this macro defines !LOS && !PAL as NTSC.
// Should be compatible with MAX7456 and non-problematic case.

#define VIN_IS_NTSC_alt(val)  (!STAT_IS_LOS(val) && !STAT_IS_PAL(val))

#define MAX7456_SIGNAL_CHECK_INTERVAL_MS 1000 // msec

// DMM special bits
#define DMM_8BIT_MODE (1 << 6)
#define DMM_BLINK (1 << 4)
#define DMM_INVERT_PIXEL_COLOR (1 << 3)
#define DMM_CLEAR_DISPLAY (1 << 2)
#define MAX7456_CLEAR_TIMEOUT_US 2000
#define DMM_CLEAR_DISPLAY_VERT (DMM_CLEAR_DISPLAY | 1 << 1)
#define DMM_AUTOINCREMENT (1 << 0)

#define DMM_IS_8BIT_MODE(val) (val & DMM_8BIT_MODE)
#define DMM_CHAR_MODE_MASK (MAX7456_MODE_INVERT | MAX7456_MODE_BLINK | MAX7456_MODE_SOLID_BG)

#define DMAH_8_BIT_DMDI_IS_CHAR_ATTR (1 << 1)

// Special address for terminating incremental write
#define END_STRING 0xff

#define MAX7456ADD_READ         0x80
#define MAX7456ADD_VM0          0x00  //0b0011100// 00 // 00             ,0011100
#define MAX7456ADD_VM1          0x01
#define MAX7456ADD_HOS          0x02
#define MAX7456ADD_VOS          0x03
#define MAX7456ADD_DMM          0x04
#define MAX7456ADD_DMAH         0x05
#define MAX7456ADD_DMAL         0x06
#define MAX7456ADD_DMDI         0x07
#define MAX7456ADD_CMM          0x08
#define MAX7456ADD_CMAH         0x09
#define MAX7456ADD_CMAL         0x0a
#define MAX7456ADD_CMDI         0x0b
#define MAX7456ADD_OSDM         0x0c
#define MAX7456ADD_RB0          0x10
#define MAX7456ADD_RB1          0x11
#define MAX7456ADD_RB2          0x12
#define MAX7456ADD_RB3          0x13
#define MAX7456ADD_RB4          0x14
#define MAX7456ADD_RB5          0x15
#define MAX7456ADD_RB6          0x16
#define MAX7456ADD_RB7          0x17
#define MAX7456ADD_RB8          0x18
#define MAX7456ADD_RB9          0x19
#define MAX7456ADD_RB10         0x1a
#define MAX7456ADD_RB11         0x1b
#define MAX7456ADD_RB12         0x1c
#define MAX7456ADD_RB13         0x1d
#define MAX7456ADD_RB14         0x1e
#define MAX7456ADD_RB15         0x1f
#define MAX7456ADD_OSDBL        0x6c
#define MAX7456ADD_STAT         0xA0
#define MAX7456ADD_CMDO         0xC0

// MS7456 (MAX7456-compatible OSD) device ID and extra registers
#define MS7456_ID1              0x40
#define MS7456_ID2              0x0A
#define MS7456ADD_ID1           0x0E
#define MS7456ADD_ID2           0x0F

#define MAX7456_DEVICE_TYPE_MAX 0
#define MAX7456_DEVICE_TYPE_AT  1
#define MAX7456_DEVICE_TYPE_MS  2

#define NVM_RAM_SIZE            54
#define READ_NVR                0x50
#define WRITE_NVR               0xA0

// Maximum time to wait for video sync. After this we
// default to PAL
#define MAX_SYNC_WAIT_MS        1500

// Maximum time to wait for a software reset to complete
// Under normal conditions, it should take 20us
#define MAX_RESET_TIMEOUT_MS    50

// Maximum time to wait for an NVM read or write to complete
// Under normal conditions, a write takes around 12ms and a read much less
#define MAX_NVM_TIMEOUT_MS      50

#define MAKE_CHAR_MODE_U8(c, m) ((((uint16_t)c) << 8) | m)
#define MAKE_CHAR_MODE(c, m)    (MAKE_CHAR_MODE_U8(c, m) | (c > 255 ? CHAR_MODE_EXT : 0))
#define CHAR_BLANK              MAKE_CHAR_MODE(0x20, 0)
#define CHAR_BYTE(x)            (x >> 8)
#define MODE_BYTE(x)            (x & 0xFF)
#define CHAR_IS_BLANK(x)        ((CHAR_BYTE(x) == 0x20 || CHAR_BYTE(x) == 0x00) && !CHAR_MODE_IS_EXT(MODE_BYTE(x)))
#define CHAR_MODE_EXT           (1 << 2)
#define CHAR_MODE_IS_EXT(m)     ((m) & CHAR_MODE_EXT)

// we write everything in osdCharacterGridBuffer and set a dirty bit
// in screenIsDirty to update only changed chars. This solution
// is faster than redrawing the whole screen on each frame.
static BITARRAY_DECLARE(screenIsDirty, MAX7456_BUFFER_CHARS_PAL);

//max chars to update in one idle
#define MAX_CHARS2UPDATE        10
#define BYTES_PER_CHAR2UPDATE   (7 * 2) // SPI regs + values for them

typedef struct max7456Registers_s {
    uint8_t vm0;
    uint8_t dmm;
} max7456Registers_t;

typedef struct max7456State_s {
    busDevice_t *dev;
    videoSystem_e videoSystem;
    bool isInitialized;
    bool mutex;
    uint8_t deviceType;
    max7456Registers_t registers;
} max7456State_t;

static max7456State_t state;

static bool max7456ReadVM0(uint8_t *vm0)
{
    return busRead(state.dev, MAX7456ADD_VM0 | MAX7456ADD_READ, vm0);
}

static bool max7456IsBusy(void)
{
    uint8_t status;

    if (busRead(state.dev, MAX7456ADD_STAT, &status)) {
        return status & STAT_NVR_BUSY;
    }
    // Read failed or busy
    return true;
}

// Wait until max7456IsBusy() returns false, toggling a LED on each iteration.
// Returns false if the chip is still busy after MAX_NVM_TIMEOUT_MS, which is
// always the case when it doesn't respond (e.g. on boards that don't power it
// from USB).
static bool max7456WaitUntilNoBusy(void)
{
    const timeMs_t start = millis();

    while (max7456IsBusy()) {
        if (millis() - start > MAX_NVM_TIMEOUT_MS) {
            return false;
        }
#ifdef LED0_TOGGLE
        LED0_TOGGLE;
#else
        LED1_TOGGLE;
#endif
    }

    return true;
}

// Sets whether the OSD drawing is enabled. Returns true iff
// changes were successfully performed.
static bool max7456OSDSetEnabled(bool enabled)
{
    if (enabled && !(state.registers.vm0 & OSD_ENABLE)) {
        state.registers.vm0 |= OSD_ENABLE;
    } else if (!enabled && (state.registers.vm0 & OSD_ENABLE)) {
        state.registers.vm0 &= ~OSD_ENABLE;
    } else {
        // No changes needed
        return false;
    }
    return busWrite(state.dev, MAX7456ADD_VM0, state.registers.vm0);
}

static bool max7456OSDIsEnabled(void)
{
    return state.registers.vm0 & OSD_ENABLE;
}

static void max7456Lock(void)
{
    while(state.mutex);

    state.mutex = true;
}

static void max7456Unlock(void)
{
    state.mutex = false;
}

static bool max7456TryLock(void)
{
    if (!state.mutex) {
        state.mutex = true;
        return true;
    }
    return false;
}

static int max7456PrepareBuffer(uint8_t * buf, size_t bufsize, int bufPtr, uint8_t add, uint8_t data)
{
    if ((size_t)bufPtr + 2 > bufsize) {
        BOUNDS_CHECK_FAILED();
        // Force a crash ASAP
        return INT_MAX;
    }
    buf[bufPtr++] = add;
    buf[bufPtr++] = data;
    return bufPtr;
}

static void max7456ApplyBusSpeed(void)
{
#if defined(MAX7456_SPI_SPEED)
    busSpeed_e speed = (MAX7456_SPI_SPEED <= BUS_SPEED_ULTRAFAST) ? MAX7456_SPI_SPEED : BUS_SPEED_STANDARD;
    busSetSpeed(state.dev, speed);
#else
    // Default safe speed for MAX7456
    busSetSpeed(state.dev, BUS_SPEED_STANDARD);
#endif
}

uint16_t max7456GetScreenSize(void)
{
    // Default to PAL while the display is not yet initialized. This
    // was the initial behavior and not all callers might be able to
    // deal with a zero returned from here.
    // TODO: Inspect all callers, make sure they can handle zero and
    // change this function to return zero before initialization.
    if (state.isInitialized && ((state.registers.vm0 & VIDEO_MODE_PAL) == 0)) {
        return MAX7456_BUFFER_CHARS_NTSC;
    }
    return MAX7456_BUFFER_CHARS_PAL;
}

uint8_t max7456GetRowsCount(void)
{
    if (!state.isInitialized) {
        // Not initialized yet
        return 0;
    }
    if (state.registers.vm0 & VIDEO_MODE_PAL) {
        return MAX7456_LINES_PAL;
    }

    return MAX7456_LINES_NTSC;
}

// The MS7456 programs its internal clock/PLL from the detected video mode;
// these registers are outside the MAX7456 register map. htotal is the video
// line length (1728 PAL / 1716 NTSC) and pixclk is the pixel clock in 10 kHz.
static bool ms7456ClockConfig(unsigned short htotal, unsigned short pixclk)
{
    // PLL VCO multiplier values and their encoded register dividers.
    const uint8_t pllMultipliers[25] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14, 16, 18, 20, 24, 28, 36, 40, 48, 56, 72, 80, 112, 144 };
    const uint8_t pllDividers[25] = { 0x0, 0x1, 0x24, 0x81, 0x40, 0xA4, 0x48, 0x82, 0x74, 0x41, 0xA5, 0xC8, 0x83, 0xF4, 0xC1, 0xA6, 0xC9, 0xF5, 0xC2, 0xA7, 0xCA, 0xF6, 0xC3, 0xCB, 0xF7 };
    uint32_t fVco;
    uint8_t regData;
    uint16_t regData16;
    uint8_t regVal;
    int i;

    busWrite(state.dev, 0x6E, 0x00);
    busWrite(state.dev, 0x6D, 0x10);
    busWrite(state.dev, 0x6E, 0x80);

    htotal -= 1;
    busWrite(state.dev, 0x77, (uint8_t)htotal);
    busWrite(state.dev, 0x78, (uint8_t)(htotal >> 8));

    for (i = 24; i >= 0; i--) {
        fVco = (uint32_t)pixclk * (uint32_t)pllMultipliers[i];
        if (fVco >= 60000UL && fVco < 84000UL) {
            busWrite(state.dev, 0x6D, 0x00);
            busWrite(state.dev, 0x7C, 0x02);
            break;
        }
    }

    if (i < 0) {
        return false;
    }

    busWrite(state.dev, 0x70, pllDividers[i]);
    regData = (27000000UL / 10000) / 100 / 3 - 1;   // post divider = 8
    busWrite(state.dev, 0x71, regData);
    regData16 = fVco * (regData + 1) / (27000000UL / 10000) - 5;

    busRead(state.dev, 0x78 | MAX7456ADD_READ, &regVal);
    regVal &= ~0xF0;
    busWrite(state.dev, 0x78, (uint8_t)(regData16 << 4) | regVal);
    busWrite(state.dev, 0x79, (uint8_t)(regData16 >> 4));

    if (pllMultipliers[i] <= 7) {
        regData = 1;
    } else if (pllMultipliers[i] <= 14) {
        regData = 2;
    } else {
        regData = 3;
    }
    busWrite(state.dev, 0x74, regData);
    busWrite(state.dev, 0x76, 0x2D);
    busWrite(state.dev, 0x75, 0x0C);
    busWrite(state.dev, 0x6D, 0x40);
    busWrite(state.dev, 0x6E, 0x81);
    delay(10);   // MS7456 PLL lock time

    return true;
}

//because MAX7456 need some time to detect video system etc. we need to wait for a while to initialize it at startup
//and in case of restart we need to reinitialize chip. Note that we can't touch osdCharacterGridBuffer here, since
//it might already have some data by the first time this function is called.
static void max7456ReInit(void)
{
    uint8_t buf[2 * 2];
    int bufPtr = 0;
    uint8_t statVal;


    // Check if device is available
    if (state.dev == NULL) {
        return;
    }

    uint8_t vm0Mode;

    switch (state.videoSystem) {
        case PAL:
            vm0Mode = VIDEO_MODE_PAL;
            break;
        case NTSC:
            vm0Mode = VIDEO_MODE_NTSC;
            break;
        default:
            busRead(state.dev, MAX7456ADD_STAT, &statVal);
            if (VIN_IS_PAL(statVal)) {
                vm0Mode = VIDEO_MODE_PAL;
            } else if (VIN_IS_NTSC_alt(statVal)) {
                vm0Mode = VIDEO_MODE_NTSC;
            } else if ( millis() > MAX_SYNC_WAIT_MS) {
                // Detection timed out, default to PAL
                vm0Mode = VIDEO_MODE_PAL;
            } else {
                // No signal detected yet, wait for detection timeout
                return;
            }
    }

    state.registers.vm0 = vm0Mode | OSD_ENABLE;

    // The MS7456 needs its clock/PLL programmed for the detected video mode.
    if (state.deviceType == MAX7456_DEVICE_TYPE_MS) {
        if (vm0Mode & VIDEO_MODE_PAL) {
            ms7456ClockConfig(1728, 2700);
        } else {
            ms7456ClockConfig(1716, 2700);
        }
    }

    // Enable OSD drawing and clear the display
    bufPtr = max7456PrepareBuffer(buf, sizeof(buf), bufPtr, MAX7456ADD_VM0, state.registers.vm0);
    if (state.deviceType != MAX7456_DEVICE_TYPE_MS) {
        bufPtr = max7456PrepareBuffer(buf, sizeof(buf), bufPtr, MAX7456ADD_DMM, DMM_CLEAR_DISPLAY);
    }

    // Transfer data to SPI
    busTransfer(state.dev, NULL, buf, bufPtr);

    // force redrawing all screen
    BITARRAY_SET_ALL(screenIsDirty);
    if (!state.isInitialized) {
        max7456RefreshAll();
        state.isInitialized = true;
    }
}

//here we init only CS and try to init MAX for first time
void max7456Init(const videoSystem_e videoSystem)
{
    uint8_t buf[(MAX7456_LINES_PAL + 1) * 2];
    int bufPtr;
    state.dev = busDeviceInit(BUSTYPE_SPI, DEVHW_MAX7456, 0, OWNER_OSD);

    if (state.dev == NULL) {
        return;
    }

    max7456ApplyBusSpeed();

    // force soft reset on Max7456
    busWrite(state.dev, MAX7456ADD_VM0, MAX7456_RESET);

    // DMM defaults to all zeroes on reset
    state.registers.dmm = 0;
    state.videoSystem = videoSystem;

    // Set screen buffer to all blanks
    for (uint_fast16_t ii = 0; ii < ARRAYLEN(osdCharacterGridBuffer); ii++) {
        osdCharacterGridBuffer[ii] = CHAR_BLANK;
    }

    // Wait for software reset to finish
    timeMs_t timeout = millis() + MAX_RESET_TIMEOUT_MS;
    while(max7456ReadVM0(&state.registers.vm0) &&
        (state.registers.vm0 | MAX7456_RESET) &&
        millis() < timeout);

    // Detect the chip variant: MAX7456 (256 chars), AT7456E/AB7456 (512 chars),
    // or MS7456 (MAX7456-compatible, 512 chars, identified by its device ID).
    {
        uint8_t cmal;
        uint8_t id1, id2;

        busWrite(state.dev, MAX7456ADD_CMAL, (1 << 6)); // CA[8] bit
        busRead(state.dev, MAX7456ADD_CMAL | MAX7456ADD_READ, &cmal);

        if (cmal & (1 << 6)) {
            busRead(state.dev, MS7456ADD_ID1 | MAX7456ADD_READ, &id1);
            busRead(state.dev, MS7456ADD_ID2 | MAX7456ADD_READ, &id2);
            if (id1 == MS7456_ID1 && id2 == MS7456_ID2) {
                state.deviceType = MAX7456_DEVICE_TYPE_MS;
            } else {
                state.deviceType = MAX7456_DEVICE_TYPE_AT;
            }
        } else {
            state.deviceType = MAX7456_DEVICE_TYPE_MAX;
        }
    }

    // Set all rows to same charactor black/white level. We
    // can do this without finding wether the display is PAL
    // NTSC because all the brightness registers can be written
    // regardless of the video mode.
    bufPtr = 0;
    for (int ii = 0; ii < MAX7456_LINES_PAL; ii++) {
        bufPtr = max7456PrepareBuffer(buf, sizeof(buf), bufPtr, MAX7456ADD_RB0 + ii, MAX7456_BWBRIGHTNESS);
    }

    // Set the blink duty cycle
    bufPtr = max7456PrepareBuffer(buf, sizeof(buf), bufPtr, MAX7456ADD_VM1, BLINK_DUTY_CYCLE_50_50 | BLINK_TIME_3 | BACKGROUND_BRIGHTNESS_28);
    busTransfer(state.dev, NULL, buf, bufPtr);

    // MS7456-specific initialisation.
    if (state.deviceType == MAX7456_DEVICE_TYPE_MS) {
        busWrite(state.dev, MAX7456ADD_OSDM, 0x00);    // Rise and Fall Time
        busWrite(state.dev, 0x58, 0x45);               // SW bypass en
        busWrite(state.dev, 0x61, 0x13);               // OSD enable delay
    }
}

void max7456ClearScreen(void)
{
    for (uint_fast16_t ii = 0; ii < ARRAYLEN(osdCharacterGridBuffer); ii++) {
        if (osdCharacterGridBuffer[ii] != CHAR_BLANK) {
            osdCharacterGridBuffer[ii] = CHAR_BLANK;
            bitArraySet(screenIsDirty, ii);
        }
    }
}

void max7456WriteChar(uint8_t x, uint8_t y, uint16_t c, uint8_t mode)
{
    unsigned pos = y * MAX7456_CHARS_PER_LINE + x;
    uint16_t val = MAKE_CHAR_MODE(c, mode);
    if (pos < ARRAYLEN(osdCharacterGridBuffer)) {
        if (osdCharacterGridBuffer[pos] != val) {
            osdCharacterGridBuffer[pos] = val;
            bitArraySet(screenIsDirty, pos);
        }
    } else {
        BOUNDS_CHECK_FAILED();
    }
}

bool max7456ReadChar(uint8_t x, uint8_t y, uint16_t *c, uint8_t *mode)
{
    unsigned pos = y * MAX7456_CHARS_PER_LINE + x;
    if (pos < ARRAYLEN(osdCharacterGridBuffer)) {
        uint16_t val = osdCharacterGridBuffer[pos];
        *c = CHAR_BYTE(val);
        *mode = MODE_BYTE(val);
        if (CHAR_MODE_IS_EXT(*mode)) {
            *c |= 1 << 8;
            *mode &= ~CHAR_MODE_EXT;
        }
        return true;
    }
    BOUNDS_CHECK_FAILED();
    return false;
}

void max7456Write(uint8_t x, uint8_t y, const char *buff, uint8_t mode)
{
    uint8_t i = 0;
    uint16_t c;
    unsigned pos = y * MAX7456_CHARS_PER_LINE + x;
    for (i = 0; *buff; i++, buff++, pos++) {
        //do not write past screen's end of line
        if (x + i >= MAX7456_CHARS_PER_LINE) {
            break;
        }
        c = MAKE_CHAR_MODE_U8(*buff, mode);
        if (pos < ARRAYLEN(osdCharacterGridBuffer)) {
            if (osdCharacterGridBuffer[pos] != c) {
                osdCharacterGridBuffer[pos] = c;
                bitArraySet(screenIsDirty, pos);
            }
        } else {
            BOUNDS_CHECK_FAILED();
        }
    }
}

// The MS7456 does not use the DMM attribute/clear path, so each dirty
// character is written directly to display memory. Blink, invert, solid-bg
// and characters beyond 255 are therefore ignored on the MS7456.
static bool max7456DrawScreenPartialMS(void)
{
    int next;
    size_t pos;
    uint_fast16_t updatedCharCount = 0;

    for (pos = 0; pos < ARRAYLEN(osdCharacterGridBuffer);) {
        next = BITARRAY_FIND_FIRST_SET(screenIsDirty, pos);
        if (next < 0) {
            break;
        }
        pos = next;
        if (pos >= ARRAYLEN(osdCharacterGridBuffer)) {
            BOUNDS_CHECK_FAILED();
        }

        uint8_t chr = CHAR_BYTE(osdCharacterGridBuffer[pos]);
        if (chr == 0xff) {
            chr = ' ';
        }

        max7456OSDSetEnabled(false);

        busWrite(state.dev, MAX7456ADD_DMAH, pos >> 8);
        busWrite(state.dev, MAX7456ADD_DMAL, pos & 0xff);
        busWrite(state.dev, MAX7456ADD_DMDI, chr);

        max7456OSDSetEnabled(true);

        bitArrayClr(screenIsDirty, pos);
        if (++updatedCharCount == MAX_CHARS2UPDATE) {
            break;
        }
        pos++;
    }

    return updatedCharCount > 0;
}

// Must be called with the lock held. Returns whether any new characters
// were drawn.
static bool max7456DrawScreenPartial(void)
{
    if (state.deviceType == MAX7456_DEVICE_TYPE_MS) {
        return max7456DrawScreenPartialMS();
    }

    uint8_t spiBuff[MAX_CHARS2UPDATE * BYTES_PER_CHAR2UPDATE];
    int bufPtr = 0;
    size_t pos;
    uint_fast16_t updatedCharCount;
    uint8_t charMode;
    int next;

    for (pos = 0, updatedCharCount = 0; pos < ARRAYLEN(osdCharacterGridBuffer);) {
        next = BITARRAY_FIND_FIRST_SET(screenIsDirty, pos);
        if (next < 0) {
            // No more dirty chars.
            break;
        }
        pos = next;
        if (pos >= ARRAYLEN(osdCharacterGridBuffer)) {
            BOUNDS_CHECK_FAILED();
        }

        // Found one dirty character to send
        uint8_t ph = pos >> 8;
        uint8_t pl = pos & 0xff;

        charMode = MODE_BYTE(osdCharacterGridBuffer[pos]);
        uint8_t chr = CHAR_BYTE(osdCharacterGridBuffer[pos]);
        if (CHAR_MODE_IS_EXT(charMode)) {
            if (!DMM_IS_8BIT_MODE(state.registers.dmm)) {
                state.registers.dmm |= DMM_8BIT_MODE;
                bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_DMM, state.registers.dmm);
            }

            bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_DMAH, ph | DMAH_8_BIT_DMDI_IS_CHAR_ATTR);
            bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_DMAL, pl);
            // Attribute bit positions on DMDI are 2 bits up relative to DMM.
            // DMM uses [5:3] while DMDI uses [7:4] - one bit more for referencing
            // characters in the [256, 511] range (which is not possible via DMM).
            // Since we write mostly to DMM, the internal representation uses
            // the format of the former and we shift it up here.
            bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_DMDI, charMode << 2);

            bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_DMAH, ph);
            bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_DMAL, pl);
            bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_DMDI, chr);

        } else {
            if (DMM_IS_8BIT_MODE(state.registers.dmm) || (DMM_CHAR_MODE_MASK & state.registers.dmm) != charMode) {
                state.registers.dmm &= ~DMM_8BIT_MODE;
                state.registers.dmm = (state.registers.dmm & ~DMM_CHAR_MODE_MASK) | charMode;
                // Send the attributes for the character run. They
                // will be applied to all characters until we change
                // the DMM register.
                bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_DMM, state.registers.dmm);
            }

            bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_DMAH, ph);
            bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_DMAL, pl);
            bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_DMDI, chr);
        }

        bitArrayClr(screenIsDirty, pos);
        if (++updatedCharCount == MAX_CHARS2UPDATE) {
            break;
        }
        // Start next search at next bit
        pos++;
    }

    if (bufPtr) {
        busTransfer(state.dev, NULL, spiBuff, bufPtr);
        return true;
    }
    return false;
}

// Must be called with the lock held
static void max7456StallCheck(void)
{
    static uint32_t lastSigCheckMs = 0;
    static uint32_t videoDetectTimeMs = 0;

    uint8_t vm0;
    uint8_t statReg;

    if (!state.isInitialized || !max7456ReadVM0(&vm0) || vm0 != state.registers.vm0) {
        max7456ReInit();
        return;
    }

    if (state.videoSystem == VIDEO_SYSTEM_AUTO) {
        timeMs_t nowMs = millis();
        if ((nowMs - lastSigCheckMs) > MAX7456_SIGNAL_CHECK_INTERVAL_MS) {

            // Adjust output format based on the current input format.
            busRead(state.dev, MAX7456ADD_STAT, &statReg);

            if (statReg & STAT_LOS) {
                videoDetectTimeMs = 0;
            } else {
                if ((VIN_IS_PAL(statReg) && VIDEO_MODE_IS_NTSC(state.registers.vm0))
                    || (VIN_IS_NTSC_alt(statReg) && VIDEO_MODE_IS_PAL(state.registers.vm0))) {
                    if (videoDetectTimeMs) {
                        if (nowMs - videoDetectTimeMs > VIDEO_SIGNAL_DEBOUNCE_MS) {
                            max7456ReInit();
                        }
                    } else {
                        // Wait for signal to stabilize
                        videoDetectTimeMs = nowMs;
                    }
                }
            }

            lastSigCheckMs = nowMs;
        }
    }
}

void max7456Update(void)
{
    // Check if device is available
    if (state.dev == NULL) {
        return;
    }

    if ((max7456OSDIsEnabled() && max7456TryLock()) || !state.isInitialized) {
        // (Re)Initialize MAX7456 at startup or stall is detected.
        max7456StallCheck();
        if (state.isInitialized) {
            max7456DrawScreenPartial();
        }
        max7456Unlock();
    }
}

// this function redraws the whole display at once and
// might a long time to complete. It should not the used
// when copter is armed.
void max7456RefreshAll(void)
{
    uint8_t dmm;

    // Check if device is available
    if (state.dev == NULL) {
        return;
    }

    if (max7456TryLock()) {

        // MS7456 does not support DMM_CLEAR_DISPLAY, so skip the clear command.
        if (state.deviceType != MAX7456_DEVICE_TYPE_MS) {
            // Issue an OSD clear command
            busRead(state.dev, MAX7456ADD_DMM | MAX7456ADD_READ, &dmm);
            busWrite(state.dev, MAX7456ADD_DMM, state.registers.dmm | DMM_CLEAR_DISPLAY);

            // Wait for clear to complete (20us). Bounded: on the LionBee the OSD
            // chip never reports the bit cleared (DMM reads back 0x06), and an
            // unbounded wait here stalls the whole scheduler, USB/MSP included.
            // Betaflight does not poll this bit at all.
            const timeUs_t clearStart = micros();
            while (1) {
                 busRead(state.dev, MAX7456ADD_DMM | MAX7456ADD_READ, &dmm);
                 if (!(dmm & DMM_CLEAR_DISPLAY)) {
                     state.registers.dmm = dmm;
                     break;
                 }
                 if (cmpTimeUs(micros(), clearStart) > MAX7456_CLEAR_TIMEOUT_US) {
                     // Keep the shadow as written: the readback is not trustworthy here
                     // (0x06 has bit 1 set, which would turn every later clear into a
                     // deferred VSYNC clear that can erase freshly drawn characters).
                     break;
                 }
            }
        }

        // Mark characters as dirty. The MS7456 has no DMM clear command, so
        // every position (including blanks) is rewritten to erase stale chars.
        BITARRAY_CLR_ALL(screenIsDirty);
        if (state.deviceType == MAX7456_DEVICE_TYPE_MS) {
            BITARRAY_SET_ALL(screenIsDirty);
        } else {
            for (unsigned ii = 0; ii < ARRAYLEN(osdCharacterGridBuffer); ii++) {
                if (!CHAR_IS_BLANK(osdCharacterGridBuffer[ii])) {
                    bitArraySet(screenIsDirty, ii);
                }
            }
        }

        // Now perform partial writes until there are no dirty ones
        while(max7456DrawScreenPartial());

        max7456Unlock();
    }
}

bool max7456ReadNvm(uint16_t char_address, osdCharacter_t *chr)
{
    // Check if device is available
    if (state.dev == NULL) {
        return false;
    }

    max7456Lock();
    // OSD must be disabled to read or write to NVM
    bool enabled = max7456OSDSetEnabled(false);

    busWrite(state.dev, MAX7456ADD_CMAH, char_address);
    if (char_address > 255) {
        // AT7456E and AB7456 have 512 characters of NVM.
        // To read/write to NVM they use CMAL[6] as the
        // high bits of the character address.
        uint8_t addr_h = char_address >> 8;
        busWrite(state.dev, MAX7456ADD_CMAL, addr_h << 6);
    }
    busWrite(state.dev, MAX7456ADD_CMM, READ_NVR);

    const bool ready = max7456WaitUntilNoBusy();

    if (ready) {
        for (unsigned ii = 0; ii < OSD_CHAR_VISIBLE_BYTES; ii++) {
            busWrite(state.dev, MAX7456ADD_CMAL, ii);
            busRead(state.dev, MAX7456ADD_CMDO, &chr->data[ii]);
        }
    }

    max7456OSDSetEnabled(enabled);
    max7456Unlock();
    return ready;
}

bool max7456WriteNvm(uint16_t char_address, const osdCharacter_t *chr)
{
    uint8_t spiBuff[(sizeof(chr->data) * 2 + 2) * 2];
    int bufPtr = 0;

    // Check if device is available
    if (state.dev == NULL) {
        return false;
    }

    max7456Lock();
    // OSD must be disabled to read or write to NVM
    max7456OSDSetEnabled(false);

    bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_CMAH, char_address & 0xFF); // set start address high

    uint8_t or_val = 0;
    if (char_address > 255) {
        // AT7456E and AB7456 have 512 characters of NVM.
        // To read/write to NVM they use CMAL[6] as the
        // high bit of the character address.
        //
        // Instead of issuing an additional write to CMAL when
        // we're done uploading to shadow RAM, we set the high
        // bits of CMAL on every write since they have no side
        // effects while writing from CMDI to RAM and when we
        // issue the copy command to NVM, CMAL[6] is already
        // set.
        uint8_t addr_h = char_address >> 8;
        or_val = addr_h << 6;
    }

    for (unsigned x = 0; x < OSD_CHAR_VISIBLE_BYTES; x++) {
        bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_CMAL, x | or_val); //set start address low
        bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_CMDI, chr->data[x]);
    }

    // transfer 54 bytes from shadow ram to NVM
    bufPtr = max7456PrepareBuffer(spiBuff, sizeof(spiBuff), bufPtr, MAX7456ADD_CMM, WRITE_NVR);

    busTransfer(state.dev, NULL, spiBuff, bufPtr);

    const bool written = max7456WaitUntilNoBusy();

    /* XXX: Don't call max7456OSDEnable(), it's intentionally ommited.
     * If we continue drawing while characters are being uploaded, we
     * get some corrupted characters from time to time. As a workaround,
     * we require a reboot after characters have been uploaded to NVM.
     */

    max7456Unlock();
    return written;
}


#endif
