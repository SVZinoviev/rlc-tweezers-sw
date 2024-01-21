#include "power_manager.h"
#include "program-modules/ipc/topics.h"

#include "power_manager_thread_topics.h"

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
static struct power_manager_data_topic_s power_mngr_message_data;
#define ADC_REF_mV 3100
#define ADC_DIV 2
#define BATTERY_mV_0   3250
#define BATTERY_mV_30  3600
#define BATTERY_mV_60  3750
#define BATTERY_mV_100 4500
#define BATTERY_RANGE_HYST_mV 10
#define BATTERY_RANGES_COUNT (sizeof(battery_ranges)/sizeof(uint32_t))

struct battery_range_s {
    uint32_t begin_mV;
    uint32_t end_mV;
    uint32_t charge_state_code;
};

static const struct battery_range_s battery_ranges[] = {
    {.begin_mV = 0,             .end_mV = BATTERY_mV_0,   .charge_state_code = PWR_MGR_TOPIC_BATTERY_0},
    {.begin_mV = BATTERY_mV_0,  .end_mV = BATTERY_mV_30,  .charge_state_code = PWR_MGR_TOPIC_BATTERY_30},
    {.begin_mV = BATTERY_mV_30, .end_mV = BATTERY_mV_60,  .charge_state_code = PWR_MGR_TOPIC_BATTERY_60},
    {.begin_mV = BATTERY_mV_60, .end_mV = BATTERY_mV_100, .charge_state_code = PWR_MGR_TOPIC_BATTERY_100}
};
static uint8_t battery_range_idx = 0;

static void power_manager_thread_func(void* argument)
{
    power_mngr_message.len = PWR_MGR_TOPIC_SIZE;
    power_mngr_message.p_data = (void *)&power_mngr_message_data;

    while(true) {
        GPIO_battery_measurement_enable(true);
        vTaskDelay(1);
        ADC1_get_value(0, &adc_value);
        GPIO_battery_measurement_enable(false);
        vTaskDelay(100);

        adc_value = ADC_DIV * ((adc_value * ADC_REF_mV) / 4096);

        power_mngr_message_data.data.cmd_code = PWR_MGR_TOPIC_BATTERY_100;

        if(GPIO_is_usb_on_power_state()) {
            if(GPIO_is_charging_state()) {
                power_mngr_message_data.data.cmd_code = PWR_MGR_TOPIC_BATTERY_CHARGING;
            } else {
                power_mngr_message_data.data.cmd_code = PWR_MGR_TOPIC_BATTERY_CHARGED;
            }
        } else {
            for(uint8_t i = 0; i < BATTERY_RANGES_COUNT; i++) {
                if( adc_value > (battery_ranges[battery_range_idx].end_mV + BATTERY_RANGE_HYST_mV ) &&
                    battery_range_idx != (BATTERY_RANGES_COUNT - 1)) {
                    battery_range_idx++;
                } else if( adc_value < battery_ranges[battery_range_idx].begin_mV &&
                           battery_range_idx != 0) {
                    battery_range_idx--;
                }
            }

            power_mngr_message_data.data.cmd_code = battery_ranges[battery_range_idx].charge_state_code;
        }

        topics_publish(PWR_MGR_TOPIC_NAME, &power_mngr_message);
    }
}