/**
  ******************************************************************************
  * @file    um324xf_ll_rtc.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   RTC LL module driver.
  * @attention
  *
  * Copyright (c) 2026 Unicmicro
  * SPDX-License-Identifier: Apache-2.0
  *
  * Licensed under the Apache License, Version 2.0 (the "License");
  * you may not use this file except in compliance with the License.
  * You may obtain a copy of the License at
  *
  *     http://www.apache.org/licenses/LICENSE-2.0
  *
  * Unless required by applicable law or agreed to in writing, software
  * distributed under the License is distributed on an "AS IS" BASIS,
  * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  * See the License for the specific language governing permissions and
  * limitations under the License.
  *
  ******************************************************************************
  */
#if defined(USE_FULL_LL_DRIVER)

/* Includes ------------------------------------------------------------------*/
#include "um324xf_ll_rtc.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (RTC)

/** @defgroup RTC_LL RTC
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/** @addtogroup RTC_LL_Private_Constants
  * @{
  */

/* Reset values of the RTC registers. Two of them
   are not zero: RTC_DATE resets to 0x80010106, that is CENTURY = 1, YEAR = 00,
   MONTH = 01, DAY = 01 and WEEK = 6, Saturday 1 January 2000; and RTC_TAMPCTRL
   resets to 0x00000030, that is the 6 ms tamper debounce with the detector
   off. RTC_ACCESS, RTC_INTCLR and RTC_TEST's increment bits are write-only
   strobes and RTC_TAMPCNT, RTC_TAMPxTIME and RTC_TAMPxDATE are read-only, so
   none of them is written with a "reset value". */
#define RTC_TIME_RESET_VALUE               0x00000000U
#define RTC_DATE_RESET_VALUE               0x80010106U
#define RTC_TRIM_RESET_VALUE               0x00000000U
#define RTC_TEST_RESET_VALUE               0x00000000U
#define RTC_ALM1TIME_RESET_VALUE           0x00000000U
#define RTC_ALM1DATE_RESET_VALUE           0x00000000U
#define RTC_ALM1EN_RESET_VALUE             0x00000000U
#define RTC_ALM2SETTING_RESET_VALUE        0x00000000U
#define RTC_TAMPCTRL_RESET_VALUE           0x00000030U
#define RTC_INTEN_RESET_VALUE              0x00000000U

/* Parts per billion in one part per million, for the trim arithmetic. */
#define RTC_PPB_PER_PPM                    1000U

/* Number of seconds each TRIM_MODE code covers. The trim
   is applied once per period, so the error it corrects is spread over this
   many seconds of 32768 low speed clock periods each. */
#define RTC_TRIM_PERIOD_60S                60U
#define RTC_TRIM_PERIOD_30S                30U
#define RTC_TRIM_PERIOD_15S                15U
#define RTC_TRIM_PERIOD_6S                 6U

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @addtogroup RTC_LL_Private_Macros
  * @{
  */

#define IS_LL_RTC_ALL_INSTANCE(__INSTANCE__)   ((__INSTANCE__) == RTC)

#define IS_LL_RTC_FORMAT(__VALUE__)            (((__VALUE__) == LL_RTC_FORMAT_BIN) \
                                              || ((__VALUE__) == LL_RTC_FORMAT_BCD))

#define IS_LL_RTC_HOURFORMAT(__VALUE__)        (((__VALUE__) == LL_RTC_HOURFORMAT_12) \
                                              || ((__VALUE__) == LL_RTC_HOURFORMAT_24))

#define IS_LL_RTC_HOURPERIOD(__VALUE__)        (((__VALUE__) == LL_RTC_HOURPERIOD_AM) \
                                              || ((__VALUE__) == LL_RTC_HOURPERIOD_PM))

#define IS_LL_RTC_CENTURY(__VALUE__)           (((__VALUE__) == LL_RTC_CENTURY_2000S) \
                                              || ((__VALUE__) == LL_RTC_CENTURY_2100S))

#define IS_LL_RTC_TRIM_ENABLE(__VALUE__)       (((__VALUE__) == LL_RTC_TRIM_DISABLE) \
                                              || ((__VALUE__) == LL_RTC_TRIM_ENABLE))

#define IS_LL_RTC_TRIM_MODE(__VALUE__)         (((__VALUE__) == LL_RTC_TRIM_MODE_EVERY_60S) \
                                              || ((__VALUE__) == LL_RTC_TRIM_MODE_EVERY_30S) \
                                              || ((__VALUE__) == LL_RTC_TRIM_MODE_EVERY_15S) \
                                              || ((__VALUE__) == LL_RTC_TRIM_MODE_EVERY_6S))

#define IS_LL_RTC_TRIM_VALUE(__VALUE__)        ((((uint32_t)(__VALUE__)) & ~((uint32_t)RTC_TRIM_TRIM_VALUE_Msk)) == 0U)

#define IS_LL_RTC_CALIBOUTPUT_ENABLE(__VALUE__) (((__VALUE__) == LL_RTC_CALIBOUTPUT_DISABLE) \
                                              || ((__VALUE__) == LL_RTC_CALIBOUTPUT_ENABLE))

#define IS_LL_RTC_CALIBOUTPUT_MODE(__VALUE__)  (((__VALUE__) == LL_RTC_CALIBOUTPUT_MODE_60S) \
                                              || ((__VALUE__) == LL_RTC_CALIBOUTPUT_MODE_30S) \
                                              || ((__VALUE__) == LL_RTC_CALIBOUTPUT_MODE_15S) \
                                              || ((__VALUE__) == LL_RTC_CALIBOUTPUT_MODE_6S))

#define IS_LL_RTC_ALM1_CONDITIONS(__VALUE__)   ((((uint32_t)(__VALUE__)) & ~((uint32_t)LL_RTC_ALM1_COND_ALL)) == 0U)

#define IS_LL_RTC_TIMESTAMP(__VALUE__)         (((__VALUE__) == LL_RTC_TAMPER_TIMESTAMP_1) \
                                              || ((__VALUE__) == LL_RTC_TAMPER_TIMESTAMP_2) \
                                              || ((__VALUE__) == LL_RTC_TAMPER_TIMESTAMP_3))

/* Range checks on the calendar fields, in the format the caller announced.
   A BCD field is checked digit by digit: neither nibble may exceed 9. */
