#include "tele_radio_t20_decoder.h"

#include "../blocks/encoder.h"
#include "../blocks/generic.h"

#include <furi.h>
#include <string.h>

#define TAG "SubGhzProtocolTeleRadioT20"

#define T20_TX_REPEATS  1u /* default */

typedef struct SubGhzProtocolEncoderTeleRadioT20 SubGhzProtocolEncoderTeleRadioT20;

struct SubGhzProtocolEncoderTeleRadioT20 {
    SubGhzProtocolEncoderBase base;
    SubGhzProtocolBlockEncoder encoder;
    SubGhzBlockGeneric generic;
    LevelDuration joined; /* stop-bit run + next frame's idle run */
};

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

static void* subghz_protocol_encoder_tele_radio_t20_alloc(SubGhzEnvironment* environment) {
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

static void subghz_protocol_encoder_tele_radio_t20_free(void* context) {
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

static SubGhzProtocolStatus subghz_protocol_encoder_tele_radio_t20_deserialize(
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

static void subghz_protocol_encoder_tele_radio_t20_stop(void* context) {
    SubGhzProtocolEncoderTeleRadioT20* instance = context;
    instance->encoder.is_running = false;
}

static LevelDuration subghz_protocol_encoder_tele_radio_t20_yield(void* context) {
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

const SubGhzProtocolEncoder subghz_protocol_tele_radio_t20_encoder = {
    .alloc = subghz_protocol_encoder_tele_radio_t20_alloc,
    .free = subghz_protocol_encoder_tele_radio_t20_free,
    .deserialize = subghz_protocol_encoder_tele_radio_t20_deserialize,
    .stop = subghz_protocol_encoder_tele_radio_t20_stop,
    .yield = subghz_protocol_encoder_tele_radio_t20_yield,
};
