/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * INAV is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with INAV.  If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * Non-blocking OLED driver (drivers/display_ug2864hsweg01.c).
 *
 * The real driver is linked against a fake bus. Text goes into the driver's
 * text buffer; i2c_OLED_pump() must stream only the changed columns as address
 * runs plus data chunks, survive a refused start and a lost chunk, and the
 * blocking initialisation must blank the whole panel. A bitmap is streamed
 * from its RLE data, also across a lost chunk, and gets along with the text
 * drawn before, during and after it.
 */

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "gtest/gtest.h"

extern "C" {
    #include "platform.h"

    #include "common/log.h"
    #include "common/time.h"
    #include "drivers/bus.h"
    #include "drivers/display_ug2864hsweg01.h"
}

struct transfer_t {
    uint8_t reg;                    // control byte: 0x00 commands, 0x40 display data
    std::vector<uint8_t> data;
};

typedef std::array<std::array<uint8_t, 128>, 8> panel_t;    // the panel's pixels: 8 pages of 128 columns

// 128 x 64 test bitmap, 1024 pixel bytes: runs from 2 bytes up to more than a page, single bytes in between
static std::vector<uint8_t> testBitmapPixels(void)
{
    std::vector<uint8_t> pixels;
    uint8_t value = 1;
    for (size_t run = 1; pixels.size() < 1024; run = (run * 3 + 1) % 200 + 1) {
        for (size_t i = 0; i < run && pixels.size() < 1024; i++) {
            pixels.push_back(value);
        }
        value = value * 5 + 3;      // never the same value twice in a row
    }
    // The shortest runs the format can hold, at the very end of the data
    const uint8_t tail[] = { 0xA1, 0xA1, 0xA2, 0xA2, 0xA2, 0xA3, 0xA3, 0xA3, 0xA3 };
    std::copy(tail, tail + sizeof(tail), pixels.end() - sizeof(tail));
    return pixels;
}

// The bitmap format of the driver: width, height, then the pixel bytes with a repeated byte written twice and followed
// by its repeat count
static std::vector<uint8_t> rleEncode(const std::vector<uint8_t> &pixels)
{
    std::vector<uint8_t> rle = { 128, (uint8_t)(pixels.size() / 128 * 8) };
    for (size_t i = 0; i < pixels.size(); ) {
        size_t run = 1;
        while (i + run < pixels.size() && pixels[i + run] == pixels[i] && run < 255) {
            run++;
        }
        rle.push_back(pixels[i]);
        if (run > 1) {
            rle.push_back(pixels[i]);
            rle.push_back((uint8_t)run);
        }
        i += run;
    }
    rle.push_back((uint8_t)~rle.back());    // the decoder looks one byte ahead of the last value
    return rle;
}

static const std::vector<uint8_t> testBitmapRle = rleEncode(testBitmapPixels());

static busDevice_t fakeBusDevice;
static std::vector<transfer_t> started;     // accepted busWriteBufStart() calls, data copied at start time
static std::vector<transfer_t> blocking;    // busWrite() / busWriteBuf() calls
static bool fakeBusTaken;                   // another device holds the bus: start calls are refused
static int fakeBusyPolls;                   // busIsBusy() reports the transfer on the bus this many more times
static bool fakeTransferPending;
static bool fakeTransferFails;              // the pending transfer ends with a bus error
static uint8_t fakeStatusByte;              // controller detection: 0x03 SSD1306, 0x08 SH1106
static timeUs_t fakeMicros;

// The non-blocking API's key rule: the buffer handed to busWriteBufStart() must stay valid until busIsBusy() reports
// idle. The fake keeps the pointer and reads the bytes behind it while the transfer is on the bus and when it ends.
static const uint8_t *fakeDataPtr;          // buffer of the transfer in flight
static uint8_t fakeDataLen;
static std::vector<uint8_t> fakeLastOnWire; // bytes behind the pointer at the latest busIsBusy() poll of a transfer
static std::vector<transfer_t> onWire;      // bytes behind the pointer when each transfer ended, same order as started
static std::vector<uint8_t> fakeStartCopy;  // the bytes of the transfer in flight as they were at its start
static bool fakeAddressChangedInFlight;     // an address run's buffer differed from its start-time copy during a poll
static bool fakeChunkChangedInFlight;       // the same for any transfer, address run or data

// Refused starts take time, and a driver that never gives up on a refused start must fail the test, not hang it
static timeUs_t fakeRefusedStartStepUs;     // time added by every refused start
static int fakeRefusedStarts;
static const int fakeRefusedStartsGuard = 100000;

