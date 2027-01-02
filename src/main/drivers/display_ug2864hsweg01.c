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

#include <stdbool.h>
#include <stdint.h>
#include <string.h>


#include "platform.h"

#ifdef USE_OLED_UG2864

#include "drivers/bus.h"
#include "drivers/time.h"

#include "display_ug2864hsweg01.h"

#include "common/log.h"
#include "common/utils.h"

// OLED controller types (based on ss_oled detection)
typedef enum {
    OLED_CONTROLLER_UNKNOWN = 0,
    OLED_CONTROLLER_SSD1306,    // Most common 128x64/128x32
    OLED_CONTROLLER_SH1106,     // 132x64 with 2-pixel offset
    OLED_CONTROLLER_SH1107,     // 128x128 displays
    OLED_CONTROLLER_SSD1309,    // Similar to SSD1306
} oledControllerType_e;

static oledControllerType_e detectedController = OLED_CONTROLLER_UNKNOWN;

static const uint8_t multiWiiFont[][5] = { // Refer to "Times New Roman" Font Database... 5 x 7 font
        { 0x00, 0x00, 0x00, 0x00, 0x00 }, { 0x00, 0x00, 0x4F, 0x00, 0x00 }, //   (  1)  ! - 0x0021 Exclamation Mark
                { 0x00, 0x07, 0x00, 0x07, 0x00 }, //   (  2)  " - 0x0022 Quotation Mark
                { 0x14, 0x7F, 0x14, 0x7F, 0x14 }, //   (  3)  # - 0x0023 Number Sign
                { 0x24, 0x2A, 0x7F, 0x2A, 0x12 }, //   (  4)  $ - 0x0024 Dollar Sign
                { 0x23, 0x13, 0x08, 0x64, 0x62 }, //   (  5)  % - 0x0025 Percent Sign
                { 0x36, 0x49, 0x55, 0x22, 0x50 }, //   (  6)  & - 0x0026 Ampersand
                { 0x00, 0x05, 0x03, 0x00, 0x00 }, //   (  7)  ' - 0x0027 Apostrophe
                { 0x00, 0x1C, 0x22, 0x41, 0x00 }, //   (  8)  ( - 0x0028 Left Parenthesis
                { 0x00, 0x41, 0x22, 0x1C, 0x00 }, //   (  9)  ) - 0x0029 Right Parenthesis
                { 0x14, 0x08, 0x3E, 0x08, 0x14 }, //   ( 10)  * - 0x002A Asterisk
                { 0x08, 0x08, 0x3E, 0x08, 0x08 }, //   ( 11)  + - 0x002B Plus Sign
                { 0x00, 0x50, 0x30, 0x00, 0x00 }, //   ( 12)  , - 0x002C Comma
                { 0x08, 0x08, 0x08, 0x08, 0x08 }, //   ( 13)  - - 0x002D Hyphen-Minus
                { 0x00, 0x60, 0x60, 0x00, 0x00 }, //   ( 14)  . - 0x002E Full Stop
                { 0x20, 0x10, 0x08, 0x04, 0x02 }, //   ( 15)  / - 0x002F Solidus
                { 0x3E, 0x51, 0x49, 0x45, 0x3E }, //   ( 16)  0 - 0x0030 Digit Zero
                { 0x00, 0x42, 0x7F, 0x40, 0x00 }, //   ( 17)  1 - 0x0031 Digit One
                { 0x42, 0x61, 0x51, 0x49, 0x46 }, //   ( 18)  2 - 0x0032 Digit Two
                { 0x21, 0x41, 0x45, 0x4B, 0x31 }, //   ( 19)  3 - 0x0033 Digit Three
                { 0x18, 0x14, 0x12, 0x7F, 0x10 }, //   ( 20)  4 - 0x0034 Digit Four
                { 0x27, 0x45, 0x45, 0x45, 0x39 }, //   ( 21)  5 - 0x0035 Digit Five
                { 0x3C, 0x4A, 0x49, 0x49, 0x30 }, //   ( 22)  6 - 0x0036 Digit Six
                { 0x01, 0x71, 0x09, 0x05, 0x03 }, //   ( 23)  7 - 0x0037 Digit Seven
                { 0x36, 0x49, 0x49, 0x49, 0x36 }, //   ( 24)  8 - 0x0038 Digit Eight
                { 0x06, 0x49, 0x49, 0x29, 0x1E }, //   ( 25)  9 - 0x0039 Dight Nine
                { 0x00, 0x36, 0x36, 0x00, 0x00 }, //   ( 26)  : - 0x003A Colon
                { 0x00, 0x56, 0x36, 0x00, 0x00 }, //   ( 27)  ; - 0x003B Semicolon
                { 0x08, 0x14, 0x22, 0x41, 0x00 }, //   ( 28)  < - 0x003C Less-Than Sign
                { 0x14, 0x14, 0x14, 0x14, 0x14 }, //   ( 29)  = - 0x003D Equals Sign
                { 0x00, 0x41, 0x22, 0x14, 0x08 }, //   ( 30)  > - 0x003E Greater-Than Sign
                { 0x02, 0x01, 0x51, 0x09, 0x06 }, //   ( 31)  ? - 0x003F Question Mark
                { 0x32, 0x49, 0x79, 0x41, 0x3E }, //   ( 32)  @ - 0x0040 Commercial At
                { 0x7E, 0x11, 0x11, 0x11, 0x7E }, //   ( 33)  A - 0x0041 Latin Capital Letter A
                { 0x7F, 0x49, 0x49, 0x49, 0x36 }, //   ( 34)  B - 0x0042 Latin Capital Letter B
                { 0x3E, 0x41, 0x41, 0x41, 0x22 }, //   ( 35)  C - 0x0043 Latin Capital Letter C
                { 0x7F, 0x41, 0x41, 0x22, 0x1C }, //   ( 36)  D - 0x0044 Latin Capital Letter D
                { 0x7F, 0x49, 0x49, 0x49, 0x41 }, //   ( 37)  E - 0x0045 Latin Capital Letter E
                { 0x7F, 0x09, 0x09, 0x09, 0x01 }, //   ( 38)  F - 0x0046 Latin Capital Letter F
                { 0x3E, 0x41, 0x49, 0x49, 0x7A }, //   ( 39)  G - 0x0047 Latin Capital Letter G
                { 0x7F, 0x08, 0x08, 0x08, 0x7F }, //   ( 40)  H - 0x0048 Latin Capital Letter H
                { 0x00, 0x41, 0x7F, 0x41, 0x00 }, //   ( 41)  I - 0x0049 Latin Capital Letter I
                { 0x20, 0x40, 0x41, 0x3F, 0x01 }, //   ( 42)  J - 0x004A Latin Capital Letter J
                { 0x7F, 0x08, 0x14, 0x22, 0x41 }, //   ( 43)  K - 0x004B Latin Capital Letter K
                { 0x7F, 0x40, 0x40, 0x40, 0x40 }, //   ( 44)  L - 0x004C Latin Capital Letter L
                { 0x7F, 0x02, 0x0C, 0x02, 0x7F }, //   ( 45)  M - 0x004D Latin Capital Letter M
                { 0x7F, 0x04, 0x08, 0x10, 0x7F }, //   ( 46)  N - 0x004E Latin Capital Letter N
                { 0x3E, 0x41, 0x41, 0x41, 0x3E }, //   ( 47)  O - 0x004F Latin Capital Letter O
                { 0x7F, 0x09, 0x09, 0x09, 0x06 }, //   ( 48)  P - 0x0050 Latin Capital Letter P
                { 0x3E, 0x41, 0x51, 0x21, 0x5E }, //   ( 49)  Q - 0x0051 Latin Capital Letter Q
                { 0x7F, 0x09, 0x19, 0x29, 0x46 }, //   ( 50)  R - 0x0052 Latin Capital Letter R
                { 0x46, 0x49, 0x49, 0x49, 0x31 }, //   ( 51)  S - 0x0053 Latin Capital Letter S
                { 0x01, 0x01, 0x7F, 0x01, 0x01 }, //   ( 52)  T - 0x0054 Latin Capital Letter T
                { 0x3F, 0x40, 0x40, 0x40, 0x3F }, //   ( 53)  U - 0x0055 Latin Capital Letter U
                { 0x1F, 0x20, 0x40, 0x20, 0x1F }, //   ( 54)  V - 0x0056 Latin Capital Letter V
                { 0x3F, 0x40, 0x38, 0x40, 0x3F }, //   ( 55)  W - 0x0057 Latin Capital Letter W
                { 0x63, 0x14, 0x08, 0x14, 0x63 }, //   ( 56)  X - 0x0058 Latin Capital Letter X
                { 0x07, 0x08, 0x70, 0x08, 0x07 }, //   ( 57)  Y - 0x0059 Latin Capital Letter Y
                { 0x61, 0x51, 0x49, 0x45, 0x43 }, //   ( 58)  Z - 0x005A Latin Capital Letter Z
                { 0x00, 0x7F, 0x41, 0x41, 0x00 }, //   ( 59)  [ - 0x005B Left Square Bracket
                { 0x02, 0x04, 0x08, 0x10, 0x20 }, //   ( 60)  \ - 0x005C Reverse Solidus
                { 0x00, 0x41, 0x41, 0x7F, 0x00 }, //   ( 61)  ] - 0x005D Right Square Bracket
                { 0x04, 0x02, 0x01, 0x02, 0x04 }, //   ( 62)  ^ - 0x005E Circumflex Accent
                { 0x40, 0x40, 0x40, 0x40, 0x40 }, //   ( 63)  _ - 0x005F Low Line
                { 0x01, 0x02, 0x04, 0x00, 0x00 }, //   ( 64)  ` - 0x0060 Grave Accent
                { 0x20, 0x54, 0x54, 0x54, 0x78 }, //   ( 65)  a - 0x0061 Latin Small Letter A
                { 0x7F, 0x48, 0x44, 0x44, 0x38 }, //   ( 66)  b - 0x0062 Latin Small Letter B
                { 0x38, 0x44, 0x44, 0x44, 0x20 }, //   ( 67)  c - 0x0063 Latin Small Letter C
                { 0x38, 0x44, 0x44, 0x48, 0x7F }, //   ( 68)  d - 0x0064 Latin Small Letter D
                { 0x38, 0x54, 0x54, 0x54, 0x18 }, //   ( 69)  e - 0x0065 Latin Small Letter E
                { 0x08, 0x7E, 0x09, 0x01, 0x02 }, //   ( 70)  f - 0x0066 Latin Small Letter F
                { 0x06, 0x49, 0x49, 0x49, 0x3F }, //   ( 71)  g - 0x0067 Latin Small Letter G
                { 0x7F, 0x08, 0x04, 0x04, 0x78 }, //   ( 72)  h - 0x0068 Latin Small Letter H
                { 0x00, 0x44, 0x7D, 0x40, 0x00 }, //   ( 73)  i - 0x0069 Latin Small Letter I
                { 0x20, 0x40, 0x44, 0x3D, 0x00 }, //   ( 74)  j - 0x006A Latin Small Letter J
                { 0x7F, 0x10, 0x28, 0x44, 0x00 }, //   ( 75)  k - 0x006B Latin Small Letter K
                { 0x00, 0x41, 0x7F, 0x40, 0x00 }, //   ( 76)  l - 0x006C Latin Small Letter L
                { 0x7C, 0x04, 0x18, 0x04, 0x7C }, //   ( 77)  m - 0x006D Latin Small Letter M
                { 0x7C, 0x08, 0x04, 0x04, 0x78 }, //   ( 78)  n - 0x006E Latin Small Letter N
                { 0x38, 0x44, 0x44, 0x44, 0x38 }, //   ( 79)  o - 0x006F Latin Small Letter O
                { 0x7C, 0x14, 0x14, 0x14, 0x08 }, //   ( 80)  p - 0x0070 Latin Small Letter P
                { 0x08, 0x14, 0x14, 0x18, 0x7C }, //   ( 81)  q - 0x0071 Latin Small Letter Q
                { 0x7C, 0x08, 0x04, 0x04, 0x08 }, //   ( 82)  r - 0x0072 Latin Small Letter R
                { 0x48, 0x54, 0x54, 0x54, 0x20 }, //   ( 83)  s - 0x0073 Latin Small Letter S
                { 0x04, 0x3F, 0x44, 0x40, 0x20 }, //   ( 84)  t - 0x0074 Latin Small Letter T
                { 0x3C, 0x40, 0x40, 0x20, 0x7C }, //   ( 85)  u - 0x0075 Latin Small Letter U
                { 0x1C, 0x20, 0x40, 0x20, 0x1C }, //   ( 86)  v - 0x0076 Latin Small Letter V
                { 0x3C, 0x40, 0x30, 0x40, 0x3C }, //   ( 87)  w - 0x0077 Latin Small Letter W
                { 0x44, 0x28, 0x10, 0x28, 0x44 }, //   ( 88)  x - 0x0078 Latin Small Letter X
                { 0x0C, 0x50, 0x50, 0x50, 0x3C }, //   ( 89)  y - 0x0079 Latin Small Letter Y
                { 0x44, 0x64, 0x54, 0x4C, 0x44 }, //   ( 90)  z - 0x007A Latin Small Letter Z
                { 0x00, 0x08, 0x36, 0x41, 0x00 }, //   ( 91)  { - 0x007B Left Curly Bracket
                { 0x00, 0x00, 0x7F, 0x00, 0x00 }, //   ( 92)  | - 0x007C Vertical Line
                { 0x00, 0x41, 0x36, 0x08, 0x00 }, //   ( 93)  } - 0x007D Right Curly Bracket
                { 0x02, 0x01, 0x02, 0x04, 0x02 }, //   ( 94)  ~ - 0x007E Tilde
                { 0x3E, 0x55, 0x55, 0x41, 0x22 }, //   ( 95)  C - 0x0080 <Control>
                { 0x00, 0x00, 0x00, 0x00, 0x00 }, //   ( 96)    - 0x00A0 No-Break Space
                { 0x00, 0x00, 0x79, 0x00, 0x00 }, //   ( 97)  ! - 0x00A1 Inverted Exclamation Mark
                { 0x18, 0x24, 0x74, 0x2E, 0x24 }, //   ( 98)  c - 0x00A2 Cent Sign
                { 0x48, 0x7E, 0x49, 0x42, 0x40 }, //   ( 99)  L - 0x00A3 Pound Sign
                { 0x5D, 0x22, 0x22, 0x22, 0x5D }, //   (100)  o - 0x00A4 Currency Sign
                { 0x15, 0x16, 0x7C, 0x16, 0x15 }, //   (101)  Y - 0x00A5 Yen Sign
                { 0x00, 0x00, 0x77, 0x00, 0x00 }, //   (102)  | - 0x00A6 Broken Bar
                { 0x0A, 0x55, 0x55, 0x55, 0x28 }, //   (103)    - 0x00A7 Section Sign
                { 0x00, 0x01, 0x00, 0x01, 0x00 }, //   (104)  " - 0x00A8 Diaeresis
                { 0x00, 0x0A, 0x0D, 0x0A, 0x04 }, //   (105)    - 0x00AA Feminine Ordinal Indicator
                { 0x08, 0x14, 0x2A, 0x14, 0x22 }, //   (106) << - 0x00AB Left-Pointing Double Angle Quotation Mark
                { 0x04, 0x04, 0x04, 0x04, 0x1C }, //   (107)    - 0x00AC Not Sign
                { 0x00, 0x08, 0x08, 0x08, 0x00 }, //   (108)  - - 0x00AD Soft Hyphen
                { 0x01, 0x01, 0x01, 0x01, 0x01 }, //   (109)    - 0x00AF Macron
                { 0x00, 0x02, 0x05, 0x02, 0x00 }, //   (110)    - 0x00B0 Degree Sign
                { 0x44, 0x44, 0x5F, 0x44, 0x44 }, //   (111) +- - 0x00B1 Plus-Minus Sign
                { 0x00, 0x00, 0x04, 0x02, 0x01 }, //   (112)  ` - 0x00B4 Acute Accent
                { 0x7E, 0x20, 0x20, 0x10, 0x3E }, //   (113)  u - 0x00B5 Micro Sign
                { 0x06, 0x0F, 0x7F, 0x00, 0x7F }, //   (114)    - 0x00B6 Pilcrow Sign
                { 0x00, 0x18, 0x18, 0x00, 0x00 }, //   (115)  . - 0x00B7 Middle Dot
                { 0x00, 0x40, 0x50, 0x20, 0x00 }, //   (116)    - 0x00B8 Cedilla
                { 0x00, 0x0A, 0x0D, 0x0A, 0x00 }, //   (117)    - 0x00BA Masculine Ordinal Indicator
                { 0x22, 0x14, 0x2A, 0x14, 0x08 }, //   (118) >> - 0x00BB Right-Pointing Double Angle Quotation Mark
                { 0x17, 0x08, 0x34, 0x2A, 0x7D }, //   (119) /4 - 0x00BC Vulgar Fraction One Quarter
                { 0x17, 0x08, 0x04, 0x6A, 0x59 }, //   (120) /2 - 0x00BD Vulgar Fraction One Half
                { 0x30, 0x48, 0x45, 0x40, 0x20 }, //   (121)  ? - 0x00BE Inverted Question Mark
                { 0x42, 0x00, 0x42, 0x00, 0x42 }, //   (122)    - 0x00BF Horizontal Bargraph - 0 (empty)
                { 0x7E, 0x42, 0x00, 0x42, 0x00 }, //   (123)    - 0x00C0 Horizontal Bargraph - 1
                { 0x7E, 0x7E, 0x00, 0x42, 0x00 }, //   (124)    - 0x00C1 Horizontal Bargraph - 2
                { 0x7E, 0x7E, 0x7E, 0x42, 0x00 }, //   (125)    - 0x00C2 Horizontal Bargraph - 3
                { 0x7E, 0x7E, 0x7E, 0x7E, 0x00 }, //   (126)    - 0x00C3 Horizontal Bargraph - 4
                { 0x7E, 0x7E, 0x7E, 0x7E, 0x7E }, //   (127)    - 0x00C4 Horizontal Bargraph - 5 (full)
                { 0x5A, 0x00, 0x00, 0x00, 0x5A }, //   (128)    - 0x00C5 Vertical Bargraph - 0 (empty)
                { 0x5A, 0x40, 0x40, 0x40, 0x5A }, //   (129)    - 0x00C6 Vertical Bargraph - 1
                { 0x7A, 0x60, 0x60, 0x60, 0x7A }, //   (130)    - 0x00C7 Vertical Bargraph - 2
                { 0x7A, 0x70, 0x70, 0x70, 0x7A }, //   (131)    - 0x00C8 Vertical Bargraph - 3
                { 0x7A, 0x78, 0x78, 0x78, 0x7A }, //   (131)    - 0x00C8 Vertical Bargraph - 4
                { 0x7A, 0x7C, 0x7C, 0x7C, 0x7A }, //   (131)    - 0x00C8 Vertical Bargraph - 5
                { 0x7A, 0x7E, 0x7E, 0x7E, 0x7A }, //   (131)    - 0x00C8 Vertical Bargraph - 6 (full)
        };

