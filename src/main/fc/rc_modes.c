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

#include "rc_modes.h"

#include "common/bitarray.h"
#include "common/maths.h"
#include "common/utils.h"

#include "config/feature.h"
#include "config/parameter_group.h"
#include "config/parameter_group_ids.h"

#include "fc/config.h"
#include "fc/rc_controls.h"
#include "fc/runtime_config.h"
#include "fc/settings.h"

#include "rx/rx.h"

static uint8_t specifiedConditionCountPerMode[CHECKBOX_ITEM_COUNT];
static bool isUsingNAVModes = false;

boxBitmask_t rcModeActivationMask; // one bit per mode defined in boxId_e
static boxBitmask_t rcModeRawActivationMask;
static boxBitmask_t rcModeActivationOverrideMask;
static boxBitmask_t rcModeActivationOverrideSnapshot;
static bool rcModeActivationOverrideActive;

// TODO(alberto): It looks like we can now safely remove this assert, since everything
// but BB is able to handle more than 32 boxes and all the definitions use
// CHECKBOX_ITEM_COUNT rather than hardcoded values. Note, however, that BB will only
// log the first 32 flight modes, so the ones affecting actual flight should be <= 32.
//
// Leaving the assert commented for now, just in case there are some unexpected issues
// and someone else has to debug it.
// STATIC_ASSERT(CHECKBOX_ITEM_COUNT <= 32, too_many_box_modes);

PG_REGISTER_ARRAY(modeActivationCondition_t, MAX_MODE_ACTIVATION_CONDITION_COUNT, modeActivationConditions, PG_MODE_ACTIVATION_PROFILE, 0);
PG_REGISTER(modeActivationOperatorConfig_t, modeActivationOperatorConfig, PG_MODE_ACTIVATION_OPERATOR_CONFIG, 0);

PG_RESET_TEMPLATE(modeActivationOperatorConfig_t, modeActivationOperatorConfig,
    .modeActivationOperator = SETTING_MODE_RANGE_LOGIC_OPERATOR_DEFAULT
);

static void processAirmodeAirplane(void) {
    if (feature(FEATURE_AIRMODE) || IS_RC_MODE_ACTIVE(BOXAIRMODE)) {
        ENABLE_STATE(AIRMODE_ACTIVE);
    } else {
        DISABLE_STATE(AIRMODE_ACTIVE);
    }
}

static void processAirmodeMultirotor(void) {
    if ((rcControlsConfig()->airmodeHandlingType == STICK_CENTER) || (rcControlsConfig()->airmodeHandlingType == STICK_CENTER_ONCE)) {
        if (feature(FEATURE_AIRMODE) || IS_RC_MODE_ACTIVE(BOXAIRMODE)) {
            ENABLE_STATE(AIRMODE_ACTIVE);
        } else {
            DISABLE_STATE(AIRMODE_ACTIVE);
        }
    } else if (rcControlsConfig()->airmodeHandlingType == THROTTLE_THRESHOLD) {

        if (!ARMING_FLAG(ARMED)) {
            /*
             * Disarm disables airmode immediately
             */
            DISABLE_STATE(AIRMODE_ACTIVE);
        } else if (
            !STATE(AIRMODE_ACTIVE) &&
            rcCommand[THROTTLE] > rcControlsConfig()->airmodeThrottleThreshold &&
            (feature(FEATURE_AIRMODE) || IS_RC_MODE_ACTIVE(BOXAIRMODE))
        ) {
            /*
             * Airmode is allowed to be active only after ARMED and then THROTTLE goes above
             * activation threshold
             */
            ENABLE_STATE(AIRMODE_ACTIVE);
        } else if (
            STATE(AIRMODE_ACTIVE) &&
            !feature(FEATURE_AIRMODE) &&
            !IS_RC_MODE_ACTIVE(BOXAIRMODE)
        ) {
            /*
             *  When user disables BOXAIRMODE, turn airmode off as well
             */
            DISABLE_STATE(AIRMODE_ACTIVE);
        }

    } else {
        DISABLE_STATE(AIRMODE_ACTIVE);
    }
}

void processAirmode(void) {

    if (STATE(AIRPLANE)) {
        processAirmodeAirplane();
    } else if (STATE(MULTIROTOR)) {
        processAirmodeMultirotor();
    }
}

bool isUsingNavigationModes(void)
{
    return isUsingNAVModes;
}

