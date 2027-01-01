/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_rtc.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of RTC LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL RTC driver drives the single real-time clock of the UM324xF, the
    RTC block of the battery backup unit (BBU) at 0x40B00000:
      (+) BCD calendar: centisecond, second, minute, hour (12 or 24 hour
          format), week day, day, month, year and century (RTC_TIME,
          RTC_DATE)
      (+) The RTC_ACCESS write window and read window that every access to
          RTC_TIME / RTC_DATE has to be wrapped in
      (+) Alarm 1: a full calendar match down to the centisecond, with one
          condition bit per calendar field (RTC_ALM1TIME, RTC_ALM1DATE,
          RTC_ALM1EN)
      (+) Alarm 2: the periodic source, from 1/128 s to 1 minute
          (RTC_ALM2SETTING)
      (+) Oscillator trim and the trim validation output (RTC_TRIM)
      (+) Tamper detector on TAMPER_IN with edge or debounced level
          detection, a 6-bit event counter and three time / date stamps of
          the three most recent events (RTC_TAMPCTRL, RTC_TAMPCNT,
          RTC_TAMP1..3TIME / DATE)
      (+) 20 words (80 bytes) of backup registers (RTC_BKREG0..19)
      (+) Counter increment test register (RTC_TEST)
      (+) Three interrupts with raw status, masked status and clear
          (RTC_INTEN, RTC_INTRAW, RTC_INTSTA, RTC_INTCLR)
      (+) Init / DeInit / StructInit, the binary / BCD calendar structures and
          the trim arithmetic (USE_FULL_LL_DRIVER)

    [..]
    What this RTC does NOT have. This peripheral is a BBU calendar, not the
    prescaler-and-init-mode RTC of other families, and code ported from one of
    those will look for registers that are simply not here. The manual
    lists every register the block has, and there is:
      (+) no write-protection key register. RTC_TIME, RTC_DATE and every other
          RTC register are plain R/W once the block is clocked. The only key
          in the path is PMU_CPR (0xABCD / 0x459E, LL_PMU_Unlock() /
          LL_PMU_Lock() of um324xf_ll_pmu.h) and it protects the *PMU*
          registers that clock the RTC, release its reset and select the VBAT
          supply - it does not protect one bit of the RTC
          itself.
      (+) no initialisation mode, no INITF / INITS / RSF status register and
          no "wait for synchronisation" flag. The equivalent - and the single
          most common way to end up with a dead calendar - is the RTC_ACCESS
          window described below.
      (+) no asynchronous / synchronous prescalers. 1 Hz is derived by a fixed
          terminal count of 32768 low speed clock periods, which the trim
          register moves by -128..+127. Nothing selects
          a divider, so a 32.768 kHz source is mandatory for a correct
          calendar.
      (+) no subsecond register and no alarm subsecond mask. The finest
          calendar unit is the centisecond, and alarm 1 matches it with one
          condition bit like any other field.
      (+) no wake-up timer with its own counter and prescaler. Alarm 2 is the
          periodic source (1/128 s .. 1 minute).
      (+) no general-purpose timestamp on a pin. The only time stamps are the
          three tamper stamps.
      (+) no reference clock detection.
      (+) no shadow-register bypass bit and no RSF flag. The shadow registers
          cannot be bypassed; they are steered by RDSTA / RDSTP instead.
      (+) no alarm output pin and no output polarity bit. The only RTC output
          is VLD_ON_O, the trim validation pulse, on PC5 alternate function 0;
          its length is VLD_MODE and its polarity
          is fixed active high.

    [..]
    Configuration order:
      (#) Clock and reset, all inside the PMU key sequence:
          LL_PMU_Unlock(), LL_PMU_EnableClock(LL_PMU_PERIPH_RTC),
          LL_PMU_ReleaseReset(LL_PMU_PERIPH_RTC),
          LL_PMU_EnableBatteryPresent(), LL_PMU_Lock()
          (um324xf_ll_bus.h / um324xf_ll_pmu.h).
      (#) Make sure the low speed clock runs: LL_PMU_XTL_Enable() or
          LL_PMU_RCL_Enable() and LL_PMU_SetLSClockSource() of
          um324xf_ll_pmu.h. LL_RCM_GetLSClockFreq() of um324xf_ll_rcm.h
          returns the resulting frequency; only 32768 Hz keeps the calendar
          honest (see "no prescalers" above).
      (#) LL_RTC_Init() - hour format and trim - or the unitary setters.
      (#) LL_RTC_TIME_Init() and LL_RTC_DATE_Init(), or
          LL_RTC_SetCalendar(): both wrap the write in the RTC_ACCESS write
          window.
      (#) Alarms: LL_RTC_ALM1_Init() then LL_RTC_ALM1_Enable(), and / or
          LL_RTC_ALM2_SetPeriod() then LL_RTC_ALM2_Enable().
      (#) Tamper: LL_RTC_TAMP_Config(), LL_RTC_TAMP_ClearCounter(),
          LL_RTC_EnableIT_TAMP(), LL_RTC_TAMP_Enable() - in that order.
      (#) Read the calendar with LL_RTC_GetCalendar() or
          LL_RTC_GetDateTime(), never with a bare register read.

    [..]
    The RTC_ACCESS windows.
    RTC_ACCESS is a write-only register of four independent write-1 strobes.
    This is the sequence to get right; everything else on this peripheral is
    ordinary.
      (+) Writing the calendar. WRSTA (bit 2, LL_RTC_EnableCalendarWrite())
          freezes every counter, the CENTISEC counter included, so that a
          carry cannot land between the RTC_TIME write and the RTC_DATE
          write. Write RTC_TIME and RTC_DATE. WRSTP (bit 3,
          LL_RTC_DisableCalendarWrite()) starts the counters again, and
          step 2 of the manual's calendar write sequence asks for the writes in between to be as
          short as possible, because the clock is stopped for the whole
          window. A write to RTC_TIME or RTC_DATE outside the window is not
          protected against a carry. LL_RTC_SetCalendar(),
          LL_RTC_TIME_Init() and LL_RTC_DATE_Init() do the whole window.
      (+) Reading the calendar. The shadow registers are what RTC_TIME and
          RTC_DATE read back, and RDSTA / RDSTP decide when the shadows are
          loaded. Measured on the board (2026-10-16), not what the bit names
          suggest:
          (++) RDSTA after RDSTP loads the shadows once with the live
               counters; they then hold that value (no change over 1.2 s).
               They do not follow the counters after RDSTA.
          (++) A second RDSTA without RDSTP in between does not load them
               again, and RDSTP alone does not load them.
          (++) So a load needs an RDSTP -> RDSTA transition. RDSTA, RDSTP,
               read (the manual's calendar read flow, steps 5, 6 and 7, and
               LL_RTC_LatchCalendar() / LL_RTC_GetCalendar()), RDSTA, read,
               RDSTP (the manual's prose order) and RDSTP, RDSTA, read (the
               vendor HAL order) all read one snapshot, and all three leave
               the next RDSTA able to load again.
      (+) What does go wrong in the vendor HAL is that HAL_RTC_GetTime() and
          HAL_RTC_GetDate() each run their own sequence, so a HAL caller's
          date can come from a different snapshot than the time (a carry at
          midnight between the two calls). Read both words from one latch.
      (+) There is no ordering rule between RTC_TIME and RTC_DATE inside one
          latch: the shadows hold both and are frozen, so either order is
          safe as long as one latch covers both. That is the difference from
          the parts where reading the time locks the date until the date is
          read.
      (+) RTC register accesses are slow. The note under the manual's
          register table gives two low speed clock periods per access;
          measured on the board (2026-10-16, DWT at 288 MHz) a write takes
          two periods (61 us at 32768 Hz) and a read three (91.5 us), on
          RTC_TIME, RTC_BKREGx and the PMU registers alike, and with RCL the
          same counts of the slower clock. The two strobes and two reads of
          a calendar read are about 306 us of stalled APB.
          Nothing has to be waited for beyond that - there is no
          synchronisation flag - but a calendar read is not cheap and should
          not sit in an interrupt handler.

    [..]
    UM324xF specifics - read these before using the driver:
      (+) The calendar is BCD, every field of it except three: WEEK is plain
          binary 0..6 (7 reads as 0), CENTURY is a single
          bit, and TRIM_VALUE is an 8-bit two's complement number. Everything
          else - CENTISEC, SECOND, MINUTE, HOUR19, DAY, MONTH, YEAR and their
          alarm and tamper-stamp copies - is BCD and needs
          @ref __LL_RTC_CONVERT_BIN2BCD() / @ref __LL_RTC_CONVERT_BCD2BIN().
          The plain number 25 written to MINUTE is read back as the
          minute 19.
      (+) An invalid calendar write is silently dropped. Note 2 of the
          RTC_TIME and of the RTC_DATE register description: a value that is not a legal time, or a
          day / month pair that does not exist, is ignored, and the field
          keeps its old contents. HOUR, MINUTE and SECOND are judged
          separately, so a bad hour does not stop a good minute from landing.
          Nothing reports the drop; the only way to know a calendar write was
          accepted is to latch and read it back, which is what
          @ref LL_RTC_TIME_Init() and @ref LL_RTC_DATE_Init() do before
          returning SUCCESS.
          Measured on the board (2026-10-16): hour 0x25, H20_PA = 1 with
          HOUR19 = 5, minute 0x60 and second 0x5A are each dropped while the
          other fields of the same write land; 2026-02-30, 2026-04-31 and
          month 0x13 drop the whole RTC_DATE write. The check is not
          complete: 29 February of a non-leap year (2026-02-29) and day 0
          are accepted, so range-check the date before writing it.
      (+) HOUR is two fields. H20_PA (1 bit) sits above HOUR19 (5 bits, BCD)
          and its meaning depends on the format.
          In 24 hour format H20_PA is the "20 or more hours" bit, so
          23:00 is H20_PA = 1, HOUR19 = 3. In 12 hour format H20_PA is AM /
          PM and midnight is 12 AM, not 0 - HOUR19 = 0 is not a legal 12 hour
          value at all. RTC_TIME resets to 0x00000000, that is 12 hour format
          with an illegal hour of 0; a design that leaves the format at its
          reset value has to write a legal hour before the calendar means
          anything.
          A write that changes HOUR12_24 while carrying an illegal hour keeps
          the old hour converted to the new format (measured: 21:30 in 24
          hour format written with 0x00000000 reads 0x29000000, 9 PM 00:00;
          10:20 written as 12 hour format hour 0 reads 10 AM).
      (+) RTC_TIME.CENTISEC is listed read-only in the register table of
          the manual, but the description of RTC_ACCESS.WRSTA says the
          CENTISEC counter "holds the value written to it" until WRSTP.
          Measured on the board (2026-10-16), the RTC_ACCESS description is
          right: CENTISEC written 0x50 inside the window reads back 0x50 and
          the next second comes 0.5 s later. Any WRSTA ... WRSTP window
          restarts the second: written 0 (what @ref LL_RTC_TIME_Config()
          writes), the first carry comes exactly 1 s after WRSTP; with
          nothing written, the counters stay frozen for the whole window
          (2.5 s lost, CENTISEC back to 00). The driver keeps the field at 0
          and has no LL_RTC_TIME_SetCentiSecond(). The alarm 1 copy
          ALM1_CENTISEC is R/W and has a setter (an alarm on second 05 and
          centisecond 50 fired 0.5 s after the 04 -> 05 carry).
      (+) CENTURY counts backwards from its name: 1 means the 2000s and 0
          means the 2100s to 2300s, it resets to 1, and once it has fallen to
          0 it stops following YEAR. Leap years are right
          from 2000 to 2399: with CENTURY = 1, year 00 is a leap year; with
          CENTURY = 0 it is not.
      (+) RTC_DATE does not reset to zero. Its reset value is 0x80010106 -
          CENTURY = 1, YEAR = 0x00, MONTH = 0x01, DAY = 0x01, WEEK = 6, that
          is Saturday 1 January 2000. @ref LL_RTC_DeInit()
          writes that number, not zero: a zeroed RTC_DATE would be day 0 of
          month 0 (day 0 alone is accepted by the hardware, see above).
      (+) RTC_TAMPCTRL does not reset to zero either: 0x00000030, that is
          TAMP_DBNC = 3, the 6 ms debounce.
      (+) The WEEK counter is whatever the user says it is. The hardware increments it with DAY and wraps 6 to 0, but
          the mapping from a WEEK value to a real weekday is not defined by
          the hardware. @ref RTC_LL_EC_WEEKDAY names 0 = Sunday because the
          manual's own example does, not because the silicon knows.
      (+) Alarm 1 masking is inverted with respect to the usual convention.
          Each bit of RTC_ALM1EN[7:0] is a condition *enable*: 1 means the
          field has to match, 0 means the field is ignored.
          So RTC_ALM1EN[7:0] = 0 is not "match
          everything" but "match nothing" - with all eight bits clear the
          alarm is disabled whatever ALM1_EN says. A
          daily alarm is conditions HOUR | MIN | SEC, not a mask of the other
          fields.
      (+) Alarm 1 also needs its own hour format. ALM1_HOUR12_24
          (RTC_ALM1TIME bit 31) is a separate bit from RTC_TIME.HOUR12_24,
          and the alarm hour is interpreted in the alarm's own format.
          Setting the calendar to 24 hour format and
          leaving the alarm at its reset value compares a 24 hour hour
          against a 12 hour one.
      (+) The alarm does not have to be disabled to be written and there is
          no "write accepted" flag for it: the relevant sections of the manual list
          ALM1TIME, ALM1DATE and ALM1EN as plain R/W with no restriction, and
          the manual's alarm configuration flow writes them before setting ALM1_EN. Writing them while the
          alarm is enabled is still a bad idea, because a half-written alarm
          can match; @ref LL_RTC_ALM1_Init() therefore clears ALM1_EN first,
          writes, and leaves re-enabling to the caller. Read the registers
          back if it matters - that is the only confirmation there is.
      (+) Alarm 2 period 0 means "no output", and every code above 9 means
          1 second, not "reserved". Enabling alarm 2 with
          ALM2_SETTING left at its reset value of 0 gives no interrupt at
          all, which looks exactly like a broken alarm.
      (+) RTC_TEST needs two writes. Note 1 of the manual's RTC_TEST description: TEST_EN
          (bit 31) has to already be 1 when an increment bit is written, and
          increment bits written in the same access that takes TEST_EN from 0
          to 1 are discarded. @ref LL_RTC_EnableTest() and
          @ref LL_RTC_IncrementCounter() are deliberately two calls. Any
          increment also bumps SECOND, once, however many increment bits were
          set in the access; and a DAY increment carries into WEEK while a
          MONTH increment does not (notes 2 and 4).
      (+) The tamper timestamps are narrower than RTC_TIME and RTC_DATE.
          RTC_TAMPxTIME has no CENTISEC - bits 7:0 are reserved - and
          RTC_TAMPxDATE has no WEEK and no CENTURY - bits 7:0 and 31:30 are
          reserved. The hour is in whatever
          format RTC_TIME.HOUR12_24 currently says, so changing the format
          after an event reinterprets the stamp. The vendor HAL reads a
          centisecond out of bits 7:0 and a weekday out of bits 2:0 of those
          registers (HAL_RTCEx_GetTimeStamp); both are reserved and both come
          back as zero.
      (+) The tamper stamps are not behind the RTC_ACCESS read window - they
          are static once written - so they are read directly.
      (+) TAMP_CNT saturates at 0x3F meaning "63 events or more", it is
          read-only, and the only way to clear it is the write-only strobe
          TAMP_CNT_CLR in RTC_TAMPCTRL.
      (+) TAMP_EDGE is a 3-bit field at bit 1, not a pair of edge bits, and
          codes 5, 6 and 7 disable the detector even while TAMP_EN is set.
          The debounce only applies to the two level
          modes; in the three edge modes TAMP_DBNC is ignored.
      (+) The interrupt status registers are split three ways and only the
          clear register is writable: RTC_INTRAW is the raw event,
          RTC_INTSTA is the same event after the RTC_INTEN mask, both
          read-only, and RTC_INTCLR is write-1-to-clear and write-only.
          A status bit stays set until it is
          cleared through RTC_INTCLR; clearing the enable does not clear it.
      (+) Backup registers are ordinary 32-bit R/W words with no key and no
          erase-on-tamper behaviour: the relevant sections of the manual describe 20
          plain words. A tamper event does *not* wipe them on this part.
      (+) @ref LL_RTC_DeInit() deliberately leaves RTC_BKREG0..19 alone. They
          are the one thing on the block whose whole purpose is to survive,
          and the vendor HAL makes the same choice.

    [..]
    What survives what. The RTC, the tamper detector and the backup registers
    are inside the BBU, which an automatic power switch feeds from VBAT when
    VIN goes away, and the BBU is an always-on domain.
      (+) Loss of the main supply: the calendar, the backup registers, the
          tamper counter, the tamper stamps and every configuration register
          of the block keep their contents and the calendar keeps counting,
          provided VBAT is connected and PMU_SASR.BAT_SEL is set -
          LL_PMU_EnableBatteryPresent() of um324xf_ll_pmu.h. Step 5 of the manual's backup register example is the manual's own statement of this: write the backup
          registers, power VDDH down and up again, read the same values back.
          That same step is the evidence that the RTC controller reset
          released in step 3 of the manual's RTC initialisation flow does not wipe the BBU contents, since a
          power cycle necessarily re-asserts it.
      (+) A deliberate peripheral reset does clear the block:
          LL_PMU_ForceReset(LL_PMU_PERIPH_RTC) of um324xf_ll_bus.h drives
          PMU_FRCR[6]. Step 3 of the manual's RTC initialisation flow releases it before first use.
      (+) Stop, Standby and DeepStandby: the calendar keeps counting and the
          alarms keep firing. The RTC is not one of the blocks that
          LL_PMU_EnableBackupSRAMPowerDown() switches off (that bit covers
          BKSRAM, IWDT, LPUART and LPTIM1/2). Both RTC interrupts can wake
          the part, through LL_PMU_EnableWakeUpSource() with
          LL_PMU_WAKEUP_EVENT_RTC_ALARM or LL_PMU_WAKEUP_EVENT_RTC_TAMPER.
          There is nothing to re-synchronise on
          wake-up; the next LL_RTC_GetCalendar() latches a fresh snapshot
          like any other.
      (+) In battery backup mode the logic supply is off, so tamper events
          are still detected, counted and stamped but the interrupt request
          is ignored. Read TAMP_CNT and the stamps after
          the main supply comes back.
      (+) What does *not* survive: nothing in this block is lost across a
          core reset by itself, but the PMU clock enable PMU_FCCR[6] is, so
          the RTC registers are unreachable until step 1 of the
          configuration order is redone. The calendar does not stop while
          that is true.

    [..]
    Where the vendor HAL disagrees with the manual. The manual wins in every
    case below; these are listed so that code ported from the HAL is not
    trusted blindly.
      (+) HAL_RTC_GetTime() / HAL_RTC_GetDate() each run their own RDSTP,
          RDSTA sequence, so time and date come from two snapshots. The
          order itself loads the shadows correctly (see the RTC_ACCESS
          section above).
      (+) HAL_RTC_Init() read-modify-writes RTC_TIME to set the hour format
          with no RTC_ACCESS window around it, against the manual's RTC_TIME
          note 1. @ref LL_RTC_Init() opens the window.
      (+) HAL_RTC_SetDate() ORs RTC_DATE_CENTURY into every write, so a HAL
          caller can never leave the 2000s. CENTURY is R/W
          and @ref LL_RTC_DATE_SetCentury() writes either
          value.
      (+) HAL_RTCEx_SetTamper() and HAL_RTCEx_SetTamper_IT() write the
          trigger edge through the *debounce* mask:
          MODIFY_REG(TAMPCTRL, RTC_TAMPCTRL_TAMP_DBNC_Msk, TriggerEdge).
          The edge field is never written and the debounce the previous line
          just set is overwritten by the low bits of the edge code. Use
          @ref LL_RTC_TAMP_Config(), which writes TAMP_EDGE through
          RTC_TAMPCTRL_TAMP_EDGE_Msk and TAMP_DBNC through
          RTC_TAMPCTRL_TAMP_DBNC_Msk.
      (+) HAL_RTCEx_GetTimeStamp() reads a centisecond and a weekday out of
          reserved bits of the tamper stamp registers; both are always zero.
      (+) HAL_RTC_SetAlarm() writes RTC_ALM1EN from sAlarm->AlarmMask and
          then sets ALM1_EN, so a caller who puts the enable bit in the mask
          gets it, and one who does not relies on the second write. This
          driver keeps the eight condition bits (@ref LL_RTC_ALM1_SetConditions())
          and the ALM1_EN bit (@ref LL_RTC_ALM1_Enable()) apart.
      (+) HAL_RTC_SetAlarm() for alarm 2 writes the whole RTC_ALM2SETTING
          register from AlarmMask, which also clears ALM2_EN before the
          separate enable. @ref LL_RTC_ALM2_SetPeriod() touches only
          ALM2_SETTING.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_RTC_H
#define UM324XF_LL_RTC_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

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
/** @defgroup RTC_LL_Private_Constants RTC Private Constants
  * @{
  */

/**
  * @brief  Nominal number of low speed clock periods in one second.
  * @note   The trim register moves this terminal count by
  *         -128 .. +127 once every TRIM_MODE period. There is no prescaler to
  *         change it, so the RTC is only accurate on a 32768 Hz source.
  */
#define RTC_LSCLK_PERIODS_PER_SECOND       32768U

/**
  * @brief  Mask of the writable bits of RTC_TIME.
  * @note   Bits 30 and 23 and 15 are reserved and read zero; CENTISEC is
  *         listed read-only.
  */
#define RTC_TIME_WRITABLE_MASK             (RTC_TIME_HOUR12_24 | RTC_TIME_H20_PA | \
                                            RTC_TIME_HOUR19_Msk | RTC_TIME_MINUTE_Msk | \
                                            RTC_TIME_SECOND_Msk)

/**
  * @brief  Mask of the writable bits of RTC_DATE.
  */
#define RTC_DATE_WRITABLE_MASK             (RTC_DATE_CENTURY | RTC_DATE_YEAR_Msk | \
                                            RTC_DATE_MONTH_Msk | RTC_DATE_DAY_Msk | \
                                            RTC_DATE_WEEK_Msk)

/**
  * @}
  */

/* Private macros ------------------------------------------------------------*/
/** @defgroup RTC_LL_Private_Macros RTC Private Macros
  * @{
  */

/**
  * @brief  RTC_TAMPxTIME register of the time stamp @p __TS__ as an lvalue.
  * @note   @p __TS__ is a byte offset from the start of the register block, so
  *         that the three stamps can be reached without three copies of every
  *         getter. The manual puts them at 0x48, 0x40 and 0x38, newest
  *         first, which is why the offsets run downwards.
  */
#define __LL_RTC_TAMP_TIME_REG(__RTCx__, __TS__)                               \
  (*(const __IO uint32_t *)(const void *)((const uint8_t *)(const void *)(__RTCx__) + (__TS__)))

/**
  * @brief  RTC_TAMPxDATE register of the time stamp @p __TS__ as an lvalue.
  */
#define __LL_RTC_TAMP_DATE_REG(__RTCx__, __TS__)                               \
  (*(const __IO uint32_t *)(const void *)((const uint8_t *)(const void *)(__RTCx__) + (__TS__) + 4U))

/**
  * @}
  */

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup RTC_LL_ES_INIT RTC Exported Init structures
  * @{
  */

/**
  * @brief  LL RTC init structure definition
  * @note   This structure carries what is not part of the calendar itself:
  *         the hour format of RTC_TIME and the whole of RTC_TRIM. The
  *         calendar is set with @ref LL_RTC_TimeTypeDef and
  *         @ref LL_RTC_DateTypeDef.
  */
typedef struct
{
  uint32_t HourFormat;        /*!< Hour format of the calendar, RTC_TIME.HOUR12_24.
                                   This parameter can be a value of @ref RTC_LL_EC_HOURFORMAT.

                                   This field can be modified afterwards using unitary function @ref LL_RTC_TIME_SetHourFormat(). */

  uint32_t TrimEnable;        /*!< Whether the oscillator trim is applied.
                                   This parameter can be a value of @ref RTC_LL_EC_TRIM_ENABLE.

                                   This field can be modified afterwards using unitary functions @ref LL_RTC_EnableTrim() and @ref LL_RTC_DisableTrim(). */

  uint32_t TrimMode;          /*!< How often the trim is applied.
                                   This parameter can be a value of @ref RTC_LL_EC_TRIM_MODE.

                                   This field can be modified afterwards using unitary function @ref LL_RTC_SetTrimMode(). */

  uint32_t TrimValue;         /*!< Signed correction in low speed clock periods, as the 8-bit
                                   two's complement field TRIM_VALUE holds it. Build it from a
                                   signed number with @ref __LL_RTC_TRIM_FROM_SIGNED() or from a
                                   target error with @ref LL_RTC_CalcTrimValue().

                                   This field can be modified afterwards using unitary function @ref LL_RTC_SetTrimValue(). */

  uint32_t CalibOutputEnable; /*!< Whether the trim validation output VLD_ON_O pulses.
                                   This parameter can be a value of @ref RTC_LL_EC_CALIBOUTPUT_ENABLE.

                                   This field can be modified afterwards using unitary functions @ref LL_RTC_EnableCalibOutput() and @ref LL_RTC_DisableCalibOutput(). */

  uint32_t CalibOutputMode;   /*!< How long VLD_ON_O stays high.
                                   This parameter can be a value of @ref RTC_LL_EC_CALIBOUTPUT_MODE.

                                   This field can be modified afterwards using unitary function @ref LL_RTC_SetCalibOutputMode(). */
} LL_RTC_InitTypeDef;

/**
  * @brief  LL RTC time structure definition
  * @note   The same structure describes the calendar time (RTC_TIME), the
  *         alarm 1 time (RTC_ALM1TIME) and a tamper time stamp
  *         (RTC_TAMPxTIME). Fields that a given register does not have are
  *         ignored on the way in and set to zero on the way out: RTC_TIME has
  *         no writable CentiSeconds and a tamper stamp has neither
  *         CentiSeconds nor its own HourFormat.
  */
typedef struct
{
  uint32_t HourFormat;   /*!< Hour format this time is expressed in.
                              This parameter can be a value of @ref RTC_LL_EC_HOURFORMAT. */

  uint32_t HourPeriod;   /*!< H20_PA: AM / PM in 12 hour format, "20 hours or more" in 24 hour format.
                              This parameter can be a value of @ref RTC_LL_EC_HOURPERIOD. */

  uint8_t  Hours;        /*!< Hour, 0x00 .. 0x19 BCD in 24 hour format or 0x01 .. 0x12 BCD in
                              12 hour format, or 0 .. 19 / 1 .. 12 binary when the Format
                              argument is @ref LL_RTC_FORMAT_BIN. See the manual's hour format table. */

  uint8_t  Minutes;      /*!< Minute, 0x00 .. 0x59 BCD or 0 .. 59 binary. */

  uint8_t  Seconds;      /*!< Second, 0x00 .. 0x59 BCD or 0 .. 59 binary. */

  uint8_t  CentiSeconds; /*!< Hundredth of a second, 0x00 .. 0x99 BCD or 0 .. 99 binary.
                              Alarm 1 only: RTC_TIME.CENTISEC is read-only and a tamper
                              stamp has no centisecond at all. */
} LL_RTC_TimeTypeDef;

/**
  * @brief  LL RTC date structure definition
  * @note   As with @ref LL_RTC_TimeTypeDef, the alarm 1 date has no Century
  *         and a tamper date stamp has neither Century nor WeekDay.
  */
typedef struct
{
  uint32_t Century; /*!< Century bit, and note that 1 is the 2000s.
                         This parameter can be a value of @ref RTC_LL_EC_CENTURY. */

  uint8_t  Year;    /*!< Last two digits of the year, 0x00 .. 0x99 BCD or 0 .. 99 binary. */

  uint8_t  Month;   /*!< Month, 0x01 .. 0x12 BCD or 1 .. 12 binary.
                         This parameter can be a value of @ref RTC_LL_EC_MONTH. */

  uint8_t  Day;     /*!< Day of the month, 0x01 .. 0x31 BCD or 1 .. 31 binary. */

  uint8_t  WeekDay; /*!< Week counter, plain binary 0 .. 6 and never BCD.
                         This parameter can be a value of @ref RTC_LL_EC_WEEKDAY. */
} LL_RTC_DateTypeDef;

/**
  * @brief  LL RTC alarm 1 structure definition
  * @note   Conditions is what decides which of the other fields matter. A
  *         field whose condition bit is clear is not compared at all, so the
  *         value left in it is irrelevant.
  */
typedef struct
{
  LL_RTC_TimeTypeDef AlarmTime; /*!< Time the alarm matches, including its own hour format. */

  LL_RTC_DateTypeDef AlarmDate; /*!< Date the alarm matches. Its Century field is ignored:
                                     RTC_ALM1DATE has no century bit. */

  uint32_t Conditions;          /*!< Calendar fields that have to match, ORed together.
                                     This parameter can be a combination of @ref RTC_LL_EC_ALM1_CONDITION.

                                     This field can be modified afterwards using unitary function @ref LL_RTC_ALM1_SetConditions(). */
} LL_RTC_AlarmTypeDef;

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/* Exported constants --------------------------------------------------------*/
/** @defgroup RTC_LL_Exported_Constants RTC Exported Constants
  * @{
  */

/** @defgroup RTC_LL_EC_FORMAT Input / output number format
  * @note  Only the USE_FULL_LL_DRIVER functions take this; the unitary
  *        setters and getters always speak the register's own encoding, which
  *        is BCD for every calendar field except WEEK.
  * @{
  */
#define LL_RTC_FORMAT_BIN                  0x00000000U /*!< Plain binary, converted by the driver */
#define LL_RTC_FORMAT_BCD                  0x00000001U /*!< Binary coded decimal, written as given */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_HOURFORMAT Hour format
  * @{
  */
#define LL_RTC_HOURFORMAT_12               0x00000000U        /*!< 12 hour format, H20_PA is AM / PM (reset value) */
#define LL_RTC_HOURFORMAT_24               RTC_TIME_HOUR12_24 /*!< 24 hour format, H20_PA means "20 hours or more" */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_HOURPERIOD Meaning of the H20_PA bit
  * @note  One bit, two meanings, picked by the hour format.
  *        Both names of each pair are the
  *        same value.
  * @{
  */
#define LL_RTC_HOURPERIOD_AM               0x00000000U     /*!< 12 hour format: before noon (reset value) */
#define LL_RTC_HOURPERIOD_PM               RTC_TIME_H20_PA /*!< 12 hour format: noon and after */
#define LL_RTC_HOURPERIOD_BELOW_20         0x00000000U     /*!< 24 hour format: hour 0 to 19 (reset value) */
#define LL_RTC_HOURPERIOD_20_OR_MORE       RTC_TIME_H20_PA /*!< 24 hour format: hour 20 to 23, HOUR19 holds hour - 20 */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_CENTURY Century bit
  * @note  Backwards with respect to its name and it resets to the 2000s.
  * @{
  */
#define LL_RTC_CENTURY_2100S               0x00000000U      /*!< 2100s to 2300s; stops following YEAR once reached */
#define LL_RTC_CENTURY_2000S               RTC_DATE_CENTURY /*!< 2000s, the 21st century (reset value) */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_WEEKDAY Week counter values
  * @note  Plain binary, not BCD, and 7 is treated as 0. The mapping to a real
  *        weekday is the user's, not the hardware's;
  *        these names follow the manual's own example.
  * @{
  */
#define LL_RTC_WEEKDAY_SUNDAY              0x00000000U /*!< Week counter 0 */
#define LL_RTC_WEEKDAY_MONDAY              0x00000001U /*!< Week counter 1 */
#define LL_RTC_WEEKDAY_TUESDAY             0x00000002U /*!< Week counter 2 */
#define LL_RTC_WEEKDAY_WEDNESDAY           0x00000003U /*!< Week counter 3 */
#define LL_RTC_WEEKDAY_THURSDAY            0x00000004U /*!< Week counter 4 */
#define LL_RTC_WEEKDAY_FRIDAY              0x00000005U /*!< Week counter 5 */
#define LL_RTC_WEEKDAY_SATURDAY            0x00000006U /*!< Week counter 6 (reset value of RTC_DATE.WEEK) */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_MONTH Month values, BCD
  * @{
  */
#define LL_RTC_MONTH_JANUARY               0x00000001U /*!< BCD 01 (reset value) */
#define LL_RTC_MONTH_FEBRUARY              0x00000002U /*!< BCD 02 */
#define LL_RTC_MONTH_MARCH                 0x00000003U /*!< BCD 03 */
#define LL_RTC_MONTH_APRIL                 0x00000004U /*!< BCD 04 */
#define LL_RTC_MONTH_MAY                   0x00000005U /*!< BCD 05 */
#define LL_RTC_MONTH_JUNE                  0x00000006U /*!< BCD 06 */
#define LL_RTC_MONTH_JULY                  0x00000007U /*!< BCD 07 */
#define LL_RTC_MONTH_AUGUST                0x00000008U /*!< BCD 08 */
#define LL_RTC_MONTH_SEPTEMBER             0x00000009U /*!< BCD 09 */
#define LL_RTC_MONTH_OCTOBER               0x00000010U /*!< BCD 10, which is 16 in binary */
#define LL_RTC_MONTH_NOVEMBER              0x00000011U /*!< BCD 11, which is 17 in binary */
#define LL_RTC_MONTH_DECEMBER              0x00000012U /*!< BCD 12, which is 18 in binary */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_ALM1_CONDITION Alarm 1 match conditions
  * @note  A set bit means "this field has to match", a clear bit means "this
  *        field is ignored" - the opposite of a mask.
  *        All bits clear disables alarm 1 whatever
  *        ALM1_EN says.
  * @{
  */
#define LL_RTC_ALM1_COND_NONE              0x00000000U              /*!< No condition, so alarm 1 never fires (reset value) */
#define LL_RTC_ALM1_COND_CENTISECOND       RTC_ALM1EN_ALM1_EN_CS    /*!< ALM1_CENTISEC has to match */
#define LL_RTC_ALM1_COND_SECOND            RTC_ALM1EN_ALM1_EN_SEC   /*!< ALM1_SECOND has to match */
#define LL_RTC_ALM1_COND_MINUTE            RTC_ALM1EN_ALM1_EN_MIN   /*!< ALM1_MINUTE has to match */
#define LL_RTC_ALM1_COND_HOUR              RTC_ALM1EN_ALM1_EN_HOUR  /*!< ALM1_HOUR19 and ALM1_H20_PA have to match */
#define LL_RTC_ALM1_COND_WEEKDAY           RTC_ALM1EN_ALM1_EN_WEEK  /*!< ALM1_WEEK has to match */
#define LL_RTC_ALM1_COND_DAY               RTC_ALM1EN_ALM1_EN_DAY   /*!< ALM1_DAY has to match */
#define LL_RTC_ALM1_COND_MONTH             RTC_ALM1EN_ALM1_EN_MON   /*!< ALM1_MONTH has to match */
#define LL_RTC_ALM1_COND_YEAR              RTC_ALM1EN_ALM1_EN_YEAR  /*!< ALM1_YEAR has to match */
#define LL_RTC_ALM1_COND_ALL               (RTC_ALM1EN_ALM1_EN_CS | RTC_ALM1EN_ALM1_EN_SEC | \
                                            RTC_ALM1EN_ALM1_EN_MIN | RTC_ALM1EN_ALM1_EN_HOUR | \
                                            RTC_ALM1EN_ALM1_EN_WEEK | RTC_ALM1EN_ALM1_EN_DAY | \
                                            RTC_ALM1EN_ALM1_EN_MON | RTC_ALM1EN_ALM1_EN_YEAR)
                                                                    /*!< Every field has to match: one shot at one instant */
#define LL_RTC_ALM1_COND_EVERY_MINUTE      (RTC_ALM1EN_ALM1_EN_CS | RTC_ALM1EN_ALM1_EN_SEC)
                                                                    /*!< Second and centisecond only, so once a minute */
#define LL_RTC_ALM1_COND_EVERY_HOUR        (RTC_ALM1EN_ALM1_EN_CS | RTC_ALM1EN_ALM1_EN_SEC | \
                                            RTC_ALM1EN_ALM1_EN_MIN)
                                                                    /*!< Once an hour ("07:08 of every hour") */
#define LL_RTC_ALM1_COND_EVERY_DAY         (RTC_ALM1EN_ALM1_EN_CS | RTC_ALM1EN_ALM1_EN_SEC | \
                                            RTC_ALM1EN_ALM1_EN_MIN | RTC_ALM1EN_ALM1_EN_HOUR)
                                                                    /*!< Once a day */
#define LL_RTC_ALM1_COND_EVERY_WEEK        (RTC_ALM1EN_ALM1_EN_CS | RTC_ALM1EN_ALM1_EN_SEC | \
                                            RTC_ALM1EN_ALM1_EN_MIN | RTC_ALM1EN_ALM1_EN_HOUR | \
                                            RTC_ALM1EN_ALM1_EN_WEEK)
                                                                    /*!< Once a week ("06:07:08 every Friday") */
#define LL_RTC_ALM1_COND_EVERY_MONTH       (RTC_ALM1EN_ALM1_EN_CS | RTC_ALM1EN_ALM1_EN_SEC | \
                                            RTC_ALM1EN_ALM1_EN_MIN | RTC_ALM1EN_ALM1_EN_HOUR | \
                                            RTC_ALM1EN_ALM1_EN_DAY)
                                                                    /*!< Once a month ("06:07:08 on the 4th") */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_ALM2_PERIOD Alarm 2 interrupt period
  * @note  Code 0 means no output at all, and every code above 9 falls back to
  *        one second.
  * @{
  */
#define LL_RTC_ALM2_PERIOD_NONE            (0x0UL << RTC_ALM2SETTING_ALM2_SETTING_Pos) /*!< No interrupt is generated (reset value) */
#define LL_RTC_ALM2_PERIOD_1S              (0x1UL << RTC_ALM2SETTING_ALM2_SETTING_Pos) /*!< Every second */
#define LL_RTC_ALM2_PERIOD_1_2S            (0x2UL << RTC_ALM2SETTING_ALM2_SETTING_Pos) /*!< Every 1/2 second */
#define LL_RTC_ALM2_PERIOD_1_4S            (0x3UL << RTC_ALM2SETTING_ALM2_SETTING_Pos) /*!< Every 1/4 second */
#define LL_RTC_ALM2_PERIOD_1_8S            (0x4UL << RTC_ALM2SETTING_ALM2_SETTING_Pos) /*!< Every 1/8 second */
#define LL_RTC_ALM2_PERIOD_1_16S           (0x5UL << RTC_ALM2SETTING_ALM2_SETTING_Pos) /*!< Every 1/16 second */
#define LL_RTC_ALM2_PERIOD_1_32S           (0x6UL << RTC_ALM2SETTING_ALM2_SETTING_Pos) /*!< Every 1/32 second */
#define LL_RTC_ALM2_PERIOD_1_64S           (0x7UL << RTC_ALM2SETTING_ALM2_SETTING_Pos) /*!< Every 1/64 second */
#define LL_RTC_ALM2_PERIOD_1_128S          (0x8UL << RTC_ALM2SETTING_ALM2_SETTING_Pos) /*!< Every 1/128 second, the fastest */
#define LL_RTC_ALM2_PERIOD_1MIN            (0x9UL << RTC_ALM2SETTING_ALM2_SETTING_Pos) /*!< Every minute, the slowest */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_TRIM_ENABLE Oscillator trim enable
  * @{
  */
#define LL_RTC_TRIM_DISABLE                0x00000000U      /*!< The terminal count stays at 32768 (reset value) */
#define LL_RTC_TRIM_ENABLE                 RTC_TRIM_TRIM_EN /*!< TRIM_VALUE is applied once per TRIM_MODE period */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_TRIM_MODE How often the trim is applied
  * @note  The correction is added to one single second of each period, so the
  *        same TRIM_VALUE is worth four times as much in the 15 s mode as in
  *        the 60 s mode. The manual advises
  *        the shortest period that reaches the wanted error.
  * @{
  */
#define LL_RTC_TRIM_MODE_EVERY_60S         (0x0UL << RTC_TRIM_TRIM_MODE_Pos) /*!< Once a minute, when SECOND = 00; 1 step is about 0.5 ppm (reset value) */
#define LL_RTC_TRIM_MODE_EVERY_30S         (0x1UL << RTC_TRIM_TRIM_MODE_Pos) /*!< When SECOND = 00 or 30; 1 step is about 1 ppm */
#define LL_RTC_TRIM_MODE_EVERY_15S         (0x2UL << RTC_TRIM_TRIM_MODE_Pos) /*!< When SECOND = 00, 15, 30 or 45; 1 step is about 1.9 ppm */
#define LL_RTC_TRIM_MODE_EVERY_6S          (0x3UL << RTC_TRIM_TRIM_MODE_Pos) /*!< Every 6 s; 1 step is about 5.1 ppm */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_TRIM_VALUE Trim value limits
  * @note  TRIM_VALUE is 8-bit two's complement: bit 7 is the sign and
  *        bits 6:0 are the magnitude.
  * @{
  */
#define LL_RTC_TRIM_VALUE_MIN              (-128)      /*!< Largest negative correction, field 0x80 */
#define LL_RTC_TRIM_VALUE_MAX              (127)       /*!< Largest positive correction, field 0x7F */
#define LL_RTC_TRIM_VALUE_NONE             0x00000000U /*!< No correction, field 0x00 (reset value) */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_CALIBOUTPUT_ENABLE Trim validation output enable
  * @note  VLD_ON_O leaves the part on PC5 alternate function 0.
  *        It is an aid for measuring the
  *        oscillator against an external reference, not an alarm output.
  * @{
  */
#define LL_RTC_CALIBOUTPUT_DISABLE         0x00000000U     /*!< VLD_ON_O stays low (reset value) */
#define LL_RTC_CALIBOUTPUT_ENABLE          RTC_TRIM_VLD_EN /*!< VLD_ON_O pulses periodically */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_CALIBOUTPUT_MODE Length of the VLD_ON_O pulse
  * @note  This is a separate field from TRIM_MODE even though the four
  *        durations are the same.
  * @{
  */
#define LL_RTC_CALIBOUTPUT_MODE_60S        (0x0UL << RTC_TRIM_VLD_MODE_Pos) /*!< VLD_ON_O high for 60 s (reset value) */
#define LL_RTC_CALIBOUTPUT_MODE_30S        (0x1UL << RTC_TRIM_VLD_MODE_Pos) /*!< VLD_ON_O high for 30 s */
#define LL_RTC_CALIBOUTPUT_MODE_15S        (0x2UL << RTC_TRIM_VLD_MODE_Pos) /*!< VLD_ON_O high for 15 s */
#define LL_RTC_CALIBOUTPUT_MODE_6S         (0x3UL << RTC_TRIM_VLD_MODE_Pos) /*!< VLD_ON_O high for 6 s */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_TAMPER_TRIGGER Tamper event to watch for on TAMPER_IN
  * @note  Three bits at position 1, not a set of independent edge bits. Codes
  *        5 to 7 disable the detector even with TAMP_EN set.
  *        The debounce filter only applies to the two
  *        level codes.
  * @{
  */
#define LL_RTC_TAMPER_TRIGGER_RISING       (0x0UL << RTC_TAMPCTRL_TAMP_EDGE_Pos) /*!< Rising edge on TAMPER_IN (reset value) */
#define LL_RTC_TAMPER_TRIGGER_FALLING      (0x1UL << RTC_TAMPCTRL_TAMP_EDGE_Pos) /*!< Falling edge on TAMPER_IN */
#define LL_RTC_TAMPER_TRIGGER_BOTHEDGE     (0x2UL << RTC_TAMPCTRL_TAMP_EDGE_Pos) /*!< Either edge on TAMPER_IN */
#define LL_RTC_TAMPER_TRIGGER_HIGHLEVEL    (0x3UL << RTC_TAMPCTRL_TAMP_EDGE_Pos) /*!< High longer than the debounce time */
#define LL_RTC_TAMPER_TRIGGER_LOWLEVEL     (0x4UL << RTC_TAMPCTRL_TAMP_EDGE_Pos) /*!< Low longer than the debounce time */
#define LL_RTC_TAMPER_TRIGGER_DISABLED     (0x5UL << RTC_TAMPCTRL_TAMP_EDGE_Pos) /*!< Detector off; codes 6 and 7 do the same */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_TAMPER_FILTER Tamper debounce time
  * @note  Only meaningful with @ref LL_RTC_TAMPER_TRIGGER_HIGHLEVEL or
  *        @ref LL_RTC_TAMPER_TRIGGER_LOWLEVEL. A pulse shorter than this is
  *        filtered out.
  * @{
  */
#define LL_RTC_TAMPER_FILTER_NONE          (0x0UL << RTC_TAMPCTRL_TAMP_DBNC_Pos) /*!< No debounce */
#define LL_RTC_TAMPER_FILTER_2MS           (0x1UL << RTC_TAMPCTRL_TAMP_DBNC_Pos) /*!< 2 ms */
#define LL_RTC_TAMPER_FILTER_4MS           (0x2UL << RTC_TAMPCTRL_TAMP_DBNC_Pos) /*!< 4 ms */
#define LL_RTC_TAMPER_FILTER_6MS           (0x3UL << RTC_TAMPCTRL_TAMP_DBNC_Pos) /*!< 6 ms (reset value of RTC_TAMPCTRL) */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_TAMPER_COUNTER Tamper event counter limits
  * @{
  */
#define LL_RTC_TAMPER_COUNT_MAX            0x0000003FU /*!< 63 or more events; the counter saturates here */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_TAMPER_TIMESTAMP Tamper time stamp selection
  * @note  The values are byte offsets of the RTC_TAMPxTIME registers, and the
  *        matching RTC_TAMPxDATE sits four bytes further on. The numbering is
  *        by age, not by pin: stamp 1 is the most recent event and stamp 3
  *        the oldest of the three kept.
  * @{
  */
#define LL_RTC_TAMPER_TIMESTAMP_1          0x00000048U /*!< Most recent tamper event, RTC_TAMP1TIME / RTC_TAMP1DATE */
#define LL_RTC_TAMPER_TIMESTAMP_2          0x00000040U /*!< Second most recent, RTC_TAMP2TIME / RTC_TAMP2DATE */
#define LL_RTC_TAMPER_TIMESTAMP_3          0x00000038U /*!< Third most recent, RTC_TAMP3TIME / RTC_TAMP3DATE */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_TEST_COUNTER Counter increment test bits
  * @note  RTC_TEST is a debug aid. TEST_EN has to be set
  *        by an earlier access than the one that carries these bits, every
  *        increment also bumps SECOND exactly once, and a DAY increment
  *        carries into WEEK while a MONTH increment does not.
  * @{
  */
#define LL_RTC_TEST_COUNTER_SECOND         RTC_TEST_SEC_CNT_UP /*!< Increment SECOND */
#define LL_RTC_TEST_COUNTER_MINUTE         RTC_TEST_MIN_CNT_UP /*!< Increment MINUTE and SECOND */
#define LL_RTC_TEST_COUNTER_HOUR           RTC_TEST_HR_CNT_UP  /*!< Increment HOUR and SECOND */
#define LL_RTC_TEST_COUNTER_DAY            RTC_TEST_DAY_CNT_UP /*!< Increment DAY, WEEK and SECOND */
#define LL_RTC_TEST_COUNTER_MONTH          RTC_TEST_MON_CNT_UP /*!< Increment MONTH and SECOND, but not WEEK */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_BACKUP Backup registers
  * @{
  */
#define LL_RTC_BKP_COUNT                   20U /*!< 20 words, 80 bytes, at offsets 0x60 .. 0xAC */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_IT Interrupt sources
  * @{
  */
#define LL_RTC_IT_ALM1                     RTC_INTEN_ALM1_INT_EN /*!< Alarm 1 calendar match */
#define LL_RTC_IT_ALM2                     RTC_INTEN_ALM2_INT_EN /*!< Alarm 2 periodic tick */
#define LL_RTC_IT_TAMP                     RTC_INTEN_TAMP_INT_EN /*!< Tamper event on TAMPER_IN */
/**
  * @}
  */

/** @defgroup RTC_LL_EC_FLAG Interrupt flags
  * @note  The same three positions appear in RTC_INTRAW (raw, read-only),
  *        RTC_INTSTA (after the RTC_INTEN mask, read-only) and RTC_INTCLR
  *        (write 1 to clear, write-only).
  * @{
  */
#define LL_RTC_FLAG_ALM1                   RTC_INTRAW_ALM1_INT_RAW /*!< Alarm 1 fired */
#define LL_RTC_FLAG_ALM2                   RTC_INTRAW_ALM2_INT_RAW /*!< Alarm 2 fired */
#define LL_RTC_FLAG_TAMP                   RTC_INTRAW_TAMP_INT_RAW /*!< Tamper detected */
#define LL_RTC_FLAG_ALL                    (RTC_INTRAW_ALM1_INT_RAW | RTC_INTRAW_ALM2_INT_RAW | \
                                            RTC_INTRAW_TAMP_INT_RAW) /*!< All three */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup RTC_LL_Exported_Macros RTC Exported Macros
  * @{
  */

/**
  * @brief  Write @p __VALUE__ to @p __REG__ of @p __INSTANCE__.
  */
#define LL_RTC_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG((__INSTANCE__)->__REG__, (__VALUE__))

/**
  * @brief  Read @p __REG__ of @p __INSTANCE__.
  */
#define LL_RTC_ReadReg(__INSTANCE__, __REG__) READ_REG((__INSTANCE__)->__REG__)

/**
  * @brief  Convert a binary number of 0 .. 99 into the BCD the calendar uses.
  * @note   Every calendar field except WEEK, CENTURY and TRIM_VALUE is BCD.
  *         Writing the plain number 25 where the BCD
  *         0x25 was meant stores the digit pair 1 and 9, so the field reads
  *         back as 19; and the BCD for 25 is 0x25, which is the plain
  *         number 37.
  * @param  __VALUE__ Binary value, 0 .. 99
  * @retval BCD value, 0x00 .. 0x99
  */
#define __LL_RTC_CONVERT_BIN2BCD(__VALUE__)                                    \
  ((uint32_t)(((((uint32_t)(__VALUE__)) / 10UL) << 4U) | (((uint32_t)(__VALUE__)) % 10UL)))

/**
  * @brief  Convert a BCD calendar field into a binary number.
  * @param  __VALUE__ BCD value, 0x00 .. 0x99
  * @retval Binary value, 0 .. 99
  */
#define __LL_RTC_CONVERT_BCD2BIN(__VALUE__)                                    \
  ((uint32_t)(((((uint32_t)(__VALUE__)) & 0xF0UL) >> 4U) * 10UL) + (((uint32_t)(__VALUE__)) & 0x0FUL))

/**
  * @brief  Build the TRIM_VALUE field from a signed number of clock periods.
  * @note   TRIM_VALUE is 8-bit two's complement, so a
  *         negative correction is not a sign-and-magnitude value: -1 is 0xFF,
  *         not 0x81.
  * @param  __PERIODS__ Correction between @ref LL_RTC_TRIM_VALUE_MIN and
  *         @ref LL_RTC_TRIM_VALUE_MAX
  * @retval Value for @ref LL_RTC_SetTrimValue()
  */
#define __LL_RTC_TRIM_FROM_SIGNED(__PERIODS__)                                 \
  (((uint32_t)((int32_t)(__PERIODS__))) & RTC_TRIM_TRIM_VALUE_Msk)

/**
  * @brief  Signed number of clock periods a TRIM_VALUE field stands for.
  * @param  __FIELD__ Value of TRIM_VALUE, as @ref LL_RTC_GetTrimValue()
  *         returns it
  * @retval Correction between @ref LL_RTC_TRIM_VALUE_MIN and
  *         @ref LL_RTC_TRIM_VALUE_MAX
  */
#define __LL_RTC_TRIM_TO_SIGNED(__FIELD__)                                     \
  (((((uint32_t)(__FIELD__)) & 0x80UL) != 0UL)                                 \
   ? ((int32_t)(((uint32_t)(__FIELD__)) & 0xFFUL) - 256)                       \
   : ((int32_t)(((uint32_t)(__FIELD__)) & 0xFFUL)))

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup RTC_LL_Exported_Functions RTC Exported Functions
  * @{
  */

/** @defgroup RTC_LL_EF_Access Calendar access windows
  * @{
  */

/**
  * @brief  Open the calendar write window: stop every counter.
  * @note   Step 1 of the manual's calendar write sequence and RTC_ACCESS bit 2. Until
  *         @ref LL_RTC_DisableCalendarWrite() is called the CENTISEC counter
  *         and everything above it are frozen, so a carry cannot land between
  *         the RTC_TIME write and the RTC_DATE write. The manual asks for the
  *         window to be as short as possible: the clock is stopped for its
  *         whole length and that time is lost from the calendar.
  * @note   RTC_ACCESS is write-only and its four bits are independent
  *         write-1 strobes, so this writes WRSTA alone rather than
  *         read-modify-writing the register.
  * @rmtoll ACCESS       WRSTA         LL_RTC_EnableCalendarWrite
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_EnableCalendarWrite(RTC_TypeDef *RTCx)
{
  WRITE_REG(RTCx->ACCESS, RTC_ACCESS_WRSTA);
}

/**
  * @brief  Close the calendar write window: start the counters again.
  * @note   Step 3 of the manual's calendar write sequence and RTC_ACCESS bit 3. Time starts running
  *         from this point, with whatever was written in the window.
  * @rmtoll ACCESS       WRSTP         LL_RTC_DisableCalendarWrite
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DisableCalendarWrite(RTC_TypeDef *RTCx)
{
  WRITE_REG(RTCx->ACCESS, RTC_ACCESS_WRSTP);
}

/**
  * @brief  Load the calendar shadow registers from the live counters.
  * @note   RTC_ACCESS bit 0. Measured on the board: after an RDSTP this
  *         strobe loads RTC_TIME and RTC_DATE once and they then hold that
  *         value; a second RDSTA without RDSTP in between does not load them
  *         again. See the block comment at the top of this file.
  * @rmtoll ACCESS       RDSTA         LL_RTC_EnableShadowUpdate
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_EnableShadowUpdate(RTC_TypeDef *RTCx)
{
  WRITE_REG(RTCx->ACCESS, RTC_ACCESS_RDSTA);
}

/**
  * @brief  End a calendar read (re-arm the shadow load).
  * @note   RTC_ACCESS bit 1. Measured on the board: this strobe alone does
  *         not load the shadows; it is what lets the next RDSTA load them.
  * @rmtoll ACCESS       RDSTP         LL_RTC_DisableShadowUpdate
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DisableShadowUpdate(RTC_TypeDef *RTCx)
{
  WRITE_REG(RTCx->ACCESS, RTC_ACCESS_RDSTP);
}

/**
  * @brief  Take a coherent snapshot of the calendar into the shadow registers.
  * @note   This is steps 5 and 6 of the manual's calendar read flow: RDSTA
  *         loads the shadows, RDSTP re-arms the next load. RTC_TIME and
  *         RTC_DATE read after this call both describe the same instant and
  *         do not change until the next call.
  * @note   Each of the two writes costs two low speed clock periods, about
  *         122 us in total at 32768 Hz (measured).
  * @rmtoll ACCESS       RDSTA         LL_RTC_LatchCalendar\n
  *         ACCESS       RDSTP         LL_RTC_LatchCalendar
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_LatchCalendar(RTC_TypeDef *RTCx)
{
  WRITE_REG(RTCx->ACCESS, RTC_ACCESS_RDSTA);
  WRITE_REG(RTCx->ACCESS, RTC_ACCESS_RDSTP);
}

/**
  * @brief  Latch and read the whole calendar in one coherent operation.
  * @note   The complete read sequence of the manual's calendar read flow, steps 5 to 7. Use
  *         this rather than a bare RTC_TIME / RTC_DATE read: the raw
  *         registers are the shadows, and what they hold depends on which
  *         RTC_ACCESS strobe came last.
  * @note   There is no ordering rule between the two words here. Both come
  *         from the same latch, so reading the date first would be just as
  *         correct - unlike the parts where reading the time locks the date.
  * @rmtoll TIME         TIME          LL_RTC_GetCalendar\n
  *         DATE         DATE          LL_RTC_GetCalendar
  * @param  RTCx RTC instance
  * @param  Time Where to store the raw RTC_TIME word, BCD fields
  * @param  Date Where to store the raw RTC_DATE word, BCD fields except WEEK
  * @retval None
  */
__STATIC_INLINE void LL_RTC_GetCalendar(RTC_TypeDef *RTCx, uint32_t *Time, uint32_t *Date)
{
  LL_RTC_LatchCalendar(RTCx);
  *Time = READ_REG(RTCx->TIME);
  *Date = READ_REG(RTCx->DATE);
}

/**
  * @brief  Write the whole calendar inside one write window.
  * @note   The manual's complete calendar write sequence: WRSTA, both
  *         registers, WRSTP. Nothing else stops the counters, so a bare
  *         RTC_TIME write can be split by a carry from the centiseconds.
  * @note   An invalid time or an impossible day / month pair is dropped
  *         silently (note 2 of the RTC_TIME and RTC_DATE descriptions). Latch and read
  *         the calendar back to find out whether the write was taken.
  * @rmtoll ACCESS       WRSTA         LL_RTC_SetCalendar\n
  *         TIME         TIME          LL_RTC_SetCalendar\n
  *         DATE         DATE          LL_RTC_SetCalendar\n
  *         ACCESS       WRSTP         LL_RTC_SetCalendar
  * @param  RTCx RTC instance
  * @param  Time Raw RTC_TIME word, BCD fields; CENTISEC should be written 0
  * @param  Date Raw RTC_DATE word, BCD fields except WEEK
  * @retval None
  */
__STATIC_INLINE void LL_RTC_SetCalendar(RTC_TypeDef *RTCx, uint32_t Time, uint32_t Date)
{
  WRITE_REG(RTCx->ACCESS, RTC_ACCESS_WRSTA);
  WRITE_REG(RTCx->TIME, Time & RTC_TIME_WRITABLE_MASK);
  WRITE_REG(RTCx->DATE, Date & RTC_DATE_WRITABLE_MASK);
  WRITE_REG(RTCx->ACCESS, RTC_ACCESS_WRSTP);
}

/**
  * @}
  */

/** @defgroup RTC_LL_EF_Time Calendar time
  * @{
  */

/**
  * @brief  Get the whole RTC_TIME word.
  * @note   This reads the shadow register. Call @ref LL_RTC_LatchCalendar()
  *         first, or use @ref LL_RTC_GetCalendar(), or the value can belong
  *         to no single instant.
  * @rmtoll TIME         TIME          LL_RTC_TIME_Get
  * @param  RTCx RTC instance
  * @retval Raw RTC_TIME word
  */
__STATIC_INLINE uint32_t LL_RTC_TIME_Get(const RTC_TypeDef *RTCx)
{
  return (READ_REG(RTCx->TIME));
}

/**
  * @brief  Write the time fields of RTC_TIME in one access.
  * @note   Call this between @ref LL_RTC_EnableCalendarWrite() and
  *         @ref LL_RTC_DisableCalendarWrite(), or through
  *         @ref LL_RTC_SetCalendar() / @ref LL_RTC_TIME_Init() which open the
  *         window themselves.
  * @note   CENTISEC is written 0. Measured on the board, the write window
  *         takes it, so the new second starts at centisecond 00 and the
  *         first carry comes exactly 1 s after WRSTP.
  * @note   A single whole-register write is what the manual's flow does. The
  *         unitary setters below read-modify-write the shadow instead, which
  *         also writes back whatever second the shadow happened to hold.
  * @rmtoll TIME         HOUR12_24     LL_RTC_TIME_Config\n
  *         TIME         H20_PA        LL_RTC_TIME_Config\n
  *         TIME         HOUR19        LL_RTC_TIME_Config\n
  *         TIME         MINUTE        LL_RTC_TIME_Config\n
  *         TIME         SECOND        LL_RTC_TIME_Config
  * @param  RTCx RTC instance
  * @param  HourFormat This parameter can be one of the following values:
  *         @arg @ref LL_RTC_HOURFORMAT_12
  *         @arg @ref LL_RTC_HOURFORMAT_24
  * @param  HourPeriod This parameter can be one of the following values:
  *         @arg @ref LL_RTC_HOURPERIOD_AM
  *         @arg @ref LL_RTC_HOURPERIOD_PM
  *         @arg @ref LL_RTC_HOURPERIOD_BELOW_20
  *         @arg @ref LL_RTC_HOURPERIOD_20_OR_MORE
  * @param  Hour BCD hour, 0x00 .. 0x19 in 24 hour format, 0x01 .. 0x12 in 12 hour format
  * @param  Minute BCD minute, 0x00 .. 0x59
  * @param  Second BCD second, 0x00 .. 0x59
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TIME_Config(RTC_TypeDef *RTCx, uint32_t HourFormat, uint32_t HourPeriod,
                                        uint32_t Hour, uint32_t Minute, uint32_t Second)
{
  WRITE_REG(RTCx->TIME,
            HourFormat | HourPeriod |
            ((Hour << RTC_TIME_HOUR19_Pos) & RTC_TIME_HOUR19_Msk) |
            ((Minute << RTC_TIME_MINUTE_Pos) & RTC_TIME_MINUTE_Msk) |
            ((Second << RTC_TIME_SECOND_Pos) & RTC_TIME_SECOND_Msk));
}

/**
  * @brief  Set the hour format of the calendar.
  * @note   This changes how HOUR19 and H20_PA are interpreted, it does not
  *         convert the hour already in the register.
  * @note   The alarm has its own format bit; see
  *         @ref LL_RTC_ALM1_SetHourFormat().
  * @note   This is a read-modify-write of RTC_TIME, so it belongs inside both
  *         windows: latch first so the read is coherent, and open the write
  *         window so the write is not split by a carry.
  * @rmtoll TIME         HOUR12_24     LL_RTC_TIME_SetHourFormat
  * @param  RTCx RTC instance
  * @param  HourFormat This parameter can be one of the following values:
  *         @arg @ref LL_RTC_HOURFORMAT_12
  *         @arg @ref LL_RTC_HOURFORMAT_24
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TIME_SetHourFormat(RTC_TypeDef *RTCx, uint32_t HourFormat)
{
  MODIFY_REG(RTCx->TIME, RTC_TIME_HOUR12_24, HourFormat);
}

/**
  * @brief  Get the hour format of the calendar.
  * @rmtoll TIME         HOUR12_24     LL_RTC_TIME_GetHourFormat
  * @param  RTCx RTC instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RTC_HOURFORMAT_12
  *         @arg @ref LL_RTC_HOURFORMAT_24
  */
__STATIC_INLINE uint32_t LL_RTC_TIME_GetHourFormat(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TIME, RTC_TIME_HOUR12_24));
}

/**
  * @brief  Set the H20_PA bit.
  * @note   AM / PM in 12 hour format, "20 hours or more" in 24 hour format.
  * @rmtoll TIME         H20_PA        LL_RTC_TIME_SetHourPeriod
  * @param  RTCx RTC instance
  * @param  HourPeriod This parameter can be one of the following values:
  *         @arg @ref LL_RTC_HOURPERIOD_AM
  *         @arg @ref LL_RTC_HOURPERIOD_PM
  *         @arg @ref LL_RTC_HOURPERIOD_BELOW_20
  *         @arg @ref LL_RTC_HOURPERIOD_20_OR_MORE
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TIME_SetHourPeriod(RTC_TypeDef *RTCx, uint32_t HourPeriod)
{
  MODIFY_REG(RTCx->TIME, RTC_TIME_H20_PA, HourPeriod);
}

/**
  * @brief  Get the H20_PA bit.
  * @rmtoll TIME         H20_PA        LL_RTC_TIME_GetHourPeriod
  * @param  RTCx RTC instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RTC_HOURPERIOD_AM
  *         @arg @ref LL_RTC_HOURPERIOD_PM
  *         @arg @ref LL_RTC_HOURPERIOD_BELOW_20
  *         @arg @ref LL_RTC_HOURPERIOD_20_OR_MORE
  */
__STATIC_INLINE uint32_t LL_RTC_TIME_GetHourPeriod(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TIME, RTC_TIME_H20_PA));
}

/**
  * @brief  Set the hour, BCD, without touching H20_PA.
  * @note   In 24 hour format this is the hour modulo 20 and H20_PA carries
  *         the rest; in 12 hour format midnight is 0x12, not 0.
  *         An hour that does not exist in the
  *         current format is dropped without a word (RTC_TIME description,
  *         note 2).
  * @rmtoll TIME         HOUR19        LL_RTC_TIME_SetHour
  * @param  RTCx RTC instance
  * @param  Hour BCD hour, 0x00 .. 0x19
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TIME_SetHour(RTC_TypeDef *RTCx, uint32_t Hour)
{
  MODIFY_REG(RTCx->TIME, RTC_TIME_HOUR19_Msk, Hour << RTC_TIME_HOUR19_Pos);
}

/**
  * @brief  Get the hour, BCD, without H20_PA.
  * @rmtoll TIME         HOUR19        LL_RTC_TIME_GetHour
  * @param  RTCx RTC instance
  * @retval BCD hour, 0x00 .. 0x19
  */
__STATIC_INLINE uint32_t LL_RTC_TIME_GetHour(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TIME, RTC_TIME_HOUR19_Msk) >> RTC_TIME_HOUR19_Pos);
}

/**
  * @brief  Set the minute, BCD.
  * @rmtoll TIME         MINUTE        LL_RTC_TIME_SetMinute
  * @param  RTCx RTC instance
  * @param  Minute BCD minute, 0x00 .. 0x59
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TIME_SetMinute(RTC_TypeDef *RTCx, uint32_t Minute)
{
  MODIFY_REG(RTCx->TIME, RTC_TIME_MINUTE_Msk, Minute << RTC_TIME_MINUTE_Pos);
}

/**
  * @brief  Get the minute, BCD.
  * @rmtoll TIME         MINUTE        LL_RTC_TIME_GetMinute
  * @param  RTCx RTC instance
  * @retval BCD minute, 0x00 .. 0x59
  */
__STATIC_INLINE uint32_t LL_RTC_TIME_GetMinute(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TIME, RTC_TIME_MINUTE_Msk) >> RTC_TIME_MINUTE_Pos);
}

/**
  * @brief  Set the second, BCD.
  * @rmtoll TIME         SECOND        LL_RTC_TIME_SetSecond
  * @param  RTCx RTC instance
  * @param  Second BCD second, 0x00 .. 0x59
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TIME_SetSecond(RTC_TypeDef *RTCx, uint32_t Second)
{
  MODIFY_REG(RTCx->TIME, RTC_TIME_SECOND_Msk, Second << RTC_TIME_SECOND_Pos);
}

/**
  * @brief  Get the second, BCD.
  * @rmtoll TIME         SECOND        LL_RTC_TIME_GetSecond
  * @param  RTCx RTC instance
  * @retval BCD second, 0x00 .. 0x59
  */
__STATIC_INLINE uint32_t LL_RTC_TIME_GetSecond(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TIME, RTC_TIME_SECOND_Msk) >> RTC_TIME_SECOND_Pos);
}

/**
  * @brief  Get the centisecond, BCD.
  * @note   Read-only: the manual gives CENTISEC the attribute R. It
  *         counts 00 to 99 once a second, stepping every 326 to 329 low speed
  *         clock periods depending on the trim, with under one HCLK period of
  *         jitter.
  * @rmtoll TIME         CENTISEC      LL_RTC_TIME_GetCentiSecond
  * @param  RTCx RTC instance
  * @retval BCD centisecond, 0x00 .. 0x99
  */
__STATIC_INLINE uint32_t LL_RTC_TIME_GetCentiSecond(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TIME, RTC_TIME_CENTISEC_Msk) >> RTC_TIME_CENTISEC_Pos);
}

/**
  * @}
  */

/** @defgroup RTC_LL_EF_Date Calendar date
  * @{
  */

/**
  * @brief  Get the whole RTC_DATE word.
  * @note   Like RTC_TIME this reads the shadow register; latch it first with
  *         @ref LL_RTC_LatchCalendar() or use @ref LL_RTC_GetCalendar().
  * @rmtoll DATE         DATE          LL_RTC_DATE_Get
  * @param  RTCx RTC instance
  * @retval Raw RTC_DATE word
  */
__STATIC_INLINE uint32_t LL_RTC_DATE_Get(const RTC_TypeDef *RTCx)
{
  return (READ_REG(RTCx->DATE));
}

/**
  * @brief  Write the whole of RTC_DATE in one access.
  * @note   Call this inside the write window, like @ref LL_RTC_TIME_Config().
  * @note   A day and month pair that does not exist is dropped silently
  *         (RTC_DATE description, note 2), 31 April for instance.
  * @rmtoll DATE         CENTURY       LL_RTC_DATE_Config\n
  *         DATE         YEAR          LL_RTC_DATE_Config\n
  *         DATE         MONTH         LL_RTC_DATE_Config\n
  *         DATE         DAY           LL_RTC_DATE_Config\n
  *         DATE         WEEK          LL_RTC_DATE_Config
  * @param  RTCx RTC instance
  * @param  Century This parameter can be one of the following values:
  *         @arg @ref LL_RTC_CENTURY_2000S
  *         @arg @ref LL_RTC_CENTURY_2100S
  * @param  Year BCD year, 0x00 .. 0x99
  * @param  Month BCD month, 0x01 .. 0x12, a value of @ref RTC_LL_EC_MONTH
  * @param  Day BCD day of month, 0x01 .. 0x31
  * @param  WeekDay Binary week counter 0 .. 6, a value of @ref RTC_LL_EC_WEEKDAY
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DATE_Config(RTC_TypeDef *RTCx, uint32_t Century, uint32_t Year,
                                        uint32_t Month, uint32_t Day, uint32_t WeekDay)
{
  WRITE_REG(RTCx->DATE,
            Century |
            ((Year << RTC_DATE_YEAR_Pos) & RTC_DATE_YEAR_Msk) |
            ((Month << RTC_DATE_MONTH_Pos) & RTC_DATE_MONTH_Msk) |
            ((Day << RTC_DATE_DAY_Pos) & RTC_DATE_DAY_Msk) |
            ((WeekDay << RTC_DATE_WEEK_Pos) & RTC_DATE_WEEK_Msk));
}

/**
  * @brief  Set the century bit.
  * @note   1 is the 2000s and 0 is the 2100s to 2300s; it resets to 1 and
  *         stops following YEAR once it has fallen to 0.
  *         It also decides the leap years: with the bit set, year 00 is a
  *         leap year.
  * @note   The vendor HAL forces this bit set on every date write, so a HAL
  *         caller can never leave the 2000s.
  * @rmtoll DATE         CENTURY       LL_RTC_DATE_SetCentury
  * @param  RTCx RTC instance
  * @param  Century This parameter can be one of the following values:
  *         @arg @ref LL_RTC_CENTURY_2000S
  *         @arg @ref LL_RTC_CENTURY_2100S
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DATE_SetCentury(RTC_TypeDef *RTCx, uint32_t Century)
{
  MODIFY_REG(RTCx->DATE, RTC_DATE_CENTURY, Century);
}

/**
  * @brief  Get the century bit.
  * @rmtoll DATE         CENTURY       LL_RTC_DATE_GetCentury
  * @param  RTCx RTC instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RTC_CENTURY_2000S
  *         @arg @ref LL_RTC_CENTURY_2100S
  */
__STATIC_INLINE uint32_t LL_RTC_DATE_GetCentury(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->DATE, RTC_DATE_CENTURY));
}

/**
  * @brief  Set the last two digits of the year, BCD.
  * @rmtoll DATE         YEAR          LL_RTC_DATE_SetYear
  * @param  RTCx RTC instance
  * @param  Year BCD year, 0x00 .. 0x99
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DATE_SetYear(RTC_TypeDef *RTCx, uint32_t Year)
{
  MODIFY_REG(RTCx->DATE, RTC_DATE_YEAR_Msk, Year << RTC_DATE_YEAR_Pos);
}

/**
  * @brief  Get the last two digits of the year, BCD.
  * @rmtoll DATE         YEAR          LL_RTC_DATE_GetYear
  * @param  RTCx RTC instance
  * @retval BCD year, 0x00 .. 0x99
  */
__STATIC_INLINE uint32_t LL_RTC_DATE_GetYear(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->DATE, RTC_DATE_YEAR_Msk) >> RTC_DATE_YEAR_Pos);
}

/**
  * @brief  Set the month, BCD.
  * @rmtoll DATE         MONTH         LL_RTC_DATE_SetMonth
  * @param  RTCx RTC instance
  * @param  Month This parameter can be one of the following values:
  *         @arg @ref LL_RTC_MONTH_JANUARY
  *         @arg @ref LL_RTC_MONTH_FEBRUARY
  *         @arg @ref LL_RTC_MONTH_MARCH
  *         @arg @ref LL_RTC_MONTH_APRIL
  *         @arg @ref LL_RTC_MONTH_MAY
  *         @arg @ref LL_RTC_MONTH_JUNE
  *         @arg @ref LL_RTC_MONTH_JULY
  *         @arg @ref LL_RTC_MONTH_AUGUST
  *         @arg @ref LL_RTC_MONTH_SEPTEMBER
  *         @arg @ref LL_RTC_MONTH_OCTOBER
  *         @arg @ref LL_RTC_MONTH_NOVEMBER
  *         @arg @ref LL_RTC_MONTH_DECEMBER
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DATE_SetMonth(RTC_TypeDef *RTCx, uint32_t Month)
{
  MODIFY_REG(RTCx->DATE, RTC_DATE_MONTH_Msk, Month << RTC_DATE_MONTH_Pos);
}

/**
  * @brief  Get the month, BCD.
  * @rmtoll DATE         MONTH         LL_RTC_DATE_GetMonth
  * @param  RTCx RTC instance
  * @retval BCD month, 0x01 .. 0x12, a value of @ref RTC_LL_EC_MONTH
  */
__STATIC_INLINE uint32_t LL_RTC_DATE_GetMonth(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->DATE, RTC_DATE_MONTH_Msk) >> RTC_DATE_MONTH_Pos);
}

/**
  * @brief  Set the day of the month, BCD.
  * @rmtoll DATE         DAY           LL_RTC_DATE_SetDay
  * @param  RTCx RTC instance
  * @param  Day BCD day, 0x01 .. 0x31
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DATE_SetDay(RTC_TypeDef *RTCx, uint32_t Day)
{
  MODIFY_REG(RTCx->DATE, RTC_DATE_DAY_Msk, Day << RTC_DATE_DAY_Pos);
}

/**
  * @brief  Get the day of the month, BCD.
  * @rmtoll DATE         DAY           LL_RTC_DATE_GetDay
  * @param  RTCx RTC instance
  * @retval BCD day, 0x01 .. 0x31
  */
__STATIC_INLINE uint32_t LL_RTC_DATE_GetDay(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->DATE, RTC_DATE_DAY_Msk) >> RTC_DATE_DAY_Pos);
}

/**
  * @brief  Set the week counter.
  * @note   Plain binary 0 .. 6, not BCD, and a written 7 reads back as 0.
  *         The hardware carries it with DAY but has no
  *         idea which real weekday a value stands for.
  * @rmtoll DATE         WEEK          LL_RTC_DATE_SetWeekDay
  * @param  RTCx RTC instance
  * @param  WeekDay This parameter can be one of the following values:
  *         @arg @ref LL_RTC_WEEKDAY_SUNDAY
  *         @arg @ref LL_RTC_WEEKDAY_MONDAY
  *         @arg @ref LL_RTC_WEEKDAY_TUESDAY
  *         @arg @ref LL_RTC_WEEKDAY_WEDNESDAY
  *         @arg @ref LL_RTC_WEEKDAY_THURSDAY
  *         @arg @ref LL_RTC_WEEKDAY_FRIDAY
  *         @arg @ref LL_RTC_WEEKDAY_SATURDAY
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DATE_SetWeekDay(RTC_TypeDef *RTCx, uint32_t WeekDay)
{
  MODIFY_REG(RTCx->DATE, RTC_DATE_WEEK_Msk, WeekDay << RTC_DATE_WEEK_Pos);
}

/**
  * @brief  Get the week counter.
  * @rmtoll DATE         WEEK          LL_RTC_DATE_GetWeekDay
  * @param  RTCx RTC instance
  * @retval Binary week counter, 0 .. 6, a value of @ref RTC_LL_EC_WEEKDAY
  */
__STATIC_INLINE uint32_t LL_RTC_DATE_GetWeekDay(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->DATE, RTC_DATE_WEEK_Msk) >> RTC_DATE_WEEK_Pos);
}

