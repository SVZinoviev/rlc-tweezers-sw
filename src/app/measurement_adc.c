#include "measurement_adc.h"
#include "spi.h"
#include "gpio.h"
#include "ext_interrupts.h"

#include "ic-drivers/ads127l11/ads127l11.h"
#include "stm32g4xx_it.h"
#include "FreeRTOS.h"
#include "task.h"

#define ADC_EXT_INTERRUPT_LINE 11

#define ADS127L11_DATA_WORDS_COUNT          3
#define ADS127L11_LOWEST_DATA_RATE_SPS      10000

static struct ads127l11_interface ads127l11;
static struct {
    int32_t *p_buffer;
    uint32_t samples_count;
    bool is_first;
} collect_request;

static  TaskHandle_t adc_caller_task;

static void adc_data_ready_handler(void);

int adc_init(void)
{
    int ret = -1;

    ads127l11.cs_pin_control = GPIO_set_ads127l11_cs_pin;
    ads127l11.drdy_pin_get_state = GPIO_get_ads127l11_drdy_pin;
    ads127l11.reset_pin_control = GPIO_set_ads127l11_reset_pin;
    ads127l11.spi_transmit_receive = SPI2_transmit_receive;
    ads127l11.start_conv_pin_control = NULL;

    ads127l11_init(&ads127l11);
    ads127l11_filter_set(ADS127L11_FILTER_SINC4_OSR512);
    ads127l11_buffers_enable(1);

    ext_interrupts_set_cb(ADC_EXT_INTERRUPT_LINE, adc_data_ready_handler);

    return ret;
}

int adc_set_sampling_rate(enum adc_sampling_rate rate)
{
    int ret = 0;
    enum ads127l11_filter flt;

    switch(rate) {
        case ADC_SAMPLING_RATE_100kHz:
            flt = ADS127L11_FILTER_WIDE_OSR128;
        break;

        case ADC_SAMPLING_RATE_50kHz:
            flt = ADS127L11_FILTER_SINC4_OSR256;
        break;

        case ADC_SAMPLING_RATE_25kHz:
            flt = ADS127L11_FILTER_SINC4_OSR512;
        break;

        case ADC_SAMPLING_RATE_12_5kHz:
            flt = ADS127L11_FILTER_SINC4_OSR1024;
        break;

        case ADC_SAMPLING_RATE_6_25kHz:
            flt = ADS127L11_FILTER_SINC4_OSR2048;
        break;

        case ADC_SAMPLING_RATE_10kHz:
            flt = ADS127L11_FILTER_SINC4_SINC1_OSR40;
        break;

        case ADC_SAMPLING_RATE_1kHz:
            flt = ADS127L11_FILTER_SINC4_SINC1_OSR400;
        break;

        default: flt = ADS127L11_FILTER_SINC4_SINC1_OSR400;
    }

    ret = ads127l11_filter_set(flt);

    return ret;
}

int adc_data_collect(int32_t *buffer, uint32_t samples)
{
    int ret = -1;

    if(buffer != NULL && samples != 0) {
        collect_request.p_buffer = buffer;
        collect_request.samples_count = samples;
        collect_request.is_first = true;
        
        adc_caller_task = xTaskGetCurrentTaskHandle();
        
        ext_interrupts_clear_pending(ADC_EXT_INTERRUPT_LINE);
        ext_interrupts_enable(ADC_EXT_INTERRUPT_LINE);

        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }

    return ret;
}

void adc_convert_raw_to_int32(uint8_t *raw, int32_t *i32_data, size_t count)
{
    uint32_t raw_index = 0;
    int32_t temp;

    for(int i = 0; i < count; i++) {
        raw_index = i * 3;
        temp = (uint32_t)raw[raw_index] << 24 | (uint32_t)raw[raw_index + 1] << 16 | (uint32_t)raw[raw_index + 2] << 8;
        i32_data[i] = temp >> 8;
    }
}

static uint8_t raw_sample_buffer[3];
static void adc_data_ready_handler(void)
{
    BaseType_t higher_prio_task_woken = pdFALSE;

    if(collect_request.samples_count != 0) {
        SPI2_fast_rx_request(raw_sample_buffer, ADS127L11_DATA_WORDS_COUNT, GPIO_set_ads127l11_cs_pin);
        if(collect_request.is_first == false) {
            *collect_request.p_buffer = ADC_FILTER_COEFF * (*collect_request.p_buffer) + (1 - ADC_FILTER_COEFF) * ((raw_sample_buffer[0] << 24 | raw_sample_buffer[1] << 16 | raw_sample_buffer[2] << 8) >> 8);
            collect_request.p_buffer += 1;
            collect_request.samples_count--;
        } else {
            collect_request.is_first = false;
        }
    } else {
        ext_interrupts_disable(ADC_EXT_INTERRUPT_LINE);
        vTaskNotifyGiveFromISR(adc_caller_task, &higher_prio_task_woken);
        portYIELD_FROM_ISR(higher_prio_task_woken);
    }
}
