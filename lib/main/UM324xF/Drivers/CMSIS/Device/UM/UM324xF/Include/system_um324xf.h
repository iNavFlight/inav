/**
  ******************************************************************************
  * @file    system_um324xf.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   CMSIS Cortex-M4 Device System Source File for UM324xF devices.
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

/** @addtogroup CMSIS
  * @{
  */

/** @addtogroup um324xf_system
  * @{
  */

/**
  * @brief Define to prevent recursive inclusion
  */
#ifndef __SYSTEM_UM324XF_H
#define __SYSTEM_UM324XF_H

#ifdef __cplusplus
 extern "C" {
#endif

#include <stdint.h>

/** @addtogroup UM324xF_System_Includes
  * @{
  */

/**
  * @}
  */


/** @addtogroup UM324xF_System_Exported_Variables
  * @{
  */
  /* The SystemCoreClock variable is updated in three ways:
      1) by calling CMSIS function SystemCoreClockUpdate()
      2) by calling HAL/LL API function LL_RCM_GetSystemClocksFreq() / LL_SetSystemCoreClock()
      3) each time the system clock is configured by the application
         Note: If you use this function to configure the system clock; then there
               is no need to call the 2 first functions listed above, since SystemCoreClock
               variable is updated automatically.
  */
extern uint32_t SystemCoreClock;          /*!< System Clock Frequency (Core Clock, HCLK) */

extern const uint8_t  AHBPrescTable[16];  /*!< AHB prescalers table values (shift counts) */
extern const uint8_t  APBPrescTable[16];  /*!< APB prescalers table values (shift counts) */

/**
  * @}
  */

/** @addtogroup UM324xF_System_Exported_Constants
  * @{
  */

/**
  * @}
  */

/** @addtogroup UM324xF_System_Exported_Macros
  * @{
  */

/**
  * @}
  */

/** @addtogroup UM324xF_System_Exported_Functions
  * @{
  */

extern void SystemInit(void);
extern void SystemCoreClockUpdate(void);
/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /*__SYSTEM_UM324XF_H */

/**
  * @}
  */

/**
  * @}
  */
