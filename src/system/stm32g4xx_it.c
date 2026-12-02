#include "stm32g4xx_it.h"
#include "stm32g4xx_hal.h"
#include "spi.h"
#include "adc.h"
#include "i2c.h"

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
extern TIM_HandleTypeDef time_base_tim_hndl;

/**
 * @brief This function handles TIM15 global interrupt.
 */
void TIM1_BRK_TIM15_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&time_base_tim_hndl);
}

/**
 * @brief SPI2 TX DMA channel interrupt.
 */
void DMA1_Channel1_IRQHandler(void)
{
    SPI2_DMA_tx_IRQ_handler();
}

/**
 * @brief SPI2 RX DMA channel interrupt.
 */
void DMA1_Channel2_IRQHandler(void)
{
    SPI2_DMA_IRQ_handler();
}

void SPI2_IRQHandler(void)
{
    SPI2_IRQ_handler();
}

void SPI3_IRQHandler(void)
{
    SPI3_IRQ_handler();
}

extern DMA_HandleTypeDef hdma_dac1_ch2;
void DMA2_Channel1_IRQHandler()
{
    HAL_DMA_IRQHandler(&hdma_dac1_ch2);
}

void I2C1_EV_IRQHandler(void)
{
    I2C1_ev_irq_handler();
}

void I2C1_ER_IRQHandler(void)
{
    I2C1_er_irq_handler();
}

