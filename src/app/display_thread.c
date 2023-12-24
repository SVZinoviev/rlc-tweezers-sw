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

// Formatter and print buffer
static char str[25];
static char val_str[15];

// Formatter
struct range_s {
    float from;
    float to;
    float multiplier;
    uint8_t dot_pos;
    uint8_t range_letter;
};

static const struct range_s ranges[] = {
    {.from = 0,          .to = 99.99E-12F, .multiplier = 1E14F, .dot_pos = 1,    .range_letter = 0}, // pico
    {.from = 99.99E-12F, .to = 999.9E-12F, .multiplier = 1E13F, .dot_pos = 2,    .range_letter = 0}, // pico
    {.from = 999.9E-12F, .to = 9.999E-9F,  .multiplier = 1E12F, .dot_pos = 0,    .range_letter = 1}, // nano
    {.from = 9.999E-9F,  .to = 99.99E-9F,  .multiplier = 1E11F, .dot_pos = 1,    .range_letter = 1}, // nano
    {.from = 99.99E-9F,  .to = 999.9E-9F,  .multiplier = 1E10F, .dot_pos = 2,    .range_letter = 1}, // nano
    {.from = 999.9E-9F,  .to = 9.999E-6F,  .multiplier = 1E9F,  .dot_pos = 0,    .range_letter = 2}, // micro
    {.from = 9.999E-6F,  .to = 99.99E-6F,  .multiplier = 1E8F,  .dot_pos = 1,    .range_letter = 2}, // micro
    {.from = 99.99E-6F,  .to = 999.9E-6F,  .multiplier = 1E7F,  .dot_pos = 2,    .range_letter = 2}, // micro
    {.from = 999.9E-6F,  .to = 9999E-6F,   .multiplier = 1E6F,  .dot_pos = 255,  .range_letter = 2}, // micro
    {.from = 9999E-6F,   .to = 9.999E-3F,  .multiplier = 1E6F,  .dot_pos = 0,    .range_letter = 3}, // milli
    {.from = 9.999E-3F,  .to = 99.99E-3F,  .multiplier = 1E5F,  .dot_pos = 1,    .range_letter = 3}, // milli
    {.from = 99.99E-3F,  .to = 999.9E-3F,  .multiplier = 1E4F,  .dot_pos = 2,    .range_letter = 3}, // milli
    {.from = 999.9E-3F,  .to = 9999E-3F,   .multiplier = 1E3F,  .dot_pos = 255,  .range_letter = 3}, // milli
    {.from = 9999E-3F,   .to = 99.99F,     .multiplier = 1E2F,  .dot_pos = 1,    .range_letter = 255},  // ones
    {.from = 99.99F,     .to = 999.9F,     .multiplier = 1E1F,  .dot_pos = 2,    .range_letter = 255},  // ones
    {.from = 999.9F,     .to = 9999.0F,    .multiplier = 1.0F,  .dot_pos = 255,  .range_letter = 4}, // kilos
    {.from = 9999.0F,    .to = 99.99E3F,   .multiplier = 1E-5F, .dot_pos = 1,    .range_letter = 4}, // kilos
    {.from = 99.99E3F,   .to = 999.9E3F,   .multiplier = 1E-4F, .dot_pos = 2,    .range_letter = 4}, // kilos
    {.from = 999.9E3F,   .to = 9999E3F,    .multiplier = 1E-3F, .dot_pos = 255,  .range_letter = 5}, // Mega
    {.from = 9999E3F,    .to = 1E10F,      .multiplier = 0,     .dot_pos = 255,  .range_letter = 255} // Overload case
};

struct {
    struct bmp_s digits[4];
    uint8_t pos_x;
    uint8_t pos_y;
    uint8_t dot_pos;
    uint8_t range_letter;
} value_display = {.pos_x = 10, .pos_y = 12};

static void value_to_string(float val, const char *p_suffix)
{
    const struct range_s *range;
    float abs_val = fabs(val);
    int int_val;

    for(int i = 0; i < sizeof(ranges)/sizeof(struct range_s); i++) {
        range = &ranges[i];

        if(abs_val > range->from && abs_val <= range->to) {
            val *= range->multiplier;
            value_display.dot_pos = range->dot_pos;
            value_display.range_letter = range->range_letter;
            int_val = (int)val;
            for(int i = 0; i < 4; i++) {
                value_display.digits[3 - i] = large_digits[int_val % 10];
                int_val /= 10;
            }

            break;
        }
    }
}

