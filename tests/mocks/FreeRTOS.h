#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef void* TaskHandle_t;
typedef void* QueueHandle_t;
typedef void* TimerHandle_t;
typedef int BaseType_t;
typedef uint32_t StackType_t;
typedef struct {
    int unused;
} StaticTask_t;
#define configMINIMAL_STACK_SIZE 64
#define configMAX_PRIORITIES 56
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define portMAX_DELAY UINT32_MAX
#define pdMS_TO_TICKS(ms) ((ms) / 10)
