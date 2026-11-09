#include <assert.h>
#include <complex.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>

#include "../src/app/measurement_adc.c"

static unsigned notifications, disabled, dma_starts, configurations, filter_writes;
static unsigned physical_samples;
static unsigned sample_rate_hz;
static enum ads127l11_filter selected_filter;
static int filter_result = ADS127L11_STAT_OK;
static bool interrupt_enabled;
static bool sine_input;
static int32_t constant_input;
static unsigned excitation = 10000;
static double input_phase;
static double input_amplitude = 4000000;

void SPI2_DMA_rx_start(void)
{
    assert(interrupt_enabled);
    dma_starts++;
}
void ext_interrupts_disable(uint32_t line)
{
    assert(line == ADC_EXT_INTERRUPT_LINE);
    disabled++;
    interrupt_enabled = false;
}
void vTaskNotifyGiveFromISR(TaskHandle_t task, BaseType_t* woken)
{
    (void)task;
    *woken = pdFALSE;
    notifications++;
}
void mock_yield_from_isr(BaseType_t woken)
{
    assert(woken == pdFALSE);
}

static void sample(int32_t value)
{
    sample_u.sample = (int32_t)__builtin_bswap32((uint32_t)value << 8);
    adc_data_ready_handler();
}

int ads127l11_init(struct ads127l11_interface* interface)
{
    assert(interface->spi_transmit_receive != NULL);
    return ADS127L11_STAT_OK;
}

int ads127l11_filter_set(enum ads127l11_filter filter)
{
    filter_writes++;
    if (filter_result != ADS127L11_STAT_OK) {
        return filter_result;
    }
    selected_filter = filter;
    switch (filter) {
        case ADS127L11_FILTER_WIDE_OSR128:
            sample_rate_hz = 80000;
            break;
        case ADS127L11_FILTER_SINC4_SINC1_OSR40:
            sample_rate_hz = 8000;
            break;
        case ADS127L11_FILTER_SINC4_SINC1_OSR400:
            sample_rate_hz = 800;
            break;
        default:
            assert(false);
    }
    return filter_result;
}

int ads127l11_buffers_enable(bool enabled)
{
    assert(enabled);
    return ADS127L11_STAT_OK;
}

int ext_interrupts_set_cb(uint32_t line, void (*callback)(void))
{
    assert(line == ADC_EXT_INTERRUPT_LINE);
    assert(callback == adc_data_ready_handler);
    return 0;
}

void ext_interrupts_clear_pending(uint32_t line)
{
    assert(line == ADC_EXT_INTERRUPT_LINE);
}

void ext_interrupts_enable(uint32_t line)
{
    assert(line == ADC_EXT_INTERRUPT_LINE);
    interrupt_enabled = true;
}

void GPIO_set_ads127l11_cs_pin(bool high) { (void)high; }
void GPIO_set_ads127l11_reset_pin(bool high) { (void)high; }
bool GPIO_get_ads127l11_drdy_pin(void) { return false; }

int SPI2_transmit_receive(uint8_t* tx, uint8_t* rx, size_t length)
{
    (void)tx;
    (void)rx;
    (void)length;
    return 0;
}

void SPI2_DMA_rx_config(uint8_t* buffer, uint32_t length, void (*cs)(bool))
{
    assert(buffer == sample_u.buf && length == 3);
    assert(cs == GPIO_set_ads127l11_cs_pin);
    configurations++;
}

TaskHandle_t xTaskGetCurrentTaskHandle(void)
{
    return (void*)1;
}

uint32_t ulTaskNotifyTake(BaseType_t clear, unsigned ticks)
{
    assert(clear == pdTRUE && ticks == portMAX_DELAY);
    assert(interrupt_enabled);
    unsigned initial_count = collect_request.samples_count;
    unsigned notify_before = notifications;
    unsigned starts_before = dma_starts;
    sample(123456);  // SPI pipeline priming must not enter IQ or the raw buffer.
    assert(collect_request.samples_count == initial_count);
    assert(I_integrator == 0 && Q_integrator == 0 && phase_cnt == 0);
    physical_samples = 0;
    while (collect_request.samples_count != 0) {
        double phase = 2 * 3.14159265358979323846 * excitation * physical_samples / sample_rate_hz;
        sample(sine_input ? (int32_t)lround(input_amplitude * sin(phase + input_phase)) : constant_input);
        physical_samples++;
        assert(collect_request.samples_count == initial_count - physical_samples);
        assert(physical_samples < 1000000);
    }
    sample(0);  // Completion is handled on the following DRDY, as before.
    assert(dma_starts - starts_before == physical_samples + 1);
    assert(notifications == notify_before + 1);
    assert(!interrupt_enabled);
    return 1;
}

