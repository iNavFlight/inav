/**
  ******************************************************************************
  * @file    um324xf_ll_gpio.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of GPIO LL module.
  @verbatim
  ==============================================================================
                     ##### How to use this driver #####
  ==============================================================================
    [..]
    The LL GPIO driver contains a set of generic APIs that can be used to
    configure the GPIO ports of the UM324xF:
      (+) Pin mode (input / output / alternate / analog), slew rate, drive
          strength, pull resistor, input buffer type, alternate function
      (+) Configuration lock (GPIOx_LOCK)
      (+) Port and pin data access (SET / CLR atomic registers)
      (+) Input filter (debounce)
      (+) Pin interrupt block: trigger mode / polarity / double edge, enable,
          raw / masked status, clear
      (+) Init / DeInit / StructInit functions (USE_FULL_LL_DRIVER)

    [..]
    UM324xF specifics:
      (+) Reset state is ANALOG for every pin (GPIOx_MODE = 0xFFFFFFFF), with
          the debug pins as exception: PA13 / PA14 / PA15 and PB3 / PB4 start
          in alternate function (SWDIO / SWCLK / JTAG), PB2 as input.
          Reconfiguring PA13 / PA14 drops the debugger.
      (+) There is no open-drain output type register; the output stage is
          push-pull only.
      (+) GPIOx_SET, GPIOx_CLR and GPIOx_IC are write-only: the driver never
          reads them.
      (+) Every pin has its own interrupt logic (GPIOx_IEN / IS / IBE / IEV /
          IC / RIS / MIS). The request reaches the NVIC through EXTI line n,
          which SYSCFG_EXTICRx must route to this port
          (LL_SYSCFG_SetEXTISource() in um324xf_ll_system.h): one line, one
          port at a time.
      (+) The input filter can be enabled on ONE pin per port at a time:
          LL_GPIO_EnableInputFilter() writes GPIOx_DBEN, so enabling the
          filter of a pin disables it on the other pins of the port. With the
          filter off a level interrupt works without any clock.
      (+) GPIOx_LOCK locks MODE / IM / PULL / SR / DS / AFL / AFH of a pin
          until the next reset; there is no key sequence.

  @endverbatim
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

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef UM324XF_LL_GPIO_H
#define UM324XF_LL_GPIO_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined (GPIOA) || defined (GPIOB) || defined (GPIOC) || defined (GPIOD) || defined (GPIOE) || defined (GPIOH)

/** @defgroup GPIO_LL GPIO
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/

/* Private constants ---------------------------------------------------------*/

/* Private macros ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup GPIO_LL_Private_Macros GPIO Private Macros
  * @{
  */

/**
  * @}
  */
#endif /*USE_FULL_LL_DRIVER*/

/* Exported types ------------------------------------------------------------*/
#if defined(USE_FULL_LL_DRIVER)
/** @defgroup GPIO_LL_ES_INIT GPIO Exported Init structures
  * @{
  */

/**
  * @brief LL GPIO Init Structure definition
  */
typedef struct
{
  uint32_t Pin;          /*!< Specifies the GPIO pins to be configured.
                              This parameter can be any value of @ref GPIO_LL_EC_PIN */

  uint32_t Mode;         /*!< Specifies the operating mode for the selected pins.
                              This parameter can be a value of @ref GPIO_LL_EC_MODE.

                              GPIO HW configuration can be modified afterwards using unitary function @ref LL_GPIO_SetPinMode().*/

  uint32_t Speed;        /*!< Specifies the slew rate for the selected pins.
                              This parameter can be a value of @ref GPIO_LL_EC_SPEED.
                              Written by LL_GPIO_Init() in every mode, so it must be valid
                              for input and analog pins too (LL_GPIO_StructInit() gives the reset value).

                              GPIO HW configuration can be modified afterwards using unitary function @ref LL_GPIO_SetPinSpeed().*/

  uint32_t Drive;        /*!< Specifies the output drive strength for the selected pins.
                              This parameter can be a value of @ref GPIO_LL_EC_DRIVE.
                              Written by LL_GPIO_Init() in every mode, so it must be valid
                              for input and analog pins too (LL_GPIO_StructInit() gives the reset value).

                              GPIO HW configuration can be modified afterwards using unitary function @ref LL_GPIO_SetPinDrive().*/

  uint32_t Pull;         /*!< Specifies the operating Pull-up/Pull down for the selected pins.
                              This parameter can be a value of @ref GPIO_LL_EC_PULL.

                              GPIO HW configuration can be modified afterwards using unitary function @ref LL_GPIO_SetPinPull().*/

  uint32_t InputType;    /*!< Specifies the input buffer type for the selected pins.
                              This parameter can be a value of @ref GPIO_LL_EC_INPUT_TYPE.

                              GPIO HW configuration can be modified afterwards using unitary function @ref LL_GPIO_SetPinInputType().*/

  uint32_t Alternate;    /*!< Specifies the Peripheral to be connected to the selected pins.
                              This parameter can be a value of @ref GPIO_LL_EC_AF.

                              GPIO HW configuration can be modified afterwards using unitary function @ref LL_GPIO_SetAFPin_0_7() and LL_GPIO_SetAFPin_8_15().*/
} LL_GPIO_InitTypeDef;

