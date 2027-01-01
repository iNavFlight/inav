/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_system.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of SYSTEM LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL SYSTEM driver contains a set of generic APIs that can be
    used by user:
      (+) Some of the FLASH features need to be handled in the SYSTEM file:
          read wait cycles (latency), instruction / data cache, prefetch
      (+) Access to SYSCFG registers: EXTI line to port routing and STOP mode
          wake-up per line, EXTI interrupt synchronisation mode (EXTIWR),
          EMAC PHY interface, ADC trigger sources, TIM1 / TIM8 break output,
          timer debug stop, LVD NMI / interrupt gate, Flash power-down
          handshakes, SysTick calibration value (SCRVR)
      (+) Access to the ICACHE / DCACHE blocks (state polling, statistics)

    [..]
    UM324xF specifics:
      (+) The Flash latency lives in EFC_TIME (key protected, written together
          with the 0xA5 key); program / erase and the full timing setup are in
          um324xf_ll_efc.h.
      (+) The caches are two separate blocks (ICACHE 4 KB at 0x40E03000,
          DCACHE at 0x40E04000, 256 bytes in the manual - 512 measured, see
          below) with the same register layout; there is no reset bit, a
          cache is emptied by switching it off and on (measured: every line
          misses again after LL_CACHE_Restart()). Enable takes time: poll
          LL_CACHE_GetState(). LL_CACHE_Restart() does the whole sequence
          (needed after a Flash program / erase, UM 4.3.2.2).
      (+) Measured on the board (2026-10-16, HCLK 288 MHz, same results with
          the LL and the standard peripheral library):
          - Both caches have 16-byte lines.
          - DCACHE holds 512 bytes, not the manual's 256: 2-way set
            associative, 16 sets, so addresses 256 bytes apart share a set.
            A contiguous 512-byte table read 20 times misses only on the
            first pass; 640 bytes start to thrash. LL_DCACHE_SIZE keeps the
            manual's value.
          - The replacement is not LRU: once both ways of a set are full, a
            new line always replaces the same way. Three same-set addresses
            read in turn hit only once per round.
          - ICACHE: 3 KB of straight code repeated stays cached, 4 KB almost
            (the calling loop shares the cache), 6 KB misses about 260 lines
            per pass - consistent with the manual's 4 KB.
          - Disable is immediate: the first poll already reads OFF,
            TURNING_OFF was never seen. Enable goes through TURNING_ON with
            INV_STATUS = 1 and takes about 200 core cycles (ICACHE) / 80
            (DCACHE), polling included. Flash data read during TURNING_ON
            is correct.
          - CACHE_STATUS bit 4, reserved in the manual, reads 1 while the
            cache is enabled (STATUS = 0x12 when ON) and 0 when off;
            LL_CACHE_GetState() masks it out.
          - A system reset (SYSRESETREQ) returns CTRL to 0x40 and STATUS and
            both counters to 0, the manual's reset values.
      (+) DCACHE caches data reads from Flash only: a const table the
          compiler places in SRAM is never counted. With Keil, a
          const volatile object goes to .data (SRAM); a plain const one
          stays in Flash (.constdata).
      (+) The manual gives no counting unit for HITCNT / MISSCNT. Measured:
          DCACHE counts one per data read (hits + misses = number of reads),
          ICACHE one per 32-bit instruction fetch (2 KB of 16-bit NOPs: 512
          hits + misses). Neither counts while the cache is off or
          STATIS_EN = 0, and a write of any value clears the counter
          (0x12345678 and 0xFFFFFFFF both read back 0): the counters cannot
          be preset, although the manual marks them R/W.
      (+) Prefetch: the manual allows changing the bit only while the cache
          is off and warns that it may lower the efficiency. Measured: written
          while the cache is on, the bit reads back set. On DCACHE prefetch
          changed neither the counts nor the time of a sequential 1 KB read;
          on ICACHE it cut a cold run of 2 KB of straight code from 1550 to
          1359 cycles (same number of misses). No slowdown was seen in these
          tests.
      (+) Flash read wait cycles (EFC_TIME.RWAITCYC) at 288 MHz with the
          caches off: each extra wait cycle costs 1 cycle per 16 bytes of
          straight code (one Flash access per 16 bytes) and about 3 cycles
          per 32-bit data read (about 24 cycles per read at 5). With the
          caches on, the SYSTEM workload took the same time at 5, 6 and 7.
      (+) The EXTI trigger conditions are GPIO registers (um324xf_ll_gpio.h);
          SYSCFG only selects which port drives a line. EXTI0 and EXTI1 can
          also be routed to PH0 / PH1; all other lines accept PA..PE only.
      (+) SYSCFG_EXTIWR.INT_SEL must stay 1; the driver
          never clears it.
      (+) STOP wake-up with IESEL = 1 (LL_SYSCFG_EXTI_MODE_STOP): the wake-up
          interrupt stays asserted until EXTIx_CLR is written 1 (UM 9.1.8);
          clearing the GPIO EXTI flag alone does not release it. Clear it in
          the EXTI interrupt handler (LL_SYSCFG_ClearEXTIWakeUp(), then
          LL_SYSCFG_ReleaseEXTIWakeUpClear()): the handler runs right after
          the wake-up, before the code following WFI, and is re-entered
          forever otherwise (seen on the board, PMU example).
      (+) There is no DBGMCU block; the only debug freeze is
          SYSCFG_TIMCFGR.TIMx_DEBUG_STOP (LL_SYSCFG_EnableTIMDebugStop()).
      (+) SYSCFG has no clock enable bit in the RCM and no write protection.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_SYSTEM_H
#define UM324XF_LL_SYSTEM_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (EFC) || defined (SYSCFG) || defined (ICACHE) || defined (DCACHE)

/** @defgroup SYSTEM_LL SYSTEM
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/

/* Private constants ---------------------------------------------------------*/

/* Private macros ------------------------------------------------------------*/
/** @defgroup SYSTEM_LL_Private_Macros SYSTEM Private Macros
  * @{
  */
#define LL_SYSCFG_EXTI_REG(__LINE__)       (SYSCFG->EXTICR[(__LINE__) >> 2U])   /*!< EXTICRx register holding the line */
#define LL_SYSCFG_EXTI_SHIFT(__LINE__)     (((__LINE__) & 0x3U) << 2U)          /*!< Bit offset of the 4-bit port field */
#define LL_SYSCFG_EXTI_WKEN(__LINE__)      (SYSCFG_EXTICR0_EXTI0_WKEN << ((__LINE__) & 0x3U))          /*!< STOP wake-up enable bit of the line */
#define LL_SYSCFG_EXTI_WKEDGE(__LINE__)    (SYSCFG_EXTICR0_EXTI0_WK_EDGE_SEL << ((__LINE__) & 0x3U))   /*!< STOP wake-up edge bit of the line */
#define LL_SYSCFG_EXTI_WKFLAG(__LINE__)    (SYSCFG_EXTICR0_EXTI0_WK_FLAG << ((__LINE__) & 0x3U))       /*!< STOP wake-up flag bit of the line */
/**
  * @}
  */

/* Exported types ------------------------------------------------------------*/
/* Exported constants --------------------------------------------------------*/
/** @defgroup SYSTEM_LL_Exported_Constants SYSTEM Exported Constants
  * @{
  */

/** @defgroup SYSTEM_LL_EC_EMAC EMAC PHY interface
  * @{
  */
#define LL_SYSCFG_EMAC_MII                 0x00000000U                 /*!< MII interface to the external PHY (reset value) */
#define LL_SYSCFG_EMAC_RGMII               (0x1U << SYSCFG_EMACMR_EMACMR_Pos)   /*!< RGMII interface */
#define LL_SYSCFG_EMAC_RMII                (0x4U << SYSCFG_EMACMR_EMACMR_Pos)   /*!< RMII interface */
/**
  * @}
  */