/**
  * @}
  */

/** @defgroup RTC_LL_EF_Alarm1 Alarm 1, calendar match
  * @{
  */

/**
  * @brief  Enable alarm 1.
  * @note   ALM1_EN alone is not enough: with every condition bit of
  *         RTC_ALM1EN[7:0] clear the alarm never matches.
  *         Set the conditions first with
  *         @ref LL_RTC_ALM1_SetConditions().
  * @rmtoll ALM1EN       ALM1_EN       LL_RTC_ALM1_Enable
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_Enable(RTC_TypeDef *RTCx)
{
  SET_BIT(RTCx->ALM1EN, RTC_ALM1EN_ALM1_EN);
}

/**
  * @brief  Disable alarm 1.
  * @note   This clears only ALM1_EN and leaves the condition bits alone, so
  *         the alarm can be re-enabled without re-describing it.
  * @rmtoll ALM1EN       ALM1_EN       LL_RTC_ALM1_Disable
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_Disable(RTC_TypeDef *RTCx)
{
  CLEAR_BIT(RTCx->ALM1EN, RTC_ALM1EN_ALM1_EN);
}

/**
  * @brief  Check whether alarm 1 is enabled.
  * @note   Only the ALM1_EN bit is checked. An alarm with no condition bit
  *         set reports enabled here and still never fires.
  * @rmtoll ALM1EN       ALM1_EN       LL_RTC_ALM1_IsEnabled
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_IsEnabled(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->ALM1EN, RTC_ALM1EN_ALM1_EN) == RTC_ALM1EN_ALM1_EN) ? 1UL : 0UL);
}

/**
  * @brief  Write the whole of RTC_ALM1TIME in one access.
  * @note   RTC_ALM1TIME is not behind the RTC_ACCESS windows: it is not a
  *         counter.
  * @note   ALM1_CENTISEC is R/W here, unlike RTC_TIME.CENTISEC.
  * @rmtoll ALM1TIME     ALM1_HOUR12_24 LL_RTC_ALM1_ConfigTime\n
  *         ALM1TIME     ALM1_H20_PA    LL_RTC_ALM1_ConfigTime\n
  *         ALM1TIME     ALM1_HOUR19    LL_RTC_ALM1_ConfigTime\n
  *         ALM1TIME     ALM1_MINUTE    LL_RTC_ALM1_ConfigTime\n
  *         ALM1TIME     ALM1_SECOND    LL_RTC_ALM1_ConfigTime\n
  *         ALM1TIME     ALM1_CENTISEC  LL_RTC_ALM1_ConfigTime
  * @param  RTCx RTC instance
  * @param  HourFormat This parameter can be one of the following values:
  *         @arg @ref LL_RTC_HOURFORMAT_12
  *         @arg @ref LL_RTC_HOURFORMAT_24
  * @param  HourPeriod This parameter can be one of the following values:
  *         @arg @ref LL_RTC_HOURPERIOD_AM
  *         @arg @ref LL_RTC_HOURPERIOD_PM
  *         @arg @ref LL_RTC_HOURPERIOD_BELOW_20
  *         @arg @ref LL_RTC_HOURPERIOD_20_OR_MORE
  * @param  Hour BCD hour
  * @param  Minute BCD minute, 0x00 .. 0x59
  * @param  Second BCD second, 0x00 .. 0x59
  * @param  CentiSecond BCD centisecond, 0x00 .. 0x99
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_ConfigTime(RTC_TypeDef *RTCx, uint32_t HourFormat, uint32_t HourPeriod,
                                            uint32_t Hour, uint32_t Minute, uint32_t Second,
                                            uint32_t CentiSecond)
{
  WRITE_REG(RTCx->ALM1TIME,
            ((HourFormat != 0UL) ? RTC_ALM1TIME_ALM1_HOUR12_24 : 0UL) |
            ((HourPeriod != 0UL) ? RTC_ALM1TIME_ALM1_H20_PA : 0UL) |
            ((Hour << RTC_ALM1TIME_ALM1_HOUR19_Pos) & RTC_ALM1TIME_ALM1_HOUR19_Msk) |
            ((Minute << RTC_ALM1TIME_ALM1_MINUTE_Pos) & RTC_ALM1TIME_ALM1_MINUTE_Msk) |
            ((Second << RTC_ALM1TIME_ALM1_SECOND_Pos) & RTC_ALM1TIME_ALM1_SECOND_Msk) |
            ((CentiSecond << RTC_ALM1TIME_ALM1_CENTISEC_Pos) & RTC_ALM1TIME_ALM1_CENTISEC_Msk));
}

/**
  * @brief  Set the hour format the alarm 1 hour is expressed in.
  * @note   Separate from RTC_TIME.HOUR12_24. The hardware
  *         compares the alarm hour read in the alarm's format against the
  *         calendar hour read in the calendar's format, so the two have to
  *         agree or the comparison is between different things.
  * @rmtoll ALM1TIME     ALM1_HOUR12_24 LL_RTC_ALM1_SetHourFormat
  * @param  RTCx RTC instance
  * @param  HourFormat This parameter can be one of the following values:
  *         @arg @ref LL_RTC_HOURFORMAT_12
  *         @arg @ref LL_RTC_HOURFORMAT_24
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_SetHourFormat(RTC_TypeDef *RTCx, uint32_t HourFormat)
{
  MODIFY_REG(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_HOUR12_24,
             (HourFormat != 0UL) ? RTC_ALM1TIME_ALM1_HOUR12_24 : 0UL);
}

/**
  * @brief  Get the hour format the alarm 1 hour is expressed in.
  * @rmtoll ALM1TIME     ALM1_HOUR12_24 LL_RTC_ALM1_GetHourFormat
  * @param  RTCx RTC instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RTC_HOURFORMAT_12
  *         @arg @ref LL_RTC_HOURFORMAT_24
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_GetHourFormat(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_HOUR12_24) != 0UL)
          ? LL_RTC_HOURFORMAT_24 : LL_RTC_HOURFORMAT_12);
}

/**
  * @brief  Set the alarm 1 H20_PA bit.
  * @rmtoll ALM1TIME     ALM1_H20_PA   LL_RTC_ALM1_SetHourPeriod
  * @param  RTCx RTC instance
  * @param  HourPeriod This parameter can be one of the following values:
  *         @arg @ref LL_RTC_HOURPERIOD_AM
  *         @arg @ref LL_RTC_HOURPERIOD_PM
  *         @arg @ref LL_RTC_HOURPERIOD_BELOW_20
  *         @arg @ref LL_RTC_HOURPERIOD_20_OR_MORE
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_SetHourPeriod(RTC_TypeDef *RTCx, uint32_t HourPeriod)
{
  MODIFY_REG(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_H20_PA,
             (HourPeriod != 0UL) ? RTC_ALM1TIME_ALM1_H20_PA : 0UL);
}

/**
  * @brief  Get the alarm 1 H20_PA bit.
  * @rmtoll ALM1TIME     ALM1_H20_PA   LL_RTC_ALM1_GetHourPeriod
  * @param  RTCx RTC instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RTC_HOURPERIOD_AM
  *         @arg @ref LL_RTC_HOURPERIOD_PM
  *         @arg @ref LL_RTC_HOURPERIOD_BELOW_20
  *         @arg @ref LL_RTC_HOURPERIOD_20_OR_MORE
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_GetHourPeriod(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_H20_PA) != 0UL)
          ? LL_RTC_HOURPERIOD_PM : LL_RTC_HOURPERIOD_AM);
}

/**
  * @brief  Set the alarm 1 hour, BCD.
  * @rmtoll ALM1TIME     ALM1_HOUR19   LL_RTC_ALM1_SetHour
  * @param  RTCx RTC instance
  * @param  Hour BCD hour, 0x00 .. 0x19
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_SetHour(RTC_TypeDef *RTCx, uint32_t Hour)
{
  MODIFY_REG(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_HOUR19_Msk, Hour << RTC_ALM1TIME_ALM1_HOUR19_Pos);
}

/**
  * @brief  Get the alarm 1 hour, BCD.
  * @rmtoll ALM1TIME     ALM1_HOUR19   LL_RTC_ALM1_GetHour
  * @param  RTCx RTC instance
  * @retval BCD hour, 0x00 .. 0x19
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_GetHour(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_HOUR19_Msk) >> RTC_ALM1TIME_ALM1_HOUR19_Pos);
}

/**
  * @brief  Set the alarm 1 minute, BCD.
  * @rmtoll ALM1TIME     ALM1_MINUTE   LL_RTC_ALM1_SetMinute
  * @param  RTCx RTC instance
  * @param  Minute BCD minute, 0x00 .. 0x59
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_SetMinute(RTC_TypeDef *RTCx, uint32_t Minute)
{
  MODIFY_REG(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_MINUTE_Msk, Minute << RTC_ALM1TIME_ALM1_MINUTE_Pos);
}

/**
  * @brief  Get the alarm 1 minute, BCD.
  * @rmtoll ALM1TIME     ALM1_MINUTE   LL_RTC_ALM1_GetMinute
  * @param  RTCx RTC instance
  * @retval BCD minute, 0x00 .. 0x59
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_GetMinute(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_MINUTE_Msk) >> RTC_ALM1TIME_ALM1_MINUTE_Pos);
}

/**
  * @brief  Set the alarm 1 second, BCD.
  * @rmtoll ALM1TIME     ALM1_SECOND   LL_RTC_ALM1_SetSecond
  * @param  RTCx RTC instance
  * @param  Second BCD second, 0x00 .. 0x59
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_SetSecond(RTC_TypeDef *RTCx, uint32_t Second)
{
  MODIFY_REG(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_SECOND_Msk, Second << RTC_ALM1TIME_ALM1_SECOND_Pos);
}

/**
  * @brief  Get the alarm 1 second, BCD.
  * @rmtoll ALM1TIME     ALM1_SECOND   LL_RTC_ALM1_GetSecond
  * @param  RTCx RTC instance
  * @retval BCD second, 0x00 .. 0x59
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_GetSecond(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_SECOND_Msk) >> RTC_ALM1TIME_ALM1_SECOND_Pos);
}

/**
  * @brief  Set the alarm 1 centisecond, BCD.
  * @note   This is the finest match the part offers; there is no subsecond
  *         register below it.
  * @rmtoll ALM1TIME     ALM1_CENTISEC LL_RTC_ALM1_SetCentiSecond
  * @param  RTCx RTC instance
  * @param  CentiSecond BCD centisecond, 0x00 .. 0x99
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_SetCentiSecond(RTC_TypeDef *RTCx, uint32_t CentiSecond)
{
  MODIFY_REG(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_CENTISEC_Msk,
             CentiSecond << RTC_ALM1TIME_ALM1_CENTISEC_Pos);
}

/**
  * @brief  Get the alarm 1 centisecond, BCD.
  * @rmtoll ALM1TIME     ALM1_CENTISEC LL_RTC_ALM1_GetCentiSecond
  * @param  RTCx RTC instance
  * @retval BCD centisecond, 0x00 .. 0x99
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_GetCentiSecond(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->ALM1TIME, RTC_ALM1TIME_ALM1_CENTISEC_Msk) >> RTC_ALM1TIME_ALM1_CENTISEC_Pos);
}

/**
  * @brief  Write the whole of RTC_ALM1DATE in one access.
  * @note   RTC_ALM1DATE has no century bit: bits 31:30 are reserved,
  *         so an alarm cannot distinguish 2001 from 2101.
  * @rmtoll ALM1DATE     ALM1_YEAR     LL_RTC_ALM1_ConfigDate\n
  *         ALM1DATE     ALM1_MONTH    LL_RTC_ALM1_ConfigDate\n
  *         ALM1DATE     ALM1_DAY      LL_RTC_ALM1_ConfigDate\n
  *         ALM1DATE     ALM1_WEEK     LL_RTC_ALM1_ConfigDate
  * @param  RTCx RTC instance
  * @param  Year BCD year, 0x00 .. 0x99
  * @param  Month BCD month, 0x01 .. 0x12, a value of @ref RTC_LL_EC_MONTH
  * @param  Day BCD day of month, 0x01 .. 0x31
  * @param  WeekDay Binary week counter 0 .. 6, a value of @ref RTC_LL_EC_WEEKDAY
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_ConfigDate(RTC_TypeDef *RTCx, uint32_t Year, uint32_t Month,
                                            uint32_t Day, uint32_t WeekDay)
{
  WRITE_REG(RTCx->ALM1DATE,
            ((Year << RTC_ALM1DATE_ALM1_YEAR_Pos) & RTC_ALM1DATE_ALM1_YEAR_Msk) |
            ((Month << RTC_ALM1DATE_ALM1_MONTH_Pos) & RTC_ALM1DATE_ALM1_MONTH_Msk) |
            ((Day << RTC_ALM1DATE_ALM1_DAY_Pos) & RTC_ALM1DATE_ALM1_DAY_Msk) |
            ((WeekDay << RTC_ALM1DATE_ALM1_WEEK_Pos) & RTC_ALM1DATE_ALM1_WEEK_Msk));
}

/**
  * @brief  Set the alarm 1 year, BCD.
  * @rmtoll ALM1DATE     ALM1_YEAR     LL_RTC_ALM1_SetYear
  * @param  RTCx RTC instance
  * @param  Year BCD year, 0x00 .. 0x99
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_SetYear(RTC_TypeDef *RTCx, uint32_t Year)
{
  MODIFY_REG(RTCx->ALM1DATE, RTC_ALM1DATE_ALM1_YEAR_Msk, Year << RTC_ALM1DATE_ALM1_YEAR_Pos);
}

/**
  * @brief  Get the alarm 1 year, BCD.
  * @rmtoll ALM1DATE     ALM1_YEAR     LL_RTC_ALM1_GetYear
  * @param  RTCx RTC instance
  * @retval BCD year, 0x00 .. 0x99
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_GetYear(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->ALM1DATE, RTC_ALM1DATE_ALM1_YEAR_Msk) >> RTC_ALM1DATE_ALM1_YEAR_Pos);
}

/**
  * @brief  Set the alarm 1 month, BCD.
  * @rmtoll ALM1DATE     ALM1_MONTH    LL_RTC_ALM1_SetMonth
  * @param  RTCx RTC instance
  * @param  Month BCD month, 0x01 .. 0x12, a value of @ref RTC_LL_EC_MONTH
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_SetMonth(RTC_TypeDef *RTCx, uint32_t Month)
{
  MODIFY_REG(RTCx->ALM1DATE, RTC_ALM1DATE_ALM1_MONTH_Msk, Month << RTC_ALM1DATE_ALM1_MONTH_Pos);
}

/**
  * @brief  Get the alarm 1 month, BCD.
  * @rmtoll ALM1DATE     ALM1_MONTH    LL_RTC_ALM1_GetMonth
  * @param  RTCx RTC instance
  * @retval BCD month, 0x01 .. 0x12, a value of @ref RTC_LL_EC_MONTH
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_GetMonth(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->ALM1DATE, RTC_ALM1DATE_ALM1_MONTH_Msk) >> RTC_ALM1DATE_ALM1_MONTH_Pos);
}

/**
  * @brief  Set the alarm 1 day of the month, BCD.
  * @rmtoll ALM1DATE     ALM1_DAY      LL_RTC_ALM1_SetDay
  * @param  RTCx RTC instance
  * @param  Day BCD day, 0x01 .. 0x31
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_SetDay(RTC_TypeDef *RTCx, uint32_t Day)
{
  MODIFY_REG(RTCx->ALM1DATE, RTC_ALM1DATE_ALM1_DAY_Msk, Day << RTC_ALM1DATE_ALM1_DAY_Pos);
}

/**
  * @brief  Get the alarm 1 day of the month, BCD.
  * @rmtoll ALM1DATE     ALM1_DAY      LL_RTC_ALM1_GetDay
  * @param  RTCx RTC instance
  * @retval BCD day, 0x01 .. 0x31
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_GetDay(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->ALM1DATE, RTC_ALM1DATE_ALM1_DAY_Msk) >> RTC_ALM1DATE_ALM1_DAY_Pos);
}

/**
  * @brief  Set the alarm 1 week counter.
  * @note   Binary 0 .. 6 like RTC_DATE.WEEK, never BCD.
  * @rmtoll ALM1DATE     ALM1_WEEK     LL_RTC_ALM1_SetWeekDay
  * @param  RTCx RTC instance
  * @param  WeekDay Binary week counter 0 .. 6, a value of @ref RTC_LL_EC_WEEKDAY
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_SetWeekDay(RTC_TypeDef *RTCx, uint32_t WeekDay)
{
  MODIFY_REG(RTCx->ALM1DATE, RTC_ALM1DATE_ALM1_WEEK_Msk, WeekDay << RTC_ALM1DATE_ALM1_WEEK_Pos);
}

/**
  * @brief  Get the alarm 1 week counter.
  * @rmtoll ALM1DATE     ALM1_WEEK     LL_RTC_ALM1_GetWeekDay
  * @param  RTCx RTC instance
  * @retval Binary week counter, 0 .. 6, a value of @ref RTC_LL_EC_WEEKDAY
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_GetWeekDay(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->ALM1DATE, RTC_ALM1DATE_ALM1_WEEK_Msk) >> RTC_ALM1DATE_ALM1_WEEK_Pos);
}

/**
  * @brief  Set which calendar fields alarm 1 has to match.
  * @note   A set bit means the field is compared, a clear bit means it is
  *         ignored - the opposite of a mask. With every
  *         bit clear the alarm is off whatever ALM1_EN says.
  * @note   ALM1_EN, bit 31 of the same register, is left untouched.
  * @rmtoll ALM1EN       ALM1_EN_CS    LL_RTC_ALM1_SetConditions\n
  *         ALM1EN       ALM1_EN_SEC   LL_RTC_ALM1_SetConditions\n
  *         ALM1EN       ALM1_EN_MIN   LL_RTC_ALM1_SetConditions\n
  *         ALM1EN       ALM1_EN_HOUR  LL_RTC_ALM1_SetConditions\n
  *         ALM1EN       ALM1_EN_WEEK  LL_RTC_ALM1_SetConditions\n
  *         ALM1EN       ALM1_EN_DAY   LL_RTC_ALM1_SetConditions\n
  *         ALM1EN       ALM1_EN_MON   LL_RTC_ALM1_SetConditions\n
  *         ALM1EN       ALM1_EN_YEAR  LL_RTC_ALM1_SetConditions
  * @param  RTCx RTC instance
  * @param  Conditions Combination of @ref RTC_LL_EC_ALM1_CONDITION
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_SetConditions(RTC_TypeDef *RTCx, uint32_t Conditions)
{
  MODIFY_REG(RTCx->ALM1EN, LL_RTC_ALM1_COND_ALL, Conditions & LL_RTC_ALM1_COND_ALL);
}

/**
  * @brief  Get the calendar fields alarm 1 has to match.
  * @rmtoll ALM1EN       ALM1_EN_CS    LL_RTC_ALM1_GetConditions
  * @param  RTCx RTC instance
  * @retval Combination of @ref RTC_LL_EC_ALM1_CONDITION
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_GetConditions(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->ALM1EN, LL_RTC_ALM1_COND_ALL));
}

/**
  * @brief  Add one or more match conditions to alarm 1.
  * @rmtoll ALM1EN       ALM1_EN_CS    LL_RTC_ALM1_EnableCondition
  * @param  RTCx RTC instance
  * @param  Conditions Combination of @ref RTC_LL_EC_ALM1_CONDITION
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_EnableCondition(RTC_TypeDef *RTCx, uint32_t Conditions)
{
  SET_BIT(RTCx->ALM1EN, Conditions & LL_RTC_ALM1_COND_ALL);
}

/**
  * @brief  Remove one or more match conditions from alarm 1.
  * @rmtoll ALM1EN       ALM1_EN_CS    LL_RTC_ALM1_DisableCondition
  * @param  RTCx RTC instance
  * @param  Conditions Combination of @ref RTC_LL_EC_ALM1_CONDITION
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM1_DisableCondition(RTC_TypeDef *RTCx, uint32_t Conditions)
{
  CLEAR_BIT(RTCx->ALM1EN, Conditions & LL_RTC_ALM1_COND_ALL);
}

/**
  * @brief  Check whether all the given match conditions are set.
  * @rmtoll ALM1EN       ALM1_EN_CS    LL_RTC_ALM1_IsEnabledCondition
  * @param  RTCx RTC instance
  * @param  Conditions Combination of @ref RTC_LL_EC_ALM1_CONDITION
  * @retval State of bits (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_ALM1_IsEnabledCondition(const RTC_TypeDef *RTCx, uint32_t Conditions)
{
  return ((READ_BIT(RTCx->ALM1EN, Conditions) == Conditions) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup RTC_LL_EF_Alarm2 Alarm 2, periodic interrupt
  * @{
  */

