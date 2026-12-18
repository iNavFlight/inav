/**
  ******************************************************************************
  * @file    um324xf_ll_bus.h
  * @author  UM Team
  * @version V1.0.0
  * @date    2026-10-19
  * @brief   Header file of BUS LL module.

  @verbatim
                      ##### RCM / PMU clock gating and peripheral reset #####
  ==============================================================================
    [..]
    The peripheral clock gates and reset lines of the UM324xF are spread over
    eight registers pairs, one per bus:

      (+) RCM_AHBCKENR  / RCM_AHBRSTR   : SRAM1..3, QSPI, EMC              (LL_AHB_*)
      (+) RCM_AHB0CKENR / RCM_AHB0RSTR  : USB, CRC, DMA1/2, SDIO, EMAC, DCMI (LL_AHB0_*)
      (+) RCM_AHB1CKENR / RCM_AHB1RSTR  : GPIOA..H, AES, SHA, CORDIC       (LL_AHB1_*)
      (+) RCM_APB0CKENR / RCM_APB0RSTR  : WWDT, UART2, USART7               (LL_APB0_*)
      (+) RCM_APB1CKENR / RCM_APB1RSTR  : UART3..6, TIM2..7, TIM12..14, DAC, I2C1..3, SPI1  (LL_APB1_*)
      (+) RCM_APB2CKENR / RCM_APB2RSTR  : I2S1/2, ADC1/2, SPI2..4, TIM1, TIM8..11, USART8, UART1 (LL_APB2_*)
      (+) RCM_APB3CKENR / RCM_APB3RSTR  : CAN1/2                            (LL_APB3_*)
      (+) PMU_FCCR      / PMU_FRCR      : LPUART, IWDT, LPTIM1/2, RTC       (LL_PMU_*)

    RCM, PMU, SYSCFG, EFC and RNG have no clock gate and are always clocked.

    [..]
    Write protection: RCM registers are only writable after the unlock key
    0xA5A55A5A has been written to RCM_RCMPR, and PMU registers after 0xABCD
    has been written to PMU_CPR (PMU_CPR then reads 1, not the key; board test
    2026-10-18).
    Writes performed while a bank is locked are silently dropped (verified on
    hardware). SystemInit() unlocks both banks and leaves them unlocked; the
    functions below assume that state and do not touch RCMPR / CPR. Use
    LL_RCM_Unlock() / LL_PMU_Unlock() (um324xf_ll_rcm.h / um324xf_ll_pmu.h) if
    the application locks them again.

    [..]
    A peripheral clock enable is followed by a dummy read of the same register,
    so that the clock is running before the first access to the peripheral.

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
#ifndef UM324XF_LL_BUS_H
#define UM324XF_LL_BUS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "um324xf.h"

/** @addtogroup UM324xF_LL_Driver
  * @{
  */

#if defined(RCM) && defined(PMU)

/** @defgroup BUS_LL BUS
  * @{
  */

/* Private types -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/

/* Private constants ---------------------------------------------------------*/

/* Private macros ------------------------------------------------------------*/

/* Exported types ------------------------------------------------------------*/
/* Exported constants --------------------------------------------------------*/
/** @defgroup BUS_LL_Exported_Constants BUS Exported Constants
  * @{
  */

/** @defgroup BUS_LL_EC_AHB_PERIPH  AHB PERIPH
  * @{
  */
#define LL_AHB_PERIPH_ALL               (LL_AHB_PERIPH_SRAM1 | LL_AHB_PERIPH_SRAM2 | LL_AHB_PERIPH_SRAM3 | LL_AHB_PERIPH_QSPI | LL_AHB_PERIPH_EMC)
#define LL_AHB_PERIPH_SRAM1             RCM_AHBCKENR_SRAM1EN            /*!< SRAM1 (128 KB) */
#define LL_AHB_PERIPH_SRAM2             RCM_AHBCKENR_SRAM2EN            /*!< SRAM2 (32 KB) */
#define LL_AHB_PERIPH_SRAM3             RCM_AHBCKENR_SRAM3EN            /*!< SRAM3 (32 KB streaming SRAM) */
#define LL_AHB_PERIPH_QSPI              RCM_AHBCKENR_QSPIEN             /*!< Quad SPI */
#define LL_AHB_PERIPH_EMC               RCM_AHBCKENR_EMCEN              /*!< External memory controller */
/**
  * @}
  */

/** @defgroup BUS_LL_EC_AHB0_PERIPH  AHB0 PERIPH
  * @{
  */
#define LL_AHB0_PERIPH_ALL              (LL_AHB0_PERIPH_USB | LL_AHB0_PERIPH_CRC | LL_AHB0_PERIPH_DMA1 | LL_AHB0_PERIPH_DMA2 | LL_AHB0_PERIPH_SDIO | LL_AHB0_PERIPH_EMAC | LL_AHB0_PERIPH_DCMI)
#define LL_AHB0_PERIPH_USB              RCM_AHB0CKENR_USBEN             /*!< USB device controller */
#define LL_AHB0_PERIPH_CRC              RCM_AHB0CKENR_CRCEN             /*!< CRC unit */
#define LL_AHB0_PERIPH_DMA1             RCM_AHB0CKENR_DMA1EN            /*!< DMA1 controller */
#define LL_AHB0_PERIPH_DMA2             RCM_AHB0CKENR_DMA2EN            /*!< DMA2 controller */
#define LL_AHB0_PERIPH_SDIO             RCM_AHB0CKENR_SDIOEN            /*!< SDIO host */
#define LL_AHB0_PERIPH_EMAC             RCM_AHB0CKENR_EMACEN            /*!< Ethernet MAC */
#define LL_AHB0_PERIPH_DCMI             RCM_AHB0CKENR_DCMIEN            /*!< Camera interface */
/**
  * @}
  */

/** @defgroup BUS_LL_EC_AHB1_PERIPH  AHB1 PERIPH
  * @{
  */
#define LL_AHB1_PERIPH_ALL              (LL_AHB1_PERIPH_GPIOA | LL_AHB1_PERIPH_GPIOB | LL_AHB1_PERIPH_GPIOC | LL_AHB1_PERIPH_GPIOD | LL_AHB1_PERIPH_GPIOE | LL_AHB1_PERIPH_GPIOH | LL_AHB1_PERIPH_AES | LL_AHB1_PERIPH_SHA | LL_AHB1_PERIPH_CORDIC)
#define LL_AHB1_PERIPH_GPIOA            RCM_AHB1CKENR_GPIOAEN           /*!< GPIO port A */
#define LL_AHB1_PERIPH_GPIOB            RCM_AHB1CKENR_GPIOBEN           /*!< GPIO port B */
#define LL_AHB1_PERIPH_GPIOC            RCM_AHB1CKENR_GPIOCEN           /*!< GPIO port C */
#define LL_AHB1_PERIPH_GPIOD            RCM_AHB1CKENR_GPIODEN           /*!< GPIO port D */
#define LL_AHB1_PERIPH_GPIOE            RCM_AHB1CKENR_GPIOEEN           /*!< GPIO port E */
#define LL_AHB1_PERIPH_GPIOH            RCM_AHB1CKENR_GPIOHEN           /*!< GPIO port H */
#define LL_AHB1_PERIPH_AES              RCM_AHB1CKENR_AESEN             /*!< AES accelerator */
#define LL_AHB1_PERIPH_SHA              RCM_AHB1CKENR_SHAEN             /*!< SHA accelerator */
#define LL_AHB1_PERIPH_CORDIC           RCM_AHB1CKENR_CORDICEN          /*!< CORDIC accelerator */
/**
  * @}
  */

