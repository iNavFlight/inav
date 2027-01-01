/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_adc.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of ADC LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL ADC driver drives the two 12-bit successive-approximation converters
    of the UM324xF, ADC1 at 0x47006000 and ADC2 at 0x47007000:
      (+) 16 single-ended external inputs, adjacent pairs usable as eight
          differential inputs (ADC_ANCTRL.DIFF_INx_EN)
      (+) A regular sequence of up to 20 positions and an injected sequence of
          up to 4 positions, every position free to select any channel
      (+) Per-channel hardware averaging over 1, 2, 4, 8, 16, 32, 64 or 128
          conversions (ADC_CHAVGCFG0 / ADC_CHAVGCFG1)
      (+) Regular single / continuous / discontinuous scan and injected
          single-trigger scan, plus the dual-converter synchronous, delayed,
          parallel and alternate modes
      (+) External triggers from TIM1 / TIM2 / TIM3 / TIM4 / TIM5 / TIM8 and
          from one external port each, with rising / falling / both edge
          selection for each group
      (+) One analog watchdog with a low and a high threshold, per-channel
          enables and an inside / outside comparison condition
      (+) A 32-entry receive FIFO with a watermark, plus one data register per
          channel and a dual shadow register
      (+) Two DMA modes (FIFO watermark requests, or one request per
          conversion) - DMA2 handshake 0 or 4 for ADC1, 2 or 3 for ADC2
      (+) Seven interrupt sources with raw, masked and write-1-to-clear status
      (+) Init / REG_Init / INJ_Init / DeInit / StructInit
          (USE_FULL_LL_DRIVER)

    [..]
    Configuration order (the same in every flow of the manual):
      (#) Put the input pins into analog mode with the LL GPIO driver
          (step 1) and enable the ADC clock with
          LL_APB2_EnableClock(LL_APB2_PERIPH_ADC1 / ADC2) (step 2).
      (#) LL_ADC_EnableAnalogPower() - ADC_ANCTRL.POWER_ON (step 3). The
          analog block then needs its stabilisation time before it converts;
          see the @note on that function.
      (#) LL_ADC_Init() - reference, clock, timing, data handling and FIFO
          (steps 4, 6, 7, 8). LL_ADC_SetChannelAveraging() for step 9.
      (#) LL_ADC_REG_Init() and/or LL_ADC_INJ_Init() - conversion mode,
          sequence length, triggers (steps 5, 10, 11).
          LL_ADC_REG_SetSequencerChannel() /
          LL_ADC_INJ_SetSequencerChannel() for the ranks.
      (#) LL_ADC_EnableIT_xxx() for the interrupts that are needed.
      (#) LL_ADC_Enable() - ADC_DGCTRL.ADCC_EN, which starts the clock
          generator, the sampler and the receiver (step 12). Everything above
          must already be written: this driver refuses LL_ADC_Init(),
          LL_ADC_REG_Init() and LL_ADC_INJ_Init() on an enabled converter.
      (#) LL_ADC_REG_StartConversion() / LL_ADC_INJ_StartConversion()
          (step 13).
      (#) Wait for the flag, then LL_ADC_ReadConversionData12() per channel or
          LL_ADC_ReadFIFO() (step 14), and LL_ADC_ClearFlag_xxx().
          LL_ADC_ReadChannelDataRegister() returns DATA_VALID and the result
          from one read when both are needed.

    [..]
    UM324xF specifics - read these before using the driver:
      (+) THERE IS NO CALIBRATION PROCEDURE. The manual describes no
          calibration register, no calibration start bit, no calibration
          factor and no calibration wait condition anywhere, and the vendor
          HAL has no calibration function either. Do not port a calibrate-
          then-wait sequence from another part; there is nothing to write.
      (+) THERE IS NO READY FLAG AND NO RESOLUTION OR ALIGNMENT FIELD. After
          ADC_ANCTRL.POWER_ON the analog block needs "at least 32 ADCCLK
          cycles of stabilisation" and the controller
          spends ADC_CLKCTRL.STABL_TIME + 32 cycles, 32 to 63, in the
          stabilisation state. The only observable is
          ADC_STAT.IDLE_STATE, which is 0 during stabilisation and 1 when the
          converter is idle; it is NOT a power-good flag,
          it also reads 0 while a conversion or a dual-mode wait is running.
          A trigger accepted during stabilisation is remembered and starts the
          conversion once the block is stable. The
          resolution is fixed at 12 bits and the result is always right
          aligned in bits 11:0; the only format choice is
          ADC_DGCTRL.COMPLEMNT_EN, which stores the two's complement of the
          result. The watchdog always compares the
          uncomplemented value.
      (+) READING A DATA REGISTER DOES NOT CLEAR THE END-OF-CONVERSION FLAG.
          ADC_INTSTAT.EORC and EOIC, like all seven flags of that register,
          are write-1-to-clear and the hardware never clears them;
          step 16 of the manual's analog watchdog flow makes the software
          write explicit. What a read of ADC_CHDATn does clear, when
          ADC_DGCTRL.DATA_R_CLR is 1, is that channel's DATA_VALID bit and
          the data itself; with DATA_R_CLR at 0 the read clears neither
          (measured 2026-10-16 - the manual says the read always clears
          DATA_VALID). So a driver that
          polls EORC and only reads the data register will see the flag stay
          up for ever. Every read counts, including the one inside
          @ref LL_ADC_IsActiveFlag_DATAVALID(): with DATA_R_CLR = 1, checking
          that flag and then calling @ref LL_ADC_ReadConversionData12()
          returns 0 (measured 2026-10-16). To get the flag and the result
          together, read the register once with
          @ref LL_ADC_ReadChannelDataRegister().
      (+) ORDER: ENABLE BEFORE START. ADC_ANCTRL.RGL_START / INJ_START are
          write-1 self-clearing bits that only act in the states listed in
          the manual, and the controller only reaches those states once
          ADC_DGCTRL.ADCC_EN is 1 - that bit gates the clock generator, the
          sampler and the receiver. Every flow in
          the manual writes ADCC_EN one step before the start bit. A start
          written to a disabled converter is simply lost, with no error
          reported.
      (+) Which bits may only be written while the converter is off: all of
          them, in practice. All nine flows of the manual write the reference,
          the clock, the timing, the averaging, the sequence and the trigger
          before ADCC_EN and never touch them afterwards. The two documented
          exceptions are the watchdog comparison condition and thresholds,
          which the manual allows to be changed while
          converting, but only in the window where ADC_STAT.WDG_CMPLT is 1,
          and ADC_ANCTRL.ADC_STOP, which is defined "in any state".
          LL_ADC_Init(), LL_ADC_REG_Init() and LL_ADC_INJ_Init() therefore
          return ERROR when ADCC_EN is set. The vendor HAL disagrees: its
          HAL_ADC_ConfigChannel() and HAL_ADC_AnalogWDGConfig() write the rank
          and watchdog registers with no state check at all.
      (+) SAMPLING TIME IS NOT A PER-CHANNEL FIELD. There is no sampling-time
          selector of the usual kind. The sample window is set once for the
          whole converter by ADC_CLKCTRL.SOC_WIDTH (1.5, 2.5, 3.5 or 4.5
          ADCCLK cycles) and ADC_CLKCTRL.CH_SWITCH, the ADCCLK count at which
          the input multiplexer may move on. What IS per
          channel is the number of conversions averaged,
          ADC_CHAVGCFG0 / 1. Slow, high-impedance sources
          are therefore handled by widening SOC_WIDTH and raising CH_SWITCH,
          not by a per-channel setting, and by averaging to trade time for
          noise. The manual gives no numeric source-impedance limit and no
          sampling-time-versus-impedance table, so this driver cannot compute
          one for you - measure it, or take the figure from the datasheet.
      (+) CH_SWITCH MUST NOT BE 0 TO 3. ADC_CLKCTRL forbids those four
          values outright: the converter is still sampling while the ADCCLK
          counter is at 0 to 3, so switching the multiplexer there corrupts
          the conversion. The same note recommends 0xE or 0xF for
          differential inputs. The reset value is 0xA. The vendor HAL writes
          SET_BIT(CLKCTRL, ADC_CLKCTRL_CH_SWITCH), which forces the field to
          0xF whatever the caller asked for.
      (+) Reset values are not neutral. ADC_CLKCTRL resets to 0x0A400003
          (CH_SWITCH = 0xA, SOC_WIDTH = 1, PCLK_DIV = 3, so the divider is 4)
          and ADC_WDGCOND to 0x0FFF0000 (full-scale high threshold, zero low
          threshold, "alarm outside the window", which never alarms).
          ADC_STAT resets to 0x03000000 on ADC1 and 0x02000000 on ADC2: the
          difference is INJ_IN_TURN, which starts at 1 on ADC1 because ADC1
          takes the first injected trigger in alternate dual mode.
          LL_ADC_DeInit() restores those numbers, not
          zero.
      (+) ADC_ANCTRL bits 0, 1 and 2 are write-1 commands, not state. Writing
          0 to them does nothing, reading them back tells you nothing, and
          ADC_STOP is accepted in any state - it resets the sampler and the
          receiver and drops the converter back to the stabilisation state
          without touching ADCCLK, the data registers or the FIFO.
          It is the only way out of continuous scan. Measured (2026-10-16,
          ADCCLK 36 MHz, STABL_TIME 63): ADC_STAT.IDLE_STATE is back to 1
          0.15 to 0.2 us after the write, far shorter than the 63-cycle
          stabilisation after LL_ADC_Enable() (1.8 us); no further result
          arrives and a new start works at once.
      (+) The injected group has no offset registers. The manual
          defines ADC_INJCHCFG as four 5-bit channel selectors and a length,
          and nothing else; injected results land in the same per-channel
          ADC_CHDATn registers as regular ones, with no subtraction applied.
          If you need an offset, subtract it in software.
      (+) The FIFO is shared and the result carries its channel number, not
          its rank: 4 bits of channel and 12 bits of data per entry.
          Regular and injected results are interleaved in
          one FIFO, so the channel number is the only way to tell them apart.
          ADC_DGCTRL.FIFO_EN is also the FIFO clear: writing 0 empties it.
      (+) DMA mode 2 sends a request as soon as this converter has data, which
          is not necessarily when the other one has. Reading ADC_DUALDAT then
          gives one valid half and one stale half. A note on ADC_DUALDAT in the manual
          says to give both converters the same per-channel averaging count
          and to start them together after ADC_STAT.IDLE_STATE is set.
      (+) The regular sequence has 20 positions, not 16. The manual's overview says
          16 and its feature list says 8 in one bullet and 20 in the next, but
          the register definition is unambiguous: ADC_RGLCHCFG0 to 3 hold
          RGL_CH1_SEL to RGL_CH20_SEL and RGL_LENG is valid for 0 to 19.
          A length above 20 is not rejected by
          the hardware - every position past the end converts channel 0 once.
          The vendor HAL only reaches ranks 1 to 16 and routes ranks 13 to 16
          into ADC_RGLCHCFG2, so ranks 17 to 20 are unreachable through it.
      (+) In every dual-converter mode ADC2 runs from ADC1's clock and from
          ADC1's trigger; ADC2's own ADC_CLKCTRL clock selection and divider
          stop having any effect, while bits 31:17 of that register still
          have to be configured correctly on ADC2. Dual mode is also the only case with a
          minimum divider of 2 (PCLK_DIV >= 1); independent scan and the
          delayed continuous regular scan may run at divider 1, and at
          fPCLK = 168 MHz PCLK_DIV >= 1 is required in all cases.
      (+) The reference is chosen here, not in the VREF driver.
          ADC_ANCTRL.VREFP_SEL = 0 or 1 selects VDDA and 2 selects the VREFP
          node, which is the external VREFP pin and the internal VREF module
          at once - the board decides which of the two drives it.
          Encoding 3 is reserved. Set the
          VREF module up with the LL VREF driver before selecting
          @ref LL_ADC_REFERENCE_VREFP.
      (+) The OPA buffer is enabled from this side. ADC_ANCTRL.OPAMP_EN of
          ADC1 connects OPA1 and of ADC2 connects OPA2; the amplifier must
          already be in unity-buffer mode with its positive input taken from
          the ADC multiplexer output (and the LL OPA
          driver's LL_OPA_SetInputPositive() with
          LL_OPA_INPUT_POSITIVE_ADC_MUX). The manual's OPA-buffered sampling flow enables OPAMP_EN
          at step 12, one step before ADCC_EN.
      (+) The field that enables the channel 4 / 5 differential pair is
          spelled DIFF_IIN4_EN, with two I's, in the manual and in the
          device header. The vendor HAL spells it ADC_ANCTRL_DIFF_IN4_EN,
          a macro that does not exist in this device header.
      (+) Differential results are stored in the even channel's register:
          the pair 0 / 1 lands in ADC_CHDAT0, the pair 2 / 3 in ADC_CHDAT2
          and so on (see the ADC_CHDATn note and the differential-input flow in the manual).
      (+) Internal channels: a temperature sensor, a battery divider and a
          reference channel of the usual kind do NOT exist in this ADC.
          The manual's block diagram shows one internal input, VREF1P1V, on the input
          multiplexer, and the register map backs a 17th channel -
          ADC_CHAVGCFG1.CH16_AVG_SEL and the data register at offset 0x68
          (the manual's ADC_CHDATn "registers 0 to 16", whose note assigns
          only 0 to 15 to the external inputs). What is missing is the
          sequencer encoding: the manual lists RGL_CHn_SEL 0x10 to 0x1F
          as reserved and names no code for VREF1P1V, and there is no enable
          bit for it anywhere in the chapter. Measured on this silicon
          (2026-10-16, ADC1, every code 0x00 to 0x1F, the ten free pins pulled
          up and then down): a selector code 0x10 + k converts the PIN of
          channel k (bit 4 does not change the input), stores the result in
          ADC_CHDAT16 instead of ADC_CHDATk, takes its averaging count from
          CH16_AVG_SEL, shows 16 in ADC_STAT.CH_NUM and 0 in the 4-bit
          channel field of the FIFO entry. No code from 0x00 to 0x1F selects
          VREF1P1V, so this ADC cannot measure it.
          @ref LL_ADC_CHANNEL_16 is therefore offered for the data and
          averaging accessors only; passed to a sequencer setter it converts
          ADC_IN0 (PA0) into ADC_CHDAT16. The
          on-chip temperature sensor is a separate peripheral with its own
          registers - use the LL TS driver, not this one.
      (+) The device header does not model the 17th data register. It
          declares ADC_TypeDef::CHDAT[16], covering offsets 0x28 to 0x64, and
          a plain RESERVED0 word where the manual puts ADC_CHDAT16
          at 0x68. This driver reaches all seventeen through pointer
          arithmetic on the instance base, so @ref LL_ADC_CHANNEL_16 works
          with @ref LL_ADC_ReadConversionData12 even though no CHDAT16 bit
          macro exists.
      (+) External triggers are two-stage. ADC_DGCTRL.RGL_TRIG_SEL = 0xF and
          INJ_TRIG_SEL = 0xF select "external input port 11" and "external
          input port 15"; which signal reaches that port is
          chosen in SYSCFG_ADCETSR by LL_SYSCFG_SetADCRegularTrigger() and
          LL_SYSCFG_SetADCInjectedTrigger(), already provided by the LL system
          driver - EXTI11 / EXTI10 / EXTI6 / LPTIM1_OUT / LPTIM2_OUT for the
          regular port and EXTI15 / EXTI9 / EXTI5 / LPTIM1_OUT / LPTIM2_OUT
          for the injected one. This driver does not duplicate those two
          setters; use @ref LL_ADC_REG_TRIG_EXT_PORT11 or
          @ref LL_ADC_INJ_TRIG_EXT_PORT15 here and the SYSCFG function there.
      (+) The manual's block diagram also draws ACMP1_OUT, ACMP2_OUT and ACMP3_OUT into both
          start-trigger multiplexers, but neither ADC_DGCTRL nor the
          SYSCFG_ADCETSR description assigns them an encoding: the ADC field
          has no spare code and SYSCFG_ADCETSR documents only values 0 to 4 of
          its three bits. The comparator-triggered start is therefore a KNOWN
          OPEN POINT - this driver invents no constant for it. If you need it,
          confirm the missing SYSCFG_ADCETSR codes on hardware first.
      (+) The vendor HAL numbers the timers from zero: its
          ADC_RGLEXTERNALTRIGCONV_T0_CC1 is this manual's and this driver's
          TIM1_CC1, T1 is TIM2 and T7 is TIM8. Every trigger constant shifts
          by one timer when code is ported.
      (+) An injected trigger arriving during a regular conversion discards
          the in-flight regular sample unless it was that channel's last
          averaging pass, and the regular sequence needs 16 ADCCLK cycles to
          resume afterwards, from the interrupted position or from the first
          one depending on ADC_DGCTRL.RGL_RCV_SEL.
      (+) ADC_STAT.WDG_CMPLT reads inverted with respect to its own bit
          description: the manual sets it to 1 when the watchdog has
          finished comparing a channel and then lists "0: comparison done,
          1: comparison not done". The analog watchdog text of the manual
          and the rule "do not change the condition while it is 0" only make
          sense with 1 = done, which is what this driver documents, and the
          board confirms it (2026-10-16): 0 after LL_ADC_Enable(), 1 after
          each comparison, back to 0 on a write of 1 or of ADC_WDGCOND.
      (+) Measured on the board (2026-10-16, ADC1, PCLK2 288 MHz, DAC
          output into PC2 / PC3):
          - one conversion takes 16 ADCCLK cycles whatever SOC_WIDTH and
            CH_SWITCH are; a software start adds about 4 cycles (start to
            EORC for one position without averaging: 20 cycles at 36 MHz);
            a 20-position continuous scan converts every 221 ns at 72 MHz;
          - DAC to ADC at 36 MHz, 32x averaging: gain 0.999, offset about
            -5 LSB, +-1.5 LSB from a straight line (DAC errors included);
            single conversions repeat within +-1 LSB;
          - at 72 MHz (PCLK_DIV 3) the first conversion after a start reads
            about 16 LSB high and the second 6 LSB, and a conversion right
            after a channel change reads 4 to 20 LSB high; at 48 MHz the
            first one is 6 LSB high, at 36 MHz 2 LSB at most;
          - LL_ADC_Enable() to IDLE: 1.8 us at 36 MHz with 63 stabilisation
            cycles; ADC_ANCTRL reads 0 in bits 2:0 right after a start;
          - the register reset values are those of the manual.
      (+) Measured on the board, second round (2026-10-16, ADCCLK 36 MHz,
          DAC output into PC2 / PC3 and PC0 / PC1, VREFP pin left open):
          - VREFP node (VREFP_SEL 2) fed by the internal VREF module: there
            is no reference until LL_VREF_Enable() clears PD, which
            LL_VREF_Init() does not do. The node then sits at 0.456 / 0.611 /
            0.764 / 0.915 x VDDA for 1.5 / 2.0 / 2.5 / 3.0 V; the settling
            times are in the LL VREF driver. VREFP_SEL 0 and 1 both read the
            same as VDDA; the reserved 3 reads 4095 whatever the input.
          - OPA buffer (LL_ADC_EnableOPABuffer(), OPA1 in front of ADC1,
            32x averaging): the buffered result is 8 to 11 LSB above the
            direct one below a quarter of full scale, about 4 above at mid
            scale and 0 to 1 below at the top (DAC 256 / 2048 / 3840: 252 /
            2043 / 3832 direct, 263 / 2047 / 3831 buffered; GND 1 / 3). The
            conversion time does not change. At 72 MHz the buffer removes
            the error of the first conversion after a start (+21 LSB direct,
            -2 LSB buffered). OPA2 in front of ADC2 behaves the same.
          - Timer trigger (TIM3_CC1): CC1 flag to EORC of a one-position
            sequence 0.48 to 0.57 us. The rising, falling and both-edge
            settings all give exactly one conversion per CC1 event. A
            trigger that arrives while the converter is busy is dropped,
            not queued (CC1 every 20 us, conversion 57 us: 50 triggers and
            16 conversions in 1 ms).
          - FIFO + DMA mode 1 into a circular DMA2 channel with the BLOCK
            interrupt unmasked: the DMA waits for the BLOCK status to be
            cleared before each block (see the LL DMA driver). If nothing
            clears it - a debugger halt longer than about 1 ms at 3 results
            per 100 us - the FIFO fills, drops the new results (FIFO_OVF)
            and, once the transfer resumes, the 32 old entries go out first:
            with a block of 3 the buffer then stays shifted by one rank for
            good. Disabling and enabling the converter, clearing the FIFO and
            resetting DMA2 do not repair it (either no request any more or
            the shift remains). What does, checked three times (LL and
            standard library): stop the trigger, disable the DMA channel,
            reset the converter through the RCM (LL_APB2_ForceReset() /
            LL_APB2_ReleaseReset()), configure it again from LL_ADC_Init()
            on, set the DMA channel up again, enable it and restart the
            trigger. In those three runs DMA2 was reset as well; with the
            channel only set up again the transfers resumed too, but the
            order was not checked.
          - Dual mode (LL_ADC_REG_SetDualMode() on both converters): in
            synchronous mode ADC2 converts at ADC1's ADCCLK (8 conversions:
            3.7 us with ADC1 at 36 MHz, against 14.4 us at the 9 MHz of
            ADC2's own divider in independent mode), and a software start
            of ADC2 does nothing - start ADC1. The delayed mode with sync
            delay 6 runs from a software start and from the timer trigger;
            ADC2's EORC came about 4 ADCCLK after ADC1's, not the 12 that
            SYNC_DELAY + 6 suggests, and a run with sync delay 21 gave no
            result on either converter within 50 us - not explained, so
            check the delayed mode on your own setup. In
            alternate injected mode ADC1 and ADC2 convert in turn, ADC1
            first; the simultaneous injected mode works.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_ADC_H
#define UM324XF_LL_ADC_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (ADC1) || defined (ADC2)

/** @defgroup ADC_LL ADC
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @defgroup ADC_LL_Private_Constants ADC Private Constants
  * @{
  */

/**
  * @brief  Byte offset of ADC_CHDAT0 and of ADC_RGLCHCFG0 inside an instance.
  * @note   CHDAT0 is used with pointer arithmetic because the device header
  *         stops its CHDAT array at 16 entries and leaves ADC_CHDAT16, at
  *         0x68, unnamed.
  */
#define ADC_CHDAT0_OFFSET                  0x28U
#define ADC_RGLCHCFG0_OFFSET               0x14U

/**
  * @brief  Layout of a @ref ADC_LL_EC_REG_RANK constant: bits 7:0 hold the bit
  *         position of the 5-bit channel selector, bits 11:8 the index of the
  *         ADC_RGLCHCFG register that holds it.
  */
#define ADC_RANK_POS_Msk                   0x000000FFU
#define ADC_RANK_REG_Pos                   8U
#define ADC_RANK_REG_Msk                   0x00000F00U

/**
  * @brief  Width of one channel selector and of one averaging selector.
  */
#define ADC_CHANNEL_SEL_WIDTH              5U
#define ADC_CHANNEL_AVG_WIDTH              3U

/**
  * @brief  First channel whose averaging selector lives in ADC_CHAVGCFG1.
  */
#define ADC_CHAVGCFG1_FIRST_CHANNEL        10U

/**
  * @brief  Offset that @ref LL_ADC_SetStabilizationTime adds: the stabilisation
  *         lasts STABL_TIME + 32 ADCCLK cycles.
  */
#define ADC_STABILIZATION_MIN_CYCLES       32U

/**
  * @brief  Offset that @ref LL_ADC_SetSyncDelay adds: the delayed dual mode
  *         waits SYNC_DELAY + 6 ADCCLK cycles.
  */
#define ADC_SYNC_DELAY_MIN_CYCLES          6U

/**
  * @brief  Reset values that are not zero.
  */
#define ADC_CLKCTRL_RESET_VALUE            0x0A400003U
#define ADC_WDGCOND_RESET_VALUE            0x0FFF0000U

/**
  * @brief  Every write-1-to-clear flag of ADC_INTSTAT.
  */
#define ADC_INTSTAT_ALL_FLAGS              (ADC_INTSTAT_EORC | ADC_INTSTAT_EOIC | \
                                            ADC_INTSTAT_FIFO_AVL | ADC_INTSTAT_FIFO_OVF | \
                                            ADC_INTSTAT_WDG_CH | ADC_INTSTAT_WDG_RGL | \
                                            ADC_INTSTAT_WDG_INJ)

/**
  * @brief  Every differential-pair enable of ADC_ANCTRL.
  */
#define ADC_ANCTRL_DIFF_ALL                (ADC_ANCTRL_DIFF_IN0_EN | ADC_ANCTRL_DIFF_IN2_EN | \
                                            ADC_ANCTRL_DIFF_IIN4_EN | ADC_ANCTRL_DIFF_IN6_EN | \
                                            ADC_ANCTRL_DIFF_IN8_EN | ADC_ANCTRL_DIFF_IN10_EN | \
                                            ADC_ANCTRL_DIFF_IN12_EN | ADC_ANCTRL_DIFF_IN14_EN)

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup ADC_LL_Private_Macros ADC Private Macros
  * @{
  */

/**
  * @brief  Data register of channel @p __CHANNEL__ as an lvalue.
  * @note   Pointer arithmetic on uint8_t, never an integer holding an address,
  *         and it covers channel 16 which the device header does not name.
  */
#define __LL_ADC_CHDAT(__ADCx__, __CHANNEL__)                                  \
  (*(__IO uint32_t *)(void *)((uint8_t *)(__ADCx__) + ADC_CHDAT0_OFFSET        \
                              + ((__CHANNEL__) * 4U)))

/**
  * @brief  Data register of channel @p __CHANNEL__ for a read-only accessor.
  */
#define __LL_ADC_CHDAT_RO(__ADCx__, __CHANNEL__)                               \
  (*(const __IO uint32_t *)(const void *)((const uint8_t *)(__ADCx__)          \
                                          + ADC_CHDAT0_OFFSET                  \
                                          + ((__CHANNEL__) * 4U)))

/**
  * @brief  ADC_RGLCHCFG register that holds rank @p __RANK__, as an lvalue.
  */
#define __LL_ADC_RGLCHCFG(__ADCx__, __RANK__)                                  \
  (*(__IO uint32_t *)(void *)((uint8_t *)(__ADCx__) + ADC_RGLCHCFG0_OFFSET     \
                              + ((((__RANK__) & ADC_RANK_REG_Msk)              \
                                  >> ADC_RANK_REG_Pos) * 4U)))

/**
  * @brief  ADC_RGLCHCFG register that holds rank @p __RANK__, for a getter.
  */
#define __LL_ADC_RGLCHCFG_RO(__ADCx__, __RANK__)                               \
  (*(const __IO uint32_t *)(const void *)((const uint8_t *)(__ADCx__)          \
                                          + ADC_RGLCHCFG0_OFFSET               \
                                          + ((((__RANK__) & ADC_RANK_REG_Msk)  \
                                              >> ADC_RANK_REG_Pos) * 4U)))

/**
  * @}
  */

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup ADC_LL_ES_INIT ADC Exported Init structures
  * @{
  */

/**
  * @brief  LL ADC init structure definition, converter-wide settings.
  * @note   Everything here is shared by the regular and the injected group.
  */
typedef struct
{
  uint32_t ClockSource;           /*!< Source of ADCCLK: the PCLK divider or the synchronised external clock.
                                       This parameter can be a value of @ref ADC_LL_EC_CLOCK_SOURCE.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_SetClockSource(). */

  uint32_t ClockDivider;          /*!< PCLK division factor minus one, written to ADC_CLKCTRL.PCLK_DIV as is:
                                       fADCCLK = fPCLK / (ClockDivider + 1), the same convention as the TIM prescaler.
                                       This parameter must be a value between 0 and 0xFFFF.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_SetClockDivider(). */

  uint32_t StabilizationTime;     /*!< Length of the stabilisation state, in ADCCLK cycles.
                                       This parameter must be a value between 32 and 63.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_SetStabilizationTime(). */

  uint32_t ChannelSwitchTime;     /*!< ADCCLK count at which the input multiplexer may change channel.
                                       This parameter must be a value between 4 and 15; 0 to 3 are forbidden.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_SetChannelSwitchTime(). */

  uint32_t SamplingPulseWidth;    /*!< Width of the ADC_SOC sampling pulse.
                                       This parameter can be a value of @ref ADC_LL_EC_SAMPLING_PULSE_WIDTH.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_SetSamplingPulseWidth(). */

  uint32_t ReferenceVoltage;      /*!< Positive reference of the converter.
                                       This parameter can be a value of @ref ADC_LL_EC_REFERENCE.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_SetReferenceVoltage(). */

  uint32_t DataFormat;            /*!< Whether results are stored as they are or complemented.
                                       This parameter can be a value of @ref ADC_LL_EC_DATA_FORMAT.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_SetDataFormat(). */

  uint32_t DataAutoClear;         /*!< Whether reading a channel data register clears it.
                                       This parameter can be a value of @ref ADC_LL_EC_DATA_AUTO_CLEAR.

                                       This field can be modified afterwards using unitary functions @ref LL_ADC_EnableDataAutoClear() and @ref LL_ADC_DisableDataAutoClear(). */

  uint32_t ReadEdge;              /*!< ADC_EOC edge on which the controller latches a result.
                                       This parameter can be a value of @ref ADC_LL_EC_READ_EDGE.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_SetReadEdge(). */

  uint32_t FIFOMode;              /*!< Whether the 32-entry receive FIFO is used.
                                       This parameter can be a value of @ref ADC_LL_EC_FIFO.

                                       This field can be modified afterwards using unitary functions @ref LL_ADC_EnableFIFO() and @ref LL_ADC_DisableFIFO(). */

  uint32_t FIFOWatermark;         /*!< FIFO fill level that raises FIFO_AVL and, in DMA mode 1, a DMA request.
                                       This parameter can be a value of @ref ADC_LL_EC_FIFO_WATERMARK.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_SetFIFOWatermark(). */

  uint32_t DMATransfer;           /*!< DMA request mode.
                                       This parameter can be a value of @ref ADC_LL_EC_DMA_TRANSFER.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_SetDMATransfer(). */
} LL_ADC_InitTypeDef;

/**
  * @brief  LL ADC init structure definition, regular group.
  */
typedef struct
{
  uint32_t ConversionMode;        /*!< Off, single scan, continuous scan or discontinuous scan.
                                       This parameter can be a value of @ref ADC_LL_EC_REG_CONV_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_REG_SetConversionMode(). */

  uint32_t SequencerLength;       /*!< Number of positions in the regular sequence.
                                       This parameter must be a value between 1 and 20.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_REG_SetSequencerLength(). */

  uint32_t SequencerDiscontLength;/*!< Number of positions converted per trigger in discontinuous scan.
                                       This parameter must be a value between 1 and 8.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_REG_SetSequencerDiscontLength(). */

  uint32_t TriggerSource;         /*!< Hardware event that starts the regular sequence.
                                       This parameter can be a value of @ref ADC_LL_EC_REG_TRIG_SOURCE.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_REG_SetTriggerSource(). */

  uint32_t TriggerEdge;           /*!< Edge of that event, or none for software start only.
                                       This parameter can be a value of @ref ADC_LL_EC_REG_TRIG_EDGE.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_REG_SetTriggerEdge(). */

  uint32_t ResumeMode;            /*!< Where the sequence resumes after an injected interruption.
                                       This parameter can be a value of @ref ADC_LL_EC_REG_RESUME.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_REG_SetResumeMode(). */

  uint32_t DualMode;              /*!< How the two converters cooperate on the regular sequence.
                                       This parameter can be a value of @ref ADC_LL_EC_REG_DUAL_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_REG_SetDualMode(). */

  uint32_t SyncDelay;             /*!< Delayed dual mode start offset, in ADCCLK cycles.
                                       This parameter must be a value between 6 and 21.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_SetSyncDelay(). */
} LL_ADC_REG_InitTypeDef;

/**
  * @brief  LL ADC init structure definition, injected group.
  */
typedef struct
{
  uint32_t ConversionMode;        /*!< Off, or single-trigger scan - the only mode the injected group has.
                                       This parameter can be a value of @ref ADC_LL_EC_INJ_CONV_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_INJ_SetConversionMode(). */

  uint32_t SequencerLength;       /*!< Number of positions in the injected sequence.
                                       This parameter must be a value between 1 and 4.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_INJ_SetSequencerLength(). */

  uint32_t TriggerSource;         /*!< Hardware event that starts the injected sequence.
                                       This parameter can be a value of @ref ADC_LL_EC_INJ_TRIG_SOURCE.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_INJ_SetTriggerSource(). */

  uint32_t TriggerEdge;           /*!< Edge of that event, or none for software start only.
                                       This parameter can be a value of @ref ADC_LL_EC_INJ_TRIG_EDGE.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_INJ_SetTriggerEdge(). */

  uint32_t DualMode;              /*!< How the two converters cooperate on the injected sequence.
                                       This parameter can be a value of @ref ADC_LL_EC_INJ_DUAL_MODE.

                                       This field can be modified afterwards using unitary function @ref LL_ADC_INJ_SetDualMode(). */
} LL_ADC_INJ_InitTypeDef;

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/* Exported constants --------------------------------------------------------*/
/** @defgroup ADC_LL_Exported_Constants ADC Exported Constants
  * @{
  */

/** @defgroup ADC_LL_EC_CLOCK_SOURCE ADCCLK source
  * @{
  */
#define LL_ADC_CLOCK_PCLK_DIV              0x00000000U              /*!< ADCCLK is PCLK divided by the ADC_CLKCTRL divider (reset value) */
#define LL_ADC_CLOCK_EXTERNAL              ADC_CLKCTRL_ADCCLK_SEL   /*!< ADCCLK is the external clock resynchronised to PCLK; ADC_CLKCTRL supports only the XTH clock here and the manual requires fADCCLK <= fPCLK / 2 */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_SAMPLING_PULSE_WIDTH ADC_SOC sampling pulse width
  * @{
  */
#define LL_ADC_SAMPLING_PULSE_1CYCLE5      (0x0UL << ADC_CLKCTRL_SOC_WIDTH_Pos) /*!< 1.5 ADCCLK cycles */
#define LL_ADC_SAMPLING_PULSE_2CYCLES5     (0x1UL << ADC_CLKCTRL_SOC_WIDTH_Pos) /*!< 2.5 ADCCLK cycles (reset value) */
#define LL_ADC_SAMPLING_PULSE_3CYCLES5     (0x2UL << ADC_CLKCTRL_SOC_WIDTH_Pos) /*!< 3.5 ADCCLK cycles */
#define LL_ADC_SAMPLING_PULSE_4CYCLES5     (0x3UL << ADC_CLKCTRL_SOC_WIDTH_Pos) /*!< 4.5 ADCCLK cycles, the longest sample window this converter offers */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_REFERENCE Positive reference voltage
  * @{
  */
#define LL_ADC_REFERENCE_VDDA              (0x0UL << ADC_ANCTRL_VREFP_SEL_Pos) /*!< Analog supply VDDA (reset value); encoding 1 means the same thing */
#define LL_ADC_REFERENCE_VREFP             (0x2UL << ADC_ANCTRL_VREFP_SEL_Pos) /*!< The VREFP node: the external VREFP pin or the internal VREF module, whichever the board drives */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_DATA_FORMAT Stored data format
  * @{
  */
#define LL_ADC_DATA_FORMAT_DIRECT          0x00000000U              /*!< Store the conversion result as it is (reset value) */
#define LL_ADC_DATA_FORMAT_COMPLEMENT      ADC_DGCTRL_COMPLEMNT_EN  /*!< Store the complement of the result; the watchdog still compares the uncomplemented value */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_DATA_AUTO_CLEAR Channel data auto clear on read
  * @{
  */
#define LL_ADC_DATA_AUTO_CLEAR_DISABLE     0x00000000U              /*!< A read leaves the data standing (reset value) */
#define LL_ADC_DATA_AUTO_CLEAR_ENABLE      ADC_DGCTRL_DATA_R_CLR    /*!< A read clears the data; every flow of the manual selects this */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_READ_EDGE ADC_EOC edge that latches a result
  * @{
  */
#define LL_ADC_READ_EDGE_RISING            0x00000000U              /*!< Rising edge of ADC_EOC (reset value) */
#define LL_ADC_READ_EDGE_FALLING           ADC_DGCTRL_RD_EDGE       /*!< Falling edge of ADC_EOC */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_FIFO Receive FIFO enable
  * @{
  */
#define LL_ADC_FIFO_DISABLE                0x00000000U              /*!< FIFO off, and its contents cleared (reset value) */
#define LL_ADC_FIFO_ENABLE                 ADC_DGCTRL_FIFO_EN       /*!< FIFO on */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_FIFO_WATERMARK Receive FIFO watermark
  * @{
  */
#define LL_ADC_FIFO_WATERMARK_1            (0x0UL << ADC_DGCTRL_WATERMARK_Pos) /*!< At least 1 entry (reset value) */
#define LL_ADC_FIFO_WATERMARK_4            (0x1UL << ADC_DGCTRL_WATERMARK_Pos) /*!< At least 4 entries */
#define LL_ADC_FIFO_WATERMARK_8            (0x2UL << ADC_DGCTRL_WATERMARK_Pos) /*!< At least 8 entries */
#define LL_ADC_FIFO_WATERMARK_16           (0x3UL << ADC_DGCTRL_WATERMARK_Pos) /*!< At least 16 entries */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_DMA_TRANSFER DMA request mode
  * @{
  */
#define LL_ADC_DMA_TRANSFER_NONE           (0x0UL << ADC_DGCTRL_DMA_MOD_Pos) /*!< No DMA request (reset value); encoding 3 means the same thing */
#define LL_ADC_DMA_TRANSFER_FIFO           (0x1UL << ADC_DGCTRL_DMA_MOD_Pos) /*!< Mode 1: one request when the FIFO reaches the watermark; the DMA reads ADC_FIFO_OUT */
#define LL_ADC_DMA_TRANSFER_DIRECT         (0x2UL << ADC_DGCTRL_DMA_MOD_Pos) /*!< Mode 2: one request per conversion of this converter; the DMA reads ADC_CHDAT0..15 or ADC_DUALDAT */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_DMA_REGISTER Register a DMA reads results from
  * @{
  */
#define LL_ADC_DMA_REG_FIFO_DATA           0x00000070U              /*!< ADC_FIFO_OUT at 0x70, for @ref LL_ADC_DMA_TRANSFER_FIFO */
#define LL_ADC_DMA_REG_DUAL_DATA           0x0000006CU              /*!< ADC_DUALDAT at 0x6C, for @ref LL_ADC_DMA_TRANSFER_DIRECT in a dual mode */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_CHANNEL Analog input channel
  * @{
  */
#define LL_ADC_CHANNEL_0                   0x00000000U              /*!< External channel 0, ADC_IN0 on PA0 */
#define LL_ADC_CHANNEL_1                   0x00000001U              /*!< External channel 1, ADC_IN1 on PA1 */
#define LL_ADC_CHANNEL_2                   0x00000002U              /*!< External channel 2, ADC_IN2 on PA2 */
#define LL_ADC_CHANNEL_3                   0x00000003U              /*!< External channel 3, ADC_IN3 on PA3 */
#define LL_ADC_CHANNEL_4                   0x00000004U              /*!< External channel 4, ADC_IN4 on PA4 (missing from the pin table of the manual; measured 2026-10-16) */
#define LL_ADC_CHANNEL_5                   0x00000005U              /*!< External channel 5, ADC_IN5 on PA5 (missing from the pin table of the manual; measured 2026-10-16) */
#define LL_ADC_CHANNEL_6                   0x00000006U              /*!< External channel 6, ADC_IN6 on PA6 */
#define LL_ADC_CHANNEL_7                   0x00000007U              /*!< External channel 7, ADC_IN7 on PA7 */
#define LL_ADC_CHANNEL_8                   0x00000008U              /*!< External channel 8, ADC_IN8 on PB0 */
#define LL_ADC_CHANNEL_9                   0x00000009U              /*!< External channel 9, ADC_IN9 on PB1 */
#define LL_ADC_CHANNEL_10                  0x0000000AU              /*!< External channel 10, ADC_IN10 on PC0 */
#define LL_ADC_CHANNEL_11                  0x0000000BU              /*!< External channel 11, ADC_IN11 on PC1 */
#define LL_ADC_CHANNEL_12                  0x0000000CU              /*!< External channel 12, ADC_IN12 on PC2 */
#define LL_ADC_CHANNEL_13                  0x0000000DU              /*!< External channel 13, ADC_IN13 on PC3 */
#define LL_ADC_CHANNEL_14                  0x0000000EU              /*!< External channel 14, ADC_IN14 on PC4 */
#define LL_ADC_CHANNEL_15                  0x0000000FU              /*!< External channel 15, ADC_IN15 on PC5 */
#define LL_ADC_CHANNEL_16                  0x00000010U              /*!< The seventeenth data slot: ADC_CHDAT16 at 0x68 and CH16_AVG_SEL exist and the manual shows VREF1P1V on the multiplexer, but the manual lists the selector codes 0x10 to 0x1F as reserved. Measured 2026-10-16: code 0x10 + k converts the pin of channel k into ADC_CHDAT16 with the CH16_AVG_SEL count, and no code selects VREF1P1V. USE WITH @ref LL_ADC_ReadConversionData12, @ref LL_ADC_ReadChannelDataRegister AND @ref LL_ADC_SetChannelAveraging ONLY */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_DIFF_PAIR Differential input pair
  * @{
  */
#define LL_ADC_DIFF_PAIR_0_1               ADC_ANCTRL_DIFF_IN0_EN   /*!< Channels 0 and 1 form one differential input, result in ADC_CHDAT0 */
#define LL_ADC_DIFF_PAIR_2_3               ADC_ANCTRL_DIFF_IN2_EN   /*!< Channels 2 and 3, result in ADC_CHDAT2 */
#define LL_ADC_DIFF_PAIR_4_5               ADC_ANCTRL_DIFF_IIN4_EN  /*!< Channels 4 and 5, result in ADC_CHDAT4; the manual and the device header spell this field DIFF_IIN4_EN */
#define LL_ADC_DIFF_PAIR_6_7               ADC_ANCTRL_DIFF_IN6_EN   /*!< Channels 6 and 7, result in ADC_CHDAT6 */
#define LL_ADC_DIFF_PAIR_8_9               ADC_ANCTRL_DIFF_IN8_EN   /*!< Channels 8 and 9, result in ADC_CHDAT8 */
#define LL_ADC_DIFF_PAIR_10_11             ADC_ANCTRL_DIFF_IN10_EN  /*!< Channels 10 and 11, result in ADC_CHDAT10 */
#define LL_ADC_DIFF_PAIR_12_13             ADC_ANCTRL_DIFF_IN12_EN  /*!< Channels 12 and 13, result in ADC_CHDAT12 */
#define LL_ADC_DIFF_PAIR_14_15             ADC_ANCTRL_DIFF_IN14_EN  /*!< Channels 14 and 15, result in ADC_CHDAT14 */
#define LL_ADC_DIFF_PAIR_ALL               ADC_ANCTRL_DIFF_ALL      /*!< Every pair at once, for the disable and the getter */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_AVERAGING Conversions averaged per channel
  * @{
  */
#define LL_ADC_AVERAGING_1                 0x00000000U              /*!< One conversion, no averaging (reset value) */
#define LL_ADC_AVERAGING_2                 0x00000001U              /*!< Mean of 2 conversions */
#define LL_ADC_AVERAGING_4                 0x00000002U              /*!< Mean of 4 conversions */
#define LL_ADC_AVERAGING_8                 0x00000003U              /*!< Mean of 8 conversions */
#define LL_ADC_AVERAGING_16                0x00000004U              /*!< Mean of 16 conversions */
#define LL_ADC_AVERAGING_32                0x00000005U              /*!< Mean of 32 conversions */
#define LL_ADC_AVERAGING_64                0x00000006U              /*!< Mean of 64 conversions */
#define LL_ADC_AVERAGING_128               0x00000007U              /*!< Mean of 128 conversions */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_REG_RANK Position in the regular sequence
  * @note   Bits 7:0 are the bit position of the 5-bit channel selector, bits
  *         11:8 the index of the ADC_RGLCHCFG register that holds it.
  * @{
  */
#define LL_ADC_REG_RANK_1                  0x00000000U              /*!< ADC_RGLCHCFG0 bits 4:0 */
#define LL_ADC_REG_RANK_2                  0x00000005U              /*!< ADC_RGLCHCFG0 bits 9:5 */
#define LL_ADC_REG_RANK_3                  0x0000000AU              /*!< ADC_RGLCHCFG0 bits 14:10 */
#define LL_ADC_REG_RANK_4                  0x0000000FU              /*!< ADC_RGLCHCFG0 bits 19:15 */
#define LL_ADC_REG_RANK_5                  0x00000014U              /*!< ADC_RGLCHCFG0 bits 24:20 */
#define LL_ADC_REG_RANK_6                  0x00000019U              /*!< ADC_RGLCHCFG0 bits 29:25 */
#define LL_ADC_REG_RANK_7                  0x00000100U              /*!< ADC_RGLCHCFG1 bits 4:0 */
#define LL_ADC_REG_RANK_8                  0x00000105U              /*!< ADC_RGLCHCFG1 bits 9:5 */
#define LL_ADC_REG_RANK_9                  0x0000010AU              /*!< ADC_RGLCHCFG1 bits 14:10 */
#define LL_ADC_REG_RANK_10                 0x0000010FU              /*!< ADC_RGLCHCFG1 bits 19:15 */
#define LL_ADC_REG_RANK_11                 0x00000114U              /*!< ADC_RGLCHCFG1 bits 24:20 */
#define LL_ADC_REG_RANK_12                 0x00000119U              /*!< ADC_RGLCHCFG1 bits 29:25 */
#define LL_ADC_REG_RANK_13                 0x00000200U              /*!< ADC_RGLCHCFG2 bits 4:0 */
#define LL_ADC_REG_RANK_14                 0x00000205U              /*!< ADC_RGLCHCFG2 bits 9:5 */
#define LL_ADC_REG_RANK_15                 0x0000020AU              /*!< ADC_RGLCHCFG2 bits 14:10 */
#define LL_ADC_REG_RANK_16                 0x0000020FU              /*!< ADC_RGLCHCFG2 bits 19:15 */
#define LL_ADC_REG_RANK_17                 0x00000214U              /*!< ADC_RGLCHCFG2 bits 24:20 */
#define LL_ADC_REG_RANK_18                 0x00000219U              /*!< ADC_RGLCHCFG2 bits 29:25 */
#define LL_ADC_REG_RANK_19                 0x00000300U              /*!< ADC_RGLCHCFG3 bits 4:0 */
#define LL_ADC_REG_RANK_20                 0x00000305U              /*!< ADC_RGLCHCFG3 bits 9:5 */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_INJ_RANK Position in the injected sequence
  * @{
  */
#define LL_ADC_INJ_RANK_1                  0x00000000U              /*!< ADC_INJCHCFG bits 4:0 */
#define LL_ADC_INJ_RANK_2                  0x00000005U              /*!< ADC_INJCHCFG bits 9:5 */
#define LL_ADC_INJ_RANK_3                  0x0000000AU              /*!< ADC_INJCHCFG bits 14:10 */
#define LL_ADC_INJ_RANK_4                  0x0000000FU              /*!< ADC_INJCHCFG bits 19:15 */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_REG_CONV_MODE Regular group conversion mode
  * @{
  */
#define LL_ADC_REG_CONV_NONE               (0x0UL << ADC_DGCTRL_RGL_MOD_Pos) /*!< The regular group does not convert (reset value) */
#define LL_ADC_REG_CONV_SINGLE             (0x1UL << ADC_DGCTRL_RGL_MOD_Pos) /*!< One pass through the sequence per trigger, then idle */
#define LL_ADC_REG_CONV_CONTINUOUS         (0x2UL << ADC_DGCTRL_RGL_MOD_Pos) /*!< The sequence repeats until ADC_ANCTRL.ADC_STOP is written */
#define LL_ADC_REG_CONV_DISCONTINUOUS      (0x3UL << ADC_DGCTRL_RGL_MOD_Pos) /*!< Each trigger converts the next short-sequence worth of positions */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_INJ_CONV_MODE Injected group conversion mode
  * @{
  */
#define LL_ADC_INJ_CONV_NONE               0x00000000U              /*!< The injected group does not convert (reset value) */
#define LL_ADC_INJ_CONV_SINGLE             ADC_DGCTRL_INJ_MOD       /*!< One pass through the injected sequence per trigger; the only mode there is */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_REG_TRIG_EDGE Regular trigger edge
  * @{
  */
#define LL_ADC_REG_TRIG_EDGE_NONE          (0x0UL << ADC_DGCTRL_RGL_TRIG_EDG_Pos) /*!< Hardware triggering off, software start only (reset value) */
#define LL_ADC_REG_TRIG_EDGE_RISING        (0x1UL << ADC_DGCTRL_RGL_TRIG_EDG_Pos) /*!< Rising edge */
#define LL_ADC_REG_TRIG_EDGE_FALLING       (0x2UL << ADC_DGCTRL_RGL_TRIG_EDG_Pos) /*!< Falling edge */
#define LL_ADC_REG_TRIG_EDGE_BOTH          (0x3UL << ADC_DGCTRL_RGL_TRIG_EDG_Pos) /*!< Both edges */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_INJ_TRIG_EDGE Injected trigger edge
  * @{
  */
#define LL_ADC_INJ_TRIG_EDGE_NONE          (0x0UL << ADC_DGCTRL_INJ_TRIG_EDG_Pos) /*!< Hardware triggering off, software start only (reset value) */
#define LL_ADC_INJ_TRIG_EDGE_RISING        (0x1UL << ADC_DGCTRL_INJ_TRIG_EDG_Pos) /*!< Rising edge */
#define LL_ADC_INJ_TRIG_EDGE_FALLING       (0x2UL << ADC_DGCTRL_INJ_TRIG_EDG_Pos) /*!< Falling edge */
#define LL_ADC_INJ_TRIG_EDGE_BOTH          (0x3UL << ADC_DGCTRL_INJ_TRIG_EDG_Pos) /*!< Both edges */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_REG_TRIG_SOURCE Regular trigger source
  * @{
  */
#define LL_ADC_REG_TRIG_TIM1_CC1           (0x0UL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM1 capture/compare 1 event (reset value) */
#define LL_ADC_REG_TRIG_TIM1_CC2           (0x1UL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM1 capture/compare 2 event */
#define LL_ADC_REG_TRIG_TIM1_CC3           (0x2UL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM1 capture/compare 3 event */
#define LL_ADC_REG_TRIG_TIM2_CC2           (0x3UL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM2 capture/compare 2 event */
#define LL_ADC_REG_TRIG_TIM2_CC3           (0x4UL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM2 capture/compare 3 event */
#define LL_ADC_REG_TRIG_TIM2_CC4           (0x5UL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM2 capture/compare 4 event */
#define LL_ADC_REG_TRIG_TIM2_TRGO          (0x6UL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM2 trigger output */
#define LL_ADC_REG_TRIG_TIM3_CC1           (0x7UL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM3 capture/compare 1 event */
#define LL_ADC_REG_TRIG_TIM3_TRGO          (0x8UL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM3 trigger output */
#define LL_ADC_REG_TRIG_TIM4_CC4           (0x9UL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM4 capture/compare 4 event */
#define LL_ADC_REG_TRIG_TIM5_CC1           (0xAUL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM5 capture/compare 1 event */
#define LL_ADC_REG_TRIG_TIM5_CC2           (0xBUL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM5 capture/compare 2 event */
#define LL_ADC_REG_TRIG_TIM5_CC3           (0xCUL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM5 capture/compare 3 event */
#define LL_ADC_REG_TRIG_TIM8_CC1           (0xDUL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM8 capture/compare 1 event */
#define LL_ADC_REG_TRIG_TIM8_TRGO          (0xEUL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< TIM8 trigger output */
#define LL_ADC_REG_TRIG_EXT_PORT11         (0xFUL << ADC_DGCTRL_RGL_TRIG_SEL_Pos) /*!< External input port 11; choose what drives it with LL_SYSCFG_SetADCRegularTrigger() */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_INJ_TRIG_SOURCE Injected trigger source
  * @{
  */
#define LL_ADC_INJ_TRIG_TIM1_CC4           (0x0UL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM1 capture/compare 4 event (reset value) */
#define LL_ADC_INJ_TRIG_TIM1_TRGO          (0x1UL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM1 trigger output */
#define LL_ADC_INJ_TRIG_TIM2_CC1           (0x2UL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM2 capture/compare 1 event */
#define LL_ADC_INJ_TRIG_TIM2_TRGO          (0x3UL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM2 trigger output */
#define LL_ADC_INJ_TRIG_TIM3_CC2           (0x4UL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM3 capture/compare 2 event */
#define LL_ADC_INJ_TRIG_TIM3_CC4           (0x5UL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM3 capture/compare 4 event */
#define LL_ADC_INJ_TRIG_TIM4_CC1           (0x6UL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM4 capture/compare 1 event */
#define LL_ADC_INJ_TRIG_TIM4_CC2           (0x7UL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM4 capture/compare 2 event */
#define LL_ADC_INJ_TRIG_TIM4_CC3           (0x8UL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM4 capture/compare 3 event */
#define LL_ADC_INJ_TRIG_TIM4_TRGO          (0x9UL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM4 trigger output */
#define LL_ADC_INJ_TRIG_TIM5_CC4           (0xAUL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM5 capture/compare 4 event */
#define LL_ADC_INJ_TRIG_TIM5_TRGO          (0xBUL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM5 trigger output */
#define LL_ADC_INJ_TRIG_TIM8_CC2           (0xCUL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM8 capture/compare 2 event */
#define LL_ADC_INJ_TRIG_TIM8_CC3           (0xDUL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM8 capture/compare 3 event */
#define LL_ADC_INJ_TRIG_TIM8_CC4           (0xEUL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< TIM8 capture/compare 4 event */
#define LL_ADC_INJ_TRIG_EXT_PORT15         (0xFUL << ADC_DGCTRL_INJ_TRIG_SEL_Pos) /*!< External input port 15; choose what drives it with LL_SYSCFG_SetADCInjectedTrigger() */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_REG_RESUME Regular resume position after an injected interruption
  * @{
  */
#define LL_ADC_REG_RESUME_INTERRUPTED      0x00000000U              /*!< Carry on from the interrupted position (reset value) */
#define LL_ADC_REG_RESUME_FIRST            ADC_DGCTRL_RGL_RCV_SEL   /*!< Restart the sequence from position 1 */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_REG_DUAL_MODE Dual-converter regular mode
  * @{
  */
#define LL_ADC_REG_DUAL_INDEPENDENT        (0x0UL << ADC_DGCTRL_DUAL_RGL_MOD_Pos) /*!< The two converters scan independently (reset value); encoding 3 means the same thing */
#define LL_ADC_REG_DUAL_SYNCHRONOUS        (0x1UL << ADC_DGCTRL_DUAL_RGL_MOD_Pos) /*!< Both start together on ADC1's trigger and wait for each other at the end of every sequence */
#define LL_ADC_REG_DUAL_DELAYED            (0x2UL << ADC_DGCTRL_DUAL_RGL_MOD_Pos) /*!< ADC2 follows ADC1 by SYNC_DELAY + 6 ADCCLK cycles */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_INJ_DUAL_MODE Dual-converter injected mode
  * @{
  */
#define LL_ADC_INJ_DUAL_INDEPENDENT        (0x0UL << ADC_DGCTRL_DUAL_INJ_MOD_Pos) /*!< The two converters inject independently (reset value); encoding 3 means the same thing */
#define LL_ADC_INJ_DUAL_PARALLEL           (0x1UL << ADC_DGCTRL_DUAL_INJ_MOD_Pos) /*!< Both inject on ADC1's trigger; the starts may differ but the ends are synchronised */
#define LL_ADC_INJ_DUAL_ALTERNATE          (0x2UL << ADC_DGCTRL_DUAL_INJ_MOD_Pos) /*!< Triggers alternate: ADC1 on the odd ones, ADC2 on the even ones */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_WDG_CONDITION Analog watchdog comparison condition
  * @{
  */
#define LL_ADC_WDG_CONDITION_OUTSIDE       0x00000000U              /*!< Alarm when the result is above the high threshold or below the low one (reset value) */
#define LL_ADC_WDG_CONDITION_INSIDE        ADC_WDGCOND_CONDITION    /*!< Alarm when the result is inside the window, both bounds included */
/**
  * @}
  */

/** @defgroup ADC_LL_EC_WDG_CHANNEL Analog watchdog channel mask
  * @{
  */
#define LL_ADC_WDG_CHANNEL_0               ADC_WDGEN_WDG_EN_0       /*!< Watch channel 0 */
#define LL_ADC_WDG_CHANNEL_1               ADC_WDGEN_WDG_EN_1       /*!< Watch channel 1 */
#define LL_ADC_WDG_CHANNEL_2               ADC_WDGEN_WDG_EN_2       /*!< Watch channel 2 */
#define LL_ADC_WDG_CHANNEL_3               ADC_WDGEN_WDG_EN_3       /*!< Watch channel 3 */
#define LL_ADC_WDG_CHANNEL_4               ADC_WDGEN_WDG_EN_4       /*!< Watch channel 4 */
#define LL_ADC_WDG_CHANNEL_5               ADC_WDGEN_WDG_EN_5       /*!< Watch channel 5 */
#define LL_ADC_WDG_CHANNEL_6               ADC_WDGEN_WDG_EN_6       /*!< Watch channel 6 */
#define LL_ADC_WDG_CHANNEL_7               ADC_WDGEN_WDG_EN_7       /*!< Watch channel 7 */
#define LL_ADC_WDG_CHANNEL_8               ADC_WDGEN_WDG_EN_8       /*!< Watch channel 8 */
#define LL_ADC_WDG_CHANNEL_9               ADC_WDGEN_WDG_EN_9       /*!< Watch channel 9 */
#define LL_ADC_WDG_CHANNEL_10              ADC_WDGEN_WDG_EN_10      /*!< Watch channel 10 */
#define LL_ADC_WDG_CHANNEL_11              ADC_WDGEN_WDG_EN_11      /*!< Watch channel 11 */
#define LL_ADC_WDG_CHANNEL_12              ADC_WDGEN_WDG_EN_12      /*!< Watch channel 12 */
#define LL_ADC_WDG_CHANNEL_13              ADC_WDGEN_WDG_EN_13      /*!< Watch channel 13 */
#define LL_ADC_WDG_CHANNEL_14              ADC_WDGEN_WDG_EN_14      /*!< Watch channel 14 */
#define LL_ADC_WDG_CHANNEL_15              ADC_WDGEN_WDG_EN_15      /*!< Watch channel 15 */
#define LL_ADC_WDG_CHANNEL_ALL             0x0000FFFFU              /*!< All sixteen external channels; there is no watchdog enable for the seventeenth data slot */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macros -----------------------------------------------------------*/
/** @defgroup ADC_LL_Exported_Macros ADC Exported Macros
  * @{
  */

/** @defgroup ADC_LL_EM_WRITE_READ Common write and read registers macros
  * @{
  */

/**
  * @brief  Write a value in an ADC register
  * @param  __INSTANCE__ ADC Instance
  * @param  __REG__ Register to be written
  * @param  __VALUE__ Value to be written in the register
  * @retval None
  */
#define LL_ADC_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG((__INSTANCE__)->__REG__, (__VALUE__))

/**
  * @brief  Read a value in an ADC register
  * @param  __INSTANCE__ ADC Instance
  * @param  __REG__ Register to be read
  * @retval Register value
  */
#define LL_ADC_ReadReg(__INSTANCE__, __REG__) READ_REG((__INSTANCE__)->__REG__)

/**
  * @}
  */

/** @defgroup ADC_LL_EM_HELPER Calculation helpers
  * @{
  */

/**
  * @brief  Watchdog enable mask of one channel.
  * @note   The manual gives channel n the WDGEN bit n. Only the sixteen
  *         external channels have one.
  * @param  __CHANNEL__ This parameter can be one of @ref ADC_LL_EC_CHANNEL
  *         between @ref LL_ADC_CHANNEL_0 and @ref LL_ADC_CHANNEL_15
  * @retval A mask of @ref ADC_LL_EC_WDG_CHANNEL
  */
#define __LL_ADC_WDG_CHANNEL(__CHANNEL__)  (0x1UL << (__CHANNEL__))

/**
  * @brief  ADCCLK frequency produced by the internal generator.
  * @note   fADCCLK = fPCLK / (PCLK_DIV + 1), with PCLK_DIV the value
  *         @ref LL_ADC_SetClockDivider() takes. The analog converter tops
  *         out at 5.25 MSPS.
  * @param  __PCLKFREQ__ PCLK frequency in Hz
  * @param  __DIVIDER__ PCLK_DIV, 0 to 0xFFFF (division factor minus one)
  * @retval ADCCLK frequency in Hz
  */
#define __LL_ADC_CALC_ADCCLK_FREQ(__PCLKFREQ__, __DIVIDER__)                   \
  ((__PCLKFREQ__) / ((__DIVIDER__) + 1UL))

/**
  * @brief  Convert a 12-bit result into millivolts.
  * @note   The converter spans VREFN to VREFP with VREFN tied to VSSA,
  *         so full scale 0xFFF is the reference voltage.
  *         Valid for @ref LL_ADC_DATA_FORMAT_DIRECT single-ended results only.
  * @param  __VREFMV__ Reference voltage in millivolts
  * @param  __DATA__ 12-bit conversion result
  * @retval Voltage in millivolts
  */
#define __LL_ADC_CALC_DATA_TO_VOLTAGE(__VREFMV__, __DATA__)                    \
  ((((uint32_t)(__DATA__)) * ((uint32_t)(__VREFMV__))) / 4095UL)

/**
  * @}
  */

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup ADC_LL_Exported_Functions ADC Exported Functions
  * @{
  */

/** @defgroup ADC_LL_EF_Instance Converter enable, power and conversion control
  * @{
  */

/**
  * @brief  Enable the ADC controller: its clock generator, sampling controller and data receiver
  * @note   Step 11 of the manual's single-scan flow makes this the last write before the
  *         conversion is started. A start command written while ADCC_EN is 0
  *         is lost without any error being reported.
  * @note   This bit does not clear the receive FIFO. The manual says the
  *         FIFO is cleared through DGCTRL bit 23 instead; see
  *         @ref LL_ADC_DisableFIFO().
  * @rmtoll DGCTRL       ADCC_EN       LL_ADC_Enable
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_Enable(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->DGCTRL, ADC_DGCTRL_ADCC_EN);
}

/**
  * @brief  Disable the ADC controller
  * @note   With ADCC_EN at 0 the hardware also clears every
  *         channel's DATA_VALID bit; the data stay (measured 2026-10-16).
  * @rmtoll DGCTRL       ADCC_EN       LL_ADC_Disable
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_Disable(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->DGCTRL, ADC_DGCTRL_ADCC_EN);
}

/**
  * @brief  Check whether the ADC controller is enabled
  * @rmtoll DGCTRL       ADCC_EN       LL_ADC_IsEnabled
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabled(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_ADCC_EN) == (ADC_DGCTRL_ADCC_EN)) ? 1UL : 0UL);
}

/**
  * @brief  Power the analog converter up
  * @note   The analog block then needs at least 32 ADCCLK
  *         cycles of stabilisation, and the controller stays in its
  *         stabilisation state for STABL_TIME + 32 cycles
  *         (@ref LL_ADC_SetStabilizationTime()). There is no power-good flag.
  *         Wait for @ref LL_ADC_IsActiveFlag_IDLE(), remembering that it also
  *         reads 0 whenever a conversion or a dual-mode wait is running, or
  *         simply let the trigger wait: a start received during stabilisation
  *         is honoured once the block is stable.
  * @note   Step 3 of the manual's single-scan flow powers the block up before anything else is
  *         configured. @ref LL_ADC_Init() deliberately leaves this bit alone.
  * @rmtoll ANCTRL       POWER_ON      LL_ADC_EnableAnalogPower
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableAnalogPower(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->ANCTRL, ADC_ANCTRL_POWER_ON);
}

/**
  * @brief  Power the analog converter down
  * @rmtoll ANCTRL       POWER_ON      LL_ADC_DisableAnalogPower
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableAnalogPower(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->ANCTRL, ADC_ANCTRL_POWER_ON);
}

/**
  * @brief  Check whether the analog converter is powered
  * @rmtoll ANCTRL       POWER_ON      LL_ADC_IsEnabledAnalogPower
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledAnalogPower(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->ANCTRL, ADC_ANCTRL_POWER_ON) == (ADC_ANCTRL_POWER_ON)) ? 1UL : 0UL);
}

/**
  * @brief  Start a conversion of the regular sequence in software
  * @note   Write-1 command, accepted in the stabilisation and
  *         idle states and ignored while a regular or injected sequence runs.
  *         Writing 0 does nothing and the bit carries no state to read back.
  * @note   @ref LL_ADC_Enable() must already have been called, or the command
  *         is lost.
  * @rmtoll ANCTRL       RGL_START     LL_ADC_REG_StartConversion
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_REG_StartConversion(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->ANCTRL, ADC_ANCTRL_RGL_START);
}

/**
  * @brief  Start a conversion of the injected sequence in software
  * @note   Write-1 command, accepted in the stabilisation,
  *         idle and regular states, where it takes effect at the end of the
  *         conversion under way, and ignored while an injected sequence runs.
  * @note   In alternate dual mode a new trigger is ignored until the converter
  *         whose turn it was has finished.
  * @note   Measured (2026-10-16, ADCCLK 36 MHz, one position, 8x averaging):
  *         EOIC 3.7 us after the start from idle and 3.95 us when it
  *         interrupts a continuous regular scan, which then carries on.
  * @rmtoll ANCTRL       INJ_START     LL_ADC_INJ_StartConversion
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_INJ_StartConversion(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->ANCTRL, ADC_ANCTRL_INJ_START);
}

/**
  * @brief  Stop conversion: reset the sampler and the receiver and return to the stabilisation state
  * @note   Write-1 command accepted in any state. It stops
  *         the ADC_SOC pulses and makes the receiver drop incoming data, but
  *         leaves ADCCLK, the channel data registers and the FIFO alone.
  * @note   This is the only way to leave continuous regular scan.
  * @note   Measured (2026-10-16, ADCCLK 36 MHz): IDLE_STATE reads 1 again
  *         0.15 to 0.2 us after the write; no result arrives afterwards and
  *         a new start is accepted at once.
  * @rmtoll ANCTRL       ADC_STOP      LL_ADC_StopConversion
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_StopConversion(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->ANCTRL, ADC_ANCTRL_ADC_STOP);
}

/**
  * @}
  */

/** @defgroup ADC_LL_EF_Clock ADCCLK generation and conversion timing
  * @{
  */

/**
  * @brief  Select the ADCCLK source
  * @note   ADC_CLKCTRL supports only the XTH clock as the external input,
  *         and the manual limits it to half of fPCLK because it is
  *         resampled in the PCLK domain.
  * @rmtoll CLKCTRL      ADCCLK_SEL    LL_ADC_SetClockSource
  * @param  ADCx ADC Instance
  * @param  ClockSource This parameter can be one of the following values:
  *         @arg @ref LL_ADC_CLOCK_PCLK_DIV
  *         @arg @ref LL_ADC_CLOCK_EXTERNAL
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetClockSource(ADC_TypeDef *ADCx, uint32_t ClockSource)
{
  MODIFY_REG(ADCx->CLKCTRL, ADC_CLKCTRL_ADCCLK_SEL, ClockSource);
}

/**
  * @brief  Get the ADCCLK source
  * @rmtoll CLKCTRL      ADCCLK_SEL    LL_ADC_GetClockSource
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_CLOCK_PCLK_DIV
  *         @arg @ref LL_ADC_CLOCK_EXTERNAL
  */
__STATIC_INLINE uint32_t LL_ADC_GetClockSource(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->CLKCTRL, ADC_CLKCTRL_ADCCLK_SEL));
}

/**
  * @brief  Set the PCLK division factor minus one (ADC_CLKCTRL.PCLK_DIV)
  * @note   Divider is the PCLK_DIV value itself and the effective factor
  *         is Divider + 1, the same convention as the TIM prescaler. The
  *         reset value 3 means a factor of 4.
  * @note   At fPCLK = 168 MHz Divider must be at least 1 (factor 2),
  *         and every dual-converter mode except delayed continuous regular
  *         scan needs at least 1 as well. Only independent scan and delayed
  *         continuous regular scan may use 0 (factor 1).
  * @note   In a dual-converter mode ADC2 runs from ADC1's ADCCLK and this
  *         field of ADC2 has no effect.
  * @note   Measured (2026-10-16, PCLK2 288 MHz, buffered DAC source): one
  *         conversion is 16 ADCCLK cycles. At Divider 3 (72 MHz) the first
  *         conversion after a start reads about 16 LSB high, the second
  *         6 LSB, and one right after a channel change 4 to 20 LSB; at
  *         Divider 5 (48 MHz) the first one is 6 LSB high; at Divider 7
  *         (36 MHz, the examples) 2 LSB at most. Averaging dilutes the
  *         error of the first conversion but does not remove it.
  * @rmtoll CLKCTRL      PCLK_DIV      LL_ADC_SetClockDivider
  * @param  ADCx ADC Instance
  * @param  Divider Division factor minus one; this parameter must be a value
  *         between 0 and 0xFFFF
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetClockDivider(ADC_TypeDef *ADCx, uint32_t Divider)
{
  MODIFY_REG(ADCx->CLKCTRL, ADC_CLKCTRL_PCLK_DIV,
             (Divider << ADC_CLKCTRL_PCLK_DIV_Pos) & ADC_CLKCTRL_PCLK_DIV_Msk);
}

/**
  * @brief  Get the PCLK division factor minus one (ADC_CLKCTRL.PCLK_DIV)
  * @rmtoll CLKCTRL      PCLK_DIV      LL_ADC_GetClockDivider
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 0xFFFF; the factor is this value + 1
  */
__STATIC_INLINE uint32_t LL_ADC_GetClockDivider(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->CLKCTRL, ADC_CLKCTRL_PCLK_DIV) >> ADC_CLKCTRL_PCLK_DIV_Pos);
}

/**
  * @brief  Set the length of the stabilisation state, in ADCCLK cycles
  * @note   The register holds STABL_TIME and the state lasts STABL_TIME + 32
  *         cycles, so this function takes the plain cycle
  *         count and writes Cycles - 32. The reset value 0 gives 32 cycles,
  *         the minimum the manual requires after power-up.
  * @note   In a dual-converter mode ADC2 still has to carry a correct value
  *         here even though its clock comes from ADC1.
  * @rmtoll CLKCTRL      STABL_TIME    LL_ADC_SetStabilizationTime
  * @param  ADCx ADC Instance
  * @param  Cycles This parameter must be a value between 32 and 63
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetStabilizationTime(ADC_TypeDef *ADCx, uint32_t Cycles)
{
  MODIFY_REG(ADCx->CLKCTRL, ADC_CLKCTRL_STABL_TIME,
             ((Cycles - ADC_STABILIZATION_MIN_CYCLES) << ADC_CLKCTRL_STABL_TIME_Pos)
             & ADC_CLKCTRL_STABL_TIME_Msk);
}

/**
  * @brief  Get the length of the stabilisation state, in ADCCLK cycles
  * @rmtoll CLKCTRL      STABL_TIME    LL_ADC_GetStabilizationTime
  * @param  ADCx ADC Instance
  * @retval A value between 32 and 63
  */
__STATIC_INLINE uint32_t LL_ADC_GetStabilizationTime(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->CLKCTRL, ADC_CLKCTRL_STABL_TIME) >> ADC_CLKCTRL_STABL_TIME_Pos)
          + ADC_STABILIZATION_MIN_CYCLES);
}

/**
  * @brief  Set the ADCCLK count at which the input multiplexer may change channel
  * @warning ADC_CLKCTRL forbids the values 0 to 3: the converter is still
  *         sampling while the ADCCLK counter is at 0 to 3 and switching the
  *         multiplexer there corrupts the conversion. The same note recommends
  *         0xE or 0xF for differential inputs. The reset value is 0xA.
  * @note   Together with @ref LL_ADC_SetSamplingPulseWidth() this is what sets
  *         the sample window; there is no per-channel sampling time on this
  *         converter, and the manual gives no source-impedance figure to
  *         size it against. Raise both for a high-impedance source.
  * @note   Measured (2026-10-16): 4, 8, 12 and 15 give the same conversion
  *         time (16 ADCCLK cycles per conversion).
  * @rmtoll CLKCTRL      CH_SWITCH     LL_ADC_SetChannelSwitchTime
  * @param  ADCx ADC Instance
  * @param  Count This parameter must be a value between 4 and 15
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetChannelSwitchTime(ADC_TypeDef *ADCx, uint32_t Count)
{
  MODIFY_REG(ADCx->CLKCTRL, ADC_CLKCTRL_CH_SWITCH,
             (Count << ADC_CLKCTRL_CH_SWITCH_Pos) & ADC_CLKCTRL_CH_SWITCH_Msk);
}

/**
  * @brief  Get the ADCCLK count at which the input multiplexer may change channel
  * @rmtoll CLKCTRL      CH_SWITCH     LL_ADC_GetChannelSwitchTime
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 15
  */
__STATIC_INLINE uint32_t LL_ADC_GetChannelSwitchTime(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->CLKCTRL, ADC_CLKCTRL_CH_SWITCH) >> ADC_CLKCTRL_CH_SWITCH_Pos);
}

/**
  * @brief  Set the width of the ADC_SOC sampling pulse
  * @note   The pulse runs from an ADCCLK falling edge to the
  *         (SOC_WIDTH + 2)th rising edge, so the four encodings give 1.5, 2.5,
  *         3.5 and 4.5 ADCCLK cycles. The reset value is 2.5 cycles.
  * @note   Measured (2026-10-16): the width changes neither the conversion
  *         time nor, with a low-impedance source, the result.
  * @rmtoll CLKCTRL      SOC_WIDTH     LL_ADC_SetSamplingPulseWidth
  * @param  ADCx ADC Instance
  * @param  Width This parameter can be one of the following values:
  *         @arg @ref LL_ADC_SAMPLING_PULSE_1CYCLE5
  *         @arg @ref LL_ADC_SAMPLING_PULSE_2CYCLES5
  *         @arg @ref LL_ADC_SAMPLING_PULSE_3CYCLES5
  *         @arg @ref LL_ADC_SAMPLING_PULSE_4CYCLES5
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetSamplingPulseWidth(ADC_TypeDef *ADCx, uint32_t Width)
{
  MODIFY_REG(ADCx->CLKCTRL, ADC_CLKCTRL_SOC_WIDTH, Width);
}

/**
  * @brief  Get the width of the ADC_SOC sampling pulse
  * @rmtoll CLKCTRL      SOC_WIDTH     LL_ADC_GetSamplingPulseWidth
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_SAMPLING_PULSE_1CYCLE5
  *         @arg @ref LL_ADC_SAMPLING_PULSE_2CYCLES5
  *         @arg @ref LL_ADC_SAMPLING_PULSE_3CYCLES5
  *         @arg @ref LL_ADC_SAMPLING_PULSE_4CYCLES5
  */
__STATIC_INLINE uint32_t LL_ADC_GetSamplingPulseWidth(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->CLKCTRL, ADC_CLKCTRL_SOC_WIDTH));
}

/**
  * @brief  Set the delayed dual-mode start offset, in ADCCLK cycles
  * @note   The register holds SYNC_DELAY and the offset is SYNC_DELAY + 6
  *         cycles, so this function takes the plain cycle
  *         count and writes Cycles - 6. The field of ADC1 delays ADC1 against
  *         ADC2 and the field of ADC2 delays ADC2 against ADC1.
  * @note   It only matters in @ref LL_ADC_REG_DUAL_DELAYED. Beyond 10 cycles
  *         every conversion of one converter is offset from the other's rather
  *         than just the first.
  * @rmtoll CLKCTRL      SYNC_DELAY    LL_ADC_SetSyncDelay
  * @param  ADCx ADC Instance
  * @param  Cycles This parameter must be a value between 6 and 21
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetSyncDelay(ADC_TypeDef *ADCx, uint32_t Cycles)
{
  MODIFY_REG(ADCx->CLKCTRL, ADC_CLKCTRL_SYNC_DELAY,
             ((Cycles - ADC_SYNC_DELAY_MIN_CYCLES) << ADC_CLKCTRL_SYNC_DELAY_Pos)
             & ADC_CLKCTRL_SYNC_DELAY_Msk);
}

/**
  * @brief  Get the delayed dual-mode start offset, in ADCCLK cycles
  * @rmtoll CLKCTRL      SYNC_DELAY    LL_ADC_GetSyncDelay
  * @param  ADCx ADC Instance
  * @retval A value between 6 and 21
  */
__STATIC_INLINE uint32_t LL_ADC_GetSyncDelay(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->CLKCTRL, ADC_CLKCTRL_SYNC_DELAY) >> ADC_CLKCTRL_SYNC_DELAY_Pos)
          + ADC_SYNC_DELAY_MIN_CYCLES);
}

/**
  * @}
  */

/** @defgroup ADC_LL_EF_Analog Reference, differential inputs and the OPA buffer
  * @{
  */

/**
  * @brief  Select the positive reference of the converter
  * @note   Encodings 0 and 1 both select VDDA, 2 selects the
  *         VREFP node and 3 is reserved. The VREFP node is the external VREFP
  *         pin and the output of the internal VREF module at the same time,
  *         so the board decides which of the two drives it. Set
  *         the internal reference up with the LL VREF driver first if that is
  *         the one being used.
  * @rmtoll ANCTRL       VREFP_SEL     LL_ADC_SetReferenceVoltage
  * @param  ADCx ADC Instance
  * @param  Reference This parameter can be one of the following values:
  *         @arg @ref LL_ADC_REFERENCE_VDDA
  *         @arg @ref LL_ADC_REFERENCE_VREFP
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetReferenceVoltage(ADC_TypeDef *ADCx, uint32_t Reference)
{
  MODIFY_REG(ADCx->ANCTRL, ADC_ANCTRL_VREFP_SEL, Reference);
}

/**
  * @brief  Get the positive reference of the converter
  * @note   A raw encoding of 1 also means VDDA and does not compare equal to
  *         @ref LL_ADC_REFERENCE_VDDA.
  * @rmtoll ANCTRL       VREFP_SEL     LL_ADC_GetReferenceVoltage
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_REFERENCE_VDDA
  *         @arg @ref LL_ADC_REFERENCE_VREFP
  */
__STATIC_INLINE uint32_t LL_ADC_GetReferenceVoltage(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->ANCTRL, ADC_ANCTRL_VREFP_SEL));
}

/**
  * @brief  Turn one or more channel pairs into differential inputs
  * @note   The result of a pair is stored
  *         in the even channel's data register, so the pair 0 / 1 lands in
  *         ADC_CHDAT0.
  * @note   ADC_CLKCTRL recommends a channel switch count of 0xE or 0xF
  *         with differential inputs; see @ref LL_ADC_SetChannelSwitchTime().
  * @note   Measured (2026-10-16, pair 12 / 13, VDDA reference): the result is
  *         offset binary, 2048 + (VINP - VINN) / VREF+ x 2048, so equal
  *         inputs read about 2048 and the full range is +-VREF+; the odd
  *         channel's register is not written.
  * @rmtoll ANCTRL       DIFF_IN0_EN   LL_ADC_EnableDifferentialInput\n
  *         ANCTRL       DIFF_IN2_EN   LL_ADC_EnableDifferentialInput\n
  *         ANCTRL       DIFF_IIN4_EN  LL_ADC_EnableDifferentialInput\n
  *         ANCTRL       DIFF_IN6_EN   LL_ADC_EnableDifferentialInput\n
  *         ANCTRL       DIFF_IN8_EN   LL_ADC_EnableDifferentialInput\n
  *         ANCTRL       DIFF_IN10_EN  LL_ADC_EnableDifferentialInput\n
  *         ANCTRL       DIFF_IN12_EN  LL_ADC_EnableDifferentialInput\n
  *         ANCTRL       DIFF_IN14_EN  LL_ADC_EnableDifferentialInput
  * @param  ADCx ADC Instance
  * @param  Pairs This parameter can be a combination of @ref ADC_LL_EC_DIFF_PAIR
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableDifferentialInput(ADC_TypeDef *ADCx, uint32_t Pairs)
{
  SET_BIT(ADCx->ANCTRL, Pairs);
}

/**
  * @brief  Turn one or more channel pairs back into single-ended inputs
  * @rmtoll ANCTRL       DIFF_IN0_EN   LL_ADC_DisableDifferentialInput\n
  *         ANCTRL       DIFF_IN14_EN  LL_ADC_DisableDifferentialInput
  * @param  ADCx ADC Instance
  * @param  Pairs This parameter can be a combination of @ref ADC_LL_EC_DIFF_PAIR
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableDifferentialInput(ADC_TypeDef *ADCx, uint32_t Pairs)
{
  CLEAR_BIT(ADCx->ANCTRL, Pairs);
}

/**
  * @brief  Check whether a channel pair is a differential input
  * @rmtoll ANCTRL       DIFF_IN0_EN   LL_ADC_IsEnabledDifferentialInput\n
  *         ANCTRL       DIFF_IN14_EN  LL_ADC_IsEnabledDifferentialInput
  * @param  ADCx ADC Instance
  * @param  Pairs This parameter can be one of @ref ADC_LL_EC_DIFF_PAIR
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledDifferentialInput(const ADC_TypeDef *ADCx, uint32_t Pairs)
{
  return ((READ_BIT(ADCx->ANCTRL, Pairs) == (Pairs)) ? 1UL : 0UL);
}

/**
  * @brief  Connect the matching operational amplifier as the converter's input buffer
  * @note   The OPAMP_EN bit of ADC1 connects OPA1 and that of
  *         ADC2 connects OPA2.
  * @note   Step 1 of the manual's OPA-buffered sampling flow requires the amplifier to be in unity-buffer
  *         mode with its positive input taken from the ADC multiplexer output
  *         before this bit is set; do that with the LL OPA driver's
  *         LL_OPA_SetInputPositive(..., LL_OPA_INPUT_POSITIVE_ADC_MUX). The
  *         flow sets this bit at step 12, one step before @ref LL_ADC_Enable().
  * @note   Measured 2026-10-16 (36 MHz, 32x averaging): the buffer adds 8 to
  *         11 LSB below a quarter of full scale, about 4 at mid scale and
  *         takes 0 to 1 off at the top; the conversion time is unchanged.
  * @rmtoll ANCTRL       OPAMP_EN      LL_ADC_EnableOPABuffer
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableOPABuffer(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->ANCTRL, ADC_ANCTRL_OPAMP_EN);
}

/**
  * @brief  Disconnect the operational amplifier from the converter input
  * @rmtoll ANCTRL       OPAMP_EN      LL_ADC_DisableOPABuffer
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableOPABuffer(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->ANCTRL, ADC_ANCTRL_OPAMP_EN);
}

/**
  * @brief  Check whether the operational amplifier is connected to the converter input
  * @rmtoll ANCTRL       OPAMP_EN      LL_ADC_IsEnabledOPABuffer
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledOPABuffer(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->ANCTRL, ADC_ANCTRL_OPAMP_EN) == (ADC_ANCTRL_OPAMP_EN)) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup ADC_LL_EF_DataHandling Result format, auto clear and averaging
  * @{
  */

/**
  * @brief  Choose whether results are stored as they are or complemented
  * @note   The bit affects both the channel data registers
  *         and the FIFO. The analog watchdog always compares the uncomplemented
  *         value, whatever this is set to.
  * @note   Measured (2026-10-16): the stored value is the 12-bit two's
  *         complement, (4096 - result) & 0xFFF (995 is stored as 3101), and
  *         the watchdog alarm follows the uncomplemented result.
  * @rmtoll DGCTRL       COMPLEMNT_EN  LL_ADC_SetDataFormat
  * @param  ADCx ADC Instance
  * @param  Format This parameter can be one of the following values:
  *         @arg @ref LL_ADC_DATA_FORMAT_DIRECT
  *         @arg @ref LL_ADC_DATA_FORMAT_COMPLEMENT
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetDataFormat(ADC_TypeDef *ADCx, uint32_t Format)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_COMPLEMNT_EN, Format);
}

/**
  * @brief  Get the stored result format
  * @rmtoll DGCTRL       COMPLEMNT_EN  LL_ADC_GetDataFormat
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_DATA_FORMAT_DIRECT
  *         @arg @ref LL_ADC_DATA_FORMAT_COMPLEMENT
  */
__STATIC_INLINE uint32_t LL_ADC_GetDataFormat(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_COMPLEMNT_EN));
}

/**
  * @brief  Make a read of a channel data register clear the data
  * @note   Every flow of the manual turns this
  *         on. The read then clears the data word and the DATA_VALID bit.
  *         With auto clear off a read clears neither, DATA_VALID included
  *         (measured 2026-10-16; the manual says the read always clears
  *         DATA_VALID), so DATA_VALID then only tells that a result arrived
  *         since the controller was enabled.
  * @note   It does not touch ADC_INTSTAT: the end-of-conversion flags are
  *         write-1-to-clear and are never cleared by reading data.
  * @rmtoll DGCTRL       DATA_R_CLR    LL_ADC_EnableDataAutoClear
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableDataAutoClear(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->DGCTRL, ADC_DGCTRL_DATA_R_CLR);
}

/**
  * @brief  Leave the data standing when a channel data register is read
  * @rmtoll DGCTRL       DATA_R_CLR    LL_ADC_DisableDataAutoClear
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableDataAutoClear(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->DGCTRL, ADC_DGCTRL_DATA_R_CLR);
}

/**
  * @brief  Check whether a read of a channel data register clears the data
  * @rmtoll DGCTRL       DATA_R_CLR    LL_ADC_IsEnabledDataAutoClear
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledDataAutoClear(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_DATA_R_CLR) == (ADC_DGCTRL_DATA_R_CLR)) ? 1UL : 0UL);
}

/**
  * @brief  Select the ADC_EOC edge on which the controller latches a result
  * @rmtoll DGCTRL       RD_EDGE       LL_ADC_SetReadEdge
  * @param  ADCx ADC Instance
  * @param  Edge This parameter can be one of the following values:
  *         @arg @ref LL_ADC_READ_EDGE_RISING
  *         @arg @ref LL_ADC_READ_EDGE_FALLING
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetReadEdge(ADC_TypeDef *ADCx, uint32_t Edge)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_RD_EDGE, Edge);
}

/**
  * @brief  Get the ADC_EOC edge on which the controller latches a result
  * @rmtoll DGCTRL       RD_EDGE       LL_ADC_GetReadEdge
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_READ_EDGE_RISING
  *         @arg @ref LL_ADC_READ_EDGE_FALLING
  */
__STATIC_INLINE uint32_t LL_ADC_GetReadEdge(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_RD_EDGE));
}

/**
  * @brief  Set how many conversions of one channel are averaged into its result
  * @note   Channels 0 to 9 sit in ADC_CHAVGCFG0 at
  *         three bits each and channels 10 to 16 in ADC_CHAVGCFG1. This is the
  *         only per-channel timing control the converter has - there is no
  *         per-channel sampling time.
  * @note   The watchdog compares the average, not the individual conversions
  *         (see the ADC_WDGCOND notes in the manual), and a channel occupies the converter for
  *         all of its conversions before the sequence moves on.
  * @rmtoll CHAVGCFG0    CH0_AVG_SEL   LL_ADC_SetChannelAveraging\n
  *         CHAVGCFG1    CH10_AVG_SEL  LL_ADC_SetChannelAveraging
  * @param  ADCx ADC Instance
  * @param  Channel This parameter can be one of @ref ADC_LL_EC_CHANNEL
  * @param  Averaging This parameter can be one of the following values:
  *         @arg @ref LL_ADC_AVERAGING_1
  *         @arg @ref LL_ADC_AVERAGING_2
  *         @arg @ref LL_ADC_AVERAGING_4
  *         @arg @ref LL_ADC_AVERAGING_8
  *         @arg @ref LL_ADC_AVERAGING_16
  *         @arg @ref LL_ADC_AVERAGING_32
  *         @arg @ref LL_ADC_AVERAGING_64
  *         @arg @ref LL_ADC_AVERAGING_128
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetChannelAveraging(ADC_TypeDef *ADCx, uint32_t Channel, uint32_t Averaging)
{
  if (Channel < ADC_CHAVGCFG1_FIRST_CHANNEL)
  {
    MODIFY_REG(ADCx->CHAVGCFG0,
               ADC_CHAVGCFG0_CH0_AVG_SEL << (Channel * ADC_CHANNEL_AVG_WIDTH),
               Averaging << (Channel * ADC_CHANNEL_AVG_WIDTH));
  }
  else
  {
    MODIFY_REG(ADCx->CHAVGCFG1,
               ADC_CHAVGCFG1_CH10_AVG_SEL
               << ((Channel - ADC_CHAVGCFG1_FIRST_CHANNEL) * ADC_CHANNEL_AVG_WIDTH),
               Averaging
               << ((Channel - ADC_CHAVGCFG1_FIRST_CHANNEL) * ADC_CHANNEL_AVG_WIDTH));
  }
}

/**
  * @brief  Get how many conversions of one channel are averaged into its result
  * @rmtoll CHAVGCFG0    CH0_AVG_SEL   LL_ADC_GetChannelAveraging\n
  *         CHAVGCFG1    CH10_AVG_SEL  LL_ADC_GetChannelAveraging
  * @param  ADCx ADC Instance
  * @param  Channel This parameter can be one of @ref ADC_LL_EC_CHANNEL
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_AVERAGING_1
  *         @arg @ref LL_ADC_AVERAGING_128
  */
__STATIC_INLINE uint32_t LL_ADC_GetChannelAveraging(const ADC_TypeDef *ADCx, uint32_t Channel)
{
  uint32_t value;

  if (Channel < ADC_CHAVGCFG1_FIRST_CHANNEL)
  {
    value = READ_BIT(ADCx->CHAVGCFG0,
                     ADC_CHAVGCFG0_CH0_AVG_SEL << (Channel * ADC_CHANNEL_AVG_WIDTH))
            >> (Channel * ADC_CHANNEL_AVG_WIDTH);
  }
  else
  {
    value = READ_BIT(ADCx->CHAVGCFG1,
                     ADC_CHAVGCFG1_CH10_AVG_SEL
                     << ((Channel - ADC_CHAVGCFG1_FIRST_CHANNEL) * ADC_CHANNEL_AVG_WIDTH))
            >> ((Channel - ADC_CHAVGCFG1_FIRST_CHANNEL) * ADC_CHANNEL_AVG_WIDTH);
  }

  return value;
}

/**
  * @}
  */

/** @defgroup ADC_LL_EF_REG_Configuration Regular group configuration
  * @{
  */

/**
  * @brief  Select the conversion mode of the regular sequence
  * @note   Single scan converts the sequence once per trigger,
  *         continuous scan repeats until @ref LL_ADC_StopConversion() and
  *         discontinuous scan converts SHORT_LENG + 1 positions per trigger,
  *         see @ref LL_ADC_REG_SetSequencerDiscontLength().
  * @note   In discontinuous scan EORC is set only when the last short
  *         sequence of the pass is done, not after every trigger (measured
  *         2026-10-16: five positions, two per trigger, EORC on the third
  *         trigger only). Wait for @ref LL_ADC_IsActiveFlag_IDLE() after an
  *         intermediate trigger.
  * @rmtoll DGCTRL       RGL_MOD       LL_ADC_REG_SetConversionMode
  * @param  ADCx ADC Instance
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_ADC_REG_CONV_NONE
  *         @arg @ref LL_ADC_REG_CONV_SINGLE
  *         @arg @ref LL_ADC_REG_CONV_CONTINUOUS
  *         @arg @ref LL_ADC_REG_CONV_DISCONTINUOUS
  * @retval None
  */
__STATIC_INLINE void LL_ADC_REG_SetConversionMode(ADC_TypeDef *ADCx, uint32_t Mode)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_RGL_MOD, Mode);
}

/**
  * @brief  Get the conversion mode of the regular sequence
  * @rmtoll DGCTRL       RGL_MOD       LL_ADC_REG_GetConversionMode
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_REG_CONV_NONE
  *         @arg @ref LL_ADC_REG_CONV_SINGLE
  *         @arg @ref LL_ADC_REG_CONV_CONTINUOUS
  *         @arg @ref LL_ADC_REG_CONV_DISCONTINUOUS
  */
__STATIC_INLINE uint32_t LL_ADC_REG_GetConversionMode(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_RGL_MOD));
}

/**
  * @brief  Set the number of positions in the regular sequence
  * @note   The register holds RGL_LENG and the sequence has RGL_LENG + 1
  *         positions, so this function takes the plain count
  *         and writes Length - 1.
  * @note   ADC_RGLCHCFG3 warns that a length above 20 is not rejected: every
  *         position past the twentieth converts channel 0 once.
  * @rmtoll RGLCHCFG3    RGL_LENG      LL_ADC_REG_SetSequencerLength
  * @param  ADCx ADC Instance
  * @param  Length This parameter must be a value between 1 and 20
  * @retval None
  */
__STATIC_INLINE void LL_ADC_REG_SetSequencerLength(ADC_TypeDef *ADCx, uint32_t Length)
{
  MODIFY_REG(ADCx->RGLCHCFG3, ADC_RGLCHCFG3_RGL_LENG,
             ((Length - 1UL) << ADC_RGLCHCFG3_RGL_LENG_Pos) & ADC_RGLCHCFG3_RGL_LENG_Msk);
}

/**
  * @brief  Get the number of positions in the regular sequence
  * @rmtoll RGLCHCFG3    RGL_LENG      LL_ADC_REG_GetSequencerLength
  * @param  ADCx ADC Instance
  * @retval A value between 1 and 32
  */
__STATIC_INLINE uint32_t LL_ADC_REG_GetSequencerLength(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->RGLCHCFG3, ADC_RGLCHCFG3_RGL_LENG) >> ADC_RGLCHCFG3_RGL_LENG_Pos) + 1UL);
}

/**
  * @brief  Set how many positions one trigger converts in discontinuous scan
  * @note   The register holds SHORT_LENG and the short sequence has
  *         SHORT_LENG + 1 positions, so this function takes
  *         the plain count and writes Length - 1.
  * @note   The last trigger of a pass converts whatever is
  *         left, which may be fewer positions, and the next one starts again at
  *         position 1. EORC is set by that last trigger only.
  * @rmtoll RGLCHCFG3    SHORT_LENG    LL_ADC_REG_SetSequencerDiscontLength
  * @param  ADCx ADC Instance
  * @param  Length This parameter must be a value between 1 and 8
  * @retval None
  */
__STATIC_INLINE void LL_ADC_REG_SetSequencerDiscontLength(ADC_TypeDef *ADCx, uint32_t Length)
{
  MODIFY_REG(ADCx->RGLCHCFG3, ADC_RGLCHCFG3_SHORT_LENG,
             ((Length - 1UL) << ADC_RGLCHCFG3_SHORT_LENG_Pos) & ADC_RGLCHCFG3_SHORT_LENG_Msk);
}

/**
  * @brief  Get how many positions one trigger converts in discontinuous scan
  * @rmtoll RGLCHCFG3    SHORT_LENG    LL_ADC_REG_GetSequencerDiscontLength
  * @param  ADCx ADC Instance
  * @retval A value between 1 and 8
  */
__STATIC_INLINE uint32_t LL_ADC_REG_GetSequencerDiscontLength(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->RGLCHCFG3, ADC_RGLCHCFG3_SHORT_LENG) >> ADC_RGLCHCFG3_SHORT_LENG_Pos) + 1UL);
}

/**
  * @brief  Select which channel one position of the regular sequence converts
  * @note   Twenty 5-bit selectors spread over
  *         ADC_RGLCHCFG0 to ADC_RGLCHCFG3, any position free to pick any
  *         channel and the same channel allowed in several positions.
  * @warning Only @ref LL_ADC_CHANNEL_0 to @ref LL_ADC_CHANNEL_15 may be used
  *         here. The manual lists the selector codes 0x10 to 0x1F as
  *         reserved; measured (2026-10-16), code 0x10 + k converts the pin of
  *         channel k into ADC_CHDAT16, so @ref LL_ADC_CHANNEL_16 here converts
  *         ADC_IN0 and does not reach VREF1P1V.
  * @rmtoll RGLCHCFG0    RGL_CH1_SEL   LL_ADC_REG_SetSequencerChannel\n
  *         RGLCHCFG1    RGL_CH7_SEL   LL_ADC_REG_SetSequencerChannel\n
  *         RGLCHCFG2    RGL_CH13_SEL  LL_ADC_REG_SetSequencerChannel\n
  *         RGLCHCFG3    RGL_CH19_SEL  LL_ADC_REG_SetSequencerChannel
  * @param  ADCx ADC Instance
  * @param  Rank This parameter can be one of @ref ADC_LL_EC_REG_RANK
  * @param  Channel This parameter can be one of @ref ADC_LL_EC_CHANNEL between
  *         @ref LL_ADC_CHANNEL_0 and @ref LL_ADC_CHANNEL_15
  * @retval None
  */
__STATIC_INLINE void LL_ADC_REG_SetSequencerChannel(ADC_TypeDef *ADCx, uint32_t Rank, uint32_t Channel)
{
  MODIFY_REG(__LL_ADC_RGLCHCFG(ADCx, Rank),
             ADC_RGLCHCFG0_RGL_CH1_SEL_Msk << (Rank & ADC_RANK_POS_Msk),
             Channel << (Rank & ADC_RANK_POS_Msk));
}

/**
  * @brief  Get which channel one position of the regular sequence converts
  * @rmtoll RGLCHCFG0    RGL_CH1_SEL   LL_ADC_REG_GetSequencerChannel\n
  *         RGLCHCFG1    RGL_CH7_SEL   LL_ADC_REG_GetSequencerChannel\n
  *         RGLCHCFG2    RGL_CH13_SEL  LL_ADC_REG_GetSequencerChannel\n
  *         RGLCHCFG3    RGL_CH19_SEL  LL_ADC_REG_GetSequencerChannel
  * @param  ADCx ADC Instance
  * @param  Rank This parameter can be one of @ref ADC_LL_EC_REG_RANK
  * @retval Returned value can be one of @ref ADC_LL_EC_CHANNEL
  */
__STATIC_INLINE uint32_t LL_ADC_REG_GetSequencerChannel(const ADC_TypeDef *ADCx, uint32_t Rank)
{
  return (READ_BIT(__LL_ADC_RGLCHCFG_RO(ADCx, Rank),
                   ADC_RGLCHCFG0_RGL_CH1_SEL_Msk << (Rank & ADC_RANK_POS_Msk))
          >> (Rank & ADC_RANK_POS_Msk));
}

/**
  * @brief  Select the hardware event that starts the regular sequence
  * @note   The trigger only acts once an edge is selected with
  *         @ref LL_ADC_REG_SetTriggerEdge(); with
  *         @ref LL_ADC_REG_TRIG_EDGE_NONE this field is ignored and only
  *         @ref LL_ADC_REG_StartConversion() starts a conversion.
  * @note   @ref LL_ADC_REG_TRIG_EXT_PORT11 is a second multiplexer, not a pin:
  *         pick what drives it with LL_SYSCFG_SetADCRegularTrigger() from the
  *         LL system driver (EXTI11, EXTI10, EXTI6, LPTIM1_OUT or LPTIM2_OUT).
  * @rmtoll DGCTRL       RGL_TRIG_SEL  LL_ADC_REG_SetTriggerSource
  * @param  ADCx ADC Instance
  * @param  TriggerSource This parameter can be one of @ref ADC_LL_EC_REG_TRIG_SOURCE
  * @retval None
  */
__STATIC_INLINE void LL_ADC_REG_SetTriggerSource(ADC_TypeDef *ADCx, uint32_t TriggerSource)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_RGL_TRIG_SEL, TriggerSource);
}

/**
  * @brief  Get the hardware event that starts the regular sequence
  * @rmtoll DGCTRL       RGL_TRIG_SEL  LL_ADC_REG_GetTriggerSource
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of @ref ADC_LL_EC_REG_TRIG_SOURCE
  */
__STATIC_INLINE uint32_t LL_ADC_REG_GetTriggerSource(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_RGL_TRIG_SEL));
}