/**
  * @brief  Enable alarm 2.
  * @note   With ALM2_SETTING left at its reset value of 0 this produces no
  *         interrupt at all. Call
  *         @ref LL_RTC_ALM2_SetPeriod() first.
  * @rmtoll ALM2SETTING  ALM2_EN       LL_RTC_ALM2_Enable
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM2_Enable(RTC_TypeDef *RTCx)
{
  SET_BIT(RTCx->ALM2SETTING, RTC_ALM2SETTING_ALM2_EN);
}

/**
  * @brief  Disable alarm 2.
  * @rmtoll ALM2SETTING  ALM2_EN       LL_RTC_ALM2_Disable
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM2_Disable(RTC_TypeDef *RTCx)
{
  CLEAR_BIT(RTCx->ALM2SETTING, RTC_ALM2SETTING_ALM2_EN);
}

/**
  * @brief  Check whether alarm 2 is enabled.
  * @rmtoll ALM2SETTING  ALM2_EN       LL_RTC_ALM2_IsEnabled
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_ALM2_IsEnabled(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->ALM2SETTING, RTC_ALM2SETTING_ALM2_EN) == RTC_ALM2SETTING_ALM2_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set the alarm 2 interrupt period.
  * @note   This is the periodic wake-up source of the part: there is no
  *         separate wake-up timer with its own counter and prescaler. The
  *         period is one of ten fixed values from 1/128 s to 1 minute;
  *         codes above 9 fall back to one second rather
  *         than being reserved.
  * @note   ALM2_EN, bit 31 of the same register, is left untouched, unlike in
  *         the vendor HAL which writes the whole register.
  * @rmtoll ALM2SETTING  ALM2_SETTING  LL_RTC_ALM2_SetPeriod
  * @param  RTCx RTC instance
  * @param  Period This parameter can be one of the following values:
  *         @arg @ref LL_RTC_ALM2_PERIOD_NONE
  *         @arg @ref LL_RTC_ALM2_PERIOD_1S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_2S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_4S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_8S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_16S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_32S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_64S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_128S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1MIN
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ALM2_SetPeriod(RTC_TypeDef *RTCx, uint32_t Period)
{
  MODIFY_REG(RTCx->ALM2SETTING, RTC_ALM2SETTING_ALM2_SETTING_Msk, Period);
}

/**
  * @brief  Get the alarm 2 interrupt period.
  * @rmtoll ALM2SETTING  ALM2_SETTING  LL_RTC_ALM2_GetPeriod
  * @param  RTCx RTC instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RTC_ALM2_PERIOD_NONE
  *         @arg @ref LL_RTC_ALM2_PERIOD_1S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_2S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_4S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_8S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_16S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_32S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_64S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1_128S
  *         @arg @ref LL_RTC_ALM2_PERIOD_1MIN
  */