/** @defgroup BUS_LL_EC_APB0_PERIPH  APB0 PERIPH
  * @{
  */
#define LL_APB0_PERIPH_ALL              (LL_APB0_PERIPH_WWDT | LL_APB0_PERIPH_UART2 | LL_APB0_PERIPH_USART7)
#define LL_APB0_PERIPH_WWDT             RCM_APB0CKENR_WWDTEN            /*!< Window watchdog */
#define LL_APB0_PERIPH_UART2            RCM_APB0CKENR_UART2EN           /*!< UART2 */
#define LL_APB0_PERIPH_USART7           RCM_APB0CKENR_USART7EN          /*!< USART7 */
/**
  * @}
  */

/** @defgroup BUS_LL_EC_APB1_PERIPH  APB1 PERIPH
  * @{
  */
#define LL_APB1_PERIPH_ALL              (LL_APB1_PERIPH_UART3 | LL_APB1_PERIPH_UART4 | LL_APB1_PERIPH_UART5 | LL_APB1_PERIPH_UART6 | LL_APB1_PERIPH_TIM2 | LL_APB1_PERIPH_TIM3 | LL_APB1_PERIPH_TIM4 | LL_APB1_PERIPH_TIM5 | LL_APB1_PERIPH_TIM6 | LL_APB1_PERIPH_TIM7 | LL_APB1_PERIPH_TIM12 | LL_APB1_PERIPH_TIM13 | LL_APB1_PERIPH_TIM14 | LL_APB1_PERIPH_DAC | LL_APB1_PERIPH_I2C1 | LL_APB1_PERIPH_I2C2 | LL_APB1_PERIPH_I2C3 | LL_APB1_PERIPH_SPI1)
#define LL_APB1_PERIPH_UART3            RCM_APB1CKENR_UART3EN           /*!< UART3 */
#define LL_APB1_PERIPH_UART4            RCM_APB1CKENR_UART4EN           /*!< UART4 */
#define LL_APB1_PERIPH_UART5            RCM_APB1CKENR_UART5EN           /*!< UART5 */
#define LL_APB1_PERIPH_UART6            RCM_APB1CKENR_UART6EN           /*!< UART6 */
#define LL_APB1_PERIPH_TIM2             RCM_APB1CKENR_TIM2EN            /*!< TIM2 */
#define LL_APB1_PERIPH_TIM3             RCM_APB1CKENR_TIM3EN            /*!< TIM3 */
#define LL_APB1_PERIPH_TIM4             RCM_APB1CKENR_TIM4EN            /*!< TIM4 */
#define LL_APB1_PERIPH_TIM5             RCM_APB1CKENR_TIM5EN            /*!< TIM5 */
#define LL_APB1_PERIPH_TIM6             RCM_APB1CKENR_TIM6EN            /*!< TIM6 */
#define LL_APB1_PERIPH_TIM7             RCM_APB1CKENR_TIM7EN            /*!< TIM7 */
#define LL_APB1_PERIPH_TIM12            RCM_APB1CKENR_TIM12EN           /*!< TIM12 */
#define LL_APB1_PERIPH_TIM13            RCM_APB1CKENR_TIM13EN           /*!< TIM13 */
#define LL_APB1_PERIPH_TIM14            RCM_APB1CKENR_TIM14EN           /*!< TIM14 */
#define LL_APB1_PERIPH_DAC              RCM_APB1CKENR_DACEN             /*!< DAC */
#define LL_APB1_PERIPH_I2C1             RCM_APB1CKENR_I2C1EN            /*!< I2C1 */
#define LL_APB1_PERIPH_I2C2             RCM_APB1CKENR_I2C2EN            /*!< I2C2 */
#define LL_APB1_PERIPH_I2C3             RCM_APB1CKENR_I2C3EN            /*!< I2C3 */
#define LL_APB1_PERIPH_SPI1             RCM_APB1CKENR_SPI1EN            /*!< SPI1 */
/**
  * @}
  */

/** @defgroup BUS_LL_EC_APB2_PERIPH  APB2 PERIPH
  * @{
  */
#define LL_APB2_PERIPH_ALL              (LL_APB2_PERIPH_I2S1 | LL_APB2_PERIPH_I2S2 | LL_APB2_PERIPH_ADC1 | LL_APB2_PERIPH_ADC2 | LL_APB2_PERIPH_SPI2 | LL_APB2_PERIPH_SPI3 | LL_APB2_PERIPH_SPI4 | LL_APB2_PERIPH_TIM1 | LL_APB2_PERIPH_TIM8 | LL_APB2_PERIPH_TIM9 | LL_APB2_PERIPH_TIM10 | LL_APB2_PERIPH_TIM11 | LL_APB2_PERIPH_USART8 | LL_APB2_PERIPH_UART1)
#define LL_APB2_PERIPH_I2S1             RCM_APB2CKENR_I2S1EN            /*!< I2S1 */
#define LL_APB2_PERIPH_I2S2             RCM_APB2CKENR_I2S2EN            /*!< I2S2 */
#define LL_APB2_PERIPH_ADC1             RCM_APB2CKENR_ADC1EN            /*!< ADC1 */
#define LL_APB2_PERIPH_ADC2             RCM_APB2CKENR_ADC2EN            /*!< ADC2 */
#define LL_APB2_PERIPH_SPI2             RCM_APB2CKENR_SPI2EN            /*!< SPI2 */
#define LL_APB2_PERIPH_SPI3             RCM_APB2CKENR_SPI3EN            /*!< SPI3 */
#define LL_APB2_PERIPH_SPI4             RCM_APB2CKENR_SPI4EN            /*!< SPI4 */
#define LL_APB2_PERIPH_TIM1             RCM_APB2CKENR_TIM1EN            /*!< TIM1 */
#define LL_APB2_PERIPH_TIM8             RCM_APB2CKENR_TIM8EN            /*!< TIM8 */
#define LL_APB2_PERIPH_TIM9             RCM_APB2CKENR_TIM9EN            /*!< TIM9 */
#define LL_APB2_PERIPH_TIM10            RCM_APB2CKENR_TIM10EN           /*!< TIM10 */
#define LL_APB2_PERIPH_TIM11            RCM_APB2CKENR_TIM11EN           /*!< TIM11 */
#define LL_APB2_PERIPH_USART8           RCM_APB2CKENR_USART8EN          /*!< USART8 */
#define LL_APB2_PERIPH_UART1            RCM_APB2CKENR_UART1EN           /*!< UART1 */
/**
  * @}
  */

