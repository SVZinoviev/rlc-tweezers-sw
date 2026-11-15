#include "measurement_thread.h"

#include <math.h>
#include <string.h>

#include "program-modules/ipc/topics.h"
#include "measurement_adc.h"
#include "pga.h"
#include "wave_generator.h"
#include "impedance_calc.h"
#include "console.h"
#include "calibration_storage.h"

// OS related
#include "FreeRTOS.h"
#include "task.h"

// Task
static StaticTask_t measurement_task_h;
#define MEASUREMENT_TASK_STACK_SIZE (configMINIMAL_STACK_SIZE * 8)
static StackType_t measurement_task_stack[MEASUREMENT_TASK_STACK_SIZE];

// Measurement calcs related
// Samples per measurement
#define Rr       1600
static uint32_t samples_per_measurement;
static struct impedance_ui_comp_s complex_ui_filtered;
static double complex cplx_raw_i, cplx_raw_u;
static struct calibration_data_s calibration_data;
static struct calibration_run_s calibration_run;
static bool calibration_loaded;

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
static uint8_t range = 3; // Initial range Ku = 1, Ki = 1
static bool is_autorange_enabled = false;
// Keep both inputs disconnected during every capture when inspecting PGA/ADC noise.
static bool is_mux_enabled = true;
static uint32_t measurement_log_remaining = 0;
static enum freq_index {FREQ_IDX_100Hz = 0, FREQ_IDX_1kHz, FREQ_IDX_10kHz} freq_idx = FREQ_IDX_100Hz;
static uint32_t test_freq_set[] = {100, 1000, 10000};
// Measurements for one integration should be multiple of 8.
// 8 samples per period
static uint32_t samples_per_meas_lut[] = {320, 3200, 25600};
static uint16_t amplitude_code = WAVEGEN_AMPLITUDE_1V_CODE;
static bool offset_enabled;
static struct {
    uint8_t frequency_index;
    uint8_t range;
    bool autorange;
    uint16_t amplitude_code;
    bool offset;
    bool valid;
} settings_before_calibration;

// Autorange
#define UI_MAX 4000000.0F
static int32_t u_max, i_max;

// Topic data
static struct measurement_result_topic_s topic_descr;
// Topic for commands
#define CMD_QUEUE_LEN 8
static struct topic_subs_s cmd_topic;
static QueueHandle_t cmd_queue = NULL;

// Shared by one-shot captures; kept off the measurement task's stack.
static int32_t raw_adc_buffer[MEAS_RAW_ADC_MAX_SAMPLES];
static int measure_i(int32_t *buffer, uint32_t samples_count);
static int measure_u(int32_t *buffer, uint32_t samples_count);

static void set_measurement_frequency(unsigned index)
{
    freq_idx = index;
    switch (index) {
        case 0: adc_set_sampling_rate(ADC_SAMPLING_RATE_800Hz); wave_generator_set_frequency_100Hz(); break;
        case 1: adc_set_sampling_rate(ADC_SAMPLING_RATE_8kHz); wave_generator_set_frequency_1kHz(); break;
        case 2: adc_set_sampling_rate(ADC_SAMPLING_RATE_80kHz); wave_generator_set_frequency_10kHz(); break;
    }
    memset(&complex_ui_filtered, 0, sizeof(complex_ui_filtered));
}

static void start_calibration(enum calibration_mode mode)
{
    if (calibration_is_active(&calibration_run)) {
        return;
    }

    settings_before_calibration.frequency_index = freq_idx;
    settings_before_calibration.range = range;
    settings_before_calibration.autorange = is_autorange_enabled;
    settings_before_calibration.amplitude_code = amplitude_code;
    settings_before_calibration.offset = offset_enabled;
    settings_before_calibration.valid = true;

    calibration_start(&calibration_run, mode);

    is_autorange_enabled = false;
    range = calibration_run.range;
    amplitude_code = WAVEGEN_AMPLITUDE_1V_CODE;
    offset_enabled = false;

    wave_generator_set_amplitude_code(amplitude_code);
    wave_generator_set_offset(offset_enabled);
    set_measurement_frequency(0);
    console_logger_message(LOG_LVL_HIGH, "CAL", "%s calibration started", mode == CALIBRATION_OPEN ? "Open" : "Closed");
}

