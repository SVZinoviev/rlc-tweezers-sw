#ifndef __UART_H__
#define __UART_H__

void USART2_init(void);
int USART2_tx(const char *p_buffer, size_t len);
int USART2_rx_byte(char *ch);

#endif