/** @defgroup BUS_LL_EC_APB3_PERIPH  APB3 PERIPH
  * @{
  */
#define LL_APB3_PERIPH_ALL              (LL_APB3_PERIPH_CAN1 | LL_APB3_PERIPH_CAN2)
#define LL_APB3_PERIPH_CAN1             RCM_APB3CKENR_CAN1EN            /*!< CAN1 */
#define LL_APB3_PERIPH_CAN2             RCM_APB3CKENR_CAN2EN            /*!< CAN2 */
/**
  * @}
  */

/** @defgroup BUS_LL_EC_PMU_PERIPH  PMU PERIPH
  * @{
  */
#define LL_PMU_PERIPH_ALL               (LL_PMU_PERIPH_LPUART | LL_PMU_PERIPH_IWDT | LL_PMU_PERIPH_LPTIM1 | LL_PMU_PERIPH_LPTIM2 | LL_PMU_PERIPH_RTC)
#define LL_PMU_PERIPH_LPUART            PMU_FCCR_LPUARTEN               /*!< Low-power UART */
#define LL_PMU_PERIPH_IWDT              PMU_FCCR_IWDTEN                 /*!< Independent watchdog */
#define LL_PMU_PERIPH_LPTIM1            PMU_FCCR_LPTIM1EN               /*!< LPTIM1 */
#define LL_PMU_PERIPH_LPTIM2            PMU_FCCR_LPTIM2EN               /*!< LPTIM2 */
#define LL_PMU_PERIPH_RTC               PMU_FCCR_RTCEN                  /*!< RTC */
/**
  * @}
  */

/**
  * @}
  */

/* Exported macro ------------------------------------------------------------*/

/* Exported functions --------------------------------------------------------*/
/** @defgroup BUS_LL_Exported_Functions BUS Exported Functions
  * @{
  */

/** @defgroup BUS_LL_EF_AHB AHB
  * @{
  */

/**
  * @brief  Enable AHB bus peripherals clock.
  * @rmtoll AHBCKENR      xxxEN         LL_AHB_EnableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB_PERIPH_SRAM1
  *         @arg @ref LL_AHB_PERIPH_SRAM2
  *         @arg @ref LL_AHB_PERIPH_SRAM3
  *         @arg @ref LL_AHB_PERIPH_QSPI
  *         @arg @ref LL_AHB_PERIPH_EMC
  *         @arg @ref LL_AHB_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB_EnableClock(uint32_t Periphs)
{
  __IO uint32_t tmpreg;
  SET_BIT(RCM->AHBCKENR, Periphs);
  /* Delay after a peripheral clock enabling */
  tmpreg = READ_BIT(RCM->AHBCKENR, Periphs);
  (void)tmpreg;
}

/**
  * @brief  Check if AHB bus peripheral clock is enabled or not
  * @rmtoll AHBCKENR      xxxEN         LL_AHB_IsEnabledClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB_PERIPH_SRAM1
  *         @arg @ref LL_AHB_PERIPH_SRAM2
  *         @arg @ref LL_AHB_PERIPH_SRAM3
  *         @arg @ref LL_AHB_PERIPH_QSPI
  *         @arg @ref LL_AHB_PERIPH_EMC
  *         @arg @ref LL_AHB_PERIPH_ALL
  * @retval State of Periphs (1 or 0).
  */
__STATIC_INLINE uint32_t LL_AHB_IsEnabledClock(uint32_t Periphs)
{
  return ((READ_BIT(RCM->AHBCKENR, Periphs) == Periphs) ? 1UL : 0UL);
}

/**
  * @brief  Disable AHB bus peripherals clock.
  * @rmtoll AHBCKENR      xxxEN         LL_AHB_DisableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB_PERIPH_SRAM1
  *         @arg @ref LL_AHB_PERIPH_SRAM2
  *         @arg @ref LL_AHB_PERIPH_SRAM3
  *         @arg @ref LL_AHB_PERIPH_QSPI
  *         @arg @ref LL_AHB_PERIPH_EMC
  *         @arg @ref LL_AHB_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB_DisableClock(uint32_t Periphs)
{
  CLEAR_BIT(RCM->AHBCKENR, Periphs);
}

/**
  * @brief  Force AHB bus peripherals reset.
  * @note   The peripheral stays in reset until LL_AHB_ReleaseReset() is called.
  * @rmtoll AHBRSTR      xxxRST        LL_AHB_ForceReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB_PERIPH_SRAM1
  *         @arg @ref LL_AHB_PERIPH_SRAM2
  *         @arg @ref LL_AHB_PERIPH_SRAM3
  *         @arg @ref LL_AHB_PERIPH_QSPI
  *         @arg @ref LL_AHB_PERIPH_EMC
  *         @arg @ref LL_AHB_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB_ForceReset(uint32_t Periphs)
{
  SET_BIT(RCM->AHBRSTR, Periphs);
}

/**
  * @brief  Release AHB bus peripherals reset.
  * @rmtoll AHBRSTR      xxxRST        LL_AHB_ReleaseReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB_PERIPH_SRAM1
  *         @arg @ref LL_AHB_PERIPH_SRAM2
  *         @arg @ref LL_AHB_PERIPH_SRAM3
  *         @arg @ref LL_AHB_PERIPH_QSPI
  *         @arg @ref LL_AHB_PERIPH_EMC
  *         @arg @ref LL_AHB_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB_ReleaseReset(uint32_t Periphs)
{
  CLEAR_BIT(RCM->AHBRSTR, Periphs);
}

/**
  * @}
  */

/** @defgroup BUS_LL_EF_AHB0 AHB0
  * @{
  */

/**
  * @brief  Enable AHB0 bus peripherals clock.
  * @rmtoll AHB0CKENR      xxxEN         LL_AHB0_EnableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB0_PERIPH_USB
  *         @arg @ref LL_AHB0_PERIPH_CRC
  *         @arg @ref LL_AHB0_PERIPH_DMA1
  *         @arg @ref LL_AHB0_PERIPH_DMA2
  *         @arg @ref LL_AHB0_PERIPH_SDIO
  *         @arg @ref LL_AHB0_PERIPH_EMAC
  *         @arg @ref LL_AHB0_PERIPH_DCMI
  *         @arg @ref LL_AHB0_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB0_EnableClock(uint32_t Periphs)
{
  __IO uint32_t tmpreg;
  SET_BIT(RCM->AHB0CKENR, Periphs);
  /* Delay after a peripheral clock enabling */
  tmpreg = READ_BIT(RCM->AHB0CKENR, Periphs);
  (void)tmpreg;
}

