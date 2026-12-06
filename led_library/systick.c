#include "systick.h"

#include "cybsp.h"

volatile uint32_t ms_ticks = 0u;

void systick_init(void)
{
    SysTick_Config(SystemCoreClock / 1000u);   /* 1 ms tick */
    NVIC_SetPriority(SysTick_IRQn, 2u);
}

// Increment ms_ticks every ms
void SysTick_Handler(void)
{
    ms_ticks++;
}
