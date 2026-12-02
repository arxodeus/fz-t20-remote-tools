#pragma once

/* Minimal host stand-ins for the firmware SubGhz types used by upstream/tele_radio_t20.c. */
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#define UNUSED(x)      (void)(x)
#define furi_assert(x) assert(x)
#define FURI_LOG_E(...)
typedef struct {
    uint32_t d;
} LevelDuration; /* bit31 level, 0 = reset */
static inline LevelDuration level_duration_make(bool l, uint32_t d) {
    LevelDuration r = {(l ? 0x80000000u : 0) | d};
    return r;
}
static inline LevelDuration level_duration_reset(void) {
    LevelDuration r = {0};
    return r;
}
static inline bool level_duration_is_reset(LevelDuration l) {
    return l.d == 0;
}
static inline bool level_duration_get_level(LevelDuration l) {
    return l.d >> 31;
}
static inline uint32_t level_duration_get_duration(LevelDuration l) {
    return l.d & 0x7FFFFFFFu;
}
typedef struct {
    char s[256];
} FuriString;
#define furi_string_cat_printf(o, ...) \
    snprintf((o)->s + strlen((o)->s), sizeof((o)->s) - strlen((o)->s), __VA_ARGS__)
typedef struct {
    uint32_t repeat;
    bool has_repeat;
    uint64_t data;
    uint16_t bits;
} FlipperFormat;
static inline bool
    flipper_format_read_uint32(FlipperFormat* f, const char* k, uint32_t* v, uint16_t n) {
    UNUSED(k);
    UNUSED(n);
    if(!f->has_repeat) return false;
    *v = f->repeat;
    return true;
}
typedef int SubGhzEnvironment;
typedef int SubGhzRadioPreset;
typedef enum {
    SubGhzProtocolStatusOk = 0,
    SubGhzProtocolStatusError = -1
} SubGhzProtocolStatus;
typedef enum {
    SubGhzProtocolTypeStatic
} SubGhzProtocolType;
enum {
    SubGhzProtocolFlag_433 = 1,
    SubGhzProtocolFlag_868 = 2,
    SubGhzProtocolFlag_FM = 4,
    SubGhzProtocolFlag_Decodable = 8,
    SubGhzProtocolFlag_Load = 16,
    SubGhzProtocolFlag_Save = 32,
    SubGhzProtocolFlag_Send = 64
};
typedef struct {
    void* (*alloc)(SubGhzEnvironment*);
    void (*free)(void*);
    void (*feed)(void*, bool, uint32_t);
    void (*reset)(void*);
    uint8_t (*get_hash_data)(void*);
    SubGhzProtocolStatus (*serialize)(void*, FlipperFormat*, SubGhzRadioPreset*);
    SubGhzProtocolStatus (*deserialize)(void*, FlipperFormat*);
    void (*get_string)(void*, FuriString*);
} SubGhzProtocolDecoder;
typedef struct {
    void* (*alloc)(SubGhzEnvironment*);
    void (*free)(void*);
    SubGhzProtocolStatus (*deserialize)(void*, FlipperFormat*);
    void (*stop)(void*);
    LevelDuration (*yield)(void*);
} SubGhzProtocolEncoder;
typedef struct {
    const char* name;
    SubGhzProtocolType type;
    uint32_t flag;
    const SubGhzProtocolDecoder* decoder;
    const SubGhzProtocolEncoder* encoder;
} SubGhzProtocol;
typedef struct SubGhzProtocolDecoderBase SubGhzProtocolDecoderBase;
typedef void (*SubGhzProtocolDecoderBaseRxCallback)(SubGhzProtocolDecoderBase*, void*);
struct SubGhzProtocolDecoderBase {
    const SubGhzProtocol* protocol;
    SubGhzProtocolDecoderBaseRxCallback callback;
    void* context;
};
typedef struct {
    const SubGhzProtocol* protocol;
} SubGhzProtocolEncoderBase;
typedef struct {
    uint16_t te_long, te_short, te_delta, min_count_bit_for_found;
} SubGhzBlockConst;
typedef struct {
    bool is_running;
    size_t repeat;
    size_t front;
    size_t size_upload;
    LevelDuration* upload;
} SubGhzProtocolBlockEncoder;
typedef struct {
    const char* protocol_name;
    uint64_t data;
    uint16_t data_count_bit;
} SubGhzBlockGeneric;
static inline SubGhzProtocolStatus
    subghz_block_generic_serialize(SubGhzBlockGeneric* g, FlipperFormat* f, SubGhzRadioPreset* p) {
    UNUSED(p);
    f->data = g->data;
    f->bits = g->data_count_bit;
    return 0;
}
static inline SubGhzProtocolStatus subghz_block_generic_deserialize_check_count_bit(
    SubGhzBlockGeneric* g,
    FlipperFormat* f,
    uint16_t bits) {
    if(f->bits != bits) return SubGhzProtocolStatusError;
    g->data = f->data;
    g->data_count_bit = f->bits;
    return 0;
}
