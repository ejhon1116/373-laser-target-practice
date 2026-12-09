#include "audio.h"

#include "cybsp.h"
#include "xmc_dac.h"
#include "xmc_dma.h"

#include "audio_data.h"

#define AUDIO_SILENCE           2048u   // mid-scale of the 12-bit DAC (clips are unsigned 12-bit, no DAC scaling)
#define AUDIO_MAX_BLOCK         4095u   // max samples in one DMA block (BLOCK_TS is 12 bits)
#define AUDIO_MAX_LLI           32u     // linked list items per play: 31 blocks + 1 silence, ~15.8 s at 8 kHz
#define NUM_SOUNDS              12       // the number of sounds

// the linked list items are read and written back by the GPDMA, so keep them in DSRAM1
#define AUDIO_DMA_RAM           __attribute__((section("USB_RAM"), aligned(4)))

typedef struct {
    const uint32_t *src;    // the sound clip, one sample per 32-bit word (the DAC only takes 32-bit writes)
    uint32_t len;           // the number of samples
} sound_clip_t;

#define CLIP(a) {a, sizeof(a) / sizeof((a)[0])}

static const sound_clip_t clips[NUM_SOUNDS] = {
    [SOUND_COUNT_3] = CLIP(smash_three),
    [SOUND_COUNT_2] = CLIP(smash_two),
    [SOUND_COUNT_1] = CLIP(smash_one),
    [SOUND_COUNT_GO] = CLIP(smash_go),
    [SOUND_WIN] = CLIP(win),
    [SOUND_TEAMBLUE] = CLIP(teamblue),
    [SOUND_TEAMRED] = CLIP(teamred),
    [SOUND_DRAW] = CLIP(draw),
    [SOUND_READY] = CLIP(ready),
    [SOUND_HIT_TARGET] = CLIP(hit_target),
    [SOUND_TIME] = CLIP(time_up),
    [SOUND_CLOCK_TICK] = CLIP(clock_tick),
};

// played as the last block so the output doesn't hold the clip's last sample
static const uint32_t audio_silence = AUDIO_SILENCE;

// one chain of blocks for what is playing, rebuilt by every audio_play()/audio_play_sequence()
static XMC_DMA_LLI_t lli[AUDIO_MAX_LLI] AUDIO_DMA_RAM;

static uint32_t lli_control;    // CTLL from the configurator: widths, address counters, flow, linked list enables
static uint8_t audio_dlr_line;

void audio_init() {
    // the generated init leaves the DAC at 0 (0.3 V); start from silence instead
    XMC_DAC_CH_Write(AUDIO_DAC_HW, AUDIO_DAC_NUM, AUDIO_SILENCE);

    // which DLR line the configurator picked is stored in the channel's CFGH register
    audio_dlr_line = (uint8_t)((AUDIO_DMA_HW->CH[AUDIO_DMA_NUM].CFGH & GPDMA0_CH_CFGH_DEST_PER_Msk)
                               >> GPDMA0_CH_CFGH_DEST_PER_Pos);

    // save it now: after every transfer CTLL holds the last item's control, with the linked list bits cleared
    lli_control = AUDIO_DMA_HW->CH[AUDIO_DMA_NUM].CTLL;
}

// turn off audio
void audio_stop() {
    // disable the DMA
    if (XMC_DMA_CH_IsEnabled(AUDIO_DMA_HW, AUDIO_DMA_NUM)) {
        XMC_DMA_CH_Disable(AUDIO_DMA_HW, AUDIO_DMA_NUM);
    }

    // write silence to the DAC output
    XMC_DAC_CH_Write(AUDIO_DAC_HW, AUDIO_DAC_NUM, AUDIO_SILENCE);
}

// append blocks of up to 4095 samples to the chain, each item pointing at the next
// (stops when the chain is full, so an over-long sequence gets cut short)
static uint32_t add_blocks(uint32_t n, const uint32_t *src, uint32_t len, uint32_t dac_data) {
    for (uint32_t i = 0; i < len && n < AUDIO_MAX_LLI - 1u; i += AUDIO_MAX_BLOCK) {
        uint32_t left = len - i;
        lli[n].src_addr = (uint32_t)&src[i];
        lli[n].dst_addr = dac_data;
        lli[n].llp = &lli[n + 1u];
        lli[n].control = lli_control;
        lli[n].block_size = left < AUDIO_MAX_BLOCK ? left : AUDIO_MAX_BLOCK;   // also clears the DONE bit
        n++;
    }
    return n;
}

// play several sounds back to back as one DMA transfer: the linked list runs from one clip
// straight into the next, so there's no gap and nothing to poll
void audio_play_sequence(const sound_t *sounds, uint8_t count) {
    if (count == 0u) {
        return;
    }
    const uint32_t dac_data = (uint32_t)&AUDIO_DAC_HW->DACDATA[AUDIO_DAC_NUM];
    const sound_clip_t *first = &clips[sounds[0]];

    // disable anything that is currently playing
    if (XMC_DMA_CH_IsEnabled(AUDIO_DMA_HW, AUDIO_DMA_NUM)) {
        XMC_DMA_CH_Disable(AUDIO_DMA_HW, AUDIO_DMA_NUM);
    }

    // clear any pending requests
    XMC_DMA_ClearRequestLine(AUDIO_DMA_HW, audio_dlr_line);
    XMC_DMA_ClearOverrunStatus(AUDIO_DMA_HW, audio_dlr_line);

    // the first clip from sample 1 (the CPU writes sample 0 below), then every other clip whole
    // dst_addr is only used if the destination is also linked; with "dst contiguous" the DMA
    // stays on the configurator's destination address (counter: no change)
    uint32_t n = add_blocks(0u, &first->src[1], first->len - 1u, dac_data);
    for (uint8_t s = 1; s < count; s++) {
        n = add_blocks(n, clips[sounds[s]].src, clips[sounds[s]].len, dac_data);
    }

    // last item: one silence sample, no next item, linked list disabled -> the transfer ends
    lli[n].src_addr = (uint32_t)&audio_silence;
    lli[n].dst_addr = dac_data;
    lli[n].llp = NULL;
    lli[n].control = lli_control & ~(GPDMA0_CH_CTLL_LLP_SRC_EN_Msk | GPDMA0_CH_CTLL_LLP_DST_EN_Msk);
    lli[n].block_size = 1u;

    // the items must be in memory before the DMA fetches the first one
    __DSB();

    // restore the linked list mode and point the channel at the first item
    AUDIO_DMA_HW->CH[AUDIO_DMA_NUM].CTLL = lli_control;
    XMC_DMA_CH_SetLinkedListPointer(AUDIO_DMA_HW, AUDIO_DMA_NUM, &lli[0]);

    XMC_DMA_CH_Enable(AUDIO_DMA_HW, AUDIO_DMA_NUM);

    // the DAC only requests a sample after it consumes one, so the CPU writes sample 0
    // to start the chain: DAC uses it -> request -> DMA writes the next -> ...
    XMC_DAC_CH_Write(AUDIO_DAC_HW, AUDIO_DAC_NUM, (uint16_t)first->src[0]);
}

// play one sound
void audio_play(sound_t sound) {
    audio_play_sequence(&sound, 1u);
}

// only need to check the bit
bool audio_is_playing() {
    return XMC_DMA_CH_IsEnabled(AUDIO_DMA_HW, AUDIO_DMA_NUM);
}
