#pragma once

#include "ic-drivers/ch1116/ch1116.h"

#define LARGE_LETTER_PICO   0
#define LARGE_LETTER_NANO   1
#define LARGE_LETTER_MICRO  2
#define LARGE_LETTER_MILLI  3
#define LARGE_LETTER_KILO   4
#define LARGE_LETTER_MEGA   5

extern const struct bmp_s logo_sym;
extern const struct bmp_s large_digits[10]; // Large digits 0 - 9
extern const struct bmp_s large_letters[6];