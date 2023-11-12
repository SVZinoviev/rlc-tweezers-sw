#include "display_thread.h"

#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"

#include "program-modules/ipc/topics.h"

#include "i2c.h"
#include "ic-drivers/ch1116/ch1116.h"

#include <string.h>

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
    char str[20];

    vTaskDelay(100);

    topics_subscribe(MEASUREMENT_TOPIC_RESULT_NAME, &topic, on_data_cb);

    ch1116 = ch1116_create(&ch1116_if, CH1116_I2C_ADDRESS << 1);

    ch1116_clear_screen(ch1116, 0x00);

    ch1116_draw_bitmap(ch1116, 0, 0, logo, 128, 64);
    ch1116_refresh_gram(ch1116);

    vTaskDelay(100);

    ch1116_clear_screen(ch1116, 0x00);
    ch1116_refresh_gram(ch1116);

    uint8_t cnt = 0;
    while(1) {
        xQueueReceive(measurement_result_queue, &topic_descr.data, portMAX_DELAY);
        
        snprintf(str, 19, "Cs % 0.3E", topic_descr.data.imp_params.Cs);
        ch1116_draw_string(ch1116, 4, 1, str, 16, 1);
        
        snprintf(str, 19, "Rs % 0.3E", topic_descr.data.imp_params.Rs);
        ch1116_draw_string(ch1116, 4, 16, str, 12, 1);

        snprintf(str, 19, "Ls % 0.3E", topic_descr.data.imp_params.Ls);
        ch1116_draw_string(ch1116, 4, 28, str, 12, 1);

        snprintf(str, 19, "F - %5lu", topic_descr.data.measurement_params.freq);
        ch1116_draw_string(ch1116, 4, 40, str, 12, 1);

        ch1116_refresh_gram(ch1116);
        cnt++;
    }
}

static void on_data_cb(struct topic_message_s *msg)
{
    xQueueSendToBack(measurement_result_queue, msg->p_data, 0);
}