/**
  * @brief  Select the edge of the regular trigger
  * @rmtoll DGCTRL       RGL_TRIG_EDG  LL_ADC_REG_SetTriggerEdge
  * @param  ADCx ADC Instance
  * @param  Edge This parameter can be one of the following values:
  *         @arg @ref LL_ADC_REG_TRIG_EDGE_NONE
  *         @arg @ref LL_ADC_REG_TRIG_EDGE_RISING
  *         @arg @ref LL_ADC_REG_TRIG_EDGE_FALLING
  *         @arg @ref LL_ADC_REG_TRIG_EDGE_BOTH
  * @retval None
  */
__STATIC_INLINE void LL_ADC_REG_SetTriggerEdge(ADC_TypeDef *ADCx, uint32_t Edge)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_RGL_TRIG_EDG, Edge);
}

/**
  * @brief  Get the edge of the regular trigger
  * @rmtoll DGCTRL       RGL_TRIG_EDG  LL_ADC_REG_GetTriggerEdge
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_REG_TRIG_EDGE_NONE
  *         @arg @ref LL_ADC_REG_TRIG_EDGE_RISING
  *         @arg @ref LL_ADC_REG_TRIG_EDGE_FALLING
  *         @arg @ref LL_ADC_REG_TRIG_EDGE_BOTH
  */
