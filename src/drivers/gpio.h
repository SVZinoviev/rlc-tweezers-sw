#ifndef _GPIO_H_
#define _GPIO_H_

#include <stdbool.h>

void GPIO_init(void);

void GPIO_enable_analog_supply(bool is_enabled);

void GPIO_set_adg714_sync_pin(bool is_set);
void GPIO_set_adg714_reset_pin(bool is_set);

#endif
