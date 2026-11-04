#pragma once

#include "calibration.h"

#define CALIBRATION_OPEN_VALID(index) (1U << (index))
#define CALIBRATION_CLOSED_VALID(index) \
    (1U << ((index) + CALIBRATION_FREQUENCY_COUNT))

struct calibration_data_s {
    struct calibration_set_s sets[CALIBRATION_FREQUENCY_COUNT];
    uint32_t valid_mask;
};

void calibration_storage_defaults(struct calibration_data_s* data);
bool calibration_storage_load(struct calibration_data_s* data);
bool calibration_storage_save(const struct calibration_data_s* data);
