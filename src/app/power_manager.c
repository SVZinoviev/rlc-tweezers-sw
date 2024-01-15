#include "power_manager.h"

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
static void power_manager_thread_func(void* argument)
{
    while(true) {
        GPIO_battery_measurement_enable(true);
        vTaskDelay(1);
        ADC1_get_value(0, &adc_value);
        GPIO_battery_measurement_enable(false);
        vTaskDelay(10);
    }
}