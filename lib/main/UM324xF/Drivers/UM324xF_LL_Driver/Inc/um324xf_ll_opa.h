/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_opa.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of OPA (operational amplifier) LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL OPA driver drives the two independent operational amplifiers of the
    UM324xF, OPA1 and OPA2, each of which can run as a plain amplifier with an
    external feedback network, as a unity buffer, as a programmable gain
    amplifier or as a comparator:
      (+) Write unlock of the analog register block (OPA_UNLOCK)
      (+) Positive input selection (OPA_CFGx.SELP): pin, the 1.1 V core
          reference, or the output of the ADC input multiplexer
      (+) Negative input selection (OPA_CFGx.SELN): pin, analog ground, or
          nothing at all
      (+) Internal feedback resistor and capacitor (OPA_CFGx.FBRESEN / CAPEN)
      (+) Programmable gain, 1x to 64x (OPA_CFGx.GAINSEL)
      (+) Output to the amplifier pin (OPA_CFGx.OTPEN)
      (+) Comparator function with its output level (OPA_CFGx.COMPEN /
          COMPOUT)
      (+) Edge-selectable interrupt with a write-1-to-clear status bit
          (OPA_CFGx.INT_CFG / INT, vectors OPA1_IRQn and OPA2_IRQn)
      (+) Amplifier enable (OPA_CFGx.EN)
      (+) Init / DeInit / StructInit (USE_FULL_LL_DRIVER)

    [..]
    The whole analog domain sits at 0x40080000 and is brought out of its
    vendor start-up state by SystemInit(), which performs a sequence of writes
    that the manual does not describe. This driver assumes SystemInit() has
    already run and never reproduces those writes.

    [..]
    Configuration order, identical in all four modes:
      (#) Put the amplifier pins into analog mode with the LL GPIO driver
          (step 1).
      (#) LL_OPA_Unlock() - write 0xA5A55A5A to OPA_UNLOCK once (step 2).
      (#) Set the feedback network, the gain and the comparator enable for the
          mode wanted (step 3, and step 4 in PGA mode).
      (#) Select the two inputs (the step after that).
      (#) In comparator mode only, choose the interrupt trigger and clear the
          flag in the handler.
      (#) LL_OPA_Enable() - the last step in every one of the four flows.
      (#) In comparator mode, read LL_OPA_GetComparatorOutputLevel().
    LL_OPA_Init() performs every step but the first and the last, so the
    caller decides when the amplifier starts.

    [..]
    The four modes the manual describes, as register bits. Everything below is
    written by one LL_OPA_Init() call:

      field        follower      external      PGA           comparator
      FBRESEN      1             0             1             0
      CAPEN        1             0             1             0
      OTPEN        1             1             1             0
      GAINSEL      0 (1x)        not stated    the gain      7
      COMPEN       0             0             0             1
      SELN         0 (pin)       0 (pin)       7 (none)      free
      SELP         free          free          free          free
      INT_CFG      0             0             0             free
      EN           1, last       1, last       1, last       1, last

    [..]
    UM324xF specifics - read these before using the driver:
      (+) There is no OPA1 / OPA2 instance pointer. The two amplifiers are two
          registers of ONE peripheral: the device header declares a single
          OPA_TypeDef at 0x40080000 holding OPA_CFG0 (0x10) and OPA_CFG1
          (0x14), which the manual calls the OPA1 and OPA2
          registers. Every function here therefore takes a
          @ref OPA_LL_EC_AMPLIFIER selector instead of an instance pointer,
          and the driver numbers them from one the way the manual does:
          LL_OPA_AMPLIFIER_1 is OPA_CFG0. The vendor HAL numbers the same two
          from zero (its OPA0 is this driver's LL_OPA_AMPLIFIER_1), so every
          handle value shifts by one when code is ported.
      (+) SELP IS NOT ENCODED THE SAME WAY IN THE TWO AMPLIFIERS. The 1.1 V
          core reference is SELP = 3 on OPA1 and SELP = 1 on OPA2, and each
          value is listed as reserved in the other amplifier
          (compare OPA_CFG0 and OPA_CFG1 in the manual). Only the pin (0) and the ADC
          multiplexer output (4) share an encoding. That is why the constants
          come in two groups, @ref OPA_LL_EC_INPUT_POSITIVE_OPA1 and
          @ref OPA_LL_EC_INPUT_POSITIVE_OPA2, and why @ref LL_OPA_Init()
          rejects a value that is reserved for the amplifier it was handed.
          The vendor HAL has one OPA_SELP_CORE for both and gives it the
          value 3, which selects a reserved encoding on OPA2.
      (+) SELN is inverted from intuition between the follower and the PGA.
          Step 4 of the manual's follower flow sets SELN to 0, the negative PIN, for the
          unity buffer, while step 5 of the manual's PGA flow sets SELN to 7, NOTHING
          selected, for the programmable gain amplifier - the mode that
          actually uses the internal divider. Both modes have the internal
          resistor and capacitor switched in. Measured on silicon
          (2026-10-16, OPA1): with SELN = 0 and a voltage on PA1 the
          follower is NOT a follower - the output swings to the rail on
          either side of PA1, as an open-loop comparator would - so the
          manual's follower flow only works with PA1 left unconnected. With
          SELN = 7 the follower tracks PA0 (gain 0.996, about +10 mV at
          0.2 V); the examples use SELN = 7 for the follower as well.
          SELN = 1 (analog ground) in follower / PGA set-up gave 2.6 to 3.1
          times the input, not linear: do not use it there.
      (+) SELN has duplicate encodings: 1, 2 and 3 all mean analog ground and
          4, 5, 6 and 7 all mean nothing selected. This
          driver names one of each, @ref LL_OPA_INPUT_NEGATIVE_AGND and
          @ref LL_OPA_INPUT_NEGATIVE_NONE, and a read-back may legitimately
          return one of the others.
      (+) GAINSEL = 7 is listed as "reserved" as a gain, yet the manual
          requires it. The manual marks 111 reserved in the gain table,
          but step 3 of the manual's comparator flow orders OPA_CFGx[12:10] to be set to 7
          for comparator mode. It is the setting that disconnects the internal
          gain network, and it is exposed as @ref LL_OPA_GAIN_NONE. The vendor
          HAL writes the same 7 in comparator mode and also in its plain
          amplifier mode, where the manual does not mention GAINSEL at all -
          see the disagreement list below.
      (+) Gains of 16x, 32x and 64x need an external feedback resistor
          according to the manual's note under GAINSEL. Measured on silicon
          (2026-10-16, OPA1, SELN = 7, no external resistor): 1x / 2x / 4x /
          8x gave 1.00 / 1.99 / 3.98 / 7.98, 16x gave 15.9, 32x and 64x about
          31 to 33 and 64 to 70 (inputs of a few tens of ADC codes, so only
          roughly). The output reaches about 9 mV to VDDA - 10 mV.
      (+) The output pin is fixed per amplifier and is the only pin there is:
          OTPEN routes OPA1 to PA3 and OPA2 to PB0. There is no alternative destination, no polarity bit and no
          routing to a timer or to an EXTI line anywhere in the manual.
      (+) The amplifier reaches the ADC, but the bit that connects it is in
          the ADC. The manual shows the output pin of each amplifier feeding
          both converters, and the manual states plainly that OPA1 is the
          buffer of ADC1 and OPA2 the buffer of ADC2. The connection is made
          by ADC_ANCTRL.OPAMP_EN (bit 14) of the matching converter,
          with the amplifier's own SELP set to
          @ref LL_OPA1_INPUT_POSITIVE_ADC_MUX or
          @ref LL_OPA2_INPUT_POSITIVE_ADC_MUX so that the ADC input
          multiplexer drives the amplifier. The manual's ADC chapter gives the full sequence.
          Nothing in this driver writes an ADC register. Measured as an ADC
          buffer (2026-10-16, ADC1 at 36 MHz, 32x averaging): 8 to 11 LSB
          added below a quarter of full scale, about 4 at mid scale, 0 to 1
          taken off at the top, conversion time unchanged; OPA2 with ADC2
          the same (details in the LL ADC driver).
      (+) INT is write-1-to-clear and shares its register with the whole
          configuration, so the flag can only be cleared by a read-modify-
          write. @ref LL_OPA_ClearFlag_INT() does exactly that, and an edge
          that arrives between the read and the write is lost - see the
          @warning on that function. Every other function that writes
          OPA_CFGx writes 0 to INT: an earlier draft used
          MODIFY_REG / SET_BIT / CLEAR_BIT, which wrote back the 1 read from
          INT and cleared a pending flag (measured 2026-10-16 with
          LL_OPA_SetGain() and LL_OPA_EnableOutputToPin()).
      (+) INT is latched only in comparator mode (COMPEN = 1; a trigger with
          COMPEN = 0 latched nothing), only while EN = 1 and only while
          INT_CFG selects an edge. Enabling the amplifier while PA0 is above
          PA1 sets INT at once (rising / both edges). COMPOUT is 1 while VINP
          is above VINM (confirmed), works with OTPEN = 0 as well, and has no
          hysteresis (one or two ADC codes); its threshold sat about 5 mV
          below VINM (measured 2026-10-16).
      (+) The INT_CFG encoding is not the obvious one: 0 is off, 1 is BOTH
          edges, 2 is the FALLING edge and 3 is the RISING edge,
          the same order as the analog comparators use.
      (+) There is no interrupt enable bit separate from the edge selection.
          INT_CFG = 0 is the only way to mask the interrupt, and the interrupt
          follows COMPOUT, so it is only meaningful with COMPEN set.
      (+) The manual states NO start-up or settling time. The OPA chapter has no
          timing section at all: its overview lists an operating current of 5 mA and a
          temperature range and nothing else, the register description offers
          no ready or busy flag, and the manual's follower and comparator flows simply end
          with "enable it" and "look at the output". Budget the settling time
          from the device datasheet. See the @note on @ref LL_OPA_Enable().
          Measured in comparator mode (2026-10-16, OPA1, 288 MHz, CPU polling
          COMPOUT, DAC settling included): COMPOUT valid 0.42 us after EN = 1;
          a step of 200 / 50 / 10 mV past VINM shows after 0.6 / 0.9 / 2.1 us
          rising and 0.65 / 1.15 / 6.6 us falling.
      (+) There is NO calibration, trim or offset field anywhere in
          the manual's OPA registers, and the manual documents no factory offset constant
          for this peripheral at any address. Unlike the temperature sensor,
          the vendor HAL reads nothing back either, so there is not even an
          undocumented word to wrap. An input offset has to be measured and
          corrected in software; do not invent a trim register.
      (+) Both CFG registers reset to 0x00000000, so the reset state is neutral: amplifier off, both inputs
          on their pins, no internal feedback, gain 1x, output not on the pin.
          There are no reserved bits with a non-zero reset value.

    [..]
    Where the vendor HAL (um324xF_hal_opa.c, V1.00) differs - the manual wins
    in every case, these are recorded because code ported from that HAL will
    behave differently:
      (+) OPA_SELP_CORE is 0x180, that is SELP = 3, and OPA_SetConfig() writes
          it to whichever amplifier the handle names. The manual lists
          SELP = 3 as reserved on OPA2, where the 1.1 V core reference is
          SELP = 1. Any vendor code that asked OPA2 for the core reference has
          been selecting a reserved encoding.
      (+) OPA_SetConfig() writes GAINSEL = 7 in its HAL_OPA_MODE_OPA branch,
          the external feedback mode. The manual never mentions GAINSEL
          in that flow, so the value is the vendor's own choice, not the
          manual's. It is consistent with GAINSEL = 7 meaning "internal gain
          network disconnected", which is what an external network needs, but
          the manual does not say so. @ref LL_OPA_StructInit() leaves the gain
          at 1x and @ref LL_OPA_Init() writes whatever the caller asked for;
          if you are porting an external-feedback design from the vendor HAL,
          pass @ref LL_OPA_GAIN_NONE to reproduce its behaviour.
      (+) OPA_SetConfig() writes OPA_CFG0 using OPA_CFG1_GAINSEL_Pos. The two
          macros hold the same value so it works, which shows the two
          registers are being treated as interchangeable. They are, for every
          field except SELP.
      (+) HAL_OPA_Init() always ends with the amplifier enabled and the analog
          block re-locked. LL_OPA_Init() leaves it disabled, because
          the manual makes enabling the last step of all four flows; and
          it leaves the block unlocked, because the same unlock word gates
          ACMP, VREF and TS.
      (+) Every vendor macro locks the analog block on the way out
          (__HAL_OPA_ENABLE, __HAL_OPA_DISABLE, OPA_SetConfig). A vendor OPA
          call placed between two VREF or TS writes therefore re-locks those
          peripherals behind their driver's back.
      (+) OPA_SetConfig() performs about a dozen separate read-modify-write
          pairs on a live register, so the amplifier passes through
          intermediate feedback and input configurations while it is being set
          up. LL_OPA_Init() writes the whole configuration in one read-modify-write
          with the amplifier disabled.
      (+) The vendor's OPA_SELN_RESERVE (SELN = 7) is not reserved at all: it
          is the "nothing selected" encoding of SELN in the manual and the value
          the manual requires in PGA mode. It is named
          @ref LL_OPA_INPUT_NEGATIVE_NONE here.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_OPA_H
#define UM324XF_LL_OPA_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (OPA)

/** @defgroup OPA_LL OPA
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @defgroup OPA_LL_Private_Constants OPA Private Constants
  * @{
  */

/**
  * @brief  Offset of OPA_CFG0 inside the analog block.
  */
#define OPA_CFG_OFFSET                     0x10U

/**
  * @brief  Distance between the two amplifier registers (0x10 and 0x14).
  */
#define OPA_CFG_STRIDE                     0x04U

/**
  * @brief  Reset value of both OPA_CFGx registers.
  * @note   Zero, unlike most of the analog block: the amplifier comes out of
  *         reset disabled, with both inputs on their pins and the output off
  *         the pin.
  */
#define OPA_CFG_RESET_VALUE                0x00000000U

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup OPA_LL_Private_Macros OPA Private Macros
  * @{
  */

/**
  * @brief  The OPA_CFGx register of one amplifier, as an lvalue.
  * @note   The device header declares one OPA_TypeDef for both amplifiers, so
  *         the selector is turned into a register address by pointer
  *         arithmetic from the instance base rather than by indexing a struct
  *         member. No absolute address is hard-coded.
  * @param  __AMPLIFIER__ One of @ref OPA_LL_EC_AMPLIFIER
  */
#define __LL_OPA_CFG_REG(__AMPLIFIER__)                                        \
  (*(__IO uint32_t *)(void *)((uint8_t *)(OPA) + OPA_CFG_OFFSET +              \
                              ((uint32_t)(__AMPLIFIER__) * OPA_CFG_STRIDE)))

/**
  * @brief  Read-modify-write of OPA_CFGx that writes 0 to INT.
  * @note   INT is write-1-to-clear in the same register, so a plain
  *         MODIFY_REG writes back the 1 it read and clears a pending flag.
  *         Every function except @ref LL_OPA_ClearFlag_INT() goes through
  *         this macro.
  * @param  __AMPLIFIER__ One of @ref OPA_LL_EC_AMPLIFIER
  * @param  __CLEARMASK__ Bits to clear
  * @param  __SETMASK__ Bits to set
  */
#define __LL_OPA_CFG_MODIFY(__AMPLIFIER__, __CLEARMASK__, __SETMASK__)          \
  WRITE_REG(__LL_OPA_CFG_REG(__AMPLIFIER__),                                   \
            (READ_REG(__LL_OPA_CFG_REG(__AMPLIFIER__)) &                       \
             ~((uint32_t)(__CLEARMASK__) | OPA_CFG0_INT)) |                    \
            (uint32_t)(__SETMASK__))

/**
  * @}
  */

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup OPA_LL_ES_INIT OPA Exported Init structure
  * @{
  */

/**
  * @brief  LL OPA init structure definition
  */
typedef struct
{
  uint32_t PositiveInput;      /*!< Positive input channel of the amplifier.
                                    This parameter can be a value of @ref OPA_LL_EC_INPUT_POSITIVE_OPA1 for OPA1 or of @ref OPA_LL_EC_INPUT_POSITIVE_OPA2 for OPA2 - the two encodings differ.

                                    This field can be modified afterwards using unitary function @ref LL_OPA_SetPositiveInput(). */

  uint32_t NegativeInput;      /*!< Negative input channel of the amplifier.
                                    This parameter can be a value of @ref OPA_LL_EC_INPUT_NEGATIVE.

                                    This field can be modified afterwards using unitary function @ref LL_OPA_SetNegativeInput(). */

  uint32_t Gain;               /*!< Gain of the internal programmable gain network.
                                    This parameter can be a value of @ref OPA_LL_EC_GAIN.

                                    This field can be modified afterwards using unitary function @ref LL_OPA_SetGain(). */

  uint32_t FeedbackResistor;   /*!< Internal feedback resistor of the gain network.
                                    This parameter can be a value of @ref OPA_LL_EC_FEEDBACK_RESISTOR.

                                    This field can be modified afterwards using unitary functions @ref LL_OPA_EnableFeedbackResistor() and @ref LL_OPA_DisableFeedbackResistor(). */

  uint32_t FeedbackCapacitor;  /*!< Internal feedback capacitor of the gain network.
                                    This parameter can be a value of @ref OPA_LL_EC_FEEDBACK_CAPACITOR.

                                    This field can be modified afterwards using unitary functions @ref LL_OPA_EnableFeedbackCapacitor() and @ref LL_OPA_DisableFeedbackCapacitor(). */

  uint32_t OutputToPin;        /*!< Connection of the amplifier output to its pin, PA3 for OPA1 and PB0 for OPA2.
                                    This parameter can be a value of @ref OPA_LL_EC_OUTPUT_TO_PIN.

                                    This field can be modified afterwards using unitary functions @ref LL_OPA_EnableOutputToPin() and @ref LL_OPA_DisableOutputToPin(). */

  uint32_t ComparatorMode;     /*!< Comparator function of the amplifier, which drives COMPOUT and the interrupt.
                                    This parameter can be a value of @ref OPA_LL_EC_COMPARATOR.

                                    This field can be modified afterwards using unitary functions @ref LL_OPA_EnableComparator() and @ref LL_OPA_DisableComparator(). */

  uint32_t InterruptTrigger;   /*!< Edge of the comparator output that raises the interrupt, or no interrupt at all.
                                    This parameter can be a value of @ref OPA_LL_EC_TRIGGER.

                                    This field can be modified afterwards using unitary function @ref LL_OPA_SetInterruptTrigger(). */
} LL_OPA_InitTypeDef;

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/* Exported constants --------------------------------------------------------*/
/** @defgroup OPA_LL_Exported_Constants OPA Exported Constants
  * @{
  */

/** @defgroup OPA_LL_EC_AMPLIFIER Amplifier selection
  * @note   The device header declares no OPA1 / OPA2 instance pointer: these
  *         select one of the two configuration registers of the single OPA
  *         instance.
  * @{
  */
#define LL_OPA_AMPLIFIER_1                 0x00000000U /*!< OPA1, register OPA_CFG0 at offset 0x10; VINP on PA0, VINM on PA1, VOUT on PA3, buffer of ADC1 */
#define LL_OPA_AMPLIFIER_2                 0x00000001U /*!< OPA2, register OPA_CFG1 at offset 0x14; VINP on PA6, VINM on PA7, VOUT on PB0, buffer of ADC2 */
/**
  * @}
  */

/** @defgroup OPA_LL_EC_UNLOCK Unlock keys
  * @{
  */
#define LL_OPA_UNLOCK_KEY                  0xA5A55A5AU /*!< Value that unlocks the analog register block */
#define LL_OPA_LOCK_KEY                    0x00000000U /*!< Any other value re-locks it; the driver uses the reset value, the vendor HAL uses 0xFFFFFFFF */
/**
  * @}
  */

/** @defgroup OPA_LL_EC_INPUT_POSITIVE_OPA1 Positive input selection, OPA1 only
  * @note   These values are NOT interchangeable with the
  *         OPA2 group: SELP = 1 and SELP = 2 are reserved on OPA1.
  * @{
  */
#define LL_OPA1_INPUT_POSITIVE_PIN         (0x0UL << OPA_CFG0_SELP_Pos) /*!< OPA1_VINP on pin PA0, reset value */
#define LL_OPA1_INPUT_POSITIVE_VREF1V1     (0x3UL << OPA_CFG0_SELP_Pos) /*!< The "1.1 V" core reference, VREF1P1 in the manual, measured about 1.32 V (2026-10-16); note this is 3 on OPA1 and 1 on OPA2 */
#define LL_OPA1_INPUT_POSITIVE_ADC_MUX     (0x4UL << OPA_CFG0_SELP_Pos) /*!< The output of the ADC input multiplexer, for the buffered sampling flow of the manual */
/**
  * @}
  */

/** @defgroup OPA_LL_EC_INPUT_POSITIVE_OPA2 Positive input selection, OPA2 only
  * @note   These values are NOT interchangeable with the
  *         OPA1 group: SELP = 2 and SELP = 3 are reserved on OPA2.
  * @{
  */
#define LL_OPA2_INPUT_POSITIVE_PIN         (0x0UL << OPA_CFG1_SELP_Pos) /*!< OPA2_VINP on pin PA6, reset value */
#define LL_OPA2_INPUT_POSITIVE_VREF1V1     (0x1UL << OPA_CFG1_SELP_Pos) /*!< The "1.1 V" core reference, VREF1P1 in the manual (measured about 1.32 V through OPA1); note this is 1 on OPA2 and 3 on OPA1 */
#define LL_OPA2_INPUT_POSITIVE_ADC_MUX     (0x4UL << OPA_CFG1_SELP_Pos) /*!< The output of the ADC input multiplexer, for the buffered sampling flow of the manual */
/**
  * @}
  */

/** @defgroup OPA_LL_EC_INPUT_NEGATIVE Negative input selection
  * @note   Same encoding on both amplifiers.
  * @{
  */
#define LL_OPA_INPUT_NEGATIVE_PIN          (0x0UL << OPA_CFG0_SELN_Pos) /*!< VINM on pin PA1 (OPA1) or PA7 (OPA2), reset value; the follower and external feedback flows both use it */
#define LL_OPA_INPUT_NEGATIVE_AGND         (0x1UL << OPA_CFG0_SELN_Pos) /*!< Analog ground; SELN = 2 and SELN = 3 select the same node */
#define LL_OPA_INPUT_NEGATIVE_NONE         (0x7UL << OPA_CFG0_SELN_Pos) /*!< Nothing selected; SELN = 4 to 7 all mean this, and 7 is the value PGA mode requires */
/**
  * @}
  */

/** @defgroup OPA_LL_EC_GAIN Programmable gain
  * @note   16x, 32x and 64x need an external feedback
  *         resistor as well.
  * @{
  */
#define LL_OPA_GAIN_1X                     (0x0UL << OPA_CFG0_GAINSEL_Pos) /*!< Gain 1, reset value and the follower setting */
#define LL_OPA_GAIN_2X                     (0x1UL << OPA_CFG0_GAINSEL_Pos) /*!< Gain 2 */
#define LL_OPA_GAIN_4X                     (0x2UL << OPA_CFG0_GAINSEL_Pos) /*!< Gain 4 */
#define LL_OPA_GAIN_8X                     (0x3UL << OPA_CFG0_GAINSEL_Pos) /*!< Gain 8, the largest gain the internal resistor alone supports */
#define LL_OPA_GAIN_16X                    (0x4UL << OPA_CFG0_GAINSEL_Pos) /*!< Gain 16; the manual asks for an external feedback resistor, measured 15.9 without one */
#define LL_OPA_GAIN_32X                    (0x5UL << OPA_CFG0_GAINSEL_Pos) /*!< Gain 32; the manual asks for an external feedback resistor, measured about 31 to 33 without one */
#define LL_OPA_GAIN_64X                    (0x6UL << OPA_CFG0_GAINSEL_Pos) /*!< Gain 64; the manual asks for an external feedback resistor, measured about 64 to 70 without one */
#define LL_OPA_GAIN_NONE                   (0x7UL << OPA_CFG0_GAINSEL_Pos) /*!< Internal gain network disconnected. The manual calls 111 reserved, but step 3 of the manual's comparator flow requires exactly this value in comparator mode */
/**
  * @}
  */

/** @defgroup OPA_LL_EC_FEEDBACK_RESISTOR Internal feedback resistor
  * @{
  */
#define LL_OPA_FEEDBACK_RESISTOR_DISABLE   0x00000000U     /*!< Internal feedback resistor out, reset value; external feedback and comparator modes */
#define LL_OPA_FEEDBACK_RESISTOR_ENABLE    OPA_CFG0_FBRESEN /*!< Internal feedback resistor in; follower and PGA modes */
/**
  * @}
  */

/** @defgroup OPA_LL_EC_FEEDBACK_CAPACITOR Internal feedback capacitor
  * @{
  */
#define LL_OPA_FEEDBACK_CAPACITOR_DISABLE  0x00000000U   /*!< Internal feedback capacitor out, reset value; external feedback and comparator modes */
#define LL_OPA_FEEDBACK_CAPACITOR_ENABLE   OPA_CFG0_CAPEN /*!< Internal feedback capacitor in; follower and PGA modes */
/**
  * @}
  */

/** @defgroup OPA_LL_EC_OUTPUT_TO_PIN Output pin connection
  * @{
  */
#define LL_OPA_OUTPUT_TO_PIN_DISABLE       0x00000000U   /*!< The amplifier output does not reach its pin, reset value and the comparator mode setting */
#define LL_OPA_OUTPUT_TO_PIN_ENABLE        OPA_CFG0_OTPEN /*!< The amplifier output drives PA3 (OPA1) or PB0 (OPA2); required by the follower, external feedback and PGA flows */
/**
  * @}
  */

/** @defgroup OPA_LL_EC_COMPARATOR Comparator function
  * @{
  */
#define LL_OPA_COMPARATOR_DISABLE          0x00000000U    /*!< The amplifier works as an amplifier, reset value */
#define LL_OPA_COMPARATOR_ENABLE           OPA_CFG0_COMPEN /*!< The amplifier works as a comparator, driving COMPOUT and the interrupt */
/**
  * @}
  */

/** @defgroup OPA_LL_EC_TRIGGER Interrupt trigger
  * @note   The encoding is not the obvious one: both edges comes before the
  *         single edges.
  * @{
  */
#define LL_OPA_TRIGGER_NONE                (0x0UL << OPA_CFG0_INT_CFG_Pos) /*!< Interrupt masked, reset value */
#define LL_OPA_TRIGGER_BOTH_EDGES          (0x1UL << OPA_CFG0_INT_CFG_Pos) /*!< Interrupt on any edge of COMPOUT */
#define LL_OPA_TRIGGER_FALLING             (0x2UL << OPA_CFG0_INT_CFG_Pos) /*!< Interrupt on the falling edge of COMPOUT */
#define LL_OPA_TRIGGER_RISING              (0x3UL << OPA_CFG0_INT_CFG_Pos) /*!< Interrupt on the rising edge of COMPOUT */
/**
  * @}
  */

/** @defgroup OPA_LL_EC_LIMITS Specified operating limits
  * @{
  */
#define LL_OPA_SUPPLY_CURRENT_MA           (5)   /*!< Operating current of one amplifier, milliamps */
#define LL_OPA_TEMPERATURE_MIN_C           (-40) /*!< Lowest specified ambient temperature, degrees Celsius */
#define LL_OPA_TEMPERATURE_MAX_C           (105) /*!< Highest specified ambient temperature, degrees Celsius */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup OPA_LL_Exported_Macros OPA Exported Macros
  * @{
  */

/**
  * @brief  Write @p __VALUE__ to @p __REG__ of @p __INSTANCE__.
  * @note   The instance is always OPA; @p __REG__ is CFG0 or CFG1 for OPA1 or
  *         OPA2.
  */
#define LL_OPA_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG((__INSTANCE__)->__REG__, (__VALUE__))

/**
  * @brief  Read @p __REG__ of @p __INSTANCE__.
  */
#define LL_OPA_ReadReg(__INSTANCE__, __REG__) READ_REG((__INSTANCE__)->__REG__)

/**
  * @brief  Numeric gain factor of a @ref OPA_LL_EC_GAIN value.
  * @note   The manual lists the seven gains as powers of two, 1x at
  *         encoding 0 up to 64x at encoding 6.
  * @note   @ref LL_OPA_GAIN_NONE gives 0, because that setting disconnects the
  *         internal gain network rather than selecting a gain: in external
  *         feedback mode the gain is set by the board, see
  *         @ref __LL_OPA_CALC_EXTERNAL_GAIN_X100().
  * @param  __GAIN__ One of @ref OPA_LL_EC_GAIN
  * @retval 1, 2, 4, 8, 16, 32, 64, or 0 for @ref LL_OPA_GAIN_NONE
  */
#define __LL_OPA_GAIN_FACTOR(__GAIN__)                                         \
  ((((uint32_t)(__GAIN__)) == LL_OPA_GAIN_NONE) ? 0UL :                        \
   (1UL << (((uint32_t)(__GAIN__)) >> OPA_CFG0_GAINSEL_Pos)))

/**
  * @brief  Gain of the external feedback network the manual describes, in hundredths.
  * @note   The manual gives the gain of the external feedback circuit as (R1 + R2) / R1, with R1
  *         the resistor to ground and R2 the one from the output back to the
  *         negative input. The result is scaled by 100 because the ratio is
  *         rarely a whole number: 150 means a gain of 1.5.
  * @note   The two resistances only have to be in the same unit as each other.
  * @param  __R1__ Resistance from the negative input to ground, must not be 0
  * @param  __R2__ Resistance from the output to the negative input
  * @retval Gain x 100, truncated
  */
#define __LL_OPA_CALC_EXTERNAL_GAIN_X100(__R1__, __R2__)                       \
  ((((uint32_t)(__R1__) + (uint32_t)(__R2__)) * 100UL) / (uint32_t)(__R1__))

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup OPA_LL_Exported_Functions OPA Exported Functions
  * @{
  */

/** @defgroup OPA_LL_EF_Lock Analog block write protection
  * @{
  */

/**
  * @brief  Open the write access to the analog configuration registers.
  * @note   Step 2 of all four flows in the manual: this write must happen once before any other register of
  *         the block is written.
  * @note   The unlock word is shared by OPA, ACMP, VREF and TS, which all sit
  *         at 0x40080000 offset 0x00. Unlocking here unlocks all of them.
  * @rmtoll UNLOCK       UNLOCK        LL_OPA_Unlock
  * @retval None
  */
__STATIC_INLINE void LL_OPA_Unlock(void)
{
  WRITE_REG(OPA->UNLOCK, LL_OPA_UNLOCK_KEY);
}

/**
  * @brief  Close the write access to the analog configuration registers.
  * @note   Any value other than 0xA5A55A5A re-locks the
  *         block, so a stray write of 0 is a lock and not a no-operation.
  * @warning This also locks ACMP, VREF and TS. Their drivers do not expect it.
  * @rmtoll UNLOCK       UNLOCK        LL_OPA_Lock
  * @retval None
  */
__STATIC_INLINE void LL_OPA_Lock(void)
{
  WRITE_REG(OPA->UNLOCK, LL_OPA_LOCK_KEY);
}

/**
  * @brief  Check whether the analog configuration registers are writable.
  * @note   The manual describes UNLOCK as a 32-bit field that reads 0
  *         after reset and whose "bit becomes 1" when the key is written, so
  *         bit 0 is read back here.
  * @note   Measured on silicon (2026-10-16): UNLOCK reads 1 after the key
  *         and 0 after any other value; a write to OPA_CFGx while it reads 0
  *         is ignored.
  * @rmtoll UNLOCK       UNLOCK        LL_OPA_IsUnlocked
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_OPA_IsUnlocked(void)
{
  return ((READ_BIT(OPA->UNLOCK, 0x1UL) == 0x1UL) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup OPA_LL_EF_Power Amplifier enable
  * @{
  */

/**
  * @brief  Start the amplifier.
  * @note   This is the last step of all four flows of the manual: the
  *         feedback network, the gain, the inputs and the interrupt are meant
  *         to be set first.
  * @note   Start-up time: the manual gives NO start-up or settling time for
  *         the amplifier, offers no ready or busy flag and
  *         has no timing section at all - the manual lists only the 5 mA
  *         operating current and the temperature range. The manual's follower flow ends with "enable it" and its comparator flow ends at step 7 with
  *         "check the output". There is consequently no number this driver
  *         can wait for; take the settling time from the device datasheet,
  *         and when the amplifier buffers the ADC give it that time before
  *         the first conversion (the manual does not budget one
  *         either).
  * @note   Measured in comparator mode (2026-10-16): COMPOUT reads 0 while
  *         EN = 0 and is valid 0.42 us after EN = 1; enabling while VINP is
  *         above VINM sets INT (rising / both edges), so clear it after
  *         enabling.
  * @rmtoll CFGx         EN            LL_OPA_Enable
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_Enable(uint32_t Amplifier)
{
  __LL_OPA_CFG_MODIFY(Amplifier, 0U, OPA_CFG0_EN);
}

/**
  * @brief  Stop the amplifier.
  * @note   EN = 0 is the reset state. The rest of the
  *         configuration is kept, so the amplifier can be restarted with
  *         @ref LL_OPA_Enable() alone.
  * @rmtoll CFGx         EN            LL_OPA_Disable
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_Disable(uint32_t Amplifier)
{
  __LL_OPA_CFG_MODIFY(Amplifier, OPA_CFG0_EN, 0U);
}

/**
  * @brief  Check whether the amplifier is running.
  * @rmtoll CFGx         EN            LL_OPA_IsEnabled
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_OPA_IsEnabled(uint32_t Amplifier)
{
  return ((READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_EN) == OPA_CFG0_EN) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup OPA_LL_EF_Configuration Inputs, feedback network and gain
  * @{
  */

/**
  * @brief  Select the positive input of the amplifier.
  * @warning The encoding depends on which amplifier this is. The 1.1 V core
  *          reference is SELP = 3 on OPA1 and SELP = 1 on OPA2, and each of
  *          those values is reserved in the other amplifier
  *          (compare OPA_CFG0 and OPA_CFG1 in the manual). Pass a value out of
  *          @ref OPA_LL_EC_INPUT_POSITIVE_OPA1 for
  *          @ref LL_OPA_AMPLIFIER_1 and out of
  *          @ref OPA_LL_EC_INPUT_POSITIVE_OPA2 for @ref LL_OPA_AMPLIFIER_2;
  *          the vendor HAL uses one constant for both and gets OPA2 wrong.
  * @note   The pin choice is PA0 for OPA1 and PA6 for OPA2; put it into
  *         analog mode first.
  * @note   The ADC multiplexer choice is what makes the amplifier a buffer in
  *         front of the converter; the connection itself is
  *         ADC_ANCTRL.OPAMP_EN of the matching ADC, not a
  *         bit of this peripheral.
  * @note   Measured on OPA1 (2026-10-16): SELP = 3 (VREF1P1, "1.1 V")
  *         put about 1.32 V on PA3 as a follower, and the comparator
  *         threshold against it was 1.32 V too. The reserved values 1, 2 and
  *         5 select nothing (output near 0 V); 6 and 7 gave unstable levels.
  *         OPA2 was not measured.
  * @rmtoll CFGx         SELP          LL_OPA_SetPositiveInput
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @param  PositiveInput This parameter can be one of @ref OPA_LL_EC_INPUT_POSITIVE_OPA1 or of @ref OPA_LL_EC_INPUT_POSITIVE_OPA2, matching @p Amplifier
  * @retval None
  */
__STATIC_INLINE void LL_OPA_SetPositiveInput(uint32_t Amplifier, uint32_t PositiveInput)
{
  __LL_OPA_CFG_MODIFY(Amplifier, OPA_CFG0_SELP, PositiveInput);
}

/**
  * @brief  Get the positive input of the amplifier.
  * @note   Decode the result against the group that matches @p Amplifier, see
  *         the warning on @ref LL_OPA_SetPositiveInput().
  * @rmtoll CFGx         SELP          LL_OPA_GetPositiveInput
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval Returned value can be one of @ref OPA_LL_EC_INPUT_POSITIVE_OPA1 or of @ref OPA_LL_EC_INPUT_POSITIVE_OPA2
  */
__STATIC_INLINE uint32_t LL_OPA_GetPositiveInput(uint32_t Amplifier)
{
  return (READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_SELP));
}

/**
  * @brief  Select the negative input of the amplifier.
  * @note   The pin, analog ground, or nothing at all. The
  *         pin is PA1 for OPA1 and PA7 for OPA2.
  * @note   The value the manual asks for is not the intuitive one. The unity
  *         buffer flow uses @ref LL_OPA_INPUT_NEGATIVE_PIN
  *         and the PGA flow uses
  *         @ref LL_OPA_INPUT_NEGATIVE_NONE, even
  *         though both have the internal feedback network switched in.
  * @note   Encodings 2 and 3 are also analog ground and 4 to 6 are also
  *         nothing selected, so a read-back may return a value that is not in
  *         @ref OPA_LL_EC_INPUT_NEGATIVE.
  * @warning Measured (2026-10-16): in the follower set-up SELN = 0 with a
  *          voltage on the VINM pin makes the output swing to a rail
  *          (open loop), and SELN = 1 gives a non-linear 2.6 to 3.1 times the
  *          input. Use @ref LL_OPA_INPUT_NEGATIVE_NONE for the follower and
  *          the PGA, the pin for the comparator and external feedback.
  * @rmtoll CFGx         SELN          LL_OPA_SetNegativeInput
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @param  NegativeInput This parameter can be one of @ref OPA_LL_EC_INPUT_NEGATIVE
  * @retval None
  */
__STATIC_INLINE void LL_OPA_SetNegativeInput(uint32_t Amplifier, uint32_t NegativeInput)
{
  __LL_OPA_CFG_MODIFY(Amplifier, OPA_CFG0_SELN, NegativeInput);
}

/**
  * @brief  Get the negative input of the amplifier.
  * @rmtoll CFGx         SELN          LL_OPA_GetNegativeInput
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval Returned value can be one of @ref OPA_LL_EC_INPUT_NEGATIVE, or one of the duplicate encodings 2, 3, 4, 5 and 6
  */
__STATIC_INLINE uint32_t LL_OPA_GetNegativeInput(uint32_t Amplifier)
{
  return (READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_SELN));
}

/**
  * @brief  Select the gain of the internal programmable gain network.
  * @note   The gain only has an effect with the
  *         internal feedback resistor switched in, and 16x, 32x and 64x need
  *         an external feedback resistor on top of it according to the
  *         manual. Measured on OPA1 (2026-10-16, SELN = 7, no external
  *         resistor): 1.00 / 1.99 / 3.98 / 7.98 / 15.9 for 1x to 16x, about
  *         31 to 33 for 32x and 64 to 70 for 64x. GAINSEL = 7 with the
  *         feedback network in gave an output stuck near 3432 + input
  *         codes: it is only for comparator mode. The capacitor (CAPEN) made
  *         no difference to the DC gain.
  * @note   @ref LL_OPA_GAIN_NONE is the value step 3 of the manual's comparator flow demands
  *         in comparator mode, although the gain table of the manual
  *         calls the same encoding reserved.
  * @rmtoll CFGx         GAINSEL       LL_OPA_SetGain
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @param  Gain This parameter can be one of @ref OPA_LL_EC_GAIN
  * @retval None
  */
__STATIC_INLINE void LL_OPA_SetGain(uint32_t Amplifier, uint32_t Gain)
{
  __LL_OPA_CFG_MODIFY(Amplifier, OPA_CFG0_GAINSEL, Gain);
}

/**
  * @brief  Get the gain of the internal programmable gain network.
  * @note   Use @ref __LL_OPA_GAIN_FACTOR() to turn the result into a number.
  * @rmtoll CFGx         GAINSEL       LL_OPA_GetGain
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval Returned value can be one of @ref OPA_LL_EC_GAIN
  */
__STATIC_INLINE uint32_t LL_OPA_GetGain(uint32_t Amplifier)
{
  return (READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_GAINSEL));
}

/**
  * @brief  Switch the internal feedback resistor in.
  * @note   Used by the follower and PGA flows. The external feedback and comparator flows leave
  *         it out (step 3 of each flow in the manual).
  * @rmtoll CFGx         FBRESEN       LL_OPA_EnableFeedbackResistor
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_EnableFeedbackResistor(uint32_t Amplifier)
{
  __LL_OPA_CFG_MODIFY(Amplifier, 0U, OPA_CFG0_FBRESEN);
}

/**
  * @brief  Switch the internal feedback resistor out.
  * @note   This is the reset state and the setting the
  *         external feedback flow needs, so that the board's own network sets
  *         the gain.
  * @rmtoll CFGx         FBRESEN       LL_OPA_DisableFeedbackResistor
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_DisableFeedbackResistor(uint32_t Amplifier)
{
  __LL_OPA_CFG_MODIFY(Amplifier, OPA_CFG0_FBRESEN, 0U);
}

/**
  * @brief  Check whether the internal feedback resistor is switched in.
  * @rmtoll CFGx         FBRESEN       LL_OPA_IsEnabledFeedbackResistor
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_OPA_IsEnabledFeedbackResistor(uint32_t Amplifier)
{
  return ((READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_FBRESEN) == OPA_CFG0_FBRESEN) ? 1UL : 0UL);
}

/**
  * @brief  Switch the internal feedback capacitor in.
  * @note   It goes with the resistor: the follower and PGA flows enable both
  *         (step 3 of each flow in the manual), the other two flows
  *         disable both.
  * @rmtoll CFGx         CAPEN         LL_OPA_EnableFeedbackCapacitor
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_EnableFeedbackCapacitor(uint32_t Amplifier)
{
  __LL_OPA_CFG_MODIFY(Amplifier, 0U, OPA_CFG0_CAPEN);
}

/**
  * @brief  Switch the internal feedback capacitor out.
  * @note   This is the reset state.
  * @rmtoll CFGx         CAPEN         LL_OPA_DisableFeedbackCapacitor
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_DisableFeedbackCapacitor(uint32_t Amplifier)
{
  __LL_OPA_CFG_MODIFY(Amplifier, OPA_CFG0_CAPEN, 0U);
}

/**
  * @brief  Check whether the internal feedback capacitor is switched in.
  * @rmtoll CFGx         CAPEN         LL_OPA_IsEnabledFeedbackCapacitor
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_OPA_IsEnabledFeedbackCapacitor(uint32_t Amplifier)
{
  return ((READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_CAPEN) == OPA_CFG0_CAPEN) ? 1UL : 0UL);
}

/**
  * @brief  Set the internal feedback resistor and capacitor in one write.
  * @note   The two always move together in the manual: both in for the
  *         follower and the PGA, both out for external feedback and for the
  *         comparator.
  * @rmtoll CFGx         FBRESEN       LL_OPA_ConfigFeedback\n
  *         CFGx         CAPEN         LL_OPA_ConfigFeedback
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @param  Resistor This parameter can be one of @ref OPA_LL_EC_FEEDBACK_RESISTOR
  * @param  Capacitor This parameter can be one of @ref OPA_LL_EC_FEEDBACK_CAPACITOR
  * @retval None
  */
__STATIC_INLINE void LL_OPA_ConfigFeedback(uint32_t Amplifier, uint32_t Resistor, uint32_t Capacitor)
{
  __LL_OPA_CFG_MODIFY(Amplifier,
                      OPA_CFG0_FBRESEN | OPA_CFG0_CAPEN,
                      Resistor | Capacitor);
}

/**
  * @brief  Connect the amplifier output to its pin.
  * @note   The pin is fixed: PA3 for OPA1 and PB0 for OPA2.
  *         Put it into analog mode first.
  * @note   The follower, external feedback and PGA flows all need this;
  *         comparator mode leaves the output off the pin.
  *         External feedback cannot work without
  *         it, since the board's resistors hang on that pin.
  * @note   The same pin is what reaches the ADC in the manual's block diagram, but the
  *         connection to the converter is made by ADC_ANCTRL.OPAMP_EN,
  *         not by this bit.
  * @rmtoll CFGx         OTPEN         LL_OPA_EnableOutputToPin
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_EnableOutputToPin(uint32_t Amplifier)
{
  __LL_OPA_CFG_MODIFY(Amplifier, 0U, OPA_CFG0_OTPEN);
}

/**
  * @brief  Disconnect the amplifier output from its pin.
  * @note   This is the reset state and the comparator mode
  *         setting.
  * @rmtoll CFGx         OTPEN         LL_OPA_DisableOutputToPin
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_DisableOutputToPin(uint32_t Amplifier)
{
  __LL_OPA_CFG_MODIFY(Amplifier, OPA_CFG0_OTPEN, 0U);
}

/**
  * @brief  Check whether the amplifier output reaches its pin.
  * @rmtoll CFGx         OTPEN         LL_OPA_IsEnabledOutputToPin
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_OPA_IsEnabledOutputToPin(uint32_t Amplifier)
{
  return ((READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_OTPEN) == OPA_CFG0_OTPEN) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup OPA_LL_EF_Comparator Comparator function
  * @{
  */

/**
  * @brief  Make the amplifier work as a comparator.
  * @note   This is step 3 of the manual's comparator flow. The rest of that flow switches the
  *         internal feedback network out, takes the output off the pin and
  *         writes @ref LL_OPA_GAIN_NONE; @ref LL_OPA_Init() does all of it at
  *         once.
  * @note   COMPEN is what drives @ref LL_OPA_GetComparatorOutputLevel() and
  *         the interrupt. The interrupt trigger is meaningless without it.
  * @rmtoll CFGx         COMPEN        LL_OPA_EnableComparator
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_EnableComparator(uint32_t Amplifier)
{
  __LL_OPA_CFG_MODIFY(Amplifier, 0U, OPA_CFG0_COMPEN);
}

/**
  * @brief  Make the amplifier work as an amplifier again.
  * @note   This is the reset state and the setting the
  *         other three flows of the manual use.
  * @rmtoll CFGx         COMPEN        LL_OPA_DisableComparator
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_DisableComparator(uint32_t Amplifier)
{
  __LL_OPA_CFG_MODIFY(Amplifier, OPA_CFG0_COMPEN, 0U);
}

/**
  * @brief  Check whether the comparator function is on.
  * @rmtoll CFGx         COMPEN        LL_OPA_IsEnabledComparator
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_OPA_IsEnabledComparator(uint32_t Amplifier)
{
  return ((READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_COMPEN) == OPA_CFG0_COMPEN) ? 1UL : 0UL);
}

/**
  * @brief  Read the live comparator output level.
  * @note   The manual calls COMPOUT the output state of the amplifier
  *         used as a comparator; it is read-only, not latched, and only
  *         meaningful with @ref LL_OPA_EnableComparator(). This is step 7 of the manual's comparator flow.
  * @note   Measured (2026-10-16): COMPOUT is 1 while VINP is above VINM; it
  *         also works with the output off the pin (OTPEN = 0), when PA3 is
  *         left undriven.
  * @note   There is no polarity control. The manual draws a "Polarity
  *         Selection" block between the amplifier and its interrupt, but no
  *         register field in the manual implements one: the
  *         only polarity-like control is the INT_CFG edge selection. Swap the
  *         two inputs on the board to invert the comparison.
  * @rmtoll CFGx         COMPOUT       LL_OPA_GetComparatorOutputLevel
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval Output level (1 or 0)
  */
__STATIC_INLINE uint32_t LL_OPA_GetComparatorOutputLevel(uint32_t Amplifier)
{
  return ((READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_COMPOUT) == OPA_CFG0_COMPOUT) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup OPA_LL_EF_IT_Management Interrupt management
  * @{
  */

/**
  * @brief  Select which edge of the comparator output raises the interrupt.
  * @note   The vectors are OPA1_IRQn and OPA2_IRQn;
  *         unmasking them in the NVIC is the caller's job, as in every LL
  *         module.
  * @note   INT_CFG is both the enable and the edge selection: there is no
  *         separate enable bit, and @ref LL_OPA_TRIGGER_NONE is the only way
  *         to mask the interrupt. Watch the encoding - both edges is 1,
  *         falling is 2 and rising is 3.
  * @note   The trigger follows COMPOUT, so it only does anything with the
  *         comparator function enabled. Clear a stale flag with
  *         @ref LL_OPA_ClearFlag_INT() before selecting a trigger, and clear
  *         it again in the handler: step 5 of the manual's comparator flow says so.
  * @rmtoll CFGx         INT_CFG       LL_OPA_SetInterruptTrigger
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @param  Trigger This parameter can be one of @ref OPA_LL_EC_TRIGGER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_SetInterruptTrigger(uint32_t Amplifier, uint32_t Trigger)
{
  __LL_OPA_CFG_MODIFY(Amplifier, OPA_CFG0_INT_CFG, Trigger);
}

/**
  * @brief  Get the edge that raises the interrupt.
  * @rmtoll CFGx         INT_CFG       LL_OPA_GetInterruptTrigger
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval Returned value can be one of @ref OPA_LL_EC_TRIGGER
  */
__STATIC_INLINE uint32_t LL_OPA_GetInterruptTrigger(uint32_t Amplifier)
{
  return (READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_INT_CFG));
}

/**
  * @brief  Mask the amplifier interrupt.
  * @note   Same write as @ref LL_OPA_SetInterruptTrigger() with
  *         @ref LL_OPA_TRIGGER_NONE: the manual gives the amplifier no
  *         interrupt enable bit of its own, INT_CFG = 0 is the mask. The
  *         previously selected edge is therefore forgotten and has to be
  *         written again to re-enable.
  * @rmtoll CFGx         INT_CFG       LL_OPA_DisableIT_EDGE
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_DisableIT_EDGE(uint32_t Amplifier)
{
  __LL_OPA_CFG_MODIFY(Amplifier, OPA_CFG0_INT_CFG, 0U);
}

/**
  * @brief  Check whether the amplifier interrupt is unmasked.
  * @note   True for any INT_CFG other than @ref LL_OPA_TRIGGER_NONE. It says
  *         nothing about COMPEN, without which no edge is ever produced.
  * @rmtoll CFGx         INT_CFG       LL_OPA_IsEnabledIT_EDGE
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval State of the interrupt (1 or 0)
  */
__STATIC_INLINE uint32_t LL_OPA_IsEnabledIT_EDGE(uint32_t Amplifier)
{
  return ((READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_INT_CFG) != LL_OPA_TRIGGER_NONE) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup OPA_LL_EF_FLAG_Management Flag management
  * @{
  */

/**
  * @brief  Check whether the amplifier raised its interrupt.
  * @note   INT is the interrupt status, set by the edge
  *         INT_CFG selected on COMPOUT. It is a latched flag, unlike COMPOUT.
  * @note   Measured (2026-10-16): nothing is latched while INT_CFG = 0,
  *         EN = 0 or COMPEN = 0.
  * @rmtoll CFGx         INT           LL_OPA_IsActiveFlag_INT
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_OPA_IsActiveFlag_INT(uint32_t Amplifier)
{
  return ((READ_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_INT) == OPA_CFG0_INT) ? 1UL : 0UL);
}

/**
  * @brief  Clear the amplifier interrupt flag.
  * @note   INT is cleared by writing 1 to it, and
  *         step 5 of the manual's comparator flow requires the handler to do so or the
  *         interrupt stays asserted.
  * @warning INT shares its register with the whole configuration, so the
  *          clear has to be a read-modify-write: a plain write of the flag
  *          would wipe the input selection, the gain and the enable bit. That
  *          leaves a window - an edge arriving between the read and the write
  *          is acknowledged and lost, because the value written back carries
  *          a 1 in INT either way. Read
  *          @ref LL_OPA_GetComparatorOutputLevel() after clearing if the
  *          current level matters.
  * @rmtoll CFGx         INT           LL_OPA_ClearFlag_INT
  * @param  Amplifier This parameter can be one of @ref OPA_LL_EC_AMPLIFIER
  * @retval None
  */
__STATIC_INLINE void LL_OPA_ClearFlag_INT(uint32_t Amplifier)
{
  SET_BIT(__LL_OPA_CFG_REG(Amplifier), OPA_CFG0_INT);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup OPA_LL_EF_Init Initialization and de-initialization functions
  * @{
  */
ErrorStatus LL_OPA_Init(uint32_t Amplifier, const LL_OPA_InitTypeDef *OPA_InitStruct);
ErrorStatus LL_OPA_DeInit(uint32_t Amplifier);
void        LL_OPA_StructInit(LL_OPA_InitTypeDef *OPA_InitStruct);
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

#endif /* defined (OPA) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_OPA_H */