#define IS_LL_RTC_BIN_OR_BCD(__FORMAT__, __VALUE__, __MAX__)                   \
  (((__FORMAT__) == LL_RTC_FORMAT_BIN)                                         \
   ? (((uint32_t)(__VALUE__)) <= ((uint32_t)(__MAX__)))                        \
   : ((((((uint32_t)(__VALUE__)) >> 4U) & 0x0FU) <= 9U)                        \
      && ((((uint32_t)(__VALUE__)) & 0x0FU) <= 9U)                             \
      && (__LL_RTC_CONVERT_BCD2BIN(__VALUE__) <= ((uint32_t)(__MAX__)))))

#define IS_LL_RTC_HOUR(__FORMAT__, __VALUE__)      IS_LL_RTC_BIN_OR_BCD((__FORMAT__), (__VALUE__), 19U)
#define IS_LL_RTC_MINUTE(__FORMAT__, __VALUE__)    IS_LL_RTC_BIN_OR_BCD((__FORMAT__), (__VALUE__), 59U)
#define IS_LL_RTC_SECOND(__FORMAT__, __VALUE__)    IS_LL_RTC_BIN_OR_BCD((__FORMAT__), (__VALUE__), 59U)
#define IS_LL_RTC_CENTISEC(__FORMAT__, __VALUE__)  IS_LL_RTC_BIN_OR_BCD((__FORMAT__), (__VALUE__), 99U)
#define IS_LL_RTC_YEAR(__FORMAT__, __VALUE__)      IS_LL_RTC_BIN_OR_BCD((__FORMAT__), (__VALUE__), 99U)
#define IS_LL_RTC_MONTH(__FORMAT__, __VALUE__)     IS_LL_RTC_BIN_OR_BCD((__FORMAT__), (__VALUE__), 12U)
#define IS_LL_RTC_DAY(__FORMAT__, __VALUE__)       IS_LL_RTC_BIN_OR_BCD((__FORMAT__), (__VALUE__), 31U)

#define IS_LL_RTC_WEEKDAY(__VALUE__)           (((uint32_t)(__VALUE__)) <= LL_RTC_WEEKDAY_SATURDAY)

/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/
/** @defgroup RTC_LL_Private_Functions RTC Private Functions
  * @{
  */
static uint32_t RTC_ToBcd(uint32_t Format, uint32_t Value);
static uint32_t RTC_TrimPeriodSeconds(uint32_t TrimMode);
/**
  * @}
  */

/* Private functions ---------------------------------------------------------*/
/** @addtogroup RTC_LL_Private_Functions
  * @{
  */

/**
  * @brief  Return Value as BCD, converting it when the caller said binary.
  * @param  Format LL_RTC_FORMAT_BIN or LL_RTC_FORMAT_BCD
  * @param  Value Calendar field value in that format
  * @retval BCD value ready for the register
  */
static uint32_t RTC_ToBcd(uint32_t Format, uint32_t Value)
{
  return ((Format == LL_RTC_FORMAT_BIN) ? __LL_RTC_CONVERT_BIN2BCD(Value) : Value);
}

/**
  * @brief  Number of seconds one trim period covers.
  * @note   RTC_TRIM.TRIM_MODE: 0 is 60 s, 1 is 30 s, 2 is 15 s and
  *         3 is 6 s. The correction lands on one single second of that
  *         period, so the period is what turns a step into a frequency error.
  * @param  TrimMode A value of @ref RTC_LL_EC_TRIM_MODE
  * @retval 60, 30, 15 or 6
  */
