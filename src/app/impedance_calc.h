#ifndef __IMPEDANCE_CALC__
#define __IMPEDANCE_CALC__

#include <stdint.h>
#include <stddef.h>

struct impedance_params {
    float Rs;
    float Rp;
    float Ls;
    float Cs;
    float Lp;
    float Cp;
    float D;
    float Q;
};

struct complex_components {
    float ReU;
    float ImU;
    float ReI;
    float ImI;
};


void impedance_calc_im_re(int32_t *i32_data, size_t array_size, size_t elements_per_period, float *Im, float *Re, float phase);
void impedance_calc_params(float freq_Hz, float Rr, struct complex_components *complex_iu, struct impedance_params *params);
#endif
