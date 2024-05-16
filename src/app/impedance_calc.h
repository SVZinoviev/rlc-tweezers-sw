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

struct calibration_set_s {
    double complex Zshorted;
    double complex Zopened;
    float phase_i;
    float phase_u;
};

struct meas_data_s {
    int32_t *raw_data;
    size_t samples_count;
    size_t samples_per_repiod;
};

void impedance_calc_im_re(struct meas_data_s *raw_data, double complex *result, float phase);
void impedance_calc_params( float freq_Hz, float Rr,
                            struct impedance_ui_comp_s *complex_ui,
                            struct calibration_set_s *calibration,
                            struct impedance_params *result);

void impedance_calc_Z(float Rr, struct impedance_ui_comp_s *complex_iu, double complex *Z);

double complex phase_correction(double complex vect, float phase);

#endif