__STATIC_INLINE uint32_t LL_ADC_REG_GetTriggerEdge(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_RGL_TRIG_EDG));
}

/**
  * @brief  Select where the regular sequence resumes after an injected interruption
  * @note   Either way the converter needs 16 ADCCLK cycles
  *         with no ADC_SOC before regular conversion resumes.
  * @rmtoll DGCTRL       RGL_RCV_SEL   LL_ADC_REG_SetResumeMode
  * @param  ADCx ADC Instance
  * @param  ResumeMode This parameter can be one of the following values:
  *         @arg @ref LL_ADC_REG_RESUME_INTERRUPTED
  *         @arg @ref LL_ADC_REG_RESUME_FIRST
  * @retval None
  */
__STATIC_INLINE void LL_ADC_REG_SetResumeMode(ADC_TypeDef *ADCx, uint32_t ResumeMode)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_RGL_RCV_SEL, ResumeMode);
}

/**
  * @brief  Get where the regular sequence resumes after an injected interruption
  * @rmtoll DGCTRL       RGL_RCV_SEL   LL_ADC_REG_GetResumeMode
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_REG_RESUME_INTERRUPTED
  *         @arg @ref LL_ADC_REG_RESUME_FIRST
  */
__STATIC_INLINE uint32_t LL_ADC_REG_GetResumeMode(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_RGL_RCV_SEL));
}

