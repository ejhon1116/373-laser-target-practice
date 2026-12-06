/*
 * ws2812.c - WS2812B driver for XMC4700 (see ws2812.h).
 *
 * Driver core is the known-working 24-LED countdown code, unchanged except
 * for WS_NUM_LEDS and the public ws2812_set_all() wrapper.
 *
 * Passive level HIGH: high time = CR ticks (6.94 ns each at 144 MHz):
 *   1 bit: CR = 115 -> 0.80 us high, 0.45 us low
 *   0 bit: CR = 58  -> 0.40 us high, 0.85 us low
 *   idle : CR = 0   -> output stays low
 *
 * One frame for 16 LEDs = 384 bits = 0.48 ms, plus 0.3 ms reset.
 */
 
#include "ws2812.h"
 
#include <stdbool.h>
#include <stdint.h>
#include "cybsp.h"
#include "xmc_ccu4.h"
 
/* ---- Match these to the slice that drives P0.15 -------------------------
 * See GeneratedSource/cycfg_peripherals.h for the generated names.
 */
#define WS_MODULE       CCU40
#define WS_SLICE        CCU40_CC40
#define WS_SHADOW       XMC_CCU4_SHADOW_TRANSFER_SLICE_0
#define WS_IRQn         CCU40_0_IRQn
#define WS_IRQHandler   CCU40_0_IRQHandler
/* ------------------------------------------------------------------------- */
 
#define WS_NUM_LEDS     WS2812_NUM_LEDS
 
#define WS_CR_1         115u
#define WS_CR_0         58u
#define WS_CR_IDLE      0u
 
#define WS_NUM_BYTES    (WS_NUM_LEDS * 3u)
#define WS_NUM_BITS     (WS_NUM_BYTES * 8u)
#define WS_FIRST_IDLE   800u    /* 1 ms low before the very first frame   */
#define WS_PRE_IDLE     2u      /* short low lead-in on later frames      */
#define WS_POST_IDLE    240u    /* 240 x 1.25 us = 300 us low to latch    */
 
#define WS_MAX_PERIODS  (WS_FIRST_IDLE + WS_NUM_BITS + WS_POST_IDLE)
 
static uint8_t           ws_buf[WS_NUM_BYTES];    /* G,R,B per LED           */
static uint16_t          ws_cr[WS_MAX_PERIODS];   /* one CR value per period */
static volatile uint32_t ws_len;
static volatile uint32_t ws_period;
static volatile bool     ws_active = false;
static bool              ws_first  = true;
static bool              ws_initialised = false;
 
/* ---- WS2812B driver ------------------------------------------------------ */
 
void WS_IRQHandler(void)
{
    WS_SLICE->SWR = CCU4_CC4_SWR_RPM_Msk;          /* clear period-match flag */
 
    uint32_t n = ws_period;
    if (n < ws_len) {
        WS_SLICE->CRS   = ws_cr[n];                /* next compare value      */
        WS_MODULE->GCSS = (uint32_t)WS_SHADOW;     /* load it at next period  */
        ws_period = n + 1u;
    } else {
        /* Frame done: timer keeps running with CR = 0 (line low). */
        XMC_CCU4_SLICE_DisableEvent(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
        ws_active = false;
    }
}
 
static void ws_init(void)
{
    XMC_CCU4_SLICE_DisableEvent(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
    XMC_CCU4_SLICE_SetInterruptNode(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH,
                                    XMC_CCU4_SLICE_SR_ID_0);
 
    /* CR = 0 (line low) and keep the timer running from now on. */
    XMC_CCU4_SLICE_StopClearTimer(WS_SLICE);
    XMC_CCU4_SLICE_SetTimerCompareMatch(WS_SLICE, WS_CR_IDLE);
    XMC_CCU4_EnableShadowTransfer(WS_MODULE, WS_SHADOW);
    XMC_CCU4_SLICE_StartTimer(WS_SLICE);
 
    NVIC_SetPriority(WS_IRQn, 0u);
    NVIC_ClearPendingIRQ(WS_IRQn);
    NVIC_EnableIRQ(WS_IRQn);
}
 
static void ws_set(uint32_t i, uint8_t r, uint8_t g, uint8_t b)
{
    if (i >= WS_NUM_LEDS) {
        return;
    }
    ws_buf[i * 3u + 0u] = g;   /* WS2812B order: G, R, B */
    ws_buf[i * 3u + 1u] = r;
    ws_buf[i * 3u + 2u] = b;
}
 
static void ws_show(void)
{
    while (ws_active) {
        /* wait for the previous frame */
    }
 
    /* Build the whole frame as compare values: lead-in, bits, latch. */
    uint32_t k   = 0;
    uint32_t pre = ws_first ? WS_FIRST_IDLE : WS_PRE_IDLE;
    ws_first = false;
 
    for (uint32_t i = 0; i < pre; i++) {
        ws_cr[k++] = WS_CR_IDLE;
    }
    for (uint32_t byte = 0; byte < WS_NUM_BYTES; byte++) {
        uint8_t v = ws_buf[byte];
        for (uint8_t mask = 0x80u; mask != 0u; mask >>= 1) {   /* MSB first */
            ws_cr[k++] = (v & mask) ? WS_CR_1 : WS_CR_0;
        }
    }
    for (uint32_t i = 0; i < WS_POST_IDLE; i++) {
        ws_cr[k++] = WS_CR_IDLE;
    }
 
    ws_len    = k;
    ws_period = 0u;
    ws_active = true;
 
    XMC_CCU4_SLICE_ClearEvent(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
    NVIC_ClearPendingIRQ(WS_IRQn);
    XMC_CCU4_SLICE_EnableEvent(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
 
    while (ws_active) {
        /* wait until latched */
    }
}
 
/* ---- Public API ---------------------------------------------------------- */
 
void ws2812_set_all(ws2812_color_t color)
{
    if (!ws_initialised) {
        ws_init();
        ws_initialised = true;
    }
 
    uint8_t r = (color == WS2812_RED)   ? (uint8_t)WS2812_LEVEL : 0u;
    uint8_t g = (color == WS2812_GREEN) ? (uint8_t)WS2812_LEVEL : 0u;
 
    for (uint32_t i = 0; i < WS_NUM_LEDS; i++) {
        ws_set(i, r, g, 0u);
    }
    ws_show();
}
 