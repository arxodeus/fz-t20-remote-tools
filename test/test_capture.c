#define _POSIX_C_SOURCE 200809L

#include "../t20_remote_tools_core.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool decode_raw_line(char* cursor, T20Decoder* decoder, size_t* frames) {
    while(*cursor) {
        while(isspace((unsigned char)*cursor)) cursor++;
        if(!*cursor) return true;

        char* end;
        errno = 0;
        long duration = strtol(cursor, &end, 10);
        if(end == cursor || (*end && !isspace((unsigned char)*end)) || errno ||
           duration == 0 || duration < -INT32_MAX || duration > INT32_MAX) {
            return false;
        }

        uint32_t magnitude = (uint32_t)(duration < 0 ? -duration : duration);
        uint32_t cells = t20_cells_for_duration(magnitude);
        for(uint32_t i = 0; i < cells; i++) {
            t20_decoder_feed_cell(decoder, duration > 0);
        }
        if(t20_decoder_poll(decoder, NULL)) (*frames)++;
        cursor = end;
    }
    return true;
}

int main(void) {
    T20Decoder decoder;
    t20_decoder_init(&decoder);
    size_t frames = 0;
    char* line = NULL;
    size_t capacity = 0;
    const char raw_prefix[] = "RAW_Data:";
    const char* error = NULL;

    if(getline(&line, &capacity, stdin) < 0) {
        error = "Expected a Flipper SubGhz RAW file";
    } else {
        line[strcspn(line, "\r\n")] = '\0';
        if(strcmp(line, "Filetype: Flipper SubGhz RAW File") != 0) {
            error = "Expected a Flipper SubGhz RAW file";
        }
    }
    while(!error && getline(&line, &capacity, stdin) >= 0) {
        if(strncmp(line, raw_prefix, sizeof(raw_prefix) - 1) == 0 &&
           !decode_raw_line(line + sizeof(raw_prefix) - 1, &decoder, &frames)) {
            error = "Invalid RAW_Data timing";
        }
    }
    if(!error && ferror(stdin)) error = "Could not read capture";
    if(!error && frames == 0) error = "No valid T20 frames";
    free(line);

    if(error) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    printf("Valid T20 frames: %zu\n", frames);
    return 0;
}