/**
  * @brief  Select how the two converters cooperate on the regular sequence
  * @note   In either dual mode both converters take ADC1's
  *         trigger and ADC1's ADCCLK, and ADC2's own clock selection and
  *         divider stop working. Set the same value on both converters.
  * @note   Dual modes need a clock division factor of at least 2
  *         (ClockDivider / PCLK_DIV at least 1),
  *         except delayed continuous regular scan without an injected sequence.
  * @rmtoll DGCTRL       DUAL_RGL_MOD  LL_ADC_REG_SetDualMode
  * @param  ADCx ADC Instance
  * @param  DualMode This parameter can be one of the following values:
  *         @arg @ref LL_ADC_REG_DUAL_INDEPENDENT
  *         @arg @ref LL_ADC_REG_DUAL_SYNCHRONOUS
  *         @arg @ref LL_ADC_REG_DUAL_DELAYED
  * @retval None
  */
__STATIC_INLINE void LL_ADC_REG_SetDualMode(ADC_TypeDef *ADCx, uint32_t DualMode)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_DUAL_RGL_MOD, DualMode);
}

/**
  * @brief  Get how the two converters cooperate on the regular sequence
  * @note   A raw encoding of 3 also means independent and does not compare
  *         equal to @ref LL_ADC_REG_DUAL_INDEPENDENT.
  * @rmtoll DGCTRL       DUAL_RGL_MOD  LL_ADC_REG_GetDualMode
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_REG_DUAL_INDEPENDENT
  *         @arg @ref LL_ADC_REG_DUAL_SYNCHRONOUS
  *         @arg @ref LL_ADC_REG_DUAL_DELAYED
  */
