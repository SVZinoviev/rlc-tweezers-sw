#include "adc.h"
#include "spi.h"
#include "gpio.h"

#include "ads127l11.h"

static struct ads127l11_interface ads127l11;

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

    return 2048.0F * data / (16777215.0F);
}
