#ifndef _GPIO_H_
#define _GPIO_H_

#include <stdbool.h>

void GPIO_init(void);

void GPIO_init_spi2_pins(void);
void GPIO_deinit_spi2_pins(void);
void GPIO_init_spi3_pins(void);
void GPIO_deinit_spi3_pins(void);
void GPIO_init_usart1_pins(void);
void GPIO_deinit_usart1_pins(void);
void GPIO_init_adc1_pins(void);
void GPIO_deinit_adc1_pins(void);

void GPIO_enable_analog_supply(bool is_enabled);

void GPIO_set_adg714_sync_pin(bool is_set);
void GPIO_set_adg714_reset_pin(bool is_set);

void GPIO_set_ads127l11_reset_pin(bool is_set);
void GPIO_set_ads127l11_cs_pin(bool is_set);
bool GPIO_get_ads127l11_drdy_pin(void);

void GPIO_set_filter_low_freq(bool is_set);

void GPIO_battery_measurement_enable(bool is_enabled);
bool GPIO_is_usb_on_power_state();
bool GPIO_is_charging_state();

bool GPIO_is_cw_pressed();
bool GPIO_is_ccw_pressed();
bool GPIO_is_push_pressed();

#endif