/** @defgroup SYSTEM_LL_EC_ADC_RGLTRIG ADC regular group external trigger source
  * @{
  */
#define LL_SYSCFG_ADC_RGLTRIG_EXTI11       (0x0U << SYSCFG_ADCETSR_RGL_TRIG_SEL_Pos)   /*!< EXTI line 11 (reset value) */
#define LL_SYSCFG_ADC_RGLTRIG_EXTI10       (0x1U << SYSCFG_ADCETSR_RGL_TRIG_SEL_Pos)   /*!< EXTI line 10 */
#define LL_SYSCFG_ADC_RGLTRIG_EXTI6        (0x2U << SYSCFG_ADCETSR_RGL_TRIG_SEL_Pos)   /*!< EXTI line 6 */
#define LL_SYSCFG_ADC_RGLTRIG_LPTIM1       (0x3U << SYSCFG_ADCETSR_RGL_TRIG_SEL_Pos)   /*!< LPTIM1_OUT */
#define LL_SYSCFG_ADC_RGLTRIG_LPTIM2       (0x4U << SYSCFG_ADCETSR_RGL_TRIG_SEL_Pos)   /*!< LPTIM2_OUT */
/**
  * @}
  */

/** @defgroup SYSTEM_LL_EC_ADC_INJTRIG ADC injected group external trigger source
  * @{
  */
#define LL_SYSCFG_ADC_INJTRIG_EXTI15       (0x0U << SYSCFG_ADCETSR_INJ_TRIG_SEL_Pos)   /*!< EXTI line 15 (reset value) */
#define LL_SYSCFG_ADC_INJTRIG_EXTI9        (0x1U << SYSCFG_ADCETSR_INJ_TRIG_SEL_Pos)   /*!< EXTI line 9 */
#define LL_SYSCFG_ADC_INJTRIG_EXTI5        (0x2U << SYSCFG_ADCETSR_INJ_TRIG_SEL_Pos)   /*!< EXTI line 5 */
#define LL_SYSCFG_ADC_INJTRIG_LPTIM1       (0x3U << SYSCFG_ADCETSR_INJ_TRIG_SEL_Pos)   /*!< LPTIM1_OUT */
#define LL_SYSCFG_ADC_INJTRIG_LPTIM2       (0x4U << SYSCFG_ADCETSR_INJ_TRIG_SEL_Pos)   /*!< LPTIM2_OUT */
/**
  * @}
  */

/** @defgroup SYSTEM_LL_EC_TIM_BREAK Timer break configuration
  * @{
  */
#define LL_SYSCFG_TIM1_BREAK               SYSCFG_TIMCFGR_TIM1_BRKR    /*!< TIM1 break output selector */
#define LL_SYSCFG_TIM8_BREAK               SYSCFG_TIMCFGR_TIM8_BRKR    /*!< TIM8 break output selector */
#define LL_SYSCFG_TIM_BREAK_OUTPUT_LOW     0x00000001U                 /*!< On break, OCx and OCxN are both driven 0 (reset value) */
#define LL_SYSCFG_TIM_BREAK_OUTPUT_IDLE    0x00000000U                 /*!< On break, OCx and OCxN take their OCxP / OCxNP polarity */
/**
  * @}
  */

/** @defgroup SYSTEM_LL_EC_EXTI_PORT EXTI PORT
  * @{
  */
#define LL_SYSCFG_EXTI_PORTA               0x00000000U                 /*!< EXTI PORT A */
#define LL_SYSCFG_EXTI_PORTB               0x00000001U                 /*!< EXTI PORT B */
#define LL_SYSCFG_EXTI_PORTC               0x00000002U                 /*!< EXTI PORT C */
#define LL_SYSCFG_EXTI_PORTD               0x00000003U                 /*!< EXTI PORT D */
#define LL_SYSCFG_EXTI_PORTE               0x00000004U                 /*!< EXTI PORT E */
#define LL_SYSCFG_EXTI_PORTH               0x00000007U                 /*!< EXTI PORT H (lines 0 and 1 only) */
/**
  * @}
  */

/** @defgroup SYSTEM_LL_EC_EXTI_LINE EXTI LINE
  * @note   The value is the line number; the driver derives the EXTICRx register and field from it.
  * @{
  */
#define LL_SYSCFG_EXTI_LINE0               0x00000000U                 /*!< EXTI_POSITION_0  | EXTICR[0] */
#define LL_SYSCFG_EXTI_LINE1               0x00000001U                 /*!< EXTI_POSITION_4  | EXTICR[0] */
#define LL_SYSCFG_EXTI_LINE2               0x00000002U                 /*!< EXTI_POSITION_8  | EXTICR[0] */
#define LL_SYSCFG_EXTI_LINE3               0x00000003U                 /*!< EXTI_POSITION_12 | EXTICR[0] */
#define LL_SYSCFG_EXTI_LINE4               0x00000004U                 /*!< EXTI_POSITION_0  | EXTICR[1] */
#define LL_SYSCFG_EXTI_LINE5               0x00000005U                 /*!< EXTI_POSITION_4  | EXTICR[1] */
#define LL_SYSCFG_EXTI_LINE6               0x00000006U                 /*!< EXTI_POSITION_8  | EXTICR[1] */
#define LL_SYSCFG_EXTI_LINE7               0x00000007U                 /*!< EXTI_POSITION_12 | EXTICR[1] */
#define LL_SYSCFG_EXTI_LINE8               0x00000008U                 /*!< EXTI_POSITION_0  | EXTICR[2] */
#define LL_SYSCFG_EXTI_LINE9               0x00000009U                 /*!< EXTI_POSITION_4  | EXTICR[2] */
#define LL_SYSCFG_EXTI_LINE10              0x0000000AU                 /*!< EXTI_POSITION_8  | EXTICR[2] */
#define LL_SYSCFG_EXTI_LINE11              0x0000000BU                 /*!< EXTI_POSITION_12 | EXTICR[2] */
#define LL_SYSCFG_EXTI_LINE12              0x0000000CU                 /*!< EXTI_POSITION_0  | EXTICR[3] */
#define LL_SYSCFG_EXTI_LINE13              0x0000000DU                 /*!< EXTI_POSITION_4  | EXTICR[3] */
#define LL_SYSCFG_EXTI_LINE14              0x0000000EU                 /*!< EXTI_POSITION_8  | EXTICR[3] */
#define LL_SYSCFG_EXTI_LINE15              0x0000000FU                 /*!< EXTI_POSITION_12 | EXTICR[3] */
/**
  * @}
  */

/** @defgroup SYSTEM_LL_EC_EXTI_WAKEUP_POLARITY EXTI STOP mode wake-up edge
  * @{
  */
#define LL_SYSCFG_EXTI_WAKEUP_RISING       0x00000000U                 /*!< Rising edge wakes up from STOP (reset value) */
#define LL_SYSCFG_EXTI_WAKEUP_FALLING      0x00000001U                 /*!< Falling edge wakes up from STOP */
/**
  * @}
  */

/** @defgroup SYSTEM_LL_EC_EXTI_MODE EXTI interrupt synchronisation mode
  * @{
  */
#define LL_SYSCFG_EXTI_MODE_RUN            0x00000000U                 /*!< External signal synchronised by the system clock (glitch filtered); use in RUN mode (reset value) */
#define LL_SYSCFG_EXTI_MODE_STOP           SYSCFG_EXTIWR_IESEL         /*!< External signal raises the interrupt directly (no clock needed, no glitch filter); set before entering STOP mode */
/**
  * @}
  */

/** @defgroup SYSTEM_LL_EC_CACHE_STATE Cache state
  * @{
  */