/**
  * @}
  */
#endif /* USE_FULL_LL_DRIVER */

/* Exported constants --------------------------------------------------------*/
/** @defgroup GPIO_LL_Exported_Constants GPIO Exported Constants
  * @{
  */

/** @defgroup GPIO_LL_EC_PIN PIN
  * @{
  */
#define LL_GPIO_PIN_0                      GPIO_SET_SET0  /*!< Select pin 0 */
#define LL_GPIO_PIN_1                      GPIO_SET_SET1  /*!< Select pin 1 */
#define LL_GPIO_PIN_2                      GPIO_SET_SET2  /*!< Select pin 2 */
#define LL_GPIO_PIN_3                      GPIO_SET_SET3  /*!< Select pin 3 */
#define LL_GPIO_PIN_4                      GPIO_SET_SET4  /*!< Select pin 4 */
#define LL_GPIO_PIN_5                      GPIO_SET_SET5  /*!< Select pin 5 */
#define LL_GPIO_PIN_6                      GPIO_SET_SET6  /*!< Select pin 6 */
#define LL_GPIO_PIN_7                      GPIO_SET_SET7  /*!< Select pin 7 */
#define LL_GPIO_PIN_8                      GPIO_SET_SET8  /*!< Select pin 8 */
#define LL_GPIO_PIN_9                      GPIO_SET_SET9  /*!< Select pin 9 */
#define LL_GPIO_PIN_10                     GPIO_SET_SET10 /*!< Select pin 10 */
#define LL_GPIO_PIN_11                     GPIO_SET_SET11 /*!< Select pin 11 */
#define LL_GPIO_PIN_12                     GPIO_SET_SET12 /*!< Select pin 12 */
#define LL_GPIO_PIN_13                     GPIO_SET_SET13 /*!< Select pin 13 */
#define LL_GPIO_PIN_14                     GPIO_SET_SET14 /*!< Select pin 14 */
#define LL_GPIO_PIN_15                     GPIO_SET_SET15 /*!< Select pin 15 */
#define LL_GPIO_PIN_ALL                    (GPIO_SET_SET0  | GPIO_SET_SET1  | GPIO_SET_SET2  | \
                                            GPIO_SET_SET3  | GPIO_SET_SET4  | GPIO_SET_SET5  | \
                                            GPIO_SET_SET6  | GPIO_SET_SET7  | GPIO_SET_SET8  | \
                                            GPIO_SET_SET9  | GPIO_SET_SET10 | GPIO_SET_SET11 | \
                                            GPIO_SET_SET12 | GPIO_SET_SET13 | GPIO_SET_SET14 | \
                                            GPIO_SET_SET15) /*!< Select all pins */
/**
  * @}
  */

/** @defgroup GPIO_LL_EC_MODE Mode
  * @{
  */
#define LL_GPIO_MODE_INPUT                 0x00000000U /*!< Select input mode */
#define LL_GPIO_MODE_OUTPUT                GPIO_MODE_MODE0_0  /*!< Select output mode */
#define LL_GPIO_MODE_ALTERNATE             GPIO_MODE_MODE0_1  /*!< Select alternate function mode */
#define LL_GPIO_MODE_ANALOG                GPIO_MODE_MODE0    /*!< Select analog mode (reset value) */
/**
  * @}
  */

/** @defgroup GPIO_LL_EC_SPEED Output slew rate
  * @{
  */
#define LL_GPIO_SPEED_HIGH                 0x00000000U /*!< High slew rate (SR = 0, reset value) */
#define LL_GPIO_SPEED_LOW                  0x00000001U /*!< Low slew rate (SR = 1) */
/**
  * @}
  */

/** @defgroup GPIO_LL_EC_DRIVE Output drive strength
  * @{
  */
#define LL_GPIO_DRIVE_2MA                  0x00000000U      /*!< 2 mA */
#define LL_GPIO_DRIVE_4MA                  GPIO_DS_DS0_0    /*!< 4 mA (reset value) */
#define LL_GPIO_DRIVE_8MA                  GPIO_DS_DS0_1    /*!< 8 mA */
#define LL_GPIO_DRIVE_12MA                 GPIO_DS_DS0      /*!< 12 mA */
/**
  * @}
  */

/** @defgroup GPIO_LL_EC_PULL Pull Up Pull Down
  * @{
  */
#define LL_GPIO_PULL_NO                    0x00000000U /*!< Select I/O no pull (PE = 0, reset value) */
#define LL_GPIO_PULL_UP                    0x00000001U /*!< Select I/O pull up (PE = 1, PS = 1) */
#define LL_GPIO_PULL_DOWN                  0x00000002U /*!< Select I/O pull down (PE = 1, PS = 0) */
/**
  * @}
  */

/** @defgroup GPIO_LL_EC_INPUT_TYPE Input buffer type
  * @{
  */
#define LL_GPIO_INPUT_CMOS                 0x00000000U /*!< CMOS input buffer (reset value) */
#define LL_GPIO_INPUT_SCHMITT              0x00000001U /*!< Schmitt trigger input buffer */
/**
  * @}
  */

