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

static const uint32_t GAME_LENGTH_MS = 60000;

// Receiving this byte over the wireless UART turns on the power-up:
// infinite ammo + rainbow battery. (100 is already used for "gun fired".)
#define POWERUP_UART_BYTE   0xAA
#define GAME_START_UART_BYTE 0 // starts the game and the timer countdown
// A hit for this player arrives as the byte PLAYER_NUM (1 for player 1, 2 for player 2)
#define OPPONENT_NUM (PLAYER_NUM == 1 ? 2 : 1) // a hit for the other player
#define POWERUP_DURATION_MS 10000 // power-up lasts this long, then ammo goes back to normal

// Shooting at the sky SKY_SHOTS_NEEDED times within SKY_SHOT_WINDOW_MS also starts the power-up.
// "Sky" is the opposite tilt from reload: reload is y < -0.8 g, sky is y > +0.8 g.
// (-100 is just a lower limit that can never be hit.)
static const float SKY_THRESHOLDS[6] = {0.0f, 0.0f, -100.0f, 0.8f, 0.0f, 0.0f};
#define SKY_SHOTS_NEEDED   3
#define SKY_SHOT_WINDOW_MS 1500

static const uint8_t PLAYER_NUM = 1;
static const char PLAYER_STR[3] = {'P', '0' + PLAYER_NUM, '\0'};
static const uint32_t LASER_FREQ = PLAYER_NUM == 1 ? 1250 : 750;
static const uint32_t LASER_PERIOD = 32000000UL / LASER_FREQ; // 32 MHz CCU4 clock
static const uint32_t LASER_COMPARE = LASER_PERIOD / 2;




#endif