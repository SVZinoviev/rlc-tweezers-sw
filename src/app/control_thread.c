#include "control_thread.h"
#include "ext_interrupts.h"
#include "console.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

// Thread
#define CONTROL_TASK_PRIORITY    1
#define CONTROL_TASK_STACK_SIZE (4 * configMINIMAL_STACK_SIZE)

static void control_thread_func(void* argument);
static TaskHandle_t control_task_handle = NULL;
static StaticTask_t control_task_h;
static StackType_t control_task_stack[CONTROL_TASK_STACK_SIZE];

// Local buttons events queue
#define BUTTONS_QUEUE_SIZE 1
#define BUTTONS_QUEUE_ITEM_SIZE 1
static QueueHandle_t buttons_queue;
enum {
    BUTTON_CW,
    BUTTON_CCW,
    BUTTON_PUSH
};

// Buttons EXTI lines
#define BUTTON_CW_EXTI_LINE     6
#define BUTTON_CCW_EXTI_LINE    3
#define BUTTON_PUSH_EXTI_LINE   4

#define BUTTON_DEBOUNCE_TIME 5

#define LOG(...)       console_logger_message(LOG_LL_INFO, "BUTTONS", __VA_ARGS__)
#define LOG_TEXT(text) console_logger_message(LOG_LL_INFO, "BUTTONS", text)

static void button_cw_callback(void)
{
    uint8_t state = BUTTON_CW;
    xQueueSendToBackFromISR(buttons_queue, &state, 0);
}

static void button_ccw_callback(void)
{
    uint8_t state = BUTTON_CCW;
    xQueueSendToBackFromISR(buttons_queue, &state, 0);
}

static void button_push_callback(void)
{
    uint8_t state = BUTTON_PUSH;
    xQueueSendToBackFromISR(buttons_queue, &state, 0);
}

static void control_thread_func(void *argument)
{
    uint8_t button_code;
    buttons_queue = xQueueCreate(BUTTONS_QUEUE_SIZE, BUTTONS_QUEUE_ITEM_SIZE);

    ext_interrupts_set_cb(BUTTON_CW_EXTI_LINE, button_cw_callback);
    ext_interrupts_set_cb(BUTTON_CCW_EXTI_LINE, button_ccw_callback);
    ext_interrupts_set_cb(BUTTON_PUSH_EXTI_LINE, button_push_callback);
    ext_interrupts_enable(BUTTON_CW_EXTI_LINE);
    ext_interrupts_enable(BUTTON_CCW_EXTI_LINE);
    ext_interrupts_enable(BUTTON_PUSH_EXTI_LINE);

    while(1) {
        if(xQueueReceive(buttons_queue, &button_code, 100)) {
            vTaskDelay(BUTTON_DEBOUNCE_TIME);
            if(GPIO_is_cw_pressed()) {
                LOG("Button CW");
            }

            if(GPIO_is_ccw_pressed()) {
                LOG("Button CCW");
            }
            
            if(GPIO_is_push_pressed()) {
                LOG("Button PUSH");
            }
        }
    }
}

int control_thread_create(void)
{
    int ret = 0;

    control_task_handle = xTaskCreateStatic(control_thread_func, "CTL", CONTROL_TASK_STACK_SIZE, NULL, CONTROL_TASK_PRIORITY,
        control_task_stack, &control_task_h);

    if (control_task_handle == NULL) {
        ret = -1;
    }

    return ret;
}

