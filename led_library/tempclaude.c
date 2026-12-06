/*
 * XMC4700: 24 WS2812B LEDs on one data line.
 *
 * countdown_off(colour, duration_ms):
 *   Lights all 24 LEDs in 'colour', then switches them off one at a time
 *   (no fade) so that the last one goes off exactly 'duration_ms' after the
 *   start. With 5000 ms and 24 LEDs, one LED goes off about every 208 ms.
 *   LEDs go off from LED 24 (far end) back towards LED 1 (nearest the MCU);
 *   set OFF_FROM_FAR_END to 0 to go the other way.
 *
 * Same driver as the earlier files, with WS_NUM_LEDS = 24. Use this file
 * INSTEAD of main.c (a project can only have one main()).
 *
 * The CCU4 slice (prescaler, period = 179, passive level HIGH) and the output
 * pin P0.15 are set up in the Device Configurator; cybsp_init() runs that code.
 *
 * Passive level HIGH: high time = CR ticks (6.94 ns each at 144 MHz):
 *   1 bit: CR = 115 -> 0.80 us high, 0.45 us low
 *   0 bit: CR = 58  -> 0.40 us high, 0.85 us low
 *   idle : CR = 0   -> output stays low
 *
 * One frame for 24 LEDs = 576 bits = 0.72 ms, plus 0.3 ms reset.
 * Build with optimisation (-O2 / Release).
 *
 * POWER: each LED draws up to ~20 mA per colour channel at full brightness.
 * 24 LEDs at full white is ~1.4 A, more than the board's USB 5 V can supply.
 * The demo uses the dimmer blue (0, 39, 100), roughly 0.25 A for all 24.
 * For bright colours, power the strip from a separate 5 V supply (common GND).
 */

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

#define WS_NUM_LEDS         24u
#define OFF_FROM_FAR_END    1       /* 1: LED 24 first, 0: LED 1 first       */

#define WS_CR_1         115u
#define WS_CR_0         58u
#define WS_CR_IDLE      0u

#define WS_NUM_BYTES    (WS_NUM_LEDS * 3u)
#define WS_NUM_BITS     (WS_NUM_BYTES * 8u)
#define WS_FIRST_IDLE   800u    /* 1 ms low before the very first frame   */
#define WS_PRE_IDLE     2u      /* short low lead-in on later frames      */
#define WS_POST_IDLE    240u    /* 240 x 1.25 us = 300 us low to latch    */

#define WS_MAX_PERIODS  (WS_FIRST_IDLE + WS_NUM_BITS + WS_POST_IDLE)

typedef struct {
    uint8_t r, g, b;
} colour_t;

static uint8_t           ws_buf[WS_NUM_BYTES];    /* G,R,B per LED           */
static uint16_t          ws_cr[WS_MAX_PERIODS];   /* one CR value per period */
static volatile uint32_t ws_len;
static volatile uint32_t ws_period;
static volatile bool     ws_active = false;
static bool              ws_first  = true;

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

/* ---- Millisecond timing -------------------------------------------------- */

static volatile uint32_t ms_ticks;

void SysTick_Handler(void)
{
    ms_ticks++;
}

static void delay_ms(uint32_t ms)
{
    uint32_t start = ms_ticks;
    while ((ms_ticks - start) < ms) { }
}

static void wait_until(uint32_t start, uint32_t offset_ms)
{
    while ((ms_ticks - start) < offset_ms) { }
}

/* ---- The function -------------------------------------------------------- */

/* Light all LEDs in 'c', then turn them off one by one so the last goes off
 * exactly 'duration_ms' after the start. Each switch-off time is measured from
 * the start, not from the previous LED, so small delays don't add up. */
void countdown_off(colour_t c, uint32_t duration_ms)
{
    for (uint32_t i = 0; i < WS_NUM_LEDS; i++) {
        ws_set(i, c.r, c.g, c.b);
    }
    ws_show();

    uint32_t start = ms_ticks;

    for (uint32_t n = 0; n < WS_NUM_LEDS; n++) {
        /* LED number n+1 goes off at (n+1)/24 of the duration */
        wait_until(start, ((n + 1u) * duration_ms) / WS_NUM_LEDS);

#if OFF_FROM_FAR_END
        uint32_t led = WS_NUM_LEDS - 1u - n;   /* 23, 22, ... 0 */
#else
        uint32_t led = n;                      /* 0, 1, ... 23  */
#endif
        ws_set(led, 0, 0, 0);
        ws_show();
    }
}

/* ---- Demo ---------------------------------------------------------------- */

int main(void)
{
    if (cybsp_init() != CY_RSLT_SUCCESS) {
        while (1) { }
    }

    SysTick_Config(SystemCoreClock / 1000u);   /* 1 ms tick */
    NVIC_SetPriority(SysTick_IRQn, 3u);        /* below the WS2812 interrupt */

    ws_init();

    const colour_t blue = { 0, 39, 100 };

    while (1) {
        countdown_off(blue, 5000u);   /* all on, all off after 5 s */
        delay_ms(1000u);              /* stay dark for 1 s, then repeat */
    }
}
