#pragma once

#include <stdint.h>

/* Milliseconds since systick_init(). Wraps after ~49 days; always compare
 * times as (now - start) >= duration, which stays correct across the wrap. */
extern volatile uint32_t ms_ticks;

/* Start a 1 ms SysTick interrupt. Priority 2: below the LED interrupt (0),
 * leaving 1 free for audio. */
void systick_init(void);

void SysTick_Handler(void);
