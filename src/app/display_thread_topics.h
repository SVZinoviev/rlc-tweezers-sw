#pragma once

#include "program-modules/ipc/topics.h"
#include "program-modules/helpers/struct_helpers.h"

#define DISP_CMD_TOPIC_NAME "DISP"

// Measure parameters display modes
#define DISP_CMD_CODE_CAPACITANCE         0x00000100
#define DISP_CMD_CODE_INDUCTANCE          0x00000200
#define DISP_CMD_CODE_RESISTANCE          0x00000300

#define DISP_CMD_CODE_SERIES_MODE         0x00001000
#define DISP_CMD_CODE_PARALLEL_MODE       0x00002000

#define DISP_TOPIC_CMD_SIZE STRUCT_MEMBER_SIZE(display_cmd_topic_s, data)
struct display_cmd_topic_s {
    struct {
        uint32_t cmd_code;
    } data;
};
