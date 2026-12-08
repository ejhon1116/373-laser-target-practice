#include "systick.h"

#include "cybsp.h"

volatile uint32_t ms_ticks = 0u;

// init 1 ms systick interrupt at priority 2 to not interfere with LED display interrupt 
void systick_init()
{
    SysTick_Config(SystemCoreClock / 1000);
    NVIC_SetPriority(SysTick_IRQn, 2);
}

// Increment ms_ticks every ms
void SysTick_Handler(void)
{
    ms_ticks++;
}
