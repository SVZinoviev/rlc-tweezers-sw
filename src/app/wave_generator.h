#ifndef __WAVE_GENERATOR__
#define __WAVE_GENERATOR__

#include <stdint.h>
#include <stdbool.h>

#define WAVEGEN_MAX_AMPLITUDE_mV        1000
#define WAVEGEN_OFFSET_DISABLED_mV      0
#define WAVEGEN_OFFSET_ENABLED_mV       1000
#define WAVEGEN_REF_mV                  3000
#define WAVEGEN_MAX_AMPLITUDE_CODE      4095U
#define WAVEGEN_AMPLITUDE_1V_CODE       2730U
#define WAVEGEN_AMPLITUDE_100mV_CODE    272U

void wave_generator_init(void);
void wave_generator_stop(void);
void wave_generator_start(void);

void wave_generator_set_frequency_10kHz(void);
void wave_generator_set_frequency_1kHz(void);
void wave_generator_set_frequency_100Hz(void);

void wave_generator_set_amplitude(uint16_t amplitude_mV);
// Peak-to-peak DAC span, centered at midscale; 0 produces a constant output.
void wave_generator_set_amplitude_code(uint16_t amplitude_code);
void wave_generator_set_frequency_Hz(uint16_t freq_Hz);

void wave_generator_set_offset(bool is_enabled);

#endif
