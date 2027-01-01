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

/*
 * Which autoland approach record belongs to an uploaded mission waypoint.
 *
 * Waypoint 1 starts a new upload; a multi mission upload numbers its waypoints
 * straight through and flags the last one of every mission. missionIndex keeps
 * the mission being received between calls, lastWaypointNumber the last waypoint
 * handled. Returns false when there is no record to clear: special waypoints
 * (0 = home, 255 = desired position), missions beyond the last record, and
 * waypoints out of order or sent again, which setWaypoint() refuses as well.
 */
static inline bool navMissionUploadApproachIndex(
    const uint8_t waypointNumber,
    const bool isLastOfMission,
    const uint8_t maximumWaypointCount,
    const uint8_t firstMissionApproachIndex,
    const uint8_t approachCount,
    uint8_t *missionIndex,
    uint8_t *lastWaypointNumber,
    uint8_t *approachIndex)
{
    if (waypointNumber < 1 || waypointNumber > maximumWaypointCount) {
        return false;
    }

    if (waypointNumber == 1) {
        *missionIndex = 0;
    } else if (waypointNumber != *lastWaypointNumber + 1) {
        return false;
    }
    *lastWaypointNumber = waypointNumber;

    if (firstMissionApproachIndex + *missionIndex >= approachCount) {
        return false;
    }

    *approachIndex = firstMissionApproachIndex + *missionIndex;
    if (isLastOfMission) {
        (*missionIndex)++;
    }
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
