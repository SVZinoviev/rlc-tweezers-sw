#include "measurement_thread.h"

#include <math.h>
#include <string.h>

#include "adc.h"
#include "pga.h"
#include "wave_generator.h"
#include "impedance_calc.h"
#include "console.h"
#include "cmsis_os.h"

static void measurement_thread_func(void *argument);

// Thread related
static const osThreadAttr_t measurement_thread_attributes = {
  .name = "MSRMT",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};

// Measurement calcs related
// Samples per measurement
#define ELEMENTS 1000

uint8_t raw_data_i[3 * ELEMENTS];
uint8_t raw_data_u[3 * ELEMENTS];


float Vch_phase = 0;
float Ich_phase = 0;

struct impedance_params imp_parameters;
struct complex_components iu_components;

struct range_Kx {
    float Ku;
    enum pga_gains Gu;

    float Ki;
    enum pga_gains Gi;
};

static struct range_Kx ranges[] = {
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 0.001, .Gi = PGA_GAIN_1000},
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 0.01, .Gi = PGA_GAIN_100},
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 0.1, .Gi = PGA_GAIN_10},
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 1, .Gi = PGA_GAIN_1},
    {.Ku = 0.1, .Gu = PGA_GAIN_10, .Ki = 1, .Gi = PGA_GAIN_1},
    {.Ku = 0.01, .Gu = PGA_GAIN_100, .Ki = 1, .Gi = PGA_GAIN_1},
    {.Ku = 0.001, .Gu = PGA_GAIN_1000, .Ki = 1, .Gi = PGA_GAIN_1}};
#define RANGE_MAX (sizeof(ranges) / sizeof(struct range_Kx))

static uint8_t range = 0;
static uint16_t freq = 0;
static uint16_t setpoint_freq = 100; 
#define U_MODULE_MIN 40000
#define I_MODULE_MIN 40000

void measurement_thread_start(void)
{
    osThreadNew(measurement_thread_func, NULL, &measurement_thread_attributes);
}

void measurement_thread_set_freq_Hz(uint16_t freq_Hz)
{
    setpoint_freq = freq_Hz;
}

static void measure_i(void)
{
    wave_generator_start();
    adc_data_collect(raw_data_i, ELEMENTS);
    wave_generator_stop();
}

static void measure_u(void)
{
    wave_generator_start();
    adc_data_collect(raw_data_u, ELEMENTS);
    wave_generator_stop();
}

static void measurement_thread_func(void *arg)
{
    wave_generator_init();
    wave_generator_set_frequency_1kHz();
    wave_generator_stop();

    pga_init();
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(PGA_MUX_U);

    adc_init();
    adc_set_sampling_rate(ADC_SAMPLING_RATE_100kHz);

    // wave_generator_start();
    // while(1) {
    //     osDelay(100);
    //     wave_generator_stop();
    //     wave_generator_set_frequency_Hz(100);
    //     wave_generator_start();

    //     osDelay(100);
    //     wave_generator_stop();
    //     wave_generator_set_frequency_Hz(1000);
    //     wave_generator_start();

    //     osDelay(100);
    //     wave_generator_stop();
    //     wave_generator_set_frequency_Hz(10000);
    //     wave_generator_start();
    // }

    while(1) {
        if(freq != setpoint_freq) {
            wave_generator_set_frequency_Hz(setpoint_freq);
            freq = setpoint_freq;
        }

        pga_set_gain(ranges[range].Gu);
        pga_set_mux(PGA_MUX_U);

        // Measure U
        measure_u();

        osDelay(10);

        // Measure I
        pga_set_mux(PGA_MUX_I);
        pga_set_gain(ranges[range].Gi);

        measure_i();

        impedance_calc_im_re_24bit(raw_data_u, ELEMENTS, 100000/freq, &iu_components.ImU, &iu_components.ReU, Vch_phase);
        float U_module = sqrt(iu_components.ImU * iu_components.ImU + iu_components.ReU * iu_components.ReU);
        iu_components.ImU = iu_components.ImU * ranges[range].Ku;
        iu_components.ReU = iu_components.ReU * ranges[range].Ku;

        impedance_calc_im_re_24bit(raw_data_i, ELEMENTS, 100000/freq, &iu_components.ImI, &iu_components.ReI, Ich_phase);
        float I_module = sqrt(iu_components.ImI * iu_components.ImI + iu_components.ReI * iu_components.ReI);
        iu_components.ImI = iu_components.ImI * ranges[range].Ki;
        iu_components.ReI = iu_components.ReI * ranges[range].Ki;


        // if(U_module < U_MODULE_MIN && range < RANGE_MAX) {
        //     range++;
        // }

        // if(I_module < I_MODULE_MIN && range != 0) {
        //     range--;
        // }

        // Calc
        impedance_calc_params(freq, 1600, &iu_components, &imp_parameters);

        console_log(LOG_HIGH_PRIO, "RANGE: %d ... Rs: %1.3E Cs: %1.3E Ls: %1.3E, Rp: %1.3E\n\r", range, imp_parameters.Rs, imp_parameters.Cs, imp_parameters.Ls, imp_parameters.Rp);
        //console_log(LOG_HIGH_PRIO, "RANGE: %d\t |U|: %1.4E\t |I|: %1.4E\n\r", range, U_module, I_module);
    }
}
