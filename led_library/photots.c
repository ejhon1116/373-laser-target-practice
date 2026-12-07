#include "photots.h"

#include "cybsp.h"
#include "led.h"
#include "xmc_ccu4.h"
#include "xmc_ccu8.h"
#include "xmc_gpio.h"

#define PT_TICK_HZ              562500
#define PT_GUN1_PERIOD_TICKS    (PT_TICK_HZ / 1250)
#define PT_GUN2_PERIOD_TICKS    (PT_TICK_HZ / 750)
#define PT_TOLERANCE_PCT        15      // 15% tolerance on pwm
#define PT_MIN_GOOD_THRESHOLD   4u      // 4 period hitcount for it to be valid
#define PT_SIGNAL_TIMEOUT_MS    30u     // no in-range period for this long -> start counting again
#define PT_LOCKOUT_MS           300u    // after a hit, ignore that gun on that sensor

// Capture register layout is the same for CCU4 and CCU8.
#define PT_CV_FFL_Msk           CCU4_CC4_CV_FFL_Msk     // new value since last read (cleared by reading)
#define PT_CV_CAPTV_Msk         CCU4_CC4_CV_CAPTV_Msk   // captured timer value

typedef struct {
    XMC_GPIO_PORT_t     *port;
    uint8_t              pin;
    bool                 is_ccu8;
    XMC_CCU4_MODULE_t   *ccu4;
    XMC_CCU4_SLICE_t    *ccu4_slice;
    XMC_CCU8_MODULE_t   *ccu8;
    XMC_CCU8_SLICE_t    *ccu8_slice;
    uint8_t              slice_num;
    uint8_t              input;      // event input select (A=0, B=1, C=2, ...)
} pt_hw_t;

#define PT_CCU4(port_, pin_, mod, sl, num, in) { (port_), (pin_), false, (mod), (sl), NULL, NULL, (num), (in) }
#define PT_CCU8(port_, pin_, mod, sl, num, in) { (port_), (pin_), true, NULL, NULL, (mod), (sl), (num), (in) }

// index is the ring number
static const pt_hw_t pt_hw[NUM_PHOTOTS] = {
    PT_CCU8(XMC_GPIO_PORT0,  6, CCU80, CCU80_CC82, 2, CCU80_IN2_P0_6),  // ring  0  PT09 X1.4
    PT_CCU8(XMC_GPIO_PORT0,  8, CCU80, CCU80_CC81, 1, CCU80_IN1_P0_8),  // ring  1  PT08 X2.10
    PT_CCU4(XMC_GPIO_PORT0, 14, CCU42, CCU42_CC43, 3, CCU42_IN3_P0_14),  // ring  2  PT05 X2.5
    PT_CCU4(XMC_GPIO_PORT0, 15, CCU42, CCU42_CC42, 2, CCU42_IN2_P0_15),  // ring  3  PT04 X2.6
    PT_CCU4(XMC_GPIO_PORT1,  2, CCU40, CCU40_CC41, 1, CCU40_IN1_P1_2),  // ring  4  PT01 X2.11
    PT_CCU4(XMC_GPIO_PORT1, 10, CCU41, CCU41_CC42, 2, CCU41_IN2_P1_10),  // ring  5  PT15 Arduino IO2
    PT_CCU4(XMC_GPIO_PORT2,  6, CCU40, CCU40_CC43, 3, CCU40_IN3_P2_6),  // ring  6  PT02 X2.28
    PT_CCU4(XMC_GPIO_PORT2, 13, CCU43, CCU43_CC42, 2, CCU43_IN2_P2_13),  // ring  7  PT06 X1.31
    PT_CCU8(XMC_GPIO_PORT3,  2, CCU80, CCU80_CC80, 0, CCU80_IN0_P3_2),  // ring  8  PT07 X1.11
    PT_CCU8(XMC_GPIO_PORT3,  3, CCU80, CCU80_CC83, 3, CCU80_IN3_P3_3),  // ring  9  PT10 X2.8
    PT_CCU4(XMC_GPIO_PORT3, 14, CCU42, CCU42_CC41, 1, CCU42_IN1_P3_14),  // ring 10  PT03 X2.7
    PT_CCU8(XMC_GPIO_PORT5,  1, CCU81, CCU81_CC80, 0, CCU81_IN0_P5_1),  // ring 11  PT11 X2.21
    PT_CCU8(XMC_GPIO_PORT5,  2, CCU81, CCU81_CC81, 1, CCU81_IN1_P5_2),  // ring 12  PT12 X2.22
    PT_CCU8(XMC_GPIO_PORT5,  3, CCU81, CCU81_CC82, 2, CCU81_IN2_P5_3),  // ring 13  PT13 X2.23
    PT_CCU8(XMC_GPIO_PORT5,  4, CCU81, CCU81_CC83, 3, CCU81_IN3_P5_4),  // ring 14  PT14 X2.24
};

