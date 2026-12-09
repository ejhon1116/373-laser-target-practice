#include "led.h"
#include "audio.h"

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

// color of a target waiting to be shot
static const led_color_t TARGET_COLOR = { 0, 255, 0 };   // green

// a hit target flashes in the color of the player who hit it
static const led_color_t P1_COLOR = { 255, 0, 0 };       // red
static const led_color_t P2_COLOR = { 0, 0, 255 };       // blue

// both players together: ready-up overlap, and a tie at the end of the game
static const led_color_t PURPLE = { 170, 0, 255 };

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
    bool hit_flash;         // showing the shooter's color (and then fading out) after being hit
    uint32_t hit_ms;        // when it was hit
    led_color_t hit_color;  // the shooter's color
    uint8_t fade;           // brightness (0-255) currently drawn while fading
    bool rainbow;           // a rainbow (power-up) target
    uint8_t spin;           // rainbow animation step currently drawn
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

    // scale every color to LED_BRIGHTNESS_PCT
    ws_buf[i*3]     = (uint8_t)((c.g * LED_BRIGHTNESS_PCT) / 100u);
    ws_buf[i*3 + 1] = (uint8_t)((c.r * LED_BRIGHTNESS_PCT) / 100u);
    ws_buf[i*3 + 2] = (uint8_t)((c.b * LED_BRIGHTNESS_PCT) / 100u);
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

// color wheel: hue 0-255 -> fully saturated color (red -> green -> blue -> red)
static led_color_t wheel(uint8_t hue) {
    led_color_t c;
    if (hue < 85) {
        c.r = 255 - hue * 3; c.g = hue * 3;       c.b = 0;
    } else if (hue < 170) {
        hue -= 85;
        c.r = 0;             c.g = 255 - hue * 3; c.b = hue * 3;
    } else {
        hue -= 170;
        c.r = hue * 3;       c.g = 0;             c.b = 255 - hue * 3;
    }
    return c;
}

// like draw_ring, but each lit LED gets its own color of the rainbow,
// rotated by spin so the rainbow turns around the ring
static void draw_rainbow_ring(uint32_t ring, uint8_t lit, uint8_t spin) {
    static const led_color_t OFF = {0, 0, 0};
    uint32_t first = ring * NUM_LED_IN_RING;

    for (uint32_t i = 0; i < NUM_LED_IN_RING; i++) {
        uint8_t hue = (uint8_t)((((i + spin) % NUM_LED_IN_RING) * 256u) / NUM_LED_IN_RING);
        ws_set(first + i, (i < lit) ? wheel(hue) : OFF);
    }

    dirty = true;
}

// turn off all LEDs in a target
static void clear_target(uint8_t ring) {
    targets[ring].active = false;
    targets[ring].rainbow = false;
    targets[ring].lit = 0;
    targets[ring].hit_flash = false;
    draw_ring(ring, 0, TARGET_COLOR);
}

// spawn random target; returns false if no ring was free
static bool spawn_target(uint32_t now_ms, bool rainbow) {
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
        return false;
    }

    // pick a random free ring
    uint8_t ring = free_rings[rng_next() % n];

    // turn the ring on
    targets[ring].active = true;
    targets[ring].start_ms = now_ms;
    targets[ring].lit = NUM_LED_IN_RING;
    targets[ring].rainbow = rainbow;
    targets[ring].spin = 0;
    if (rainbow) {
        draw_rainbow_ring(ring, NUM_LED_IN_RING, 0);
    } else {
        draw_ring(ring, NUM_LED_IN_RING, TARGET_COLOR);
    }
    return true;
}