#define LL_CACHE_STATE_OFF                 (0x0U << CACHE_STATUS_CACHE_STATUS_Pos)   /*!< Cache off (reset value) */
#define LL_CACHE_STATE_TURNING_ON          (0x1U << CACHE_STATUS_CACHE_STATUS_Pos)   /*!< Cache being enabled (initialising) */
#define LL_CACHE_STATE_ON                  (0x2U << CACHE_STATUS_CACHE_STATUS_Pos)   /*!< Cache on */
#define LL_CACHE_STATE_TURNING_OFF         (0x3U << CACHE_STATUS_CACHE_STATUS_Pos)   /*!< Cache being disabled */
/**
  * @}
  */

/** @defgroup SYSTEM_LL_EC_CACHE_SIZE Cache sizes
  * @{
  */
#define LL_ICACHE_SIZE                     0x00001000U   /*!< 4 KB instruction cache, 16-byte lines (measured) */
#define LL_DCACHE_SIZE                     0x00000100U   /*!< Data cache size given by the manual (256 bytes); measured 512 bytes: 2 ways x 16 sets x 16-byte lines */
/**
  * @}
  */

/** @defgroup SYSTEM_LL_EC_LATENCY FLASH LATENCY
  * @note   The manual's Flash wait-state table (VDD = 1.1 V): 0 wait cycles below 50 MHz, then one more
  *         per 50 MHz. A larger value is always allowed. Same values as @ref LL_EFC_LATENCY_x.
  * @{
  */
#define LL_FLASH_LATENCY_0                 (0x0U << EFC_TIME_RWAITCYC_Pos)   /*!< FLASH Zero wait state: below 50 MHz */
#define LL_FLASH_LATENCY_1                 (0x1U << EFC_TIME_RWAITCYC_Pos)   /*!< FLASH One wait state: 50 .. 100 MHz */
#define LL_FLASH_LATENCY_2                 (0x2U << EFC_TIME_RWAITCYC_Pos)   /*!< FLASH Two wait states: 100 .. 150 MHz */
#define LL_FLASH_LATENCY_3                 (0x3U << EFC_TIME_RWAITCYC_Pos)   /*!< FLASH Three wait states: 150 .. 200 MHz */
#define LL_FLASH_LATENCY_4                 (0x4U << EFC_TIME_RWAITCYC_Pos)   /*!< FLASH Four wait states: 200 .. 250 MHz */
#define LL_FLASH_LATENCY_5                 (0x5U << EFC_TIME_RWAITCYC_Pos)   /*!< FLASH Five wait states: 250 .. 300 MHz */
#define LL_FLASH_LATENCY_6                 (0x6U << EFC_TIME_RWAITCYC_Pos)   /*!< FLASH Six wait states: 300 .. 336 MHz (vendor maximum); reset value */
#define LL_FLASH_LATENCY_7                 (0x7U << EFC_TIME_RWAITCYC_Pos)   /*!< FLASH Seven wait states */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/

/* Exported functions --------------------------------------------------------*/
/** @defgroup SYSTEM_LL_Exported_Functions SYSTEM Exported Functions
  * @{
  */

/** @defgroup SYSTEM_LL_EF_SYSCFG_EXTI EXTI routing and STOP mode wake-up
  * @{
  */

/**
  * @brief  Configure source input for the EXTI external interrupt.
  * @rmtoll EXTICR0      EXTI0..3      LL_SYSCFG_SetEXTISource\n
  *         EXTICR1      EXTI4..7      LL_SYSCFG_SetEXTISource\n
  *         EXTICR2      EXTI8..11     LL_SYSCFG_SetEXTISource\n
  *         EXTICR3      EXTI12..15    LL_SYSCFG_SetEXTISource
  * @param  Port This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_PORTA
  *         @arg @ref LL_SYSCFG_EXTI_PORTB
  *         @arg @ref LL_SYSCFG_EXTI_PORTC
  *         @arg @ref LL_SYSCFG_EXTI_PORTD
  *         @arg @ref LL_SYSCFG_EXTI_PORTE
  *         @arg @ref LL_SYSCFG_EXTI_PORTH (lines 0 and 1 only)
  * @param  Line This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_LINE0
  *         @arg @ref LL_SYSCFG_EXTI_LINE1
  *         @arg @ref LL_SYSCFG_EXTI_LINE2
  *         @arg @ref LL_SYSCFG_EXTI_LINE3
  *         @arg @ref LL_SYSCFG_EXTI_LINE4
  *         @arg @ref LL_SYSCFG_EXTI_LINE5
  *         @arg @ref LL_SYSCFG_EXTI_LINE6
  *         @arg @ref LL_SYSCFG_EXTI_LINE7
  *         @arg @ref LL_SYSCFG_EXTI_LINE8
  *         @arg @ref LL_SYSCFG_EXTI_LINE9
  *         @arg @ref LL_SYSCFG_EXTI_LINE10
  *         @arg @ref LL_SYSCFG_EXTI_LINE11
  *         @arg @ref LL_SYSCFG_EXTI_LINE12
  *         @arg @ref LL_SYSCFG_EXTI_LINE13
  *         @arg @ref LL_SYSCFG_EXTI_LINE14
  *         @arg @ref LL_SYSCFG_EXTI_LINE15
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_SetEXTISource(uint32_t Port, uint32_t Line)
{
  MODIFY_REG(LL_SYSCFG_EXTI_REG(Line), SYSCFG_EXTICR0_EXTI0 << LL_SYSCFG_EXTI_SHIFT(Line), Port << LL_SYSCFG_EXTI_SHIFT(Line));
}

/**
  * @brief  Get the configured defined for specific EXTI Line
  * @rmtoll EXTICR0      EXTI0..3      LL_SYSCFG_GetEXTISource\n
  *         EXTICR1      EXTI4..7      LL_SYSCFG_GetEXTISource\n
  *         EXTICR2      EXTI8..11     LL_SYSCFG_GetEXTISource\n
  *         EXTICR3      EXTI12..15    LL_SYSCFG_GetEXTISource
  * @param  Line This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_LINE0
  *         @arg @ref LL_SYSCFG_EXTI_LINE1
  *         @arg @ref LL_SYSCFG_EXTI_LINE2
  *         @arg @ref LL_SYSCFG_EXTI_LINE3
  *         @arg @ref LL_SYSCFG_EXTI_LINE4
  *         @arg @ref LL_SYSCFG_EXTI_LINE5
  *         @arg @ref LL_SYSCFG_EXTI_LINE6
  *         @arg @ref LL_SYSCFG_EXTI_LINE7
  *         @arg @ref LL_SYSCFG_EXTI_LINE8
  *         @arg @ref LL_SYSCFG_EXTI_LINE9
  *         @arg @ref LL_SYSCFG_EXTI_LINE10
  *         @arg @ref LL_SYSCFG_EXTI_LINE11
  *         @arg @ref LL_SYSCFG_EXTI_LINE12
  *         @arg @ref LL_SYSCFG_EXTI_LINE13
  *         @arg @ref LL_SYSCFG_EXTI_LINE14
  *         @arg @ref LL_SYSCFG_EXTI_LINE15
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_PORTA
  *         @arg @ref LL_SYSCFG_EXTI_PORTB
  *         @arg @ref LL_SYSCFG_EXTI_PORTC
  *         @arg @ref LL_SYSCFG_EXTI_PORTD
  *         @arg @ref LL_SYSCFG_EXTI_PORTE
  *         @arg @ref LL_SYSCFG_EXTI_PORTH
  */
__STATIC_INLINE uint32_t LL_SYSCFG_GetEXTISource(uint32_t Line)
{
  return (uint32_t)(READ_BIT(LL_SYSCFG_EXTI_REG(Line), SYSCFG_EXTICR0_EXTI0 << LL_SYSCFG_EXTI_SHIFT(Line)) >> LL_SYSCFG_EXTI_SHIFT(Line));
}