__STATIC_INLINE uint32_t LL_RTC_ALM2_GetPeriod(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->ALM2SETTING, RTC_ALM2SETTING_ALM2_SETTING_Msk));
}

/**
  * @}
  */

/** @defgroup RTC_LL_EF_Trim Oscillator trim and validation output
  * @{
  */

/**
  * @brief  Enable the oscillator trim.
  * @note   The trim changes the terminal count of the
  *         low speed clock counter from 32768 to 32768 + TRIM_VALUE, once
  *         every TRIM_MODE period, which pulls a 32.768 kHz source to within
  *         about 5 ppm. A positive TRIM_VALUE makes that second longer, so
  *         the calendar runs slower; a negative one makes it faster (measured
  *         on the board: +100 in the 6 s mode adds 6.2 ms to 12 s, -100
  *         removes 6.2 ms). It is not a smooth calibration - one second of each
  *         period carries the whole correction, the rest are exactly 32768
  *         periods long, and the manual points out that this keeps the minute
  *         boundary independent of the oscillator error.
  * @rmtoll TRIM         TRIM_EN       LL_RTC_EnableTrim
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_EnableTrim(RTC_TypeDef *RTCx)
{
  SET_BIT(RTCx->TRIM, RTC_TRIM_TRIM_EN);
}

/**
  * @brief  Disable the oscillator trim.
  * @rmtoll TRIM         TRIM_EN       LL_RTC_DisableTrim
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DisableTrim(RTC_TypeDef *RTCx)
{
  CLEAR_BIT(RTCx->TRIM, RTC_TRIM_TRIM_EN);
}

/**
  * @brief  Check whether the oscillator trim is enabled.
  * @rmtoll TRIM         TRIM_EN       LL_RTC_IsEnabledTrim
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsEnabledTrim(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->TRIM, RTC_TRIM_TRIM_EN) == RTC_TRIM_TRIM_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set how often the trim is applied.
  * @note   The same TRIM_VALUE is worth ten times as much in the 6 s mode as
  *         in the 60 s mode, because it is applied ten times as often.
  *         The manual recommends the
  *         shortest period that reaches the wanted error, so that the
  *         correction arrives in small frequent steps.
  * @rmtoll TRIM         TRIM_MODE     LL_RTC_SetTrimMode
  * @param  RTCx RTC instance
  * @param  TrimMode This parameter can be one of the following values:
  *         @arg @ref LL_RTC_TRIM_MODE_EVERY_60S
  *         @arg @ref LL_RTC_TRIM_MODE_EVERY_30S
  *         @arg @ref LL_RTC_TRIM_MODE_EVERY_15S
  *         @arg @ref LL_RTC_TRIM_MODE_EVERY_6S
  * @retval None
  */
