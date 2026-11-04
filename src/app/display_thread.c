#include "display_thread.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "display_fonts.h"
#include "display_thread_topics.h"
#include "i2c.h"
#include "ic-drivers/ch1116/ch1116.h"
#include "power_manager_thread_topics.h"
#include "program-modules/ipc/topics.h"
#include "task.h"

// Thread
static void display_thread_func(void* argument);
static TaskHandle_t display_task_handle = NULL;
static StaticTask_t display_task_h;
static StackType_t display_task_stack[configMINIMAL_STACK_SIZE * 4];
///

// OLED driver
static ch1116_handle_t ch1116;
static struct ch1116_interface_s ch1116_if;
///

// Data topic
static struct topic_subs_s data_topic;
static void on_data_cb(struct topic_message_s* msg);
static struct measurement_result_topic_s measurement_result;
static QueueHandle_t measurement_result_queue = NULL;
#define MEASUREMENT_RESULT_QUEUE_SIZE 1

// Meas CMD topic
static struct topic_subs_s meas_cmd_topic;
static void on_meas_cmd_cb(struct topic_message_s* msg);
static struct measurement_cmd_topic_s meas_cmd;
static QueueHandle_t measurement_cmd_queue = NULL;
#define MEASUREMENT_CMD_QUEUE_SIZE 8

// Cmd topic
static struct topic_subs_s cmd_topic;
static void on_cmd_cb(struct topic_message_s* msg);
static QueueHandle_t cmd_queue = NULL;
#define CMD_QUEUE_SIZE 8

// Power manager topic
static struct topic_subs_s pwr_topic;
static void on_pwr_cb(struct topic_message_s* msg);
static QueueHandle_t pwr_queue = NULL;
#define PWR_QUEUE_SIZE 8

static uint32_t scheme_mode = DISP_CMD_CODE_SERIES_C_MODE;
static uint32_t aux_mode = DISP_CMD_CODE_AUX_DQ;
static uint32_t freq_mode = MEAS_CMD_CODE_FREQ100;
static uint32_t range_mode = MEAS_CMD_CODE_RANGE_AUTO;
static uint32_t voltage_mode = MEAS_CMD_CODE_VOLTAGE_1V;
static uint32_t offset_mode = MEAS_CMD_CODE_OFFSET_OFF;
static bool calibration_menu_visible;
static bool calibration_progress_visible;
static bool calibration_waiting_for_start;
static uint8_t calibration_menu_choice;

// Formatter
struct range_s {
    float from;
    float to;
    float multiplier;
    uint8_t dot_pos;
    uint8_t range_letter;
};

// Main and aux display structure type
struct value_display_s {
    uint8_t digits[5];
    uint8_t pos_x;
    uint8_t pos_y;
    uint8_t dot_pos;

    uint8_t range_letter_offset_y;
    uint8_t range_letter_offset_x;
    uint8_t range_letter;
    uint8_t units_letter;

    const struct bmp_s *font;
};

// Both value displays
// Main
static struct value_display_s main_value_display = {
    .pos_x = 0,
    .pos_y = 32,
    .range_letter_offset_x = 0,
    .range_letter_offset_y = 10,
    .font = main_disp_font
};

// Aux
static struct value_display_s aux_value_display = {
    .pos_x = 4,
    .pos_y = 0,
    .range_letter_offset_x = 3,
    .range_letter_offset_y = 0,
    .font = aux_disp_font
};

// Glyph type
struct glyph_s {
    const struct bmp_s *glyph_bmp;
    uint8_t pos_x;
    uint8_t pos_y;
};

/**
 * Values converter.
 * Lookup table. Converter funtion.
 */
