#include "dac.h"
#include "system_error.h"
#include <math.h>

#define WAVEGEN_OFFSET_CHANNEL      DAC_CHANNEL_1
#define WAVEGEN_DAC_CHANNEL         DAC_CHANNEL_2

DAC_HandleTypeDef hdac1;
DMA_HandleTypeDef hdma_dac1_ch2;
static DAC_ChannelConfTypeDef DAC1_sConfig = {0};

/**
 * @brief DAC1 init function. Call before using the DAC1 functions.
 * 
 */
void DAC1_Init(void)
{
    /** DAC Initialization
     */
    hdac1.Instance = DAC1;
    if (HAL_DAC_Init(&hdac1) != HAL_OK)
    {
        error_handler();
    }

    /** DAC channel wavegen out
     */
    DAC1_sConfig.DAC_HighFrequency = DAC_HIGH_FREQUENCY_INTERFACE_MODE_AUTOMATIC;
    DAC1_sConfig.DAC_DMADoubleDataMode = DISABLE;
    DAC1_sConfig.DAC_SignedFormat = DISABLE;
    DAC1_sConfig.DAC_SampleAndHold = DAC_SAMPLEANDHOLD_DISABLE;
    DAC1_sConfig.DAC_UserTrimming = DAC_TRIMMING_FACTORY;
    DAC1_sConfig.DAC_Trigger = DAC_TRIGGER_T2_TRGO;
    DAC1_sConfig.DAC_Trigger2 = DAC_TRIGGER_NONE;
    DAC1_sConfig.DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
    DAC1_sConfig.DAC_ConnectOnChipPeripheral = DAC_CHIPCONNECT_EXTERNAL;
    if (HAL_DAC_ConfigChannel(&hdac1, &DAC1_sConfig, WAVEGEN_DAC_CHANNEL) != HAL_OK)
    {
        error_handler();
    }

    /** DAC channel offset
     */
    DAC1_sConfig.DAC_HighFrequency = DAC_HIGH_FREQUENCY_INTERFACE_MODE_AUTOMATIC;
    DAC1_sConfig.DAC_DMADoubleDataMode = DISABLE;
    DAC1_sConfig.DAC_SignedFormat = DISABLE;
    DAC1_sConfig.DAC_SampleAndHold = DAC_SAMPLEANDHOLD_DISABLE;
    DAC1_sConfig.DAC_UserTrimming = DAC_TRIMMING_FACTORY;
    DAC1_sConfig.DAC_Trigger = DAC_TRIGGER_SOFTWARE;
    DAC1_sConfig.DAC_Trigger2 = DAC_TRIGGER_NONE;
    DAC1_sConfig.DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
    DAC1_sConfig.DAC_ConnectOnChipPeripheral = DAC_CHIPCONNECT_EXTERNAL;
    if (HAL_DAC_ConfigChannel(&hdac1, &DAC1_sConfig, WAVEGEN_OFFSET_CHANNEL) != HAL_OK)
    {
        error_handler();
    }
}

/**
 * @brief Start to generate wave throught a DMA on channel 1.
 * @brief DAC should be triggered by a TIM2 TRGO
 * 
 * @param dac_wave_array - pointer to the array that holds the samples.
 * @param points_count - size in samples.
 */
void DAC1_DMA_ch2_start(uint32_t *dac_wave_array, uint32_t points_count)
{
    DAC1_sConfig.DAC_Trigger = DAC_TRIGGER_T2_TRGO;
    if (HAL_DAC_ConfigChannel(&hdac1, &DAC1_sConfig, WAVEGEN_DAC_CHANNEL) != HAL_OK)
    {
        error_handler();
    }

    HAL_DAC_Start_DMA(&hdac1, WAVEGEN_DAC_CHANNEL, dac_wave_array, points_count, DAC_ALIGN_12B_R);
}

/**
 * @brief Correctly stops DMA transactions to the DAC.
 * 
 */
void DAC1_DMA_ch2_stop(void)
{
    hdac1.Instance->CR &= ~(DAC_CR_DMAEN1 << (WAVEGEN_DAC_CHANNEL & 0x10UL));
    __HAL_DAC_DISABLE(&hdac1, WAVEGEN_DAC_CHANNEL);

    HAL_DMA_Abort(hdac1.DMA_Handle2);

    /* Disable the DAC DMA underrun interrupt */
    __HAL_DAC_DISABLE_IT(&hdac1, DAC_IT_DMAUDR1);
    hdac1.State = HAL_DAC_STATE_READY;
}

/**
 * @brief Sets up constant voltage on the DAC1 ch1
 * @brief Before calling ensure that DAC is not used by the DMA.
 * @param val 
 */
void DAC1_ch2_set(uint16_t val)
{
    DAC1_sConfig.DAC_Trigger = DAC_TRIGGER_SOFTWARE;
    if (HAL_DAC_ConfigChannel(&hdac1, &DAC1_sConfig, WAVEGEN_DAC_CHANNEL) != HAL_OK)
    {
        error_handler();
    }

    HAL_DAC_SetValue(&hdac1, WAVEGEN_DAC_CHANNEL, DAC_ALIGN_12B_R, val & 0xFFF);
    HAL_DAC_Start(&hdac1, WAVEGEN_DAC_CHANNEL);
}

void DAC1_ch1_set(uint16_t val)
{
    HAL_DAC_SetValue(&hdac1, WAVEGEN_OFFSET_CHANNEL, DAC_ALIGN_12B_R, val & 0xFFF);
    HAL_DAC_Start(&hdac1, WAVEGEN_OFFSET_CHANNEL);
}

void HAL_DAC_MspInit(DAC_HandleTypeDef *dacHandle)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    if (dacHandle->Instance == DAC1)
    {
        /* DAC1 clock enable */
        __HAL_RCC_DAC1_CLK_ENABLE();
        __HAL_RCC_DMA2_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();

        /**
         * DAC1 GPIO Configuration
         */
        GPIO_InitStruct.Pin = GPIO_PIN_5;
        GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

        GPIO_InitStruct.Pin = GPIO_PIN_4;
        GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

        /* DAC1 DMA Init */
        /* DAC1_CH2 Init */
        hdma_dac1_ch2.Instance = DMA2_Channel1;
        hdma_dac1_ch2.Init.Request = DMA_REQUEST_DAC1_CHANNEL2;
        hdma_dac1_ch2.Init.Direction = DMA_MEMORY_TO_PERIPH;
        hdma_dac1_ch2.Init.PeriphInc = DMA_PINC_DISABLE;
        hdma_dac1_ch2.Init.MemInc = DMA_MINC_ENABLE;
        hdma_dac1_ch2.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
        hdma_dac1_ch2.Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
        hdma_dac1_ch2.Init.Mode = DMA_CIRCULAR;
        hdma_dac1_ch2.Init.Priority = DMA_PRIORITY_LOW;
        if (HAL_DMA_Init(&hdma_dac1_ch2) != HAL_OK)
        {
            error_handler();
        }

        __HAL_LINKDMA(dacHandle, DMA_Handle2, hdma_dac1_ch2);
    }
}

void HAL_DAC_MspDeInit(DAC_HandleTypeDef *dacHandle)
{

    if (dacHandle->Instance == DAC1)
    {
        /* Peripheral clock disable */
        __HAL_RCC_DAC1_CLK_DISABLE();

        HAL_GPIO_DeInit(GPIOA, GPIO_PIN_5);
        HAL_GPIO_DeInit(GPIOA, GPIO_PIN_4); 

        /* DAC1 DMA DeInit */
        HAL_DMA_DeInit(dacHandle->DMA_Handle1);
    }
}