/**
  * @brief  Allow an EXTI line to wake the system up from STOP mode
  * @rmtoll EXTICR0      EXTI0..3_WKEN LL_SYSCFG_EnableEXTIWakeUp\n
  *         EXTICR1      EXTI4..7_WKEN LL_SYSCFG_EnableEXTIWakeUp\n
  *         EXTICR2      EXTI8..11_WKEN LL_SYSCFG_EnableEXTIWakeUp\n
  *         EXTICR3      EXTI12..15_WKEN LL_SYSCFG_EnableEXTIWakeUp
  * @param  Line This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_LINE0 .. @ref LL_SYSCFG_EXTI_LINE15
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_EnableEXTIWakeUp(uint32_t Line)
{
  SET_BIT(LL_SYSCFG_EXTI_REG(Line), LL_SYSCFG_EXTI_WKEN(Line));
}

/**
  * @brief  Forbid an EXTI line to wake the system up from STOP mode
  * @rmtoll EXTICR0      EXTI0..3_WKEN LL_SYSCFG_DisableEXTIWakeUp\n
  *         EXTICR1      EXTI4..7_WKEN LL_SYSCFG_DisableEXTIWakeUp\n
  *         EXTICR2      EXTI8..11_WKEN LL_SYSCFG_DisableEXTIWakeUp\n
  *         EXTICR3      EXTI12..15_WKEN LL_SYSCFG_DisableEXTIWakeUp
  * @param  Line This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_LINE0 .. @ref LL_SYSCFG_EXTI_LINE15
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_DisableEXTIWakeUp(uint32_t Line)
{
  CLEAR_BIT(LL_SYSCFG_EXTI_REG(Line), LL_SYSCFG_EXTI_WKEN(Line));
}

/**
  * @brief  Check if an EXTI line is allowed to wake the system up from STOP mode
  * @rmtoll EXTICR0      EXTI0..3_WKEN LL_SYSCFG_IsEnabledEXTIWakeUp\n
  *         EXTICR1      EXTI4..7_WKEN LL_SYSCFG_IsEnabledEXTIWakeUp\n
  *         EXTICR2      EXTI8..11_WKEN LL_SYSCFG_IsEnabledEXTIWakeUp\n
  *         EXTICR3      EXTI12..15_WKEN LL_SYSCFG_IsEnabledEXTIWakeUp
  * @param  Line This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_LINE0 .. @ref LL_SYSCFG_EXTI_LINE15
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_SYSCFG_IsEnabledEXTIWakeUp(uint32_t Line)
{
  return ((READ_BIT(LL_SYSCFG_EXTI_REG(Line), LL_SYSCFG_EXTI_WKEN(Line)) != 0U) ? 1UL : 0UL);
}

/**
  * @brief  Select the edge that wakes the system up from STOP mode on an EXTI line
  * @rmtoll EXTICR0      EXTI0..3_WK_EDGE_SEL LL_SYSCFG_SetEXTIWakeUpPolarity\n
  *         EXTICR1      EXTI4..7_WK_EDGE_SEL LL_SYSCFG_SetEXTIWakeUpPolarity\n
  *         EXTICR2      EXTI8..11_WK_EDGE_SEL LL_SYSCFG_SetEXTIWakeUpPolarity\n
  *         EXTICR3      EXTI12..15_WK_EDGE_SEL LL_SYSCFG_SetEXTIWakeUpPolarity
  * @param  Line This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_LINE0 .. @ref LL_SYSCFG_EXTI_LINE15
  * @param  Polarity This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_WAKEUP_RISING
  *         @arg @ref LL_SYSCFG_EXTI_WAKEUP_FALLING
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_SetEXTIWakeUpPolarity(uint32_t Line, uint32_t Polarity)
{
  if (Polarity == LL_SYSCFG_EXTI_WAKEUP_FALLING)
  {
    SET_BIT(LL_SYSCFG_EXTI_REG(Line), LL_SYSCFG_EXTI_WKEDGE(Line));
  }
  else
  {
    CLEAR_BIT(LL_SYSCFG_EXTI_REG(Line), LL_SYSCFG_EXTI_WKEDGE(Line));
  }
}

/**
  * @brief  Get the edge that wakes the system up from STOP mode on an EXTI line
  * @rmtoll EXTICR0      EXTI0..3_WK_EDGE_SEL LL_SYSCFG_GetEXTIWakeUpPolarity\n
  *         EXTICR1      EXTI4..7_WK_EDGE_SEL LL_SYSCFG_GetEXTIWakeUpPolarity\n
  *         EXTICR2      EXTI8..11_WK_EDGE_SEL LL_SYSCFG_GetEXTIWakeUpPolarity\n
  *         EXTICR3      EXTI12..15_WK_EDGE_SEL LL_SYSCFG_GetEXTIWakeUpPolarity
  * @param  Line This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_LINE0 .. @ref LL_SYSCFG_EXTI_LINE15
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_WAKEUP_RISING
  *         @arg @ref LL_SYSCFG_EXTI_WAKEUP_FALLING
  */
__STATIC_INLINE uint32_t LL_SYSCFG_GetEXTIWakeUpPolarity(uint32_t Line)
{
  return ((READ_BIT(LL_SYSCFG_EXTI_REG(Line), LL_SYSCFG_EXTI_WKEDGE(Line)) != 0U) ? LL_SYSCFG_EXTI_WAKEUP_FALLING : LL_SYSCFG_EXTI_WAKEUP_RISING);
}

/**
  * @brief  Check if an EXTI line woke the system up from STOP mode
  * @rmtoll EXTICR0      EXTI0..3_WK_FLAG LL_SYSCFG_IsActiveFlag_EXTIWakeUp\n
  *         EXTICR1      EXTI4..7_WK_FLAG LL_SYSCFG_IsActiveFlag_EXTIWakeUp\n
  *         EXTICR2      EXTI8..11_WK_FLAG LL_SYSCFG_IsActiveFlag_EXTIWakeUp\n
  *         EXTICR3      EXTI12..15_WK_FLAG LL_SYSCFG_IsActiveFlag_EXTIWakeUp
  * @param  Line This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_LINE0 .. @ref LL_SYSCFG_EXTI_LINE15
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_SYSCFG_IsActiveFlag_EXTIWakeUp(uint32_t Line)
{
  return ((READ_BIT(LL_SYSCFG_EXTI_REG(Line), LL_SYSCFG_EXTI_WKFLAG(Line)) != 0U) ? 1UL : 0UL);
}

/**
  * @brief  Clear the GPIO wake-up interrupt of an EXTI line after a wake-up from STOP mode
  * @note   Only meaningful when IESEL = 1 (LL_SYSCFG_EXTI_MODE_STOP). Call it in
  *         the EXTI interrupt handler: after the wake-up the interrupt stays
  *         asserted until this bit is written 1, clearing the GPIO EXTI flag
  *         is not enough, and the handler is re-entered forever (seen on the
  *         board, PMU example). The code after WFI only runs once the
  *         handler has returned, so clearing there comes too late.
  * @note   The manual describes the bit as "write 1 to clear" and does not say
  *         whether it clears itself; the function writes 1 and leaves it, so
  *         call LL_SYSCFG_ReleaseEXTIWakeUpClear() right after it (the PMU
  *         example does both in the handler and wakes up again and again).
  * @rmtoll EXTIWR       EXTI0..15_CLR LL_SYSCFG_ClearEXTIWakeUp
  * @param  Line This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_LINE0 .. @ref LL_SYSCFG_EXTI_LINE15
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_ClearEXTIWakeUp(uint32_t Line)
{
  SET_BIT(SYSCFG->EXTIWR, SYSCFG_EXTIWR_EXTI0_CLR << Line);
}

/**
  * @brief  Write the EXTIx_CLR bit of an EXTI line back to 0 ("no operation")
  * @note   Writing 0 does not clear anything; it brings the bit back to its
  *         reset value after LL_SYSCFG_ClearEXTIWakeUp(), so that a later
  *         read-modify-write of EXTIWR (e.g. LL_SYSCFG_SetEXTIMode()) does
  *         not write 1 to it again.
  * @rmtoll EXTIWR       EXTI0..15_CLR LL_SYSCFG_ReleaseEXTIWakeUpClear
  * @param  Line This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_LINE0 .. @ref LL_SYSCFG_EXTI_LINE15
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_ReleaseEXTIWakeUpClear(uint32_t Line)
{
  CLEAR_BIT(SYSCFG->EXTIWR, SYSCFG_EXTIWR_EXTI0_CLR << Line);
}

/**
  * @brief  Select how the EXTI interrupts are generated: synchronised by the system clock (RUN) or directly (STOP)
  * @note   Set LL_SYSCFG_EXTI_MODE_STOP right before entering STOP mode (the
  *         system clock is off there) and LL_SYSCFG_EXTI_MODE_RUN after the
  *         wake-up to get the glitch filter back.
  * @rmtoll EXTIWR       IESEL         LL_SYSCFG_SetEXTIMode
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_MODE_RUN
  *         @arg @ref LL_SYSCFG_EXTI_MODE_STOP
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_SetEXTIMode(uint32_t Mode)
{
  MODIFY_REG(SYSCFG->EXTIWR, SYSCFG_EXTIWR_IESEL, Mode);
}

/**
  * @brief  Get how the EXTI interrupts are generated
  * @rmtoll EXTIWR       IESEL         LL_SYSCFG_GetEXTIMode
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SYSCFG_EXTI_MODE_RUN
  *         @arg @ref LL_SYSCFG_EXTI_MODE_STOP
  */