static uint32_t RTC_TrimPeriodSeconds(uint32_t TrimMode)
{
  uint32_t seconds;

  switch (TrimMode)
  {
    case LL_RTC_TRIM_MODE_EVERY_30S:
      seconds = RTC_TRIM_PERIOD_30S;
      break;
    case LL_RTC_TRIM_MODE_EVERY_15S:
      seconds = RTC_TRIM_PERIOD_15S;
      break;
    case LL_RTC_TRIM_MODE_EVERY_6S:
      seconds = RTC_TRIM_PERIOD_6S;
      break;
    case LL_RTC_TRIM_MODE_EVERY_60S:
    default:
      seconds = RTC_TRIM_PERIOD_60S;
      break;
  }

  return seconds;
}

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @addtogroup RTC_LL_Exported_Functions
  * @{
  */

/** @addtogroup RTC_LL_EF_Init
  * @{
  */

/**
  * @brief  Configure the hour format and the trim according to RTC_InitStruct.
  * @note   This is the part of the setup that is not the calendar itself.
  *         Set the calendar afterwards with @ref LL_RTC_TIME_Init() and
  *         @ref LL_RTC_DATE_Init().
  * @note   The hour format lives in RTC_TIME, which a note in the manual
  *         says must be written between the RTC_ACCESS write strobes, so this
  *         function opens the window around that one read-modify-write. The
  *         vendor HAL changes the same bit with no window at all.
  * @note   The window is opened around the RTC_TIME access only. RTC_TRIM is
  *         not a counter and the manual attaches no window to it, so it
  *         is written outside, which keeps the counters stopped for as short
  *         a time as step 2 of the manual's calendar write procedure asks for.
  * @note   This function does not touch the clock, the reset or the VBAT
  *         selection. Those are PMU registers behind the PMU_CPR key and
  *         belong to step 1 of the configuration order: LL_PMU_Unlock(),
  *         LL_PMU_EnableClock(LL_PMU_PERIPH_RTC),
  *         LL_PMU_ReleaseReset(LL_PMU_PERIPH_RTC),
  *         LL_PMU_EnableBatteryPresent(), LL_PMU_Lock()
  *         (um324xf_ll_bus.h / um324xf_ll_pmu.h).
  * @param  RTCx RTC instance
  * @param  RTC_InitStruct pointer to a @ref LL_RTC_InitTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the hour format and RTC_TRIM hold what was asked
  *          - ERROR: the hour format did not read back, which means the RTC
  *            clock is not running or the block is still in reset
  */
ErrorStatus LL_RTC_Init(RTC_TypeDef *RTCx, const LL_RTC_InitTypeDef *RTC_InitStruct)
{
  /* Check the parameters */
  assert_param(IS_LL_RTC_ALL_INSTANCE(RTCx));
  assert_param(IS_LL_RTC_HOURFORMAT(RTC_InitStruct->HourFormat));
  assert_param(IS_LL_RTC_TRIM_ENABLE(RTC_InitStruct->TrimEnable));
  assert_param(IS_LL_RTC_TRIM_MODE(RTC_InitStruct->TrimMode));
  assert_param(IS_LL_RTC_TRIM_VALUE(RTC_InitStruct->TrimValue));
  assert_param(IS_LL_RTC_CALIBOUTPUT_ENABLE(RTC_InitStruct->CalibOutputEnable));
  assert_param(IS_LL_RTC_CALIBOUTPUT_MODE(RTC_InitStruct->CalibOutputMode));

  /* A note in the manual: RTC_TIME is written inside the write window */
  LL_RTC_EnableCalendarWrite(RTCx);
  LL_RTC_TIME_SetHourFormat(RTCx, RTC_InitStruct->HourFormat);
  LL_RTC_DisableCalendarWrite(RTCx);

  /* RTC_TRIM carries the trim and the VLD_ON_O output in one word */
  WRITE_REG(RTCx->TRIM,
            RTC_InitStruct->TrimEnable |
            RTC_InitStruct->TrimMode |
            ((RTC_InitStruct->TrimValue << RTC_TRIM_TRIM_VALUE_Pos) & RTC_TRIM_TRIM_VALUE_Msk) |
            RTC_InitStruct->CalibOutputEnable |
            RTC_InitStruct->CalibOutputMode);

  /* The hour format is the only field here that the hardware can refuse to
     take, and it only does so when the block is unclocked or held in reset */
  if (LL_RTC_TIME_GetHourFormat(RTCx) != RTC_InitStruct->HourFormat)
  {
    return ERROR;
  }

  return SUCCESS;
}

/**
  * @brief  Put the RTC registers back into their reset state.
  * @note   The reset values are the manual's, and two of them are not zero:
  *         RTC_DATE goes back to 0x80010106, Saturday 1 January 2000,
  *         and RTC_TAMPCTRL to 0x00000030, the 6 ms
  *         debounce. Writing zero to RTC_DATE would be
  *         day 0 of month 0 (and day 0 alone is accepted by the hardware).
  * @note   RTC_TIME and RTC_DATE are written inside one RTC_ACCESS write
  *         window, as the manual requires.
  * @note   RTC_BKREG0..19 are deliberately left alone. Backup registers exist
  *         to survive, and the vendor HAL makes the same choice
  *         (HAL_RTC_DeInit, "does not reset the RTC Backup Data registers").
  *         Clear them by hand with @ref LL_RTC_BKP_SetRegister() when that is
  *         really wanted.
  * @note   The tamper event counter is read-only, so it is cleared through
  *         its write-only strobe TAMP_CNT_CLR, and the three interrupt flags
  *         through RTC_INTCLR. The tamper time stamps are read-only with no
  *         clear strobe at all and therefore keep their contents; only
  *         LL_PMU_ForceReset(LL_PMU_PERIPH_RTC) of um324xf_ll_bus.h clears
  *         those.
  * @note   RTC_TIME resets to 12 hour format with an hour of 0, which is not
  *         a legal 12 hour time. This function writes that reset value, but
  *         the hardware drops the illegal hour and keeps the old one,
  *         converted to 12 hour format: measured on the board, 21:30 in 24
  *         hour format reads 0x29000000 (9 PM 00:00) afterwards, not
  *         0x00000000. Only RTC_DATE is checked, so this still returns
  *         SUCCESS. Set the calendar before using it.
  * @param  RTCx RTC instance
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the RTC registers hold their reset values
  *          - ERROR: RTC_DATE did not read back, which means the RTC clock is
  *            not running or the block is still in reset
  */
ErrorStatus LL_RTC_DeInit(RTC_TypeDef *RTCx)
{
  /* Check the parameters */
  assert_param(IS_LL_RTC_ALL_INSTANCE(RTCx));

  /* Stop the alarms and the tamper detector before the calendar moves */
  WRITE_REG(RTCx->ALM1EN, RTC_ALM1EN_RESET_VALUE);
  WRITE_REG(RTCx->ALM2SETTING, RTC_ALM2SETTING_RESET_VALUE);
  WRITE_REG(RTCx->ALM1TIME, RTC_ALM1TIME_RESET_VALUE);
  WRITE_REG(RTCx->ALM1DATE, RTC_ALM1DATE_RESET_VALUE);
  WRITE_REG(RTCx->INTEN, RTC_INTEN_RESET_VALUE);

  /* RTC_TAMPCTRL resets to 0x30, not to 0; the same write clears the
     read-only event counter through its write-only strobe */
  WRITE_REG(RTCx->TAMPCTRL, RTC_TAMPCTRL_RESET_VALUE | RTC_TAMPCTRL_TAMP_CNT_CLR);

  /* Leave the increment test mode before the calendar is written */
  WRITE_REG(RTCx->TEST, RTC_TEST_RESET_VALUE);

  WRITE_REG(RTCx->TRIM, RTC_TRIM_RESET_VALUE);

  /* Both calendar registers inside one write window */
  LL_RTC_SetCalendar(RTCx, RTC_TIME_RESET_VALUE, RTC_DATE_RESET_VALUE);

  /* RTC_INTCLR is write-only and write-1-to-clear */
  WRITE_REG(RTCx->INTCLR, LL_RTC_FLAG_ALL);

  /* Check the calendar took: RTC_DATE is the one with a non-zero reset value
     and it is the one the hardware validity check could have refused */
  LL_RTC_LatchCalendar(RTCx);
  if (READ_REG(RTCx->DATE) != RTC_DATE_RESET_VALUE)
  {
    return ERROR;
  }

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_RTC_InitTypeDef field to a default value.
  * @note   The defaults are the reset state of the registers with one
  *         deliberate difference: the hour format is 24 hour, not the 12 hour
  *         the hardware resets to. The reset value of RTC_TIME is 12 hour
  *         format with an hour of 0, and 0 is not a legal 12 hour hour,
  *         so the reset state is not a usable
  *         default.
  * @note   The trim is left off with a zero correction and the VLD_ON_O
  *         output disabled, which is the reset state of RTC_TRIM.
  * @param  RTC_InitStruct pointer to a @ref LL_RTC_InitTypeDef structure
  * @retval None
  */
void LL_RTC_StructInit(LL_RTC_InitTypeDef *RTC_InitStruct)
{
  RTC_InitStruct->HourFormat        = LL_RTC_HOURFORMAT_24;
  RTC_InitStruct->TrimEnable        = LL_RTC_TRIM_DISABLE;
  RTC_InitStruct->TrimMode          = LL_RTC_TRIM_MODE_EVERY_60S;
  RTC_InitStruct->TrimValue         = LL_RTC_TRIM_VALUE_NONE;
  RTC_InitStruct->CalibOutputEnable = LL_RTC_CALIBOUTPUT_DISABLE;
  RTC_InitStruct->CalibOutputMode   = LL_RTC_CALIBOUTPUT_MODE_60S;
}

/**
  * @brief  Set the calendar time from RTC_TimeStruct.
  * @note   The whole of the manual's calendar write procedure: open the write window, write
  *         RTC_TIME in one access, close the window, then latch and read the
  *         register back. The read-back is not decoration - an invalid time
  *         is dropped field by field with nothing to report it
  *         (a note in the manual's RTC_TIME description), and this is the only way a caller can
  *         learn that HOUR, MINUTE or SECOND did not take.
  * @note   HOUR, MINUTE and SECOND are judged separately by the hardware, so
  *         a bad hour leaves a good minute in place. The comparison here
  *         covers all three at once, so a partial acceptance is reported as
  *         ERROR.
  * @note   RTC_TIME.CENTISEC is written 0 because the manual lists it
  *         read-only; it is excluded from the read-back comparison for the
  *         same reason - it has already started counting by the time the
  *         value is read.
  * @note   Remember that 0 is not a legal hour in 12 hour format: midnight is
  *         12 AM, BCD 0x12 with H20_PA clear.
  * @param  RTCx RTC instance
  * @param  Format This parameter can be one of the following values:
  *         @arg @ref LL_RTC_FORMAT_BIN
  *         @arg @ref LL_RTC_FORMAT_BCD
  * @param  RTC_TimeStruct pointer to a @ref LL_RTC_TimeTypeDef structure.
  *         Its CentiSeconds field is not used.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: RTC_TIME reads back the time that was asked for
  *          - ERROR: the hardware refused at least one field, or the RTC
  *            clock is not running
  */
ErrorStatus LL_RTC_TIME_Init(RTC_TypeDef *RTCx, uint32_t Format, const LL_RTC_TimeTypeDef *RTC_TimeStruct)
{
  uint32_t expected;

  /* Check the parameters */
  assert_param(IS_LL_RTC_ALL_INSTANCE(RTCx));
  assert_param(IS_LL_RTC_FORMAT(Format));
  assert_param(IS_LL_RTC_HOURFORMAT(RTC_TimeStruct->HourFormat));
  assert_param(IS_LL_RTC_HOURPERIOD(RTC_TimeStruct->HourPeriod));
  assert_param(IS_LL_RTC_HOUR(Format, RTC_TimeStruct->Hours));
  assert_param(IS_LL_RTC_MINUTE(Format, RTC_TimeStruct->Minutes));
  assert_param(IS_LL_RTC_SECOND(Format, RTC_TimeStruct->Seconds));

  expected = RTC_TimeStruct->HourFormat | RTC_TimeStruct->HourPeriod |
             ((RTC_ToBcd(Format, RTC_TimeStruct->Hours) << RTC_TIME_HOUR19_Pos) & RTC_TIME_HOUR19_Msk) |
             ((RTC_ToBcd(Format, RTC_TimeStruct->Minutes) << RTC_TIME_MINUTE_Pos) & RTC_TIME_MINUTE_Msk) |
             ((RTC_ToBcd(Format, RTC_TimeStruct->Seconds) << RTC_TIME_SECOND_Pos) & RTC_TIME_SECOND_Msk);


  LL_RTC_EnableCalendarWrite(RTCx);
  WRITE_REG(RTCx->TIME, expected);
  LL_RTC_DisableCalendarWrite(RTCx);

  /* The only confirmation the hardware offers */
  LL_RTC_LatchCalendar(RTCx);
  if ((READ_REG(RTCx->TIME) & RTC_TIME_WRITABLE_MASK) != expected)
  {
    return ERROR;
  }

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_RTC_TimeTypeDef field to a default value.
  * @note   Midnight in 24 hour format: 00:00:00 with H20_PA clear. That is
  *         not the reset state of RTC_TIME, which is 12 hour format with the
  *         illegal hour 0.
  * @param  RTC_TimeStruct pointer to a @ref LL_RTC_TimeTypeDef structure
  * @retval None
  */
void LL_RTC_TIME_StructInit(LL_RTC_TimeTypeDef *RTC_TimeStruct)
{
  RTC_TimeStruct->HourFormat   = LL_RTC_HOURFORMAT_24;
  RTC_TimeStruct->HourPeriod   = LL_RTC_HOURPERIOD_BELOW_20;
  RTC_TimeStruct->Hours        = 0U;
  RTC_TimeStruct->Minutes      = 0U;
  RTC_TimeStruct->Seconds      = 0U;
  RTC_TimeStruct->CentiSeconds = 0U;
}

/**
  * @brief  Set the calendar date from RTC_DateStruct.
  * @note   Same shape as @ref LL_RTC_TIME_Init(): write window, one access,
  *         close, latch and read back. The hardware drops a day
  *         and month pair that does not exist - 31 April, or 29 February in a
  *         year the century bit makes ordinary - without a word, so the
  *         read-back is the only check there is.
  * @note   The century bit decides the leap years: with it set, year 00 is a
  *         leap year; with it clear, year 00 is not.
  * @note   WeekDay is plain binary and its meaning is the caller's to define,
  *         so it is written as given whatever Format
  *         says.
  * @param  RTCx RTC instance
  * @param  Format This parameter can be one of the following values:
  *         @arg @ref LL_RTC_FORMAT_BIN
  *         @arg @ref LL_RTC_FORMAT_BCD
  * @param  RTC_DateStruct pointer to a @ref LL_RTC_DateTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: RTC_DATE reads back the date that was asked for
  *          - ERROR: the hardware refused the date, or the RTC clock is not
  *            running
  */
ErrorStatus LL_RTC_DATE_Init(RTC_TypeDef *RTCx, uint32_t Format, const LL_RTC_DateTypeDef *RTC_DateStruct)
{
  uint32_t expected;

  /* Check the parameters */
  assert_param(IS_LL_RTC_ALL_INSTANCE(RTCx));
  assert_param(IS_LL_RTC_FORMAT(Format));
  assert_param(IS_LL_RTC_CENTURY(RTC_DateStruct->Century));
  assert_param(IS_LL_RTC_YEAR(Format, RTC_DateStruct->Year));
  assert_param(IS_LL_RTC_MONTH(Format, RTC_DateStruct->Month));
  assert_param(IS_LL_RTC_DAY(Format, RTC_DateStruct->Day));
  assert_param(IS_LL_RTC_WEEKDAY(RTC_DateStruct->WeekDay));

  expected = RTC_DateStruct->Century |
             ((RTC_ToBcd(Format, RTC_DateStruct->Year) << RTC_DATE_YEAR_Pos) & RTC_DATE_YEAR_Msk) |
             ((RTC_ToBcd(Format, RTC_DateStruct->Month) << RTC_DATE_MONTH_Pos) & RTC_DATE_MONTH_Msk) |
             ((RTC_ToBcd(Format, RTC_DateStruct->Day) << RTC_DATE_DAY_Pos) & RTC_DATE_DAY_Msk) |
             (((uint32_t)RTC_DateStruct->WeekDay << RTC_DATE_WEEK_Pos) & RTC_DATE_WEEK_Msk);

  LL_RTC_EnableCalendarWrite(RTCx);
  WRITE_REG(RTCx->DATE, expected);
  LL_RTC_DisableCalendarWrite(RTCx);

  LL_RTC_LatchCalendar(RTCx);
  if ((READ_REG(RTCx->DATE) & RTC_DATE_WRITABLE_MASK) != expected)
  {
    return ERROR;
  }

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_RTC_DateTypeDef field to a default value.
  * @note   Saturday 1 January 2000, which is the reset value of RTC_DATE.
  *         The fields are BCD, so pass
  *         @ref LL_RTC_FORMAT_BCD to @ref LL_RTC_DATE_Init() if the structure
  *         is used as it comes out of here.
  * @param  RTC_DateStruct pointer to a @ref LL_RTC_DateTypeDef structure
  * @retval None
  */
void LL_RTC_DATE_StructInit(LL_RTC_DateTypeDef *RTC_DateStruct)
{
  RTC_DateStruct->Century = LL_RTC_CENTURY_2000S;
  RTC_DateStruct->Year    = 0x00U;
  RTC_DateStruct->Month   = (uint8_t)LL_RTC_MONTH_JANUARY;
  RTC_DateStruct->Day     = 0x01U;
  RTC_DateStruct->WeekDay = (uint8_t)LL_RTC_WEEKDAY_SATURDAY;
}

/**
  * @brief  Configure alarm 1 from RTC_AlarmStruct.
  * @note   Steps 5 and 7 of the manual's alarm procedure, with one addition: ALM1_EN is
  *         cleared before RTC_ALM1TIME and RTC_ALM1DATE are written. The
  *         manual places no such requirement - the relevant sections of the manual list the
  *         three registers as plain R/W - but a half-written alarm can match
  *         while it is being written, and there is no flag anywhere that
  *         reports whether an alarm write was taken.
  * @note   The alarm is left disabled. Enable it with
  *         @ref LL_RTC_ALM1_Enable() once the interrupt is set up, which is
  *         the order of the manual's alarm procedure.
  * @note   Conditions is a set of *enables*, not a mask: a bit set means the
  *         field is compared. Passing 0 leaves an alarm
  *         that never fires however many times ALM1_EN is set afterwards, so
  *         that case is refused here.
  * @note   The alarm hour is read in the alarm's own format bit, not the
  *         calendar's. Keep AlarmTime.HourFormat equal to
  *         the calendar's hour format unless a mismatch is really wanted.
  * @note   AlarmDate.Century is ignored: RTC_ALM1DATE has no century bit.
  * @param  RTCx RTC instance
  * @param  Format This parameter can be one of the following values:
  *         @arg @ref LL_RTC_FORMAT_BIN
  *         @arg @ref LL_RTC_FORMAT_BCD
  * @param  RTC_AlarmStruct pointer to a @ref LL_RTC_AlarmTypeDef structure
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: the three alarm registers hold what was asked for and
  *            the alarm is ready to be enabled
  *          - ERROR: Conditions is empty, so the alarm could never fire, or
  *            the registers did not read back
  */
ErrorStatus LL_RTC_ALM1_Init(RTC_TypeDef *RTCx, uint32_t Format, const LL_RTC_AlarmTypeDef *RTC_AlarmStruct)
{
  uint32_t timereg;
  uint32_t datereg;

  /* Check the parameters */
  assert_param(IS_LL_RTC_ALL_INSTANCE(RTCx));
  assert_param(IS_LL_RTC_FORMAT(Format));
  assert_param(IS_LL_RTC_HOURFORMAT(RTC_AlarmStruct->AlarmTime.HourFormat));
  assert_param(IS_LL_RTC_HOURPERIOD(RTC_AlarmStruct->AlarmTime.HourPeriod));
  assert_param(IS_LL_RTC_HOUR(Format, RTC_AlarmStruct->AlarmTime.Hours));
  assert_param(IS_LL_RTC_MINUTE(Format, RTC_AlarmStruct->AlarmTime.Minutes));
  assert_param(IS_LL_RTC_SECOND(Format, RTC_AlarmStruct->AlarmTime.Seconds));
  assert_param(IS_LL_RTC_CENTISEC(Format, RTC_AlarmStruct->AlarmTime.CentiSeconds));
  assert_param(IS_LL_RTC_YEAR(Format, RTC_AlarmStruct->AlarmDate.Year));
  assert_param(IS_LL_RTC_MONTH(Format, RTC_AlarmStruct->AlarmDate.Month));
  assert_param(IS_LL_RTC_DAY(Format, RTC_AlarmStruct->AlarmDate.Day));
  assert_param(IS_LL_RTC_WEEKDAY(RTC_AlarmStruct->AlarmDate.WeekDay));
  assert_param(IS_LL_RTC_ALM1_CONDITIONS(RTC_AlarmStruct->Conditions));

  if ((RTC_AlarmStruct->Conditions & LL_RTC_ALM1_COND_ALL) == 0U)
  {
    return ERROR;
  }

  timereg = ((RTC_AlarmStruct->AlarmTime.HourFormat != 0UL) ? RTC_ALM1TIME_ALM1_HOUR12_24 : 0UL) |
            ((RTC_AlarmStruct->AlarmTime.HourPeriod != 0UL) ? RTC_ALM1TIME_ALM1_H20_PA : 0UL) |
            ((RTC_ToBcd(Format, RTC_AlarmStruct->AlarmTime.Hours) << RTC_ALM1TIME_ALM1_HOUR19_Pos)
             & RTC_ALM1TIME_ALM1_HOUR19_Msk) |
            ((RTC_ToBcd(Format, RTC_AlarmStruct->AlarmTime.Minutes) << RTC_ALM1TIME_ALM1_MINUTE_Pos)
             & RTC_ALM1TIME_ALM1_MINUTE_Msk) |
            ((RTC_ToBcd(Format, RTC_AlarmStruct->AlarmTime.Seconds) << RTC_ALM1TIME_ALM1_SECOND_Pos)
             & RTC_ALM1TIME_ALM1_SECOND_Msk) |
            ((RTC_ToBcd(Format, RTC_AlarmStruct->AlarmTime.CentiSeconds) << RTC_ALM1TIME_ALM1_CENTISEC_Pos)
             & RTC_ALM1TIME_ALM1_CENTISEC_Msk);

  datereg = ((RTC_ToBcd(Format, RTC_AlarmStruct->AlarmDate.Year) << RTC_ALM1DATE_ALM1_YEAR_Pos)
             & RTC_ALM1DATE_ALM1_YEAR_Msk) |
            ((RTC_ToBcd(Format, RTC_AlarmStruct->AlarmDate.Month) << RTC_ALM1DATE_ALM1_MONTH_Pos)
             & RTC_ALM1DATE_ALM1_MONTH_Msk) |
            ((RTC_ToBcd(Format, RTC_AlarmStruct->AlarmDate.Day) << RTC_ALM1DATE_ALM1_DAY_Pos)
             & RTC_ALM1DATE_ALM1_DAY_Msk) |
            (((uint32_t)RTC_AlarmStruct->AlarmDate.WeekDay << RTC_ALM1DATE_ALM1_WEEK_Pos)
             & RTC_ALM1DATE_ALM1_WEEK_Msk);

  /* Nothing can match while the whole of RTC_ALM1EN is zero */
  WRITE_REG(RTCx->ALM1EN, RTC_ALM1EN_RESET_VALUE);

  WRITE_REG(RTCx->ALM1TIME, timereg);
  WRITE_REG(RTCx->ALM1DATE, datereg);

  /* Conditions only; ALM1_EN stays clear for the caller to set */
  WRITE_REG(RTCx->ALM1EN, RTC_AlarmStruct->Conditions & LL_RTC_ALM1_COND_ALL);

  /* Read back, because nothing else reports whether the writes landed */
  if ((READ_REG(RTCx->ALM1TIME) != timereg) ||
      (READ_REG(RTCx->ALM1DATE) != datereg) ||
      (LL_RTC_ALM1_GetConditions(RTCx) != (RTC_AlarmStruct->Conditions & LL_RTC_ALM1_COND_ALL)))
  {
    return ERROR;
  }

  return SUCCESS;
}

/**
  * @brief  Set each @ref LL_RTC_AlarmTypeDef field to a default value.
  * @note   Midnight every day in 24 hour format: the time fields are zero,
  *         the date fields are 1 January year 00 and Conditions is
  *         @ref LL_RTC_ALM1_COND_EVERY_DAY, so the date is not compared. That
  *         is not the reset state of the alarm registers, which is all zeros
  *         and therefore an alarm with no condition at all - one that can
  *         never fire.
  * @param  RTC_AlarmStruct pointer to a @ref LL_RTC_AlarmTypeDef structure
  * @retval None
  */
void LL_RTC_ALM1_StructInit(LL_RTC_AlarmTypeDef *RTC_AlarmStruct)
{
  LL_RTC_TIME_StructInit(&RTC_AlarmStruct->AlarmTime);
  LL_RTC_DATE_StructInit(&RTC_AlarmStruct->AlarmDate);
  RTC_AlarmStruct->Conditions = LL_RTC_ALM1_COND_EVERY_DAY;
}

/**
  * @brief  Read the whole calendar into a time and a date structure.
  * @note   One latch covers both structures, so the time and the date always
  *         describe the same instant - the read sequence of
  *         the manual done once.
  * @note   HourFormat is filled in from RTC_TIME.HOUR12_24 so that the caller
  *         can tell what the hour and H20_PA mean without reading the
  *         register again.
  * @note   CentiSeconds comes out of the read-only CENTISEC field, which
  *         steps every 326 to 329 low speed clock periods.
  * @param  RTCx RTC instance
  * @param  Format This parameter can be one of the following values:
  *         @arg @ref LL_RTC_FORMAT_BIN
  *         @arg @ref LL_RTC_FORMAT_BCD
  * @param  RTC_TimeStruct pointer to the @ref LL_RTC_TimeTypeDef to fill
  * @param  RTC_DateStruct pointer to the @ref LL_RTC_DateTypeDef to fill
  * @retval None
  */
void LL_RTC_GetDateTime(RTC_TypeDef *RTCx, uint32_t Format,
                        LL_RTC_TimeTypeDef *RTC_TimeStruct, LL_RTC_DateTypeDef *RTC_DateStruct)
{
  uint32_t timereg;
  uint32_t datereg;

  /* Check the parameters */
  assert_param(IS_LL_RTC_ALL_INSTANCE(RTCx));
  assert_param(IS_LL_RTC_FORMAT(Format));

  LL_RTC_GetCalendar(RTCx, &timereg, &datereg);

  RTC_TimeStruct->HourFormat   = timereg & RTC_TIME_HOUR12_24;
  RTC_TimeStruct->HourPeriod   = timereg & RTC_TIME_H20_PA;
  RTC_TimeStruct->Hours        = (uint8_t)((timereg & RTC_TIME_HOUR19_Msk) >> RTC_TIME_HOUR19_Pos);
  RTC_TimeStruct->Minutes      = (uint8_t)((timereg & RTC_TIME_MINUTE_Msk) >> RTC_TIME_MINUTE_Pos);
  RTC_TimeStruct->Seconds      = (uint8_t)((timereg & RTC_TIME_SECOND_Msk) >> RTC_TIME_SECOND_Pos);
  RTC_TimeStruct->CentiSeconds = (uint8_t)((timereg & RTC_TIME_CENTISEC_Msk) >> RTC_TIME_CENTISEC_Pos);

  RTC_DateStruct->Century = datereg & RTC_DATE_CENTURY;
  RTC_DateStruct->Year    = (uint8_t)((datereg & RTC_DATE_YEAR_Msk) >> RTC_DATE_YEAR_Pos);
  RTC_DateStruct->Month   = (uint8_t)((datereg & RTC_DATE_MONTH_Msk) >> RTC_DATE_MONTH_Pos);
  RTC_DateStruct->Day     = (uint8_t)((datereg & RTC_DATE_DAY_Msk) >> RTC_DATE_DAY_Pos);
  /* WEEK is binary in the register, so it is never converted */
  RTC_DateStruct->WeekDay = (uint8_t)((datereg & RTC_DATE_WEEK_Msk) >> RTC_DATE_WEEK_Pos);

  if (Format == LL_RTC_FORMAT_BIN)
  {
    RTC_TimeStruct->Hours        = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_TimeStruct->Hours);
    RTC_TimeStruct->Minutes      = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_TimeStruct->Minutes);
    RTC_TimeStruct->Seconds      = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_TimeStruct->Seconds);
    RTC_TimeStruct->CentiSeconds = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_TimeStruct->CentiSeconds);
    RTC_DateStruct->Year         = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_DateStruct->Year);
    RTC_DateStruct->Month        = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_DateStruct->Month);
    RTC_DateStruct->Day          = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_DateStruct->Day);
  }
}