/**
  * @brief  Check if AHB0 bus peripheral clock is enabled or not
  * @rmtoll AHB0CKENR      xxxEN         LL_AHB0_IsEnabledClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB0_PERIPH_USB
  *         @arg @ref LL_AHB0_PERIPH_CRC
  *         @arg @ref LL_AHB0_PERIPH_DMA1
  *         @arg @ref LL_AHB0_PERIPH_DMA2
  *         @arg @ref LL_AHB0_PERIPH_SDIO
  *         @arg @ref LL_AHB0_PERIPH_EMAC
  *         @arg @ref LL_AHB0_PERIPH_DCMI
  *         @arg @ref LL_AHB0_PERIPH_ALL
  * @retval State of Periphs (1 or 0).
  */
__STATIC_INLINE uint32_t LL_AHB0_IsEnabledClock(uint32_t Periphs)
{
  return ((READ_BIT(RCM->AHB0CKENR, Periphs) == Periphs) ? 1UL : 0UL);
}

/**
  * @brief  Disable AHB0 bus peripherals clock.
  * @rmtoll AHB0CKENR      xxxEN         LL_AHB0_DisableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB0_PERIPH_USB
  *         @arg @ref LL_AHB0_PERIPH_CRC
  *         @arg @ref LL_AHB0_PERIPH_DMA1
  *         @arg @ref LL_AHB0_PERIPH_DMA2
  *         @arg @ref LL_AHB0_PERIPH_SDIO
  *         @arg @ref LL_AHB0_PERIPH_EMAC
  *         @arg @ref LL_AHB0_PERIPH_DCMI
  *         @arg @ref LL_AHB0_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB0_DisableClock(uint32_t Periphs)
{
  CLEAR_BIT(RCM->AHB0CKENR, Periphs);
}

/**
  * @brief  Force AHB0 bus peripherals reset.
  * @note   The peripheral stays in reset until LL_AHB0_ReleaseReset() is called.
  * @rmtoll AHB0RSTR      xxxRST        LL_AHB0_ForceReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB0_PERIPH_USB
  *         @arg @ref LL_AHB0_PERIPH_CRC
  *         @arg @ref LL_AHB0_PERIPH_DMA1
  *         @arg @ref LL_AHB0_PERIPH_DMA2
  *         @arg @ref LL_AHB0_PERIPH_SDIO
  *         @arg @ref LL_AHB0_PERIPH_EMAC
  *         @arg @ref LL_AHB0_PERIPH_DCMI
  *         @arg @ref LL_AHB0_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB0_ForceReset(uint32_t Periphs)
{
  SET_BIT(RCM->AHB0RSTR, Periphs);
}

/**
  * @brief  Release AHB0 bus peripherals reset.
  * @rmtoll AHB0RSTR      xxxRST        LL_AHB0_ReleaseReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB0_PERIPH_USB
  *         @arg @ref LL_AHB0_PERIPH_CRC
  *         @arg @ref LL_AHB0_PERIPH_DMA1
  *         @arg @ref LL_AHB0_PERIPH_DMA2
  *         @arg @ref LL_AHB0_PERIPH_SDIO
  *         @arg @ref LL_AHB0_PERIPH_EMAC
  *         @arg @ref LL_AHB0_PERIPH_DCMI
  *         @arg @ref LL_AHB0_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB0_ReleaseReset(uint32_t Periphs)
{
  CLEAR_BIT(RCM->AHB0RSTR, Periphs);
}

/**
  * @}
  */

/** @defgroup BUS_LL_EF_AHB1 AHB1
  * @{
  */

/**
  * @brief  Enable AHB1 bus peripherals clock.
  * @rmtoll AHB1CKENR      xxxEN         LL_AHB1_EnableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB1_PERIPH_GPIOA
  *         @arg @ref LL_AHB1_PERIPH_GPIOB
  *         @arg @ref LL_AHB1_PERIPH_GPIOC
  *         @arg @ref LL_AHB1_PERIPH_GPIOD
  *         @arg @ref LL_AHB1_PERIPH_GPIOE
  *         @arg @ref LL_AHB1_PERIPH_GPIOH
  *         @arg @ref LL_AHB1_PERIPH_AES
  *         @arg @ref LL_AHB1_PERIPH_SHA
  *         @arg @ref LL_AHB1_PERIPH_CORDIC
  *         @arg @ref LL_AHB1_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB1_EnableClock(uint32_t Periphs)
{
  __IO uint32_t tmpreg;
  SET_BIT(RCM->AHB1CKENR, Periphs);
  /* Delay after a peripheral clock enabling */
  tmpreg = READ_BIT(RCM->AHB1CKENR, Periphs);
  (void)tmpreg;
}

/**
  * @brief  Check if AHB1 bus peripheral clock is enabled or not
  * @rmtoll AHB1CKENR      xxxEN         LL_AHB1_IsEnabledClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB1_PERIPH_GPIOA
  *         @arg @ref LL_AHB1_PERIPH_GPIOB
  *         @arg @ref LL_AHB1_PERIPH_GPIOC
  *         @arg @ref LL_AHB1_PERIPH_GPIOD
  *         @arg @ref LL_AHB1_PERIPH_GPIOE
  *         @arg @ref LL_AHB1_PERIPH_GPIOH
  *         @arg @ref LL_AHB1_PERIPH_AES
  *         @arg @ref LL_AHB1_PERIPH_SHA
  *         @arg @ref LL_AHB1_PERIPH_CORDIC
  *         @arg @ref LL_AHB1_PERIPH_ALL
  * @retval State of Periphs (1 or 0).
  */
__STATIC_INLINE uint32_t LL_AHB1_IsEnabledClock(uint32_t Periphs)
{
  return ((READ_BIT(RCM->AHB1CKENR, Periphs) == Periphs) ? 1UL : 0UL);
}

