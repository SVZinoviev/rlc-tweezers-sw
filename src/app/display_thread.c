#include "display_thread.h"
#include "display_fonts.h"
#include "display_thread_topics.h"

#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"

#include "program-modules/ipc/topics.h"

#include "i2c.h"
#include "ic-drivers/ch1116/ch1116.h"

#include <string.h>
#include <math.h>

// Thread
static void display_thread_func(void *argument);
static TaskHandle_t display_task_handle = NULL;
static StaticTask_t display_task_h;
static StackType_t display_task_stack[ configMINIMAL_STACK_SIZE * 4 ];
///

// OLED driver
static ch1116_handle_t ch1116;
static struct ch1116_interface_s ch1116_if;
///

// Data topic
static struct topic_subs_s data_topic;
static void on_data_cb(struct topic_message_s *msg);
static struct measurement_result_topic_s measurement_result;
static QueueHandle_t measurement_result_queue = NULL;
#define MEASUREMENT_RESULT_QUEUE_SIZE 1

// Cmd topic
static struct topic_subs_s cmd_topic;
static void on_cmd_cb(struct  topic_message_s *msg);
static QueueHandle_t cmd_queue = NULL;
#define CMD_QUEUE_SIZE 1

static uint32_t reactance_mode = DISP_CMD_CODE_CAPACITANCE;
static bool is_series_mode = true;

// Formatter
struct range_s {
    float from;
    float to;
    float multiplier;
    uint8_t dot_pos;
    uint8_t range_letter;
};

#define NO_DOT 255
static const struct range_s ranges[] = {
    {.from = 0,          .to = 99.99E-12F, .multiplier = 1E14F, .dot_pos = 1,       .range_letter = LETTER_PICO}, // pico
    {.from = 99.99E-12F, .to = 999.9E-12F, .multiplier = 1E13F, .dot_pos = 2,       .range_letter = LETTER_PICO}, // pico
    {.from = 999.9E-12F, .to = 9.999E-9F,  .multiplier = 1E12F, .dot_pos = 0,       .range_letter = LETTER_NANO}, // nano
    {.from = 9.999E-9F,  .to = 99.99E-9F,  .multiplier = 1E11F, .dot_pos = 1,       .range_letter = LETTER_NANO}, // nano
    {.from = 99.99E-9F,  .to = 999.9E-9F,  .multiplier = 1E10F, .dot_pos = 2,       .range_letter = LETTER_NANO}, // nano
    {.from = 999.9E-9F,  .to = 9.999E-6F,  .multiplier = 1E9F,  .dot_pos = 0,       .range_letter = LETTER_MICRO}, // micro
    {.from = 9.999E-6F,  .to = 99.99E-6F,  .multiplier = 1E8F,  .dot_pos = 1,       .range_letter = LETTER_MICRO}, // micro
    {.from = 99.99E-6F,  .to = 999.9E-6F,  .multiplier = 1E7F,  .dot_pos = 2,       .range_letter = LETTER_MICRO}, // micro
    {.from = 999.9E-6F,  .to = 9999E-6F,   .multiplier = 1E6F,  .dot_pos = NO_DOT,  .range_letter = LETTER_MICRO}, // micro
    {.from = 9999E-6F,   .to = 9.999E-3F,  .multiplier = 1E6F,  .dot_pos = 0,       .range_letter = LETTER_MILLI}, // milli
    {.from = 9.999E-3F,  .to = 99.99E-3F,  .multiplier = 1E5F,  .dot_pos = 1,       .range_letter = LETTER_MILLI}, // milli
    {.from = 99.99E-3F,  .to = 999.9E-3F,  .multiplier = 1E4F,  .dot_pos = 2,       .range_letter = LETTER_MILLI}, // milli
    {.from = 999.9E-3F,  .to = 9999E-3F,   .multiplier = 1E3F,  .dot_pos = NO_DOT,  .range_letter = LETTER_MILLI}, // milli
    {.from = 9999E-3F,   .to = 99.99F,     .multiplier = 1E2F,  .dot_pos = 1,       .range_letter = LETTER_SPACE},  // ones
    {.from = 99.99F,     .to = 999.9F,     .multiplier = 1E1F,  .dot_pos = 2,       .range_letter = LETTER_SPACE},  // ones
    {.from = 999.9F,     .to = 9999.0F,    .multiplier = 1.0F,  .dot_pos = NO_DOT,  .range_letter = LETTER_SPACE},  // ones 
    {.from = 9999.0F,    .to = 99.99E3F,   .multiplier = 1E-1F, .dot_pos = 1,       .range_letter = LETTER_KILO}, // kilos
    {.from = 99.99E3F,   .to = 999.9E3F,   .multiplier = 1E-2F, .dot_pos = 2,       .range_letter = LETTER_KILO}, // kilos
    {.from = 999.9E3F,   .to = 9999E3F,    .multiplier = 1E-3F, .dot_pos = 0,       .range_letter = LETTER_MEGA}, // Mega
};  