bool isFwAutoModeActive(boxId_e mode)
{
    /* Sets activation priority of fixed wing auto tune/trim modes: Autotune -> Autotrim -> Autolevel */

    if (mode == BOXAUTOTUNE) {
        return IS_RC_MODE_ACTIVE(BOXAUTOTUNE);
    } else if (mode == BOXAUTOTRIM) {
        return IS_RC_MODE_ACTIVE(BOXAUTOTRIM) && !IS_RC_MODE_ACTIVE(BOXAUTOTUNE);
    } else if (mode == BOXAUTOLEVEL) {
        return IS_RC_MODE_ACTIVE(BOXAUTOLEVEL) && !IS_RC_MODE_ACTIVE(BOXAUTOTUNE) && !IS_RC_MODE_ACTIVE(BOXAUTOTRIM);
    }

    return false;
}

bool IS_RC_MODE_ACTIVE(boxId_e boxId)
{
    return bitArrayGet(rcModeActivationMask.bits, boxId);
}

static boxBitmask_t rcModeFlightModeMask(const boxBitmask_t *source)
{
    boxBitmask_t mask;
    memset(&mask, 0, sizeof(mask));

    const boxId_e modeBoxes[] = {
        BOXANGLE,
        BOXHORIZON,
        BOXNAVALTHOLD,
        BOXHEADINGHOLD,
        BOXNAVRTH,
        BOXNAVPOSHOLD,
        BOXMANUAL,
        BOXNAVLAUNCH,
        BOXNAVWP,
        BOXTURNASSIST,
        BOXSURFACE,
        BOXNAVCOURSEHOLD,
        BOXBRAKING,
        BOXNAVCRUISE,
        BOXSOARING,
        BOXANGLEHOLD,
    };

    for (unsigned i = 0; i < ARRAYLEN(modeBoxes); i++) {
        if (bitArrayGet(source->bits, modeBoxes[i])) {
            bitArraySet(mask.bits, modeBoxes[i]);
        }
    }

    return mask;
}

static void rcModeUpdateEffectiveActivationMask(void)
{
    rcModeActivationMask = rcModeRawActivationMask;

    if (rcModeActivationOverrideActive && !ARMING_FLAG(ARMED)) {
        BITARRAY_CLR_ALL(rcModeActivationOverrideMask.bits);
        rcModeActivationOverrideActive = false;
    }

    if (!rcModeActivationOverrideActive) {
        return;
    }

    const boxBitmask_t currentFlightModeMask = rcModeFlightModeMask(&rcModeRawActivationMask);
    if (memcmp(&currentFlightModeMask, &rcModeActivationOverrideSnapshot, sizeof(currentFlightModeMask)) != 0) {
        BITARRAY_CLR_ALL(rcModeActivationOverrideMask.bits);
        rcModeActivationOverrideActive = false;
        return;
    }

    for (unsigned i = 0; i < ARRAYLEN(rcModeActivationMask.bits); i++) {
        rcModeActivationMask.bits[i] |= rcModeActivationOverrideMask.bits[i];
    }
}

void rcModeUpdate(boxBitmask_t *newState)
{
    rcModeRawActivationMask = *newState;
    rcModeUpdateEffectiveActivationMask();
}

boxId_e rcModeSetActivationOverride(boxId_e boxId)
{
    const int previousOverride = rcModeActivationOverrideActive
        ? BITARRAY_FIND_FIRST_SET(rcModeActivationOverrideMask.bits, 0)
        : -1;

    rcModeActivationOverrideSnapshot = rcModeFlightModeMask(&rcModeRawActivationMask);
    BITARRAY_CLR_ALL(rcModeActivationOverrideMask.bits);
    bitArraySet(rcModeActivationOverrideMask.bits, boxId);
    rcModeActivationOverrideActive = true;
    rcModeUpdateEffectiveActivationMask();

    return previousOverride >= 0 ? (boxId_e)previousOverride : (boxId_e)BOXID_NONE;
}

void rcModeClearActivationOverride(boxId_e boxId)
{
    bitArrayClr(rcModeActivationOverrideMask.bits, boxId);
    rcModeActivationOverrideActive = BITARRAY_FIND_FIRST_SET(rcModeActivationOverrideMask.bits, 0) >= 0;
    rcModeUpdateEffectiveActivationMask();
}

bool isModeActivationConditionPresent(boxId_e modeId)
{
    return specifiedConditionCountPerMode[modeId] > 0;
}

bool isRangeActive(uint8_t auxChannelIndex, const channelRange_t *range)
{
    if (auxChannelIndex >= MAX_AUX_CHANNEL_COUNT || !IS_RANGE_USABLE(range)) {
        return false;
    }

    // No need to constrain() here, since we're testing for a closed range defined
    // by the channelRange_t. If channelValue has an invalid value, the test will
    // be false anyway.
    uint16_t channelValue = rxGetChannelValue(auxChannelIndex + NON_AUX_CHANNEL_COUNT);
    return (channelValue >= CHANNEL_RANGE_MIN + (range->startStep * CHANNEL_RANGE_STEP_WIDTH) &&
            channelValue < CHANNEL_RANGE_MIN + (range->endStep * CHANNEL_RANGE_STEP_WIDTH));
}