// initialize the leds
void led_init() {
    // set all rings state to off
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        targets[r].active = false;
        targets[r].lit = 0;
        targets[r].hit_flash = false;
        targets[r].rainbow = false;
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

// countdown colors
static const led_color_t COUNTDOWN_RED    = { 255, 0, 0 };
static const led_color_t COUNTDOWN_YELLOW = { 255, 255, 0 };
static const led_color_t COUNTDOWN_GREEN  = { 0, 255, 0 };

#if !COUNTDOWN_ANIMATED
// ring indexes are ring number - 1
static const uint8_t COUNTDOWN_3X3[]    = { 11, 12, 13,   8, 7, 6,   1, 2, 3 }; // rings 12-14, 9-7, 2-4
static const uint8_t COUNTDOWN_COLUMN[] = { 12, 7, 2 };                         // rings 13, 8, 3

// the plain version: each step is one still frame
static void countdown_static_step(uint8_t step) {
    // each step replaces the last one, so start from all off
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        draw_ring(r, 0, COUNTDOWN_RED);
    }

    if (step == 0) {
        for (uint8_t r = 0; r < NUM_RINGS; r++) {
            draw_ring(r, NUM_LED_IN_RING, COUNTDOWN_RED);
        }
    } else if (step == 1) {
        for (uint8_t i = 0; i < sizeof(COUNTDOWN_3X3); i++) {
            draw_ring(COUNTDOWN_3X3[i], NUM_LED_IN_RING, COUNTDOWN_YELLOW);
        }
    } else if (step == 2) {
        for (uint8_t i = 0; i < sizeof(COUNTDOWN_COLUMN); i++) {
            draw_ring(COUNTDOWN_COLUMN[i], NUM_LED_IN_RING, COUNTDOWN_GREEN);
        }
    }
}
#endif

// ---------------------------------------------------------------------------
// Animation helpers (countdown and end of game)
// ---------------------------------------------------------------------------

static void set_ring_pixel(uint8_t ring, uint8_t i, led_color_t c) {
    ws_set((uint32_t)ring * NUM_LED_IN_RING + i, c);
}

// where a ring sits on the board: row 0 = top, col 0 = left
static uint8_t ring_row(uint8_t ring) { return ring < 5u ? 2u : (ring < 10u ? 1u : 0u); }
static uint8_t ring_col(uint8_t ring) { return ring < 5u ? ring : (ring < 10u ? 9u - ring : ring - 10u); }
// how many columns away from the middle column (0, 1 or 2)
static uint8_t ring_dist(uint8_t ring) { uint8_t c = ring_col(ring); return c > 2u ? c - 2u : 2u - c; }

// color scaled by level (0-255)
static led_color_t dim(led_color_t c, uint32_t level) {
    if (level > 255u) level = 255u;
    led_color_t o = { (uint8_t)((c.r * level) / 255u), (uint8_t)((c.g * level) / 255u), (uint8_t)((c.b * level) / 255u) };
    return o;
}

// per-channel max, so layers add up without wrapping
static led_color_t lighten(led_color_t a, led_color_t b) {
    led_color_t o = { a.r > b.r ? a.r : b.r, a.g > b.g ? a.g : b.g, a.b > b.b ? a.b : b.b };
    return o;
}

// 255 at t = start, falling linearly to 0 at t = start + len (and 255 before start)
static uint32_t fade_out(uint32_t t, uint32_t start, uint32_t len) {
    if (t <= start) return 255u;
    if (t >= start + len) return 0u;
    return 255u - ((t - start) * 255u) / len;
}

#if COUNTDOWN_ANIMATED
// ---------------------------------------------------------------------------
// Animated countdown
// ---------------------------------------------------------------------------

// a comet chasing around a ring: head at position head (in 1/16ths of an LED),
// tail of len LEDs fading behind it; reverse spins the other way.
static led_color_t comet_pixel(uint8_t i, uint32_t head, uint32_t len, bool reverse, led_color_t c) {
    uint32_t h = (head / 16u) % NUM_LED_IN_RING;
    uint32_t pos = reverse ? (NUM_LED_IN_RING - i) % NUM_LED_IN_RING : i;
    uint32_t d = (h + NUM_LED_IN_RING - pos) % NUM_LED_IN_RING;   // LEDs behind the head
    if (len == 0u || d >= len) return (led_color_t){0, 0, 0};
    uint32_t k = len - d;
    led_color_t px = dim(c, ((k * k + k * len) * 255u) / (2u * len * len));  // between linear and squared falloff
    return px;
}