__STATIC_INLINE uint32_t LL_SYSCFG_GetEXTIMode(void)
{
  return (uint32_t)(READ_BIT(SYSCFG->EXTIWR, SYSCFG_EXTIWR_IESEL));
}

/**
  * @}
  */

/** @defgroup SYSTEM_LL_EF_SYSCFG_Peripheral Peripheral routing
  * @{
  */

/**
  * @brief  Select the interface between the EMAC and the external PHY
  * @rmtoll EMACMR       EMACMR        LL_SYSCFG_SetEMACPHYInterface
  * @param  Interface This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_EMAC_MII
  *         @arg @ref LL_SYSCFG_EMAC_RGMII
  *         @arg @ref LL_SYSCFG_EMAC_RMII
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_SetEMACPHYInterface(uint32_t Interface)
{
  MODIFY_REG(SYSCFG->EMACMR, SYSCFG_EMACMR_EMACMR, Interface);
}

/**
  * @brief  Get the interface between the EMAC and the external PHY
  * @rmtoll EMACMR       EMACMR        LL_SYSCFG_GetEMACPHYInterface
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SYSCFG_EMAC_MII
  *         @arg @ref LL_SYSCFG_EMAC_RGMII
  *         @arg @ref LL_SYSCFG_EMAC_RMII
  */
__STATIC_INLINE uint32_t LL_SYSCFG_GetEMACPHYInterface(void)
{
  return (uint32_t)(READ_BIT(SYSCFG->EMACMR, SYSCFG_EMACMR_EMACMR));
}

/**
  * @brief  Select the external trigger of the ADC regular group
  * @rmtoll ADCETSR      RGL_TRIG_SEL  LL_SYSCFG_SetADCRegularTrigger
  * @param  Trigger This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_ADC_RGLTRIG_EXTI11
  *         @arg @ref LL_SYSCFG_ADC_RGLTRIG_EXTI10
  *         @arg @ref LL_SYSCFG_ADC_RGLTRIG_EXTI6
  *         @arg @ref LL_SYSCFG_ADC_RGLTRIG_LPTIM1
  *         @arg @ref LL_SYSCFG_ADC_RGLTRIG_LPTIM2
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_SetADCRegularTrigger(uint32_t Trigger)
{
  MODIFY_REG(SYSCFG->ADCETSR, SYSCFG_ADCETSR_RGL_TRIG_SEL, Trigger);
}

/**
  * @brief  Get the external trigger of the ADC regular group
  * @rmtoll ADCETSR      RGL_TRIG_SEL  LL_SYSCFG_GetADCRegularTrigger
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SYSCFG_ADC_RGLTRIG_EXTI11
  *         @arg @ref LL_SYSCFG_ADC_RGLTRIG_EXTI10
  *         @arg @ref LL_SYSCFG_ADC_RGLTRIG_EXTI6
  *         @arg @ref LL_SYSCFG_ADC_RGLTRIG_LPTIM1
  *         @arg @ref LL_SYSCFG_ADC_RGLTRIG_LPTIM2
  */
__STATIC_INLINE uint32_t LL_SYSCFG_GetADCRegularTrigger(void)
{
  return (uint32_t)(READ_BIT(SYSCFG->ADCETSR, SYSCFG_ADCETSR_RGL_TRIG_SEL));
}

/**
  * @brief  Select the external trigger of the ADC injected group
  * @rmtoll ADCETSR      INJ_TRIG_SEL  LL_SYSCFG_SetADCInjectedTrigger
  * @param  Trigger This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_ADC_INJTRIG_EXTI15
  *         @arg @ref LL_SYSCFG_ADC_INJTRIG_EXTI9
  *         @arg @ref LL_SYSCFG_ADC_INJTRIG_EXTI5
  *         @arg @ref LL_SYSCFG_ADC_INJTRIG_LPTIM1
  *         @arg @ref LL_SYSCFG_ADC_INJTRIG_LPTIM2
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_SetADCInjectedTrigger(uint32_t Trigger)
{
  MODIFY_REG(SYSCFG->ADCETSR, SYSCFG_ADCETSR_INJ_TRIG_SEL, Trigger);
}

/**
  * @brief  Get the external trigger of the ADC injected group
  * @rmtoll ADCETSR      INJ_TRIG_SEL  LL_SYSCFG_GetADCInjectedTrigger
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SYSCFG_ADC_INJTRIG_EXTI15
  *         @arg @ref LL_SYSCFG_ADC_INJTRIG_EXTI9
  *         @arg @ref LL_SYSCFG_ADC_INJTRIG_EXTI5
  *         @arg @ref LL_SYSCFG_ADC_INJTRIG_LPTIM1
  *         @arg @ref LL_SYSCFG_ADC_INJTRIG_LPTIM2
  */
__STATIC_INLINE uint32_t LL_SYSCFG_GetADCInjectedTrigger(void)
{
  return (uint32_t)(READ_BIT(SYSCFG->ADCETSR, SYSCFG_ADCETSR_INJ_TRIG_SEL));
}

/**
  * @brief  Select what the TIM1 / TIM8 outputs do on a break event
  * @rmtoll TIMCFGR      TIM1_BRKR     LL_SYSCFG_SetTIMBreakOutput\n
  *         TIMCFGR      TIM8_BRKR     LL_SYSCFG_SetTIMBreakOutput
  * @param  Timers This parameter can be a combination of the following values:
  *         @arg @ref LL_SYSCFG_TIM1_BREAK
  *         @arg @ref LL_SYSCFG_TIM8_BREAK
  * @param  Output This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_TIM_BREAK_OUTPUT_LOW
  *         @arg @ref LL_SYSCFG_TIM_BREAK_OUTPUT_IDLE
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_SetTIMBreakOutput(uint32_t Timers, uint32_t Output)
{
  if (Output == LL_SYSCFG_TIM_BREAK_OUTPUT_LOW)
  {
    SET_BIT(SYSCFG->TIMCFGR, Timers);
  }
  else
  {
    CLEAR_BIT(SYSCFG->TIMCFGR, Timers);
  }
}

/**
  * @brief  Get what a TIM1 / TIM8 output does on a break event
  * @rmtoll TIMCFGR      TIM1_BRKR     LL_SYSCFG_GetTIMBreakOutput\n
  *         TIMCFGR      TIM8_BRKR     LL_SYSCFG_GetTIMBreakOutput
  * @param  Timer This parameter can be one of the following values:
  *         @arg @ref LL_SYSCFG_TIM1_BREAK
  *         @arg @ref LL_SYSCFG_TIM8_BREAK
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_SYSCFG_TIM_BREAK_OUTPUT_LOW
  *         @arg @ref LL_SYSCFG_TIM_BREAK_OUTPUT_IDLE
  */
