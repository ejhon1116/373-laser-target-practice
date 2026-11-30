#pragma once

#include <stdint.h>

volatile uint32_t ms_ticks;

// Basestation XMC SysTick handler definition
void SysTick_Handler(void);