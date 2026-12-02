#pragma once

#include "base.h"

#define SUBGHZ_PROTOCOL_TELE_RADIO_T20_NAME "TeleRadioT20"

typedef struct SubGhzProtocolDecoderTeleRadioT20 SubGhzProtocolDecoderTeleRadioT20;
typedef struct SubGhzProtocolEncoderTeleRadioT20 SubGhzProtocolEncoderTeleRadioT20;

extern const SubGhzProtocolDecoder subghz_protocol_tele_radio_t20_decoder;
extern const SubGhzProtocolEncoder subghz_protocol_tele_radio_t20_encoder;
extern const SubGhzProtocol subghz_protocol_tele_radio_t20;

/**
 * Allocate SubGhzProtocolEncoderTeleRadioT20.
 * @param environment Pointer to a SubGhzEnvironment instance
 * @return SubGhzProtocolEncoderTeleRadioT20* pointer to a SubGhzProtocolEncoderTeleRadioT20 instance
 */
void* subghz_protocol_encoder_tele_radio_t20_alloc(SubGhzEnvironment* environment);

/**
 * Free SubGhzProtocolEncoderTeleRadioT20.
 * @param context Pointer to a SubGhzProtocolEncoderTeleRadioT20 instance
 */
void subghz_protocol_encoder_tele_radio_t20_free(void* context);

/**
 * Deserialize and generating an upload to send.
 * @param context Pointer to a SubGhzProtocolEncoderTeleRadioT20 instance
 * @param flipper_format Pointer to a FlipperFormat instance
 * @return status
 */
SubGhzProtocolStatus subghz_protocol_encoder_tele_radio_t20_deserialize(
    void* context,
    FlipperFormat* flipper_format);

/**
 * Forced transmission stop.
 * @param context Pointer to a SubGhzProtocolEncoderTeleRadioT20 instance
 */
void subghz_protocol_encoder_tele_radio_t20_stop(void* context);

/**
 * Getting the level and duration of the upload to be loaded into DMA.
 * @param context Pointer to a SubGhzProtocolEncoderTeleRadioT20 instance
 * @return LevelDuration
 */
LevelDuration subghz_protocol_encoder_tele_radio_t20_yield(void* context);

/**
 * Allocate SubGhzProtocolDecoderTeleRadioT20.
 * @param environment Pointer to a SubGhzEnvironment instance
 * @return SubGhzProtocolDecoderTeleRadioT20* pointer to a SubGhzProtocolDecoderTeleRadioT20 instance
 */
void* subghz_protocol_decoder_tele_radio_t20_alloc(SubGhzEnvironment* environment);

/**
 * Free SubGhzProtocolDecoderTeleRadioT20.
 * @param context Pointer to a SubGhzProtocolDecoderTeleRadioT20 instance
 */
void subghz_protocol_decoder_tele_radio_t20_free(void* context);

/**
 * Reset decoder SubGhzProtocolDecoderTeleRadioT20.
 * @param context Pointer to a SubGhzProtocolDecoderTeleRadioT20 instance
 */
void subghz_protocol_decoder_tele_radio_t20_reset(void* context);

/**
 * Parse a raw sequence of levels and durations received from the air.
 * @param context Pointer to a SubGhzProtocolDecoderTeleRadioT20 instance
 * @param level Signal level true-high false-low
 * @param duration Duration of this level in, us
 */
void subghz_protocol_decoder_tele_radio_t20_feed(void* context, bool level, uint32_t duration);

/**
 * Getting the hash sum of the last randomly received parcel.
 * @param context Pointer to a SubGhzProtocolDecoderTeleRadioT20 instance
 * @return hash Hash sum
 */
uint8_t subghz_protocol_decoder_tele_radio_t20_get_hash_data(void* context);

/**
 * Serialize data SubGhzProtocolDecoderTeleRadioT20.
 * @param context Pointer to a SubGhzProtocolDecoderTeleRadioT20 instance
 * @param flipper_format Pointer to a FlipperFormat instance
 * @param preset The modulation on which the signal was received, SubGhzRadioPreset
 * @return status
 */
SubGhzProtocolStatus subghz_protocol_decoder_tele_radio_t20_serialize(
    void* context,
    FlipperFormat* flipper_format,
    SubGhzRadioPreset* preset);

/**
 * Deserialize data SubGhzProtocolDecoderTeleRadioT20.
 * @param context Pointer to a SubGhzProtocolDecoderTeleRadioT20 instance
 * @param flipper_format Pointer to a FlipperFormat instance
 * @return status
 */
SubGhzProtocolStatus subghz_protocol_decoder_tele_radio_t20_deserialize(
    void* context,
    FlipperFormat* flipper_format);

/**
 * Getting a textual representation of the received data.
 * @param context Pointer to a SubGhzProtocolDecoderTeleRadioT20 instance
 * @param output Resulting text
 */
void subghz_protocol_decoder_tele_radio_t20_get_string(void* context, FuriString* output);