#define NO_DOT 255
#define RANGES_MAX (sizeof(ranges)/sizeof(struct range_s))
static const struct range_s ranges[] = {
    {.from = 0,          .to = 99.99E-12F, .multiplier = 1E14F, .dot_pos = 1,       .range_letter = LETTER_PICO},  // 0 pico
    {.from = 99.99E-12F, .to = 999.9E-12F, .multiplier = 1E13F, .dot_pos = 2,       .range_letter = LETTER_PICO},  // 1 pico
    {.from = 999.9E-12F, .to = 9.999E-9F,  .multiplier = 1E12F, .dot_pos = 0,       .range_letter = LETTER_NANO},  // 2 nano
    {.from = 9.999E-9F,  .to = 99.99E-9F,  .multiplier = 1E11F, .dot_pos = 1,       .range_letter = LETTER_NANO},  // 3 nano
    {.from = 99.99E-9F,  .to = 999.9E-9F,  .multiplier = 1E10F, .dot_pos = 2,       .range_letter = LETTER_NANO},  // 4 nano
    {.from = 999.9E-9F,  .to = 9.999E-6F,  .multiplier = 1E9F,  .dot_pos = 0,       .range_letter = LETTER_MICRO}, // 5 micro
    {.from = 9.999E-6F,  .to = 99.99E-6F,  .multiplier = 1E8F,  .dot_pos = 1,       .range_letter = LETTER_MICRO}, // 6 micro
    {.from = 99.99E-6F,  .to = 999.9E-6F,  .multiplier = 1E7F,  .dot_pos = 2,       .range_letter = LETTER_MICRO}, // 7 micro
    {.from = 999.9E-6F,  .to = 9999E-6F,   .multiplier = 1E6F,  .dot_pos = NO_DOT,  .range_letter = LETTER_MICRO}, // 8 micro
    {.from = 9999E-6F,   .to = 9.999E-3F,  .multiplier = 1E6F,  .dot_pos = 0,       .range_letter = LETTER_MILLI}, // 9 milli
    {.from = 9.999E-3F,  .to = 99.99E-3F,  .multiplier = 1E5F,  .dot_pos = 1,       .range_letter = LETTER_MILLI}, // 10 milli
    {.from = 99.99E-3F,  .to = 999.9E-3F,  .multiplier = 1E4F,  .dot_pos = 2,       .range_letter = LETTER_MILLI}, // 11 milli
    {.from = 999.9E-3F,  .to = 9999E-3F,   .multiplier = 1E3F,  .dot_pos = NO_DOT,  .range_letter = LETTER_MILLI}, // 12 milli
    {.from = 9999E-3F,   .to = 99.99F,     .multiplier = 1E2F,  .dot_pos = 1,       .range_letter = LETTER_SPACE}, // 13 ones
    {.from = 99.99F,     .to = 999.9F,     .multiplier = 1E1F,  .dot_pos = 2,       .range_letter = LETTER_SPACE}, // 14 ones
    {.from = 999.9F,     .to = 9999.0F,    .multiplier = 1.0F,  .dot_pos = NO_DOT,  .range_letter = LETTER_SPACE}, // 15 ones 
    {.from = 9999.0F,    .to = 99.99E3F,   .multiplier = 1E-1F, .dot_pos = 1,       .range_letter = LETTER_KILO},  // 16 kilos
    {.from = 99.99E3F,   .to = 999.9E3F,   .multiplier = 1E-2F, .dot_pos = 2,       .range_letter = LETTER_KILO},  // 17 kilos
    {.from = 999.9E3F,   .to = 9999E3F,    .multiplier = 1E-3F, .dot_pos = 0,       .range_letter = LETTER_MEGA},  // 18 Mega
};

/**
 * @brief Converts float value to the display structure data
 * 
 * @param value_struct - display, aux or main
 * @param val - value to convert
 * @param units_letter - units letter code
 * @param range_min - allowed minimum range
 * @param range_max - allowed max range
 */
static void value_to_display(struct value_display_s *value_struct, float val, uint8_t units_letter,
                             uint8_t range_min, uint8_t range_max)
{
    const struct range_s *range;
    float abs_val = fabs(val);
    int int_val;
    int i;

    value_struct->units_letter = units_letter;

    if(range_max > RANGES_MAX) {
        range_max = RANGES_MAX;
    }

    if(val < 0) {
        value_struct->digits[0] = LETTER_MINUS;
    } else {
        value_struct->digits[0] = LETTER_SPACE;
    }

    if(abs_val > ranges[range_max].to) {
        // Treat maximum values - display overload
        value_struct->range_letter = ranges[range_max].range_letter;
        value_struct->dot_pos = NO_DOT;
        value_struct->digits[0] = LETTER_SPACE;
        value_struct->digits[1] = LETTER_O;
        value_struct->digits[2] = LETTER_V;
        value_struct->digits[3] = LETTER_E;
        value_struct->digits[4] = LETTER_R;
    } else {
        // Treat values inside ranges
        for(i = range_min; i <= range_max; i++) {
            range = &ranges[i];

            if((abs_val > range->from && abs_val <= range->to) ||
               abs_val < ranges[range_min].from) {
                val *= range->multiplier;
                value_struct->dot_pos = range->dot_pos;
                value_struct->range_letter = range->range_letter;
                int_val = (int)fabs(val);

                for(int i = 0; i < 4; i++) {
                    value_struct->digits[4 - i] = int_val % 10;
                    int_val /= 10;
                }

                break;
            }
        }
    }
}

