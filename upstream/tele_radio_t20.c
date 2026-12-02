#include "tele_radio_t20.h"

#include "../blocks/const.h"
#include "../blocks/encoder.h"
#include "../blocks/generic.h"

#include <string.h>

#define TAG "SubGhzProtocolTeleRadioT20"

/*
 * Tele Radio T20, 433.92 or 869.85 MHz 2-FSK, fixed code.
 *
 * Bit cell 423 us. One frame is 12 idle HIGH cells followed by 11 bytes,
 * each framed 8N1 (start 0, 8 data bits LSB-first, stop 1): 122 cells, ~51.6 ms.
 * Frames repeat back to back while a button is held.
 *
 * Bytes: FF FF | ID0 ID1 ID2 | 00 00 | BTN | 00 | CRC_HI CRC_LO
 * CRC-16/KERMIT over ID0 ID1 ID2 00 00 BTN 00, sent big-endian.
 *
 * Key: bits 31..8 = 24-bit remote ID, bits 7..0 = button byte.
 */

#define T20_IDLE_CELLS  12u
#define T20_FRAME_BYTES 11u
#define T20_FRAME_CELLS (T20_IDLE_CELLS + T20_FRAME_BYTES * 10u)
#define T20_BUF_CELLS   256u

static const SubGhzBlockConst subghz_protocol_tele_radio_t20_const = {
    .te_short = 423,
    .te_long = 423,
    .te_delta = 150,
    .min_count_bit_for_found = 32,
};

struct SubGhzProtocolDecoderTeleRadioT20 {
    SubGhzProtocolDecoderBase base;
    SubGhzBlockGeneric generic;

    uint8_t cells[T20_BUF_CELLS];
    size_t len;
    size_t run_high;
    size_t frame_start;
    bool pending;
};

struct SubGhzProtocolEncoderTeleRadioT20 {
    SubGhzProtocolEncoderBase base;
    SubGhzProtocolBlockEncoder encoder;
    SubGhzBlockGeneric generic;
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
    .flag = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_868 | SubGhzProtocolFlag_FM |
            SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Load | SubGhzProtocolFlag_Save |
            SubGhzProtocolFlag_Send,
    .decoder = &subghz_protocol_tele_radio_t20_decoder,
    .encoder = &subghz_protocol_tele_radio_t20_encoder,
};

static uint16_t tele_radio_t20_crc16_kermit(const uint8_t* data, size_t len) {
    uint16_t crc = 0;
    for(size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for(uint8_t b = 0; b < 8; b++) {
            crc = (crc & 1) ? (uint16_t)((crc >> 1) ^ 0x8408) : (uint16_t)(crc >> 1);
        }
    }
    return crc;
}

static void tele_radio_t20_frame_bytes(uint64_t key, uint8_t out[T20_FRAME_BYTES]) {
    out[0] = 0xFF;
    out[1] = 0xFF;
    out[2] = (uint8_t)(key >> 24);
    out[3] = (uint8_t)(key >> 16);
    out[4] = (uint8_t)(key >> 8);
    out[5] = 0x00;
    out[6] = 0x00;
    out[7] = (uint8_t)key;
    out[8] = 0x00;
    uint16_t crc = tele_radio_t20_crc16_kermit(&out[2], 7);
    out[9] = (uint8_t)(crc >> 8);
    out[10] = (uint8_t)crc;
}