extern "C" {
    timeUs_t micros(void) { return fakeMicros; }
    void _logf(logTopic_e, unsigned, const char *, ...) {}

    busDevice_t *busDeviceInit(busType_e bus, devHardwareType_e hw, uint8_t tag, resourceOwner_e owner)
    {
        EXPECT_EQ(BUSTYPE_I2C, bus);
        EXPECT_EQ(DEVHW_UG2864, hw);
        EXPECT_EQ(0, tag);
        EXPECT_EQ(OWNER_OLED_DISPLAY, owner);
        return &fakeBusDevice;
    }

    bool busRead(const busDevice_t *dev, uint8_t reg, uint8_t *data)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        EXPECT_EQ(0xFF, reg);
        *data = fakeStatusByte;
        return true;
    }

    bool busWrite(const busDevice_t *dev, uint8_t reg, uint8_t data)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        blocking.push_back({reg, {data}});
        return true;
    }

    bool busWriteBuf(const busDevice_t *dev, uint8_t reg, const uint8_t *data, uint8_t length)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        blocking.push_back({reg, std::vector<uint8_t>(data, data + length)});
        return true;
    }

    bool busWriteBufStart(const busDevice_t *dev, uint8_t reg, const uint8_t *data, uint8_t length)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        EXPECT_FALSE(fakeTransferPending);      // one outstanding transfer per device
        if (fakeBusTaken) {
            fakeMicros += fakeRefusedStartStepUs;
            if (++fakeRefusedStarts <= fakeRefusedStartsGuard) {
                return false;
            }
            ADD_FAILURE() << "start refused " << fakeRefusedStartsGuard << " times without the driver giving up";
            fakeBusTaken = false;
        }
        started.push_back({reg, std::vector<uint8_t>(data, data + length)});
        fakeDataPtr = data;
        fakeDataLen = length;
        fakeStartCopy.assign(data, data + length);
        fakeTransferPending = true;
        return true;
    }

    bool busIsBusy(const busDevice_t *dev, bool *error)
    {
        EXPECT_EQ(&fakeBusDevice, dev);
        *error = false;
        if (!fakeTransferPending) {
            return false;
        }
        fakeLastOnWire.assign(fakeDataPtr, fakeDataPtr + fakeDataLen);
        if (started.back().reg == 0x00 && fakeLastOnWire != started.back().data) {
            fakeAddressChangedInFlight = true;
        }
        if (fakeLastOnWire != fakeStartCopy) {
            fakeChunkChangedInFlight = true;
        }
        if (fakeBusyPolls > 0) {
            fakeBusyPolls--;
            return true;
        }
        onWire.push_back({started.back().reg, fakeLastOnWire});
        fakeTransferPending = false;
        *error = fakeTransferFails;
        fakeTransferFails = false;
        return false;
    }
}

class OledAsync : public ::testing::Test {
protected:
    std::vector<transfer_t> initStarted;
    std::vector<transfer_t> initBlocking;

    void SetUp() override {
        started.clear();
        blocking.clear();
        fakeBusTaken = false;
        fakeBusyPolls = 0;
        fakeTransferPending = false;
        fakeTransferFails = false;
        fakeStatusByte = 0x03;
        fakeMicros = 1000000;
        fakeDataPtr = nullptr;
        fakeDataLen = 0;
        fakeLastOnWire.clear();
        onWire.clear();
        fakeAddressChangedInFlight = false;
        fakeChunkChangedInFlight = false;
        fakeRefusedStartStepUs = 0;
        fakeRefusedStarts = 0;

        ASSERT_TRUE(ug2864hsweg01InitI2C());
        initStarted = started;
        initBlocking = blocking;
        started.clear();
        blocking.clear();
        onWire.clear();
    }

    // Whatever a test does, no chunk may change between its start and the end of its transfer
    void TearDown() override {
        EXPECT_FALSE(fakeChunkChangedInFlight);
    }

    // Address runs live in a driver buffer that must not change while on the bus: what the fake read behind the
    // pointer equals what it copied at start
    void expectAddressRunsStable() {
        EXPECT_FALSE(fakeAddressChangedInFlight);
        EXPECT_LE(onWire.size(), started.size());
        for (size_t i = 0; i < onWire.size() && i < started.size(); i++) {
            EXPECT_EQ(started[i].reg, onWire[i].reg);
            if (started[i].reg == 0x00) {
                EXPECT_EQ(started[i].data, onWire[i].data) << "address run " << i;
            }
        }
    }

    // Pump until the driver has nothing left; the fake bus is instant, so every call completes the previous chunk
    void drain() {
        for (int calls = 0; i2c_OLED_pump(); calls++) {
            ASSERT_LT(calls, 1000);
        }
    }

    void draw(uint8_t col, uint8_t row, unsigned char c) {
        i2c_OLED_set_xy(col, row);
        i2c_OLED_send_char(c);
    }

    static std::vector<uint8_t> addressRun(uint8_t page, uint8_t col) {
        return { (uint8_t)(0xB0 + page), (uint8_t)(col & 0x0F), (uint8_t)(0x10 | (col >> 4)) };
    }

    static size_t runsWithControl(const std::vector<transfer_t> &v, uint8_t reg) {
        size_t n = 0;
        for (const transfer_t &t : v) {
            if (t.reg == reg) {
                n++;
            }
        }
        return n;
    }

    static size_t dataBytes(const std::vector<transfer_t> &v) {
        size_t n = 0;
        for (const transfer_t &t : v) {
            if (t.reg == 0x40) {
                n += t.data.size();
            }
        }
        return n;
    }

    // What an SSD1306 in page addressing mode shows after the transfers: an address run sets the page and the
    // column, every data byte lands on the column and moves on by one. hiddenCols: the columns of an SH1106 left of
    // the visible ones
    static panel_t panelAfter(const std::vector<transfer_t> &v, panel_t panel = panel_t{}, size_t hiddenCols = 0) {
        size_t page = 0;
        size_t col = 0;
        for (const transfer_t &t : v) {
            if (t.reg == 0x00) {
                EXPECT_EQ(3u, t.data.size());
                page = t.data[0] - 0xB0;
                col = (t.data[1] & 0x0F) | ((t.data[2] & 0x0F) << 4);
                EXPECT_GE(col, hiddenCols) << "addressed left of the first visible column";
                col -= hiddenCols;
            } else {
                for (uint8_t b : t.data) {
                    EXPECT_LT(col, 128u) << "data past the last column of page " << page;
                    if (page < 8 && col < 128) {
                        panel[page][col] = b;
                    }
                    col++;
                }
            }
        }
        return panel;
    }

