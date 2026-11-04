#include "measurement_thread.h"

#include <math.h>
#include <string.h>

#include "program-modules/ipc/topics.h"
#include "measurement_adc.h"
#include "pga.h"
#include "wave_generator.h"
#include "impedance_calc.h"
#include "console.h"

// OS related
#include "FreeRTOS.h"
#include "task.h"

// Task
static StaticTask_t measurement_task_h;
static StackType_t measurement_task_stack[configMINIMAL_STACK_SIZE * 6];

// Measurement calcs related
// Samples per measurement
#define Rr       1600
static uint32_t samples_per_measurement;
static struct impedance_ui_comp_s complex_ui_filtered;
static double complex cplx_raw_i, cplx_raw_u;
static struct calibration_set_s calibration[3] = {
    {
        .Zshorted = 0.0 + 0.0 * I,
        .Zopened = 1000000000.0 + 0.0 * I,
        .phase_i = 0,
        .phase_u = 0
    },
    {
        .Zshorted = 0.0 + 0.0 * I,
        .Zopened = 1000000000.0 + 0.0 * I,
        .phase_i = 0,
        .phase_u = 0
    },
    {
        .Zshorted = 0.0 + 0.0 * I,
        .Zopened = 1000000000.0 + 0.0 * I,
        .phase_i = 0,
        .phase_u = 0
    }
};

// Ranges
struct range_Kx {
    float Ku;
    enum pga_gains Gu;

    float Ki;
    enum pga_gains Gi;

    uint32_t relaxation_time_i_ms;
    uint32_t relaxation_time_u_ms;
};

static struct range_Kx ranges[] = {
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 0.001, .Gi = PGA_GAIN_1000, .relaxation_time_i_ms = 50  , .relaxation_time_u_ms = 10},
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 0.01, .Gi = PGA_GAIN_100,   .relaxation_time_i_ms = 20  , .relaxation_time_u_ms = 10},
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 0.1, .Gi = PGA_GAIN_10,     .relaxation_time_i_ms = 10  , .relaxation_time_u_ms = 10},
    {.Ku = 1, .Gu = PGA_GAIN_1, .Ki = 1, .Gi = PGA_GAIN_1,        .relaxation_time_i_ms = 10   , .relaxation_time_u_ms = 10},
    {.Ku = 0.1, .Gu = PGA_GAIN_10, .Ki = 1, .Gi = PGA_GAIN_1,     .relaxation_time_i_ms = 10   , .relaxation_time_u_ms = 10},
    {.Ku = 0.01, .Gu = PGA_GAIN_100, .Ki = 1, .Gi = PGA_GAIN_1,   .relaxation_time_i_ms = 10   , .relaxation_time_u_ms = 20},
    {.Ku = 0.001, .Gu = PGA_GAIN_1000, .Ki = 1, .Gi = PGA_GAIN_1, .relaxation_time_i_ms = 10   , .relaxation_time_u_ms = 50}
};
#define RANGE_MAX (sizeof(ranges) / sizeof(struct range_Kx))

// Measurements params
static float filt_k = 0.5;
static uint8_t range = 3; // Initial range Ku = 1, Ki = 1
static bool is_autorange_enabled = false;
static uint32_t measurement_log_remaining = 0;
//static enum freq_n {FREQ_100Hz = 100, FREQ_1kHz = 1000, FREQ_10kHz = 10000} freq = FREQ_100Hz;
static enum freq_index {FREQ_IDX_100Hz = 0, FREQ_IDX_1kHz, FREQ_IDX_10kHz} freq_idx = FREQ_IDX_100Hz;
static uint32_t test_freq_set[] = {100, 1000, 10000};

// Autorange
#define UI_MAX 4000000.0F
static int32_t u_max, i_max;

// Topic data
static struct measurement_result_topic_s topic_descr;
// Topic for commands
#define CMD_QUEUE_LEN 4
static struct topic_subs_s cmd_topic;
static QueueHandle_t cmd_queue = NULL;

// Shared by one-shot captures; kept off the measurement task's stack.
static int32_t raw_adc_buffer[MEAS_RAW_ADC_MAX_SAMPLES];
static int measure_i(int32_t *buffer, uint32_t samples_count);
static int measure_u(int32_t *buffer, uint32_t samples_count);

static void dump_raw_adc(bool current, uint32_t count)
{
    if (count == 0 || count > MEAS_RAW_ADC_MAX_SAMPLES) {
        console_logger_message(LOG_LVL_HIGH, "ADC_RAW", "Invalid sample count");
        return;
    }

    int ret = current ? measure_i(raw_adc_buffer, count) : measure_u(raw_adc_buffer, count);
    if (ret != 0) {
        console_logger_message(LOG_LVL_HIGH, "ADC_RAW", "Capture failed");
        return;
    }

    console_dump_adc_buffer(current ? 'i' : 'u', raw_adc_buffer, count);
}

