#include "stm32g4xx_hal.h"

#include "uart.h"
#include "system_error.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#define USART1_PINS (GPIO_PIN_9 | GPIO_PIN_10)
#define USART1_PORT GPIOA

UART_HandleTypeDef huart1;
static TaskHandle_t uart1_tx_task_to_notify = NULL;
static xSemaphoreHandle uart1_mutex;
static QueueHandle_t usart1_rx_queue = NULL;

void USART1_init(void)
{
    huart1.Instance = USART1;
    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    huart1.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_ENABLE;
    huart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
    if (HAL_UART_Init(&huart1) != HAL_OK)
    {
        error_handler();
    }

    if (HAL_UARTEx_SetTxFifoThreshold(&huart1, UART_TXFIFO_THRESHOLD_1_8) != HAL_OK)
    {
        error_handler();
    }

    if (HAL_UARTEx_SetRxFifoThreshold(&huart1, UART_RXFIFO_THRESHOLD_1_8) != HAL_OK)
    {
        error_handler();
    }

    if (HAL_UARTEx_DisableFifoMode(&huart1) != HAL_OK)
    {
        error_handler();
    }

    uart1_mutex = xSemaphoreCreateMutex();
    usart1_rx_queue = xQueueCreate(100, 1);

    if(uart1_mutex == NULL &&
        usart1_rx_queue == NULL) {
        error_handler();
    }

    ATOMIC_SET_BIT(huart1.Instance->CR1, USART_CR1_RXNEIE);
}

int USART1_tx(const char *p_buffer, size_t len)
{
    int ret = -1;

    xSemaphoreTake(uart1_mutex, portMAX_DELAY);

    uart1_tx_task_to_notify = xTaskGetCurrentTaskHandle();

    if (HAL_UART_Transmit_IT(&huart1, (uint8_t *)p_buffer, len) == HAL_OK)
    {
        ret = 0;
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }

    xSemaphoreGive(uart1_mutex);

    return ret;
}

int USART1_rx_byte(char *ch)
{
    int ret = -1;

    if(xQueueReceive(usart1_rx_queue, ch, 100) == pdPASS) {
        ret = 0;
    }

    return ret;
}

extern UART_HandleTypeDef huart1;
void USART1_IRQHandler(void)
{
    uint32_t SR = huart1.Instance->ISR;
    BaseType_t higher_prio_task_woken = pdFALSE;
    uint16_t data;

    if(SR & USART_ISR_FE) {
        huart1.Instance->ICR = USART_ICR_FECF;
    }

    if(SR & USART_ISR_PE) {
        huart1.Instance->ICR = USART_ICR_PECF;
    }

    if(SR & USART_ISR_NE) {
        huart1.Instance->ICR = USART_ICR_NECF;
    }

    if(SR & USART_ISR_RXNE){
        data = huart1.Instance->RDR;

        if(usart1_rx_queue != NULL) {
            xQueueSendFromISR(usart1_rx_queue, &data, &higher_prio_task_woken);

            if(higher_prio_task_woken) {
                portYIELD_FROM_ISR(higher_prio_task_woken);
            }
        }
    }

    HAL_UART_IRQHandler(&huart1);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    BaseType_t higher_prio_task_woken = pdFALSE;

    if (huart == &huart1)
    {
        vTaskNotifyGiveFromISR( uart1_tx_task_to_notify,
                                &higher_prio_task_woken );

        uart1_tx_task_to_notify = NULL;
        portYIELD_FROM_ISR(higher_prio_task_woken);
    }
}

void HAL_UART_MspInit(UART_HandleTypeDef *uartHandle)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

    if (uartHandle->Instance == USART1)
    {
        PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_USART1;
        PeriphClkInit.Usart1ClockSelection = RCC_USART1CLKSOURCE_PCLK2;
        if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
        {
            error_handler();
        }

        /* USART1 clock enable */
        __HAL_RCC_USART1_CLK_ENABLE();

        __HAL_RCC_GPIOA_CLK_ENABLE();

        GPIO_InitStruct.Pin = USART1_PINS;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_PULLUP;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF7_USART1;
        HAL_GPIO_Init(USART1_PORT, &GPIO_InitStruct);

        /* USART1 interrupt Init */
        HAL_NVIC_SetPriority(USART1_IRQn, 6, 0);
        HAL_NVIC_EnableIRQ(USART1_IRQn);
    }
}

void HAL_UART_MspDeInit(UART_HandleTypeDef *uartHandle)
{

    if (uartHandle->Instance == USART1)
    {
        /* Peripheral clock disable */
        __HAL_RCC_USART1_CLK_DISABLE();

        /**USART1 GPIO Configuration
        */
        HAL_GPIO_DeInit(GPIOA, USART1_PINS);

        /* USART1 interrupt Deinit */
        HAL_NVIC_DisableIRQ(USART1_IRQn);
    }
}