// one frame of the animated countdown, t ms after the button press
static void countdown_animated_frame(uint32_t t) {
    const uint32_t S = COUNTDOWN_STEP_MS;
    static const led_color_t OFF = {0, 0, 0};

    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        uint8_t d = ring_dist(r);
        bool reverse = ((ring_row(r) + ring_col(r)) & 1u) != 0u;  // neighbours spin opposite ways, like gears

        for (uint8_t i = 0; i < NUM_LED_IN_RING; i++) {
            led_color_t px = OFF;

            if (t < S) {
                // RED: each ring fills clockwise, edges first, closing in on the middle
                uint32_t start = (2u - d) * S / 5u;
                uint32_t dur = S * 35u / 100u;
                if (t > start) {
                    uint32_t lit = ((t - start) * NUM_LED_IN_RING) / dur;
                    if (i < lit) px = COUNTDOWN_RED;
                }
                // once the board is full, the whole thing throbs once
                if (t > S * 8u / 10u) {
                    uint32_t u = t - S * 8u / 10u, half = S / 10u;
                    uint32_t level = u < half ? 255u - (u * 155u) / half : 100u + ((u - half) * 155u) / half;
                    px = dim(px, level);
                }
            } else if (t < 2u * S) {
                // YELLOW: outer rings fade away; the middle 3x3 spin accelerating comets over a dying red glow
                uint32_t u = t - S;
                led_color_t red = dim(COUNTDOWN_RED, fade_out(u, 0u, S / 4u));
                if (d <= 1u) {
                    uint32_t x = (u * 1000u) / S;                          // 0-1000 through the step
                    uint32_t head = (16u * 16u * (x + (3u * x * x) / 2000u)) / 1000u; // ~2.5 turns, speeding up
                    px = lighten(red, comet_pixel(i, head, 10u, reverse, COUNTDOWN_YELLOW));
                } else {
                    px = red;
                }
            } else {
                // GREEN: the rest of the 3x3 fades; the middle column spins green faster and faster
                // until it's a solid ring, pulses twice, then a GO flash ripples out to the edges
                uint32_t v = t - 2u * S;
                if (d == 1u) {
                    uint32_t x = ((v + S) * 1000u) / S;                    // keep spinning where step 2 left off
                    uint32_t head = (16u * 16u * (x + (3u * x * x) / 2000u)) / 1000u;
                    px = dim(comet_pixel(i, head, 10u, reverse, COUNTDOWN_YELLOW), fade_out(v, 0u, S / 4u));
                } else if (d == 0u) {
                    if (v < S * 6u / 10u) {
                        uint32_t x = (v * 1000u) / S;
                        uint32_t head = (16u * 16u * (3u * x + (5u * x * x) / 1000u)) / 1000u;
                        uint32_t len = 6u + (10u * v) / (S * 6u / 10u);    // tail grows until the ring is full
                        px = comet_pixel(i, head, len, reverse, COUNTDOWN_GREEN);
                        if (len >= NUM_LED_IN_RING) px = lighten(px, dim(COUNTDOWN_GREEN, 120u));
                    } else if (v < S * 8u / 10u) {
                        uint32_t u = v - S * 6u / 10u, per = S / 10u;     // two pulses
                        uint32_t p = u % per;
                        uint32_t level = p < per / 2u ? 80u + (p * 175u) / (per / 2u) : 255u - ((p - per / 2u) * 175u) / (per / 2u);
                        px = dim(COUNTDOWN_GREEN, level);
                    } else {
                        px = COUNTDOWN_GREEN;
                    }
                }
                // GO: a green wave from the middle column out to the edges
                uint32_t wave = S * 8u / 10u + d * (S / 15u);
                if (v >= wave) {
                    uint32_t level = fade_out(v, wave, S * 12u / 100u);
                    px = lighten(dim(px, 255u - level), dim(COUNTDOWN_GREEN, level));
                    if (d == 0u && level == 0u) px = dim(COUNTDOWN_GREEN, 60u);   // middle column settles low
                }
            }

            set_ring_pixel(r, i, px);
        }
    }
    dirty = true;
}

