#include "tele_radio_t20_decoder.h"
#include "tele_radio_t20_encoder.h"

#include "../blocks/generic.h"

#include <furi.h>
#include <string.h>

typedef struct {
    uint8_t buf[256]; /* recent cells */
    size_t len; /* cells in buf */
    size_t run1; /* consecutive HIGH cells at tail of buf */
    size_t frame_start; /* cell index in buf where a candidate frame starts */
    bool pending;
    bool ready;
    uint64_t key;
} T20Decoder;

static uint64_t t20_make_key(uint32_t id24, uint8_t button) {
    return ((uint64_t)(id24 & 0xFFFFFFu) << 8) | button;
}

/* Round a received run to cells and bound long bursts of silence. */
static inline uint32_t t20_cells_for_duration(uint32_t duration_us) {
    if(duration_us >= 32u * T20_TE_US) return 32;
    uint32_t cells = (duration_us + T20_TE_US / 2) / T20_TE_US;
    return cells ? cells : 1;
}

static bool t20_parse_frame_cells(const uint8_t* cells, uint64_t* key_out) {
    for(size_t i = 0; i < 12; i++)
        if(cells[i] != 1) return false;
    uint8_t bytes[T20_FRAME_BYTES];
    for(size_t b = 0; b < T20_FRAME_BYTES; b++) {
        size_t base = 12 + 10 * b;
        if(cells[base] != 0 || cells[base + 9] != 1) /* start/stop */
            return false;
        uint8_t v = 0;
        for(int i = 0; i < 8; i++)
            v |= (uint8_t)(cells[base + 1 + i] << i); /* LSB first */
        bytes[b] = v;
    }
    if(bytes[0] != 0xFF || bytes[1] != 0xFF) return false;
    uint16_t crc = t20_crc16_kermit(&bytes[2], 7);
    if(((uint16_t)((bytes[9] << 8) | bytes[10])) != crc) return false;
    /* 0,1=FF; 2,3,4=ID; 5,6=00; 7=BTN; 8=00; 9,10=CRC */
    if(bytes[5] != 0 || bytes[6] != 0 || bytes[8] != 0) return false;
    uint32_t id = ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 8) | bytes[4];
    if(key_out) *key_out = t20_make_key(id, bytes[7]);
    return true;
}

static void t20_decoder_init(T20Decoder* d) {
    memset(d, 0, sizeof(*d));
}

static void t20_decoder_feed_cell(T20Decoder* d, uint8_t level) {
    if(d->len == sizeof(d->buf)) { /* shift out old cells */
        memmove(d->buf, d->buf + 128, sizeof(d->buf) - 128);
        d->len -= 128;
        if(d->pending && d->frame_start >= 128)
            d->frame_start -= 128;
        else if(d->pending)
            d->pending = false;
    }
    size_t prev_run1 = d->run1;
    d->buf[d->len++] = level ? 1 : 0;
    d->run1 = level ? prev_run1 + 1 : 0;

    if(!level && prev_run1 >= 12) {
        d->frame_start = d->len - 13;
        d->pending = true;
    }
    if(d->pending && d->len >= d->frame_start + T20_FRAME_CELLS) {
        uint64_t key;
        if(t20_parse_frame_cells(&d->buf[d->frame_start], &key)) {
            d->key = key;
            d->ready = true;
        }
        d->pending = false;
    }
}

static bool t20_decoder_poll(T20Decoder* d, uint64_t* key_out) {
    if(!d->ready) return false;
    d->ready = false;
    if(key_out) *key_out = d->key;
    return true;
}

struct SubGhzProtocolDecoderTeleRadioT20 {
    SubGhzProtocolDecoderBase base;
    T20Decoder core;
    SubGhzBlockGeneric generic;
};

static const SubGhzProtocolDecoder subghz_protocol_tele_radio_t20_decoder = {
    .alloc = subghz_protocol_decoder_tele_radio_t20_alloc,
    .free = subghz_protocol_decoder_tele_radio_t20_free,
    .feed = subghz_protocol_decoder_tele_radio_t20_feed,
    .reset = subghz_protocol_decoder_tele_radio_t20_reset,
    .get_hash_data = subghz_protocol_decoder_tele_radio_t20_get_hash_data,
    .serialize = subghz_protocol_decoder_tele_radio_t20_serialize,
    .deserialize = subghz_protocol_decoder_tele_radio_t20_deserialize,
    .get_string = subghz_protocol_decoder_tele_radio_t20_get_string,
};