__STATIC_INLINE uint32_t LL_ADC_REG_GetDualMode(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_DUAL_RGL_MOD));
}

/**
  * @}
  */

/** @defgroup ADC_LL_EF_INJ_Configuration Injected group configuration
  * @{
  */

/**
  * @brief  Select the conversion mode of the injected sequence
  * @note   Single-trigger scan is the only mode the injected
  *         group has. The injected group always outranks the regular one, but a
  *         new injected trigger cannot interrupt an injected sequence in
  *         progress.
  * @rmtoll DGCTRL       INJ_MOD       LL_ADC_INJ_SetConversionMode
  * @param  ADCx ADC Instance
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_ADC_INJ_CONV_NONE
  *         @arg @ref LL_ADC_INJ_CONV_SINGLE
  * @retval None
  */
__STATIC_INLINE void LL_ADC_INJ_SetConversionMode(ADC_TypeDef *ADCx, uint32_t Mode)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_INJ_MOD, Mode);
}

/**
  * @brief  Get the conversion mode of the injected sequence
  * @rmtoll DGCTRL       INJ_MOD       LL_ADC_INJ_GetConversionMode
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_INJ_CONV_NONE
  *         @arg @ref LL_ADC_INJ_CONV_SINGLE
  */
__STATIC_INLINE uint32_t LL_ADC_INJ_GetConversionMode(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_INJ_MOD));
}

