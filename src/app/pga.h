#ifndef _PGA_CONTROL_H_
#define _PGA_CONTROL_H_

#include <stdint.h>

enum pga_gains {
    PGA_GAIN_1 = 0,
    PGA_GAIN_10,
    PGA_GAIN_100,
    PGA_GAIN_1000,
    PGA_GAIN_10000
};

enum pga_mux {
    PGA_MUX_U = 0,
    PGA_MUX_I,
    PGA_MUX_DISABLE
};

void pga_init(void);
void pga_set_gain(enum pga_gains gain);
void pga_set_mux(enum pga_mux mux);


#endif