    // The test bitmap as the panel shows it when drawn from page startRow on, wrapping to page 0
    static panel_t bitmapPanel(uint8_t startRow) {
        panel_t panel{};
        const std::vector<uint8_t> pixels = testBitmapPixels();
        for (size_t i = 0; i < pixels.size(); i++) {
            panel[(startRow + i / 128) % 8][i % 128] = pixels[i];
        }
        return panel;
    }

    static void putGlyph(panel_t &panel, uint8_t col, uint8_t row, const std::vector<uint8_t> &glyph) {
        for (size_t i = 0; i < 6; i++) {
            panel[row][col * 6 + i] = i < glyph.size() ? glyph[i] : 0;
        }
    }
};

// The 5 font columns of 'A'; the gap column after it is already 0 on a blank frame, so it is never sent
static const std::vector<uint8_t> glyphA = { 0x7E, 0x11, 0x11, 0x11, 0x7E };
static const std::vector<uint8_t> glyphB = { 0x7F, 0x49, 0x49, 0x49, 0x36 };

TEST_F(OledAsync, InitBlanksThePanelWithBlockingWritesAndIsIdleAfterwards) {
    // Display off on its own, the command table, off/normal/start line around the clear, contrast and on
    ASSERT_EQ(4u, initBlocking.size());
    EXPECT_EQ(0x80, initBlocking[0].reg);
    EXPECT_EQ(std::vector<uint8_t>{ 0xAE }, initBlocking[0].data);
    EXPECT_EQ(0x00, initBlocking[1].reg);
    EXPECT_EQ(22u, initBlocking[1].data.size());
    EXPECT_EQ((std::vector<uint8_t>{ 0xA6, 0xAE, 0x40 }), initBlocking[2].data);
    EXPECT_EQ((std::vector<uint8_t>{ 0x81, 200, 0xAF }), initBlocking[3].data);

    // The whole frame went out through the pump: one address run per page, 1024 zero bytes in chunks of at most 15
    EXPECT_EQ(8u, runsWithControl(initStarted, 0x00));
    EXPECT_EQ(1024u, dataBytes(initStarted));
    EXPECT_EQ(addressRun(0, 0), initStarted[0].data);
    for (const transfer_t &t : initStarted) {
        EXPECT_LE(t.data.size(), 15u);
        if (t.reg == 0x40) {
            for (uint8_t b : t.data) {
                EXPECT_EQ(0, b);
            }
        }
    }

    EXPECT_FALSE(i2c_OLED_isBusy());
    EXPECT_FALSE(i2c_OLED_pump());
    EXPECT_TRUE(started.empty());
}

TEST_F(OledAsync, OnlyTheChangedColumnsAreSent) {
    draw(0, 1, 'A');
    EXPECT_TRUE(i2c_OLED_isBusy());
    drain();
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(0x00, started[0].reg);
    EXPECT_EQ(addressRun(1, 0), started[0].data);
    EXPECT_EQ(0x40, started[1].reg);
    EXPECT_EQ(glyphA, started[1].data);
    EXPECT_FALSE(i2c_OLED_isBusy());

    // The same character again costs nothing
    started.clear();
    draw(0, 1, 'A');
    EXPECT_FALSE(i2c_OLED_isBusy());
    EXPECT_FALSE(i2c_OLED_pump());
    EXPECT_TRUE(started.empty());

    // A new character after an unchanged one: only its five font columns, addressed where they start
    i2c_OLED_set_xy(0, 1);
    i2c_OLED_send_string("AB");
    drain();
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(addressRun(1, 6), started[0].data);
    EXPECT_EQ(5u, started[1].data.size());
}

TEST_F(OledAsync, ALineIsSplitIntoChunksOfAtMostFifteenBytes) {
    i2c_OLED_set_line(3);
    i2c_OLED_send_string("XXXXXXXXXXXXXXXXXXXXX");     // 21 characters = 126 columns, the last gap stays blank
    drain();
    ASSERT_EQ(10u, started.size());                   // one address run, eight full chunks and the rest
    EXPECT_EQ(addressRun(3, 0), started[0].data);
    for (size_t i = 1; i < started.size(); i++) {
        EXPECT_EQ(0x40, started[i].reg);
        EXPECT_LE(started[i].data.size(), 15u);
    }
    EXPECT_EQ(125u, dataBytes(started));
    EXPECT_EQ(5u, started.back().data.size());
}

TEST_F(OledAsync, NothingNewIsStartedWhileAChunkIsOnTheBus) {
    fakeBusyPolls = 2;
    draw(0, 0, 'A');
    EXPECT_TRUE(i2c_OLED_pump());
    ASSERT_EQ(1u, started.size());                    // address run started
    EXPECT_TRUE(i2c_OLED_pump());
    EXPECT_EQ(1u, started.size());                    // still on the bus
    EXPECT_TRUE(i2c_OLED_pump());
    EXPECT_EQ(1u, started.size());
    EXPECT_TRUE(i2c_OLED_pump());
    EXPECT_EQ(2u, started.size());                    // address run done, data started
    EXPECT_TRUE(i2c_OLED_isBusy());
    EXPECT_FALSE(i2c_OLED_pump());                    // data done, nothing left
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, AStartRefusedByABusyBusIsRetried) {
    fakeBusTaken = true;
    draw(0, 0, 'A');
    EXPECT_TRUE(i2c_OLED_pump());
    EXPECT_TRUE(started.empty());
    EXPECT_TRUE(i2c_OLED_isBusy());
    EXPECT_TRUE(i2c_OLED_pump());
    EXPECT_TRUE(started.empty());

    fakeBusTaken = false;
    EXPECT_TRUE(i2c_OLED_pump());
    ASSERT_EQ(1u, started.size());
    EXPECT_EQ(addressRun(0, 0), started[0].data);
    drain();
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(glyphA, started[1].data);
}

