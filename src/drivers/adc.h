#pragma once

#include <stdint.h>

void ADC1_init(void);
int ADC1_get_value(uint8_t channel, uint32_t *val);