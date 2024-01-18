#pragma once

#include "program-modules/ipc/topics.h"
#include "program-modules/helpers/struct_helpers.h"

#define DISP_CMD_TOPIC_NAME "DISP"

// Measure parameters display modes
#define DISP_CMD_CODE_CR                  0x00000100
#define DISP_CMD_CODE_CD                  0x00000200
#define DISP_CMD_CODE_LR                  0x00000300
#define DISP_CMD_CODE_LQ                  0x00000400
#define DISP_CMD_CODE_RQ                  0x00000500

#define DISP_CMD_CODE_SERIES_MODE         0x00001000
#define DISP_CMD_CODE_PARALLEL_MODE       0x00002000

#define DISP_CMD_CODE_SELECT_BIT_POS      16

#define DISP_CMD_CODE_SELECT_DQR          0x00010000
#define DISP_CMD_CODE_SELECT_RANGE        0x00020000
#define DISP_CMD_CODE_SELECT_SCHEME       0x00030000
#define DISP_CMD_CODE_SELECT_VOLTAGE      0x00040000
#define DISP_CMD_CODE_SELECT_OFFSET       0x00050000
#define DISP_CMD_CODE_SELECT_FREQ         0x00060000
#define DISP_CMD_CODE_SELECT_NONE         0x000F0000

#define DISP_CMD_CODE_BATTERY_0           0x00100000
#define DISP_CMD_CODE_BATTERY_30          0x00200000
#define DISP_CMD_CODE_BATTERY_60          0x00300000
#define DISP_CMD_CODE_BATTERY_100         0x00400000
#define DISP_CMD_CODE_BATTERY_CHARGING    0x00500000
#define DISP_CMD_CODE_BATTERY_CHARGED     0x00600000

#define DISP_TOPIC_CMD_SIZE STRUCT_MEMBER_SIZE(display_cmd_topic_s, data)
struct display_cmd_topic_s {
    struct {
        uint32_t cmd_code;
    } data;
};