// #define OLED_address   0x3C     // OLED at address 0x3C in 7bit

static busDevice_t *busDev = NULL;

/*
 * The display shows text and, on request, one RLE compressed bitmap. The driver keeps the character codes of the
 * 21 x 8 text cells and no copy of the panel's pixels. The drawing calls only write into the text buffer and never
 * wait for the bus; i2c_OLED_pump() streams the pixel columns that changed, one non-blocking transfer at a time: a
 * 3 byte page/column address run, then runs of up to OLED_TX_CHUNK_SIZE data bytes rendered from the text buffer
 * and the font when the chunk is built. A bitmap is streamed ahead of the text, a page at a time, decoded from its
 * RLE data chunk by chunk. The dashboard task calls the pump every millisecond while there is work. A character
 * written while its columns are on the wire is marked dirty again and goes out on the next round, a character
 * rewritten with the same code costs nothing.
 */
#define OLED_PAGE_COUNT         (SCREEN_HEIGHT / 8)
#define OLED_TX_CHUNK_SIZE      15      // with the control byte this fits the smallest I2C controller FIFO (RP2350)
#define OLED_CONTROL_COMMANDS   0x00    // Co = 0, D/C = 0: a run of command bytes follows
#define OLED_CONTROL_DATA       0x40    // Co = 0, D/C = 1: a run of display data follows
#define OLED_ERROR_BACKOFF_US   200000  // after a lost chunk leave the bus alone for a while, a dead display must not hog it
#define OLED_START_TIMEOUT_US   20000   // starts refused for this long: the bus is held, the chunk counts as lost
#define OLED_FONT_FIRST_CODE    32      // character code of multiWiiFont[0]
#define OLED_CELL_UNKNOWN       0       // not a font code: the panel shows something else than a character in the cell

