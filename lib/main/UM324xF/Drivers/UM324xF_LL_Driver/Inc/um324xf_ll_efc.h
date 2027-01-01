/*
 * Copyright (c) 2026 Unicmicro
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/**
  ******************************************************************************
  * @file    um324xf_ll_efc.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of EFC (embedded Flash controller) LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL EFC driver contains a set of generic APIs that can be used to
    configure the embedded Flash controller of the UM324xF:
      (+) Timing: read wait cycles (latency), program / erase time base,
          extra read cycles (EFC_TIME, key protected)
      (+) Program / erase unlock (EFC_SEC), operation mode and verify
          options (EFC_CTRL), status and last operation address
      (+) Interrupt flags and enables (operation done, low voltage,
          program / erase verify failure)
      (+) Flash behaviour in low power modes (EFC_LPCR)
      (+) Word program, page erase, mass erase and latency-for-HCLK helpers
          (USE_FULL_LL_DRIVER)

    [..]
    UM324xF specifics:
      (+) The Flash main area is 512 KB at 0x00000000 (alias 0x08000000):
          64 pages of 8 KB. The user option area is at
          0x04000000..0x04001FFF and the OTP area at 0x04002000..0x04003FFF
          (not erasable).
      (+) EFC_TIME and EFC_LPCR are written in one go together with the key
          0xA5 in their REGWE field; the driver adds the key itself.
      (+) EFC_TIME.FREQ must hold (EFC clock in MHz) - 1 before any program,
          erase or low power entry; RWAITCYC must match the manual's read wait cycle table
          (0: < 50 MHz, 1: 50..100, 2: 100..150, 3: 150..200, 4: 200..250,
          5: 250..300, 6: 300..336 MHz, the vendor maximum HCLK; the manual
          table stops at 300 MHz). Raise the timing BEFORE raising the clock
          and lower it AFTER lowering the clock.
      (+) Program / erase need EFC_SEC = 0x55AAAA55; the controller locks
          itself again when the operation starts. Only one of PROGS /
          CONPROGS / PERASES / MERASES may be set at a time.
      (+) EFC_KEYCTRL (offset 0x20) exists in the official device header but is
          not documented in the manual; this driver does not touch it.
      (+) ICACHE / DCACHE do not follow a program or erase: with a cache on,
          restart it after changing the Flash (UM 4.3.2.2: disable, wait for
          LL_CACHE_STATE_OFF, enable, wait for LL_CACHE_STATE_ON), otherwise
          stale data is read (seen on the board, 2026-10-11). This driver
          does not touch the caches: call LL_CACHE_Restart(ICACHE) and
          LL_CACHE_Restart(DCACHE) (um324xf_ll_system.h).
      (+) The main area can also be programmed / erased through its 0x08000000
          alias (checked on the board, 2026-10-11).
      (+) LL_PLL_ConfigSystemClock_XTH() / _RCH() already set EFC_TIME for
          the new HCLK.

  @endverbatim
  ******************************************************************************
  */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_EFC_H
#define UM324XF_LL_EFC_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined(EFC)

/** @defgroup EFC_LL EFC
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/* Private macros ------------------------------------------------------------*/
/* Exported types ------------------------------------------------------------*/
/* Exported constants --------------------------------------------------------*/
/** @defgroup EFC_LL_Exported_Constants EFC Exported Constants
  * @{
  */

/** @defgroup EFC_LL_EC_KEY Keys
  * @{
  */
#define LL_EFC_UNLOCK_KEY                  0x55AAAA55U                             /*!< Written to EFC_SEC: program / erase allowed */
#define LL_EFC_LOCK_KEY                    0x55AA0000U                             /*!< Written to EFC_SEC: program / erase locked */
#define LL_EFC_REG_WRITE_KEY               (0xA5U << EFC_TIME_REGWE_Pos)           /*!< REGWE key for EFC_TIME and EFC_LPCR */
/**
  * @}
  */

/** @defgroup EFC_LL_EC_MEMORY Flash geometry
  * @{
  */