TEST_F(OledAsync, ALostDataChunkIsSentAgainAfterTheBackoff) {
    draw(0, 2, 'A');
    EXPECT_TRUE(i2c_OLED_pump());                     // address run started
    EXPECT_TRUE(i2c_OLED_pump());                     // address run done, data started
    ASSERT_EQ(2u, started.size());

    fakeTransferFails = true;
    EXPECT_FALSE(i2c_OLED_pump());                    // data lost: columns dirty again, backing off
    EXPECT_EQ(2u, started.size());
    EXPECT_TRUE(i2c_OLED_isBusy());

    fakeMicros += 100000;
    EXPECT_FALSE(i2c_OLED_pump());                    // still backing off
    EXPECT_EQ(2u, started.size());

    fakeMicros += 100000;
    drain();
    ASSERT_EQ(4u, started.size());
    EXPECT_EQ(addressRun(2, 0), started[2].data);     // addressed afresh, the panel's pointer is unknown
    EXPECT_EQ(glyphA, started[3].data);
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, ALostAddressRunIsRepeated) {
    draw(0, 2, 'A');
    EXPECT_TRUE(i2c_OLED_pump());                     // address run started
    fakeTransferFails = true;
    EXPECT_FALSE(i2c_OLED_pump());                    // lost, backing off
    fakeMicros += 200000;
    drain();
    ASSERT_EQ(3u, started.size());
    EXPECT_EQ(addressRun(2, 0), started[1].data);
    EXPECT_EQ(glyphA, started[2].data);
}

TEST_F(OledAsync, AColumnChangedWhileOnTheWireIsSentAgain) {
    draw(0, 0, 'A');
    EXPECT_TRUE(i2c_OLED_pump());                     // address run started
    EXPECT_TRUE(i2c_OLED_pump());                     // address run done, data started
    ASSERT_EQ(2u, started.size());

    fakeBusyPolls = 2;
    draw(0, 0, 'B');                                  // the character whose chunk is on the wire
    EXPECT_TRUE(i2c_OLED_pump());
    EXPECT_TRUE(i2c_OLED_pump());
    EXPECT_EQ(2u, started.size());
    drain();
    ASSERT_EQ(4u, started.size());
    EXPECT_EQ(addressRun(0, 0), started[2].data);
    EXPECT_EQ(glyphB, started[3].data);
    EXPECT_EQ(glyphA, onWire[1].data);                // the chunk in flight was not touched
    expectAddressRunsStable();
}

TEST_F(OledAsync, ClearSendsTheWholeFrameEvenWhenItWasBlank) {
    i2c_OLED_clear_display_quick();
    EXPECT_TRUE(i2c_OLED_isBusy());
    drain();
    EXPECT_EQ(8u, runsWithControl(started, 0x00));
    EXPECT_EQ(1024u, dataBytes(started));
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, Sh1106ColumnsStartTwoColumnsIn) {
    fakeStatusByte = 0x08;
    ASSERT_TRUE(ug2864hsweg01InitI2C());
    EXPECT_EQ(addressRun(0, 2), started[0].data);     // the clear starts at the first visible column
    started.clear();

    draw(1, 0, 'A');                                  // character column 1 = pixel column 6, plus the offset
    drain();
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(addressRun(0, 8), started[0].data);
}

TEST_F(OledAsync, AStringIsClippedAtTheEndOfTheRow) {
    i2c_OLED_set_xy(19, 4);
    i2c_OLED_send_string("ABAB");                     // two cells are left on the row
    drain();
    panel_t expected{};
    putGlyph(expected, 19, 4, glyphA);
    putGlyph(expected, 20, 4, glyphB);
    EXPECT_EQ(expected, panelAfter(started));
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(addressRun(4, 114), started[0].data);
    EXPECT_EQ(11u, started[1].data.size());

    // The cursor stays past the end of the row
    started.clear();
    i2c_OLED_send_char('A');
    EXPECT_FALSE(i2c_OLED_isBusy());
    EXPECT_FALSE(i2c_OLED_pump());
    EXPECT_TRUE(started.empty());
}

TEST_F(OledAsync, ACodeWithoutAGlyphIsDrawnAsABlank) {
    // The font covers the codes 32 to 166
    i2c_OLED_set_line(1);
    i2c_OLED_send_string("AAAAAA");
    drain();
    started.clear();

    const unsigned char codes[] = { 0, 31, 167, 255 };
    for (uint8_t i = 0; i < 4; i++) {
        i2c_OLED_set_xy(i, 1);
        i2c_OLED_send_char(codes[i]);
    }
    draw(4, 1, 166);                                  // the last glyph: the full vertical bargraph
    drain();

    panel_t expected{};
    putGlyph(expected, 4, 1, { 0x7A, 0x7E, 0x7E, 0x7E, 0x7A });
    putGlyph(expected, 5, 1, glyphA);
    panel_t before{};
    for (uint8_t i = 0; i < 6; i++) {
        putGlyph(before, i, 1, glyphA);
    }
    EXPECT_EQ(expected, panelAfter(started, before));

    // On a blank cell such a code changes nothing
    started.clear();
    draw(10, 1, 255);
    draw(11, 1, 7);
    EXPECT_FALSE(i2c_OLED_isBusy());
    EXPECT_FALSE(i2c_OLED_pump());
    EXPECT_TRUE(started.empty());
}