#define DIGITS_INTERVAL (font[LETTER_DOT].px_width + 2)
/**
 * @brief Converts value display structure to the display buffer
 * 
 * @param disp - display strcture
 */
void update_value_display(struct value_display_s *disp)
{
    uint8_t digit;
    uint8_t x_offset = 0;
    const struct bmp_s *bmp;
    const struct bmp_s *font = disp->font;

    for(int i = 0; i < 5; i++) {
        digit = disp->digits[i];
        bmp = &font[digit];
        
        ch1116_put_bmp(ch1116, bmp, disp->pos_x + x_offset, disp->pos_y);

        x_offset += bmp->px_width + DIGITS_INTERVAL;
    }

    // Place a DOT
    if(disp->dot_pos != NO_DOT) {
        bmp = &font[LETTER_DOT];
        ch1116_put_bmp(ch1116, bmp, disp->pos_x + font[LETTER_MINUS].px_width + \
                                    (DIGITS_INTERVAL - font[LETTER_DOT].px_width) / 2 + \
                                    (font[0].px_width + DIGITS_INTERVAL) * (1 + disp->dot_pos), disp->pos_y);
    }

    // Place range letter
    if(disp->range_letter != LETTER_SPACE) {
        bmp = &font[disp->range_letter];
        ch1116_put_bmp(ch1116, bmp,
                       disp->pos_x + x_offset + disp->range_letter_offset_x,
                       disp->pos_y + disp->range_letter_offset_y);
    }

    x_offset += font[LETTER_MILLI].px_width;

    // Place units letter
    if(disp->units_letter != LETTER_SPACE) {
        bmp = &font[disp->units_letter];
        ch1116_put_bmp(ch1116, bmp,
                       disp->pos_x + x_offset + disp->range_letter_offset_x,
                       disp->pos_y + disp->range_letter_offset_y);
    }
}

/*
 *   Control block display
*/
#define CONTROL_GLYPHS_COUNT 6

#define CTL_AUX_MODE_IDX 0
#define CTL_RANGE_IDX    1
#define CTL_SCHEME_IDX   2
#define CTL_VOLT_IDX     3
#define CTL_OFFS_IDX     4
#define CTL_FREQ_IDX     5

#define CONTROL_POS_X 96
#define CONTROL_POS_Y 2

#define CTL_AUX_MODE_POS_X 0
#define CTL_AUX_MODE_POS_Y 28

#define CTL_RANGE_POS_X  9
#define CTL_RANGE_POS_Y  28

#define CTL_MODE_POS_X   18
#define CTL_MODE_POS_Y   25

#define CTL_TEST_VOLT_POS_X 0
#define CTL_TEST_VOLT_POS_Y 14

#define CTL_OFFSET_MODE_POS_X 22
#define CTL_OFFSET_MODE_POS_Y 14

#define CTL_FREQ_POS_X   0
#define CTL_FREQ_POS_Y   0