#define LL_EFC_MAIN_BASE                   FLASH_BASE                              /*!< Main area start (0x00000000; 0x08000000 is an alias) */
#define LL_EFC_MAIN_SIZE                   0x00080000U                             /*!< 512 KB main area */
#define LL_EFC_PAGE_SIZE                   0x00002000U                             /*!< 8 KB per page */
#define LL_EFC_PAGE_COUNT                  64U                                     /*!< 64 pages */
#define LL_EFC_CONTPROG_BLOCK_SIZE         0x00000200U                             /*!< Continuous programming works inside a 512-byte aligned block */
#define LL_EFC_USER_BASE                   0x04000000U                             /*!< User option area start */
#define LL_EFC_USER_SIZE                   0x00002000U                             /*!< 8 KB user option area */
#define LL_EFC_OTP_BASE                    0x04002000U                             /*!< OTP area start (not erasable) */
#define LL_EFC_OTP_SIZE                    0x00002000U                             /*!< 8 KB OTP area: 31 x 256-byte blocks + lock control words */
#define LL_EFC_OTP_BLOCK_SIZE              0x00000100U                             /*!< OTP block size */
#define LL_EFC_OTP_LOCK_BASE               0x04003F80U                             /*!< OTP lock control words (one per block, program first byte to 0x00 to lock) */
#define LL_EFC_WRITE_PROTECT_ADDR          0x04001FA0U                             /*!< Page write protection word (0xA5 in bits 31:24 activates, bits 13:8 end page, bits 5:0 start page) */
#define LL_EFC_DEBUG_DISABLE_ADDR          0x04001FB0U                             /*!< Debug port disable byte (0xAB disables JTAG / SWD) */
/**
  * @}
  */

/** @defgroup EFC_LL_EC_LATENCY Read wait cycles
  * @note   Values from the manual's read wait cycle table (VDD = 1.1 V). A larger value is always allowed.
  * @{
  */
#define LL_EFC_LATENCY_0                   (0x0U << EFC_TIME_RWAITCYC_Pos)   /*!< 0 wait cycles: below 50 MHz */
#define LL_EFC_LATENCY_1                   (0x1U << EFC_TIME_RWAITCYC_Pos)   /*!< 1 wait cycle: 50 .. 100 MHz */
#define LL_EFC_LATENCY_2                   (0x2U << EFC_TIME_RWAITCYC_Pos)   /*!< 2 wait cycles: 100 .. 150 MHz */
#define LL_EFC_LATENCY_3                   (0x3U << EFC_TIME_RWAITCYC_Pos)   /*!< 3 wait cycles: 150 .. 200 MHz */
#define LL_EFC_LATENCY_4                   (0x4U << EFC_TIME_RWAITCYC_Pos)   /*!< 4 wait cycles: 200 .. 250 MHz */
#define LL_EFC_LATENCY_5                   (0x5U << EFC_TIME_RWAITCYC_Pos)   /*!< 5 wait cycles: 250 .. 300 MHz */
#define LL_EFC_LATENCY_6                   (0x6U << EFC_TIME_RWAITCYC_Pos)   /*!< 6 wait cycles: 300 .. 336 MHz (vendor maximum, above the manual's table); reset value */
#define LL_EFC_LATENCY_7                   (0x7U << EFC_TIME_RWAITCYC_Pos)   /*!< 7 wait cycles */
/**
  * @}
  */

/** @defgroup EFC_LL_EC_MODE Operation mode
  * @{
  */
#define LL_EFC_MODE_NONE                   0x00000000U          /*!< No program / erase mode selected (reset value) */
#define LL_EFC_MODE_PROGRAM                EFC_CTRL_PROGS       /*!< Single word programming */
#define LL_EFC_MODE_CONTPROGRAM            EFC_CTRL_CONPROGS    /*!< Continuous programming (code must run outside this Flash) */
#define LL_EFC_MODE_PAGEERASE              EFC_CTRL_PERASES     /*!< Page erase */
#define LL_EFC_MODE_MASSERASE              EFC_CTRL_MERASES     /*!< Mass erase of the main area */
/**
  * @}
  */

/** @defgroup EFC_LL_EC_LPMODE Flash behaviour in low power modes
  * @{
  */
#define LL_EFC_LPMODE_SLEEP                0x00000000U          /*!< Flash enters sleep mode (reset value; STOP mode) */
#define LL_EFC_LPMODE_POWERDOWN            EFC_LPCR_MODES       /*!< Flash enters power-down mode (recommended for STANDBY) */
/**
  * @}
  */

/** @defgroup EFC_LL_EC_LPSTATUS Flash low power status
  * @{
  */