// A row past the last of the 8 pages
static const uint8_t OLED_ROW_PAST_LAST = 8;

// Driver constants the tests below step around: OLED_START_TIMEOUT_US and OLED_ERROR_BACKOFF_US
static const timeUs_t startTimeoutUs = 20000;
static const timeUs_t backoffUs = 200000;

TEST_F(OledAsync, InitGivesUpWhenTheBusRefusesEveryStart) {
    fakeBusTaken = true;
    fakeRefusedStartStepUs = 100;
    blocking.clear();
    EXPECT_FALSE(ug2864hsweg01InitI2C());
    EXPECT_LT(fakeRefusedStarts, fakeRefusedStartsGuard);

    // The panel stays switched off: the display-on run of the clear is never sent
    const std::vector<uint8_t> displayOn = { 0x81, 200, 0xAF };
    for (const transfer_t &t : blocking) {
        EXPECT_NE(displayOn, t.data);
    }
    EXPECT_TRUE(started.empty());
}

TEST_F(OledAsync, ARefusedStartIsGivenUpAfterTheTimeoutAndBacksOff) {
    draw(0, 3, 'A');
    fakeBusTaken = true;

    // The pump keeps reporting work while the refusals are younger than the timeout, then goes quiet
    const timeUs_t t0 = fakeMicros;
    int calls = 0;
    for (;;) {
        ASSERT_LT(calls++, 1000) << "the pump never gave up on the refused start";
        fakeMicros += 1000;
        if (!i2c_OLED_pump()) {
            break;
        }
    }
    EXPECT_GE(fakeMicros - t0, startTimeoutUs);
    EXPECT_LT(fakeMicros - t0, startTimeoutUs + 5000);
    EXPECT_TRUE(started.empty());
    EXPECT_TRUE(i2c_OLED_isBusy());                   // the columns are dirty again

    // Backing off: quiet for the rest of the back-off even though the bus is still refusing
    const timeUs_t quietAt = fakeMicros;
    while (fakeMicros - quietAt < backoffUs - 20000) {
        fakeMicros += 1000;
        ASSERT_FALSE(i2c_OLED_pump());
    }
    EXPECT_TRUE(started.empty());

    // After the back-off, with the bus free: addressed afresh, then the drawn data
    fakeBusTaken = false;
    fakeMicros = quietAt + backoffUs + 30000;
    drain();
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(addressRun(3, 0), started[0].data);
    EXPECT_EQ(glyphA, started[1].data);
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, ARefusalShorterThanTheTimeoutDoesNotBackOff) {
    draw(0, 3, 'A');
    fakeBusTaken = true;
    for (int i = 0; i < 5; i++) {                     // well below the timeout
        fakeMicros += 1000;
        EXPECT_TRUE(i2c_OLED_pump());
    }
    fakeBusTaken = false;
    fakeMicros += 1000;
    EXPECT_TRUE(i2c_OLED_pump());
    ASSERT_EQ(1u, started.size());
    EXPECT_EQ(addressRun(3, 0), started[0].data);
    drain();                                          // no back-off in the way
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(glyphA, started[1].data);
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, AnAcceptedStartRestartsTheRefusalMeasurement) {
    draw(0, 3, 'A');
    EXPECT_TRUE(i2c_OLED_pump());                     // address run accepted
    ASSERT_EQ(1u, started.size());

    // The data chunk is refused for a while, each refusal run shorter than the timeout
    fakeBusTaken = true;
    for (int i = 0; i < 15; i++) {
        fakeMicros += 1000;
        EXPECT_TRUE(i2c_OLED_pump());
    }
    fakeBusTaken = false;
    EXPECT_TRUE(i2c_OLED_pump());
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(glyphA, started[1].data);
    drain();
    EXPECT_EQ(2u, started.size());
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, DrawingBelowTheLastPageIsDropped) {
    i2c_OLED_set_line(OLED_ROW_PAST_LAST);
    i2c_OLED_send_char('A');
    i2c_OLED_set_xy(3, OLED_ROW_PAST_LAST + 1);
    i2c_OLED_send_char('A');
    i2c_OLED_show_bitmap(testBitmapRle.data(), OLED_ROW_PAST_LAST);
    EXPECT_FALSE(i2c_OLED_isBusy());
    EXPECT_FALSE(i2c_OLED_pump());
    EXPECT_TRUE(started.empty());

    // The drawing that follows on a valid row goes out intact
    draw(0, 0, 'A');
    drain();
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(addressRun(0, 0), started[0].data);
    EXPECT_EQ(glyphA, started[1].data);
}

TEST_F(OledAsync, DrawingAStringBelowTheLastPageIsDropped) {
    i2c_OLED_set_line(15);      // kept close to the frame: a far row would crash a driver that does not check it
    i2c_OLED_send_string("AB");
    EXPECT_FALSE(i2c_OLED_isBusy());
    EXPECT_FALSE(i2c_OLED_pump());
    EXPECT_TRUE(started.empty());

    // A row far past the frame is dropped as well
    i2c_OLED_set_line(200);
    i2c_OLED_send_string("AB");
    EXPECT_FALSE(i2c_OLED_isBusy());
    EXPECT_FALSE(i2c_OLED_pump());
    EXPECT_TRUE(started.empty());

    draw(0, 0, 'A');
    drain();
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(addressRun(0, 0), started[0].data);
    EXPECT_EQ(glyphA, started[1].data);
}