__STATIC_INLINE void LL_RTC_SetTrimMode(RTC_TypeDef *RTCx, uint32_t TrimMode)
{
  MODIFY_REG(RTCx->TRIM, RTC_TRIM_TRIM_MODE_Msk, TrimMode);
}

/**
  * @brief  Get how often the trim is applied.
  * @rmtoll TRIM         TRIM_MODE     LL_RTC_GetTrimMode
  * @param  RTCx RTC instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RTC_TRIM_MODE_EVERY_60S
  *         @arg @ref LL_RTC_TRIM_MODE_EVERY_30S
  *         @arg @ref LL_RTC_TRIM_MODE_EVERY_15S
  *         @arg @ref LL_RTC_TRIM_MODE_EVERY_6S
  */
__STATIC_INLINE uint32_t LL_RTC_GetTrimMode(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TRIM, RTC_TRIM_TRIM_MODE_Msk));
}

/**
  * @brief  Set the signed trim correction.
  * @note   8-bit two's complement, so -1 is 0xFF and -128 is 0x80.
  *         Positive slows the calendar down, negative speeds it up.
  *         Use @ref __LL_RTC_TRIM_FROM_SIGNED() to
  *         build it from a signed number of clock periods or
  *         @ref LL_RTC_CalcTrimValue() to build it from a measured error.
  * @rmtoll TRIM         TRIM_VALUE    LL_RTC_SetTrimValue
  * @param  RTCx RTC instance
  * @param  TrimValue Two's complement field value, 0x00 .. 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_RTC_SetTrimValue(RTC_TypeDef *RTCx, uint32_t TrimValue)
{
  MODIFY_REG(RTCx->TRIM, RTC_TRIM_TRIM_VALUE_Msk, TrimValue << RTC_TRIM_TRIM_VALUE_Pos);
}

/**
  * @brief  Get the signed trim correction as the raw field.
  * @note   Convert it with @ref __LL_RTC_TRIM_TO_SIGNED().
  * @rmtoll TRIM         TRIM_VALUE    LL_RTC_GetTrimValue
  * @param  RTCx RTC instance
  * @retval Two's complement field value, 0x00 .. 0xFF
  */
