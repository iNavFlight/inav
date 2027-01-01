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
    DEF_TIM(TIM13, CH3, PB0, TIM_USE_OUTPUT_AUTO, 0, 0),   // S1 / M1 - DMA1 CH0
    DEF_TIM(TIM13, CH4, PB1, TIM_USE_OUTPUT_AUTO, 0, 1),   // S2 / M2 - DMA1 CH1
    DEF_TIM(TIM13, CH1, PB2, TIM_USE_OUTPUT_AUTO, 0, 2),   // S3 / M3 - DMA1 CH2
    DEF_TIM(TIM13, CH2, PB3, TIM_USE_OUTPUT_AUTO, 0, 3),   // S4 / M4 - DMA1 CH3
    DEF_TIM(TIM10, CH1, PB8, TIM_USE_OUTPUT_AUTO, 0, 2),   // S5 / M5 - DMA2 CH2
    DEF_TIM(TIM11, CH1, PB9, TIM_USE_OUTPUT_AUTO, 0, 0),   // S6 / M6 - DMA2 CH0

    DEF_TIM(TIM9,  CH1, PE5, TIM_USE_LED,         0, 1),   // LED strip - DMA2 CH1
};

const int timerHardwareCount = sizeof(timerHardware) / sizeof(timerHardware[0]);