static void test_native_capture(enum adc_sampling_rate rate, unsigned frequency,
                                enum ads127l11_filter expected_filter)
{
    int32_t raw[64];
    assert(adc_set_sampling_rate(rate) == 0);
    assert(selected_filter == expected_filter);
    assert(sample_rate_hz == frequency * 8);
    unsigned writes_before = filter_writes;
    assert(adc_set_sampling_rate(ADC_SAMPLING_RATE_200kHz) == -1);
    assert(filter_writes == writes_before);
    sine_input = true;
    excitation = frequency;
    input_amplitude = 4000000;
    input_phase = 0;
    assert(adc_data_collect(raw, 64) == 0);
    assert(physical_samples == 64);
    int64_t expected_i = 0;
    int64_t expected_q = 0;
    const int32_t sin_lut[] = {0, 45, 63, 45, 0, -45, -63, -45};
    const int32_t cos_lut[] = {63, 45, 0, -45, -63, -45, 0, 45};
    for (unsigned i = 0; i < 64; i++) {
        // Native ADC samples must reach the buffer without alteration or drops.
        double phase = 2 * 3.14159265358979323846 * i / 8;
        assert(raw[i] == (int32_t)lround(input_amplitude * sin(phase)));
        expected_i += (raw[i] * sin_lut[i % 8]) >> 6;
        expected_q += (raw[i] * cos_lut[i % 8]) >> 6;
    }
    assert(I_integrator == expected_i && Q_integrator == expected_q);
    assert(hypot((double)expected_i, (double)expected_q) / 64 > 1500000);

    // Native sampling and SPI priming must preserve a known U/I ratio.
    double complex current = (double)I_integrator + I * (double)Q_integrator;
    input_amplitude = 2000000;
    input_phase = 0.4;
    assert(adc_data_collect(raw, 64) == 0);
    double complex voltage = (double)I_integrator + I * (double)Q_integrator;
    assert(cabs(voltage / current - 0.5 * cexp(0.4 * I)) < 0.01);

    // Each capture must reset IQ and preserve signed full scale after channel
    // or sampling-rate changes.
    sine_input = false;
    const int32_t levels[] = {-8388608, 8388607, 0};
    for (unsigned level = 0; level < 3; level++) {
        constant_input = levels[level];
        assert(adc_data_collect(raw, 64) == 0);
        for (unsigned i = 0; i < 64; i++) {
            assert(raw[i] == levels[level]);
        }
    }
}

int main(void)
{
    assert(adc_init() == 0 && filter_writes == 1);
    assert(selected_filter == ADS127L11_FILTER_SINC4_SINC1_OSR400);
    assert(sample_rate_hz == 800);
    assert(adc_set_sampling_rate(ADC_SAMPLING_RATE_80kHz) == 0);
    sine_input = true;
    assert(adc_data_collect(NULL, 8000) == 0);
    assert(collect_request.samples_count == 0);
    assert(disabled == 1 && notifications == 1);
    int64_t in_phase, quadrature;
    adc_get_iq(&in_phase, &quadrature);
    assert(in_phase > INT32_MAX);
    assert(in_phase / 8000 > 1900000 && in_phase / 8000 < 2100000);
    assert(quadrature / 8000 > -2 && quadrature / 8000 < 2);
    adc_get_iq(NULL, &quadrature);
    adc_get_iq(&in_phase, NULL);

    int32_t raw[3];
    // Raw capture preserves the converter's exact signed 24-bit values.
    collect_request.p_buffer = raw;
    collect_request.samples_count = 3;
    collect_request.is_first = true;
    interrupt_enabled = true;
    sample(999);
    sample(-8388608);
    sample(8388607);
    sample(-1);
    assert(raw[0] == -8388608 && raw[1] == 8388607 && raw[2] == -1);
    sample(0);

    test_native_capture(ADC_SAMPLING_RATE_8kHz, 1000, ADS127L11_FILTER_SINC4_SINC1_OSR40);
    test_native_capture(ADC_SAMPLING_RATE_800Hz, 100, ADS127L11_FILTER_SINC4_SINC1_OSR400);
    test_native_capture(ADC_SAMPLING_RATE_80kHz, 10000, ADS127L11_FILTER_WIDE_OSR128);
    test_native_capture(ADC_SAMPLING_RATE_8kHz, 1000, ADS127L11_FILTER_SINC4_SINC1_OSR40);
    assert(filter_writes == 6);

    // Legacy nominal names select the same measured native rates.
    assert(adc_set_sampling_rate(ADC_SAMPLING_RATE_1kHz) == 0 && sample_rate_hz == 800);
    assert(adc_set_sampling_rate(ADC_SAMPLING_RATE_10kHz) == 0 && sample_rate_hz == 8000);
    assert(adc_set_sampling_rate(ADC_SAMPLING_RATE_100kHz) == 0 && sample_rate_hz == 80000);

    // A failed filter register write must be reported, not treated as success.
    filter_result = ADS127L11_STAT_ERROR;
    assert(adc_set_sampling_rate(ADC_SAMPLING_RATE_800Hz) == ADS127L11_STAT_ERROR);
    assert(selected_filter == ADS127L11_FILTER_WIDE_OSR128);
    filter_result = ADS127L11_STAT_OK;
    unsigned before = configurations;
    assert(adc_data_collect(NULL, 0) == -1 && configurations == before);
    puts(
        "PASS: native ADC filters select 800/8000/80000 sps, preserve 64-bit IQ "
        "and exact raw samples, restart DMA per input, reset between captures "
        "and propagate filter-write errors");
    return 0;
}