__STATIC_INLINE uint32_t LL_SYSCFG_GetTIMBreakOutput(uint32_t Timer)
{
  return ((READ_BIT(SYSCFG->TIMCFGR, Timer) != 0U) ? LL_SYSCFG_TIM_BREAK_OUTPUT_LOW : LL_SYSCFG_TIM_BREAK_OUTPUT_IDLE);
}

/**
  * @brief  Stop the timers while the core is halted by the debugger
  * @rmtoll TIMCFGR      TIMx_DEBUG_STOP LL_SYSCFG_EnableTIMDebugStop
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_EnableTIMDebugStop(void)
{
  SET_BIT(SYSCFG->TIMCFGR, SYSCFG_TIMCFGR_TIMx_DEBUG_STOP);
}

/**
  * @brief  Keep the timers running while the core is halted by the debugger
  * @rmtoll TIMCFGR      TIMx_DEBUG_STOP LL_SYSCFG_DisableTIMDebugStop
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_DisableTIMDebugStop(void)
{
  CLEAR_BIT(SYSCFG->TIMCFGR, SYSCFG_TIMCFGR_TIMx_DEBUG_STOP);
}

/**
  * @brief  Check if the timers stop while the core is halted by the debugger
  * @rmtoll TIMCFGR      TIMx_DEBUG_STOP LL_SYSCFG_IsEnabledTIMDebugStop
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_SYSCFG_IsEnabledTIMDebugStop(void)
{
  return ((READ_BIT(SYSCFG->TIMCFGR, SYSCFG_TIMCFGR_TIMx_DEBUG_STOP) == SYSCFG_TIMCFGR_TIMx_DEBUG_STOP) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup SYSTEM_LL_EF_SYSCFG_Misc Miscellaneous control
  * @{
  */

/**
  * @brief  Route the LVD event to the NMI exception
  * @rmtoll MISCCR       NMIEN         LL_SYSCFG_EnableNMI_LVD
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_EnableNMI_LVD(void)
{
  SET_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_NMIEN);
}

/**
  * @brief  Do not route the LVD event to the NMI exception
  * @rmtoll MISCCR       NMIEN         LL_SYSCFG_DisableNMI_LVD
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_DisableNMI_LVD(void)
{
  CLEAR_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_NMIEN);
}

/**
  * @brief  Check if the LVD event is routed to the NMI exception
  * @rmtoll MISCCR       NMIEN         LL_SYSCFG_IsEnabledNMI_LVD
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_SYSCFG_IsEnabledNMI_LVD(void)
{
  return ((READ_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_NMIEN) == SYSCFG_MISCCR_NMIEN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the LVD interrupt gate of SYSCFG
  * @note   The PMU has its own LVD_INT_EN (LL_PMU_EnableIT_LVD()); the manual
  *         does not describe how the two enables combine, so a project that
  *         uses LVD_IRQn should set both.
  * @rmtoll MISCCR       LVD_INT_EN    LL_SYSCFG_EnableIT_LVD
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_EnableIT_LVD(void)
{
  SET_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_LVD_INT_EN);
}

/**
  * @brief  Disable the LVD interrupt gate of SYSCFG
  * @rmtoll MISCCR       LVD_INT_EN    LL_SYSCFG_DisableIT_LVD
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_DisableIT_LVD(void)
{
  CLEAR_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_LVD_INT_EN);
}

/**
  * @brief  Check if the LVD interrupt gate of SYSCFG is enabled
  * @rmtoll MISCCR       LVD_INT_EN    LL_SYSCFG_IsEnabledIT_LVD
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_SYSCFG_IsEnabledIT_LVD(void)
{
  return ((READ_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_LVD_INT_EN) == SYSCFG_MISCCR_LVD_INT_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the Flash "clock stop ready" handshake used when entering STOP mode
  * @note   Reset value 1, "normally not modified".
  * @rmtoll MISCCR       EFC_CLK_PD_EN LL_SYSCFG_EnableFlashClockStopHandshake
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_EnableFlashClockStopHandshake(void)
{
  SET_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_EFC_CLK_PD_EN);
}

/**
  * @brief  Disable the Flash "clock stop ready" handshake
  * @rmtoll MISCCR       EFC_CLK_PD_EN LL_SYSCFG_DisableFlashClockStopHandshake
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_DisableFlashClockStopHandshake(void)
{
  CLEAR_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_EFC_CLK_PD_EN);
}

/**
  * @brief  Check if the Flash "clock stop ready" handshake is enabled
  * @rmtoll MISCCR       EFC_CLK_PD_EN LL_SYSCFG_IsEnabledFlashClockStopHandshake
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_SYSCFG_IsEnabledFlashClockStopHandshake(void)
{
  return ((READ_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_EFC_CLK_PD_EN) == SYSCFG_MISCCR_EFC_CLK_PD_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the Flash "power down ready" handshake used when entering Standby mode
  * @note   Reset value 1, "normally not modified".
  * @rmtoll MISCCR       EFC_VOL_PD_EN LL_SYSCFG_EnableFlashPowerDownHandshake
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_EnableFlashPowerDownHandshake(void)
{
  SET_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_EFC_VOL_PD_EN);
}

/**
  * @brief  Disable the Flash "power down ready" handshake
  * @rmtoll MISCCR       EFC_VOL_PD_EN LL_SYSCFG_DisableFlashPowerDownHandshake
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_DisableFlashPowerDownHandshake(void)
{
  CLEAR_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_EFC_VOL_PD_EN);
}

/**
  * @brief  Check if the Flash "power down ready" handshake is enabled
  * @rmtoll MISCCR       EFC_VOL_PD_EN LL_SYSCFG_IsEnabledFlashPowerDownHandshake
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_SYSCFG_IsEnabledFlashPowerDownHandshake(void)
{
  return ((READ_BIT(SYSCFG->MISCCR, SYSCFG_MISCCR_EFC_VOL_PD_EN) == SYSCFG_MISCCR_EFC_VOL_PD_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set the SysTick calibration reference value
  * @note   This is the STCALIB input of the Cortex-M4 SysTick (read back in
  *         SysTick->CALIB.TENMS). The manual only names it "SysTick
  *         count reference value"; the value for a 10 ms tick is
  *         HCLK / 100 - 1 by the Cortex-M4 definition of TENMS.
  * @rmtoll SCRVR        STCALIB       LL_SYSCFG_SetSysTickCalib
  * @param  Value Value between 0 and 0xFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_SYSCFG_SetSysTickCalib(uint32_t Value)
{
  MODIFY_REG(SYSCFG->SCRVR, SYSCFG_SCRVR_STCALIB, Value << SYSCFG_SCRVR_STCALIB_Pos);
}

/**
  * @brief  Get the SysTick calibration reference value
  * @rmtoll SCRVR        STCALIB       LL_SYSCFG_GetSysTickCalib
  * @retval Value between 0 and 0xFFFFFF
  */
__STATIC_INLINE uint32_t LL_SYSCFG_GetSysTickCalib(void)
{
  return (uint32_t)(READ_BIT(SYSCFG->SCRVR, SYSCFG_SCRVR_STCALIB) >> SYSCFG_SCRVR_STCALIB_Pos);
}

/**
  * @}
  */

/** @defgroup SYSTEM_LL_EF_FLASH FLASH
  * @{
  */

