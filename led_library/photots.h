#pragma once

#include <stdbool.h>
#include <stdint.h>

#define NUM_PHOTOTS 15

// Set up the 15 phototransistor inputs as CCU4/CCU8 capture channels
void photots_init(void);

typedef enum {
    GUN_NONE = 0,
    GUN_1 = 1,   // 1250 Hz
    GUN_2 = 2,   //  750 Hz
} gun_t;

// check all phototransistors and return the number of rings that got hit
uint8_t check_phototransistors(uint32_t now_ms, gun_t hits[NUM_PHOTOTS]);