/** Parse T20_FRAME_CELLS cells. Returns true with the key if framing and CRC are valid. */
static bool tele_radio_t20_parse_cells(const uint8_t* cells, uint64_t* key) {
    for(size_t i = 0; i < T20_IDLE_CELLS; i++) {
        if(!cells[i]) return false;
    }
    uint8_t bytes[T20_FRAME_BYTES];
    for(size_t b = 0; b < T20_FRAME_BYTES; b++) {
        const uint8_t* byte_cells = &cells[T20_IDLE_CELLS + 10 * b];
        if(byte_cells[0] != 0 || byte_cells[9] != 1) return false;
        uint8_t value = 0;
        for(uint8_t i = 0; i < 8; i++) {
            value |= (uint8_t)(byte_cells[1 + i] << i);
        }
        bytes[b] = value;
    }
    if(bytes[0] != 0xFF || bytes[1] != 0xFF || bytes[5] != 0 || bytes[6] != 0 || bytes[8] != 0)
        return false;
    uint16_t crc = tele_radio_t20_crc16_kermit(&bytes[2], 7);
    if((uint16_t)((bytes[9] << 8) | bytes[10]) != crc) return false;

    *key = ((uint64_t)bytes[2] << 24) | ((uint64_t)bytes[3] << 16) | ((uint64_t)bytes[4] << 8) |
           bytes[7];
    return true;
}