#define LL_EFC_LPSTATUS_RUN_HV             (0x0U << EFC_STATUS_LPS_Pos)   /*!< Running, high voltage */
#define LL_EFC_LPSTATUS_RUN_LV             (0x1U << EFC_STATUS_LPS_Pos)   /*!< Running, low voltage */
#define LL_EFC_LPSTATUS_SLEEP              (0x2U << EFC_STATUS_LPS_Pos)   /*!< Sleep mode */
#define LL_EFC_LPSTATUS_POWERDOWN          (0x3U << EFC_STATUS_LPS_Pos)   /*!< Power-down mode */
/**
  * @}
  */

/** @defgroup EFC_LL_EC_GET_FLAG Get Flags Defines
  * @brief    Flags defines which can be used with LL_EFC_ReadReg function
  * @{
  */
#define LL_EFC_INTSTATUS_OPDS              EFC_INTSTATUS_OPDS   /*!< Program / erase done */
#define LL_EFC_INTSTATUS_VDDLS             EFC_INTSTATUS_VDDLS  /*!< VDDH low voltage warning */
#define LL_EFC_INTSTATUS_PVFS              EFC_INTSTATUS_PVFS   /*!< Program verify failed */
#define LL_EFC_INTSTATUS_EVFS              EFC_INTSTATUS_EVFS   /*!< Erase verify failed */
/**
  * @}
  */

/** @defgroup EFC_LL_EC_IT IT Defines
  * @brief    IT defines which can be used with LL_EFC_ReadReg and  LL_EFC_WriteReg functions
  * @{
  */
