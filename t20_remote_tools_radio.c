#include "t20_remote_tools_radio.h"

#include <furi_hal_region.h>
#include <furi_hal_subghz.h>
#include <string.h>
#include <subghz/devices/cc1101_configs.h>
#include <toolbox/level_duration.h>

#include "t20_remote_tools_core.h"

static void tele_radio_remote_radio_load(uint32_t freq_hz) {
    furi_hal_subghz_load_custom_preset(subghz_device_cc1101_preset_2fsk_dev12khz_async_regs);
    furi_hal_subghz_set_frequency_and_path(freq_hz);
}

void tele_radio_remote_radio_init(uint32_t freq_hz) {
    furi_hal_subghz_reset();
    tele_radio_remote_radio_load(freq_hz);
}

static bool rx_active = false;

void tele_radio_remote_radio_rx_start(T20RxEdgeCallback cb, void* ctx, uint32_t freq_hz) {
    tele_radio_remote_radio_load(freq_hz);
    furi_hal_subghz_flush_rx();
    furi_hal_subghz_rx();
    furi_hal_subghz_start_async_rx(cb, ctx);
    rx_active = true;
}

void tele_radio_remote_radio_rx_stop(void) {
    /* Only stop when we actually started it. */
    if(rx_active) {
        furi_hal_subghz_stop_async_rx();
        rx_active = false;
    }
    furi_hal_subghz_idle();
}

/* If progress stops for this long, the DMA is stuck. */
#define T20_TX_STALL_MS 1000u

/* One frame as merged level runs. Shared with the ISR. */
static LevelDuration tx_upload[T20_FRAME_CELLS];
static size_t tx_size = 0;
static size_t tx_front = 0;
static LevelDuration tx_joined; /* stop-bit run + next frame's idle run */
static uint32_t tx_max_frames = 0;
static volatile uint32_t tx_frames = 0;
static volatile bool tx_done = false;
static T20TxContinueCallback tx_continue = NULL;
static void* tx_ctx = NULL;

/* ISR context. */
static LevelDuration tx_yield(void* ctx) {
    UNUSED(ctx);
    if(tx_done) return level_duration_reset();
    if(tx_front + 1 < tx_size) return tx_upload[tx_front++];
    /* Last run of the frame, the frame is now fully queued. */
    uint32_t frames = tx_frames + 1;
    tx_frames = frames;
    if(frames < tx_max_frames && tx_continue(frames, tx_ctx)) {
        tx_front = 1; /* run 0 is inside tx_joined */
        return tx_joined;
    }
    tx_done = true;
    return tx_upload[tx_size - 1];
}

bool tele_radio_remote_radio_tx_allowed(uint32_t freq_hz) {
    return furi_hal_subghz_is_frequency_valid(freq_hz) &&
           furi_hal_region_is_frequency_allowed(freq_hz);
}

T20TxResult tele_radio_remote_radio_tx_stream(
    uint64_t key,
    uint32_t freq_hz,
    uint32_t max_frames,
    T20TxContinueCallback should_continue,
    T20TxProgressCallback progress,
    void* ctx,
    uint32_t* frames_out) {
    furi_check(should_continue && max_frames >= 1);
    if(!tele_radio_remote_radio_tx_allowed(freq_hz)) {
        if(frames_out) *frames_out = 0;
        return T20TxBlocked;
    }

    uint8_t cells[T20_FRAME_CELLS];
    t20_build_frame_cells(key, cells);

    /* merge runs of equal level into one LevelDuration each */
    size_t n = 0;
    size_t i = 0;
    while(i < T20_FRAME_CELLS) {
        size_t j = i;
        while(j < T20_FRAME_CELLS && cells[j] == cells[i])
            j++;
        tx_upload[n++] = level_duration_make(cells[i] != 0, (uint32_t)(j - i) * T20_TE_US);
        i = j;
    }
    /* A frame starts with idle HIGH and ends with a stop bit, so
     * consecutive frames join into one HIGH run with no gap. */
    furi_check(n >= 3 && cells[0] == 1 && cells[T20_FRAME_CELLS - 1] == 1);
    tx_joined = level_duration_make(
        true,
        level_duration_get_duration(tx_upload[n - 1]) + level_duration_get_duration(tx_upload[0]));
    tx_size = n;
    tx_front = 0;
    tx_frames = 0;
    tx_done = false;
    tx_max_frames = max_frames;
    tx_continue = should_continue;
    tx_ctx = ctx;

    tele_radio_remote_radio_load(freq_hz);
    if(!should_continue(0, ctx)) {
        if(frames_out) *frames_out = 0;
        return T20TxCancelled;
    }
    /* The HAL makes the final TX decision. */
    if(!furi_hal_subghz_start_async_tx(tx_yield, NULL)) {
        furi_hal_subghz_idle();
        if(frames_out) *frames_out = 0;
        return T20TxBlocked;
    }
    T20TxResult result = T20TxComplete;
    uint32_t seen = 0;
    uint32_t last_progress = furi_get_tick();
    while(!furi_hal_subghz_is_async_tx_complete()) {
        furi_delay_ms(10);
        uint32_t frames = tx_frames;
        if(frames != seen) {
            seen = frames;
            last_progress = furi_get_tick();
            if(progress) progress(frames, ctx);
        } else if(furi_get_tick() - last_progress > furi_ms_to_ticks(T20_TX_STALL_MS)) {
            result = T20TxTimeout;
            break;
        }
    }
    furi_hal_subghz_stop_async_tx();
    furi_hal_subghz_idle();
    if(frames_out) *frames_out = tx_frames;
    return result;
}

void tele_radio_remote_radio_deinit(void) {
    furi_hal_subghz_idle();
    furi_hal_subghz_sleep();
}
