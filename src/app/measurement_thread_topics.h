#pragma once


#include "program-modules/ipc/topics.h"
#include "program-modules/helpers/struct_helpers.h"
#include "impedance_calc.h"
#include "calibration.h"

// Measurement results data topic
#define MEASUREMENT_TOPIC_RESULT_NAME "MEAS_RES"
#define MEASUREMENT_TOPIC_RESULT_SIZE STRUCT_MEMBER_SIZE(measurement_result_topic_s, data)
struct measurement_result_topic_s {
    struct {
        struct impedance_params imp_params;
        struct calibration_status_s calibration;
        struct {
            uint32_t freq;
            struct {
                uint8_t n         :4;
                uint8_t autorange :1;
            } range;
            uint8_t test_voltage;
        } measurement_params;
    }data;
};

// Measurement control topic for commands
#define MEASUREMENT_TOPIC_CMD_NAME "MEAS_CMD"

// Commands
#define MEAS_CMD_CODE_FREQ100       0x00000001
#define MEAS_CMD_CODE_FREQ1k        0x00000002
#define MEAS_CMD_CODE_FREQ10k       0x00000003

#define MEAS_CMD_CODE_VOLTAGE_1V    0x0000000A
#define MEAS_CMD_CODE_VOLTAGE_100mV 0x0000000B

#define MEAS_CMD_CODE_OFFSET_ON     0x0000000E
#define MEAS_CMD_CODE_OFFSET_OFF    0x0000000F

#define MEAS_CMD_CODE_FILTER_A      0x00000010
#define MEAS_CMD_CODE_FILTER_B      0x00000020
#define MEAS_CMD_CODE_FILTER_C      0x00000030

#define MEAS_CMD_RANGE_BIT_POS      8
#define MEAS_CMD_CODE_RANGE_1       0x00000100
#define MEAS_CMD_CODE_RANGE_2       0x00000200
#define MEAS_CMD_CODE_RANGE_3       0x00000300
#define MEAS_CMD_CODE_RANGE_4       0x00000400
#define MEAS_CMD_CODE_RANGE_5       0x00000500
#define MEAS_CMD_CODE_RANGE_6       0x00000600
#define MEAS_CMD_CODE_RANGE_7       0x00000700
#define MEAS_CMD_CODE_RANGE_AUTO    0x00000800

#define MEAS_CMD_CODE_CALIBRATE_OPEN          0x00001000
#define MEAS_CMD_CODE_CALIBRATE_CLOSED        0x00002000
#define MEAS_CMD_CODE_CALIBRATE_VOLT_PHASE    0x00003000
#define MEAS_CMD_CODE_CALIBRATE_CURRENT_PHASE 0x00004000
#define MEAS_CMD_CODE_CALIBRATE_CANCEL        0x00005000

#define MEAS_CMD_CODE_FILTER_COEFF  0x00010000  // Parameter in 0.001 parts, 1000 = 1.0
#define MEAS_CMD_CODE_LOG_COUNT     0x00020000  // Parameter is the number of measurements to log; 0 stops logging
#define MEAS_CMD_CODE_ADC_RAW_I     0x00030000  // Parameter is the number of raw current samples
#define MEAS_CMD_CODE_ADC_RAW_U     0x00040000  // Parameter is the number of raw voltage samples
#define MEAS_CMD_CODE_MUX_ON        0x00050000
#define MEAS_CMD_CODE_MUX_OFF       0x00060000
#define MEAS_CMD_CODE_AMPLITUDE     0x00070000  // Parameter is the peak-to-peak DAC span, 0..4095
#define MEAS_RAW_ADC_MAX_SAMPLES    1024U

#define MEASUREMENT_TOPIC_CMD_SIZE STRUCT_MEMBER_SIZE(measurement_cmd_topic_s, data)
struct measurement_cmd_topic_s {
    struct {
        uint32_t cmd_code;
        uint32_t parameter;
    } data;
};
