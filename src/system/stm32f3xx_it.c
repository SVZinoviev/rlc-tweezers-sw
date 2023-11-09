#include "stm32f3xx_it.h"
#include "stm32f3xx_hal.h"
#include "spi.h"
#include "adc.h"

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
    SPI1_DMA_IRQ_handler();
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

extern UART_HandleTypeDef huart2;
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2);
}

extern I2C_HandleTypeDef hi2c1;
void I2C1_EV_IRQHandler(void)
{
  HAL_I2C_EV_IRQHandler(&hi2c1);
}
