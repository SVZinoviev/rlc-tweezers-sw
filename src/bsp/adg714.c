#include "adg714.h"

static struct adg714_interface iface = {0};
static uint8_t switches_states = 0;

int adg714_init(struct adg714_interface *interface)
{
    int ret = ADG714_OK;

    if (interface == NULL ||
        interface->sync_pin_control == NULL ||
        interface->spi_transmit_receive == NULL ||
        interface->reset_pin_control == NULL) 
    {
        ret = ADG714_ERROR;
        goto exit;
    }

    iface.spi_transmit_receive = interface->spi_transmit_receive;
    iface.reset_pin_control = interface->reset_pin_control;
    iface.sync_pin_control = interface->sync_pin_control;

    iface.sync_pin_control(1);
    iface.reset_pin_control(1);

exit:

    return ret;
}

static int adg714_set_switches(uint8_t states)
{
    int ret = ADG714_OK;
    uint8_t tx_buffer = states;
    uint8_t rx_buffer = 0;

    iface.sync_pin_control(0);

    if(iface.spi_transmit_receive(&tx_buffer, &rx_buffer, 1)) {
        ret = ADG714_ERROR;
    }

    iface.sync_pin_control(1);

    return ret;
}

int adg714_set_switch(uint8_t switch_number, bool is_on)
{
    int ret = ADG714_ERROR;

    if(switch_number > 7) {
        goto exit;
    }

    switches_states &= ~(1 << switch_number);
    switches_states |= is_on << switch_number;

    ret = adg714_set_switches(switches_states);

exit:
    return ret;
}

int adg714_set_switches_group(uint8_t switches_mask, uint8_t switches_states_to_set)
{
    int ret = ADG714_ERROR;

    switches_states &= ~switches_mask;
    switches_states |= switches_states_to_set;

    adg714_set_switches(switches_states);

    return ret;
}
