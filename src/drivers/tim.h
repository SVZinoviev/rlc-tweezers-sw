#ifndef __TIM_H__
#define __TIM_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32g4xx_hal.h"

// void TIM2_init(void);
// void TIM4_init(void);

// void TIM2_set_period(uint32_t period);
// void TIM2_TIM4_stop_resync(void);
// void TIM2_TIM4_start(void);

enum timing_gen_freq {
    TIMING_GEN_FREQ_12800Hz = 0,
    TIMING_GEN_FREQ_128kHz,
    TIMING_GEN_FREQ_1280kHz
};

void TIM_timing_gen_init(void);
void TIM_timing_gen_stop();
void TIM_timing_gen_start();
void TIM_timing_gen_set_frequency(enum timing_gen_freq freq);
void TIM_sampling_stop();

#ifdef __cplusplus
}
#endif

#endif
