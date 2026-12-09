#ifndef MOTOR_H
#define MOTOR_H
#include "cybsp.h"

void motor_init(void);

void motor_set_duty(uint8_t percent);

void motor_buzz(uint8_t percent, uint32_t duration_ms, uint32_t now_ms);

// two buzzes of on_ms each, gap_ms apart
void motor_double_buzz(uint8_t percent, uint32_t on_ms, uint32_t gap_ms, uint32_t now_ms);

void motor_tick(uint32_t now_ms);

#endif
