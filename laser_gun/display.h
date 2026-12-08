#ifndef DISPLAY_H
#define DISPLAY_H

#include "cybsp.h"
#include "cy_utils.h"
#include <math.h>
#include "font.h"
#include "config.h"

#define LCD_WIDTH   160
#define LCD_HEIGHT  80
#define X_OFFSET    0 
#define Y_OFFSET    24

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

// Space kept between the bottom-corner items and the screen edges
#define SCREEN_PAD        3

// Battery icon (bottom-left corner): 116x44 px body plus a 10 px nub on the right
#define BATTERY_W         116
#define BATTERY_H         44
#define BATTERY_X         SCREEN_PAD
#define BATTERY_Y         (LCD_HEIGHT - SCREEN_PAD - BATTERY_H)

void send_lcd_command(uint8_t command, uint8_t *data, int size);
void set_lcd_color(uint16_t color);
void init_lcd();
void set_address_window(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1);
void draw_pixel(uint8_t x, uint8_t y, uint16_t color);
void fill_rect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t color);
void draw_battery_outline();
void set_charge_level(int chargeLevel, int maxCharge);
// Rainbow battery animation: shift RAINBOW_HUE_STEP degrees every RAINBOW_FRAME_MS
#define RAINBOW_FRAME_MS 50
#define RAINBOW_HUE_STEP 10
#define BATTERY_FILL_W   110  // width of the inside of the battery, in pixels
void draw_battery_rainbow(uint16_t hue_offset, uint8_t filled);

// Text: scale 1 = 5x7 px per char, 2 = 10x14, 3 = 15x21, ... (each char advances 6*scale px)
// smooth = 1 rounds off diagonal edges when scale >= 2
#define FONT_W        5
#define FONT_H        7
#define CHAR_ADVANCE  6   // 5 px glyph + 1 px gap (before scaling)

void draw_char(uint8_t x, uint8_t y, char c, uint8_t scale, uint16_t fg, uint16_t bg, uint8_t smooth);
void draw_string(uint8_t x, uint8_t y, const char *str, uint8_t scale, uint16_t fg, uint16_t bg, uint8_t smooth);
void draw_string_centered(uint8_t y, const char *str, uint8_t scale, uint16_t fg, uint16_t bg, uint8_t smooth);
uint16_t text_width(const char *str, uint8_t scale);

// Game timer: "TIME:" label at scale 1, number at scale 2, bottoms of the text aligned
#define TIMER_VALUE_SCALE 2
#define TIMER_LABEL_X     5
#define TIMER_VALUE_Y     10
#define TIMER_LABEL_Y     (TIMER_VALUE_Y + ((TIMER_VALUE_SCALE - 1) * FONT_H) / 2) // bottom-align with number
#define TIMER_VALUE_X     (TIMER_LABEL_X + 5 * CHAR_ADVANCE + 2)              // just after "TIME:"
// Player label (bottom-right corner), e.g. "P2"
#define PLAYER_LABEL_SCALE 2
#define PLAYER_LABEL_Y     (LCD_HEIGHT - SCREEN_PAD - FONT_H * PLAYER_LABEL_SCALE)


void update_timer_display(uint32_t seconds_remaining);

// Score (top-right corner): "SCORE:" label at scale 1, 2-digit number at scale 2,
// laid out the same way as the timer and right-aligned with SCREEN_PAD
#define MAX_SCORE         99
#define SCORE_VALUE_SCALE 2
#define SCORE_VALUE_Y     TIMER_VALUE_Y
#define SCORE_LABEL_Y     TIMER_LABEL_Y
#define SCORE_VALUE_W     (2 * CHAR_ADVANCE * SCORE_VALUE_SCALE - SCORE_VALUE_SCALE) // 2 digits
#define SCORE_VALUE_X     (LCD_WIDTH - SCREEN_PAD - SCORE_VALUE_W)
#define SCORE_LABEL_X     (SCORE_VALUE_X - 2 - (6 * CHAR_ADVANCE - 1))              // just before, "SCORE:"

#define SCORE_FLASH_MS    500 // score shows in green this long after it goes up
#define SCORE_FLASH_COLOR RGB565(0, 232, 0) // slightly darker than full green
void update_score_display(uint32_t score, uint16_t color);

// Screens
#define GAME_OVER_WIN_COLOR SCORE_FLASH_COLOR
void draw_hud(void);  // normal in-game screen (clears the display first)
void draw_game_over(uint32_t my_score, uint32_t opp_score, uint32_t shots_fired);

#endif