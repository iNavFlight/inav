/*
 * This file is part of INAV Project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, the contents of this file may be used under the terms
 * of the GNU General Public License Version 3, as described below:
 *
 * This file is free software: you may copy, redistribute and/or modify
 * it under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This file is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see http://www.gnu.org/licenses/.
 */

//Run only this test:
// cmake -DTOOLCHAIN= .. && make terrain_unittest && ./src/test/unit/terrain_unittest --gtest_filter=Terrain*

#include <stdint.h>
#include <stdbool.h>

extern "C" {
    #include "terrain/terrain_utils.h"
    #include "common/time.h"
    #include "drivers/time.h"
    extern uint32_t usTicks;
    extern volatile timeMs_t sysTickUptime;
    extern volatile timeMs_t sysTickValStamp;
}

#include "unittest_macros.h"
#include "gtest/gtest.h"

SysTick_Type SysTickValue;
SysTick_Type *SysTick = &SysTickValue;


TEST(TerrainTest, calculateGridInfo)
{
    /////////////////////////////////////////////////////////////////////
    gpsLocation_t loc1 = { .lat = 374221234, .lon = -1220845678, .alt = 0 };
    gridInfo_t info1;

    calculateGridInfo(&loc1, &info1);

    EXPECT_EQ(info1.latDegrees, 37);
    EXPECT_EQ(info1.lonDegrees, -123);

    EXPECT_EQ(info1.latDegrees, 37);
    EXPECT_EQ(info1.lonDegrees, -123);

    EXPECT_EQ(info1.grid_idx_x, 65);
    EXPECT_EQ(info1.grid_idx_y, 96);

    EXPECT_EQ(info1.gridLat, 374204140);
    EXPECT_EQ(info1.gridLon, -1220904251);

    ////////////////////////////////////////////////////////////////////////
    gpsLocation_t loc2 = { .lat = 491304520, .lon = 165976430, .alt = 0 };
    gridInfo_t info2;

    calculateGridInfo(&loc2, &info2);

    EXPECT_EQ(info2.latDegrees, 49);
    EXPECT_EQ(info2.lonDegrees, 16);

    EXPECT_EQ(info2.grid_idx_x, 20);
    EXPECT_EQ(info2.grid_idx_y, 51);

    EXPECT_EQ(info2.idx_x, 4);
    EXPECT_EQ(info2.idx_y, 24);

    EXPECT_EQ(info2.gridLat, 491293581);
    EXPECT_EQ(info2.gridLon, 165873573);

    /////////////////////////////////////////////////////////////////////
}

// A block the SD reader gave up on must keep answering "unavailable" for its own
// location, and must not be handed out for another one through its leftover content
TEST(TerrainTest, findGridCacheUnavailableBlock)
{
    gpsLocation_t here = { .lat = 491304520, .lon = 165976430, .alt = 0 };
    gpsLocation_t elsewhere = { .lat = 501304520, .lon = 145976430, .alt = 0 };
    gridInfo_t infoHere;
    gridInfo_t infoElsewhere;
    calculateGridInfo(&here, &infoHere);
    calculateGridInfo(&elsewhere, &infoElsewhere);

    // first query allocates the slot and schedules the read: pending
    EXPECT_EQ(findGridCache(&infoHere), nullptr);
    gridBlock_t *block = getGridBlockToRead();
    ASSERT_NE(block, nullptr);
    // still pending while it waits for the disk
    EXPECT_EQ(findGridCache(&infoHere), nullptr);
    EXPECT_EQ(getGridBlockToRead(), block);

    // the reader gives up after a read that left another block's bytes in the slot
    block->lat = infoElsewhere.gridLat;
    block->lon = infoElsewhere.gridLon;
    setGridStatus(block, GRID_CACHE_UNAVAILABLE);

    gridCache_t *entry = findGridCache(&infoHere);
    ASSERT_NE(entry, nullptr);
    EXPECT_EQ(entry->state, GRID_CACHE_UNAVAILABLE);
    // a repeated query does not put the block back in the read queue
    EXPECT_EQ(getGridBlockToRead(), nullptr);

    // the leftover content does not make it the block of the other location:
    // that one is not in the cache, so it is pending and gets its own read
    EXPECT_EQ(findGridCache(&infoElsewhere), nullptr);
    EXPECT_NE(getGridBlockToRead(), nullptr);
}