/**
  * @brief  Set the number of positions in the injected sequence
  * @note   The register holds INJ_LENG and the sequence has INJ_LENG + 1
  *         positions, so this function takes the plain
  *         count and writes Length - 1.
  * @rmtoll INJCHCFG     INJ_LENG      LL_ADC_INJ_SetSequencerLength
  * @param  ADCx ADC Instance
  * @param  Length This parameter must be a value between 1 and 4
  * @retval None
  */
__STATIC_INLINE void LL_ADC_INJ_SetSequencerLength(ADC_TypeDef *ADCx, uint32_t Length)
{
  MODIFY_REG(ADCx->INJCHCFG, ADC_INJCHCFG_INJ_LENG,
             ((Length - 1UL) << ADC_INJCHCFG_INJ_LENG_Pos) & ADC_INJCHCFG_INJ_LENG_Msk);
}

/**
  * @brief  Get the number of positions in the injected sequence
  * @rmtoll INJCHCFG     INJ_LENG      LL_ADC_INJ_GetSequencerLength
  * @param  ADCx ADC Instance
  * @retval A value between 1 and 4
  */
__STATIC_INLINE uint32_t LL_ADC_INJ_GetSequencerLength(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INJCHCFG, ADC_INJCHCFG_INJ_LENG) >> ADC_INJCHCFG_INJ_LENG_Pos) + 1UL);
}

/**
  * @brief  Select which channel one position of the injected sequence converts
  * @note   Four 5-bit selectors in one register, any
  *         position free to pick any channel.
  * @note   There is no injected offset register on this converter: the result
  *         lands in the channel's own ADC_CHDATn with nothing subtracted.
  * @warning Only @ref LL_ADC_CHANNEL_0 to @ref LL_ADC_CHANNEL_15 may be used
  *         here; the codes 0x10 to 0x1F are reserved in the manual (measured
  *         on regular positions: 0x10 + k converts the pin of channel k into
  *         ADC_CHDAT16).
  * @rmtoll INJCHCFG     INJ_CH1_SEL   LL_ADC_INJ_SetSequencerChannel
  * @param  ADCx ADC Instance
  * @param  Rank This parameter can be one of @ref ADC_LL_EC_INJ_RANK
  * @param  Channel This parameter can be one of @ref ADC_LL_EC_CHANNEL between
  *         @ref LL_ADC_CHANNEL_0 and @ref LL_ADC_CHANNEL_15
  * @retval None
  */
__STATIC_INLINE void LL_ADC_INJ_SetSequencerChannel(ADC_TypeDef *ADCx, uint32_t Rank, uint32_t Channel)
{
  MODIFY_REG(ADCx->INJCHCFG, ADC_INJCHCFG_INJ_CH1_SEL_Msk << Rank, Channel << Rank);
}

/**
  * @brief  Get which channel one position of the injected sequence converts
  * @rmtoll INJCHCFG     INJ_CH1_SEL   LL_ADC_INJ_GetSequencerChannel
  * @param  ADCx ADC Instance
  * @param  Rank This parameter can be one of @ref ADC_LL_EC_INJ_RANK
  * @retval Returned value can be one of @ref ADC_LL_EC_CHANNEL
  */
__STATIC_INLINE uint32_t LL_ADC_INJ_GetSequencerChannel(const ADC_TypeDef *ADCx, uint32_t Rank)
{
  return (READ_BIT(ADCx->INJCHCFG, ADC_INJCHCFG_INJ_CH1_SEL_Msk << Rank) >> Rank);
}

/**
  * @brief  Select the hardware event that starts the injected sequence
  * @note   @ref LL_ADC_INJ_TRIG_EXT_PORT15 is a second multiplexer: pick what
  *         drives it with LL_SYSCFG_SetADCInjectedTrigger() from the LL system
  *         driver (EXTI15, EXTI9, EXTI5, LPTIM1_OUT or LPTIM2_OUT).
  * @rmtoll DGCTRL       INJ_TRIG_SEL  LL_ADC_INJ_SetTriggerSource
  * @param  ADCx ADC Instance
  * @param  TriggerSource This parameter can be one of @ref ADC_LL_EC_INJ_TRIG_SOURCE
  * @retval None
  */
__STATIC_INLINE void LL_ADC_INJ_SetTriggerSource(ADC_TypeDef *ADCx, uint32_t TriggerSource)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_INJ_TRIG_SEL, TriggerSource);
}

/**
  * @brief  Get the hardware event that starts the injected sequence
  * @rmtoll DGCTRL       INJ_TRIG_SEL  LL_ADC_INJ_GetTriggerSource
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of @ref ADC_LL_EC_INJ_TRIG_SOURCE
  */
__STATIC_INLINE uint32_t LL_ADC_INJ_GetTriggerSource(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_INJ_TRIG_SEL));
}

/**
  * @brief  Select the edge of the injected trigger
  * @rmtoll DGCTRL       INJ_TRIG_EDG  LL_ADC_INJ_SetTriggerEdge
  * @param  ADCx ADC Instance
  * @param  Edge This parameter can be one of the following values:
  *         @arg @ref LL_ADC_INJ_TRIG_EDGE_NONE
  *         @arg @ref LL_ADC_INJ_TRIG_EDGE_RISING
  *         @arg @ref LL_ADC_INJ_TRIG_EDGE_FALLING
  *         @arg @ref LL_ADC_INJ_TRIG_EDGE_BOTH
  * @retval None
  */
__STATIC_INLINE void LL_ADC_INJ_SetTriggerEdge(ADC_TypeDef *ADCx, uint32_t Edge)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_INJ_TRIG_EDG, Edge);
}

/**
  * @brief  Get the edge of the injected trigger
  * @rmtoll DGCTRL       INJ_TRIG_EDG  LL_ADC_INJ_GetTriggerEdge
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_INJ_TRIG_EDGE_NONE
  *         @arg @ref LL_ADC_INJ_TRIG_EDGE_RISING
  *         @arg @ref LL_ADC_INJ_TRIG_EDGE_FALLING
  *         @arg @ref LL_ADC_INJ_TRIG_EDGE_BOTH
  */
__STATIC_INLINE uint32_t LL_ADC_INJ_GetTriggerEdge(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_INJ_TRIG_EDG));
}

/**
  * @brief  Select how the two converters cooperate on the injected sequence
  * @note   In either dual mode both converters take ADC1's
  *         injected trigger and ADC1's ADCCLK. Parallel scan lets both convert
  *         and synchronises only the end; alternate scan gives the odd triggers
  *         to ADC1 and the even ones to ADC2, and ignores a trigger that
  *         arrives before the previous converter has finished.
  * @rmtoll DGCTRL       DUAL_INJ_MOD  LL_ADC_INJ_SetDualMode
  * @param  ADCx ADC Instance
  * @param  DualMode This parameter can be one of the following values:
  *         @arg @ref LL_ADC_INJ_DUAL_INDEPENDENT
  *         @arg @ref LL_ADC_INJ_DUAL_PARALLEL
  *         @arg @ref LL_ADC_INJ_DUAL_ALTERNATE
  * @retval None
  */
__STATIC_INLINE void LL_ADC_INJ_SetDualMode(ADC_TypeDef *ADCx, uint32_t DualMode)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_DUAL_INJ_MOD, DualMode);
}

/**
  * @brief  Get how the two converters cooperate on the injected sequence
  * @note   A raw encoding of 3 also means independent and does not compare
  *         equal to @ref LL_ADC_INJ_DUAL_INDEPENDENT.
  * @rmtoll DGCTRL       DUAL_INJ_MOD  LL_ADC_INJ_GetDualMode
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_INJ_DUAL_INDEPENDENT
  *         @arg @ref LL_ADC_INJ_DUAL_PARALLEL
  *         @arg @ref LL_ADC_INJ_DUAL_ALTERNATE
  */
__STATIC_INLINE uint32_t LL_ADC_INJ_GetDualMode(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_DUAL_INJ_MOD));
}

/**
  * @}
  */

/** @defgroup ADC_LL_EF_Watchdog Analog watchdog
  * @{
  */

/**
  * @brief  Let the watchdog compare the results of one or more channels
  * @note   One enable bit per external channel; the
  *         seventeenth data slot has none.
  * @note   With averaging on, the watchdog compares
  *         the average, not the individual conversions.
  * @rmtoll WDGEN        WDG_EN_0      LL_ADC_EnableChannelWatchdog\n
  *         WDGEN        WDG_EN_15     LL_ADC_EnableChannelWatchdog
  * @param  ADCx ADC Instance
  * @param  ChannelMask This parameter can be a combination of @ref ADC_LL_EC_WDG_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableChannelWatchdog(ADC_TypeDef *ADCx, uint32_t ChannelMask)
{
  SET_BIT(ADCx->WDGEN, ChannelMask);
}

/**
  * @brief  Stop the watchdog comparing the results of one or more channels
  * @rmtoll WDGEN        WDG_EN_0      LL_ADC_DisableChannelWatchdog\n
  *         WDGEN        WDG_EN_15     LL_ADC_DisableChannelWatchdog
  * @param  ADCx ADC Instance
  * @param  ChannelMask This parameter can be a combination of @ref ADC_LL_EC_WDG_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableChannelWatchdog(ADC_TypeDef *ADCx, uint32_t ChannelMask)
{
  CLEAR_BIT(ADCx->WDGEN, ChannelMask);
}

/**
  * @brief  Check whether the watchdog compares the results of a channel
  * @rmtoll WDGEN        WDG_EN_0      LL_ADC_IsEnabledChannelWatchdog\n
  *         WDGEN        WDG_EN_15     LL_ADC_IsEnabledChannelWatchdog
  * @param  ADCx ADC Instance
  * @param  ChannelMask This parameter can be one of @ref ADC_LL_EC_WDG_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledChannelWatchdog(const ADC_TypeDef *ADCx, uint32_t ChannelMask)
{
  return ((READ_BIT(ADCx->WDGEN, ChannelMask) == (ChannelMask)) ? 1UL : 0UL);
}

/**
  * @brief  Replace the whole set of channels the watchdog compares
  * @rmtoll WDGEN        WDG_EN_0      LL_ADC_SetWatchdogChannels
  * @param  ADCx ADC Instance
  * @param  ChannelMask This parameter can be a combination of @ref ADC_LL_EC_WDG_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetWatchdogChannels(ADC_TypeDef *ADCx, uint32_t ChannelMask)
{
  WRITE_REG(ADCx->WDGEN, ChannelMask);
}

/**
  * @brief  Get the set of channels the watchdog compares
  * @rmtoll WDGEN        WDG_EN_0      LL_ADC_GetWatchdogChannels
  * @param  ADCx ADC Instance
  * @retval A combination of @ref ADC_LL_EC_WDG_CHANNEL
  */
__STATIC_INLINE uint32_t LL_ADC_GetWatchdogChannels(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->WDGEN, LL_ADC_WDG_CHANNEL_ALL));
}

/**
  * @brief  Write both watchdog thresholds and the comparison condition in one go
  * @note   The two thresholds are 12-bit and are compared
  *         against the uncomplemented result, whatever
  *         @ref LL_ADC_SetDataFormat() says. The reset value, a high threshold
  *         of 0xFFF with a low threshold of 0 and the "outside" condition,
  *         never alarms.
  * @note   Changing this register while the converter runs is allowed, but only
  *         in the window where @ref LL_ADC_IsActiveFlag_WDGCMPLT() reads 1
  *         (see the ADC_WDGCOND notes in the manual), and the write itself clears
  *         that flag. Outside that window the comparison result can be wrong.
  * @rmtoll WDGCOND      H_THRESHOLD   LL_ADC_ConfigWatchdogThresholds\n
  *         WDGCOND      L_THRESHOLD   LL_ADC_ConfigWatchdogThresholds\n
  *         WDGCOND      CONDITION     LL_ADC_ConfigWatchdogThresholds
  * @param  ADCx ADC Instance
  * @param  HighThreshold This parameter must be a value between 0 and 0xFFF
  * @param  LowThreshold This parameter must be a value between 0 and 0xFFF
  * @param  Condition This parameter can be one of the following values:
  *         @arg @ref LL_ADC_WDG_CONDITION_OUTSIDE
  *         @arg @ref LL_ADC_WDG_CONDITION_INSIDE
  * @retval None
  */
__STATIC_INLINE void LL_ADC_ConfigWatchdogThresholds(ADC_TypeDef *ADCx, uint32_t HighThreshold,
                                                    uint32_t LowThreshold, uint32_t Condition)
{
  WRITE_REG(ADCx->WDGCOND,
            ((HighThreshold << ADC_WDGCOND_H_THRESHOLD_Pos) & ADC_WDGCOND_H_THRESHOLD_Msk)
            | ((LowThreshold << ADC_WDGCOND_L_THRESHOLD_Pos) & ADC_WDGCOND_L_THRESHOLD_Msk)
            | Condition);
}

/**
  * @brief  Set the watchdog high threshold
  * @rmtoll WDGCOND      H_THRESHOLD   LL_ADC_SetWatchdogHighThreshold
  * @param  ADCx ADC Instance
  * @param  Threshold This parameter must be a value between 0 and 0xFFF
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetWatchdogHighThreshold(ADC_TypeDef *ADCx, uint32_t Threshold)
{
  MODIFY_REG(ADCx->WDGCOND, ADC_WDGCOND_H_THRESHOLD,
             (Threshold << ADC_WDGCOND_H_THRESHOLD_Pos) & ADC_WDGCOND_H_THRESHOLD_Msk);
}

/**
  * @brief  Get the watchdog high threshold
  * @rmtoll WDGCOND      H_THRESHOLD   LL_ADC_GetWatchdogHighThreshold
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 0xFFF
  */
__STATIC_INLINE uint32_t LL_ADC_GetWatchdogHighThreshold(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->WDGCOND, ADC_WDGCOND_H_THRESHOLD) >> ADC_WDGCOND_H_THRESHOLD_Pos);
}

/**
  * @brief  Set the watchdog low threshold
  * @rmtoll WDGCOND      L_THRESHOLD   LL_ADC_SetWatchdogLowThreshold
  * @param  ADCx ADC Instance
  * @param  Threshold This parameter must be a value between 0 and 0xFFF
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetWatchdogLowThreshold(ADC_TypeDef *ADCx, uint32_t Threshold)
{
  MODIFY_REG(ADCx->WDGCOND, ADC_WDGCOND_L_THRESHOLD,
             (Threshold << ADC_WDGCOND_L_THRESHOLD_Pos) & ADC_WDGCOND_L_THRESHOLD_Msk);
}

/**
  * @brief  Get the watchdog low threshold
  * @rmtoll WDGCOND      L_THRESHOLD   LL_ADC_GetWatchdogLowThreshold
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 0xFFF
  */
__STATIC_INLINE uint32_t LL_ADC_GetWatchdogLowThreshold(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->WDGCOND, ADC_WDGCOND_L_THRESHOLD) >> ADC_WDGCOND_L_THRESHOLD_Pos);
}

/**
  * @brief  Select whether the watchdog alarms outside or inside the window
  * @rmtoll WDGCOND      CONDITION     LL_ADC_SetWatchdogCondition
  * @param  ADCx ADC Instance
  * @param  Condition This parameter can be one of the following values:
  *         @arg @ref LL_ADC_WDG_CONDITION_OUTSIDE
  *         @arg @ref LL_ADC_WDG_CONDITION_INSIDE
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetWatchdogCondition(ADC_TypeDef *ADCx, uint32_t Condition)
{
  MODIFY_REG(ADCx->WDGCOND, ADC_WDGCOND_CONDITION, Condition);
}

/**
  * @brief  Get whether the watchdog alarms outside or inside the window
  * @rmtoll WDGCOND      CONDITION     LL_ADC_GetWatchdogCondition
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_WDG_CONDITION_OUTSIDE
  *         @arg @ref LL_ADC_WDG_CONDITION_INSIDE
  */