static bool isModeActivationConditionValid(boxId_e modeId, uint8_t auxChannelIndex, uint8_t startStep, uint8_t endStep)
{
    return ((unsigned)modeId < CHECKBOX_ITEM_COUNT) &&
           (auxChannelIndex < MAX_AUX_CHANNEL_COUNT) &&
           (startStep <= MAX_MODE_RANGE_STEP) &&
           (endStep <= MAX_MODE_RANGE_STEP);
}

bool setModeActivationCondition(uint8_t index, boxId_e modeId, uint8_t auxChannelIndex, uint8_t startStep, uint8_t endStep)
{
    if (index >= MAX_MODE_ACTIVATION_CONDITION_COUNT ||
        !isModeActivationConditionValid(modeId, auxChannelIndex, startStep, endStep)) {
        return false;
    }

    modeActivationCondition_t *mac = modeActivationConditionsMutable(index);
    mac->modeId = modeId;
    mac->auxChannelIndex = auxChannelIndex;
    mac->range.startStep = startStep;
    mac->range.endStep = endStep;

    updateUsedModeActivationConditionFlags();
    return true;
}

void validateAndFixModeActivationConditions(void)
{
    for (int index = 0; index < MAX_MODE_ACTIVATION_CONDITION_COUNT; index++) {
        modeActivationCondition_t *mac = modeActivationConditionsMutable(index);
        if (!isModeActivationConditionValid(mac->modeId, mac->auxChannelIndex, mac->range.startStep, mac->range.endStep)) {
            memset(mac, 0, sizeof(modeActivationCondition_t));
        }
    }
}

void updateActivatedModes(void)
{
    // Disable all modes to begin with
    boxBitmask_t newMask;
    memset(&newMask, 0, sizeof(newMask));

    // Unfortunately for AND logic it's not enough to simply check if any of the specified channel range conditions are valid for a mode.
    // We need to count the total number of conditions specified for each mode, and check that all those conditions are currently valid.
    uint8_t activeConditionCountPerMode[CHECKBOX_ITEM_COUNT];
    memset(activeConditionCountPerMode, 0, CHECKBOX_ITEM_COUNT);

    for (int index = 0; index < MAX_MODE_ACTIVATION_CONDITION_COUNT; index++) {
        const modeActivationCondition_t *mac = modeActivationConditions(index);
        if ((unsigned)mac->modeId < CHECKBOX_ITEM_COUNT &&
            isRangeActive(mac->auxChannelIndex, &mac->range)) {
            // Increment the number of valid conditions for this mode
            activeConditionCountPerMode[mac->modeId]++;
        }
    }

    // Now see which modes should be enabled
    for (int modeIndex = 0; modeIndex < CHECKBOX_ITEM_COUNT; modeIndex++) {
        // only modes with conditions specified are considered
        if (specifiedConditionCountPerMode[modeIndex] > 0) {
            // For AND logic, the specified condition count and valid condition count must be the same.
            // For OR logic, the valid condition count must be greater than zero.

            if (modeActivationOperatorConfig()->modeActivationOperator == MODE_OPERATOR_AND) {
                // AND the conditions
                if (activeConditionCountPerMode[modeIndex] == specifiedConditionCountPerMode[modeIndex]) {
                    bitArraySet(newMask.bits, modeIndex);
                }
            }
            else {
                // OR the conditions
                if (activeConditionCountPerMode[modeIndex] > 0) {
                    bitArraySet(newMask.bits, modeIndex);
                }
            }
        }
    }

    rcModeUpdate(&newMask);
}

void updateUsedModeActivationConditionFlags(void)
{
    memset(specifiedConditionCountPerMode, 0, CHECKBOX_ITEM_COUNT);
    for (int index = 0; index < MAX_MODE_ACTIVATION_CONDITION_COUNT; index++) {
        const modeActivationCondition_t *mac = modeActivationConditions(index);
        if ((unsigned)mac->modeId < CHECKBOX_ITEM_COUNT &&
            mac->auxChannelIndex < MAX_AUX_CHANNEL_COUNT &&
            IS_RANGE_USABLE(&mac->range)) {
            specifiedConditionCountPerMode[mac->modeId]++;
        }
    }

    isUsingNAVModes = isModeActivationConditionPresent(BOXNAVPOSHOLD) ||
                        isModeActivationConditionPresent(BOXNAVRTH) ||
                        isModeActivationConditionPresent(BOXNAVCOURSEHOLD) ||
                        isModeActivationConditionPresent(BOXNAVCRUISE) ||
                        isModeActivationConditionPresent(BOXNAVWP);
}
