#include "measurement_thread.h"

#include <math.h>
#include <string.h>

#include "adc.h"
#include "pga.h"
#include "wave_generator.h"
#include "impedance_calc.h"
#include "console.h"

#include "program-modules/ipc/topics.h"

#include "FreeRTOS.h"
#include "task.h"


static void measurement_thread_func(void *argument);

static int32_t find_max(uint8_t *raw24_data, size_t array_size);
// Task
static StaticTask_t measurement_task_h;
static StackType_t measurement_task_stack[ configMINIMAL_STACK_SIZE * 4 ];

// Measurement calcs related
// Samples per measurement
#define ELEMENTS 1000
static uint8_t raw_data_i[3 * ELEMENTS];
static uint8_t raw_data_u[3 * ELEMENTS];
// Phase compensation
float Vch_phase = 0;
float Ich_phase = 0;

// Ranges
struct range_Kx {
    float Ku;
    enum pga_gains Gu;

    float Ki;
    enum pga_gains Gi;
};

static struct range_Kx ranges[] = {
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 0.001, .Gi = PGA_GAIN_1000},
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 0.01, .Gi = PGA_GAIN_100},
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 0.1, .Gi = PGA_GAIN_10},
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 1, .Gi = PGA_GAIN_1},
    {.Ku = 0.1, .Gu = PGA_GAIN_10, .Ki = 1, .Gi = PGA_GAIN_1},
    {.Ku = 0.01, .Gu = PGA_GAIN_100, .Ki = 1, .Gi = PGA_GAIN_1},
    {.Ku = 0.001, .Gu = PGA_GAIN_1000, .Ki = 1, .Gi = PGA_GAIN_1}};
#define RANGE_MAX (sizeof(ranges) / sizeof(struct range_Kx))

// Measurements params
static uint8_t range = 3;
static bool is_autorange_enabled = false;
static uint16_t freq = 1000;

// Autorange
#define UI_MAX 4194304.0F
static int32_t u_max, i_max;

// Topic data
static struct measurement_result_topic_s topic_descr;
// Topic for commands
#define CMD_QUEUE_LEN 4
static struct topic_subs_s cmd_topic;
static struct complex_components iu_components;
static void on_cmd_data_cb(struct topic_message_s *msg);
static QueueHandle_t cmd_queue = NULL;
// Parser
static void parse_commands(void);

void measurement_thread_create(void)
{
    xTaskCreateStatic(measurement_thread_func, "MSRMT", configMINIMAL_STACK_SIZE * 4, NULL, configMAX_PRIORITIES - 1, \
                      measurement_task_stack, &measurement_task_h);

    cmd_queue = xQueueCreate(CMD_QUEUE_LEN, MEASUREMENT_TOPIC_CMD_SIZE);
}

static void measure_i(void)
{
    wave_generator_start();
    adc_data_collect(raw_data_i, ELEMENTS);
    wave_generator_stop();
}

static void measure_u(void)
{
    wave_generator_start();
    adc_data_collect(raw_data_u, ELEMENTS);
    wave_generator_stop();
}

