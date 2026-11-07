#pragma once
#include "FreeRTOS.h"
TaskHandle_t xTaskCreateStatic(void (*fn)(void*), const char* name,
                               unsigned size, void* arg, unsigned priority,
                               StackType_t* stack, StaticTask_t* task);
void vTaskDelay(unsigned ticks);
TaskHandle_t xTaskGetCurrentTaskHandle(void);
uint32_t ulTaskNotifyTake(BaseType_t clear, unsigned ticks);
void vTaskNotifyGiveFromISR(TaskHandle_t task, BaseType_t* woken);
void mock_yield_from_isr(BaseType_t woken);
#define portYIELD_FROM_ISR(woken) mock_yield_from_isr(woken)
