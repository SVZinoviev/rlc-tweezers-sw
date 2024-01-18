#include "power_manager.h"
#include "program-modules/ipc/topics.h"

#include "display_thread_topics.h"

#include "adc.h"
#include "gpio.h"

#include "FreeRTOS.h"
#include "task.h"
#include "stdbool.h"

// Thread
#define POWER_MANAGER_TASK_PRIORITY 1
static void power_manager_thread_func(void* argument);
static TaskHandle_t power_manager_task_handle = NULL;
static StaticTask_t power_manager_task_h;
#define POWER_MANAGER_STACK_SIZE (configMINIMAL_STACK_SIZE)
static StackType_t power_manager_task_stack[POWER_MANAGER_STACK_SIZE];

int power_manager_init(void)
{
    int ret = 0;

    ADC1_init();

    power_manager_task_handle = xTaskCreateStatic(power_manager_thread_func, "PWRMGR", POWER_MANAGER_STACK_SIZE, NULL, POWER_MANAGER_TASK_PRIORITY,
        power_manager_task_stack, &power_manager_task_h);

    if (power_manager_task_handle == NULL) {
        ret = -1;
    }

    return ret;
}

static uint32_t adc_value;
static struct topic_message_s power_mngr_message;
struct display_cmd_topic_s power_mngr_message_data;
#define ADC_REF_mV 3100
#define ADC_DIV 2
#define BATTERY_mV_0   3250
#define BATTERY_mV_30  3600
#define BATTERY_mV_60  3750
#define BATTERY_mV_100 4000

static void power_manager_thread_func(void* argument)
{
    power_mngr_message.len = DISP_TOPIC_CMD_SIZE;
    power_mngr_message.p_data = (void *)&power_mngr_message_data;

    while(true) {
        GPIO_battery_measurement_enable(true);
        vTaskDelay(1);
        ADC1_get_value(0, &adc_value);
        GPIO_battery_measurement_enable(false);
        vTaskDelay(100);

        adc_value = ADC_DIV * ((adc_value * ADC_REF_mV) / 4096);

        power_mngr_message_data.data.cmd_code = 0;

        if(GPIO_is_usb_on_power_state()) {
            if(GPIO_is_charging_state()) {
                power_mngr_message_data.data.cmd_code = DISP_CMD_CODE_BATTERY_CHARGING;
            } else {
                power_mngr_message_data.data.cmd_code = DISP_CMD_CODE_BATTERY_CHARGED;
            }
        } else {
            if(adc_value > BATTERY_mV_100) {
                power_mngr_message_data.data.cmd_code = DISP_CMD_CODE_BATTERY_100;
            } if(adc_value <= BATTERY_mV_100 && adc_value > BATTERY_mV_60) {
                power_mngr_message_data.data.cmd_code = DISP_CMD_CODE_BATTERY_60;
            } if(adc_value <= BATTERY_mV_60 && adc_value > BATTERY_mV_30) {
                power_mngr_message_data.data.cmd_code = DISP_CMD_CODE_BATTERY_30;
            } if(adc_value <= BATTERY_mV_0) {
                power_mngr_message_data.data.cmd_code = DISP_CMD_CODE_BATTERY_0;
            }
        }

        topics_publish(DISP_CMD_TOPIC_NAME, &power_mngr_message);
    }
}