/** @defgroup GPIO_LL_EC_AF Alternate Function
  * @note   Which peripheral each number selects is pin dependent: see the pin
  *         multiplexing table of the datasheet.
  * @{
  */
#define LL_GPIO_AF_0                       0x0000000U /*!< Select alternate function 0 */
#define LL_GPIO_AF_1                       0x0000001U /*!< Select alternate function 1 */
#define LL_GPIO_AF_2                       0x0000002U /*!< Select alternate function 2 */
#define LL_GPIO_AF_3                       0x0000003U /*!< Select alternate function 3 */
#define LL_GPIO_AF_4                       0x0000004U /*!< Select alternate function 4 */
#define LL_GPIO_AF_5                       0x0000005U /*!< Select alternate function 5 */
#define LL_GPIO_AF_6                       0x0000006U /*!< Select alternate function 6 */
#define LL_GPIO_AF_7                       0x0000007U /*!< Select alternate function 7 */
#define LL_GPIO_AF_8                       0x0000008U /*!< Select alternate function 8 */
#define LL_GPIO_AF_9                       0x0000009U /*!< Select alternate function 9 */
#define LL_GPIO_AF_10                      0x000000AU /*!< Select alternate function 10 */
#define LL_GPIO_AF_11                      0x000000BU /*!< Select alternate function 11 */
#define LL_GPIO_AF_12                      0x000000CU /*!< Select alternate function 12 */
#define LL_GPIO_AF_13                      0x000000DU /*!< Select alternate function 13 */
#define LL_GPIO_AF_14                      0x000000EU /*!< Select alternate function 14 */
#define LL_GPIO_AF_15                      0x000000FU /*!< Select alternate function 15 */
/**
  * @}
  */

/** @defgroup GPIO_LL_EC_TRIGGER Interrupt trigger mode
  * @{
  */
#define LL_GPIO_TRIGGER_EDGE               0x00000000U /*!< Edge sensitive (IS = 0, reset value) */
#define LL_GPIO_TRIGGER_LEVEL              0x00000001U /*!< Level sensitive (IS = 1) */
/**
  * @}
  */

/** @defgroup GPIO_LL_EC_POLARITY Interrupt trigger polarity
  * @{
  */
#define LL_GPIO_POLARITY_FALLING           0x00000000U /*!< Falling edge or low level (IEV = 0, reset value) */
#define LL_GPIO_POLARITY_RISING            0x00000001U /*!< Rising edge or high level (IEV = 1) */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/
/** @defgroup GPIO_LL_Exported_Macros GPIO Exported Macros
  * @{
  */

/** @defgroup GPIO_LL_EM_WRITE_READ Common Write and read registers Macros
  * @{
  */

/**
  * @brief  Write a value in GPIO register
  * @param  __INSTANCE__ GPIO Instance
  * @param  __REG__ Register to be written
  * @param  __VALUE__ Value to be written in the register
  * @retval None
  */
#define LL_GPIO_WriteReg(__INSTANCE__, __REG__, __VALUE__) WRITE_REG(__INSTANCE__->__REG__, (__VALUE__))

/**
  * @brief  Read a value in GPIO register
  * @param  __INSTANCE__ GPIO Instance
  * @param  __REG__ Register to be read
  * @retval Register value
  */
#define LL_GPIO_ReadReg(__INSTANCE__, __REG__) READ_REG(__INSTANCE__->__REG__)
/**
  * @}
  */

/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/
/** @defgroup GPIO_LL_Exported_Functions GPIO Exported Functions
  * @{
  */

/** @defgroup GPIO_LL_EF_Port_Configuration Port Configuration
  * @{
  */

/**
  * @brief  Configure gpio mode for a dedicated pin on dedicated port.
  * @note   I/O mode can be Input mode, General purpose output, Alternate function mode or Analog.
  * @note   Warning: only one pin can be passed as parameter.
  * @note   PA13 / PA14 are SWDIO / SWCLK: changing their mode drops the debug connection.
  * @rmtoll MODE         MODEy         LL_GPIO_SetPinMode
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0
  *         @arg @ref LL_GPIO_PIN_1
  *         @arg @ref LL_GPIO_PIN_2
  *         @arg @ref LL_GPIO_PIN_3
  *         @arg @ref LL_GPIO_PIN_4
  *         @arg @ref LL_GPIO_PIN_5
  *         @arg @ref LL_GPIO_PIN_6
  *         @arg @ref LL_GPIO_PIN_7
  *         @arg @ref LL_GPIO_PIN_8
  *         @arg @ref LL_GPIO_PIN_9
  *         @arg @ref LL_GPIO_PIN_10
  *         @arg @ref LL_GPIO_PIN_11
  *         @arg @ref LL_GPIO_PIN_12
  *         @arg @ref LL_GPIO_PIN_13
  *         @arg @ref LL_GPIO_PIN_14
  *         @arg @ref LL_GPIO_PIN_15
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_MODE_INPUT
  *         @arg @ref LL_GPIO_MODE_OUTPUT
  *         @arg @ref LL_GPIO_MODE_ALTERNATE
  *         @arg @ref LL_GPIO_MODE_ANALOG
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_SetPinMode(GPIO_TypeDef *GPIOx, uint32_t Pin, uint32_t Mode)
{
  MODIFY_REG(GPIOx->MODE, (GPIO_MODE_MODE0 << (POSITION_VAL(Pin) * 2U)), (Mode << (POSITION_VAL(Pin) * 2U)));
}

/**
  * @brief  Return gpio mode for a dedicated pin on dedicated port.
  * @note   I/O mode can be Input mode, General purpose output, Alternate function mode or Analog.
  * @note   Warning: only one pin can be passed as parameter.
  * @rmtoll MODE         MODEy         LL_GPIO_GetPinMode
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_GPIO_MODE_INPUT
  *         @arg @ref LL_GPIO_MODE_OUTPUT
  *         @arg @ref LL_GPIO_MODE_ALTERNATE
  *         @arg @ref LL_GPIO_MODE_ANALOG
  */
