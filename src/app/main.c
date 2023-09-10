#include "stm32f3xx_hal.h"
#include "system_clock.h"
#include "tim.h"
#include "dac.h"
#include "dma.h"

int main(void)
{
    system_clock_init();

    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();

    TIM2_init();
    TIM4_init();

    DMA_Init();
    DAC1_Init();

    while(1);

    return 0;
}