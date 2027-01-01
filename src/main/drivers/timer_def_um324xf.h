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

/*
 * UM324xF timer channel AF mappings and DesignWare DMA handshake assignments,
 * verified against the UM324xF datasheet and user manual.
 *
 * Because the DesignWare controllers do not use a DMAMUX, each timer channel
 * raises its request on one (or two) fixed handshake numbers of DMA1 or DMA2,
 * and any of the 8 channels (0..7) on that controller can service it.
 * The dmavar argument of DEF_TIM() selects the controller channel:
 *   - dmavar 0..7  : controller channel 0..7 using the primary handshake
 *   - dmavar 8..15 : controller channel 0..7 using the alternate handshake
 *                    (for channels with two handshakes in UM324xF Tables 11-1/11-2)
 */

#pragma once

#define timerDMASafeType_t  uint32_t

#define DEF_TIM_DMAMAP__D(dma, channel, handshake)  DMA_TAG(dma, channel, handshake)
#define DEF_TIM_DMAMAP__NONE                        DMA_NONE

#define DEF_TIM(tim, ch, pin, usage, flags, dmavar)     {               \
    tim,                                                                \
    IO_TAG(pin),                                                        \
    DEF_TIM_CHNL_ ## ch,                                                \
    DEF_TIM_OUTPUT(ch) | flags,                                         \
    IOCFG_AF_PP,                                                        \
    DEF_TIM_AF(TCH_## tim ## _ ## ch, pin),                             \
    usage,                                                              \
    DEF_TIM_DMAMAP(dmavar, tim ## _ ## ch)                              \
}

#define DEF_TIM_AF(timch, pin)        CONCAT(DEF_TIM_AF__, DEF_TIM_AF__ ## pin ## __ ## timch)
#define DEF_TIM_AF__D(af_n)           (af_n)

#define DEF_TIM_DMA_ALL(dma, hs) \
    D(dma, 0, hs), D(dma, 1, hs), D(dma, 2, hs), D(dma, 3, hs), \
    D(dma, 4, hs), D(dma, 5, hs), D(dma, 6, hs), D(dma, 7, hs)

#define DEF_TIM_DMA_ALL2(dma, hs0, hs1) \
    DEF_TIM_DMA_ALL(dma, hs0), DEF_TIM_DMA_ALL(dma, hs1)

// Timer channel DMA requests: (controller, primary handshake [, alternate handshake])
// Primary handshakes keep all four channels of each timer on independent handshake lines.
#define DEF_TIM_DMA__BTCH_TIM1_CH1     DEF_TIM_DMA_ALL2(2, 1, 3)
#define DEF_TIM_DMA__BTCH_TIM1_CH2     DEF_TIM_DMA_ALL2(2, 2, 6)
#define DEF_TIM_DMA__BTCH_TIM1_CH3     DEF_TIM_DMA_ALL(2, 6)
#define DEF_TIM_DMA__BTCH_TIM1_CH4     DEF_TIM_DMA_ALL(2, 4)
#define DEF_TIM_DMA__BTCH_TIM2_CH1     DEF_TIM_DMA_ALL(1, 5)
#define DEF_TIM_DMA__BTCH_TIM2_CH2     DEF_TIM_DMA_ALL(1, 6)
#define DEF_TIM_DMA__BTCH_TIM2_CH3     DEF_TIM_DMA_ALL(1, 1)
#define DEF_TIM_DMA__BTCH_TIM2_CH4     DEF_TIM_DMA_ALL2(1, 7, 6)
#define DEF_TIM_DMA__BTCH_TIM3_CH1     DEF_TIM_DMA_ALL(1, 4)
#define DEF_TIM_DMA__BTCH_TIM3_CH2     DEF_TIM_DMA_ALL(1, 5)
#define DEF_TIM_DMA__BTCH_TIM3_CH3     DEF_TIM_DMA_ALL(1, 7)
#define DEF_TIM_DMA__BTCH_TIM3_CH4     DEF_TIM_DMA_ALL(1, 2)
#define DEF_TIM_DMA__BTCH_TIM4_CH1     DEF_TIM_DMA_ALL(1, 0)
#define DEF_TIM_DMA__BTCH_TIM4_CH2     DEF_TIM_DMA_ALL(1, 3)
#define DEF_TIM_DMA__BTCH_TIM4_CH3     DEF_TIM_DMA_ALL(1, 7)
#define DEF_TIM_DMA__BTCH_TIM4_CH4     DEF_TIM_DMA_ALL(1, 8)
#define DEF_TIM_DMA__BTCH_TIM5_CH1     DEF_TIM_DMA_ALL(1, 2)
#define DEF_TIM_DMA__BTCH_TIM5_CH2     DEF_TIM_DMA_ALL(1, 4)
#define DEF_TIM_DMA__BTCH_TIM5_CH3     DEF_TIM_DMA_ALL(1, 0)
#define DEF_TIM_DMA__BTCH_TIM5_CH4     DEF_TIM_DMA_ALL2(1, 1, 3)
#define DEF_TIM_DMA__BTCH_TIM8_CH1     DEF_TIM_DMA_ALL(2, 2)
#define DEF_TIM_DMA__BTCH_TIM8_CH2     DEF_TIM_DMA_ALL2(2, 3, 2)
#define DEF_TIM_DMA__BTCH_TIM8_CH3     DEF_TIM_DMA_ALL2(2, 4, 2)
#define DEF_TIM_DMA__BTCH_TIM8_CH4     DEF_TIM_DMA_ALL(2, 7)
#define DEF_TIM_DMA__BTCH_TIM9_CH1     DEF_TIM_DMA_ALL(2, 10)
#define DEF_TIM_DMA__BTCH_TIM9_CH2     DEF_TIM_DMA_ALL(2, 11)
#define DEF_TIM_DMA__BTCH_TIM9_CH3     DEF_TIM_DMA_ALL(2, 12)
#define DEF_TIM_DMA__BTCH_TIM9_CH4     DEF_TIM_DMA_ALL(2, 13)
#define DEF_TIM_DMA__BTCH_TIM10_CH1    DEF_TIM_DMA_ALL(2, 11)
#define DEF_TIM_DMA__BTCH_TIM10_CH2    DEF_TIM_DMA_ALL(2, 12)
#define DEF_TIM_DMA__BTCH_TIM10_CH3    DEF_TIM_DMA_ALL(2, 13)
#define DEF_TIM_DMA__BTCH_TIM10_CH4    DEF_TIM_DMA_ALL(2, 8)
#define DEF_TIM_DMA__BTCH_TIM11_CH1    DEF_TIM_DMA_ALL(2, 12)
#define DEF_TIM_DMA__BTCH_TIM11_CH2    DEF_TIM_DMA_ALL(2, 13)
#define DEF_TIM_DMA__BTCH_TIM11_CH3    DEF_TIM_DMA_ALL(2, 8)
#define DEF_TIM_DMA__BTCH_TIM11_CH4    DEF_TIM_DMA_ALL(2, 9)
#define DEF_TIM_DMA__BTCH_TIM12_CH1    DEF_TIM_DMA_ALL(1, 13)
#define DEF_TIM_DMA__BTCH_TIM12_CH2    DEF_TIM_DMA_ALL(1, 8)
#define DEF_TIM_DMA__BTCH_TIM12_CH3    DEF_TIM_DMA_ALL(1, 9)
#define DEF_TIM_DMA__BTCH_TIM12_CH4    DEF_TIM_DMA_ALL(1, 10)
#define DEF_TIM_DMA__BTCH_TIM13_CH1    DEF_TIM_DMA_ALL(1, 8)
#define DEF_TIM_DMA__BTCH_TIM13_CH2    DEF_TIM_DMA_ALL(1, 9)
#define DEF_TIM_DMA__BTCH_TIM13_CH3    DEF_TIM_DMA_ALL(1, 10)
#define DEF_TIM_DMA__BTCH_TIM13_CH4    DEF_TIM_DMA_ALL(1, 11)
#define DEF_TIM_DMA__BTCH_TIM14_CH1    DEF_TIM_DMA_ALL(1, 9)
#define DEF_TIM_DMA__BTCH_TIM14_CH2    DEF_TIM_DMA_ALL(1, 10)
#define DEF_TIM_DMA__BTCH_TIM14_CH3    DEF_TIM_DMA_ALL(1, 11)
#define DEF_TIM_DMA__BTCH_TIM14_CH4    DEF_TIM_DMA_ALL(1, 12)

// Pin alternate functions for timer channels
#define DEF_TIM_AF__PA0__TCH_TIM2_CH1      D(1)
#define DEF_TIM_AF__PA0__TCH_TIM5_CH1      D(2)
#define DEF_TIM_AF__PA1__TCH_TIM2_CH2      D(1)
#define DEF_TIM_AF__PA1__TCH_TIM5_CH2      D(2)
#define DEF_TIM_AF__PA2__TCH_TIM2_CH3      D(1)
#define DEF_TIM_AF__PA2__TCH_TIM5_CH3      D(2)
#define DEF_TIM_AF__PA2__TCH_TIM9_CH1      D(3)
#define DEF_TIM_AF__PA3__TCH_TIM2_CH4      D(1)
#define DEF_TIM_AF__PA3__TCH_TIM5_CH4      D(2)
#define DEF_TIM_AF__PA3__TCH_TIM9_CH2      D(3)
#define DEF_TIM_AF__PA4__TCH_TIM1_CH3      D(2)
#define DEF_TIM_AF__PA5__TCH_TIM2_CH1      D(1)
#define DEF_TIM_AF__PA5__TCH_TIM1_CH4      D(2)
#define DEF_TIM_AF__PA5__TCH_TIM8_CH1N     D(3)
#define DEF_TIM_AF__PA5__TCH_TIM13_CH2     D(9)
#define DEF_TIM_AF__PA6__TCH_TIM3_CH1      D(2)
#define DEF_TIM_AF__PA6__TCH_TIM13_CH1     D(9)
#define DEF_TIM_AF__PA7__TCH_TIM1_CH1N     D(1)
#define DEF_TIM_AF__PA7__TCH_TIM3_CH2      D(2)
#define DEF_TIM_AF__PA7__TCH_TIM8_CH1N     D(3)
#define DEF_TIM_AF__PA7__TCH_TIM14_CH1     D(9)
#define DEF_TIM_AF__PA8__TCH_TIM1_CH1      D(1)
#define DEF_TIM_AF__PA9__TCH_TIM1_CH2      D(1)
#define DEF_TIM_AF__PA10__TCH_TIM1_CH3     D(1)
#define DEF_TIM_AF__PA11__TCH_TIM1_CH4     D(1)
#define DEF_TIM_AF__PA15__TCH_TIM2_CH1     D(1)
#define DEF_TIM_AF__PA15__TCH_TIM10_CH2    D(3)
#define DEF_TIM_AF__PB0__TCH_TIM1_CH2N     D(1)
#define DEF_TIM_AF__PB0__TCH_TIM3_CH3      D(2)
#define DEF_TIM_AF__PB0__TCH_TIM8_CH2N     D(3)
#define DEF_TIM_AF__PB0__TCH_TIM13_CH3     D(9)
#define DEF_TIM_AF__PB1__TCH_TIM1_CH3N     D(1)
#define DEF_TIM_AF__PB1__TCH_TIM3_CH4      D(2)
#define DEF_TIM_AF__PB1__TCH_TIM8_CH3N     D(3)
#define DEF_TIM_AF__PB1__TCH_TIM13_CH4     D(9)
#define DEF_TIM_AF__PB2__TCH_TIM10_CH3     D(3)
#define DEF_TIM_AF__PB2__TCH_TIM13_CH1     D(9)
#define DEF_TIM_AF__PB3__TCH_TIM2_CH2      D(1)
#define DEF_TIM_AF__PB3__TCH_TIM13_CH2     D(9)
#define DEF_TIM_AF__PB4__TCH_TIM3_CH1      D(2)
#define DEF_TIM_AF__PB5__TCH_TIM3_CH2      D(2)
#define DEF_TIM_AF__PB6__TCH_TIM4_CH1      D(2)
#define DEF_TIM_AF__PB7__TCH_TIM4_CH2      D(2)
#define DEF_TIM_AF__PB8__TCH_TIM4_CH3      D(2)
#define DEF_TIM_AF__PB8__TCH_TIM10_CH1     D(3)
#define DEF_TIM_AF__PB9__TCH_TIM4_CH4      D(2)
#define DEF_TIM_AF__PB9__TCH_TIM11_CH1     D(3)
#define DEF_TIM_AF__PB10__TCH_TIM2_CH3     D(1)
#define DEF_TIM_AF__PB11__TCH_TIM2_CH4     D(1)
#define DEF_TIM_AF__PB12__TCH_TIM12_CH3    D(10)
#define DEF_TIM_AF__PB13__TCH_TIM1_CH1N    D(1)
#define DEF_TIM_AF__PB13__TCH_TIM12_CH4    D(10)
#define DEF_TIM_AF__PB14__TCH_TIM1_CH2N    D(1)
#define DEF_TIM_AF__PB14__TCH_TIM8_CH2N    D(3)
#define DEF_TIM_AF__PB14__TCH_TIM12_CH1    D(9)
#define DEF_TIM_AF__PB15__TCH_TIM1_CH3N    D(1)
#define DEF_TIM_AF__PB15__TCH_TIM8_CH3N    D(3)
#define DEF_TIM_AF__PB15__TCH_TIM12_CH2    D(9)
#define DEF_TIM_AF__PC0__TCH_TIM5_CH1      D(2)
#define DEF_TIM_AF__PC1__TCH_TIM5_CH2      D(2)
#define DEF_TIM_AF__PC2__TCH_TIM5_CH3      D(2)
#define DEF_TIM_AF__PC3__TCH_TIM5_CH4      D(2)
#define DEF_TIM_AF__PC4__TCH_TIM10_CH1     D(3)
#define DEF_TIM_AF__PC5__TCH_TIM10_CH2     D(3)
#define DEF_TIM_AF__PC6__TCH_TIM3_CH1      D(2)
#define DEF_TIM_AF__PC6__TCH_TIM8_CH1      D(3)
#define DEF_TIM_AF__PC7__TCH_TIM3_CH2      D(2)
#define DEF_TIM_AF__PC7__TCH_TIM8_CH2      D(3)
#define DEF_TIM_AF__PC8__TCH_TIM3_CH3      D(2)
#define DEF_TIM_AF__PC8__TCH_TIM8_CH3      D(3)
#define DEF_TIM_AF__PC9__TCH_TIM3_CH4      D(2)
#define DEF_TIM_AF__PC9__TCH_TIM8_CH4      D(3)
#define DEF_TIM_AF__PC10__TCH_TIM10_CH4    D(3)
#define DEF_TIM_AF__PC11__TCH_TIM10_CH3    D(3)
#define DEF_TIM_AF__PD2__TCH_TIM11_CH2     D(3)
#define DEF_TIM_AF__PD3__TCH_TIM11_CH3     D(3)
#define DEF_TIM_AF__PD4__TCH_TIM11_CH4     D(3)
#define DEF_TIM_AF__PD5__TCH_TIM11_CH1     D(3)
#define DEF_TIM_AF__PD6__TCH_TIM11_CH3     D(3)
#define DEF_TIM_AF__PD7__TCH_TIM13_CH1     D(9)
#define DEF_TIM_AF__PD8__TCH_TIM13_CH2     D(9)
#define DEF_TIM_AF__PD9__TCH_TIM13_CH3     D(9)
#define DEF_TIM_AF__PD10__TCH_TIM13_CH4    D(9)
#define DEF_TIM_AF__PD12__TCH_TIM4_CH1     D(2)
#define DEF_TIM_AF__PD13__TCH_TIM4_CH2     D(2)
#define DEF_TIM_AF__PD14__TCH_TIM4_CH3     D(2)
#define DEF_TIM_AF__PD15__TCH_TIM4_CH4     D(2)
#define DEF_TIM_AF__PE3__TCH_TIM9_CH3      D(3)
#define DEF_TIM_AF__PE4__TCH_TIM9_CH4      D(3)
#define DEF_TIM_AF__PE5__TCH_TIM9_CH1      D(3)
#define DEF_TIM_AF__PE6__TCH_TIM9_CH2      D(3)
#define DEF_TIM_AF__PE7__TCH_TIM14_CH2     D(9)
#define DEF_TIM_AF__PE8__TCH_TIM1_CH1N     D(1)
#define DEF_TIM_AF__PE8__TCH_TIM14_CH3     D(9)
#define DEF_TIM_AF__PE9__TCH_TIM1_CH1      D(1)
#define DEF_TIM_AF__PE10__TCH_TIM1_CH2N    D(1)
#define DEF_TIM_AF__PE10__TCH_TIM14_CH4    D(9)
#define DEF_TIM_AF__PE11__TCH_TIM1_CH2     D(1)
#define DEF_TIM_AF__PE12__TCH_TIM1_CH3N    D(1)
#define DEF_TIM_AF__PE12__TCH_TIM14_CH1    D(9)
#define DEF_TIM_AF__PE13__TCH_TIM1_CH3     D(1)
#define DEF_TIM_AF__PE14__TCH_TIM1_CH4     D(1)