typedef struct {
    const uint8_t *next;                // next byte of the RLE data to read
    uint8_t value;
    uint8_t count;                      // columns still to be filled with value
} oledRleState_t;

static uint8_t oledText[OLED_PAGE_COUNT][SCREEN_CHARACTER_COLUMN_COUNT];
static uint8_t oledDirtyFirst[OLED_PAGE_COUNT];     // first changed column of the page, SCREEN_WIDTH when the page is clean
static uint8_t oledDirtyLast[OLED_PAGE_COUNT];      // last changed column of the page

// Text cursor, advanced by i2c_OLED_send_char()
static uint8_t oledCursorRow = 0;
static uint8_t oledCursorCell = 0;

// The bitmap being shown
static uint8_t oledBitmapPagesLeft = 0;             // pages not yet taken as a run
static uint8_t oledBitmapPage = 0;                  // the next of them
static oledRleState_t oledRle;
static oledRleState_t oledRleAtChunkStart;          // RLE data cannot be re-read from the middle: where a lost chunk resumes

// The run of columns being streamed and the chunk of it on the wire
static bool oledRunActive = false;
static bool oledRunIsBitmap = false;
static bool oledRunNeedsAddress = true;             // the next chunk has to set the page / column address
static uint8_t oledRunPage = 0;
static uint8_t oledRunCol = 0;                      // next column of the run to send
static uint8_t oledRunEnd = 0;                      // one past the last column of the run
static uint8_t oledTxBuf[OLED_TX_CHUNK_SIZE];       // the chunk, must outlive its transfer
static uint8_t oledChunkLen = 0;                    // > 0: chunk built, waiting for the bus or in flight
static bool oledChunkIsCmd = false;
static uint8_t oledChunkCol = 0;                    // first column carried by a data chunk, redone after a bus error
static bool oledTransferPending = false;
static bool oledBackoffActive = false;              // a chunk was lost, oledRetryAtUs is valid
static timeUs_t oledRetryAtUs = 0;                  // no transfer is started before this time
static bool oledStartRefused = false;               // the bus refused the chunk, oledRefusedSinceUs is valid
static timeUs_t oledRefusedSinceUs = 0;

