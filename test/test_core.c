#include "../t20_remote_tools_core.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond)                                                \
    do {                                                           \
        if(!(cond)) {                                              \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                            \
        }                                                          \
    } while(0)

static size_t bits_from_str(const char* s, uint8_t* out) {
    size_t n = strlen(s);
    for(size_t i = 0; i < n; i++)
        out[i] = (uint8_t)(s[i] == '1');
    return n;
}

/* 122-cell frames for ID 0x5A3C91 */
static const char* CAP_BTN1 =
    "11111111111101111111110111111111001011010100011110010100010011000000000100000000010100000001000000000101000001010101011001";
static const char* CAP_BTN2 =
    "11111111111101111111110111111111001011010100011110010100010011000000000100000000010010000001000000000101101011010101110101";
static const char* CAP_BTN3 =
    "11111111111101111111110111111111001011010100011110010100010011000000000100000000010001000001000000000101111110010101100011";

int main(void) {
    /* CRC check value */
    CHECK(t20_crc16_kermit((const uint8_t*)"123456789", 9) == 0x2189);

    /* key packing */
    uint64_t k1 = t20_make_key(0x5A3C91, 0x01);
    CHECK(t20_key_id(k1) == 0x5A3C91 && t20_key_button(k1) == 0x01);

    /* encoder reproduces the reference frames bit-exactly */
    uint8_t cells[T20_FRAME_CELLS];
    uint8_t cap[T20_FRAME_CELLS];
    const char* caps[3] = {CAP_BTN1, CAP_BTN2, CAP_BTN3};
    uint8_t btns[3] = {0x01, 0x02, 0x04};
    for(int t = 0; t < 3; t++) {
        size_t n = t20_build_frame_cells(t20_make_key(0x5A3C91, btns[t]), cells);
        CHECK(n == T20_FRAME_CELLS);
        size_t m = bits_from_str(caps[t], cap);
        CHECK(m == T20_FRAME_CELLS);
        CHECK(memcmp(cells, cap, T20_FRAME_CELLS) == 0);
        /* parser accepts the same frame */
        uint64_t key = 0;
        CHECK(t20_parse_frame_cells(cap, &key));
        CHECK(key == t20_make_key(0x5A3C91, btns[t]));
    }

    /* parser rejects a corrupted frame */
    uint8_t bad[T20_FRAME_CELLS];
    bits_from_str(CAP_BTN1, bad);
    bad[40] ^= 1;
    CHECK(!t20_parse_frame_cells(bad, NULL));

    /* feed frame prefixed with one extra HIGH and trailed by the next frame's idle run */
    T20Decoder d;
    uint8_t c_stream[T20_FRAME_CELLS];
    t20_decoder_init(&d);
    uint8_t stream[T20_FRAME_CELLS * 2 + 16];
    size_t sn = 0;
    stream[sn++] = 1;
    bits_from_str(CAP_BTN1, stream + sn);
    sn += T20_FRAME_CELLS;
    memset(stream + sn, 1, 14);
    sn += 14;
    for(size_t i = 0; i < sn; i++)
        t20_decoder_feed_cell(&d, stream[i]);
    uint64_t key = 0;
    CHECK(t20_decoder_poll(&d, &key));
    CHECK(key == t20_make_key(0x5A3C91, 0x01));
    CHECK(!t20_decoder_poll(&d, &key));

    /* first frame of a burst after silence */
    t20_decoder_init(&d);
    for(int i = 0; i < 20; i++)
        t20_decoder_feed_cell(&d, 0);
    bits_from_str(CAP_BTN2, cap);
    for(size_t i = 0; i < T20_FRAME_CELLS; i++)
        t20_decoder_feed_cell(&d, cap[i]);
    t20_decoder_feed_cell(&d, 1);
    CHECK(t20_decoder_poll(&d, &key));
    CHECK(key == t20_make_key(0x5A3C91, 0x02));

    /* decoder survives many back-to-back frames across buffer shifts */
    t20_decoder_init(&d);
    int decoded = 0;
    for(int f = 0; f < 20; f++) {
        t20_build_frame_cells(t20_make_key(0x112233, 0x04), c_stream);
        for(size_t i = 0; i < T20_FRAME_CELLS; i++)
            t20_decoder_feed_cell(&d, c_stream[i]);
        if(t20_decoder_poll(&d, &key) && key == t20_make_key(0x112233, 0x04)) decoded++;
    }
    CHECK(decoded == 20);

    /* synthetic ID 11 22 33, buttons 1/2/3 -> CRC 77EF/5D87/0957 */
    uint8_t c[T20_FRAME_CELLS];
    uint16_t expect_crc[3] = {0x77EF, 0x5D87, 0x0957};
    for(int t = 0; t < 3; t++) {
        t20_build_frame_cells(t20_make_key(0x112233, btns[t]), c);
        uint64_t key = 0;
        CHECK(t20_parse_frame_cells(c, &key));
        CHECK(key == t20_make_key(0x112233, btns[t]));
        /* CRC bytes on the wire are big-endian
         * byte 9 (CRC_HI) data at cells 103..110, byte 10 (CRC_LO) at 113..120 */
        uint8_t crc_hi = 0, crc_lo = 0;
        for(int i = 0; i < 8; i++) {
            crc_hi |= (uint8_t)(c[103 + i] << i);
            crc_lo |= (uint8_t)(c[113 + i] << i);
        }
        CHECK(((uint16_t)((crc_hi << 8) | crc_lo)) == expect_crc[t]);
    }

    /* key filename format round-trip */
    {
        char name[64];
        uint32_t id = 0, freq = 0;
        uint8_t btn = 0;
        t20_make_key_filename(name, sizeof(name), 0x5A3C91, 0x04, T20_FREQUENCY_869_85_HZ);
        CHECK(strcmp(name, "T20_5A3C91_B04_869.sub") == 0);
        CHECK(t20_parse_key_filename(name, &id, &btn, &freq));
        CHECK(id == 0x5A3C91 && btn == 0x04 && freq == T20_FREQUENCY_869_85_HZ);
        t20_make_key_filename(name, sizeof(name), 0x5A3C91, 0x04, T20_FREQUENCY_433_92_HZ);
        CHECK(strcmp(name, "T20_5A3C91_B04_433.sub") == 0);
        CHECK(t20_parse_key_filename(name, &id, &btn, &freq));
        CHECK(id == 0x5A3C91 && btn == 0x04 && freq == T20_FREQUENCY_433_92_HZ);
        CHECK(!t20_parse_key_filename("T20_5A3C91_B04_915.sub", &id, &btn, &freq));
        CHECK(t20_parse_key_filename("T20_5A3C91_B04_433.sub", &id, &btn, NULL));
        CHECK(!t20_parse_key_filename("T20_5A3C91_B04.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_5A3C91_B04_.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_5A3C91_B04_x.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_5A3C91_B04_433.txt", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_5A3C91_B04_1000.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_5A3C91_B04_0433.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_5A3C91_B04_0869.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_5A3C91_B04_900.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_5A3C91_B04.txt", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_1_B04.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_000001_B4.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_-00001_B04.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_ 00001_B04.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename("T20_0x0001_B04.sub", &id, &btn, &freq));
        CHECK(t20_parse_key_filename("T20_abcdef_B0a_869.sub", &id, &btn, &freq));
        CHECK(id == 0xabcdef && btn == 0x0a && freq == T20_FREQUENCY_869_85_HZ);
        CHECK(!t20_parse_key_filename("foo.sub", &id, &btn, &freq));
        CHECK(!t20_parse_key_filename(NULL, &id, &btn, &freq));
    }

    /* manual-entry text parsing */
    {
        uint32_t id = 0;
        uint8_t btn = 0;
        CHECK(t20_parse_id_text("5A3C91", &id) && id == 0x5A3C91);
        CHECK(t20_parse_id_text("abcdef", &id) && id == 0xabcdef);
        CHECK(t20_parse_id_text("000000", &id) && id == 0x000000);
        CHECK(t20_parse_id_text("FFFFFF", &id) && id == 0xFFFFFF);
        CHECK(!t20_parse_id_text("5A3C9", &id));
        CHECK(!t20_parse_id_text("5A3C911", &id));
        CHECK(!t20_parse_id_text("5A3C9G", &id));
        CHECK(!t20_parse_id_text("5a3c9 ", &id));
        CHECK(!t20_parse_id_text("", &id));
        CHECK(!t20_parse_id_text(NULL, &id));
        CHECK(!t20_parse_id_text("5A3C91", NULL));
        CHECK(t20_parse_button_text("01", &btn) && btn == 0x01);
        CHECK(t20_parse_button_text("FF", &btn) && btn == 0xFF);
        CHECK(t20_parse_button_text("0a", &btn) && btn == 0x0A);
        CHECK(t20_parse_button_text("00", &btn) && btn == 0x00);
        CHECK(!t20_parse_button_text("1", &btn));
        CHECK(!t20_parse_button_text("011", &btn));
        CHECK(!t20_parse_button_text("GG", &btn));
        CHECK(!t20_parse_button_text("", &btn));
        CHECK(!t20_parse_button_text(NULL, &btn));
        CHECK(!t20_parse_button_text("01", NULL));
        uint64_t mk = t20_make_key(id, btn);
        uint8_t mc[T20_FRAME_CELLS];
        t20_build_frame_cells(mk, mc);
        uint64_t parsed = 0;
        CHECK(t20_parse_frame_cells(mc, &parsed) && parsed == mk);
    }

    if(failures == 0) printf("ALL TESTS PASSED\n");
    return failures ? 1 : 0;
}
