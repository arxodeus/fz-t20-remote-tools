#pragma once

#include "tele_radio_t20_decoder.h"

typedef struct SubGhzProtocolEncoderTeleRadioT20 SubGhzProtocolEncoderTeleRadioT20;

extern const SubGhzProtocolEncoder subghz_protocol_tele_radio_t20_encoder;

void* subghz_protocol_encoder_tele_radio_t20_alloc(SubGhzEnvironment* environment);
void subghz_protocol_encoder_tele_radio_t20_free(void* context);
SubGhzProtocolStatus subghz_protocol_encoder_tele_radio_t20_deserialize(
    void* context,
    FlipperFormat* flipper_format);
void subghz_protocol_encoder_tele_radio_t20_stop(void* context);
LevelDuration subghz_protocol_encoder_tele_radio_t20_yield(void* context);
