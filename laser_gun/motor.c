#include "motor.h"
#include "cycfg_peripherals.h"

#define MOTOR_PWM_PERIOD 3199U

static volatile bool     buzzing = false;
static volatile uint32_t buzz_end_ms = 0;
// second buzz of a double buzz (0 = none queued)
static volatile uint8_t  second_percent = 0;
static volatile uint32_t second_start_ms = 0;
static volatile uint32_t second_duration_ms = 0;

void motor_set_duty(uint8_t percent)
{
    if (percent > 100U) percent = 100U;

    uint32_t on_ticks = ((MOTOR_PWM_PERIOD + 1U) * percent) / 100U;
    uint32_t compare  = (MOTOR_PWM_PERIOD + 1U) - on_ticks;

    XMC_CCU4_SLICE_SetTimerCompareMatch(MOTOR_PWM_CCU_HW, (uint16_t)compare);
    XMC_CCU4_EnableShadowTransfer(ccu4_0_HW, XMC_CCU4_SHADOW_TRANSFER_SLICE_1);
}

void motor_init(void)
{
    XMC_CCU4_SLICE_StopClearTimer(MOTOR_PWM_CCU_HW);
    XMC_CCU4_SLICE_SetTimerPeriodMatch(MOTOR_PWM_CCU_HW, MOTOR_PWM_PERIOD);
    motor_set_duty(0);
    XMC_CCU4_SLICE_StartTimer(MOTOR_PWM_CCU_HW);
}

void motor_buzz(uint8_t percent, uint32_t duration_ms, uint32_t now_ms)
{
    second_percent = 0; // a new buzz cancels a queued second buzz
    buzz_end_ms = now_ms + duration_ms;
    buzzing = true;
    motor_set_duty(percent);
}

void motor_double_buzz(uint8_t percent, uint32_t on_ms, uint32_t gap_ms, uint32_t now_ms)
{
    motor_buzz(percent, on_ms, now_ms);
    second_start_ms = now_ms + on_ms + gap_ms;
    second_duration_ms = on_ms;
    second_percent = percent;
}

void motor_tick(uint32_t now_ms)
{
    if (buzzing && (int32_t)(now_ms - buzz_end_ms) >= 0) {
        motor_set_duty(0);
        buzzing = false;
    }
    if (second_percent != 0U && (int32_t)(now_ms - second_start_ms) >= 0) {
        buzz_end_ms = now_ms + second_duration_ms;
        buzzing = true;
        motor_set_duty(second_percent);
        second_percent = 0;
    }
}