// Control display:
// 0 - D/Q/R annunciator
// 1 - range, A, 1, 2, 3, 4, 5, 6, 7
// 2 - Mode - para/series/C/L
// 3 - Test voltage 1.0V, 0.1V
// 4 - Offset mode
// 5 - Frequency
struct {
    struct glyph_s glyphs[CONTROL_GLYPHS_COUNT];
    uint8_t selection; // 0xF - not selected
} control_display = {
    {
        {.pos_x = CTL_AUX_MODE_POS_X, .pos_y = CTL_AUX_MODE_POS_Y, .glyph_bmp = &control_block_font[CONTROL_R]},
        {.pos_x = CTL_RANGE_POS_X, .pos_y = CTL_RANGE_POS_Y, .glyph_bmp = &control_block_font[CONTROL_A]},
        {.pos_x = CTL_MODE_POS_X, .pos_y = CTL_MODE_POS_Y, .glyph_bmp = &control_block_font[CONTROL_CPAR]},
        {.pos_x = CTL_TEST_VOLT_POS_X, .pos_y = CTL_TEST_VOLT_POS_Y, .glyph_bmp = &control_block_font[CONTROL_1P0V]},
        {.pos_x = CTL_OFFSET_MODE_POS_X, .pos_y = CTL_OFFSET_MODE_POS_Y, .glyph_bmp = &control_block_font[CONTROL_SIN_NO_OFFS]},
        {.pos_x = CTL_FREQ_POS_X, .pos_y = CTL_FREQ_POS_Y, .glyph_bmp = &control_block_font[CONTROL_100Hz]},
    },
    .selection = DISP_CMD_CODE_SELECT_NONE >> DISP_CMD_CODE_SELECT_BIT_POS
};
/**
 * @brief Control block glyphs update in display buffer.
 * 
 */
static bool blink_flag = false;
void update_control_block(void)
{
    uint8_t scheme_code = CONTROL_CSER;
    uint8_t freq_code = CONTROL_100Hz;
    uint8_t aux_code = CONTROL_D;
    uint8_t volt_code = CONTROL_1P0V;
    uint8_t offs_code = CONTROL_SIN_NO_OFFS;
    bool is_C = true;

    // Obtain scheme, series parallel, inductance or capacitance
    switch(scheme_mode) {
        case DISP_CMD_CODE_PARALLEL_C_MODE:
            scheme_code = CONTROL_CPAR;
        break;

        case DISP_CMD_CODE_PARALLEL_L_MODE:
            is_C = false;
            scheme_code = CONTROL_LPAR;
        break;

        case DISP_CMD_CODE_SERIES_C_MODE:
            scheme_code = CONTROL_CSER;
        break;

        case DISP_CMD_CODE_SERIES_L_MODE:
            is_C = false;
            scheme_code = CONTROL_LSER;
        break;
    }
    
    if(aux_mode == DISP_CMD_CODE_AUX_R) {
        aux_code = CONTROL_R;
    } else {
        if(is_C)
            aux_code = CONTROL_D;
        else
            aux_code = CONTROL_Q;
    }

    if(voltage_mode == MEAS_CMD_CODE_VOLTAGE_100mV) {
        volt_code = CONTROL_0P1V;
    }

    if(offset_mode == MEAS_CMD_CODE_OFFSET_ON) {
        offs_code = CONTROL_SIN_OFFS;
    }

    control_display.glyphs[CTL_AUX_MODE_IDX].glyph_bmp = &control_block_font[aux_code];
    control_display.glyphs[CTL_SCHEME_IDX].glyph_bmp = &control_block_font[scheme_code];
    control_display.glyphs[CTL_VOLT_IDX].glyph_bmp = &control_block_font[volt_code];
    control_display.glyphs[CTL_OFFS_IDX].glyph_bmp = &control_block_font[offs_code];

    // Frequency code
    switch(freq_mode) {
        case MEAS_CMD_CODE_FREQ100:
            freq_code = CONTROL_100Hz;
        break;

        case MEAS_CMD_CODE_FREQ1k:
            freq_code = CONTROL_1kHz;
        break;

        case MEAS_CMD_CODE_FREQ10k:
            freq_code = CONTROL_10kHz;
        break;
    }

    control_display.glyphs[CTL_FREQ_IDX].glyph_bmp = &control_block_font[freq_code];

    // Ranges
    if(range_mode == MEAS_CMD_CODE_RANGE_AUTO) {
        control_display.glyphs[CTL_RANGE_IDX].glyph_bmp = &control_block_font[CONTROL_A];
    } else {
        control_display.glyphs[CTL_RANGE_IDX].glyph_bmp = \
        &control_block_font[range_mode >> MEAS_CMD_RANGE_BIT_POS];
    }

    // Finally, put them all to the display buffer
    for(size_t i = 0; i < CONTROL_GLYPHS_COUNT; i++) {
        if(i == control_display.selection && blink_flag) {
            // Don't put this glyph
        } else {
            ch1116_put_bmp(ch1116, control_display.glyphs[i].glyph_bmp,
                                control_display.glyphs[i].pos_x + CONTROL_POS_X,
                                control_display.glyphs[i].pos_y + CONTROL_POS_Y);
        }
    }

    blink_flag = !blink_flag;
}

