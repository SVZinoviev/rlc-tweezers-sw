#include "stm32g4xx_hal.h"
#include "system_clock.h"
#include "dac.h"
#include "dma.h"
#include "spi.h"
#include "gpio.h"
#include "ext_interrupts.h"
#include "uart.h"
#include "i2c.h"
#include "free-rtos/FreeRTOS-Kernel/include/FreeRTOS.h"
#include "free-rtos/FreeRTOS-Kernel/include/task.h"
#include "console.h"
#include "measurement_thread.h"
#include "display_thread.h"
#include "power_manager.h"
#include "control_thread.h"

#include "program-modules/ipc/topics.h"
#include "measurement_thread_topics.h"
#include "display_thread_topics.h"
#include "power_manager_thread_topics.h"

static struct topic_s meas_topic;
static struct topic_s meas_cmd_topic;
static struct topic_s display_cmd_topic;
static struct topic_s power_manager_data_topic;

int main(void)
{
    HAL_Init();

    system_clock_init();

    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();
    HAL_PWREx_DisableUCPDDeadBattery();

    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
    HAL_NVIC_SetPriority(PendSV_IRQn, 15, 0);

    GPIO_init();

    DMA_Init();
    DAC1_Init();

    SPI2_init();
    SPI3_init();

    USART1_init();

    I2C1_init();

    power_manager_init();

    ext_interrupts_init();

    // Init topics IPC
    topics_init();

    // Console
    console_init();

    // Init threads topics
    topics_register(MEASUREMENT_TOPIC_RESULT_NAME, &meas_topic);
    topics_register(MEASUREMENT_TOPIC_CMD_NAME, &meas_cmd_topic);
    topics_register(DISP_CMD_TOPIC_NAME, &display_cmd_topic);
    topics_register(PWR_MGR_TOPIC_NAME, &power_manager_data_topic);

    //Init threads
    measurement_thread_create();
    display_thread_create();
    control_thread_create();

    vTaskStartScheduler();

    while(1);

    return 0;
}


/* External Idle and Timer task static memory allocation functions */
extern void vApplicationGetIdleTaskMemory  (StaticTask_t **ppxIdleTaskTCBBuffer,  StackType_t **ppxIdleTaskStackBuffer,  uint32_t *pulIdleTaskStackSize);
extern void vApplicationGetTimerTaskMemory (StaticTask_t **ppxTimerTaskTCBBuffer, StackType_t **ppxTimerTaskStackBuffer, uint32_t *pulTimerTaskStackSize);

/* Idle task control block and stack */
static StaticTask_t Idle_TCB;
static StackType_t  Idle_Stack[configMINIMAL_STACK_SIZE];

/* Timer task control block and stack */
static StaticTask_t Timer_TCB;
static StackType_t  Timer_Stack[configTIMER_TASK_STACK_DEPTH];

/*
  vApplicationGetIdleTaskMemory gets called when configSUPPORT_STATIC_ALLOCATION
  equals to 1 and is required for static memory allocation support.
*/
void vApplicationGetIdleTaskMemory (StaticTask_t **ppxIdleTaskTCBBuffer, StackType_t **ppxIdleTaskStackBuffer, uint32_t *pulIdleTaskStackSize) {
  *ppxIdleTaskTCBBuffer   = &Idle_TCB;
  *ppxIdleTaskStackBuffer = &Idle_Stack[0];
  *pulIdleTaskStackSize   = (uint32_t)configMINIMAL_STACK_SIZE;
}

/*
  vApplicationGetTimerTaskMemory gets called when configSUPPORT_STATIC_ALLOCATION
  equals to 1 and is required for static memory allocation support.
*/
void vApplicationGetTimerTaskMemory (StaticTask_t **ppxTimerTaskTCBBuffer, StackType_t **ppxTimerTaskStackBuffer, uint32_t *pulTimerTaskStackSize) {
  *ppxTimerTaskTCBBuffer   = &Timer_TCB;
  *ppxTimerTaskStackBuffer = &Timer_Stack[0];
  *pulTimerTaskStackSize   = (uint32_t)configTIMER_TASK_STACK_DEPTH;
}