__STATIC_INLINE uint32_t LL_GPIO_GetPinMode(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return (uint32_t)(READ_BIT(GPIOx->MODE, (GPIO_MODE_MODE0 << (POSITION_VAL(Pin) * 2U))) >> (POSITION_VAL(Pin) * 2U));
}

/**
  * @brief  Configure gpio slew rate for a dedicated pin on dedicated port.
  * @note   Several pins can be passed as parameter.
  * @rmtoll SR           SRy           LL_GPIO_SetPinSpeed
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @param  Speed This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_SPEED_HIGH
  *         @arg @ref LL_GPIO_SPEED_LOW
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_SetPinSpeed(GPIO_TypeDef *GPIOx, uint32_t PinMask, uint32_t Speed)
{
  if (Speed == LL_GPIO_SPEED_LOW)
  {
    SET_BIT(GPIOx->SR, PinMask);
  }
  else
  {
    CLEAR_BIT(GPIOx->SR, PinMask);
  }
}

/**
  * @brief  Return gpio slew rate for a dedicated pin on dedicated port.
  * @note   Warning: only one pin can be passed as parameter.
  * @rmtoll SR           SRy           LL_GPIO_GetPinSpeed
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_GPIO_SPEED_HIGH
  *         @arg @ref LL_GPIO_SPEED_LOW
  */
__STATIC_INLINE uint32_t LL_GPIO_GetPinSpeed(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return ((READ_BIT(GPIOx->SR, Pin) != 0U) ? LL_GPIO_SPEED_LOW : LL_GPIO_SPEED_HIGH);
}

/**
  * @brief  Configure gpio output drive strength for a dedicated pin on dedicated port.
  * @note   Warning: only one pin can be passed as parameter.
  * @note   Drive is masked to its 2-bit field before it is shifted into place.
  *         Without the mask an out-of-range value (an uninitialised structure
  *         field, say) would spill into the DS bits of the neighbouring pins
  *         and change *their* drive strength; with it, only this pin can be
  *         wrong.
  * @rmtoll DS           DSy           LL_GPIO_SetPinDrive
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @param  Drive This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_DRIVE_2MA
  *         @arg @ref LL_GPIO_DRIVE_4MA
  *         @arg @ref LL_GPIO_DRIVE_8MA
  *         @arg @ref LL_GPIO_DRIVE_12MA
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_SetPinDrive(GPIO_TypeDef *GPIOx, uint32_t Pin, uint32_t Drive)
{
  MODIFY_REG(GPIOx->DS, (GPIO_DS_DS0 << (POSITION_VAL(Pin) * 2U)), ((Drive & GPIO_DS_DS0) << (POSITION_VAL(Pin) * 2U)));
}

/**
  * @brief  Return gpio output drive strength for a dedicated pin on dedicated port.
  * @note   Warning: only one pin can be passed as parameter.
  * @rmtoll DS           DSy           LL_GPIO_GetPinDrive
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_GPIO_DRIVE_2MA
  *         @arg @ref LL_GPIO_DRIVE_4MA
  *         @arg @ref LL_GPIO_DRIVE_8MA
  *         @arg @ref LL_GPIO_DRIVE_12MA
  */
__STATIC_INLINE uint32_t LL_GPIO_GetPinDrive(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return (uint32_t)(READ_BIT(GPIOx->DS, (GPIO_DS_DS0 << (POSITION_VAL(Pin) * 2U))) >> (POSITION_VAL(Pin) * 2U));
}