// Battery display
struct {
    struct glyph_s battery;
    struct glyph_s power_sym;
    uint32_t level_code;
    uint8_t animate_cnt;
} battery_display = {
    .battery.glyph_bmp = &battery_sym[0],
    .battery.pos_x = 121,
    .battery.pos_y = 53,
    .power_sym.glyph_bmp = &charge_sym,
    .power_sym.pos_x = 56,
    .power_sym.pos_y = 23,
    .level_code = PWR_MGR_TOPIC_BATTERY_0,
    .animate_cnt = 0
};

static void update_battery(void)
{
    switch (battery_display.level_code)
    {
        case PWR_MGR_TOPIC_BATTERY_0:
            battery_display.battery.glyph_bmp = &battery_sym[0];
            break;

        case PWR_MGR_TOPIC_BATTERY_30:
            battery_display.battery.glyph_bmp = &battery_sym[1];
            break;

        case PWR_MGR_TOPIC_BATTERY_60:
            battery_display.battery.glyph_bmp = &battery_sym[2];
            break;

        case PWR_MGR_TOPIC_BATTERY_CHARGED:
            ch1116_put_bmp(ch1116, battery_display.power_sym.glyph_bmp, battery_display.power_sym.pos_x, battery_display.power_sym.pos_y);
        case PWR_MGR_TOPIC_BATTERY_100:
            battery_display.battery.glyph_bmp = &battery_sym[3];
            break;

        case PWR_MGR_TOPIC_BATTERY_CHARGING:
                battery_display.battery.glyph_bmp = &battery_sym[battery_display.animate_cnt];
                
                if(++battery_display.animate_cnt == BATTERY_STATES_CNT) 
                    battery_display.animate_cnt = 0;

                ch1116_put_bmp(ch1116, battery_display.power_sym.glyph_bmp, battery_display.power_sym.pos_x, battery_display.power_sym.pos_y);
            break;

        default:
            battery_display.battery.glyph_bmp = &battery_sym[0];
            break;
    }
    ch1116_put_bmp(ch1116, battery_display.battery.glyph_bmp, battery_display.battery.pos_x, battery_display.battery.pos_y);
}

static void on_data_cb(struct topic_message_s *msg)
{
    xQueueSendToBack(measurement_result_queue, msg->p_data, 0);
}

static void on_meas_cmd_cb(struct topic_message_s *msg)
{
    xQueueSendToBack(measurement_cmd_queue, msg->p_data, 0);
}

static void on_cmd_cb(struct topic_message_s *msg)
{
    xQueueSendToBack(cmd_queue, msg->p_data, 0);
}

static void on_pwr_cb(struct topic_message_s *msg)
{
    xQueueSendToBack(pwr_queue, msg->p_data, 0);
}

static void process_cmd(void)
{
    struct display_cmd_topic_s cmd;

    if (xQueueReceive(cmd_queue, &cmd, 0) == pdPASS) {
        switch (cmd.data.cmd_code) {
            case DISP_CMD_CODE_CAL_MENU_OPEN:
            case DISP_CMD_CODE_CAL_MENU_CLOSED:
            case DISP_CMD_CODE_CAL_MENU_BACK:
                calibration_menu_visible = true;
                calibration_progress_visible = false;
                calibration_menu_choice =
                    cmd.data.cmd_code - DISP_CMD_CODE_CAL_MENU_OPEN;
                break;

            case DISP_CMD_CODE_CAL_PROGRESS:
                calibration_menu_visible = true;
                calibration_progress_visible = true;
                calibration_waiting_for_start = true;
                break;

            case DISP_CMD_CODE_CAL_CLOSE:
                calibration_menu_visible = false;
                calibration_progress_visible = false;
                break;

            case DISP_CMD_CODE_PARALLEL_C_MODE:
            case DISP_CMD_CODE_PARALLEL_L_MODE:
            case DISP_CMD_CODE_SERIES_C_MODE:
            case DISP_CMD_CODE_SERIES_L_MODE:
                scheme_mode = cmd.data.cmd_code;
                break;

            case DISP_CMD_CODE_AUX_DQ:
            case DISP_CMD_CODE_AUX_R:
                aux_mode = cmd.data.cmd_code;;
                break;

            case DISP_CMD_CODE_SELECT_DQR:
            case DISP_CMD_CODE_SELECT_FREQ:
            case DISP_CMD_CODE_SELECT_OFFSET:
            case DISP_CMD_CODE_SELECT_RANGE:
            case DISP_CMD_CODE_SELECT_SCHEME:
            case DISP_CMD_CODE_SELECT_VOLTAGE:
                control_display.selection = (cmd.data.cmd_code >> DISP_CMD_CODE_SELECT_BIT_POS) - 1;
                break;

            case DISP_CMD_CODE_SELECT_NONE:
                control_display.selection = DISP_CMD_CODE_SELECT_NONE >> DISP_CMD_CODE_SELECT_BIT_POS;
            break;
            
            default:
                break;
        }
    }
}

