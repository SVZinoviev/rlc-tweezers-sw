#include "console.h"

#include "program-modules/ipc/topics.h"
#include "measurement_thread_topics.h"
#include "display_thread_topics.h"
#include "wave_generator.h"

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
static void aux_cb(int argc, char* argv[]);
static void scheme_cb(int argc, char* argv[]);
static void calibrate_cb(int argc, char* argv[]);
static void calibrate_ph_cb(int argc, char* argv[]);
static void filter_set_cb(int argc, char* argv[]);
static void measurement_log_cb(int argc, char* argv[]);
static void adc_raw_cb(int argc, char* argv[]);
static void mux_cb(int argc, char* argv[]);
static void amplitude_cb(int argc, char* argv[]);
static bool parse_uint32(const char *str, uint32_t *value);
static struct console_command_s cmd_list[] = { {.name = "range", .cb = range_cb},
                                               {.name = "freq", .cb = freq_cb},
                                               {.name = "aux", .cb = aux_cb},
                                               {.name = "scheme", .cb = scheme_cb},
                                               {.name = "calibrate", .cb = calibrate_cb},
                                               {.name = "calibrate-ph", .cb = calibrate_ph_cb},
                                               {.name = "filt", .cb = filter_set_cb},
                                               {.name = "meas-log", .cb = measurement_log_cb},
                                               {.name = "adc-raw", .cb = adc_raw_cb},
                                               {.name = "mux", .cb = mux_cb},
                                               {.name = "amplitude", .cb = amplitude_cb},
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

void console_dump_adc_buffer(char channel, const int32_t *samples, uint32_t count)
{
    char line[64];
    int len = snprintf(line, sizeof(line), "\r\nADC_RAW_BEGIN channel=%c count=%lu\r\nindex,raw\r\n",
        channel, (unsigned long)count);
    USART1_tx(line, (size_t)len);

    for (uint32_t i = 0; i < count; i++) {
        len = snprintf(line, sizeof(line), "%lu,%ld\r\n", (unsigned long)i, (long)samples[i]);
        USART1_tx(line, (size_t)len);
    }

    static const char end[] = "ADC_RAW_END\r\n";
    USART1_tx(end, sizeof(end) - 1);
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

static void aux_cb(int argc, char* argv[])
{
    struct topic_message_s msg;
    struct display_cmd_topic_s cmd;
    char *str = argv[1];

    if(argc != 2) {
        goto err_exit;
    }

    if(str[0] == 'q' || str[0] == 'd') {
        cmd.data.cmd_code = DISP_CMD_CODE_AUX_DQ;
    } else if(str[0] == 'r') {
        cmd.data.cmd_code = DISP_CMD_CODE_AUX_R;
    } else {
        goto err_exit;
    }

    msg.p_data = &cmd;
    msg.len = DISP_TOPIC_CMD_SIZE;
    topics_publish(DISP_CMD_TOPIC_NAME, &msg);
    return;

err_exit:
    PUSH_STRING("Usage: mode <q|d|r>");
}

static void scheme_cb(int argc, char* argv[])
{
    struct topic_message_s msg;
    struct display_cmd_topic_s cmd;
    char *str = argv[1];

    if(argc != 2) {
        goto err_exit;
    }

    if(strcmp(str, "cpar") == 0) {
        cmd.data.cmd_code = DISP_CMD_CODE_PARALLEL_C_MODE;
    } else if(strcmp(str, "cser") == 0) {
        cmd.data.cmd_code = DISP_CMD_CODE_SERIES_C_MODE;
    } else if(strcmp(str, "lpar") == 0) {
        cmd.data.cmd_code = DISP_CMD_CODE_PARALLEL_L_MODE;
    } else if(strcmp(str, "lser") == 0) {
        cmd.data.cmd_code = DISP_CMD_CODE_SERIES_L_MODE;
    } else {
        goto err_exit;
    }

    msg.p_data = &cmd;
    msg.len = DISP_TOPIC_CMD_SIZE;
    topics_publish(DISP_CMD_TOPIC_NAME, &msg);
    return;

err_exit:
    PUSH_STRING("Usage: scheme <cpar|cser|lpar|lser>");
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

static void measurement_log_cb(int argc, char* argv[])
{
    uint32_t count;
    struct measurement_cmd_topic_s cmd = { .data.cmd_code = MEAS_CMD_CODE_LOG_COUNT };
    struct topic_message_s msg;

    if (argc != 2 || !parse_uint32(argv[1], &count)) {
        goto err_exit;
    }

    cmd.data.parameter = count;
    msg.p_data = &cmd.data;
    msg.len = MEASUREMENT_TOPIC_CMD_SIZE;
    topics_publish(MEASUREMENT_TOPIC_CMD_NAME, &msg);
    return;

err_exit:
    PUSH_STRING("Usage: meas-log <0..4294967295> (0 stops logging)\n\r");
}

static void adc_raw_cb(int argc, char* argv[])
{
    uint32_t count;
    struct measurement_cmd_topic_s cmd;
    struct topic_message_s msg;

    if (argc != 3 || !parse_uint32(argv[2], &count) ||
        count == 0 || count > MEAS_RAW_ADC_MAX_SAMPLES) {
        goto err_exit;
    }

    if (strcmp(argv[1], "i") == 0) {
        cmd.data.cmd_code = MEAS_CMD_CODE_ADC_RAW_I;
    } else if (strcmp(argv[1], "u") == 0) {
        cmd.data.cmd_code = MEAS_CMD_CODE_ADC_RAW_U;
    } else {
        goto err_exit;
    }

    cmd.data.parameter = count;
    msg.p_data = &cmd.data;
    msg.len = MEASUREMENT_TOPIC_CMD_SIZE;
    topics_publish(MEASUREMENT_TOPIC_CMD_NAME, &msg);
    return;

err_exit:
    PUSH_STRING("Usage: adc-raw <i|u> <1..1024>\n\r");
}

static void mux_cb(int argc, char* argv[])
{
    struct measurement_cmd_topic_s cmd = {0};

    if (argc != 2) {
        goto err_exit;
    }

    if (strcmp(argv[1], "on") == 0) {
        cmd.data.cmd_code = MEAS_CMD_CODE_MUX_ON;
    } else if (strcmp(argv[1], "off") == 0) {
        cmd.data.cmd_code = MEAS_CMD_CODE_MUX_OFF;
    } else {
        goto err_exit;
    }

    struct topic_message_s msg = {
        .p_data = &cmd.data,
        .len = MEASUREMENT_TOPIC_CMD_SIZE,
    };
    topics_publish(MEASUREMENT_TOPIC_CMD_NAME, &msg);
    return;

err_exit:
    PUSH_STRING("Usage: mux <on|off>\n\r");
}

static void amplitude_cb(int argc, char* argv[])
{
    uint32_t code;
    if (argc != 2 || !parse_uint32(argv[1], &code) || code > WAVEGEN_MAX_AMPLITUDE_CODE) {
        PUSH_STRING("Usage: amplitude <0..4095> (peak-to-peak DAC span)\n\r");
        return;
    }

    struct measurement_cmd_topic_s cmd = {
        .data = {.cmd_code = MEAS_CMD_CODE_AMPLITUDE, .parameter = code},
    };
    struct topic_message_s msg = {
        .p_data = &cmd.data,
        .len = MEASUREMENT_TOPIC_CMD_SIZE,
    };
    topics_publish(MEASUREMENT_TOPIC_CMD_NAME, &msg);
}

static bool parse_uint32(const char *str, uint32_t *value)
{
    uint32_t count = 0;

    if (str == NULL || str[0] == '\0') {
        return false;
    }

    for (const char *p = str; *p != '\0'; p++) {
        if (*p < '0' || *p > '9') {
            return false;
        }

        uint32_t digit = *p - '0';
        if (count > (UINT32_MAX - digit) / 10) {
            return false;
        }
        count = count * 10 + digit;
    }

    *value = count;
    return true;
}
