#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../src/app/console.c"
#include "../src/app/measurement_thread.c"

static struct measurement_cmd_topic_s queued_command;
static bool command_pending;
static enum pga_mux selected_mux = PGA_MUX_U;
static enum pga_gains selected_gain = PGA_GAIN_1;
static unsigned mux_connections;
static bool generator_running;
static unsigned captures;
static enum pga_mux captured_mux;
static enum pga_gains captured_gain;
static char serial_output[4096];
static size_t serial_length;
static char last_log[256];
static uint16_t applied_amplitude = WAVEGEN_AMPLITUDE_1V_CODE;

int USART1_tx(const char* buffer, size_t length)
{
    assert(serial_length + length < sizeof(serial_output));
    memcpy(serial_output + serial_length, buffer, length);
    serial_length += length;
    serial_output[serial_length] = '\0';
    return 0;
}

void log_va_message(enum log_level_n level, const char* module,
                    const char* format, va_list args)
{
    (void)level;
    (void)module;
    vsnprintf(last_log, sizeof(last_log), format, args);
}

int topics_publish(const char* topic, struct topic_message_s* message)
{
    assert(strcmp(topic, MEASUREMENT_TOPIC_CMD_NAME) == 0);
    assert(message->len == MEASUREMENT_TOPIC_CMD_SIZE);
    on_cmd_data_cb(message);
    return TOPIC_OK;
}

int xQueueSend(QueueHandle_t queue, const void* data, unsigned ticks)
{
    (void)queue;
    (void)ticks;
    assert(!command_pending);
    memcpy(&queued_command, data, sizeof(queued_command));
    command_pending = true;
    return pdPASS;
}

int xQueueReceive(QueueHandle_t queue, void* data, unsigned ticks)
{
    (void)queue;
    (void)ticks;
    if (!command_pending) {
        return pdFALSE;
    }
    memcpy(data, &queued_command, sizeof(queued_command));
    command_pending = false;
    return pdPASS;
}

void pga_set_mux(enum pga_mux mux)
{
    selected_mux = mux;
    if (mux != PGA_MUX_DISABLE) {
        mux_connections++;
    }
}

void pga_set_gain(enum pga_gains gain)
{
    selected_gain = gain;
}

void vTaskDelay(unsigned ticks)
{
    (void)ticks;
}

void wave_generator_start(void)
{
    generator_running = true;
}

void wave_generator_stop(void)
{
    generator_running = false;
}

int adc_data_collect(int32_t* buffer, uint32_t samples)
{
    assert(generator_running);
    assert(samples > 0);
    captures++;
    captured_mux = selected_mux;
    captured_gain = selected_gain;
    if (buffer != NULL) {
        for (uint32_t i = 0; i < samples; i++) {
            buffer[i] = (int32_t)i - 4;
        }
    }
    return 0;
}

int adc_set_sampling_rate(enum adc_sampling_rate rate)
{
    (void)rate;
    return 0;
}

void wave_generator_set_frequency_100Hz(void) {}
void wave_generator_set_frequency_1kHz(void) {}
void wave_generator_set_frequency_10kHz(void) {}

void wave_generator_set_amplitude_code(uint16_t code)
{
    assert(!generator_running);
    applied_amplitude = code;
}

void wave_generator_set_offset(bool enabled)
{
    (void)enabled;
}

double complex phase_correction(double complex vector, float phase)
{
    return vector * cexp(I * phase);
}

static void parse_console(const char* command)
{
    char buffer[128];
    snprintf(buffer, sizeof(buffer), "%s", command);
    serial_length = 0;
    serial_output[0] = '\0';
    last_log[0] = '\0';
    commands_parser_parse_buffer(buffer);
}

static void execute(const char* command)
{
    unsigned connections_before = mux_connections;
    parse_console(command);
    assert(command_pending);
    // The console task only queues commands; hardware belongs to measurement.
    assert(mux_connections == connections_before);
    parse_commands();
    assert(!command_pending);
}

static void expect_capture(bool current, enum pga_mux mux, enum pga_gains gain)
{
    unsigned before = captures;
    int result = current ? measure_i(NULL, 8) : measure_u(NULL, 8);
    assert(result == 0);
    assert(captures == before + 1);
    assert(captured_mux == mux);
    assert(captured_gain == gain);
    assert(!generator_running);
}

