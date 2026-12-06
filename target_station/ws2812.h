/*
 * ws2812.h - WS2812B driver for XMC4700 (CCU4 PWM on P0.15).
 *
 * Sets all 16 LEDs to red, green or off at half brightness.
 *
 * Setup:
 *   - CCU4 slice + P0.15 configured in the Device Configurator
 *     (144 MHz, period = 179, passive level HIGH).
 *   - cybsp_init() must run before the first ws2812_set_all().
 *   - Build with optimisation (-O2 / Release).
 *   - This driver defines CCU40_0_IRQHandler; don't define it anywhere else.
 *
 * Usage:
 *   ws2812_set_all(WS2812_RED);     // all 16 red
 *   ws2812_set_all(WS2812_GREEN);   // all 16 green
 *   ws2812_set_all(WS2812_OFF);     // all off
 */

#ifndef WS2812_H
#define WS2812_H

#define WS2812_NUM_LEDS  16u
#define WS2812_LEVEL     128u    /* half brightness (0-255) */

typedef enum {
    WS2812_OFF = 0,
    WS2812_RED,
    WS2812_GREEN
} ws2812_color_t;

/* Set all LEDs to 'color' and return once latched (~0.8 ms).
 * Sets up the timer and interrupt on the first call.
 * Blocking: call it from main code, not from an interrupt handler. */
void ws2812_set_all(ws2812_color_t color);

#endif /* WS2812_H */