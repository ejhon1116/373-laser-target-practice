#pragma once

#include <stdbool.h>
#include <stdint.h>

#define NUM_RINGS            15u
#define NUM_LED_IN_RING      16u
#define NUM_LEDS             (NUM_RINGS * NUM_LED_IN_RING)
#define NUM_START_RINGS      5u

#define TARGET_LIFETIME_MS   5000u
#define LED_MIN_FRAME_MS     20u
#define LED_BRIGHTNESS_PCT   12u    // all LED colors are scaled to this % of full brightness
#define HIT_FLASH_MS         500u   // how long a hit target stays in the shooter's color...
#define HIT_FADE_MS          250u   // ...then it fades to off over this long (it can't become a new target until it's off)

#define RAINBOW_TARGET_LIFETIME_MS 2000u  // how long a rainbow target stays up
#define RAINBOW_SPIN_MS            40u    // the rainbow moves one LED around the ring this often

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} led_color_t;

// Turn all LEDs off and set up CCU40 slice 2 (CC42), P1.1, LED interrupt.
void led_init();

// start the game
 void led_start_game(uint32_t now_ms);

// start countdown shown before each game (rings are numbered 1-15 in wiring order):
//     top:    11 12 13 14 15
//     middle: 10  9  8  7  6
//     bottom:  1  2  3  4  5
// red (all rings) -> yellow (middle 3x3) -> green (middle column), COUNTDOWN_STEP_MS each,
// then the game starts. COUNTDOWN_ANIMATED 1 = spinning/filling animation with a GO flash at
// the end, 0 = the plain version (one still frame per color).
#define COUNTDOWN_ANIMATED  1
#define COUNTDOWN_STEPS     3u
#define COUNTDOWN_STEP_MS   1000u
#define COUNTDOWN_TOTAL_MS  (COUNTDOWN_STEPS * COUNTDOWN_STEP_MS)

// end of game "ink battle": P1 red floods in from the left, P2 blue from the right,
// they fight over the board and the winner takes all of it (tie: the board turns purple).
// Then it stays up (breathing) until the station moves on (END_SCREEN_MS in main.c).
#define END_RUSH_MS    1000u   // both colors flood in and crash in the middle
#define END_TUG_MS     3000u   // tug of war around the middle (doesn't give away the winner)
#define END_HOLD_MS    1000u   // standoff: the line trembles in the middle
#define END_PUSH_MS    1200u   // the winner breaks through and sweeps the board
// when the winner is revealed (the breakthrough starts); the station sends the
// final scores then, which is what brings up the results screen on the guns
#define END_REVEAL_MS  (END_RUSH_MS + END_TUG_MS + END_HOLD_MS)
// when the breakthrough is done and the winner's color (purple for a tie) fills the board
#define END_WIN_MS     (END_REVEAL_MS + END_PUSH_MS)
void led_end_begin(uint8_t p1_score, uint8_t p2_score);
// call every loop with ms since the game ended
void led_end_update(uint32_t elapsed_ms);

// Ready-up screen: ring 9 (red, P1) and ring 7 (blue, P2) are the only targets.
// Hitting your ring spreads your color over the 3x3 area around it; where the two
// areas overlap (the middle column) turns purple once both players are ready.
#define READY_P1_RING        8u     // ring 9 (ring number - 1)
#define READY_P2_RING        6u     // ring 7
#define READY_SPREAD_MS      180u   // the color reaches each next ring out this much later
#define READY_FILL_MS        220u   // how long one ring takes to fill
void led_ready_begin(void);
// mark player 1 or 2 ready (starts their color spreading); repeat calls do nothing
void led_ready_set(uint8_t player, uint32_t now_ms);
// call every loop while the ready screen is up
void led_ready_update(uint32_t now_ms);

// clear the board and show the first countdown frame
void led_countdown_begin(void);
// call every loop during the countdown with ms since it began
void led_countdown_update(uint32_t elapsed_ms);

// updates leds
void led_update(uint32_t now_ms);

// flash a hit target in the color of the player who hit it (1 = red, 2 = blue),
// then turn it off, and enable a new target
bool led_target_hit(uint8_t ring, uint8_t player, uint32_t now_ms);

// check if ring is currently active
bool led_target_active(uint8_t ring);

// spawn a rainbow target on a free ring (in addition to the normal targets).
// It lasts RAINBOW_TARGET_LIFETIME_MS and isn't replaced when it's hit or expires.
// Returns false if no ring was free.
bool led_spawn_rainbow(uint32_t now_ms);

// check if ring is currently an active rainbow target
bool led_target_rainbow(uint8_t ring);
