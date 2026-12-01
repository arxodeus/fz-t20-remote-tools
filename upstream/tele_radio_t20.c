#include "tele_radio_t20.h"

#include "../blocks/encoder.h"
#include "../blocks/generic.h"
#include "../blocks/math.h"

#include <furi.h>

#define TAG "SubGhzProtocolTeleRadioT20"

/* Self-contained codec so this file drops into lib/subghz/protocols/
 * without the FAP core header.
 *
 * Wire format: 433.92 or 869.85 MHz 2-FSK, bit cell 423 us.
 * Frame = 12 idle HIGH cells + 11 bytes, each byte framed 8N1
 * (start 0, 8 data bits LSB-first, stop 1)  => 122 cells ~ 51.6 ms
 * Bytes = FF FF | ID0 ID1 ID2 | 00 00 | BTN | 00 | CRC_HI CRC_LO
 * CRC-16/KERMIT over ID0 ID1 ID2 00 00 BTN 00, sent big-endian.
 * Key packing: bits 31..8 = 24-bit remote ID, bits 7..0 = button byte. */
#define T20_TE_US       423u
#define T20_FRAME_CELLS 122u
#define T20_KEY_BITS    32u
#define T20_FRAME_BYTES 11u
#define T20_TX_REPEATS  1u /* default */

typedef struct {
    uint8_t buf[256];   /* recent cells */
    size_t len;         /* cells in buf */
    size_t run1;        /* consecutive HIGH cells at tail of buf */
    size_t frame_start; /* cell index in buf where a candidate frame starts */
    bool pending;
    bool ready;
    uint64_t key;
} T20Decoder;

static uint16_t t20_crc16_kermit(const uint8_t* data, size_t len) {
    uint16_t crc = 0;
    for(size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for(int b = 0; b < 8; b++)
            crc = (crc & 1) ? (uint16_t)((crc >> 1) ^ 0x8408) : (uint16_t)(crc >> 1);
    }
    return crc;
}

static uint64_t t20_make_key(uint32_t id24, uint8_t button) {
    return ((uint64_t)(id24 & 0xFFFFFFu) << 8) | button;
}

static uint32_t t20_key_id(uint64_t key) {
    return (uint32_t)(key >> 8) & 0xFFFFFFu;
}

static uint8_t t20_key_button(uint64_t key) {
    return (uint8_t)(key & 0xFFu);
}

/* 11 frame bytes for a key FF FF | ID | 00 00 | BTN | 00 | CRC_HI CRC_LO */
static void t20_build_frame_bytes(uint64_t key, uint8_t out[T20_FRAME_BYTES]) {
    uint8_t body[7] = {
        (uint8_t)(t20_key_id(key) >> 16),
        (uint8_t)(t20_key_id(key) >> 8),
        (uint8_t)(t20_key_id(key)),
        0x00,
        0x00,
        t20_key_button(key),
        0x00,
    };
    uint16_t crc = t20_crc16_kermit(body, sizeof(body));
    out[0] = 0xFF;
    out[1] = 0xFF;
    memcpy(&out[2], body, sizeof(body));
    out[9] = (uint8_t)(crc >> 8); /* big-endian */
    out[10] = (uint8_t)(crc & 0xFF);
}

static size_t t20_build_frame_cells(uint64_t key, uint8_t* out_cells) {
    uint8_t bytes[T20_FRAME_BYTES];
    t20_build_frame_bytes(key, bytes);
    size_t n = 0;
    for(size_t i = 0; i < 12; i++) /* idle HIGH */
        out_cells[n++] = 1;
    for(size_t b = 0; b < T20_FRAME_BYTES; b++) {
        out_cells[n++] = 0; /* start */
        for(int i = 0; i < 8; i++) /* data, LSB first */
            out_cells[n++] = (uint8_t)((bytes[b] >> i) & 1);
        out_cells[n++] = 1; /* stop */
    }
    return n; /* == T20_FRAME_CELLS */
}

