#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_TELE_RADIO_T20_NAME "TeleRadioT20"

extern const SubGhzProtocol subghz_protocol_tele_radio_t20;

/* Wire format is 433.92 or 869.85 MHz 2-FSK, bit cell 423 us.
 * Frame = 12 idle HIGH cells + 11 bytes, each byte framed 8N1
 * (start 0, 8 data bits LSB-first, stop 1)  => 122 cells ~ 51.6 ms
 * Bytes = FF FF | ID0 ID1 ID2 | 00 00 | BTN | 00 | CRC_HI CRC_LO
 * CRC-16/KERMIT over ID0 ID1 ID2 00 00 BTN 00, sent big-endian.
 * Key packing: bits 31..8 = 24-bit remote ID, bits 7..0 = button byte. */
#define T20_TE_US       423u
#define T20_FRAME_CELLS 122u
#define T20_KEY_BITS    32u
#define T20_FRAME_BYTES 11u

static inline uint16_t t20_crc16_kermit(const uint8_t* data, size_t len) {
    uint16_t crc = 0;
    for(size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for(int b = 0; b < 8; b++)
            crc = (crc & 1) ? (uint16_t)((crc >> 1) ^ 0x8408) : (uint16_t)(crc >> 1);
    }
    return crc;
}

static inline uint32_t t20_key_id(uint64_t key) {
    return (uint32_t)(key >> 8) & 0xFFFFFFu;
}

static inline uint8_t t20_key_button(uint64_t key) {
    return (uint8_t)(key & 0xFFu);
}

typedef struct SubGhzProtocolDecoderTeleRadioT20 SubGhzProtocolDecoderTeleRadioT20;

void* subghz_protocol_decoder_tele_radio_t20_alloc(SubGhzEnvironment* environment);
void subghz_protocol_decoder_tele_radio_t20_free(void* context);
void subghz_protocol_decoder_tele_radio_t20_reset(void* context);
void subghz_protocol_decoder_tele_radio_t20_feed(void* context, bool level, uint32_t duration);
uint8_t subghz_protocol_decoder_tele_radio_t20_get_hash_data(void* context);
SubGhzProtocolStatus subghz_protocol_decoder_tele_radio_t20_serialize(
    void* context,
    FlipperFormat* flipper_format,
    SubGhzRadioPreset* preset);
SubGhzProtocolStatus subghz_protocol_decoder_tele_radio_t20_deserialize(
    void* context,
    FlipperFormat* flipper_format);
void subghz_protocol_decoder_tele_radio_t20_get_string(void* context, FuriString* output);
