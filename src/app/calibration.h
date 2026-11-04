#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "impedance_calc.h"

#define CALIBRATION_FREQUENCY_COUNT 3U
#define CALIBRATION_MEASUREMENTS_COUNT 8U
#define CALIBRATION_SETTLING_MEASUREMENTS 2U
#define CALIBRATION_HIGH_MIN_CODES 900000.0
#define CALIBRATION_LOW_MAX_RATIO 0.02
#define CALIBRATION_MAX_VECTOR_CODES 4100000.0

enum calibration_mode { CALIBRATION_OPEN, CALIBRATION_CLOSED };
enum calibration_state {
    CALIBRATION_IDLE,
    CALIBRATION_CHECKING,
    CALIBRATION_SETTLING,
    CALIBRATION_MEASURING,
    CALIBRATION_SAVING,
    CALIBRATION_DONE,
    CALIBRATION_BAD_CONNECTION,
    CALIBRATION_STORAGE_ERROR,
    CALIBRATION_CANCELLED
};

struct calibration_status_s {
    enum calibration_state state;
    enum calibration_mode mode;
    uint32_t frequency_index;
    uint32_t completed;
    float voltage_codes;
    float current_codes;
};

struct calibration_run_s {
    struct calibration_status_s status;
    uint32_t settling_left;
    uint8_t range;
    double complex sum;
    double complex result;
};

bool calibration_is_active(const struct calibration_run_s* run);
void calibration_start(struct calibration_run_s* run,
                       enum calibration_mode mode);
void calibration_observe(struct calibration_run_s* run,
                         const struct impedance_ui_comp_s* ui,
                         double raw_voltage, double raw_current);
void calibration_saved(struct calibration_run_s* run, bool success);