static bool t20_parse_frame_cells(const uint8_t* cells, uint64_t* key_out) {
    for(size_t i = 0; i < 12; i++)
        if(cells[i] != 1)
            return false;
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
    if(bytes[0] != 0xFF || bytes[1] != 0xFF)
        return false;
    uint16_t crc = t20_crc16_kermit(&bytes[2], 7);
    if(((uint16_t)((bytes[9] << 8) | bytes[10])) != crc)
        return false;
    /* 0,1=FF; 2,3,4=ID; 5,6=00; 7=BTN; 8=00; 9,10=CRC */
    if(bytes[5] != 0 || bytes[6] != 0 || bytes[8] != 0)
        return false;
    uint32_t id = ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 8) | bytes[4];
    if(key_out)
        *key_out = t20_make_key(id, bytes[7]);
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
    if(!d->ready)
        return false;
    d->ready = false;
    if(key_out)
        *key_out = d->key;
    return true;
}

struct SubGhzProtocolDecoderTeleRadioT20 {
    SubGhzProtocolDecoderBase base;
    T20Decoder core;
    SubGhzBlockGeneric generic;
};

struct SubGhzProtocolEncoderTeleRadioT20 {
    SubGhzProtocolEncoderBase base;
    SubGhzProtocolBlockEncoder encoder;
    SubGhzBlockGeneric generic;
    LevelDuration joined; /* stop-bit run + next frame's idle run */
};

const SubGhzProtocolDecoder subghz_protocol_tele_radio_t20_decoder = {
    .alloc = subghz_protocol_decoder_tele_radio_t20_alloc,
    .free = subghz_protocol_decoder_tele_radio_t20_free,
    .feed = subghz_protocol_decoder_tele_radio_t20_feed,
    .reset = subghz_protocol_decoder_tele_radio_t20_reset,
    .get_hash_data = subghz_protocol_decoder_tele_radio_t20_get_hash_data,
    .serialize = subghz_protocol_decoder_tele_radio_t20_serialize,
    .deserialize = subghz_protocol_decoder_tele_radio_t20_deserialize,
    .get_string = subghz_protocol_decoder_tele_radio_t20_get_string,
};

const SubGhzProtocolEncoder subghz_protocol_tele_radio_t20_encoder = {
    .alloc = subghz_protocol_encoder_tele_radio_t20_alloc,
    .free = subghz_protocol_encoder_tele_radio_t20_free,
    .deserialize = subghz_protocol_encoder_tele_radio_t20_deserialize,
    .stop = subghz_protocol_encoder_tele_radio_t20_stop,
    .yield = subghz_protocol_encoder_tele_radio_t20_yield,
};

const SubGhzProtocol subghz_protocol_tele_radio_t20 = {
    .name = SUBGHZ_PROTOCOL_TELE_RADIO_T20_NAME,
    .type = SubGhzProtocolTypeStatic,
    .flag = SubGhzProtocolFlag_868 | SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
            SubGhzProtocolFlag_Decodable |
            SubGhzProtocolFlag_Load | SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
    .decoder = &subghz_protocol_tele_radio_t20_decoder,
    .encoder = &subghz_protocol_tele_radio_t20_encoder,
};

/* ------------------------------ encoder ------------------------------ */

void* subghz_protocol_encoder_tele_radio_t20_alloc(SubGhzEnvironment* environment) {
    UNUSED(environment);
    SubGhzProtocolEncoderTeleRadioT20* instance = malloc(sizeof(SubGhzProtocolEncoderTeleRadioT20));
    instance->base.protocol = &subghz_protocol_tele_radio_t20;
    instance->generic.protocol_name = instance->base.protocol->name;
    instance->encoder.repeat = T20_TX_REPEATS; /* default until deserialize() runs */
    instance->encoder.size_upload = T20_FRAME_CELLS; /* upper bound, runs merged */
    instance->encoder.upload = malloc(instance->encoder.size_upload * sizeof(LevelDuration));
    instance->encoder.is_running = false;
    return instance;
}

void subghz_protocol_encoder_tele_radio_t20_free(void* context) {
    furi_assert(context);
    SubGhzProtocolEncoderTeleRadioT20* instance = context;
    free(instance->encoder.upload);
    free(instance);
}

