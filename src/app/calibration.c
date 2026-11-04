#include "calibration.h"

#include <math.h>
#include <string.h>

_Static_assert(CALIBRATION_MEASUREMENTS_COUNT > 0,
               "Calibration needs at least one measurement");

bool calibration_is_active(const struct calibration_run_s* run)
{
    return run->status.state >= CALIBRATION_CHECKING &&
           run->status.state <= CALIBRATION_SAVING;
}

static void prepare_frequency(struct calibration_run_s* run)
{
    run->status.state = CALIBRATION_CHECKING;
    run->status.completed = 0;
    run->settling_left = CALIBRATION_SETTLING_MEASUREMENTS;
    run->range = 3;  // Both PGA paths at unity gain for the connection check.
    run->sum = 0;
}

void calibration_start(struct calibration_run_s* run,
                       enum calibration_mode mode)
{
    memset(run, 0, sizeof(*run));
    run->status.mode = mode;
    prepare_frequency(run);
}

void calibration_observe(struct calibration_run_s* run,
                         const struct impedance_ui_comp_s* ui,
                         double raw_voltage, double raw_current)
{
    if (!calibration_is_active(run) ||
        run->status.state == CALIBRATION_SAVING) {
        return;
    }

    double u = cabs(ui->voltage);
    double i = cabs(ui->current);
    run->status.voltage_codes = u;
    run->status.current_codes = i;
    if (run->settling_left > 0) {
        run->settling_left--;
        return;
    }

    double high = run->status.mode == CALIBRATION_OPEN ? u : i;
    double low = run->status.mode == CALIBRATION_OPEN ? i : u;
    if (!isfinite(u) || !isfinite(i) || !isfinite(raw_voltage) ||
        !isfinite(raw_current) || high < CALIBRATION_HIGH_MIN_CODES ||
        low > high * CALIBRATION_LOW_MAX_RATIO ||
        raw_voltage > CALIBRATION_MAX_VECTOR_CODES ||
        raw_current > CALIBRATION_MAX_VECTOR_CODES) {
        run->status.state = CALIBRATION_BAD_CONNECTION;
        return;
    }

    if (run->status.state == CALIBRATION_CHECKING) {
        // Amplify the weak path as much as possible without approaching the
        // rails.
        unsigned gain_steps = 0;
        double amplified = low;
        while (gain_steps < 3 && amplified * 10 < 3000000.0) {
            amplified *= 10;
            gain_steps++;
        }
        run->range = run->status.mode == CALIBRATION_OPEN ? 3 - gain_steps
                                                          : 3 + gain_steps;
        run->status.state = CALIBRATION_SETTLING;
        run->settling_left = CALIBRATION_SETTLING_MEASUREMENTS;
        return;
    }

    if (i < 1e-9) {
        run->status.state = CALIBRATION_BAD_CONNECTION;
        return;
    }
    double complex z = 1600.0 * ui->voltage / ui->current;
    if (!isfinite(creal(z)) || !isfinite(cimag(z)) || cabs(z) > 1e15 ||
        (run->status.mode == CALIBRATION_OPEN && cabs(z) < 1e-6)) {
        run->status.state = CALIBRATION_BAD_CONNECTION;
        return;
    }
    run->status.state = CALIBRATION_MEASURING;
    run->sum += z;
    run->status.completed++;
    if (run->status.completed == CALIBRATION_MEASUREMENTS_COUNT) {
        run->result = run->sum / CALIBRATION_MEASUREMENTS_COUNT;
        run->status.state = CALIBRATION_SAVING;
    }
}

void calibration_saved(struct calibration_run_s* run, bool success)
{
    if (run->status.state != CALIBRATION_SAVING) {
        return;
    }
    if (!success) {
        run->status.state = CALIBRATION_STORAGE_ERROR;
    } else if (run->status.frequency_index + 1 == CALIBRATION_FREQUENCY_COUNT) {
        run->status.state = CALIBRATION_DONE;
    } else {
        run->status.frequency_index++;
        prepare_frequency(run);
    }
}