// Main and aux display structure type
struct value_display_s {
    uint8_t digits[5];
    uint8_t pos_x;
    uint8_t pos_y;
    uint8_t dot_pos;

    uint8_t range_offset_y;
    uint8_t range_offset_x;
    uint8_t range_letter;
    uint8_t units_letter;

    struct bmp_s *font;
};

// Both value displays
// Main
struct value_display_s main_value_display = {
    .pos_x = 0,
    .pos_y = 32,
    .font = main_disp_font
};

// Aux
struct value_display_s aux_value_display = {
    .pos_x = 4,
    .pos_y = 4,
    .font = aux_disp_font
};

// Glyph type
struct glyph_s {
    struct bmp_s glyph_bmp;
    uint8_t pos_x;
    uint8_t pos_y;
};

// Settings display:
// 0 - D/Q/R annunciator
// 1 - range, A, 1, 2, 3, 4, 5, 6, 7
// 2 - Mode - para/series/C/L
// 3 - Test voltage 1.0V, 0.1V
// 4 - Offset mode
// 5 - Frequency
struct {
    struct glyph_s glyphs[6];
    uint8_t selection; // 0 - not selected
} settings_display;

// Battery display
struct {
    struct glyph_s battery;
    uint8_t level;
} battery_display;

static void value_to_display(struct value_display_s *value_struct, float val, uint8_t units_letter)
{
    const struct range_s *range;
    float abs_val = fabs(val);
    int int_val;
    int i;

    value_struct->units_letter = units_letter;

    for(i = 0; i < sizeof(ranges)/sizeof(struct range_s); i++) {
        range = &ranges[i];

        if(abs_val > range->from && abs_val <= range->to) {
            val *= range->multiplier;
            value_struct->dot_pos = range->dot_pos;
            value_struct->range_letter = range->range_letter;
            int_val = (int)fabs(val);

            if(val < 0) {
                value_struct->digits[0] = LETTER_MINUS;
            } else {
                value_struct->digits[0] = LETTER_SPACE;
            }

            for(int i = 0; i < 4; i++) {
                value_struct->digits[4 - i] = int_val % 10;
                int_val /= 10;
            }

            break;
        }
    }

    if( i == sizeof(ranges)/sizeof(struct range_s) ) {
        // Overload
        value_struct->dot_pos = NO_DOT;
        value_struct->range_letter = LETTER_MEGA;
        value_struct->digits[0] = LETTER_SPACE;
        value_struct->digits[1] = LETTER_O;
        value_struct->digits[2] = LETTER_V;
        value_struct->digits[3] = LETTER_E;
        value_struct->digits[4] = LETTER_R;
    }
}

#define DIGITS_INTERVAL (font[LETTER_DOT].px_width + 2)
void update_value_display(struct value_display_s *disp)
{
    uint8_t digit;
    uint8_t x_offset = 0;
    struct bmp_s *bmp;
    struct bmp_s *font = disp->font;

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
        ch1116_put_bmp(ch1116, bmp, disp->pos_x + x_offset + disp->range_offset_x, disp->pos_y + disp->range_offset_y);
    }

    x_offset += font[LETTER_MILLI].px_width;

    // Place units letter
    if(disp->units_letter != LETTER_SPACE) {
        bmp = &font[disp->units_letter];
        ch1116_put_bmp(ch1116, bmp, disp->pos_x + x_offset + disp->range_offset_x, disp->pos_y + disp->range_offset_y);
    }
}

static void display_capacitance(bool is_series)
{
    float C, R, D;

    D = measurement_result.data.imp_params.D;

    if(is_series) {
        C = measurement_result.data.imp_params.Cs;
        R = measurement_result.data.imp_params.Rs;
    } else {
        C = measurement_result.data.imp_params.Cp;
        R = measurement_result.data.imp_params.Rp;
    }

    value_to_display(&main_value_display, C, LETTER_F);
    value_to_display(&aux_value_display, R, LETTER_OMEGA);
}