// SH1106 has 132-wide GDDRAM but only 128 columns are visible; the first
// 2 columns are hidden, so writes must start 2 columns in. Other controllers
// use the full visible width and need no offset.
static uint8_t oledColumnOffset(void)
{
    return (detectedController == OLED_CONTROLLER_SH1106) ? 2 : 0;
}

static bool oledHasGlyph(uint8_t code)
{
    return (uint8_t)(code - OLED_FONT_FIRST_CODE) < ARRAYLEN(multiWiiFont);
}

// A code without a glyph shows as a blank
static const uint8_t *oledGlyph(uint8_t code)
{
    return multiWiiFont[oledHasGlyph(code) ? code - OLED_FONT_FIRST_CODE : 0];
}

static void oledMarkDirty(uint8_t page, uint8_t first, uint8_t last)
{
    if (first < oledDirtyFirst[page]) {
        oledDirtyFirst[page] = first;
    }
    if (last > oledDirtyLast[page]) {
        oledDirtyLast[page] = last;
    }
}

static void oledMarkClean(uint8_t page)
{
    oledDirtyFirst[page] = SCREEN_WIDTH;
    oledDirtyLast[page] = 0;
}

static void oledResetState(void)
{
    oledTransferPending = false;
    oledChunkLen = 0;
    oledRunActive = false;
    oledRunIsBitmap = false;
    oledRunNeedsAddress = true;
    oledBitmapPagesLeft = 0;
    oledBackoffActive = false;
    oledStartRefused = false;
    oledCursorRow = 0;
    oledCursorCell = 0;
    for (uint8_t page = 0; page < OLED_PAGE_COUNT; page++) {
        oledMarkClean(page);
    }
}

