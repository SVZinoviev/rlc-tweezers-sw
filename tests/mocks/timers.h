#pragma once
#include "FreeRTOS.h"
TimerHandle_t xTimerCreate(const char* name, unsigned period, BaseType_t reload,
                           void* id, void (*cb)(TimerHandle_t));
int xTimerStart(TimerHandle_t timer, unsigned ticks);
int xTimerStop(TimerHandle_t timer, unsigned ticks);
int xTimerReset(TimerHandle_t timer, unsigned ticks);
