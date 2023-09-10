#include "dac.h"
#include "system_error.h"

DAC_HandleTypeDef hdac1;
DMA_HandleTypeDef hdma_dac1_ch1;

static const uint16_t dac_wavegen_array[] = {
1945, 2060, 2176, 2290, 2403, 2514, 2623, 2729, 2832, 2932, 3028,3119,3206,3288,3364,3435,3500,
3559,3612,3658,3697,3729,3754,3772,3783,3787,3783,3772,3754,3729,3697,3658,3612,3559,3500,3435,
3364,3288,3206,3119,3028,2932,2832,2729,2623,2514,2403,2290,2176,2060,1945,1829,1714,1599,1486,
1375,1266,1160,1057,957,862,770,684,602,525,454,389,330,278,232,193,160,135,117,106,102,106,117,
135,160,193,232,278,330,389,454,525,602,684,770,862,957,1057,1160,1266,1375,1486,1599,1714,1829};

/* DAC1 init function */
void DAC1_Init(void)
{
    DAC_ChannelConfTypeDef sConfig = {0};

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
    if (HAL_DAC_ConfigChannel(&hdac1, &sConfig, DAC_CHANNEL_1) != HAL_OK)
    {
        error_handler();
    }

    HAL_DAC_Start_DMA(&hdac1, DAC_CHANNEL_1, (uint32_t)dac_wavegen_array, sizeof(dac_wavegen_array)/sizeof(uint16_t), DAC_ALIGN_12B_R);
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
        GPIO_InitStruct.Pin = GPIO_PIN_4;
        GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

        /* DAC1 DMA Init */
        /* DAC1_CH1 Init */
        hdma_dac1_ch1.Instance = DMA1_Channel3;
        hdma_dac1_ch1.Init.Direction = DMA_MEMORY_TO_PERIPH;
        hdma_dac1_ch1.Init.PeriphInc = DMA_PINC_DISABLE;
        hdma_dac1_ch1.Init.MemInc = DMA_MINC_ENABLE;
        hdma_dac1_ch1.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
        hdma_dac1_ch1.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
        hdma_dac1_ch1.Init.Mode = DMA_CIRCULAR;
        hdma_dac1_ch1.Init.Priority = DMA_PRIORITY_LOW;
        if (HAL_DMA_Init(&hdma_dac1_ch1) != HAL_OK)
        {
            error_handler();
        }

        __HAL_DMA_REMAP_CHANNEL_ENABLE(HAL_REMAPDMA_TIM6_DAC1_CH1_DMA1_CH3);

        __HAL_LINKDMA(dacHandle, DMA_Handle1, hdma_dac1_ch1);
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
        HAL_GPIO_DeInit(GPIOA, GPIO_PIN_4);

        /* DAC1 DMA DeInit */
        HAL_DMA_DeInit(dacHandle->DMA_Handle1);
    }
}
