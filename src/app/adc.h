#ifndef _ADC_H_
#define _ADC_H_

#include <stdint.h>

int adc_init(void);
void adc_update(void);
float adc_read_data_mV(void);
void adc_start(void);
void adc_stop(void);

#endif
