#include "display_thread.h"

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

// TOPIC
static struct topic_subs_s topic;
static void on_data_cb(struct topic_message_s *msg);
static struct measurement_result_topic_s topic_descr;
static QueueHandle_t measurement_result_queue = NULL;
#define MEASUREMENT_RESULT_QUEUE_SIZE 1

static void value_to_string(char *p_str, size_t len, float val, const char *p_suffix);

int display_thread_create(void)
{
    int ret = 0;

    measurement_result_queue = xQueueCreate(MEASUREMENT_RESULT_QUEUE_SIZE, MEASUREMENT_TOPIC_RESULT_SIZE);

    if(measurement_result_queue == NULL) {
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
    char str[25];
    char val_str[15];

    vTaskDelay(100);

    topics_subscribe(MEASUREMENT_TOPIC_RESULT_NAME, &topic, on_data_cb);

    ch1116 = ch1116_create(&ch1116_if, CH1116_I2C_ADDRESS << 1);

    ch1116_clear_screen(ch1116, 0x00);

    ch1116_draw_bitmap(ch1116, 0, 0, logo, 128, 64);
    ch1116_refresh_gram(ch1116);

    vTaskDelay(100);

    ch1116_clear_screen(ch1116, 0x00);
    ch1116_draw_line(ch1116, 0, 0, 127, 0);
    ch1116_draw_line(ch1116, 0, 0, 0, 63);
    ch1116_draw_line(ch1116, 0, 63, 127, 63);
    ch1116_draw_line(ch1116, 127, 63, 127, 0);
    ch1116_refresh_gram(ch1116);

    uint8_t cnt = 0;
    while(1) {
        xQueueReceive(measurement_result_queue, &topic_descr.data, portMAX_DELAY);
        
        value_to_string(val_str, sizeof(val_str), topic_descr.data.imp_params.Cs, "F");

        snprintf(str, 19, "Cs:%s", val_str);
        ch1116_draw_string(ch1116, 4, 1, str, 16, 1);
        

        value_to_string(val_str, sizeof(val_str), topic_descr.data.imp_params.Rs, "Ohm");
        snprintf(str, 19, "Rs:%s", val_str);
        ch1116_draw_string(ch1116, 4, 16, str, 12, 1);

        snprintf(str, 19, "Ls % 0.3E", topic_descr.data.imp_params.Ls);
        ch1116_draw_string(ch1116, 4, 28, str, 12, 1);

        snprintf(str, 19, "F - %5lu", topic_descr.data.measurement_params.freq);
        ch1116_draw_string(ch1116, 4, 40, str, 12, 1);

        ch1116_refresh_gram(ch1116);
        cnt++;
    }
}

struct range_s {
    float from;
    float to;
    float multiplier;
    const char *fmt_string;
};

static struct range_s ranges[] = {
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

static void on_data_cb(struct topic_message_s *msg)
{
    xQueueSendToBack(measurement_result_queue, msg->p_data, 0);
}