static void restore_measurement_settings(void)
{
    if (!settings_before_calibration.valid) {
        return;
    }

    range = settings_before_calibration.range;
    is_autorange_enabled = settings_before_calibration.autorange;
    amplitude_code = settings_before_calibration.amplitude_code;
    offset_enabled = settings_before_calibration.offset;

    wave_generator_set_amplitude_code(amplitude_code);
    wave_generator_set_offset(offset_enabled);
    set_measurement_frequency(settings_before_calibration.frequency_index);
    settings_before_calibration.valid = false;
}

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
        if (calibration_is_active(&calibration_run) &&
            cmd.data.cmd_code != MEAS_CMD_CODE_CALIBRATE_CANCEL && cmd.data.cmd_code != MEAS_CMD_CODE_LOG_COUNT) {
            console_logger_message(LOG_LVL_HIGH, "CAL", "Calibration busy; command ignored");
            return;
        }
        if (!is_mux_enabled &&
            (cmd.data.cmd_code == MEAS_CMD_CODE_CALIBRATE_OPEN ||
             cmd.data.cmd_code == MEAS_CMD_CODE_CALIBRATE_CLOSED ||
             cmd.data.cmd_code == MEAS_CMD_CODE_CALIBRATE_VOLT_PHASE ||
             cmd.data.cmd_code == MEAS_CMD_CODE_CALIBRATE_CURRENT_PHASE)) {
            console_logger_message(LOG_LVL_HIGH, "CAL", "Enable MUX before calibration");
            return;
        }
        switch (cmd.data.cmd_code) {
            case MEAS_CMD_CODE_FREQ100:
                set_measurement_frequency(FREQ_IDX_100Hz);
                break;
            case MEAS_CMD_CODE_FREQ1k:
                set_measurement_frequency(FREQ_IDX_1kHz);
                break;

            case MEAS_CMD_CODE_FREQ10k:
                set_measurement_frequency(FREQ_IDX_10kHz);
                break;

            case MEAS_CMD_CODE_VOLTAGE_1V:
                amplitude_code = WAVEGEN_AMPLITUDE_1V_CODE;
                wave_generator_set_amplitude_code(amplitude_code);
            break;

            case MEAS_CMD_CODE_VOLTAGE_100mV:
                amplitude_code = WAVEGEN_AMPLITUDE_100mV_CODE;
                wave_generator_set_amplitude_code(amplitude_code);
            break;

            case MEAS_CMD_CODE_AMPLITUDE:
                if (cmd.data.parameter > WAVEGEN_MAX_AMPLITUDE_CODE) {
                    console_logger_message(LOG_LVL_HIGH, "WGEN", "Invalid amplitude; expected 0..4095");
                    break;
                }
                amplitude_code = (uint16_t)cmd.data.parameter;
                wave_generator_set_amplitude_code(amplitude_code);
                console_logger_message(LOG_LVL_HIGH, "WGEN", "Amplitude code: %u", (unsigned)amplitude_code);
                break;

            case MEAS_CMD_CODE_OFFSET_OFF:
                offset_enabled = false;
                wave_generator_set_offset(offset_enabled);
                break;

            case MEAS_CMD_CODE_OFFSET_ON:
                offset_enabled = true;
                wave_generator_set_offset(offset_enabled);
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
                if (!is_mux_enabled) {
                    console_logger_message(LOG_LVL_HIGH, "MUX", "Enable MUX before autorange");
                    break;
                }
                is_autorange_enabled = true;
                break;

            case MEAS_CMD_CODE_CALIBRATE_VOLT_PHASE:
                calibration_data.sets[freq_idx].phase_u = -carg(cplx_raw_u) + carg(cplx_raw_i);
                temp = phase_correction(cplx_raw_u, calibration_data.sets[freq_idx].phase_u);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Volt Im: %f Re: %f Ph: %f",
                    cimag(cplx_raw_u),
                    creal(cplx_raw_u),
                    calibration_data.sets[freq_idx].phase_u);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Calibrated Volt Im: %f Re %f", cimag(temp), creal(temp));
                break;

            case MEAS_CMD_CODE_CALIBRATE_CURRENT_PHASE:
                calibration_data.sets[freq_idx].phase_i = -carg(cplx_raw_i);
                temp = phase_correction(cplx_raw_i, calibration_data.sets[freq_idx].phase_i);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Current Im: %f Re: %f Ph: %f",
                    cimag(cplx_raw_i),
                    creal(cplx_raw_i),
                    calibration_data.sets[freq_idx].phase_i);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Calibrated Volt Im: %f Re %f", cimag(temp), creal(temp));
                break;

            case MEAS_CMD_CODE_CALIBRATE_OPEN:
                start_calibration(CALIBRATION_OPEN);
                break;

            case MEAS_CMD_CODE_CALIBRATE_CLOSED:
                start_calibration(CALIBRATION_CLOSED);
                break;

            case MEAS_CMD_CODE_CALIBRATE_CANCEL:
                if (calibration_is_active(&calibration_run)) {
                    calibration_run.status.state = CALIBRATION_CANCELLED;
                    restore_measurement_settings();
                }
                break;

            case MEAS_CMD_CODE_LOG_COUNT:
                measurement_log_remaining = cmd.data.parameter;
                break;

            case MEAS_CMD_CODE_ADC_RAW_I:
            case MEAS_CMD_CODE_ADC_RAW_U:
                dump_raw_adc(cmd.data.cmd_code == MEAS_CMD_CODE_ADC_RAW_I, cmd.data.parameter);
                break;

            case MEAS_CMD_CODE_MUX_ON:
                is_mux_enabled = true;
                console_logger_message(LOG_LVL_HIGH, "MUX", "Automatic I/U switching enabled");
                break;

            case MEAS_CMD_CODE_MUX_OFF:
                is_mux_enabled = false;
                is_autorange_enabled = false;
                pga_set_mux(PGA_MUX_DISABLE);
                console_logger_message(LOG_LVL_HIGH, "MUX", "Inputs disconnected; autorange disabled");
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
    pga_set_mux(is_mux_enabled ? PGA_MUX_I : PGA_MUX_DISABLE);
    pga_set_gain(ranges[range].Gi);
    vTaskDelay(10);

    wave_generator_start();
    int ret = adc_data_collect(buffer, samples_count);
    wave_generator_stop();
    return ret;
}