__STATIC_INLINE uint32_t LL_RTC_GetTrimValue(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TRIM, RTC_TRIM_TRIM_VALUE_Msk) >> RTC_TRIM_TRIM_VALUE_Pos);
}

/**
  * @brief  Set the trim period and value together and enable the trim.
  * @note   One write to RTC_TRIM, leaving the VLD_ON_O fields alone. This is
  *         step 5 of the manual's trim calibration procedure.
  * @rmtoll TRIM         TRIM_MODE     LL_RTC_ConfigTrim\n
  *         TRIM         TRIM_VALUE    LL_RTC_ConfigTrim\n
  *         TRIM         TRIM_EN       LL_RTC_ConfigTrim
  * @param  RTCx RTC instance
  * @param  TrimMode A value of @ref RTC_LL_EC_TRIM_MODE
  * @param  TrimValue Two's complement field value, 0x00 .. 0xFF
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ConfigTrim(RTC_TypeDef *RTCx, uint32_t TrimMode, uint32_t TrimValue)
{
  MODIFY_REG(RTCx->TRIM,
             RTC_TRIM_TRIM_MODE_Msk | RTC_TRIM_TRIM_VALUE_Msk | RTC_TRIM_TRIM_EN,
             TrimMode | ((TrimValue << RTC_TRIM_TRIM_VALUE_Pos) & RTC_TRIM_TRIM_VALUE_Msk) |
             RTC_TRIM_TRIM_EN);
}

/**
  * @brief  Enable the trim validation output VLD_ON_O.
  * @note   VLD_ON_O leaves the part on PC5 alternate function 0
  *         and goes high for the length
  *         @ref LL_RTC_SetCalibOutputMode() picks. It is a measurement aid
  *         for comparing the oscillator with an external reference. It is
  *         the only RTC output pin: there is no alarm output and no polarity
  *         bit anywhere in the manual's RTC register descriptions.
  * @rmtoll TRIM         VLD_EN        LL_RTC_EnableCalibOutput
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_EnableCalibOutput(RTC_TypeDef *RTCx)
{
  SET_BIT(RTCx->TRIM, RTC_TRIM_VLD_EN);
}

/**
  * @brief  Disable the trim validation output VLD_ON_O.
  * @rmtoll TRIM         VLD_EN        LL_RTC_DisableCalibOutput
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DisableCalibOutput(RTC_TypeDef *RTCx)
{
  CLEAR_BIT(RTCx->TRIM, RTC_TRIM_VLD_EN);
}

/**
  * @brief  Check whether the trim validation output is enabled.
  * @rmtoll TRIM         VLD_EN        LL_RTC_IsEnabledCalibOutput
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsEnabledCalibOutput(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->TRIM, RTC_TRIM_VLD_EN) == RTC_TRIM_VLD_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set how long VLD_ON_O stays high.
  * @note   A separate field from TRIM_MODE even though the four durations
  *         match.
  * @rmtoll TRIM         VLD_MODE      LL_RTC_SetCalibOutputMode
  * @param  RTCx RTC instance
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_RTC_CALIBOUTPUT_MODE_60S
  *         @arg @ref LL_RTC_CALIBOUTPUT_MODE_30S
  *         @arg @ref LL_RTC_CALIBOUTPUT_MODE_15S
  *         @arg @ref LL_RTC_CALIBOUTPUT_MODE_6S
  * @retval None
  */
