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
#include "math.h"
#include "uart.h"
#include "stdio.h"
#include "string.h"

static void thread_a_func(void *argument);

osThreadId_t task_a_handle;
const osThreadAttr_t task_a_attributes = {
  .name = "Task_a",
  .stack_size = 256 * 4,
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

    TIM_timing_gen_init();

    DMA_Init();
    DAC1_Init();

    SPI1_init();
    SPI3_init();

    USART2_init();

    ext_interrupts_init();

    osKernelInitialize();
    osThreadNew(thread_a_func, NULL, &task_a_attributes);
    osKernelStart();


    while(1);

    return 0;
}

#define ELEMENTS 100

static void calc_im_re(float *Im, float *Re);

void wavegen_sync_start(void)
{
    DAC1_stop();
    TIM_timing_gen_stop();

    DAC1_start();
    TIM_timing_gen_start();
}

void wavegen_stop(void)
{
    DAC1_stop();
    TIM_timing_gen_stop();
}

//volatile float data[ELEMENTS];
uint8_t raw_data[3 * ELEMENTS];
float ImU, ReU, ImI, ReI, ftemp;
int32_t temp;
float R, X, C, L;

char print_buffer[100];
static void thread_a_func(void *argument)
{
    pga_init();
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(PGA_MUX_U);

    adc_init();
    adc_set_sampling_rate(ADC_SAMPLING_RATE_100kHz);

    TIM_timing_gen_set_frequency(TIMING_GEN_FREQ_1280kHz);

    while(1)
    {
        osDelay(1);

        pga_set_gain(PGA_GAIN_10);
        pga_set_mux(PGA_MUX_U);

        // Measure U
        wavegen_sync_start();
        adc_data_collect(raw_data, ELEMENTS);
        wavegen_stop();

        calc_im_re(&ImU, &ReU);
        ReU *= 1E-3 * 0.1;
        ImU *= 1E-3 * 0.1;

        // Measure I
        pga_set_gain(PGA_GAIN_1);
        pga_set_mux(PGA_MUX_I);

        wavegen_sync_start();
        adc_data_collect(raw_data, ELEMENTS);
        wavegen_stop();

        calc_im_re(&ImI, &ReI);
        ImI *= 6.25E-07;
        ReI *= 6.25E-07;

        // Calc
        R = (ImU * ImI + ReU * ReI) / (ImI * ImI + ReI * ReI);
        X = (ImI * ReU - ReI * ImU) / (ImI * ImI + ReI * ReI);

        C = 1/(2 * 3.14159265358979323846 * X * 10000);
        L = X / (2 * 3.14159265358979323846 * 10000);

        sprintf(print_buffer, "R: %4.5E C: %4.5E L: %4.5E\n\r", R, C, L);
        USART2_tx(print_buffer, strlen(print_buffer));
    }
}



//double phase_corr = -3.14159265358979323846/4.0 + 0.2;
float phase_corr = 0.0F;
static void calc_im_re(float *Im, float *Re)
{
    uint32_t raw_index = 0;

    *Im = 0;
    *Re = 0;

    for(int i = 0; i < ELEMENTS; i++) {
        raw_index = i * 3;
        temp = (uint32_t)raw_data[raw_index] << 24 | (uint32_t)raw_data[raw_index + 1] << 16 | (uint32_t)raw_data[raw_index + 2] << 8;
        
        ftemp = -(temp >> 8);
        ftemp = ftemp * 2048.0F / ((16777215.0F)/2.0F);
        
        *Im += ftemp * cos(2.0F * 3.14159265358979323846F * ((float)i / 10.0F) + phase_corr);
        *Re += ftemp * sin(2.0F * 3.14159265358979323846F * ((float)i / 10.0F) + phase_corr);
    }

    *Im /= ELEMENTS/2;
    *Re /= ELEMENTS/2;
}
