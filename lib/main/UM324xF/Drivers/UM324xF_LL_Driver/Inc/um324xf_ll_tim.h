/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_tim.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of TIM LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL TIM driver drives all fourteen timers of the UM324xF. They share one
    register layout (@ref TIM_TypeDef) but not one feature set, so what a call
    does depends on the instance it is given:
      (+) TIM1, TIM8 - advanced-control timers
      (+) TIM2..TIM5, TIM9..TIM14 - general-purpose timers
      (+) TIM6, TIM7 - basic timers

    [..]
    What the driver covers:
      (+) Time base: prescaler, auto-reload with or without preload, counter
          direction, the three centre-aligned modes, clock division (tDTS) and
          the repetition counter
      (+) The four capture/compare channels: output compare modes including
          PWM 1 / PWM 2, compare preload, fast enable, clear-on-ETRF, output
          polarity, complementary output and its polarity, idle states, input
          capture with prescaler / filter / polarity and direct, indirect or
          TRC input mapping
      (+) Capture on both edges, routed through the trigger path because the
          CCxNP encoding does not do it on this part (see the specifics), and
          a two-function output / input direction switch for a channel that
          drives a line and then listens to it (USE_FULL_LL_DRIVER for the
          one-time setup, the switch itself is inline)
      (+) Counter clock: internal, external mode 1 (TI1 / TI2), external
          mode 2 (ETR) and the internal triggers ITR0..ITR3
      (+) Slave-mode controller: reset, gated, trigger and the three encoder
          modes, plus the trigger selection and master/slave synchronisation
      (+) Master mode: the eight TRGO sources
      (+) Break and dead-time: dead-time generator, break enable and polarity,
          off-state selection, automatic output enable, the master output
          enable and the four write-protection lock levels
      (+) All interrupt and DMA request enables, all status flags and all
          software event generation bits
      (+) DMA burst through TIM_DCR / TIM_DMAR, and register-address getters
          for a plain (non-burst) DMA channel
      (+) Init / DeInit / StructInit for the time base, output compare, input
          capture, encoder interface and break/dead-time (USE_FULL_LL_DRIVER)

    [..]
    Configuration order for a plain time base:
      (#) Enable the timer clock with LL_APB1_EnableClock() /
          LL_APB2_EnableClock() - see um324xf_ll_bus.h.
      (#) LL_TIM_Init(), or the unitary setters for direction, prescaler,
          auto-reload, clock division and repetition counter.
      (#) LL_TIM_GenerateEvent_UPDATE() so that the shadow registers take the
          values just written; the manual asks for this before the counter is
          started, because PSC, ARR and RCR are preloaded.
      (#) LL_TIM_ClearFlag_UPDATE() - the software update event of the previous
          step raises UIF unless URS was set first.
      (#) LL_TIM_EnableIT_UPDATE() if the interrupt is wanted.
      (#) LL_TIM_EnableCounter().

    [..]
    Configuration order for PWM output:
      (#) Time base as above, then LL_TIM_OC_Init() per channel, which sets the
          channel to output, the mode to PWM 1 or PWM 2 and the polarity.
      (#) LL_TIM_OC_EnablePreload() and LL_TIM_EnableARRPreload() for a
          glitch-free duty-cycle update.
      (#) LL_TIM_CC_EnableChannel(), plus LL_TIM_CC_EnableComplementaryChannel()
          on TIM1 / TIM8 channels 1..3.
      (#) LL_TIM_EnableAllOutputs() - on TIM1 and TIM8 nothing reaches a pin
          until this master output enable is set.
      (#) LL_TIM_GenerateEvent_UPDATE(), then LL_TIM_EnableCounter().

    [..]
    Configuration order for a channel that alternates between driving its
    pin and capturing both edges on it (one timer, one channel - the shape of
    a half-duplex single-wire link):
      (#) Time base, then LL_TIM_OC_Init() and LL_TIM_OC_EnablePreload() for
          the output side exactly as for PWM output, MOE included on TIM1 and
          TIM8. Leave the other three channels of the timer unused.
      (#) LL_TIM_CC_SwitchInit() with the input side (LL_TIM_IC_InitTypeDef
          with @ref LL_TIM_IC_POLARITY_BOTHEDGE, the filter and, if wanted, an
          input prescaler) and the compare value the output must show when it
          comes back. It writes TS and TI1S
          once, checks that nothing on the timer is in the way, and fills a
          @ref LL_TIM_CC_SwitchTypeDef with the register words of both phases.
      (#) LL_TIM_CC_SwitchToInput() and LL_TIM_CC_SwitchToOutput() whenever
          the direction changes: no read, no check, six and five writes (the
          input direction parks TS on ITR0 around the CCxS = TRC write, see
          the specifics below).
          Everything around them stays with the caller: TIM_ARR for the
          capture phase, the DMA channel direction, a pending DMA request, and
          enabling the counter.

    [..]
    UM324xF specifics - read these before using the driver:

      (+) Status flags are cleared by writing ZERO, not one. The manual
          gives every bit of TIM_SR the attribute R/W0C: the hardware sets it
          and software clears it by writing 0, while writing 1 leaves it
          alone. Every LL_TIM_ClearFlag_xxx() of this driver therefore writes
          the complement of the flag mask, which clears the one flag and keeps
          the others. Writing the flag mask itself - the reflex from parts
          where TIM_SR is write-1-to-clear - clears nothing.
          The body text of the manual contradicts this for CCxOF ("CCxOF
          is cleared by writing 1"); the TIM_SR register table says 0 and the
          vendor HAL writes 0, so the driver writes 0.
      (+) CCxIF is also cleared by reading the matching TIM_CCRx while the
          channel is an input, so a getter can make a flag
          disappear. Read the flag before the capture value if both matter.
      (+) TIM_EGR is write-only and self-clearing. The
          driver never reads it; LL_TIM_GenerateEvent_xxx() writes only the
          requested bit, so it never re-triggers a neighbouring event.
      (+) Preloaded (shadowed) registers: TIM_ARR, TIM_PSC,
          TIM_CCRx, and on the advanced timers the CCxE / CCxNE / OCxM fields.
          Writing them changes the preload register; the value reaches the
          shadow register - and the hardware - only at the next update event
          (or, for CCxE / CCxNE / OCxM, at the next commutation event). Force
          one with LL_TIM_GenerateEvent_UPDATE() / _COM() when the change has
          to take effect at once.
            (++) TIM_ARR preload is optional: LL_TIM_EnableARRPreload().
            (++) TIM_CCRx preload is optional: LL_TIM_OC_EnablePreload().
            (++) CCxE / CCxNE / OCxM preload is optional and advanced-timer
                 only: LL_TIM_CC_EnablePreload() (CR2.CCPC).
            (++) TIM_PSC preload CANNOT be switched off. A new prescaler always waits for the next update
                 event, which is why the configuration flow generates one.
            (++) TIM_RCR is loaded into its shadow at the update event as
                 well, but a software or slave-controller update event loads
                 it immediately whatever the counter was at.
          Not preloaded, effective at once: TIM_CNT, TIM_CR1, TIM_CR2,
          TIM_SMCR, TIM_DIER, TIM_CCER polarity bits, TIM_BDTR, TIM_DCR.
      (+) The break/dead-time register locks itself. TIM_BDTR.LOCK selects a
          write-protection level and the manual says that once LOCK has
          been written with ANY value it can no longer be changed, and that the
          fields it protects stay read-only until the timer is reset:
            (++) level 1 freezes DTG, OISx, OISxN, BKE, BKP, AOE
            (++) level 2 adds CCxP, CCxNP, OSSR, OSSI
            (++) level 3 adds OCxM and OCxPE of any channel set to output
          Write TIM_BDTR once, with the lock level and everything it protects
          in the same word - that is what LL_TIM_BDTR_Init() does. A locked
          field silently ignores later writes; LL_TIM_DeInit() reports ERROR
          when it finds TIM_BDTR still non-zero after trying to clear it,
          because only a peripheral reset (LL_APB2_ForceReset()) undoes a
          lock.
      (+) The advanced timers need a master output enable. With TIM_BDTR.MOE
          clear, no OCx or OCxN reaches a pin however the channel is
          configured (step 11 of the manual's PWM output configuration order). A break event
          clears MOE asynchronously; while the break input is still asserted
          MOE cannot be set again and BIF cannot be cleared, because the break
          is level sensitive. With AOE set, MOE comes back by itself
          at the next update event.
      (+) Measured on the board (TIM1 CH1 / CH1N, 2026-10-16, both libraries):
          (++) Clearing MOE in software (@ref LL_TIM_DisableAllOutputs())
               puts the outputs on their idle levels at once, without the
               dead time the manual's output table describes (CH1N fell and
               CH1 rose within 5 ns with 0.6 us and with 3.5 us of dead
               time). Setting MOE again resumes at once, also without a dead
               time. A break event does insert it: the active output goes
               inactive first and the idle level follows one dead time later.
          (++) The software break (TIM_EGR.BG) only acts while BKE = 1. With
               BKE = 0 it does nothing at all: MOE stays 1, BIF stays 0, the
               outputs keep running.
          (++) OISx = OISxN = 1 (both idle levels high) gives both pins LOW
               while MOE = 0. One idle level high works (OIS1N = 1 with
               OIS1 = 0 kept CH1N high, CCxP = CCxNP = 0).
          (++) With OSSR = 1 and only one output of a complementary pair
               enabled (CCxE = 1, CCxNE = 0 or the reverse) BOTH pins stay
               inactive - the manual's table says the enabled one carries
               OCxREF. Seen with a direct TIM_CCER write, with
               @ref LL_TIM_OC_Init() and through a COM event, also with no
               dead time. With OSSR = 0 the enabled output works: CHx alone
               is plain OCxREF without dead time, CHxN alone is OCxREF not
               inverted, as the manual's table says.
          (++) The four DTG ranges and CKD = DIV2 / DIV4 give the dead times
               of @ref __LL_TIM_CALC_DEADTIME() within 5 ns; a dead time
               longer than a pulse removes that pulse.
      (+) The counter, TIM_ARR and TIM_CCRx are 32 bits wide on ALL fourteen
          instances.
          There is no 16-bit timer on
          this part and no upper half to lose: a value up to 0xFFFFFFFF
          survives a write/read round trip on TIM6 as well as on TIM1.
          TIM_PSC is 16 bits on every instance (bits 31:16 reserved) and
          TIM_RCR is 8 bits. @ref IS_TIM_32B_COUNTER_INSTANCE is provided for
          symmetry with other parts and is true for every instance here.
          Measured on TIM3 (2026-10-16): TIM_ARR, TIM_CCR1 and TIM_CNT kept
          0xFFFFFFFF, TIM_PSC read back 0xFFFF, and with TIM_ARR = 0x10010
          the counter ran past 0xFFFF.
      (+) TIM_DIER bits 19:16 are an inverted-sense extra that other parts do
          not have: CCxOF_DISABLE = 1 DISABLES the over-capture interrupt of
          channel x. The reset value 0 therefore leaves the
          over-capture interrupt enabled - a reset TIM_DIER is not as quiet as
          it looks. @ref LL_TIM_EnableIT_CC1OF() clears the bit and
          @ref LL_TIM_DisableIT_CC1OF() sets it, so the LL names keep their
          usual meaning. Measured on TIM4 (2026-10-16): TIM_DIER read 0 after
          reset and an over-capture alone (CC1IE = 0) set the pending bit of
          TIM4_IRQn; with CC1OF_DISABLE / CC2OF_DISABLE set it did not.
      (+) Capture on both edges does NOT come from CCxNP. The manual
          (TIM_CCER of chapter 18) describes {CCxNP, CCxP} = 11 as "capture on
          the rising and the falling edge" for channels 1 to 3 of TIM1 and
          TIM8 - the general-purpose timers list CCxNP as reserved and channel
          4 has no CC4NP anywhere - but on this silicon the encoding does not
          deliver both edges: measured by the user on an advanced and on a
          general-purpose timer (2026-10-09). The driver therefore implements
          @ref LL_TIM_IC_POLARITY_BOTHEDGE through the trigger path, on every
          timer that has channels (manual figures 18-23 / 19-22 and sections
          18.6.22 / 19.5.18):
            (++) TS = @ref LL_TIM_TS_TI1F_ED: the edge detector of the
                 filtered TI1 pulses on BOTH edges and sits before CCxP;
            (++) CCxS = @ref LL_TIM_ACTIVEINPUT_TRC: the capture unit takes
                 that pulse train, so every edge of TI1 is a capture;
            (++) channel 1 captures its own pin (TI1S = 0); channels 2 and 3
                 reach TI1 through the exclusive-or of the CH1, CH2 and CH3
                 pins (TI1S = 1), which is only a copy of the wanted pin while
                 the two other pins hold still;
            (++) channel 4 cannot do it at all - its pin is not part of the
                 exclusive-or and no trigger source carries it. Use two capture
                 units for a CH4 pin: channel 3 indirect (TI4) on one edge and
                 channel 4 direct on the other.
          The order of the two writes matters, and the manual says so in
          passing (18.6.6 / 19.5.5: "TS = 000..011, then CCxS = 11"): a write
          of CCxS = 11 is IGNORED while TS selects TI1F_ED, TI1FP1 or ETRF -
          the field keeps its value, the other bits of the same write land -
          and accepted while TS selects ITR0 or ITR3; once in, the field
          survives a later change of TS, and clearing it (CCxS = 00) is
          accepted under TI1F_ED. Measured on TIM4 channel 2 (2026-10-09), then
          read back on all twelve timers with channels, TIM1 / 2 / 3 / 4 / 5 /
          8 / 9 / 10 / 11 / 12 / 13 / 14 (2026-10-16): the write is accepted
          under ITR0, ITR1, ITR2 and ITR3 and ignored under TI1F_ED and
          TI2FP2, on TIM10 / TIM11 / TIM13 / TIM14 too, although they have no
          ITR input; TS and TI1S are writable on TIM9..TIM14 as well. The
          driver therefore parks TS on ITR0, writes
          CCxS = TRC and moves TS to TI1F_ED last, which is also why the slave
          mode has to be off (SMS = 000, TS writable) when the route is set
          up.
          What follows from this: a timer has ONE both-edge channel, because
          TS is shared; the filter that acts is IC1F of channel 1, whatever
          the channel, and @ref LL_TIM_IC_Init() puts it there (channel 1 is
          left as a disabled input to hold it) - measured on TIM4 channel 2
          (2026-10-16): IC1F = fCK_INT N8 rejects pulses of 8 clocks and
          passes 9, N2 rejects 2 and passes 3, as on the direct path, while a
          filter written into IC2F alone does nothing; the capture prescaler
          is the channel's own, after the trigger (measured: DIV2 / 4 / 8
          keep every 2nd / 4th / 8th edge, through the switch as well); the slave-mode controller can be
          put into reset or trigger mode from the same TI1F_ED afterwards, but
          not gated mode (TI1F_ED is a pulse, gated mode wants a level) nor
          external clock mode 1; @ref LL_TIM_IC_GetPolarity() reads
          RISING (00) on such a channel; the value must not be handed to
          @ref LL_TIM_IC_Config() or @ref LL_TIM_IC_SetPolarity(), which write
          it raw; the encoder interface refuses it as before.
          @ref LL_TIM_IC_Init() sets all of this up for a plain capture,
          @ref LL_TIM_CC_SwitchInit() does it once for a channel that flips
          between output and both-edge input at run time.
          What TI1 and TI3 see from a pin that is configured for another
          peripheral or as plain GPIO is not stated by the GPIO chapter.
          Measured on TIM4 channel 2 (2026-10-09, example
          TIM_InputCapture_BothEdge): PB6 (CH1) and PB8 (CH3) driven as GPIO
          outputs and toggled eight times inside a capture block did not
          disturb one interval, so a pin that is not in alternate-function
          mode for this timer does not reach the exclusive-or. Measured on
          2026-10-16 with PB8 wired to the PB7 signal: PB8 in
          alternate-function mode for TIM10 (AF3, TIM10 stopped or capturing)
          did not reach the TIM4 exclusive-or either, while PB8 as TIM4_CH3
          (AF2) did and cancelled the signal - only the pins given to THIS
          timer count. A pin given to a peripheral that drives it (an SPI
          MOSI, ...) was not measured. Both edges were captured on TIM4
          channel 2 (general-purpose, through the exclusive-or), TIM8 channel
          1 (advanced) and TIM10 channel 1 (no ITR input) (2026-10-09 /
          2026-10-16); the other timers only by the register read-back above.
          The same run showed the pin released once the
          channel is an input (CCxE = 0, pull-up read back as high) on a
          general-purpose timer, which the manual only states for TIM1 / TIM8
          (table 18-6).
      (+) The complementary polarity bit is the other way round from what its
          name suggests: CCxNP = 0 makes OCxN the INVERSE of OCxREF, which is
          the usual complementary pairing, and CCxNP = 1 makes OCxN follow
          OCxREF. @ref LL_TIM_OCPOLARITY_HIGH is the
          value that gives the usual pairing.
      (+) The manual gives TIM_EGR.COMG the description "set by hardware,
          cleared by writing 1" while the same table gives the bit the attribute
          W and every other bit of the register the correct "set by software,
          cleared by hardware". The attribute column and the rest of the manual
          agree that the whole register is write-only and self-clearing, which
          is what this driver assumes.
      (+) Fields that only accept a write in a particular state:
            (++) CCxS (channel direction and input mapping) is writable only
                 while CCxE = 0, and the value 11 (TRC) only while TS selects
                 ITR0..ITR3 (measured, see the both-edge item above).
            (++) ICxPSC: the manual says it is reset while CCxE = 0.
                 Measured, it is cleared when CCxE goes from 1 to 0, and only
                 that channel's; a value written while CCxE = 0 holds and takes
                 effect once the channel is enabled (see below).
            (++) TS (trigger selection) is writable only while SMS = 000,
                 i.e. with the slave mode disabled.
            (++) DIR is read-only in any centre-aligned mode and in encoder
                 mode; the hardware drives it to show the current direction.
            (++) TIM_CCRx is read-only while its channel is an input; the
                 capture value lands there.
      (+) CR1 bit 7 is printed as "APRE" in the manual. It is the auto-reload preload enable and the device header
          spells it TIM_CR1_ARPE, which this driver uses.
      (+) Centre-aligned counting is not symmetric in the manual's words: the
          counter goes up from 0 to ARR-1 (overflow), then down from ARR to 1
          (underflow), then up from 0 again. Both edges
          reload ARR, PSC and RCR, so the update rate is twice the edge-aligned
          one unless RCR compensates. Start a centre-aligned timer with a
          software update event and do not write TIM_CNT while it runs.
      (+) CEN is not purely a software bit: trigger mode and gated mode set and
          clear it in hardware, and one-pulse mode (OPM) clears it at the next
          update event.
      (+) The reset value of every TIM register is 0x00000000 on every
          instance, which is a usable but inert state: prescaler 1, ARR 0, all
          channels off, all interrupts masked, and on TIM1 / TIM8 the outputs
          disabled by MOE = 0. LL_TIM_StructInit() keeps those values;
          @ref LL_TIM_OC_StructInit() does not, it asks for frozen output with
          both states disabled.
      (+) The manual mentions per-ITR "ITRxSEL" selection registers and
          also mentions a "CCxBURSTEN" control that chooses between a single
          TIM_CCRx access and a TIM_DMAR burst for a channel DMA request.
          Neither appears anywhere in the TIM register map, so neither is
          exposed here. Treat those passages as describing a control this revision
          of the manual does not document.
      (+) OSSI and OSSR interact with SYSCFG_TIMCFGR, which the manual
          names but does not describe in this chapter. The break output
          selector lives in the SYSCFG module - see LL_SYSCFG_SetTIMBreakOutput()
          in um324xf_ll_system.h - as does whether the timers keep running
          while the core is halted (LL_SYSCFG_EnableTIMDebugStop()).

    [..]
    Feature table - what each instance really has
    ("-" means the bits exist in
    the shared layout but the manual lists them reserved, or the pin does not
    exist on the part):

      Instance   Chapter  CHx  CHxN      RCR  BRK  Slave/encoder  ETR pin  Burst
      TIM1       18       1-4  1N..3N    yes  yes  yes            yes      yes
      TIM8       18       1-4  1N..3N    yes  yes  yes            yes      yes
      TIM2       19       1-4  -         -    -    yes            yes (*)  yes
      TIM3       19       1-4  -         -    -    yes            yes      yes
      TIM4       19       1-4  -         -    -    yes            yes      yes
      TIM5       19       1-4  -         -    -    yes            -        yes
      TIM9       19       1-4  -         -    -    yes            -        yes
      TIM10      19       1-4  -         -    -    yes (**)       -        yes
      TIM11      19       1-4  -         -    -    yes (**)       -        yes
      TIM12      19       1-4  -         -    -    yes            -        yes
      TIM13      19       1-4  -         -    -    yes (**)       -        yes
      TIM14      19       1-4  -         -    -    yes (**)       -        yes
      TIM6       20       -    -         -    -    -              -        -
      TIM7       20       -    -         -    -    -              -        -

      (*)  TIM2 shares one pin between TIM2_CH1 and TIM2_ETR,
           so channel 1 and external clock mode 2 are exclusive.
      (**) TIM10, TIM11, TIM13 and TIM14 have a slave-mode controller but no
           internal trigger input at all: the manual's internal trigger table lists no
           TIM10_ITRx / TIM11_ITRx / TIM13_ITRx / TIM14_ITRx. Their TRGI can
           only come from TI1F_ED, TI1FP1 or TI2FP2. Their TRGO does feed
           TIM9 and TIM12 - but measured only with TRGO = OC1REF: with TRGO
           = update (MMS = 010, also through a UG) TIM9 / TIM12 saw nothing.

      Use @ref IS_TIM_CCXN_INSTANCE(), @ref IS_TIM_BREAK_INSTANCE(),
      @ref IS_TIM_REPETITION_COUNTER_INSTANCE(),
      @ref IS_TIM_ENCODER_INTERFACE_INSTANCE(), @ref IS_TIM_CC4_INSTANCE(),
      @ref IS_TIM_ETR_INSTANCE(), @ref IS_TIM_DMABURST_INSTANCE() and their
      neighbours to test a feature at compile time or at run time.

    [..]
    Internal trigger wiring - which timer drives ITR0..ITR3 of which
    (a timer not listed has no ITR inputs):

      Slave    ITR0    ITR1    ITR2    ITR3
      TIM1     TIM5    TIM2    TIM3    TIM4
      TIM2     TIM1    TIM8    TIM3    TIM4
      TIM3     TIM1    TIM2    TIM5    TIM4
      TIM4     TIM1    TIM2    TIM3    TIM8
      TIM5     TIM2    TIM3    TIM4    TIM8
      TIM8     TIM1    TIM2    TIM4    TIM5
      TIM9     TIM2    TIM3    TIM10   TIM11
      TIM12    TIM4    TIM5    TIM13   TIM14

      Measured (2026-10-16, both libraries): each of the 14 timers in turn
      sent an update TRGO (UG) to every slave and ITR; the table above is
      exactly what arrived. TIM10 / TIM11 / TIM13 / TIM14 only got through
      with TRGO = OC1REF (see (**) above).

    [..]
    DMA handshake numbers of the timer requests (reproduced in um324xf_ll_dma.h). A number is shared with other
    peripherals, so only one user of it may be selected at a time. Pass the
    number to LL_DMA_SetSourcePeriphRequest() / LL_DMA_SetDestinationPeriphRequest()
    on the controller named here:

      TIM1  on DMA2: CH1 1, 3 or 6 | CH2 2 or 6 | CH3 6 | CH4 4 |
                     UP 5 | TRIG 0 or 4 | COM 4
      TIM8  on DMA2: CH1 2 | CH2 2 or 3 | CH3 2 or 4 | CH4 7 |
                     UP 1 | TRIG 7 | COM 7
      TIM2  on DMA1: CH1 5 | CH2 6 | CH3 1 | CH4 6 or 7 | UP 1 or 7 | TRIG 10
      TIM3  on DMA1: CH1 4 | CH2 5 | CH3 7 | CH4 2 | UP 2 | TRIG 4
      TIM4  on DMA1: CH1 0 | CH2 3 | CH3 7 | CH4 8 | UP 6 | TRIG 9
      TIM5  on DMA1: CH1 2 | CH2 4 | CH3 0 | CH4 1 or 3 | UP 0 or 6 |
                     TRIG 1 or 3
      TIM6  on DMA1: UP 1
      TIM7  on DMA1: UP 2 or 4
      TIM9  on DMA2: CH1 10 | CH2 11 | CH3 12 | CH4 13 | UP 8 | TRIG 9
      TIM10 on DMA2: CH1 11 | CH2 12 | CH3 13 | CH4 8 | UP 9 | TRIG 10
      TIM11 on DMA2: CH1 12 | CH2 13 | CH3 8 | CH4 9 | UP 10 | TRIG 11
      TIM12 on DMA1: CH1 13 | CH2 8 | CH3 9 | CH4 10 | UP 11 | TRIG 12
      TIM13 on DMA1: CH1 8 | CH2 9 | CH3 10 | CH4 11 | UP 12 | TRIG 13
      TIM14 on DMA1: CH1 9 | CH2 10 | CH3 11 | CH4 12 | UP 13 | TRIG 8

    [..]
    Two ways to move data with a timer:
      (+) Single access - point the DMA channel at one register with
          @ref LL_TIM_DMA_GetRegAddr() or @ref LL_TIM_DMA_GetCCRAddr(). One
          request moves one word: the captured value out of TIM_CCRx, or a new
          compare value into it.
      (+) Burst access - point the DMA channel at TIM_DMAR
          (@ref LL_TIM_DMA_GetRegAddr() with @ref LL_TIM_DMA_REG_DMAR), set the
          first register and the length with @ref LL_TIM_ConfigDMABurst(). One
          event then moves up to 18 consecutive timer registers. The manual
          says a burst that would run past TIM_DMAR stops at the last
          register instead of wrapping (not what was measured, see below).
      (+) Measured on the board (TIM1 update request on DMA2 channel 0,
          2026-10-16, both libraries):
          (++) A single access needs TIM_DCR.DBL = 0 (its reset value). With
               DBL != 0 and the DMA channel pointed at TIM_CCRx (or at
               memory) instead of TIM_DMAR, the first update event moved the
               whole block at once (12 and 16 items).
          (++) One request moves one DMA burst: with the destination burst
               length at 1 each update moved one word, at 4 it moved four.
          (++) An update event that happens while the DMA channel is
               disabled but UDE is set leaves the request pending: the
               channel takes it within 14 to 27 CPU cycles of being enabled,
               in the middle of a period. Clearing UIF does not cancel it.
               Setting UDE after the update event (UIF still set) raises no
               request; the first item then moves at the next update.
          (++) The word reached its destination 18 to 29 timer clocks after
               the update event (288 MHz counter, polling included), one word
               per update event for PSC = 0, 1, 2, 3, 7 and 287.
          (++) With a repetition counter the request follows the update
               event: RCR = 2 moved one word every three periods.
      (+) Measured on the board (TIM8 burst through TIM_DMAR on DMA2 channel 0,
          2026-10-16, both libraries; N = DBL + 1 transfers, b = DMA burst
          length on the timer side):
          (++) Set the DMA burst length equal to N. With b = N each event
               moved exactly N words in register order (N = 4: CCR1..CCR4;
               N = 8: CR1..CCMR2). Since b can only be 1, 4, 8 or 16, an exact
               multi-register burst needs N = 4, 8 or 16.
          (++) With single requests (b = 1) one word fewer than N moved per
               event, reads and writes alike: N = 2 moved 1, 3 moved 2, 4
               moved 3 (CCR4 was never written), 8 moved 7; N = 1 moved 1.
          (++) With b > N the extra accesses all hit the last register of the
               window (N = 2, b = 4: CCR1, CCR2, CCR2, CCR2). With b < N
               (N = 5, b = 4) one burst of b words moved per event and the
               rest of the window was never reached.
          (++) Every event starts again at DBA: a DMA block that ended in the
               middle of a burst did not shift the next block.
          (++) A CPU read or write of TIM_DMAR with no burst running reached
               the last register of the window (DBA = CCR1, N = 4: CCR4).
          (++) A window running past TIM_DMAR was not cut short: DBA = CCR3,
               N = 8, b = 1 read 7 words - CCR3, CCR4, BDTR, DCR, then three
               zeros.
      (+) Measured on the board (PWM input on TIM4, TIM3 CH1 as the source on
          the same 288 MHz timer clock, 2026-10-16, both libraries):
          (++) In slave reset mode (TS = TI1FP1, SMS = 100) with PSC = 0 the
               captures are 2 short: CCR1 = period - 2 and CCR2 = high time
               - 2 timer clocks, for periods of 20 to 100000 clocks, with and
               without the input filter. The counter goes back to 0 two
               clocks after the edge: with a high time of 1 clock CCR2 held
               period - 1, the count before the reset. With PSC = 1 and 3 a
               period of 28800 clocks captured 14399 and 7199, that is
               (clocks - 2) / (PSC + 1). Without the slave mode the
               difference of two captures was exact (28800 and 7200).
          (++) The reset comes from TI1FP1, ahead of the capture prescaler:
               with IC1PSC = 2 or 8, CC1 fired on every 2nd or 8th rising edge
               but CCR1 still held ONE period.
          (++) ICxPSC written while CCxE = 0 held and worked once the channel
               was enabled (IC1PSC = 4: 25 captures in 100 periods). Clearing
               CCxE cleared that channel's ICxPSC only (CC2E 1 -> 0 cleared
               IC2PSC, not IC1PSC); writing TIM_CCER again with the same value
               changed nothing.
          (++) Reading TIM_CCR1 / TIM_CCR2 cleared CC1IF / CC2IF, not CC1OF /
               CC2OF. In slave reset mode every edge also set UIF and TIF.
      (+) Measured on the board (input capture on TIM4 CH1, TIM3 CH1 as the
          source on the same 288 MHz timer clock, 2026-10-16, both libraries):
          (++) Input filter: the shortest pulse that gets through is 1 clock
               without a filter, 3 / 4 / 9 clocks with fCK_INT N = 2 / 4 / 8,
               12 / 16 with fDTS/2 N = 6 / 8, 24 / 32 with fDTS/4, 64 with
               fDTS/8 N = 8 and 256 with fDTS/32 N = 8 (CKD = DIV1). Each
               threshold was sharp: one clock less and no pulse got through,
               at the threshold every pulse did. Low pulses behave the same.
          (++) The manual gives the IC1F settings 0001..0011 fSAMPLING =
               fCK_INT, but with CKD = DIV2 / DIV4 fCK_INT N = 8 needed 16 /
               32 clocks: they sample at fDTS. Without a filter ("sampled at
               fDTS") a 1-clock pulse was still captured with CKD = DIV4.
          (++) A free-running 32-bit counter wrapped without a hitch: eight
               captures 288000 clocks apart across 0xFFFFFFFF -> 0 all
               differed by 288000, and the wrap set UIF. IC1PSC = 2 / 4 / 8
               gave exactly 2 / 4 / 8 periods; without a filter a 10-clock
               period (28.8 MHz) was captured correctly.
      (+) Measured on the board (time base on TIM6 / TIM7, TIM3 and TIM1 for
          comparison, 2026-10-16, both libraries):
          (++) The timer kernel clock is the APB clock with no x2: with APB1 /
               APB2 divided by 1 / 2 / 4 all four timers counted at 1 / 0.5 /
               0.25 of the 288 MHz CPU clock. With TIM_CLK_SEL1 / SEL2 on the
               PLL0 output, TIM3 and TIM1 went back to 288 MHz with APB / 2,
               while TIM6 and TIM7 stayed on PCLK1. HCLK was left at the PLL0
               output (288 MHz), not halved as the manual's note has it.
          (++) @ref LL_TIM_Init() leaves UIF clear and PSC / ARR loaded; the
               first update comes one full period after CEN is set.
          (++) One-pulse mode: CEN clears about 5 timer clocks after the
               update event, so the counter rests at 5 (PSC = 0), 2 (PSC = 1)
               or 1 (PSC = 3), not at 0.
          (++) Without the ARR preload, a TIM_ARR written below the running
               count is passed: the counter goes on to 0xFFFFFFFF and wraps.
          (++) TIM6 / TIM7: TIM_ARR and TIM_CNT are 32 bits, TIM_PSC 16 bits.
      (+) Measured on the board (TIM3 -> TIM1 / TIM4 -> TIM8 in reset mode on
          ITR2, TRGO = OC2REF, 2026-10-16, both libraries):
          (++) A slave's output edge followed the master's TRGO edge by 20 to
               25 ns (about 6 to 7 timer clocks at 288 MHz), with PSC = 287
               and with PSC = 0; each level of a chain adds the same.
          (++) MSM on TIM3 and TIM4 changed no edge (5 ns resolution): TIM3
               is not a slave, and TIM4's TRGO is OC2REF, not a reset.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_TIM_H
#define UM324XF_LL_TIM_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (TIM1) || defined (TIM2) || defined (TIM3) || defined (TIM4) || \
    defined (TIM5) || defined (TIM6) || defined (TIM7) || defined (TIM8) || \
    defined (TIM9) || defined (TIM10) || defined (TIM11) || defined (TIM12) || \
    defined (TIM13) || defined (TIM14)

/** @defgroup TIM_LL TIM
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @defgroup TIM_LL_Private_Constants TIM Private Constants
  * @{
  */

/**
  * @brief  Byte offset of TIM_CCMR1 inside the timer register block.
  */
#define TIM_CCMR1_REG_OFFSET               0x18U

/**
  * @brief  Byte offset of TIM_CCR1 inside the timer register block.
  */
#define TIM_CCR1_REG_OFFSET                0x34U

/**
  * @brief  Every flag TIM_SR carries, on the instance that has the most of
  *         them. Bit 8 and bits 31:13 are reserved.
  */
#define TIM_SR_ALL_FLAGS                   (TIM_SR_UIF | TIM_SR_CC1IF | TIM_SR_CC2IF | \
                                            TIM_SR_CC3IF | TIM_SR_CC4IF | TIM_SR_COMIF | \
                                            TIM_SR_TIF | TIM_SR_BIF | TIM_SR_CC1OF | \
                                            TIM_SR_CC2OF | TIM_SR_CC3OF | TIM_SR_CC4OF)

/**
  * @brief  Every event TIM_EGR can raise.
  */
#define TIM_EGR_ALL_EVENTS                 (TIM_EGR_UG | TIM_EGR_CC1G | TIM_EGR_CC2G | \
                                            TIM_EGR_CC3G | TIM_EGR_CC4G | TIM_EGR_COMG | \
                                            TIM_EGR_TG | TIM_EGR_BG)

/**
  * @brief  Distance in bits between the control group of one channel and the
  *         next one inside TIM_CCER (CC1E at 0, CC2E at 4, ...).
  */
#define TIM_CCER_CHANNEL_STEP              4U

/**
  * @brief  Distance in bits between the two channel halves of one TIM_CCMRx.
  */
#define TIM_CCMR_CHANNEL_STEP              8U

/**
  * @brief  Every bit one channel owns inside its TIM_CCMRx half, before the
  *         shift: CCxS, then ICxPSC / ICxF for an input or OCxFE / OCxPE /
  *         OCxM / OCxCE for an output - the same eight bits, read two ways.
  */
#define TIM_CCMR_CHANNEL_FIELD             0xFFU

/**
  * @brief  Every bit one channel owns inside TIM_CCER, before the shift:
  *         CCxE, CCxP, CCxNE and CCxNP.
  */
#define TIM_CCER_CHANNEL_FIELD             (TIM_CCER_CC1E | TIM_CCER_CC1P | \
                                            TIM_CCER_CC1NE | TIM_CCER_CC1NP)

/**
  * @brief  Every output / capture enable of TIM_CCER, all four channels.
  */
#define TIM_CCER_ALL_ENABLES               (TIM_CCER_CC1E | TIM_CCER_CC1NE | \
                                            TIM_CCER_CC2E | TIM_CCER_CC2NE | \
                                            TIM_CCER_CC3E | TIM_CCER_CC3NE | \
                                            TIM_CCER_CC4E)

/**
  * @brief  Distance in bits between the idle-state pair of one channel and the
  *         next one inside TIM_CR2 (OIS1 at 8, OIS1N at 9, OIS2 at 10, ...).
  */
#define TIM_CR2_IDLE_CHANNEL_STEP          2U

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup TIM_LL_Private_Macros TIM Private Macros
  * @{
  */

/**
  * @brief  Address of the TIM_CCMRx register that holds channel @p __CH__.
  * @note   Channels 1 and 2 live in TIM_CCMR1, channels 3 and 4 in TIM_CCMR2.
  *         Computed with pointer arithmetic on uint8_t so that no integer ever
  *         has to hold an address.
  */
#define TIM_CCMR_REG(__TIMx__, __CH__)                                         \
  ((__IO uint32_t *)(void *)((uint8_t *)(__TIMx__) + TIM_CCMR1_REG_OFFSET      \
                             + (((__CH__) >> 1U) * 4U)))

/**
  * @brief  Read-only flavour of @ref TIM_CCMR_REG.
  */
#define TIM_CCMR_REG_RO(__TIMx__, __CH__)                                      \
  ((const __IO uint32_t *)(const void *)((const uint8_t *)(__TIMx__)           \
                                         + TIM_CCMR1_REG_OFFSET               \
                                         + (((__CH__) >> 1U) * 4U)))

/**
  * @brief  Address of the TIM_CCRx register of channel @p __CH__.
  */
#define TIM_CCR_REG(__TIMx__, __CH__)                                          \
  ((__IO uint32_t *)(void *)((uint8_t *)(__TIMx__) + TIM_CCR1_REG_OFFSET       \
                             + ((__CH__) * 4U)))

/**
  * @brief  Read-only flavour of @ref TIM_CCR_REG.
  */
#define TIM_CCR_REG_RO(__TIMx__, __CH__)                                       \
  ((const __IO uint32_t *)(const void *)((const uint8_t *)(__TIMx__)           \
                                         + TIM_CCR1_REG_OFFSET                \
                                         + ((__CH__) * 4U)))

/**
  * @brief  Bit position of CCxE for channel @p __CH__ inside TIM_CCER.
  */
#define TIM_CCER_SHIFT(__CH__)             ((__CH__) * TIM_CCER_CHANNEL_STEP)

/**
  * @brief  Bit position of the channel half of @p __CH__ inside its TIM_CCMRx.
  */
#define TIM_CCMR_SHIFT(__CH__)             (((__CH__) & 1U) * TIM_CCMR_CHANNEL_STEP)

/**
  * @brief  Bit position of OISx for channel @p __CH__ inside TIM_CR2.
  */
#define TIM_CR2_OIS_SHIFT(__CH__)                                              \
  (TIM_CR2_OIS1_Pos + ((__CH__) * TIM_CR2_IDLE_CHANNEL_STEP))

/**
  * @}
  */

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup TIM_LL_ES_INIT TIM Exported Init structures
  * @{
  */

/**
  * @brief  LL TIM time-base init structure definition
  */
typedef struct
{
  uint32_t Prescaler;             /*!< Division factor minus one applied to the timer clock.
                                       This parameter must be a value between 0 and 0xFFFF; the counter
                                       clock is fCK_PSC / (Prescaler + 1).

                                       This field can be modified afterwards using unitary function @ref LL_TIM_SetPrescaler(). */

  uint32_t CounterMode;           /*!< Counting direction and alignment.
                                       This parameter can be a value of @ref TIM_LL_EC_COUNTERMODE.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_SetCounterMode(). */

  uint32_t Autoreload;            /*!< Value the counter is compared against before it restarts.
                                       This parameter must be a value between 0 and 0xFFFFFFFF on every
                                       instance of this part.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_SetAutoReload(). */

  uint32_t ClockDivision;         /*!< Ratio between the timer clock and the dead-time / digital filter
                                       clock tDTS.
                                       This parameter can be a value of @ref TIM_LL_EC_CLOCKDIVISION.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_SetClockDivision(). */

  uint32_t RepetitionCounter;     /*!< Number of counter overflows or underflows to skip before an update
                                       event is raised; an update happens every RepetitionCounter + 1 of them.
                                       This parameter must be a value between 0 and 0xFF and must be 0 on
                                       an instance without a repetition counter.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_SetRepetitionCounter(). */
} LL_TIM_InitTypeDef;

/**
  * @brief  LL TIM output compare init structure definition
  */
typedef struct
{
  uint32_t OCMode;                /*!< Behaviour of OCxREF when the counter matches the compare value.
                                       This parameter can be a value of @ref TIM_LL_EC_OCMODE.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_OC_SetMode(). */

  uint32_t OCState;               /*!< Whether the main output of the channel is enabled.
                                       This parameter can be a value of @ref TIM_LL_EC_OCSTATE.

                                       This field can be modified afterwards using unitary functions @ref LL_TIM_CC_EnableChannel() and @ref LL_TIM_CC_DisableChannel(). */

  uint32_t OCNState;              /*!< Whether the complementary output of the channel is enabled.
                                       This parameter can be a value of @ref TIM_LL_EC_OCSTATE and must be
                                       @ref LL_TIM_OCSTATE_DISABLE on a channel without a complementary output.

                                       This field can be modified afterwards using unitary functions @ref LL_TIM_CC_EnableComplementaryChannel() and @ref LL_TIM_CC_DisableComplementaryChannel(). */

  uint32_t CompareValue;          /*!< Value written into TIM_CCRx.
                                       This parameter must be a value between 0 and 0xFFFFFFFF.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_OC_SetCompare(). */

  uint32_t OCPolarity;            /*!< Polarity of the main output.
                                       This parameter can be a value of @ref TIM_LL_EC_OCPOLARITY.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_OC_SetPolarity(). */

  uint32_t OCNPolarity;           /*!< Polarity of the complementary output.
                                       This parameter can be a value of @ref TIM_LL_EC_OCPOLARITY.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_OC_SetComplementaryPolarity(). */

  uint32_t OCIdleState;           /*!< Level the main output takes while MOE is 0.
                                       This parameter can be a value of @ref TIM_LL_EC_OCIDLESTATE.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_OC_SetIdleState(). */

  uint32_t OCNIdleState;          /*!< Level the complementary output takes while MOE is 0.
                                       This parameter can be a value of @ref TIM_LL_EC_OCIDLESTATE.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_OC_SetComplementaryIdleState(). */
} LL_TIM_OC_InitTypeDef;

/**
  * @brief  LL TIM input capture init structure definition
  */
typedef struct
{
  uint32_t ICPolarity;            /*!< Edge of the input the capture happens on.
                                       This parameter can be a value of @ref TIM_LL_EC_IC_POLARITY.
                                       @ref LL_TIM_IC_POLARITY_BOTHEDGE is honoured by @ref LL_TIM_IC_Init()
                                       and @ref LL_TIM_CC_SwitchInit() through the trigger path (TI1F_ED on
                                       TRC), channels 1 to 3 only; it is not a CCER value.

                                       A rising or falling edge can be modified afterwards using unitary function @ref LL_TIM_IC_SetPolarity(). */

  uint32_t ICActiveInput;         /*!< Which input feeds the capture unit: its own TIx, the neighbouring
                                       TIx, or TRC. Ignored, and forced to TRC, with
                                       @ref LL_TIM_IC_POLARITY_BOTHEDGE.
                                       This parameter can be a value of @ref TIM_LL_EC_ACTIVEINPUT.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_IC_SetActiveInput(). */

  uint32_t ICPrescaler;           /*!< Number of input events per capture.
                                       This parameter can be a value of @ref TIM_LL_EC_ICPSC.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_IC_SetPrescaler(). */

  uint32_t ICFilter;              /*!< Sampling clock and length of the digital filter on the input.
                                       This parameter can be a value of @ref TIM_LL_EC_IC_FILTER.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_IC_SetFilter(). */
} LL_TIM_IC_InitTypeDef;

/**
  * @brief  LL TIM encoder interface init structure definition
  */
typedef struct
{
  uint32_t EncoderMode;           /*!< Which input edges the counter follows.
                                       This parameter can be a value of @ref TIM_LL_EC_ENCODERMODE.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_SetEncoderMode(). */

  uint32_t IC1Polarity;           /*!< Active edge of TI1.
                                       This parameter can be a value of @ref TIM_LL_EC_IC_POLARITY and must
                                       not be @ref LL_TIM_IC_POLARITY_BOTHEDGE.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_IC_SetPolarity(). */

  uint32_t IC1ActiveInput;        /*!< Input feeding capture unit 1.
                                       This parameter can be a value of @ref TIM_LL_EC_ACTIVEINPUT.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_IC_SetActiveInput(). */

  uint32_t IC1Prescaler;          /*!< Prescaler of capture unit 1, normally @ref LL_TIM_ICPSC_DIV1.
                                       This parameter can be a value of @ref TIM_LL_EC_ICPSC.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_IC_SetPrescaler(). */

  uint32_t IC1Filter;             /*!< Digital filter on TI1.
                                       This parameter can be a value of @ref TIM_LL_EC_IC_FILTER.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_IC_SetFilter(). */

  uint32_t IC2Polarity;           /*!< Active edge of TI2.
                                       This parameter can be a value of @ref TIM_LL_EC_IC_POLARITY and must
                                       not be @ref LL_TIM_IC_POLARITY_BOTHEDGE.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_IC_SetPolarity(). */

  uint32_t IC2ActiveInput;        /*!< Input feeding capture unit 2.
                                       This parameter can be a value of @ref TIM_LL_EC_ACTIVEINPUT.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_IC_SetActiveInput(). */

  uint32_t IC2Prescaler;          /*!< Prescaler of capture unit 2, normally @ref LL_TIM_ICPSC_DIV1.
                                       This parameter can be a value of @ref TIM_LL_EC_ICPSC.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_IC_SetPrescaler(). */

  uint32_t IC2Filter;             /*!< Digital filter on TI2.
                                       This parameter can be a value of @ref TIM_LL_EC_IC_FILTER.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_IC_SetFilter(). */
} LL_TIM_ENCODER_InitTypeDef;

/**
  * @brief  LL TIM break and dead-time init structure definition
  * @note   Every field of this structure lands in the one register TIM_BDTR,
  *         whose LOCK field freezes itself and part of its neighbours on the
  *         first write. Fill the whole structure, call
  *         @ref LL_TIM_BDTR_Init() once, and do not expect a second call to
  *         change anything the lock level covers.
  */
typedef struct
{
  uint32_t OSSRState;             /*!< What a disabled output does while MOE is 1.
                                       This parameter can be a value of @ref TIM_LL_EC_OSSR.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_SetOffStateRun(). */

  uint32_t OSSIState;             /*!< What a disabled output does while MOE is 0.
                                       This parameter can be a value of @ref TIM_LL_EC_OSSI.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_SetOffStateIdle(). */

  uint32_t LockLevel;             /*!< Write-protection level of TIM_BDTR and its neighbours.
                                       This parameter can be a value of @ref TIM_LL_EC_LOCKLEVEL.

                                       This field cannot be modified afterwards: the manual makes
                                       LOCK unwritable once it has been written with any value. */

  uint32_t DeadTime;              /*!< Raw DTG[7:0] encoding of the dead time.
                                       This parameter must be a value between 0 and 0xFF; use
                                       @ref __LL_TIM_CALC_DEADTIME() to turn nanoseconds into it.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_OC_SetDeadTime(). */

  uint32_t BreakState;            /*!< Whether the break input is allowed to disable the outputs.
                                       This parameter can be a value of @ref TIM_LL_EC_BREAK_ENABLE.

                                       This field can be modified afterwards using unitary functions @ref LL_TIM_EnableBRK() and @ref LL_TIM_DisableBRK(). */

  uint32_t BreakPolarity;         /*!< Level of the break input that means "braking".
                                       This parameter can be a value of @ref TIM_LL_EC_BREAK_POLARITY.

                                       This field can be modified afterwards using unitary function @ref LL_TIM_SetBreakPolarity(). */

  uint32_t AutomaticOutput;       /*!< Whether MOE comes back by itself at the next update event.
                                       This parameter can be a value of @ref TIM_LL_EC_AUTOMATICOUTPUT.

                                       This field can be modified afterwards using unitary functions @ref LL_TIM_EnableAutomaticOutput() and @ref LL_TIM_DisableAutomaticOutput(). */
} LL_TIM_BDTR_InitTypeDef;

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/** @defgroup TIM_LL_ES_SWITCH TIM Exported direction-switch structure
  * @{
  */

/**
  * @brief  Register words of one channel in its two directions, ready to be
  *         written.
  * @note   Filled by @ref LL_TIM_CC_SwitchInit() (USE_FULL_LL_DRIVER) and
  *         consumed by @ref LL_TIM_CC_SwitchToInput() /
  *         @ref LL_TIM_CC_SwitchToOutput(), which write the words and read
  *         nothing. The words cover the WHOLE of TIM_CCER and of the TIM_CCMRx
  *         that holds the channel, so they also carry the state of the other
  *         channels as it was when the structure was filled: those channels
  *         must stay unused, or the structure must be filled again.
  */
typedef struct
{
  TIM_TypeDef   *Instance;        /*!< The timer */

  __IO uint32_t *CCMRx;           /*!< TIM_CCMR1 for channel 1 or 2, TIM_CCMR2 for channel 3 or 4 */

  __IO uint32_t *CCRx;            /*!< TIM_CCRx of the channel */

  uint32_t       CCMROutput;      /*!< TIM_CCMRx for the output phase, OCxPE as it was configured */

  uint32_t       CCMROutputDirect;/*!< The same word with OCxPE cleared, so that CompareIdle lands in the
                                       shadow register at once */

  uint32_t       CCMRInput;       /*!< TIM_CCMRx for the input phase: input selection, prescaler and filter */

  uint32_t       SMCRTrigger;     /*!< TIM_SMCR as configured but with TS = ITR0 - written before CCMRInput,
                                       because CCxS = TRC only accepts a write while TS selects an internal
                                       trigger; equal to SMCRInput when the input phase is not both-edge */

  uint32_t       SMCRInput;       /*!< TIM_SMCR for the input phase (TS = TI1F_ED for both edges) - written
                                       after CCMRInput */

  uint32_t       CCERDisabled;    /*!< TIM_CCER with every bit of the channel cleared - written first in
                                       both directions, because CCxS only accepts a write while CCxE is 0 */

  uint32_t       CCEROutput;      /*!< TIM_CCER for the output phase: CCxE, CCxP and CCxNP as configured */

  uint32_t       CCERInput;       /*!< TIM_CCER for the input phase: CCxE, plus CCxP for a falling edge */

  uint32_t       CompareIdle;     /*!< TIM_CCRx value the output restarts from */

  uint32_t       SRClear;         /*!< TIM_SR word that clears CCxIF and CCxOF and keeps every other flag
                                       (TIM_SR is write-0-to-clear) */
} LL_TIM_CC_SwitchTypeDef;

/**
  * @}
  */

/* Exported constants --------------------------------------------------------*/
/** @defgroup TIM_LL_Exported_Constants TIM Exported Constants
  * @{
  */

/** @defgroup TIM_LL_EC_CHANNEL Capture/compare channel
  * @{
  */
#define LL_TIM_CHANNEL_CH1                 0x00000000U /*!< Capture/compare channel 1 */
#define LL_TIM_CHANNEL_CH2                 0x00000001U /*!< Capture/compare channel 2 */
#define LL_TIM_CHANNEL_CH3                 0x00000002U /*!< Capture/compare channel 3 */
#define LL_TIM_CHANNEL_CH4                 0x00000003U /*!< Capture/compare channel 4 */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_GET_FLAG Get flags defines
  * @{
  */
#define LL_TIM_SR_UIF                      TIM_SR_UIF    /*!< Update interrupt flag */
#define LL_TIM_SR_CC1IF                    TIM_SR_CC1IF  /*!< Capture/compare 1 interrupt flag */
#define LL_TIM_SR_CC2IF                    TIM_SR_CC2IF  /*!< Capture/compare 2 interrupt flag */
#define LL_TIM_SR_CC3IF                    TIM_SR_CC3IF  /*!< Capture/compare 3 interrupt flag */
#define LL_TIM_SR_CC4IF                    TIM_SR_CC4IF  /*!< Capture/compare 4 interrupt flag */
#define LL_TIM_SR_COMIF                    TIM_SR_COMIF  /*!< Commutation interrupt flag, advanced timers only */
#define LL_TIM_SR_TIF                      TIM_SR_TIF    /*!< Trigger interrupt flag */
#define LL_TIM_SR_BIF                      TIM_SR_BIF    /*!< Break interrupt flag, advanced timers only */
#define LL_TIM_SR_CC1OF                    TIM_SR_CC1OF  /*!< Capture/compare 1 over-capture flag */
#define LL_TIM_SR_CC2OF                    TIM_SR_CC2OF  /*!< Capture/compare 2 over-capture flag */
#define LL_TIM_SR_CC3OF                    TIM_SR_CC3OF  /*!< Capture/compare 3 over-capture flag */
#define LL_TIM_SR_CC4OF                    TIM_SR_CC4OF  /*!< Capture/compare 4 over-capture flag */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_IT IT defines
  * @{
  */
#define LL_TIM_DIER_UIE                    TIM_DIER_UIE    /*!< Update interrupt enable */
#define LL_TIM_DIER_CC1IE                  TIM_DIER_CC1IE  /*!< Capture/compare 1 interrupt enable */
#define LL_TIM_DIER_CC2IE                  TIM_DIER_CC2IE  /*!< Capture/compare 2 interrupt enable */
#define LL_TIM_DIER_CC3IE                  TIM_DIER_CC3IE  /*!< Capture/compare 3 interrupt enable */
#define LL_TIM_DIER_CC4IE                  TIM_DIER_CC4IE  /*!< Capture/compare 4 interrupt enable */
#define LL_TIM_DIER_COMIE                  TIM_DIER_COMIE  /*!< Commutation interrupt enable, advanced timers only */
#define LL_TIM_DIER_TIE                    TIM_DIER_TIE    /*!< Trigger interrupt enable */
#define LL_TIM_DIER_BIE                    TIM_DIER_BIE    /*!< Break interrupt enable, advanced timers only */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_UPDATESOURCE Update source
  * @{
  */
#define LL_TIM_UPDATESOURCE_REGULAR        0x00000000U /*!< Counter overflow/underflow, the UG bit and a slave-controller update all raise an update event */
#define LL_TIM_UPDATESOURCE_COUNTER        TIM_CR1_URS /*!< Only counter overflow/underflow raises an update event */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_ONEPULSEMODE One pulse mode
  * @{
  */
#define LL_TIM_ONEPULSEMODE_SINGLE         TIM_CR1_OPM /*!< The counter clears CEN and stops at the next update event. Measured: the pulse lasts TIM_ARR + 1 - TIM_CCRx counts; the counter then rests near 0, so a PWM mode 1 output (CNT < CCRx) goes back to its active level and stays there. Measured: CEN clears about 5 timer clocks after the update event - the counter rests at 5 with PSC = 0, 2 with PSC = 1, 1 with PSC = 3, 0 with PSC = 7 (TIM3, TIM6) */
#define LL_TIM_ONEPULSEMODE_REPETITIVE     0x00000000U /*!< The counter keeps running across update events */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_COUNTERMODE Counter mode
  * @{
  */
#define LL_TIM_COUNTERMODE_UP              0x00000000U      /*!< Edge-aligned, counter counts up */
#define LL_TIM_COUNTERMODE_DOWN            TIM_CR1_DIR      /*!< Edge-aligned, counter counts down. Measured: PWM mode 1 is high for CCRx + 1 counts (one more than counting up) */
#define LL_TIM_COUNTERMODE_CENTER_DOWN     TIM_CR1_CMS_0    /*!< Centre-aligned mode 1: output compare flags set while counting down */
#define LL_TIM_COUNTERMODE_CENTER_UP       TIM_CR1_CMS_1    /*!< Centre-aligned mode 2: output compare flags set while counting up */
#define LL_TIM_COUNTERMODE_CENTER_UP_DOWN  TIM_CR1_CMS      /*!< Centre-aligned mode 3: output compare flags set in both directions. Measured (centre-aligned): the period is 2 x TIM_ARR counts and PWM mode 1 is high for 2 x CCRx, centred - duty CCRx / ARR */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_CLOCKDIVISION Clock division
  * @{
  */
#define LL_TIM_CLOCKDIVISION_DIV1          0x00000000U   /*!< tDTS = tCK_INT */
#define LL_TIM_CLOCKDIVISION_DIV2          TIM_CR1_CKD_0 /*!< tDTS = 2 * tCK_INT */
#define LL_TIM_CLOCKDIVISION_DIV4          TIM_CR1_CKD_1 /*!< tDTS = 4 * tCK_INT */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_COUNTERDIRECTION Counter direction
  * @{
  */
#define LL_TIM_COUNTERDIRECTION_UP         0x00000000U /*!< The counter is counting up */
#define LL_TIM_COUNTERDIRECTION_DOWN       TIM_CR1_DIR /*!< The counter is counting down */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_CCUPDATESOURCE Capture/compare update source
  * @{
  */
#define LL_TIM_CCUPDATESOURCE_COMG_ONLY    0x00000000U /*!< Preloaded CCxE, CCxNE and OCxM move to their shadow on a software COMG only */
#define LL_TIM_CCUPDATESOURCE_COMG_AND_TRGI TIM_CR2_CCUS /*!< ... on a software COMG or on a rising edge of TRGI */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_CCDMAREQUEST Capture/compare DMA request source
  * @{
  */
#define LL_TIM_CCDMAREQUEST_CC             0x00000000U /*!< A CCx event raises the CCx DMA request */
#define LL_TIM_CCDMAREQUEST_UPDATE         TIM_CR2_CCDS /*!< An update event raises the CCx DMA request */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_LOCKLEVEL Lock level
  * @{
  */
#define LL_TIM_LOCKLEVEL_OFF               0x00000000U     /*!< No write protection */
#define LL_TIM_LOCKLEVEL_1                 TIM_BDTR_LOCK_0 /*!< DTG, OISx, OISxN, BKE, BKP and AOE become read-only */
#define LL_TIM_LOCKLEVEL_2                 TIM_BDTR_LOCK_1 /*!< Level 1 plus CCxP, CCxNP, OSSR and OSSI */
#define LL_TIM_LOCKLEVEL_3                 TIM_BDTR_LOCK   /*!< Level 2 plus OCxM and OCxPE of every channel set to output */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_OCSTATE Output configuration state
  * @{
  */
#define LL_TIM_OCSTATE_DISABLE             0x00000000U /*!< The output is not driven by the timer */
#define LL_TIM_OCSTATE_ENABLE              0x00000001U /*!< The output is driven by the timer */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_OCMODE Output configuration mode
  * @{
  */
#define LL_TIM_OCMODE_FROZEN               0x00000000U                                         /*!< The comparison does not touch the output */
#define LL_TIM_OCMODE_ACTIVE               TIM_CCMR1_OC1M_0                                    /*!< OCxREF goes high on a match */
#define LL_TIM_OCMODE_INACTIVE             TIM_CCMR1_OC1M_1                                    /*!< OCxREF goes low on a match */
#define LL_TIM_OCMODE_TOGGLE               (TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1M_0)               /*!< OCxREF toggles on a match */
#define LL_TIM_OCMODE_FORCED_INACTIVE      TIM_CCMR1_OC1M_2                                    /*!< OCxREF forced low, the comparison keeps running */
#define LL_TIM_OCMODE_FORCED_ACTIVE        (TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1M_0)               /*!< OCxREF forced high, the comparison keeps running */
#define LL_TIM_OCMODE_PWM1                 (TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1M_1)               /*!< PWM mode 1: counting up, OCxREF is high while CNT < CCRx. Measured: CCRx = 0 gives 0 %, CCRx >= ARR + 1 gives 100 %; counting down it is high for CCRx + 1 counts */
#define LL_TIM_OCMODE_PWM2                 TIM_CCMR1_OC1M                                      /*!< PWM mode 2: counting up, OCxREF is low while CNT < CCRx. Measured: the exact inverse of PWM mode 1 */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_OCPOLARITY Output configuration polarity
  * @{
  */
#define LL_TIM_OCPOLARITY_HIGH             0x00000000U   /*!< OCx follows OCxREF; on a complementary output, OCxN is OCxREF inverted, which is the usual pairing */
#define LL_TIM_OCPOLARITY_LOW              TIM_CCER_CC1P /*!< OCx is OCxREF inverted; on a complementary output, OCxN follows OCxREF */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_OCIDLESTATE Output configuration idle state
  * @{
  */
#define LL_TIM_OCIDLESTATE_LOW             0x00000000U /*!< The output is low while MOE is 0 */
#define LL_TIM_OCIDLESTATE_HIGH            0x00000001U /*!< The output is high while MOE is 0 */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_ACTIVEINPUT Active input selection
  * @{
  */
#define LL_TIM_ACTIVEINPUT_DIRECTTI        TIM_CCMR1_CC1S_0 /*!< ICx is mapped on its own TIx (direct) */
#define LL_TIM_ACTIVEINPUT_INDIRECTTI      TIM_CCMR1_CC1S_1 /*!< ICx is mapped on the other TIx of the pair (indirect) */
#define LL_TIM_ACTIVEINPUT_TRC             TIM_CCMR1_CC1S   /*!< ICx is mapped on TRC, the selected internal trigger */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_ICPSC Input capture prescaler
  * @{
  */
#define LL_TIM_ICPSC_DIV1                  0x00000000U        /*!< Capture on every input event */
#define LL_TIM_ICPSC_DIV2                  TIM_CCMR1_IC1PSC_0 /*!< Capture on every second input event */
#define LL_TIM_ICPSC_DIV4                  TIM_CCMR1_IC1PSC_1 /*!< Capture on every fourth input event */
#define LL_TIM_ICPSC_DIV8                  TIM_CCMR1_IC1PSC   /*!< Capture on every eighth input event */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_IC_FILTER Input capture filter
  * @{
  */
#define LL_TIM_IC_FILTER_FDIV1             0x00000000U                                              /*!< No filter, sampled at fDTS (manual). Measured: a 1-clock pulse is captured, also with CKD = DIV4 */
#define LL_TIM_IC_FILTER_FDIV1_N2          TIM_CCMR1_IC1F_0                                         /*!< fSAMPLING = fCK_INT, N = 2. Measured (CKD = DIV1): pulses of 3 clocks pass, 2 are rejected */
#define LL_TIM_IC_FILTER_FDIV1_N4          TIM_CCMR1_IC1F_1                                         /*!< fSAMPLING = fCK_INT, N = 4. Measured (CKD = DIV1): pulses of 4 clocks pass, 3 are rejected */
#define LL_TIM_IC_FILTER_FDIV1_N8          (TIM_CCMR1_IC1F_1 | TIM_CCMR1_IC1F_0)                    /*!< fSAMPLING = fCK_INT, N = 8. Measured: pulses of 9 clocks pass, 8 are rejected (CKD = DIV1); with CKD = DIV2 / DIV4 it takes 16 / 32 clocks - these fCK_INT settings follow fDTS */
#define LL_TIM_IC_FILTER_FDIV2_N6          TIM_CCMR1_IC1F_2                                         /*!< fSAMPLING = fDTS/2, N = 6. Measured (CKD = DIV1): 12 clocks pass, 11 are rejected */
#define LL_TIM_IC_FILTER_FDIV2_N8          (TIM_CCMR1_IC1F_2 | TIM_CCMR1_IC1F_0)                    /*!< fSAMPLING = fDTS/2, N = 8. Measured: 16 clocks pass, 15 are rejected (CKD = DIV1); 32 with CKD = DIV2 */
#define LL_TIM_IC_FILTER_FDIV4_N6          (TIM_CCMR1_IC1F_2 | TIM_CCMR1_IC1F_1)                    /*!< fSAMPLING = fDTS/4, N = 6. Measured (CKD = DIV1): 24 clocks pass, 23 are rejected */
#define LL_TIM_IC_FILTER_FDIV4_N8          (TIM_CCMR1_IC1F_2 | TIM_CCMR1_IC1F_1 | TIM_CCMR1_IC1F_0) /*!< fSAMPLING = fDTS/4, N = 8. Measured (CKD = DIV1): 32 clocks pass, 31 are rejected */
#define LL_TIM_IC_FILTER_FDIV8_N6          TIM_CCMR1_IC1F_3                                         /*!< fSAMPLING = fDTS/8, N = 6 */
#define LL_TIM_IC_FILTER_FDIV8_N8          (TIM_CCMR1_IC1F_3 | TIM_CCMR1_IC1F_0)                    /*!< fSAMPLING = fDTS/8, N = 8. Measured (CKD = DIV1): 64 clocks pass, 63 are rejected */
#define LL_TIM_IC_FILTER_FDIV16_N5         (TIM_CCMR1_IC1F_3 | TIM_CCMR1_IC1F_1)                    /*!< fSAMPLING = fDTS/16, N = 5 */
#define LL_TIM_IC_FILTER_FDIV16_N6         (TIM_CCMR1_IC1F_3 | TIM_CCMR1_IC1F_1 | TIM_CCMR1_IC1F_0) /*!< fSAMPLING = fDTS/16, N = 6 */
#define LL_TIM_IC_FILTER_FDIV16_N8         (TIM_CCMR1_IC1F_3 | TIM_CCMR1_IC1F_2)                    /*!< fSAMPLING = fDTS/16, N = 8 */
#define LL_TIM_IC_FILTER_FDIV32_N5         (TIM_CCMR1_IC1F_3 | TIM_CCMR1_IC1F_2 | TIM_CCMR1_IC1F_0) /*!< fSAMPLING = fDTS/32, N = 5 */
#define LL_TIM_IC_FILTER_FDIV32_N6         (TIM_CCMR1_IC1F_3 | TIM_CCMR1_IC1F_2 | TIM_CCMR1_IC1F_1) /*!< fSAMPLING = fDTS/32, N = 6 */
#define LL_TIM_IC_FILTER_FDIV32_N8         TIM_CCMR1_IC1F                                           /*!< fSAMPLING = fDTS/32, N = 8. Measured (CKD = DIV1): 256 clocks pass, 254 are rejected */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_IC_POLARITY Input capture polarity
  * @{
  */
#define LL_TIM_IC_POLARITY_RISING          0x00000000U                        /*!< Capture on the rising edge, {CCxNP,CCxP} = 00 */
#define LL_TIM_IC_POLARITY_FALLING         TIM_CCER_CC1P                      /*!< Capture on the falling edge, {CCxNP,CCxP} = 01 */
#define LL_TIM_IC_POLARITY_BOTHEDGE        (TIM_CCER_CC1P | TIM_CCER_CC1NP)   /*!< Capture on both edges. A request code for LL_TIM_IC_Init() / LL_TIM_CC_SwitchInit(), which route TI1F_ED to the channel through TRC (channels 1..3 only, one per timer, never in encoder mode); {CCxNP,CCxP} = 11 itself does not capture both edges on this part, so LL_TIM_IC_Config() / LL_TIM_IC_SetPolarity() must not be given it */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_CLOCKSOURCE Clock source
  * @{
  */
#define LL_TIM_CLOCKSOURCE_INTERNAL        0x00000000U                                    /*!< The internal timer clock drives the prescaler */
#define LL_TIM_CLOCKSOURCE_EXT_MODE1       (TIM_SMCR_SMS_2 | TIM_SMCR_SMS_1 | TIM_SMCR_SMS_0) /*!< External clock mode 1: the active edge of TRGI drives the counter */
#define LL_TIM_CLOCKSOURCE_EXT_MODE2       TIM_SMCR_ECE                                   /*!< External clock mode 2: the active edge of ETRF drives the counter */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_ENCODERMODE Encoder mode
  * @{
  */
#define LL_TIM_ENCODERMODE_X2_TI1          TIM_SMCR_SMS_0                     /*!< Encoder mode 1: count on TI2FP1 edges, direction from the TI1FP2 level */
#define LL_TIM_ENCODERMODE_X2_TI2          TIM_SMCR_SMS_1                     /*!< Encoder mode 2: count on TI1FP2 edges, direction from the TI2FP1 level */
#define LL_TIM_ENCODERMODE_X4_TI12         (TIM_SMCR_SMS_1 | TIM_SMCR_SMS_0)  /*!< Encoder mode 3: count on both TI1FP1 and TI2FP2 edges */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_TRGO Trigger output
  * @{
  */
#define LL_TIM_TRGO_RESET                  0x00000000U                        /*!< TRGO is the UG bit of TIM_EGR */
#define LL_TIM_TRGO_ENABLE                 TIM_CR2_MMS_0                      /*!< TRGO is the counter enable signal, CEN or an external trigger */
#define LL_TIM_TRGO_UPDATE                 TIM_CR2_MMS_1                      /*!< TRGO is the update event */
#define LL_TIM_TRGO_CC1IF                  (TIM_CR2_MMS_1 | TIM_CR2_MMS_0)    /*!< TRGO is a pulse when CC1IF is set */
#define LL_TIM_TRGO_OC1REF                 TIM_CR2_MMS_2                      /*!< TRGO is OC1REF */
#define LL_TIM_TRGO_OC2REF                 (TIM_CR2_MMS_2 | TIM_CR2_MMS_0)    /*!< TRGO is OC2REF */
#define LL_TIM_TRGO_OC3REF                 (TIM_CR2_MMS_2 | TIM_CR2_MMS_1)    /*!< TRGO is OC3REF */
#define LL_TIM_TRGO_OC4REF                 TIM_CR2_MMS                        /*!< TRGO is OC4REF */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_SLAVEMODE Slave mode
  * @{
  */
#define LL_TIM_SLAVEMODE_DISABLED          0x00000000U                        /*!< Slave mode off: the prescaler runs from the internal clock as soon as CEN is set */
#define LL_TIM_SLAVEMODE_RESET             TIM_SMCR_SMS_2                     /*!< A rising edge of TRGI re-initialises the counter and raises an update. Measured (PSC = 0): the counter is back at 0 two clocks after the edge, so the next capture reads the interval - 2 */
#define LL_TIM_SLAVEMODE_GATED             (TIM_SMCR_SMS_2 | TIM_SMCR_SMS_0)  /*!< The counter clock runs while TRGI is high */
#define LL_TIM_SLAVEMODE_TRIGGER           (TIM_SMCR_SMS_2 | TIM_SMCR_SMS_1)  /*!< A rising edge of TRGI starts the counter without resetting it */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_TS Trigger selection
  * @{
  */
#define LL_TIM_TS_ITR0                     0x00000000U                        /*!< Internal trigger 0 */
#define LL_TIM_TS_ITR1                     TIM_SMCR_TS_0                      /*!< Internal trigger 1 */
#define LL_TIM_TS_ITR2                     TIM_SMCR_TS_1                      /*!< Internal trigger 2 */
#define LL_TIM_TS_ITR3                     (TIM_SMCR_TS_1 | TIM_SMCR_TS_0)    /*!< Internal trigger 3 */
#define LL_TIM_TS_TI1F_ED                  TIM_SMCR_TS_2                      /*!< Both edges of the filtered TI1 */
#define LL_TIM_TS_TI1FP1                   (TIM_SMCR_TS_2 | TIM_SMCR_TS_0)    /*!< Filtered TI1, channel 1 polarity */
#define LL_TIM_TS_TI2FP2                   (TIM_SMCR_TS_2 | TIM_SMCR_TS_1)    /*!< Filtered TI2, channel 2 polarity */
#define LL_TIM_TS_ETRF                     TIM_SMCR_TS                        /*!< Filtered external trigger input */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_ETR_POLARITY External trigger polarity
  * @{
  */
#define LL_TIM_ETR_POLARITY_NONINVERTED    0x00000000U /*!< ETR is active high or on a rising edge */
#define LL_TIM_ETR_POLARITY_INVERTED       TIM_SMCR_ETP /*!< ETR is active low or on a falling edge */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_ETR_PRESCALER External trigger prescaler
  * @{
  */
#define LL_TIM_ETR_PRESCALER_DIV1          0x00000000U     /*!< ETR is not divided */
#define LL_TIM_ETR_PRESCALER_DIV2          TIM_SMCR_ETPS_0 /*!< ETR is divided by 2 */
#define LL_TIM_ETR_PRESCALER_DIV4          TIM_SMCR_ETPS_1 /*!< ETR is divided by 4 */
#define LL_TIM_ETR_PRESCALER_DIV8          TIM_SMCR_ETPS   /*!< ETR is divided by 8 */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_ETR_FILTER External trigger filter
  * @{
  */
#define LL_TIM_ETR_FILTER_FDIV1            0x00000000U                                          /*!< No filter, sampled at fDTS */
#define LL_TIM_ETR_FILTER_FDIV1_N2         TIM_SMCR_ETF_0                                       /*!< fSAMPLING = fCK_INT, N = 2 */
#define LL_TIM_ETR_FILTER_FDIV1_N4         TIM_SMCR_ETF_1                                       /*!< fSAMPLING = fCK_INT, N = 4 */
#define LL_TIM_ETR_FILTER_FDIV1_N8         (TIM_SMCR_ETF_1 | TIM_SMCR_ETF_0)                    /*!< fSAMPLING = fCK_INT, N = 8 */
#define LL_TIM_ETR_FILTER_FDIV2_N6         TIM_SMCR_ETF_2                                       /*!< fSAMPLING = fDTS/2, N = 6 */
#define LL_TIM_ETR_FILTER_FDIV2_N8         (TIM_SMCR_ETF_2 | TIM_SMCR_ETF_0)                    /*!< fSAMPLING = fDTS/2, N = 8 */
#define LL_TIM_ETR_FILTER_FDIV4_N6         (TIM_SMCR_ETF_2 | TIM_SMCR_ETF_1)                    /*!< fSAMPLING = fDTS/4, N = 6 */
#define LL_TIM_ETR_FILTER_FDIV4_N8         (TIM_SMCR_ETF_2 | TIM_SMCR_ETF_1 | TIM_SMCR_ETF_0)   /*!< fSAMPLING = fDTS/4, N = 8 */
#define LL_TIM_ETR_FILTER_FDIV8_N6         TIM_SMCR_ETF_3                                       /*!< fSAMPLING = fDTS/8, N = 6 */
#define LL_TIM_ETR_FILTER_FDIV8_N8         (TIM_SMCR_ETF_3 | TIM_SMCR_ETF_0)                    /*!< fSAMPLING = fDTS/8, N = 8 */
#define LL_TIM_ETR_FILTER_FDIV16_N5        (TIM_SMCR_ETF_3 | TIM_SMCR_ETF_1)                    /*!< fSAMPLING = fDTS/16, N = 5 */
#define LL_TIM_ETR_FILTER_FDIV16_N6        (TIM_SMCR_ETF_3 | TIM_SMCR_ETF_1 | TIM_SMCR_ETF_0)   /*!< fSAMPLING = fDTS/16, N = 6 */
#define LL_TIM_ETR_FILTER_FDIV16_N8        (TIM_SMCR_ETF_3 | TIM_SMCR_ETF_2)                    /*!< fSAMPLING = fDTS/16, N = 8 */
#define LL_TIM_ETR_FILTER_FDIV32_N5        (TIM_SMCR_ETF_3 | TIM_SMCR_ETF_2 | TIM_SMCR_ETF_0)   /*!< fSAMPLING = fDTS/32, N = 5 */
#define LL_TIM_ETR_FILTER_FDIV32_N6        (TIM_SMCR_ETF_3 | TIM_SMCR_ETF_2 | TIM_SMCR_ETF_1)   /*!< fSAMPLING = fDTS/32, N = 6 */
#define LL_TIM_ETR_FILTER_FDIV32_N8        TIM_SMCR_ETF                                         /*!< fSAMPLING = fDTS/32, N = 8 */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_BREAK_ENABLE Break enable
  * @{
  */
#define LL_TIM_BREAK_DISABLE               0x00000000U /*!< The break input is ignored */
#define LL_TIM_BREAK_ENABLE                TIM_BDTR_BKE /*!< The break input disables the outputs */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_BREAK_POLARITY Break polarity
  * @{
  */
#define LL_TIM_BREAK_POLARITY_LOW          0x00000000U  /*!< A low level on the break input means "braking" */
#define LL_TIM_BREAK_POLARITY_HIGH         TIM_BDTR_BKP /*!< A high level on the break input means "braking" */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_OSSI Off-state selection for idle mode
  * @{
  */
#define LL_TIM_OSSI_DISABLE                0x00000000U   /*!< With MOE = 0, a disabled output is not driven by the timer */
#define LL_TIM_OSSI_ENABLE                 TIM_BDTR_OSSI /*!< With MOE = 0, a disabled output is driven to its idle state after the dead time (manual). Measured: when MOE is cleared by software the outputs reach their idle levels at once, without dead time; after a break the dead time is inserted */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_OSSR Off-state selection for run mode
  * @{
  */
#define LL_TIM_OSSR_DISABLE                0x00000000U   /*!< With MOE = 1, a disabled output is not driven by the timer */
#define LL_TIM_OSSR_ENABLE                 TIM_BDTR_OSSR /*!< With MOE = 1, a disabled output is driven to its inactive state. Measured: if only one output of a complementary pair is enabled, BOTH pins stay inactive - use OSSR = 0 to run one output alone */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_AUTOMATICOUTPUT Automatic output enable
  * @{
  */
#define LL_TIM_AUTOMATICOUTPUT_DISABLE     0x00000000U  /*!< MOE can only be set by software */
#define LL_TIM_AUTOMATICOUTPUT_ENABLE      TIM_BDTR_AOE /*!< MOE is also set by hardware at the next update event */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_DMABURST_BASEADDR DMA burst base address
  * @{
  */
#define LL_TIM_DMABURST_BASEADDR_CR1       0x00000000U                                                  /*!< The burst starts at TIM_CR1 */
#define LL_TIM_DMABURST_BASEADDR_CR2       TIM_DCR_DBA_0                                                /*!< The burst starts at TIM_CR2 */
#define LL_TIM_DMABURST_BASEADDR_SMCR      TIM_DCR_DBA_1                                                /*!< The burst starts at TIM_SMCR */
#define LL_TIM_DMABURST_BASEADDR_DIER      (TIM_DCR_DBA_1 | TIM_DCR_DBA_0)                              /*!< The burst starts at TIM_DIER */
#define LL_TIM_DMABURST_BASEADDR_SR        TIM_DCR_DBA_2                                                /*!< The burst starts at TIM_SR */
#define LL_TIM_DMABURST_BASEADDR_EGR       (TIM_DCR_DBA_2 | TIM_DCR_DBA_0)                              /*!< The burst starts at TIM_EGR */
#define LL_TIM_DMABURST_BASEADDR_CCMR1     (TIM_DCR_DBA_2 | TIM_DCR_DBA_1)                              /*!< The burst starts at TIM_CCMR1 */
#define LL_TIM_DMABURST_BASEADDR_CCMR2     (TIM_DCR_DBA_2 | TIM_DCR_DBA_1 | TIM_DCR_DBA_0)              /*!< The burst starts at TIM_CCMR2 */
#define LL_TIM_DMABURST_BASEADDR_CCER      TIM_DCR_DBA_3                                                /*!< The burst starts at TIM_CCER */
#define LL_TIM_DMABURST_BASEADDR_CNT       (TIM_DCR_DBA_3 | TIM_DCR_DBA_0)                              /*!< The burst starts at TIM_CNT */
#define LL_TIM_DMABURST_BASEADDR_PSC       (TIM_DCR_DBA_3 | TIM_DCR_DBA_1)                              /*!< The burst starts at TIM_PSC */
#define LL_TIM_DMABURST_BASEADDR_ARR       (TIM_DCR_DBA_3 | TIM_DCR_DBA_1 | TIM_DCR_DBA_0)              /*!< The burst starts at TIM_ARR */
#define LL_TIM_DMABURST_BASEADDR_RCR       (TIM_DCR_DBA_3 | TIM_DCR_DBA_2)                              /*!< The burst starts at TIM_RCR */
#define LL_TIM_DMABURST_BASEADDR_CCR1      (TIM_DCR_DBA_3 | TIM_DCR_DBA_2 | TIM_DCR_DBA_0)              /*!< The burst starts at TIM_CCR1 */
#define LL_TIM_DMABURST_BASEADDR_CCR2      (TIM_DCR_DBA_3 | TIM_DCR_DBA_2 | TIM_DCR_DBA_1)              /*!< The burst starts at TIM_CCR2 */
#define LL_TIM_DMABURST_BASEADDR_CCR3      (TIM_DCR_DBA_3 | TIM_DCR_DBA_2 | TIM_DCR_DBA_1 | TIM_DCR_DBA_0) /*!< The burst starts at TIM_CCR3 */
#define LL_TIM_DMABURST_BASEADDR_CCR4      TIM_DCR_DBA_4                                                /*!< The burst starts at TIM_CCR4 */
#define LL_TIM_DMABURST_BASEADDR_BDTR      (TIM_DCR_DBA_4 | TIM_DCR_DBA_0)                              /*!< The burst starts at TIM_BDTR */
#define LL_TIM_DMABURST_BASEADDR_DCR       (TIM_DCR_DBA_4 | TIM_DCR_DBA_1)                              /*!< The burst starts at TIM_DCR */
#define LL_TIM_DMABURST_BASEADDR_DMAR      (TIM_DCR_DBA_4 | TIM_DCR_DBA_1 | TIM_DCR_DBA_0)              /*!< The burst starts at TIM_DMAR */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_DMABURST_LENGTH DMA burst length
  * @{
  */
#define LL_TIM_DMABURST_LENGTH_1TRANSFER   0x00000000U                                                  /*!< One transfer per event */
#define LL_TIM_DMABURST_LENGTH_2TRANSFERS  TIM_DCR_DBL_0                                                /*!< Two transfers per event */
#define LL_TIM_DMABURST_LENGTH_3TRANSFERS  TIM_DCR_DBL_1                                                /*!< Three transfers per event */
#define LL_TIM_DMABURST_LENGTH_4TRANSFERS  (TIM_DCR_DBL_1 | TIM_DCR_DBL_0)                              /*!< Four transfers per event */
#define LL_TIM_DMABURST_LENGTH_5TRANSFERS  TIM_DCR_DBL_2                                                /*!< Five transfers per event */
#define LL_TIM_DMABURST_LENGTH_6TRANSFERS  (TIM_DCR_DBL_2 | TIM_DCR_DBL_0)                              /*!< Six transfers per event */
#define LL_TIM_DMABURST_LENGTH_7TRANSFERS  (TIM_DCR_DBL_2 | TIM_DCR_DBL_1)                              /*!< Seven transfers per event */
#define LL_TIM_DMABURST_LENGTH_8TRANSFERS  (TIM_DCR_DBL_2 | TIM_DCR_DBL_1 | TIM_DCR_DBL_0)              /*!< Eight transfers per event */
#define LL_TIM_DMABURST_LENGTH_9TRANSFERS  TIM_DCR_DBL_3                                                /*!< Nine transfers per event */
#define LL_TIM_DMABURST_LENGTH_10TRANSFERS (TIM_DCR_DBL_3 | TIM_DCR_DBL_0)                              /*!< Ten transfers per event */
#define LL_TIM_DMABURST_LENGTH_11TRANSFERS (TIM_DCR_DBL_3 | TIM_DCR_DBL_1)                              /*!< Eleven transfers per event */
#define LL_TIM_DMABURST_LENGTH_12TRANSFERS (TIM_DCR_DBL_3 | TIM_DCR_DBL_1 | TIM_DCR_DBL_0)              /*!< Twelve transfers per event */
#define LL_TIM_DMABURST_LENGTH_13TRANSFERS (TIM_DCR_DBL_3 | TIM_DCR_DBL_2)                              /*!< Thirteen transfers per event */
#define LL_TIM_DMABURST_LENGTH_14TRANSFERS (TIM_DCR_DBL_3 | TIM_DCR_DBL_2 | TIM_DCR_DBL_0)              /*!< Fourteen transfers per event */
#define LL_TIM_DMABURST_LENGTH_15TRANSFERS (TIM_DCR_DBL_3 | TIM_DCR_DBL_2 | TIM_DCR_DBL_1)              /*!< Fifteen transfers per event */
#define LL_TIM_DMABURST_LENGTH_16TRANSFERS (TIM_DCR_DBL_3 | TIM_DCR_DBL_2 | TIM_DCR_DBL_1 | TIM_DCR_DBL_0) /*!< Sixteen transfers per event */
#define LL_TIM_DMABURST_LENGTH_17TRANSFERS TIM_DCR_DBL_4                                                /*!< Seventeen transfers per event */
#define LL_TIM_DMABURST_LENGTH_18TRANSFERS (TIM_DCR_DBL_4 | TIM_DCR_DBL_0)                              /*!< Eighteen transfers per event, the largest the manual allows */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_DMA_REG Register a DMA channel can be pointed at
  * @{
  */
#define LL_TIM_DMA_REG_CCR1                0x34U /*!< TIM_CCR1, for a TIMx_CH1 request */
#define LL_TIM_DMA_REG_CCR2                0x38U /*!< TIM_CCR2, for a TIMx_CH2 request */
#define LL_TIM_DMA_REG_CCR3                0x3CU /*!< TIM_CCR3, for a TIMx_CH3 request */
#define LL_TIM_DMA_REG_CCR4                0x40U /*!< TIM_CCR4, for a TIMx_CH4 request */
#define LL_TIM_DMA_REG_ARR                 0x2CU /*!< TIM_ARR, for a TIMx_UP request that only changes the period */
#define LL_TIM_DMA_REG_CNT                 0x24U /*!< TIM_CNT */
#define LL_TIM_DMA_REG_PSC                 0x28U /*!< TIM_PSC */
#define LL_TIM_DMA_REG_RCR                 0x30U /*!< TIM_RCR, advanced timers only */
#define LL_TIM_DMA_REG_DMAR                0x4CU /*!< TIM_DMAR, the burst window - the target of every burst transfer. Measured: a CPU access with no burst running reaches the last register of the window */
/**
  * @}
  */

/** @defgroup TIM_LL_EC_LIMITS Field limits
  * @{
  */
#define LL_TIM_MAX_PRESCALER               0xFFFFU     /*!< Largest value TIM_PSC accepts */
#define LL_TIM_MAX_AUTORELOAD              0xFFFFFFFFU /*!< Largest value TIM_ARR accepts on every instance of this part */
#define LL_TIM_MAX_COMPARE                 0xFFFFFFFFU /*!< Largest value TIM_CCRx accepts on every instance of this part */
#define LL_TIM_MAX_REPETITION              0xFFU       /*!< Largest value TIM_RCR accepts */
#define LL_TIM_MAX_DEADTIME                0xFFU       /*!< Largest raw DTG encoding */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup TIM_LL_Exported_Macros TIM Exported Macros
  * @{
  */

/** @defgroup TIM_LL_EM_WRITE_READ Common write and read registers Macros
  * @{
  */

/**
  * @brief  Write @p __VALUE__ to @p __REG__ of @p __INSTANCE__.
  */
#define LL_TIM_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG((__INSTANCE__)->__REG__, (__VALUE__))

/**
  * @brief  Read @p __REG__ of @p __INSTANCE__.
  */
#define LL_TIM_ReadReg(__INSTANCE__, __REG__) READ_REG((__INSTANCE__)->__REG__)

/**
  * @}
  */

/** @defgroup TIM_LL_EM_INSTANCE Per-instance feature tests
  * @{
  */

/**
  * @brief  Four instance tests already come from the device header and are not
  *         repeated here: IS_TIM_INSTANCE() for any of the fourteen timers,
  *         IS_TIM_ADVANCED_INSTANCE() for TIM1 and TIM8,
  *         IS_TIM_BASIC_INSTANCE() for TIM6 and TIM7 and IS_TIM_CC_INSTANCE()
  *         for a timer with capture/compare channels. The macros below build on
  *         them.
  */

/**
  * @brief  True for a general-purpose timer.
  */
#define IS_TIM_GENERAL_PURPOSE_INSTANCE(__INSTANCE__)                          \
  (((__INSTANCE__) == TIM2)  || ((__INSTANCE__) == TIM3)  ||                   \
   ((__INSTANCE__) == TIM4)  || ((__INSTANCE__) == TIM5)  ||                   \
   ((__INSTANCE__) == TIM9)  || ((__INSTANCE__) == TIM10) ||                   \
   ((__INSTANCE__) == TIM11) || ((__INSTANCE__) == TIM12) ||                   \
   ((__INSTANCE__) == TIM13) || ((__INSTANCE__) == TIM14))

/**
  * @brief  True when the instance has capture/compare channel 1.
  * @note   Every timer that has one channel has all four on this part,
  *         so the four macros below are the
  *         same test. They exist so that code written for a part with a
  *         one-channel or two-channel timer keeps compiling.
  */
#define IS_TIM_CC1_INSTANCE(__INSTANCE__)    IS_TIM_CC_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the instance has capture/compare channel 2.
  */
#define IS_TIM_CC2_INSTANCE(__INSTANCE__)    IS_TIM_CC_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the instance has capture/compare channel 3.
  */
#define IS_TIM_CC3_INSTANCE(__INSTANCE__)    IS_TIM_CC_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the instance has capture/compare channel 4.
  */
#define IS_TIM_CC4_INSTANCE(__INSTANCE__)    IS_TIM_CC_INSTANCE(__INSTANCE__)

/**
  * @brief  True when @p __CHANNEL__ exists on @p __INSTANCE__.
  */
#define IS_TIM_CCX_INSTANCE(__INSTANCE__, __CHANNEL__)                         \
  (IS_TIM_CC_INSTANCE(__INSTANCE__) && ((__CHANNEL__) <= LL_TIM_CHANNEL_CH4))

/**
  * @brief  True when @p __CHANNEL__ of @p __INSTANCE__ has a complementary
  *         output.
  * @note   Only TIM1 and TIM8 have OCxN, and only on channels 1 to 3: channel 4
  *         has no OCxN even there, and the
  *         general-purpose timers list CCxNE / CCxNP as reserved.
  */
#define IS_TIM_CCXN_INSTANCE(__INSTANCE__, __CHANNEL__)                        \
  (IS_TIM_ADVANCED_INSTANCE(__INSTANCE__) && ((__CHANNEL__) <= LL_TIM_CHANNEL_CH3))

/**
  * @brief  True when the instance has a break input and a dead-time generator,
  *         i.e. a real TIM_BDTR.
  */
#define IS_TIM_BREAK_INSTANCE(__INSTANCE__)  IS_TIM_ADVANCED_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the instance has a repetition counter (TIM_RCR).
  */
#define IS_TIM_REPETITION_COUNTER_INSTANCE(__INSTANCE__)                       \
  IS_TIM_ADVANCED_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the instance has a commutation event (COM, CCPC, CCUS).
  */
#define IS_TIM_COMMUTATION_EVENT_INSTANCE(__INSTANCE__)                        \
  IS_TIM_ADVANCED_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the instance has a slave-mode controller (TIM_SMCR).
  */
#define IS_TIM_SLAVE_INSTANCE(__INSTANCE__)  IS_TIM_CC_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the instance has an encoder interface.
  */
#define IS_TIM_ENCODER_INTERFACE_INSTANCE(__INSTANCE__)                        \
  IS_TIM_CC_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the instance can drive a TRGO (every timer here can).
  */
#define IS_TIM_MASTER_INSTANCE(__INSTANCE__) IS_TIM_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the instance has an ETR pin, and so an external trigger,
  *         external clock mode 2 and OCxREF clearing.
  * @note   The manual's pin tables list an ETR pin for TIM1, TIM2,
  *         TIM3, TIM4 and TIM8 only. The ETR bits of TIM_SMCR exist on the
  *         other general-purpose timers but nothing can drive them.
  */
#define IS_TIM_ETR_INSTANCE(__INSTANCE__)                                      \
  (((__INSTANCE__) == TIM1) || ((__INSTANCE__) == TIM2) ||                     \
   ((__INSTANCE__) == TIM3) || ((__INSTANCE__) == TIM4) ||                     \
   ((__INSTANCE__) == TIM8))

/**
  * @brief  True when external clock mode 1 (TI1 / TI2 as counter clock) is
  *         available.
  */
#define IS_TIM_CLOCKSOURCE_ETRMODE1_INSTANCE(__INSTANCE__)                     \
  IS_TIM_CC_INSTANCE(__INSTANCE__)

/**
  * @brief  True when external clock mode 2 (ETR as counter clock) is available.
  */
#define IS_TIM_CLOCKSOURCE_ETRMODE2_INSTANCE(__INSTANCE__)                     \
  IS_TIM_ETR_INSTANCE(__INSTANCE__)

/**
  * @brief  True when OCxREF can be cleared by ETRF.
  */
#define IS_TIM_OCXREF_CLEAR_INSTANCE(__INSTANCE__)                             \
  IS_TIM_ETR_INSTANCE(__INSTANCE__)

/**
  * @brief  True when TI1 can be the exclusive-or of channels 1 to 3
  *         (TIM_CR2.TI1S).
  */
#define IS_TIM_XOR_INSTANCE(__INSTANCE__)    IS_TIM_CC_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the instance has TIM_DCR / TIM_DMAR and so DMA burst.
  */
#define IS_TIM_DMABURST_INSTANCE(__INSTANCE__)                                 \
  IS_TIM_CC_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the instance can raise a DMA request at all; the basic
  *         timers keep UDE, so this is every instance.
  */
#define IS_TIM_DMA_INSTANCE(__INSTANCE__)    IS_TIM_INSTANCE(__INSTANCE__)

/**
  * @brief  True when the counting direction or a centre-aligned mode can be
  *         selected; the basic timers only count up.
  */
#define IS_TIM_COUNTER_MODE_SELECT_INSTANCE(__INSTANCE__)                      \
  IS_TIM_CC_INSTANCE(__INSTANCE__)

/**
  * @brief  True when TIM_CR1.CKD exists; the basic timers have no dead-time
  *         generator and no digital filter, so they have no tDTS.
  */
#define IS_TIM_CLOCK_DIVISION_INSTANCE(__INSTANCE__)                           \
  IS_TIM_CC_INSTANCE(__INSTANCE__)

/**
  * @brief  True when TIM_CNT, TIM_ARR and TIM_CCRx are 32 bits wide.
  * @note   True for every instance of this part.
  *         The macro exists so that code written for a part with a mix of
  *         16-bit and 32-bit timers keeps compiling.
  */
#define IS_TIM_32B_COUNTER_INSTANCE(__INSTANCE__) IS_TIM_INSTANCE(__INSTANCE__)

/**
  * @}
  */

/** @defgroup TIM_LL_EM_CALC Helper macros
  * @{
  */

/**
  * @brief  Duration of one tDTS period in picoseconds.
  * @param  __TIMCLK__ timer input clock in Hz
  * @param  __CKD__ one of @ref TIM_LL_EC_CLOCKDIVISION
  * @retval tDTS in ps
  */
#define TIM_CALC_DTS(__TIMCLK__, __CKD__)                                      \
  (((__CKD__) == LL_TIM_CLOCKDIVISION_DIV1) ? ((uint64_t)1000000000000U / (__TIMCLK__))          : \
   ((__CKD__) == LL_TIM_CLOCKDIVISION_DIV2) ? ((uint64_t)1000000000000U / ((__TIMCLK__) >> 1U))  : \
                                              ((uint64_t)1000000000000U / ((__TIMCLK__) >> 2U)))

/**
  * @brief  Prescaler value that turns @p __TIMCLK__ into @p __CNTCLK__.
  * @note   The counter clock is fCK_PSC / (PSC + 1), so
  *         this is the rounded ratio minus one.
  * @param  __TIMCLK__ timer input clock in Hz
  * @param  __CNTCLK__ wanted counter clock in Hz
  * @retval Value for TIM_PSC
  */
#define __LL_TIM_CALC_PSC(__TIMCLK__, __CNTCLK__)                              \
  (((__TIMCLK__) >= (__CNTCLK__))                                              \
   ? (uint32_t)((((__TIMCLK__) + ((__CNTCLK__) / 2U)) / (__CNTCLK__)) - 1U)     \
   : 0U)

/**
  * @brief  Auto-reload value that gives @p __FREQ__ update events per second
  *         in an edge-aligned mode.
  * @param  __TIMCLK__ timer input clock in Hz
  * @param  __PSC__ value written to TIM_PSC
  * @param  __FREQ__ wanted update frequency in Hz
  * @retval Value for TIM_ARR
  */
#define __LL_TIM_CALC_ARR(__TIMCLK__, __PSC__, __FREQ__)                       \
  ((((__TIMCLK__) / ((__PSC__) + 1U)) >= (__FREQ__))                           \
   ? (uint32_t)((((__TIMCLK__) / ((__FREQ__) * ((__PSC__) + 1U))) - 1U))        \
   : 0U)

/**
  * @brief  Compare value that delays a one-pulse output by @p __DELAY__ us.
  * @note   In one-pulse mode TIM_CCRx sets the delay and TIM_ARR + 1 - TIM_CCRx
  *         the pulse width (measured on TIM3, 2026-10-16: CCRx = 900,
  *         TIM_ARR = 1799 gave a 900-count pulse after a 900-count delay).
  * @param  __TIMCLK__ timer input clock in Hz
  * @param  __PSC__ value written to TIM_PSC
  * @param  __DELAY__ wanted delay in microseconds
  * @retval Value for TIM_CCRx
  */
#define __LL_TIM_CALC_DELAY(__TIMCLK__, __PSC__, __DELAY__)                    \
  ((uint32_t)(((uint64_t)(__TIMCLK__) * (uint64_t)(__DELAY__))                 \
              / ((uint64_t)1000000U * ((uint64_t)(__PSC__) + 1U))))

/**
  * @brief  Auto-reload value for a one-pulse output of @p __DELAY__ us delay
  *         and @p __PULSE__ us width.
  * @note   The pulse lasts TIM_ARR + 1 - TIM_CCRx counts (measured), so the
  *         value returned here gives a pulse one counter clock longer than
  *         @p __PULSE__; subtract 1 when that count matters.
  * @param  __TIMCLK__ timer input clock in Hz
  * @param  __PSC__ value written to TIM_PSC
  * @param  __DELAY__ wanted delay in microseconds
  * @param  __PULSE__ wanted pulse width in microseconds
  * @retval Value for TIM_ARR
  */
#define __LL_TIM_CALC_PULSE(__TIMCLK__, __PSC__, __DELAY__, __PULSE__)         \
  ((uint32_t)(__LL_TIM_CALC_DELAY((__TIMCLK__), (__PSC__), (__PULSE__))        \
              + __LL_TIM_CALC_DELAY((__TIMCLK__), (__PSC__), (__DELAY__))))

/**
  * @brief  Raw DTG[7:0] encoding of a dead time given in nanoseconds.
  * @note   The four ranges of the DTG encoding in the manual:
  *         DTG[7:5] = 0xx: DT = DTG[7:0] * tDTS;
  *         DTG[7:5] = 10x: DT = (64 + DTG[5:0]) * 2 * tDTS;
  *         DTG[7:5] = 110: DT = (32 + DTG[4:0]) * 8 * tDTS;
  *         DTG[7:5] = 111: DT = (32 + DTG[4:0]) * 16 * tDTS.
  *         The result is truncated, never rounded up, so the real dead time is
  *         never longer than asked for. A request the encoding cannot reach
  *         gives 0, which is no dead time at all - check the result.
  * @note   Measured at 288 MHz (2026-10-16): DTG 0x20 / 0x7F / 0x80 / 0x96 /
  *         0xBF / 0xC0 / 0xDF / 0xE0 / 0xFF gave 110 / 440 / 445 / 595 / 880 /
  *         885 / 1745 / 1775 / 3495 ns, and 0x96 with CKD = DIV2 / DIV4
  *         1190 / 2385 ns - the formulas above within the 5 ns resolution.
  * @param  __TIMCLK__ timer input clock in Hz
  * @param  __CKD__ one of @ref TIM_LL_EC_CLOCKDIVISION
  * @param  __DT__ wanted dead time in nanoseconds
  * @retval Value for TIM_BDTR.DTG
  */
#define __LL_TIM_CALC_DEADTIME(__TIMCLK__, __CKD__, __DT__)                                          \
  ((((uint64_t)(__DT__) * 1000U) < (128U * TIM_CALC_DTS((__TIMCLK__), (__CKD__))))                   \
   ? (uint32_t)((((uint64_t)(__DT__) * 1000U) / TIM_CALC_DTS((__TIMCLK__), (__CKD__))) & 0x7FU)      \
   : ((((uint64_t)(__DT__) * 1000U) < (256U * TIM_CALC_DTS((__TIMCLK__), (__CKD__))))                \
      ? (uint32_t)(0x80U | ((((((uint64_t)(__DT__) * 1000U)                                          \
                              / TIM_CALC_DTS((__TIMCLK__), (__CKD__))) >> 1U) - 64U) & 0x3FU))       \
      : ((((uint64_t)(__DT__) * 1000U) < (512U * TIM_CALC_DTS((__TIMCLK__), (__CKD__))))             \
         ? (uint32_t)(0xC0U | ((((((uint64_t)(__DT__) * 1000U)                                       \
                                 / TIM_CALC_DTS((__TIMCLK__), (__CKD__))) >> 3U) - 32U) & 0x1FU))    \
         : ((((uint64_t)(__DT__) * 1000U) < (1024U * TIM_CALC_DTS((__TIMCLK__), (__CKD__))))         \
            ? (uint32_t)(0xE0U | ((((((uint64_t)(__DT__) * 1000U)                                    \
                                    / TIM_CALC_DTS((__TIMCLK__), (__CKD__))) >> 4U) - 32U) & 0x1FU)) \
            : 0U))))

/**
  * @}
  */

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup TIM_LL_Exported_Functions TIM Exported Functions
  * @{
  */

/** @defgroup TIM_LL_EF_Time_Base Time base configuration
  * @{
  */

/**
  * @brief  Start the counter.
  * @note   CEN is not purely a software bit. Trigger mode
  *         and gated mode set and clear it in hardware, and one-pulse mode
  *         clears it at the next update event.
  * @rmtoll CR1          CEN           LL_TIM_EnableCounter
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableCounter(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->CR1, TIM_CR1_CEN);
}

/**
  * @brief  Stop the counter.
  * @rmtoll CR1          CEN           LL_TIM_DisableCounter
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableCounter(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->CR1, TIM_CR1_CEN);
}

/**
  * @brief  Tell whether the counter is running.
  * @rmtoll CR1          CEN           LL_TIM_IsEnabledCounter
  * @param  TIMx Timer instance
  * @retval State of the CEN bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledCounter(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->CR1, TIM_CR1_CEN) == (TIM_CR1_CEN)) ? 1UL : 0UL);
}

/**
  * @brief  Let update events happen.
  * @note   This clears UDIS. While UDIS is set the shadow registers keep their
  *         old contents, so a new prescaler, auto-reload or compare value
  *         stays parked in its preload register.
  * @rmtoll CR1          UDIS          LL_TIM_EnableUpdateEvent
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableUpdateEvent(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->CR1, TIM_CR1_UDIS);
}

/**
  * @brief  Hold update events off.
  * @note   The counter and the prescaler are still re-initialised by UG or by a
  *         slave-controller reset; only the shadow-register reload and UIF are
  *         suppressed.
  * @note   Measured: no update DMA request either (UDE = 1, three counter
  *         overflows, nothing moved).
  * @rmtoll CR1          UDIS          LL_TIM_DisableUpdateEvent
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableUpdateEvent(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->CR1, TIM_CR1_UDIS);
}

/**
  * @brief  Tell whether update events are allowed.
  * @rmtoll CR1          UDIS          LL_TIM_IsEnabledUpdateEvent
  * @param  TIMx Timer instance
  * @retval 1 when update events happen, 0 when they are held off
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledUpdateEvent(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->CR1, TIM_CR1_UDIS) == 0U) ? 1UL : 0UL);
}

/**
  * @brief  Choose what may raise an update interrupt or DMA request.
  * @note   With @ref LL_TIM_UPDATESOURCE_COUNTER a software UG still reloads
  *         the shadow registers, it just does not raise UIF - which is what
  *         makes it useful right before the counter is started.
  * @note   Measured: the same holds for the update DMA request - with
  *         @ref LL_TIM_UPDATESOURCE_REGULAR a UG moved one word, with
  *         @ref LL_TIM_UPDATESOURCE_COUNTER it moved none; a counter overflow
  *         moves one in both cases.
  * @rmtoll CR1          URS           LL_TIM_SetUpdateSource
  * @param  TIMx Timer instance
  * @param  UpdateSource This parameter can be one of @ref TIM_LL_EC_UPDATESOURCE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetUpdateSource(TIM_TypeDef *TIMx, uint32_t UpdateSource)
{
  MODIFY_REG(TIMx->CR1, TIM_CR1_URS, UpdateSource);
}

/**
  * @brief  Read back the update source selection.
  * @rmtoll CR1          URS           LL_TIM_GetUpdateSource
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_UPDATESOURCE
  */
__STATIC_INLINE uint32_t LL_TIM_GetUpdateSource(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->CR1, TIM_CR1_URS));
}

/**
  * @brief  Choose whether the counter stops at the next update event.
  * @rmtoll CR1          OPM           LL_TIM_SetOnePulseMode
  * @param  TIMx Timer instance
  * @param  OnePulseMode This parameter can be one of @ref TIM_LL_EC_ONEPULSEMODE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetOnePulseMode(TIM_TypeDef *TIMx, uint32_t OnePulseMode)
{
  MODIFY_REG(TIMx->CR1, TIM_CR1_OPM, OnePulseMode);
}

/**
  * @brief  Read back the one-pulse mode selection.
  * @rmtoll CR1          OPM           LL_TIM_GetOnePulseMode
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_ONEPULSEMODE
  */
__STATIC_INLINE uint32_t LL_TIM_GetOnePulseMode(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->CR1, TIM_CR1_OPM));
}

/**
  * @brief  Set the counting direction and alignment.
  * @note   DIR and CMS are written together, because a centre-aligned mode
  *         takes DIR away from software: from then on the hardware drives DIR
  *         to show which way the counter is going.
  * @note   The basic timers TIM6 and TIM7 only count up; CR1 bits 6:4 are
  *         reserved there.
  * @rmtoll CR1          DIR           LL_TIM_SetCounterMode\n
  *         CR1          CMS           LL_TIM_SetCounterMode
  * @param  TIMx Timer instance
  * @param  CounterMode This parameter can be one of @ref TIM_LL_EC_COUNTERMODE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetCounterMode(TIM_TypeDef *TIMx, uint32_t CounterMode)
{
  MODIFY_REG(TIMx->CR1, (TIM_CR1_DIR | TIM_CR1_CMS), CounterMode);
}

/**
  * @brief  Read back the counting mode.
  * @note   In a centre-aligned mode only CMS is returned: DIR belongs to the
  *         hardware there and would make the result change on its own. Use
  *         @ref LL_TIM_GetDirection() to see which way the counter is going.
  * @rmtoll CR1          DIR           LL_TIM_GetCounterMode\n
  *         CR1          CMS           LL_TIM_GetCounterMode
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_COUNTERMODE
  */
__STATIC_INLINE uint32_t LL_TIM_GetCounterMode(const TIM_TypeDef *TIMx)
{
  uint32_t counter_mode = READ_BIT(TIMx->CR1, TIM_CR1_CMS);

  if (counter_mode == 0U)
  {
    counter_mode = READ_BIT(TIMx->CR1, TIM_CR1_DIR);
  }

  return counter_mode;
}

/**
  * @brief  Make TIM_ARR a preload register.
  * @note   With the preload on, a write to TIM_ARR only reaches the counter at
  *         the next update event, which is what keeps a running PWM period
  *         clean.
  * @rmtoll CR1          ARPE          LL_TIM_EnableARRPreload
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableARRPreload(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->CR1, TIM_CR1_ARPE);
}

/**
  * @brief  Let a write to TIM_ARR reach the shadow register at once.
  * @note   Measured: a new TIM_ARR below the current count is not caught -
  *         the counter runs on to 0xFFFFFFFF and wraps before the next update
  *         event (TIM6, PSC = 0: CNT went from 500020 past 1500000 with
  *         TIM_ARR = 1000). Keep the preload on to change TIM_ARR on the fly.
  * @rmtoll CR1          ARPE          LL_TIM_DisableARRPreload
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableARRPreload(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->CR1, TIM_CR1_ARPE);
}

/**
  * @brief  Tell whether TIM_ARR is preloaded.
  * @rmtoll CR1          ARPE          LL_TIM_IsEnabledARRPreload
  * @param  TIMx Timer instance
  * @retval State of the ARPE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledARRPreload(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->CR1, TIM_CR1_ARPE) == (TIM_CR1_ARPE)) ? 1UL : 0UL);
}

/**
  * @brief  Set the ratio between the timer clock and tDTS.
  * @note   tDTS clocks the dead-time generator and every digital input filter,
  *         so this one field moves the meaning of DTG, ICxF and ETF at the same
  *         time. CKD = 11 is reserved.
  * @rmtoll CR1          CKD           LL_TIM_SetClockDivision
  * @param  TIMx Timer instance
  * @param  ClockDivision This parameter can be one of @ref TIM_LL_EC_CLOCKDIVISION
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetClockDivision(TIM_TypeDef *TIMx, uint32_t ClockDivision)
{
  MODIFY_REG(TIMx->CR1, TIM_CR1_CKD, ClockDivision);
}

/**
  * @brief  Read back the tDTS ratio.
  * @rmtoll CR1          CKD           LL_TIM_GetClockDivision
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_CLOCKDIVISION
  */
__STATIC_INLINE uint32_t LL_TIM_GetClockDivision(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->CR1, TIM_CR1_CKD));
}

/**
  * @brief  Write the counter.
  * @note   TIM_CNT is not preloaded: the write lands in the counter at once.
  *         Do not write it while a centre-aligned timer is running.
  * @rmtoll CNT          CNT           LL_TIM_SetCounter
  * @param  TIMx Timer instance
  * @param  Counter Value between 0 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetCounter(TIM_TypeDef *TIMx, uint32_t Counter)
{
  WRITE_REG(TIMx->CNT, Counter);
}

/**
  * @brief  Read the counter.
  * @note   The counter is 32 bits wide on every instance of this part.
  * @rmtoll CNT          CNT           LL_TIM_GetCounter
  * @param  TIMx Timer instance
  * @retval Counter value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_TIM_GetCounter(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->CNT));
}

/**
  * @brief  Read which way the counter is going.
  * @rmtoll CR1          DIR           LL_TIM_GetDirection
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_COUNTERDIRECTION
  */
__STATIC_INLINE uint32_t LL_TIM_GetDirection(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->CR1, TIM_CR1_DIR));
}

/**
  * @brief  Set the prescaler.
  * @note   The counter clock is fCK_PSC / (Prescaler + 1), so 0 means "do not
  *         divide".
  * @note   TIM_PSC is always a preload register and its preload cannot be
  *         switched off: a new value is used from the next update event on.
  *         Follow this with @ref LL_TIM_GenerateEvent_UPDATE() to apply it now.
  * @rmtoll PSC          PSC           LL_TIM_SetPrescaler
  * @param  TIMx Timer instance
  * @param  Prescaler Value between 0 and @ref LL_TIM_MAX_PRESCALER
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetPrescaler(TIM_TypeDef *TIMx, uint32_t Prescaler)
{
  WRITE_REG(TIMx->PSC, Prescaler);
}

/**
  * @brief  Read back the prescaler preload register.
  * @note   This is the value software last wrote, which is not necessarily the
  *         one the prescaler is using.
  * @rmtoll PSC          PSC           LL_TIM_GetPrescaler
  * @param  TIMx Timer instance
  * @retval Value between 0 and @ref LL_TIM_MAX_PRESCALER
  */
__STATIC_INLINE uint32_t LL_TIM_GetPrescaler(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->PSC));
}

/**
  * @brief  Set the auto-reload value.
  * @note   Whether this takes effect at once or at the next update event
  *         depends on @ref LL_TIM_EnableARRPreload(). Without the preload a
  *         value below the current count lets the counter run on to
  *         0xFFFFFFFF (measured), see @ref LL_TIM_DisableARRPreload().
  * @note   An auto-reload of 0 stops the counter from counting at all: there is
  *         nothing between 0 and the reload point.
  * @rmtoll ARR          ARR           LL_TIM_SetAutoReload
  * @param  TIMx Timer instance
  * @param  AutoReload Value between 0 and @ref LL_TIM_MAX_AUTORELOAD
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetAutoReload(TIM_TypeDef *TIMx, uint32_t AutoReload)
{
  WRITE_REG(TIMx->ARR, AutoReload);
}

/**
  * @brief  Read back the auto-reload preload register.
  * @rmtoll ARR          ARR           LL_TIM_GetAutoReload
  * @param  TIMx Timer instance
  * @retval Value between 0 and @ref LL_TIM_MAX_AUTORELOAD
  */
__STATIC_INLINE uint32_t LL_TIM_GetAutoReload(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->ARR));
}

/**
  * @brief  Set the repetition counter.
  * @note   An update event is raised every RepetitionCounter + 1 overflows in
  *         an edge-aligned mode, and every RepetitionCounter + 1 overflows or
  *         underflows in a centre-aligned one.
  * @note   TIM_RCR exists on TIM1 and TIM8 only - see
  *         @ref IS_TIM_REPETITION_COUNTER_INSTANCE().
  * @note   An update event forced by software or by the slave controller
  *         reloads the repetition counter at once, whatever it had counted down
  *         to.
  * @rmtoll RCR          REP           LL_TIM_SetRepetitionCounter
  * @param  TIMx Timer instance
  * @param  RepetitionCounter Value between 0 and @ref LL_TIM_MAX_REPETITION
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetRepetitionCounter(TIM_TypeDef *TIMx, uint32_t RepetitionCounter)
{
  WRITE_REG(TIMx->RCR, RepetitionCounter);
}

/**
  * @brief  Read back the repetition counter preload register.
  * @rmtoll RCR          REP           LL_TIM_GetRepetitionCounter
  * @param  TIMx Timer instance
  * @retval Value between 0 and @ref LL_TIM_MAX_REPETITION
  */
__STATIC_INLINE uint32_t LL_TIM_GetRepetitionCounter(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->RCR));
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_Capture_Compare Capture/compare common configuration
  * @{
  */

/**
  * @brief  Make CCxE, CCxNE and OCxM preloaded fields.
  * @note   With CCPC set, those fields only reach the hardware at a
  *         commutation event - a software COMG, or a rising edge of TRGI when
  *         @ref LL_TIM_CC_SetUpdateSource() allows it. That is what lets all
  *         three phases of a six-step drive change at the same instant.
  * @note   This bit only acts on channels that have a
  *         complementary output, so on TIM1 and TIM8 channels 1 to 3.
  * @rmtoll CR2          CCPC          LL_TIM_CC_EnablePreload
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_CC_EnablePreload(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->CR2, TIM_CR2_CCPC);
}

/**
  * @brief  Let CCxE, CCxNE and OCxM take effect as they are written.
  * @rmtoll CR2          CCPC          LL_TIM_CC_DisablePreload
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_CC_DisablePreload(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->CR2, TIM_CR2_CCPC);
}

/**
  * @brief  Tell whether CCxE, CCxNE and OCxM are preloaded.
  * @rmtoll CR2          CCPC          LL_TIM_CC_IsEnabledPreload
  * @param  TIMx Timer instance
  * @retval State of the CCPC bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_CC_IsEnabledPreload(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->CR2, TIM_CR2_CCPC) == (TIM_CR2_CCPC)) ? 1UL : 0UL);
}

/**
  * @brief  Choose what triggers a commutation.
  * @note   Only meaningful while @ref LL_TIM_CC_EnablePreload() is in force.
  * @rmtoll CR2          CCUS          LL_TIM_CC_SetUpdateSource
  * @param  TIMx Timer instance
  * @param  CCUpdateSource This parameter can be one of @ref TIM_LL_EC_CCUPDATESOURCE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_CC_SetUpdateSource(TIM_TypeDef *TIMx, uint32_t CCUpdateSource)
{
  MODIFY_REG(TIMx->CR2, TIM_CR2_CCUS, CCUpdateSource);
}

/**
  * @brief  Read back what triggers a commutation.
  * @rmtoll CR2          CCUS          LL_TIM_CC_GetUpdateSource
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_CCUPDATESOURCE
  */
__STATIC_INLINE uint32_t LL_TIM_CC_GetUpdateSource(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->CR2, TIM_CR2_CCUS));
}

/**
  * @brief  Choose what raises the capture/compare DMA requests.
  * @note   With @ref LL_TIM_CCDMAREQUEST_UPDATE all four CCx DMA requests come
  *         from the update event instead of from their own channel event, which
  *         is how a whole set of compare values is refreshed once per period.
  * @rmtoll CR2          CCDS          LL_TIM_CC_SetDMAReqTrigger
  * @param  TIMx Timer instance
  * @param  DMAReqTrigger This parameter can be one of @ref TIM_LL_EC_CCDMAREQUEST
  * @retval None
  */
__STATIC_INLINE void LL_TIM_CC_SetDMAReqTrigger(TIM_TypeDef *TIMx, uint32_t DMAReqTrigger)
{
  MODIFY_REG(TIMx->CR2, TIM_CR2_CCDS, DMAReqTrigger);
}

/**
  * @brief  Read back what raises the capture/compare DMA requests.
  * @rmtoll CR2          CCDS          LL_TIM_CC_GetDMAReqTrigger
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_CCDMAREQUEST
  */
__STATIC_INLINE uint32_t LL_TIM_CC_GetDMAReqTrigger(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->CR2, TIM_CR2_CCDS));
}

/**
  * @brief  Enable one capture/compare channel.
  * @note   On an output channel this connects OCx to the output stage; on TIM1
  *         and TIM8 nothing reaches the pin until
  *         @ref LL_TIM_EnableAllOutputs() is called as well. On an input
  *         channel this starts the capture.
  * @note   CCxS and, on the advanced timers, the whole CCxE / CCxNE / OCxM
  *         group may be preloaded - see @ref LL_TIM_CC_EnablePreload().
  * @rmtoll CCER         CC1E          LL_TIM_CC_EnableChannel\n
  *         CCER         CC2E          LL_TIM_CC_EnableChannel\n
  *         CCER         CC3E          LL_TIM_CC_EnableChannel\n
  *         CCER         CC4E          LL_TIM_CC_EnableChannel
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_TIM_CC_EnableChannel(TIM_TypeDef *TIMx, uint32_t Channel)
{
  SET_BIT(TIMx->CCER, TIM_CCER_CC1E << TIM_CCER_SHIFT(Channel));
}

/**
  * @brief  Disable one capture/compare channel.
  * @note   CCxS can only be written while CCxE is 0. Clearing CCxE also
  *         clears that channel's ICxPSC (measured): write the input prescaler
  *         again, before or after enabling the channel.
  * @rmtoll CCER         CC1E          LL_TIM_CC_DisableChannel\n
  *         CCER         CC2E          LL_TIM_CC_DisableChannel\n
  *         CCER         CC3E          LL_TIM_CC_DisableChannel\n
  *         CCER         CC4E          LL_TIM_CC_DisableChannel
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_TIM_CC_DisableChannel(TIM_TypeDef *TIMx, uint32_t Channel)
{
  CLEAR_BIT(TIMx->CCER, TIM_CCER_CC1E << TIM_CCER_SHIFT(Channel));
}

/**
  * @brief  Tell whether one capture/compare channel is enabled.
  * @rmtoll CCER         CC1E          LL_TIM_CC_IsEnabledChannel\n
  *         CCER         CC2E          LL_TIM_CC_IsEnabledChannel\n
  *         CCER         CC3E          LL_TIM_CC_IsEnabledChannel\n
  *         CCER         CC4E          LL_TIM_CC_IsEnabledChannel
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval State of the CCxE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_CC_IsEnabledChannel(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  uint32_t mask = TIM_CCER_CC1E << TIM_CCER_SHIFT(Channel);

  return ((READ_BIT(TIMx->CCER, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Enable the complementary output of one channel.
  * @note   Channels 1 to 3 of TIM1 and TIM8 only - see
  *         @ref IS_TIM_CCXN_INSTANCE(). The matching CCER bit is reserved
  *         everywhere else.
  * @rmtoll CCER         CC1NE         LL_TIM_CC_EnableComplementaryChannel\n
  *         CCER         CC2NE         LL_TIM_CC_EnableComplementaryChannel\n
  *         CCER         CC3NE         LL_TIM_CC_EnableComplementaryChannel
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL except LL_TIM_CHANNEL_CH4
  * @retval None
  */
__STATIC_INLINE void LL_TIM_CC_EnableComplementaryChannel(TIM_TypeDef *TIMx, uint32_t Channel)
{
  SET_BIT(TIMx->CCER, TIM_CCER_CC1NE << TIM_CCER_SHIFT(Channel));
}

/**
  * @brief  Disable the complementary output of one channel.
  * @rmtoll CCER         CC1NE         LL_TIM_CC_DisableComplementaryChannel\n
  *         CCER         CC2NE         LL_TIM_CC_DisableComplementaryChannel\n
  *         CCER         CC3NE         LL_TIM_CC_DisableComplementaryChannel
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL except LL_TIM_CHANNEL_CH4
  * @retval None
  */
__STATIC_INLINE void LL_TIM_CC_DisableComplementaryChannel(TIM_TypeDef *TIMx, uint32_t Channel)
{
  CLEAR_BIT(TIMx->CCER, TIM_CCER_CC1NE << TIM_CCER_SHIFT(Channel));
}

/**
  * @brief  Tell whether the complementary output of one channel is enabled.
  * @rmtoll CCER         CC1NE         LL_TIM_CC_IsEnabledComplementaryChannel\n
  *         CCER         CC2NE         LL_TIM_CC_IsEnabledComplementaryChannel\n
  *         CCER         CC3NE         LL_TIM_CC_IsEnabledComplementaryChannel
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL except LL_TIM_CHANNEL_CH4
  * @retval State of the CCxNE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_CC_IsEnabledComplementaryChannel(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  uint32_t mask = TIM_CCER_CC1NE << TIM_CCER_SHIFT(Channel);

  return ((READ_BIT(TIMx->CCER, mask) == mask) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_Output_Channel Output channel configuration
  * @{
  */

/**
  * @brief  Set the output compare mode of one channel.
  * @note   This also clears CCxS, i.e. it makes the channel an output. CCxS can
  *         only be written while the channel is disabled, so
  *         call @ref LL_TIM_CC_DisableChannel() first when the channel was an
  *         input.
  * @note   @ref LL_TIM_OCMODE_FORCED_ACTIVE and
  *         @ref LL_TIM_OCMODE_FORCED_INACTIVE drive OCxREF from software while
  *         the comparison keeps running underneath.
  * @rmtoll CCMR1        OC1M          LL_TIM_OC_SetMode\n
  *         CCMR1        CC1S          LL_TIM_OC_SetMode\n
  *         CCMR1        OC2M          LL_TIM_OC_SetMode\n
  *         CCMR1        CC2S          LL_TIM_OC_SetMode\n
  *         CCMR2        OC3M          LL_TIM_OC_SetMode\n
  *         CCMR2        CC3S          LL_TIM_OC_SetMode\n
  *         CCMR2        OC4M          LL_TIM_OC_SetMode\n
  *         CCMR2        CC4S          LL_TIM_OC_SetMode
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @param  Mode This parameter can be one of @ref TIM_LL_EC_OCMODE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_SetMode(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t Mode)
{
  __IO uint32_t *ccmr = TIM_CCMR_REG(TIMx, Channel);
  uint32_t shift = TIM_CCMR_SHIFT(Channel);

  MODIFY_REG(*ccmr,
             ((TIM_CCMR1_OC1M | TIM_CCMR1_CC1S) << shift),
             (Mode << shift));
}

/**
  * @brief  Read back the output compare mode of one channel.
  * @rmtoll CCMR1        OC1M          LL_TIM_OC_GetMode\n
  *         CCMR1        OC2M          LL_TIM_OC_GetMode\n
  *         CCMR2        OC3M          LL_TIM_OC_GetMode\n
  *         CCMR2        OC4M          LL_TIM_OC_GetMode
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval One of @ref TIM_LL_EC_OCMODE
  */
__STATIC_INLINE uint32_t LL_TIM_OC_GetMode(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  const __IO uint32_t *ccmr = TIM_CCMR_REG_RO(TIMx, Channel);
  uint32_t shift = TIM_CCMR_SHIFT(Channel);

  return ((READ_BIT(*ccmr, TIM_CCMR1_OC1M << shift)) >> shift);
}

/**
  * @brief  Set the polarity of the main output of one channel.
  * @note   @ref LL_TIM_OCPOLARITY_LOW inverts OCx with respect to OCxREF; the
  *         reference signal itself is always active high.
  * @note   CCxP is frozen by lock level 2.
  * @rmtoll CCER         CC1P          LL_TIM_OC_SetPolarity\n
  *         CCER         CC2P          LL_TIM_OC_SetPolarity\n
  *         CCER         CC3P          LL_TIM_OC_SetPolarity\n
  *         CCER         CC4P          LL_TIM_OC_SetPolarity
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @param  Polarity This parameter can be one of @ref TIM_LL_EC_OCPOLARITY
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_SetPolarity(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t Polarity)
{
  uint32_t shift = TIM_CCER_SHIFT(Channel);

  MODIFY_REG(TIMx->CCER, (TIM_CCER_CC1P << shift), (Polarity << shift));
}

/**
  * @brief  Read back the polarity of the main output of one channel.
  * @rmtoll CCER         CC1P          LL_TIM_OC_GetPolarity\n
  *         CCER         CC2P          LL_TIM_OC_GetPolarity\n
  *         CCER         CC3P          LL_TIM_OC_GetPolarity\n
  *         CCER         CC4P          LL_TIM_OC_GetPolarity
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval One of @ref TIM_LL_EC_OCPOLARITY
  */
__STATIC_INLINE uint32_t LL_TIM_OC_GetPolarity(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  uint32_t shift = TIM_CCER_SHIFT(Channel);

  return ((READ_BIT(TIMx->CCER, (TIM_CCER_CC1P << shift))) >> shift);
}

/**
  * @brief  Set the polarity of the complementary output of one channel.
  * @note   Channels 1 to 3 of TIM1 and TIM8 only. Note the encoding of
  *         CCxNP = 0 means OCxN is OCxREF INVERTED, which is
  *         the usual complementary behaviour, and CCxNP = 1 makes OCxN follow
  *         OCxREF. @ref LL_TIM_OCPOLARITY_HIGH keeps the usual one.
  * @note   CCxNP is frozen by lock level 2.
  * @rmtoll CCER         CC1NP         LL_TIM_OC_SetComplementaryPolarity\n
  *         CCER         CC2NP         LL_TIM_OC_SetComplementaryPolarity\n
  *         CCER         CC3NP         LL_TIM_OC_SetComplementaryPolarity
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL except LL_TIM_CHANNEL_CH4
  * @param  Polarity This parameter can be one of @ref TIM_LL_EC_OCPOLARITY
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_SetComplementaryPolarity(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t Polarity)
{
  uint32_t shift = TIM_CCER_SHIFT(Channel);

  MODIFY_REG(TIMx->CCER, (TIM_CCER_CC1NP << shift),
             (Polarity << (shift + (TIM_CCER_CC1NP_Pos - TIM_CCER_CC1P_Pos))));
}

/**
  * @brief  Read back the polarity of the complementary output of one channel.
  * @rmtoll CCER         CC1NP         LL_TIM_OC_GetComplementaryPolarity\n
  *         CCER         CC2NP         LL_TIM_OC_GetComplementaryPolarity\n
  *         CCER         CC3NP         LL_TIM_OC_GetComplementaryPolarity
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL except LL_TIM_CHANNEL_CH4
  * @retval One of @ref TIM_LL_EC_OCPOLARITY
  */
__STATIC_INLINE uint32_t LL_TIM_OC_GetComplementaryPolarity(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  uint32_t shift = TIM_CCER_SHIFT(Channel) + (TIM_CCER_CC1NP_Pos - TIM_CCER_CC1P_Pos);

  return ((READ_BIT(TIMx->CCER, (TIM_CCER_CC1NP << TIM_CCER_SHIFT(Channel)))) >> shift);
}

/**
  * @brief  Set the level the main output takes while the outputs are off.
  * @note   OISx only matters once MOE is 0, and on a channel with a
  *         complementary output the level is only driven after the dead time
  *         has run out (manual). Measured: true after a break event; when MOE
  *         is cleared by software the level is driven at once. OISx = OISxN
  *         = 1 gives both pins low.
  * @note   OISx is frozen by lock level 1.
  * @rmtoll CR2          OIS1          LL_TIM_OC_SetIdleState\n
  *         CR2          OIS2          LL_TIM_OC_SetIdleState\n
  *         CR2          OIS3          LL_TIM_OC_SetIdleState\n
  *         CR2          OIS4          LL_TIM_OC_SetIdleState
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @param  IdleState This parameter can be one of @ref TIM_LL_EC_OCIDLESTATE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_SetIdleState(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t IdleState)
{
  uint32_t shift = TIM_CR2_OIS_SHIFT(Channel);

  MODIFY_REG(TIMx->CR2, (TIM_CR2_OIS1 << (shift - TIM_CR2_OIS1_Pos)), (IdleState << shift));
}

/**
  * @brief  Read back the idle level of the main output of one channel.
  * @rmtoll CR2          OIS1          LL_TIM_OC_GetIdleState\n
  *         CR2          OIS2          LL_TIM_OC_GetIdleState\n
  *         CR2          OIS3          LL_TIM_OC_GetIdleState\n
  *         CR2          OIS4          LL_TIM_OC_GetIdleState
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval One of @ref TIM_LL_EC_OCIDLESTATE
  */
__STATIC_INLINE uint32_t LL_TIM_OC_GetIdleState(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  uint32_t shift = TIM_CR2_OIS_SHIFT(Channel);

  return ((READ_BIT(TIMx->CR2, (TIM_CR2_OIS1 << (shift - TIM_CR2_OIS1_Pos)))) >> shift);
}

/**
  * @brief  Set the level the complementary output takes while the outputs are
  *         off.
  * @note   Channels 1 to 3 of TIM1 and TIM8 only. The manual adds that
  *         OCxN can only actually reach 1 when CCxP or CCxNP is set.
  *         Measured: with CCxP = CCxNP = 0, OIS1N = 1 and OIS1 = 0, CH1N was
  *         high while MOE = 0; with OIS1 = OIS1N = 1 both pins were low.
  * @note   OISxN is frozen by lock level 1.
  * @rmtoll CR2          OIS1N         LL_TIM_OC_SetComplementaryIdleState\n
  *         CR2          OIS2N         LL_TIM_OC_SetComplementaryIdleState\n
  *         CR2          OIS3N         LL_TIM_OC_SetComplementaryIdleState
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL except LL_TIM_CHANNEL_CH4
  * @param  IdleState This parameter can be one of @ref TIM_LL_EC_OCIDLESTATE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_SetComplementaryIdleState(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t IdleState)
{
  uint32_t shift = TIM_CR2_OIS_SHIFT(Channel) + 1U;

  MODIFY_REG(TIMx->CR2, (TIM_CR2_OIS1 << (shift - TIM_CR2_OIS1_Pos)), (IdleState << shift));
}

/**
  * @brief  Read back the idle level of the complementary output of one channel.
  * @rmtoll CR2          OIS1N         LL_TIM_OC_GetComplementaryIdleState\n
  *         CR2          OIS2N         LL_TIM_OC_GetComplementaryIdleState\n
  *         CR2          OIS3N         LL_TIM_OC_GetComplementaryIdleState
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL except LL_TIM_CHANNEL_CH4
  * @retval One of @ref TIM_LL_EC_OCIDLESTATE
  */
__STATIC_INLINE uint32_t LL_TIM_OC_GetComplementaryIdleState(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  uint32_t shift = TIM_CR2_OIS_SHIFT(Channel) + 1U;

  return ((READ_BIT(TIMx->CR2, (TIM_CR2_OIS1 << (shift - TIM_CR2_OIS1_Pos)))) >> shift);
}

/**
  * @brief  Let a trigger drive the output without waiting for the comparison.
  * @note   The fast enable only does anything while the
  *         channel is in PWM mode 1 or PWM mode 2.
  * @rmtoll CCMR1        OC1FE         LL_TIM_OC_EnableFast\n
  *         CCMR1        OC2FE         LL_TIM_OC_EnableFast\n
  *         CCMR2        OC3FE         LL_TIM_OC_EnableFast\n
  *         CCMR2        OC4FE         LL_TIM_OC_EnableFast
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_EnableFast(TIM_TypeDef *TIMx, uint32_t Channel)
{
  __IO uint32_t *ccmr = TIM_CCMR_REG(TIMx, Channel);

  SET_BIT(*ccmr, TIM_CCMR1_OC1FE << TIM_CCMR_SHIFT(Channel));
}

/**
  * @brief  Make the output wait for the comparison again.
  * @rmtoll CCMR1        OC1FE         LL_TIM_OC_DisableFast\n
  *         CCMR1        OC2FE         LL_TIM_OC_DisableFast\n
  *         CCMR2        OC3FE         LL_TIM_OC_DisableFast\n
  *         CCMR2        OC4FE         LL_TIM_OC_DisableFast
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_DisableFast(TIM_TypeDef *TIMx, uint32_t Channel)
{
  __IO uint32_t *ccmr = TIM_CCMR_REG(TIMx, Channel);

  CLEAR_BIT(*ccmr, TIM_CCMR1_OC1FE << TIM_CCMR_SHIFT(Channel));
}

/**
  * @brief  Tell whether the fast enable is on for one channel.
  * @rmtoll CCMR1        OC1FE         LL_TIM_OC_IsEnabledFast\n
  *         CCMR1        OC2FE         LL_TIM_OC_IsEnabledFast\n
  *         CCMR2        OC3FE         LL_TIM_OC_IsEnabledFast\n
  *         CCMR2        OC4FE         LL_TIM_OC_IsEnabledFast
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval State of the OCxFE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_OC_IsEnabledFast(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  const __IO uint32_t *ccmr = TIM_CCMR_REG_RO(TIMx, Channel);
  uint32_t mask = TIM_CCMR1_OC1FE << TIM_CCMR_SHIFT(Channel);

  return ((READ_BIT(*ccmr, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Make TIM_CCRx of one channel a preload register.
  * @note   With the preload on, a new compare value only reaches the comparator
  *         at the next update event, so the duty cycle changes between periods
  *         instead of inside one.
  * @note   OCxPE is frozen by lock level 3 while the channel is an output.
  * @rmtoll CCMR1        OC1PE         LL_TIM_OC_EnablePreload\n
  *         CCMR1        OC2PE         LL_TIM_OC_EnablePreload\n
  *         CCMR2        OC3PE         LL_TIM_OC_EnablePreload\n
  *         CCMR2        OC4PE         LL_TIM_OC_EnablePreload
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_EnablePreload(TIM_TypeDef *TIMx, uint32_t Channel)
{
  __IO uint32_t *ccmr = TIM_CCMR_REG(TIMx, Channel);

  SET_BIT(*ccmr, TIM_CCMR1_OC1PE << TIM_CCMR_SHIFT(Channel));
}

/**
  * @brief  Let a write to TIM_CCRx reach the comparator at once.
  * @rmtoll CCMR1        OC1PE         LL_TIM_OC_DisablePreload\n
  *         CCMR1        OC2PE         LL_TIM_OC_DisablePreload\n
  *         CCMR2        OC3PE         LL_TIM_OC_DisablePreload\n
  *         CCMR2        OC4PE         LL_TIM_OC_DisablePreload
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_DisablePreload(TIM_TypeDef *TIMx, uint32_t Channel)
{
  __IO uint32_t *ccmr = TIM_CCMR_REG(TIMx, Channel);

  CLEAR_BIT(*ccmr, TIM_CCMR1_OC1PE << TIM_CCMR_SHIFT(Channel));
}

/**
  * @brief  Tell whether TIM_CCRx of one channel is preloaded.
  * @rmtoll CCMR1        OC1PE         LL_TIM_OC_IsEnabledPreload\n
  *         CCMR1        OC2PE         LL_TIM_OC_IsEnabledPreload\n
  *         CCMR2        OC3PE         LL_TIM_OC_IsEnabledPreload\n
  *         CCMR2        OC4PE         LL_TIM_OC_IsEnabledPreload
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval State of the OCxPE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_OC_IsEnabledPreload(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  const __IO uint32_t *ccmr = TIM_CCMR_REG_RO(TIMx, Channel);
  uint32_t mask = TIM_CCMR1_OC1PE << TIM_CCMR_SHIFT(Channel);

  return ((READ_BIT(*ccmr, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Let a high level on ETRF pull OCxREF low.
  * @note   OCxREF stays low until the next update event. The function only does
  *         anything in an output compare or PWM mode, never on a software
  *         forced output, and it needs an ETR pin - see
  *         @ref IS_TIM_OCXREF_CLEAR_INSTANCE().
  * @rmtoll CCMR1        OC1CE         LL_TIM_OC_EnableClear\n
  *         CCMR1        OC2CE         LL_TIM_OC_EnableClear\n
  *         CCMR2        OC3CE         LL_TIM_OC_EnableClear\n
  *         CCMR2        OC4CE         LL_TIM_OC_EnableClear
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_EnableClear(TIM_TypeDef *TIMx, uint32_t Channel)
{
  __IO uint32_t *ccmr = TIM_CCMR_REG(TIMx, Channel);

  SET_BIT(*ccmr, TIM_CCMR1_OC1CE << TIM_CCMR_SHIFT(Channel));
}

/**
  * @brief  Stop ETRF from clearing OCxREF.
  * @rmtoll CCMR1        OC1CE         LL_TIM_OC_DisableClear\n
  *         CCMR1        OC2CE         LL_TIM_OC_DisableClear\n
  *         CCMR2        OC3CE         LL_TIM_OC_DisableClear\n
  *         CCMR2        OC4CE         LL_TIM_OC_DisableClear
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_DisableClear(TIM_TypeDef *TIMx, uint32_t Channel)
{
  __IO uint32_t *ccmr = TIM_CCMR_REG(TIMx, Channel);

  CLEAR_BIT(*ccmr, TIM_CCMR1_OC1CE << TIM_CCMR_SHIFT(Channel));
}

/**
  * @brief  Tell whether ETRF may clear OCxREF of one channel.
  * @rmtoll CCMR1        OC1CE         LL_TIM_OC_IsEnabledClear\n
  *         CCMR1        OC2CE         LL_TIM_OC_IsEnabledClear\n
  *         CCMR2        OC3CE         LL_TIM_OC_IsEnabledClear\n
  *         CCMR2        OC4CE         LL_TIM_OC_IsEnabledClear
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval State of the OCxCE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_OC_IsEnabledClear(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  const __IO uint32_t *ccmr = TIM_CCMR_REG_RO(TIMx, Channel);
  uint32_t mask = TIM_CCMR1_OC1CE << TIM_CCMR_SHIFT(Channel);

  return ((READ_BIT(*ccmr, mask) == mask) ? 1UL : 0UL);
}

/**
  * @brief  Set the dead time inserted between OCx and OCxN.
  * @note   One DTG field serves every channel at once. The
  *         value is the raw DTG encoding the manual defines, not a number of
  *         tDTS periods; @ref __LL_TIM_CALC_DEADTIME() builds it from
  *         nanoseconds.
  * @note   DTG is frozen by lock level 1.
  * @rmtoll BDTR         DTG           LL_TIM_OC_SetDeadTime
  * @param  TIMx Timer instance
  * @param  DeadTime Value between 0 and @ref LL_TIM_MAX_DEADTIME
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_SetDeadTime(TIM_TypeDef *TIMx, uint32_t DeadTime)
{
  MODIFY_REG(TIMx->BDTR, TIM_BDTR_DTG, DeadTime);
}

/**
  * @brief  Read back the raw dead-time encoding.
  * @rmtoll BDTR         DTG           LL_TIM_OC_GetDeadTime
  * @param  TIMx Timer instance
  * @retval Value between 0 and @ref LL_TIM_MAX_DEADTIME
  */
__STATIC_INLINE uint32_t LL_TIM_OC_GetDeadTime(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->BDTR, TIM_BDTR_DTG));
}

/**
  * @brief  Set the compare value of one channel.
  * @note   Whether this takes effect at once or at the next update event
  *         depends on @ref LL_TIM_OC_EnablePreload().
  * @rmtoll CCR1         CCR1          LL_TIM_OC_SetCompare\n
  *         CCR2         CCR2          LL_TIM_OC_SetCompare\n
  *         CCR3         CCR3          LL_TIM_OC_SetCompare\n
  *         CCR4         CCR4          LL_TIM_OC_SetCompare
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @param  CompareValue Value between 0 and @ref LL_TIM_MAX_COMPARE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_SetCompare(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t CompareValue)
{
  __IO uint32_t *ccr = TIM_CCR_REG(TIMx, Channel);

  WRITE_REG(*ccr, CompareValue);
}

/**
  * @brief  Read back the compare value of one channel.
  * @rmtoll CCR1         CCR1          LL_TIM_OC_GetCompare\n
  *         CCR2         CCR2          LL_TIM_OC_GetCompare\n
  *         CCR3         CCR3          LL_TIM_OC_GetCompare\n
  *         CCR4         CCR4          LL_TIM_OC_GetCompare
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval Value between 0 and @ref LL_TIM_MAX_COMPARE
  */
__STATIC_INLINE uint32_t LL_TIM_OC_GetCompare(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  const __IO uint32_t *ccr = TIM_CCR_REG_RO(TIMx, Channel);

  return (READ_REG(*ccr));
}

/**
  * @brief  Set the compare value of channel 1.
  * @rmtoll CCR1         CCR1          LL_TIM_OC_SetCompareCH1
  * @param  TIMx Timer instance
  * @param  CompareValue Value between 0 and @ref LL_TIM_MAX_COMPARE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_SetCompareCH1(TIM_TypeDef *TIMx, uint32_t CompareValue)
{
  WRITE_REG(TIMx->CCR1, CompareValue);
}

/**
  * @brief  Set the compare value of channel 2.
  * @rmtoll CCR2         CCR2          LL_TIM_OC_SetCompareCH2
  * @param  TIMx Timer instance
  * @param  CompareValue Value between 0 and @ref LL_TIM_MAX_COMPARE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_SetCompareCH2(TIM_TypeDef *TIMx, uint32_t CompareValue)
{
  WRITE_REG(TIMx->CCR2, CompareValue);
}

/**
  * @brief  Set the compare value of channel 3.
  * @rmtoll CCR3         CCR3          LL_TIM_OC_SetCompareCH3
  * @param  TIMx Timer instance
  * @param  CompareValue Value between 0 and @ref LL_TIM_MAX_COMPARE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_SetCompareCH3(TIM_TypeDef *TIMx, uint32_t CompareValue)
{
  WRITE_REG(TIMx->CCR3, CompareValue);
}

/**
  * @brief  Set the compare value of channel 4.
  * @rmtoll CCR4         CCR4          LL_TIM_OC_SetCompareCH4
  * @param  TIMx Timer instance
  * @param  CompareValue Value between 0 and @ref LL_TIM_MAX_COMPARE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_OC_SetCompareCH4(TIM_TypeDef *TIMx, uint32_t CompareValue)
{
  WRITE_REG(TIMx->CCR4, CompareValue);
}

/**
  * @brief  Read back the compare value of channel 1.
  * @rmtoll CCR1         CCR1          LL_TIM_OC_GetCompareCH1
  * @param  TIMx Timer instance
  * @retval Value between 0 and @ref LL_TIM_MAX_COMPARE
  */
__STATIC_INLINE uint32_t LL_TIM_OC_GetCompareCH1(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->CCR1));
}

/**
  * @brief  Read back the compare value of channel 2.
  * @rmtoll CCR2         CCR2          LL_TIM_OC_GetCompareCH2
  * @param  TIMx Timer instance
  * @retval Value between 0 and @ref LL_TIM_MAX_COMPARE
  */
__STATIC_INLINE uint32_t LL_TIM_OC_GetCompareCH2(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->CCR2));
}

/**
  * @brief  Read back the compare value of channel 3.
  * @rmtoll CCR3         CCR3          LL_TIM_OC_GetCompareCH3
  * @param  TIMx Timer instance
  * @retval Value between 0 and @ref LL_TIM_MAX_COMPARE
  */
__STATIC_INLINE uint32_t LL_TIM_OC_GetCompareCH3(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->CCR3));
}

/**
  * @brief  Read back the compare value of channel 4.
  * @rmtoll CCR4         CCR4          LL_TIM_OC_GetCompareCH4
  * @param  TIMx Timer instance
  * @retval Value between 0 and @ref LL_TIM_MAX_COMPARE
  */
__STATIC_INLINE uint32_t LL_TIM_OC_GetCompareCH4(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->CCR4));
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_Input_Channel Input channel configuration
  * @{
  */

/**
  * @brief  Configure one input capture channel in a single pair of writes.
  * @note   The channel must be disabled while this runs: CCxS only accepts a
  *         write when CCxE is 0.
  * @note   The polarity lands in TIM_CCER and everything else in TIM_CCMRx, so
  *         the two registers are written one after the other, not atomically.
  * @note   ICPolarity is written raw: @ref LL_TIM_IC_POLARITY_RISING or
  *         @ref LL_TIM_IC_POLARITY_FALLING only. Both edges need the trigger
  *         path that @ref LL_TIM_IC_Init() sets up; {CCxNP, CCxP} = 11 does
  *         not capture them on this part.
  * @note   The four settings are separate parameters rather than one packed
  *         word, because the CCER polarity bits and the CCMR fields overlap
  *         when they are written at their natural positions: a packed word
  *         would need a private encoding that the unitary setters could not
  *         take.
  * @rmtoll CCMR1        CC1S          LL_TIM_IC_Config\n
  *         CCMR1        IC1PSC        LL_TIM_IC_Config\n
  *         CCMR1        IC1F          LL_TIM_IC_Config\n
  *         CCMR1        CC2S          LL_TIM_IC_Config\n
  *         CCMR1        IC2PSC        LL_TIM_IC_Config\n
  *         CCMR1        IC2F          LL_TIM_IC_Config\n
  *         CCMR2        CC3S          LL_TIM_IC_Config\n
  *         CCMR2        IC3PSC        LL_TIM_IC_Config\n
  *         CCMR2        IC3F          LL_TIM_IC_Config\n
  *         CCMR2        CC4S          LL_TIM_IC_Config\n
  *         CCMR2        IC4PSC        LL_TIM_IC_Config\n
  *         CCMR2        IC4F          LL_TIM_IC_Config\n
  *         CCER         CC1P          LL_TIM_IC_Config\n
  *         CCER         CC1NP         LL_TIM_IC_Config\n
  *         CCER         CC2P          LL_TIM_IC_Config\n
  *         CCER         CC2NP         LL_TIM_IC_Config\n
  *         CCER         CC3P          LL_TIM_IC_Config\n
  *         CCER         CC3NP         LL_TIM_IC_Config\n
  *         CCER         CC4P          LL_TIM_IC_Config
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @param  ICPolarity This parameter can be one of @ref TIM_LL_EC_IC_POLARITY
  * @param  ICActiveInput This parameter can be one of @ref TIM_LL_EC_ACTIVEINPUT
  * @param  ICPrescaler This parameter can be one of @ref TIM_LL_EC_ICPSC
  * @param  ICFilter This parameter can be one of @ref TIM_LL_EC_IC_FILTER
  * @retval None
  */
__STATIC_INLINE void LL_TIM_IC_Config(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t ICPolarity,
                                      uint32_t ICActiveInput, uint32_t ICPrescaler, uint32_t ICFilter)
{
  __IO uint32_t *ccmr = TIM_CCMR_REG(TIMx, Channel);
  uint32_t ccmr_shift = TIM_CCMR_SHIFT(Channel);
  uint32_t ccer_shift = TIM_CCER_SHIFT(Channel);

  MODIFY_REG(*ccmr,
             ((TIM_CCMR1_CC1S | TIM_CCMR1_IC1PSC | TIM_CCMR1_IC1F) << ccmr_shift),
             ((ICActiveInput | ICPrescaler | ICFilter) << ccmr_shift));

  MODIFY_REG(TIMx->CCER,
             ((TIM_CCER_CC1P | TIM_CCER_CC1NP) << ccer_shift),
             (ICPolarity << ccer_shift));
}

/**
  * @brief  Choose which input feeds the capture unit of one channel.
  * @note   Direct means ICx takes its own TIx, indirect means it takes the
  *         other TIx of the pair - the way a PWM input measurement puts a
  *         rising edge on one channel and a falling edge on the other - and TRC
  *         takes the selected internal trigger.
  * @note   Writable only while the channel is disabled.
  * @rmtoll CCMR1        CC1S          LL_TIM_IC_SetActiveInput\n
  *         CCMR1        CC2S          LL_TIM_IC_SetActiveInput\n
  *         CCMR2        CC3S          LL_TIM_IC_SetActiveInput\n
  *         CCMR2        CC4S          LL_TIM_IC_SetActiveInput
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @param  ICActiveInput This parameter can be one of @ref TIM_LL_EC_ACTIVEINPUT
  * @retval None
  */
__STATIC_INLINE void LL_TIM_IC_SetActiveInput(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t ICActiveInput)
{
  __IO uint32_t *ccmr = TIM_CCMR_REG(TIMx, Channel);
  uint32_t shift = TIM_CCMR_SHIFT(Channel);

  MODIFY_REG(*ccmr, (TIM_CCMR1_CC1S << shift), (ICActiveInput << shift));
}

/**
  * @brief  Read back which input feeds the capture unit of one channel.
  * @rmtoll CCMR1        CC1S          LL_TIM_IC_GetActiveInput\n
  *         CCMR1        CC2S          LL_TIM_IC_GetActiveInput\n
  *         CCMR2        CC3S          LL_TIM_IC_GetActiveInput\n
  *         CCMR2        CC4S          LL_TIM_IC_GetActiveInput
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval One of @ref TIM_LL_EC_ACTIVEINPUT, or 0 when the channel is an output
  */
__STATIC_INLINE uint32_t LL_TIM_IC_GetActiveInput(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  const __IO uint32_t *ccmr = TIM_CCMR_REG_RO(TIMx, Channel);
  uint32_t shift = TIM_CCMR_SHIFT(Channel);

  return ((READ_BIT(*ccmr, TIM_CCMR1_CC1S << shift)) >> shift);
}

/**
  * @brief  Set how many input events it takes to make one capture.
  * @note   The hardware clears ICxPSC when CCxE goes from 1 to 0
  *         (measured). A value written while the channel is disabled holds and
  *         takes effect when the channel is enabled; after disabling the
  *         channel, write it again.
  * @rmtoll CCMR1        IC1PSC        LL_TIM_IC_SetPrescaler\n
  *         CCMR1        IC2PSC        LL_TIM_IC_SetPrescaler\n
  *         CCMR2        IC3PSC        LL_TIM_IC_SetPrescaler\n
  *         CCMR2        IC4PSC        LL_TIM_IC_SetPrescaler
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @param  ICPrescaler This parameter can be one of @ref TIM_LL_EC_ICPSC
  * @retval None
  */
__STATIC_INLINE void LL_TIM_IC_SetPrescaler(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t ICPrescaler)
{
  __IO uint32_t *ccmr = TIM_CCMR_REG(TIMx, Channel);
  uint32_t shift = TIM_CCMR_SHIFT(Channel);

  MODIFY_REG(*ccmr, (TIM_CCMR1_IC1PSC << shift), (ICPrescaler << shift));
}

/**
  * @brief  Read back the input capture prescaler of one channel.
  * @rmtoll CCMR1        IC1PSC        LL_TIM_IC_GetPrescaler\n
  *         CCMR1        IC2PSC        LL_TIM_IC_GetPrescaler\n
  *         CCMR2        IC3PSC        LL_TIM_IC_GetPrescaler\n
  *         CCMR2        IC4PSC        LL_TIM_IC_GetPrescaler
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval One of @ref TIM_LL_EC_ICPSC
  */
__STATIC_INLINE uint32_t LL_TIM_IC_GetPrescaler(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  const __IO uint32_t *ccmr = TIM_CCMR_REG_RO(TIMx, Channel);
  uint32_t shift = TIM_CCMR_SHIFT(Channel);

  return ((READ_BIT(*ccmr, TIM_CCMR1_IC1PSC << shift)) >> shift);
}

/**
  * @brief  Set the digital filter of one input.
  * @note   The filter needs N identical samples in a row before it believes a
  *         level. The sampling clock is either the timer clock or a division of
  *         tDTS, so @ref LL_TIM_SetClockDivision() moves every filter at once.
  * @rmtoll CCMR1        IC1F          LL_TIM_IC_SetFilter\n
  *         CCMR1        IC2F          LL_TIM_IC_SetFilter\n
  *         CCMR2        IC3F          LL_TIM_IC_SetFilter\n
  *         CCMR2        IC4F          LL_TIM_IC_SetFilter
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @param  ICFilter This parameter can be one of @ref TIM_LL_EC_IC_FILTER
  * @retval None
  */
__STATIC_INLINE void LL_TIM_IC_SetFilter(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t ICFilter)
{
  __IO uint32_t *ccmr = TIM_CCMR_REG(TIMx, Channel);
  uint32_t shift = TIM_CCMR_SHIFT(Channel);

  MODIFY_REG(*ccmr, (TIM_CCMR1_IC1F << shift), (ICFilter << shift));
}

/**
  * @brief  Read back the digital filter of one input.
  * @rmtoll CCMR1        IC1F          LL_TIM_IC_GetFilter\n
  *         CCMR1        IC2F          LL_TIM_IC_GetFilter\n
  *         CCMR2        IC3F          LL_TIM_IC_GetFilter\n
  *         CCMR2        IC4F          LL_TIM_IC_GetFilter
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval One of @ref TIM_LL_EC_IC_FILTER
  */
__STATIC_INLINE uint32_t LL_TIM_IC_GetFilter(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  const __IO uint32_t *ccmr = TIM_CCMR_REG_RO(TIMx, Channel);
  uint32_t shift = TIM_CCMR_SHIFT(Channel);

  return ((READ_BIT(*ccmr, TIM_CCMR1_IC1F << shift)) >> shift);
}

/**
  * @brief  Set the edge a capture happens on.
  * @note   @ref LL_TIM_IC_POLARITY_RISING or @ref LL_TIM_IC_POLARITY_FALLING
  *         only. The manual's {CCxNP, CCxP} = 11 "both edges" does not
  *         capture both edges on this part (CCxNP is reserved on the
  *         general-purpose timers anyway); both edges come from the trigger
  *         path, see @ref LL_TIM_IC_Init(), and are not a polarity this
  *         function can set.
  * @note   CCxP and CCxNP are frozen by lock level 2.
  * @rmtoll CCER         CC1P          LL_TIM_IC_SetPolarity\n
  *         CCER         CC1NP         LL_TIM_IC_SetPolarity\n
  *         CCER         CC2P          LL_TIM_IC_SetPolarity\n
  *         CCER         CC2NP         LL_TIM_IC_SetPolarity\n
  *         CCER         CC3P          LL_TIM_IC_SetPolarity\n
  *         CCER         CC3NP         LL_TIM_IC_SetPolarity\n
  *         CCER         CC4P          LL_TIM_IC_SetPolarity
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @param  ICPolarity This parameter can be one of @ref TIM_LL_EC_IC_POLARITY
  * @retval None
  */
__STATIC_INLINE void LL_TIM_IC_SetPolarity(TIM_TypeDef *TIMx, uint32_t Channel, uint32_t ICPolarity)
{
  uint32_t shift = TIM_CCER_SHIFT(Channel);

  MODIFY_REG(TIMx->CCER,
             ((TIM_CCER_CC1P | TIM_CCER_CC1NP) << shift),
             (ICPolarity << shift));
}

/**
  * @brief  Read back the capture edge of one channel.
  * @note   A channel that captures both edges through the trigger path
  *         (@ref LL_TIM_IC_Init() with @ref LL_TIM_IC_POLARITY_BOTHEDGE) reads
  *         @ref LL_TIM_IC_POLARITY_RISING here: its CCxP is 0 and plays no
  *         part, the edges are selected by TS = TI1F_ED and CCxS = TRC.
  * @rmtoll CCER         CC1P          LL_TIM_IC_GetPolarity\n
  *         CCER         CC1NP         LL_TIM_IC_GetPolarity\n
  *         CCER         CC2P          LL_TIM_IC_GetPolarity\n
  *         CCER         CC2NP         LL_TIM_IC_GetPolarity\n
  *         CCER         CC3P          LL_TIM_IC_GetPolarity\n
  *         CCER         CC3NP         LL_TIM_IC_GetPolarity\n
  *         CCER         CC4P          LL_TIM_IC_GetPolarity
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval One of @ref TIM_LL_EC_IC_POLARITY
  */
__STATIC_INLINE uint32_t LL_TIM_IC_GetPolarity(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  uint32_t shift = TIM_CCER_SHIFT(Channel);

  return ((READ_BIT(TIMx->CCER, ((TIM_CCER_CC1P | TIM_CCER_CC1NP) << shift))) >> shift);
}

/**
  * @brief  Make TI1 the exclusive-or of the channel 1, 2 and 3 inputs.
  * @note   This is how a three-sensor Hall interface reaches one capture unit.
  * @rmtoll CR2          TI1S          LL_TIM_IC_EnableXORCombination
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_IC_EnableXORCombination(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->CR2, TIM_CR2_TI1S);
}

/**
  * @brief  Take TI1 from the channel 1 pin alone again.
  * @rmtoll CR2          TI1S          LL_TIM_IC_DisableXORCombination
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_IC_DisableXORCombination(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->CR2, TIM_CR2_TI1S);
}

/**
  * @brief  Tell whether TI1 is the exclusive-or of three inputs.
  * @rmtoll CR2          TI1S          LL_TIM_IC_IsEnabledXORCombination
  * @param  TIMx Timer instance
  * @retval State of the TI1S bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IC_IsEnabledXORCombination(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->CR2, TIM_CR2_TI1S) == (TIM_CR2_TI1S)) ? 1UL : 0UL);
}

/**
  * @brief  Read the captured value of one channel.
  * @note   Reading TIM_CCRx clears CCxIF. Read the flag
  *         first if both matter, and remember that CCxOF tells whether a
  *         capture was lost before this one.
  * @rmtoll CCR1         CCR1          LL_TIM_IC_GetCapture\n
  *         CCR2         CCR2          LL_TIM_IC_GetCapture\n
  *         CCR3         CCR3          LL_TIM_IC_GetCapture\n
  *         CCR4         CCR4          LL_TIM_IC_GetCapture
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval Captured counter value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_TIM_IC_GetCapture(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  const __IO uint32_t *ccr = TIM_CCR_REG_RO(TIMx, Channel);

  return (READ_REG(*ccr));
}

/**
  * @brief  Read the captured value of channel 1.
  * @rmtoll CCR1         CCR1          LL_TIM_IC_GetCaptureCH1
  * @param  TIMx Timer instance
  * @retval Captured counter value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_TIM_IC_GetCaptureCH1(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->CCR1));
}

/**
  * @brief  Read the captured value of channel 2.
  * @rmtoll CCR2         CCR2          LL_TIM_IC_GetCaptureCH2
  * @param  TIMx Timer instance
  * @retval Captured counter value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_TIM_IC_GetCaptureCH2(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->CCR2));
}

/**
  * @brief  Read the captured value of channel 3.
  * @rmtoll CCR3         CCR3          LL_TIM_IC_GetCaptureCH3
  * @param  TIMx Timer instance
  * @retval Captured counter value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_TIM_IC_GetCaptureCH3(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->CCR3));
}

/**
  * @brief  Read the captured value of channel 4.
  * @rmtoll CCR4         CCR4          LL_TIM_IC_GetCaptureCH4
  * @param  TIMx Timer instance
  * @retval Captured counter value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_TIM_IC_GetCaptureCH4(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->CCR4));
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_Clock_Selection Counter clock selection
  * @{
  */

/**
  * @brief  Choose what clocks the counter.
  * @note   The three clock sources the manual describes land in two different fields,
  *         so this function writes both: SMS = 111 for external clock mode 1,
  *         ECE for external clock mode 2, neither for the internal clock.
  * @note   External clock mode 1 takes its edge from TRGI, so select the input
  *         with @ref LL_TIM_SetTriggerInput() first - and note that TS is only
  *         writable while SMS is still 000.
  * @note   The internal timer clock has to keep running whatever the source:
  *         the external input is resynchronised and filtered with it, and an
  *         external pulse must stay valid for more than two timer clock periods.
  * @rmtoll SMCR         SMS           LL_TIM_SetClockSource\n
  *         SMCR         ECE           LL_TIM_SetClockSource
  * @param  TIMx Timer instance
  * @param  ClockSource This parameter can be one of @ref TIM_LL_EC_CLOCKSOURCE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetClockSource(TIM_TypeDef *TIMx, uint32_t ClockSource)
{
  MODIFY_REG(TIMx->SMCR, (TIM_SMCR_SMS | TIM_SMCR_ECE), ClockSource);
}

/**
  * @brief  Put the counter under the encoder interface.
  * @note   Both channel 1 and channel 2 must be inputs and enabled, and neither
  *         may use @ref LL_TIM_IC_POLARITY_BOTHEDGE.
  * @note   DIR becomes read-only: the hardware drives it from the phase
  *         relationship of the two inputs.
  * @rmtoll SMCR         SMS           LL_TIM_SetEncoderMode
  * @param  TIMx Timer instance
  * @param  EncoderMode This parameter can be one of @ref TIM_LL_EC_ENCODERMODE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetEncoderMode(TIM_TypeDef *TIMx, uint32_t EncoderMode)
{
  MODIFY_REG(TIMx->SMCR, TIM_SMCR_SMS, EncoderMode);
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_Timer_Synchronisation Timer synchronisation
  * @{
  */

/**
  * @brief  Choose what this timer sends out on TRGO.
  * @note   TRGO reaches the ITRx inputs of the timers listed in the manual, and also the trigger inputs of other peripherals.
  * @note   Measured: on TIM10 / TIM11 / TIM13 / TIM14, @ref LL_TIM_TRGO_UPDATE
  *         did not reach TIM9 / TIM12; @ref LL_TIM_TRGO_OC1REF did. The other
  *         TRGO choices were not tried on those four timers.
  * @rmtoll CR2          MMS           LL_TIM_SetTriggerOutput
  * @param  TIMx Timer instance
  * @param  TimerSynchronisation This parameter can be one of @ref TIM_LL_EC_TRGO
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetTriggerOutput(TIM_TypeDef *TIMx, uint32_t TimerSynchronisation)
{
  MODIFY_REG(TIMx->CR2, TIM_CR2_MMS, TimerSynchronisation);
}

/**
  * @brief  Read back what this timer sends out on TRGO.
  * @rmtoll CR2          MMS           LL_TIM_GetTriggerOutput
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_TRGO
  */
__STATIC_INLINE uint32_t LL_TIM_GetTriggerOutput(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->CR2, TIM_CR2_MMS));
}

/**
  * @brief  Select the slave mode.
  * @note   @ref LL_TIM_SLAVEMODE_RESET re-initialises the counter and raises an
  *         update on every rising edge of TRGI; @ref LL_TIM_SLAVEMODE_GATED
  *         runs the counter clock while TRGI is high; @ref
  *         LL_TIM_SLAVEMODE_TRIGGER starts the counter on a rising edge of TRGI
  *         without resetting it.
  * @note   Gated and trigger mode drive CEN in hardware.
  * @rmtoll SMCR         SMS           LL_TIM_SetSlaveMode
  * @param  TIMx Timer instance
  * @param  SlaveMode This parameter can be one of @ref TIM_LL_EC_SLAVEMODE
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetSlaveMode(TIM_TypeDef *TIMx, uint32_t SlaveMode)
{
  MODIFY_REG(TIMx->SMCR, TIM_SMCR_SMS, SlaveMode);
}

/**
  * @brief  Read back the slave mode.
  * @rmtoll SMCR         SMS           LL_TIM_GetSlaveMode
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_SLAVEMODE or @ref TIM_LL_EC_ENCODERMODE, or
  *         @ref LL_TIM_CLOCKSOURCE_EXT_MODE1
  */
__STATIC_INLINE uint32_t LL_TIM_GetSlaveMode(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->SMCR, TIM_SMCR_SMS));
}

/**
  * @brief  Select the trigger input of the slave-mode controller.
  * @note   TS can only be written while SMS is 000. Disable
  *         the slave mode, write TS, then select the slave mode again.
  * @note   Which timer sits behind ITR0..ITR3 depends on the instance - see the
  *         table at the top of this file. TIM10, TIM11, TIM13 and TIM14 have no
  *         internal trigger input at all.
  * @rmtoll SMCR         TS            LL_TIM_SetTriggerInput
  * @param  TIMx Timer instance
  * @param  TriggerInput This parameter can be one of @ref TIM_LL_EC_TS
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetTriggerInput(TIM_TypeDef *TIMx, uint32_t TriggerInput)
{
  MODIFY_REG(TIMx->SMCR, TIM_SMCR_TS, TriggerInput);
}

/**
  * @brief  Read back the trigger input selection.
  * @rmtoll SMCR         TS            LL_TIM_GetTriggerInput
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_TS
  */
__STATIC_INLINE uint32_t LL_TIM_GetTriggerInput(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->SMCR, TIM_SMCR_TS));
}

/**
  * @brief  Delay the reaction to TRGI so that master and slave stay in step.
  * @rmtoll SMCR         MSM           LL_TIM_EnableMasterSlaveMode
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableMasterSlaveMode(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->SMCR, TIM_SMCR_MSM);
}

/**
  * @brief  React to TRGI without the synchronisation delay.
  * @rmtoll SMCR         MSM           LL_TIM_DisableMasterSlaveMode
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableMasterSlaveMode(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->SMCR, TIM_SMCR_MSM);
}

/**
  * @brief  Tell whether the master/slave synchronisation delay is on.
  * @rmtoll SMCR         MSM           LL_TIM_IsEnabledMasterSlaveMode
  * @param  TIMx Timer instance
  * @retval State of the MSM bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledMasterSlaveMode(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SMCR, TIM_SMCR_MSM) == (TIM_SMCR_MSM)) ? 1UL : 0UL);
}

/**
  * @brief  Configure the external trigger input in one write.
  * @note   ETRP must not be faster than a quarter of the timer clock; divide it
  *         first when it is.
  * @note   In external clock mode 2 the divider comes before the filter, which
  *         is what lets ETR run faster than the timer clock.
  * @rmtoll SMCR         ETP           LL_TIM_ConfigETR\n
  *         SMCR         ETPS          LL_TIM_ConfigETR\n
  *         SMCR         ETF           LL_TIM_ConfigETR
  * @param  TIMx Timer instance
  * @param  ETRPolarity This parameter can be one of @ref TIM_LL_EC_ETR_POLARITY
  * @param  ETRPrescaler This parameter can be one of @ref TIM_LL_EC_ETR_PRESCALER
  * @param  ETRFilter This parameter can be one of @ref TIM_LL_EC_ETR_FILTER
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ConfigETR(TIM_TypeDef *TIMx, uint32_t ETRPolarity, uint32_t ETRPrescaler,
                                      uint32_t ETRFilter)
{
  MODIFY_REG(TIMx->SMCR, (TIM_SMCR_ETP | TIM_SMCR_ETPS | TIM_SMCR_ETF),
             (ETRPolarity | ETRPrescaler | ETRFilter));
}

/**
  * @brief  Set the polarity of the external trigger input.
  * @rmtoll SMCR         ETP           LL_TIM_SetETRPolarity
  * @param  TIMx Timer instance
  * @param  ETRPolarity This parameter can be one of @ref TIM_LL_EC_ETR_POLARITY
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetETRPolarity(TIM_TypeDef *TIMx, uint32_t ETRPolarity)
{
  MODIFY_REG(TIMx->SMCR, TIM_SMCR_ETP, ETRPolarity);
}

/**
  * @brief  Read back the polarity of the external trigger input.
  * @rmtoll SMCR         ETP           LL_TIM_GetETRPolarity
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_ETR_POLARITY
  */
__STATIC_INLINE uint32_t LL_TIM_GetETRPolarity(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->SMCR, TIM_SMCR_ETP));
}

/**
  * @brief  Set the divider in front of the external trigger filter.
  * @rmtoll SMCR         ETPS          LL_TIM_SetETRPrescaler
  * @param  TIMx Timer instance
  * @param  ETRPrescaler This parameter can be one of @ref TIM_LL_EC_ETR_PRESCALER
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetETRPrescaler(TIM_TypeDef *TIMx, uint32_t ETRPrescaler)
{
  MODIFY_REG(TIMx->SMCR, TIM_SMCR_ETPS, ETRPrescaler);
}

/**
  * @brief  Read back the external trigger divider.
  * @rmtoll SMCR         ETPS          LL_TIM_GetETRPrescaler
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_ETR_PRESCALER
  */
__STATIC_INLINE uint32_t LL_TIM_GetETRPrescaler(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->SMCR, TIM_SMCR_ETPS));
}

/**
  * @brief  Set the digital filter of the external trigger input.
  * @rmtoll SMCR         ETF           LL_TIM_SetETRFilter
  * @param  TIMx Timer instance
  * @param  ETRFilter This parameter can be one of @ref TIM_LL_EC_ETR_FILTER
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetETRFilter(TIM_TypeDef *TIMx, uint32_t ETRFilter)
{
  MODIFY_REG(TIMx->SMCR, TIM_SMCR_ETF, ETRFilter);
}

/**
  * @brief  Read back the digital filter of the external trigger input.
  * @rmtoll SMCR         ETF           LL_TIM_GetETRFilter
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_ETR_FILTER
  */
__STATIC_INLINE uint32_t LL_TIM_GetETRFilter(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->SMCR, TIM_SMCR_ETF));
}

/**
  * @brief  Let ETRF clock the counter (external clock mode 2).
  * @note   This can be combined with a slave mode: ETR counts while another
  *         timer's TRGO resets or gates the counter.
  * @rmtoll SMCR         ECE           LL_TIM_EnableExternalClock
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableExternalClock(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->SMCR, TIM_SMCR_ECE);
}

/**
  * @brief  Stop ETRF from clocking the counter.
  * @rmtoll SMCR         ECE           LL_TIM_DisableExternalClock
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableExternalClock(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->SMCR, TIM_SMCR_ECE);
}

/**
  * @brief  Tell whether external clock mode 2 is on.
  * @rmtoll SMCR         ECE           LL_TIM_IsEnabledExternalClock
  * @param  TIMx Timer instance
  * @retval State of the ECE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledExternalClock(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SMCR, TIM_SMCR_ECE) == (TIM_SMCR_ECE)) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_Break_Function Break function and output control
  * @{
  */

/**
  * @brief  Let the timer drive its output pins.
  * @note   MOE is the master output enable bit of TIM_BDTR: with it clear,
  *         no OCx or OCxN reaches a pin whatever CCxE and CCxNE say. A break
  *         event clears it asynchronously and it cannot be set again while the
  *         break input is still asserted, because the break is level sensitive.
  * @rmtoll BDTR         MOE           LL_TIM_EnableAllOutputs
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableAllOutputs(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->BDTR, TIM_BDTR_MOE);
}

/**
  * @brief  Take the output pins away from the timer.
  * @note   What the pins do next is decided by OSSI and, for a channel that is
  *         still enabled, by OISx and OISxN.
  * @note   Measured: the idle levels are reached at once, with no dead time
  *         between OCx and OCxN (unlike a break event), and setting MOE
  *         again also switches without dead time. OISx = OISxN = 1 gives both
  *         pins low.
  * @rmtoll BDTR         MOE           LL_TIM_DisableAllOutputs
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableAllOutputs(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->BDTR, TIM_BDTR_MOE);
}

/**
  * @brief  Tell whether the timer may drive its output pins.
  * @rmtoll BDTR         MOE           LL_TIM_IsEnabledAllOutputs
  * @param  TIMx Timer instance
  * @retval State of the MOE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledAllOutputs(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->BDTR, TIM_BDTR_MOE) == (TIM_BDTR_MOE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the hardware set MOE again at the next update event.
  * @note   AOE is frozen by lock level 1.
  * @rmtoll BDTR         AOE           LL_TIM_EnableAutomaticOutput
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableAutomaticOutput(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->BDTR, TIM_BDTR_AOE);
}

/**
  * @brief  Require software to set MOE again after a break.
  * @rmtoll BDTR         AOE           LL_TIM_DisableAutomaticOutput
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableAutomaticOutput(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->BDTR, TIM_BDTR_AOE);
}

/**
  * @brief  Tell whether MOE comes back by itself.
  * @rmtoll BDTR         AOE           LL_TIM_IsEnabledAutomaticOutput
  * @param  TIMx Timer instance
  * @retval State of the AOE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledAutomaticOutput(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->BDTR, TIM_BDTR_AOE) == (TIM_BDTR_AOE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the break input disable the outputs.
  * @note   BKE is frozen by lock level 1.
  * @note   Measured: BKE = 1 is also needed for the software break
  *         (@ref LL_TIM_GenerateEvent_BRK()).
  * @rmtoll BDTR         BKE           LL_TIM_EnableBRK
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableBRK(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->BDTR, TIM_BDTR_BKE);
}

/**
  * @brief  Ignore the break input.
  * @rmtoll BDTR         BKE           LL_TIM_DisableBRK
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableBRK(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->BDTR, TIM_BDTR_BKE);
}

/**
  * @brief  Tell whether the break input is allowed to disable the outputs.
  * @rmtoll BDTR         BKE           LL_TIM_IsEnabledBRK
  * @param  TIMx Timer instance
  * @retval State of the BKE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledBRK(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->BDTR, TIM_BDTR_BKE) == (TIM_BDTR_BKE)) ? 1UL : 0UL);
}

/**
  * @brief  Enable the break input and set its polarity in one write.
  * @note   BKE and BKP are both frozen by lock level 1, so this is the call to
  *         make before the lock is set.
  * @rmtoll BDTR         BKE           LL_TIM_ConfigBRK\n
  *         BDTR         BKP           LL_TIM_ConfigBRK
  * @param  TIMx Timer instance
  * @param  BreakState This parameter can be one of @ref TIM_LL_EC_BREAK_ENABLE
  * @param  BreakPolarity This parameter can be one of @ref TIM_LL_EC_BREAK_POLARITY
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ConfigBRK(TIM_TypeDef *TIMx, uint32_t BreakState, uint32_t BreakPolarity)
{
  MODIFY_REG(TIMx->BDTR, (TIM_BDTR_BKE | TIM_BDTR_BKP), (BreakState | BreakPolarity));
}

/**
  * @brief  Set which level of the break input means "braking".
  * @note   BKP is frozen by lock level 1.
  * @rmtoll BDTR         BKP           LL_TIM_SetBreakPolarity
  * @param  TIMx Timer instance
  * @param  BreakPolarity This parameter can be one of @ref TIM_LL_EC_BREAK_POLARITY
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetBreakPolarity(TIM_TypeDef *TIMx, uint32_t BreakPolarity)
{
  MODIFY_REG(TIMx->BDTR, TIM_BDTR_BKP, BreakPolarity);
}

/**
  * @brief  Read back the break polarity.
  * @rmtoll BDTR         BKP           LL_TIM_GetBreakPolarity
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_BREAK_POLARITY
  */
__STATIC_INLINE uint32_t LL_TIM_GetBreakPolarity(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->BDTR, TIM_BDTR_BKP));
}

/**
  * @brief  Set what a disabled output does while MOE is 0.
  * @note   OSSI is frozen by lock level 2, and its exact
  *         effect also depends on SYSCFG_TIMCFGR - see the block comment at the
  *         top of this file.
  * @rmtoll BDTR         OSSI          LL_TIM_SetOffStateIdle
  * @param  TIMx Timer instance
  * @param  OffStateIdle This parameter can be one of @ref TIM_LL_EC_OSSI
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetOffStateIdle(TIM_TypeDef *TIMx, uint32_t OffStateIdle)
{
  MODIFY_REG(TIMx->BDTR, TIM_BDTR_OSSI, OffStateIdle);
}

/**
  * @brief  Read back the idle off-state selection.
  * @rmtoll BDTR         OSSI          LL_TIM_GetOffStateIdle
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_OSSI
  */
__STATIC_INLINE uint32_t LL_TIM_GetOffStateIdle(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->BDTR, TIM_BDTR_OSSI));
}

/**
  * @brief  Set what a disabled output does while MOE is 1.
  * @note   Only channels with a complementary output are affected.
  *         OSSR is frozen by lock level 2.
  * @note   Measured: with OSSR = 1 and only one output of a pair enabled,
  *         both pins stay inactive (the manual says the enabled one runs).
  *         With OSSR = 0 the enabled output runs and the other one is not
  *         driven.
  * @rmtoll BDTR         OSSR          LL_TIM_SetOffStateRun
  * @param  TIMx Timer instance
  * @param  OffStateRun This parameter can be one of @ref TIM_LL_EC_OSSR
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetOffStateRun(TIM_TypeDef *TIMx, uint32_t OffStateRun)
{
  MODIFY_REG(TIMx->BDTR, TIM_BDTR_OSSR, OffStateRun);
}

/**
  * @brief  Read back the run off-state selection.
  * @rmtoll BDTR         OSSR          LL_TIM_GetOffStateRun
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_OSSR
  */
__STATIC_INLINE uint32_t LL_TIM_GetOffStateRun(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->BDTR, TIM_BDTR_OSSR));
}

/**
  * @brief  Set the write-protection level of the break and dead-time settings.
  * @warning Once LOCK has been written with any value it can
  *          no longer be changed, and the fields the level covers stay
  *          read-only until the timer is reset. There is no way back short of
  *          LL_APB2_ForceReset(). Write the whole of TIM_BDTR first - or use
  *          @ref LL_TIM_BDTR_Init(), which does it in one word - and set the
  *          lock last.
  * @rmtoll BDTR         LOCK          LL_TIM_SetLockLevel
  * @param  TIMx Timer instance
  * @param  LockLevel This parameter can be one of @ref TIM_LL_EC_LOCKLEVEL
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetLockLevel(TIM_TypeDef *TIMx, uint32_t LockLevel)
{
  MODIFY_REG(TIMx->BDTR, TIM_BDTR_LOCK, LockLevel);
}

/**
  * @brief  Read back the write-protection level.
  * @rmtoll BDTR         LOCK          LL_TIM_GetLockLevel
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_LOCKLEVEL
  */
__STATIC_INLINE uint32_t LL_TIM_GetLockLevel(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->BDTR, TIM_BDTR_LOCK));
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_DMA_Burst DMA burst mode
  * @{
  */

/**
  * @brief  Set up a DMA burst: where it starts and how many registers it
  *         covers.
  * @note   Point the DMA channel at TIM_DMAR - @ref LL_TIM_DMA_GetRegAddr()
  *         with @ref LL_TIM_DMA_REG_DMAR - and every access it makes is
  *         redirected to the next register of the window.
  * @note   The manual says a window that would run past TIM_DMAR is cut short
  *         at the last register instead of wrapping; measured, it was not
  *         (see "Measured on the board" at the top of this file).
  * @note   Measured: set the DMA burst length (LL_DMA_SetSourceBurstLength() /
  *         LL_DMA_SetDestinationBurstLength() on the timer side) equal to the
  *         number of transfers. Single DMA requests moved one word fewer than
  *         DMABurstLength per event; a longer DMA burst repeated the last
  *         register of the window. Every event starts again at DBA.
  * @note   Measured: keep DBL at 0 (one transfer) when the DMA channel points
  *         at a single register such as TIM_CCRx. With DBL != 0 and a
  *         destination other than TIM_DMAR, the first event moved the whole
  *         DMA block at once.
  * @rmtoll DCR          DBA           LL_TIM_ConfigDMABurst\n
  *         DCR          DBL           LL_TIM_ConfigDMABurst
  * @param  TIMx Timer instance
  * @param  DMABurstBaseAddress This parameter can be one of @ref TIM_LL_EC_DMABURST_BASEADDR
  * @param  DMABurstLength This parameter can be one of @ref TIM_LL_EC_DMABURST_LENGTH
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ConfigDMABurst(TIM_TypeDef *TIMx, uint32_t DMABurstBaseAddress,
                                           uint32_t DMABurstLength)
{
  MODIFY_REG(TIMx->DCR, (TIM_DCR_DBL | TIM_DCR_DBA), (DMABurstBaseAddress | DMABurstLength));
}

/**
  * @brief  Set the first register of the burst window.
  * @rmtoll DCR          DBA           LL_TIM_SetDMABurstBaseAddress
  * @param  TIMx Timer instance
  * @param  DMABurstBaseAddress This parameter can be one of @ref TIM_LL_EC_DMABURST_BASEADDR
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetDMABurstBaseAddress(TIM_TypeDef *TIMx, uint32_t DMABurstBaseAddress)
{
  MODIFY_REG(TIMx->DCR, TIM_DCR_DBA, DMABurstBaseAddress);
}

/**
  * @brief  Read back the first register of the burst window.
  * @note   The field is a word index counted from TIM_CR1, not a byte offset.
  * @rmtoll DCR          DBA           LL_TIM_GetDMABurstBaseAddress
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_DMABURST_BASEADDR
  */
__STATIC_INLINE uint32_t LL_TIM_GetDMABurstBaseAddress(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->DCR, TIM_DCR_DBA));
}

/**
  * @brief  Set how many registers one event transfers.
  * @note   The field holds the length minus one, so 0 means one transfer and
  *         the largest legal value 0x11 means eighteen.
  * @rmtoll DCR          DBL           LL_TIM_SetDMABurstLength
  * @param  TIMx Timer instance
  * @param  DMABurstLength This parameter can be one of @ref TIM_LL_EC_DMABURST_LENGTH
  * @retval None
  */
__STATIC_INLINE void LL_TIM_SetDMABurstLength(TIM_TypeDef *TIMx, uint32_t DMABurstLength)
{
  MODIFY_REG(TIMx->DCR, TIM_DCR_DBL, DMABurstLength);
}

/**
  * @brief  Read back the burst length.
  * @rmtoll DCR          DBL           LL_TIM_GetDMABurstLength
  * @param  TIMx Timer instance
  * @retval One of @ref TIM_LL_EC_DMABURST_LENGTH
  */
__STATIC_INLINE uint32_t LL_TIM_GetDMABurstLength(const TIM_TypeDef *TIMx)
{
  return (READ_BIT(TIMx->DCR, TIM_DCR_DBL));
}

/**
  * @brief  Write one word through the burst window.
  * @note   Meant for a software walk through the window; a DMA channel normally
  *         does this by itself.
  * @rmtoll DMAR         DMAR          LL_TIM_WriteDMABurst
  * @param  TIMx Timer instance
  * @param  Value Word to place in the register the window currently points at
  * @retval None
  */
__STATIC_INLINE void LL_TIM_WriteDMABurst(TIM_TypeDef *TIMx, uint32_t Value)
{
  WRITE_REG(TIMx->DMAR, Value);
}

/**
  * @brief  Read one word through the burst window.
  * @rmtoll DMAR         DMAR          LL_TIM_ReadDMABurst
  * @param  TIMx Timer instance
  * @retval Content of the register the window currently points at
  */
__STATIC_INLINE uint32_t LL_TIM_ReadDMABurst(const TIM_TypeDef *TIMx)
{
  return (READ_REG(TIMx->DMAR));
}

/**
  * @brief  Get the address a DMA channel has to be pointed at to reach one
  *         timer register.
  * @note   Computed with pointer arithmetic on uint8_t, so no integer ever
  *         holds an address until the very last cast.
  * @note   The DMA handshake number that goes with the request is fixed per
  *         timer and per controller - see the table at the top of this file.
  * @rmtoll CCR1         CCR1          LL_TIM_DMA_GetRegAddr\n
  *         CCR2         CCR2          LL_TIM_DMA_GetRegAddr\n
  *         CCR3         CCR3          LL_TIM_DMA_GetRegAddr\n
  *         CCR4         CCR4          LL_TIM_DMA_GetRegAddr\n
  *         ARR          ARR           LL_TIM_DMA_GetRegAddr\n
  *         CNT          CNT           LL_TIM_DMA_GetRegAddr\n
  *         PSC          PSC           LL_TIM_DMA_GetRegAddr\n
  *         RCR          REP           LL_TIM_DMA_GetRegAddr\n
  *         DMAR         DMAR          LL_TIM_DMA_GetRegAddr
  * @param  TIMx Timer instance
  * @param  Register This parameter can be one of @ref TIM_LL_EC_DMA_REG
  * @retval Address of the selected register
  */
__STATIC_INLINE uint32_t LL_TIM_DMA_GetRegAddr(const TIM_TypeDef *TIMx, uint32_t Register)
{
  return ((uint32_t)(uintptr_t)((const uint8_t *)TIMx + Register));
}

/**
  * @brief  Get the address of the capture/compare register of one channel, for
  *         a DMA channel that serves a TIMx_CHn request without a burst.
  * @rmtoll CCR1         CCR1          LL_TIM_DMA_GetCCRAddr\n
  *         CCR2         CCR2          LL_TIM_DMA_GetCCRAddr\n
  *         CCR3         CCR3          LL_TIM_DMA_GetCCRAddr\n
  *         CCR4         CCR4          LL_TIM_DMA_GetCCRAddr
  * @param  TIMx Timer instance
  * @param  Channel This parameter can be one of @ref TIM_LL_EC_CHANNEL
  * @retval Address of TIM_CCRx
  */
__STATIC_INLINE uint32_t LL_TIM_DMA_GetCCRAddr(const TIM_TypeDef *TIMx, uint32_t Channel)
{
  return ((uint32_t)(uintptr_t)((const uint8_t *)TIMx + TIM_CCR1_REG_OFFSET + (Channel * 4U)));
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_FLAG_Management Flag management
  * @{
  */
/**
  * @brief  Tell whether the update flag is raised.
  * @note   The flag is set by hardware when the update event happens.
  * @rmtoll SR           UIF           LL_TIM_IsActiveFlag_UPDATE
  * @param  TIMx Timer instance
  * @retval State of the UIF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_UPDATE(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_UIF) == (TIM_SR_UIF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the update flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in UIF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @rmtoll SR           UIF           LL_TIM_ClearFlag_UPDATE
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_UPDATE(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_UIF));
}

/**
  * @brief  Tell whether the capture/compare 1 flag is raised.
  * @note   The flag is set by hardware when a match or a capture on channel 1 happens.
  * @note   While channel 1 is an input this flag is also cleared by reading
  *         TIM_CCR1.
  * @rmtoll SR           CC1IF         LL_TIM_IsActiveFlag_CC1
  * @param  TIMx Timer instance
  * @retval State of the CC1IF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_CC1(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_CC1IF) == (TIM_SR_CC1IF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the capture/compare 1 flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in CC1IF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @note   While channel 1 is an input this flag is also cleared by reading
  *         TIM_CCR1.
  * @rmtoll SR           CC1IF         LL_TIM_ClearFlag_CC1
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_CC1(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_CC1IF));
}

/**
  * @brief  Tell whether the capture/compare 2 flag is raised.
  * @note   The flag is set by hardware when a match or a capture on channel 2 happens.
  * @note   While channel 2 is an input this flag is also cleared by reading
  *         TIM_CCR2.
  * @rmtoll SR           CC2IF         LL_TIM_IsActiveFlag_CC2
  * @param  TIMx Timer instance
  * @retval State of the CC2IF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_CC2(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_CC2IF) == (TIM_SR_CC2IF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the capture/compare 2 flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in CC2IF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @note   While channel 2 is an input this flag is also cleared by reading
  *         TIM_CCR2.
  * @rmtoll SR           CC2IF         LL_TIM_ClearFlag_CC2
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_CC2(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_CC2IF));
}

/**
  * @brief  Tell whether the capture/compare 3 flag is raised.
  * @note   The flag is set by hardware when a match or a capture on channel 3 happens.
  * @note   While channel 3 is an input this flag is also cleared by reading
  *         TIM_CCR3.
  * @rmtoll SR           CC3IF         LL_TIM_IsActiveFlag_CC3
  * @param  TIMx Timer instance
  * @retval State of the CC3IF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_CC3(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_CC3IF) == (TIM_SR_CC3IF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the capture/compare 3 flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in CC3IF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @note   While channel 3 is an input this flag is also cleared by reading
  *         TIM_CCR3.
  * @rmtoll SR           CC3IF         LL_TIM_ClearFlag_CC3
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_CC3(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_CC3IF));
}

/**
  * @brief  Tell whether the capture/compare 4 flag is raised.
  * @note   The flag is set by hardware when a match or a capture on channel 4 happens.
  * @note   While channel 4 is an input this flag is also cleared by reading
  *         TIM_CCR4.
  * @rmtoll SR           CC4IF         LL_TIM_IsActiveFlag_CC4
  * @param  TIMx Timer instance
  * @retval State of the CC4IF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_CC4(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_CC4IF) == (TIM_SR_CC4IF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the capture/compare 4 flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in CC4IF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @note   While channel 4 is an input this flag is also cleared by reading
  *         TIM_CCR4.
  * @rmtoll SR           CC4IF         LL_TIM_ClearFlag_CC4
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_CC4(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_CC4IF));
}

/**
  * @brief  Tell whether the commutation flag is raised.
  * @note   The flag is set by hardware when a commutation event happens.
  * @note   TIM1 and TIM8 only; bit 5 of TIM_SR is reserved elsewhere.
  * @rmtoll SR           COMIF         LL_TIM_IsActiveFlag_COM
  * @param  TIMx Timer instance
  * @retval State of the COMIF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_COM(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_COMIF) == (TIM_SR_COMIF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the commutation flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in COMIF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @note   TIM1 and TIM8 only; bit 5 of TIM_SR is reserved elsewhere.
  * @rmtoll SR           COMIF         LL_TIM_ClearFlag_COM
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_COM(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_COMIF));
}

/**
  * @brief  Tell whether the trigger flag is raised.
  * @note   The flag is set by hardware when an active edge on the trigger input happens.
  * @rmtoll SR           TIF           LL_TIM_IsActiveFlag_TRIG
  * @param  TIMx Timer instance
  * @retval State of the TIF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_TRIG(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_TIF) == (TIM_SR_TIF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the trigger flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in TIF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @rmtoll SR           TIF           LL_TIM_ClearFlag_TRIG
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_TRIG(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_TIF));
}

/**
  * @brief  Tell whether the break flag is raised.
  * @note   The flag is set by hardware when a break event happens.
  * @note   TIM1 and TIM8 only. The break input is level sensitive, so this
  *         flag cannot be cleared while the input is still asserted.
  * @rmtoll SR           BIF           LL_TIM_IsActiveFlag_BRK
  * @param  TIMx Timer instance
  * @retval State of the BIF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_BRK(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_BIF) == (TIM_SR_BIF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the break flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in BIF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @note   TIM1 and TIM8 only. The break input is level sensitive, so this
  *         flag cannot be cleared while the input is still asserted.
  * @rmtoll SR           BIF           LL_TIM_ClearFlag_BRK
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_BRK(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_BIF));
}

/**
  * @brief  Tell whether the over-capture 1 flag is raised.
  * @note   The flag is set by hardware when a capture on channel 1 while CC1IF was still set happens.
  * @note   Only meaningful while the channel is an input.
  * @rmtoll SR           CC1OF         LL_TIM_IsActiveFlag_CC1OF
  * @param  TIMx Timer instance
  * @retval State of the CC1OF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_CC1OF(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_CC1OF) == (TIM_SR_CC1OF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the over-capture 1 flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in CC1OF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @note   Only meaningful while the channel is an input.
  * @rmtoll SR           CC1OF         LL_TIM_ClearFlag_CC1OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_CC1OF(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_CC1OF));
}

/**
  * @brief  Tell whether the over-capture 2 flag is raised.
  * @note   The flag is set by hardware when a capture on channel 2 while CC2IF was still set happens.
  * @note   Only meaningful while the channel is an input.
  * @rmtoll SR           CC2OF         LL_TIM_IsActiveFlag_CC2OF
  * @param  TIMx Timer instance
  * @retval State of the CC2OF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_CC2OF(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_CC2OF) == (TIM_SR_CC2OF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the over-capture 2 flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in CC2OF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @note   Only meaningful while the channel is an input.
  * @rmtoll SR           CC2OF         LL_TIM_ClearFlag_CC2OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_CC2OF(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_CC2OF));
}

/**
  * @brief  Tell whether the over-capture 3 flag is raised.
  * @note   The flag is set by hardware when a capture on channel 3 while CC3IF was still set happens.
  * @note   Only meaningful while the channel is an input.
  * @rmtoll SR           CC3OF         LL_TIM_IsActiveFlag_CC3OF
  * @param  TIMx Timer instance
  * @retval State of the CC3OF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_CC3OF(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_CC3OF) == (TIM_SR_CC3OF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the over-capture 3 flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in CC3OF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @note   Only meaningful while the channel is an input.
  * @rmtoll SR           CC3OF         LL_TIM_ClearFlag_CC3OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_CC3OF(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_CC3OF));
}

/**
  * @brief  Tell whether the over-capture 4 flag is raised.
  * @note   The flag is set by hardware when a capture on channel 4 while CC4IF was still set happens.
  * @note   Only meaningful while the channel is an input.
  * @rmtoll SR           CC4OF         LL_TIM_IsActiveFlag_CC4OF
  * @param  TIMx Timer instance
  * @retval State of the CC4OF bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsActiveFlag_CC4OF(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->SR, TIM_SR_CC4OF) == (TIM_SR_CC4OF)) ? 1UL : 0UL);
}

/**
  * @brief  Clear the over-capture 4 flag.
  * @note   TIM_SR is write-0-to-clear on this part, so this
  *         writes a word that is 0 in CC4OF and 1 everywhere else. Writing the
  *         flag mask itself would clear nothing.
  * @note   Only meaningful while the channel is an input.
  * @rmtoll SR           CC4OF         LL_TIM_ClearFlag_CC4OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_CC4OF(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_CC4OF));
}

/**
  * @brief  Clear every flag TIM_SR carries.
  * @note   Writes 0 to all twelve defined flags at once and leaves the reserved
  *         bits at 1, the way a single-flag clear does.
  * @rmtoll SR           UIF           LL_TIM_ClearFlag_ALL\n
  *         SR           CC1IF         LL_TIM_ClearFlag_ALL\n
  *         SR           CC2IF         LL_TIM_ClearFlag_ALL\n
  *         SR           CC3IF         LL_TIM_ClearFlag_ALL\n
  *         SR           CC4IF         LL_TIM_ClearFlag_ALL\n
  *         SR           COMIF         LL_TIM_ClearFlag_ALL\n
  *         SR           TIF           LL_TIM_ClearFlag_ALL\n
  *         SR           BIF           LL_TIM_ClearFlag_ALL\n
  *         SR           CC1OF         LL_TIM_ClearFlag_ALL\n
  *         SR           CC2OF         LL_TIM_ClearFlag_ALL\n
  *         SR           CC3OF         LL_TIM_ClearFlag_ALL\n
  *         SR           CC4OF         LL_TIM_ClearFlag_ALL
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_ClearFlag_ALL(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->SR, ~((uint32_t)TIM_SR_ALL_FLAGS));
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_IT_Management Interrupt management
  * @{
  */
/**
  * @brief  Let the update event raise an interrupt.
  * @rmtoll DIER         UIE           LL_TIM_EnableIT_UPDATE
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_UPDATE(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_UIE);
}

/**
  * @brief  Stop the update event from raising an interrupt.
  * @rmtoll DIER         UIE           LL_TIM_DisableIT_UPDATE
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_UPDATE(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_UIE);
}

/**
  * @brief  Tell whether the update interrupt is enabled.
  * @rmtoll DIER         UIE           LL_TIM_IsEnabledIT_UPDATE
  * @param  TIMx Timer instance
  * @retval State of the UIE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_UPDATE(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_UIE) == (TIM_DIER_UIE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the capture/compare 1 event raise an interrupt.
  * @rmtoll DIER         CC1IE         LL_TIM_EnableIT_CC1
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_CC1(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC1IE);
}

/**
  * @brief  Stop the capture/compare 1 event from raising an interrupt.
  * @rmtoll DIER         CC1IE         LL_TIM_DisableIT_CC1
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_CC1(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC1IE);
}

/**
  * @brief  Tell whether the capture/compare 1 interrupt is enabled.
  * @rmtoll DIER         CC1IE         LL_TIM_IsEnabledIT_CC1
  * @param  TIMx Timer instance
  * @retval State of the CC1IE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_CC1(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC1IE) == (TIM_DIER_CC1IE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the capture/compare 2 event raise an interrupt.
  * @rmtoll DIER         CC2IE         LL_TIM_EnableIT_CC2
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_CC2(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC2IE);
}

/**
  * @brief  Stop the capture/compare 2 event from raising an interrupt.
  * @rmtoll DIER         CC2IE         LL_TIM_DisableIT_CC2
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_CC2(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC2IE);
}

/**
  * @brief  Tell whether the capture/compare 2 interrupt is enabled.
  * @rmtoll DIER         CC2IE         LL_TIM_IsEnabledIT_CC2
  * @param  TIMx Timer instance
  * @retval State of the CC2IE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_CC2(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC2IE) == (TIM_DIER_CC2IE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the capture/compare 3 event raise an interrupt.
  * @rmtoll DIER         CC3IE         LL_TIM_EnableIT_CC3
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_CC3(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC3IE);
}

/**
  * @brief  Stop the capture/compare 3 event from raising an interrupt.
  * @rmtoll DIER         CC3IE         LL_TIM_DisableIT_CC3
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_CC3(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC3IE);
}

/**
  * @brief  Tell whether the capture/compare 3 interrupt is enabled.
  * @rmtoll DIER         CC3IE         LL_TIM_IsEnabledIT_CC3
  * @param  TIMx Timer instance
  * @retval State of the CC3IE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_CC3(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC3IE) == (TIM_DIER_CC3IE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the capture/compare 4 event raise an interrupt.
  * @rmtoll DIER         CC4IE         LL_TIM_EnableIT_CC4
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_CC4(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC4IE);
}

/**
  * @brief  Stop the capture/compare 4 event from raising an interrupt.
  * @rmtoll DIER         CC4IE         LL_TIM_DisableIT_CC4
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_CC4(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC4IE);
}

/**
  * @brief  Tell whether the capture/compare 4 interrupt is enabled.
  * @rmtoll DIER         CC4IE         LL_TIM_IsEnabledIT_CC4
  * @param  TIMx Timer instance
  * @retval State of the CC4IE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_CC4(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC4IE) == (TIM_DIER_CC4IE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the commutation event raise an interrupt.
  * @note   TIM1 and TIM8 only; bit 5 of TIM_DIER is reserved elsewhere.
  * @rmtoll DIER         COMIE         LL_TIM_EnableIT_COM
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_COM(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_COMIE);
}

/**
  * @brief  Stop the commutation event from raising an interrupt.
  * @note   TIM1 and TIM8 only; bit 5 of TIM_DIER is reserved elsewhere.
  * @rmtoll DIER         COMIE         LL_TIM_DisableIT_COM
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_COM(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_COMIE);
}

/**
  * @brief  Tell whether the commutation interrupt is enabled.
  * @note   TIM1 and TIM8 only; bit 5 of TIM_DIER is reserved elsewhere.
  * @rmtoll DIER         COMIE         LL_TIM_IsEnabledIT_COM
  * @param  TIMx Timer instance
  * @retval State of the COMIE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_COM(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_COMIE) == (TIM_DIER_COMIE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the trigger event raise an interrupt.
  * @rmtoll DIER         TIE           LL_TIM_EnableIT_TRIG
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_TRIG(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_TIE);
}

/**
  * @brief  Stop the trigger event from raising an interrupt.
  * @rmtoll DIER         TIE           LL_TIM_DisableIT_TRIG
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_TRIG(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_TIE);
}

/**
  * @brief  Tell whether the trigger interrupt is enabled.
  * @rmtoll DIER         TIE           LL_TIM_IsEnabledIT_TRIG
  * @param  TIMx Timer instance
  * @retval State of the TIE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_TRIG(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_TIE) == (TIM_DIER_TIE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the break event raise an interrupt.
  * @note   TIM1 and TIM8 only; bit 7 of TIM_DIER is reserved elsewhere.
  * @rmtoll DIER         BIE           LL_TIM_EnableIT_BRK
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_BRK(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_BIE);
}

/**
  * @brief  Stop the break event from raising an interrupt.
  * @note   TIM1 and TIM8 only; bit 7 of TIM_DIER is reserved elsewhere.
  * @rmtoll DIER         BIE           LL_TIM_DisableIT_BRK
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_BRK(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_BIE);
}

/**
  * @brief  Tell whether the break interrupt is enabled.
  * @note   TIM1 and TIM8 only; bit 7 of TIM_DIER is reserved elsewhere.
  * @rmtoll DIER         BIE           LL_TIM_IsEnabledIT_BRK
  * @param  TIMx Timer instance
  * @retval State of the BIE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_BRK(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_BIE) == (TIM_DIER_BIE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the over-capture flag of channel 1 contribute to the interrupt.
  * @note   The bit in TIM_DIER has the opposite sense: the manual calls
  *         it CC1OF_DISABLE and 1 DISABLES the interrupt. This function therefore
  *         CLEARS it, and the reset value 0 already means "enabled".
  * @rmtoll DIER         CC1OF_DISABLE LL_TIM_EnableIT_CC1OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_CC1OF(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC1OF_DISABLE);
}

/**
  * @brief  Stop the over-capture flag of channel 1 from raising an interrupt.
  * @note   This SETS CC1OF_DISABLE, which is the disabling value.
  * @rmtoll DIER         CC1OF_DISABLE LL_TIM_DisableIT_CC1OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_CC1OF(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC1OF_DISABLE);
}

/**
  * @brief  Tell whether the over-capture flag of channel 1 may raise an
  *         interrupt.
  * @rmtoll DIER         CC1OF_DISABLE LL_TIM_IsEnabledIT_CC1OF
  * @param  TIMx Timer instance
  * @retval 1 when the over-capture interrupt is enabled, that is when
  *         CC1OF_DISABLE reads 0
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_CC1OF(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC1OF_DISABLE) == 0U) ? 1UL : 0UL);
}

/**
  * @brief  Let the over-capture flag of channel 2 contribute to the interrupt.
  * @note   The bit in TIM_DIER has the opposite sense: the manual calls
  *         it CC2OF_DISABLE and 1 DISABLES the interrupt. This function therefore
  *         CLEARS it, and the reset value 0 already means "enabled".
  * @rmtoll DIER         CC2OF_DISABLE LL_TIM_EnableIT_CC2OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_CC2OF(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC2OF_DISABLE);
}

/**
  * @brief  Stop the over-capture flag of channel 2 from raising an interrupt.
  * @note   This SETS CC2OF_DISABLE, which is the disabling value.
  * @rmtoll DIER         CC2OF_DISABLE LL_TIM_DisableIT_CC2OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_CC2OF(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC2OF_DISABLE);
}

/**
  * @brief  Tell whether the over-capture flag of channel 2 may raise an
  *         interrupt.
  * @rmtoll DIER         CC2OF_DISABLE LL_TIM_IsEnabledIT_CC2OF
  * @param  TIMx Timer instance
  * @retval 1 when the over-capture interrupt is enabled, that is when
  *         CC2OF_DISABLE reads 0
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_CC2OF(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC2OF_DISABLE) == 0U) ? 1UL : 0UL);
}

/**
  * @brief  Let the over-capture flag of channel 3 contribute to the interrupt.
  * @note   The bit in TIM_DIER has the opposite sense: the manual calls
  *         it CC3OF_DISABLE and 1 DISABLES the interrupt. This function therefore
  *         CLEARS it, and the reset value 0 already means "enabled".
  * @rmtoll DIER         CC3OF_DISABLE LL_TIM_EnableIT_CC3OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_CC3OF(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC3OF_DISABLE);
}

/**
  * @brief  Stop the over-capture flag of channel 3 from raising an interrupt.
  * @note   This SETS CC3OF_DISABLE, which is the disabling value.
  * @rmtoll DIER         CC3OF_DISABLE LL_TIM_DisableIT_CC3OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_CC3OF(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC3OF_DISABLE);
}

/**
  * @brief  Tell whether the over-capture flag of channel 3 may raise an
  *         interrupt.
  * @rmtoll DIER         CC3OF_DISABLE LL_TIM_IsEnabledIT_CC3OF
  * @param  TIMx Timer instance
  * @retval 1 when the over-capture interrupt is enabled, that is when
  *         CC3OF_DISABLE reads 0
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_CC3OF(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC3OF_DISABLE) == 0U) ? 1UL : 0UL);
}

/**
  * @brief  Let the over-capture flag of channel 4 contribute to the interrupt.
  * @note   The bit in TIM_DIER has the opposite sense: the manual calls
  *         it CC4OF_DISABLE and 1 DISABLES the interrupt. This function therefore
  *         CLEARS it, and the reset value 0 already means "enabled".
  * @rmtoll DIER         CC4OF_DISABLE LL_TIM_EnableIT_CC4OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableIT_CC4OF(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC4OF_DISABLE);
}

/**
  * @brief  Stop the over-capture flag of channel 4 from raising an interrupt.
  * @note   This SETS CC4OF_DISABLE, which is the disabling value.
  * @rmtoll DIER         CC4OF_DISABLE LL_TIM_DisableIT_CC4OF
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableIT_CC4OF(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC4OF_DISABLE);
}

/**
  * @brief  Tell whether the over-capture flag of channel 4 may raise an
  *         interrupt.
  * @rmtoll DIER         CC4OF_DISABLE LL_TIM_IsEnabledIT_CC4OF
  * @param  TIMx Timer instance
  * @retval 1 when the over-capture interrupt is enabled, that is when
  *         CC4OF_DISABLE reads 0
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledIT_CC4OF(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC4OF_DISABLE) == 0U) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_DMA_Management DMA request management
  * @{
  */
/**
  * @brief  Let the update event raise a DMA request.
  * @note   Measured: an update event that happens while the DMA channel is
  *         disabled leaves the request pending, and the channel takes it
  *         within about 20 CPU cycles of being enabled - mid-period. Clearing
  *         UIF does not cancel it. Setting UDE after the update event raises
  *         no request. See "Measured on the board" at the top of this file.
  * @rmtoll DIER         UDE           LL_TIM_EnableDMAReq_UPDATE
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableDMAReq_UPDATE(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_UDE);
}

/**
  * @brief  Stop the update event from raising a DMA request.
  * @rmtoll DIER         UDE           LL_TIM_DisableDMAReq_UPDATE
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableDMAReq_UPDATE(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_UDE);
}

/**
  * @brief  Tell whether the update event raises a DMA request.
  * @rmtoll DIER         UDE           LL_TIM_IsEnabledDMAReq_UPDATE
  * @param  TIMx Timer instance
  * @retval State of the UDE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledDMAReq_UPDATE(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_UDE) == (TIM_DIER_UDE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the capture/compare 1 event raise a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC1DE         LL_TIM_EnableDMAReq_CC1
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableDMAReq_CC1(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC1DE);
}

/**
  * @brief  Stop the capture/compare 1 event from raising a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC1DE         LL_TIM_DisableDMAReq_CC1
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableDMAReq_CC1(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC1DE);
}

/**
  * @brief  Tell whether the capture/compare 1 event raises a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC1DE         LL_TIM_IsEnabledDMAReq_CC1
  * @param  TIMx Timer instance
  * @retval State of the CC1DE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledDMAReq_CC1(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC1DE) == (TIM_DIER_CC1DE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the capture/compare 2 event raise a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC2DE         LL_TIM_EnableDMAReq_CC2
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableDMAReq_CC2(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC2DE);
}

/**
  * @brief  Stop the capture/compare 2 event from raising a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC2DE         LL_TIM_DisableDMAReq_CC2
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableDMAReq_CC2(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC2DE);
}

/**
  * @brief  Tell whether the capture/compare 2 event raises a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC2DE         LL_TIM_IsEnabledDMAReq_CC2
  * @param  TIMx Timer instance
  * @retval State of the CC2DE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledDMAReq_CC2(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC2DE) == (TIM_DIER_CC2DE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the capture/compare 3 event raise a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC3DE         LL_TIM_EnableDMAReq_CC3
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableDMAReq_CC3(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC3DE);
}

/**
  * @brief  Stop the capture/compare 3 event from raising a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC3DE         LL_TIM_DisableDMAReq_CC3
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableDMAReq_CC3(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC3DE);
}

/**
  * @brief  Tell whether the capture/compare 3 event raises a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC3DE         LL_TIM_IsEnabledDMAReq_CC3
  * @param  TIMx Timer instance
  * @retval State of the CC3DE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledDMAReq_CC3(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC3DE) == (TIM_DIER_CC3DE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the capture/compare 4 event raise a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC4DE         LL_TIM_EnableDMAReq_CC4
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableDMAReq_CC4(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_CC4DE);
}

/**
  * @brief  Stop the capture/compare 4 event from raising a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC4DE         LL_TIM_DisableDMAReq_CC4
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableDMAReq_CC4(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_CC4DE);
}

/**
  * @brief  Tell whether the capture/compare 4 event raises a DMA request.
  * @note   Which event actually raises the four CCx requests is decided by
  *         @ref LL_TIM_CC_SetDMAReqTrigger().
  * @rmtoll DIER         CC4DE         LL_TIM_IsEnabledDMAReq_CC4
  * @param  TIMx Timer instance
  * @retval State of the CC4DE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledDMAReq_CC4(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_CC4DE) == (TIM_DIER_CC4DE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the commutation event raise a DMA request.
  * @note   TIM1 and TIM8 only; bit 13 of TIM_DIER is reserved elsewhere.
  * @rmtoll DIER         COMDE         LL_TIM_EnableDMAReq_COM
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableDMAReq_COM(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_COMDE);
}

/**
  * @brief  Stop the commutation event from raising a DMA request.
  * @note   TIM1 and TIM8 only; bit 13 of TIM_DIER is reserved elsewhere.
  * @rmtoll DIER         COMDE         LL_TIM_DisableDMAReq_COM
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableDMAReq_COM(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_COMDE);
}

/**
  * @brief  Tell whether the commutation event raises a DMA request.
  * @note   TIM1 and TIM8 only; bit 13 of TIM_DIER is reserved elsewhere.
  * @rmtoll DIER         COMDE         LL_TIM_IsEnabledDMAReq_COM
  * @param  TIMx Timer instance
  * @retval State of the COMDE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledDMAReq_COM(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_COMDE) == (TIM_DIER_COMDE)) ? 1UL : 0UL);
}

/**
  * @brief  Let the trigger event raise a DMA request.
  * @rmtoll DIER         TDE           LL_TIM_EnableDMAReq_TRIG
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_EnableDMAReq_TRIG(TIM_TypeDef *TIMx)
{
  SET_BIT(TIMx->DIER, TIM_DIER_TDE);
}

/**
  * @brief  Stop the trigger event from raising a DMA request.
  * @rmtoll DIER         TDE           LL_TIM_DisableDMAReq_TRIG
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_DisableDMAReq_TRIG(TIM_TypeDef *TIMx)
{
  CLEAR_BIT(TIMx->DIER, TIM_DIER_TDE);
}

/**
  * @brief  Tell whether the trigger event raises a DMA request.
  * @rmtoll DIER         TDE           LL_TIM_IsEnabledDMAReq_TRIG
  * @param  TIMx Timer instance
  * @retval State of the TDE bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_TIM_IsEnabledDMAReq_TRIG(const TIM_TypeDef *TIMx)
{
  return ((READ_BIT(TIMx->DIER, TIM_DIER_TDE) == (TIM_DIER_TDE)) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_EVENT_Management Event generation
  * @{
  */
/**
  * @brief  Generate an update event in software.
  * @note   TIM_EGR is write-only and the bit clears itself, so this driver
  *         writes the one bit instead of reading the register first.
  * @note   The counter and the prescaler counter are re-initialised and every
  *         preload register moves to its shadow, including TIM_RCR, which is
  *         reloaded at once whatever it had counted down to.
  *         UIF is raised as well unless
  *         @ref LL_TIM_SetUpdateSource() was set to
  *         @ref LL_TIM_UPDATESOURCE_COUNTER first.
  * @note   Measured: with UDE set the UG also raises the update DMA request
  *         (one word moved), again unless the update source is
  *         @ref LL_TIM_UPDATESOURCE_COUNTER. Generate it before
  *         @ref LL_TIM_EnableDMAReq_UPDATE() to load the preload registers
  *         without starting the DMA.
  * @rmtoll EGR          UG            LL_TIM_GenerateEvent_UPDATE
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_GenerateEvent_UPDATE(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->EGR, TIM_EGR_UG);
}

/**
  * @brief  Generate a capture/compare 1 event in software.
  * @note   TIM_EGR is write-only and the bit clears itself, so this driver
  *         writes the one bit instead of reading the register first.
  * @note   On an input channel this captures the counter into TIM_CCR1 the
  *         way a real edge would.
  * @rmtoll EGR          CC1G          LL_TIM_GenerateEvent_CC1
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_GenerateEvent_CC1(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->EGR, TIM_EGR_CC1G);
}

/**
  * @brief  Generate a capture/compare 2 event in software.
  * @note   TIM_EGR is write-only and the bit clears itself, so this driver
  *         writes the one bit instead of reading the register first.
  * @note   On an input channel this captures the counter into TIM_CCR2.
  * @rmtoll EGR          CC2G          LL_TIM_GenerateEvent_CC2
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_GenerateEvent_CC2(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->EGR, TIM_EGR_CC2G);
}

/**
  * @brief  Generate a capture/compare 3 event in software.
  * @note   TIM_EGR is write-only and the bit clears itself, so this driver
  *         writes the one bit instead of reading the register first.
  * @note   On an input channel this captures the counter into TIM_CCR3.
  * @rmtoll EGR          CC3G          LL_TIM_GenerateEvent_CC3
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_GenerateEvent_CC3(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->EGR, TIM_EGR_CC3G);
}

/**
  * @brief  Generate a capture/compare 4 event in software.
  * @note   TIM_EGR is write-only and the bit clears itself, so this driver
  *         writes the one bit instead of reading the register first.
  * @note   On an input channel this captures the counter into TIM_CCR4.
  * @rmtoll EGR          CC4G          LL_TIM_GenerateEvent_CC4
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_GenerateEvent_CC4(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->EGR, TIM_EGR_CC4G);
}

/**
  * @brief  Generate a commutation event in software.
  * @note   TIM_EGR is write-only and the bit clears itself, so this driver
  *         writes the one bit instead of reading the register first.
  * @note   TIM1 and TIM8 only. This is what moves preloaded CCxE, CCxNE and
  *         OCxM values into their shadow registers.
  * @rmtoll EGR          COMG          LL_TIM_GenerateEvent_COM
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_GenerateEvent_COM(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->EGR, TIM_EGR_COMG);
}

/**
  * @brief  Generate a trigger event in software.
  * @note   TIM_EGR is write-only and the bit clears itself, so this driver
  *         writes the one bit instead of reading the register first.
  * @rmtoll EGR          TG            LL_TIM_GenerateEvent_TRIG
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_GenerateEvent_TRIG(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->EGR, TIM_EGR_TG);
}

/**
  * @brief  Generate a break event in software.
  * @note   TIM_EGR is write-only and the bit clears itself, so this driver
  *         writes the one bit instead of reading the register first.
  * @note   TIM1 and TIM8 only. The outputs go to the state OSSI, OISx and
  *         OISxN describe, exactly as if the break pin had been asserted.
  * @note   Measured: only while BKE = 1 (@ref LL_TIM_EnableBRK()). With
  *         BKE = 0 the event does nothing - MOE stays 1, BIF stays 0. With
  *         BKE = 1 MOE is cleared, BIF set, and the idle level follows one
  *         dead time after the active output went inactive.
  * @rmtoll EGR          BG            LL_TIM_GenerateEvent_BRK
  * @param  TIMx Timer instance
  * @retval None
  */
__STATIC_INLINE void LL_TIM_GenerateEvent_BRK(TIM_TypeDef *TIMx)
{
  WRITE_REG(TIMx->EGR, TIM_EGR_BG);
}

/**
  * @}
  */

/** @defgroup TIM_LL_EF_Direction_Switch Output / input direction switch of one channel
  * @{
  */

/**
  * @brief  Turn the channel described by @p Switch from an output into a
  *         capture input: six writes, no read, no check.
  * @note   Sequence: TIM_CCER with the channel cleared (CCxS only accepts a
  *         write while CCxE is 0, and with CCxE = CCxNE = 0 the timer stops
  *         driving the pin - manual table 18-6), TIM_SMCR with TS = ITR0
  *         (CCxS = TRC only accepts a write while TS selects an internal
  *         trigger, measured - see the specifics), the input word of
  *         TIM_CCMRx, TIM_SMCR with TS as configured (TI1F_ED for both
  *         edges), TIM_SR with CCxIF and CCxOF cleared (a compare match of the
  *         output phase may have left them set, and a stale CCxIF would look
  *         like a first capture), then TIM_CCER with CCxE set.
  * @note   The pin stays in alternate-function mode throughout; what level it
  *         sits at while nothing drives it is the pull-up's business.
  * @note   Not touched: TI1S (written once by @ref LL_TIM_CC_SwitchInit()),
  *         TIM_ARR, TIM_DIER (CCxDE serves both directions), the DMA channel.
  *         TIM_SMCR is written as a whole word, so the slave mode must still
  *         be what it was when the structure was filled (SMS = 000).
  * @rmtoll CCER         CCxE          LL_TIM_CC_SwitchToInput\n
  *         SMCR         TS            LL_TIM_CC_SwitchToInput\n
  *         CCMR1        CCxS          LL_TIM_CC_SwitchToInput\n
  *         CCMR2        CCxS          LL_TIM_CC_SwitchToInput\n
  *         SR           CCxIF         LL_TIM_CC_SwitchToInput\n
  *         SR           CCxOF         LL_TIM_CC_SwitchToInput
  * @param  Switch pointer to a @ref LL_TIM_CC_SwitchTypeDef filled by
  *         @ref LL_TIM_CC_SwitchInit()
  * @retval None
  */
__STATIC_INLINE void LL_TIM_CC_SwitchToInput(const LL_TIM_CC_SwitchTypeDef *Switch)
{
  WRITE_REG(Switch->Instance->CCER, Switch->CCERDisabled);
  WRITE_REG(Switch->Instance->SMCR, Switch->SMCRTrigger);
  WRITE_REG(*Switch->CCMRx, Switch->CCMRInput);
  WRITE_REG(Switch->Instance->SMCR, Switch->SMCRInput);
  WRITE_REG(Switch->Instance->SR, Switch->SRClear);
  WRITE_REG(Switch->Instance->CCER, Switch->CCERInput);
}

/**
  * @brief  Turn the channel described by @p Switch from a capture input back
  *         into the output it was configured as: five writes, no read, no
  *         check.
  * @note   Sequence: TIM_CCER with the channel cleared, the output word of
  *         TIM_CCMRx with OCxPE = 0, TIM_CCRx = CompareIdle, the output word
  *         with OCxPE as configured, then TIM_CCER with CCxE and the output
  *         polarity. The compare value is written while the preload is off
  *         because TIM_CCRx still holds the last CAPTURE: with preload on, that
  *         value would stay in the shadow register until the next update event,
  *         and a PWM mode would drive the pin to its active level for that long.
  *         With OCxPE = 0 the write reaches the shadow register at once
  *         (manual, OC1PE), and the following OCxPE = 1 changes nothing until
  *         the caller writes a new compare value.
  * @note   The counter keeps running; nothing here resets it or reloads
  *         TIM_ARR / TIM_PSC. Generate an update event afterwards if the output
  *         phase needs a known counter.
  * @rmtoll CCER         CCxE          LL_TIM_CC_SwitchToOutput\n
  *         CCER         CCxP          LL_TIM_CC_SwitchToOutput\n
  *         CCMR1        CCxS          LL_TIM_CC_SwitchToOutput\n
  *         CCMR1        OCxPE         LL_TIM_CC_SwitchToOutput\n
  *         CCMR2        CCxS          LL_TIM_CC_SwitchToOutput\n
  *         CCMR2        OCxPE         LL_TIM_CC_SwitchToOutput\n
  *         CCRx         CCRx          LL_TIM_CC_SwitchToOutput
  * @param  Switch pointer to a @ref LL_TIM_CC_SwitchTypeDef filled by
  *         @ref LL_TIM_CC_SwitchInit()
  * @retval None
  */
__STATIC_INLINE void LL_TIM_CC_SwitchToOutput(const LL_TIM_CC_SwitchTypeDef *Switch)
{
  WRITE_REG(Switch->Instance->CCER, Switch->CCERDisabled);
  WRITE_REG(*Switch->CCMRx, Switch->CCMROutputDirect);
  WRITE_REG(*Switch->CCRx, Switch->CompareIdle);
  WRITE_REG(*Switch->CCMRx, Switch->CCMROutput);
  WRITE_REG(Switch->Instance->CCER, Switch->CCEROutput);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup TIM_LL_EF_Init Initialization and de-initialization functions
  * @{
  */
ErrorStatus LL_TIM_DeInit(TIM_TypeDef *TIMx);
void        LL_TIM_StructInit(LL_TIM_InitTypeDef *TIM_InitStruct);
ErrorStatus LL_TIM_Init(TIM_TypeDef *TIMx, const LL_TIM_InitTypeDef *TIM_InitStruct);
void        LL_TIM_OC_StructInit(LL_TIM_OC_InitTypeDef *TIM_OC_InitStruct);
ErrorStatus LL_TIM_OC_Init(TIM_TypeDef *TIMx, uint32_t Channel, const LL_TIM_OC_InitTypeDef *TIM_OC_InitStruct);
void        LL_TIM_IC_StructInit(LL_TIM_IC_InitTypeDef *TIM_IC_InitStruct);
ErrorStatus LL_TIM_IC_Init(TIM_TypeDef *TIMx, uint32_t Channel, const LL_TIM_IC_InitTypeDef *TIM_IC_InitStruct);
void        LL_TIM_ENCODER_StructInit(LL_TIM_ENCODER_InitTypeDef *TIM_ENCODER_InitStruct);
ErrorStatus LL_TIM_ENCODER_Init(TIM_TypeDef *TIMx, const LL_TIM_ENCODER_InitTypeDef *TIM_ENCODER_InitStruct);
void        LL_TIM_BDTR_StructInit(LL_TIM_BDTR_InitTypeDef *TIM_BDTR_InitStruct);
ErrorStatus LL_TIM_BDTR_Init(TIM_TypeDef *TIMx, const LL_TIM_BDTR_InitTypeDef *TIM_BDTR_InitStruct);
ErrorStatus LL_TIM_CC_SwitchInit(TIM_TypeDef *TIMx, uint32_t Channel, const LL_TIM_IC_InitTypeDef *TIM_IC_InitStruct,
                                 uint32_t CompareIdle, LL_TIM_CC_SwitchTypeDef *Switch);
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

#endif /* defined (TIM1) || ... || defined (TIM14) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_TIM_H */