TEST_F(OledAsync, TheAddressRunStaysIntactWhileOnTheBus) {
    fakeBusyPolls = 3;
    draw(0, 5, 'A');
    EXPECT_TRUE(i2c_OLED_pump());                     // address run started
    draw(10, 6, 'B');                                 // more drawing while it is in flight
    for (int i = 0; i < 3; i++) {
        EXPECT_TRUE(i2c_OLED_pump());                 // still on the bus
    }
    ASSERT_EQ(1u, started.size());
    drain();
    ASSERT_FALSE(onWire.empty());
    EXPECT_EQ(addressRun(5, 0), onWire[0].data);
    expectAddressRunsStable();
}

TEST_F(OledAsync, ABitmapIsStreamedPageByPageFromItsStartRow) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    EXPECT_TRUE(i2c_OLED_isBusy());
    drain();
    EXPECT_FALSE(i2c_OLED_isBusy());

    EXPECT_EQ(bitmapPanel(2), panelAfter(started));
    EXPECT_EQ(1024u, dataBytes(started));
    for (const transfer_t &t : started) {
        EXPECT_LE(t.data.size(), 15u);
    }

    // One address run per page, in the order of the data: pages 2 to 7, then 0 and 1
    const uint8_t pageOrder[] = { 2, 3, 4, 5, 6, 7, 0, 1 };
    std::vector<std::vector<uint8_t>> addressRuns;
    for (const transfer_t &t : started) {
        if (t.reg == 0x00) {
            addressRuns.push_back(t.data);
        }
    }
    ASSERT_EQ(8u, addressRuns.size());
    for (size_t i = 0; i < 8; i++) {
        EXPECT_EQ(addressRun(pageOrder[i], 0), addressRuns[i]) << "run " << i;
    }
    expectAddressRunsStable();
}

TEST_F(OledAsync, ABitmapOnAnSh1106StartsTwoColumnsIn) {
    fakeStatusByte = 0x08;
    ASSERT_TRUE(ug2864hsweg01InitI2C());
    started.clear();
    i2c_OLED_show_bitmap(testBitmapRle.data(), 0);
    drain();
    ASSERT_FALSE(started.empty());
    EXPECT_EQ(addressRun(0, 2), started[0].data);
    EXPECT_EQ(8u, runsWithControl(started, 0x00));
    EXPECT_EQ(1024u, dataBytes(started));
}

TEST_F(OledAsync, ABitmapChunkLostInTheMiddleOfTheRleDataIsDecodedAgain) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    // Page 2 and a part of page 3, so that the lost chunk starts inside a run of equal bytes and is not the first of its page
    for (int i = 0; i < 14; i++) {
        ASSERT_TRUE(i2c_OLED_pump());
    }
    ASSERT_EQ(0x40, started.back().reg);
    const transfer_t lost = started.back();
    const size_t startedBefore = started.size();

    fakeTransferFails = true;
    EXPECT_FALSE(i2c_OLED_pump());                    // lost, backing off
    EXPECT_EQ(startedBefore, started.size());
    EXPECT_TRUE(i2c_OLED_isBusy());
    fakeMicros += backoffUs - 1000;
    EXPECT_FALSE(i2c_OLED_pump());
    fakeMicros += 1000;
    drain();

    // Addressed afresh at the first column of the lost chunk, then the very same bytes again
    const size_t lostCol = dataBytes(std::vector<transfer_t>(started.begin(), started.begin() + startedBefore - 1)) - 128;
    ASSERT_GT(started.size(), startedBefore + 1);
    EXPECT_EQ(addressRun(3, lostCol), started[startedBefore].data);
    EXPECT_EQ(lost.data, started[startedBefore + 1].data);

    EXPECT_EQ(bitmapPanel(2), panelAfter(started));
    EXPECT_EQ(1024u + lost.data.size(), dataBytes(started));
    EXPECT_EQ(9u, runsWithControl(started, 0x00));
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, ABitmapSurvivesManyLostChunks) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    size_t lost = 0;
    for (int calls = 0; i2c_OLED_isBusy(); calls++) {
        ASSERT_LT(calls, 10000);
        if (fakeTransferPending && started.size() % 4 == 0) {
            fakeTransferFails = true;                 // every fourth transfer
            lost++;
        }
        i2c_OLED_pump();
        fakeMicros += backoffUs;
    }
    EXPECT_GT(lost, 20u);
    EXPECT_EQ(bitmapPanel(2), panelAfter(started));
}

TEST_F(OledAsync, ABitmapChunkRefusedByAHeldBusIsDecodedAgain) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    for (int i = 0; i < 5; i++) {
        ASSERT_TRUE(i2c_OLED_pump());
    }
    fakeBusTaken = true;
    for (int calls = 0; i2c_OLED_pump(); calls++) {   // the chunk is given up after the timeout
        ASSERT_LT(calls, 1000);
        fakeMicros += 1000;
    }
    fakeBusTaken = false;
    fakeMicros += backoffUs;
    drain();
    EXPECT_EQ(bitmapPanel(2), panelAfter(started));
    EXPECT_EQ(1024u, dataBytes(started));             // the refused chunk never reached the bus
}