__STATIC_INLINE void LL_RTC_SetCalibOutputMode(RTC_TypeDef *RTCx, uint32_t Mode)
{
  MODIFY_REG(RTCx->TRIM, RTC_TRIM_VLD_MODE_Msk, Mode);
}

/**
  * @brief  Get how long VLD_ON_O stays high.
  * @rmtoll TRIM         VLD_MODE      LL_RTC_GetCalibOutputMode
  * @param  RTCx RTC instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RTC_CALIBOUTPUT_MODE_60S
  *         @arg @ref LL_RTC_CALIBOUTPUT_MODE_30S
  *         @arg @ref LL_RTC_CALIBOUTPUT_MODE_15S
  *         @arg @ref LL_RTC_CALIBOUTPUT_MODE_6S
  */
__STATIC_INLINE uint32_t LL_RTC_GetCalibOutputMode(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TRIM, RTC_TRIM_VLD_MODE_Msk));
}

/**
  * @}
  */

/** @defgroup RTC_LL_EF_Tamper Tamper detector
  * @{
  */

/**
  * @brief  Enable the tamper detector on TAMPER_IN.
  * @note   Last step of the manual's tamper configuration flow: configure the trigger, clear the
  *         counter, enable the interrupt, then enable the detector.
  * @note   TAMP_EDGE codes 5 to 7 disable the detector whatever this bit says.
  * @note   TAMPER_IN is PC13, which has to be an input first
  *         (um324xf_ll_gpio.h). To have a tamper
  *         event wake the part from DeepStandby, also set
  *         LL_PMU_WAKEUP_EVENT_RTC_TAMPER through
  *         LL_PMU_EnableWakeUpSource() of um324xf_ll_pmu.h.
  * @rmtoll TAMPCTRL     TAMP_EN       LL_RTC_TAMP_Enable
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TAMP_Enable(RTC_TypeDef *RTCx)
{
  SET_BIT(RTCx->TAMPCTRL, RTC_TAMPCTRL_TAMP_EN);
}

/**
  * @brief  Disable the tamper detector.
  * @rmtoll TAMPCTRL     TAMP_EN       LL_RTC_TAMP_Disable
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TAMP_Disable(RTC_TypeDef *RTCx)
{
  CLEAR_BIT(RTCx->TAMPCTRL, RTC_TAMPCTRL_TAMP_EN);
}

/**
  * @brief  Check whether the tamper detector is enabled.
  * @rmtoll TAMPCTRL     TAMP_EN       LL_RTC_TAMP_IsEnabled
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_TAMP_IsEnabled(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->TAMPCTRL, RTC_TAMPCTRL_TAMP_EN) == RTC_TAMPCTRL_TAMP_EN) ? 1UL : 0UL);
}

/**
  * @brief  Set the event on TAMPER_IN that counts as tampering.
  * @note   Three bits at position 1, not a pair of independent edge enables.
  *         The debounce filter only applies to the two
  *         level codes; the three edge codes ignore it.
  * @note   The vendor HAL writes this field through the debounce mask, which
  *         means it never reaches TAMP_EDGE at all. Use this function or
  *         @ref LL_RTC_TAMP_Config().
  * @rmtoll TAMPCTRL     TAMP_EDGE     LL_RTC_TAMP_SetTrigger
  * @param  RTCx RTC instance
  * @param  Trigger This parameter can be one of the following values:
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_RISING
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_FALLING
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_BOTHEDGE
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_HIGHLEVEL
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_LOWLEVEL
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_DISABLED
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TAMP_SetTrigger(RTC_TypeDef *RTCx, uint32_t Trigger)
{
  MODIFY_REG(RTCx->TAMPCTRL, RTC_TAMPCTRL_TAMP_EDGE_Msk, Trigger);
}

/**
  * @brief  Get the event on TAMPER_IN that counts as tampering.
  * @rmtoll TAMPCTRL     TAMP_EDGE     LL_RTC_TAMP_GetTrigger
  * @param  RTCx RTC instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_RISING
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_FALLING
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_BOTHEDGE
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_HIGHLEVEL
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_LOWLEVEL
  *         @arg @ref LL_RTC_TAMPER_TRIGGER_DISABLED
  */
__STATIC_INLINE uint32_t LL_RTC_TAMP_GetTrigger(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TAMPCTRL, RTC_TAMPCTRL_TAMP_EDGE_Msk));
}

/**
  * @brief  Set the tamper debounce time.
  * @note   A level shorter than this is filtered out; it does nothing in the
  *         three edge modes. The field resets to
  *         3, the 6 ms setting, not to 0.
  * @rmtoll TAMPCTRL     TAMP_DBNC     LL_RTC_TAMP_SetFilter
  * @param  RTCx RTC instance
  * @param  Filter This parameter can be one of the following values:
  *         @arg @ref LL_RTC_TAMPER_FILTER_NONE
  *         @arg @ref LL_RTC_TAMPER_FILTER_2MS
  *         @arg @ref LL_RTC_TAMPER_FILTER_4MS
  *         @arg @ref LL_RTC_TAMPER_FILTER_6MS
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TAMP_SetFilter(RTC_TypeDef *RTCx, uint32_t Filter)
{
  MODIFY_REG(RTCx->TAMPCTRL, RTC_TAMPCTRL_TAMP_DBNC_Msk, Filter);
}

/**
  * @brief  Get the tamper debounce time.
  * @rmtoll TAMPCTRL     TAMP_DBNC     LL_RTC_TAMP_GetFilter
  * @param  RTCx RTC instance
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_RTC_TAMPER_FILTER_NONE
  *         @arg @ref LL_RTC_TAMPER_FILTER_2MS
  *         @arg @ref LL_RTC_TAMPER_FILTER_4MS
  *         @arg @ref LL_RTC_TAMPER_FILTER_6MS
  */
__STATIC_INLINE uint32_t LL_RTC_TAMP_GetFilter(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TAMPCTRL, RTC_TAMPCTRL_TAMP_DBNC_Msk));
}

/**
  * @brief  Set the tamper trigger and debounce time in one access.
  * @note   Step 9 of the manual's tamper configuration flow. TAMP_EN and the write-only
  *         TAMP_CNT_CLR strobe are left alone, so this does not enable the
  *         detector and does not clear the counter.
  * @rmtoll TAMPCTRL     TAMP_EDGE     LL_RTC_TAMP_Config\n
  *         TAMPCTRL     TAMP_DBNC     LL_RTC_TAMP_Config
  * @param  RTCx RTC instance
  * @param  Trigger A value of @ref RTC_LL_EC_TAMPER_TRIGGER
  * @param  Filter A value of @ref RTC_LL_EC_TAMPER_FILTER
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TAMP_Config(RTC_TypeDef *RTCx, uint32_t Trigger, uint32_t Filter)
{
  MODIFY_REG(RTCx->TAMPCTRL,
             RTC_TAMPCTRL_TAMP_EDGE_Msk | RTC_TAMPCTRL_TAMP_DBNC_Msk,
             Trigger | Filter);
}

/**
  * @brief  Clear the tamper event counter.
  * @note   TAMP_CNT_CLR is a write-only strobe and TAMP_CNT is read-only, so
  *         this is the only way to bring the count back to zero
  *         (RTC_TAMPCTRL bit 6). Writing it as part of a
  *         read-modify-write of RTC_TAMPCTRL is harmless because the bit
  *         always reads zero.
  * @rmtoll TAMPCTRL     TAMP_CNT_CLR  LL_RTC_TAMP_ClearCounter
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_TAMP_ClearCounter(RTC_TypeDef *RTCx)
{
  SET_BIT(RTCx->TAMPCTRL, RTC_TAMPCTRL_TAMP_CNT_CLR);
}

/**
  * @brief  Get the number of tamper events recorded.
  * @note   Saturates: 0x3F means 63 events or more, and the count does not
  *         wrap. It keeps counting on VBAT alone, when
  *         the interrupt cannot be raised, so reading it
  *         after the main supply comes back is how a tamper during battery
  *         operation is noticed.
  * @rmtoll TAMPCNT      TAMP_CNT      LL_RTC_TAMP_GetCounter
  * @param  RTCx RTC instance
  * @retval 0 .. @ref LL_RTC_TAMPER_COUNT_MAX
  */
