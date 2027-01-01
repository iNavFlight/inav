/**
  ******************************************************************************
  * @file      startup_um324xf.s
  * @brief     UM324xF Devices vector table and Reset_Handler for GCC toolchains.
  *            Vector table follows the interrupt source table of the UM324xF
  *            User Manual (peripheral instances numbered from 1).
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

  .syntax unified
  .cpu cortex-m4
  .fpu softvfp
  .thumb

.global  g_pfnVectors
.global  Default_Handler

.word  _sidata
.word  _sdata
.word  _edata
.word  _sbss
.word  _ebss

    .section  .text.Reset_Handler
  .weak  Reset_Handler
  .type  Reset_Handler, %function
Reset_Handler:
  ldr   sp, =_estack

/* Enable FPU CP10 and CP11 before any C code runs */
  ldr r0, =0xE000ED88
  ldr r1, [r0]
  orr r1, r1, #(0xF << 20)
  str r1, [r0]
  dsb
  isb

  /* SystemInit unlocks PMU / RCM and restores the reset clock tree (24 MHz)
     without touching .data or .bss */
  bl  SystemInit

  /* Handle RTC backup registers and ROM DFU bootloader requests before RAM is
     initialized so DFU enters with clocks in their reset state */
  bl persistentObjectInit
  bl checkForBootLoaderRequest

  ldr r0, =_sdata
  ldr r1, =_edata
  ldr r2, =_sidata
  movs r3, #0
  b LoopCopyDataInit

CopyDataInit:
  ldr r4, [r2, r3]
  str r4, [r0, r3]
  adds r3, r3, #4

LoopCopyDataInit:
  adds r4, r0, r3
  cmp r4, r1
  bcc CopyDataInit

  ldr r2, =_sbss
  ldr r4, =_ebss
  movs r3, #0
  b LoopFillZerobss

FillZerobss:
  str  r3, [r2]
  adds r2, r2, #4

LoopFillZerobss:
  cmp r2, r4
  bcc FillZerobss

/* Cold SRAM2: zero-fill .sram2_bss (SRAM3 .DMA_RAM is intentionally excluded) */
  ldr r2, =__sram2_bss_start__
  ldr r4, =__sram2_bss_end__
  movs r3, #0
  b LoopFillZeroSram2

FillZeroSram2:
  str  r3, [r2]
  adds r2, r2, #4

LoopFillZeroSram2:
  cmp r2, r4
  bcc FillZeroSram2

/* FASTRAM (0-wait-state SRAM1): copy initialized data, then zero-fill .fastram_bss */
  ldr r0, =_sfastram_data
  ldr r1, =_efastram_data
  ldr r2, =_sfastram_idata
  movs r3, #0
  b LoopCopyFastramData

CopyFastramData:
  ldr r4, [r2, r3]
  str r4, [r0, r3]
  adds r3, r3, #4

LoopCopyFastramData:
  adds r4, r0, r3
  cmp r4, r1
  bcc CopyFastramData

  ldr r2, =__fastram_bss_start__
  ldr r4, =__fastram_bss_end__
  movs r3, #0
  b LoopFillZeroFastram

FillZeroFastram:
  str  r3, [r2]
  adds r2, r2, #4

LoopFillZeroFastram:
  cmp r2, r4
  bcc FillZeroFastram

/* Paint the reserved heap/stack window for runtime stack watermark checks */
  ldr r2, =_heap_stack_begin
  ldr r4, =_heap_stack_end
  ldr r3, =0xa5a5a5a5
  b LoopMarkHeapStack

MarkHeapStack:
  str  r3, [r2]
  adds r2, r2, #4

LoopMarkHeapStack:
  cmp r2, r4
  bcc MarkHeapStack

  bl __libc_init_array
  bl  main
  bx  lr
.size  Reset_Handler, .-Reset_Handler

    .section  .text.Default_Handler,"ax",%progbits
Default_Handler:
Infinite_Loop:
  b  Infinite_Loop
  .size  Default_Handler, .-Default_Handler

   .section  .isr_vector,"a",%progbits
  .type  g_pfnVectors, %object
  .size  g_pfnVectors, .-g_pfnVectors