/**
  * @brief  Configure gpio pull-up or pull-down for a dedicated pin on a dedicated port.
  * @note   Warning: only one pin can be passed as parameter.
  * @note   PE (enable) is at bit y + 16, PS (direction) at bit y; both are written together
  *         and LL_GPIO_PULL_NO really clears the enable bit.
  * @rmtoll PULL         PEy           LL_GPIO_SetPinPull\n
  *         PULL         PSy           LL_GPIO_SetPinPull
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @param  Pull This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PULL_NO
  *         @arg @ref LL_GPIO_PULL_UP
  *         @arg @ref LL_GPIO_PULL_DOWN
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_SetPinPull(GPIO_TypeDef *GPIOx, uint32_t Pin, uint32_t Pull)
{
  uint32_t value = 0U;

  if (Pull != LL_GPIO_PULL_NO)
  {
    value = (Pin << GPIO_PULL_PE0_Pos);
    if (Pull == LL_GPIO_PULL_UP)
    {
      value |= Pin;
    }
  }
  MODIFY_REG(GPIOx->PULL, (Pin << GPIO_PULL_PE0_Pos) | Pin, value);
}

/**
  * @brief  Return gpio pull-up or pull-down for a dedicated pin on a dedicated port
  * @note   Warning: only one pin can be passed as parameter.
  * @rmtoll PULL         PEy           LL_GPIO_GetPinPull\n
  *         PULL         PSy           LL_GPIO_GetPinPull
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_GPIO_PULL_NO
  *         @arg @ref LL_GPIO_PULL_UP
  *         @arg @ref LL_GPIO_PULL_DOWN
  */
__STATIC_INLINE uint32_t LL_GPIO_GetPinPull(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  uint32_t pull = LL_GPIO_PULL_NO;
  uint32_t reg  = READ_REG(GPIOx->PULL);

  if ((reg & (Pin << GPIO_PULL_PE0_Pos)) != 0U)
  {
    pull = ((reg & Pin) != 0U) ? LL_GPIO_PULL_UP : LL_GPIO_PULL_DOWN;
  }
  return pull;
}

/**
  * @brief  Configure gpio input buffer type for a dedicated pin on dedicated port.
  * @note   Several pins can be passed as parameter.
  * @rmtoll IM           IMy           LL_GPIO_SetPinInputType
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @param  InputType This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_INPUT_CMOS
  *         @arg @ref LL_GPIO_INPUT_SCHMITT
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_SetPinInputType(GPIO_TypeDef *GPIOx, uint32_t PinMask, uint32_t InputType)
{
  if (InputType == LL_GPIO_INPUT_SCHMITT)
  {
    SET_BIT(GPIOx->IM, PinMask);
  }
  else
  {
    CLEAR_BIT(GPIOx->IM, PinMask);
  }
}

/**
  * @brief  Return gpio input buffer type for a dedicated pin on dedicated port.
  * @note   Warning: only one pin can be passed as parameter.
  * @rmtoll IM           IMy           LL_GPIO_GetPinInputType
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_GPIO_INPUT_CMOS
  *         @arg @ref LL_GPIO_INPUT_SCHMITT
  */
__STATIC_INLINE uint32_t LL_GPIO_GetPinInputType(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return ((READ_BIT(GPIOx->IM, Pin) != 0U) ? LL_GPIO_INPUT_SCHMITT : LL_GPIO_INPUT_CMOS);
}

/**
  * @brief  Configure gpio alternate function of a dedicated pin from 0 to 7 for a dedicated port.
  * @note   Possible values are from AF0 to AF15 depending on target.
  * @note   Warning: only one pin can be passed as parameter.
  * @rmtoll AFL          AFLy          LL_GPIO_SetAFPin_0_7
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_7
  * @param  Alternate This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_AF_0 .. @ref LL_GPIO_AF_15
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_SetAFPin_0_7(GPIO_TypeDef *GPIOx, uint32_t Pin, uint32_t Alternate)
{
  MODIFY_REG(GPIOx->AFL, (GPIO_AFL_AFL0 << (POSITION_VAL(Pin) * 4U)), (Alternate << (POSITION_VAL(Pin) * 4U)));
}

/**
  * @brief  Return gpio alternate function of a dedicated pin from 0 to 7 for a dedicated port.
  * @rmtoll AFL          AFLy          LL_GPIO_GetAFPin_0_7
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_7
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_GPIO_AF_0 .. @ref LL_GPIO_AF_15
  */
__STATIC_INLINE uint32_t LL_GPIO_GetAFPin_0_7(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return (uint32_t)(READ_BIT(GPIOx->AFL, (GPIO_AFL_AFL0 << (POSITION_VAL(Pin) * 4U))) >> (POSITION_VAL(Pin) * 4U));
}

/**
  * @brief  Configure gpio alternate function of a dedicated pin from 8 to 15 for a dedicated port.
  * @note   Possible values are from AF0 to AF15 depending on target.
  * @note   Warning: only one pin can be passed as parameter.
  * @rmtoll AFH          AFHy          LL_GPIO_SetAFPin_8_15
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_8 .. @ref LL_GPIO_PIN_15
  * @param  Alternate This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_AF_0 .. @ref LL_GPIO_AF_15
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_SetAFPin_8_15(GPIO_TypeDef *GPIOx, uint32_t Pin, uint32_t Alternate)
{
  MODIFY_REG(GPIOx->AFH, (GPIO_AFH_AFH0 << (POSITION_VAL(Pin >> 8U) * 4U)), (Alternate << (POSITION_VAL(Pin >> 8U) * 4U)));
}

/**
  * @brief  Return gpio alternate function of a dedicated pin from 8 to 15 for a dedicated port.
  * @note   Possible values are from AF0 to AF15 depending on target.
  * @rmtoll AFH          AFHy          LL_GPIO_GetAFPin_8_15
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_8 .. @ref LL_GPIO_PIN_15
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_GPIO_AF_0 .. @ref LL_GPIO_AF_15
  */
