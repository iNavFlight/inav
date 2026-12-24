/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * INAV is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with INAV.  If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * UM324xF ADC1 driver:
 * Runs a continuous regular scan across configured channels with 32x hardware
 * averaging and OPA1 unity buffering. Each channel has a dedicated result
 * register (ADC_CHDATn), eliminating FIFO/DMA overflow failure modes (errata C27).
 * ADCCLK is capped at 36 MHz by default per errata C26.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#ifdef USE_ADC

#include "common/utils.h"

#include "drivers/accgyro/accgyro.h"
#include "drivers/adc.h"
#include "drivers/adc_impl.h"
#include "drivers/io.h"
#include "drivers/io_impl.h"
#include "drivers/rcc.h"
#include "drivers/sensor.h"

#ifndef UM324XF_ADC_CLOCK_LIMIT_HZ
#define UM324XF_ADC_CLOCK_LIMIT_HZ 36000000U
#endif

STATIC_ASSERT(UM324XF_ADC_CLOCK_LIMIT_HZ > 0, um324xf_adc_clock_limit_must_be_positive);

static adcDevice_t adcHardware[ADCDEV_COUNT] = {
    { .ADCx = ADC1, .rccADC = RCC_APB2(ADC1), .enabled = false, .usedChannelCount = 0 },
};

const adcTagMap_t adcTagMap[] = {
    { DEFIO_TAG_E__PC0, LL_ADC_CHANNEL_10 },
    { DEFIO_TAG_E__PC1, LL_ADC_CHANNEL_11 },
    { DEFIO_TAG_E__PC2, LL_ADC_CHANNEL_12 },
    { DEFIO_TAG_E__PC3, LL_ADC_CHANNEL_13 },
    { DEFIO_TAG_E__PC4, LL_ADC_CHANNEL_14 },
    { DEFIO_TAG_E__PC5, LL_ADC_CHANNEL_15 },
    { DEFIO_TAG_E__PB0, LL_ADC_CHANNEL_8  },
    { DEFIO_TAG_E__PB1, LL_ADC_CHANNEL_9  },
    { DEFIO_TAG_E__PA0, LL_ADC_CHANNEL_0  },
    { DEFIO_TAG_E__PA1, LL_ADC_CHANNEL_1  },
    { DEFIO_TAG_E__PA2, LL_ADC_CHANNEL_2  },
    { DEFIO_TAG_E__PA3, LL_ADC_CHANNEL_3  },
    { DEFIO_TAG_E__PA4, LL_ADC_CHANNEL_4  },
    { DEFIO_TAG_E__PA5, LL_ADC_CHANNEL_5  },
    { DEFIO_TAG_E__PA6, LL_ADC_CHANNEL_6  },
    { DEFIO_TAG_E__PA7, LL_ADC_CHANNEL_7  },
};

ADCDevice adcDeviceByInstance(ADC_TypeDef *instance)
{
    if (instance == ADC1) {
        return ADCDEV_1;
    }

    return ADCINVALID;
}

uint16_t adcHardwareReadChannel(ADCDevice device, uint32_t channel)
{
    if (device != ADCDEV_1 || !adcHardware[device].enabled) {
        return 0;
    }
    return LL_ADC_ReadConversionData12(adcHardware[device].ADCx, channel);
}

static void adcConfigureBuffer(void)
{
    LL_OPA_InitTypeDef opa = {0};

    opa.PositiveInput     = LL_OPA1_INPUT_POSITIVE_ADC_MUX;
    opa.NegativeInput     = LL_OPA_INPUT_NEGATIVE_NONE;
    opa.Gain              = LL_OPA_GAIN_1X;
    opa.FeedbackResistor  = LL_OPA_FEEDBACK_RESISTOR_ENABLE;
    opa.FeedbackCapacitor = LL_OPA_FEEDBACK_CAPACITOR_ENABLE;
    opa.OutputToPin       = LL_OPA_OUTPUT_TO_PIN_DISABLE;
    opa.ComparatorMode    = LL_OPA_COMPARATOR_DISABLE;
    opa.InterruptTrigger  = LL_OPA_TRIGGER_NONE;

    if (LL_OPA_Init(LL_OPA_AMPLIFIER_1, &opa) == SUCCESS) {
        LL_OPA_Enable(LL_OPA_AMPLIFIER_1);
    }
}

