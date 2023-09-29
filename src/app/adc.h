#ifndef _ADC_H_
#define _ADC_H_

#include <stdint.h>

#define ADC_DATA_COLLECTION_TIMEOUT_mS 1000

int adc_init(void);
void adc_update(void);
float adc_read_data_mV(void);
void adc_start(void);
void adc_stop(void);
int adc_data_collect(uint8_t *buffer, uint32_t words);
#endif
