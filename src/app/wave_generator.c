#include "wave_generator.h"

#include "tim.h"
#include "dac.h"
#include "math.h"
#include "gpio.h"

#include "program-modules/math/sin-cos-lut/sin_cos_lut.h"

#define DAC_MAX                     4096
#define WAVEGEN_POINT_PER_PERIOD    128
#define SIN_LUT_SIZE                WAVEGEN_POINT_PER_PERIOD

#define DAC_MAX_AMPL ((DAC_MAX * WAVEGEN_MAX_AMPLITUDE_mV / 2) / (WAVEGEN_REF_mV / 2))

#define SINE_QUARTER_SIZE (WAVEGEN_POINT_PER_PERIOD / 4)
static const float sine_quarter[SINE_QUARTER_SIZE + 1] =
{
    0,
    0.049067674327418,
    0.098017140329561,
    0.146730474455362,
    0.195090322016128,
    0.242980179903264,
    0.290284677254462,
    0.33688985339222,
    0.38268343236509,
    0.427555093430282,
    0.471396736825998,
    0.514102744193222,
    0.555570233019602,
    0.595699304492433,
    0.634393284163645,
    0.671558954847018,
    0.707106781186547,
    0.740951125354959,
    0.773010453362737,
    0.803207531480645,
    0.831469612302545,
    0.857728610000272,
    0.881921264348355,
    0.903989293123443,
    0.923879532511287,
    0.941544065183021,
    0.956940335732209,
    0.970031253194544,
    0.98078528040323,
    0.989176509964781,
    0.995184726672197,
    0.998795456205172,
    1
};

static uint32_t dac_wavegen_array[WAVEGEN_POINT_PER_PERIOD];

void wave_generator_init(void)
{
    for(size_t i = 0; i < WAVEGEN_POINT_PER_PERIOD; i++) {
        dac_wavegen_array[i] = DAC_MAX / 2 + DAC_MAX_AMPL * get_sine_point_from_quarter_lut(sine_quarter, SINE_QUARTER_SIZE, i);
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

void wave_generator_set_frequency_Hz(uint16_t freq_Hz)
{
    switch(freq_Hz) {
        case 100:
            TIM_timing_gen_set_frequency(TIMING_GEN_FREQ_12800Hz);
            GPIO_set_filter_FMD0(1);
            GPIO_set_filter_FMD1(0);
        break;

        case 1000:
            TIM_timing_gen_set_frequency(TIMING_GEN_FREQ_128kHz);
            GPIO_set_filter_FMD0(0);
            GPIO_set_filter_FMD1(1);
        break;

        case 10000:
            TIM_timing_gen_set_frequency(TIMING_GEN_FREQ_1280kHz);
            GPIO_set_filter_FMD0(1);
            GPIO_set_filter_FMD1(1);
        break;
    }
}

void wave_generator_stop(void)
{
    TIM_timing_gen_stop();
    DAC1_stop();
    DAC1_set(DAC_MAX / 2);
}

void wave_generator_start(void)
{
    DAC1_stop();
    TIM_timing_gen_stop();

    DAC1_start(dac_wavegen_array, WAVEGEN_POINT_PER_PERIOD);
    TIM_timing_gen_start();
}