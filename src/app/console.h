#pragma once

#include "program-modules/logger/logger_base.h"
#include <stddef.h>
#include <stdbool.h>

int console_logger_init(void);
void console_logger_enable_log(bool enable);
void console_logger_message(int lvl, const char *module_name, const char *fmt, ...);
void console_logger_hexdump(int lvl, const char *module_name, void *p, size_t len);