/**
  * @brief  Disable AHB1 bus peripherals clock.
  * @rmtoll AHB1CKENR      xxxEN         LL_AHB1_DisableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB1_PERIPH_GPIOA
  *         @arg @ref LL_AHB1_PERIPH_GPIOB
  *         @arg @ref LL_AHB1_PERIPH_GPIOC
  *         @arg @ref LL_AHB1_PERIPH_GPIOD
  *         @arg @ref LL_AHB1_PERIPH_GPIOE
  *         @arg @ref LL_AHB1_PERIPH_GPIOH
  *         @arg @ref LL_AHB1_PERIPH_AES
  *         @arg @ref LL_AHB1_PERIPH_SHA
  *         @arg @ref LL_AHB1_PERIPH_CORDIC
  *         @arg @ref LL_AHB1_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB1_DisableClock(uint32_t Periphs)
{
  CLEAR_BIT(RCM->AHB1CKENR, Periphs);
}

/**
  * @brief  Force AHB1 bus peripherals reset.
  * @note   The peripheral stays in reset until LL_AHB1_ReleaseReset() is called.
  * @rmtoll AHB1RSTR      xxxRST        LL_AHB1_ForceReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB1_PERIPH_GPIOA
  *         @arg @ref LL_AHB1_PERIPH_GPIOB
  *         @arg @ref LL_AHB1_PERIPH_GPIOC
  *         @arg @ref LL_AHB1_PERIPH_GPIOD
  *         @arg @ref LL_AHB1_PERIPH_GPIOE
  *         @arg @ref LL_AHB1_PERIPH_GPIOH
  *         @arg @ref LL_AHB1_PERIPH_AES
  *         @arg @ref LL_AHB1_PERIPH_SHA
  *         @arg @ref LL_AHB1_PERIPH_CORDIC
  *         @arg @ref LL_AHB1_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB1_ForceReset(uint32_t Periphs)
{
  SET_BIT(RCM->AHB1RSTR, Periphs);
}

/**
  * @brief  Release AHB1 bus peripherals reset.
  * @rmtoll AHB1RSTR      xxxRST        LL_AHB1_ReleaseReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_AHB1_PERIPH_GPIOA
  *         @arg @ref LL_AHB1_PERIPH_GPIOB
  *         @arg @ref LL_AHB1_PERIPH_GPIOC
  *         @arg @ref LL_AHB1_PERIPH_GPIOD
  *         @arg @ref LL_AHB1_PERIPH_GPIOE
  *         @arg @ref LL_AHB1_PERIPH_GPIOH
  *         @arg @ref LL_AHB1_PERIPH_AES
  *         @arg @ref LL_AHB1_PERIPH_SHA
  *         @arg @ref LL_AHB1_PERIPH_CORDIC
  *         @arg @ref LL_AHB1_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_AHB1_ReleaseReset(uint32_t Periphs)
{
  CLEAR_BIT(RCM->AHB1RSTR, Periphs);
}

/**
  * @}
  */

/** @defgroup BUS_LL_EF_APB0 APB0
  * @{
  */

/**
  * @brief  Enable APB0 bus peripherals clock.
  * @rmtoll APB0CKENR      xxxEN         LL_APB0_EnableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB0_PERIPH_WWDT
  *         @arg @ref LL_APB0_PERIPH_UART2
  *         @arg @ref LL_APB0_PERIPH_USART7
  *         @arg @ref LL_APB0_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB0_EnableClock(uint32_t Periphs)
{
  __IO uint32_t tmpreg;
  SET_BIT(RCM->APB0CKENR, Periphs);
  /* Delay after a peripheral clock enabling */
  tmpreg = READ_BIT(RCM->APB0CKENR, Periphs);
  (void)tmpreg;
}

/**
  * @brief  Check if APB0 bus peripheral clock is enabled or not
  * @rmtoll APB0CKENR      xxxEN         LL_APB0_IsEnabledClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB0_PERIPH_WWDT
  *         @arg @ref LL_APB0_PERIPH_UART2
  *         @arg @ref LL_APB0_PERIPH_USART7
  *         @arg @ref LL_APB0_PERIPH_ALL
  * @retval State of Periphs (1 or 0).
  */
__STATIC_INLINE uint32_t LL_APB0_IsEnabledClock(uint32_t Periphs)
{
  return ((READ_BIT(RCM->APB0CKENR, Periphs) == Periphs) ? 1UL : 0UL);
}

/**
  * @brief  Disable APB0 bus peripherals clock.
  * @rmtoll APB0CKENR      xxxEN         LL_APB0_DisableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB0_PERIPH_WWDT
  *         @arg @ref LL_APB0_PERIPH_UART2
  *         @arg @ref LL_APB0_PERIPH_USART7
  *         @arg @ref LL_APB0_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB0_DisableClock(uint32_t Periphs)
{
  CLEAR_BIT(RCM->APB0CKENR, Periphs);
}

/**
  * @brief  Force APB0 bus peripherals reset.
  * @note   The peripheral stays in reset until LL_APB0_ReleaseReset() is called.
  * @rmtoll APB0RSTR      xxxRST        LL_APB0_ForceReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB0_PERIPH_WWDT
  *         @arg @ref LL_APB0_PERIPH_UART2
  *         @arg @ref LL_APB0_PERIPH_USART7
  *         @arg @ref LL_APB0_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB0_ForceReset(uint32_t Periphs)
{
  SET_BIT(RCM->APB0RSTR, Periphs);
}

/**
  * @brief  Release APB0 bus peripherals reset.
  * @rmtoll APB0RSTR      xxxRST        LL_APB0_ReleaseReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB0_PERIPH_WWDT
  *         @arg @ref LL_APB0_PERIPH_UART2
  *         @arg @ref LL_APB0_PERIPH_USART7
  *         @arg @ref LL_APB0_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB0_ReleaseReset(uint32_t Periphs)
{
  CLEAR_BIT(RCM->APB0RSTR, Periphs);
}

/**
  * @}
  */

/** @defgroup BUS_LL_EF_APB1 APB1
  * @{
  */

/**
  * @brief  Enable APB1 bus peripherals clock.
  * @rmtoll APB1CKENR      xxxEN         LL_APB1_EnableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB1_PERIPH_UART3
  *         @arg @ref LL_APB1_PERIPH_UART4
  *         @arg @ref LL_APB1_PERIPH_UART5
  *         @arg @ref LL_APB1_PERIPH_UART6
  *         @arg @ref LL_APB1_PERIPH_TIM2
  *         @arg @ref LL_APB1_PERIPH_TIM3
  *         @arg @ref LL_APB1_PERIPH_TIM4
  *         @arg @ref LL_APB1_PERIPH_TIM5
  *         @arg @ref LL_APB1_PERIPH_TIM6
  *         @arg @ref LL_APB1_PERIPH_TIM7
  *         @arg @ref LL_APB1_PERIPH_TIM12
  *         @arg @ref LL_APB1_PERIPH_TIM13
  *         @arg @ref LL_APB1_PERIPH_TIM14
  *         @arg @ref LL_APB1_PERIPH_DAC
  *         @arg @ref LL_APB1_PERIPH_I2C1
  *         @arg @ref LL_APB1_PERIPH_I2C2
  *         @arg @ref LL_APB1_PERIPH_I2C3
  *         @arg @ref LL_APB1_PERIPH_SPI1
  *         @arg @ref LL_APB1_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB1_EnableClock(uint32_t Periphs)
{
  __IO uint32_t tmpreg;
  SET_BIT(RCM->APB1CKENR, Periphs);
  /* Delay after a peripheral clock enabling */
  tmpreg = READ_BIT(RCM->APB1CKENR, Periphs);
  (void)tmpreg;
}

