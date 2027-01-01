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
 * Free Software Foundation, either version 3 of the License or (at your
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

///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////
/*
 * Terrain subsystem notes:
 * This module runs in the main loop without an RTOS. It relies on synchronous SD card
 * access for terrain data, which is subject to I/O latency. Because there is no
 * background thread to handle blocking operations, increasing the update frequency
 * or adding "look-ahead" calculations for multiple GPS positions is not recommended.
 */
///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////

#include "platform.h"

#ifdef USE_TERRAIN

#include "config/parameter_group.h"
#include "config/parameter_group_ids.h"

#include "terrain.h"
#include "terrain_utils.h"
#include "terrain_io.h"

#include "common/utils.h"

#include "navigation/navigation.h"
#include "navigation/navigation_private.h"

#include "drivers/sdcard/sdcard.h"
#include "drivers/time.h"


PG_REGISTER_WITH_RESET_TEMPLATE(terrainConfig_t, terrainConfig, PG_TERRAIN_CONFIG, 1);

PG_RESET_TEMPLATE(terrainConfig_t, terrainConfig,
                  .terrainEnabled = false,
);

// about one metre of latitude, in the 1e-7 degree units of the coordinates
#define TERRAIN_HOME_LOCATION_NEAR 100


static struct {
    timeMs_t lastUpdate;
    int32_t terrainAGL;     // cm
    int32_t terrainAMSL;    // cm
} terrainHeight = {
    .terrainAGL = 0,
    .lastUpdate = 0,
    .terrainAMSL = 0,
};

static struct {
    // what the map answered for homeLocation: PENDING until it is loaded,
    // UNAVAILABLE when there is no data for it and none will come
    terrainHeightStatus_e homeAltitudeStatus;
    float homeAltitudeM;
    gpsLocation_t homeLocation;
} terrainHomePos = {
    .homeAltitudeStatus = TERRAIN_HEIGHT_PENDING,
    .homeAltitudeM = 0.0f,
    .homeLocation = {.lat = 0, .lon = 0},
};

// true once a terrain height was read from the SD card, the pre arm reference
// load sets it. It carries the "SD card and tiles are readable" proof on its
// own, so while armed the reference itself may still reload (an emergency
// rearm restores the zero position and the height must be read again)
static bool isReadingOk = false;

/**
 * @brief Get the height above mean sea level (AMSL) in meters for a given GPS location.
 */
terrainHeightStatus_e getHeightAmslMeters(const gpsLocation_t *loc, float *heightM)
{
    if(isTerrainIoFailure()){
        return TERRAIN_HEIGHT_UNAVAILABLE;
    }

    gridInfo_t info;
    calculateGridInfo(loc, &info);

    if (info.idx_x > TERRAIN_GRID_BLOCK_SIZE_X - 2) {
        return TERRAIN_HEIGHT_UNAVAILABLE;
    }
    if (info.idx_y > TERRAIN_GRID_BLOCK_SIZE_Y - 2) {
        return TERRAIN_HEIGHT_UNAVAILABLE;
    }

    // find the grid, a block that is not in the cache gets its read scheduled
    gridCache_t *cache = findGridCache(&info);
    if(cache == NULL){
        return TERRAIN_HEIGHT_PENDING;
    }
    if(cache->state == GRID_CACHE_UNAVAILABLE){
        return TERRAIN_HEIGHT_UNAVAILABLE;
    }
    gridBlock_t *grid = &cache->gridBlock;

    // check we have all 4 required heights. The block was read and validated, so a missing
    // one is a hole in the file and reading the block again would not fill it
    if (!checkBitmap(grid, info.idx_x,   info.idx_y) || !checkBitmap(grid, info.idx_x, info.idx_y + 1) || !checkBitmap(grid, info.idx_x + 1, info.idx_y) || !checkBitmap(grid, info.idx_x + 1, info.idx_y + 1)) {
        return TERRAIN_HEIGHT_UNAVAILABLE;
    }

    // hXY are the heights of the 4 surrounding grid points, reconstructed from
    // the packed 10-bit offsets plus the block's heightBase
    const int16_t h00 = grid->heightBase + TERRAIN_HEIGHT_OFFSET_RESOLUTION_M * getHeightOffsetByIndex(grid, info.idx_x+0, info.idx_y+0);
    const int16_t h01 = grid->heightBase + TERRAIN_HEIGHT_OFFSET_RESOLUTION_M * getHeightOffsetByIndex(grid, info.idx_x+0, info.idx_y+1);
    const int16_t h10 = grid->heightBase + TERRAIN_HEIGHT_OFFSET_RESOLUTION_M * getHeightOffsetByIndex(grid, info.idx_x+1, info.idx_y+0);
    const int16_t h11 = grid->heightBase + TERRAIN_HEIGHT_OFFSET_RESOLUTION_M * getHeightOffsetByIndex(grid, info.idx_x+1, info.idx_y+1);

    // do a simple dual linear interpolation. We could do something
    // fancier, but it probably isn't worth it as long as the
    // grid_spacing is kept small enough
    const float avg1 = (1.0f-info.frac_x) * h00  + info.frac_x * h10;
    const float avg2 = (1.0f-info.frac_x) * h01  + info.frac_x * h11;
    *heightM = (1.0f-info.frac_y) * avg1 + info.frac_y * avg2;

    return TERRAIN_HEIGHT_OK;
}

void terrainInit(void)
{
}

// true while the stored reference belongs to the position where the altitude was last zeroed
static bool isHomeLocationCurrent(void)
{
    return terrainHomePos.homeLocation.lat == posControl.altZeroLocation.lat
        && terrainHomePos.homeLocation.lon == posControl.altZeroLocation.lon;
}

// true while the stored reference was read within about a metre of the position where the
// altitude was last zeroed. Used on the ground only: while the altitude resets run, that
// position moves with every GPS sample, by the receiver's own noise even when the aircraft
// stands still, and the task follows it at its own rate. Over such a step the map height
// barely changes. A real move (carried away) is far beyond it
static bool isHomeLocationNear(void)
{
    return ABS((int64_t)terrainHomePos.homeLocation.lat - posControl.altZeroLocation.lat) <= TERRAIN_HOME_LOCATION_NEAR
        && ABS((int64_t)terrainHomePos.homeLocation.lon - posControl.altZeroLocation.lon) <= TERRAIN_HOME_LOCATION_NEAR;
}

bool terrainGetHomeAltitudeM(float *heightM)
{
    // the task follows a moved zero position at its own rate; until it has caught up, the
    // stored height belongs to another place and must not be used. Armed, the zero position
    // is frozen and the match has to be exact. On the ground it moves with every GPS sample,
    // so a reference read within about a metre is accepted
    if (!posControl.altZeroLocation.valid || terrainHomePos.homeAltitudeStatus != TERRAIN_HEIGHT_OK || (ARMING_FLAG(ARMED) ? !isHomeLocationCurrent() : !isHomeLocationNear())) {
        return false;
    }

    *heightM = terrainHomePos.homeAltitudeM;
    return true;
}

/**
 * @brief Update the terrain subsystem.
 *
 * This function checks the status of the SD card and attempts to load terrain data into the cache.
 * It also tries to determine the home altitude based on the position where the altitude was zeroed.
 */
void terrainUpdateTask(timeUs_t currentTimeUs)
{
    UNUSED(currentTimeUs);

    if(terrainConfig()->terrainEnabled == false){
        return;
    }

    if(STATE(GPS_FIX) == false){
        return;
    }

    /////////////////////////////////////////////////////////////////////////////////////////////////////
    //the altitude reference: the position estimator saves the position where it last zeroed the altitude
    //(posControl.altZeroLocation), we keep our own copy of those coordinates and ask the map again when
    //they change. This runs before the armed check below: an emergency rearm restores the zero position
    //while armed, and the answer for the old position says nothing about the restored one
    if(posControl.altZeroLocation.valid && !isHomeLocationCurrent()) {
        terrainHomePos.homeAltitudeStatus = TERRAIN_HEIGHT_PENDING;
        terrainHomePos.homeLocation.lat = posControl.altZeroLocation.lat;
        terrainHomePos.homeLocation.lon = posControl.altZeroLocation.lon;
    }

    if(ARMING_FLAG(ARMED) && (isReadingOk == false || terrainHomePos.homeAltitudeStatus == TERRAIN_HEIGHT_UNAVAILABLE)){
        //vehicle is armed and either no terrain read ever succeeded, so we are not sure it's possible to load data from the SD card,
        //or the map has no data for the reference position. Without the reference there is no AGL, don't touch the SD card during flight
        return;
    }

    //loading the reference before arming also checks the TER files are present and the SD card is readable
    if(posControl.altZeroLocation.valid && terrainHomePos.homeAltitudeStatus != TERRAIN_HEIGHT_OK) {
        float heightASLHome;
        terrainHomePos.homeAltitudeStatus = getHeightAmslMeters(&terrainHomePos.homeLocation, &heightASLHome);

        if(terrainHomePos.homeAltitudeStatus == TERRAIN_HEIGHT_OK){
            terrainHomePos.homeAltitudeM = heightASLHome;
            isReadingOk = true;
        }
    }
    /////////////////////////////////////////////////////////////////////////////////////////////////////


    /////////////////////////////////////////////////////////////////////////////////////////////////////
    float homeAltitudeM;
    if(terrainGetHomeAltitudeM(&homeAltitudeM))
    {
        float heightASL;
        if(getHeightAmslMeters(&gpsSol.llh, &heightASL) == TERRAIN_HEIGHT_OK){
            terrainHeight.terrainAMSL = (int32_t)(heightASL * 100.0f);
            terrainHeight.terrainAGL =  MAX(0, ((int32_t)getEstimatedActualPosition(Z) + (int32_t)(homeAltitudeM * 100.0f)) - terrainHeight.terrainAMSL);
            terrainHeight.lastUpdate = millis();
        }
    }
    /////////////////////////////////////////////////////////////////////////////////////////////////////
}

int32_t terrainGetLastAMSL(void){
    if(!terrainConfig()->terrainEnabled){
        return TERRAIN_STATUS_NO_AMSL_DATA;
    }

    return terrainHeight.lastUpdate + TERRAIN_NO_DATA_DELAY_MS < millis() ? TERRAIN_STATUS_NO_AMSL_DATA : terrainHeight.terrainAMSL;
}

int32_t terrainGetLastDistanceCm(void)
{
    //start a terrain system after the first query to terrain height
    if(!terrainConfig()->terrainEnabled){
        return TERRAIN_STATUS_NO_AGL_DATA;
    }

    return terrainHeight.lastUpdate + TERRAIN_NO_DATA_DELAY_MS < millis() ? TERRAIN_STATUS_NO_AGL_DATA : terrainHeight.terrainAGL;
}

#endif