__STATIC_INLINE uint32_t LL_ADC_GetWatchdogCondition(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->WDGCOND, ADC_WDGCOND_CONDITION));
}

/**
  * @}
  */

/** @defgroup ADC_LL_EF_FIFO_DMA Receive FIFO and DMA
  * @{
  */

/**
  * @brief  Enable the 32-entry receive FIFO
  * @note   One entry is a 4-bit channel number in bits 15:12
  *         and a 12-bit result in bits 11:0. Regular and injected results share
  *         the FIFO, so the channel number is the only way to tell them apart.
  * @rmtoll DGCTRL       FIFO_EN       LL_ADC_EnableFIFO
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableFIFO(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->DGCTRL, ADC_DGCTRL_FIFO_EN);
}

/**
  * @brief  Disable the receive FIFO, which also empties it
  * @note   This bit, not ADCC_EN, is what clears the FIFO (measured
  *         2026-10-16: entries survive ADCC_EN 0 -> 1, FIFO_EN 0 -> 1 empties it).
  * @rmtoll DGCTRL       FIFO_EN       LL_ADC_DisableFIFO
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableFIFO(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->DGCTRL, ADC_DGCTRL_FIFO_EN);
}

/**
  * @brief  Check whether the receive FIFO is enabled
  * @rmtoll DGCTRL       FIFO_EN       LL_ADC_IsEnabledFIFO
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledFIFO(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_FIFO_EN) == (ADC_DGCTRL_FIFO_EN)) ? 1UL : 0UL);
}

/**
  * @brief  Set the FIFO fill level that raises FIFO_AVL and a DMA request
  * @rmtoll DGCTRL       WATERMARK     LL_ADC_SetFIFOWatermark
  * @param  ADCx ADC Instance
  * @param  Watermark This parameter can be one of the following values:
  *         @arg @ref LL_ADC_FIFO_WATERMARK_1
  *         @arg @ref LL_ADC_FIFO_WATERMARK_4
  *         @arg @ref LL_ADC_FIFO_WATERMARK_8
  *         @arg @ref LL_ADC_FIFO_WATERMARK_16
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetFIFOWatermark(ADC_TypeDef *ADCx, uint32_t Watermark)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_WATERMARK, Watermark);
}

/**
  * @brief  Get the FIFO fill level that raises FIFO_AVL and a DMA request
  * @rmtoll DGCTRL       WATERMARK     LL_ADC_GetFIFOWatermark
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_FIFO_WATERMARK_1
  *         @arg @ref LL_ADC_FIFO_WATERMARK_4
  *         @arg @ref LL_ADC_FIFO_WATERMARK_8
  *         @arg @ref LL_ADC_FIFO_WATERMARK_16
  */
__STATIC_INLINE uint32_t LL_ADC_GetFIFOWatermark(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_WATERMARK));
}

/**
  * @brief  Select the DMA request mode
  * @note   Mode 1 requests when the FIFO reaches the
  *         watermark and the DMA reads ADC_FIFO_OUT; mode 2 requests once per
  *         conversion of this converter and the DMA reads a channel data
  *         register or ADC_DUALDAT. Encodings 0 and 3 both disable DMA.
  * @note   Mode 1 needs @ref LL_ADC_EnableFIFO().
  * @note   The DMA side sits on DMA2: handshake number 0 or 4 for ADC1 and 2 or
  *         3 for ADC2 (the handshake table is reproduced in the LL DMA driver).
  *         Set the channel up with LL_DMA_SetSourcePeriphRequest() and a
  *         peripheral-to-memory direction.
  * @rmtoll DGCTRL       DMA_MOD       LL_ADC_SetDMATransfer
  * @param  ADCx ADC Instance
  * @param  DMATransfer This parameter can be one of the following values:
  *         @arg @ref LL_ADC_DMA_TRANSFER_NONE
  *         @arg @ref LL_ADC_DMA_TRANSFER_FIFO
  *         @arg @ref LL_ADC_DMA_TRANSFER_DIRECT
  * @retval None
  */
__STATIC_INLINE void LL_ADC_SetDMATransfer(ADC_TypeDef *ADCx, uint32_t DMATransfer)
{
  MODIFY_REG(ADCx->DGCTRL, ADC_DGCTRL_DMA_MOD, DMATransfer);
}

/**
  * @brief  Get the DMA request mode
  * @note   A raw encoding of 3 also disables DMA and does not compare equal to
  *         @ref LL_ADC_DMA_TRANSFER_NONE.
  * @rmtoll DGCTRL       DMA_MOD       LL_ADC_GetDMATransfer
  * @param  ADCx ADC Instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_ADC_DMA_TRANSFER_NONE
  *         @arg @ref LL_ADC_DMA_TRANSFER_FIFO
  *         @arg @ref LL_ADC_DMA_TRANSFER_DIRECT
  */
__STATIC_INLINE uint32_t LL_ADC_GetDMATransfer(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_BIT(ADCx->DGCTRL, ADC_DGCTRL_DMA_MOD));
}

/**
  * @brief  Get the address a DMA reads conversion results from
  * @note   Computed with pointer arithmetic on uint8_t, so no pointer is ever
  *         cast to an integer type wider than it.
  * @note   ADC_FIFO_OUT goes with @ref LL_ADC_DMA_TRANSFER_FIFO and carries the
  *         channel number in bits 15:12. ADC_DUALDAT goes with
  *         @ref LL_ADC_DMA_TRANSFER_DIRECT in a dual mode and carries both
  *         converters' last result and channel number in one word; see
  *         @ref LL_ADC_DMA_GetChannelDataRegAddr() for the single-converter
  *         case.
  * @rmtoll FIFO_OUT     FIFO_OUT      LL_ADC_DMA_GetRegAddr\n
  *         DUALDAT      ADC1_DATA     LL_ADC_DMA_GetRegAddr
  * @param  ADCx ADC Instance
  * @param  Register This parameter can be one of the following values:
  *         @arg @ref LL_ADC_DMA_REG_FIFO_DATA
  *         @arg @ref LL_ADC_DMA_REG_DUAL_DATA
  * @retval Address of the selected register
  */
__STATIC_INLINE uint32_t LL_ADC_DMA_GetRegAddr(ADC_TypeDef *ADCx, uint32_t Register)
{
  return (uint32_t)(uintptr_t)((uint8_t *)ADCx + Register);
}

/**
  * @brief  Get the address of one channel's data register, for a DMA in mode 2
  * @note   Computed with pointer arithmetic on uint8_t. Channel 16 works here
  *         even though the device header leaves ADC_CHDAT16 at offset 0x68
  *         unnamed.
  * @rmtoll CHDAT0       CH_DATA       LL_ADC_DMA_GetChannelDataRegAddr
  * @param  ADCx ADC Instance
  * @param  Channel This parameter can be one of @ref ADC_LL_EC_CHANNEL
  * @retval Address of the selected channel data register
  */
__STATIC_INLINE uint32_t LL_ADC_DMA_GetChannelDataRegAddr(ADC_TypeDef *ADCx, uint32_t Channel)
{
  return (uint32_t)(uintptr_t)((uint8_t *)ADCx + ADC_CHDAT0_OFFSET + (Channel * 4U));
}

/**
  * @}
  */

/** @defgroup ADC_LL_EF_DataAccess Reading conversion results
  * @{
  */

/**
  * @brief  Read the 12-bit result held in one channel's data register
  * @note   The result is always right aligned in bits 11:0;
  *         there is no alignment selector. With
  *         @ref LL_ADC_EnableDataAutoClear() the read also clears the data and
  *         that channel's DATA_VALID bit; without it the read clears neither
  *         (measured 2026-10-16).
  * @note   Reading this register does NOT clear ADC_INTSTAT.EORC or EOIC. Those
  *         are write-1-to-clear; call
  *         @ref LL_ADC_ClearFlag_EORC() or @ref LL_ADC_ClearFlag_EOIC().
  * @note   A differential pair stores its result in the even channel's
  *         register, so read @ref LL_ADC_CHANNEL_0 for the pair 0 / 1.
  * @note   To get DATA_VALID as well, do not call
  *         @ref LL_ADC_IsActiveFlag_DATAVALID() first: that read clears the
  *         flag and, with auto clear, the data. Use
  *         @ref LL_ADC_ReadChannelDataRegister() instead.
  * @rmtoll CHDAT0       CH_DATA       LL_ADC_ReadConversionData12
  * @param  ADCx ADC Instance
  * @param  Channel This parameter can be one of @ref ADC_LL_EC_CHANNEL
  * @retval A value between 0 and 0xFFF
  */
__STATIC_INLINE uint32_t LL_ADC_ReadConversionData12(const ADC_TypeDef *ADCx, uint32_t Channel)
{
  return (uint32_t)(READ_BIT(__LL_ADC_CHDAT_RO(ADCx, Channel), ADC_CHDAT0_CH_DATA));
}

/**
  * @brief  Check whether one channel's data register holds a valid result
  * @note   The hardware sets DATA_VALID when it stores a result. It clears it
  *         when ADCC_EN goes to 0 (the data stay) and, only with
  *         @ref LL_ADC_EnableDataAutoClear(), when the register is read
  *         (measured 2026-10-16; the manual says every read clears it).
  * @warning This function READS ADC_CHDATn. With
  *         @ref LL_ADC_EnableDataAutoClear() in force, as in every example,
  *         that read clears the flag and the data.
  *         Calling it and then @ref LL_ADC_ReadConversionData12() returns 0
  *         (measured 2026-10-16). Use it only when the result is not needed,
  *         or read the flag and the data together with
  *         @ref LL_ADC_ReadChannelDataRegister().
  * @rmtoll CHDAT0       DATA_VALID    LL_ADC_IsActiveFlag_DATAVALID
  * @param  ADCx ADC Instance
  * @param  Channel This parameter can be one of @ref ADC_LL_EC_CHANNEL
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_DATAVALID(const ADC_TypeDef *ADCx, uint32_t Channel)
{
  return ((READ_BIT(__LL_ADC_CHDAT_RO(ADCx, Channel), ADC_CHDAT0_DATA_VALID)
           == (ADC_CHDAT0_DATA_VALID)) ? 1UL : 0UL);
}

/**
  * @brief  Read one channel's whole data register: DATA_VALID and the result
  *         from a single read
  * @note   Bit 16 (ADC_CHDAT0_DATA_VALID) is the data-valid flag and bits 11:0
  *         (ADC_CHDAT0_CH_DATA) the result, the same layout in all seventeen
  *         registers. Mask the value returned here rather than reading the
  *         register twice: with @ref LL_ADC_EnableDataAutoClear() the read
  *         clears DATA_VALID and the data (without it, neither).
  * @note   Example:
  *         uint32_t reg = LL_ADC_ReadChannelDataRegister(ADC1, LL_ADC_CHANNEL_12);
  *         if ((reg & ADC_CHDAT0_DATA_VALID) != 0U) { value = reg & ADC_CHDAT0_CH_DATA; }
  * @rmtoll CHDAT0       DATA_VALID    LL_ADC_ReadChannelDataRegister\n
  *         CHDAT0       CH_DATA       LL_ADC_ReadChannelDataRegister
  * @param  ADCx ADC Instance
  * @param  Channel This parameter can be one of @ref ADC_LL_EC_CHANNEL
  * @retval Raw register value
  */
__STATIC_INLINE uint32_t LL_ADC_ReadChannelDataRegister(const ADC_TypeDef *ADCx, uint32_t Channel)
{
  return (uint32_t)(READ_REG(__LL_ADC_CHDAT_RO(ADCx, Channel)));
}

/**
  * @brief  Read the whole dual shadow register
  * @note   Both converters' last channel number and result
  *         are mapped into this one word, whichever instance is addressed.
  * @note   In DMA mode 2 a request is raised as soon as this converter has
  *         data, so the other converter's half may be stale. The manual's ADC_DUALDAT
  *         note 2 suggests giving both converters the same per-channel
  *         averaging count and starting them together once
  *         @ref LL_ADC_IsActiveFlag_IDLE() reads 1.
  * @rmtoll DUALDAT      ADC1_DATA     LL_ADC_ReadDualData
  * @param  ADCx ADC Instance
  * @retval Raw register value
  */
__STATIC_INLINE uint32_t LL_ADC_ReadDualData(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_REG(ADCx->DUALDAT));
}

/**
  * @brief  Read ADC1's last result out of the dual shadow register
  * @rmtoll DUALDAT      ADC1_DATA     LL_ADC_ReadDualDataADC1
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 0xFFF
  */
__STATIC_INLINE uint32_t LL_ADC_ReadDualDataADC1(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->DUALDAT, ADC_DUALDAT_ADC1_DATA) >> ADC_DUALDAT_ADC1_DATA_Pos);
}

/**
  * @brief  Read ADC2's last result out of the dual shadow register
  * @rmtoll DUALDAT      ADC2_DATA     LL_ADC_ReadDualDataADC2
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 0xFFF
  */
__STATIC_INLINE uint32_t LL_ADC_ReadDualDataADC2(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->DUALDAT, ADC_DUALDAT_ADC2_DATA) >> ADC_DUALDAT_ADC2_DATA_Pos);
}

/**
  * @brief  Get the channel ADC1's dual shadow result came from
  * @rmtoll DUALDAT      ADC1_LAST_CH_NUM LL_ADC_ReadDualChannelADC1
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 15
  */
__STATIC_INLINE uint32_t LL_ADC_ReadDualChannelADC1(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->DUALDAT, ADC_DUALDAT_ADC1_LAST_CH_NUM) >> ADC_DUALDAT_ADC1_LAST_CH_NUM_Pos);
}

/**
  * @brief  Get the channel ADC2's dual shadow result came from
  * @rmtoll DUALDAT      ADC2_LAST_CH_NUM LL_ADC_ReadDualChannelADC2
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 15
  */
__STATIC_INLINE uint32_t LL_ADC_ReadDualChannelADC2(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->DUALDAT, ADC_DUALDAT_ADC2_LAST_CH_NUM) >> ADC_DUALDAT_ADC2_LAST_CH_NUM_Pos);
}

/**
  * @brief  Pop one entry off the receive FIFO, channel number and result together
  * @note   Bits 15:12 are the channel number and
  *         bits 11:0 the result. Use @ref LL_ADC_ReadFIFOData() and
  *         @ref LL_ADC_ReadFIFOChannel() on the value returned here rather than
  *         reading the register twice - each read takes one entry.
  * @note   Check @ref LL_ADC_IsActiveFlag_FIFOEMPTY() first: a read of an
  *         empty FIFO returns an old entry again, not 0 (measured 2026-10-16).
  * @rmtoll FIFO_OUT     FIFO_OUT      LL_ADC_ReadFIFO
  * @param  ADCx ADC Instance
  * @retval Raw register value
  */
__STATIC_INLINE uint32_t LL_ADC_ReadFIFO(const ADC_TypeDef *ADCx)
{
  return (uint32_t)(READ_REG(ADCx->FIFO_OUT));
}

/**
  * @brief  Extract the 12-bit result from a FIFO entry
  * @rmtoll FIFO_OUT     FIFO_OUT      LL_ADC_ReadFIFOData
  * @param  FIFOEntry A value returned by @ref LL_ADC_ReadFIFO()
  * @retval A value between 0 and 0xFFF
  */
__STATIC_INLINE uint32_t LL_ADC_ReadFIFOData(uint32_t FIFOEntry)
{
  return ((FIFOEntry & ADC_FIFO_OUT_FIFO_OUT_Msk) >> ADC_FIFO_OUT_FIFO_OUT_Pos);
}

/**
  * @brief  Extract the channel number from a FIFO entry
  * @note   The field has 4 bits: a result stored in ADC_CHDAT16 (selector
  *         code 0x10 to 0x1F) shows channel 0 here (measured 2026-10-16).
  * @rmtoll FIFO_OUT     LAST_CH_NUM   LL_ADC_ReadFIFOChannel
  * @param  FIFOEntry A value returned by @ref LL_ADC_ReadFIFO()
  * @retval A value between 0 and 15
  */
__STATIC_INLINE uint32_t LL_ADC_ReadFIFOChannel(uint32_t FIFOEntry)
{
  return ((FIFOEntry & ADC_FIFO_OUT_LAST_CH_NUM_Msk) >> ADC_FIFO_OUT_LAST_CH_NUM_Pos);
}

/**
  * @}
  */

/** @defgroup ADC_LL_EF_Status Converter state
  * @{
  */

/**
  * @brief  Check whether the converter is idle and ready to take a regular trigger
  * @note   0 during the stabilisation that follows a reset or
  *         a power-up, 0 while a sequence is converting, and 0 while a
  *         dual-mode converter waits for the other one. There is no separate
  *         power-good or ready flag on this converter.
  * @rmtoll STAT         IDLE_STATE    LL_ADC_IsActiveFlag_IDLE
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_IDLE(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->STAT, ADC_STAT_IDLE_STATE) == (ADC_STAT_IDLE_STATE)) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the receive FIFO is empty
  * @note   The reset value of this bit is 1.
  * @rmtoll STAT         FIFO_EMPTY    LL_ADC_IsActiveFlag_FIFOEMPTY
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_FIFOEMPTY(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->STAT, ADC_STAT_FIFO_EMPTY) == (ADC_STAT_FIFO_EMPTY)) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the receive FIFO holds all 32 entries
  * @note   A further result is dropped and raises FIFO_OVF: the FIFO keeps
  *         the first 32 entries (measured 2026-10-16).
  * @rmtoll STAT         FIFO_FULL     LL_ADC_IsActiveFlag_FIFOFULL
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_FIFOFULL(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->STAT, ADC_STAT_FIFO_FULL) == (ADC_STAT_FIFO_FULL)) ? 1UL : 0UL);
}

/**
  * @brief  Check whether it is this converter's turn in alternate injected dual mode
  * @note   1 means this converter is converting the injected
  *         sequence or takes the next injected trigger. The reset value is 1 on
  *         ADC1 and 0 on ADC2, which is why the two instances have different
  *         ADC_STAT reset values.
  * @rmtoll STAT         INJ_IN_TURN   LL_ADC_IsActiveFlag_INJTURN
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_INJTURN(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->STAT, ADC_STAT_INJ_IN_TURN) == (ADC_STAT_INJ_IN_TURN)) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the watchdog has finished comparing a channel result
  * @note   While this reads 1 the watchdog
  *         thresholds and condition may be changed and take effect on the next
  *         channel. Writing ADC_WDGCOND clears it, and so does
  *         @ref LL_ADC_ClearFlag_WDGCMPLT().
  * @note   The bit description in the manual lists "0: comparison done,
  *         1: comparison not done", which contradicts the sentence above it and
  *         the rule in the manual. Measured (2026-10-16): 1 = done - 0 after
  *         @ref LL_ADC_Enable(), 1 after a watched channel was compared, 0
  *         again after a write of 1 or of ADC_WDGCOND.
  * @rmtoll STAT         WDG_CMPLT     LL_ADC_IsActiveFlag_WDGCMPLT
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_WDGCMPLT(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->STAT, ADC_STAT_WDG_CMPLT) == (ADC_STAT_WDG_CMPLT)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the watchdog comparison-complete flag
  * @note   Write-1-to-clear, and the only writable bit of
  *         ADC_STAT.
  * @rmtoll STAT         WDG_CMPLT     LL_ADC_ClearFlag_WDGCMPLT
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_ClearFlag_WDGCMPLT(ADC_TypeDef *ADCx)
{
  WRITE_REG(ADCx->STAT, ADC_STAT_WDG_CMPLT);
}

/**
  * @brief  Get the channel being converted
  * @note   0 to 15; while the converter is idle it shows the
  *         channel of regular position 1. A selector code 0x10 to 0x1F
  *         shows 16 (measured 2026-10-16).
  * @rmtoll STAT         CH_NUM        LL_ADC_GetCurrentChannel
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 16
  */
__STATIC_INLINE uint32_t LL_ADC_GetCurrentChannel(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->STAT, ADC_STAT_CH_NUM) >> ADC_STAT_CH_NUM_Pos);
}

/**
  * @brief  Get how many conversions of the current position are already done
  * @note   It counts towards the channel's averaging setting
  *         and never exceeds that count minus one.
  * @rmtoll STAT         CONV_CNT      LL_ADC_GetConversionCount
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 127
  */
__STATIC_INLINE uint32_t LL_ADC_GetConversionCount(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->STAT, ADC_STAT_CONV_CNT) >> ADC_STAT_CONV_CNT_Pos);
}

