#pragma once

#include "program-modules/ipc/topics.h"
#include "program-modules/helpers/struct_helpers.h"

#define PWR_MGR_TOPIC_NAME "PWRMGR"
#define PWR_MGR_TOPIC_SIZE STRUCT_MEMBER_SIZE(power_manager_data_topic_s, data)

#define PWR_MGR_TOPIC_BATTERY_0           0x00000001
#define PWR_MGR_TOPIC_BATTERY_30          0x00000002
#define PWR_MGR_TOPIC_BATTERY_60          0x00000003
#define PWR_MGR_TOPIC_BATTERY_100         0x00000004
#define PWR_MGR_TOPIC_BATTERY_CHARGING    0x00000005
#define PWR_MGR_TOPIC_BATTERY_CHARGED     0x00000006

struct power_manager_data_topic_s {
    struct {
        uint32_t cmd_code;
    } data;
};
