/**
  ******************************************************************************
  * @file    usbd_storage_template.c
  * @author  MCD Application Team
  * @version V1.2.0
  * @date    09-November-2015
  * @brief   Memory management layer
  ******************************************************************************
  * @attention
  *
  * <h2><center>&copy; COPYRIGHT 2015 STMicroelectronics</center></h2>
  *
  * Licensed under MCD-ST Liberty SW License Agreement V2, (the "License");
  * You may not use this file except in compliance with the License.
  * You may obtain a copy of the License at:
  *
  *        http://www.st.com/software_license_agreement_liberty_v2
  *
  * Unless required by applicable law or agreed to in writing, software
  * distributed under the License is distributed on an "AS IS" BASIS,
  * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  * See the License for the specific language governing permissions and
  * limitations under the License.
  *
  ******************************************************************************
  */


/* Includes ------------------------------------------------------------------*/
#include <stdio.h>
#include <stdbool.h>
#include <string.h>

#include "platform.h"
#include "common/utils.h"

#include "usbd_storage.h"
#ifdef UM324xF
#include "usb_scsi.h"
#endif

#include "drivers/sdcard/sdcard.h"
#include "drivers/light_led.h"
#include "drivers/io.h"
#include "drivers/bus_spi.h"
#include "drivers/time.h"

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
/* Private macro -------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* Private function prototypes -----------------------------------------------*/
/* Extern function prototypes ------------------------------------------------*/
/* Private functions ---------------------------------------------------------*/

/* USB NVIC Priority has to be lower than both DMA and SDIO priority,
 * otherwise SDIO won't be able to preempt USB.
 */

#define STORAGE_LUN_NBR                  1
#define STORAGE_BLK_NBR                  0x10000
#define STORAGE_BLK_SIZ                  0x200

// H7 SDMMC and UM324xF SDIO IDMA require aligned DMA-accessible buffers
// USB MSC bot_data buffer may not be aligned, so use an intermediate buffer
#if defined(STM32H7) && defined(USE_SDCARD_SDIO)
__attribute__((aligned(32))) static uint8_t alignedBuffer[512];
#elif defined(UM324xF) && defined(USE_SDCARD_SDIO)
static DMA_RAM uint8_t alignedBuffer[512];
#endif

static int8_t STORAGE_Init (uint8_t lun);

#if defined(USE_HAL_DRIVER) || defined(UM324xF)
static int8_t STORAGE_GetCapacity (uint8_t lun,
                           uint32_t *block_num,
                           uint16_t *block_size);
#else
static int8_t STORAGE_GetCapacity (uint8_t lun,
                           uint32_t *block_num,
                           uint32_t *block_size);
#endif

static int8_t  STORAGE_IsReady (uint8_t lun);

static int8_t  STORAGE_IsWriteProtected (uint8_t lun);

static int8_t STORAGE_Read (uint8_t lun,
                        uint8_t *buf,
                        uint32_t blk_addr,
                        uint16_t blk_len);

static int8_t STORAGE_Write (uint8_t lun,
                        uint8_t *buf,
                        uint32_t blk_addr,
                        uint16_t blk_len);

static int8_t STORAGE_GetMaxLun (void);

/* USB Mass storage Standard Inquiry Data */
static uint8_t  STORAGE_Inquirydata[] = {//36

  /* LUN 0 */
  0x00,
  0x80,
  0x02,
  0x02,
#if defined(USE_HAL_DRIVER)
  (STANDARD_INQUIRY_DATA_LEN - 5),
#elif defined(UM324xF)
  (SCSIRESP_INQUIRY_SIZEOF - 5),
#else
  (USBD_STD_INQUIRY_LENGTH - 5),
#endif
  0x00,
  0x00,
  0x00,
  'S', 'T', 'M', ' ', ' ', ' ', ' ', ' ', /* Manufacturer : 8 bytes */
  'P', 'r', 'o', 'd', 'u', 't', ' ', ' ', /* Product      : 16 Bytes */
  ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',
  '0', '.', '0' ,'1',                     /* Version      : 4 Bytes */
};

#if defined(USE_HAL_DRIVER) || defined(UM324xF)
USBD_StorageTypeDef USBD_MSC_MICRO_SDIO_fops =
{
  STORAGE_Init,
  STORAGE_GetCapacity,
  STORAGE_IsReady,
  STORAGE_IsWriteProtected,
  STORAGE_Read,
  STORAGE_Write,
  STORAGE_GetMaxLun,
  (int8_t*)STORAGE_Inquirydata,
};
#else
USBD_STORAGE_cb_TypeDef USBD_MSC_MICRO_SDIO_fops =
{
  STORAGE_Init,
  STORAGE_GetCapacity,
  STORAGE_IsReady,
  STORAGE_IsWriteProtected,
  STORAGE_Read,
  STORAGE_Write,
  STORAGE_GetMaxLun,
  (int8_t*)STORAGE_Inquirydata,
};
#endif

