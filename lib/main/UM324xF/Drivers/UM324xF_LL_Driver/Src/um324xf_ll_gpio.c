/**
  ******************************************************************************
  * @file    um324xf_ll_gpio.c
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   GPIO LL module driver.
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
#include "um324xf_ll_gpio.h"
#include "um324xf_ll_bus.h"
#ifdef  USE_FULL_ASSERT
#include "um324xf_assert.h"
#else
#define assert_param(expr) ((void)0U)
#endif

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (GPIOA) || defined (GPIOB) || defined (GPIOC) || defined (GPIOD) || defined (GPIOE) || defined (GPIOH)

/** @addtogroup GPIO_LL
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private constants ---------------------------------------------------------*/
/* Private macros ------------------------------------------------------------*/
/** @addtogroup GPIO_LL_Private_Macros
  * @{
  */
#define IS_LL_GPIO_PIN(__VALUE__)          (((0x00000000U) < (__VALUE__)) && ((__VALUE__) <= (LL_GPIO_PIN_ALL)))

#define IS_LL_GPIO_MODE(__VALUE__)         (((__VALUE__) == LL_GPIO_MODE_INPUT)     ||\
                                            ((__VALUE__) == LL_GPIO_MODE_OUTPUT)    ||\
                                            ((__VALUE__) == LL_GPIO_MODE_ALTERNATE) ||\
                                            ((__VALUE__) == LL_GPIO_MODE_ANALOG))

#define IS_LL_GPIO_SPEED(__VALUE__)        (((__VALUE__) == LL_GPIO_SPEED_HIGH) ||\
                                            ((__VALUE__) == LL_GPIO_SPEED_LOW))

#define IS_LL_GPIO_DRIVE(__VALUE__)        (((__VALUE__) == LL_GPIO_DRIVE_2MA)  ||\
                                            ((__VALUE__) == LL_GPIO_DRIVE_4MA)  ||\
                                            ((__VALUE__) == LL_GPIO_DRIVE_8MA)  ||\
                                            ((__VALUE__) == LL_GPIO_DRIVE_12MA))

#define IS_LL_GPIO_PULL(__VALUE__)         (((__VALUE__) == LL_GPIO_PULL_NO)   ||\
                                            ((__VALUE__) == LL_GPIO_PULL_UP)   ||\
                                            ((__VALUE__) == LL_GPIO_PULL_DOWN))

#define IS_LL_GPIO_INPUT_TYPE(__VALUE__)   (((__VALUE__) == LL_GPIO_INPUT_CMOS) ||\
                                            ((__VALUE__) == LL_GPIO_INPUT_SCHMITT))

#define IS_LL_GPIO_ALTERNATE(__VALUE__)    ((__VALUE__) <= LL_GPIO_AF_15)
/**
  * @}
  */

/* Private function prototypes -----------------------------------------------*/

/* Exported functions --------------------------------------------------------*/
/** @addtogroup GPIO_LL_Exported_Functions
  * @{
  */

/** @addtogroup GPIO_LL_EF_Init
  * @{
  */

/**
  * @brief  De-initialize GPIO registers (Registers restored to their default values).
  * @note   Uses the AHB1 peripheral reset of the RCM: the RCM must be unlocked
  *         (LL_RCM_Unlock()) or the reset pulse is silently ignored.
  * @param  GPIOx GPIO Port
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: GPIO registers are de-initialized
  *          - ERROR:   Wrong GPIO Port
  */
ErrorStatus LL_GPIO_DeInit(GPIO_TypeDef *GPIOx)
{
  ErrorStatus status = SUCCESS;

  /* Check the parameters */
  assert_param(IS_GPIO_ALL_INSTANCE(GPIOx));

  /* Force and Release reset on clock of GPIOx Port */
  if (GPIOx == GPIOA)
  {
    LL_AHB1_ForceReset(LL_AHB1_PERIPH_GPIOA);
    LL_AHB1_ReleaseReset(LL_AHB1_PERIPH_GPIOA);
  }
  else if (GPIOx == GPIOB)
  {
    LL_AHB1_ForceReset(LL_AHB1_PERIPH_GPIOB);
    LL_AHB1_ReleaseReset(LL_AHB1_PERIPH_GPIOB);
  }
  else if (GPIOx == GPIOC)
  {
    LL_AHB1_ForceReset(LL_AHB1_PERIPH_GPIOC);
    LL_AHB1_ReleaseReset(LL_AHB1_PERIPH_GPIOC);
  }
  else if (GPIOx == GPIOD)
  {
    LL_AHB1_ForceReset(LL_AHB1_PERIPH_GPIOD);
    LL_AHB1_ReleaseReset(LL_AHB1_PERIPH_GPIOD);
  }
  else if (GPIOx == GPIOE)
  {
    LL_AHB1_ForceReset(LL_AHB1_PERIPH_GPIOE);
    LL_AHB1_ReleaseReset(LL_AHB1_PERIPH_GPIOE);
  }
  else if (GPIOx == GPIOH)
  {
    LL_AHB1_ForceReset(LL_AHB1_PERIPH_GPIOH);
    LL_AHB1_ReleaseReset(LL_AHB1_PERIPH_GPIOH);
  }
  else
  {
    status = ERROR;
  }

  return (status);
}

