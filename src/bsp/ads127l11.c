#include "ads127l11.h"

// Regs
#define DEV_ID_REG      0x00
#define REV_ID_REG      0x01
#define STATUS_REG      0x02
#define CONTROL_REG     0x03
#define MUX_REG         0x04
#define CONFIG1_REG     0x05
#define CONFIG2_REG     0x06
#define CONFIG3_REG     0x07
#define CONFIG4_REG     0x08
#define OFFSET2_REG     0x09
#define OFFSET1_REG     0x0A
#define OFFSET0_REG     0x0B
#define GAIN2_REG       0x0C
#define GAIN1_REG       0x0D
#define GAIN0_REG       0x0E
#define CRC_REG         0x0F

#define DEV_ID          0x00

static union {
    struct {
        uint8_t drdy        : 1;
        uint8_t mod_flag    : 1;
        uint8_t adc_err     : 1;
        uint8_t reg_err     : 1;
        uint8_t spi_err     : 1;
        uint8_t por_flag    : 1;
        uint8_t alv_flag    : 1;
        uint8_t cs_mode     : 1;
    } bits;
    uint8_t val;
} status_reg;

static union {
    struct {
        uint8_t stop        : 1;
        uint8_t start       : 1;
        uint8_t reset       : 6;
    } bits;
    uint8_t val;
} control_reg;

static union {
    struct {
        uint8_t mux         : 2;
        uint8_t             : 6;
    } bits;
} mux_reg;

static union {
    struct {
        uint8_t ainn_buf    : 1;
        uint8_t ainp_buf    : 1;
        uint8_t             : 1;
        uint8_t refp_buf    : 1;
        uint8_t vcm         : 1;
        uint8_t inp_rng     : 1;
        uint8_t ref_rng     : 1;
        uint8_t             : 1;
    } bits;
    uint8_t val;
} config1_reg;

static union {
    struct {
        uint8_t pwdn        : 1;
        uint8_t stby_mode   : 1;
        uint8_t speed_mode  : 1;
        uint8_t start_mode  : 2;
        uint8_t sdo_mode    : 1;
        uint8_t             : 1;
        uint8_t ext_rng     : 1;
    } bits;
    uint8_t val;
} config2_reg;

static union {
    struct {
        uint8_t filter      : 5;
        uint8_t delay       : 3;
    } bits;
    uint8_t val;
} config3_reg;

static union {
    struct {
        uint8_t status      : 1;
        uint8_t reg_crc     : 1;
        uint8_t spi_crc     : 1;
        uint8_t data        : 1;
        uint8_t             : 1;
        uint8_t out_drv     : 1;
        uint8_t clk_div     : 1;
        uint8_t clk_sel     : 1;
    } bits;
    uint8_t val;
} config4_reg;

static struct ads127l11_interface iface;

int ads127l11_init(struct ads127l11_interface *interface)
{
    int ret = -1;

    if(interface != NULL && interface->cs_pin_control != NULL &&
       interface->drdy_pin_get_state != NULL && interface->spi_transmit_receive != NULL &&
       interface->start_conv_pin_control != NULL && interface->is_spi_busy != NULL) {
        return ret;
    }

    iface = *interface;

    

    return ret;
}


/// @brief Writes data to the register in blocking manner.
/// @param reg register address
/// @param reg_data what to write
/// @return 0 in success, other values that can spi_transmit_receive return
static int write_reg(uint8_t reg, uint8_t reg_data)
{
    int ret = 0;

    uint8_t tx_buffer[2] = {reg + 0x80, reg_data};
    uint8_t rx_buffer[2] = {0x00, 0x00};

    iface.cs_pin_control(true);

    ret = iface.spi_transmit_receive(tx_buffer, rx_buffer, 2);
    
    while(ret == 0 && iface.is_spi_busy());

    iface.cs_pin_control(false);

    return ret;
}

/// @brief Reads register reg to the data buffer p_data in blocking manner.
/// @param reg Register address.
/// @param p_data buffer pointer.
/// @return 
static int read_reg(uint8_t reg, uint8_t *p_data)
{
    int ret = 0;

    uint8_t tx_buffer[2] = {reg + 0x40, 0x00};
    uint8_t rx_buffer[2] = {0x00, 0x00};

    // First transaction - register select
    iface.cs_pin_control(true);

    ret = iface.spi_transmit_receive(tx_buffer, rx_buffer, 2);
    while(ret == 0 && iface.is_spi_busy());

    iface.cs_pin_control(false);

    if(ret == 0) {
        // Second transaction - register data read
        tx_buffer[0] = 0x00;
        tx_buffer[1] = 0x00;
        iface.cs_pin_control(true);

        ret = iface.spi_transmit_receive(tx_buffer, rx_buffer, 2);
        while(ret == 0 && iface.is_spi_busy());

        iface.cs_pin_control(false);

        *p_data = rx_buffer[0];
    }

    return ret;
}