void process_meas_cmd(void)
{
    if(xQueueReceive(measurement_cmd_queue, &meas_cmd, 0) == pdPASS) {
        switch(meas_cmd.data.cmd_code) {
            case MEAS_CMD_CODE_FREQ100:
            case MEAS_CMD_CODE_FREQ10k:
            case MEAS_CMD_CODE_FREQ1k:
                freq_mode = meas_cmd.data.cmd_code;
            break;

            case MEAS_CMD_CODE_RANGE_1:
            case MEAS_CMD_CODE_RANGE_2:
            case MEAS_CMD_CODE_RANGE_3:
            case MEAS_CMD_CODE_RANGE_4:
            case MEAS_CMD_CODE_RANGE_5:
            case MEAS_CMD_CODE_RANGE_6:
            case MEAS_CMD_CODE_RANGE_7:
            case MEAS_CMD_CODE_RANGE_AUTO:
                range_mode = meas_cmd.data.cmd_code;
            break;

            case MEAS_CMD_CODE_VOLTAGE_100mV:
            case MEAS_CMD_CODE_VOLTAGE_1V:
                voltage_mode = meas_cmd.data.cmd_code;
            break;

            case MEAS_CMD_CODE_OFFSET_ON:
            case MEAS_CMD_CODE_OFFSET_OFF:
                offset_mode = meas_cmd.data.cmd_code;
            break;
        }
    }
}

void process_pwr(void)
{
    struct power_manager_data_topic_s pwr;
    if(xQueueReceive(pwr_queue, &pwr, 0) == pdPASS) {
        switch (pwr.data.cmd_code)
        {
            case PWR_MGR_TOPIC_BATTERY_0:
            case PWR_MGR_TOPIC_BATTERY_30:
            case PWR_MGR_TOPIC_BATTERY_60:
            case PWR_MGR_TOPIC_BATTERY_100:
            case PWR_MGR_TOPIC_BATTERY_CHARGED:
            case PWR_MGR_TOPIC_BATTERY_CHARGING:
                battery_display.level_code = pwr.data.cmd_code;
            break;

            default:
                break;
        }
    }
}


#define RESISTANCE_RANGE_MIN 12
#define RESISTANCE_RANGE_MAX 18

#define CAPACITANCE_RANGE_MAX 12
#define CAPACITANCE_RANGE_MIN 0

#define D_FACTOR_RANGE_MIN 12
#define D_FACTOR_RANGE_MAX 15

#define Q_FACTOR_RANGE_MIN 12
#define Q_FACTOR_RANGE_MAX 15

