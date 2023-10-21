#ifndef _CONSOLE_H_
#define _CONSOLE_H_

#define LOG_PRIORITY LOG_HIGH_PRIO

enum console_log_priority {
    LOG_HIGH_PRIO,
    LOG_MIDDLE_PRIO,
    LOG_LOW_PRIORITY
};

void console_log(enum console_log_priority prio, char *fmt, ...);

#endif