/**
  * @brief  Read one of the three tamper time stamps into two structures.
  * @note   The stamp registers are read-only and static, so no RTC_ACCESS
  *         latch is involved.
  * @note   The stamps are narrower than the calendar. There is no
  *         centisecond, no week counter and no century, so CentiSeconds,
  *         WeekDay and Century are set to zero rather than read from reserved
  *         bits. The vendor HAL reads them out of those reserved bits and
  *         always gets zero anyway.
  * @note   The stamp carries no format bit either: HourFormat is filled in
  *         from the *current* RTC_TIME.HOUR12_24, because that is what the
  *         hour in the stamp is expressed in. Changing the calendar's hour
  *         format after an event reinterprets the stamp.
  * @param  RTCx RTC instance
  * @param  TimeStamp This parameter can be one of the following values:
  *         @arg @ref LL_RTC_TAMPER_TIMESTAMP_1
  *         @arg @ref LL_RTC_TAMPER_TIMESTAMP_2
  *         @arg @ref LL_RTC_TAMPER_TIMESTAMP_3
  * @param  Format This parameter can be one of the following values:
  *         @arg @ref LL_RTC_FORMAT_BIN
  *         @arg @ref LL_RTC_FORMAT_BCD
  * @param  RTC_TimeStruct pointer to the @ref LL_RTC_TimeTypeDef to fill
  * @param  RTC_DateStruct pointer to the @ref LL_RTC_DateTypeDef to fill
  * @retval None
  */
