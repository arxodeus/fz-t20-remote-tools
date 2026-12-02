/* Host tests for the firmware protocol in upstream/tele_radio_t20.c.
 * Usage: test_upstream <raw_capture.sub> */
#include "tele_radio_t20.h"

#define FRAME_US (122u * 423u)

static int fails;
static int hits;
static uint64_t last_key;
static char last_text[256];

#define CHECK(cond, ...)                  \
    do {                                  \
        if(!(cond)) {                     \
            printf("FAIL: " __VA_ARGS__); \
            printf("\n");                 \
            fails++;                      \
        }                                 \
    } while(0)

static void rx_callback(SubGhzProtocolDecoderBase* base, void* context) {
    (void)context;
    FuriString text = {""};
    subghz_protocol_decoder_tele_radio_t20_get_string(base, &text);
    snprintf(last_text, sizeof(last_text), "%s", text.s);
    FlipperFormat out = {0};
    subghz_protocol_decoder_tele_radio_t20_serialize(base, &out, NULL);
    last_key = out.data;
    hits++;
}

static SubGhzProtocolDecoderBase* decoder_alloc(void) {
    SubGhzProtocolDecoderBase* decoder = subghz_protocol_decoder_tele_radio_t20_alloc(NULL);
    decoder->callback = rx_callback;
    hits = 0;
    last_key = 0;
    return decoder;
}

/* Send one key through the encoder into the decoder. With merge, runs of equal
 * level are joined as the async TX middleware does on air. Returns airtime. */
static uint32_t round_trip(uint64_t key, bool has_repeat, uint32_t repeat, bool merge) {
    SubGhzProtocolEncoderTeleRadioT20* encoder =
        subghz_protocol_encoder_tele_radio_t20_alloc(NULL);
    SubGhzProtocolDecoderBase* decoder = decoder_alloc();
    FlipperFormat in = {.repeat = repeat, .has_repeat = has_repeat, .data = key, .bits = 32};
    CHECK(subghz_protocol_encoder_tele_radio_t20_deserialize(encoder, &in) == 0, "deserialize");

    uint32_t total = 0, pending = 0;
    bool pending_level = false;
    for(size_t i = 0; i < 100000; i++) {
        LevelDuration run = subghz_protocol_encoder_tele_radio_t20_yield(encoder);
        if(level_duration_is_reset(run)) break;
        bool level = level_duration_get_level(run);
        uint32_t duration = level_duration_get_duration(run);
        total += duration;
        if(!merge) {
            subghz_protocol_decoder_tele_radio_t20_feed(decoder, level, duration);
            continue;
        }
        if(pending && level != pending_level) {
            subghz_protocol_decoder_tele_radio_t20_feed(decoder, pending_level, pending);
            pending = 0;
        }
        pending_level = level;
        pending += duration;
    }
    if(pending) subghz_protocol_decoder_tele_radio_t20_feed(decoder, pending_level, pending);

    subghz_protocol_encoder_tele_radio_t20_free(encoder);
    subghz_protocol_decoder_tele_radio_t20_free(decoder);
    return total;
}

static void test_repeat(void) {
    static const struct {
        bool has_repeat;
        uint32_t repeat;
        int frames;
    } cases[] = {{false, 0, 10}, {true, 0, 0}, {true, 1, 1}, {true, 3, 3}, {true, 200, 200}};
    for(int merge = 0; merge < 2; merge++) {
        for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
            uint32_t airtime = round_trip(0x5A3C9104, cases[i].has_repeat, cases[i].repeat, merge);
            CHECK(
                hits == cases[i].frames && airtime == cases[i].frames * FRAME_US &&
                    (hits == 0 || last_key == 0x5A3C9104),
                "repeat %u merge %d: %d frames, %u us",
                (unsigned)cases[i].repeat,
                merge,
                hits,
                (unsigned)airtime);
        }
    }
    CHECK(
        strcmp(last_text, "TeleRadioT20 32bit\r\nKey:0x5A3C9104\r\nID:5A3C91 BTN:04\r\n") == 0,
        "get_string: %s",
        last_text);
}

static void test_keys(void) {
    for(uint32_t id = 0; id < 0x1000000; id += 0x0F0F1) {
        for(int bit = 0; bit < 8; bit++) {
            uint64_t key = ((uint64_t)id << 8) | (1u << bit);
            round_trip(key, true, 2, true);
            CHECK(hits == 2 && last_key == key, "key %08llX", (unsigned long long)key);
        }
    }
}

static void test_stop(void) {
    SubGhzProtocolEncoderTeleRadioT20* encoder =
        subghz_protocol_encoder_tele_radio_t20_alloc(NULL);
    FlipperFormat in = {.repeat = 200, .has_repeat = true, .data = 0x5A3C9104, .bits = 32};
    subghz_protocol_encoder_tele_radio_t20_deserialize(encoder, &in);
    CHECK(
        !level_duration_is_reset(subghz_protocol_encoder_tele_radio_t20_yield(encoder)), "start");
    subghz_protocol_encoder_tele_radio_t20_stop(encoder);
    CHECK(level_duration_is_reset(subghz_protocol_encoder_tele_radio_t20_yield(encoder)), "stop");
    FlipperFormat bad = {.data = 0x5A3C9104, .bits = 24};
    CHECK(subghz_protocol_encoder_tele_radio_t20_deserialize(encoder, &bad) != 0, "bit count");
    subghz_protocol_encoder_tele_radio_t20_free(encoder);
}

static void test_raw(const char* path) {
    FILE* file = fopen(path, "r");
    CHECK(file, "open %s", path);
    if(!file) return;
    SubGhzProtocolDecoderBase* decoder = decoder_alloc();
    char line[4096];
    while(fgets(line, sizeof(line), file)) {
        if(strncmp(line, "RAW_Data:", 9) != 0) continue;
        char* p = line + 9;
        char* end;
        for(long v = strtol(p, &end, 10); end != p; v = strtol(p, &end, 10)) {
            subghz_protocol_decoder_tele_radio_t20_feed(
                decoder, v > 0, (uint32_t)(v > 0 ? v : -v));
            p = end;
        }
    }
    fclose(file);
    CHECK(hits == 3 && last_key == 0x5A3C9104, "RAW fixture: %d frames", hits);
    subghz_protocol_decoder_tele_radio_t20_free(decoder);
}

int main(int argc, char** argv) {
    if(argc != 2) {
        fprintf(stderr, "Usage: %s <raw_capture.sub>\n", argv[0]);
        return 2;
    }
    test_repeat();
    test_keys();
    test_stop();
    test_raw(argv[1]);
    if(fails) return 1;
    printf("ALL UPSTREAM PROTOCOL TESTS PASSED\n");
    return 0;
}
