#pragma once

#include <stddef.h>
#include <stdint.h>

#define ADC_DATA_COLLECTION_TIMEOUT_mS 1000
#define ADC_FILTER_COEFF 0.0

enum adc_sampling_rate {
    ADC_SAMPLING_RATE_200kHz,
    ADC_SAMPLING_RATE_100kHz,
    ADC_SAMPLING_RATE_50kHz,
    ADC_SAMPLING_RATE_25kHz,
    ADC_SAMPLING_RATE_10kHz,
    ADC_SAMPLING_RATE_12_5kHz,
    ADC_SAMPLING_RATE_6_25kHz,
    ADC_SAMPLING_RATE_1kHz,

    // Actual rates at the measured DRDY clock. The three nominal enum values
    // remain aliases for existing callers; other legacy rates are unsupported.
    ADC_SAMPLING_RATE_80kHz = ADC_SAMPLING_RATE_100kHz,
    ADC_SAMPLING_RATE_8kHz = ADC_SAMPLING_RATE_10kHz,
    ADC_SAMPLING_RATE_800Hz = ADC_SAMPLING_RATE_1kHz,
};

int adc_init(void);
// Selects native ADC filtering and the physical DRDY rate: 800, 8000 or 80000 sps.
// Call between captures. Returns -1 for unsupported rates; propagates ADC errors.
int adc_set_sampling_rate(enum adc_sampling_rate rate);
// Counts native ADC-filter outputs after SPI pipeline priming, with no software
// filtering or decimation. Channel settling is handled before the capture.
int adc_data_collect(int32_t* buffer, uint32_t samples);
void adc_get_iq(int64_t* pI_integrator, int64_t* pQ_integrator);
