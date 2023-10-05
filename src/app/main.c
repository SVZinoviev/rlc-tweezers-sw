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
#include "wave_generator.h"
#include "stdio.h"
#include "string.h"
#include "impedance_calc.h"

static void thread_a_func(void *argument);

osThreadId_t task_a_handle;
const osThreadAttr_t task_a_attributes = {
  .name = "Task_a",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

int main(void)
{
    // FPU->FPCCR &= ~FPU_FPCCR_ASPEN_Msk;
    // FPU->FPCCR &= ~FPU_FPCCR_LSPEN_Msk;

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
    osThreadNew(thread_a_func, NULL, &task_a_attributes);
    osKernelStart();

    while(1);

    return 0;
}

#define ELEMENTS 100

void measure(void);

uint8_t raw_data[3 * ELEMENTS];

//int32_t acc_data[ELEMENTS];
int32_t i32_data[ELEMENTS];

float coeff = 0.1;

float ImU, ReU, ImI, ReI, ftemp;
int32_t temp;
float R, X, C, L;
float Vch_phase = -1.38;
float Ich_phase = -1.3815;
char print_buffer[100];
static void thread_a_func(void *argument)
{
    wave_generator_init();
    wave_generator_set_frequency_10kHz();
    wave_generator_stop();

    pga_init();
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(PGA_MUX_DISABLE);

    adc_init();
    adc_set_sampling_rate(ADC_SAMPLING_RATE_100kHz);

    while(1)
    {
        //osDelay(1);

        pga_set_gain(PGA_GAIN_1);
        pga_set_mux(PGA_MUX_U);

        // Measure U
        measure();

        impedance_calc_im_re(i32_data, ELEMENTS, 10, &ImU, &ReU, Vch_phase);
        ReU *= 1E-3;
        ImU *= 1E-3;

        // Measure I
        pga_set_mux(PGA_MUX_I);
        pga_set_gain(PGA_GAIN_10);

        measure();

        impedance_calc_im_re(i32_data, ELEMENTS, 10, &ImI, &ReI, Ich_phase);
        ImI *= 6.25E-07*1.017 * 0.1;
        ReI *= 6.25E-07*1.017 * 0.1;

        // Calc
        R = R * 0.3 + 0.7 * (ImU * ImI + ReU * ReI) / (ImI * ImI + ReI * ReI);

        X = (ImI * ReU - ReI * ImU) / (ImI * ImI + ReI * ReI);

        C = 1/(2 * 3.14159265358979323846F * X * 100);
        L = X / (2 * 3.14159265358979323846F * 100);

        sprintf(print_buffer, "R: %1.3E C: %1.3E L: %1.3E\n\r", R, C, L);
        USART2_tx(print_buffer, strlen(print_buffer));


        // wave_generator_start();
        // adc_data_collect(raw_data, ELEMENTS);
        // convert_raw_to_int32(raw_data, data);
        // wave_generator_stop();

        // osDelay(10);
    }
}

void measure(void)
{
    //bool first = true;
    //memset(acc_data, 0, sizeof(acc_data));

    //for(int k = 0; k < 16; k++) {
        wave_generator_start();
        adc_data_collect(raw_data, ELEMENTS);
        wave_generator_stop();

        adc_convert_raw_to_int32(raw_data, i32_data, ELEMENTS);

        // if(first) {
        //     for(int i = 0; i < ELEMENTS; i++) {
        //         acc_data[i] = i32_data[i];
        //     }
        //     first = false;
        // }

        // for(int i = 0; i < ELEMENTS; i++) {
        //     acc_data[i] = acc_data[i] * 0.95F + i32_data[i] * 0.05F;
        // }
    //}
}