static void adcInstanceInit(ADCDevice adcDevice)
{
    adcDevice_t *adc = &adcHardware[adcDevice];
    ADC_TypeDef *ADCx = adc->ADCx;

    RCC_ClockCmd(adc->rccADC, ENABLE);
    RCC_ResetCmd(adc->rccADC, ENABLE);
    RCC_ResetCmd(adc->rccADC, DISABLE);
    LL_ADC_EnableAnalogPower(ADCx);

    adcConfigureBuffer();

    LL_RCM_ClocksTypeDef clocks;
    LL_RCM_GetSystemClocksFreq(&clocks);

    LL_ADC_InitTypeDef init;
    LL_ADC_StructInit(&init);
    init.ClockSource        = LL_ADC_CLOCK_PCLK_DIV;
    // Register encodes divisor - 1; round the divisor up so ADCCLK <= limit
    init.ClockDivider       = (clocks.PCLK2_Frequency - 1U) / UM324XF_ADC_CLOCK_LIMIT_HZ;
    init.StabilizationTime  = 63;
    init.ChannelSwitchTime  = 15;
    init.SamplingPulseWidth = LL_ADC_SAMPLING_PULSE_4CYCLES5;
    init.ReferenceVoltage   = LL_ADC_REFERENCE_VDDA;
    init.DataFormat         = LL_ADC_DATA_FORMAT_DIRECT;
    init.DataAutoClear      = LL_ADC_DATA_AUTO_CLEAR_DISABLE;
    init.ReadEdge           = LL_ADC_READ_EDGE_RISING;
    init.FIFOMode           = LL_ADC_FIFO_DISABLE;
    init.FIFOWatermark      = LL_ADC_FIFO_WATERMARK_1;
    init.DMATransfer        = LL_ADC_DMA_TRANSFER_NONE;
    if (LL_ADC_Init(ADCx, &init) != SUCCESS) {
        adc->enabled = false;
        return;
    }

    LL_ADC_REG_InitTypeDef reg;
    LL_ADC_REG_StructInit(&reg);
    reg.ConversionMode         = LL_ADC_REG_CONV_CONTINUOUS;
    reg.SequencerLength        = adc->usedChannelCount;
    reg.SequencerDiscontLength = 1;
    reg.TriggerEdge            = LL_ADC_REG_TRIG_EDGE_NONE;
    reg.ResumeMode             = LL_ADC_REG_RESUME_INTERRUPTED;
    reg.DualMode               = LL_ADC_REG_DUAL_INDEPENDENT;
    if (LL_ADC_REG_Init(ADCx, &reg) != SUCCESS) {
        adc->enabled = false;
        return;
    }

    static const uint32_t ranks[] = {
        LL_ADC_REG_RANK_1, LL_ADC_REG_RANK_2, LL_ADC_REG_RANK_3, LL_ADC_REG_RANK_4,
        LL_ADC_REG_RANK_5, LL_ADC_REG_RANK_6, LL_ADC_REG_RANK_7, LL_ADC_REG_RANK_8,
    };

    for (int i = ADC_CHN_1; i < ADC_CHN_COUNT; i++) {
        if (!adcConfig[i].enabled || adcConfig[i].adcDevice != adcDevice || adcConfig[i].dmaIndex >= ARRAYLEN(ranks)) {
            continue;
        }
        LL_ADC_REG_SetSequencerChannel(ADCx, ranks[adcConfig[i].dmaIndex], adcConfig[i].adcChannel);
        LL_ADC_SetChannelAveraging(ADCx, adcConfig[i].adcChannel, LL_ADC_AVERAGING_32);
    }

    LL_ADC_EnableOPABuffer(ADCx);

    LL_ADC_ClearFlag_ALL(ADCx);
    LL_ADC_Enable(ADCx);
    LL_ADC_REG_StartConversion(ADCx);
}

void adcHardwareInit(drv_adc_config_t *init)
{
    UNUSED(init);
    int configuredAdcChannels = 0;

    for (int i = ADC_CHN_1; i < ADC_CHN_COUNT; i++) {
        if (!adcConfig[i].tag) {
            continue;
        }

        adcDevice_t *adc = &adcHardware[adcConfig[i].adcDevice];

        IOInit(IOGetByTag(adcConfig[i].tag), OWNER_ADC, RESOURCE_ADC_CH1 + (i - ADC_CHN_1), 0);
        IOConfigGPIO(IOGetByTag(adcConfig[i].tag), IO_CONFIG(UM324xF_IO_MODE_ANALOG, 0, 0, 0));

        adcConfig[i].adcChannel = adcChannelByTag(adcConfig[i].tag);
        adcConfig[i].dmaIndex = adc->usedChannelCount++;
        adcConfig[i].sampleTime = 0;
        adcConfig[i].enabled = true;

        adc->enabled = true;
        configuredAdcChannels++;
    }

    if (configuredAdcChannels == 0) {
        return;
    }

    for (int i = 0; i < ADCDEV_COUNT; i++) {
        if (adcHardware[i].enabled) {
            adcInstanceInit(i);
        }
    }
}

#endif // USE_ADC
