#include "ext_interrupts.h"

#include "stm32g4xx_hal.h"

struct exti_line {
    EXTI_HandleTypeDef hexti_handle;
    EXTI_ConfigTypeDef exti_config;
};

static struct exti_line exti_lines[16];

void ext_interrupts_init(void)
{
    exti_lines[11].exti_config.GPIOSel = EXTI_GPIOB;
    exti_lines[11].exti_config.Line = EXTI_LINE_11;
    exti_lines[11].exti_config.Mode = EXTI_MODE_INTERRUPT;
    exti_lines[11].exti_config.Trigger = EXTI_TRIGGER_NONE;

    HAL_EXTI_SetConfigLine(&exti_lines[11].hexti_handle, &exti_lines[11].exti_config);

    exti_lines[11].exti_config.Trigger = EXTI_TRIGGER_FALLING;
    HAL_NVIC_SetPriority(EXTI15_10_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
}

int ext_interrupts_set_cb(uint32_t line, void (*cb)(void))
{
    if(line > 15) return -1;

    HAL_EXTI_RegisterCallback(&exti_lines[line].hexti_handle, HAL_EXTI_COMMON_CB_ID, cb);

    return 0;
}

void ext_interrupts_enable(uint32_t line)
{
    line &= 0x0F;
    EXTI->FTSR1 |= (((exti_lines[line].exti_config.Trigger & EXTI_TRIGGER_FALLING) >> 1) << line);
    EXTI->RTSR1 |= ((exti_lines[line].exti_config.Trigger & EXTI_TRIGGER_RISING) << line);
}

void ext_interrupts_disable(uint32_t line)
{
    line &= 0x0F;
    EXTI->FTSR1 &= ~(1uL << line);
    EXTI->RTSR1 &= ~(1uL << line);
}

void ext_interrupts_clear_pending(uint32_t line)
{
    EXTI->PR1 |= 1uL << (line & 0x0F);
}

// IRQ Handlers
void EXTI15_10_IRQHandler(void)
{
    HAL_EXTI_IRQHandler(&exti_lines[11].hexti_handle);
}