#endif

void led_countdown_begin(void) {
    // drop any targets from a game that was reset
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        clear_target(r);
    }
    led_countdown_update(0u);
}

void led_countdown_update(uint32_t elapsed_ms) {
#if COUNTDOWN_ANIMATED
    // redrawing is only worth it as often as frames go out
    static uint32_t last_drawn = 0;
    if (elapsed_ms != 0u && (elapsed_ms - last_drawn) < LED_MIN_FRAME_MS) return;
    last_drawn = elapsed_ms;
    countdown_animated_frame(elapsed_ms);
#else
    static uint8_t shown = 0xFF;
    uint8_t step = (uint8_t)(elapsed_ms / COUNTDOWN_STEP_MS);
    if (elapsed_ms == 0u) shown = 0xFF;
    if (step < COUNTDOWN_STEPS && step != shown) {
        shown = step;
        countdown_static_step(step);
    }
#endif
}

// ---------------------------------------------------------------------------
// End of game "ink battle"
//
// The board is treated as one picture: every LED has an (x, y) position (x = column
// 0-4, y = row 0-2, each LED sits ~0.35 from its ring's center). Red ink floods in
// from the left, blue from the right, they fight over a wobbly foamy front line, and
// the winner takes the whole board (a tie turns the whole board purple).
// ---------------------------------------------------------------------------
#define END_RING_RADIUS 0.35f
#define END_PI          3.14159265f

// LED i's angle around the ring: LED 0 at the top, going clockwise (sin, -cos)
static const float LED_SIN[NUM_LED_IN_RING] = {
     0.0000f,  0.3827f,  0.7071f,  0.9239f,  1.0000f,  0.9239f,  0.7071f,  0.3827f,
     0.0000f, -0.3827f, -0.7071f, -0.9239f, -1.0000f, -0.9239f, -0.7071f, -0.3827f };
static const float LED_COS[NUM_LED_IN_RING] = {
     1.0000f,  0.9239f,  0.7071f,  0.3827f,  0.0000f, -0.3827f, -0.7071f, -0.9239f,
    -1.0000f, -0.9239f, -0.7071f, -0.3827f,  0.0000f,  0.3827f,  0.7071f,  0.9239f };