void LL_RTC_TAMP_GetTimeStamp(const RTC_TypeDef *RTCx, uint32_t TimeStamp, uint32_t Format,
                              LL_RTC_TimeTypeDef *RTC_TimeStruct, LL_RTC_DateTypeDef *RTC_DateStruct)
{
  uint32_t timereg;
  uint32_t datereg;

  /* Check the parameters */
  assert_param(IS_LL_RTC_ALL_INSTANCE(RTCx));
  assert_param(IS_LL_RTC_TIMESTAMP(TimeStamp));
  assert_param(IS_LL_RTC_FORMAT(Format));

  timereg = LL_RTC_TAMP_GetTimeStampTime(RTCx, TimeStamp);
  datereg = LL_RTC_TAMP_GetTimeStampDate(RTCx, TimeStamp);

  /* The stamp has no format bit of its own; the live calendar decides */
  RTC_TimeStruct->HourFormat   = LL_RTC_TIME_GetHourFormat(RTCx);
  RTC_TimeStruct->HourPeriod   = timereg & RTC_TIME_H20_PA;
  RTC_TimeStruct->Hours        = (uint8_t)((timereg & RTC_TIME_HOUR19_Msk) >> RTC_TIME_HOUR19_Pos);
  RTC_TimeStruct->Minutes      = (uint8_t)((timereg & RTC_TIME_MINUTE_Msk) >> RTC_TIME_MINUTE_Pos);
  RTC_TimeStruct->Seconds      = (uint8_t)((timereg & RTC_TIME_SECOND_Msk) >> RTC_TIME_SECOND_Pos);
  /* Bits 7:0 of RTC_TAMPxTIME are reserved: there is no centisecond stamp */
  RTC_TimeStruct->CentiSeconds = 0U;

  /* Bits 31:30 and 7:0 of RTC_TAMPxDATE are reserved: no century, no week */
  RTC_DateStruct->Century = 0U;
  RTC_DateStruct->Year    = (uint8_t)((datereg & RTC_DATE_YEAR_Msk) >> RTC_DATE_YEAR_Pos);
  RTC_DateStruct->Month   = (uint8_t)((datereg & RTC_DATE_MONTH_Msk) >> RTC_DATE_MONTH_Pos);
  RTC_DateStruct->Day     = (uint8_t)((datereg & RTC_DATE_DAY_Msk) >> RTC_DATE_DAY_Pos);
  RTC_DateStruct->WeekDay = 0U;

  if (Format == LL_RTC_FORMAT_BIN)
  {
    RTC_TimeStruct->Hours   = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_TimeStruct->Hours);
    RTC_TimeStruct->Minutes = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_TimeStruct->Minutes);
    RTC_TimeStruct->Seconds = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_TimeStruct->Seconds);
    RTC_DateStruct->Year    = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_DateStruct->Year);
    RTC_DateStruct->Month   = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_DateStruct->Month);
    RTC_DateStruct->Day     = (uint8_t)__LL_RTC_CONVERT_BCD2BIN(RTC_DateStruct->Day);
  }
}

