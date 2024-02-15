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
static StackType_t measurement_task_stack[configMINIMAL_STACK_SIZE * 4];

// Measurement calcs related
// Samples per measurement
#define ELEMENTS 1000
#define Rr       1600
static int32_t raw_data_i_array[ELEMENTS];
static int32_t raw_data_u_array[ELEMENTS];
static struct meas_data_s raw_data;
static struct impedance_ui_comp_s complex_ui_filtered;
static double complex complex_measurement;
static struct calibration_set_s calibration = {
    .Zshorted = 0.0 + 0.0 * I,
    .Zopened = 1000000000.0 + 0.0 * I };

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
    {.Ku = 0.001, .Gu = PGA_GAIN_1000, .Ki = 1, .Gi = PGA_GAIN_1}
};
#define RANGE_MAX (sizeof(ranges) / sizeof(struct range_Kx))

// Measurements params
static float filt_k = 1.0;
static uint8_t range = 3; // Initial range Ku = 1, Ki = 1
static bool is_autorange_enabled = false;
static enum freq_n {FREQ_100Hz = 100, FREQ_1kHz = 1000, FREQ_10kHz = 10000} freq = FREQ_10kHz;
static float phase_i = 0, phase_u = 0;

// Autorange
#define UI_MAX 4194304.0F
static int32_t u_max, i_max;

// Topic data
static struct measurement_result_topic_s topic_descr;
// Topic for commands
#define CMD_QUEUE_LEN 4
static struct topic_subs_s cmd_topic;
static QueueHandle_t cmd_queue = NULL;


static void set_frequency(enum freq_n freq)
{
    switch(freq) {
        case FREQ_100Hz:
            wave_generator_set_frequency_100Hz();
        break;

        case FREQ_1kHz:
            wave_generator_set_frequency_1kHz();
        break;

        case FREQ_10kHz:
            wave_generator_set_frequency_10kHz();
        break;
    }
}

static void parse_commands(void)
{
    struct measurement_cmd_topic_s cmd;

    if (xQueueReceive(cmd_queue, &cmd, 0) == pdPASS) {
        switch (cmd.data.cmd_code) {
            case MEAS_CMD_CODE_FREQ100:
                freq = FREQ_100Hz;
                wave_generator_set_frequency_100Hz();
                break;
            case MEAS_CMD_CODE_FREQ1k:
                freq = FREQ_1kHz;
                wave_generator_set_frequency_1kHz();
                break;

            case MEAS_CMD_CODE_FREQ10k:
                freq = FREQ_10kHz;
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
                raw_data.raw_data = raw_data_u_array;
                impedance_calc_im_re(&raw_data, &complex_measurement, 0);
                phase_u = carg(complex_measurement);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Volt Im: %f Re: %f Ph: %f",
                    cimag(complex_measurement),
                    creal(complex_measurement),
                    phase_u);
                break;

            case MEAS_CMD_CODE_CALIBRATE_CURRENT_PHASE:
                raw_data.raw_data = raw_data_i_array;
                impedance_calc_im_re(&raw_data, &complex_measurement, 0);
                phase_i = carg(complex_measurement);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Current Im: %f Re: %f Ph: %f",
                    cimag(complex_measurement),
                    creal(complex_measurement),
                    phase_i);
                break;

            case MEAS_CMD_CODE_CALIBRATE_OPEN:
                impedance_calc_Z(Rr, &complex_ui_filtered, &calibration.Zopened);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Open cal Re: %f Im: %f", creal(calibration.Zopened));
                break;

            case MEAS_CMD_CODE_CALIBRATE_CLOSED:
                impedance_calc_Z(Rr, &complex_ui_filtered, &calibration.Zshorted);
                console_logger_message(LOG_LVL_HIGH, "MSRMT", "Short cal Re: %f Im: %f", creal(calibration.Zshorted), cimag(calibration.Zshorted));
                break;

            case MEAS_CMD_CODE_FILTER_COEFF:
                filt_k = cmd.data.parameter / 1000.0;
                break;

            default:
                break;
        }
    }
}

static int32_t find_max_in_raw_array(int32_t* raw_data, size_t array_size)
{
    int32_t max = INT32_MIN;

    for (int i = 0; i < array_size; i++) {
        if (max < raw_data[i]) {
            max = raw_data[i];
        }
    }

    return max;
}

static void on_cmd_data_cb(struct topic_message_s* msg)
{
    xQueueSend(cmd_queue, msg->p_data, 0);
}

static void measure_i(void)
{
    pga_set_gain(PGA_GAIN_1);
    vTaskDelay(1);
    pga_set_mux(PGA_MUX_I);
    vTaskDelay(1);
    pga_set_gain(ranges[range].Gi);
    vTaskDelay(10);

    wave_generator_start();
    adc_data_collect(raw_data_i_array, ELEMENTS);
    wave_generator_stop();
}

static void measure_u(void)
{
    pga_set_gain(PGA_GAIN_1);
    vTaskDelay(1);
    pga_set_mux(PGA_MUX_U);
    vTaskDelay(1);
    pga_set_gain(ranges[range].Gu);
    vTaskDelay(10);

    wave_generator_start();
    adc_data_collect(raw_data_u_array, ELEMENTS);
    wave_generator_stop();
}

static void filter(double complex* out, double complex in, float alpha)
{
    *out = *out * (1.0 - alpha) + in * alpha;
}

static void measurement_thread_func(void* arg)
{
    wave_generator_init();
    wave_generator_set_frequency_1kHz();
    wave_generator_stop();

    pga_init();
    pga_set_gain(PGA_GAIN_1);
    pga_set_mux(PGA_MUX_U);

    adc_init();
    adc_set_sampling_rate(ADC_SAMPLING_RATE_50kHz);

    topics_subscribe(MEASUREMENT_TOPIC_CMD_NAME, &cmd_topic, on_cmd_data_cb);

    raw_data.samples_count = ELEMENTS;

    set_frequency(freq);

    while (1) {
        parse_commands();

        // Measure U
        measure_u();

        // Measure I
        measure_i();

        raw_data.samples_per_repiod = 50000 / freq;

        // Calculate Complex Voltage components, filter
        raw_data.raw_data = raw_data_u_array;
        impedance_calc_im_re(&raw_data, &complex_measurement, phase_u);
        u_max = find_max_in_raw_array(raw_data_u_array, ELEMENTS);
        filter(&complex_ui_filtered.voltage, complex_measurement * ranges[range].Ku, filt_k);

        // Calculate Complex Current components, filter
        raw_data.raw_data = raw_data_i_array;
        impedance_calc_im_re(&raw_data, &complex_measurement, phase_i);
        i_max = find_max_in_raw_array(raw_data_i_array, ELEMENTS);
        filter(&complex_ui_filtered.current, complex_measurement * ranges[range].Ki, filt_k);

        // Calc
        impedance_calc_params(freq, Rr, &complex_ui_filtered,
            &calibration, &topic_descr.data.imp_params);

        // Publish calculated result
        topic_descr.data.measurement_params.freq = freq;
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
