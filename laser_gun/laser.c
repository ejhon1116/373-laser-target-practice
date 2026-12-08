#include "laser.h"
#include "cycfg_peripherals.h"
#include "config.h"

static volatile bool     laser_on = false;
static volatile uint32_t pulse_end_ms = 0;

void laser_off(void)
{
    XMC_CCU4_SLICE_StopClearTimer(LASER_PWM_CCU_HW);
    XMC_GPIO_SetMode(LASER_PWM_PORT, LASER_PWM_PIN, XMC_GPIO_MODE_OUTPUT_PUSH_PULL);
    XMC_GPIO_SetOutputLow(LASER_PWM_PORT, LASER_PWM_PIN);
    laser_on = false;
}

void laser_init(void)
{
    XMC_CCU4_SLICE_SetTimerPeriodMatch(LASER_PWM_CCU_HW, LASER_PERIOD);
    XMC_CCU4_SLICE_SetTimerCompareMatch(LASER_PWM_CCU_HW, LASER_COMPARE);
    XMC_CCU4_EnableShadowTransfer(ccu4_0_HW, XMC_CCU4_SHADOW_TRANSFER_SLICE_0);
    laser_off();
}

void laser_fire(uint32_t duration_ms, uint32_t now_ms)
{
    pulse_end_ms = now_ms + duration_ms;
    laser_on = true;
    XMC_GPIO_SetMode(LASER_PWM_PORT, LASER_PWM_PIN, (XMC_GPIO_MODE_t)LASER_PWM_MODE);
    XMC_CCU4_SLICE_StartTimer(LASER_PWM_CCU_HW);
}

bool laser_is_on(void)
{
    return laser_on;
}

void laser_tick(uint32_t now_ms)
{
    if (laser_on && (int32_t)(now_ms - pulse_end_ms) > 0) {
        laser_off();
    }
}
