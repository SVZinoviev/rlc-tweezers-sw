#pragma once
#include "FreeRTOS.h"
QueueHandle_t xQueueCreate(unsigned length, unsigned size);
int xQueueReceive(QueueHandle_t queue, void* data, unsigned ticks);
int xQueueSend(QueueHandle_t queue, const void* data, unsigned ticks);
int xQueueSendToBack(QueueHandle_t queue, const void* data, unsigned ticks);
int xQueueSendToBackFromISR(QueueHandle_t queue, const void* data,
                            BaseType_t* woken);
int xQueueOverwrite(QueueHandle_t queue, const void* data);
