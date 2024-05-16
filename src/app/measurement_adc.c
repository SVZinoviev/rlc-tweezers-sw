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
        case ADC_SAMPLING_RATE_200kHz:
            flt = ADS127L11_FILTER_WIDE_OSR64;
        break;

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

static union {
        int32_t sample;
        uint8_t buf[4];
    }sample_u;

int adc_data_collect(int32_t *buffer, uint32_t samples)
{
    int ret = -1;

    if(samples != 0) {
        collect_request.p_buffer = buffer;
        collect_request.samples_count = samples;
        collect_request.is_first = true;
        
        adc_caller_task = xTaskGetCurrentTaskHandle();
        
        SPI2_DMA_rx_config(sample_u.buf, ADS127L11_DATA_WORDS_COUNT, GPIO_set_ads127l11_cs_pin);

        ext_interrupts_clear_pending(ADC_EXT_INTERRUPT_LINE);
        ext_interrupts_enable(ADC_EXT_INTERRUPT_LINE);

        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        ret = 0;
    }

    return ret;
}

/**       ADC sample routine. Calculates I, Q components on each step.
 *        Sine and cosine tables are just 10 samples per period and calculated as follows
 *        sin_lut(x) = 128 * sin(2 * PI * x / 10)
 *        cos_lut(x) = 128 * cos(2 * PI * x / 10)
 *        so we have a 10 levels approximation for these two functions.
 *        
 *        Each sample is multiplied by the corresponding sine or cosine point value and divided by 128.
 *        Also, to prevent integrators' i32 overflow product is divided by 2.
 * 
 *        I, Q integrators are resetted every 1st request
 *      
 *        1. If sample is first the data is discarded.
 *           Just request is performed.
 *           First flag is resetted.
 *           I,Q integrators are resetted.
 *        2. Sample endianness is converted.
 *           I, Q components are calculated.
 */

volatile int32_t I_integrator, Q_integrator;
static const int8_t sin5_lut[] = {
    0,
    45,
    63,
    45,
    0,
    -45,
    -63,
    -45
};


static const int8_t cos5_lut[] = {
    63,
    45,
    0,
    -45,
    -63,
    -45,
    0,
    45
};
static uint8_t phase_cnt = 0;

static void adc_data_ready_handler(void)
{
    BaseType_t higher_prio_task_woken = pdFALSE;

    int32_t le;

    if(collect_request.samples_count != 0) {
        le = __builtin_bswap32(sample_u.sample);
        le = le >> 8;

        SPI2_DMA_rx_start();

        if(collect_request.is_first == false) {
            // div 128 (sine amplitude) + divide result by 2 to prevent overflow on large samples count.
            I_integrator += (le * (int32_t)sin5_lut[phase_cnt]) >> 6;
            Q_integrator += (le * (int32_t)cos5_lut[phase_cnt]) >> 6;

            phase_cnt++;
            if (phase_cnt == 8) phase_cnt = 0;

            if(collect_request.p_buffer != NULL) {
                *collect_request.p_buffer = le;
                collect_request.p_buffer += 1;
            }

            collect_request.samples_count--;
        } else {
            phase_cnt = 0;
            I_integrator = 0;
            Q_integrator = 0;
            collect_request.is_first = false;
        }
    } else {
        ext_interrupts_disable(ADC_EXT_INTERRUPT_LINE);
        vTaskNotifyGiveFromISR(adc_caller_task, &higher_prio_task_woken);
        portYIELD_FROM_ISR(higher_prio_task_woken);
    }
}

void adc_get_iq(int32_t *pI_integrator, int32_t *pQ_integrator)
{
    if (pI_integrator != NULL || pQ_integrator != NULL) {
        *pI_integrator = I_integrator;
        *pQ_integrator = Q_integrator;
    }
}
