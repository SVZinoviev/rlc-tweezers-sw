#ifndef __UART_H__
#define __UART_H__

#include <stddef.h>

void USART1_init(void);
int USART1_tx(const char *p_buffer, size_t len);
int USART1_rx_byte(char *ch);

#endif