// static void display_capacitance(bool is_series)
// {
//     float C, R, D;
//     char prefix;

//     D = measurement_result.data.imp_params.D;

//     if(is_series) {
//         C = measurement_result.data.imp_params.Cs;
//         R = measurement_result.data.imp_params.Rs;
//         prefix = 's';
//     } else {
//         C = measurement_result.data.imp_params.Cp;
//         R = measurement_result.data.imp_params.Rp;
//         prefix = 'p';
//     }

//     value_to_string(val_str, sizeof(val_str), C, "F");

//     snprintf(str, 19, "C%c:%s", prefix, val_str);
//     ch1116_draw_string(ch1116, 4, 1, str, 16, 1);

//     value_to_string(val_str, sizeof(val_str), R, "Ohm");
//     snprintf(str, 19, "R%c:%s", prefix, val_str);
//     ch1116_draw_string(ch1116, 4, 16, str, 12, 1);

//     memset(val_str, 0, sizeof(val_str));
//     value_to_string(val_str, sizeof(val_str), D, "");
//     snprintf(str, 19, "D:%s", val_str);
//     ch1116_draw_string(ch1116, 4, 28, str, 12, 1);
// }

// static void display_inductance(bool is_series)
// {
//     float L, R, Q;
//     char prefix;

//     Q = measurement_result.data.imp_params.Q;

//     if(is_series) {
//         L = measurement_result.data.imp_params.Ls;
//         R = measurement_result.data.imp_params.Rs;
//         prefix = 's';
//     } else {
//         L = measurement_result.data.imp_params.Lp;
//         R = measurement_result.data.imp_params.Rp;
//         prefix = 'p';
//     }

//     value_to_string(val_str, sizeof(val_str), L, "H");

//     snprintf(str, 19, "L%c:%s", prefix, val_str);
//     ch1116_draw_string(ch1116, 4, 1, str, 16, 1);

//     value_to_string(val_str, sizeof(val_str), R, "Ohm");
//     snprintf(str, 19, "R%c:%s", prefix, val_str);
//     ch1116_draw_string(ch1116, 4, 16, str, 12, 1);

//     memset(val_str, 0, sizeof(val_str));
//     value_to_string(val_str, sizeof(val_str), Q, "");
//     snprintf(str, 19, "Q:%s", val_str);
//     ch1116_draw_string(ch1116, 4, 28, str, 12, 1);
// }

// static void display_resistance(bool is_series)
// {
//     float R;
//     char prefix;

//     if(is_series) {
//         R = measurement_result.data.imp_params.Rs;
//         prefix = 's';
//     } else {
//         R = measurement_result.data.imp_params.Rp;
//         prefix = 'p';
//     }

//     value_to_string(val_str, sizeof(val_str), R, "Ohm");
//     snprintf(str, 19, "R%c:%s", prefix, val_str);
//     ch1116_draw_string(ch1116, 4, 1, str, 12, 1);
// }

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

    float val = 1234E-9;

    while(1) {
        value_to_string(val, "U");

        ch1116_clear_screen(ch1116, 0);

        for(int i = 0, j = 0; i < 4; i++, j += 18) {
            ch1116_put_bmp(ch1116, &value_display.digits[i], j + value_display.pos_x, value_display.pos_y);
        }

        if(value_display.dot_pos != 255) {
            ch1116_put_bmp(ch1116, &big_numbers_dot_sym, 14 + value_display.pos_x + value_display.dot_pos * 18, value_display.pos_y);
        }

        if(value_display.range_letter != 255) {
            ch1116_put_bmp(ch1116, &large_letters[value_display.range_letter], 18 * 4 + 10, value_display.pos_y);
        }

        ch1116_refresh_gram(ch1116);
        vTaskDelay(5);
        // xQueueReceive(measurement_result_queue, &measurement_result.data, portMAX_DELAY);

        // process_cmd();

        // if(reactance_mode == DISP_CMD_CODE_CAPACITANCE) {
        //     display_capacitance(is_series_mode);
        // } else if(reactance_mode == DISP_CMD_CODE_INDUCTANCE) {
        //     display_inductance(is_series_mode);
        // } else if(reactance_mode == DISP_CMD_CODE_RESISTANCE) {
        //     display_resistance(is_series_mode);
        // }

        // snprintf(str, 19, "F: %5luHz Rng:%d", measurement_result.data.measurement_params.freq, measurement_result.data.measurement_params.range);
        // ch1116_draw_string(ch1116, 4, 40, str, 12, 1);

        // ch1116_refresh_gram(ch1116);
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