const SubGhzProtocol subghz_protocol_tele_radio_t20 = {
    .name = SUBGHZ_PROTOCOL_TELE_RADIO_T20_NAME,
    .type = SubGhzProtocolTypeStatic,
    .flag = SubGhzProtocolFlag_868 | SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
            SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Load | SubGhzProtocolFlag_Save |
            SubGhzProtocolFlag_Send,
    .decoder = &subghz_protocol_tele_radio_t20_decoder,
    .encoder = &subghz_protocol_tele_radio_t20_encoder,
};

void* subghz_protocol_decoder_tele_radio_t20_alloc(SubGhzEnvironment* environment) {
    UNUSED(environment);
    SubGhzProtocolDecoderTeleRadioT20* instance =
        malloc(sizeof(SubGhzProtocolDecoderTeleRadioT20));
    instance->base.protocol = &subghz_protocol_tele_radio_t20;
    instance->generic.protocol_name = instance->base.protocol->name;
    t20_decoder_init(&instance->core);
    return instance;
}

void subghz_protocol_decoder_tele_radio_t20_free(void* context) {
    furi_assert(context);
    free(context);
}

void subghz_protocol_decoder_tele_radio_t20_reset(void* context) {
    furi_assert(context);
    SubGhzProtocolDecoderTeleRadioT20* instance = context;
    t20_decoder_init(&instance->core);
}

void subghz_protocol_decoder_tele_radio_t20_feed(void* context, bool level, uint32_t duration) {
    furi_assert(context);
    SubGhzProtocolDecoderTeleRadioT20* instance = context;
    uint32_t cells = t20_cells_for_duration(duration);
    for(uint32_t i = 0; i < cells; i++)
        t20_decoder_feed_cell(&instance->core, level ? 1 : 0);
    uint64_t key;
    if(t20_decoder_poll(&instance->core, &key)) {
        instance->generic.data = key;
        instance->generic.data_count_bit = T20_KEY_BITS;
        if(instance->base.callback)
            instance->base.callback(&instance->base, instance->base.context);
    }
}

uint8_t subghz_protocol_decoder_tele_radio_t20_get_hash_data(void* context) {
    furi_assert(context);
    SubGhzProtocolDecoderTeleRadioT20* instance = context;
    uint64_t d = instance->generic.data;
    return (uint8_t)(d ^ (d >> 8) ^ (d >> 16) ^ (d >> 24) ^ (d >> 32));
}

SubGhzProtocolStatus subghz_protocol_decoder_tele_radio_t20_serialize(
    void* context,
    FlipperFormat* flipper_format,
    SubGhzRadioPreset* preset) {
    furi_assert(context);
    SubGhzProtocolDecoderTeleRadioT20* instance = context;
    return subghz_block_generic_serialize(&instance->generic, flipper_format, preset);
}

SubGhzProtocolStatus subghz_protocol_decoder_tele_radio_t20_deserialize(
    void* context,
    FlipperFormat* flipper_format) {
    furi_assert(context);
    SubGhzProtocolDecoderTeleRadioT20* instance = context;
    SubGhzProtocolStatus ret = subghz_block_generic_deserialize_check_count_bit(
        &instance->generic, flipper_format, T20_KEY_BITS);
    return ret;
}

void subghz_protocol_decoder_tele_radio_t20_get_string(void* context, FuriString* output) {
    furi_assert(context);
    SubGhzProtocolDecoderTeleRadioT20* instance = context;
    furi_string_cat_printf(
        output,
        "%s 32bit\r\n"
        "Key:0x%08llX\r\n"
        "ID:%06lX BTN:%02X\r\n",
        instance->generic.protocol_name,
        (unsigned long long)instance->generic.data,
        (unsigned long)t20_key_id(instance->generic.data),
        t20_key_button(instance->generic.data));
}
