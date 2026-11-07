#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../src/app/wave_generator.c"

static bool timing_running;

void TIM_timing_gen_init(void) {}

void TIM_timing_gen_set_frequency(enum timing_gen_freq frequency)
{
    assert(frequency == TIMING_GEN_FREQ_1280kHz);
}

void TIM_timing_gen_start(void)
{
    timing_running = true;
}

void TIM_timing_gen_stop(void)
{
    timing_running = false;
}

void DAC1_DMA_ch2_start(uint32_t* samples, uint32_t count)
{
    assert(samples == dac_wavegen_array);
    assert(count == WAVEGEN_POINT_PER_PERIOD);
}

int main(void)
{
    wave_generator_init();
    assert(dac_wavegen_array[32] == 3413);
    assert(dac_wavegen_array[96] == 683);

    // Every accepted amplitude must yield an unclipped, centered 12-bit sine.
    for (unsigned code = 0; code <= 4095; code++) {
        wave_generator_set_amplitude_code(code);
        assert(dac_wavegen_array[0] == 2048);
        assert(dac_wavegen_array[64] == 2048);
        assert(dac_wavegen_array[32] - dac_wavegen_array[96] == code);
        for (unsigned i = 0; i < WAVEGEN_POINT_PER_PERIOD; i++) {
            assert(dac_wavegen_array[i] <= 4095);
        }
    }
    assert(dac_wavegen_array[32] == 4095 && dac_wavegen_array[96] == 0);
    uint32_t previous[WAVEGEN_POINT_PER_PERIOD];
    memcpy(previous, dac_wavegen_array, sizeof(previous));
    wave_generator_set_amplitude_code(4096);
    assert(memcmp(previous, dac_wavegen_array, sizeof(previous)) == 0);

    wave_generator_start();
    wave_generator_set_amplitude_code(0);
    assert(timing_running);  // Zero excitation still permits ADC sampling.
    for (unsigned i = 0; i < WAVEGEN_POINT_PER_PERIOD; i++) {
        assert(dac_wavegen_array[i] == 2048);
    }
    wave_generator_stop();
    assert(!timing_running);

    // Existing millivolt presets retain exactly their former DAC waveforms.
    wave_generator_set_amplitude(1000);
    assert(dac_wavegen_array[32] == 3413 && dac_wavegen_array[96] == 683);
    wave_generator_set_amplitude(100);
    assert(dac_wavegen_array[32] == 2184 && dac_wavegen_array[96] == 1912);
    puts("PASS: all 4096 excitation spans fit the DAC, zero preserves timing, "
         "and existing voltage presets retain their output");
    return 0;
}
