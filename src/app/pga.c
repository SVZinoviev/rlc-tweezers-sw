#include "pga.h"
#include "ic-drivers/adg714/adg714.h"
#include "gpio.h"
#include "spi.h"

#define PGA_GAIN_SWITCHES_GROUP (ADG714_SWITCH_A | ADG714_SWITCH_B | ADG714_SWITCH_C | \
                                 ADG714_SWITCH_F | ADG714_SWITCH_G | ADG714_SWITCH_H)

#define PGA_GAIN_1_SWITCHES         (ADG714_SWITCH_A | ADG714_SWITCH_H)
#define PGA_GAIN_10_SWITCHES        (ADG714_SWITCH_B | ADG714_SWITCH_H)
#define PGA_GAIN_100_SWITCHES       (ADG714_SWITCH_C | ADG714_SWITCH_H)
#define PGA_GAIN_1000_SWITCHES      (ADG714_SWITCH_C | ADG714_SWITCH_G)
#define PGA_GAIN_10000_SWITCHES     (ADG714_SWITCH_C | ADG714_SWITCH_F)

#define PGA_MUX_SWITCHES_GROUP (ADG714_SWITCH_E | ADG714_SWITCH_D)

#define PGA_MUX_U_SWITCHES (ADG714_SWITCH_D)
#define PGA_MUX_I_SWITCHES (ADG714_SWITCH_E)
#define PGA_MUX_DIS_SWITCHES  0

static uint8_t pga_gain_switches_lut[] = {
    PGA_GAIN_1_SWITCHES,
    PGA_GAIN_10_SWITCHES,
    PGA_GAIN_100_SWITCHES,
    PGA_GAIN_1000_SWITCHES,
    PGA_GAIN_10000_SWITCHES};

static uint8_t pga_mux_switches_lut[] = {
    PGA_MUX_U_SWITCHES,
    PGA_MUX_I_SWITCHES,
    PGA_MUX_DIS_SWITCHES
};

static void adg714_reset_dummy(bool n);

static struct adg714_interface adg714 = {
    SPI3_transmit_receive,
    GPIO_set_adg714_sync_pin,
    adg714_reset_dummy};

void pga_init(void)
{
    adg714_init(&adg714);
}

void pga_set_gain(enum pga_gains gain)
{
    adg714_set_switches_group(PGA_GAIN_SWITCHES_GROUP, pga_gain_switches_lut[gain]);
}

void pga_set_mux(enum pga_mux mux)
{
    adg714_set_switches_group(PGA_MUX_SWITCHES_GROUP, pga_mux_switches_lut[mux]);
}

static void adg714_reset_dummy(bool n)
{
    (void)n;
}