static uint8_t oledRleNextByte(oledRleState_t *rle)
{
    if (rle->count == 0) {
        rle->value = *rle->next++;
        if (rle->value == *rle->next) {
            // A value twice in a row is followed by its repeat count
            rle->next++;
            rle->count = *rle->next++;
        } else {
            rle->count = 1;
        }
    }
    rle->count--;
    return rle->value;
}

// The two columns right of the last cell and the gap after every character are blank
static void oledRenderText(uint8_t page, uint8_t col, uint8_t len)
{
    for (uint8_t i = 0; i < len; i++, col++) {
        const uint8_t cell = col / CHARACTER_WIDTH_TOTAL;
        const uint8_t glyphCol = col % CHARACTER_WIDTH_TOTAL;
        const bool blank = cell >= SCREEN_CHARACTER_COLUMN_COUNT || glyphCol >= FONT_WIDTH;
        oledTxBuf[i] = blank ? 0 : oledGlyph(oledText[page][cell])[glyphCol];
    }
}

static bool oledColumnIsUnknown(uint8_t page, uint8_t col)
{
    const uint8_t cell = col / CHARACTER_WIDTH_TOTAL;
    return cell < SCREEN_CHARACTER_COLUMN_COUNT && oledText[page][cell] == OLED_CELL_UNKNOWN;
}