// fast sine (no libm needed), good to ~0.1%
static float fsin(float x) {
    const float TWO_PI = 2.0f * END_PI;
    x -= TWO_PI * (float)(int32_t)(x / TWO_PI);
    if (x > END_PI) x -= TWO_PI;
    if (x < -END_PI) x += TWO_PI;
    float y = (4.0f / END_PI) * x - (4.0f / (END_PI * END_PI)) * x * (x < 0.0f ? -x : x);
    return 0.225f * (y * (y < 0.0f ? -y : y) - y) + y;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float ease_out(float u) { u = clampf(u, 0.0f, 1.0f); float v = 1.0f - u; return 1.0f - v * v * v; }
static float ease_in_out(float u) { u = clampf(u, 0.0f, 1.0f); return u < 0.5f ? 4.0f * u * u * u : 1.0f - 4.0f * (1.0f - u) * (1.0f - u) * (1.0f - u); }

// level 0.0-1.0 -> 0-255
static led_color_t dimf(led_color_t c, float level) { return dim(c, (uint32_t)(clampf(level, 0.0f, 1.0f) * 255.0f)); }

// cheap per-LED pseudo random 0-255 that changes every `slot`
static uint8_t twinkle_hash(uint32_t led, uint32_t slot) {
    uint32_t h = led * 2654435761u ^ slot * 40503u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return (uint8_t)h;
}

static uint8_t end_p1, end_p2;   // final scores

// tug of war: how far the front is pushed from its resting place, v = 0-1 through
// the tug, at height y. Whole-line surges plus each row fighting on its own, so the
// line gets jagged; it all calms down toward the end.
static float tug_surge(float v, float y) {
    float ramp_in = clampf(v / 0.08f, 0.0f, 1.0f);              // no jump when the tug starts
    float calm = 1.0f - v;
    float amp = ramp_in * calm * (0.5f + 0.5f * calm);
    float whole = 0.6f * fsin(2.0f * END_PI * 1.4f * v) + 0.25f * fsin(2.0f * END_PI * 3.7f * v + 0.8f);
    float rows  = 0.55f * fsin(2.0f * END_PI * 2.3f * v + 1.9f * y) + 0.25f * fsin(2.0f * END_PI * 5.9f * v - 2.4f * y + 1.0f);
    return amp * (whole + rows);
}

// one frame of the end animation, t ms after the game ended
static void end_frame(uint32_t t) {
    const float tf = (float)t;
    const float CENTER = 2.0f;
    const float LEFT_EDGE = -0.6f, RIGHT_EDGE = 4.6f;   // just past the outer LEDs

    // where the red/blue front ends up: past the loser's edge, or dead center for a tie
    float final_front = (end_p1 > end_p2) ? RIGHT_EDGE + 0.6f : (end_p2 > end_p1) ? LEFT_EDGE - 0.6f : CENTER;

    const float T_RUSH = END_RUSH_MS, T_TUG = END_TUG_MS, T_HOLD = END_HOLD_MS, T_PUSH = END_PUSH_MS;
    const float t_rush = 0.0f, t_tug = t_rush + T_RUSH, t_hold = t_tug + T_TUG, t_push = t_hold + T_HOLD, t_win = t_push + T_PUSH;

    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        float cx = (float)ring_col(r), cy = (float)ring_row(r);
        for (uint8_t i = 0; i < NUM_LED_IN_RING; i++) {
            // (the tiny nudge splits LEDs sitting exactly on a column's center line:
            //  top one counts as left/red, bottom one as right/blue)
            float x = cx + END_RING_RADIUS * LED_SIN[i] - 0.001f * LED_COS[i];
            float y = cy - END_RING_RADIUS * LED_COS[i];
            uint32_t led = (uint32_t)r * NUM_LED_IN_RING + i;
            led_color_t px = {0, 0, 0};

            if (tf < t_win) {
                // the front line: red owns x < front, blue owns x > front.
                // It wobbles along y like a liquid edge.
                float wob_amp, front_r, front_b;
                float push = 0.0f;   // how hard a side is pushing: + red, - blue (for ink splats)
                float wobble = fsin(3.2f * y + tf * 0.009f) * 0.5f + fsin(5.1f * y - tf * 0.013f) * 0.5f;

                if (tf < t_tug) {
                    // RUSH: two separate fronts race in from the edges and crash in the middle
                    float u = ease_out((tf - t_rush) / T_RUSH);
                    front_r = LEFT_EDGE + u * (CENTER - LEFT_EDGE);
                    front_b = RIGHT_EDGE - u * (RIGHT_EDGE - CENTER);
                    wob_amp = 0.25f;
                } else if (tf < t_hold) {
                    // TUG OF WAR: surges back and forth around the middle (rows fight on
                    // their own too). It doesn't lean toward the winner, so nothing gives it away;
                    // the swings get smaller as both sides dig in.
                    float v = (tf - t_tug) / T_TUG;
                    front_r = front_b = CENTER + tug_surge(v, y);
                    wob_amp = 0.3f - 0.18f * v;
                    // which way the line is moving here: + = red pushing, - = blue pushing
                    float dv = 0.01f;
                    push = (front_r - (CENTER + tug_surge(v - dv, y))) / (dv * 6.0f);
                } else if (tf < t_push) {
                    // STANDOFF: locked in the middle, trembling harder and harder... who breaks?
                    float h = (tf - t_hold) / T_HOLD;
                    float shake = (0.03f + 0.07f * h) * (fsin(tf * 0.055f) + 0.6f * fsin(tf * 0.093f + 2.7f * y));
                    front_r = front_b = CENTER + shake;
                    wob_amp = 0.12f;
                } else {
                    // BREAKTHROUGH: the winner sweeps the board (tie: the line stays in the
                    // middle and purple spreads out from it, below)
                    float p = ease_in_out((tf - t_push) / T_PUSH);
                    front_r = front_b = CENTER + (final_front - CENTER) * p;
                    wob_amp = 0.12f * (1.0f - p);
                    // the winner splats ink ahead of itself while it sweeps
                    float u = clampf((tf - t_push) / T_PUSH, 0.0f, 1.0f);
                    float dir = final_front > CENTER ? 1.0f : (final_front < CENTER ? -1.0f : 0.0f);
                    push = dir * 4.0f * u * (1.0f - u);
                }

                float fr = front_r + wob_amp * wobble;
                float fb = front_b + wob_amp * wobble;
                // ripples flowing toward the front, so each side looks like it's pushing
                float ripple_r = 0.78f + 0.22f * fsin(4.0f * x - tf * 0.012f);
                float ripple_b = 0.78f + 0.22f * fsin(4.0f * x + tf * 0.012f);

                // the LEDs right at the front edge are at full brightness so the line reads
                if (x < fr) {
                    px = dimf(P1_COLOR, (fr - x) < 0.22f ? 1.0f : ripple_r);
                } else if (x > fb) {
                    px = dimf(P2_COLOR, (x - fb) < 0.22f ? 1.0f : ripple_b);
                }

                // TIE: the two colors mix into purple, spreading out from the line to the edges
                if (end_p1 == end_p2 && tf >= t_push) {
                    float reach = ease_in_out((tf - t_push) / T_PUSH) * 2.8f;
                    float from_line = x > CENTER ? x - CENTER : CENTER - x;
                    if (from_line < reach) {
                        px = dimf(PURPLE, (reach - from_line) < 0.22f ? 1.0f : 0.5f * (ripple_r + ripple_b));
                    }
                }

                // INK SPLATS: the side that's pushing throws blobs just past its front
                // (each blob lands for ~120 ms; the harder the push, the more blobs)
                float strength = clampf(push < 0.0f ? -push : push, 0.0f, 1.0f);
                if (strength > 0.15f && tf >= t_tug) {
                    float ahead = push > 0.0f ? x - fr : fb - x;
                    if (ahead > 0.0f && ahead < 0.7f &&
                        twinkle_hash(led / 2u, (uint32_t)(tf / 120.0f)) < (uint8_t)(70.0f * strength * (1.0f - ahead / 0.7f))) {
                        px = dimf(push > 0.0f ? P1_COLOR : P2_COLOR, 0.9f);
                    }
                }
            } else {
                // VICTORY: the board breathes in the winner's color (purple for a tie)
                float q = tf - t_win;
                led_color_t c = (end_p1 == end_p2) ? PURPLE : (end_p1 > end_p2 ? P1_COLOR : P2_COLOR);
                float breathe = 0.72f + 0.28f * fsin(q * 0.0042f);
                // slow shimmer rolling outward from the center
                float dx = x - CENTER, dy = y - 1.0f;
                float dist = dx * dx + dy * dy;
                float shimmer = 0.88f + 0.12f * fsin(dist * 1.4f - q * 0.006f);
                px = dimf(c, breathe * shimmer);
            }

            set_ring_pixel(r, i, px);
        }
    }
    dirty = true;
}