__STATIC_INLINE uint32_t LL_RTC_TAMP_GetCounter(const RTC_TypeDef *RTCx)
{
  return (READ_BIT(RTCx->TAMPCNT, RTC_TAMPCNT_TAMP_CNT_Msk) >> RTC_TAMPCNT_TAMP_CNT_Pos);
}

/**
  * @brief  Get the raw time stamp word of one of the three recorded events.
  * @note   Read-only and not behind the RTC_ACCESS read window: the stamp is
  *         static once written, so no latch is needed.
  * @note   Narrower than RTC_TIME. Bits 7:0 are reserved, so there is no
  *         centisecond, and there is no format bit either - the hour is in
  *         whatever format RTC_TIME.HOUR12_24 holds when it is read.
  * @rmtoll TAMP1TIME    TAMP1_HOUR19  LL_RTC_TAMP_GetTimeStampTime\n
  *         TAMP2TIME    TAMP2_HOUR19  LL_RTC_TAMP_GetTimeStampTime\n
  *         TAMP3TIME    TAMP3_HOUR19  LL_RTC_TAMP_GetTimeStampTime
  * @param  RTCx RTC instance
  * @param  TimeStamp This parameter can be one of the following values:
  *         @arg @ref LL_RTC_TAMPER_TIMESTAMP_1
  *         @arg @ref LL_RTC_TAMPER_TIMESTAMP_2
  *         @arg @ref LL_RTC_TAMPER_TIMESTAMP_3
  * @retval Raw RTC_TAMPxTIME word
  */
__STATIC_INLINE uint32_t LL_RTC_TAMP_GetTimeStampTime(const RTC_TypeDef *RTCx, uint32_t TimeStamp)
{
  return (READ_REG(__LL_RTC_TAMP_TIME_REG(RTCx, TimeStamp)));
}

/**
  * @brief  Get the raw date stamp word of one of the three recorded events.
  * @note   Narrower than RTC_DATE: bits 7:0 and 31:30 are reserved, so there
  *         is no week counter and no century.
  * @rmtoll TAMP1DATE    TAMP1_DAY     LL_RTC_TAMP_GetTimeStampDate\n
  *         TAMP2DATE    TAMP2_DAY     LL_RTC_TAMP_GetTimeStampDate\n
  *         TAMP3DATE    TAMP3_DAY     LL_RTC_TAMP_GetTimeStampDate
  * @param  RTCx RTC instance
  * @param  TimeStamp This parameter can be one of the following values:
  *         @arg @ref LL_RTC_TAMPER_TIMESTAMP_1
  *         @arg @ref LL_RTC_TAMPER_TIMESTAMP_2
  *         @arg @ref LL_RTC_TAMPER_TIMESTAMP_3
  * @retval Raw RTC_TAMPxDATE word
  */
__STATIC_INLINE uint32_t LL_RTC_TAMP_GetTimeStampDate(const RTC_TypeDef *RTCx, uint32_t TimeStamp)
{
  return (READ_REG(__LL_RTC_TAMP_DATE_REG(RTCx, TimeStamp)));
}

/**
  * @}
  */

/** @defgroup RTC_LL_EF_Backup Backup registers
  * @{
  */

/**
  * @brief  Write one backup register.
  * @note   20 plain 32-bit R/W words, 80 bytes in all. No key protects them and a tamper event does not erase
  *         them on this part.
  * @note   They keep their contents while VBAT powers the BBU, which is what
  *         the manual demonstrates: write, power VDDH down and up, read
  *         the same values back. That needs PMU_SASR.BAT_SEL set,
  *         LL_PMU_EnableBatteryPresent() of um324xf_ll_pmu.h.
  * @rmtoll BKREG        BKREG         LL_RTC_BKP_SetRegister
  * @param  RTCx RTC instance
  * @param  Index Backup register number, 0 .. @ref LL_RTC_BKP_COUNT - 1
  * @param  Data Value to store
  * @retval None
  */
__STATIC_INLINE void LL_RTC_BKP_SetRegister(RTC_TypeDef *RTCx, uint32_t Index, uint32_t Data)
{
  WRITE_REG(RTCx->BKREG[Index], Data);
}

/**
  * @brief  Read one backup register.
  * @rmtoll BKREG        BKREG         LL_RTC_BKP_GetRegister
  * @param  RTCx RTC instance
  * @param  Index Backup register number, 0 .. @ref LL_RTC_BKP_COUNT - 1
  * @retval Stored value
  */
__STATIC_INLINE uint32_t LL_RTC_BKP_GetRegister(const RTC_TypeDef *RTCx, uint32_t Index)
{
  return (READ_REG(RTCx->BKREG[Index]));
}

/**
  * @}
  */

/** @defgroup RTC_LL_EF_Test Counter increment test
  * @{
  */

/**
  * @brief  Enable the counter increment test mode.
  * @note   Note 1 of the manual's RTC_TEST description: TEST_EN has to already be 1 when an
  *         increment bit is written. Increment bits written in the same
  *         access that takes TEST_EN from 0 to 1 are discarded, which is why
  *         this and @ref LL_RTC_IncrementCounter() are two separate calls.
  * @note   This is a debug aid. A design that leaves TEST_EN set in the field
  *         has a calendar that any stray write to RTC_TEST can move.
  * @rmtoll TEST         TEST_EN       LL_RTC_EnableTest
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_EnableTest(RTC_TypeDef *RTCx)
{
  SET_BIT(RTCx->TEST, RTC_TEST_TEST_EN);
}

/**
  * @brief  Disable the counter increment test mode.
  * @rmtoll TEST         TEST_EN       LL_RTC_DisableTest
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DisableTest(RTC_TypeDef *RTCx)
{
  CLEAR_BIT(RTCx->TEST, RTC_TEST_TEST_EN);
}

/**
  * @brief  Check whether the counter increment test mode is enabled.
  * @rmtoll TEST         TEST_EN       LL_RTC_IsEnabledTest
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsEnabledTest(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->TEST, RTC_TEST_TEST_EN) == RTC_TEST_TEST_EN) ? 1UL : 0UL);
}

/**
  * @brief  Step one or more calendar counters by hand.
  * @note   @ref LL_RTC_EnableTest() must have been called in an earlier
  *         access (RTC_TEST description, note 1). The increment bits are
  *         write-only strobes, so this writes them together with TEST_EN
  *         rather than read-modify-writing the register.
  * @note   Whatever combination is given, SECOND is incremented exactly once
  *         (note 2), carries propagate upwards (note 3), a DAY increment also
  *         steps WEEK and a MONTH increment does not (note 4).
  * @rmtoll TEST         SEC_CNT_UP    LL_RTC_IncrementCounter\n
  *         TEST         MIN_CNT_UP    LL_RTC_IncrementCounter\n
  *         TEST         HR_CNT_UP     LL_RTC_IncrementCounter\n
  *         TEST         DAY_CNT_UP    LL_RTC_IncrementCounter\n
  *         TEST         MON_CNT_UP    LL_RTC_IncrementCounter
  * @param  RTCx RTC instance
  * @param  Counters Combination of @ref RTC_LL_EC_TEST_COUNTER
  * @retval None
  */
__STATIC_INLINE void LL_RTC_IncrementCounter(RTC_TypeDef *RTCx, uint32_t Counters)
{
  WRITE_REG(RTCx->TEST, RTC_TEST_TEST_EN | Counters);
}

/**
  * @}
  */

/** @defgroup RTC_LL_EF_IT_Management Interrupt management
  * @{
  */

/**
  * @brief  Enable the alarm 1 interrupt request.
  * @rmtoll INTEN        ALM1_INT_EN   LL_RTC_EnableIT_ALM1
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_EnableIT_ALM1(RTC_TypeDef *RTCx)
{
  SET_BIT(RTCx->INTEN, RTC_INTEN_ALM1_INT_EN);
}

/**
  * @brief  Disable the alarm 1 interrupt request.
  * @note   This only masks RTC_INTSTA. A status bit already set stays set
  *         until RTC_INTCLR clears it.
  * @rmtoll INTEN        ALM1_INT_EN   LL_RTC_DisableIT_ALM1
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DisableIT_ALM1(RTC_TypeDef *RTCx)
{
  CLEAR_BIT(RTCx->INTEN, RTC_INTEN_ALM1_INT_EN);
}

/**
  * @brief  Check whether the alarm 1 interrupt request is enabled.
  * @rmtoll INTEN        ALM1_INT_EN   LL_RTC_IsEnabledIT_ALM1
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsEnabledIT_ALM1(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->INTEN, RTC_INTEN_ALM1_INT_EN) == RTC_INTEN_ALM1_INT_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the alarm 2 interrupt request.
  * @rmtoll INTEN        ALM2_INT_EN   LL_RTC_EnableIT_ALM2
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_EnableIT_ALM2(RTC_TypeDef *RTCx)
{
  SET_BIT(RTCx->INTEN, RTC_INTEN_ALM2_INT_EN);
}

/**
  * @brief  Disable the alarm 2 interrupt request.
  * @rmtoll INTEN        ALM2_INT_EN   LL_RTC_DisableIT_ALM2
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DisableIT_ALM2(RTC_TypeDef *RTCx)
{
  CLEAR_BIT(RTCx->INTEN, RTC_INTEN_ALM2_INT_EN);
}

/**
  * @brief  Check whether the alarm 2 interrupt request is enabled.
  * @rmtoll INTEN        ALM2_INT_EN   LL_RTC_IsEnabledIT_ALM2
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsEnabledIT_ALM2(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->INTEN, RTC_INTEN_ALM2_INT_EN) == RTC_INTEN_ALM2_INT_EN) ? 1UL : 0UL);
}

/**
  * @brief  Enable the tamper interrupt request.
  * @note   In battery backup mode the logic supply is off and the request is
  *         ignored, although the event is still counted and stamped.
  * @rmtoll INTEN        TAMP_INT_EN   LL_RTC_EnableIT_TAMP
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_EnableIT_TAMP(RTC_TypeDef *RTCx)
{
  SET_BIT(RTCx->INTEN, RTC_INTEN_TAMP_INT_EN);
}

/**
  * @brief  Disable the tamper interrupt request.
  * @rmtoll INTEN        TAMP_INT_EN   LL_RTC_DisableIT_TAMP
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_DisableIT_TAMP(RTC_TypeDef *RTCx)
{
  CLEAR_BIT(RTCx->INTEN, RTC_INTEN_TAMP_INT_EN);
}

/**
  * @brief  Check whether the tamper interrupt request is enabled.
  * @rmtoll INTEN        TAMP_INT_EN   LL_RTC_IsEnabledIT_TAMP
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsEnabledIT_TAMP(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->INTEN, RTC_INTEN_TAMP_INT_EN) == RTC_INTEN_TAMP_INT_EN) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup RTC_LL_EF_FLAG_Management Flag management
  * @{
  */

/**
  * @brief  Check the raw alarm 1 flag.
  * @note   RTC_INTRAW is read-only and shows the event whether or not the
  *         interrupt is enabled. It is still latched: it
  *         holds until RTC_INTCLR clears it.
  * @rmtoll INTRAW       ALM1_INT_RAW  LL_RTC_IsActiveFlag_ALM1
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsActiveFlag_ALM1(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->INTRAW, RTC_INTRAW_ALM1_INT_RAW) == RTC_INTRAW_ALM1_INT_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw alarm 2 flag.
  * @rmtoll INTRAW       ALM2_INT_RAW  LL_RTC_IsActiveFlag_ALM2
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsActiveFlag_ALM2(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->INTRAW, RTC_INTRAW_ALM2_INT_RAW) == RTC_INTRAW_ALM2_INT_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Check the raw tamper flag.
  * @rmtoll INTRAW       TAMP_INT_RAW  LL_RTC_IsActiveFlag_TAMP
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsActiveFlag_TAMP(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->INTRAW, RTC_INTRAW_TAMP_INT_RAW) == RTC_INTRAW_TAMP_INT_RAW) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked alarm 1 flag, the one that reaches the core.
  * @note   RTC_INTSTA is RTC_INTRAW after the RTC_INTEN mask and is read-only.
  *         This is what an interrupt handler should
  *         test.
  * @rmtoll INTSTA       ALM1_INT_STA  LL_RTC_IsActiveFlag_IT_ALM1
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsActiveFlag_IT_ALM1(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->INTSTA, RTC_INTSTA_ALM1_INT_STA) == RTC_INTSTA_ALM1_INT_STA) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked alarm 2 flag.
  * @rmtoll INTSTA       ALM2_INT_STA  LL_RTC_IsActiveFlag_IT_ALM2
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsActiveFlag_IT_ALM2(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->INTSTA, RTC_INTSTA_ALM2_INT_STA) == RTC_INTSTA_ALM2_INT_STA) ? 1UL : 0UL);
}

/**
  * @brief  Check the masked tamper flag.
  * @rmtoll INTSTA       TAMP_INT_STA  LL_RTC_IsActiveFlag_IT_TAMP
  * @param  RTCx RTC instance
  * @retval State of bit (1 or 0)
  */
__STATIC_INLINE uint32_t LL_RTC_IsActiveFlag_IT_TAMP(const RTC_TypeDef *RTCx)
{
  return ((READ_BIT(RTCx->INTSTA, RTC_INTSTA_TAMP_INT_STA) == RTC_INTSTA_TAMP_INT_STA) ? 1UL : 0UL);
}

/**
  * @brief  Clear the alarm 1 flag.
  * @note   RTC_INTCLR is write-only and write-1-to-clear; it never reads back
  *         what was written. One write clears the bit in
  *         both RTC_INTRAW and RTC_INTSTA.
  * @rmtoll INTCLR       ALM1_INT_CLR  LL_RTC_ClearFlag_ALM1
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ClearFlag_ALM1(RTC_TypeDef *RTCx)
{
  WRITE_REG(RTCx->INTCLR, RTC_INTCLR_ALM1_INT_CLR);
}

/**
  * @brief  Clear the alarm 2 flag.
  * @rmtoll INTCLR       ALM2_INT_CLR  LL_RTC_ClearFlag_ALM2
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ClearFlag_ALM2(RTC_TypeDef *RTCx)
{
  WRITE_REG(RTCx->INTCLR, RTC_INTCLR_ALM2_INT_CLR);
}

/**
  * @brief  Clear the tamper flag.
  * @note   This clears the interrupt flag only. The tamper event counter is
  *         a separate thing and needs @ref LL_RTC_TAMP_ClearCounter().
  * @rmtoll INTCLR       TAMP_INT_CLR  LL_RTC_ClearFlag_TAMP
  * @param  RTCx RTC instance
  * @retval None
  */
__STATIC_INLINE void LL_RTC_ClearFlag_TAMP(RTC_TypeDef *RTCx)
{
  WRITE_REG(RTCx->INTCLR, RTC_INTCLR_TAMP_INT_CLR);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup RTC_LL_EF_Init Initialization and de-initialization functions
  * @{
  */
ErrorStatus LL_RTC_Init(RTC_TypeDef *RTCx, const LL_RTC_InitTypeDef *RTC_InitStruct);
ErrorStatus LL_RTC_DeInit(RTC_TypeDef *RTCx);
void        LL_RTC_StructInit(LL_RTC_InitTypeDef *RTC_InitStruct);
ErrorStatus LL_RTC_TIME_Init(RTC_TypeDef *RTCx, uint32_t Format, const LL_RTC_TimeTypeDef *RTC_TimeStruct);
void        LL_RTC_TIME_StructInit(LL_RTC_TimeTypeDef *RTC_TimeStruct);
ErrorStatus LL_RTC_DATE_Init(RTC_TypeDef *RTCx, uint32_t Format, const LL_RTC_DateTypeDef *RTC_DateStruct);
void        LL_RTC_DATE_StructInit(LL_RTC_DateTypeDef *RTC_DateStruct);
ErrorStatus LL_RTC_ALM1_Init(RTC_TypeDef *RTCx, uint32_t Format, const LL_RTC_AlarmTypeDef *RTC_AlarmStruct);
void        LL_RTC_ALM1_StructInit(LL_RTC_AlarmTypeDef *RTC_AlarmStruct);
void        LL_RTC_GetDateTime(RTC_TypeDef *RTCx, uint32_t Format,
                               LL_RTC_TimeTypeDef *RTC_TimeStruct, LL_RTC_DateTypeDef *RTC_DateStruct);
void        LL_RTC_TAMP_GetTimeStamp(const RTC_TypeDef *RTCx, uint32_t TimeStamp, uint32_t Format,
                                     LL_RTC_TimeTypeDef *RTC_TimeStruct, LL_RTC_DateTypeDef *RTC_DateStruct);
uint32_t    LL_RTC_CalcTrimValue(int32_t TargetPpb, uint32_t TrimMode);
int32_t     LL_RTC_CalcTrimPpb(uint32_t TrimValue, uint32_t TrimMode);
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

#endif /* defined (RTC) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_RTC_H */