/**
  * @brief  Check if APB1 bus peripheral clock is enabled or not
  * @rmtoll APB1CKENR      xxxEN         LL_APB1_IsEnabledClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB1_PERIPH_UART3
  *         @arg @ref LL_APB1_PERIPH_UART4
  *         @arg @ref LL_APB1_PERIPH_UART5
  *         @arg @ref LL_APB1_PERIPH_UART6
  *         @arg @ref LL_APB1_PERIPH_TIM2
  *         @arg @ref LL_APB1_PERIPH_TIM3
  *         @arg @ref LL_APB1_PERIPH_TIM4
  *         @arg @ref LL_APB1_PERIPH_TIM5
  *         @arg @ref LL_APB1_PERIPH_TIM6
  *         @arg @ref LL_APB1_PERIPH_TIM7
  *         @arg @ref LL_APB1_PERIPH_TIM12
  *         @arg @ref LL_APB1_PERIPH_TIM13
  *         @arg @ref LL_APB1_PERIPH_TIM14
  *         @arg @ref LL_APB1_PERIPH_DAC
  *         @arg @ref LL_APB1_PERIPH_I2C1
  *         @arg @ref LL_APB1_PERIPH_I2C2
  *         @arg @ref LL_APB1_PERIPH_I2C3
  *         @arg @ref LL_APB1_PERIPH_SPI1
  *         @arg @ref LL_APB1_PERIPH_ALL
  * @retval State of Periphs (1 or 0).
  */
__STATIC_INLINE uint32_t LL_APB1_IsEnabledClock(uint32_t Periphs)
{
  return ((READ_BIT(RCM->APB1CKENR, Periphs) == Periphs) ? 1UL : 0UL);
}

/**
  * @brief  Disable APB1 bus peripherals clock.
  * @rmtoll APB1CKENR      xxxEN         LL_APB1_DisableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB1_PERIPH_UART3
  *         @arg @ref LL_APB1_PERIPH_UART4
  *         @arg @ref LL_APB1_PERIPH_UART5
  *         @arg @ref LL_APB1_PERIPH_UART6
  *         @arg @ref LL_APB1_PERIPH_TIM2
  *         @arg @ref LL_APB1_PERIPH_TIM3
  *         @arg @ref LL_APB1_PERIPH_TIM4
  *         @arg @ref LL_APB1_PERIPH_TIM5
  *         @arg @ref LL_APB1_PERIPH_TIM6
  *         @arg @ref LL_APB1_PERIPH_TIM7
  *         @arg @ref LL_APB1_PERIPH_TIM12
  *         @arg @ref LL_APB1_PERIPH_TIM13
  *         @arg @ref LL_APB1_PERIPH_TIM14
  *         @arg @ref LL_APB1_PERIPH_DAC
  *         @arg @ref LL_APB1_PERIPH_I2C1
  *         @arg @ref LL_APB1_PERIPH_I2C2
  *         @arg @ref LL_APB1_PERIPH_I2C3
  *         @arg @ref LL_APB1_PERIPH_SPI1
  *         @arg @ref LL_APB1_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB1_DisableClock(uint32_t Periphs)
{
  CLEAR_BIT(RCM->APB1CKENR, Periphs);
}

/**
  * @brief  Force APB1 bus peripherals reset.
  * @note   The peripheral stays in reset until LL_APB1_ReleaseReset() is called.
  * @rmtoll APB1RSTR      xxxRST        LL_APB1_ForceReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB1_PERIPH_UART3
  *         @arg @ref LL_APB1_PERIPH_UART4
  *         @arg @ref LL_APB1_PERIPH_UART5
  *         @arg @ref LL_APB1_PERIPH_UART6
  *         @arg @ref LL_APB1_PERIPH_TIM2
  *         @arg @ref LL_APB1_PERIPH_TIM3
  *         @arg @ref LL_APB1_PERIPH_TIM4
  *         @arg @ref LL_APB1_PERIPH_TIM5
  *         @arg @ref LL_APB1_PERIPH_TIM6
  *         @arg @ref LL_APB1_PERIPH_TIM7
  *         @arg @ref LL_APB1_PERIPH_TIM12
  *         @arg @ref LL_APB1_PERIPH_TIM13
  *         @arg @ref LL_APB1_PERIPH_TIM14
  *         @arg @ref LL_APB1_PERIPH_DAC
  *         @arg @ref LL_APB1_PERIPH_I2C1
  *         @arg @ref LL_APB1_PERIPH_I2C2
  *         @arg @ref LL_APB1_PERIPH_I2C3
  *         @arg @ref LL_APB1_PERIPH_SPI1
  *         @arg @ref LL_APB1_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB1_ForceReset(uint32_t Periphs)
{
  SET_BIT(RCM->APB1RSTR, Periphs);
}

/**
  * @brief  Release APB1 bus peripherals reset.
  * @rmtoll APB1RSTR      xxxRST        LL_APB1_ReleaseReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB1_PERIPH_UART3
  *         @arg @ref LL_APB1_PERIPH_UART4
  *         @arg @ref LL_APB1_PERIPH_UART5
  *         @arg @ref LL_APB1_PERIPH_UART6
  *         @arg @ref LL_APB1_PERIPH_TIM2
  *         @arg @ref LL_APB1_PERIPH_TIM3
  *         @arg @ref LL_APB1_PERIPH_TIM4
  *         @arg @ref LL_APB1_PERIPH_TIM5
  *         @arg @ref LL_APB1_PERIPH_TIM6
  *         @arg @ref LL_APB1_PERIPH_TIM7
  *         @arg @ref LL_APB1_PERIPH_TIM12
  *         @arg @ref LL_APB1_PERIPH_TIM13
  *         @arg @ref LL_APB1_PERIPH_TIM14
  *         @arg @ref LL_APB1_PERIPH_DAC
  *         @arg @ref LL_APB1_PERIPH_I2C1
  *         @arg @ref LL_APB1_PERIPH_I2C2
  *         @arg @ref LL_APB1_PERIPH_I2C3
  *         @arg @ref LL_APB1_PERIPH_SPI1
  *         @arg @ref LL_APB1_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB1_ReleaseReset(uint32_t Periphs)
{
  CLEAR_BIT(RCM->APB1RSTR, Periphs);
}

/**
  * @}
  */

/** @defgroup BUS_LL_EF_APB2 APB2
  * @{
  */

