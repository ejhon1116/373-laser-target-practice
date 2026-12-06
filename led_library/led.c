#include "led.h"

#include "cybsp.h"
#include "xmc_ccu4.h"
#include "xmc_gpio.h"

#define WS_MODULE       CCU40
#define WS_SLICE        CCU40_CC40
#define WS_SLICE_NUM    0u
#define WS_SHADOW       XMC_CCU4_SHADOW_TRANSFER_SLICE_0
#define WS_IRQn         CCU40_0_IRQn
#define WS_IRQHandler   CCU40_0_IRQHandler
#define WS_PIN          P0_15
#define WS_PIN_MODE     (XMC_GPIO_MODE_OUTPUT_PUSH_PULL | P0_15_AF_CCU40_OUT0) // push-pull ALT3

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
static const led_colour_t TARGET_COLOUR = { 0, 0, 255 };

static uint8_t           ws_buf[WS_NUM_BYTES];
static uint16_t          ws_cr[WS_MAX_PERIODS];
static volatile uint32_t ws_len;
static volatile uint32_t ws_period;
static volatile bool     ws_active = false;
static bool              ws_first  = true;

typedef struct {
    bool     active;
    uint32_t start_ms;
    uint8_t  lit;
} target_t;

static target_t targets[NUM_RINGS];
static bool     dirty;  // needed for if ws_buf changed since last frame
static uint32_t last_frame_ms;
static uint32_t rng_state = 1u;

// irq handler
void WS_IRQHandler(void)
{
    WS_SLICE->SWR = CCU4_CC4_SWR_RPM_Msk;          // clear period match

    uint32_t n = ws_period;
    if (n < ws_len) {
        // load next compare value
        WS_SLICE->CRS   = ws_cr[n]; 
        WS_MODULE->GCSS = (uint32_t)WS_SHADOW;
        ws_period = n + 1u;
    } else {
        XMC_CCU4_SLICE_DisableEvent(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
        ws_active = false;
    }
}

static void ws_hw_init(void)
{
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

static void ws_set(uint32_t i, led_colour_t c)
{
    if (i >= NUM_LEDS) {
        return;
    }
    ws_buf[i * 3u + 0u] = c.g;
    ws_buf[i * 3u + 1u] = c.r;
    ws_buf[i * 3u + 2u] = c.b;
}

static bool ws_busy(void)
{
    return ws_active;
}

static void ws_show_async(void)
{
    uint32_t k   = 0;
    uint32_t pre = ws_first ? WS_FIRST_IDLE : WS_PRE_IDLE;
    ws_first = false;

    for (uint32_t i = 0; i < pre; i++) {
        ws_cr[k++] = WS_CR_IDLE;
    }
    
    for (uint32_t byte = 0; byte < WS_NUM_BYTES; byte++) {
        uint8_t v = ws_buf[byte];
        for (uint8_t mask = 0x80; mask != 0; mask >>= 1) {
            ws_cr[k++] = (v & mask) ? WS_CR_1 : WS_CR_0;
        }
    }
    
    for (uint32_t i = 0; i < WS_POST_IDLE; i++) {
        ws_cr[k++] = WS_CR_IDLE;
    }

    ws_len    = k;
    ws_period = 0;
    ws_active = true;

    XMC_CCU4_SLICE_ClearEvent(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
    NVIC_ClearPendingIRQ(WS_IRQn);
    XMC_CCU4_SLICE_EnableEvent(WS_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
}

// xorshift rng generator
static uint32_t rng_next(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void draw_ring(uint8_t ring, uint8_t lit)
{
    static const led_colour_t OFF = { 0, 0, 0 };
    uint32_t first = (uint32_t)ring * NUM_LED_IN_RING;

    for (uint32_t i = 0; i < NUM_LED_IN_RING; i++) {
        ws_set(first + i, (i < lit) ? TARGET_COLOUR : OFF);
    }
    dirty = true;
}

static void clear_target(uint8_t ring)
{
    targets[ring].active = false;
    targets[ring].lit    = 0;
    draw_ring(ring, 0);
}

static void spawn_target(uint32_t now_ms)
{
    uint8_t free_rings[NUM_RINGS];
    uint32_t n = 0;

    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        if (!targets[r].active) {
            free_rings[n++] = r;
        }
    }
    if (n == 0) {
        return;
    }

    uint8_t ring = free_rings[rng_next() % n];
    targets[ring].active   = true;
    targets[ring].start_ms = now_ms;
    targets[ring].lit      = NUM_LED_IN_RING;
    draw_ring(ring, NUM_LED_IN_RING);
}

void led_init(void)
{
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        targets[r].active = false;
        targets[r].lit    = 0;
    }
    for (uint32_t i = 0; i < WS_NUM_BYTES; i++) {
        ws_buf[i] = 0;
    }

    ws_hw_init();

    ws_show_async();
    while (ws_busy()) { }
    dirty = false;
}

void led_start_game(uint32_t now_ms)
{
    // changing rng seed
    rng_state = now_ms ^ (SysTick->VAL << 16) ^ 0x9E3779B9u;
    if (rng_state == 0) {
        rng_state = 1;
    }

    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        if (targets[r].active) {
            clear_target(r);
        }
    }
    for (uint32_t i = 0; i < NUM_START_RINGS; i++) {
        spawn_target(now_ms);
    }
}

void led_stop_game(void)
{
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        if (targets[r].active) {
            clear_target(r);
        }
    }
}

bool led_target_active(uint8_t ring)
{
    return (ring < NUM_RINGS) && targets[ring].active;
}

bool led_target_hit(uint8_t ring, uint32_t now_ms)
{
    if (!led_target_active(ring)) {
        return false;
    }
    clear_target(ring);
    spawn_target(now_ms);
    return true;
}

void led_update(uint32_t now_ms)
{
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        target_t *t = &targets[r];
        if (!t->active) {
            continue;
        }

        uint32_t elapsed = now_ms - t->start_ms;
        if ((int32_t)elapsed < 0) {
            elapsed = 0;
        }

        if (elapsed >= TARGET_LIFETIME_MS) {
            clear_target(r);
            spawn_target(now_ms);
            continue;
        }

        uint8_t lit = (uint8_t)(NUM_LED_IN_RING -
                                (elapsed * NUM_LED_IN_RING) / TARGET_LIFETIME_MS);
        if (lit != t->lit) {
            t->lit = lit;
            draw_ring(r, lit);
        }
    }

    if (dirty && !ws_busy() && (now_ms - last_frame_ms) >= LED_MIN_FRAME_MS) {
        dirty = false;
        last_frame_ms = now_ms;
        ws_show_async();
    }
}
