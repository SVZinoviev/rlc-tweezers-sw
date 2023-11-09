#include "console.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "uart.h"

static struct log_interface_s logger;
static SemaphoreHandle_t mutex = NULL;

int console_logger_init(void)
{
    int ret = -1;

    logger.push_string = USART2_tx;

    mutex = xSemaphoreCreateMutex();

    if(mutex != NULL) {
        log_init(&logger, LOG_LVL_LOW);
        ret = 0;
    }

    return ret;
}

void console_logger_message(int lvl, const char *module_name, const char *fmt, ...)
{
    va_list list;

    xSemaphoreTake(mutex, portMAX_DELAY);
    va_start(list, fmt);
    log_va_message(lvl, module_name, fmt, list);
    va_end(list);
    xSemaphoreGive(mutex);
}