TEST_F(OledAsync, ABitmapDropsTheTextStillToBeSentAndIsDrawnOverIt) {
    i2c_OLED_set_line(0);
    i2c_OLED_send_string("AAAAAAAAAAAAAAAAAAAAA");
    drain();                                          // row 0 is on the panel
    const panel_t text = panelAfter(started);
    started.clear();

    i2c_OLED_set_line(5);
    i2c_OLED_send_string("BBBBBBBBBBBBBBBBBBBBB");
    EXPECT_TRUE(i2c_OLED_pump());                     // address run of row 5
    EXPECT_TRUE(i2c_OLED_pump());                     // its first data chunk is on the bus
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    drain();

    EXPECT_EQ(bitmapPanel(2), panelAfter(started, text));
    EXPECT_EQ(15u + 1024u, dataBytes(started));       // nothing of row 5 after the chunk that was in flight
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, ATextChunkLostAfterABitmapStartedDoesNotComeBack) {
    draw(0, 5, 'A');
    EXPECT_TRUE(i2c_OLED_pump());
    EXPECT_TRUE(i2c_OLED_pump());                     // the character is on the bus
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    fakeTransferFails = true;
    EXPECT_FALSE(i2c_OLED_pump());
    fakeMicros += backoffUs;
    started.clear();
    drain();
    EXPECT_EQ(bitmapPanel(2), panelAfter(started));
    EXPECT_EQ(1024u, dataBytes(started));
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, ClearAfterABitmapBlanksThePanelAndTextIsDrawnAgain) {
    draw(3, 4, 'A');
    drain();
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    drain();
    const panel_t bitmap = panelAfter(started);
    started.clear();

    i2c_OLED_clear_display_quick();
    draw(3, 4, 'A');                                  // the same character as before the bitmap
    drain();
    panel_t expected{};
    putGlyph(expected, 3, 4, glyphA);
    EXPECT_EQ(expected, panelAfter(started, bitmap));
    EXPECT_EQ(1024u, dataBytes(started));
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, ClearWhileABitmapIsStreamingAbortsIt) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    for (int i = 0; i < 20; i++) {
        ASSERT_TRUE(i2c_OLED_pump());                 // somewhere in the second page, a chunk on the bus
    }
    const size_t bitmapTransfers = started.size();
    i2c_OLED_clear_display_quick();
    draw(0, 0, 'A');
    drain();

    panel_t expected{};
    putGlyph(expected, 0, 0, glyphA);
    EXPECT_EQ(expected, panelAfter(started));
    // Nothing of the bitmap after the chunk that was in flight: the clear's 8 pages follow
    const std::vector<transfer_t> afterClear(started.begin() + bitmapTransfers, started.end());
    EXPECT_EQ(8u, runsWithControl(afterClear, 0x00));
    EXPECT_EQ(1024u, dataBytes(afterClear));
    EXPECT_EQ(addressRun(0, 0), afterClear[0].data);
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, ABitmapChunkLostAfterAClearDoesNotComeBack) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    for (int i = 0; i < 20; i++) {
        ASSERT_TRUE(i2c_OLED_pump());
    }
    i2c_OLED_clear_display_quick();
    fakeTransferFails = true;
    EXPECT_FALSE(i2c_OLED_pump());
    fakeMicros += backoffUs;
    const size_t before = started.size();
    drain();
    EXPECT_EQ(panel_t{}, panelAfter(started));
    EXPECT_EQ(1024u, dataBytes(std::vector<transfer_t>(started.begin() + before, started.end())));
}

TEST_F(OledAsync, ASecondBitmapReplacesTheOneBeingStreamed) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    for (int i = 0; i < 20; i++) {
        ASSERT_TRUE(i2c_OLED_pump());
    }
    i2c_OLED_show_bitmap(testBitmapRle.data(), 5);
    drain();
    EXPECT_EQ(bitmapPanel(5), panelAfter(started));
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, ACharacterWrittenOverABitmapIsAlwaysSent) {
    draw(2, 3, 'A');
    drain();
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    drain();
    started.clear();

    // The cell held 'A' before the bitmap; all six columns go out, the gap included
    draw(2, 3, 'A');
    EXPECT_TRUE(i2c_OLED_isBusy());
    drain();
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(addressRun(3, 12), started[0].data);
    EXPECT_EQ((std::vector<uint8_t>{ 0x7E, 0x11, 0x11, 0x11, 0x7E, 0x00 }), started[1].data);

    // A blank is a character too
    started.clear();
    draw(4, 3, ' ');
    drain();
    ASSERT_EQ(2u, started.size());
    EXPECT_EQ(addressRun(3, 24), started[0].data);
    EXPECT_EQ(std::vector<uint8_t>(6, 0), started[1].data);

    // Known from now on: the same character costs nothing
    started.clear();
    draw(2, 3, 'A');
    EXPECT_FALSE(i2c_OLED_isBusy());
    EXPECT_FALSE(i2c_OLED_pump());
    EXPECT_TRUE(started.empty());
}

TEST_F(OledAsync, CharactersApartOnABitmapRowLeaveTheBitmapBetweenThem) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    drain();
    const panel_t bitmap = panelAfter(started);
    started.clear();

    draw(1, 6, 'A');
    draw(18, 6, 'B');
    drain();
    panel_t expected = bitmap;
    putGlyph(expected, 1, 6, glyphA);
    putGlyph(expected, 18, 6, glyphB);
    EXPECT_EQ(expected, panelAfter(started, bitmap));
    ASSERT_EQ(4u, started.size());                    // two cells, each addressed on its own
    EXPECT_EQ(addressRun(6, 6), started[0].data);
    EXPECT_EQ(addressRun(6, 108), started[2].data);
    EXPECT_EQ(12u, dataBytes(started));
}

