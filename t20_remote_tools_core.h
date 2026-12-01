#pragma once

/*
 * Logic core for the Tele Radio T20 protocol.
 *
 * Wire format:
 *   - 433.92 or 869.85 MHz 2-FSK, bit cell 423 us
 *   - frame = 12 idle HIGH cells + 11 bytes, each byte framed 8N1
 *     (start 0, 8 data bits LSB-first, stop 1)  => 122 cells ~ 51.6 ms
 *   - bytes = FF FF | ID0 ID1 ID2 | 00 00 | BTN | 00 | CRC_HI CRC_LO
 *   - CRC-16/KERMIT over ID0 ID1 ID2 00 00 BTN 00, sent big-endian
 *   - BTN one-hot = 0x01 / 0x02 / 0x04
 *
 * Key packing:
 *   bits 31..8 = 24-bit remote ID (transmission order ID0 ID1 ID2)
 *   bits  7..0 = button byte
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define T20_FREQUENCY_433_92_HZ 433920000u /* 433.92 MHz */
#define T20_FREQUENCY_869_85_HZ 869850000u /* 869.85 MHz (default) */
#define T20_TE_US               423u
#define T20_FRAME_CELLS         122u
#define T20_KEY_BITS            32u
#define T20_FRAME_BYTES         11u
#define T20_TX_REPEATS          1u /* default */
#define T20_FRAME_US            (T20_FRAME_CELLS * T20_TE_US) /* 51606 us */
/* One press never transmits more than 581 frames. */
#define T20_TX_MAX_SECONDS      30u
#define T20_TX_MAX_FRAMES       ((T20_TX_MAX_SECONDS * 1000000u) / T20_FRAME_US)

#ifdef __cplusplus
extern "C" {
#endif

/* CRC-16/KERMIT */
uint16_t t20_crc16_kermit(const uint8_t* data, size_t len);

/* id | button */
uint64_t t20_make_key(uint32_t id24, uint8_t button);
uint32_t t20_key_id(uint64_t key);
uint8_t t20_key_button(uint64_t key);

/* Build one frame as 122 cells.
 * out_cells must hold >= T20_FRAME_CELLS bytes. Returns T20_FRAME_CELLS. */
size_t t20_build_frame_cells(uint64_t key, uint8_t* out_cells);

/* Parse 122 cells. Returns true and the packed key if sync + 8N1 + CRC valid. */
bool t20_parse_frame_cells(const uint8_t* cells, uint64_t* key_out);

/* Saved-key filename format T20_<ID6hex>_B<btn2hex>_<MHz>.sub */
void t20_make_key_filename(char* buf, size_t size, uint32_t id24, uint8_t button, uint32_t freq_hz);
bool t20_parse_key_filename(const char* name, uint32_t* id24, uint8_t* button, uint32_t* freq_hz);

/* Manual entry of 6 hex digits as a 24-bit remote ID. */
bool t20_parse_id_text(const char* text, uint32_t* id24);
/* Manual entry of 2 hex digits as a button byte. */
bool t20_parse_button_text(const char* text, uint8_t* button);

/* Round a received run to cells and bound long bursts of silence. */
static inline uint32_t t20_cells_for_duration(uint32_t duration_us) {
    if(duration_us >= 32u * T20_TE_US) return 32;
    uint32_t cells = (duration_us + T20_TE_US / 2) / T20_TE_US;
    return cells ? cells : 1;
}

/* Streaming decoder over quantized cells (one call per 423 us cell). */
typedef struct {
    uint8_t buf[256]; /* recent cells */
    size_t len; /* cells in buf */
    size_t run1; /* consecutive HIGH cells at tail of buf */
    size_t frame_start; /* cell index in buf where a candidate frame starts */
    bool pending;
    bool ready;
    uint64_t key;
} T20Decoder;

void t20_decoder_init(T20Decoder* d);
void t20_decoder_feed_cell(T20Decoder* d, uint8_t level); /* 1=HIGH, 0=LOW */
bool t20_decoder_poll(T20Decoder* d, uint64_t* key_out); /* true once per valid frame */

#ifdef __cplusplus
}
#endif