// Takes dirty columns of the page as the run to stream. The text buffer does not know what a cell under a bitmap
// shows, so such a cell is never sent: the run starts after it and ends in front of the next one
static bool oledTakeTextRun(uint8_t page)
{
    uint8_t first = oledDirtyFirst[page];
    const uint8_t last = oledDirtyLast[page];
    while (first <= last && oledColumnIsUnknown(page, first)) {
        first++;
    }
    if (first > last) {
        oledMarkClean(page);
        return false;
    }

    uint8_t end = first + 1;
    while (end <= last && !oledColumnIsUnknown(page, end)) {
        end++;
    }
    if (end <= last) {
        oledDirtyFirst[page] = end;     // the rest of the page is left for the next run
    } else {
        oledMarkClean(page);            // writes from now on mark the page dirty again
    }
    oledRunPage = page;
    oledRunCol = first;
    oledRunEnd = end;
    return true;
}

// The next run: the bitmap's pages first, then the dirty columns of the first changed page
static bool oledTakeRun(void)
{
    oledRunNeedsAddress = true;
    if (oledBitmapPagesLeft > 0) {
        oledBitmapPagesLeft--;
        oledRunIsBitmap = true;
        oledRunPage = oledBitmapPage;
        oledBitmapPage = (oledBitmapPage + 1) % OLED_PAGE_COUNT;
        oledRunCol = 0;
        oledRunEnd = SCREEN_WIDTH;
        return true;
    }

    oledRunIsBitmap = false;
    for (uint8_t page = 0; page < OLED_PAGE_COUNT; page++) {
        if (oledTakeTextRun(page)) {
            return true;
        }
    }
    return false;
}

// Forgets the run in progress. A chunk already on the bus cannot be recalled; what is drawn next overwrites it
static void oledDropRun(void)
{
    oledRunActive = false;
    oledRunIsBitmap = false;
    if (!oledTransferPending) {
        oledChunkLen = 0;
        oledStartRefused = false;
    }
}

static void oledAbortBitmap(void)
{
    oledBitmapPagesLeft = 0;
    if (oledRunIsBitmap) {
        oledDropRun();
    }
}

// The chunk did not reach the display and its column pointer is unknown: redo the columns, address again
static void oledChunkLost(void)
{
    oledChunkLen = 0;
    if (!oledChunkIsCmd) {
        if (oledRunIsBitmap) {
            oledRle = oledRleAtChunkStart;
            oledRunCol = oledChunkCol;
            oledRunActive = true;
        } else {
            oledMarkDirty(oledRunPage, oledChunkCol, oledRunCol - 1);
        }
    }
    oledRunNeedsAddress = true;
    oledRetryAtUs = micros() + OLED_ERROR_BACKOFF_US;
    oledBackoffActive = true;
}

static void oledBuildAddressChunk(void)
{
    const uint8_t pixelCol = oledRunCol + oledColumnOffset();
    oledTxBuf[0] = 0xB0 + oledRunPage;                  // set page address
    oledTxBuf[1] = 0x00 + (pixelCol & 0x0F);            // set low column address
    oledTxBuf[2] = 0x10 + ((pixelCol >> 4) & 0x0F);     // set high column address
    oledChunkLen = 3;
    oledChunkIsCmd = true;
    oledRunNeedsAddress = false;
}

static void oledBuildDataChunk(void)
{
    const uint8_t remaining = oledRunEnd - oledRunCol;
    oledChunkLen = (remaining > OLED_TX_CHUNK_SIZE) ? OLED_TX_CHUNK_SIZE : remaining;
    oledChunkIsCmd = false;
    oledChunkCol = oledRunCol;
    if (oledRunIsBitmap) {
        oledRleAtChunkStart = oledRle;
        for (uint8_t i = 0; i < oledChunkLen; i++) {
            oledTxBuf[i] = oledRleNextByte(&oledRle);
        }
    } else {
        oledRenderText(oledRunPage, oledRunCol, oledChunkLen);
    }
    oledRunCol += oledChunkLen;
    if (oledRunCol >= oledRunEnd) {
        oledRunActive = false;                          // the run is complete once this chunk is out
    }
}