TEST_F(OledAsync, TextWrittenWhileABitmapIsStreamingGoesOutAfterIt) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    for (int i = 0; i < 20; i++) {
        ASSERT_TRUE(i2c_OLED_pump());
    }
    draw(0, 2, 'A');                                  // a page already sent
    draw(0, 7, 'B');                                  // a page still to come
    drain();

    panel_t expected = bitmapPanel(2);
    putGlyph(expected, 0, 2, glyphA);
    putGlyph(expected, 0, 7, glyphB);
    EXPECT_EQ(expected, panelAfter(started));
    EXPECT_EQ(1024u + 12u, dataBytes(started));
    // The two characters are the last four transfers
    ASSERT_GE(started.size(), 4u);
    EXPECT_EQ(addressRun(2, 0), started[started.size() - 4].data);
    EXPECT_EQ(addressRun(7, 0), started[started.size() - 2].data);
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, ABitmapFromTheLastPageWrapsToTheFirst) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 7);
    drain();
    EXPECT_EQ(bitmapPanel(7), panelAfter(started));
    ASSERT_GT(started.size(), 11u);
    EXPECT_EQ(addressRun(7, 0), started[0].data);
    EXPECT_EQ(addressRun(0, 0), started[10].data);    // a page is an address run and nine data chunks
}

TEST_F(OledAsync, TheLastBitmapChunkOfAPageIsDecodedAgainWhenLost) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    for (int i = 0; i < 10; i++) {
        ASSERT_TRUE(i2c_OLED_pump());
    }
    const transfer_t lost = started.back();           // columns 120 to 127 of page 2
    ASSERT_EQ(8u, lost.data.size());

    fakeTransferFails = true;
    EXPECT_FALSE(i2c_OLED_pump());
    fakeMicros += backoffUs;
    drain();
    EXPECT_EQ(addressRun(2, 120), started[10].data);
    EXPECT_EQ(lost.data, started[11].data);
    EXPECT_EQ(addressRun(3, 0), started[12].data);
    EXPECT_EQ(bitmapPanel(2), panelAfter(started));
    EXPECT_EQ(1024u + 8u, dataBytes(started));
}

TEST_F(OledAsync, ClearDropsABitmapChunkTheBusHasNotTakenYet) {
    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    for (int i = 0; i < 3; i++) {
        ASSERT_TRUE(i2c_OLED_pump());
    }
    fakeBusTaken = true;
    EXPECT_TRUE(i2c_OLED_pump());                     // the next chunk is built and refused
    EXPECT_EQ(3u, started.size());
    i2c_OLED_clear_display_quick();
    fakeBusTaken = false;
    drain();

    const std::vector<transfer_t> afterClear(started.begin() + 3, started.end());
    EXPECT_EQ(addressRun(0, 0), afterClear[0].data);
    EXPECT_EQ(8u, runsWithControl(afterClear, 0x00));
    EXPECT_EQ(1024u, dataBytes(afterClear));
    EXPECT_EQ(panel_t{}, panelAfter(started));
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, OnAnSh1106EveryRunOfABitmapAndOfTextOverItIsShiftedByTwoColumns) {
    fakeStatusByte = 0x08;
    ASSERT_TRUE(ug2864hsweg01InitI2C());
    started.clear();

    i2c_OLED_show_bitmap(testBitmapRle.data(), 2);
    for (int i = 0; i < 14; i++) {
        ASSERT_TRUE(i2c_OLED_pump());
    }
    fakeTransferFails = true;                         // a data chunk in the middle of page 3
    EXPECT_FALSE(i2c_OLED_pump());
    fakeMicros += backoffUs;
    drain();
    draw(1, 6, 'A');
    draw(18, 6, 'B');
    drain();

    panel_t expected = bitmapPanel(2);
    putGlyph(expected, 1, 6, glyphA);
    putGlyph(expected, 18, 6, glyphB);
    EXPECT_EQ(expected, panelAfter(started, panel_t{}, 2));
    EXPECT_EQ(addressRun(3, 30 + 2), started[14].data);   // addressed again after the lost chunk
    EXPECT_FALSE(i2c_OLED_isBusy());
}

TEST_F(OledAsync, ABitmapOfAnotherSizeThanThePanelIsNotDrawn) {
    draw(0, 3, 'A');                                  // must survive the calls below
    static std::vector<uint8_t> narrow = testBitmapRle;
    narrow[0] = 64;                                   // its data would end before the pages do
    i2c_OLED_show_bitmap(narrow.data(), 2);
    static std::vector<uint8_t> wide = testBitmapRle;
    wide[0] = 255;
    i2c_OLED_show_bitmap(wide.data(), 2);
    static std::vector<uint8_t> high = testBitmapRle;
    high[1] = 72;                                     // nine pages
    i2c_OLED_show_bitmap(high.data(), 2);
    drain();

    panel_t expected{};
    putGlyph(expected, 0, 3, glyphA);
    EXPECT_EQ(expected, panelAfter(started));
    ASSERT_EQ(2u, started.size());
    EXPECT_FALSE(i2c_OLED_isBusy());

    // A lower bitmap of the right width is fine: its two pages only
    static std::vector<uint8_t> low = rleEncode(std::vector<uint8_t>(256, 0x3C));
    started.clear();
    i2c_OLED_show_bitmap(low.data(), 6);
    drain();
    EXPECT_EQ(2u, runsWithControl(started, 0x00));
    EXPECT_EQ(256u, dataBytes(started));
    EXPECT_EQ(addressRun(6, 0), started[0].data);
}
