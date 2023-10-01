#ifndef __WAVE_GENERATOR__
#define __WAVE_GENERATOR__

#define WAVEGEN_MAX_AMPLITUDE_mV 1000
#define WAVEGEN_REF_mV           3300
#define WAVEGEN_POINT_PER_PERIOD 128

void wave_generator_init(void);
void wave_generator_stop(void);
void wave_generator_start(void);

void wave_generator_set_frequency_10kHz(void);
void wave_generator_set_frequency_1kHz(void);
void wave_generator_set_frequency_100Hz(void);
#endif