#ifndef __SPI_H__
#define __SPI_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SPI2_TIMEOUT_MS 10
#define SPI3_TIMEOUT_MS 10

void SPI2_init(void);
void SPI3_init(void);

int SPI2_transmit_receive(uint8_t *p_tx_buffer, uint8_t *p_receive_buffer, size_t len);
int SPI3_transmit_receive(uint8_t *p_tx_buffer, uint8_t *p_receive_buffer, size_t len);

/* Called from the corresponding IRQ vectors */
void SPI2_IRQ_handler(void);
void SPI3_IRQ_handler(void);
void SPI2_DMA_IRQ_handler(void);
void SPI2_DMA_tx_IRQ_handler(void);

void SPI2_fast_rx_request(uint8_t *rx_buffer, uint32_t len, void (*cs_control)(bool is_high));

void SPI2_DMA_rx_config(uint8_t *rx_buffer, uint32_t len, void (*cs_control)(bool is_high));
void SPI2_DMA_rx_start(void);

#ifdef __cplusplus
}
#endif

#endif
