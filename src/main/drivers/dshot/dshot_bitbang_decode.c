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
 *
 * Ported from Betaflight's dshot_bitbang_decode.c (decode_bb, GPLv3).
 */

#include <stdbool.h>
#include <stdint.h>

#include "platform.h"

#ifdef USE_DSHOT_BITBANG

#include "common/maths.h"
#include "common/utils.h"

#include "drivers/dshot/bidir_dshot.h"
#include "drivers/dshot/dshot_bitbang_decode.h"
#include "drivers/time.h"

// Two bits of timing slack either way on the length of a reply
#define BB_MIN_VALID_SAMPLES ((DSHOT_TELEMETRY_GCR_BITS - 2) * DSHOT_BITBANG_TELEMETRY_OVERSAMPLE)
#define BB_MAX_VALID_SAMPLES ((DSHOT_TELEMETRY_GCR_BITS + 2) * DSHOT_BITBANG_TELEMETRY_OVERSAMPLE)

// GCR symbols never put more than two 0 bits in a row, so the line holds a level for at
// most three bits
#define BB_MAX_GCR_RUN_BITS 3

// How often the leading idle run is re-measured to update bbPreambleSkip
#define BB_MARGIN_CHECK_INTERVAL_US 500000

// Samples of idle to keep ahead of the first edge when skipping the preamble
#define BB_START_MARGIN_SAMPLES 5

/*
 * The ESC answers about 30 us after the frame, so the capture starts with a run of idle
 * samples. Their count is measured over BB_MARGIN_CHECK_INTERVAL_US and the decoder then
 * jumps most of that run on later replies instead of scanning it. Shared by every motor:
 * all ESCs on a board answer with about the same delay.
 */
static uint32_t bbMinMargin = UINT32_MAX;
static timeUs_t bbNextMarginCheckUs = 0;
static uint32_t bbPreambleSkip = 0;

uint16_t dshotBitbangDecode(const uint16_t *buffer, uint32_t count, uint32_t bit, bool idleHigh)
{
    const timeUs_t now = micros();
    const uint16_t mask = 1 << bit;
    // The loops below are written for idle-high lines: a reply starts with the first low
    // sample. Flipping the pin's sample makes an idle-low line look the same to them.
    const uint16_t flip = idleHigh ? 0 : mask;

    uint16_t lastValue = 0;
    uint32_t value = 0;

    const uint16_t *p = buffer;
    const uint16_t *endP = p + count - BB_MIN_VALID_SAMPLES;

    // Jump forward in the buffer to just before where the first low sample is expected
    p += bbPreambleSkip;

    // Eliminate the leading idle level by looking for the first low sample.
    // Manual loop unrolling and branch hinting to produce faster code.
    while (p < endP) {
        if (__builtin_expect(!((*p++ ^ flip) & mask), 0) ||
            __builtin_expect(!((*p++ ^ flip) & mask), 0) ||
            __builtin_expect(!((*p++ ^ flip) & mask), 0) ||
            __builtin_expect(!((*p++ ^ flip) & mask), 0)) {
            break;
        }
    }

    const uint32_t startMargin = p - buffer;

    if (p >= endP) {
        // No reply is fine: a busy ESC may skip one. Caller sees DSHOT_TELEMETRY_NOEDGE.
        // Widen the start margin in case the preamble skip went past a late reply.
        if (bbPreambleSkip > 0) {
            bbPreambleSkip--;
        }
        return DSHOT_TELEMETRY_NOEDGE;
    }

    const int remaining = MIN((int)(count - startMargin), BB_MAX_VALID_SAMPLES);
    const uint16_t *oldP = p;
    uint32_t bits = 0;
    endP = p + remaining;

    while (endP > p) {
        // Look for the next edge. Manual loop unrolling and branch hinting to produce faster code.
        if (__builtin_expect(((*p++ ^ flip) & mask) != lastValue, 0) ||
            __builtin_expect(((*p++ ^ flip) & mask) != lastValue, 0) ||
            __builtin_expect(((*p++ ^ flip) & mask) != lastValue, 0) ||
            __builtin_expect(((*p++ ^ flip) & mask) != lastValue, 0)) {
            if (endP > p) {
                // A level of length n gets decoded to a sequence of bits of
                // the form 1000 with a length of (n+1) / 3 to account for 3x
                // oversampling.
                const int len = MAX((int)(p - oldP + 1) / DSHOT_BITBANG_TELEMETRY_OVERSAMPLE, 1);
                bits += len;
                value <<= len;
                value |= 1 << (len - 1);
                oldP = p;
                lastValue = (*(p - 1) ^ flip) & mask;
            }
        }
    }

    // The last run has no closing edge, the line just stays at its final level: its length
    // is whatever is left of the reply
    if (bits < DSHOT_TELEMETRY_GCR_BITS - BB_MAX_GCR_RUN_BITS) {
        return DSHOT_TELEMETRY_NOEDGE;
    }

    const int nlen = DSHOT_TELEMETRY_GCR_BITS - bits;
    if (nlen < 0) {
        return DSHOT_TELEMETRY_NOEDGE;
    }

    // Data appears valid: track how early the reply came
    if (startMargin < bbMinMargin) {
        bbMinMargin = startMargin;
    }

    if (cmpTimeUs(now, bbNextMarginCheckUs) >= 0) {
        bbNextMarginCheckUs += BB_MARGIN_CHECK_INTERVAL_US;

        // Checks were skipped (no valid reply for a while, or boot): this one saw a single
        // reply, so measure again with the next reply before settling into the interval
        if (cmpTimeUs(now, bbNextMarginCheckUs) >= 0) {
            bbNextMarginCheckUs = now;
        }

        if (bbMinMargin > BB_START_MARGIN_SAMPLES) {
            bbPreambleSkip = bbMinMargin - BB_START_MARGIN_SAMPLES;
        } else {
            bbPreambleSkip = 0;
        }

        bbMinMargin = UINT32_MAX;
    }

    if (nlen > 0) {
        value <<= nlen;
        value |= 1 << (nlen - 1);
    }

    return dshotDecodeGcr(value);
}

#endif // USE_DSHOT_BITBANG
