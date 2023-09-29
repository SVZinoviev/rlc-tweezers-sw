#include "spi.h"
#include "system_error.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "gpio.h"

SPI_HandleTypeDef hspi1;
void (*spi1_cs_control)(bool is_high);
SPI_HandleTypeDef hspi3;
DMA_HandleTypeDef hdma_spi1_rx;
DMA_HandleTypeDef hdma_spi1_tx;

static TaskHandle_t spi1_task_to_notify = NULL;
static TaskHandle_t spi3_task_to_notify = NULL;

/* SPI1 init function */
void SPI1_init(void)
{
    hspi1.Instance = SPI1;
    hspi1.Init.Mode = SPI_MODE_MASTER;
    hspi1.Init.Direction = SPI_DIRECTION_2LINES;
    hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi1.Init.CLKPhase = SPI_PHASE_2EDGE;
    hspi1.Init.NSS = SPI_NSS_SOFT;
    hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
    hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    hspi1.Init.CRCPolynomial = 7;
    hspi1.Init.CRCLength = SPI_CRC_LENGTH_DATASIZE;
    hspi1.Init.NSSPMode = SPI_NSS_PULSE_DISABLE;
    if (HAL_SPI_Init(&hspi1) != HAL_OK)
    {
        error_handler();
    }
}

int SPI1_transmit_receive(uint8_t *p_tx_buffer, uint8_t *p_rx_buffer, size_t len)
{
    int ret = 0;

    spi1_task_to_notify = xTaskGetCurrentTaskHandle();

    HAL_SPI_TransmitReceive_IT(&hspi1, p_tx_buffer, p_rx_buffer, len);

    if(ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(SPI1_TIMEOUT_MS)) == 0) {
        ret = -1;
    }

    return ret;
}

void SPI1_DMA_IRQ_handler(void)
{
    uint32_t flag_it = hdma_spi1_rx.DmaBaseAddress->ISR;
    uint32_t source_it = hdma_spi1_rx.Instance->CCR;

    if ((RESET != (flag_it & (DMA_FLAG_TC1 << hdma_spi1_rx.ChannelIndex))) && (RESET != (source_it & DMA_IT_TC)))
    {
        hdma_spi1_rx.Instance->CCR &= ~(DMA_IT_TC | DMA_IT_TE);
        hdma_spi1_rx.DmaBaseAddress->IFCR = DMA_FLAG_TC1 << hdma_spi1_rx.ChannelIndex;
        CLEAR_BIT(hspi1.Instance->CR2, SPI_CR2_RXDMAEN);
        __HAL_SPI_DISABLE(&hspi1);
    }

    spi1_cs_control(1);
}

static uint8_t dummy_tx = 0;
void SPI1_fast_rx_request(uint8_t *rx_buffer, uint32_t len, void (*cs_control)(bool is_high))
{
    if(cs_control == NULL) {
        return;
    }

    spi1_cs_control = cs_control;
    
    spi1_cs_control(0);
    
    hspi1.Instance->CR1 &= ~SPI_CR1_SPE;

    if(len & 0x01){
        SET_BIT(hspi1.Instance->CR2, SPI_CR2_LDMARX);
        SET_BIT(hspi1.Instance->CR2, SPI_CR2_LDMATX);
    } else {
        CLEAR_BIT(hspi1.Instance->CR2, SPI_CR2_LDMARX);
        CLEAR_BIT(hspi1.Instance->CR2, SPI_CR2_LDMATX);
    }

    SET_BIT(hspi1.Instance->CR2, SPI_RXFIFO_THRESHOLD_QF);

    hdma_spi1_rx.Instance->CCR &= ~DMA_CCR_EN;
    hdma_spi1_tx.Instance->CCR &= ~DMA_CCR_EN;

    hdma_spi1_rx.DmaBaseAddress->IFCR = (DMA_FLAG_GL1 << hdma_spi1_rx.ChannelIndex);
    hdma_spi1_rx.Instance->CNDTR = len;
    hdma_spi1_rx.Instance->CPAR = (uint32_t)&hspi1.Instance->DR;
    hdma_spi1_rx.Instance->CMAR = (uint32_t)rx_buffer;
    hdma_spi1_rx.Instance->CCR |= DMA_IT_TC;
    hdma_spi1_rx.Instance->CCR |= DMA_CCR_EN;

    hdma_spi1_tx.DmaBaseAddress->IFCR = (DMA_FLAG_GL1 << hdma_spi1_tx.ChannelIndex);
    hdma_spi1_tx.Instance->CNDTR = len;
    hdma_spi1_tx.Instance->CCR &= ~DMA_CCR_MINC;
    hdma_spi1_tx.Instance->CPAR = (uint32_t)&hspi1.Instance->DR;
    hdma_spi1_tx.Instance->CMAR = (uint32_t)&dummy_tx;
    hdma_spi1_tx.Instance->CCR |= DMA_CCR_EN;

    __HAL_SPI_ENABLE(&hspi1);
    SET_BIT(hspi1.Instance->CR2, SPI_CR2_RXDMAEN);
    SET_BIT(hspi1.Instance->CR2, SPI_CR2_TXDMAEN);
}

int SPI3_transmit_receive(uint8_t *p_tx_buffer, uint8_t *p_rx_buffer, size_t len)
{
    int ret = 0;

    spi3_task_to_notify = xTaskGetCurrentTaskHandle();

    HAL_SPI_TransmitReceive_IT(&hspi3, p_tx_buffer, p_rx_buffer, len);

    if(ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(SPI1_TIMEOUT_MS)) == 0) {
        ret = -1;
    }

    return ret;
}

