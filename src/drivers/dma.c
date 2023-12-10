#include "dma.h"

/**
  * Enable DMA controller clock
  */
void DMA_Init(void)
{

    /* DMA controller clock enable */
    __HAL_RCC_DMAMUX1_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();
    __HAL_RCC_DMA2_CLK_ENABLE();


    /* DMA interrupt init */
    // SPI2 tx DMA channel
    HAL_NVIC_SetPriority(DMA1_Channel1_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);

    // SPI2 rx DMA channel
    HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 1, 1);
    HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);

    HAL_NVIC_SetPriority(DMA2_Channel1_IRQn, 1, 0);
    //HAL_NVIC_EnableIRQ(DMA2_Channel1_IRQn);
}

