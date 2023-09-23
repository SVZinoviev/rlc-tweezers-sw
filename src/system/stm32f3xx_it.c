#include "stm32f3xx_it.h"
#include "stm32f3xx_hal.h"

/**
 * @brief This function handles Non maskable interrupt.
 */
void NMI_Handler(void)
{
    while (1)
    {
    }
}

/**
 * @brief This function handles Hard fault interrupt.
 */
void HardFault_Handler(void)
{
    while (1)
    {
    }
}

/**
 * @brief This function handles Memory management fault.
 */
void MemManage_Handler(void)
{
    while (1)
    {
    }
}

/**
 * @brief This function handles Prefetch fault, memory access fault.
 */
void BusFault_Handler(void)
{
    while (1)
    {
    }
}

/**
 * @brief This function handles Undefined instruction or illegal state.
 */
void UsageFault_Handler(void)
{
    while (1)
    {
    }
}

/**
 * @brief This function handles Debug monitor.
 */
void DebugMon_Handler(void)
{
}

/******************************************************************************/
/* STM32F3xx Peripheral Interrupt Handlers                                    */
/* Add here the Interrupt Handlers for the used peripherals.                  */
/* For the available peripheral interrupt handler names,                      */
/* please refer to the startup file (startup_stm32f3xx.s).                    */
/******************************************************************************/
extern TIM_HandleTypeDef htim12;
extern SPI_HandleTypeDef hspi1;
extern SPI_HandleTypeDef hspi3;

/**
 * @brief This function handles TIM12 global interrupt.
 */
void TIM12_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim12);
}

/**
 * @brief This function handles DMA1 channel3 global interrupt.
 */
extern DMA_HandleTypeDef hdma_spi1_tx;
void DMA1_Channel3_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_spi1_tx);
}

extern DMA_HandleTypeDef hdma_spi1_rx;
void DMA1_Channel2_IRQHandler(void)
{
    uint32_t flag_it = hdma_spi1_rx.DmaBaseAddress->ISR;
    uint32_t source_it = hdma_spi1_rx.Instance->CCR;

    if ((RESET != (flag_it & (DMA_FLAG_TC1 << hdma_spi1_rx.ChannelIndex))) && (RESET != (source_it & DMA_IT_TC)))
    {
        hdma_spi1_rx.Instance->CCR &= ~(DMA_IT_TC | DMA_IT_TE);
        hdma_spi1_rx.DmaBaseAddress->IFCR = DMA_FLAG_TC1 << hdma_spi1_rx.ChannelIndex;
        CLEAR_BIT(hspi1.Instance->CR2, SPI_CR2_TXDMAEN | SPI_CR2_RXDMAEN);
        __HAL_SPI_DISABLE(&hspi1);
    }
}

void SPI1_IRQHandler(void)
{
    HAL_SPI_IRQHandler(&hspi1);
}

void SPI3_IRQHandler(void)
{
    HAL_SPI_IRQHandler(&hspi3);
}

extern DMA_HandleTypeDef hdma_dac1_ch1;
void DMA2_Channel3_IRQHandler()
{
    HAL_DMA_IRQHandler(&hdma_dac1_ch1);
}

uint8_t tx[] = {0, 0, 0};
uint8_t rx[sizeof(tx)];
extern EXTI_HandleTypeDef hexti_15;
void EXTI15_10_IRQHandler(void)
{
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_8, GPIO_PIN_SET);

    CLEAR_BIT(hspi1.Instance->CR2, SPI_CR2_LDMARX);
    SET_BIT(hspi1.Instance->CR2, SPI_RXFIFO_THRESHOLD);
    hdma_spi1_rx.Instance->CCR &= ~DMA_CCR_EN;

    hdma_spi1_rx.DmaBaseAddress->IFCR = (DMA_FLAG_GL1 << hdma_spi1_rx.ChannelIndex);
    hdma_spi1_rx.Instance->CNDTR = 3;
    hdma_spi1_rx.Instance->CPAR = (uint32_t)&hspi1.Instance->DR;
    hdma_spi1_rx.Instance->CMAR = (uint32_t)rx;

    hdma_spi1_rx.Instance->CCR |= (DMA_IT_TC);
    hdma_spi1_rx.Instance->CCR |= DMA_CCR_EN;
    __HAL_SPI_ENABLE(&hspi1);
    __HAL_SPI_ENABLE_IT(&hspi1, (SPI_IT_ERR));
    SET_BIT(hspi1.Instance->CR2, SPI_CR2_RXDMAEN);

    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_8, GPIO_PIN_RESET);

    HAL_EXTI_IRQHandler(&hexti_15);
}