void led_end_begin(uint8_t p1_score, uint8_t p2_score) {
    end_p1 = p1_score;
    end_p2 = p2_score;
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        clear_target(r);
    }
    end_frame(0u);
}

void led_end_update(uint32_t elapsed_ms) {
    static uint32_t last_drawn = 0;
    if (elapsed_ms < last_drawn) last_drawn = 0;   // a new end animation started
    if ((elapsed_ms - last_drawn) < LED_MIN_FRAME_MS) return;
    last_drawn = elapsed_ms;
    end_frame(elapsed_ms);
}

// ---------------------------------------------------------------------------
// Ready-up screen
// ---------------------------------------------------------------------------
static bool ready_on[2];
static uint32_t ready_ms[2];       // when each player got ready
static uint32_t ready_last_drawn;

void led_ready_begin(void) {
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        clear_target(r);
    }
    ready_on[0] = ready_on[1] = false;
    ready_last_drawn = 0;
}

void led_ready_set(uint8_t player, uint32_t now_ms) {
    if (player < 1u || player > 2u || ready_on[player - 1u]) return;
    ready_on[player - 1u] = true;
    ready_ms[player - 1u] = now_ms;
}

// how many LEDs of `ring` a player's color has filled so far (0-16), spreading out from their target
static uint32_t ready_fill(uint8_t p, uint8_t ring, uint32_t now_ms) {
    if (!ready_on[p]) return 0u;
    uint8_t target = p == 0u ? READY_P1_RING : READY_P2_RING;
    int32_t dc = (int32_t)ring_col(ring) - (int32_t)ring_col(target);
    int32_t dr = (int32_t)ring_row(ring) - (int32_t)ring_row(target);
    if (dc < -1 || dc > 1) return 0u;                                   // outside the 3x3 area
    uint32_t steps = (uint32_t)((dc < 0 ? -dc : dc) + (dr < 0 ? -dr : dr));   // 0 = the target itself
    uint32_t start = ready_ms[p] + steps * READY_SPREAD_MS;
    if ((int32_t)(now_ms - start) < 0) return 0u;
    uint32_t lit = ((now_ms - start) * NUM_LED_IN_RING) / READY_FILL_MS;
    return lit > NUM_LED_IN_RING ? NUM_LED_IN_RING : lit;
}