static void parse_commands(void)
{
    struct measurement_cmd_topic_s cmd;
    double complex temp;

    if (xQueueReceive(cmd_queue, &cmd, 0) == pdPASS) {
        switch (cmd.data.cmd_code) {
            case MEAS_CMD_CODE_FREQ100:
                freq_idx = FREQ_IDX_100Hz;
                adc_set_sampling_rate(ADC_SAMPLING_RATE_1kHz);
                wave_generator_set_frequency_100Hz();
                break;
            case MEAS_CMD_CODE_FREQ1k:
                freq_idx = FREQ_IDX_1kHz;
                adc_set_sampling_rate(ADC_SAMPLING_RATE_10kHz);
                wave_generator_set_frequency_1kHz();
                break;

            case MEAS_CMD_CODE_FREQ10k:
                freq_idx = FREQ_IDX_10kHz;
                adc_set_sampling_rate(ADC_SAMPLING_RATE_100kHz);
                wave_generator_set_frequency_10kHz();
                break;

            case MEAS_CMD_CODE_VOLTAGE_1V:
                wave_generator_set_amplitude(1000);
            break;

            case MEAS_CMD_CODE_VOLTAGE_100mV:
                wave_generator_set_amplitude(100);
            break;

            case MEAS_CMD_CODE_OFFSET_OFF:
                wave_generator_set_offset(false);
                break;

            case MEAS_CMD_CODE_OFFSET_ON:
                wave_generator_set_offset(true);
                break;

            case MEAS_CMD_CODE_RANGE_1:
            case MEAS_CMD_CODE_RANGE_2:
            case MEAS_CMD_CODE_RANGE_3:
            case MEAS_CMD_CODE_RANGE_4:
            case MEAS_CMD_CODE_RANGE_5:
            case MEAS_CMD_CODE_RANGE_6:
            case MEAS_CMD_CODE_RANGE_7:
                is_autorange_enabled = false;
                range = (cmd.data.cmd_code - MEAS_CMD_CODE_RANGE_1) >> MEAS_CMD_RANGE_BIT_POS;
                break;

            case MEAS_CMD_CODE_RANGE_AUTO:
                is_autorange_enabled = true;
                break;

            case MEAS_CMD_CODE_CALIBRATE_VOLT_PHASE:
                calibration[freq_idx].phase_u = -carg(cplx_raw_u) + carg(cplx_raw_i);
                temp = phase_correction(cplx_raw_u, calibration[freq_idx].phase_u);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Volt Im: %f Re: %f Ph: %f",
                    cimag(cplx_raw_u),
                    creal(cplx_raw_u),
                    calibration[freq_idx].phase_u);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Calibrated Volt Im: %f Re %f", cimag(temp), creal(temp));
                break;

            case MEAS_CMD_CODE_CALIBRATE_CURRENT_PHASE:
                calibration[freq_idx].phase_i = -carg(cplx_raw_i);
                temp = phase_correction(cplx_raw_i, calibration[freq_idx].phase_i);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Current Im: %f Re: %f Ph: %f",
                    cimag(cplx_raw_i),
                    creal(cplx_raw_i),
                    calibration[freq_idx].phase_i);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Calibrated Volt Im: %f Re %f", cimag(temp), creal(temp));
                break;

            case MEAS_CMD_CODE_CALIBRATE_OPEN:
                impedance_calc_Z(Rr, &complex_ui_filtered, &calibration[freq_idx].Zopened);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Open cal Re: %f Im: %f", creal(calibration[freq_idx].Zopened));
                break;

            case MEAS_CMD_CODE_CALIBRATE_CLOSED:
                impedance_calc_Z(Rr, &complex_ui_filtered, &calibration[freq_idx].Zshorted);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Short cal Re: %f Im: %f", creal(calibration[freq_idx].Zshorted), cimag(calibration[freq_idx].Zshorted));
                break;

            case MEAS_CMD_CODE_FILTER_COEFF:
                filt_k = cmd.data.parameter / 1000.0;
                break;

            case MEAS_CMD_CODE_LOG_COUNT:
                measurement_log_remaining = cmd.data.parameter;
                break;

            case MEAS_CMD_CODE_ADC_RAW_I:
            case MEAS_CMD_CODE_ADC_RAW_U:
                dump_raw_adc(cmd.data.cmd_code == MEAS_CMD_CODE_ADC_RAW_I, cmd.data.parameter);
                break;

            default:
                break;
        }
    }
}

static void on_cmd_data_cb(struct topic_message_s* msg)
{
    xQueueSend(cmd_queue, msg->p_data, 0);
}

