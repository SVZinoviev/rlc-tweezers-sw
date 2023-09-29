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
#include "adc.h"
#include "ext_interrupts.h"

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

    ext_interrupts_init();

    osKernelInitialize();
    osThreadNew(thread_a_func, NULL, &task_a_attributes);
    osKernelStart();


    while(1);

    return 0;
}

volatile float data[100];
uint8_t raw_data[3 * 100];
int32_t temp;
uint32_t raw_index;
static void thread_a_func(void *argument)
{
    pga_init();
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(PGA_MUX_I);

    adc_init();
    adc_start();

    while(1)
    {
        osDelay(40);
        
        adc_data_collect(raw_data, 100);
        
        //SPI1_fast_rx_request(raw_data, 3);

        // int cnt = 100;
        // while(cnt--){
        //     data[cnt] = adc_read_data_mV();
        // }

        for(int i = 0; i < 100; i++) {
            raw_index = i*3;
            temp = (uint32_t)raw_data[raw_index] << 24 | (uint32_t)raw_data[raw_index + 1] << 16 | (uint32_t)raw_data[raw_index + 2] << 8;
            data[i] = (float)(temp >> 8);
            data[i] = (data[i] * 2048.0) / ((16777215.0)/2);
        }
    }
}