void led_ready_update(uint32_t now_ms) {
    if (ready_last_drawn != 0u && (now_ms - ready_last_drawn) < LED_MIN_FRAME_MS) return;
    ready_last_drawn = now_ms ? now_ms : 1u;

    bool both = ready_on[0] && ready_on[1];
    uint32_t both_ms = both ? (ready_ms[0] > ready_ms[1] ? ready_ms[0] : ready_ms[1]) : 0u;
    const float tf = (float)now_ms;

    float level;
    if (both) {
        // both ready: everything pulses, four beats a second... game is about to start
        float since = (float)(now_ms - both_ms);
        level = 0.65f + 0.35f * fsin(since * (2.0f * END_PI / 500.0f) + END_PI / 2.0f);
    } else {
        level = 0.85f + 0.15f * fsin(tf * 0.004f);   // readied areas glow gently
    }
    // a target nobody has hit yet breathes slowly to invite a shot
    float waiting = 0.3f + 0.7f * (0.5f + 0.5f * fsin(tf * 0.005f));

    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        uint32_t red = ready_fill(0u, r, now_ms);
        uint32_t blue = ready_fill(1u, r, now_ms);
        for (uint8_t i = 0; i < NUM_LED_IN_RING; i++) {
            bool has_r = i < red, has_b = i < blue;
            led_color_t px = {0, 0, 0};
            if (has_r && has_b)  px = dimf(PURPLE, level);
            else if (has_r)      px = dimf(P1_COLOR, level);
            else if (has_b)      px = dimf(P2_COLOR, level);
            else if (r == READY_P1_RING && !ready_on[0]) px = dimf(P1_COLOR, waiting);
            else if (r == READY_P2_RING && !ready_on[1]) px = dimf(P2_COLOR, waiting);
            set_ring_pixel(r, i, px);
        }
    }
    dirty = true;
}

// set rng seed, clear targets, and spawn starting rings
void led_start_game(uint32_t now_ms) {
    // changing rng seed
    rng_state = now_ms ^ (SysTick->VAL << 16) ^ 0x9E3779B9u;
    
    // if rng_state somehow happens to be 0
    if (rng_state == 0) {
        rng_state = 1;
    }

    // clear all the rings (targets and the countdown colors)
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        clear_target(r);
    }

    // spawn five different rings
    for (uint32_t i = 0; i < NUM_START_RINGS; i++) {
        spawn_target(now_ms, false);
    }
}

