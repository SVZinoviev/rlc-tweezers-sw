#include "stm32f3xx_hal.h"
#include "system_clock.h"
#include "cmsis_os.h"
#include "dac.h"
#include "dma.h"
#include "spi.h"
#include "gpio.h"
#include "ext_interrupts.h"
#include "uart.h"

#include "console.h"
#include "measurement_thread.h"

int main(void)
{
    HAL_Init();

    system_clock_init();

    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();

    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
    HAL_NVIC_SetPriority(PendSV_IRQn, 15, 0);

    GPIO_init();

    DMA_Init();
    DAC1_Init();

    SPI1_init();
    SPI3_init();

    USART2_init();

    ext_interrupts_init();

    osKernelInitialize();

    // Init threads
    measurement_thread_start();

    osKernelStart();

    while(1);

    return 0;
}