#define INDUCTANCE_RANGE_MAX 14
#define INDUCTANCE_RANGE_MIN 6
static void main_display_handler(void)
{
    float main_disp_val = 0;
    float aux_disp_val = 0;
    float R = 0;
    float DQ = 0;
    uint8_t main_units_letter_idx = LETTER_SPACE;
    uint8_t aux_units_letter_idx = LETTER_SPACE;
    uint8_t main_range_min = CAPACITANCE_RANGE_MIN;
    uint8_t main_range_max = CAPACITANCE_RANGE_MAX;
    uint8_t aux_range_min = RESISTANCE_RANGE_MIN;
    uint8_t aux_range_max = RESISTANCE_RANGE_MAX;
    struct impedance_params *p = &measurement_result.data.imp_params;

    switch (scheme_mode) {
        case DISP_CMD_CODE_PARALLEL_C_MODE:
            main_disp_val = p->Cp;
            R = p->Rp;
            DQ = p->D;

            main_units_letter_idx = LETTER_F;
            main_range_min = CAPACITANCE_RANGE_MIN;
            main_range_max = CAPACITANCE_RANGE_MAX;
        break;

        case DISP_CMD_CODE_PARALLEL_L_MODE:
            main_disp_val = p->Lp;
            R = p->Rp;
            DQ = p->Q;

            main_units_letter_idx = LETTER_H;
            main_range_min = INDUCTANCE_RANGE_MIN;
            main_range_max = INDUCTANCE_RANGE_MAX;
        break;

        case DISP_CMD_CODE_SERIES_C_MODE:
            main_disp_val = p->Cs;
            R = p->Rs;
            DQ = p->D;

            main_units_letter_idx = LETTER_F;
            main_range_min = CAPACITANCE_RANGE_MIN;
            main_range_max = CAPACITANCE_RANGE_MAX;
        break;

        case DISP_CMD_CODE_SERIES_L_MODE:
            main_disp_val = p->Ls;
            R = p->Rs;
            DQ = p->Q;

            main_units_letter_idx = LETTER_H;
            main_range_min = INDUCTANCE_RANGE_MIN;
            main_range_max = INDUCTANCE_RANGE_MAX;
        break;
    }

    if (aux_mode == DISP_CMD_CODE_AUX_DQ) {
        aux_units_letter_idx = LETTER_SPACE;
        aux_range_min = D_FACTOR_RANGE_MIN;
        aux_range_max = D_FACTOR_RANGE_MAX;
        aux_disp_val = DQ;
    } else {
        aux_units_letter_idx = LETTER_OMEGA;
        aux_range_min = RESISTANCE_RANGE_MIN;
        aux_range_max = RESISTANCE_RANGE_MAX;
        aux_disp_val = R;
    }

    value_to_display(&main_value_display, main_disp_val, main_units_letter_idx, main_range_min, main_range_max);
    value_to_display(&aux_value_display, aux_disp_val, aux_units_letter_idx, aux_range_min, aux_range_max);

    ch1116_clear_screen(ch1116, 0x00);
    update_value_display(&main_value_display);
    update_value_display(&aux_value_display);
    update_control_block();
    update_battery();
    ch1116_refresh_gram(ch1116);
}

static void battery_charge_display_handler()
{
    ch1116_clear_screen(ch1116, 0x00);
    update_battery();
    ch1116_refresh_gram(ch1116);
}