/**
  * @brief  TRIM_VALUE field that corrects a measured frequency error.
  * @note   TRIM_VALUE periods are added to one second of every trim period,
  *         and a positive TRIM_VALUE makes that second longer, i.e. slows the
  *         calendar down (measured on the board, 2026-10-16: +100 in the 6 s
  *         mode adds 6.2 ms to 12 s, -100 removes 6.2 ms). So the number of
  *         periods is -TargetPpb x 32768 x seconds(TrimMode) / 1e9, rounded
  *         to nearest. TargetPpb is the rate change to apply, so a calendar
  *         that runs 20 ppm slow wants +20000 ppb, which gives a negative
  *         TRIM_VALUE.
  * @note   An earlier draft returned +TargetPpb x ... periods, i.e. the
  *         opposite sign, which doubled the error it was meant to correct.
  * @note   The step size therefore depends on the mode: about 508 ppb in the
  *         60 s mode, 1017 in the 30 s mode, 2035 in the 15 s mode and 5086
  *         in the 6 s mode. A correction that does not fit in
  *         @ref LL_RTC_TRIM_VALUE_MIN .. @ref LL_RTC_TRIM_VALUE_MAX is
  *         clamped; check the result with @ref LL_RTC_CalcTrimPpb() and move
  *         to a longer trim period if the clamp bit.
  * @note   The 32768 is the nominal terminal count the manual gives, not
  *         the measured clock: the trim moves that count, so it is the right
  *         number whatever LL_RCM_GetLSClockFreq() reports. On a source that
  *         is not a 32.768 kHz crystal the whole mechanism is out of range
  *         anyway.
  * @param  TargetPpb Correction to apply in parts per billion, positive to
  *         make the clock run faster
  * @param  TrimMode A value of @ref RTC_LL_EC_TRIM_MODE
  * @retval TRIM_VALUE field, 0x00 .. 0xFF two's complement, for
  *         @ref LL_RTC_SetTrimValue()
  */
