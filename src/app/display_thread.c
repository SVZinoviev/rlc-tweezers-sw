#include "display_thread.h"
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
    const char *fmt_string;
};

static const struct range_s ranges[] = {
    {.from = 0,          .to = 99.99E-12F, .fmt_string = "% 6.2f p%s", .multiplier = 1E12F}, // pico
    {.from = 99.99E-12F, .to = 999.9E-12F, .fmt_string = "% 5.1f p%s", .multiplier = 1E12F}, // pico
    {.from = 999.9E-12F, .to = 9.999E-9F,  .fmt_string = "% 5.3f n%s", .multiplier = 1E9F},  // nano
    {.from = 9.999E-9F,  .to = 99.99E-9F,  .fmt_string = "% 5.2f n%s", .multiplier = 1E9F},  // nano
    {.from = 99.99E-9F,  .to = 999.9E-9F,  .fmt_string = "% 5.1f n%s", .multiplier = 1E9F},  // nano
    {.from = 999.9E-9F,  .to = 9.999E-6F,  .fmt_string = "% 5.3f u%s", .multiplier = 1E6F},  // micro
    {.from = 9.999E-6F,  .to = 99.99E-6F,  .fmt_string = "% 5.2f u%s", .multiplier = 1E6F},  // micro
    {.from = 99.99E-6F,  .to = 999.9E-6F,  .fmt_string = "% 5.1f u%s", .multiplier = 1E6F},  // micro
    {.from = 999.99E-6F, .to = 9999E-6F,   .fmt_string = "% 6.0f u%s", .multiplier = 1E6F}, // micro
    {.from = 9999E-6F,   .to = 9.999E-3F,  .fmt_string = "% 5.3f m%s", .multiplier = 1E3F}, // milli
    {.from = 9.999E-3F,  .to = 99.99E-3F,  .fmt_string = "% 5.2f m%s", .multiplier = 1E3F}, // milli
    {.from = 99.99E-3F,  .to = 999.9E-3F,  .fmt_string = "% 5.1f m%s", .multiplier = 1E3F}, // milli
    {.from = 999.9E-3F,  .to = 9999E-3,    .fmt_string = "% 6.0f m%s", .multiplier = 1E3F}, // milli
    {.from = 9999E-3F,   .to = 99.99F,     .fmt_string = "% 5.2f  %s", .multiplier = 1},    // ones
    {.from = 99.99F,     .to = 999.9F,     .fmt_string = "% 5.1f  %s", .multiplier = 1},    // ones
    {.from = 999.9F,     .to = 9999.0F,    .fmt_string = "% 5.3f k%s", .multiplier = 1E-3}, // kilos
    {.from = 9999.0F,    .to = 99.99E3F,   .fmt_string = "% 5.2f k%s", .multiplier = 1E-3}, // kilos
    {.from = 99.99E3F,   .to = 999.9E3F,   .fmt_string = "% 5.1f k%s", .multiplier = 1E-3}, // kilos
    {.from = 999.9E3F,   .to = 9999E3F,    .fmt_string = "% 5.3f M%s", .multiplier = 1E-6}, // Mega
    {.from = 9999E3F,   .to = 1E99,       .fmt_string = " OVERLOAD ", .multiplier = 0} // Overload case
};

static void process_cmd(void);
static void display_capacitance(bool is_series);
static void display_inductance(bool is_series);
static void display_resistance(bool is_series);
static void value_to_string(char *p_str, size_t len, float val, const char *p_suffix);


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

static void display_thread_func(void *argument)
{
    ch1116_if.i2c_mem_write = I2C1_mem256_write;

    // Time for display to power up
    vTaskDelay(100);

    topics_subscribe(MEASUREMENT_TOPIC_RESULT_NAME, &data_topic, on_data_cb);
    topics_subscribe(DISP_CMD_TOPIC_NAME, &cmd_topic, on_cmd_cb);

    ch1116 = ch1116_create(&ch1116_if, CH1116_I2C_ADDRESS << 1);

    ch1116_clear_screen(ch1116, 0x00);

    ch1116_draw_bitmap(ch1116, 0, 0, logo, 128, 64);
    ch1116_refresh_gram(ch1116);

    // Dsplay logo for some time
    vTaskDelay(100);

    ch1116_clear_screen(ch1116, 0x00);
    ch1116_draw_line(ch1116, 0, 0, 127, 0);
    ch1116_draw_line(ch1116, 0, 0, 0, 63);
    ch1116_draw_line(ch1116, 0, 63, 127, 63);
    ch1116_draw_line(ch1116, 127, 63, 127, 0);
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

        snprintf(str, 19, "F: %5luHz Rng:%d", measurement_result.data.measurement_params.freq, measurement_result.data.measurement_params.range);
        ch1116_draw_string(ch1116, 4, 40, str, 12, 1);

        ch1116_refresh_gram(ch1116);
    }
}

