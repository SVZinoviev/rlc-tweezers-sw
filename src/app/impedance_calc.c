#include "impedance_calc.h"
#include <math.h>
#include <stdbool.h>

void impedance_integer_calc_im_re(int32_t *i32_data, size_t array_size, size_t elements_per_period, float *Im, float *Re)
{
    int64_t dIm = 0, dRe = 0;
    bool i_phase = 1;
    bool r_phase = 1;

    *Im = 0;
    *Re = 0;

    for(int i = 0; i < array_size; i++) {
        if((i % elements_per_period) == (elements_per_period / 4)) {
            i_phase = 0;
        }

        if((i % elements_per_period) == (elements_per_period - elements_per_period / 4) + 1) {
            i_phase = 1;
        }

        if((i % elements_per_period) == 0) {
            i_phase = 1;
        }

        if((i % elements_per_period) == (elements_per_period / 2)) {
            r_phase = 0;
        }
 


        if(r_phase) {
            dRe += i32_data[i];
        } else {
            dRe -= i32_data[i];
        }

        if(i_phase) {
            dIm += i32_data[i];
        } else {
            dIm -= i32_data[i];
        }
    }

    *Im = dIm / array_size;
    *Re = dRe / array_size;
}

#define PI 3.14159265358979323846
 
void impedance_calc_im_re(int32_t *i32_data, size_t array_size, size_t elements_per_period, float *Im, float *Re, float phase)
{
    *Im = 0;
    *Re = 0;

    for(int i = 0; i < array_size; i++) {
        *Im += i32_data[i] * cosf(2.0 * PI * (i % elements_per_period) / (float)elements_per_period + phase); // Sin signal is IN phase
        *Re += i32_data[i] * sinf(2.0 * PI * (i % elements_per_period) / (float)elements_per_period + phase); // 
    }

    *Im /= array_size/2;
    *Re /= array_size/2;
}

void impedance_calc_params(float freq_Hz, float Rr, struct complex_components *complex_iu, struct impedance_params *params)
{
    float X;
    float D_square;
    float PI2F = 2 * PI * freq_Hz;

    // Series equivalent resistance
    params->Rs = (complex_iu->ImU * complex_iu->ImI + complex_iu->ReU * complex_iu->ReI) / \
                 (complex_iu->ImI * complex_iu->ImI + complex_iu->ReI * complex_iu->ReI);

    // Reactance
    X = Rr * (complex_iu->ImU * complex_iu->ReI - complex_iu->ReU * complex_iu->ImI) / \
              (complex_iu->ImI * complex_iu->ImI + complex_iu->ReI * complex_iu->ReI);

    // Series mode
    params->Ls = X / PI2F;
    params->Cs = -1 / (PI2F * X);
    params->D = params->Rs / X;
    params->Q = X / params->Rs;

    // Parallel mode
    D_square = params->D * params->D;
    params->Rp = params->Rs * (1 + 1/D_square);
    params->Lp = params->Ls * (1 + D_square);
    params->Cp = params->Cs / (1 + D_square);
}
