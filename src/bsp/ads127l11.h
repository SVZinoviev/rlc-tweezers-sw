#ifndef _ADS127L11_H_
#define _ADS127L11_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define ADS127L11_CLK                   (25.6F)

#define ADS127L11_STAT_OK               0
#define ADS127L11_STAT_SYSTEM_ERROR     -1
#define ADS127L11_STAT_ERROR            -2
#define ADS127L11_STAT_NO_DATA          -3

// Filter types and oversampling ratios
enum ads127l11_filter {
    ADS127L11_FILTER_WIDE_OSR32 = 0,
    ADS127L11_FILTER_WIDE_OSR64 = 1,
    ADS127L11_FILTER_SINC4_OSR128 = 13,
    ADS127L11_FILTER_SINC4_OSR256 = 14,
    ADS127L11_FILTER_SINC4_OSR512 = 15,
    ADS127L11_FILTER_SINC4_OSR1024 = 16,
    ADS127L11_FILTER_SINC4_OSR2048 = 17,
    ADS127L11_FILTER_SINC4_OSR4096 = 18,
};

struct ads127l11_interface {
    int (*spi_transmit_receive)(uint8_t *p_tx_buffer, uint8_t *p_rx_buffer, size_t len);
    void (*start_conv_pin_control)(bool is_set); // Can be NULL - in this case start will be issued as an SPI command.
    void (*cs_pin_control)(bool is_set);
    void (*reset_pin_control)(bool is_set);
    bool (*drdy_pin_get_state)(void);
};

int ads127l11_init(struct ads127l11_interface *interface);
int ads127l11_update_status(void);
int ads127l11_reset(void);
int ads127l11_read_data(int32_t *raw_data);
int ads127l11_soft_start(bool is_started);
void ads127l11_hw_start(void);
void ads127l11_hw_stop(void);
int ads127l11_filter_set(enum ads127l11_filter n);
int ads127l11_buffers_enable(bool is_enabled);
#endif
