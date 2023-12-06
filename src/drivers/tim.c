#include "tim.h"
#include "system_error.h"

static TIM_HandleTypeDef htim2;
static TIM_HandleTypeDef htim4;

static uint32_t periods[] = {3999, 399, 39};

/* TIM2 init function */
void TIM_timing_gen_init(void)
{
    TIM_ClockConfigTypeDef sClockSourceConfig = {0};
    TIM_MasterConfigTypeDef sMasterConfig = {0};
    TIM_OC_InitTypeDef sConfigOC = {0};

    htim2.Instance = TIM2;
    htim2.Init.Prescaler = 0;
    htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim2.Init.Period = 399;
    htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_Base_Init(&htim2) != HAL_OK)
    {
        error_handler();
    }
    sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    if (HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig) != HAL_OK)
    {
        error_handler();
    }
    sMasterConfig.MasterOutputTrigger = TIM_TRGO_OC1REF;
    sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
    {
        error_handler();
    }

    sConfigOC.OCMode = TIM_OCMODE_PWM1;
    sConfigOC.Pulse = htim2.Init.Period / 2;
    sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_OC_ConfigChannel(&htim2, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
    {
        error_handler();
    }

    // TIMER4
    // Needs for the delayed ADC start.
    htim4.Instance = TIM4;
    htim4.Init.Prescaler = 128;
    htim4.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim4.Init.Period = 65535; 
    htim4.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim4.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_Base_Init(&htim4) != HAL_OK)
    {
        error_handler();
    }

    sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_ITR1;
    if(HAL_TIM_ConfigClockSource(&htim4, &sClockSourceConfig) != HAL_OK)
    {
        error_handler();
    }

    sConfigOC.OCMode = TIM_OCMODE_PWM1;
    sConfigOC.Pulse = 100;
    sConfigOC.OCPolarity = TIM_OCPOLARITY_LOW;
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_OC_ConfigChannel(&htim4, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
    {
        error_handler();
    }

    // Prevent reloading
    htim4.Instance->CR1 |= TIM_CR1_OPM;

    HAL_TIM_Base_Start(&htim4);
    HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_1);

    HAL_TIM_Base_Start(&htim2);
    HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);
}

void TIM_timing_gen_set_frequency(enum timing_gen_freq freq)
{
    uint32_t period = periods[freq];

    // Disable and reset counters
    htim2.Instance->CR1 &= ~TIM_CR1_CEN;
    htim4.Instance->CR1 &= ~TIM_CR1_CEN;
    htim2.Instance->EGR |= TIM_EGR_UG;
    htim4.Instance->EGR |= TIM_EGR_UG;

    // Load periods to be sure that stabilization period on TIM4
    // will not be so large for low frequencies
    // 4000 / period - because 51.2 MHz / 40 = 1.28 MHz, with 128 DAC pts gives 10 kHz output signal
    // For stabilizing let's say 100 periods.
    // For 1 kHz 20 periods
    // For 100 Hz 2 periods, to be on the safe side let's add more periods.
    htim2.Instance->ARR = period;
    htim2.Instance->CNT = 0;
    htim2.Instance->CCR1 = period / 2; // For the filter
    htim4.Instance->CCR1 = (4000 / (period + 1)) + 4;

    // htim4.Instance->CR1 |= TIM_CR1_CEN;
    // htim2.Instance->CR1 |= TIM_CR1_CEN;
}

void TIM_timing_gen_stop(void)
{
    htim2.Instance->CR1 &= ~TIM_CR1_CEN;
    htim4.Instance->CR1 &= ~TIM_CR1_CEN;
    htim2.Instance->EGR |= TIM_EGR_UG;
    htim4.Instance->EGR |= TIM_EGR_UG;
}

void TIM_timing_gen_start(void)
{
    htim4.Instance->CR1 |= TIM_CR1_CEN;
    htim2.Instance->CR1 |= TIM_CR1_CEN;
}

void HAL_TIM_Base_MspInit(TIM_HandleTypeDef *tim_baseHandle)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    if (tim_baseHandle->Instance == TIM2)
    {
        /* TIM2 clock enable */
        __HAL_RCC_TIM2_CLK_ENABLE();

        __HAL_RCC_GPIOA_CLK_ENABLE();
        /**TIM2 GPIO Configuration
        PA0     ------> TIM2_CH1
        */
        GPIO_InitStruct.Pin = GPIO_PIN_0;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
        GPIO_InitStruct.Alternate = GPIO_AF1_TIM2;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    }
    else if (tim_baseHandle->Instance == TIM4)
    {
        /* TIM4 clock enable */
        __HAL_RCC_TIM4_CLK_ENABLE();

        __HAL_RCC_GPIOB_CLK_ENABLE();
        /**TIM4 GPIO Configuration
        PB6     ------> TIM4_CH1
        */
        GPIO_InitStruct.Pin = GPIO_PIN_6;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
        GPIO_InitStruct.Alternate = GPIO_AF2_TIM4;
        HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
    }
}

void HAL_TIM_Base_MspDeInit(TIM_HandleTypeDef *tim_baseHandle)
{

    if (tim_baseHandle->Instance == TIM2)
    {
        /* Peripheral clock disable */
        __HAL_RCC_TIM2_CLK_DISABLE();

        /**TIM2 GPIO Configuration
        PA0     ------> TIM2_CH1
        */
        HAL_GPIO_DeInit(GPIOA, GPIO_PIN_0);
    }
    else if (tim_baseHandle->Instance == TIM4)
    {
        /* Peripheral clock disable */
        __HAL_RCC_TIM4_CLK_DISABLE();

        /**TIM4 GPIO Configuration
        PB6     ------> TIM4_CH1
        */
        HAL_GPIO_DeInit(GPIOB, GPIO_PIN_6);
    }
}