__STATIC_INLINE uint32_t LL_GPIO_GetAFPin_8_15(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return (uint32_t)(READ_BIT(GPIOx->AFH, (GPIO_AFH_AFH0 << (POSITION_VAL(Pin >> 8U) * 4U))) >> (POSITION_VAL(Pin >> 8U) * 4U));
}

/**
  * @brief  Lock configuration of several pins for a dedicated port.
  * @note   Locks MODE, IM, PULL, SR, DS, AFL and AFH of the pins until the next
  *         reset. Unlike other devices there is no key sequence: the LOCK bit
  *         is simply set and cannot be cleared by software.
  * @rmtoll LOCK         LOCKy         LL_GPIO_LockPin
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_LockPin(GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  SET_BIT(GPIOx->LOCK, PinMask);
}

/**
  * @brief  Return 1 if all pins passed as parameter, of a dedicated port, are locked. else Return 0.
  * @rmtoll LOCK         LOCKy         LL_GPIO_IsPinLocked
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_GPIO_IsPinLocked(const GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  return ((READ_BIT(GPIOx->LOCK, PinMask) == (PinMask)) ? 1UL : 0UL);
}

/**
  * @brief  Return 1 if one of the pin passed as parameter, of a dedicated port, is locked. else return 0.
  * @rmtoll LOCK         LOCKy         LL_GPIO_IsAnyPinLocked
  * @param  GPIOx GPIO Port
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_GPIO_IsAnyPinLocked(const GPIO_TypeDef *GPIOx)
{
  return ((READ_BIT(GPIOx->LOCK, LL_GPIO_PIN_ALL) != 0U) ? 1UL : 0UL);
}

/**
  * @}
  */

/** @defgroup GPIO_LL_EF_Data_Access Data Access
  * @{
  */

/**
  * @brief  Return full input data register value for a dedicated port.
  * @rmtoll IDATA        IDATAy        LL_GPIO_ReadInputPort
  * @param  GPIOx GPIO Port
  * @retval Input data register value of port
  */
__STATIC_INLINE uint32_t LL_GPIO_ReadInputPort(const GPIO_TypeDef *GPIOx)
{
  return (uint32_t)(READ_REG(GPIOx->IDATA));
}

/**
  * @brief  Return if input data level for several pins of dedicated port is high or low.
  * @rmtoll IDATA        IDATAy        LL_GPIO_IsInputPinSet
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_GPIO_IsInputPinSet(const GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  return ((READ_BIT(GPIOx->IDATA, PinMask) == (PinMask)) ? 1UL : 0UL);
}

/**
  * @brief  Write output data register for the port.
  * @rmtoll ODATA        ODATAy        LL_GPIO_WriteOutputPort
  * @param  GPIOx GPIO Port
  * @param  PortValue Level value for each pin of the port
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_WriteOutputPort(GPIO_TypeDef *GPIOx, uint32_t PortValue)
{
  WRITE_REG(GPIOx->ODATA, PortValue);
}

/**
  * @brief  Return full output data register value for a dedicated port.
  * @rmtoll ODATA        ODATAy        LL_GPIO_ReadOutputPort
  * @param  GPIOx GPIO Port
  * @retval Output data register value of port
  */
__STATIC_INLINE uint32_t LL_GPIO_ReadOutputPort(const GPIO_TypeDef *GPIOx)
{
  return (uint32_t)(READ_REG(GPIOx->ODATA));
}

/**
  * @brief  Return if input data level for several pins of dedicated port is high or low.
  * @rmtoll ODATA        ODATAy        LL_GPIO_IsOutputPinSet
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_GPIO_IsOutputPinSet(const GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  return ((READ_BIT(GPIOx->ODATA, PinMask) == (PinMask)) ? 1UL : 0UL);
}

/**
  * @brief  Set several pins to high level on dedicated gpio port.
  * @rmtoll SET          SETy          LL_GPIO_SetOutputPin
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_SetOutputPin(GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  WRITE_REG(GPIOx->SET, PinMask);
}

/**
  * @brief  Set several pins to low level on dedicated gpio port.
  * @rmtoll CLR          CLRy          LL_GPIO_ResetOutputPin
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_ResetOutputPin(GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  WRITE_REG(GPIOx->CLR, PinMask);
}

/**
  * @brief  Toggle data value for several pin of dedicated port.
  * @note   Two atomic writes (SET for the pins currently low, CLR for the pins
  *         currently high); the pins of the mask therefore do not all change
  *         in the same cycle.
  * @rmtoll SET          SETy          LL_GPIO_TogglePin\n
  *         CLR          CLRy          LL_GPIO_TogglePin
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_TogglePin(GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  uint32_t odata = READ_REG(GPIOx->ODATA);

  WRITE_REG(GPIOx->SET, (~odata) & PinMask);
  WRITE_REG(GPIOx->CLR, odata & PinMask);
}

/**
  * @}
  */

/** @defgroup GPIO_LL_EF_Input_Filter Input filter
  * @{
  */

