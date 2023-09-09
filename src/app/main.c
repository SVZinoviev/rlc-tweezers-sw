#include "stm32f3xx_hal.h"
#include "system_clock.h"

int main(void)
{
    system_clock_init();

    while(1);

    return 0;
}