// Blocks thread until samples are taken
static int measure_i(int32_t *buffer, uint32_t samples_count)
{
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(PGA_MUX_I);

    vTaskDelay(10);
    pga_set_gain(ranges[range].Gi);

    wave_generator_start();
    int ret = adc_data_collect(buffer, samples_count);
    wave_generator_stop();
    return ret;
}

// Blocks thread until samples are taken
static int measure_u(int32_t *buffer, uint32_t samples_count)
{
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(PGA_MUX_U);

    vTaskDelay(10);
    pga_set_gain(ranges[range].Gu);

    wave_generator_start();
    int ret = adc_data_collect(buffer, samples_count);
    wave_generator_stop();
    return ret;
}

static void filter_lp(double complex* out, double complex in, float alpha)
{
    *out = *out * (1.0 - alpha) + in * alpha;
}

extern int32_t I_integrator, Q_integrator;
static void measure_ui_vectors(void)
{
    // Measure I
    measure_i(NULL, samples_per_measurement);
    cplx_raw_i = (I_integrator + I * Q_integrator) / samples_per_measurement;
    filter_lp(&cplx_raw_i, cplx_raw_i, 0.1);
    i_max = cabs(cplx_raw_i);
    filter_lp(&complex_ui_filtered.current, phase_correction(cplx_raw_i, calibration[freq_idx].phase_i) * ranges[range].Ki, filt_k);

    // Measure U
    measure_u(NULL, samples_per_measurement);
    cplx_raw_u = (I_integrator + I * Q_integrator) / samples_per_measurement;
    filter_lp(&cplx_raw_u, cplx_raw_u, 0.1);
    u_max = cabs(cplx_raw_u);
    filter_lp(&complex_ui_filtered.voltage, phase_correction(cplx_raw_u, calibration[freq_idx].phase_u) * ranges[range].Ku, filt_k);
}

static void measurement_thread_func(void* arg)
{
    wave_generator_init();
    wave_generator_set_frequency_1kHz();

    pga_init();
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(PGA_MUX_U);

    adc_init();
    adc_set_sampling_rate(ADC_SAMPLING_RATE_100kHz);

    topics_subscribe(MEASUREMENT_TOPIC_CMD_NAME, &cmd_topic, on_cmd_data_cb);

    while (1) {
        parse_commands();

        samples_per_measurement = 80 * (test_freq_set[freq_idx] / 100);
        
        measure_ui_vectors();

        if (measurement_log_remaining > 0) {
            console_logger_message(LOG_LVL_HIGH, "MSRMT", "Im I: %f Re I: %f Im U: %f Re U: %f, phi_I: %f, phi_U: %f, delta: %f ",
                cimag(complex_ui_filtered.current),
                creal(complex_ui_filtered.current),
                cimag(complex_ui_filtered.voltage),
                creal(complex_ui_filtered.voltage),
                carg(complex_ui_filtered.current),
                carg(complex_ui_filtered.voltage),
                carg(complex_ui_filtered.current) - carg(complex_ui_filtered.voltage));
            measurement_log_remaining--;
        }

        // Calc
        impedance_calc_params(test_freq_set[freq_idx], Rr, &complex_ui_filtered,
            &calibration[freq_idx], &topic_descr.data.imp_params);

        // Publish calculated result
        topic_descr.data.measurement_params.freq = test_freq_set[freq_idx];
        topic_descr.data.measurement_params.range.n = range + 1;
        topic_descr.data.measurement_params.range.autorange = is_autorange_enabled;
        {
            struct topic_message_s msg;
            msg.len = sizeof(topic_descr.data);
            msg.p_data = (void*)&topic_descr.data;
            topics_publish(MEASUREMENT_TOPIC_RESULT_NAME, &msg);
        }

        // Autorange
        if (is_autorange_enabled) {
            if (u_max > UI_MAX) {
                if (range != 0) range--;
            } else {
                if (u_max < (UI_MAX / 10)) {
                    if (range < (RANGE_MAX - 1)) {
                        range++;
                    }
                }
            }

            if (i_max > UI_MAX) {
                if (range < (RANGE_MAX - 1)) {
                    range++;
                }
            } else {
                if (i_max < (UI_MAX / 10)) {
                    if (range > 0) range--;
                }
            }
        }
    }
}

void measurement_thread_create(void)
{
    xTaskCreateStatic(measurement_thread_func, "MSRMT", configMINIMAL_STACK_SIZE * 4, NULL, configMAX_PRIORITIES - 1, \
        measurement_task_stack, &measurement_task_h);

    cmd_queue = xQueueCreate(CMD_QUEUE_LEN, MEASUREMENT_TOPIC_CMD_SIZE);
}
