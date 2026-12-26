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

#pragma once

#include <stdbool.h>
#include <stdint.h>

static inline bool navMissionRelativeWaypointIndexToAbsolute(
    const int16_t relativeIndex,
    const int16_t missionStartIndex,
    const uint16_t missionWaypointCount,
    const uint16_t maximumWaypointCount,
    int16_t *absoluteIndex)
{
    if (!absoluteIndex ||
        relativeIndex < 0 ||
        missionStartIndex < 0 ||
        missionWaypointCount == 0 ||
        missionStartIndex >= maximumWaypointCount) {
        return false;
    }

    const int32_t missionEndIndex = (int32_t)missionStartIndex + missionWaypointCount;
    const int32_t resolvedIndex = (int32_t)missionStartIndex + relativeIndex;
    if (missionEndIndex > maximumWaypointCount ||
        resolvedIndex < missionStartIndex ||
        resolvedIndex >= missionEndIndex) {
        return false;
    }

    *absoluteIndex = (int16_t)resolvedIndex;
    return true;
}

// Largest angle between course over ground and leg at which a corner may still be cut
#define NAV_FW_CORNER_CUT_MAX_OFF_LEG_CD 6000

/* The FLY_BY lead distance is worked out for an aircraft that flies along the leg to the waypoint. While
 * it is still turning onto that leg, a small distance says nothing about the corner ahead: cutting it
 * would drop the waypoint, and the leg with it. Angles in centidegrees. */
static inline bool navFwIsOnCourseForCornerCut(const int32_t courseOverGroundCd, const int32_t legBearingCd)
{
    int32_t offLegCd = (courseOverGroundCd - legBearingCd) % 36000;
    if (offLegCd > 18000) {
        offLegCd -= 36000;
    } else if (offLegCd < -18000) {
        offLegCd += 36000;
    }

    return offLegCd <= NAV_FW_CORNER_CUT_MAX_OFF_LEG_CD && offLegCd >= -NAV_FW_CORNER_CUT_MAX_OFF_LEG_CD;
}
