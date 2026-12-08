#include "led.h"

#include "cybsp.h"
#include "xmc_ccu4.h"
#include "xmc_gpio.h"

#define WS_MODULE       CCU40
#define WS_SLICE        CCU40_CC42                          // P1.1 = CCU40.OUT2 -> slice 2
#define WS_SLICE_NUM    2u
#define WS_SHADOW       XMC_CCU4_SHADOW_TRANSFER_SLICE_2
#define WS_IRQn         CCU40_0_IRQn                        // period match routed to SR0
#define WS_IRQHandler   CCU40_0_IRQHandler
#define WS_PIN          P1_1
#define WS_PIN_MODE     (XMC_GPIO_MODE_OUTPUT_PUSH_PULL | P1_1_AF_CCU40_OUT2) // push-pull ALT3

#define WS_PR           179u
#define WS_CR_1         115u
#define WS_CR_0         58u
#define WS_CR_IDLE      0u

#define WS_NUM_BYTES    (NUM_LEDS * 3u)
#define WS_NUM_BITS     (WS_NUM_BYTES * 8u)
#define WS_FIRST_IDLE   800u
#define WS_PRE_IDLE     2u
#define WS_POST_IDLE    240u
#define WS_MAX_PERIODS  (WS_FIRST_IDLE + WS_NUM_BITS + WS_POST_IDLE)

// initial color blue
static const led_color_t BLUE = { 0, 0, 255 };

// color of a target that was just hit
static const led_color_t GREEN = { 0, 255, 0 };

static uint8_t           ws_buf[WS_NUM_BYTES];      // contains the values of each LED, in numbers 
static uint16_t          ws_cr[WS_MAX_PERIODS];     // contains the corresponding compare values for each bit in ws_buf
static volatile uint32_t ws_len;
static volatile uint32_t ws_period;
static volatile bool     ws_active = false;
static bool              ws_first = true;

// target data structure
typedef struct {
    bool active;
    uint32_t start_ms;
    uint8_t lit;
    bool hit_flash;         // showing green after being hit
    uint32_t hit_ms;        // when it was hit
} target_t;

static target_t targets[NUM_RINGS];
static bool dirty;                             // needed if ws_buf changed since last frame
static uint32_t last_frame_ms;
static uint32_t rng_state = 1;

