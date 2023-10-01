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

static int write_reg(uint8_t reg, uint8_t reg_data);
static int read_reg(uint8_t reg, uint8_t *p_data);

static struct ads127l11_interface iface;

int ads127l11_init(struct ads127l11_interface *interface)
{
    int ret = 0;

    if(interface == NULL ||
       interface->cs_pin_control == NULL ||
       interface->drdy_pin_get_state == NULL ||
       interface->spi_transmit_receive == NULL ||
       interface->reset_pin_control == NULL) {
        return ret;
    }

    iface = *interface;

    iface.cs_pin_control(1);
    iface.reset_pin_control(0);
    
    // FIXME! Delay to reset the chip properly
    volatile int i = 1000;
    while(i--);

    iface.reset_pin_control(1);

    if(read_reg(STATUS_REG, &status_reg.val)){
        ret = ADS127L11_STAT_SYSTEM_ERROR;
        goto exit;
    }

    if(write_reg(STATUS_REG, status_reg.val)){
        ret = ADS127L11_STAT_SYSTEM_ERROR;
        goto exit;
    }

    control_reg.val = 0;
    if(write_reg(CONTROL_REG, control_reg.val)){
        ret = ADS127L11_STAT_SYSTEM_ERROR;
        goto exit;
    }

    config4_reg.val = 0;
    config4_reg.bits.clk_sel = 1;
    if(write_reg(CONFIG4_REG, config4_reg.val)){
        ret = ADS127L11_STAT_SYSTEM_ERROR;
        goto exit;goto exit;
    }

exit:
    return ret;
}

int ads127l11_reset(void)
{
    int ret = ADS127L11_STAT_OK;

    iface.reset_pin_control(0);
    iface.reset_pin_control(1);

    return ret;
}

int ads127l11_filter_set(enum ads127l11_filter n)
{
    int ret = -1;

    ret = read_reg(CONFIG3_REG, &config3_reg.val);

    if(ret == ADS127L11_STAT_OK){
        config3_reg.bits.filter = n;
        ret = write_reg(CONFIG3_REG, config3_reg.val);
    }

    return ret;
}

int ads127l11_buffers_enable(bool is_enabled)
{
    int ret = -1;

    ret = read_reg(CONFIG1_REG, &config1_reg.val);

    if(ret == ADS127L11_STAT_OK){
        config1_reg.bits.ainn_buf = is_enabled;
        config1_reg.bits.ainp_buf = is_enabled;
        config1_reg.bits.refp_buf = is_enabled;

        ret = write_reg(CONFIG1_REG, config1_reg.val);
    }

    return ret;
}

int ads127l11_update_status(void)
{
    int ret = ADS127L11_STAT_OK;

    if(read_reg(STATUS_REG, &status_reg.val)){
        ret = ADS127L11_STAT_SYSTEM_ERROR;
        goto exit;
    }

    if( status_reg.bits.adc_err ||
        status_reg.bits.alv_flag ||
        status_reg.bits.por_flag ||
        status_reg.bits.reg_err ||
        status_reg.bits.spi_err)
    {
        ret = ADS127L11_STAT_ERROR;
    }

exit:
    return ret;
}

int ads127l11_soft_start(bool is_started)
{
    int ret = ADS127L11_STAT_OK;

    // Preclear START bit
    control_reg.val = 0;
    if(write_reg(CONTROL_REG, control_reg.val)) {
        ret = ADS127L11_STAT_ERROR;
        goto exit;
    }

    if(is_started) {
        // Then start
        control_reg.bits.start = 1;
        if(write_reg(CONTROL_REG, control_reg.val)) {
            ret = ADS127L11_STAT_ERROR;
        }
    }

exit:
    return ret;
}

void ads127l11_hw_start(void)
{
    if(iface.start_conv_pin_control != NULL) {
        iface.start_conv_pin_control(0);
        iface.start_conv_pin_control(1);
    }
}

void ads127l11_hw_stop(void)
{
    if(iface.start_conv_pin_control != NULL) {
        iface.start_conv_pin_control(0);
    }
}

int ads127l11_read_data(int32_t *raw_data)
{
    int ret = ADS127L11_STAT_NO_DATA;
    uint8_t rx_buffer[3];
    uint8_t tx_buffer[3] = {0, 0, 0};
    int32_t temp;

    if(iface.drdy_pin_get_state() == 1) {
        goto exit;
    }

    iface.cs_pin_control(0);

    if(iface.spi_transmit_receive(tx_buffer, rx_buffer, 3)) {
        ret = ADS127L11_STAT_SYSTEM_ERROR;
    }

    iface.cs_pin_control(1);

    temp = (uint32_t)rx_buffer[0] << 24 | (uint32_t)rx_buffer[1] << 16 | (uint32_t)rx_buffer[2] << 8;
    *raw_data = temp >> 8;

exit:
    return ret;
}


/// @brief Writes data to the register in blocking manner.
/// @param reg register address
/// @param reg_data what to write
/// @return 0 in success, other values that can spi_transmit_receive return
static int write_reg(uint8_t reg, uint8_t reg_data)
{
    int ret = ADS127L11_STAT_OK;

    uint8_t tx_buffer[2] = {reg + 0x80, reg_data};
    uint8_t rx_buffer[2] = {0x00, 0x00};

    iface.cs_pin_control(0);

    if(iface.spi_transmit_receive(tx_buffer, rx_buffer, 2)) {
        ret = ADS127L11_STAT_SYSTEM_ERROR;
    }

    iface.cs_pin_control(1);

    return ret;
}

/// @brief Reads register reg to the data buffer p_data in blocking manner.
/// @param reg Register address.
/// @param p_data buffer pointer.
/// @return 
static int read_reg(uint8_t reg, uint8_t *p_data)
{
    int ret = ADS127L11_STAT_OK;

    uint8_t tx_buffer[2] = {reg + 0x40, 0x00};
    uint8_t rx_buffer[2] = {0x00, 0x00};

    // First transaction - register select
    iface.cs_pin_control(0);

    if(iface.spi_transmit_receive(tx_buffer, rx_buffer, 2)){
        ret = ADS127L11_STAT_SYSTEM_ERROR;
    }

    iface.cs_pin_control(1);

    if(ret == ADS127L11_STAT_OK) {
        // Second transaction - register data read
        tx_buffer[0] = 0x00;
        tx_buffer[1] = 0x00;
        iface.cs_pin_control(0);

        if(iface.spi_transmit_receive(tx_buffer, rx_buffer, 2)){
            ret = ADS127L11_STAT_SYSTEM_ERROR;
        }

        iface.cs_pin_control(1);

        *p_data = rx_buffer[0];
    }

    return ret;
}
