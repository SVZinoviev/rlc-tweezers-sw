#ifndef __SPI_H__
#define __SPI_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include "stm32f3xx_hal.h"

#define SPI1_TIMEOUT_MS 10

extern SPI_HandleTypeDef hspi1;
extern SPI_HandleTypeDef hspi3;

void SPI1_init(void);
void SPI3_init(void);

int SPI1_transmit_receive(uint8_t *p_tx_buffer, uint8_t *p_receive_buffer, size_t len);
int SPI3_transmit_receive(uint8_t *p_tx_buffer, uint8_t *p_receive_buffer, size_t len);

void SPI1_DMA_IRQ_handler(void);
void SPI1_fast_rx_request(uint8_t *rx_buffer, uint32_t len, void (*cs_control)(bool is_high));
#ifdef __cplusplus
}
#endif

#endif
