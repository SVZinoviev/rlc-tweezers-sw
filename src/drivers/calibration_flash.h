#pragma once

#include <stdbool.h>
#include <stddef.h>

// Only the two linker-reserved calibration pages may be accessed by this driver.
const void *calibration_flash_read(unsigned slot);
bool calibration_flash_write(unsigned slot, const void *record, size_t size);