uint32_t LL_RTC_CalcTrimValue(int32_t TargetPpb, uint32_t TrimMode)
{
  int64_t periods;
  int64_t scale;
  int64_t half;

  /* Check the parameters */
  assert_param(IS_LL_RTC_TRIM_MODE(TrimMode));

  scale = (int64_t)RTC_LSCLK_PERIODS_PER_SECOND * (int64_t)RTC_TrimPeriodSeconds(TrimMode);
  half  = ((int64_t)RTC_PPB_PER_PPM * (int64_t)RTC_PPB_PER_PPM * (int64_t)RTC_PPB_PER_PPM) / 2;

  /* A positive TRIM_VALUE lengthens the second (slows the calendar), so the
     periods have the opposite sign of the wanted rate change.
     Round to nearest, away from zero, without floating point */
  if (TargetPpb >= 0)
  {
    periods = -((((int64_t)TargetPpb * scale) + half) /
                ((int64_t)RTC_PPB_PER_PPM * (int64_t)RTC_PPB_PER_PPM * (int64_t)RTC_PPB_PER_PPM));
  }
  else
  {
    periods = -((((int64_t)TargetPpb * scale) - half) /
                ((int64_t)RTC_PPB_PER_PPM * (int64_t)RTC_PPB_PER_PPM * (int64_t)RTC_PPB_PER_PPM));
  }

  if (periods > (int64_t)LL_RTC_TRIM_VALUE_MAX)
  {
    periods = (int64_t)LL_RTC_TRIM_VALUE_MAX;
  }
  if (periods < (int64_t)LL_RTC_TRIM_VALUE_MIN)
  {
    periods = (int64_t)LL_RTC_TRIM_VALUE_MIN;
  }

  return __LL_RTC_TRIM_FROM_SIGNED((int32_t)periods);
}

