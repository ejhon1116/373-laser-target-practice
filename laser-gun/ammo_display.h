#ifndef AMMO_DISPLAY_H
#define AMMO_DISPLAY_H

#include "cybsp.h"
#include "cy_utils.h"
#include <math.h>
#include "font.h"

#define LCD_WIDTH   160
#define LCD_HEIGHT  80
#define X_OFFSET    0   // Use 26 if your glass is the (26, 1) variant
#define Y_OFFSET    24    // Use 1 if your glass is the (26, 1) variant

#define RGB565(r, g, b) ((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))

#define COLOR_BLACK   0x0000
#define COLOR_WHITE   0xFFFF
#define COLOR_RED     RGB565(255, 0, 0)
#define COLOR_GREEN   RGB565(0, 255, 0)
#define COLOR_BLUE    RGB565(0, 0, 255)
#define COLOR_YELLOW  RGB565(255, 255, 0)
#define COLOR_ORANGE  RGB565(255, 179, 0)
#define BACKGROUND_COLOR COLOR_WHITE

#define CHARGE_LEVELS 10

void send_lcd_command(uint8_t command, uint8_t *data, int size);
void set_lcd_color(uint16_t color);
void init_lcd();
void set_address_window(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1);
void draw_pixel(uint8_t x, uint8_t y, uint16_t color);
void fill_rect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color);
void draw_battery_outline();
void set_charge_level(int chargeLevel, int maxCharge);
void DrawChar5x7_Row(uint8_t x, uint8_t y, const uint8_t glyph[7], uint16_t fg, uint16_t bg);
void DrawString5x7(uint8_t x, uint8_t y, const char *str, uint16_t fg, uint16_t bg);

#endif