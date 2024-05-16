#include "impedance_calc.h"
#include "system_timebase_tim.h"
#include <math.h>
#include <stdbool.h>

#define PI 3.14159265358979323846F

float sin_q[10];
float cos_q[10];

void impedance_calc_im_re(struct meas_data_s *raw_data, double complex *result, float phase_offset)
{
    float volatile phase;
    float Re = 0, Im = 0;

    *result = 0 + 0 * I;

    if(raw_data->samples_per_repiod <= 10) {
        for(int i = 0; i < raw_data->samples_per_repiod; i++) {
            sin_q[i] = sinf(i * (2.0F * PI) / (float)raw_data->samples_per_repiod);
            cos_q[i] = cosf(i * (2.0F * PI) / (float)raw_data->samples_per_repiod);
        }

        for(int i = 0; i < raw_data->samples_count; i++) {
            Re += raw_data->raw_data[i] * sin_q[i%raw_data->samples_per_repiod];
            Im += raw_data->raw_data[i] * cos_q[i%raw_data->samples_per_repiod];
        }
    } else {
        for(int i = 0; i < raw_data->samples_count; i++) {
            Re += raw_data->raw_data[i] * sinf(i * (2.0F * PI) / (float)raw_data->samples_per_repiod);
            Im += raw_data->raw_data[i] * cosf(i * (2.0F * PI) / (float)raw_data->samples_per_repiod);
        }
    }

    Re /= 4096.0F;
    Im /= 4096.0F;

    *result = Re + I * Im;
    *result /= raw_data->samples_count / 2.0F; 

    return;
}

void impedance_calc_Z(float Rr, struct impedance_ui_comp_s *complex_iu, double complex *Z)
{
    *Z = Rr * (complex_iu->voltage / complex_iu->current);
}

double complex phase_correction(double complex vect, float phase)
{
    // Rotate U, I vectors to the phase offset
    double temp_im, temp_re;
    
    temp_im = sin(phase) * creal(vect) + cos(phase) * cimag(vect);
    temp_re = cos(phase) * creal(vect) - sin(phase) * cimag(vect);

    return temp_re + I * temp_im;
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

    Zx = (Zm - calibration->Zshorted) / (1.0 - (Zm - calibration->Zshorted)/calibration->Zopened);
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
    result->Rp = result->Rs * (1.0 + 1.0/D_square);
    result->Lp = result->Ls * (1.0 + D_square);
    result->Cp = result->Cs / (1.0 + D_square);
}
