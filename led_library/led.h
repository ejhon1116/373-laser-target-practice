#pragma once

#include <stdint.h>
#include "cybsp.h"
#include "xmc_ccu4.h"

// if not using device configurator
#define LED_CLOCK_MODULE       CCU40
#define LED_CLOCK_SLICE        CCU40_CC40
#define LED_CLOCK_SLICE_NUM    0u
#define WS_SHADOW       XMC_CCU4_SHADOW_TRANSFER_SLICE_0
#define WS_IRQn         CCU40_0_IRQn
#define WS_IRQHandler   CCU40_0_IRQHandler
#define WS_PIN          P0_15
#define WS_PIN_MODE     XMC_GPIO_MODE_OUTPUT_PUSH_PULL_ALT3

#define LED_PR           179u
#define LED_CR_IDLE      0u

#define NUM_RINGS 15u
#define NUM_LED_IN_RING 24u
#define NUM_START_RINGS 5u

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} led;

static const led BLUE = {0, 0, 255};

// static vars automatically zero-initialized
static led led_buffer[360];

// init clock and other setup
void init_clock_setup();

// set leds
void set_leds();

// initialize N leds for a specific amount of time
void init_leds();

// turn off LED at index after it is shot
void turn_off_led(int index);

// turn on new LED after another one is shot/expires and countdown
void turn_on_rand_led(int countdown_duration);