#include "stm32f3xx_hal.h"
#include "system_clock.h"
#include "tim.h"
#include "dac.h"
#include "dma.h"
#include "cmsis_os.h"


static void thread_a_func(void *argument);

osThreadId_t task_a_handle;
const osThreadAttr_t task_a_attributes = {
  .name = "Task_a",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

int main(void)
{
    system_clock_init();

    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);

    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();

    HAL_NVIC_SetPriority(PendSV_IRQn, 15, 0);

    TIM2_init();
    TIM4_init();

    DMA_Init();
    DAC1_Init();

    osKernelInitialize();
    osThreadNew(thread_a_func, NULL, &task_a_attributes);
    osKernelStart();


    while(1);

    return 0;
}

static void thread_a_func(void *argument)
{
    volatile uint32_t cnt = 0;

    while(1)
    {
        osDelay(100);
        cnt++;
    }
}