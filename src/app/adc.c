#include "adc.h"
#include "spi.h"
#include "gpio.h"
#include "cmsis_os.h"
#include "ext_interrupts.h"

#include "ads127l11.h"
#include "stm32f3xx_it.h"
#include "FreeRTOS.h"
#include "task.h"

#define ADC_EXT_INTERRUPT_LINE 15

#define ADS127L11_DATA_WORDS_COUNT          3
#define ADS127L11_LOWEST_DATA_RATE_SPS      10000

static struct ads127l11_interface ads127l11;
static struct {
    uint8_t *p_buffer;
    uint32_t words_count;
} collect_request;

static  TaskHandle_t adc_caller_task;

static void adc_data_ready_handler(void);

int adc_init(void)
{
    int ret = -1;

    ads127l11.cs_pin_control = GPIO_set_ads127l11_cs_pin;
    ads127l11.drdy_pin_get_state = GPIO_get_ads127l11_drdy_pin;
    ads127l11.reset_pin_control = GPIO_set_ads127l11_reset_pin;
    ads127l11.spi_transmit_receive = SPI1_transmit_receive;
    ads127l11.start_conv_pin_control = GPIO_set_ads127l11_sync_pin;

    ads127l11_init(&ads127l11);
    ads127l11_filter_set(ADS127L11_FILTER_SINC4_OSR128);
    ads127l11_buffers_enable(1);

    ext_interrupts_set_cb(ADC_EXT_INTERRUPT_LINE, adc_data_ready_handler);

    return ret;
}

void adc_update(void)
{
    ads127l11_update_status();
}

void adc_start(void)
{
    ads127l11_hw_start();
}

void adc_stop(void)
{
    ads127l11_soft_start(0);
}

float adc_read_data_mV(void)
{
    int32_t data;

    ads127l11_read_data(&data);

    return (2048.0 * (double)data)/ ((16777215.0) / 2.0);
}

int adc_data_collect(uint8_t *buffer, uint32_t words)
{
    int ret = -1;

    if(buffer != NULL && words != 0) {
        collect_request.p_buffer = buffer;
        collect_request.words_count = words;
        
        adc_caller_task = xTaskGetCurrentTaskHandle();

        ads127l11_hw_stop();

        osDelay(1);
        
        ext_interrupts_clear_pending(ADC_EXT_INTERRUPT_LINE);
        ext_interrupts_enable(ADC_EXT_INTERRUPT_LINE);

        ads127l11_hw_start();

        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }

    return ret;
}

static void adc_data_ready_handler(void)
{
    BaseType_t higher_prio_task_woken = pdFALSE;

    if(collect_request.words_count != 0) {
        SPI1_fast_rx_request(collect_request.p_buffer, ADS127L11_DATA_WORDS_COUNT, GPIO_set_ads127l11_cs_pin);
        collect_request.p_buffer += 3;
        collect_request.words_count--;
    } else {
        ext_interrupts_disable(ADC_EXT_INTERRUPT_LINE);
        vTaskNotifyGiveFromISR(adc_caller_task, &higher_prio_task_woken);
        portYIELD_FROM_ISR(higher_prio_task_woken);
    }
}