bool i2c_OLED_pump(void)
{
    if (!busDev) {
        return false;
    }

    if (oledTransferPending) {
        bool busError = false;
        if (busIsBusy(busDev, &busError)) {
            return true;                            // chunk still on the bus
        }
        oledTransferPending = false;
        oledChunkLen = 0;
        if (busError) {
            oledChunkLost();
        }
    }

    if (oledChunkLen == 0) {
        // cmpTimeUs() is only good for about 35 minutes around the deadline, so a stale one must not be compared
        if (oledBackoffActive) {
            if (cmpTimeUs(micros(), oledRetryAtUs) < 0) {
                return false;                       // backing off after a lost chunk, the rest waits
            }
            oledBackoffActive = false;
        }

        if (!oledRunActive) {
            if (!oledTakeRun()) {
                return false;
            }
            oledRunActive = true;
        }

        if (oledRunNeedsAddress) {
            oledBuildAddressChunk();
        } else {
            oledBuildDataChunk();
        }
    }

    // The chunk stays in the buffer until the bus takes it
    oledTransferPending = busWriteBufStart(busDev, oledChunkIsCmd ? OLED_CONTROL_COMMANDS : OLED_CONTROL_DATA, oledTxBuf, oledChunkLen);
    if (oledTransferPending) {
        oledStartRefused = false;
    } else if (!oledStartRefused) {
        oledStartRefused = true;
        oledRefusedSinceUs = micros();
    } else if (cmpTimeUs(micros(), oledRefusedSinceUs) >= OLED_START_TIMEOUT_US) {
        // A bus that stays held must not keep the pump, and the initialisation waiting on it, going for ever
        oledStartRefused = false;
        oledChunkLost();
    }
    return true;
}

bool i2c_OLED_isBusy(void)
{
    if (oledTransferPending || oledChunkLen > 0 || oledRunActive || oledBitmapPagesLeft > 0) {
        return true;
    }
    for (uint8_t page = 0; page < OLED_PAGE_COUNT; page++) {
        if (oledDirtyFirst[page] < SCREEN_WIDTH) {
            return true;
        }
    }
    return false;
}

void i2c_OLED_show_bitmap(const uint8_t *rle, uint8_t startRow)
{
    if (startRow >= OLED_PAGE_COUNT) {
        return;                                     // below the last page, nothing to draw on
    }
    if (rle[0] != SCREEN_WIDTH || rle[1] > SCREEN_HEIGHT) {
        return;                                     // the pages are streamed as 128 columns each: any other size would not fit its data
    }

    oledAbortBitmap();
    const uint8_t pages = rle[1] / 8;
    for (uint8_t i = 0; i < pages; i++) {
        // The bitmap replaces the page: text still to be sent there is dropped and its cells no longer show a known character
        const uint8_t page = (startRow + i) % OLED_PAGE_COUNT;
        memset(oledText[page], OLED_CELL_UNKNOWN, sizeof(oledText[page]));
        oledMarkClean(page);
        if (oledRunActive && oledRunPage == page) {
            oledDropRun();
        }
    }
    oledRle.next = rle + 2;
    oledRle.count = 0;
    oledBitmapPage = startRow;
    oledBitmapPagesLeft = pages;
}

void i2c_OLED_clear_display_quick(void)
{
    oledAbortBitmap();
    memset(oledText, ' ', sizeof(oledText));
    for (uint8_t page = 0; page < OLED_PAGE_COUNT; page++) {
        oledMarkDirty(page, 0, SCREEN_WIDTH - 1);   // the panel may hold anything, send the whole frame
    }
}

// Initialisation only, blocking: blanks the panel while it is switched off. False when the panel could not be blanked
bool i2c_OLED_clear_display(void)
{
    static const uint8_t displayOff[] = { 0xA6, 0xAE, 0x40 };   // normal display, display off, start line 0
    static const uint8_t displayOn[] = { 0x81, 200, 0xAF };     // contrast (1 = dull, 255 = very bright), display on

    busWriteBuf(busDev, OLED_CONTROL_COMMANDS, displayOff, sizeof(displayOff));
    i2c_OLED_clear_display_quick();
    while (i2c_OLED_pump()) {
    }
    // The pump also stops when it backs off after a lost chunk or a held bus. Waiting that out would block the caller for too
    // long, so the panel stays switched off rather than showing whatever it holds
    if (i2c_OLED_isBusy()) {
        return false;
    }
    return busWriteBuf(busDev, OLED_CONTROL_COMMANDS, displayOn, sizeof(displayOn));
}

void i2c_OLED_set_xy(uint8_t col, uint8_t row)
{
    oledCursorRow = row;
    oledCursorCell = col;
}

void i2c_OLED_set_line(uint8_t row)
{
    oledCursorRow = row;
    oledCursorCell = 0;
}

void i2c_OLED_send_char(unsigned char ascii)
{
    if (oledCursorRow >= OLED_PAGE_COUNT || oledCursorCell >= SCREEN_CHARACTER_COLUMN_COUNT) {
        return;                                     // below the last page or right of the last cell: clipped
    }

    const uint8_t code = oledHasGlyph(ascii) ? ascii : ' ';
    uint8_t *cell = &oledText[oledCursorRow][oledCursorCell];
    const uint8_t firstCol = oledCursorCell * CHARACTER_WIDTH_TOTAL;
    if (*cell == OLED_CELL_UNKNOWN) {
        oledMarkDirty(oledCursorRow, firstCol, firstCol + CHARACTER_WIDTH_TOTAL - 1);
    } else if (*cell != code) {
        // Only the columns in which the two glyphs differ have to be sent
        const uint8_t *was = oledGlyph(*cell);
        const uint8_t *now = oledGlyph(code);
        for (uint8_t i = 0; i < FONT_WIDTH; i++) {
            if (was[i] != now[i]) {
                oledMarkDirty(oledCursorRow, firstCol + i, firstCol + i);
            }
        }
    }
    *cell = code;
    oledCursorCell++;
}

