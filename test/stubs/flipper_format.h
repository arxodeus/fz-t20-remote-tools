#pragma once

#include <storage/storage.h>

typedef File FlipperFormat;
FlipperFormat* flipper_format_file_alloc(Storage* storage);
void flipper_format_free(FlipperFormat* file);
bool flipper_format_file_open_existing(FlipperFormat* file, const char* path);
bool flipper_format_file_open_new(FlipperFormat* file, const char* path);
bool flipper_format_file_open_always(FlipperFormat* file, const char* path);
bool flipper_format_file_close(FlipperFormat* file);
bool flipper_format_rewind(FlipperFormat* file);
bool flipper_format_read_header(FlipperFormat* file, FuriString* type, uint32_t* version);
bool flipper_format_read_string(FlipperFormat* file, const char* key, FuriString* value);
bool flipper_format_read_uint32(
    FlipperFormat* file,
    const char* key,
    uint32_t* value,
    uint16_t count);
bool flipper_format_read_hex(FlipperFormat* file, const char* key, uint8_t* value, uint16_t count);
bool flipper_format_write_header_cstr(FlipperFormat* file, const char* type, uint32_t version);
bool flipper_format_write_string_cstr(FlipperFormat* file, const char* key, const char* value);
bool flipper_format_write_uint32(
    FlipperFormat* file,
    const char* key,
    const uint32_t* value,
    uint16_t count);
bool flipper_format_write_hex(
    FlipperFormat* file,
    const char* key,
    const uint8_t* value,
    uint16_t count);
