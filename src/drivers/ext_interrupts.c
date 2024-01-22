#include "ext_interrupts.h"

#include "stm32g4xx_hal.h"

struct exti_line_s {
    EXTI_HandleTypeDef hexti_handle;
    EXTI_ConfigTypeDef exti_config;
};

static struct exti_line_s exti_lines[16] = {0};

void ext_interrupts_init(void)
{
    struct exti_line_s *line_s;

    line_s = &exti_lines[11];
    line_s->exti_config.GPIOSel = EXTI_GPIOB;
    line_s->exti_config.Line = EXTI_LINE_11;
    line_s->exti_config.Mode = EXTI_MODE_INTERRUPT;
    line_s->exti_config.Trigger = EXTI_TRIGGER_NONE;
    HAL_EXTI_SetConfigLine(&line_s->hexti_handle, &line_s->exti_config);
    // Intended to set mode AFTER configuration
    line_s->exti_config.Trigger = EXTI_TRIGGER_FALLING;

    line_s = &exti_lines[3];
    line_s->exti_config.GPIOSel = EXTI_GPIOB;
    line_s->exti_config.Line = EXTI_LINE_3;
    line_s->exti_config.Mode = EXTI_MODE_INTERRUPT;
    line_s->exti_config.Trigger = EXTI_TRIGGER_NONE;
    HAL_EXTI_SetConfigLine(&line_s->hexti_handle, &line_s->exti_config);
    // Intended to set mode AFTER configuration
    line_s->exti_config.Trigger = EXTI_TRIGGER_FALLING;

    line_s = &exti_lines[4];
    line_s->exti_config.GPIOSel = EXTI_GPIOB;
    line_s->exti_config.Line = EXTI_LINE_4;
    line_s->exti_config.Mode = EXTI_MODE_INTERRUPT;
    line_s->exti_config.Trigger = EXTI_TRIGGER_NONE;
    HAL_EXTI_SetConfigLine(&line_s->hexti_handle, &line_s->exti_config);
    // Intended to set mode AFTER configuration
    line_s->exti_config.Trigger = EXTI_TRIGGER_FALLING;

    line_s = &exti_lines[6];
    line_s->exti_config.GPIOSel = EXTI_GPIOB;
    line_s->exti_config.Line = EXTI_LINE_6;
    line_s->exti_config.Mode = EXTI_MODE_INTERRUPT;
    line_s->exti_config.Trigger = EXTI_TRIGGER_NONE;
    HAL_EXTI_SetConfigLine(&line_s->hexti_handle, &line_s->exti_config);
    // Intended to set mode AFTER configuration
    line_s->exti_config.Trigger = EXTI_TRIGGER_FALLING;

    HAL_NVIC_SetPriority(EXTI15_10_IRQn, EXTI_PREEMPT_PRIO, EXTI_SUB_PRIO);
    HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);

    HAL_NVIC_SetPriority(EXTI9_5_IRQn, EXTI_PREEMPT_PRIO, EXTI_SUB_PRIO);
    HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);

    HAL_NVIC_SetPriority(EXTI4_IRQn, EXTI_PREEMPT_PRIO, EXTI_SUB_PRIO);
    HAL_NVIC_EnableIRQ(EXTI4_IRQn);

    HAL_NVIC_SetPriority(EXTI3_IRQn, EXTI_PREEMPT_PRIO, EXTI_SUB_PRIO);
    HAL_NVIC_EnableIRQ(EXTI3_IRQn);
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

void EXTI9_5_IRQHandler(void)
{
    HAL_EXTI_IRQHandler(&exti_lines[6].hexti_handle);
}

void EXTI3_IRQHandler(void)
{
    HAL_EXTI_IRQHandler(&exti_lines[3].hexti_handle);
}

void EXTI4_IRQHandler(void)
{
    HAL_EXTI_IRQHandler(&exti_lines[4].hexti_handle);
}