/**
  * @brief  Set FLASH Latency
  * @note   EFC_TIME is key protected (REGWE = 0xA5) and its REGWE field reads
  *         as 0: the other fields are read back and rewritten with the key.
  *         Raise the latency before raising HCLK, lower it after lowering HCLK.
  *         The complete timing (latency + FREQ) is set by
  *         LL_EFC_ConfigTimingForHCLK() in um324xf_ll_efc.h.
  * @rmtoll EFC_TIME     RWAITCYC      LL_FLASH_SetLatency
  * @param  Latency This parameter can be one of the following values:
  *         @arg @ref LL_FLASH_LATENCY_0
  *         @arg @ref LL_FLASH_LATENCY_1
  *         @arg @ref LL_FLASH_LATENCY_2
  *         @arg @ref LL_FLASH_LATENCY_3
  *         @arg @ref LL_FLASH_LATENCY_4
  *         @arg @ref LL_FLASH_LATENCY_5
  *         @arg @ref LL_FLASH_LATENCY_6
  *         @arg @ref LL_FLASH_LATENCY_7
  * @retval None
  */
__STATIC_INLINE void LL_FLASH_SetLatency(uint32_t Latency)
{
  WRITE_REG(EFC->TIME, (0xA5U << EFC_TIME_REGWE_Pos) | (READ_REG(EFC->TIME) & ~(EFC_TIME_REGWE | EFC_TIME_RWAITCYC)) | Latency);
}

/**
  * @brief  Get FLASH Latency
  * @rmtoll EFC_TIME     RWAITCYC      LL_FLASH_GetLatency
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_FLASH_LATENCY_0
  *         @arg @ref LL_FLASH_LATENCY_1
  *         @arg @ref LL_FLASH_LATENCY_2
  *         @arg @ref LL_FLASH_LATENCY_3
  *         @arg @ref LL_FLASH_LATENCY_4
  *         @arg @ref LL_FLASH_LATENCY_5
  *         @arg @ref LL_FLASH_LATENCY_6
  *         @arg @ref LL_FLASH_LATENCY_7
  */
__STATIC_INLINE uint32_t LL_FLASH_GetLatency(void)
{
  return (uint32_t)(READ_BIT(EFC->TIME, EFC_TIME_RWAITCYC));
}

/**
  * @brief  Enable Prefetch (cache line prefetch of both the instruction and the data cache)
  * @note   The prefetch bit may only be changed while the cache is off;
  *         prefetch may lower the efficiency (manual). Measured: no effect on
  *         DCACHE, about 12 % faster cold straight code on ICACHE; see the
  *         notes at the top of this file.
  * @rmtoll CACHE_CTRL   PREFETCH      LL_FLASH_EnablePrefetch
  * @retval None
  */
__STATIC_INLINE void LL_FLASH_EnablePrefetch(void)
{
  SET_BIT(ICACHE->CTRL, CACHE_CTRL_PREFETCH);
  SET_BIT(DCACHE->CTRL, CACHE_CTRL_PREFETCH);
}

/**
  * @brief  Disable Prefetch (both caches)
  * @note   Only while the caches are off.
  * @rmtoll CACHE_CTRL   PREFETCH      LL_FLASH_DisablePrefetch
  * @retval None
  */
__STATIC_INLINE void LL_FLASH_DisablePrefetch(void)
{
  CLEAR_BIT(ICACHE->CTRL, CACHE_CTRL_PREFETCH);
  CLEAR_BIT(DCACHE->CTRL, CACHE_CTRL_PREFETCH);
}

/**
  * @brief  Check if Prefetch buffer is enabled (instruction cache prefetch bit)
  * @rmtoll CACHE_CTRL   PREFETCH      LL_FLASH_IsPrefetchEnabled
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_FLASH_IsPrefetchEnabled(void)
{
  return ((READ_BIT(ICACHE->CTRL, CACHE_CTRL_PREFETCH) == CACHE_CTRL_PREFETCH) ? 1UL : 0UL);
}

/**
  * @brief  Enable Instruction cache (4 KB ICACHE)
  * @note   Enabling takes time: poll LL_CACHE_GetState(ICACHE) for
  *         LL_CACHE_STATE_ON. The cache initialises itself when enabled.
  * @rmtoll CACHE_CTRL   CACHE_EN      LL_FLASH_EnableInstCache
  * @retval None
  */
__STATIC_INLINE void LL_FLASH_EnableInstCache(void)
{
  SET_BIT(ICACHE->CTRL, CACHE_CTRL_CACHE_EN);
}

/**
  * @brief  Disable Instruction cache
  * @note   Poll LL_CACHE_GetState(ICACHE) for LL_CACHE_STATE_OFF.
  * @rmtoll CACHE_CTRL   CACHE_EN      LL_FLASH_DisableInstCache
  * @retval None
  */
__STATIC_INLINE void LL_FLASH_DisableInstCache(void)
{
  CLEAR_BIT(ICACHE->CTRL, CACHE_CTRL_CACHE_EN);
}

/**
  * @brief  Enable Data cache (DCACHE, 256 bytes in the manual, 512 measured)
  * @note   Poll LL_CACHE_GetState(DCACHE) for LL_CACHE_STATE_ON.
  * @rmtoll CACHE_CTRL   CACHE_EN      LL_FLASH_EnableDataCache
  * @retval None
  */
__STATIC_INLINE void LL_FLASH_EnableDataCache(void)
{
  SET_BIT(DCACHE->CTRL, CACHE_CTRL_CACHE_EN);
}

/**
  * @brief  Disable Data cache
  * @note   Poll LL_CACHE_GetState(DCACHE) for LL_CACHE_STATE_OFF.
  * @rmtoll CACHE_CTRL   CACHE_EN      LL_FLASH_DisableDataCache
  * @retval None
  */
__STATIC_INLINE void LL_FLASH_DisableDataCache(void)
{
  CLEAR_BIT(DCACHE->CTRL, CACHE_CTRL_CACHE_EN);
}

/**
  * @brief  Enable Instruction cache reset: switch the cache off and on again to drop its content
  * @note   There is no reset bit on this device; after the Flash content
  *         changed the cache must be restarted. This
  *         function waits for OFF, re-enables and returns; poll
  *         LL_CACHE_GetState(ICACHE) for LL_CACHE_STATE_ON before relying on it.
  * @rmtoll CACHE_CTRL   CACHE_EN      LL_FLASH_EnableInstCacheReset
  * @retval None
  */
__STATIC_INLINE void LL_FLASH_EnableInstCacheReset(void)
{
  CLEAR_BIT(ICACHE->CTRL, CACHE_CTRL_CACHE_EN);
  while (READ_BIT(ICACHE->STATUS, CACHE_STATUS_CACHE_STATUS) != LL_CACHE_STATE_OFF)
  {
  }
  SET_BIT(ICACHE->CTRL, CACHE_CTRL_CACHE_EN);
}

/**
  * @brief  Enable Data cache reset: switch the cache off and on again to drop its content
  * @note   See LL_FLASH_EnableInstCacheReset(); poll LL_CACHE_GetState(DCACHE)
  *         for LL_CACHE_STATE_ON afterwards.
  * @rmtoll CACHE_CTRL   CACHE_EN      LL_FLASH_EnableDataCacheReset
  * @retval None
  */
__STATIC_INLINE void LL_FLASH_EnableDataCacheReset(void)
{
  CLEAR_BIT(DCACHE->CTRL, CACHE_CTRL_CACHE_EN);
  while (READ_BIT(DCACHE->STATUS, CACHE_STATUS_CACHE_STATUS) != LL_CACHE_STATE_OFF)
  {
  }
  SET_BIT(DCACHE->CTRL, CACHE_CTRL_CACHE_EN);
}

/**
  * @}
  */

/** @defgroup SYSTEM_LL_EF_CACHE_Configuration Configuration
  * @{
  */

/**
  * @brief  Enable the cache
  * @note   Poll LL_CACHE_GetState() until LL_CACHE_STATE_ON. Measured: about
  *         200 core cycles for ICACHE, 80 for DCACHE (288 MHz).
  * @rmtoll CTRL         CACHE_EN      LL_CACHE_Enable
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval None
  */