static void calibration_display_handler(void)
{
    char line[32];

    ch1116_clear_screen(ch1116, 0);

    if (!calibration_progress_visible) {
        ch1116_draw_string(ch1116, 20, 0, "CALIBRATION", 12, 1);
        static const char* choices[] = {"Open circuit", "Closed circuit",
                                        "Back"};
        for (unsigned i = 0; i < 3; i++) {
            snprintf(line, sizeof(line), "%c %s",
                     i == calibration_menu_choice ? '>' : ' ', choices[i]);
            ch1116_draw_string(ch1116, 0, 12 + 12 * i, line, 12, 1);
        }
        ch1116_draw_string(ch1116, 0, 52, "Push:select Hold:exit", 12, 1);
    } else {
        const struct calibration_status_s* status =
            &measurement_result.data.calibration;
        if (status->state >= CALIBRATION_CHECKING &&
            status->state <= CALIBRATION_SAVING) {
            calibration_waiting_for_start = false;
        }
        static const uint32_t frequencies[] = {100, 1000, 10000};
        uint32_t frequency =
            status->frequency_index < CALIBRATION_FREQUENCY_COUNT
                ? frequencies[status->frequency_index]
                : 0;
        snprintf(line, sizeof(line), "%s %luHz 1.0V",
                 calibration_menu_choice == 0 ? "OPEN" : "CLOSED",
                 (unsigned long)frequency);
        ch1116_draw_string(ch1116, 0, 0, line, 12, 1);

        static const char* states[] = {
            "Starting...",        "Checking connection", "Settling...",
            "Measuring...",       "Saving to flash...",  "Saved 3 frequencies",
            "Connection invalid", "Flash save failed",   "Cancelled"};
        unsigned state =
            calibration_waiting_for_start ? CALIBRATION_IDLE : status->state;
        if (state > CALIBRATION_CANCELLED) {
            state = CALIBRATION_IDLE;
        }
        ch1116_draw_string(ch1116, 0, 12, states[state], 12, 1);
        snprintf(line, sizeof(line), "U:%.0f I:%.0f",
                 (double)status->voltage_codes, (double)status->current_codes);
        ch1116_draw_string(ch1116, 0, 24, line, 12, 1);
        if (state == CALIBRATION_BAD_CONNECTION) {
            ch1116_draw_string(ch1116, 0, 36,
                               calibration_menu_choice == 0
                                   ? "Need U high, I low"
                                   : "Need I high, U low",
                               12, 1);
        } else {
            snprintf(line, sizeof(line), "Readings: %lu/%u",
                     (unsigned long)status->completed,
                     (unsigned)CALIBRATION_MEASUREMENTS_COUNT);
            ch1116_draw_string(ch1116, 0, 36, line, 12, 1);
        }
        ch1116_draw_string(ch1116, 0, 52,
                           state >= CALIBRATION_DONE ? "Push:menu Hold:exit"
                                                     : "Hold:cancel / exit",
                           12, 1);
    }
    ch1116_refresh_gram(ch1116);
}

static void display_thread_func(void* argument)
{
    ch1116_if.i2c_mem_write = I2C1_mem256_write;

    // Time for display to power up
    vTaskDelay(100);

    topics_subscribe(MEASUREMENT_TOPIC_RESULT_NAME, &data_topic, on_data_cb);
    topics_subscribe(MEASUREMENT_TOPIC_CMD_NAME, &meas_cmd_topic, on_meas_cmd_cb);
    topics_subscribe(DISP_CMD_TOPIC_NAME, &cmd_topic, on_cmd_cb);
    topics_subscribe(PWR_MGR_TOPIC_NAME, &pwr_topic, on_pwr_cb);

    ch1116 = ch1116_create(&ch1116_if, CH1116_I2C_ADDRESS);

    ch1116_clear_screen(ch1116, 0x00);
    ch1116_put_bmp(ch1116, &logo_sym, 0, 0);
    ch1116_refresh_gram(ch1116);

    //Display logo for some time
    vTaskDelay(100);

    ch1116_clear_screen(ch1116, 0x00);
    ch1116_refresh_gram(ch1116);

    while(1) {
        xQueueReceive(measurement_result_queue, &measurement_result.data, 0);
        process_meas_cmd();
        process_cmd();
        process_pwr();

        if(battery_display.level_code == PWR_MGR_TOPIC_BATTERY_CHARGED ||
           battery_display.level_code == PWR_MGR_TOPIC_BATTERY_CHARGING) {
            battery_charge_display_handler();
        } else {
            main_display_handler();
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

int display_thread_create(void)
{
    int ret = 0;

    measurement_result_queue = xQueueCreate(MEASUREMENT_RESULT_QUEUE_SIZE, MEASUREMENT_TOPIC_RESULT_SIZE);
    measurement_cmd_queue = xQueueCreate(MEASUREMENT_CMD_QUEUE_SIZE, MEASUREMENT_TOPIC_CMD_SIZE);
    cmd_queue = xQueueCreate(CMD_QUEUE_SIZE, DISP_TOPIC_CMD_SIZE);
    pwr_queue = xQueueCreate(PWR_QUEUE_SIZE, PWR_MGR_TOPIC_SIZE);

    if(measurement_result_queue == NULL ||
       cmd_queue == NULL ||
       pwr_queue == NULL ||
       measurement_cmd_queue == NULL) {
        ret = -1;
        goto exit;
    }

    display_task_handle = xTaskCreateStatic(display_thread_func, "DISPL", configMINIMAL_STACK_SIZE * 4, NULL, 1, \
                      display_task_stack, &display_task_h);

    if(display_task_handle == NULL) {
        ret = -1;
        goto exit;
    }

exit:
    return ret;
}
