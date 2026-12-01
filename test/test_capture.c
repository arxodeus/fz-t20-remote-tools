#define _POSIX_C_SOURCE 200809L

#include "../t20_remote_tools_core.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool decode_raw_line(
    char* cursor,
    T20Decoder* decoder,
    size_t* frames,
    bool* key_mismatch,
    uint64_t expected_key,
    bool expect_key) {
    while(*cursor) {
        while(isspace((unsigned char)*cursor))
            cursor++;
        if(!*cursor) return true;

        char* end;
        errno = 0;
        long duration = strtol(cursor, &end, 10);
        if(end == cursor || (*end && !isspace((unsigned char)*end)) || errno || duration == 0 ||
           duration < -INT32_MAX || duration > INT32_MAX) {
            return false;
        }

        uint32_t magnitude = (uint32_t)(duration < 0 ? -duration : duration);
        uint32_t cells = t20_cells_for_duration(magnitude);
        for(uint32_t i = 0; i < cells; i++) {
            t20_decoder_feed_cell(decoder, duration > 0);
        }
        uint64_t key;
        if(t20_decoder_poll(decoder, &key)) {
            (*frames)++;
            if(expect_key && key != expected_key) *key_mismatch = true;
        }
        cursor = end;
    }
    return true;
}

/* Expected key and frame count for the bundled fixture. */
int main(int argc, char** argv) {
    T20Decoder decoder;
    t20_decoder_init(&decoder);
    size_t frames = 0;
    bool key_mismatch = false;
    uint64_t expected_key = 0;
    size_t expected_frames = 0;
    bool expect_key = false;
    char* line = NULL;
    size_t capacity = 0;
    const char raw_prefix[] = "RAW_Data:";
    const char* error = NULL;

    if(argc > 3) {
        error = "Usage: capture [expected_key_hex [expected_frames]]";
    } else if(argc >= 2) {
        char* end;
        errno = 0;
        expected_key = strtoull(argv[1], &end, 16);
        if(end == argv[1] || *end || errno)
            error = "Invalid expected key";
        else
            expect_key = true;
    }
    if(!error && argc == 3) {
        char* end;
        errno = 0;
        unsigned long long count = strtoull(argv[2], &end, 10);
        if(!isdigit((unsigned char)argv[2][0]) || *end || errno || !count || count > SIZE_MAX)
            error = "Invalid expected frame count";
        else
            expected_frames = (size_t)count;
    }

    if(!error && getline(&line, &capacity, stdin) < 0) {
        error = "Expected a Flipper SubGhz RAW file";
    } else if(!error) {
        line[strcspn(line, "\r\n")] = '\0';
        if(strcmp(line, "Filetype: Flipper SubGhz RAW File") != 0) {
            error = "Expected a Flipper SubGhz RAW file";
        }
    }
    while(!error && getline(&line, &capacity, stdin) >= 0) {
        if(strncmp(line, raw_prefix, sizeof(raw_prefix) - 1) == 0 &&
           !decode_raw_line(
               line + sizeof(raw_prefix) - 1,
               &decoder,
               &frames,
               &key_mismatch,
               expected_key,
               expect_key)) {
            error = "Invalid RAW_Data timing";
        }
    }
    if(!error && ferror(stdin)) error = "Could not read capture";
    if(!error && frames == 0) error = "No valid T20 frames";
    if(!error && expected_frames && frames != expected_frames)
        error = "Decoded frame count does not match the expected count";
    if(!error && key_mismatch) error = "Decoded key does not match the expected ID/button";
    free(line);

    if(error) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    if(expect_key) {
        printf(
            "Valid T20 frames: %zu (ID %06X BTN %02X)\n",
            frames,
            t20_key_id(expected_key),
            t20_key_button(expected_key));
    } else {
        printf("Valid T20 frames: %zu\n", frames);
    }
    return 0;
}