// Blocks thread until samples are taken
static int measure_u(int32_t *buffer, uint32_t samples_count)
{
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(is_mux_enabled ? PGA_MUX_U : PGA_MUX_DISABLE);
    pga_set_gain(ranges[range].Gu);
    vTaskDelay(10);

    wave_generator_start();
    int ret = adc_data_collect(buffer, samples_count);
    wave_generator_stop();
    return ret;
}

static void filter_lp(double complex* out, double complex in, float alpha)
{
    *out = *out * (1.0 - alpha) + in * alpha;
}

static void measure_ui_vectors(void)
{
    int64_t in_phase, quadrature;
    // Measure I
    measure_i(NULL, samples_per_measurement);
    adc_get_iq(&in_phase, &quadrature);
    cplx_raw_i = ((double)in_phase + I * (double)quadrature) / samples_per_measurement;
    i_max = cabs(cplx_raw_i);
    complex_ui_filtered.current = phase_correction(cplx_raw_i, calibration_data.sets[freq_idx].phase_i) * ranges[range].Ki;

    // Measure U
    measure_u(NULL, samples_per_measurement);
    adc_get_iq(&in_phase, &quadrature);
    cplx_raw_u = ((double)in_phase + I * (double)quadrature) / samples_per_measurement;
    u_max = cabs(cplx_raw_u);
    complex_ui_filtered.voltage = phase_correction(cplx_raw_u, calibration_data.sets[freq_idx].phase_u) * ranges[range].Ku;
}