#define LL_EFC_INTEN_OPDE                  EFC_INTEN_OPDE       /*!< Program / erase done interrupt enable */
#define LL_EFC_INTEN_VDDLE                 EFC_INTEN_VDDLE      /*!< VDDH low voltage interrupt enable */
#define LL_EFC_INTEN_PVFE                  EFC_INTEN_PVFE       /*!< Program verify failure interrupt enable */
#define LL_EFC_INTEN_EVFE                  EFC_INTEN_EVFE       /*!< Erase verify failure interrupt enable */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup EFC_LL_Exported_Macros EFC Exported Macros
  * @{
  */

/** @defgroup EFC_LL_EM_WRITE_READ Common write and read registers Macros
  * @{
  */

/**
  * @brief  Write a value in EFC register
  * @param  __REG__ Register to be written
  * @param  __VALUE__ Value to be written in the register
  * @retval None
  */
#define LL_EFC_WriteReg(__REG__, __VALUE__) WRITE_REG(EFC->__REG__, (__VALUE__))

/**
  * @brief  Read a value in EFC register
  * @param  __REG__ Register to be read
  * @retval Register value
  */
#define LL_EFC_ReadReg(__REG__) READ_REG(EFC->__REG__)
/**
  * @}
  */

/** @defgroup EFC_LL_EM_CALC Timing helpers
  * @{
  */

/**
  * @brief  Helper macro to calculate the read wait cycles for a given HCLK
  * @note   Integer division by 50 MHz: 49.99 MHz -> 0, 50 MHz -> 1, 100 MHz -> 2 ...
  *         288 MHz -> 5, 336 MHz -> 6. A boundary frequency gets the larger
  *         value, which the manual allows.
  * @param  __HCLK__ HCLK frequency in Hz
  * @retval Latency, one of @ref EFC_LL_EC_LATENCY
  */
#define LL_EFC_CALC_LATENCY(__HCLK__)      (((__HCLK__) / 50000000U) << EFC_TIME_RWAITCYC_Pos)

/**
  * @brief  Helper macro to calculate the EFC_TIME.FREQ field for a given HCLK
  * @note   FREQ = (EFC clock in MHz) - 1, rounded up for non-integer MHz values
  *         (24 MHz -> 23, 24.5 MHz -> 24).
  * @param  __HCLK__ HCLK frequency in Hz (the EFC runs on HCLK)
  * @retval FREQ field value (0..511)
  */
#define LL_EFC_CALC_FREQ(__HCLK__)         ((((__HCLK__) - 1U) / 1000000U) & (EFC_TIME_FREQ_Msk >> EFC_TIME_FREQ_Pos))

/**
  * @}
  */

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup EFC_LL_Exported_Functions EFC Exported Functions
  * @{
  */

/** @defgroup EFC_LL_EF_Timing Timing
  * @{
  */

/**
  * @brief  Write the complete Flash timing register in one go (with the REGWE key)
  * @note   Raise the timing before raising HCLK, lower it
  *         after lowering HCLK.
  * @rmtoll TIME         REGWE         LL_EFC_ConfigTiming\n
  *         TIME         RECYC         LL_EFC_ConfigTiming\n
  *         TIME         RWAITCYC      LL_EFC_ConfigTiming\n
  *         TIME         FREQ          LL_EFC_ConfigTiming
  * @param  Latency This parameter can be one of the following values:
  *         @arg @ref LL_EFC_LATENCY_0 .. @ref LL_EFC_LATENCY_7
  * @param  Freq EFC clock in MHz minus 1 (0..511), see @ref LL_EFC_CALC_FREQ
  * @param  ExtraCycles Extra wait cycles between two reads (RECYC, 0..3)
  * @retval None
  */
__STATIC_INLINE void LL_EFC_ConfigTiming(uint32_t Latency, uint32_t Freq, uint32_t ExtraCycles)
{
  WRITE_REG(EFC->TIME, LL_EFC_REG_WRITE_KEY | (ExtraCycles << EFC_TIME_RECYC_Pos) | Latency | (Freq << EFC_TIME_FREQ_Pos));
}

/**
  * @brief  Set the Flash read wait cycles (latency)
  * @note   EFC_TIME is key protected and REGWE reads as 0: the function reads
  *         the other fields, merges the new latency and rewrites with the key.
  * @rmtoll TIME         RWAITCYC      LL_EFC_SetLatency
  * @param  Latency This parameter can be one of the following values:
  *         @arg @ref LL_EFC_LATENCY_0 .. @ref LL_EFC_LATENCY_7
  * @retval None
  */
__STATIC_INLINE void LL_EFC_SetLatency(uint32_t Latency)
{
  WRITE_REG(EFC->TIME, LL_EFC_REG_WRITE_KEY | (READ_REG(EFC->TIME) & ~(EFC_TIME_REGWE | EFC_TIME_RWAITCYC)) | Latency);
}

/**
  * @brief  Get the Flash read wait cycles (latency)
  * @rmtoll TIME         RWAITCYC      LL_EFC_GetLatency
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_EFC_LATENCY_0 .. @ref LL_EFC_LATENCY_7
  */
__STATIC_INLINE uint32_t LL_EFC_GetLatency(void)
{
  return (uint32_t)(READ_BIT(EFC->TIME, EFC_TIME_RWAITCYC));
}

/**
  * @brief  Set the program / erase time base (EFC clock in MHz minus 1)
  * @rmtoll TIME         FREQ          LL_EFC_SetFreq
  * @param  Freq Value between 0 and 511, see @ref LL_EFC_CALC_FREQ
  * @retval None
  */
__STATIC_INLINE void LL_EFC_SetFreq(uint32_t Freq)
{
  WRITE_REG(EFC->TIME, LL_EFC_REG_WRITE_KEY | (READ_REG(EFC->TIME) & ~(EFC_TIME_REGWE | EFC_TIME_FREQ)) | (Freq << EFC_TIME_FREQ_Pos));
}

/**
  * @brief  Get the program / erase time base
  * @rmtoll TIME         FREQ          LL_EFC_GetFreq
  * @retval Value between 0 and 511
  */
__STATIC_INLINE uint32_t LL_EFC_GetFreq(void)
{
  return (uint32_t)(READ_BIT(EFC->TIME, EFC_TIME_FREQ) >> EFC_TIME_FREQ_Pos);
}

/**
  * @brief  Set the extra wait cycles inserted between two reads
  * @rmtoll TIME         RECYC         LL_EFC_SetReadExtraCycles
  * @param  ExtraCycles Value between 0 and 3
  * @retval None
  */
__STATIC_INLINE void LL_EFC_SetReadExtraCycles(uint32_t ExtraCycles)
{
  WRITE_REG(EFC->TIME, LL_EFC_REG_WRITE_KEY | (READ_REG(EFC->TIME) & ~(EFC_TIME_REGWE | EFC_TIME_RECYC)) | (ExtraCycles << EFC_TIME_RECYC_Pos));
}

/**
  * @brief  Get the extra wait cycles inserted between two reads
  * @rmtoll TIME         RECYC         LL_EFC_GetReadExtraCycles
  * @retval Value between 0 and 3
  */
__STATIC_INLINE uint32_t LL_EFC_GetReadExtraCycles(void)
{
  return (uint32_t)(READ_BIT(EFC->TIME, EFC_TIME_RECYC) >> EFC_TIME_RECYC_Pos);
}

/**
  * @}
  */

/** @defgroup EFC_LL_EF_Control Program / erase control
  * @{
  */

/**
  * @brief  Unlock the Flash for program / erase
  * @note   The controller locks itself again when the operation starts.
  * @rmtoll SEC          UNLOCK        LL_EFC_Unlock
  * @retval None
  */
__STATIC_INLINE void LL_EFC_Unlock(void)
{
  WRITE_REG(EFC->SEC, LL_EFC_UNLOCK_KEY);
}

/**
  * @brief  Lock the Flash against program / erase
  * @rmtoll SEC          UNLOCK        LL_EFC_Lock
  * @retval None
  */
__STATIC_INLINE void LL_EFC_Lock(void)
{
  WRITE_REG(EFC->SEC, LL_EFC_LOCK_KEY);
}

/**
  * @brief  Check if the Flash is unlocked for program / erase
  * @note   EFC_SEC reads 1 while unlocked.
  * @rmtoll SEC          UNLOCK        LL_EFC_IsUnlocked
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsUnlocked(void)
{
  return ((READ_REG(EFC->SEC) == 1U) ? 1UL : 0UL);
}

/**
  * @brief  Select the program / erase operation mode
  * @note   Only one mode at a time; the verify enables are kept.
  * @rmtoll CTRL         PROGS         LL_EFC_SetOperationMode\n
  *         CTRL         CONPROGS      LL_EFC_SetOperationMode\n
  *         CTRL         PERASES       LL_EFC_SetOperationMode\n
  *         CTRL         MERASES       LL_EFC_SetOperationMode
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_EFC_MODE_NONE
  *         @arg @ref LL_EFC_MODE_PROGRAM
  *         @arg @ref LL_EFC_MODE_CONTPROGRAM
  *         @arg @ref LL_EFC_MODE_PAGEERASE
  *         @arg @ref LL_EFC_MODE_MASSERASE
  * @retval None
  */
__STATIC_INLINE void LL_EFC_SetOperationMode(uint32_t Mode)
{
  MODIFY_REG(EFC->CTRL, EFC_CTRL_PROGS | EFC_CTRL_CONPROGS | EFC_CTRL_PERASES | EFC_CTRL_MERASES, Mode);
}

/**
  * @brief  Get the program / erase operation mode
  * @rmtoll CTRL         PROGS         LL_EFC_GetOperationMode\n
  *         CTRL         CONPROGS      LL_EFC_GetOperationMode\n
  *         CTRL         PERASES       LL_EFC_GetOperationMode\n
  *         CTRL         MERASES       LL_EFC_GetOperationMode
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_EFC_MODE_NONE
  *         @arg @ref LL_EFC_MODE_PROGRAM
  *         @arg @ref LL_EFC_MODE_CONTPROGRAM
  *         @arg @ref LL_EFC_MODE_PAGEERASE
  *         @arg @ref LL_EFC_MODE_MASSERASE
  */
__STATIC_INLINE uint32_t LL_EFC_GetOperationMode(void)
{
  return (uint32_t)(READ_BIT(EFC->CTRL, EFC_CTRL_PROGS | EFC_CTRL_CONPROGS | EFC_CTRL_PERASES | EFC_CTRL_MERASES));
}

/**
  * @brief  Enable the automatic read-back verify after a single word program
  * @rmtoll CTRL         PROGVE        LL_EFC_EnableProgramVerify
  * @retval None
  */
__STATIC_INLINE void LL_EFC_EnableProgramVerify(void)
{
  SET_BIT(EFC->CTRL, EFC_CTRL_PROGVE);
}

/**
  * @brief  Disable the automatic read-back verify after a single word program
  * @rmtoll CTRL         PROGVE        LL_EFC_DisableProgramVerify
  * @retval None
  */
__STATIC_INLINE void LL_EFC_DisableProgramVerify(void)
{
  CLEAR_BIT(EFC->CTRL, EFC_CTRL_PROGVE);
}

/**
  * @brief  Check if the program verify is enabled
  * @rmtoll CTRL         PROGVE        LL_EFC_IsEnabledProgramVerify
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsEnabledProgramVerify(void)
{
  return ((READ_BIT(EFC->CTRL, EFC_CTRL_PROGVE) == EFC_CTRL_PROGVE) ? 1UL : 0UL);
}

/**
  * @brief  Enable the automatic blank check after a page / mass erase
  * @rmtoll CTRL         ERASEVE       LL_EFC_EnableEraseVerify
  * @retval None
  */
__STATIC_INLINE void LL_EFC_EnableEraseVerify(void)
{
  SET_BIT(EFC->CTRL, EFC_CTRL_ERASEVE);
}

/**
  * @brief  Disable the automatic blank check after a page / mass erase
  * @rmtoll CTRL         ERASEVE       LL_EFC_DisableEraseVerify
  * @retval None
  */
__STATIC_INLINE void LL_EFC_DisableEraseVerify(void)
{
  CLEAR_BIT(EFC->CTRL, EFC_CTRL_ERASEVE);
}

/**
  * @brief  Check if the erase verify is enabled
  * @rmtoll CTRL         ERASEVE       LL_EFC_IsEnabledEraseVerify
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsEnabledEraseVerify(void)
{
  return ((READ_BIT(EFC->CTRL, EFC_CTRL_ERASEVE) == EFC_CTRL_ERASEVE) ? 1UL : 0UL);
}

/**
  * @brief  Leave the continuous programming mode
  * @note   Write 0 to EFC_STATUS after the last word.
  * @rmtoll STATUS       CONPROGRDY    LL_EFC_ExitContinuousProgram
  * @retval None
  */
__STATIC_INLINE void LL_EFC_ExitContinuousProgram(void)
{
  WRITE_REG(EFC->STATUS, 0U);
}

/**
  * @brief  Select what the Flash does when the system enters a low power mode
  * @note   Key protected register, written in one go with the key.
  * @rmtoll LPCR         MODES         LL_EFC_SetLowPowerMode
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_EFC_LPMODE_SLEEP
  *         @arg @ref LL_EFC_LPMODE_POWERDOWN
  * @retval None
  */
__STATIC_INLINE void LL_EFC_SetLowPowerMode(uint32_t Mode)
{
  WRITE_REG(EFC->LPCR, LL_EFC_REG_WRITE_KEY | Mode);
}

/**
  * @brief  Get what the Flash does when the system enters a low power mode
  * @rmtoll LPCR         MODES         LL_EFC_GetLowPowerMode
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_EFC_LPMODE_SLEEP
  *         @arg @ref LL_EFC_LPMODE_POWERDOWN
  */
__STATIC_INLINE uint32_t LL_EFC_GetLowPowerMode(void)
{
  return (uint32_t)(READ_BIT(EFC->LPCR, EFC_LPCR_MODES));
}

/**
  * @brief  Get the address of the last completed program / erase operation
  * @note   ADDR is bits [20:0]. Read on the board (2026-10-11): the whole
  *         register is 0x0C07FFFF after reset (the manual gives this value
  *         for the 21-bit field), so this function returns 0x0007FFFF then;
  *         after an operation it is the byte address of the last program /
  *         erase, also when its verify failed.
  * @rmtoll ADDRREC      ADDR          LL_EFC_GetLastOperationAddress
  * @retval 21-bit address
  */
__STATIC_INLINE uint32_t LL_EFC_GetLastOperationAddress(void)
{
  return (uint32_t)(READ_BIT(EFC->ADDRREC, EFC_ADDRREC_ADDR));
}

/**
  * @}
  */

/** @defgroup EFC_LL_EF_FLAG_Management FLAG Management
  * @{
  */

/**
  * @brief  Check if the Flash is idle (no program / erase in progress)
  * @rmtoll STATUS       RDYS          LL_EFC_IsActiveFlag_RDY
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsActiveFlag_RDY(void)
{
  return ((READ_BIT(EFC->STATUS, EFC_STATUS_RDYS) == EFC_STATUS_RDYS) ? 1UL : 0UL);
}

/**
  * @brief  Check if the controller waits for the next word of a continuous programming
  * @rmtoll STATUS       CONPROGRDY    LL_EFC_IsActiveFlag_CONPROGRDY
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsActiveFlag_CONPROGRDY(void)
{
  return ((READ_BIT(EFC->STATUS, EFC_STATUS_CONPROGRDY) == EFC_STATUS_CONPROGRDY) ? 1UL : 0UL);
}

/**
  * @brief  Check if VDDH is below the LVD threshold (live status)
  * @rmtoll STATUS       VDDS          LL_EFC_IsActiveFlag_VDDS
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsActiveFlag_VDDS(void)
{
  return ((READ_BIT(EFC->STATUS, EFC_STATUS_VDDS) == EFC_STATUS_VDDS) ? 1UL : 0UL);
}

/**
  * @brief  Get the Flash low power status
  * @rmtoll STATUS       LPS           LL_EFC_GetLowPowerStatus
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_EFC_LPSTATUS_RUN_HV
  *         @arg @ref LL_EFC_LPSTATUS_RUN_LV
  *         @arg @ref LL_EFC_LPSTATUS_SLEEP
  *         @arg @ref LL_EFC_LPSTATUS_POWERDOWN
  */
__STATIC_INLINE uint32_t LL_EFC_GetLowPowerStatus(void)
{
  return (uint32_t)(READ_BIT(EFC->STATUS, EFC_STATUS_LPS));
}

/**
  * @brief  Check if a program / erase operation completed
  * @rmtoll INTSTATUS    OPDS          LL_EFC_IsActiveFlag_OPD
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsActiveFlag_OPD(void)
{
  return ((READ_BIT(EFC->INTSTATUS, EFC_INTSTATUS_OPDS) == EFC_INTSTATUS_OPDS) ? 1UL : 0UL);
}

/**
  * @brief  Check if a VDDH low voltage warning occurred
  * @rmtoll INTSTATUS    VDDLS         LL_EFC_IsActiveFlag_VDDL
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsActiveFlag_VDDL(void)
{
  return ((READ_BIT(EFC->INTSTATUS, EFC_INTSTATUS_VDDLS) == EFC_INTSTATUS_VDDLS) ? 1UL : 0UL);
}

/**
  * @brief  Check if the program verify failed (data read back differs from data written)
  * @rmtoll INTSTATUS    PVFS          LL_EFC_IsActiveFlag_PVF
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsActiveFlag_PVF(void)
{
  return ((READ_BIT(EFC->INTSTATUS, EFC_INTSTATUS_PVFS) == EFC_INTSTATUS_PVFS) ? 1UL : 0UL);
}

/**
  * @brief  Check if the erase verify failed (erased area not all ones)
  * @rmtoll INTSTATUS    EVFS          LL_EFC_IsActiveFlag_EVF
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsActiveFlag_EVF(void)
{
  return ((READ_BIT(EFC->INTSTATUS, EFC_INTSTATUS_EVFS) == EFC_INTSTATUS_EVFS) ? 1UL : 0UL);
}

/**
  * @brief  Clear the program / erase done flag
  * @rmtoll INTSTATUS    OPDS          LL_EFC_ClearFlag_OPD
  * @retval None
  */
__STATIC_INLINE void LL_EFC_ClearFlag_OPD(void)
{
  WRITE_REG(EFC->INTSTATUS, EFC_INTSTATUS_OPDS);
}

/**
  * @brief  Clear the VDDH low voltage warning flag
  * @rmtoll INTSTATUS    VDDLS         LL_EFC_ClearFlag_VDDL
  * @retval None
  */
__STATIC_INLINE void LL_EFC_ClearFlag_VDDL(void)
{
  WRITE_REG(EFC->INTSTATUS, EFC_INTSTATUS_VDDLS);
}

/**
  * @brief  Clear the program verify failure flag
  * @rmtoll INTSTATUS    PVFS          LL_EFC_ClearFlag_PVF
  * @retval None
  */
__STATIC_INLINE void LL_EFC_ClearFlag_PVF(void)
{
  WRITE_REG(EFC->INTSTATUS, EFC_INTSTATUS_PVFS);
}

/**
  * @brief  Clear the erase verify failure flag
  * @rmtoll INTSTATUS    EVFS          LL_EFC_ClearFlag_EVF
  * @retval None
  */
__STATIC_INLINE void LL_EFC_ClearFlag_EVF(void)
{
  WRITE_REG(EFC->INTSTATUS, EFC_INTSTATUS_EVFS);
}

/**
  * @}
  */

/** @defgroup EFC_LL_EF_IT_Management IT Management
  * @{
  */

/**
  * @brief  Enable the program / erase done interrupt (EFC_IRQn)
  * @rmtoll INTEN        OPDE          LL_EFC_EnableIT_OPD
  * @retval None
  */
__STATIC_INLINE void LL_EFC_EnableIT_OPD(void)
{
  SET_BIT(EFC->INTEN, EFC_INTEN_OPDE);
}

/**
  * @brief  Enable the VDDH low voltage interrupt
  * @rmtoll INTEN        VDDLE         LL_EFC_EnableIT_VDDL
  * @retval None
  */
__STATIC_INLINE void LL_EFC_EnableIT_VDDL(void)
{
  SET_BIT(EFC->INTEN, EFC_INTEN_VDDLE);
}

/**
  * @brief  Enable the program verify failure interrupt
  * @rmtoll INTEN        PVFE          LL_EFC_EnableIT_PVF
  * @retval None
  */
__STATIC_INLINE void LL_EFC_EnableIT_PVF(void)
{
  SET_BIT(EFC->INTEN, EFC_INTEN_PVFE);
}

/**
  * @brief  Enable the erase verify failure interrupt
  * @rmtoll INTEN        EVFE          LL_EFC_EnableIT_EVF
  * @retval None
  */
__STATIC_INLINE void LL_EFC_EnableIT_EVF(void)
{
  SET_BIT(EFC->INTEN, EFC_INTEN_EVFE);
}

/**
  * @brief  Disable the program / erase done interrupt
  * @rmtoll INTEN        OPDE          LL_EFC_DisableIT_OPD
  * @retval None
  */
__STATIC_INLINE void LL_EFC_DisableIT_OPD(void)
{
  CLEAR_BIT(EFC->INTEN, EFC_INTEN_OPDE);
}

/**
  * @brief  Disable the VDDH low voltage interrupt
  * @rmtoll INTEN        VDDLE         LL_EFC_DisableIT_VDDL
  * @retval None
  */
__STATIC_INLINE void LL_EFC_DisableIT_VDDL(void)
{
  CLEAR_BIT(EFC->INTEN, EFC_INTEN_VDDLE);
}

/**
  * @brief  Disable the program verify failure interrupt
  * @rmtoll INTEN        PVFE          LL_EFC_DisableIT_PVF
  * @retval None
  */
__STATIC_INLINE void LL_EFC_DisableIT_PVF(void)
{
  CLEAR_BIT(EFC->INTEN, EFC_INTEN_PVFE);
}

/**
  * @brief  Disable the erase verify failure interrupt
  * @rmtoll INTEN        EVFE          LL_EFC_DisableIT_EVF
  * @retval None
  */
__STATIC_INLINE void LL_EFC_DisableIT_EVF(void)
{
  CLEAR_BIT(EFC->INTEN, EFC_INTEN_EVFE);
}

/**
  * @brief  Check if the program / erase done interrupt is enabled
  * @rmtoll INTEN        OPDE          LL_EFC_IsEnabledIT_OPD
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsEnabledIT_OPD(void)
{
  return ((READ_BIT(EFC->INTEN, EFC_INTEN_OPDE) == EFC_INTEN_OPDE) ? 1UL : 0UL);
}

/**
  * @brief  Check if the VDDH low voltage interrupt is enabled
  * @rmtoll INTEN        VDDLE         LL_EFC_IsEnabledIT_VDDL
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsEnabledIT_VDDL(void)
{
  return ((READ_BIT(EFC->INTEN, EFC_INTEN_VDDLE) == EFC_INTEN_VDDLE) ? 1UL : 0UL);
}

/**
  * @brief  Check if the program verify failure interrupt is enabled
  * @rmtoll INTEN        PVFE          LL_EFC_IsEnabledIT_PVF
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsEnabledIT_PVF(void)
{
  return ((READ_BIT(EFC->INTEN, EFC_INTEN_PVFE) == EFC_INTEN_PVFE) ? 1UL : 0UL);
}

/**
  * @brief  Check if the erase verify failure interrupt is enabled
  * @rmtoll INTEN        EVFE          LL_EFC_IsEnabledIT_EVF
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_EFC_IsEnabledIT_EVF(void)
{
  return ((READ_BIT(EFC->INTEN, EFC_INTEN_EVFE) == EFC_INTEN_EVFE) ? 1UL : 0UL);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup EFC_LL_EF_Init Initialization, timing and program / erase functions
  * @{
  */
ErrorStatus LL_EFC_DeInit(void);
ErrorStatus LL_EFC_ConfigTimingForHCLK(uint32_t HCLKFrequency);
ErrorStatus LL_EFC_ProgramWord(uint32_t Address, uint32_t Data);
ErrorStatus LL_EFC_ErasePage(uint32_t PageAddress);
ErrorStatus LL_EFC_MassErase(void);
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

#endif /* defined(EFC) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_EFC_H */
