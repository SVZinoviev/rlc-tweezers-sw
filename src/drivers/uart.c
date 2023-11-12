#include "stm32f3xx_hal.h"
#include "stm32f3xx.h"

#include "uart.h"
#include "system_error.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"


UART_HandleTypeDef huart2;
static TaskHandle_t uart2_tx_task_to_notify = NULL;
static xSemaphoreHandle uart2_mutex;
static QueueHandle_t usart2_rx_queue = NULL;

void USART2_init(void)
{
    huart2.Instance = USART2;
    huart2.Init.BaudRate = 115200;
    huart2.Init.WordLength = UART_WORDLENGTH_8B;
    huart2.Init.StopBits = UART_STOPBITS_1;
    huart2.Init.Parity = UART_PARITY_NONE;
    huart2.Init.Mode = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    huart2.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_ENABLE;
    huart2.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
    if (HAL_UART_Init(&huart2) != HAL_OK)
    {
        error_handler();
    }

    uart2_mutex = xSemaphoreCreateMutex();
    usart2_rx_queue = xQueueCreate(100, 1);

    if(uart2_mutex == NULL &&
        usart2_rx_queue == NULL) {
        error_handler();
    }

    ATOMIC_SET_BIT(huart2.Instance->CR1, USART_CR1_RXNEIE);
}

int USART2_tx(const char *p_buffer, size_t len)
{
    int ret = -1;

    xSemaphoreTake(uart2_mutex, portMAX_DELAY);

    uart2_tx_task_to_notify = xTaskGetCurrentTaskHandle();

    if (HAL_UART_Transmit_IT(&huart2, (uint8_t *)p_buffer, len) == HAL_OK)
    {
        ret = 0;
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }

    xSemaphoreGive(uart2_mutex);

    return ret;
}

int USART2_rx_byte(char *ch)
{
    int ret = -1;

    if(xQueueReceive(usart2_rx_queue, ch, 100) == pdPASS) {
        ret = 0;
    }

    return ret;
}

extern UART_HandleTypeDef huart2;
void USART2_IRQHandler(void)
{
    uint32_t SR = huart2.Instance->ISR;
    BaseType_t higher_prio_task_woken = pdFALSE;
    uint16_t data;

    if(SR & USART_ISR_FE) {
        huart2.Instance->ICR = USART_ICR_FECF;
    }

    if(SR & USART_ISR_PE) {
        huart2.Instance->ICR = USART_ICR_PECF;
    }

    if(SR & USART_ISR_NE) {
        huart2.Instance->ICR = USART_ICR_NCF;
    }

    if(SR & USART_ISR_RXNE){
        data = huart2.Instance->RDR;

        if(usart2_rx_queue != NULL) {
            xQueueSendFromISR(usart2_rx_queue, &data, &higher_prio_task_woken);

            if(higher_prio_task_woken) {
                portYIELD_FROM_ISR(higher_prio_task_woken);
            }
        }
    }

    HAL_UART_IRQHandler(&huart2);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    BaseType_t higher_prio_task_woken = pdFALSE;

    if (huart == &huart2)
    {
        vTaskNotifyGiveFromISR( uart2_tx_task_to_notify,
                                &higher_prio_task_woken );

        uart2_tx_task_to_notify = NULL;
        portYIELD_FROM_ISR(higher_prio_task_woken);
    }
}

void HAL_UART_MspInit(UART_HandleTypeDef *uartHandle)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    if (uartHandle->Instance == USART2)
    {
        /* USART2 clock enable */
        __HAL_RCC_USART2_CLK_ENABLE();

        __HAL_RCC_GPIOB_CLK_ENABLE();
        /**USART2 GPIO Configuration
        PB3     ------> USART2_TX
        PB4     ------> USART2_RX
        */
        GPIO_InitStruct.Pin = GPIO_PIN_3 | GPIO_PIN_4;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_PULLUP;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF7_USART2;
        HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

        /* USART2 interrupt Init */
        HAL_NVIC_SetPriority(USART2_IRQn, 6, 0);
        HAL_NVIC_EnableIRQ(USART2_IRQn);
    }
}

void HAL_UART_MspDeInit(UART_HandleTypeDef *uartHandle)
{

    if (uartHandle->Instance == USART2)
    {
        /* Peripheral clock disable */
        __HAL_RCC_USART2_CLK_DISABLE();

        /**USART2 GPIO Configuration
        PB3     ------> USART2_TX
        PB4     ------> USART2_RX
        */
        HAL_GPIO_DeInit(GPIOB, GPIO_PIN_3 | GPIO_PIN_4);

        /* USART2 interrupt Deinit */
        HAL_NVIC_DisableIRQ(USART2_IRQn);
    }
}
