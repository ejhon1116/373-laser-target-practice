#include "systick.h"

// Increment ms_ticks every ms
void SysTick_Handler(void) { 
    ms_ticks++; 
}