/*******************************************************************************
* Function Name  : Read_Memory
* Description    : Handle the Read operation from the microSD card.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
static int8_t STORAGE_Init (uint8_t lun)
{
	UNUSED(lun);
	LED0_OFF;

	// Only initialize if not already initialized (e.g., by blackbox)
	if (!sdcard_isInitialized()) {
		sdcard_init();
	}

	// Poll with timeout to avoid infinite loop
	uint32_t timeout = 0;
	while (sdcard_poll() == 0 && timeout < 1000) {
		timeout++;
		delay(1);
	}

	LED0_ON;
	return (timeout < 1000) ? 0 : -1;
}

/*******************************************************************************
* Function Name  : Read_Memory
* Description    : Handle the Read operation from the STORAGE card.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
#if defined(USE_HAL_DRIVER) || defined(UM324xF)
static int8_t STORAGE_GetCapacity (uint8_t lun, uint32_t *block_num, uint16_t *block_size)
#else
static int8_t STORAGE_GetCapacity (uint8_t lun, uint32_t *block_num, uint32_t *block_size)
#endif
{
	UNUSED(lun);
	*block_num = sdcard_getMetadata()->numBlocks;
	*block_size = 512;
	return (0);
}

/*******************************************************************************
* Function Name  : Read_Memory
* Description    : Handle the Read operation from the STORAGE card.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
static int8_t  STORAGE_IsReady (uint8_t lun)
{
	UNUSED(lun);
	int8_t ret = -1;
	if (sdcard_poll()) {
        ret = 0;
	}
	return ret;
}

/*******************************************************************************
* Function Name  : Read_Memory
* Description    : Handle the Read operation from the STORAGE card.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
static int8_t  STORAGE_IsWriteProtected (uint8_t lun)
{
  UNUSED(lun);
  return  0;
}

/*******************************************************************************
* Function Name  : Read_Memory
* Description    : Handle the Read operation from the STORAGE card.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
static int8_t STORAGE_Read (uint8_t lun,
                 uint8_t *buf,
                 uint32_t blk_addr,
                 uint16_t blk_len)
{
	UNUSED(lun);
	LED1_ON;
	for (int i = 0; i < blk_len; i++) {
		uint32_t timeout;
#if (defined(STM32H7) || defined(UM324xF)) && defined(USE_SDCARD_SDIO)
		// H7 SDMMC / UM324xF SDIO IDMA require aligned DMA-accessible buffers
		// USB MSC buffer may not be aligned, so use intermediate buffer
		timeout = 0;
		while (sdcard_readBlock(blk_addr + i, alignedBuffer, NULL, 0) == 0) {
			sdcard_poll();
			if (++timeout > 5000) {
				LED1_OFF;
				return -1;  // Timeout waiting for read to start
			}
			delay(1);
		}
		timeout = 0;
		while (sdcard_poll() == 0) {
			if (++timeout > 5000) {
				LED1_OFF;
				return -1;  // Timeout waiting for read to complete
			}
			delay(1);
		}
		memcpy(buf + (512 * i), alignedBuffer, 512);
#else
		timeout = 0;
		while (sdcard_readBlock(blk_addr + i, buf + (512 * i), NULL, 0) == 0) {
			sdcard_poll();
			if (++timeout > 5000) {
				LED1_OFF;
				return -1;  // Timeout waiting for read to start
			}
			delay(1);
		}
		timeout = 0;
		while (sdcard_poll() == 0) {
			if (++timeout > 5000) {
				LED1_OFF;
				return -1;  // Timeout waiting for read to complete
			}
			delay(1);
		}
#endif
	}
	LED1_OFF;
	return 0;
}
/*******************************************************************************
* Function Name  : Write_Memory
* Description    : Handle the Write operation to the STORAGE card.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
static int8_t STORAGE_Write (uint8_t lun,
                  uint8_t *buf,
                  uint32_t blk_addr,
                  uint16_t blk_len)
{
	UNUSED(lun);
	LED1_ON;
	for (int i = 0; i < blk_len; i++) {
		uint32_t timeout;
#if (defined(STM32H7) || defined(UM324xF)) && defined(USE_SDCARD_SDIO)
		// H7 SDMMC / UM324xF SDIO IDMA require aligned DMA-accessible buffers
		// USB MSC buffer may not be aligned, so use intermediate buffer
		memcpy(alignedBuffer, buf + (i * 512), 512);
		timeout = 0;
		while (sdcard_writeBlock(blk_addr + i, alignedBuffer, NULL, 0) != SDCARD_OPERATION_IN_PROGRESS) {
			sdcard_poll();
			if (++timeout > 5000) {
				LED1_OFF;
				return -1;  // Timeout waiting for write to start
			}
			delay(1);
		}
		timeout = 0;
		while (sdcard_poll() == 0) {
			if (++timeout > 5000) {
				LED1_OFF;
				return -1;  // Timeout waiting for write to complete
			}
			delay(1);
		}
#else
		timeout = 0;
		while (sdcard_writeBlock(blk_addr + i, buf + (i * 512), NULL, 0) != SDCARD_OPERATION_IN_PROGRESS) {
			sdcard_poll();
			if (++timeout > 5000) {
				LED1_OFF;
				return -1;  // Timeout waiting for write to start
			}
			delay(1);
		}
		timeout = 0;
		while (sdcard_poll() == 0) {
			if (++timeout > 5000) {
				LED1_OFF;
				return -1;  // Timeout waiting for write to complete
			}
			delay(1);
		}
#endif
	}
	LED1_OFF;
	return 0;
}
/*******************************************************************************
* Function Name  : Write_Memory
* Description    : Handle the Write operation to the STORAGE card.
* Input          : None.
* Output         : None.
* Return         : None.
*******************************************************************************/
static int8_t STORAGE_GetMaxLun (void)
{
  return (STORAGE_LUN_NBR - 1);
}

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