/**
  * @brief  Enable the input filter (debounce) on a pin.
  * @note   Only ONE pin per port may have the filter enabled at a time: this
  *         function writes GPIOx_DBEN, so the filter of the other pins of the
  *         port is disabled. With the filter off, a level interrupt works
  *         without clock.
  * @rmtoll DBEN         DBENy         LL_GPIO_EnableInputFilter
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_EnableInputFilter(GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  WRITE_REG(GPIOx->DBEN, Pin);
}

/**
  * @brief  Disable the input filter (debounce) on several pins.
  * @rmtoll DBEN         DBENy         LL_GPIO_DisableInputFilter
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_DisableInputFilter(GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  CLEAR_BIT(GPIOx->DBEN, PinMask);
}

/**
  * @brief  Check if the input filter is enabled on a pin.
  * @rmtoll DBEN         DBENy         LL_GPIO_IsEnabledInputFilter
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_GPIO_IsEnabledInputFilter(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return ((READ_BIT(GPIOx->DBEN, Pin) == Pin) ? 1UL : 0UL);
}

/**
  * @brief  Set the input filter length of the port (number of filter clock cycles).
  * @note   One value per port, shared by the pin the filter is enabled on.
  *         The clock the cycles refer to is not stated in the manual.
  * @rmtoll DBL          DBL           LL_GPIO_SetInputFilterLength
  * @param  GPIOx GPIO Port
  * @param  Cycles Value between 0 and 0xFFFFFFFF
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_SetInputFilterLength(GPIO_TypeDef *GPIOx, uint32_t Cycles)
{
  WRITE_REG(GPIOx->DBL, Cycles);
}

/**
  * @brief  Get the input filter length of the port.
  * @rmtoll DBL          DBL           LL_GPIO_GetInputFilterLength
  * @param  GPIOx GPIO Port
  * @retval Value between 0 and 0xFFFFFFFF
  */
__STATIC_INLINE uint32_t LL_GPIO_GetInputFilterLength(const GPIO_TypeDef *GPIOx)
{
  return (uint32_t)(READ_REG(GPIOx->DBL));
}

/**
  * @}
  */

/** @defgroup GPIO_LL_EF_IT_Management Pin interrupt management
  * @note   Sequence: configure the trigger (LL_GPIO_SetPinTriggerMode / Polarity /
  *         EnableDoubleEdge), route the EXTI line to this port
  *         (LL_SYSCFG_SetEXTISource), clear stale requests (LL_GPIO_ClearFlag),
  *         then LL_GPIO_EnableIT and NVIC_EnableIRQ(EXTIn_IRQn).
  * @{
  */

/**
  * @brief  Select edge or level detection for several pins.
  * @rmtoll IS           ISy           LL_GPIO_SetPinTriggerMode
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @param  Mode This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_TRIGGER_EDGE
  *         @arg @ref LL_GPIO_TRIGGER_LEVEL
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_SetPinTriggerMode(GPIO_TypeDef *GPIOx, uint32_t PinMask, uint32_t Mode)
{
  if (Mode == LL_GPIO_TRIGGER_LEVEL)
  {
    SET_BIT(GPIOx->IS, PinMask);
  }
  else
  {
    CLEAR_BIT(GPIOx->IS, PinMask);
  }
}

/**
  * @brief  Return the detection mode of a pin.
  * @rmtoll IS           ISy           LL_GPIO_GetPinTriggerMode
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_GPIO_TRIGGER_EDGE
  *         @arg @ref LL_GPIO_TRIGGER_LEVEL
  */
__STATIC_INLINE uint32_t LL_GPIO_GetPinTriggerMode(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return ((READ_BIT(GPIOx->IS, Pin) != 0U) ? LL_GPIO_TRIGGER_LEVEL : LL_GPIO_TRIGGER_EDGE);
}

/**
  * @brief  Select the active edge (or level) for several pins.
  * @note   Ignored for the edge that has double edge enabled (IBE = 1).
  * @rmtoll IEV          IEVy          LL_GPIO_SetPinTriggerPolarity
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @param  Polarity This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_POLARITY_FALLING
  *         @arg @ref LL_GPIO_POLARITY_RISING
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_SetPinTriggerPolarity(GPIO_TypeDef *GPIOx, uint32_t PinMask, uint32_t Polarity)
{
  if (Polarity == LL_GPIO_POLARITY_RISING)
  {
    SET_BIT(GPIOx->IEV, PinMask);
  }
  else
  {
    CLEAR_BIT(GPIOx->IEV, PinMask);
  }
}

/**
  * @brief  Return the active edge (or level) of a pin.
  * @rmtoll IEV          IEVy          LL_GPIO_GetPinTriggerPolarity
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval Returned value can be one of the following values:
  *         @arg @ref LL_GPIO_POLARITY_FALLING
  *         @arg @ref LL_GPIO_POLARITY_RISING
  */
__STATIC_INLINE uint32_t LL_GPIO_GetPinTriggerPolarity(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return ((READ_BIT(GPIOx->IEV, Pin) != 0U) ? LL_GPIO_POLARITY_RISING : LL_GPIO_POLARITY_FALLING);
}

