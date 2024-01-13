#include "console.h"

#include "program-modules/ipc/topics.h"
#include "measurement_thread_topics.h"
#include "display_thread_topics.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "uart.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define GET_BYTE(b)      USART1_rx_byte(b)
#define PUSH_STRING(STR) USART1_tx(STR, sizeof(STR))
#define PUSH_BYTE(BYTE)  USART1_tx(&BYTE, 1)

// Private variables
static struct log_interface_s logger = { .push_string = USART1_tx };

// Thread
static void console_thread_func(void* argument);
static TaskHandle_t console_task_handle = NULL;
static StaticTask_t console_task_h;
#define CONSOLE_STACK_SIZE (configMINIMAL_STACK_SIZE * 4)
static StackType_t console_task_stack[CONSOLE_STACK_SIZE];

// Topics
static struct measurement_cmd_topic_s meas_cmd_topic;

// Shell related
#define CMD_BUFFER_SIZE 128
#define CMD_BUFFER_IDX_MAX (CMD_BUFFER_SIZE - 2)
static char cmd_buf[CMD_BUFFER_SIZE];
static size_t cmd_buf_idx = 0;
static const char shell_invitation[] = "\n\r>";
static const char backspace[] = "\b \b";

// Commands
static void range_cb(int argc, char* argv[]);
static void freq_cb(int argc, char* argv[]);
static void mode_cb(int argc, char* argv[]);
static void impedance_cb(int argc, char* argv[]);
static void calibrate_cb(int argc, char* argv[]);
static void calibrate_ph_cb(int argc, char* argv[]);
static void filter_set_cb(int argc, char* argv[]);
static struct console_command_s cmd_list[] = { {.name = "range", .cb = range_cb},
                                               {.name = "freq", .cb = freq_cb},
                                               {.name = "mode", .cb = mode_cb},
                                               {.name = "impedance", .cb = impedance_cb},
                                               {.name = "calibrate", .cb = calibrate_cb},
                                               {.name = "calibrate-ph", .cb = calibrate_ph_cb},
                                               {.name = "filt", .cb = filter_set_cb},
                                               {.name = NULL, .cb = NULL} };

int console_init(void)
{
    int ret = 0;

    log_init(&logger, LOG_LVL_LOW);

    console_task_handle = xTaskCreateStatic(console_thread_func, "CONSOLE", CONSOLE_STACK_SIZE, NULL, 1,
        console_task_stack, &console_task_h);

    if (console_task_handle == NULL) {
        ret = -1;
    }

    return ret;
}

void console_logger_message(int lvl, const char* module_name, const char* fmt, ...)
{
    va_list list;

    va_start(list, fmt);
    log_va_message(lvl, module_name, fmt, list);
    va_end(list);
}

int console_set_commands_list(struct console_command_s* cmd_list)
{
    if (cmd_list != NULL) {
        commands_parser_set_commands(cmd_list);
        return 0;
    }

    return -1;
}

static void console_thread_func(void* argument)
{
    char rx_byte = 0;

    console_set_commands_list(cmd_list);

    PUSH_STRING(shell_invitation);

    while (1) {
        // Blocking until something will be rxed
        if (GET_BYTE(&rx_byte)) {
            continue;
        }

        // Echo should catch backspace signal
        if (rx_byte == 0x7F) {
            rx_byte = '\b';
        } else {
            PUSH_BYTE(rx_byte);
        }

        if (rx_byte == '\r') {
            if (cmd_buf_idx != 0) {
                // to parse!
                cmd_buf[cmd_buf_idx] = 0;
                commands_parser_parse_buffer(cmd_buf);
                cmd_buf_idx = 0;
            }

            PUSH_STRING(shell_invitation);
        } else {
            if (rx_byte == '\b') {
                if (cmd_buf_idx > 0) {
                    PUSH_STRING(backspace);
                    cmd_buf_idx--;
                }
            } else {
                cmd_buf[cmd_buf_idx] = rx_byte;

                cmd_buf_idx++;

                if (cmd_buf_idx > CMD_BUFFER_IDX_MAX) {
                    cmd_buf_idx = 0;
                }
            }
        }
    }
}

// Console functions
static void range_cb(int argc, char* argv[])
{
    struct topic_message_s msg;
    uint32_t code;
    struct measurement_cmd_topic_s cmd = { .data.cmd_code = MEAS_CMD_CODE_RANGE_1 };
    char *str = argv[1];

    if (argc != 2) {
        goto err_exit; 
    }

    if(str[0] == 'a' || str[0] == 'A') {
        code = MEAS_CMD_CODE_RANGE_AUTO;
    } else {
        code = atoi(str);
        if (code < 1 || code > 7) {
            goto err_exit;
        } else {
            code = code << MEAS_CMD_RANGE_BIT_POS; 
        }
    }

    cmd.data.cmd_code = code;
    msg.len = sizeof(meas_cmd_topic.data);
    msg.p_data = &cmd.data;
    topics_publish(MEASUREMENT_TOPIC_CMD_NAME, &msg);
    return;

err_exit:
    PUSH_STRING("Usage: range <1...7,a>\n\r");
}

