#ifndef _ADC_H_
#define _ADC_H_

#include <stdint.h>
#include <stddef.h>

#define ADC_DATA_COLLECTION_TIMEOUT_mS 1000

enum adc_sampling_rate {
    ADC_SAMPLING_RATE_100kHz,
    ADC_SAMPLING_RATE_50kHz,
    ADC_SAMPLING_RATE_25kHz,
    ADC_SAMPLING_RATE_10kHz,
    ADC_SAMPLING_RATE_12_5kHz,
    ADC_SAMPLING_RATE_6_25kHz,
    ADC_SAMPLING_RATE_1kHz
};

int adc_init(void);
int adc_set_sampling_rate(enum adc_sampling_rate rate);
int adc_data_collect(uint8_t *buffer, uint32_t words);
void adc_convert_raw_to_int32(uint8_t *raw, int32_t *i32_data, size_t count);

#endif
