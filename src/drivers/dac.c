#include "dac.h"
#include "system_error.h"
#include <math.h>

DAC_HandleTypeDef hdac1;
DMA_HandleTypeDef hdma_dac1_ch2;
static DAC_ChannelConfTypeDef sConfig = {0};

/* DAC1 init function */
void DAC1_Init(void)
{
    /** DAC Initialization
     */
    hdac1.Instance = DAC1;
    if (HAL_DAC_Init(&hdac1) != HAL_OK)
    {
        error_handler();
    }

    /** DAC channel OUT1 config
     */
    sConfig.DAC_Trigger = DAC_TRIGGER_T2_TRGO;
    sConfig.DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
    sConfig.DAC_ConnectOnChipPeripheral = DAC_CHIPCONNECT_EXTERNAL;
    if (HAL_DAC_ConfigChannel(&hdac1, &sConfig, DAC_CHANNEL_2) != HAL_OK)
    {
        error_handler();
    }
}

void DAC1_start(uint32_t *dac_wave_array, uint32_t points_count)
{
    sConfig.DAC_Trigger = DAC_TRIGGER_T2_TRGO;
    if (HAL_DAC_ConfigChannel(&hdac1, &sConfig, DAC_CHANNEL_2) != HAL_OK)
    {
        error_handler();
    }

    HAL_DAC_Start_DMA(&hdac1, DAC_CHANNEL_2, dac_wave_array, points_count, DAC_ALIGN_12B_R);
}

void DAC1_stop(void)
{
    HAL_DAC_Stop_DMA(&hdac1, DAC_CHANNEL_2);
}

void DAC1_set(uint16_t val)
{
    sConfig.DAC_Trigger = DAC_TRIGGER_SOFTWARE;
    if (HAL_DAC_ConfigChannel(&hdac1, &sConfig, DAC_CHANNEL_2) != HAL_OK)
    {
        error_handler();
    }

    HAL_DAC_SetValue(&hdac1, DAC_CHANNEL_2, DAC_ALIGN_12B_R, val & 0xFFF);
    HAL_DAC_Start(&hdac1, DAC_CHANNEL_2);
}

void HAL_DAC_MspInit(DAC_HandleTypeDef *dacHandle)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    if (dacHandle->Instance == DAC1)
    {
        /* DAC1 clock enable */
        __HAL_RCC_DAC1_CLK_ENABLE();

        __HAL_RCC_GPIOA_CLK_ENABLE();
        /**DAC1 GPIO Configuration
        PA4     ------> DAC1_OUT1
        */
        GPIO_InitStruct.Pin = GPIO_PIN_5;
        GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

        /* DAC1 DMA Init */
        /* DAC1_CH1 Init */
        hdma_dac1_ch2.Instance = DMA2_Channel3;
        hdma_dac1_ch2.Init.Direction = DMA_MEMORY_TO_PERIPH;
        hdma_dac1_ch2.Init.PeriphInc = DMA_PINC_DISABLE;
        hdma_dac1_ch2.Init.MemInc = DMA_MINC_ENABLE;
        hdma_dac1_ch2.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
        hdma_dac1_ch2.Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
        hdma_dac1_ch2.Init.Mode = DMA_CIRCULAR;
        hdma_dac1_ch2.Init.Priority = DMA_PRIORITY_LOW;
        if (HAL_DMA_Init(&hdma_dac1_ch2) != HAL_OK)
        {
            error_handler();
        }

        __HAL_LINKDMA(dacHandle, DMA_Handle1, hdma_dac1_ch2);
    }
}

void HAL_DAC_MspDeInit(DAC_HandleTypeDef *dacHandle)
{

    if (dacHandle->Instance == DAC1)
    {
        /* Peripheral clock disable */
        __HAL_RCC_DAC1_CLK_DISABLE();

        /**DAC1 GPIO Configuration
        PA4     ------> DAC1_OUT1
        */
        HAL_GPIO_DeInit(GPIOA, GPIO_PIN_5);

        /* DAC1 DMA DeInit */
        HAL_DMA_DeInit(dacHandle->DMA_Handle1);
    }
}
