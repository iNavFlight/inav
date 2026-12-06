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
#pragma once

#include <stdint.h>
#include <stdlib.h>
#include <stdint.h>

#include "navigation/navigation.h"

#define TERRAIN_TASK_RATE_HZ 5
#define TERRAIN_NO_DATA_DELAY_MS 1000

#define TERRAIN_TER_FILE_FORMAT_VERSION 50
#define TERRAIN_SPACING 30

// Sentinel returned by the terrain getters when no valid height/distance is
// available. It must lie outside the range of any real altitude or distance:
// terrain can legitimately be negative (below sea level), so INT32_MIN is used
// to guarantee it never collides with valid data.
#define TERRAIN_STATUS_NO_AMSL_DATA (INT32_MIN)
#define TERRAIN_STATUS_NO_AGL_DATA (-1)

// MAVLink sends 4x4 grids
#define TERRAIN_GRID_MAVLINK_SIZE 4

// a 2k grid_block on disk contains 8x7 of the mavlink grids.  Each
// grid block overlaps by one with its neighbour. This ensures that
// the altitude at any point can be calculated from a single grid
// block
#define TERRAIN_GRID_BLOCK_MUL_X 7
#define TERRAIN_GRID_BLOCK_MUL_Y 8

// this is the spacing between 32x28 grid blocks, in grid_spacing units
#define TERRAIN_GRID_BLOCK_SPACING_X ((TERRAIN_GRID_BLOCK_MUL_X-1)*TERRAIN_GRID_MAVLINK_SIZE)
#define TERRAIN_GRID_BLOCK_SPACING_Y ((TERRAIN_GRID_BLOCK_MUL_Y-1)*TERRAIN_GRID_MAVLINK_SIZE)

// giving a total grid size of a disk grid_block of 32x28
#define TERRAIN_GRID_BLOCK_SIZE_X (TERRAIN_GRID_MAVLINK_SIZE*TERRAIN_GRID_BLOCK_MUL_X)
#define TERRAIN_GRID_BLOCK_SIZE_Y (TERRAIN_GRID_MAVLINK_SIZE*TERRAIN_GRID_BLOCK_MUL_Y)
// heights are packed 10 bits each, so the whole 32x28 grid needs
// TERRAIN_GRID_BLOCK_SIZE_X * TERRAIN_GRID_BLOCK_SIZE_Y * 10 / 8 bytes.
// Integer math keeps this a valid array dimension (896 values -> 1120 bytes).
#define TERRAIN_GRID_BLOCK_DATA_SIZE ((TERRAIN_GRID_BLOCK_SIZE_X * TERRAIN_GRID_BLOCK_SIZE_Y * 10) / 8)
// each 10-bit height offset is stored at 2 m resolution, so a raw code of
// 0..1023 maps to 0..2046 m above heightBase
#define TERRAIN_HEIGHT_OFFSET_RESOLUTION_M 2

#define TASK_TERRAIN_RATE_MS   10
#define TERRAIN_MAX_DISTANCE_CM INT16_MAX

enum GridCacheState {
    GRID_CACHE_INVALID      = 0,    // when first initialised
    GRID_CACHE_DISKWAIT     = 1,    // when waiting for disk read
    GRID_CACHE_VALID        = 2,    // when at least partially valid
    GRID_CACHE_READING      = 3,    // disk read in flight, block content is partially overwritten
};

typedef struct __attribute__((packed)){
        // bitmap of 4x4 grids filled in from GCS (56 bits are used)
        uint64_t bitmap;

        // south west corner of block in degrees*10^7
        int32_t lat;
        int32_t lon;

        // crc of whole block, taken with crc=0
        uint16_t crc;

        // format version number
        uint16_t version;

        // grid spacing in meters
        uint16_t spacing;

        // heights in meters over a 32*28 grid, stored as 10-bit offsets from
        // heightBase, little-endian bit-packed (4 values / 5 bytes). Use
        // getHeightOffsetByIndex() to decode a single value.
        uint8_t heightOffset[TERRAIN_GRID_BLOCK_DATA_SIZE];
        int16_t heightBase;

        // indices info 32x28 grids for this degree reference
        uint16_t grid_idx_x;
        uint16_t grid_idx_y;

        // rounded latitude/longitude in degrees.
        int16_t lonDegrees;
        int8_t latDegrees;

} gridBlock_t;


/*
  grid_info is a broken down representation of a Location, giving
  the index terms for finding the right grid
 */
typedef struct {
    // rounded latitude/longitude in degrees.
    int8_t latDegrees;
    int16_t lonDegrees;

    // lat and lon of SW corner of this 32*28 grid, *10^7 degrees
    int32_t gridLat;
    int32_t gridLon;

    // indices info 32x28 grids for this degree reference
    uint16_t grid_idx_x;
    uint16_t grid_idx_y;

    // indexes into 32x28 grid
    uint8_t idx_x; // north (0..27)
    uint8_t idx_y; // east  (0..31)

    // fraction within the grid square
    float frac_x; // north (0..1)
    float frac_y; // east  (0..1)

    // file offset of this grid
    uint32_t file_offset;
} gridInfo_t;

typedef struct {
    gridBlock_t gridBlock;
    enum GridCacheState state;
    // the last time access was requested to this block, used for LRU
    timeMs_t lastAccessMs;
    // lat/lon this slot is expected to hold, captured when entering
    // GRID_CACHE_DISKWAIT. The disk read overwrites gridBlock (including its
    // lat/lon), so a READING slot can only be identified by these fields
    int32_t expectedLat;
    int32_t expectedLon;
} gridCache_t;


typedef struct terrainConfig_s {
    bool terrainEnabled;
} terrainConfig_t;

PG_DECLARE(terrainConfig_t, terrainConfig);

void terrainInit(void);
void terrainUpdateTask(timeUs_t currentTimeUs);
// Re-anchor the height reference at this location. Called by navigation when
// its altitude zero settles (at arming, per inav_reset_altitude) - the layer
// only receives the place, never the reason
void terrainReanchorReference(const gpsLocation_t *where);

int32_t terrainGetLastAMSL(void);
// Terrain height (m AMSL, map datum) at any location, straight from the block cache;
// TERRAIN_STATUS_NO_AMSL_DATA when the block is not loaded yet (a read gets scheduled)
float getHeightAmslMeters(const gpsLocation_t *loc);
int32_t terrainGetLastDistanceCm(void);

