#ifndef CONFIG_H
#define CONFIG_H
#include "cybsp.h"
#include "cy_utils.h"

const uint32_t LASER_PULSE_LENGTH = 200; // ms
const uint32_t LASER_TRIGGER_COOLDOWN = 250;
const uint32_t TRIGGER_DEBOUNCE_MS = 50;
const uint32_t MAX_AMMO = 10;

const uint8_t GYRO_POLL_PERIOD = 10; // repoll the gyro every x ms
const float RELOAD_THRESHOLDS[6] = {0.0f, 0.0f, -0.8, 1.0, 0.0f, 0.0f};
const uint32_t RELOAD_TIME_PER_CHARGE = 50;

// haptic motor feedback
const uint8_t FIRE_BUZZ_STRENGTH = 100;
const uint32_t FIRE_BUZZ_MS = 150;
const uint8_t RELOAD_BUZZ_STRENGTH = 60; 
const uint32_t RELOAD_BUZZ_MS = 80;
const uint8_t MAX_AMMO_BUZZ_STRENGTH = 100;
const uint32_t MAX_AMMO_BUZZ_MS = 500;



#endif