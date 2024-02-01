#ifndef __DAC_H__
#define __DAC_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32g4xx_hal.h"

extern DAC_HandleTypeDef hdac1;

void DAC1_Init(void);
void DAC1_DMA_ch2_stop(void);
void DAC1_DMA_ch2_start(uint32_t *dac_wave_array, uint32_t points_count);
void DAC1_ch2_set(uint16_t val);

void DAC1_ch1_set(uint16_t val);

#ifdef __cplusplus
}
#endif

#endif
