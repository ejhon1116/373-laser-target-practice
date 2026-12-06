#pragma once

#include <stdbool.h>
#include <stdint.h>

#define NUM_RINGS            15u
#define NUM_LED_IN_RING      24u
#define NUM_LEDS             (NUM_RINGS * NUM_LED_IN_RING)
#define NUM_START_RINGS      5u

#define TARGET_LIFETIME_MS   5000u
#define LED_MIN_FRAME_MS     20u

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} led_colour_t;

// Turn all LEDs off and set up CCU40 slice 0, P0.15, LED interrupt .
void led_init(void);

/* Start a game: light NUM_START_RINGS random targets. now_ms = ms_ticks;
 * it also seeds the random generator, so call it at a human-chosen moment
 * (e.g. on a button press) for a different game every time. */
// start the game
 void led_start_game(uint32_t now_ms);

// end the game
void led_stop_game(void);

// updates leds
void led_update(uint32_t now_ms);

// turn off a hit target and enable a new target
bool led_target_hit(uint8_t ring, uint32_t now_ms);

// check if ring is currently active
bool led_target_active(uint8_t ring);