static void freq_cb(int argc, char* argv[])
{
    struct topic_message_s msg;
    struct measurement_cmd_topic_s cmd = { .data.cmd_code = MEAS_CMD_CODE_FREQ100 };
    uint32_t freq;

    if (argc != 2) {
        PUSH_STRING("Usage: freq <100,1000,10000>");
    }

    freq = atoi(argv[1]);

    switch (freq) {
        case 100:
            cmd.data.cmd_code = MEAS_CMD_CODE_FREQ100;
            break;

        case 1000:
            cmd.data.cmd_code = MEAS_CMD_CODE_FREQ1k;
            break;

        case 10000:
            cmd.data.cmd_code = MEAS_CMD_CODE_FREQ10k;
            break;

        default:
            PUSH_STRING("Invalid value. Usage: freq <100,1000,10000>");
            break;
    }

    msg.len = sizeof(meas_cmd_topic.data);
    msg.p_data = &cmd.data;

    topics_publish(MEASUREMENT_TOPIC_CMD_NAME, &msg);
}

static void mode_cb(int argc, char* argv[])
{
    struct topic_message_s msg;
    struct display_cmd_topic_s cmd;
    char *str = argv[1];

    if(argc != 2) {
        goto err_exit;
    }

    if(str[0] == 's') {
        cmd.data.cmd_code = DISP_CMD_CODE_SERIES_MODE;
    } else if(str[0] == 'p') {
        cmd.data.cmd_code = DISP_CMD_CODE_PARALLEL_MODE;
    } else {
        goto err_exit;
    }

    msg.p_data = &cmd;
    msg.len = DISP_TOPIC_CMD_SIZE;
    topics_publish(DISP_CMD_TOPIC_NAME, &msg);
    return;

err_exit:
    PUSH_STRING("Usage: mode <s|p>");
}

static void impedance_cb(int argc, char* argv[])
{
    struct topic_message_s msg;
    struct display_cmd_topic_s cmd;
    char *str = argv[1];

    if(argc != 2) {
        goto err_exit;
    }

    if(strcmp(str, "cr") == 0) {
        cmd.data.cmd_code = DISP_CMD_CODE_CR;
    } else if(strcmp(str, "cd") == 0) {
        cmd.data.cmd_code = DISP_CMD_CODE_CD;
    } else if(strcmp(str, "lr") == 0) {
        cmd.data.cmd_code = DISP_CMD_CODE_LR;
    } else if(strcmp(str, "lq") == 0) {
        cmd.data.cmd_code = DISP_CMD_CODE_LQ;
    } else if(strcmp(str, "rq") == 0) {
        cmd.data.cmd_code = DISP_CMD_CODE_RQ;
    } else {
        goto err_exit;
    }

    msg.p_data = &cmd;
    msg.len = DISP_TOPIC_CMD_SIZE;
    topics_publish(DISP_CMD_TOPIC_NAME, &msg);
    return;

err_exit:
    PUSH_STRING("Usage: impedance <cr|cd|lr|lq>");
}

static void calibrate_cb(int argc, char* argv[])
{
    struct topic_message_s msg;
    struct measurement_cmd_topic_s cmd;
    char *str = argv[1];

    if(argc != 2) {
        goto err_exit;
    }

    if(str[0] == 'o') {
        cmd.data.cmd_code = MEAS_CMD_CODE_CALIBRATE_OPEN;
    } else if(str[0] == 'c') {
        cmd.data.cmd_code = MEAS_CMD_CODE_CALIBRATE_CLOSED;
    } else {
        goto err_exit;
    }

    msg.p_data = &cmd;
    msg.len = MEASUREMENT_TOPIC_CMD_SIZE;
    topics_publish(MEASUREMENT_TOPIC_CMD_NAME, &msg);
    return;

err_exit:
    PUSH_STRING("Usage: calibrate <o|c>");
}

static void calibrate_ph_cb(int argc, char* argv[])
{
    struct topic_message_s msg;
    struct measurement_cmd_topic_s cmd;
    char *str = argv[1];

    if(argc != 2) {
        goto err_exit;
    }

    if(str[0] == 'u') {
        cmd.data.cmd_code = MEAS_CMD_CODE_CALIBRATE_VOLT_PHASE;
    } else if(str[0] == 'i') {
        cmd.data.cmd_code = MEAS_CMD_CODE_CALIBRATE_CURRENT_PHASE;
    } else {
        goto err_exit;
    }

    msg.p_data = &cmd;
    msg.len = MEASUREMENT_TOPIC_CMD_SIZE;
    topics_publish(MEASUREMENT_TOPIC_CMD_NAME, &msg);
    return;

err_exit:
    PUSH_STRING("Usage: calibrate-ph <u|i>");
}

static void filter_set_cb(int argc, char* argv[])
{
    struct topic_message_s msg;
    struct measurement_cmd_topic_s cmd;
    char *str = argv[1];

    if(argc != 2) {
        goto err_exit;
    }

    cmd.data.cmd_code = MEAS_CMD_CODE_FILTER_COEFF;
    cmd.data.parameter = atoi(str);
    msg.p_data = &cmd;
    msg.len = MEASUREMENT_TOPIC_CMD_SIZE;
    topics_publish(MEASUREMENT_TOPIC_CMD_NAME, &msg);
    return;

err_exit:
    PUSH_STRING("Usage, filter in 0.001, 1000 = 1.0: filt <0..1000>");
}
