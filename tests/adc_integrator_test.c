#include <assert.h>
#include <limits.h>
#include <stdio.h>

#include "../src/app/measurement_adc.c"

static unsigned notifications, disabled;
void SPI2_DMA_rx_start(void)
{
}
void ext_interrupts_disable(uint32_t line)
{
    assert(line == ADC_EXT_INTERRUPT_LINE);
    disabled++;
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

int main(void)
{
    static const int32_t wave[] = {0, 2828427,  4000000,  2828427,
                                   0, -2828427, -4000000, -2828427};
    collect_request.samples_count = 8000;
    collect_request.is_first = true;
    sample(123456);  // First value is discarded and integrators are reset.
    for (unsigned i = 0; i < 8000; i++) {
        sample(wave[i % 8]);
    }
    assert(collect_request.samples_count == 0);
    sample(0);  // Completion notification, not another sample.
    assert(disabled == 1 && notifications == 1);
    int64_t in_phase, quadrature;
    adc_get_iq(&in_phase, &quadrature);
    assert(in_phase > INT32_MAX);
    assert(in_phase / 8000 > 1900000 && in_phase / 8000 < 2100000);
    assert(quadrature / 8000 > -2 && quadrature / 8000 < 2);
    adc_get_iq(NULL, &quadrature);
    adc_get_iq(&in_phase, NULL);

    int32_t raw[3];
    collect_request.p_buffer = raw;
    collect_request.samples_count = 3;
    collect_request.is_first = true;
    sample(999);
    sample(-8388608);
    sample(8388607);
    sample(-1);
    assert(raw[0] == -8388608 && raw[1] == 8388607 && raw[2] == -1);
    puts(
        "PASS: real ADC ISR accumulates 8000 full-signal samples without "
        "overflow and preserves signed raw samples");
    return 0;
}