// irq handler sets the corresponding shadow compare register value and enables shadow transfer for each bit
void WS_IRQHandler() {
    WS_SLICE->SWR = CCU4_CC4_SWR_RPM_Msk;          // clear period match

    // n is the index of the current bit being output
    uint32_t n = ws_period;

    // if not done
    if (n < ws_len) {
        // load next compare value
        WS_SLICE->CRS = ws_cr[n];
        WS_MODULE->GCSS = (uint32_t)WS_SHADOW;

        // increment the index
        ws_period = n + 1;
    } else {
        // done
        XMC_CCU4_SLICE_DisableEvent(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
        ws_active = false;
    }
}

// initialize clock, pin, etc.
static void ws_hw_init() {
    XMC_CCU4_Init(WS_MODULE, XMC_CCU4_SLICE_MCMS_ACTION_TRANSFER_PR_CR);
    XMC_CCU4_StartPrescaler(WS_MODULE);

    const XMC_CCU4_SLICE_COMPARE_CONFIG_t cfg = {
        .timer_mode          = XMC_CCU4_SLICE_TIMER_COUNT_MODE_EA,
        .monoshot            = XMC_CCU4_SLICE_TIMER_REPEAT_MODE_REPEAT,
        .shadow_xfer_clear   = false,
        .dither_timer_period = false,
        .dither_duty_cycle   = false,
        .prescaler_mode      = XMC_CCU4_SLICE_PRESCALER_MODE_NORMAL,
        .mcm_enable          = false,
        .prescaler_initval   = XMC_CCU4_SLICE_PRESCALER_1,
        .float_limit         = 0u,
        .dither_limit        = 0u,
        .passive_level       = XMC_CCU4_SLICE_OUTPUT_PASSIVE_LEVEL_HIGH,
        .timer_concatenation = false,
    };
    XMC_CCU4_SLICE_CompareInit(WS_SLICE, &cfg);

    XMC_CCU4_SLICE_SetTimerPeriodMatch(WS_SLICE, WS_PR);
    XMC_CCU4_SLICE_SetTimerCompareMatch(WS_SLICE, WS_CR_IDLE);
    XMC_CCU4_EnableShadowTransfer(WS_MODULE, WS_SHADOW);

    XMC_CCU4_SLICE_DisableEvent(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
    XMC_CCU4_SLICE_SetInterruptNode(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH,
                                    XMC_CCU4_SLICE_SR_ID_0);

    XMC_CCU4_EnableClock(WS_MODULE, WS_SLICE_NUM);
    XMC_CCU4_SLICE_StartTimer(WS_SLICE);

    const XMC_GPIO_CONFIG_t pin = {
        .mode            = WS_PIN_MODE,
        .output_level    = XMC_GPIO_OUTPUT_LEVEL_LOW,
        .output_strength = XMC_GPIO_OUTPUT_STRENGTH_STRONG_SHARP_EDGE,
    };
    XMC_GPIO_Init(WS_PIN, &pin);

    NVIC_SetPriority(WS_IRQn, 0);
    NVIC_ClearPendingIRQ(WS_IRQn);
    NVIC_EnableIRQ(WS_IRQn);
}

// set led i of all LEDs in all rings to color c
static void ws_set(uint32_t i, led_color_t c) {
    if (i >= NUM_LEDS) {
        return;
    }

    ws_buf[i*3] = c.g;
    ws_buf[i*3 + 1] = c.r;
    ws_buf[i*3 + 2] = c.b;
}

// checks whether a frame is currently being sent
static bool ws_busy() {
    return ws_active;
}

// construct ws_cr from ws_buf
static void ws_show_async() {
    // current position in ws_cr
    uint32_t k = 0;

    // if startup, add 800 idles; otherwise, just 2
    uint32_t pre = ws_first ? WS_FIRST_IDLE : WS_PRE_IDLE;
    ws_first = false;

    // add pre idles
    for (uint32_t i = 0; i < pre; i++) {
        ws_cr[k++] = WS_CR_IDLE;
    }
    
    // for each bit, set the appropriate ws_cr value
    for (uint32_t byte = 0; byte < WS_NUM_BYTES; byte++) {
        uint8_t v = ws_buf[byte];
        for (uint8_t mask = 0x80; mask != 0; mask >>= 1) {
            ws_cr[k++] = (v & mask) ? WS_CR_1 : WS_CR_0;
        }
    }
    
    // add 240 idles at the end
    for (uint32_t i = 0; i < WS_POST_IDLE; i++) {
        ws_cr[k++] = WS_CR_IDLE;
    }

    // set length to total length of ws_cr
    ws_len = k;

    // set beginning index to 0 
    ws_period = 0;

    // set active
    ws_active = true;

    // allow period match to occur
    XMC_CCU4_SLICE_ClearEvent(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
    NVIC_ClearPendingIRQ(WS_IRQn);
    XMC_CCU4_SLICE_EnableEvent(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
}

// xorshift rng generator
static uint32_t rng_next() {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

// set all leds from 0-lit on
static void draw_ring(uint32_t ring, uint8_t lit, led_color_t color) {
    static const led_color_t OFF = {0, 0, 0};
    uint32_t first = ring * NUM_LED_IN_RING;

    for (uint32_t i = 0; i < NUM_LED_IN_RING; i++) {
        ws_set(first + i, (i < lit) ? color : OFF);
    }

    // set dirty since ws changed since last frame
    dirty = true;
}

// turn off all LEDs in a target
static void clear_target(uint8_t ring) {
    targets[ring].active = false;
    targets[ring].lit = 0;
    targets[ring].hit_flash = false;
    draw_ring(ring, 0, BLUE);
}

// spawn random target
static void spawn_target(uint32_t now_ms) {
    uint8_t free_rings[NUM_RINGS];
    
    // number of free rings
    uint32_t n = 0;

    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        // a ring still flashing green is not free
        if (!targets[r].active && !targets[r].hit_flash) {
            free_rings[n] = r;
            n++;
        }
    }

    if (n == 0) {
        return;
    }

    // pick a random free ring
    uint8_t ring = free_rings[rng_next() % n];

    // turn the ring on
    targets[ring].active = true;
    targets[ring].start_ms = now_ms;
    targets[ring].lit = NUM_LED_IN_RING;
    draw_ring(ring, NUM_LED_IN_RING, BLUE);
}

// initialize the leds
void led_init() {
    // set all rings state to off
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        targets[r].active = false;
        targets[r].lit = 0;
        targets[r].hit_flash = false;
    }
    
    // clear out the DIN array 
    for (uint32_t i = 0; i < WS_NUM_BYTES; i++) {
        ws_buf[i] = 0;
    }

    // set up clock and hardware
    ws_hw_init();

    // set all rings to off
    ws_show_async();

    while (ws_busy()) { }
    dirty = false;
}

// set rng seed, clear targets, and spawn starting rings
void led_start_game(uint32_t now_ms) {
    // changing rng seed
    rng_state = now_ms ^ (SysTick->VAL << 16) ^ 0x9E3779B9u;
    
    // if rng_state somehow happens to be 0
    if (rng_state == 0) {
        rng_state = 1;
    }

    // clear all the targets 
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        if (targets[r].active || targets[r].hit_flash) {
            clear_target(r);
        }
    }

    // spawn five different rings
    for (uint32_t i = 0; i < NUM_START_RINGS; i++) {
        spawn_target(now_ms);
    }
}

// turn off all of the targets
void led_stop_game() {
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        if (targets[r].active || targets[r].hit_flash) {
            clear_target(r);
        }
    }
}

// checks if the target is active
bool led_target_active(uint8_t ring) {
    return (ring < NUM_RINGS) && targets[ring].active;
}

// show the hit target green for HIT_FLASH_MS, then turn it off, and spawn a new target
bool led_target_hit(uint8_t ring, uint32_t now_ms) {
    if (!led_target_active(ring)) {
        return false;
    }

    // no longer shootable, but keep the ring lit green
    targets[ring].active = false;
    targets[ring].hit_flash = true;
    targets[ring].hit_ms = now_ms;
    targets[ring].lit = NUM_LED_IN_RING;
    draw_ring(ring, NUM_LED_IN_RING, GREEN);

    // spawn the new target on a different ring (this one isn't free while green)
    spawn_target(now_ms);
    return true;
}

// update leds
void led_update(uint32_t now_ms) {
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        // if the ring is not active pass
        target_t *t = &targets[r];

        // a hit target turns off once its green flash is over
        if (t->hit_flash) {
            if ((now_ms - t->hit_ms) >= HIT_FLASH_MS) {
                clear_target(r);
            }
            continue;
        }

        if (!t->active) {
            continue;
        }

        // check time since start
        uint32_t elapsed = now_ms - t->start_ms;

        // if elapsed time is negative, set to 0
        if ((int32_t)elapsed < 0) {
            elapsed = 0;
        }

        // if elapsed is more than the target lifetime, clear the target and spawn a new one
        if (elapsed >= TARGET_LIFETIME_MS) {
            clear_target(r);
            spawn_target(now_ms);
            continue;
        }

        // otherwise, calculate the number of lights that should be remaining given the elapsed time
        uint8_t lit = (uint8_t)(NUM_LED_IN_RING - (elapsed * NUM_LED_IN_RING) / TARGET_LIFETIME_MS);
        
        // if the remaining number of lights is not what is currently showing, show those lights
        if (lit != t->lit) {
            t->lit = lit;
            draw_ring(r, lit, BLUE);
        }
    }

    // if at least one light needs to be updated, a frame isn't currently being sent, and max 50 times per second 
    if (dirty && !ws_busy() && (now_ms - last_frame_ms) >= LED_MIN_FRAME_MS) {
        // set dirty to false
        dirty = false;
        last_frame_ms = now_ms;
        ws_show_async();
    }
}
