#ifndef CONFIG_H
#define CONFIG_H
#include "cybsp.h"
#include "cy_utils.h"

static const uint32_t LASER_PULSE_LENGTH = 200; // ms
static const uint32_t LASER_TRIGGER_COOLDOWN = 250;
static const uint32_t TRIGGER_DEBOUNCE_MS = 50;
static const uint32_t MAX_AMMO = 10;

static const uint8_t GYRO_POLL_PERIOD = 10; // repoll the gyro every x ms
static const float RELOAD_THRESHOLDS[6] = {0.0f, 0.0f, -0.8, 1.0, 0.0f, 0.0f};
static const uint32_t RELOAD_TIME_PER_CHARGE = 50;

// haptic motor feedback
static const uint8_t FIRE_BUZZ_STRENGTH = 100;
static const uint32_t FIRE_BUZZ_MS = 150;
static const uint8_t RELOAD_BUZZ_STRENGTH = 60; 
static const uint32_t RELOAD_BUZZ_MS = 80;
static const uint8_t MAX_AMMO_BUZZ_STRENGTH = 100;
static const uint32_t MAX_AMMO_BUZZ_MS = 500;

// Timer shown before the first game. Each game's real length comes from the
// target station in its start packet, so the gun and station always match.
static const uint32_t GAME_LENGTH_MS = 60000;

// Receiving this byte over the wireless UART turns on the power-up:
// infinite ammo + rainbow battery.
#define POWERUP_UART_BYTE   0xAA
// Games start (or restart, mid-game) with a PKT_START packet from the station (see wireless_uart.h)
#define START_REPEAT_IGNORE_MS 500 // repeats of the start packet within this long are ignored
// Scores arrive as packets from the station, see wireless_uart.h
#define POWERUP_DURATION_MS 10000 // power-up (rainbow target or sky shots) lasts this long, then ammo goes back to normal
// Full auto during the power-up fires at this % of the normal max fire rate
// (100 = one shot per LASER_TRIGGER_COOLDOWN). The pulse length doesn't change.
#define POWERUP_AUTO_FIRE_RATE_PCT 75
#define POWERUP_AUTO_FIRE_MS (LASER_TRIGGER_COOLDOWN * 100u / POWERUP_AUTO_FIRE_RATE_PCT) // 333 ms at 75%
#define POWERUP_REPEAT_IGNORE_MS 500 // repeats of the station's power-up packet within this long are ignored

// Shooting at the sky SKY_SHOTS_NEEDED times within SKY_SHOT_WINDOW_MS also starts the power-up.
// "Sky" is the opposite tilt from reload: reload is y < -0.8 g, sky is y > +0.8 g.
// (-100 is just a lower limit that can never be hit.)
static const float SKY_THRESHOLDS[6] = {0.0f, 0.0f, -100.0f, 0.8f, 0.0f, 0.0f};
#define SKY_SHOTS_NEEDED   3
#define SKY_SHOT_WINDOW_MS 1500

static const uint8_t PLAYER_NUM = 2;
static const char PLAYER_STR[3] = {'P', '0' + PLAYER_NUM, '\0'};
#define PLAYER_COLOR (PLAYER_NUM == 1 ? COLOR_RED : COLOR_BLUE) // P1 red, P2 blue (matches the target flash)
static const uint32_t LASER_FREQ = PLAYER_NUM == 1 ? 1250 : 750;
static const uint32_t LASER_PERIOD = 32000000UL / LASER_FREQ; // 32 MHz CCU4 clock
static const uint32_t LASER_COMPARE = LASER_PERIOD / 2;




#endif