/**
  * @brief  Frequency correction that a TRIM_VALUE field is worth.
  * @note   The inverse of @ref LL_RTC_CalcTrimValue(), and the way to see
  *         what its rounding or clamping cost. The magnitude matches the ppm
  *         column of the manual's trim tables to within the rounding of
  *         those tables: -128 is 65.1 ppm in the 60 s mode, 130.2 ppm in the
  *         30 s mode and 651 ppm in the 6 s mode. The sign is the calendar
  *         rate (measured: a negative TRIM_VALUE speeds the calendar up), so
  *         -128 returns +65.1 ppm where the table prints -65.1; an earlier
  *         draft returned the table's sign.
  * @warning The manual's trim table for the 15 s mode does not agree with itself
  *         and this function follows the rest of the manual rather than that
  *         table. Its cycle-count column is right - 32768 x 14 + 32640 for a
  *         trim of -128, which is 128 periods out of 32768 x 15 - but its ppm
  *         column divides by 32768 x 16 instead, so every figure in it is a
  *         factor 15/16 too small: it prints -244.2 ppm where the numbers it
  *         prints beside it give -260.4 ppm, -122 where they give -130.2 and
  *         -1.9 where they give -2.0. The 15 s period is what
  *         the manual states for TRIM_MODE = 0x2 and what the other
  *         three tables are consistent with, so this driver uses 15. A design
  *         that calibrated against the printed ppm column of that table would
  *         be off by 6.7 %.
  * @param  TrimValue TRIM_VALUE field, as @ref LL_RTC_GetTrimValue() returns
  *         it
  * @param  TrimMode A value of @ref RTC_LL_EC_TRIM_MODE
  * @retval Rate change in parts per billion, positive when the calendar is
  *         made to run faster (negative TRIM_VALUE)
  */
int32_t LL_RTC_CalcTrimPpb(uint32_t TrimValue, uint32_t TrimMode)
{
  int64_t ppb;
  int64_t scale;

  /* Check the parameters */
  assert_param(IS_LL_RTC_TRIM_MODE(TrimMode));

  scale = (int64_t)RTC_LSCLK_PERIODS_PER_SECOND * (int64_t)RTC_TrimPeriodSeconds(TrimMode);

  /* Positive TRIM_VALUE = longer second = slower calendar */
  ppb = -(((int64_t)__LL_RTC_TRIM_TO_SIGNED(TrimValue) *
           (int64_t)RTC_PPB_PER_PPM * (int64_t)RTC_PPB_PER_PPM * (int64_t)RTC_PPB_PER_PPM) / scale);

  return (int32_t)ppb;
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

#endif /* defined (RTC) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
