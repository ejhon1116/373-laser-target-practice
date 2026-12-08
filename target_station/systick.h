#pragma once

#include <stdint.h>

extern volatile uint32_t ms_ticks;

void systick_init();

void SysTick_Handler(void);
