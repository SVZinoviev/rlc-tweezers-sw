#include "wave_generator.h"

#include "tim.h"
#include "dac.h"
#include "math.h"

#define DAC_MAX                     4096
#define WAVEGEN_POINT_PER_PERIOD    128

#define DAC_MAX_AMPL ((DAC_MAX * WAVEGEN_MAX_AMPLITUDE_mV / 2) / (WAVEGEN_REF_mV / 2))

static uint32_t dac_wavegen_array[WAVEGEN_POINT_PER_PERIOD];

void wave_generator_init(void)
{
    for(size_t i = 0; i < WAVEGEN_POINT_PER_PERIOD; i++) {
        dac_wavegen_array[i] = (DAC_MAX / 2) + (DAC_MAX_AMPL) * sin((3.14159265358979323846 * 2 * i) / WAVEGEN_POINT_PER_PERIOD);
    }

    TIM_timing_gen_init();
    TIM_timing_gen_set_frequency(TIMING_GEN_FREQ_1280kHz);
}

void wave_generator_set_frequency_10kHz(void)
{
    TIM_timing_gen_set_frequency(TIMING_GEN_FREQ_1280kHz);
}

void wave_generator_set_frequency_1kHz(void)
{
    TIM_timing_gen_set_frequency(TIMING_GEN_FREQ_128kHz);
}

void wave_generator_set_frequency_100Hz(void)
{
    TIM_timing_gen_set_frequency(TIMING_GEN_FREQ_12800Hz);
}

void wave_generator_stop(void)
{
    DAC1_stop();
    TIM_timing_gen_stop();
}

void wave_generator_start(void)
{
    DAC1_stop();
    TIM_timing_gen_stop();

    DAC1_start(dac_wavegen_array, WAVEGEN_POINT_PER_PERIOD);
    TIM_timing_gen_start();
}