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

#include "common/axis.h"
#include "common/time.h"

#ifdef USE_MAG_GUIDED_CAL

// Guided compass calibration: the aircraft rests on each side and turns about the vertical, then an ellipsoid fit

#define MAG_CAL_SIDES               6       // numbered by the axis pointing up: +Z, -Z, +X, -X, +Y, -Y
#define MAG_CAL_SIDES_ALL           ((1 << MAG_CAL_SIDES) - 1)
#define MAG_CAL_BINS_PER_SIDE       12      // 30 degrees of turn about the vertical each
#define MAG_CAL_BINS_FOR_SIDE       11      // a side is done after at least 270 degrees

typedef enum {
    MAG_CAL_IDLE = 0,
    MAG_CAL_COLLECTING,
    MAG_CAL_SUCCESS,
    MAG_CAL_FAILED,
} magCalPhase_e;

typedef enum {
    MAG_CAL_FAIL_NONE = 0,
    MAG_CAL_FAIL_CANCELLED,
    MAG_CAL_FAIL_TIMEOUT,       // no new sample for a minute
    MAG_CAL_FAIL_SIDES,         // fewer than two sides asked for
    MAG_CAL_FAIL_FIT,           // the fit did not converge
    MAG_CAL_FAIL_RANGE,         // scales, cross terms or offsets out of range
    MAG_CAL_FAIL_RESIDUAL,      // the samples are off the fitted ellipsoid by more than 10 % of the field (RMS)
    MAG_CAL_FAIL_UNCONSTRAINED, // the sides done leave the offsets uncertain where the field points this way
} magCalFailure_e;

// Laid out as the MSP2_INAV_MAG_CALIBRATION_STATUS payload, which sends it whole
typedef struct magCalStatus_s {
    uint8_t phase;              // magCalPhase_e
    uint8_t failure;            // magCalFailure_e
    uint8_t sidesRequired;      // one bit per side
    uint8_t sidesDone;
    int8_t side;                // the side being collected, -1 when none
    uint8_t sideBins;           // bins filled on that side
    uint8_t binsPerSide;        // MAG_CAL_BINS_PER_SIDE
    uint8_t binsForSide;        // MAG_CAL_BINS_FOR_SIDE
    uint16_t residual;          // RMS of the fit, 0.1 % of the field
} magCalStatus_t;

typedef enum {
    MAG_CAL_UPDATE_NONE = 0,
    MAG_CAL_UPDATE_SAMPLE,      // the raw sample was taken
    MAG_CAL_UPDATE_SAVED,       // the last side is done and a new calibration saved
} magCalUpdate_e;

// Also mag_learn's: it collects only armed and resets on arming, the calibration runs only disarmed
extern int16_t magCalSamples[MAG_CAL_SIDES * MAG_CAL_BINS_PER_SIDE][XYZ_AXIS_COUNT];

// sidesRequired 0 means all six, so a setting added at the end of a stored record reads as all of them
void magCalibrationStart(uint8_t sidesRequired);
void magCalibrationCancel(void);
bool magCalibrationIsActive(void);
magCalUpdate_e magCalibrationUpdate(timeUs_t currentTimeUs, const int16_t raw[XYZ_AXIS_COUNT]);
void magCalibrationCheckTimeout(timeUs_t currentTimeUs);
const magCalStatus_t *magCalibrationGetStatus(void);

#endif
