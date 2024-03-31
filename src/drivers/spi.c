#include "spi.h"
#include "system_error.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "gpio.h"

SPI_HandleTypeDef hspi2;
SPI_HandleTypeDef hspi3;
DMA_HandleTypeDef hdma_spi2_rx;
DMA_HandleTypeDef hdma_spi2_tx;

static TaskHandle_t spi2_task_to_notify = NULL;
static TaskHandle_t spi3_task_to_notify = NULL;

void (*spi2_cs_control)(bool is_high);

/**
 * @brief Initializes SPI2 module. Call before using transaction func.
 * 
 */
void SPI2_init(void)
{
  hspi2.Instance = SPI2;
  hspi2.Init.Mode = SPI_MODE_MASTER;
  hspi2.Init.Direction = SPI_DIRECTION_2LINES;
  hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi2.Init.CLKPhase = SPI_PHASE_2EDGE;
  hspi2.Init.NSS = SPI_NSS_SOFT;
  hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_4;
  hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi2.Init.CRCPolynomial = 7;
  hspi2.Init.CRCLength = SPI_CRC_LENGTH_DATASIZE;
  hspi2.Init.NSSPMode = SPI_NSS_PULSE_DISABLE;
  if (HAL_SPI_Init(&hspi2) != HAL_OK)
  {
    error_handler();
  }
}

/**
 * @brief SPI2 non thread safe communication.
 * @brief function performs full duplex SPI communication.
 * @brief Interrupts based.
 * @brief Caller task will be blocked until the end of the communication process.
 * 
 * @param p_tx_buffer pointer to the transmitting buffer
 * @param p_rx_buffer pointer to the receiving buffer
 * @param len length of the rx & tx buffer
 * @return int non zero - error in case of timeout
 */
int SPI2_transmit_receive(uint8_t *p_tx_buffer, uint8_t *p_rx_buffer, size_t len)
{
    int ret = 0;

    spi2_task_to_notify = xTaskGetCurrentTaskHandle();

    HAL_SPI_TransmitReceive_IT(&hspi2, p_tx_buffer, p_rx_buffer, len);

    if(ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(SPI2_TIMEOUT_MS)) == 0) {
        ret = -1;
    }

    return ret;
}

/**
 * @brief DMA IRQ handles only TC events and no errors events.
 * 
 */
void SPI2_DMA_IRQ_handler(void)
{
    uint32_t flag_it = hdma_spi2_rx.DmaBaseAddress->ISR;
    uint32_t source_it = hdma_spi2_rx.Instance->CCR;

    if ((RESET != (flag_it & (DMA_FLAG_TC1 << hdma_spi2_rx.ChannelIndex))) && (RESET != (source_it & DMA_IT_TC)))
    {
        hdma_spi2_rx.Instance->CCR &= ~DMA_CCR_EN;
        hdma_spi2_tx.Instance->CCR &= ~DMA_CCR_EN;

        hdma_spi2_rx.DmaBaseAddress->IFCR = (DMA_FLAG_TC1 | DMA_FLAG_GL1) << hdma_spi2_rx.ChannelIndex;
        hdma_spi2_tx.DmaBaseAddress->IFCR = (DMA_FLAG_TC1 | DMA_FLAG_GL1) << hdma_spi2_tx.ChannelIndex;

        CLEAR_BIT(hspi2.Instance->CR2, SPI_CR2_RXDMAEN);
        CLEAR_BIT(hspi2.Instance->CR2, SPI_CR2_TXDMAEN);
        __HAL_SPI_DISABLE(&hspi2);
    }

    spi2_cs_control(1);
}

/**
 * @brief This function prepares both DMA and SPI2 module to transfer data
 *        This function should be used with the SPI2_rx_start() function.
 *        No SPI2_xx functions are allowed in between these two.
 * @param rx_buffer is a byte buffer to write information to
 * @param len is a buffer length in bytes
 * @param cs_control is a function pointer that allows to control CS line of the SPI device
 * 
 */
