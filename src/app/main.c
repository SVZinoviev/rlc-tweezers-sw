#include "stm32f3xx_hal.h"
#include "system_clock.h"
#include "tim.h"

int main(void)
{
    system_clock_init();

    TIM2_init();
    TIM4_init();

    while(1);

    return 0;
}