static void publish_measurement(void)
{
    topic_descr.data.calibration = calibration_run.status;
    struct topic_message_s msg = { .len = sizeof(topic_descr.data), .p_data = &topic_descr.data };
    topics_publish(MEASUREMENT_TOPIC_RESULT_NAME, &msg);
}

static void process_calibration(void)
{
    if (!calibration_is_active(&calibration_run)) return;
    struct impedance_ui_comp_s ui = {
        .voltage = phase_correction(cplx_raw_u, calibration_data.sets[freq_idx].phase_u) * ranges[range].Ku,
        .current = phase_correction(cplx_raw_i, calibration_data.sets[freq_idx].phase_i) * ranges[range].Ki
    };
    calibration_observe(&calibration_run, &ui, cabs(cplx_raw_u), cabs(cplx_raw_i));
    if (calibration_run.status.state == CALIBRATION_SAVING) {
        publish_measurement();
        struct calibration_data_s candidate = calibration_data;
        unsigned index = calibration_run.status.frequency_index;
        if (calibration_run.status.mode == CALIBRATION_OPEN) {
            candidate.sets[index].Zopened = calibration_run.result;
            candidate.valid_mask |= CALIBRATION_OPEN_VALID(index);
        } else {
            candidate.sets[index].Zshorted = calibration_run.result;
            candidate.valid_mask |= CALIBRATION_CLOSED_VALID(index);
        }
        bool success = calibration_storage_save(&candidate);
        if (success) calibration_data = candidate;
        console_logger_message(LOG_LVL_HIGH, "CAL", "%lu Hz: Re=%f Im=%f, flash %s",
            (unsigned long)test_freq_set[index], creal(calibration_run.result), cimag(calibration_run.result), success ? "saved" : "failed");
        calibration_saved(&calibration_run, success);
    }
    if (calibration_is_active(&calibration_run)) {
        range = calibration_run.range;
        if ((unsigned)freq_idx != calibration_run.status.frequency_index) set_measurement_frequency(calibration_run.status.frequency_index);
    } else {
        console_logger_message(LOG_LVL_HIGH, "CAL", "Calibration finished, state=%u", (unsigned)calibration_run.status.state);
        restore_measurement_settings();
    }
}

static void measurement_thread_func(void* arg)
{
    wave_generator_init();

    pga_init();
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(PGA_MUX_U);

    adc_init();
    set_measurement_frequency(freq_idx);
    console_logger_message(LOG_LVL_HIGH, "CAL", "Startup: %s, valid mask=0x%02lx",
        calibration_loaded ? "loaded from flash" : "using defaults", (unsigned long)calibration_data.valid_mask);

    topics_subscribe(MEASUREMENT_TOPIC_CMD_NAME, &cmd_topic, on_cmd_data_cb);

    while (1) {
        parse_commands();

        samples_per_measurement = samples_per_meas_lut[freq_idx];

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
            &calibration_data.sets[freq_idx], &topic_descr.data.imp_params);

        // Calibration consumes unfiltered vectors at the frequency/range just measured.
        topic_descr.data.measurement_params.freq = test_freq_set[freq_idx];
        topic_descr.data.measurement_params.range.n = range + 1;
        topic_descr.data.measurement_params.range.autorange = is_autorange_enabled;
        topic_descr.data.measurement_params.test_voltage = amplitude_code == WAVEGEN_AMPLITUDE_1V_CODE;
        bool was_calibrating = calibration_is_active(&calibration_run);
        process_calibration();
        publish_measurement();

        // Autorange
        if (is_autorange_enabled && !was_calibrating) {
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
    calibration_loaded = calibration_storage_load(&calibration_data);
    xTaskCreateStatic(measurement_thread_func, "MSRMT", MEASUREMENT_TASK_STACK_SIZE, NULL, configMAX_PRIORITIES - 1, \
        measurement_task_stack, &measurement_task_h);

    cmd_queue = xQueueCreate(CMD_QUEUE_LEN, MEASUREMENT_TOPIC_CMD_SIZE);
}