static const uint16_t gun_period[2] = { PT_GUN1_PERIOD_TICKS, PT_GUN2_PERIOD_TICKS };

// phototransistor state
typedef struct {
    const volatile uint32_t *cv;     // capture register
    gun_t              gun;          // gun the current run of periods matches
    uint8_t            good;         // periods in a row matching that gun
    uint32_t           last_good_ms;
    bool               locked[2];    // in lockout after a hit by that gun
    uint32_t           hit_ms[2];
} pt_state_t;

static pt_state_t pt_state[NUM_PHOTOTS];

// init ccu4 timers
static void pt_init_ccu4(const pt_hw_t *hw) {
    const XMC_CCU4_SLICE_CAPTURE_CONFIG_t cap = {
        .fifo_enable       = false,
        .timer_clear_mode  = XMC_CCU4_SLICE_TIMER_CLEAR_MODE_ALWAYS,
        .same_event        = false,
        .ignore_full_flag  = true,   // always overwrite; we only want the newest period
        .prescaler_mode    = XMC_CCU4_SLICE_PRESCALER_MODE_NORMAL,
        .prescaler_initval = XMC_CCU4_SLICE_PRESCALER_256,
        .float_limit       = 0u,
        .timer_concatenation = false,
    };
    const XMC_CCU4_SLICE_EVENT_CONFIG_t ev = {
        .mapped_input = hw->input,
        .edge         = XMC_CCU4_SLICE_EVENT_EDGE_SENSITIVITY_RISING_EDGE,
        .level        = XMC_CCU4_SLICE_EVENT_LEVEL_SENSITIVITY_ACTIVE_HIGH,
        .duration     = XMC_CCU4_SLICE_EVENT_FILTER_7_CYCLES,
    };

    XMC_CCU4_Init(hw->ccu4, XMC_CCU4_SLICE_MCMS_ACTION_TRANSFER_PR_CR);
    XMC_CCU4_SLICE_CaptureInit(hw->ccu4_slice, &cap);
    XMC_CCU4_SLICE_SetTimerPeriodMatch(hw->ccu4_slice, 0xFFFFu);
    XMC_CCU4_EnableShadowTransfer(hw->ccu4, (uint32_t)XMC_CCU4_SHADOW_TRANSFER_SLICE_0 << (4u * hw->slice_num));
    XMC_CCU4_SLICE_ConfigureEvent(hw->ccu4_slice, XMC_CCU4_SLICE_EVENT_0, &ev);
    XMC_CCU4_SLICE_Capture0Config(hw->ccu4_slice, XMC_CCU4_SLICE_EVENT_0);
    XMC_CCU4_EnableClock(hw->ccu4, hw->slice_num);
    XMC_CCU4_SLICE_SetTimerValue(hw->ccu4_slice, 0u);
    XMC_CCU4_SLICE_StartTimer(hw->ccu4_slice);
}

// init ccu8 timer
static void pt_init_ccu8(const pt_hw_t *hw)
{
    const XMC_CCU8_SLICE_CAPTURE_CONFIG_t cap = {
        .fifo_enable       = false,
        .timer_clear_mode  = XMC_CCU8_SLICE_TIMER_CLEAR_MODE_ALWAYS,
        .same_event        = false,
        .ignore_full_flag  = true,
        .prescaler_mode    = XMC_CCU8_SLICE_PRESCALER_MODE_NORMAL,
        .prescaler_initval = XMC_CCU8_SLICE_PRESCALER_256,
        .float_limit       = 0u,
        .timer_concatenation = false,
    };
    const XMC_CCU8_SLICE_EVENT_CONFIG_t ev = {
        .mapped_input = hw->input,
        .edge         = XMC_CCU8_SLICE_EVENT_EDGE_SENSITIVITY_RISING_EDGE,
        .level        = XMC_CCU8_SLICE_EVENT_LEVEL_SENSITIVITY_ACTIVE_HIGH,
        .duration     = XMC_CCU8_SLICE_EVENT_FILTER_7_CYCLES,
    };

    XMC_CCU8_Init(hw->ccu8, XMC_CCU8_SLICE_MCMS_ACTION_TRANSFER_PR_CR);
    XMC_CCU8_SLICE_CaptureInit(hw->ccu8_slice, &cap);
    XMC_CCU8_SLICE_SetTimerPeriodMatch(hw->ccu8_slice, 0xFFFFu);
    XMC_CCU8_EnableShadowTransfer(hw->ccu8, (uint32_t)XMC_CCU8_SHADOW_TRANSFER_SLICE_0 << (4u * hw->slice_num));
    XMC_CCU8_SLICE_ConfigureEvent(hw->ccu8_slice, XMC_CCU8_SLICE_EVENT_0, &ev);
    XMC_CCU8_SLICE_Capture0Config(hw->ccu8_slice, XMC_CCU8_SLICE_EVENT_0);
    XMC_CCU8_EnableClock(hw->ccu8, hw->slice_num);
    XMC_CCU8_SLICE_SetTimerValue(hw->ccu8_slice, 0u);
    XMC_CCU8_SLICE_StartTimer(hw->ccu8_slice);
}