g_pfnVectors:
  .word  _estack
  .word  Reset_Handler
  .word  NMI_Handler
  .word  HardFault_Handler
  .word  MemManage_Handler
  .word  BusFault_Handler
  .word  UsageFault_Handler
  .word  0
  .word  0
  .word  0
  .word  0
  .word  SVC_Handler
  .word  DebugMon_Handler
  .word  0
  .word  PendSV_Handler
  .word  SysTick_Handler

  /* External Interrupts */
  .word     WWDT_IRQHandler                    /* Window WatchDog                          */
  .word     LVD_IRQHandler                     /* LVD (low voltage detection)              */
  .word     RTC_TAMPER_IRQHandler              /* RTC Tamper and TimeStamp                 */
  .word     0                                  /* Reserved                                 */
  .word     EFC_IRQHandler                     /* Embedded Flash controller                */
  .word     RCM_IRQHandler                     /* Reset and clock module                   */
  .word     EXTI0_IRQHandler                   /* EXTI Line0                               */
  .word     EXTI1_IRQHandler                   /* EXTI Line1                               */
  .word     EXTI2_IRQHandler                   /* EXTI Line2                               */
  .word     EXTI3_IRQHandler                   /* EXTI Line3                               */
  .word     EXTI4_IRQHandler                   /* EXTI Line4                               */
  .word     DMA1_CH0_IRQHandler                /* DMA1 Channel 0                           */
  .word     DMA1_CH1_IRQHandler                /* DMA1 Channel 1                           */
  .word     DMA1_CH2_IRQHandler                /* DMA1 Channel 2                           */
  .word     DMA1_CH3_IRQHandler                /* DMA1 Channel 3                           */
  .word     DMA1_CH4_IRQHandler                /* DMA1 Channel 4                           */
  .word     DMA1_CH5_IRQHandler                /* DMA1 Channel 5                           */
  .word     DMA1_CH6_IRQHandler                /* DMA1 Channel 6                           */
  .word     DMA1_CH7_IRQHandler                /* DMA1 Channel 7                           */
  .word     ADC1_IRQHandler                    /* ADC1                                     */
  .word     ADC2_IRQHandler                    /* ADC2                                     */
  .word     CAN1_IRQHandler                    /* CAN1                                     */
  .word     CAN2_IRQHandler                    /* CAN2                                     */
  .word     EXTI9_5_IRQHandler                 /* External Line[9:5]s                      */
  .word     TIM1_BRK_TIM9_IRQHandler           /* TIM1 Break and TIM9                      */
  .word     TIM1_UP_TIM10_IRQHandler           /* TIM1 Update and TIM10                    */
  .word     TIM1_TRG_COM_TIM11_IRQHandler      /* TIM1 Trigger and Commutation and TIM11   */
  .word     TIM1_CC_IRQHandler                 /* TIM1 Capture Compare                     */
  .word     TIM2_IRQHandler                    /* TIM2                                     */
  .word     TIM3_IRQHandler                    /* TIM3                                     */
  .word     TIM4_IRQHandler                    /* TIM4                                     */
  .word     I2C1_IRQHandler                    /* I2C1                                     */
  .word     I2C2_IRQHandler                    /* I2C2                                     */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     SPI1_IRQHandler                    /* SPI1                                     */
  .word     SPI2_IRQHandler                    /* SPI2                                     */
  .word     USART1_IRQHandler                  /* UART1                                    */
  .word     USART2_IRQHandler                  /* UART2                                    */
  .word     USART3_IRQHandler                  /* UART3                                    */
  .word     EXTI15_10_IRQHandler               /* External Line[15:10]s                    */
  .word     RTC_ALARM_IRQHandler               /* RTC Alarm                                */
  .word     0                                  /* Reserved                                 */
  .word     TIM8_BRK_TIM12_IRQHandler          /* TIM8 Break and TIM12                     */
  .word     TIM8_UP_TIM13_IRQHandler           /* TIM8 Update and TIM13                    */
  .word     TIM8_TRG_COM_TIM14_IRQHandler      /* TIM8 Trigger and Commutation and TIM14   */
  .word     TIM8_CC_IRQHandler                 /* TIM8 Capture Compare                     */
  .word     SDIO_IRQHandler                    /* SDIO                                     */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     TIM5_IRQHandler                    /* TIM5                                     */
  .word     SPI3_IRQHandler                    /* SPI3                                     */
  .word     UART4_IRQHandler                   /* UART4                                    */
  .word     UART5_IRQHandler                   /* UART5                                    */
  .word     TIM6_IRQHandler                    /* TIM6                                     */
  .word     TIM7_IRQHandler                    /* TIM7                                     */
  .word     DMA2_CH0_IRQHandler                /* DMA2 Channel 0                           */
  .word     DMA2_CH1_IRQHandler                /* DMA2 Channel 1                           */
  .word     DMA2_CH2_IRQHandler                /* DMA2 Channel 2                           */
  .word     DMA2_CH3_IRQHandler                /* DMA2 Channel 3                           */
  .word     DMA2_CH4_IRQHandler                /* DMA2 Channel 4                           */
  .word     EMAC_IRQHandler                    /* Ethernet MAC                             */
  .word     SPI4_IRQHandler                    /* SPI4                                     */
  .word     0                                  /* Reserved                                 */
  .word     TS_IRQHandler                      /* Temperature sensor                       */
  .word     OPA1_IRQHandler                    /* OPA1                                     */
  .word     OPA2_IRQHandler                    /* OPA2                                     */
  .word     DAC_IRQHandler                     /* DAC                                      */
  .word     DMA2_CH5_IRQHandler                /* DMA2 Channel 5                           */
  .word     DMA2_CH6_IRQHandler                /* DMA2 Channel 6                           */
  .word     DMA2_CH7_IRQHandler                /* DMA2 Channel 7                           */
  .word     USART6_IRQHandler                  /* UART6                                    */
  .word     I2C3_IRQHandler                    /* I2C3                                     */
  .word     USB_IRQHandler                     /* USB device controller                    */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     USART7_IRQHandler                  /* USART7                                   */
  .word     USART8_IRQHandler                  /* USART8                                   */
  .word     DCMI_IRQHandler                    /* DCMI                                     */
  .word     AES_IRQHandler                     /* AES                                      */
  .word     SHA_IRQHandler                     /* SHA                                      */
  .word     FPU_IRQHandler                     /* FPU                                      */
  .word     ACMP1_IRQHandler                   /* ACMP1 analog comparator                  */
  .word     ACMP2_IRQHandler                   /* ACMP2 analog comparator                  */
  .word     ACMP3_IRQHandler                   /* ACMP3 analog comparator                  */
  .word     I2S1_IRQHandler                    /* I2S1                                     */
  .word     I2S2_IRQHandler                    /* I2S2                                     */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     QSPI_IRQHandler                    /* QSPI                                     */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     IWDT_IRQHandler                    /* IWDT                                     */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     LPUART_IRQHandler                  /* LPUART                                   */
  .word     0                                  /* Reserved                                 */
  .word     LPTIM1_IRQHandler                  /* LPTIM1                                   */
  .word     LPTIM2_IRQHandler                  /* LPTIM2                                   */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */
  .word     0                                  /* Reserved                                 */

   .weak      NMI_Handler
   .thumb_set NMI_Handler,Default_Handler

   .weak      HardFault_Handler
   .thumb_set HardFault_Handler,Default_Handler

   .weak      MemManage_Handler
   .thumb_set MemManage_Handler,Default_Handler

   .weak      BusFault_Handler
   .thumb_set BusFault_Handler,Default_Handler

   .weak      UsageFault_Handler
   .thumb_set UsageFault_Handler,Default_Handler

   .weak      SVC_Handler
   .thumb_set SVC_Handler,Default_Handler

   .weak      DebugMon_Handler
   .thumb_set DebugMon_Handler,Default_Handler

   .weak      PendSV_Handler
   .thumb_set PendSV_Handler,Default_Handler

   .weak      SysTick_Handler
   .thumb_set SysTick_Handler,Default_Handler

   .weak      WWDT_IRQHandler
   .thumb_set WWDT_IRQHandler,Default_Handler

   .weak      LVD_IRQHandler
   .thumb_set LVD_IRQHandler,Default_Handler

   .weak      RTC_TAMPER_IRQHandler
   .thumb_set RTC_TAMPER_IRQHandler,Default_Handler

   .weak      EFC_IRQHandler
   .thumb_set EFC_IRQHandler,Default_Handler

   .weak      RCM_IRQHandler
   .thumb_set RCM_IRQHandler,Default_Handler

   .weak      EXTI0_IRQHandler
   .thumb_set EXTI0_IRQHandler,Default_Handler

   .weak      EXTI1_IRQHandler
   .thumb_set EXTI1_IRQHandler,Default_Handler

   .weak      EXTI2_IRQHandler
   .thumb_set EXTI2_IRQHandler,Default_Handler

   .weak      EXTI3_IRQHandler
   .thumb_set EXTI3_IRQHandler,Default_Handler

   .weak      EXTI4_IRQHandler
   .thumb_set EXTI4_IRQHandler,Default_Handler

   .weak      DMA1_CH0_IRQHandler
   .thumb_set DMA1_CH0_IRQHandler,Default_Handler

   .weak      DMA1_CH1_IRQHandler
   .thumb_set DMA1_CH1_IRQHandler,Default_Handler

   .weak      DMA1_CH2_IRQHandler
   .thumb_set DMA1_CH2_IRQHandler,Default_Handler

   .weak      DMA1_CH3_IRQHandler
   .thumb_set DMA1_CH3_IRQHandler,Default_Handler

   .weak      DMA1_CH4_IRQHandler
   .thumb_set DMA1_CH4_IRQHandler,Default_Handler

   .weak      DMA1_CH5_IRQHandler
   .thumb_set DMA1_CH5_IRQHandler,Default_Handler

   .weak      DMA1_CH6_IRQHandler
   .thumb_set DMA1_CH6_IRQHandler,Default_Handler

   .weak      DMA1_CH7_IRQHandler
   .thumb_set DMA1_CH7_IRQHandler,Default_Handler

   .weak      ADC1_IRQHandler
   .thumb_set ADC1_IRQHandler,Default_Handler

   .weak      ADC2_IRQHandler
   .thumb_set ADC2_IRQHandler,Default_Handler

   .weak      CAN1_IRQHandler
   .thumb_set CAN1_IRQHandler,Default_Handler

   .weak      CAN2_IRQHandler
   .thumb_set CAN2_IRQHandler,Default_Handler

   .weak      EXTI9_5_IRQHandler
   .thumb_set EXTI9_5_IRQHandler,Default_Handler

   .weak      TIM1_BRK_TIM9_IRQHandler
   .thumb_set TIM1_BRK_TIM9_IRQHandler,Default_Handler

   .weak      TIM1_UP_TIM10_IRQHandler
   .thumb_set TIM1_UP_TIM10_IRQHandler,Default_Handler

   .weak      TIM1_TRG_COM_TIM11_IRQHandler
   .thumb_set TIM1_TRG_COM_TIM11_IRQHandler,Default_Handler

   .weak      TIM1_CC_IRQHandler
   .thumb_set TIM1_CC_IRQHandler,Default_Handler

   .weak      TIM2_IRQHandler
   .thumb_set TIM2_IRQHandler,Default_Handler

   .weak      TIM3_IRQHandler
   .thumb_set TIM3_IRQHandler,Default_Handler

   .weak      TIM4_IRQHandler
   .thumb_set TIM4_IRQHandler,Default_Handler

   .weak      I2C1_IRQHandler
   .thumb_set I2C1_IRQHandler,Default_Handler

   .weak      I2C2_IRQHandler
   .thumb_set I2C2_IRQHandler,Default_Handler

   .weak      SPI1_IRQHandler
   .thumb_set SPI1_IRQHandler,Default_Handler

   .weak      SPI2_IRQHandler
   .thumb_set SPI2_IRQHandler,Default_Handler

   .weak      USART1_IRQHandler
   .thumb_set USART1_IRQHandler,Default_Handler

   .weak      USART2_IRQHandler
   .thumb_set USART2_IRQHandler,Default_Handler

   .weak      USART3_IRQHandler
   .thumb_set USART3_IRQHandler,Default_Handler

   .weak      EXTI15_10_IRQHandler
   .thumb_set EXTI15_10_IRQHandler,Default_Handler

   .weak      RTC_ALARM_IRQHandler
   .thumb_set RTC_ALARM_IRQHandler,Default_Handler

   .weak      TIM8_BRK_TIM12_IRQHandler
   .thumb_set TIM8_BRK_TIM12_IRQHandler,Default_Handler

   .weak      TIM8_UP_TIM13_IRQHandler
   .thumb_set TIM8_UP_TIM13_IRQHandler,Default_Handler

   .weak      TIM8_TRG_COM_TIM14_IRQHandler
   .thumb_set TIM8_TRG_COM_TIM14_IRQHandler,Default_Handler

   .weak      TIM8_CC_IRQHandler
   .thumb_set TIM8_CC_IRQHandler,Default_Handler

   .weak      SDIO_IRQHandler
   .thumb_set SDIO_IRQHandler,Default_Handler

   .weak      TIM5_IRQHandler
   .thumb_set TIM5_IRQHandler,Default_Handler

   .weak      SPI3_IRQHandler
   .thumb_set SPI3_IRQHandler,Default_Handler

   .weak      UART4_IRQHandler
   .thumb_set UART4_IRQHandler,Default_Handler

   .weak      UART5_IRQHandler
   .thumb_set UART5_IRQHandler,Default_Handler

   .weak      TIM6_IRQHandler
   .thumb_set TIM6_IRQHandler,Default_Handler

   .weak      TIM7_IRQHandler
   .thumb_set TIM7_IRQHandler,Default_Handler

   .weak      DMA2_CH0_IRQHandler
   .thumb_set DMA2_CH0_IRQHandler,Default_Handler

   .weak      DMA2_CH1_IRQHandler
   .thumb_set DMA2_CH1_IRQHandler,Default_Handler

   .weak      DMA2_CH2_IRQHandler
   .thumb_set DMA2_CH2_IRQHandler,Default_Handler

   .weak      DMA2_CH3_IRQHandler
   .thumb_set DMA2_CH3_IRQHandler,Default_Handler

   .weak      DMA2_CH4_IRQHandler
   .thumb_set DMA2_CH4_IRQHandler,Default_Handler

   .weak      EMAC_IRQHandler
   .thumb_set EMAC_IRQHandler,Default_Handler

   .weak      SPI4_IRQHandler
   .thumb_set SPI4_IRQHandler,Default_Handler

   .weak      TS_IRQHandler
   .thumb_set TS_IRQHandler,Default_Handler

   .weak      OPA1_IRQHandler
   .thumb_set OPA1_IRQHandler,Default_Handler

   .weak      OPA2_IRQHandler
   .thumb_set OPA2_IRQHandler,Default_Handler

   .weak      DAC_IRQHandler
   .thumb_set DAC_IRQHandler,Default_Handler

   .weak      DMA2_CH5_IRQHandler
   .thumb_set DMA2_CH5_IRQHandler,Default_Handler

   .weak      DMA2_CH6_IRQHandler
   .thumb_set DMA2_CH6_IRQHandler,Default_Handler

   .weak      DMA2_CH7_IRQHandler
   .thumb_set DMA2_CH7_IRQHandler,Default_Handler

   .weak      USART6_IRQHandler
   .thumb_set USART6_IRQHandler,Default_Handler

   .weak      I2C3_IRQHandler
   .thumb_set I2C3_IRQHandler,Default_Handler

   .weak      USB_IRQHandler
   .thumb_set USB_IRQHandler,Default_Handler

   .weak      USART7_IRQHandler
   .thumb_set USART7_IRQHandler,Default_Handler

   .weak      USART8_IRQHandler
   .thumb_set USART8_IRQHandler,Default_Handler

   .weak      DCMI_IRQHandler
   .thumb_set DCMI_IRQHandler,Default_Handler

   .weak      AES_IRQHandler
   .thumb_set AES_IRQHandler,Default_Handler

   .weak      SHA_IRQHandler
   .thumb_set SHA_IRQHandler,Default_Handler

   .weak      FPU_IRQHandler
   .thumb_set FPU_IRQHandler,Default_Handler

   .weak      ACMP1_IRQHandler
   .thumb_set ACMP1_IRQHandler,Default_Handler

   .weak      ACMP2_IRQHandler
   .thumb_set ACMP2_IRQHandler,Default_Handler

   .weak      ACMP3_IRQHandler
   .thumb_set ACMP3_IRQHandler,Default_Handler

   .weak      I2S1_IRQHandler
   .thumb_set I2S1_IRQHandler,Default_Handler

   .weak      I2S2_IRQHandler
   .thumb_set I2S2_IRQHandler,Default_Handler

   .weak      QSPI_IRQHandler
   .thumb_set QSPI_IRQHandler,Default_Handler

   .weak      IWDT_IRQHandler
   .thumb_set IWDT_IRQHandler,Default_Handler

   .weak      LPUART_IRQHandler
   .thumb_set LPUART_IRQHandler,Default_Handler

   .weak      LPTIM1_IRQHandler
   .thumb_set LPTIM1_IRQHandler,Default_Handler

   .weak      LPTIM2_IRQHandler
   .thumb_set LPTIM2_IRQHandler,Default_Handler