static uint8_t dummy_tx;
static uint32_t spi2_rx_len;
void SPI2_DMA_rx_config(uint8_t *rx_buffer, uint32_t len, void (*cs_control)(bool is_high))
{
    if(cs_control == NULL) {
        return;
    }

    spi2_cs_control = cs_control;
    spi2_rx_len = len;
        
    hspi2.Instance->CR1 &= ~SPI_CR1_SPE;

    if(len & 0x01){
        SET_BIT(hspi2.Instance->CR2, SPI_CR2_LDMARX);
        SET_BIT(hspi2.Instance->CR2, SPI_CR2_LDMATX);
    } else {
        CLEAR_BIT(hspi2.Instance->CR2, SPI_CR2_LDMARX);
        CLEAR_BIT(hspi2.Instance->CR2, SPI_CR2_LDMATX);
    }

    SET_BIT(hspi2.Instance->CR2, SPI_RXFIFO_THRESHOLD_QF);

    hdma_spi2_rx.Instance->CCR &= ~DMA_CCR_EN;
    hdma_spi2_tx.Instance->CCR &= ~DMA_CCR_EN;

    hdma_spi2_rx.DmaBaseAddress->IFCR = (DMA_FLAG_GL1 << hdma_spi2_rx.ChannelIndex);
    
    hdma_spi2_rx.Instance->CPAR = (uint32_t)&hspi2.Instance->DR;
    hdma_spi2_rx.Instance->CMAR = (uint32_t)rx_buffer;
    hdma_spi2_rx.Instance->CCR |= DMA_IT_TC;
    

    hdma_spi2_tx.DmaBaseAddress->IFCR = (DMA_FLAG_GL1 << hdma_spi2_tx.ChannelIndex);
    hdma_spi2_tx.Instance->CNDTR = len;
    hdma_spi2_tx.Instance->CCR &= ~DMA_CCR_MINC;
    hdma_spi2_tx.Instance->CPAR = (uint32_t)&hspi2.Instance->DR;
    hdma_spi2_tx.Instance->CMAR = (uint32_t)&dummy_tx;
}

/**
 * @brief Starts SPI2 DMA based transaction.
 *        It can be call as much as needed to trigger the same transaction as set up in SPI2_DMA_rx_config()
 *        Be sure that no SPI2_xx functions are called in between.
 * 
 * @param len - length of data to be read from the device. Be sure that it's the same length that you set in SPI2_DMA_rx_config
 */
void SPI2_DMA_rx_start(void)
{
    // Set ~CS
    spi2_cs_control(0);

    hdma_spi2_rx.Instance->CNDTR = spi2_rx_len;
    hdma_spi2_tx.Instance->CNDTR = spi2_rx_len;

    SET_BIT(hdma_spi2_rx.Instance->CCR, DMA_CCR_EN);
    SET_BIT(hdma_spi2_tx.Instance->CCR, DMA_CCR_EN);

    __HAL_SPI_ENABLE(&hspi2);
    SET_BIT(hspi2.Instance->CR2, SPI_CR2_RXDMAEN);
    SET_BIT(hspi2.Instance->CR2, SPI_CR2_TXDMAEN);
}

/**
 * @brief This function performs DMA based SPI communications. Only receive bytes. All tx bytes are 0.
 * @brief It's calling overhead lower than in the HAL libraries due to less check procedures.
 * 
 * @param rx_buffer pointer to the byte buffer to save data to.
 * @param len length of array in bytes
 * @param cs_control function to set CS level, cannot be NULL.
 */