static void display_inductance(bool is_series)
{
    float L, R, Q;

    Q = measurement_result.data.imp_params.Q;

    if(is_series) {
        L = measurement_result.data.imp_params.Ls;
        R = measurement_result.data.imp_params.Rs;
    } else {
        L = measurement_result.data.imp_params.Lp;
        R = measurement_result.data.imp_params.Rp;
    }

    value_to_display(&main_value_display, L, LETTER_F);
    value_to_display(&aux_value_display, R, LETTER_OMEGA);
}

static void display_resistance(bool is_series)
{
    float R, Q;
    char prefix;

    if(is_series) {
        R = measurement_result.data.imp_params.Rs;
    } else {
        R = measurement_result.data.imp_params.Rp;
    }

    Q = measurement_result.data.imp_params.Q;

    value_to_display(&main_value_display, R, LETTER_OMEGA);
    value_to_display(&aux_value_display, Q, LETTER_SPACE);
}

static void on_data_cb(struct topic_message_s *msg)
{
    xQueueSendToBack(measurement_result_queue, msg->p_data, 0);
}

static void on_cmd_cb(struct topic_message_s *msg)
{
    xQueueSendToBack(cmd_queue, msg->p_data, 0);
}

static void process_cmd(void)
{
    struct display_cmd_topic_s cmd;

    if(xQueueReceive(cmd_queue, &cmd, 0) == pdPASS) {
        switch (cmd.data.cmd_code)
        {
        case DISP_CMD_CODE_CAPACITANCE:
        case DISP_CMD_CODE_INDUCTANCE:
        case DISP_CMD_CODE_RESISTANCE:
            reactance_mode = cmd.data.cmd_code;
            break;
        
        case DISP_CMD_CODE_PARALLEL_MODE:
            {
                is_series_mode = false;
                ch1116_clear_screen(ch1116, 0x00);
            }
            break;

        case DISP_CMD_CODE_SERIES_MODE:
            {
                is_series_mode = true;
                ch1116_clear_screen(ch1116, 0x00);
            }
            break;

        default:
            break;
        }
    }
}

static float val = 0.1E-12;
static float aux_val = 5678E-4;
static void display_thread_func(void *argument)
{
    ch1116_if.i2c_mem_write = I2C1_mem256_write;

    // Time for display to power up
    vTaskDelay(100);

    topics_subscribe(MEASUREMENT_TOPIC_RESULT_NAME, &data_topic, on_data_cb);
    topics_subscribe(DISP_CMD_TOPIC_NAME, &cmd_topic, on_cmd_cb);

    ch1116 = ch1116_create(&ch1116_if, CH1116_I2C_ADDRESS << 1);

    ch1116_clear_screen(ch1116, 0x00);
    //ch1116_put_bmp(ch1116, &logo_sym, 0, 0);
    //ch1116_refresh_gram(ch1116);

    // Display logo for some time
    //vTaskDelay(100);

    ch1116_clear_screen(ch1116, 0x00);
    ch1116_refresh_gram(ch1116);

    while(1) {
        xQueueReceive(measurement_result_queue, &measurement_result.data, portMAX_DELAY);

        process_cmd();

        if(reactance_mode == DISP_CMD_CODE_CAPACITANCE) {
            display_capacitance(is_series_mode);
        } else if(reactance_mode == DISP_CMD_CODE_INDUCTANCE) {
            display_inductance(is_series_mode);
        } else if(reactance_mode == DISP_CMD_CODE_RESISTANCE) {
            display_resistance(is_series_mode);
        }

        ch1116_clear_screen(ch1116, 0x00);
        update_value_display(&main_value_display);
        update_value_display(&aux_value_display);
        ch1116_refresh_gram(ch1116);

        //vTaskDelay(100);
    }
}

int display_thread_create(void)
{
    int ret = 0;

    measurement_result_queue = xQueueCreate(MEASUREMENT_RESULT_QUEUE_SIZE, MEASUREMENT_TOPIC_RESULT_SIZE);
    cmd_queue = xQueueCreate(CMD_QUEUE_SIZE, DISP_TOPIC_CMD_SIZE);

    if(measurement_result_queue == NULL || cmd_queue == NULL) {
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

