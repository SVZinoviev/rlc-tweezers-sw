#include "uart.h"
#include "gpio.h"
#include "system_error.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#include "stm32g4xx_ll_bus.h"
#include "stm32g4xx_ll_rcc.h"
#include "stm32g4xx_ll_usart.h"

#define USART1_BAUDRATE         115200U
#define USART1_IRQ_PRIORITY     6U
#define USART1_RX_QUEUE_LEN     100U
#define USART1_RX_TIMEOUT_TICKS 100U

/* Max time to wait for TEACK/REACK after enabling the USART */
#define USART1_ACK_SPIN_LIMIT   100000U

/* TX completion timeout: ~87 us/byte at 115200 8N1, plus a generous margin */
#define USART1_TX_TIMEOUT_MS(len)   ((len) / 10U + 100U)

static SemaphoreHandle_t usart1_mutex = NULL;
static QueueHandle_t usart1_rx_queue = NULL;

/* TX transaction context, shared between task and ISR */
static volatile TaskHandle_t usart1_tx_task = NULL;
static const uint8_t *volatile usart1_tx_ptr = NULL;
static volatile size_t usart1_tx_left = 0U;

static uint32_t usart1_get_kernel_clock(void)
{
    /* USART1 is clocked from PCLK2; SystemCoreClock holds HCLK */
    return __LL_RCC_CALC_PCLK2_FREQ(SystemCoreClock, LL_RCC_GetAPB2Prescaler());
}

void USART1_init(void)
{
    uint32_t spin = 0U;

    usart1_mutex = xSemaphoreCreateMutex();
    usart1_rx_queue = xQueueCreate(USART1_RX_QUEUE_LEN, sizeof(uint8_t));

    if (usart1_mutex == NULL || usart1_rx_queue == NULL) {
        error_handler();
    }

    LL_RCC_SetUSARTClockSource(LL_RCC_USART1_CLKSOURCE_PCLK2);
    LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_USART1);

    GPIO_init_usart1_pins();

    /* Configuration requires UE = 0 */
    LL_USART_Disable(USART1);

    /* 115200 8N1, TX+RX, no flow control, oversampling 16, one-bit sampling */
    LL_USART_ConfigCharacter(USART1, LL_USART_DATAWIDTH_8B, LL_USART_PARITY_NONE, LL_USART_STOPBITS_1);
    LL_USART_SetTransferDirection(USART1, LL_USART_DIRECTION_TX_RX);
    LL_USART_SetHWFlowCtrl(USART1, LL_USART_HWCONTROL_NONE);
    LL_USART_SetOverSampling(USART1, LL_USART_OVERSAMPLING_16);
    LL_USART_EnableOneBitSamp(USART1);
    LL_USART_SetPrescaler(USART1, LL_USART_PRESCALER_DIV1);
    LL_USART_SetBaudRate(USART1, usart1_get_kernel_clock(), LL_USART_PRESCALER_DIV1,
                         LL_USART_OVERSAMPLING_16, USART1_BAUDRATE);

    /* Plain asynchronous mode (no LIN, clock output, smartcard, half-duplex, IrDA) */
    LL_USART_ConfigAsyncMode(USART1);

    LL_USART_SetTXFIFOThreshold(USART1, LL_USART_FIFOTHRESHOLD_1_8);
    LL_USART_SetRXFIFOThreshold(USART1, LL_USART_FIFOTHRESHOLD_1_8);
    LL_USART_DisableFIFO(USART1);

    LL_USART_Enable(USART1);

    while ((!LL_USART_IsActiveFlag_TEACK(USART1) || !LL_USART_IsActiveFlag_REACK(USART1))) {
        if (++spin > USART1_ACK_SPIN_LIMIT) {
            error_handler();
        }
    }

    LL_USART_ClearFlag_ORE(USART1);
    LL_USART_EnableIT_RXNE_RXFNE(USART1);

    NVIC_SetPriority(USART1_IRQn, USART1_IRQ_PRIORITY);
    NVIC_EnableIRQ(USART1_IRQn);
}

int USART1_tx(const char *p_buffer, size_t len)
{
    int ret = -1;

    if (p_buffer == NULL || len == 0U) {
        return ret;
    }

    xSemaphoreTake(usart1_mutex, portMAX_DELAY);

    /* Drop a stale notification possibly left by an earlier timed-out transfer */
    (void)ulTaskNotifyTake(pdTRUE, 0);

    usart1_tx_task = xTaskGetCurrentTaskHandle();
    usart1_tx_ptr = (const uint8_t *)p_buffer;
    usart1_tx_left = len;

    /* TXE ISR feeds bytes, then TC ISR signals completion */
    LL_USART_EnableIT_TXE_TXFNF(USART1);

    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(USART1_TX_TIMEOUT_MS(len))) != 0U) {
        ret = 0;
    } else {
        LL_USART_DisableIT_TXE_TXFNF(USART1);
        LL_USART_DisableIT_TC(USART1);
    }

    usart1_tx_task = NULL;

    xSemaphoreGive(usart1_mutex);

    return ret;
}

int USART1_rx_byte(char *ch)
{
    int ret = -1;

    if (xQueueReceive(usart1_rx_queue, ch, USART1_RX_TIMEOUT_TICKS) == pdPASS) {
        ret = 0;
    }

    return ret;
}

void USART1_IRQHandler(void)
{
    BaseType_t higher_prio_task_woken = pdFALSE;

    /* Receive errors: just clear, the affected byte (if any) is still read below */
    if (LL_USART_IsActiveFlag_PE(USART1)) {
        LL_USART_ClearFlag_PE(USART1);
    }
    if (LL_USART_IsActiveFlag_FE(USART1)) {
        LL_USART_ClearFlag_FE(USART1);
    }
    if (LL_USART_IsActiveFlag_NE(USART1)) {
        LL_USART_ClearFlag_NE(USART1);
    }
    if (LL_USART_IsActiveFlag_ORE(USART1)) {
        /* Overrun blocks further reception until cleared */
        LL_USART_ClearFlag_ORE(USART1);
    }

    if (LL_USART_IsActiveFlag_RXNE_RXFNE(USART1)) {
        uint8_t data = LL_USART_ReceiveData8(USART1);

        if (usart1_rx_queue != NULL) {
            (void)xQueueSendFromISR(usart1_rx_queue, &data, &higher_prio_task_woken);
        }
    }

    if (LL_USART_IsEnabledIT_TXE_TXFNF(USART1) && LL_USART_IsActiveFlag_TXE_TXFNF(USART1)) {
        if (usart1_tx_left > 0U) {
            LL_USART_TransmitData8(USART1, *usart1_tx_ptr);
            usart1_tx_ptr++;
            usart1_tx_left--;
        }

        if (usart1_tx_left == 0U) {
            /* Last byte is in TDR: wait for it to leave the shift register */
            LL_USART_DisableIT_TXE_TXFNF(USART1);
            LL_USART_EnableIT_TC(USART1);
        }
    }

    if (LL_USART_IsEnabledIT_TC(USART1) && LL_USART_IsActiveFlag_TC(USART1)) {
        LL_USART_DisableIT_TC(USART1);

        if (usart1_tx_task != NULL) {
            vTaskNotifyGiveFromISR(usart1_tx_task, &higher_prio_task_woken);
            usart1_tx_task = NULL;
        }
    }

    portYIELD_FROM_ISR(higher_prio_task_woken);
}
