#include "tim.h"
#include "system_error.h"

static TIM_HandleTypeDef htim1;
static TIM_HandleTypeDef htim2;
static TIM_HandleTypeDef htim3;
static TIM_HandleTypeDef htim4;

static uint32_t periods[] = {3999, 399, 39};

/**
 * @brief Timings for the DAC and ADC sampling enable are done by two cascaded timers.
 * @brief First timer (TIM2) produces TRGO signal for the DAC.
 * @brief Second timer (TIM3) is connected to the first timer TRGO as a clock source.
 * @brief Second timer is set to generate a delay between wave generation start and ADC enabling.
 * @brief This delay allows to analog part to stabilize and then outpus signal can be sampled by the ADC.
 * 
 */
void TIM_timing_gen_init(void)
{
    TIM_ClockConfigTypeDef sClockSourceConfig = {0};
    TIM_MasterConfigTypeDef sMasterConfig = {0};
    TIM_OC_InitTypeDef sConfigOC = {0};

    // ADC clock
    htim1.Instance = TIM1;
    htim1.Init.Prescaler = 0;
    htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim1.Init.Period = 4;
    htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_Base_Init(&htim1) != HAL_OK) {
        error_handler();
    }

    if (HAL_TIM_OC_Init(&htim1) != HAL_OK)
    {
        error_handler();
    }

    sConfigOC.OCMode = TIM_OCMODE_PWM1;
    sConfigOC.Pulse = 2;
    sConfigOC.OCPolarity = TIM_OCPOLARITY_LOW;
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_OC_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
    {
        error_handler();
    }

    HAL_TIM_Base_Start(&htim1);
    HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);


    htim2.Instance = TIM2;
    htim2.Init.Prescaler = 1;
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
    sMasterConfig.MasterOutputTrigger = TIM_TRGO_UPDATE;
    sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
    {
        error_handler();
    }

    if (HAL_TIM_OC_Init(&htim2) != HAL_OK)
    {
        error_handler();
    }

    // TIM4 - counts full periods
    htim4.Instance = TIM4;
    htim4.Init.Prescaler = 0;
    htim4.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim4.Init.Period = 127; 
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

    sMasterConfig.MasterOutputTrigger = TIM_TRGO_UPDATE;
    sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
    if (HAL_TIMEx_MasterConfigSynchronization(&htim4, &sMasterConfig) != HAL_OK)
    {
        error_handler();
    }

    // TIMER3
    // Needs for the delayed ADC start.
    htim3.Instance = TIM3;
    htim3.Init.Prescaler = 0;
    htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim3.Init.Period = 65535; 
    htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_Base_Init(&htim3) != HAL_OK)
    {
        error_handler();
    }

    sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_ITR3;
    if(HAL_TIM_ConfigClockSource(&htim3, &sClockSourceConfig) != HAL_OK)
    {
        error_handler();
    }

    sConfigOC.OCMode = TIM_OCMODE_PWM1;
    sConfigOC.Pulse = 100;
    sConfigOC.OCPolarity = TIM_OCPOLARITY_LOW;
    sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_OC_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_4) != HAL_OK)
    {
        error_handler();
    }

    // Prevent reloading
    htim3.Instance->CR1 |= TIM_CR1_OPM;


    // Timers start
    HAL_TIM_Base_Start(&htim4);

    HAL_TIM_Base_Start(&htim3);
    HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_4);

    HAL_TIM_Base_Start(&htim2);
}


/**
 * @brief Setting timing generator frequency from pre-defined one's.
 * @brief These frequencies are multiple of a kHz and DAC wave points count.
 * @brief DAC points num is 128, so freq's are 128, 1280, 12800 kHz to produce 100, 1000, 10000 Hz signals
 * 
 * @param freq - freq code
 */
void TIM_timing_gen_set_frequency(enum timing_gen_freq freq)
{
    uint32_t period = periods[freq];

    // Disable and reset counters
    htim2.Instance->CR1 &= ~TIM_CR1_CEN;
    htim3.Instance->CR1 &= ~TIM_CR1_CEN;
    htim2.Instance->EGR |= TIM_EGR_UG;
    htim3.Instance->EGR |= TIM_EGR_UG;
    htim4.Instance->CNT = 0;

    // Stabilizaion is 2 periods only - for low frequencies.
    htim2.Instance->ARR = period;
    htim2.Instance->CNT = 0;
    htim3.Instance->CCR4 = 1;

    htim2.Instance->CR1 |= TIM_CR1_CEN;
    htim3.Instance->CR1 |= TIM_CR1_CEN;
}

void TIM_sampling_stop()
{
    htim2.Instance->CR1 &= ~TIM_CR1_CEN;
}

/**
 * @brief Stops the timers and update it's registers
 * 
 */
void TIM_timing_gen_stop(void)
{
    htim3.Instance->CR1 &= ~TIM_CR1_CEN;
    htim3.Instance->EGR |= TIM_EGR_UG;
}

/**
 * @brief Enables the timers to produce timing pulses
 * 
 */
void TIM_timing_gen_start(void)
{
    htim3.Instance->EGR |= TIM_EGR_UG;
    htim3.Instance->CR1 |= TIM_CR1_CEN;
}

void HAL_TIM_Base_MspInit(TIM_HandleTypeDef *tim_baseHandle)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    if (tim_baseHandle->Instance == TIM1) {
        __HAL_RCC_TIM1_CLK_ENABLE();
        __HAL_RCC_GPIOA_CLK_ENABLE();
        GPIO_InitStruct.Pin = GPIO_PIN_8;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
        GPIO_InitStruct.Alternate = GPIO_AF6_TIM1;
        HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
    } else if (tim_baseHandle->Instance == TIM2) {
        __HAL_RCC_TIM2_CLK_ENABLE();
    }
    else if (tim_baseHandle->Instance == TIM3)
    {
        /* TIM4 clock enable */
        __HAL_RCC_TIM3_CLK_ENABLE();

        __HAL_RCC_GPIOB_CLK_ENABLE();
        /**TIM4 GPIO Configuration
        PB1     ------> TIM3_CH4
        */
        GPIO_InitStruct.Pin = GPIO_PIN_1;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
        GPIO_InitStruct.Alternate = GPIO_AF2_TIM3;
        HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
    } else if(tim_baseHandle->Instance == TIM4) {
        __HAL_RCC_TIM4_CLK_ENABLE();
    }
}

void HAL_TIM_Base_MspDeInit(TIM_HandleTypeDef *tim_baseHandle)
{

    if (tim_baseHandle->Instance == TIM2)
    {
        /* Peripheral clock disable */
        __HAL_RCC_TIM2_CLK_DISABLE();
    }
    else if (tim_baseHandle->Instance == TIM3)
    {
        /* Peripheral clock disable */
        __HAL_RCC_TIM3_CLK_DISABLE();

        /**TIM4 GPIO Configuration
        PB1     ------> TIM4_CH1
        */
        HAL_GPIO_DeInit(GPIOB, GPIO_PIN_1);
    } else if(tim_baseHandle->Instance == TIM4) {
        __HAL_RCC_TIM4_CLK_DISABLE();
    }
}
