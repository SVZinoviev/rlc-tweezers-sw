#ifndef __I2C_H__
#define __I2C_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void I2C1_init(void);
int I2C1_mem256_write(uint8_t bus_addr_7bit, uint8_t mem_addr, uint8_t *p_data, size_t len);

/* Called from I2C1_EV_IRQHandler / I2C1_ER_IRQHandler */
void I2C1_ev_irq_handler(void);
void I2C1_er_irq_handler(void);

#ifdef __cplusplus
}
#endif

#endif /* __I2C_H__ */

