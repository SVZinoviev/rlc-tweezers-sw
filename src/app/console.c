#include "console.h"

#include "program-modules/ipc/topics.h"
#include "measurement_thread_topics.h"

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "uart.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// Private variables
static struct log_interface_s logger = {.push_string = USART2_tx};

// Thread
static void console_thread_func(void *argument);
static TaskHandle_t console_task_handle = NULL;
static StaticTask_t console_task_h;
#define CONSOLE_STACK_SIZE (configMINIMAL_STACK_SIZE * 4)
static StackType_t console_task_stack[CONSOLE_STACK_SIZE];

// Topics
static struct measurement_cmd_topic_s meas_cmd_topic;

// Commands
static void help_cb(int argc, char *argv[]);
static void freq_cb(int argc, char *argv[]);
static struct console_command_s cmd_list[] = {{.name = "help", .cb = help_cb},
                                              {.name = "freq", .cb = freq_cb},
                                              {.name = NULL, .cb = NULL}};

int console_init(void)
{
    int ret = 0;

    log_init(&logger, LOG_LVL_CRITICAL);

    console_task_handle = xTaskCreateStatic(console_thread_func, "CONSOLE", CONSOLE_STACK_SIZE, NULL, 1, \
                      console_task_stack, &console_task_h);

    if(console_task_handle == NULL) {
        ret = -1;
    }

    return ret;
}

void console_logger_message(int lvl, const char *module_name, const char *fmt, ...)
{
    va_list list;

    va_start(list, fmt);
    log_va_message(lvl, module_name, fmt, list);
    va_end(list);
}

int console_set_commands_list(struct console_command_s *cmd_list)
{
    if(cmd_list != NULL) {
        commands_parser_set_commands(cmd_list);
        return 0;
    }

    return -1;
}

#define CMD_BUFFER_SIZE         128
#define CMD_BUFFER_IDX_MAX      (CMD_BUFFER_SIZE - 2)

static char cmd_buf[CMD_BUFFER_SIZE];
static size_t cmd_buf_idx = 0;
static const char shell_invitation[] = "\n\r>";
static const char backspace[] = "\b \b";
static void console_thread_func(void *argument)
{
    char rx_byte = 0;

    console_set_commands_list(cmd_list);

    USART2_tx(shell_invitation, strlen(shell_invitation));

    while(1){
        // Blocking until something will be rxed
        if(USART2_rx_byte(&rx_byte)) {
            continue;
        }

        if(rx_byte == 0x7F) {
            rx_byte = '\b';
            USART2_tx(backspace, strlen(backspace));
        }
        else {
            USART2_tx(&rx_byte, 1);
        }

        if(rx_byte == '\r') {
            if(cmd_buf_idx != 0) {
                // to parse!
                cmd_buf[cmd_buf_idx] = 0;
                commands_parser_parse_buffer(cmd_buf);
                cmd_buf_idx = 0;
            }

            USART2_tx(shell_invitation, strlen(shell_invitation));
        } else {
            if(rx_byte == '\b') {
                if(cmd_buf_idx > 0) {
                    cmd_buf_idx--;
                }
            } else {
                cmd_buf[cmd_buf_idx] = rx_byte;

                cmd_buf_idx++;
                
                if(cmd_buf_idx > CMD_BUFFER_IDX_MAX) {
                    cmd_buf_idx = 0;
                }
            }
        }
    }
}

// Console functions
static const char help_info[] = "Type something please\n\r";
static void help_cb(int argc, char *argv[])
{
  USART2_tx(help_info, strlen(help_info));
}

static void freq_cb(int argc, char *argv[])
{
  struct topic_message_s msg;
  struct measurement_cmd_topic_s cmd = {.data.cmd_code = MEAS_CMD_CODE_FREQ100};
  uint32_t freq;

  if(argc == 2) {
    freq = atoi(argv[1]);
    switch(freq) {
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
        cmd.data.cmd_code = MEAS_CMD_CODE_FREQ100;
        break;
    }

    msg.len = sizeof(meas_cmd_topic.data);
    msg.p_data = &cmd.data;

    topics_publish(MEASUREMENT_TOPIC_CMD_NAME, &msg);
  }
}
