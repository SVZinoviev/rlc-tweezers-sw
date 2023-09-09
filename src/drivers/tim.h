#ifndef __TIM_H__
#define __TIM_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f3xx_hal.h"

extern TIM_HandleTypeDef htim2;
extern TIM_HandleTypeDef htim4;

void TIM2_init(void);
void TIM4_init(void);

#ifdef __cplusplus
}
#endif

#endif
