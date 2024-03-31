#include "stm32g4xx_hal.h"
#include "stm32g4xx_hal_tim.h"

#define TIME_BASE_TIMER TIM15
#define TIME_BASE_TIMER_IRQn TIM1_BRK_TIM15_IRQn

#define TIME_BASE_TIMER_CLOCK_ENABLE() __HAL_RCC_TIM15_CLK_ENABLE()

TIM_HandleTypeDef        time_base_tim_hndl;

/**
  * @brief  This function configures the TIME_BASE_TIMER as a time base source.
  *         The time source is configured  to have 1ms time base with a dedicated
  *         Tick interrupt priority.
  * @note   This function is called  automatically at the beginning of program after
  *         reset by HAL_Init() or at any time when clock is configured, by HAL_RCC_ClockConfig().
  * @param  TickPriority: Tick interrupt priority.
  * @retval HAL status
  */
HAL_StatusTypeDef HAL_InitTick(uint32_t TickPriority)
{
    RCC_ClkInitTypeDef    clkconfig;
    uint32_t              uwTimclock, uwAPB1Prescaler = 0U;

    uint32_t              uwPrescalerValue = 0U;
    uint32_t              pFLatency;
    HAL_StatusTypeDef     status;

    /* Enable TIME_BASE_TIMER clock */
    TIME_BASE_TIMER_CLOCK_ENABLE();

    /* Get clock configuration */
    HAL_RCC_GetClockConfig(&clkconfig, &pFLatency);

    /* Get APB1 prescaler */
    uwAPB1Prescaler = clkconfig.APB1CLKDivider;
    /* Compute TIME_BASE_TIMER clock */
    if (uwAPB1Prescaler == RCC_HCLK_DIV1) {
        uwTimclock = HAL_RCC_GetPCLK1Freq();
    } else {
        uwTimclock = 2UL * HAL_RCC_GetPCLK1Freq();
    }

    /* Compute the prescaler value to have TIME_BASE_TIMER counter clock equal to 1MHz */
    uwPrescalerValue = (uint32_t)((uwTimclock / 1000000U) - 1U);

    /* Initialize TIME_BASE_TIMER */
    time_base_tim_hndl.Instance = TIME_BASE_TIMER;

    /* Initialize TIMx peripheral as follow:

    + Period = [(TIME_BASE_TIMERCLK/1000) - 1]. to have a (1/1000) s time base.
    + Prescaler = (uwTimclock/1000000 - 1) to have a 1MHz counter clock.
    + ClockDivision = 0
    + Counter direction = Up
    */
    time_base_tim_hndl.Init.Period = (1000000U / 1000U) - 1U;
    time_base_tim_hndl.Init.Prescaler = uwPrescalerValue;
    time_base_tim_hndl.Init.ClockDivision = 0;
    time_base_tim_hndl.Init.CounterMode = TIM_COUNTERMODE_UP;
    time_base_tim_hndl.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;

    status = HAL_TIM_Base_Init(&time_base_tim_hndl);
    if (status == HAL_OK) {
        /* Start the TIM time Base generation in interrupt mode */
        status = HAL_TIM_Base_Start_IT(&time_base_tim_hndl);
        if (status == HAL_OK) {
            /* Enable the TIME_BASE_TIMER global Interrupt */
            HAL_NVIC_EnableIRQ(TIME_BASE_TIMER_IRQn);
            /* Configure the SysTick IRQ priority */
            if (TickPriority < (1UL << __NVIC_PRIO_BITS)) {
                /* Configure the TIM IRQ priority */
                HAL_NVIC_SetPriority(TIME_BASE_TIMER_IRQn, TickPriority, 0U);
                uwTickPrio = TickPriority;
            } else {
                status = HAL_ERROR;
            }
        }
    }

    /* Return function status */
    return status;
}

/**
  * @brief  Suspend Tick increment.
  * @note   Disable the tick increment by disabling TIME_BASE_TIMER update interrupt.
  * @param  None
  * @retval None
  */
void HAL_SuspendTick(void)
{
    /* Disable TIME_BASE_TIMER update Interrupt */
    __HAL_TIM_DISABLE_IT(&time_base_tim_hndl, TIM_IT_UPDATE);
}

/**
  * @brief  Resume Tick increment.
  * @note   Enable the tick increment by Enabling TIME_BASE_TIMER update interrupt.
  * @param  None
  * @retval None
  */
void HAL_ResumeTick(void)
{
    /* Enable TIME_BASE_TIMER Update interrupt */
    __HAL_TIM_ENABLE_IT(&time_base_tim_hndl, TIM_IT_UPDATE);
}

/**
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIME_BASE_TIMER interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef* htim)
{
    if (htim->Instance == TIME_BASE_TIMER) {
        HAL_IncTick();
    }
}

uint32_t system_time_base_get_tick()
{
    return HAL_GetTick();
}
