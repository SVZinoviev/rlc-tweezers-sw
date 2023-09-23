#ifndef _ADG714_H_
#define _ADG714_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define ADG714_OK           0
#define ADG714_ERROR        -1

#define ADG714_SWITCH_A 0x01
#define ADG714_SWITCH_B 0x02
#define ADG714_SWITCH_C 0x04
#define ADG714_SWITCH_D 0x08
#define ADG714_SWITCH_E 0x10
#define ADG714_SWITCH_F 0x20
#define ADG714_SWITCH_G 0x40
#define ADG714_SWITCH_H 0x80

struct adg714_interface {
    int (*spi_transmit_receive)(uint8_t *p_tx_buffer, uint8_t *p_rx_buffer, size_t len);
    void (*sync_pin_control)(bool is_high);
    void (*reset_pin_control)(bool is_high);
};

int adg714_init(struct adg714_interface *interface);
int adg714_set_switch(uint8_t switch_number, bool is_on);
int adg714_set_switches_group(uint8_t switches_mask, uint8_t switches_states_to_set);

#endif
