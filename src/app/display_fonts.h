#pragma once

#include "ic-drivers/ch1116/ch1116.h"

#define LETTER_DOT                10
#define LETTER_SPACE              11
#define LETTER_PICO               12
#define LETTER_NANO               13
#define LETTER_MICRO              14
#define LETTER_MILLI              15
#define LETTER_KILO               16
#define LETTER_MEGA               17
#define LETTER_OMEGA              18
#define LETTER_F                  19
#define LETTER_H                  20
#define LETTER_MINUS              21
#define LETTER_O                  22
#define LETTER_V                  23
#define LETTER_E                  24
#define LETTER_R                  25

#define CONTROL_0P1V              10
#define CONTROL_1P0V              11
#define CONTROL_100Hz             12
#define CONTROL_1kHz              13
#define CONTROL_10kHz             14
#define CONTROL_CPAR              15
#define CONTROL_CSER              16
#define CONTROL_LPAR              17
#define CONTROL_LSER              18
#define CONTROL_A                 19
#define CONTROL_D                 20
#define CONTROL_Q                 21
#define CONTROL_R                 22
#define CONTROL_SIN_OFFS          23
#define CONTROL_SIN_NO_OFFS       24


extern const struct bmp_s logo_sym;
extern const struct bmp_s main_disp_font[26];
extern const struct bmp_s aux_disp_font[26];
extern const struct bmp_s control_block_font[25];

#define BATTERY_STATES_CNT 4
extern const struct bmp_s battery_sym[4];
extern const struct bmp_s charge_sym;