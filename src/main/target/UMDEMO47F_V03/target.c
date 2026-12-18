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

#include <stdint.h>

#include "platform.h"

#include "drivers/io.h"
#include "drivers/pwm_mapping.h"
#include "drivers/timer.h"
#include "drivers/timer_def.h"

timerHardware_t timerHardware[] = {
    DEF_TIM(TIM13, CH1, PD7,  TIM_USE_OUTPUT_AUTO, 0, 0),  // S1 / M1 - DMA1 CH0
    DEF_TIM(TIM13, CH2, PD8,  TIM_USE_OUTPUT_AUTO, 0, 1),  // S2 / M2 - DMA1 CH1
    DEF_TIM(TIM13, CH3, PD9,  TIM_USE_OUTPUT_AUTO, 0, 2),  // S3 / M3 - DMA1 CH2
    DEF_TIM(TIM13, CH4, PD10, TIM_USE_OUTPUT_AUTO, 0, 3),  // S4 / M4 - DMA1 CH3
    DEF_TIM(TIM9,  CH3, PE3,  TIM_USE_OUTPUT_AUTO, 0, 0),  // S5 / M5 - DMA2 CH0
    DEF_TIM(TIM9,  CH4, PE4,  TIM_USE_OUTPUT_AUTO, 0, 1),  // S6 / M6 - DMA2 CH1
    DEF_TIM(TIM9,  CH1, PE5,  TIM_USE_OUTPUT_AUTO, 0, 2),  // S7 / M7 - DMA2 CH2
    DEF_TIM(TIM9,  CH2, PE6,  TIM_USE_OUTPUT_AUTO, 0, 3),  // S8 / M8 - DMA2 CH3

    // PC4 LED strip (TIM10_CH1) shares DMA2 handshake 11 with TIM9_CH2 (M8),
    // so it is omitted to keep all 8 motor outputs DShot-capable.
};

const int timerHardwareCount = sizeof(timerHardware) / sizeof(timerHardware[0]);
