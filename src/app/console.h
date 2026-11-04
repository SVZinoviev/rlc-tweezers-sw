#pragma once

#include "program-modules/logger/logger_base.h"
#include "program-modules/shell/commands_parser.h"

#include <stddef.h>
#include <stdbool.h>

int console_init(void);
void console_logger_message(int lvl, const char *module_name, const char *fmt, ...);
void console_dump_adc_buffer(char channel, const int32_t *samples, uint32_t count);
void console_logger_hexdump(int lvl, const char *module_name, void *p, size_t len);
int console_set_commands_list(struct console_command_s *cmd_list);
