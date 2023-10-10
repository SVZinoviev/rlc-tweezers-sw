#ifndef __IMPEDANCE_CALC__
#define __IMPEDANCE_CALC__

#include <stdint.h>
#include <stddef.h>

struct impedance_params {
    double Rs;
    double Rp;
    double Ls;
    double Cs;
    double Lp;
    double Cp;
    double D;
    double Q;
};

struct complex_components {
    float ReU;
    float ImU;
    float ReI;
    float ImI;
};


void impedance_calc_im_re(int32_t *i32_data, size_t array_size, size_t elements_per_period, float *Im, float *Re, float phase);
void impedance_calc_im_re_24bit(uint8_t *raw24_data, size_t array_size, size_t elements_per_period, float *Im, float *Re, float phase);
void impedance_calc_params(float freq_Hz, float Rr, struct complex_components *complex_iu, struct impedance_params *params);
void impedance_calc_adjust_phase(int32_t *p_data, size_t len, size_t elem_per_period, float *ch_phase);

#endif