void* subghz_protocol_encoder_tele_radio_t20_alloc(SubGhzEnvironment* environment) {
    UNUSED(environment);
    SubGhzProtocolEncoderTeleRadioT20* instance =
        malloc(sizeof(SubGhzProtocolEncoderTeleRadioT20));

    instance->base.protocol = &subghz_protocol_tele_radio_t20;
    instance->generic.protocol_name = instance->base.protocol->name;

    instance->encoder.repeat = 10;
    instance->encoder.size_upload = T20_FRAME_CELLS;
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

/** One frame as runs of equal level. Back to back frames are joined by the TX middleware. */
static void subghz_protocol_encoder_tele_radio_t20_get_upload(
    SubGhzProtocolEncoderTeleRadioT20* instance) {
    uint8_t bytes[T20_FRAME_BYTES];
    tele_radio_t20_frame_bytes(instance->generic.data, bytes);

    uint8_t cells[T20_FRAME_CELLS];
    size_t n = 0;
    for(size_t i = 0; i < T20_IDLE_CELLS; i++) {
        cells[n++] = 1;
    }
    for(size_t b = 0; b < T20_FRAME_BYTES; b++) {
        cells[n++] = 0;
        for(uint8_t i = 0; i < 8; i++) {
            cells[n++] = (bytes[b] >> i) & 1;
        }
        cells[n++] = 1;
    }

    size_t index = 0;
    for(size_t i = 0; i < T20_FRAME_CELLS;) {
        size_t j = i;
        while(j < T20_FRAME_CELLS && cells[j] == cells[i]) {
            j++;
        }
        instance->encoder.upload[index++] = level_duration_make(
            cells[i], (uint32_t)(j - i) * subghz_protocol_tele_radio_t20_const.te_short);
        i = j;
    }
    instance->encoder.size_upload = index;
    instance->encoder.front = 0;
}

SubGhzProtocolStatus subghz_protocol_encoder_tele_radio_t20_deserialize(
    void* context,
    FlipperFormat* flipper_format) {
    furi_assert(context);
    SubGhzProtocolEncoderTeleRadioT20* instance = context;
    SubGhzProtocolStatus ret = SubGhzProtocolStatusError;
    do {
        ret = subghz_block_generic_deserialize_check_count_bit(
            &instance->generic,
            flipper_format,
            subghz_protocol_tele_radio_t20_const.min_count_bit_for_found);
        if(ret != SubGhzProtocolStatusOk) {
            break;
        }
        //optional parameter parameter
        flipper_format_read_uint32(
            flipper_format, "Repeat", (uint32_t*)&instance->encoder.repeat, 1);

        subghz_protocol_encoder_tele_radio_t20_get_upload(instance);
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

    LevelDuration ret = instance->encoder.upload[instance->encoder.front];

    if(++instance->encoder.front == instance->encoder.size_upload) {
        instance->encoder.repeat--;
        instance->encoder.front = 0;
    }

    return ret;
}

void* subghz_protocol_decoder_tele_radio_t20_alloc(SubGhzEnvironment* environment) {
    UNUSED(environment);
    SubGhzProtocolDecoderTeleRadioT20* instance =
        malloc(sizeof(SubGhzProtocolDecoderTeleRadioT20));
    memset(instance, 0, sizeof(*instance));
    instance->base.protocol = &subghz_protocol_tele_radio_t20;
    instance->generic.protocol_name = instance->base.protocol->name;
    return instance;
}

void subghz_protocol_decoder_tele_radio_t20_free(void* context) {
    furi_assert(context);
    free(context);
}

void subghz_protocol_decoder_tele_radio_t20_reset(void* context) {
    furi_assert(context);
    SubGhzProtocolDecoderTeleRadioT20* instance = context;
    instance->len = 0;
    instance->run_high = 0;
    instance->pending = false;
}

static void subghz_protocol_decoder_tele_radio_t20_feed_cell(
    SubGhzProtocolDecoderTeleRadioT20* instance,
    uint8_t level) {
    const size_t half = T20_BUF_CELLS / 2;
    if(instance->len == T20_BUF_CELLS) {
        memmove(instance->cells, instance->cells + half, T20_BUF_CELLS - half);
        instance->len -= half;
        if(instance->pending && instance->frame_start >= half) {
            instance->frame_start -= half;
        } else {
            instance->pending = false;
        }
    }

    size_t prev_run_high = instance->run_high;
    instance->cells[instance->len++] = level;
    instance->run_high = level ? prev_run_high + 1 : 0;

    // A start bit after at least 12 idle HIGH cells may begin a frame
    if(!level && prev_run_high >= T20_IDLE_CELLS) {
        instance->frame_start = instance->len - 1 - T20_IDLE_CELLS;
        instance->pending = true;
    }

    if(instance->pending && instance->len >= instance->frame_start + T20_FRAME_CELLS) {
        instance->pending = false;
        uint64_t key;
        if(tele_radio_t20_parse_cells(&instance->cells[instance->frame_start], &key)) {
            instance->generic.data = key;
            instance->generic.data_count_bit =
                subghz_protocol_tele_radio_t20_const.min_count_bit_for_found;
            if(instance->base.callback) {
                instance->base.callback(&instance->base, instance->base.context);
            }
        }
    }
}

void subghz_protocol_decoder_tele_radio_t20_feed(void* context, bool level, uint32_t duration) {
    furi_assert(context);
    SubGhzProtocolDecoderTeleRadioT20* instance = context;
    const uint32_t te = subghz_protocol_tele_radio_t20_const.te_short;

    // Round to whole cells, long idle only needs to cover the 12 cell preamble
    uint32_t cells = (duration >= 32 * te) ? 32 : (duration + te / 2) / te;
    if(cells == 0) cells = 1;
    for(uint32_t i = 0; i < cells; i++) {
        subghz_protocol_decoder_tele_radio_t20_feed_cell(instance, level ? 1 : 0);
    }
}

uint8_t subghz_protocol_decoder_tele_radio_t20_get_hash_data(void* context) {
    furi_assert(context);
    SubGhzProtocolDecoderTeleRadioT20* instance = context;
    uint64_t data = instance->generic.data;
    return (uint8_t)(data ^ (data >> 8) ^ (data >> 16) ^ (data >> 24));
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
    return subghz_block_generic_deserialize_check_count_bit(
        &instance->generic,
        flipper_format,
        subghz_protocol_tele_radio_t20_const.min_count_bit_for_found);
}

void subghz_protocol_decoder_tele_radio_t20_get_string(void* context, FuriString* output) {
    furi_assert(context);
    SubGhzProtocolDecoderTeleRadioT20* instance = context;
    furi_string_cat_printf(
        output,
        "%s %dbit\r\n"
        "Key:0x%08lX\r\n"
        "ID:%06lX BTN:%02X\r\n",
        instance->generic.protocol_name,
        instance->generic.data_count_bit,
        (unsigned long)(instance->generic.data & 0xFFFFFFFF),
        (unsigned long)((instance->generic.data >> 8) & 0xFFFFFF),
        (uint8_t)instance->generic.data);
}