static bool subghz_protocol_encoder_tele_radio_t20_get_upload(SubGhzProtocolEncoderTeleRadioT20* instance) {
    uint8_t cells[T20_FRAME_CELLS];
    t20_build_frame_cells(instance->generic.data, cells);
    size_t index = 0, i = 0;
    while(i < T20_FRAME_CELLS) {
        size_t j = i;
        while(j < T20_FRAME_CELLS && cells[j] == cells[i])
            j++;
        instance->encoder.upload[index++] =
            level_duration_make(cells[i] != 0, (uint32_t)(j - i) * T20_TE_US);
        i = j;
    }
    instance->encoder.size_upload = index;
    /* Frames start with idle HIGH and end with a stop bit (HIGH).
     * Repeats are joined into one HIGH run so the carrier is continuous. */
    instance->joined = level_duration_make(
        true,
        level_duration_get_duration(instance->encoder.upload[index - 1]) +
            level_duration_get_duration(instance->encoder.upload[0]));
    return true;
}

SubGhzProtocolStatus subghz_protocol_encoder_tele_radio_t20_deserialize(
    void* context,
    FlipperFormat* flipper_format) {
    furi_assert(context);
    SubGhzProtocolEncoderTeleRadioT20* instance = context;
    /* A reused instance may have stopped mid-buffer. A failed load must
     * leave it stopped, and no cursor may survive a change of upload size. */
    instance->encoder.is_running = false;
    instance->encoder.front = 0;
    SubGhzProtocolStatus ret = SubGhzProtocolStatusError;
    do {
        ret = subghz_block_generic_deserialize(&instance->generic, flipper_format);
        if(ret != SubGhzProtocolStatusOk)
            break;
        if(instance->generic.data_count_bit != T20_KEY_BITS) {
            FURI_LOG_E(TAG, "Wrong number of bits in key");
            ret = SubGhzProtocolStatusErrorValueBitCount;
            break;
        }
        uint32_t repeats = T20_TX_REPEATS;
        flipper_format_read_uint32(flipper_format, "Repeat", &repeats, 1);
        instance->encoder.repeat = repeats;
        if(!subghz_protocol_encoder_tele_radio_t20_get_upload(instance)) {
            ret = SubGhzProtocolStatusErrorEncoderGetUpload;
            break;
        }
        instance->encoder.is_running = true;
    } while(false);
    return ret;
}

void subghz_protocol_encoder_tele_radio_t20_stop(void* context) {
    SubGhzProtocolEncoderTeleRadioT20* instance = context;
    instance->encoder.is_running = false;
}

LevelDuration subghz_protocol_encoder_tele_radio_t20_yield(void* context) {
    SubGhzProtocolEncoderTeleRadioT20* instance = context;
    if(instance->encoder.repeat == 0 || !instance->encoder.is_running) {
        instance->encoder.is_running = false;
        return level_duration_reset();
    }
    size_t last = instance->encoder.size_upload - 1;
    if(instance->encoder.front == last && instance->encoder.repeat > 1) {
        instance->encoder.repeat--;
        instance->encoder.front = 1; /* run 0 is inside the joined run */
        return instance->joined;
    }
    LevelDuration ret = instance->encoder.upload[instance->encoder.front];
    if(++instance->encoder.front == instance->encoder.size_upload) {
        instance->encoder.repeat--;
        instance->encoder.front = 0;
    }
    return ret;
}

/* ------------------------------ decoder ------------------------------ */

void* subghz_protocol_decoder_tele_radio_t20_alloc(SubGhzEnvironment* environment) {
    UNUSED(environment);
    SubGhzProtocolDecoderTeleRadioT20* instance = malloc(sizeof(SubGhzProtocolDecoderTeleRadioT20));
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
    uint32_t cells = (duration + T20_TE_US / 2) / T20_TE_US;
    if(cells == 0)
        cells = 1;
    if(cells > 32)
        cells = 32;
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
    SubGhzProtocolStatus ret =
        subghz_block_generic_deserialize_check_count_bit(&instance->generic, flipper_format, T20_KEY_BITS);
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