/* SPI3 init function */
void SPI3_init(void)
{
    hspi3.Instance = SPI3;
    hspi3.Init.Mode = SPI_MODE_MASTER;
    hspi3.Init.Direction = SPI_DIRECTION_2LINES;
    hspi3.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi3.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi3.Init.CLKPhase = SPI_PHASE_2EDGE;
    hspi3.Init.NSS = SPI_NSS_SOFT;
    hspi3.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_4;
    hspi3.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi3.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi3.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    hspi3.Init.CRCPolynomial = 7;
    hspi3.Init.CRCLength = SPI_CRC_LENGTH_DATASIZE;
    hspi3.Init.NSSPMode = SPI_NSS_PULSE_DISABLE;
    if (HAL_SPI_Init(&hspi3) != HAL_OK)
    {
        error_handler();
    }
}

void HAL_SPI_MspInit(SPI_HandleTypeDef *spiHandle)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    if (spiHandle->Instance == SPI1)
    {
        /* SPI1 clock enable */
        __HAL_RCC_SPI1_CLK_ENABLE();

        __HAL_RCC_GPIOA_CLK_ENABLE();
        __HAL_RCC_GPIOB_CLK_ENABLE();
        /**SPI1 GPIO Configuration
        PA5     ------> SPI1_SCK
        PA6     ------> SPI1_MISO
        PB0     ------> SPI1_MOSI
        */
        GPIO_InitStruct.Pin = GPIO_PIN_5 | GPIO_PIN_6;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF5_SPI1;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

        GPIO_InitStruct.Pin = GPIO_PIN_0;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF5_SPI1;
        HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

        /* SPI1 DMA Init */
        /* SPI1_RX Init */
        hdma_spi1_rx.Instance = DMA1_Channel2;
        hdma_spi1_rx.Init.Direction = DMA_PERIPH_TO_MEMORY;
        hdma_spi1_rx.Init.PeriphInc = DMA_PINC_DISABLE;
        hdma_spi1_rx.Init.MemInc = DMA_MINC_ENABLE;
        hdma_spi1_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
        hdma_spi1_rx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
        hdma_spi1_rx.Init.Mode = DMA_NORMAL;
        hdma_spi1_rx.Init.Priority = DMA_PRIORITY_LOW;
        if (HAL_DMA_Init(&hdma_spi1_rx) != HAL_OK)
        {
            error_handler();
        }

        /* SPI1_TX Init */
        hdma_spi1_tx.Instance = DMA1_Channel3;
        hdma_spi1_tx.Init.Direction = DMA_MEMORY_TO_PERIPH;
        hdma_spi1_tx.Init.PeriphInc = DMA_PINC_DISABLE;
        hdma_spi1_tx.Init.MemInc = DMA_MINC_DISABLE;
        hdma_spi1_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
        hdma_spi1_tx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
        hdma_spi1_tx.Init.Mode = DMA_NORMAL;
        hdma_spi1_tx.Init.Priority = DMA_PRIORITY_LOW;
        if (HAL_DMA_Init(&hdma_spi1_tx) != HAL_OK)
        {
            error_handler();
        }

        __HAL_LINKDMA(spiHandle,hdmarx,hdma_spi1_rx);

        HAL_NVIC_SetPriority(SPI1_IRQn, 5, 0);
        HAL_NVIC_EnableIRQ(SPI1_IRQn);
    }
    else if (spiHandle->Instance == SPI3)
    {
        /* SPI3 clock enable */
        __HAL_RCC_SPI3_CLK_ENABLE();

        __HAL_RCC_GPIOA_CLK_ENABLE();
        /**SPI3 GPIO Configuration
        PA1     ------> SPI3_SCK
        PA3     ------> SPI3_MOSI
        */
        GPIO_InitStruct.Pin = GPIO_PIN_1 | GPIO_PIN_3;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF6_SPI3;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

        HAL_NVIC_SetPriority(SPI3_IRQn, 5, 0);
        HAL_NVIC_EnableIRQ(SPI3_IRQn);
    }
}

void HAL_SPI_MspDeInit(SPI_HandleTypeDef *spiHandle)
{
    if (spiHandle->Instance == SPI1)
    {
        /* Peripheral clock disable */
        __HAL_RCC_SPI1_CLK_DISABLE();

        /**SPI1 GPIO Configuration
        PA5     ------> SPI1_SCK
        PA6     ------> SPI1_MISO
        PB0     ------> SPI1_MOSI
        */
        HAL_GPIO_DeInit(GPIOA, GPIO_PIN_5 | GPIO_PIN_6);

        HAL_GPIO_DeInit(GPIOB, GPIO_PIN_0);

        /* SPI1 DMA DeInit */
        HAL_DMA_DeInit(spiHandle->hdmarx);
    }
    else if (spiHandle->Instance == SPI3)
    {
        /* Peripheral clock disable */
        __HAL_RCC_SPI3_CLK_DISABLE();

        /**SPI3 GPIO Configuration
        PA1     ------> SPI3_SCK
        PA3     ------> SPI3_MOSI
        */
        HAL_GPIO_DeInit(GPIOA, GPIO_PIN_1 | GPIO_PIN_3);
    }
}

void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *hspi)
{
    BaseType_t higher_prio_task_woken = pdFALSE;

    if(hspi == &hspi1) {
        vTaskNotifyGiveFromISR( spi1_task_to_notify,
                                &higher_prio_task_woken );

        spi1_task_to_notify = NULL;
        portYIELD_FROM_ISR(higher_prio_task_woken);
    } else if (hspi == &hspi3) {
        vTaskNotifyGiveFromISR( spi3_task_to_notify,
                                &higher_prio_task_woken );

        spi3_task_to_notify = NULL;
        portYIELD_FROM_ISR(higher_prio_task_woken);
    }
}