// checks if the target is active
bool led_target_active(uint8_t ring) {
    return (ring < NUM_RINGS) && targets[ring].active;
}

bool led_spawn_rainbow(uint32_t now_ms) {
    return spawn_target(now_ms, true);
}

bool led_target_rainbow(uint8_t ring) {
    return led_target_active(ring) && targets[ring].rainbow;
}

// show the hit target in the shooter's color for HIT_FLASH_MS, then turn it off, and spawn a new target
bool led_target_hit(uint8_t ring, uint8_t player, uint32_t now_ms) {
    if (!led_target_active(ring)) {
        return false;
    }
    
    audio_play(SOUND_HIT_TARGET);

    // rainbow targets are extras, so they aren't replaced
    bool replace = !targets[ring].rainbow;

    // no longer shootable, but keep the ring lit in the player's color
    targets[ring].active = false;
    targets[ring].rainbow = false;
    targets[ring].hit_flash = true;
    targets[ring].hit_ms = now_ms;
    targets[ring].lit = NUM_LED_IN_RING;
    targets[ring].hit_color = (player == 1) ? P1_COLOR : P2_COLOR;
    targets[ring].fade = 255;
    draw_ring(ring, NUM_LED_IN_RING, targets[ring].hit_color);

    // spawn the new target on a different ring (this one isn't free while flashing)
    if (replace) {
        spawn_target(now_ms, false);
    }
    return true;
}

// update leds
void led_update(uint32_t now_ms) {
    for (uint8_t r = 0; r < NUM_RINGS; r++) {
        // if the ring is not active pass
        target_t *t = &targets[r];

        // a hit target holds the shooter's color for HIT_FLASH_MS, fades out over
        // HIT_FADE_MS, then turns off (spawn_target skips it until then)
        if (t->hit_flash) {
            uint32_t since_hit = now_ms - t->hit_ms;
            if (since_hit >= HIT_FLASH_MS + HIT_FADE_MS) {
                clear_target(r);
            } else if (since_hit >= HIT_FLASH_MS) {
                uint32_t left = HIT_FLASH_MS + HIT_FADE_MS - since_hit;
                uint8_t fade = (uint8_t)((left * 255u) / HIT_FADE_MS);
                if (fade != t->fade) {
                    t->fade = fade;
                    led_color_t c = {
                        (uint8_t)((t->hit_color.r * fade) / 255u),
                        (uint8_t)((t->hit_color.g * fade) / 255u),
                        (uint8_t)((t->hit_color.b * fade) / 255u),
                    };
                    draw_ring(r, NUM_LED_IN_RING, c);
                }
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

        uint32_t lifetime = t->rainbow ? RAINBOW_TARGET_LIFETIME_MS : TARGET_LIFETIME_MS;

        // if elapsed is more than the target lifetime, clear the target and spawn a new one
        // (rainbow targets are extras and just disappear)
        if (elapsed >= lifetime) {
            bool replace = !t->rainbow;
            clear_target(r);
            if (replace) {
                spawn_target(now_ms, false);
            }
            continue;
        }

        // otherwise, calculate the number of lights that should be remaining given the elapsed time
        uint8_t lit = (uint8_t)(NUM_LED_IN_RING - (elapsed * NUM_LED_IN_RING) / lifetime);

        if (t->rainbow) {
            // rainbow targets also redraw each time the rainbow moves one step
            uint8_t spin = (uint8_t)((elapsed / RAINBOW_SPIN_MS) % NUM_LED_IN_RING);
            if (lit != t->lit || spin != t->spin) {
                t->lit = lit;
                t->spin = spin;
                draw_rainbow_ring(r, lit, spin);
            }
        } else if (lit != t->lit) {
            // if the remaining number of lights is not what is currently showing, show those lights
            t->lit = lit;
            draw_ring(r, lit, TARGET_COLOR);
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
