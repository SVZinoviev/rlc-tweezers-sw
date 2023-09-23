#include "stm32f3xx_hal.h"
#include "system_clock.h"
#include "tim.h"
#include "dac.h"
#include "dma.h"
#include "cmsis_os.h"
#include "spi.h"
#include "gpio.h"
#include <stdbool.h>
#include "adg714.h"
#include "pga.h"

static void thread_a_func(void *argument);

osThreadId_t task_a_handle;
const osThreadAttr_t task_a_attributes = {
  .name = "Task_a",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

int main(void)
{
    FPU->FPCCR &= ~FPU_FPCCR_ASPEN_Msk;
    FPU->FPCCR &= ~FPU_FPCCR_LSPEN_Msk;

    HAL_Init();

    system_clock_init();

    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();

    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
    HAL_NVIC_SetPriority(PendSV_IRQn, 15, 0);

    GPIO_init();

    TIM2_init();
    TIM4_init();

    DMA_Init();
    DAC1_Init();

    SPI1_init();
    SPI3_init();

    osKernelInitialize();
    osThreadNew(thread_a_func, NULL, &task_a_attributes);
    osKernelStart();


    while(1);

    return 0;
}


static struct adg714_interface adg714 = {SPI3_transmit_receive,
                                  GPIO_set_adg714_sync_pin,
                                  GPIO_set_adg714_reset_pin};

static void thread_a_func(void *argument)
{
    volatile uint32_t cnt = 0;

    adg714_init(&adg714);
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(PGA_MUX_I);

    while(1)
    {
        pga_set_gain(PGA_GAIN_1000);
        osDelay(2);
        cnt++;
    }
}