static void test_amplitude_commands(void)
{
    const char* invalid[] = {
        "amplitude", "amplitude -1", "amplitude 4096", "amplitude 1.5",
        "amplitude 20x", "amplitude 4294967296", "amplitude 1 extra",
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        parse_console(invalid[i]);
        assert(!command_pending);
        assert(strncmp(serial_output, "Usage: amplitude", 16) == 0);
    }
    const uint16_t valid[] = {0, 1, 1365, 2730, 4095};
    for (size_t i = 0; i < sizeof(valid) / sizeof(valid[0]); i++) {
        char command[32];
        snprintf(command, sizeof(command), "amplitude %u", (unsigned)valid[i]);
        execute(command);
        assert(applied_amplitude == valid[i] && amplitude_code == valid[i]);
        snprintf(command, sizeof(command), "Amplitude code: %u", (unsigned)valid[i]);
        assert(strcmp(last_log, command) == 0);
    }
    // Validate queued messages independently of the console's input checks.
    queued_command.data.cmd_code = MEAS_CMD_CODE_AMPLITUDE;
    queued_command.data.parameter = 65536;
    command_pending = true;
    parse_commands();
    assert(applied_amplitude == 4095 && amplitude_code == 4095);

    // Calibration temporarily uses 1 V and restores the exact custom DAC span.
    execute("amplitude 1235");
    execute("calibrate o");
    assert(applied_amplitude == WAVEGEN_AMPLITUDE_1V_CODE);
    execute("amplitude 0");
    assert(applied_amplitude == WAVEGEN_AMPLITUDE_1V_CODE);
    assert(strstr(last_log, "Calibration busy") != NULL);
    queued_command.data.cmd_code = MEAS_CMD_CODE_CALIBRATE_CANCEL;
    command_pending = true;
    parse_commands();
    assert(applied_amplitude == 1235 && amplitude_code == 1235);
}

int main(void)
{
    assert(console_set_commands_list(cmd_list) == 0);
    test_amplitude_commands();
    expect_capture(true, PGA_MUX_I, PGA_GAIN_1);
    expect_capture(false, PGA_MUX_U, PGA_GAIN_1);

    const char* invalid[] = {"mux", "mux invalid", "mux off extra", "mux on extra"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        parse_console(invalid[i]);
        assert(!command_pending);
        assert(strncmp(serial_output, "Usage: mux <on|off>", 18) == 0);
        assert(is_mux_enabled);
    }

    execute("range a");
    assert(is_autorange_enabled);
    execute("mux off");
    assert(!is_mux_enabled && !is_autorange_enabled);
    assert(selected_mux == PGA_MUX_DISABLE);
    unsigned connections_before = mux_connections;

    // Repeated I/U acquisitions and settings changes must never reconnect inputs.
    execute("range 1");
    execute("freq 1000");
    execute("amplitude 0");
    assert(!is_mux_enabled && applied_amplitude == 0);
    for (unsigned i = 0; i < 3; i++) {
        expect_capture(true, PGA_MUX_DISABLE, PGA_GAIN_1000);
        expect_capture(false, PGA_MUX_DISABLE, PGA_GAIN_1);
    }
    execute("adc-raw i 8");
    assert(captured_mux == PGA_MUX_DISABLE && captured_gain == PGA_GAIN_1000);
    assert(strstr(serial_output, "ADC_RAW_BEGIN channel=i count=8") != NULL);
    assert(strstr(serial_output, "ADC_RAW_END") != NULL);
    execute("range 7");
    execute("adc-raw u 8");
    assert(captured_mux == PGA_MUX_DISABLE && captured_gain == PGA_GAIN_1000);
    assert(strstr(serial_output, "ADC_RAW_BEGIN channel=u count=8") != NULL);
    execute("meas-log 5");
    assert(measurement_log_remaining == 5);
    execute("range a");
    assert(!is_autorange_enabled);
    assert(strstr(last_log, "Enable MUX") != NULL);

    const char* calibrations[] = {
        "calibrate o", "calibrate c", "calibrate-ph i", "calibrate-ph u",
    };
    struct calibration_data_s before = calibration_data;
    for (size_t i = 0; i < sizeof(calibrations) / sizeof(calibrations[0]); i++) {
        execute(calibrations[i]);
        assert(!calibration_is_active(&calibration_run));
        assert(memcmp(&before, &calibration_data, sizeof(before)) == 0);
        assert(strstr(last_log, "Enable MUX") != NULL);
    }
    assert(mux_connections == connections_before);

    execute("mux on");
    assert(is_mux_enabled && !is_autorange_enabled);
    expect_capture(true, PGA_MUX_I, PGA_GAIN_1);
    expect_capture(false, PGA_MUX_U, PGA_GAIN_1000);
    execute("range a");
    assert(is_autorange_enabled);

    // Disconnecting during a calibration must not invalidate its input standard.
    execute("calibrate o");
    assert(calibration_is_active(&calibration_run));
    execute("mux off");
    assert(is_mux_enabled);
    assert(strstr(last_log, "Calibration busy") != NULL);

    puts("PASS: console MUX control persists across I/U and raw captures, retains "
         "gain selection, restores switching, and protects calibration");
    return 0;
}