static void measurement_thread_func(void *arg)
{
    wave_generator_init();
    wave_generator_set_frequency_1kHz();
    wave_generator_stop();

    pga_init();
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(PGA_MUX_U);

    adc_init();
    adc_set_sampling_rate(ADC_SAMPLING_RATE_100kHz);

    topics_subscribe(MEASUREMENT_TOPIC_CMD_NAME, &cmd_topic, on_cmd_data_cb);

    while(1) {
        parse_commands();

        wave_generator_set_frequency_Hz(freq);

        pga_set_gain(ranges[range].Gu);
        pga_set_mux(PGA_MUX_U);

        // Measure U
        measure_u();

        vTaskDelay(10);

        // Measure I
        pga_set_mux(PGA_MUX_I);
        pga_set_gain(ranges[range].Gi);

        measure_i();

        impedance_calc_im_re_24bit(raw_data_u, ELEMENTS, 100000/freq, &iu_components.ImU, &iu_components.ReU, Vch_phase);
        u_max = find_max(raw_data_u, ELEMENTS);
        iu_components.ImU = iu_components.ImU * ranges[range].Ku;
        iu_components.ReU = iu_components.ReU * ranges[range].Ku;
        
        impedance_calc_im_re_24bit(raw_data_i, ELEMENTS, 100000/freq, &iu_components.ImI, &iu_components.ReI, Ich_phase);
        i_max = find_max(raw_data_i, ELEMENTS);
        iu_components.ImI = iu_components.ImI * ranges[range].Ki;
        iu_components.ReI = iu_components.ReI * ranges[range].Ki;
        // Calc
        impedance_calc_params(freq, 1600, &iu_components, &topic_descr.data.imp_params);

        topic_descr.data.measurement_params.freq = freq;
        topic_descr.data.measurement_params.range = range;

        struct topic_message_s msg;
        msg.len = sizeof(topic_descr.data);
        msg.p_data = (void *)&topic_descr.data;
        topics_publish(MEASUREMENT_TOPIC_RESULT_NAME, &msg);

        //console_log(LOG_HIGH_PRIO, "RANGE: %d ... Rs: %1.3E Cs: %1.3E Ls: %1.3E, Rp: %1.3E\n\r", range, imp_parameters.Rs, imp_parameters.Cs, imp_parameters.Ls, imp_parameters.Rp);
        //console_logger_message(LOG_LVL_LOW, "MEAS", "RANGE: %d\t |U|: %1.4E\t |I|: %1.4E", range, U_module, I_module);

        // Autorange
        if(is_autorange_enabled) {
            if(u_max > UI_MAX) {
                if(range != 0) range--;
            } else {
                if(u_max < (UI_MAX / 10)) {
                    if(range < (RANGE_MAX - 1)) {
                        range++;
                    }
                }
            }

            if(i_max > UI_MAX) {
                if(range < (RANGE_MAX - 1)) {
                    range++;
                }
            } else {
                if(i_max < (UI_MAX / 10)) {
                    if(range > 0) range--;
                }
            }
        }
    }
}

static void on_cmd_data_cb(struct topic_message_s *msg)
{
    xQueueSend(cmd_queue, msg->p_data, 0);
}

static void parse_commands(void)
{
    struct measurement_cmd_topic_s cmd;

    if(xQueueReceive(cmd_queue, &cmd, 0) == pdPASS) {
        switch (cmd.data.cmd_code)
        {
        case MEAS_CMD_CODE_FREQ100:
            freq = 100;
            break;
        case MEAS_CMD_CODE_FREQ1k:
            freq = 1000;
            break;

        case MEAS_CMD_CODE_FREQ10k:
            freq = 10000;
            break;

        case MEAS_CMD_CODE_RANGE_1:
        case MEAS_CMD_CODE_RANGE_2:
        case MEAS_CMD_CODE_RANGE_3:
        case MEAS_CMD_CODE_RANGE_4:
        case MEAS_CMD_CODE_RANGE_5:
        case MEAS_CMD_CODE_RANGE_6:
        case MEAS_CMD_CODE_RANGE_7:
            is_autorange_enabled = false;
            range = (cmd.data.cmd_code - MEAS_CMD_CODE_RANGE_1) >> MEAS_CMD_BIT_POS;
            break;

        case MEAS_CMD_CODE_RANGE_AUTO:
            is_autorange_enabled = true;
            break;

        default:
            break;
        }
    }
}

static int32_t find_max(uint8_t *raw24_data, size_t array_size)
{
    size_t raw_index = 0;
    int32_t max = INT32_MIN;
    int32_t temp;

    for(int i = 0; i < array_size; i++) {
        raw_index = i * 3;

        temp = (uint32_t)raw24_data[raw_index] << 24 | (uint32_t)raw24_data[raw_index + 1] << 16 | (uint32_t)raw24_data[raw_index + 2] << 8;
        temp >>= 8;

        if(max < temp) {
            max = temp;
        }
    }

    return max;
}