static void display_capacitance(bool is_series)
{
    float C, R, D;
    char prefix;

    D = measurement_result.data.imp_params.D;

    if(is_series) {
        C = measurement_result.data.imp_params.Cs;
        R = measurement_result.data.imp_params.Rs;
        prefix = 's';
    } else {
        C = measurement_result.data.imp_params.Cp;
        R = measurement_result.data.imp_params.Rp;
        prefix = 'p';
    }

    value_to_string(val_str, sizeof(val_str), C, "F");

    snprintf(str, 19, "C%c:%s", prefix, val_str);
    ch1116_draw_string(ch1116, 4, 1, str, 16, 1);

    value_to_string(val_str, sizeof(val_str), R, "Ohm");
    snprintf(str, 19, "R%c:%s", prefix, val_str);
    ch1116_draw_string(ch1116, 4, 16, str, 12, 1);

    memset(val_str, 0, sizeof(val_str));
    value_to_string(val_str, sizeof(val_str), D, "");
    snprintf(str, 19, "D:%s", val_str);
    ch1116_draw_string(ch1116, 4, 28, str, 12, 1);
}

static void display_inductance(bool is_series)
{
    float L, R, Q;
    char prefix;

    Q = measurement_result.data.imp_params.Q;

    if(is_series) {
        L = measurement_result.data.imp_params.Ls;
        R = measurement_result.data.imp_params.Rs;
        prefix = 's';
    } else {
        L = measurement_result.data.imp_params.Lp;
        R = measurement_result.data.imp_params.Rp;
        prefix = 'p';
    }

    value_to_string(val_str, sizeof(val_str), L, "H");

    snprintf(str, 19, "L%c:%s", prefix, val_str);
    ch1116_draw_string(ch1116, 4, 1, str, 16, 1);

    value_to_string(val_str, sizeof(val_str), R, "Ohm");
    snprintf(str, 19, "R%c:%s", prefix, val_str);
    ch1116_draw_string(ch1116, 4, 16, str, 12, 1);

    memset(val_str, 0, sizeof(val_str));
    value_to_string(val_str, sizeof(val_str), Q, "");
    snprintf(str, 19, "Q:%s", val_str);
    ch1116_draw_string(ch1116, 4, 28, str, 12, 1);
}

static void display_resistance(bool is_series)
{
    float R;
    char prefix;

    if(is_series) {
        R = measurement_result.data.imp_params.Rs;
        prefix = 's';
    } else {
        R = measurement_result.data.imp_params.Rp;
        prefix = 'p';
    }

    value_to_string(val_str, sizeof(val_str), R, "Ohm");
    snprintf(str, 19, "R%c:%s", prefix, val_str);
    ch1116_draw_string(ch1116, 4, 1, str, 12, 1);
}

static void value_to_string(char *p_str, size_t len, float val, const char *p_suffix)
{
    struct range_s *range;
    float abs_val = fabs(val);

    for(int i = 0; i < sizeof(ranges)/sizeof(struct range_s); i++){
        range = &ranges[i];

        if(abs_val > range->from && abs_val <= range->to) {
            val *= range->multiplier;
            snprintf(p_str, len, range->fmt_string, val, p_suffix);
            break;
        }
    }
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

static void on_data_cb(struct topic_message_s *msg)
{
    xQueueSendToBack(measurement_result_queue, msg->p_data, 0);
}

static void on_cmd_cb(struct topic_message_s *msg)
{
    xQueueSendToBack(cmd_queue, msg->p_data, 0);
}