/**
  * @brief  Enable APB2 bus peripherals clock.
  * @rmtoll APB2CKENR      xxxEN         LL_APB2_EnableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB2_PERIPH_I2S1
  *         @arg @ref LL_APB2_PERIPH_I2S2
  *         @arg @ref LL_APB2_PERIPH_ADC1
  *         @arg @ref LL_APB2_PERIPH_ADC2
  *         @arg @ref LL_APB2_PERIPH_SPI2
  *         @arg @ref LL_APB2_PERIPH_SPI3
  *         @arg @ref LL_APB2_PERIPH_SPI4
  *         @arg @ref LL_APB2_PERIPH_TIM1
  *         @arg @ref LL_APB2_PERIPH_TIM8
  *         @arg @ref LL_APB2_PERIPH_TIM9
  *         @arg @ref LL_APB2_PERIPH_TIM10
  *         @arg @ref LL_APB2_PERIPH_TIM11
  *         @arg @ref LL_APB2_PERIPH_USART8
  *         @arg @ref LL_APB2_PERIPH_UART1
  *         @arg @ref LL_APB2_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB2_EnableClock(uint32_t Periphs)
{
  __IO uint32_t tmpreg;
  SET_BIT(RCM->APB2CKENR, Periphs);
  /* Delay after a peripheral clock enabling */
  tmpreg = READ_BIT(RCM->APB2CKENR, Periphs);
  (void)tmpreg;
}

/**
  * @brief  Check if APB2 bus peripheral clock is enabled or not
  * @rmtoll APB2CKENR      xxxEN         LL_APB2_IsEnabledClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB2_PERIPH_I2S1
  *         @arg @ref LL_APB2_PERIPH_I2S2
  *         @arg @ref LL_APB2_PERIPH_ADC1
  *         @arg @ref LL_APB2_PERIPH_ADC2
  *         @arg @ref LL_APB2_PERIPH_SPI2
  *         @arg @ref LL_APB2_PERIPH_SPI3
  *         @arg @ref LL_APB2_PERIPH_SPI4
  *         @arg @ref LL_APB2_PERIPH_TIM1
  *         @arg @ref LL_APB2_PERIPH_TIM8
  *         @arg @ref LL_APB2_PERIPH_TIM9
  *         @arg @ref LL_APB2_PERIPH_TIM10
  *         @arg @ref LL_APB2_PERIPH_TIM11
  *         @arg @ref LL_APB2_PERIPH_USART8
  *         @arg @ref LL_APB2_PERIPH_UART1
  *         @arg @ref LL_APB2_PERIPH_ALL
  * @retval State of Periphs (1 or 0).
  */
__STATIC_INLINE uint32_t LL_APB2_IsEnabledClock(uint32_t Periphs)
{
  return ((READ_BIT(RCM->APB2CKENR, Periphs) == Periphs) ? 1UL : 0UL);
}

/**
  * @brief  Disable APB2 bus peripherals clock.
  * @rmtoll APB2CKENR      xxxEN         LL_APB2_DisableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB2_PERIPH_I2S1
  *         @arg @ref LL_APB2_PERIPH_I2S2
  *         @arg @ref LL_APB2_PERIPH_ADC1
  *         @arg @ref LL_APB2_PERIPH_ADC2
  *         @arg @ref LL_APB2_PERIPH_SPI2
  *         @arg @ref LL_APB2_PERIPH_SPI3
  *         @arg @ref LL_APB2_PERIPH_SPI4
  *         @arg @ref LL_APB2_PERIPH_TIM1
  *         @arg @ref LL_APB2_PERIPH_TIM8
  *         @arg @ref LL_APB2_PERIPH_TIM9
  *         @arg @ref LL_APB2_PERIPH_TIM10
  *         @arg @ref LL_APB2_PERIPH_TIM11
  *         @arg @ref LL_APB2_PERIPH_USART8
  *         @arg @ref LL_APB2_PERIPH_UART1
  *         @arg @ref LL_APB2_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB2_DisableClock(uint32_t Periphs)
{
  CLEAR_BIT(RCM->APB2CKENR, Periphs);
}

/**
  * @brief  Force APB2 bus peripherals reset.
  * @note   The peripheral stays in reset until LL_APB2_ReleaseReset() is called.
  * @rmtoll APB2RSTR      xxxRST        LL_APB2_ForceReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB2_PERIPH_I2S1
  *         @arg @ref LL_APB2_PERIPH_I2S2
  *         @arg @ref LL_APB2_PERIPH_ADC1
  *         @arg @ref LL_APB2_PERIPH_ADC2
  *         @arg @ref LL_APB2_PERIPH_SPI2
  *         @arg @ref LL_APB2_PERIPH_SPI3
  *         @arg @ref LL_APB2_PERIPH_SPI4
  *         @arg @ref LL_APB2_PERIPH_TIM1
  *         @arg @ref LL_APB2_PERIPH_TIM8
  *         @arg @ref LL_APB2_PERIPH_TIM9
  *         @arg @ref LL_APB2_PERIPH_TIM10
  *         @arg @ref LL_APB2_PERIPH_TIM11
  *         @arg @ref LL_APB2_PERIPH_USART8
  *         @arg @ref LL_APB2_PERIPH_UART1
  *         @arg @ref LL_APB2_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB2_ForceReset(uint32_t Periphs)
{
  SET_BIT(RCM->APB2RSTR, Periphs);
}

/**
  * @brief  Release APB2 bus peripherals reset.
  * @rmtoll APB2RSTR      xxxRST        LL_APB2_ReleaseReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB2_PERIPH_I2S1
  *         @arg @ref LL_APB2_PERIPH_I2S2
  *         @arg @ref LL_APB2_PERIPH_ADC1
  *         @arg @ref LL_APB2_PERIPH_ADC2
  *         @arg @ref LL_APB2_PERIPH_SPI2
  *         @arg @ref LL_APB2_PERIPH_SPI3
  *         @arg @ref LL_APB2_PERIPH_SPI4
  *         @arg @ref LL_APB2_PERIPH_TIM1
  *         @arg @ref LL_APB2_PERIPH_TIM8
  *         @arg @ref LL_APB2_PERIPH_TIM9
  *         @arg @ref LL_APB2_PERIPH_TIM10
  *         @arg @ref LL_APB2_PERIPH_TIM11
  *         @arg @ref LL_APB2_PERIPH_USART8
  *         @arg @ref LL_APB2_PERIPH_UART1
  *         @arg @ref LL_APB2_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB2_ReleaseReset(uint32_t Periphs)
{
  CLEAR_BIT(RCM->APB2RSTR, Periphs);
}

/**
  * @}
  */

/** @defgroup BUS_LL_EF_APB3 APB3
  * @{
  */