__STATIC_INLINE void LL_CACHE_Enable(CACHE_TypeDef *CACHEx)
{
  SET_BIT(CACHEx->CTRL, CACHE_CTRL_CACHE_EN);
}

/**
  * @brief  Disable the cache
  * @note   Poll LL_CACHE_GetState() until LL_CACHE_STATE_OFF. Measured: the
  *         first poll already reads OFF.
  * @rmtoll CTRL         CACHE_EN      LL_CACHE_Disable
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval None
  */
__STATIC_INLINE void LL_CACHE_Disable(CACHE_TypeDef *CACHEx)
{
  CLEAR_BIT(CACHEx->CTRL, CACHE_CTRL_CACHE_EN);
}

/**
  * @brief  Check if the cache enable bit is set (request, not the actual state)
  * @rmtoll CTRL         CACHE_EN      LL_CACHE_IsEnabled
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_CACHE_IsEnabled(const CACHE_TypeDef *CACHEx)
{
  return ((READ_BIT(CACHEx->CTRL, CACHE_CTRL_CACHE_EN) == CACHE_CTRL_CACHE_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the cache line prefetch
  * @note   Only while the cache is off. May lower the efficiency (manual).
  *         Measured: the bit can also be written while the cache is on; no
  *         effect on DCACHE, about 12 % faster cold straight code on ICACHE.
  * @rmtoll CTRL         PREFETCH      LL_CACHE_EnablePrefetch
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval None
  */
__STATIC_INLINE void LL_CACHE_EnablePrefetch(CACHE_TypeDef *CACHEx)
{
  SET_BIT(CACHEx->CTRL, CACHE_CTRL_PREFETCH);
}

/**
  * @brief  Disable the cache line prefetch
  * @note   Only while the cache is off.
  * @rmtoll CTRL         PREFETCH      LL_CACHE_DisablePrefetch
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval None
  */
__STATIC_INLINE void LL_CACHE_DisablePrefetch(CACHE_TypeDef *CACHEx)
{
  CLEAR_BIT(CACHEx->CTRL, CACHE_CTRL_PREFETCH);
}

/**
  * @brief  Check if the cache line prefetch is enabled
  * @rmtoll CTRL         PREFETCH      LL_CACHE_IsEnabledPrefetch
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_CACHE_IsEnabledPrefetch(const CACHE_TypeDef *CACHEx)
{
  return ((READ_BIT(CACHEx->CTRL, CACHE_CTRL_PREFETCH) == CACHE_CTRL_PREFETCH) ? 1UL : 0UL);
}

/**
  * @brief  Enable the hit / miss counters
  * @note   STATIS_EN is 1 at reset. Measured: the counters do not count while
  *         STATIS_EN = 0 or while the cache is off.
  * @rmtoll CTRL         STATIS_EN     LL_CACHE_EnableStatistics
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval None
  */
__STATIC_INLINE void LL_CACHE_EnableStatistics(CACHE_TypeDef *CACHEx)
{
  SET_BIT(CACHEx->CTRL, CACHE_CTRL_STATIS_EN);
}

/**
  * @brief  Disable the hit / miss counters
  * @rmtoll CTRL         STATIS_EN     LL_CACHE_DisableStatistics
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval None
  */
__STATIC_INLINE void LL_CACHE_DisableStatistics(CACHE_TypeDef *CACHEx)
{
  CLEAR_BIT(CACHEx->CTRL, CACHE_CTRL_STATIS_EN);
}

/**
  * @brief  Check if the hit / miss counters are enabled
  * @rmtoll CTRL         STATIS_EN     LL_CACHE_IsEnabledStatistics
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_CACHE_IsEnabledStatistics(const CACHE_TypeDef *CACHEx)
{
  return ((READ_BIT(CACHEx->CTRL, CACHE_CTRL_STATIS_EN) == CACHE_CTRL_STATIS_EN) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup SYSTEM_LL_EF_CACHE_Status Status and statistics
  * @{
  */

/**
  * @brief  Get the actual cache state
  * @rmtoll STATUS       CACHE_STATUS  LL_CACHE_GetState
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_CACHE_STATE_OFF
  *         @arg @ref LL_CACHE_STATE_TURNING_ON
  *         @arg @ref LL_CACHE_STATE_ON
  *         @arg @ref LL_CACHE_STATE_TURNING_OFF
  */
__STATIC_INLINE uint32_t LL_CACHE_GetState(const CACHE_TypeDef *CACHEx)
{
  return (uint32_t)(READ_BIT(CACHEx->STATUS, CACHE_STATUS_CACHE_STATUS));
}

/**
  * @brief  Restart the cache to empty it, e.g. after a Flash program or erase
  * @note   UM 4.3.2.2: with a cache on, a program / erase is not seen by the
  *         cache (stale data was read back on the board, 2026-10-11).
  *         Sequence: disable, wait for LL_CACHE_STATE_OFF, enable, wait for
  *         LL_CACHE_STATE_ON (no timeout). A cache that is not enabled is
  *         left off.
  * @rmtoll CTRL         CACHE_EN      LL_CACHE_Restart\n
  *         STATUS       CACHE_STATUS  LL_CACHE_Restart
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval None
  */
__STATIC_INLINE void LL_CACHE_Restart(CACHE_TypeDef *CACHEx)
{
  if (LL_CACHE_IsEnabled(CACHEx) == 0U)
  {
    return;
  }
  LL_CACHE_Disable(CACHEx);
  while (LL_CACHE_GetState(CACHEx) != LL_CACHE_STATE_OFF)
  {
  }
  LL_CACHE_Enable(CACHEx);
  while (LL_CACHE_GetState(CACHEx) != LL_CACHE_STATE_ON)
  {
  }
}

/**
  * @brief  Check if the cache is initialising (invalidating) its storage
  * @rmtoll STATUS       INV_STATUS    LL_CACHE_IsActiveFlag_INV
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_CACHE_IsActiveFlag_INV(const CACHE_TypeDef *CACHEx)
{
  return ((READ_BIT(CACHEx->STATUS, CACHE_STATUS_INV_STATUS) == CACHE_STATUS_INV_STATUS) ? 1UL : 0UL);
}

/**
  * @brief  Get the hit counter
  * @rmtoll HITCNT       HIT_CNT       LL_CACHE_GetHitCount
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval Number of cache hits since the last reset of the counter
  */
__STATIC_INLINE uint32_t LL_CACHE_GetHitCount(const CACHE_TypeDef *CACHEx)
{
  return (uint32_t)(READ_REG(CACHEx->HITCNT));
}

/**
  * @brief  Get the miss counter
  * @rmtoll MISSCNT      MISS_CNT      LL_CACHE_GetMissCount
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval Number of cache misses since the last reset of the counter
  */
__STATIC_INLINE uint32_t LL_CACHE_GetMissCount(const CACHE_TypeDef *CACHEx)
{
  return (uint32_t)(READ_REG(CACHEx->MISSCNT));
}

/**
  * @brief  Reset the hit and miss counters
  * @note   The manual marks both registers R/W, but a write of any value
  *         clears the counter (measured: 0x12345678 and 0xFFFFFFFF read
  *         back 0), so they cannot be preset.
  * @rmtoll HITCNT       HIT_CNT       LL_CACHE_ResetCounters\n
  *         MISSCNT      MISS_CNT      LL_CACHE_ResetCounters
  * @param  CACHEx CACHE instance (ICACHE or DCACHE)
  * @retval None
  */
__STATIC_INLINE void LL_CACHE_ResetCounters(CACHE_TypeDef *CACHEx)
{
  WRITE_REG(CACHEx->HITCNT, 0U);
  WRITE_REG(CACHEx->MISSCNT, 0U);
}

/**
  * @}
  */

/**
  * @}
  */

/**
  * @}
  */

#endif /* defined (EFC) || defined (SYSCFG) || defined (ICACHE) || defined (DCACHE) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_SYSTEM_H */
