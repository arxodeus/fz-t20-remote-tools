#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_TELE_RADIO_T20_NAME "TeleRadioT20"

typedef struct SubGhzProtocolDecoderTeleRadioT20 SubGhzProtocolDecoderTeleRadioT20;
typedef struct SubGhzProtocolEncoderTeleRadioT20 SubGhzProtocolEncoderTeleRadioT20;

extern const SubGhzProtocolDecoder subghz_protocol_tele_radio_t20_decoder;
extern const SubGhzProtocolEncoder subghz_protocol_tele_radio_t20_encoder;
extern const SubGhzProtocol subghz_protocol_tele_radio_t20;

void* subghz_protocol_encoder_tele_radio_t20_alloc(SubGhzEnvironment* environment);
void subghz_protocol_encoder_tele_radio_t20_free(void* context);
SubGhzProtocolStatus subghz_protocol_encoder_tele_radio_t20_deserialize(
    void* context,
    FlipperFormat* flipper_format);
void subghz_protocol_encoder_tele_radio_t20_stop(void* context);
LevelDuration subghz_protocol_encoder_tele_radio_t20_yield(void* context);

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
