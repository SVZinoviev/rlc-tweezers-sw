#ifndef _ADS127L11_H_
#define _ADS127L11_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

struct ads127l11_interface {
    int (*spi_transmit_receive)(uint8_t *p_tx_buffer, uint8_t *p_rx_buffer, size_t len);
    bool (*is_spi_busy)(void);
    void (*start_conv_pin_control)(bool is_triggered); // Low for is_triggered = true
    void (*cs_pin_control)(bool is_selected); // Low for is_selected = true
    bool (*drdy_pin_get_state)(void); // Low 
};

#endif
