#ifndef __I2C_H__
#define __I2C_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32g4xx_hal.h"

void I2C1_init(void);
int I2C1_mem256_write(uint8_t bus_addr_7bit, uint8_t mem_addr, uint8_t *p_data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* __I2C_H__ */