/**
  * @brief  Trigger on both edges for several pins (edge mode only).
  * @rmtoll IBE          IBEy          LL_GPIO_EnableDoubleEdge
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_EnableDoubleEdge(GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  SET_BIT(GPIOx->IBE, PinMask);
}

/**
  * @brief  Trigger on the single edge selected by LL_GPIO_SetPinTriggerPolarity() for several pins.
  * @rmtoll IBE          IBEy          LL_GPIO_DisableDoubleEdge
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_DisableDoubleEdge(GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  CLEAR_BIT(GPIOx->IBE, PinMask);
}

/**
  * @brief  Check if a pin triggers on both edges.
  * @rmtoll IBE          IBEy          LL_GPIO_IsEnabledDoubleEdge
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_GPIO_IsEnabledDoubleEdge(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return ((READ_BIT(GPIOx->IBE, Pin) == Pin) ? 1UL : 0UL);
}

/**
  * @brief  Enable the interrupt of several pins (unmask).
  * @note   Clear stale requests with LL_GPIO_ClearFlag() first, otherwise a
  *         request latched during configuration fires immediately.
  * @rmtoll IEN          IENy          LL_GPIO_EnableIT
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_EnableIT(GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  SET_BIT(GPIOx->IEN, PinMask);
}

/**
  * @brief  Disable the interrupt of several pins (mask).
  * @rmtoll IEN          IENy          LL_GPIO_DisableIT
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_DisableIT(GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  CLEAR_BIT(GPIOx->IEN, PinMask);
}

/**
  * @brief  Check if the interrupt of a pin is enabled.
  * @rmtoll IEN          IENy          LL_GPIO_IsEnabledIT
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_GPIO_IsEnabledIT(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return ((READ_BIT(GPIOx->IEN, Pin) == Pin) ? 1UL : 0UL);
}

/**
  * @brief  Return the raw interrupt status of the port (before the IEN mask).
  * @rmtoll RIS          RISy          LL_GPIO_ReadFlag_RIS
  * @param  GPIOx GPIO Port
  * @retval Pin mask of the pending requests
  */
__STATIC_INLINE uint32_t LL_GPIO_ReadFlag_RIS(const GPIO_TypeDef *GPIOx)
{
  return (uint32_t)(READ_REG(GPIOx->RIS));
}

/**
  * @brief  Return the masked interrupt status of the port (requests that reach the NVIC).
  * @rmtoll MIS          MISy          LL_GPIO_ReadFlag_MIS
  * @param  GPIOx GPIO Port
  * @retval Pin mask of the active interrupts
  */
__STATIC_INLINE uint32_t LL_GPIO_ReadFlag_MIS(const GPIO_TypeDef *GPIOx)
{
  return (uint32_t)(READ_REG(GPIOx->MIS));
}

/**
  * @brief  Check if a raw interrupt request is pending on a pin (before the IEN mask).
  * @rmtoll RIS          RISy          LL_GPIO_IsActiveFlag_RIS
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_GPIO_IsActiveFlag_RIS(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return ((READ_BIT(GPIOx->RIS, Pin) == Pin) ? 1UL : 0UL);
}

/**
  * @brief  Check if a masked interrupt is active on a pin (request enabled and pending).
  * @rmtoll MIS          MISy          LL_GPIO_IsActiveFlag_MIS
  * @param  GPIOx GPIO Port
  * @param  Pin This parameter can be one of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  * @retval State of bit (1 or 0).
  */
__STATIC_INLINE uint32_t LL_GPIO_IsActiveFlag_MIS(const GPIO_TypeDef *GPIOx, uint32_t Pin)
{
  return ((READ_BIT(GPIOx->MIS, Pin) == Pin) ? 1UL : 0UL);
}

/**
  * @brief  Clear the interrupt request of several pins.
  * @note   Write-only register; edge requests are cleared, a level request
  *         re-asserts while the level is present.
  * @rmtoll IC           ICy           LL_GPIO_ClearFlag
  * @param  GPIOx GPIO Port
  * @param  PinMask This parameter can be a combination of the following values:
  *         @arg @ref LL_GPIO_PIN_0 .. @ref LL_GPIO_PIN_15
  *         @arg @ref LL_GPIO_PIN_ALL
  * @retval None
  */
__STATIC_INLINE void LL_GPIO_ClearFlag(GPIO_TypeDef *GPIOx, uint32_t PinMask)
{
  WRITE_REG(GPIOx->IC, PinMask);
}

/**
  * @}
  */

#if defined(USE_FULL_LL_DRIVER)
/** @defgroup GPIO_LL_EF_Init Initialization and de-initialization functions
  * @{
  */

ErrorStatus LL_GPIO_DeInit(GPIO_TypeDef *GPIOx);
ErrorStatus LL_GPIO_Init(GPIO_TypeDef *GPIOx, LL_GPIO_InitTypeDef *GPIO_InitStruct);
void        LL_GPIO_StructInit(LL_GPIO_InitTypeDef *GPIO_InitStruct);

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

#endif /* defined (GPIOA) || defined (GPIOB) || defined (GPIOC) || defined (GPIOD) || defined (GPIOE) || defined (GPIOH) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_GPIO_H */
