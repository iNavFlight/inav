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

#include "drivers/bus.h"
#include "drivers/io.h"
#include "drivers/pwm_mapping.h"
#include "drivers/sensor.h"
#include "drivers/timer.h"

BUSDEV_REGISTER_SPI(busdev_icm42605, DEVHW_ICM42605, GYRO_1_SPI_BUS, GYRO_1_CS_PIN,
    GYRO_1_EXTI_PIN, DEVFLAGS_NONE, GYRO_1_ALIGN);
BUSDEV_REGISTER_SPI(busdev_icm56686, DEVHW_ICM56686, GYRO_1_SPI_BUS, GYRO_1_CS_PIN,
    GYRO_1_EXTI_PIN, DEVFLAGS_NONE, GYRO_1_ALIGN);
BUSDEV_REGISTER_SPI(busdev_lsm6dsk320x, DEVHW_LSM6D, GYRO_1_SPI_BUS, GYRO_1_CS_PIN,
    GYRO_1_EXTI_PIN, DEVFLAGS_NONE, GYRO_1_ALIGN);

// S2 selects CAD0 on the optional IST8310. CAD1 is tied to ground.
BUSDEV_REGISTER_I2C(busdev_ist8310_0, DEVHW_IST8310_0, MAG_I2C_BUS, 0x0C, NONE, DEVFLAGS_NONE, 0);
BUSDEV_REGISTER_I2C(busdev_ist8310_1, DEVHW_IST8310_1, MAG_I2C_BUS, 0x0D, NONE, DEVFLAGS_NONE, 0);

timerHardware_t timerHardware[] = {
    DEF_TIM(TIM8,  CH1,  PC6,    TIM_USE_OUTPUT_AUTO,  0, 1),  // M1 DMA2_S2_Ch7
    DEF_TIM(TIM8,  CH2,  PC7,    TIM_USE_OUTPUT_AUTO,  0, 1),  // M2 DMA2_S3_Ch7
    DEF_TIM(TIM8,  CH3,  PC8,    TIM_USE_OUTPUT_AUTO,  0, 1),  // M3 DMA2_S4_Ch7
    DEF_TIM(TIM8,  CH4,  PC9,    TIM_USE_OUTPUT_AUTO,  0, 0),  // M4 DMA2_S7_Ch7

    DEF_TIM(TIM3, CH1, PB4,      TIM_USE_OUTPUT_AUTO, 0, 0),  // M5 DMA1_S4_Ch5
    DEF_TIM(TIM3, CH2, PB5,      TIM_USE_OUTPUT_AUTO, 0, 0),  // M6 DMA1_S5_Ch5
    DEF_TIM(TIM3, CH3, PB0,      TIM_USE_OUTPUT_AUTO, 0, 0),  // M7 DMA1_S7_Ch5
    DEF_TIM(TIM3, CH4, PB1,      TIM_USE_OUTPUT_AUTO, 0, 0),  // M8 DMA1_S2_Ch5

    DEF_TIM(TIM1, CH1, PA8,      TIM_USE_LED,         0, 1),  // LED strip DMA2_S1_Ch6
};

const int timerHardwareCount = sizeof(timerHardware) / sizeof(timerHardware[0]);
