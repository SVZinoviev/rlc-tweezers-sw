#include "stm32f3xx_hal.h"
#include "gpio.h"

EXTI_HandleTypeDef hexti_15;

void GPIO_init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    __HAL_RCC_GPIOD_CLK_ENABLE();

    // ADC DRDY
    GPIO_InitStruct.Pin = GPIO_PIN_15;
    GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
    GPIO_InitStruct.Pull = GPIO_PULLDOWN;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    EXTI_ConfigTypeDef exti_config = {0};
    exti_config.GPIOSel = EXTI_GPIOB;
    exti_config.Line = EXTI_LINE_15;
    exti_config.Mode = EXTI_MODE_INTERRUPT;
    exti_config.Trigger = EXTI_TRIGGER_RISING;
    HAL_EXTI_SetConfigLine(&hexti_15, &exti_config);


    // Analog power supply enable
    GPIO_InitStruct.Pin = GPIO_PIN_9;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_9, GPIO_PIN_SET);

    // ADG714 pins
    // ~Reset PB1
    GPIO_InitStruct.Pin = GPIO_PIN_1;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, GPIO_PIN_SET);
    // ~SYNC PA2
    GPIO_InitStruct.Pin = GPIO_PIN_2;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, GPIO_PIN_SET);
}

void GPIO_enable_analog_supply(bool is_enabled)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_9, is_enabled ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void GPIO_set_adg714_sync_pin(bool is_set)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, is_set ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void GPIO_set_adg714_reset_pin(bool is_set)
{
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1, is_set ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
