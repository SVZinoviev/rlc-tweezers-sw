#ifndef __DAC_H__
#define __DAC_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f3xx_hal.h"

extern DAC_HandleTypeDef hdac1;

void DAC1_Init(void);

#ifdef __cplusplus
}
#endif

#endif
