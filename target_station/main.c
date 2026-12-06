/******************************************************************************
* File Name:   main.c
*
* Description: Target station. LEDs are green by default. When the CCU42_CC42
*              capture measures 750 Hz +/- 100 Hz, all 16 LEDs turn red for
*              3 s, then back to green.
*
******************************************************************************/
 
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "cybsp.h"
#include "cy_utils.h"
#include "ws2812.h"
 
#define CAP_TIMER_HZ    18000000u   /* capture clock: 55.555 ns per tick    */
#define HIT_FREQ_MIN    650u        /* 750 Hz - 100                          */
#define HIT_FREQ_MAX    850u        /* 750 Hz + 100                          */
#define RED_TIME_MS     3000u
 
/* ---- 1 ms tick ----------------------------------------------------------- */
 
static volatile uint32_t ms_ticks;
 
void SysTick_Handler(void)
{
    ms_ticks++;
}
 
/* ---- printf over the debug UART ------------------------------------------ */
 
int _write(int file, char *ptr, int len)
{
   (void)file;
   for (int i = 0; i < len; i++){
       if (ptr[i] == '\n'){
           XMC_UART_CH_Transmit(CYBSP_DEBUG_UART_HW, '\r');
       }
       XMC_UART_CH_Transmit(CYBSP_DEBUG_UART_HW, ptr[i]);
   }
   return len;
}
 
/* ---- Main ---------------------------------------------------------------- */
 
int main(void)
{
    cy_rslt_t result;
 
    /* Initialize the device and board peripherals */
    result = cybsp_init();
    if (result != CY_RSLT_SUCCESS)
    {
        CY_ASSERT(0);
    }
 
    SysTick_Config(SystemCoreClock / 1000u);   /* 1 ms tick */
    NVIC_SetPriority(SysTick_IRQn, 3u);        /* below the WS2812 interrupt */
 
    ws2812_set_all(WS2812_GREEN);              /* default state */
 
    bool     looking_for_second_edge = false;
    bool     is_red    = false;
    uint32_t red_start = 0u;
 
    for (;;)
    {
        /* Keep reading captures even while red, so no stale value is left
         * over to trigger a false hit when we go back to green. */
        uint32_t cap_val;
        XMC_CCU4_STATUS_t status = XMC_CCU4_SLICE_GetLastCapturedTimerValue(
            CCU42_CC42, XMC_CCU4_SLICE_CAP_REG_SET_LOW, &cap_val);
 
        if (status == XMC_CCU4_STATUS_OK)
        {
            if (!looking_for_second_edge)
            {
                looking_for_second_edge = true;
            }
            else
            {
                looking_for_second_edge = false;
 
                uint32_t period_ticks = cap_val & 0xFFFFu;
                if (period_ticks > 0u)
                {
                    uint32_t freq_hz = CAP_TIMER_HZ / period_ticks;
 
                    if (!is_red && freq_hz >= HIT_FREQ_MIN && freq_hz <= HIT_FREQ_MAX)
                    {
                        ws2812_set_all(WS2812_RED);
                        is_red    = true;
                        red_start = ms_ticks;
                        printf("Hit: %lu Hz\n", (unsigned long)freq_hz);
                    }
                }
            }
        }
 
        /* 3 s after the hit, back to green */
        if (is_red && (ms_ticks - red_start) >= RED_TIME_MS)
        {
            ws2812_set_all(WS2812_GREEN);
            is_red = false;
        }
    }
}
 
/* [] END OF FILE */
 