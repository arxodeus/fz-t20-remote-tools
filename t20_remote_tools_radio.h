#pragma once

/* Flipper HAL for the radio with the stock FM12K preset, async RX and async TX. */

#include <furi.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*T20RxEdgeCallback)(bool level, uint32_t duration_us, void* ctx);

/* Preset name written into saved key files. */
#define T20_RADIO_PRESET_NAME "FuriHalSubGhzPreset2FSKDev12KAsync"

/* Reset radio, load FM12K and set `freq_hz`. */
void tele_radio_remote_radio_init(uint32_t freq_hz);

/* Start edge capture at `freq_hz`. Callback runs in ISR context. */
void tele_radio_remote_radio_rx_start(T20RxEdgeCallback cb, void* ctx, uint32_t freq_hz);
/* Stop edge capture. Safe to call when RX is not running. */
void tele_radio_remote_radio_rx_stop(void);

/* True when the firmware's policy allows TX at `freq_hz`. */
bool tele_radio_remote_radio_tx_allowed(uint32_t freq_hz);

typedef enum {
    T20TxComplete,
    T20TxBlocked,
    T20TxTimeout,
    T20TxCancelled
} T20TxResult;

/* Called with zero before TX starts, then from the radio ISR after each
 * queued frame. Return true to queue the next frame. */
typedef bool (*T20TxContinueCallback)(uint32_t frames_queued, void* ctx);
/* Called from the calling thread while transmitting, when the count changes. */
typedef void (*T20TxProgressCallback)(uint32_t frames_queued, void* ctx);

/* `should_continue` decides whether to start and whether to keep going at
 * each frame boundary. At most `max_frames` are sent. */
T20TxResult tele_radio_remote_radio_tx_stream(
    uint64_t key,
    uint32_t freq_hz,
    uint32_t max_frames,
    T20TxContinueCallback should_continue,
    T20TxProgressCallback progress,
    void* ctx,
    uint32_t* frames_out);

void tele_radio_remote_radio_deinit(void);

#ifdef __cplusplus
}
#endif
