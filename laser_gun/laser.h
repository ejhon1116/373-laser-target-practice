#ifndef LASER_H
#define LASER_H
#include "cybsp.h"

void laser_init(void);

void laser_fire(uint32_t duration_ms, uint32_t now_ms);

void laser_off(void);

bool laser_is_on(void);

void laser_tick(uint32_t now_ms);

#endif
