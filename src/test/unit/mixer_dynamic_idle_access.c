/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify this software
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation, either version 3 of the License, or (at your option) any
 * later version.
 *
 * INAV is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of FITNESS FOR A PARTICULAR
 * PURPOSE. See the GNU General Public License for more details.
 */

// Test-only access shim for mixer_dynamic_idle_unittest.cc: the dynamic idle's
// controller and its state are file-static in flight/mixer.c.

#include "flight/mixer.c"

void testDynamicIdleStart(uint16_t minRpm, float hz)
{
    motorConfigMutable()->dynamicIdleMinRpm = minRpm;
    dynamicIdleReset();
    dynamicIdleThrottleRaised = true;
    dynamicIdleLastHz = hz;
    pt1FilterReset(&dynamicIdleHzLpf, hz);
}

float testDynamicIdleIncrease(float minHz, float dT) { return dynamicIdleIncrease(minHz, dT); }

// As applyDynamicIdle() calls it, behind its filter
float testDynamicIdleFilteredIncrease(float minHz, float dT)
{
    return dynamicIdleIncrease(pt1FilterApply3(&dynamicIdleHzLpf, minHz, dT), dT);
}
