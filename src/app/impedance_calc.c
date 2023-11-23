#include "impedance_calc.h"
#include <math.h>
#include <stdbool.h>

#define PI 3.14159265358979323846F

void impedance_calc_im_re_24bit(struct meas_data_24bit_s *raw_data, double complex *result)
{
    int32_t temp;
    float ftemp;
    uint32_t raw_index = 0;
    double window;

    *result = 0 + 0 * I;

    for(int i = 0; i < raw_data->samples_count; i++) {
        raw_index = i * 3;

        temp = (uint32_t)raw_data->raw24bit_data[raw_index] << 24 |
               (uint32_t)raw_data->raw24bit_data[raw_index + 1] << 16 |
               (uint32_t)raw_data->raw24bit_data[raw_index + 2] << 8;
        temp >>= 8;

        ftemp = temp * (1.0F + cosf(PI + 2.0F * PI * i / (float)raw_data->samples_count)) / 2.0F;

        *result += -I * ftemp * cosf(2.0F * PI * (i % raw_data->samples_per_repiod) / (float)raw_data->samples_per_repiod); // Im, Sin signal is IN phase
        *result += -ftemp * sinf(2.0F * PI * (i % raw_data->samples_per_repiod) / (float)raw_data->samples_per_repiod);     // Re
    }

    *result /= raw_data->samples_count/2.0F;
    *result /= raw_data->samples_count/2.0F;
}

void impedance_calc_Z(float Rr, struct impedance_ui_comp_s *complex_iu, double complex *Z)
{
    *Z = Rr * (complex_iu->voltage / complex_iu->current);
}

void impedance_calc_params( float freq_Hz, float Rr,
                            struct impedance_ui_comp_s *complex_ui,
                            struct calibration_set_s *calibration,
                            struct impedance_params *result)
{
    double D_square;
    double X, R;
    float PI2F = 2 * PI * freq_Hz;
    double complex Zm; // measured Z
    double complex Zx; // Actual Z

    // Calc measured Zm
    impedance_calc_Z(Rr, complex_ui, &Zm);

    Zx = (Zm - calibration->Zshorted) / (1 - (Zm - calibration->Zshorted)/calibration->Zopened);
    X = cimag(Zx);
    R = creal(Zx);

    // Series mode
    result->Rs = R;
    result->Ls = X / PI2F;
    result->Cs = -1 / (PI2F * X);
    result->D = -R / X;
    result->Q = X / R;

    // Parallel mode
    D_square = result->D * result->D;
    result->Rp = result->Rs * (1 + 1/D_square);
    result->Lp = result->Ls * (1 + D_square);
    result->Cp = result->Cs / (1 + D_square);
}
