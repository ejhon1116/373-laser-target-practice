#ifndef CONFIG_H
#define CONFIG_H
#include "cy_utils.h"
#include "cybsp.h"

#define DEBUG_MODE false

static const uint8_t PLAYER_NUM = 1;
static const char PLAYER_STR[3] = {'P', '0' + PLAYER_NUM, '\0'};
#define PLAYER_COLOR (PLAYER_NUM == 1 ? COLOR_RED : COLOR_BLUE)

static const uint32_t LASER_FREQ = PLAYER_NUM == 1 ? 1250 : 750;
static const uint32_t LASER_PERIOD = 32000000UL / LASER_FREQ; // 32 MHz CCU4 clock
static const uint32_t LASER_COMPARE = LASER_PERIOD / 2;

static const uint32_t LASER_PULSE_LENGTH = 200; // ms
static const uint32_t LASER_TRIGGER_COOLDOWN = 250;
static const uint32_t TRIGGER_DEBOUNCE_MS = 50;
static const uint32_t MAX_AMMO = 15;

static const uint8_t GYRO_POLL_PERIOD = 10; // repoll the gyro every x ms
static const float RELOAD_THRESHOLDS[6] = {0.0f, 0.0f, -0.73, 1.0, 0.0f, 0.0f};
static const uint32_t RELOAD_TIME_PER_CHARGE = DEBUG_MODE ? 50 : 120;

// haptic motor feedback
static const uint8_t FIRE_BUZZ_STRENGTH = 100;
static const uint32_t FIRE_BUZZ_MS = 150;
static const uint8_t RELOAD_BUZZ_STRENGTH = 70;
static const uint32_t RELOAD_BUZZ_MS = 50;
static const uint8_t MAX_AMMO_BUZZ_STRENGTH = 100;
static const uint32_t MAX_AMMO_BUZZ_MS = 500;

// out of ammo: the last shot gives a strong double buzz instead of the normal kick
static const uint8_t EMPTY_BUZZ_STRENGTH = 100;
static const uint32_t EMPTY_BUZZ_MS = 500;     // each buzz
static const uint32_t EMPTY_BUZZ_GAP_MS = 0; // pause between the two

// max time for the results to appear on the gun screen
#define RESULTS_FALLBACK_MS 10000

// ignore repeated start packets within this time period
#define START_REPEAT_IGNORE_MS 500

// rainbow powerup
#define POWERUP_DURATION_MS 10000
#define POWERUP_AUTO_FIRE_RATE_PCT 75
#define POWERUP_AUTO_FIRE_MS (LASER_TRIGGER_COOLDOWN * 100u / POWERUP_AUTO_FIRE_RATE_PCT) // 333 ms at 75%
#define POWERUP_REPEAT_IGNORE_MS 500 // repeats of the station's power-up packet within this long are ignored

// debug rainbow powerup mode
static const float SKY_THRESHOLDS[6] = {0.0f, 0.0f, -100.0f, DEBUG_MODE ? 0.8f : 100.0f, 0.0f, 0.0f};
#define SKY_SHOTS_NEEDED 3
#define SKY_SHOT_WINDOW_MS 1500

#endif