/**
  * @brief  Enable APB3 bus peripherals clock.
  * @rmtoll APB3CKENR      xxxEN         LL_APB3_EnableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB3_PERIPH_CAN1
  *         @arg @ref LL_APB3_PERIPH_CAN2
  *         @arg @ref LL_APB3_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB3_EnableClock(uint32_t Periphs)
{
  __IO uint32_t tmpreg;
  SET_BIT(RCM->APB3CKENR, Periphs);
  /* Delay after a peripheral clock enabling */
  tmpreg = READ_BIT(RCM->APB3CKENR, Periphs);
  (void)tmpreg;
}

/**
  * @brief  Check if APB3 bus peripheral clock is enabled or not
  * @rmtoll APB3CKENR      xxxEN         LL_APB3_IsEnabledClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB3_PERIPH_CAN1
  *         @arg @ref LL_APB3_PERIPH_CAN2
  *         @arg @ref LL_APB3_PERIPH_ALL
  * @retval State of Periphs (1 or 0).
  */
__STATIC_INLINE uint32_t LL_APB3_IsEnabledClock(uint32_t Periphs)
{
  return ((READ_BIT(RCM->APB3CKENR, Periphs) == Periphs) ? 1UL : 0UL);
}

/**
  * @brief  Disable APB3 bus peripherals clock.
  * @rmtoll APB3CKENR      xxxEN         LL_APB3_DisableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB3_PERIPH_CAN1
  *         @arg @ref LL_APB3_PERIPH_CAN2
  *         @arg @ref LL_APB3_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB3_DisableClock(uint32_t Periphs)
{
  CLEAR_BIT(RCM->APB3CKENR, Periphs);
}

/**
  * @brief  Force APB3 bus peripherals reset.
  * @note   The peripheral stays in reset until LL_APB3_ReleaseReset() is called.
  * @rmtoll APB3RSTR      xxxRST        LL_APB3_ForceReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB3_PERIPH_CAN1
  *         @arg @ref LL_APB3_PERIPH_CAN2
  *         @arg @ref LL_APB3_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB3_ForceReset(uint32_t Periphs)
{
  SET_BIT(RCM->APB3RSTR, Periphs);
}

/**
  * @brief  Release APB3 bus peripherals reset.
  * @rmtoll APB3RSTR      xxxRST        LL_APB3_ReleaseReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_APB3_PERIPH_CAN1
  *         @arg @ref LL_APB3_PERIPH_CAN2
  *         @arg @ref LL_APB3_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_APB3_ReleaseReset(uint32_t Periphs)
{
  CLEAR_BIT(RCM->APB3RSTR, Periphs);
}

/**
  * @}
  */

/** @defgroup BUS_LL_EF_PMU PMU
  * @{
  */

/**
  * @brief  Enable PMU function-clock domain (RTC / LPUART / IWDT / LPTIM) peripherals clock.
  * @rmtoll FCCR      xxxEN         LL_PMU_EnableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_PMU_PERIPH_LPUART
  *         @arg @ref LL_PMU_PERIPH_IWDT
  *         @arg @ref LL_PMU_PERIPH_LPTIM1
  *         @arg @ref LL_PMU_PERIPH_LPTIM2
  *         @arg @ref LL_PMU_PERIPH_RTC
  *         @arg @ref LL_PMU_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_PMU_EnableClock(uint32_t Periphs)
{
  __IO uint32_t tmpreg;
  SET_BIT(PMU->FCCR, Periphs);
  /* Delay after a peripheral clock enabling */
  tmpreg = READ_BIT(PMU->FCCR, Periphs);
  (void)tmpreg;
}

/**
  * @brief  Check if PMU function-clock domain (RTC / LPUART / IWDT / LPTIM) peripheral clock is enabled or not
  * @rmtoll FCCR      xxxEN         LL_PMU_IsEnabledClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_PMU_PERIPH_LPUART
  *         @arg @ref LL_PMU_PERIPH_IWDT
  *         @arg @ref LL_PMU_PERIPH_LPTIM1
  *         @arg @ref LL_PMU_PERIPH_LPTIM2
  *         @arg @ref LL_PMU_PERIPH_RTC
  *         @arg @ref LL_PMU_PERIPH_ALL
  * @retval State of Periphs (1 or 0).
  */
__STATIC_INLINE uint32_t LL_PMU_IsEnabledClock(uint32_t Periphs)
{
  return ((READ_BIT(PMU->FCCR, Periphs) == Periphs) ? 1UL : 0UL);
}

/**
  * @brief  Disable PMU function-clock domain (RTC / LPUART / IWDT / LPTIM) peripherals clock.
  * @rmtoll FCCR      xxxEN         LL_PMU_DisableClock
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_PMU_PERIPH_LPUART
  *         @arg @ref LL_PMU_PERIPH_IWDT
  *         @arg @ref LL_PMU_PERIPH_LPTIM1
  *         @arg @ref LL_PMU_PERIPH_LPTIM2
  *         @arg @ref LL_PMU_PERIPH_RTC
  *         @arg @ref LL_PMU_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_PMU_DisableClock(uint32_t Periphs)
{
  CLEAR_BIT(PMU->FCCR, Periphs);
}

/**
  * @brief  Force PMU function-clock domain (RTC / LPUART / IWDT / LPTIM) peripherals reset.
  * @note   The peripheral stays in reset until LL_PMU_ReleaseReset() is called.
  * @rmtoll FRCR      xxxRST        LL_PMU_ForceReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_PMU_PERIPH_LPUART
  *         @arg @ref LL_PMU_PERIPH_IWDT
  *         @arg @ref LL_PMU_PERIPH_LPTIM1
  *         @arg @ref LL_PMU_PERIPH_LPTIM2
  *         @arg @ref LL_PMU_PERIPH_RTC
  *         @arg @ref LL_PMU_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_PMU_ForceReset(uint32_t Periphs)
{
  SET_BIT(PMU->FRCR, Periphs);
}

/**
  * @brief  Release PMU function-clock domain (RTC / LPUART / IWDT / LPTIM) peripherals reset.
  * @rmtoll FRCR      xxxRST        LL_PMU_ReleaseReset
  * @param  Periphs This parameter can be a combination of the following values:
  *         @arg @ref LL_PMU_PERIPH_LPUART
  *         @arg @ref LL_PMU_PERIPH_IWDT
  *         @arg @ref LL_PMU_PERIPH_LPTIM1
  *         @arg @ref LL_PMU_PERIPH_LPTIM2
  *         @arg @ref LL_PMU_PERIPH_RTC
  *         @arg @ref LL_PMU_PERIPH_ALL
  * @retval None
  */
__STATIC_INLINE void LL_PMU_ReleaseReset(uint32_t Periphs)
{
  CLEAR_BIT(PMU->FRCR, Periphs);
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

#endif /* defined(RCM) && defined(PMU) */

/**
  * @}
  */

#ifdef __cplusplus
}
#endif

#endif /* UM324XF_LL_BUS_H */