void SPI2_fast_rx_request(uint8_t *rx_buffer, uint32_t len, void (*cs_control)(bool is_high))
{
    if(cs_control == NULL) {
        return;
    }

    spi2_cs_control = cs_control;
    
    spi2_cs_control(0);
    
    hspi2.Instance->CR1 &= ~SPI_CR1_SPE;

    if(len & 0x01){
        SET_BIT(hspi2.Instance->CR2, SPI_CR2_LDMARX);
        SET_BIT(hspi2.Instance->CR2, SPI_CR2_LDMATX);
    } else {
        CLEAR_BIT(hspi2.Instance->CR2, SPI_CR2_LDMARX);
        CLEAR_BIT(hspi2.Instance->CR2, SPI_CR2_LDMATX);
    }

    SET_BIT(hspi2.Instance->CR2, SPI_RXFIFO_THRESHOLD_QF);

    hdma_spi2_rx.Instance->CCR &= ~DMA_CCR_EN;
    hdma_spi2_tx.Instance->CCR &= ~DMA_CCR_EN;

    hdma_spi2_rx.DmaBaseAddress->IFCR = (DMA_FLAG_GL1 << hdma_spi2_rx.ChannelIndex);
    
    hdma_spi2_rx.Instance->CPAR = (uint32_t)&hspi2.Instance->DR;
    hdma_spi2_rx.Instance->CMAR = (uint32_t)rx_buffer;
    hdma_spi2_rx.Instance->CCR |= DMA_IT_TC;
    

    hdma_spi2_tx.DmaBaseAddress->IFCR = (DMA_FLAG_GL1 << hdma_spi2_tx.ChannelIndex);
    hdma_spi2_tx.Instance->CNDTR = len;
    hdma_spi2_tx.Instance->CCR &= ~DMA_CCR_MINC;
    hdma_spi2_tx.Instance->CPAR = (uint32_t)&hspi2.Instance->DR;
    hdma_spi2_tx.Instance->CMAR = (uint32_t)&dummy_tx;


    hdma_spi2_rx.Instance->CNDTR = len;
    hdma_spi2_tx.Instance->CNDTR = len;

    hdma_spi2_rx.Instance->CCR |= DMA_CCR_EN;
    hdma_spi2_tx.Instance->CCR |=  DMA_CCR_EN;
    __HAL_SPI_ENABLE(&hspi2);
    SET_BIT(hspi2.Instance->CR2, SPI_CR2_RXDMAEN);
    SET_BIT(hspi2.Instance->CR2, SPI_CR2_TXDMAEN);
}

/** @brief SPI3 non thread safe SPI3 communication
 * @param p_tx_buffer tx buffer pointer
 * @param p_rx_buffer rx buffer pointer
 * @param len buffer length, buffers should have equal length
 * @return 
 */
int SPI3_transmit_receive(uint8_t *p_tx_buffer, uint8_t *p_rx_buffer, size_t len)
{
    int ret = 0;

    spi3_task_to_notify = xTaskGetCurrentTaskHandle();

    HAL_SPI_TransmitReceive_IT(&hspi3, p_tx_buffer, p_rx_buffer, len);

    if(ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(SPI3_TIMEOUT_MS)) == 0) {
        ret = -1;
    }

    return ret;
}

/**
 * @brief SPI3 module initialization. Call before using transaction func.
 * 
 */
