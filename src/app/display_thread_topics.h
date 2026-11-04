#pragma once

#include "program-modules/ipc/topics.h"
#include "program-modules/helpers/struct_helpers.h"

#define DISP_CMD_TOPIC_NAME "DISP"

// Measure parameters display modes
#define DISP_CMD_CODE_AUX_DQ              0x00000100
#define DISP_CMD_CODE_AUX_R               0x00000200

#define DISP_CMD_CODE_SERIES_L_MODE       0x00001000
#define DISP_CMD_CODE_SERIES_C_MODE       0x00002000
#define DISP_CMD_CODE_PARALLEL_L_MODE     0x00003000
#define DISP_CMD_CODE_PARALLEL_C_MODE     0x00004000

#define DISP_CMD_CODE_SELECT_BIT_POS      16

#define DISP_CMD_CODE_SELECT_DQR          0x00010000
#define DISP_CMD_CODE_SELECT_RANGE        0x00020000
#define DISP_CMD_CODE_SELECT_SCHEME       0x00030000
#define DISP_CMD_CODE_SELECT_VOLTAGE      0x00040000
#define DISP_CMD_CODE_SELECT_OFFSET       0x00050000
#define DISP_CMD_CODE_SELECT_FREQ         0x00060000
#define DISP_CMD_CODE_SELECT_NONE         0x000F0000

#define DISP_CMD_CODE_CAL_MENU_OPEN       0x00100000
#define DISP_CMD_CODE_CAL_MENU_CLOSED     0x00100001
#define DISP_CMD_CODE_CAL_MENU_BACK       0x00100002
#define DISP_CMD_CODE_CAL_PROGRESS        0x00100003
#define DISP_CMD_CODE_CAL_CLOSE          0x00100004

#define DISP_TOPIC_CMD_SIZE STRUCT_MEMBER_SIZE(display_cmd_topic_s, data)
struct display_cmd_topic_s {
    struct {
        uint32_t cmd_code;
    } data;
};