/**
  * @brief  Initialize GPIO registers according to the specified parameters in GPIO_InitStruct.
  * @note   The port clock must already be enabled (LL_AHB1_EnableClock()).
  *         The alternate function is written before the mode so that a pin
  *         never drives a wrong peripheral signal while switching.
  * @note   Every field of GPIO_InitStruct is written for every mode, Speed and
  *         Drive included. After this call the pin's registers hold exactly
  *         what the structure says, whatever the pin was configured as
  *         before. Speed and Drive have no effect on an input or analog pin
  *         (GPIO_DS is the "output drive strength"), but they
  *         are no longer left over from an earlier output configuration, to
  *         resurface when the pin is later switched to output with
  *         LL_GPIO_SetPinMode() alone. So every field must hold a valid value:
  *         start from LL_GPIO_StructInit(), whose Speed / Drive are the reset
  *         values (high slew rate, 4 mA), and an input or analog pin gets its
  *         reset output stage back.
  * @param  GPIOx GPIO Port
  * @param  GPIO_InitStruct pointer to a @ref LL_GPIO_InitTypeDef structure
  *         that contains the configuration information for the specified GPIO peripheral.
  * @retval An ErrorStatus enumeration value:
  *          - SUCCESS: GPIO registers are initialized according to GPIO_InitStruct content
  *          - ERROR:   Not applicable
  */
ErrorStatus LL_GPIO_Init(GPIO_TypeDef *GPIOx, LL_GPIO_InitTypeDef *GPIO_InitStruct)
{
  uint32_t pinpos;
  uint32_t currentpin;

  /* Check the parameters */
  assert_param(IS_GPIO_ALL_INSTANCE(GPIOx));
  assert_param(IS_LL_GPIO_PIN(GPIO_InitStruct->Pin));
  assert_param(IS_LL_GPIO_MODE(GPIO_InitStruct->Mode));
  assert_param(IS_LL_GPIO_SPEED(GPIO_InitStruct->Speed));
  assert_param(IS_LL_GPIO_DRIVE(GPIO_InitStruct->Drive));
  assert_param(IS_LL_GPIO_PULL(GPIO_InitStruct->Pull));
  assert_param(IS_LL_GPIO_INPUT_TYPE(GPIO_InitStruct->InputType));
  assert_param(IS_LL_GPIO_ALTERNATE(GPIO_InitStruct->Alternate));

  /* ------------------------- Configure the port pins ---------------- */
  /* Initialize  pinpos on first pin set */
  pinpos = POSITION_VAL(GPIO_InitStruct->Pin);

  /* Configure the port pins */
  while (((GPIO_InitStruct->Pin) >> pinpos) != 0x00000000U)
  {
    /* Get current io position */
    currentpin = (GPIO_InitStruct->Pin) & (0x00000001UL << pinpos);

    if (currentpin != 0x00000000U)
    {
      if (GPIO_InitStruct->Mode == LL_GPIO_MODE_ALTERNATE)
      {
        /* Alternate function first, so that the pin never drives a wrong AF signal */
        if (currentpin < LL_GPIO_PIN_8)
        {
          LL_GPIO_SetAFPin_0_7(GPIOx, currentpin, GPIO_InitStruct->Alternate);
        }
        else
        {
          LL_GPIO_SetAFPin_8_15(GPIOx, currentpin, GPIO_InitStruct->Alternate);
        }
      }

      /* Pull-up Pull down resistor configuration */
      LL_GPIO_SetPinPull(GPIOx, currentpin, GPIO_InitStruct->Pull);

      /* Input buffer type */
      LL_GPIO_SetPinInputType(GPIOx, currentpin, GPIO_InitStruct->InputType);

      /* Slew rate and drive strength: written in every mode, like Pull and
         InputType above. The manual puts no mode condition on GPIO_SR /
         GPIO_DS; skipping them for input and
         analog would leave a previous output setting in place. Written
         before the mode, so a pin switched to output already has them. */
      LL_GPIO_SetPinSpeed(GPIOx, currentpin, GPIO_InitStruct->Speed);
      LL_GPIO_SetPinDrive(GPIOx, currentpin, GPIO_InitStruct->Drive);

      /* Pin Mode configuration */
      LL_GPIO_SetPinMode(GPIOx, currentpin, GPIO_InitStruct->Mode);
    }
    pinpos++;
  }

  return (SUCCESS);
}

/**
  * @brief  Set each @ref LL_GPIO_InitTypeDef field to default value.
  * @note   The defaults are the reset state of the port: analog mode, high
  *         slew rate, 4 mA, no pull, CMOS input buffer, AF0.
  * @param  GPIO_InitStruct pointer to a @ref LL_GPIO_InitTypeDef structure
  *                          whose fields will be set to default values.
  * @retval None
  */
void LL_GPIO_StructInit(LL_GPIO_InitTypeDef *GPIO_InitStruct)
{
  /* Reset GPIO init structure parameters values */
  GPIO_InitStruct->Pin        = LL_GPIO_PIN_ALL;
  GPIO_InitStruct->Mode       = LL_GPIO_MODE_ANALOG;
  GPIO_InitStruct->Speed      = LL_GPIO_SPEED_HIGH;
  GPIO_InitStruct->Drive      = LL_GPIO_DRIVE_4MA;
  GPIO_InitStruct->Pull       = LL_GPIO_PULL_NO;
  GPIO_InitStruct->InputType  = LL_GPIO_INPUT_CMOS;
  GPIO_InitStruct->Alternate  = LL_GPIO_AF_0;
}

/**
  * @}
  */

/**
  * @}
  */

#endif /* defined (GPIOA) || defined (GPIOB) || defined (GPIOC) || defined (GPIOD) || defined (GPIOE) || defined (GPIOH) */

/**
  * @}
  */

#endif /* USE_FULL_LL_DRIVER */