void photots_init()
{
    const XMC_GPIO_CONFIG_t in = {
        .mode = XMC_GPIO_MODE_INPUT_TRISTATE,
    };

    for (uint32_t i = 0; i < NUM_PHOTOTS; i++) {
        const pt_hw_t *hw = &pt_hw[i];
        pt_state_t *st = &pt_state[i];

        XMC_GPIO_Init(hw->port, hw->pin, &in);

        if (hw->is_ccu8) {
            pt_init_ccu8(hw);
            st->cv = &hw->ccu8_slice->CV[1];
        } else {
            pt_init_ccu4(hw);
            st->cv = &hw->ccu4_slice->CV[1];
        }

        (void)*st->cv;
        st->gun = GUN_NONE;
        st->good = 0;
        for (uint32_t g = 0; g < 2; g++) {
            st->locked[g] = false;
        }
    }
}

// returns which gun is associated with this period, or none if neither
static gun_t classify_period(uint32_t period) {
    for (uint32_t g = 0; g < 2; g++) {
        // get tolerance% of gun frequency
        uint32_t tolerance = (gun_period[g] * PT_TOLERANCE_PCT) / 100;

        // if calculated period is between tolerances, return the correct gun 
        if (period >= gun_period[g] - tolerance && period <= gun_period[g] + tolerance) {
            return (gun_t)(g + 1);
        }
    }
    return GUN_NONE;
}

// populate hits[] with the gun that shot each target and return the total number of hits  
uint8_t check_phototransistors(uint32_t now_ms, gun_t hits[NUM_PHOTOTS])
{
    uint8_t num_hits = 0;

    for (uint32_t i = 0; i < NUM_PHOTOTS; i++) {
        pt_state_t *st = &pt_state[i];

        // get capture value, read clears flag
        uint32_t cv = *st->cv;

        hits[i] = GUN_NONE;

        // if a new period was captured since the last read
        if (cv & PT_CV_FFL_Msk) {
            // identify gun based off of capture value
            gun_t g = classify_period(cv & PT_CV_CAPTV_Msk);

            // if the capture value's associated gun is the same as a previous hit
            if (g != GUN_NONE && g == st->gun) {
                st->good++;
            } else {
                st->gun = g;
                if(g != GUN_NONE){
                    // a new gun, so start a new hitcount
                    st->good = 1;
                } else {
                    // reset back to 0
                    st->good = 0;
                } 
            }

            // set the last_good_ms
            if (g != GUN_NONE) {
                st->last_good_ms = now_ms;
            }
        } else if (st->good != 0 && (now_ms - st->last_good_ms) > PT_SIGNAL_TIMEOUT_MS) {
            // otherwise, if the phototransistor was not shot and it had a non-zero hitcount but timed out, reset counts
            st->gun = GUN_NONE;
            st->good = 0;
        }

        // if enough time has elapsed since the last shot, disable the lockout
        for (uint32_t g = 0; g < 2; g++) {
            if (st->locked[g] && (now_ms - st->hit_ms[g]) >= PT_LOCKOUT_MS) {
                st->locked[g] = false;
            }
        }

        // if above the threshold
        if (st->good >= PT_MIN_GOOD_THRESHOLD) {
            uint32_t g = (uint32_t)st->gun - 1;

            st->good = 0;
            if (!st->locked[g]) {
                // if not locked out, lock out this gun and increment the hit count 
                st->locked[g] = true;
                st->hit_ms[g] = now_ms;
                hits[i] = st->gun;
                num_hits++;
            }
        }
    }

    return num_hits;
}