void SPI3_init(void)
{
    hspi3.Instance = SPI3;
    hspi3.Init.Mode = SPI_MODE_MASTER;
    hspi3.Init.Direction = SPI_DIRECTION_2LINES;
    hspi3.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi3.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi3.Init.CLKPhase = SPI_PHASE_2EDGE;
    hspi3.Init.NSS = SPI_NSS_SOFT;
    hspi3.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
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
    if (spiHandle->Instance == SPI2)
    {
        __HAL_RCC_SPI2_CLK_ENABLE();
        __HAL_RCC_DMA1_CLK_ENABLE();
        __HAL_RCC_DMAMUX1_CLK_ENABLE();
        __HAL_RCC_GPIOB_CLK_ENABLE();

        /**SPI2 GPIO Configuration
        PB13     ------> SPI2_SCK
        PB14     ------> SPI2_MISO
        PB15     ------> SPI2_MOSI
        */
        GPIO_InitStruct.Pin = GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF5_SPI2;
        HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

        /* SPI2 DMA Init */
        /* SPI2_RX Init */
        hdma_spi2_rx.Instance = DMA1_Channel2;
        hdma_spi2_rx.Init.Request = DMA_REQUEST_SPI2_RX;
        hdma_spi2_rx.Init.Direction = DMA_PERIPH_TO_MEMORY;
        hdma_spi2_rx.Init.PeriphInc = DMA_PINC_DISABLE;
        hdma_spi2_rx.Init.MemInc = DMA_MINC_ENABLE;
        hdma_spi2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
        hdma_spi2_rx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
        hdma_spi2_rx.Init.Mode = DMA_NORMAL;
        hdma_spi2_rx.Init.Priority = DMA_PRIORITY_HIGH;
        if (HAL_DMA_Init(&hdma_spi2_rx) != HAL_OK)
        {
            error_handler();
        }

        __HAL_LINKDMA(spiHandle,hdmarx,hdma_spi2_rx);

        /* SPI2_TX Init */
        hdma_spi2_tx.Instance = DMA1_Channel1;
        hdma_spi2_tx.Init.Request = DMA_REQUEST_SPI2_TX;
        hdma_spi2_tx.Init.Direction = DMA_MEMORY_TO_PERIPH;
        hdma_spi2_tx.Init.PeriphInc = DMA_PINC_DISABLE;
        hdma_spi2_tx.Init.MemInc = DMA_MINC_DISABLE;
        hdma_spi2_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
        hdma_spi2_tx.Init.MemDataAlignment = DMA_MDATAALIGN_BYTE;
        hdma_spi2_tx.Init.Mode = DMA_NORMAL;
        hdma_spi2_tx.Init.Priority = DMA_PRIORITY_HIGH;
        if (HAL_DMA_Init(&hdma_spi2_tx) != HAL_OK)
        {
            error_handler();
        }

        __HAL_LINKDMA(spiHandle,hdmatx,hdma_spi2_tx);

        HAL_NVIC_SetPriority(SPI2_IRQn, 5, 0);
        HAL_NVIC_EnableIRQ(SPI2_IRQn);
    }
    else if (spiHandle->Instance == SPI3)
    {
        __HAL_RCC_SPI3_CLK_ENABLE();

        __HAL_RCC_GPIOC_CLK_ENABLE();
        __HAL_RCC_GPIOB_CLK_ENABLE();
        /**SPI3 GPIO Configuration
        PC10     ------> SPI3_SCK
        PB5     ------> SPI3_MOSI
        */
        GPIO_InitStruct.Pin = GPIO_PIN_10;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
        GPIO_InitStruct.Alternate = GPIO_AF6_SPI3;
        HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

        GPIO_InitStruct.Pin = GPIO_PIN_5;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
        GPIO_InitStruct.Alternate = GPIO_AF6_SPI3;
        HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

        HAL_NVIC_SetPriority(SPI3_IRQn, 5, 0);
        HAL_NVIC_EnableIRQ(SPI3_IRQn);
    }
}

void HAL_SPI_MspDeInit(SPI_HandleTypeDef *spiHandle)
{
    if (spiHandle->Instance == SPI2)
    {
        /* Peripheral clock disable */
        __HAL_RCC_SPI2_CLK_DISABLE();

        /**SPI2 GPIO Configuration
        PB13     ------> SPI2_SCK
        PB14     ------> SPI2_MISO
        PB15     ------> SPI2_MOSI
        */
        HAL_GPIO_DeInit(GPIOB, GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15);

        /* SPI2 DMA DeInit */
        HAL_DMA_DeInit(spiHandle->hdmarx);
    }
    else if (spiHandle->Instance == SPI3)
    {
        /* Peripheral clock disable */
        __HAL_RCC_SPI3_CLK_DISABLE();

        /**SPI3 GPIO Configuration
        PC10     ------> SPI3_SCK
        PB5     ------> SPI3_MOSI
        */
        HAL_GPIO_DeInit(GPIOC, GPIO_PIN_10);
        HAL_GPIO_DeInit(GPIOB, GPIO_PIN_5);
    }
}

/**
 * @brief Complete callback handler - notifies caller task that transfer is done.
 * 
 * @param hspi - SPI handle
 */
void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *hspi)
{
    BaseType_t higher_prio_task_woken = pdFALSE;

    if(hspi == &hspi2) {
        vTaskNotifyGiveFromISR( spi2_task_to_notify,
                                &higher_prio_task_woken );

        spi2_task_to_notify = NULL;
        portYIELD_FROM_ISR(higher_prio_task_woken);
    } else if (hspi == &hspi3) {
        vTaskNotifyGiveFromISR( spi3_task_to_notify,
                                &higher_prio_task_woken );

        spi3_task_to_notify = NULL;
        portYIELD_FROM_ISR(higher_prio_task_woken);
    }
}