void i2c_OLED_send_string(const char *string)
{
    // Sends a string of chars until null terminator
    while (*string) {
        i2c_OLED_send_char(*string);
        string++;
    }
}

/**
 * Detect OLED controller type by reading status register.
 * Based on ss_oled library detection algorithm.
 *
 * The status register (0x00) returns different values for different controllers:
 * - SSD1306: typically returns 0x03 or 0x06 (lower nibble)
 * - SH1106:  typically returns 0x08 (lower nibble)
 * - SH1107:  typically returns 0x07 or 0x0F (lower nibble)
 *
 * Returns the detected controller type.
 */
static oledControllerType_e detectOledController(void)
{
    uint8_t statusByte = 0;

    // Raw status register read (0xFF = no register write phase before read)
    if (!busRead(busDev, 0xFF, &statusByte)) {
        LOG_ERROR(SYSTEM, "OLED: Failed to read status register at 0x3C");
        return OLED_CONTROLLER_UNKNOWN;
    }

    // Mask off the upper bits - controller type is in lower nibble
    uint8_t controllerBits = statusByte & 0x0F;

    oledControllerType_e detected;
    const char *controllerName;

    // Detection logic based on ss_oled library
    switch (controllerBits) {
        case 0x07:
        case 0x0F:
            // SH1107 - 128x128 displays. Detection only: geometry code below
            // still assumes the 128x64/8-page layout (SCREEN_HEIGHT is fixed
            // at 64), so a true 128x128 panel will only get its top half
            // addressed. Untested on real SH1107 hardware.
            detected = OLED_CONTROLLER_SH1107;
            controllerName = "SH1107";
            break;

        case 0x08:
            // SH1106 - 132x64 (needs +2 pixel x offset)
            detected = OLED_CONTROLLER_SH1106;
            controllerName = "SH1106";
            break;

        case 0x03:
        case 0x06:
            // SSD1306 - most common 128x64/128x32
            detected = OLED_CONTROLLER_SSD1306;
            controllerName = "SSD1306";
            break;

        default:
            // Assume SSD1306 for unknown values since it's most common
            detected = OLED_CONTROLLER_SSD1306;
            controllerName = "SSD1306 (assumed)";
            LOG_DEBUG(SYSTEM, "OLED: Unknown controller bits 0x%02X, assuming SSD1306", controllerBits);
            break;
    }

    LOG_DEBUG(SYSTEM, "OLED: Detected controller: %s", controllerName);

    return detected;
}

/**
* according to http://www.adafruit.com/datasheets/UG-2864HSWEG01.pdf Chapter 4.4 Page 15
*/
bool ug2864hsweg01InitI2C(void)
{
    // Sent as one blocking write: the display has to be ready before anything is drawn on it
    static const uint8_t initCommands[] = {
        0xD4, 0x80,     // Set Display Clock Divide Ratio / OSC Frequency
        0xA8, 0x3F,     // Set Multiplex Ratio for 128x64 (64-1)
        0xD3, 0x00,     // Set Display Offset
        0x40,           // Set Display Start Line
        0x8D, 0x14,     // Set Charge Pump (0x10 External, 0x14 Internal DC/DC)
        0xA1,           // Set Segment Re-Map
        0xC8,           // Set Com Output Scan Direction
        0xDA, 0x12,     // Set COM Hardware Configuration
        0x81, 0xCF,     // Set Contrast
        0xD9, 0xF1,     // Set Pre-Charge Period (0x22 External, 0xF1 Internal)
        0xDB, 0x40,     // Set VCOMH Deselect Level
        0xA4,           // Set all pixels OFF
        0xA6,           // Set display not inverted
        0xAF,           // Set display On
    };

    busDev = busDeviceInit(BUSTYPE_I2C, DEVHW_UG2864, 0, OWNER_OLED_DISPLAY);

    if (!busDev) {
        LOG_ERROR(SYSTEM, "OLED: Bus device init failed");
        return false;
    }

    oledResetState();

    // Detect the OLED controller type before initialization
    detectedController = detectOledController();

    // Display OFF, sent on its own: its acknowledge tells whether a display is present at all
    if (!busWrite(busDev, 0x80, 0xAE)) {
        LOG_ERROR(SYSTEM, "OLED: Failed to send display OFF command");
        return false;
    }

    if (!busWriteBuf(busDev, OLED_CONTROL_COMMANDS, initCommands, sizeof(initCommands))) {
        LOG_ERROR(SYSTEM, "OLED: Failed to send the init sequence");
        return false;
    }

    // The panel is blank and switched on when this succeeds
    if (!i2c_OLED_clear_display()) {
        LOG_ERROR(SYSTEM, "OLED: Failed to clear the display");
        oledResetState();       // nothing is left for the pump to send to a display reported as absent
        return false;
    }

    return true;
}

#endif // USE_OLED_UG2864
