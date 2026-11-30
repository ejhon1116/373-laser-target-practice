#include <systick.h>
#include <led.h>

static uint32_t rng_state = 1;  

// create pseudo-random numbers
static uint32_t rng_next()
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}


// if not using device configurator
void init_clock_setup(){
    
    // set up the clock module ccu40
    XMC_CCU4_Init(LED_CLOCK_MODULE, XMC_CCU4_SLICE_MCMS_ACTION_TRANSFER_PR_CR);

    // set the prescaler run bit
    XMC_CCU4_StartPrescaler(LED_CLOCK_MODULE);

    // define config for cc40 to be edge-aligned, repeating, passive level high, etc.
    XMC_CCU4_SLICE_COMPARE_CONFIG_t cfg = {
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

    // set slice to use settings from above struct
    XMC_CCU4_SLICE_CompareInit(LED_CLOCK_SLICE, &cfg);

    // set PR to 179, set CR to 0, and enable shadow transfer
    XMC_CCU4_SLICE_SetTimerPeriodMatch(LED_CLOCK_SLICE, LED_PR);
    XMC_CCU4_SLICE_SetTimerCompareMatch(LED_CLOCK_SLICE, LED_CR_IDLE);
    XMC_CCU4_EnableShadowTransfer(LED_CLOCK_MODULE, WS_SHADOW);

    // set up period match event
    XMC_CCU4_SLICE_DisableEvent(LED_CLOCK_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH);
    XMC_CCU4_SLICE_SetInterruptNode(LED_CLOCK_SLICE, XMC_CCU4_SLICE_IRQ_ID_PERIOD_MATCH,
                                    XMC_CCU4_SLICE_SR_ID_0);

    // start slice timer
    XMC_CCU4_EnableClock(LED_CLOCK_MODULE, LED_CLOCK_SLICE_NUM);
    XMC_CCU4_SLICE_StartTimer(LED_CLOCK_SLICE);

    // connect pin 0.15 to timer
    XMC_GPIO_CONFIG_t pin = {
        .mode            = WS_PIN_MODE,
        .output_level    = XMC_GPIO_OUTPUT_LEVEL_LOW,
        .output_strength = XMC_GPIO_OUTPUT_STRENGTH_STRONG_SHARP_EDGE,
    };
    XMC_GPIO_Init(WS_PIN, &pin);

    // clear any pending interrupts, set the interrupt to the highest priority, and enable
    NVIC_SetPriority(WS_IRQn, 0u);
    NVIC_ClearPendingIRQ(WS_IRQn);
    NVIC_EnableIRQ(WS_IRQn);
}

void set_led(int index, led led){
    // find start and end LED indexes of each ring
    int start = index*NUM_LED_IN_RING;
    int end = start+NUM_LED_IN_RING-1;
    
    // light all 24 LEDs in that ring
    for(; start < end; start++){
        led_buffer[start] = led;
    }
}

// use XMC clock to write buffer out to LED strip over GPIO
void show_leds(){
    
}

// pick NUM_START_RINGS random rings to enable and keep state tracking time remaining
void init_leds(){
    // pick NUM_START_RINGS random rings to light up
    for(int i = 0; i < NUM_START_RINGS; i++){
        int light = rng_next() % NUM_RINGS;
        set_led(light, BLUE);
    }
    
    show_leds();
}

void turn_off_led(int index){

}

void turn_on_rand_led(int countdown_duration){
    
}