/**
  * @brief  Get the regular position being converted
  * @note   1 to 20, or 0 when no regular position is being
  *         converted - which includes the time spent on the injected sequence.
  * @rmtoll STAT         RGL_NUM       LL_ADC_REG_GetCurrentRank
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 20
  */
__STATIC_INLINE uint32_t LL_ADC_REG_GetCurrentRank(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->STAT, ADC_STAT_RGL_NUM) >> ADC_STAT_RGL_NUM_Pos);
}

/**
  * @brief  Check whether a regular conversion is under way
  * @rmtoll STAT         RGL_NUM       LL_ADC_REG_IsConversionOngoing
  * @param  ADCx ADC Instance
  * @retval State (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_REG_IsConversionOngoing(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->STAT, ADC_STAT_RGL_NUM) != 0UL) ? 1UL : 0UL);
}

/**
  * @brief  Get the injected position being converted
  * @note   1 to 4, or 0 when the injected sequence is not
  *         being converted.
  * @rmtoll STAT         INJ_NUM       LL_ADC_INJ_GetCurrentRank
  * @param  ADCx ADC Instance
  * @retval A value between 0 and 4
  */
__STATIC_INLINE uint32_t LL_ADC_INJ_GetCurrentRank(const ADC_TypeDef *ADCx)
{
  return (READ_BIT(ADCx->STAT, ADC_STAT_INJ_NUM) >> ADC_STAT_INJ_NUM_Pos);
}

/**
  * @brief  Check whether an injected conversion is under way
  * @rmtoll STAT         INJ_NUM       LL_ADC_INJ_IsConversionOngoing
  * @param  ADCx ADC Instance
  * @retval State (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_INJ_IsConversionOngoing(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->STAT, ADC_STAT_INJ_NUM) != 0UL) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup ADC_LL_EF_FLAG_Management Interrupt flags
  * @note   All seven flags of ADC_INTSTAT are write-1-to-clear and the hardware
  *         never clears them. In particular,
  *         reading a channel data register or the FIFO does not clear the
  *         end-of-conversion flags.
  * @{
  */
/**
  * @brief  Check whether the regular sequence has finished converting
  * @rmtoll INTSTAT      EORC          LL_ADC_IsActiveFlag_EORC
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_EORC(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTSTAT, ADC_INTSTAT_EORC) == (ADC_INTSTAT_EORC)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the flag that says the regular sequence has finished converting
  * @note   Write-1-to-clear; the hardware never clears it by itself.
  * @rmtoll INTSTAT      EORC          LL_ADC_ClearFlag_EORC
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_ClearFlag_EORC(ADC_TypeDef *ADCx)
{
  WRITE_REG(ADCx->INTSTAT, ADC_INTSTAT_EORC);
}

/**
  * @brief  Check the masked flag that says the regular sequence has finished converting
  * @note   ADC_MINTSTAT is ADC_INTSTAT anded with ADC_INTEN and is read only;
  *         clear the flag in ADC_INTSTAT.
  * @rmtoll MINTSTAT     EORC_M        LL_ADC_IsActiveMaskedFlag_EORC
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveMaskedFlag_EORC(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->MINTSTAT, ADC_MINTSTAT_EORC_M) == (ADC_MINTSTAT_EORC_M)) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the injected sequence has finished converting
  * @rmtoll INTSTAT      EOIC          LL_ADC_IsActiveFlag_EOIC
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_EOIC(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTSTAT, ADC_INTSTAT_EOIC) == (ADC_INTSTAT_EOIC)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the flag that says the injected sequence has finished converting
  * @note   Write-1-to-clear; the hardware never clears it by itself.
  * @rmtoll INTSTAT      EOIC          LL_ADC_ClearFlag_EOIC
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_ClearFlag_EOIC(ADC_TypeDef *ADCx)
{
  WRITE_REG(ADCx->INTSTAT, ADC_INTSTAT_EOIC);
}

/**
  * @brief  Check the masked flag that says the injected sequence has finished converting
  * @note   ADC_MINTSTAT is ADC_INTSTAT anded with ADC_INTEN and is read only;
  *         clear the flag in ADC_INTSTAT.
  * @rmtoll MINTSTAT     EOIC_M        LL_ADC_IsActiveMaskedFlag_EOIC
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveMaskedFlag_EOIC(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->MINTSTAT, ADC_MINTSTAT_EOIC_M) == (ADC_MINTSTAT_EOIC_M)) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the receive FIFO has reached the watermark
  * @rmtoll INTSTAT      FIFO_AVL      LL_ADC_IsActiveFlag_FIFOAVL
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_FIFOAVL(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTSTAT, ADC_INTSTAT_FIFO_AVL) == (ADC_INTSTAT_FIFO_AVL)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the flag that says the receive FIFO has reached the watermark
  * @note   Write-1-to-clear; the hardware never clears it by itself.
  * @rmtoll INTSTAT      FIFO_AVL      LL_ADC_ClearFlag_FIFOAVL
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_ClearFlag_FIFOAVL(ADC_TypeDef *ADCx)
{
  WRITE_REG(ADCx->INTSTAT, ADC_INTSTAT_FIFO_AVL);
}

/**
  * @brief  Check the masked flag that says the receive FIFO has reached the watermark
  * @note   ADC_MINTSTAT is ADC_INTSTAT anded with ADC_INTEN and is read only;
  *         clear the flag in ADC_INTSTAT.
  * @rmtoll MINTSTAT     FIFO_AVL_M    LL_ADC_IsActiveMaskedFlag_FIFOAVL
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveMaskedFlag_FIFOAVL(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->MINTSTAT, ADC_MINTSTAT_FIFO_AVL_M) == (ADC_MINTSTAT_FIFO_AVL_M)) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the receive FIFO has overflowed and a result was lost
  * @rmtoll INTSTAT      FIFO_OVF      LL_ADC_IsActiveFlag_FIFOOVF
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_FIFOOVF(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTSTAT, ADC_INTSTAT_FIFO_OVF) == (ADC_INTSTAT_FIFO_OVF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the flag that says the receive FIFO has overflowed and a result was lost
  * @note   Write-1-to-clear; the hardware never clears it by itself.
  * @rmtoll INTSTAT      FIFO_OVF      LL_ADC_ClearFlag_FIFOOVF
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_ClearFlag_FIFOOVF(ADC_TypeDef *ADCx)
{
  WRITE_REG(ADCx->INTSTAT, ADC_INTSTAT_FIFO_OVF);
}

/**
  * @brief  Check the masked flag that says the receive FIFO has overflowed and a result was lost
  * @note   ADC_MINTSTAT is ADC_INTSTAT anded with ADC_INTEN and is read only;
  *         clear the flag in ADC_INTSTAT.
  * @rmtoll MINTSTAT     FIFO_OVF_M    LL_ADC_IsActiveMaskedFlag_FIFOOVF
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveMaskedFlag_FIFOOVF(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->MINTSTAT, ADC_MINTSTAT_FIFO_OVF_M) == (ADC_MINTSTAT_FIFO_OVF_M)) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the watchdog alarmed on a channel result, whichever sequence it came from
  * @rmtoll INTSTAT      WDG_CH        LL_ADC_IsActiveFlag_WDGCH
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_WDGCH(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTSTAT, ADC_INTSTAT_WDG_CH) == (ADC_INTSTAT_WDG_CH)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the flag that says the watchdog alarmed on a channel result, whichever sequence it came from
  * @note   Write-1-to-clear; the hardware never clears it by itself.
  * @rmtoll INTSTAT      WDG_CH        LL_ADC_ClearFlag_WDGCH
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_ClearFlag_WDGCH(ADC_TypeDef *ADCx)
{
  WRITE_REG(ADCx->INTSTAT, ADC_INTSTAT_WDG_CH);
}

/**
  * @brief  Check the masked flag that says the watchdog alarmed on a channel result, whichever sequence it came from
  * @note   ADC_MINTSTAT is ADC_INTSTAT anded with ADC_INTEN and is read only;
  *         clear the flag in ADC_INTSTAT.
  * @rmtoll MINTSTAT     WDG_CH_M      LL_ADC_IsActiveMaskedFlag_WDGCH
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveMaskedFlag_WDGCH(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->MINTSTAT, ADC_MINTSTAT_WDG_CH_M) == (ADC_MINTSTAT_WDG_CH_M)) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the watchdog alarmed on a result of the regular sequence
  * @rmtoll INTSTAT      WDG_RGL       LL_ADC_IsActiveFlag_WDGREG
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_WDGREG(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTSTAT, ADC_INTSTAT_WDG_RGL) == (ADC_INTSTAT_WDG_RGL)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the flag that says the watchdog alarmed on a result of the regular sequence
  * @note   Write-1-to-clear; the hardware never clears it by itself.
  * @rmtoll INTSTAT      WDG_RGL       LL_ADC_ClearFlag_WDGREG
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_ClearFlag_WDGREG(ADC_TypeDef *ADCx)
{
  WRITE_REG(ADCx->INTSTAT, ADC_INTSTAT_WDG_RGL);
}

/**
  * @brief  Check the masked flag that says the watchdog alarmed on a result of the regular sequence
  * @note   ADC_MINTSTAT is ADC_INTSTAT anded with ADC_INTEN and is read only;
  *         clear the flag in ADC_INTSTAT.
  * @rmtoll MINTSTAT     WDG_RGL_M     LL_ADC_IsActiveMaskedFlag_WDGREG
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveMaskedFlag_WDGREG(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->MINTSTAT, ADC_MINTSTAT_WDG_RGL_M) == (ADC_MINTSTAT_WDG_RGL_M)) ? 1UL : 0UL);
}

/**
  * @brief  Check whether the watchdog alarmed on a result of the injected sequence
  * @rmtoll INTSTAT      WDG_INJ       LL_ADC_IsActiveFlag_WDGINJ
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveFlag_WDGINJ(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTSTAT, ADC_INTSTAT_WDG_INJ) == (ADC_INTSTAT_WDG_INJ)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the flag that says the watchdog alarmed on a result of the injected sequence
  * @note   Write-1-to-clear; the hardware never clears it by itself.
  * @rmtoll INTSTAT      WDG_INJ       LL_ADC_ClearFlag_WDGINJ
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_ClearFlag_WDGINJ(ADC_TypeDef *ADCx)
{
  WRITE_REG(ADCx->INTSTAT, ADC_INTSTAT_WDG_INJ);
}

/**
  * @brief  Check the masked flag that says the watchdog alarmed on a result of the injected sequence
  * @note   ADC_MINTSTAT is ADC_INTSTAT anded with ADC_INTEN and is read only;
  *         clear the flag in ADC_INTSTAT.
  * @rmtoll MINTSTAT     WDG_INJ_M     LL_ADC_IsActiveMaskedFlag_WDGINJ
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsActiveMaskedFlag_WDGINJ(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->MINTSTAT, ADC_MINTSTAT_WDG_INJ_M) == (ADC_MINTSTAT_WDG_INJ_M)) ? 1UL : 0UL);
}

/**
  * @brief  Clear every flag of ADC_INTSTAT
  * @rmtoll INTSTAT      EORC          LL_ADC_ClearFlag_ALL\n
  *         INTSTAT      EOIC          LL_ADC_ClearFlag_ALL\n
  *         INTSTAT      FIFO_AVL      LL_ADC_ClearFlag_ALL\n
  *         INTSTAT      FIFO_OVF      LL_ADC_ClearFlag_ALL\n
  *         INTSTAT      WDG_CH        LL_ADC_ClearFlag_ALL\n
  *         INTSTAT      WDG_RGL       LL_ADC_ClearFlag_ALL\n
  *         INTSTAT      WDG_INJ       LL_ADC_ClearFlag_ALL
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_ClearFlag_ALL(ADC_TypeDef *ADCx)
{
  WRITE_REG(ADCx->INTSTAT, ADC_INTSTAT_ALL_FLAGS);
}

/**
  * @}
  */

/** @defgroup ADC_LL_EF_IT_Management Interrupt enables
  * @note   Both converters have their own vector, ADC1_IRQn and ADC2_IRQn.
  * @{
  */

/**
  * @brief  Enable the interrupt raised when the regular sequence has finished converting
  * @rmtoll INTEN        EORC_EN       LL_ADC_EnableIT_EORC
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableIT_EORC(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->INTEN, ADC_INTEN_EORC_EN);
}

/**
  * @brief  Disable the interrupt raised when the regular sequence has finished converting
  * @rmtoll INTEN        EORC_EN       LL_ADC_DisableIT_EORC
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableIT_EORC(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->INTEN, ADC_INTEN_EORC_EN);
}

/**
  * @brief  Check whether the interrupt raised when the regular sequence has finished converting is enabled
  * @rmtoll INTEN        EORC_EN       LL_ADC_IsEnabledIT_EORC
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledIT_EORC(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTEN, ADC_INTEN_EORC_EN) == (ADC_INTEN_EORC_EN)) ? 1UL : 0UL);
}

/**
  * @brief  Enable the interrupt raised when the injected sequence has finished converting
  * @rmtoll INTEN        EOIC_EN       LL_ADC_EnableIT_EOIC
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableIT_EOIC(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->INTEN, ADC_INTEN_EOIC_EN);
}

/**
  * @brief  Disable the interrupt raised when the injected sequence has finished converting
  * @rmtoll INTEN        EOIC_EN       LL_ADC_DisableIT_EOIC
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableIT_EOIC(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->INTEN, ADC_INTEN_EOIC_EN);
}

/**
  * @brief  Check whether the interrupt raised when the injected sequence has finished converting is enabled
  * @rmtoll INTEN        EOIC_EN       LL_ADC_IsEnabledIT_EOIC
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledIT_EOIC(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTEN, ADC_INTEN_EOIC_EN) == (ADC_INTEN_EOIC_EN)) ? 1UL : 0UL);
}

/**
  * @brief  Enable the interrupt raised when the receive FIFO has reached the watermark
  * @rmtoll INTEN        FIFO_AVL_EN   LL_ADC_EnableIT_FIFOAVL
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableIT_FIFOAVL(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->INTEN, ADC_INTEN_FIFO_AVL_EN);
}

/**
  * @brief  Disable the interrupt raised when the receive FIFO has reached the watermark
  * @rmtoll INTEN        FIFO_AVL_EN   LL_ADC_DisableIT_FIFOAVL
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableIT_FIFOAVL(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->INTEN, ADC_INTEN_FIFO_AVL_EN);
}

/**
  * @brief  Check whether the interrupt raised when the receive FIFO has reached the watermark is enabled
  * @rmtoll INTEN        FIFO_AVL_EN   LL_ADC_IsEnabledIT_FIFOAVL
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledIT_FIFOAVL(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTEN, ADC_INTEN_FIFO_AVL_EN) == (ADC_INTEN_FIFO_AVL_EN)) ? 1UL : 0UL);
}

/**
  * @brief  Enable the interrupt raised when the receive FIFO has overflowed and a result was lost
  * @rmtoll INTEN        FIFO_OVF_EN   LL_ADC_EnableIT_FIFOOVF
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableIT_FIFOOVF(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->INTEN, ADC_INTEN_FIFO_OVF_EN);
}

/**
  * @brief  Disable the interrupt raised when the receive FIFO has overflowed and a result was lost
  * @rmtoll INTEN        FIFO_OVF_EN   LL_ADC_DisableIT_FIFOOVF
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableIT_FIFOOVF(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->INTEN, ADC_INTEN_FIFO_OVF_EN);
}

/**
  * @brief  Check whether the interrupt raised when the receive FIFO has overflowed and a result was lost is enabled
  * @rmtoll INTEN        FIFO_OVF_EN   LL_ADC_IsEnabledIT_FIFOOVF
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledIT_FIFOOVF(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTEN, ADC_INTEN_FIFO_OVF_EN) == (ADC_INTEN_FIFO_OVF_EN)) ? 1UL : 0UL);
}

/**
  * @brief  Enable the interrupt raised when the watchdog alarmed on a channel result, whichever sequence it came from
  * @rmtoll INTEN        WDG_CH_EN     LL_ADC_EnableIT_WDGCH
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableIT_WDGCH(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->INTEN, ADC_INTEN_WDG_CH_EN);
}

/**
  * @brief  Disable the interrupt raised when the watchdog alarmed on a channel result, whichever sequence it came from
  * @rmtoll INTEN        WDG_CH_EN     LL_ADC_DisableIT_WDGCH
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableIT_WDGCH(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->INTEN, ADC_INTEN_WDG_CH_EN);
}

/**
  * @brief  Check whether the interrupt raised when the watchdog alarmed on a channel result, whichever sequence it came from is enabled
  * @rmtoll INTEN        WDG_CH_EN     LL_ADC_IsEnabledIT_WDGCH
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledIT_WDGCH(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTEN, ADC_INTEN_WDG_CH_EN) == (ADC_INTEN_WDG_CH_EN)) ? 1UL : 0UL);
}

/**
  * @brief  Enable the interrupt raised when the watchdog alarmed on a result of the regular sequence
  * @rmtoll INTEN        WDG_RGL_EN    LL_ADC_EnableIT_WDGREG
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableIT_WDGREG(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->INTEN, ADC_INTEN_WDG_RGL_EN);
}

/**
  * @brief  Disable the interrupt raised when the watchdog alarmed on a result of the regular sequence
  * @rmtoll INTEN        WDG_RGL_EN    LL_ADC_DisableIT_WDGREG
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableIT_WDGREG(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->INTEN, ADC_INTEN_WDG_RGL_EN);
}

/**
  * @brief  Check whether the interrupt raised when the watchdog alarmed on a result of the regular sequence is enabled
  * @rmtoll INTEN        WDG_RGL_EN    LL_ADC_IsEnabledIT_WDGREG
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledIT_WDGREG(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTEN, ADC_INTEN_WDG_RGL_EN) == (ADC_INTEN_WDG_RGL_EN)) ? 1UL : 0UL);
}

/**
  * @brief  Enable the interrupt raised when the watchdog alarmed on a result of the injected sequence
  * @rmtoll INTEN        WDG_INJ_EN    LL_ADC_EnableIT_WDGINJ
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_EnableIT_WDGINJ(ADC_TypeDef *ADCx)
{
  SET_BIT(ADCx->INTEN, ADC_INTEN_WDG_INJ_EN);
}

/**
  * @brief  Disable the interrupt raised when the watchdog alarmed on a result of the injected sequence
  * @rmtoll INTEN        WDG_INJ_EN    LL_ADC_DisableIT_WDGINJ
  * @param  ADCx ADC Instance
  * @retval None
  */
__STATIC_INLINE void LL_ADC_DisableIT_WDGINJ(ADC_TypeDef *ADCx)
{
  CLEAR_BIT(ADCx->INTEN, ADC_INTEN_WDG_INJ_EN);
}

/**
  * @brief  Check whether the interrupt raised when the watchdog alarmed on a result of the injected sequence is enabled
  * @rmtoll INTEN        WDG_INJ_EN    LL_ADC_IsEnabledIT_WDGINJ
  * @param  ADCx ADC Instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_ADC_IsEnabledIT_WDGINJ(const ADC_TypeDef *ADCx)
{
  return ((READ_BIT(ADCx->INTEN, ADC_INTEN_WDG_INJ_EN) == (ADC_INTEN_WDG_INJ_EN)) ? 1UL : 0UL);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup ADC_LL_EF_Init Initialization and de-initialization functions
  * @{
  */
ErrorStatus LL_ADC_Init(ADC_TypeDef *ADCx, const LL_ADC_InitTypeDef *ADC_InitStruct);
ErrorStatus LL_ADC_REG_Init(ADC_TypeDef *ADCx, const LL_ADC_REG_InitTypeDef *ADC_REG_InitStruct);
ErrorStatus LL_ADC_INJ_Init(ADC_TypeDef *ADCx, const LL_ADC_INJ_InitTypeDef *ADC_INJ_InitStruct);
ErrorStatus LL_ADC_DeInit(ADC_TypeDef *ADCx);
void        LL_ADC_StructInit(LL_ADC_InitTypeDef *ADC_InitStruct);
void        LL_ADC_REG_StructInit(LL_ADC_REG_InitTypeDef *ADC_REG_InitStruct);
void        LL_ADC_INJ_StructInit(LL_ADC_INJ_InitTypeDef *ADC_INJ_InitStruct);
/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/**
  * @}
  */

/**
  * @}
  */

#endif /* defined (ADC1) || defined (ADC2) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_ADC_H */
