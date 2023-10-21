#include "console.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "uart.h"

#define BUFFER_LENGTH 200

static char buffer[BUFFER_LENGTH];

void console_log(enum console_log_priority prio, char *fmt, ...)
{
    va_list ptr;

    if(prio >= LOG_PRIORITY)
    {
        va_start(ptr, fmt);

        vsnprintf(buffer, BUFFER_LENGTH, fmt, ptr);
        USART2_tx(buffer, strlen(buffer));

        va_end(ptr);
    }
}