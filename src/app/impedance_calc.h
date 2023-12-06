#ifndef __IMPEDANCE_CALC__
#define __IMPEDANCE_CALC__

#include <stdint.h>
#include <stddef.h>
#include <complex.h>

// IU components
struct impedance_ui_comp_s {
    double complex voltage;
    double complex current;
};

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

// struct complex_components {
//     float ReU;
//     float ImU;
//     float ReI;
//     float ImI;
// };

struct calibration_set_s {
    double complex Zshorted;
    double complex Zopened;
};

struct meas_data_24bit_s {
    uint8_t *raw24bit_data;
    size_t samples_count;
    size_t samples_per_repiod;
};

//void impedance_calc_im_re(int32_t *i32_data, size_t array_size, size_t elements_per_period, float *Im, float *Re, float phase);
void impedance_calc_im_re_24bit(struct meas_data_24bit_s *raw_data, double complex *result, int phase);
void impedance_calc_params( float freq_Hz, float Rr,
                            struct impedance_ui_comp_s *complex_ui,
                            struct calibration_set_s *calibration,
                            struct impedance_params *result);

void impedance_calc_Z(float Rr, struct impedance_ui_comp_s *complex_iu, double complex *Z);

//void impedance_calc_adjust_phase(uint8_t *p_raw24bit_data, size_t len, size_t elem_per_period, float *ch_phase);

#endif
