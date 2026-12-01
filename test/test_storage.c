#define _POSIX_C_SOURCE 200809L

#include "../t20_remote_tools_core.h"
#include "../t20_remote_tools_storage.h"

#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <flipper_format.h>
#include <inttypes.h>
#include <storage/storage.h>
#include <string.h>
#include <sys/stat.h>
#include <toolbox/path.h>
#include <unistd.h>

#define APP_DIR  "apps_data/t20_remote_tools"
#define KEY_NAME "T20_5A3C91_B01_869.sub"

struct FuriString {
    char text[128];
};

struct Storage {
    int unused;
};

struct File {
    FILE* stream;
    DIR* directory;
};

static Storage storage;
static bool fail_next_format_write;
static bool fail_next_sync;

FuriString* furi_string_alloc(void) {
    return calloc(1, sizeof(FuriString));
}

void furi_string_free(FuriString* string) {
    free(string);
}

const char* furi_string_get_cstr(const FuriString* string) {
    return string->text;
}

bool furi_string_equal(const FuriString* string, const char* value) {
    return strcmp(string->text, value) == 0;
}

void* furi_record_open(const char* record) {
    assert(strcmp(record, RECORD_STORAGE) == 0);
    return &storage;
}

void furi_record_close(const char* record) {
    assert(strcmp(record, RECORD_STORAGE) == 0);
}

/* Model the application's /data alias inside the test's temporary SD card. */
static void resolve(const char* path, char* resolved, size_t size) {
    assert(strncmp(path, "/data/", 6) == 0);
    int length = snprintf(resolved, size, APP_DIR "/%s", path + 6);
    assert(length >= 0 && (size_t)length < size);
}

static bool mkdir_if_needed(const char* path) {
    if(mkdir(path, 0700) == 0) return true;
    struct stat info;
    return errno == EEXIST && stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}

static bool ensure_app_dir(void) {
    return mkdir_if_needed("apps_data") && mkdir_if_needed(APP_DIR);
}

File* storage_file_alloc(Storage* instance) {
    assert(instance == &storage);
    return calloc(1, sizeof(File));
}

void storage_file_free(File* file) {
    assert(!file->stream && !file->directory);
    free(file);
}

bool storage_file_open(File* file, const char* path, FS_AccessMode access, FS_OpenMode mode) {
    char resolved[256];
    resolve(path, resolved, sizeof(resolved));
    if(access == FSAM_WRITE && !ensure_app_dir()) return false;
    const char* flags = "rb";
    if(mode == FSOM_CREATE_NEW) flags = "wbx";
    if(mode == FSOM_CREATE_ALWAYS) flags = "wb";
    file->stream = fopen(resolved, flags);
    return file->stream != NULL;
}

bool storage_file_close(File* file) {
    if(!file->stream) return true;
    int result = fclose(file->stream);
    file->stream = NULL;
    return result == 0;
}

uint64_t storage_file_size(File* file) {
    struct stat info;
    assert(fstat(fileno(file->stream), &info) == 0);
    return (uint64_t)info.st_size;
}

FS_Error storage_file_get_error(File* file) {
    return ferror(file->stream) ? FSE_INTERNAL : FSE_OK;
}

bool storage_file_copy_to_file(File* source, File* target, size_t size) {
    unsigned char bytes[512];
    while(size) {
        size_t chunk = size < sizeof(bytes) ? size : sizeof(bytes);
        if(fread(bytes, 1, chunk, source->stream) != chunk ||
           fwrite(bytes, 1, chunk, target->stream) != chunk) {
            return false;
        }
        size -= chunk;
    }
    return true;
}

bool storage_file_sync(File* file) {
    if(fail_next_sync) {
        fail_next_sync = false;
        return false;
    }
    return fflush(file->stream) == 0;
}

bool storage_file_exists(Storage* instance, const char* path) {
    assert(instance == &storage);
    char resolved[256];
    resolve(path, resolved, sizeof(resolved));
    struct stat info;
    return stat(resolved, &info) == 0 && S_ISREG(info.st_mode);
}

bool storage_simply_mkdir(Storage* instance, const char* path) {
    assert(instance == &storage);
    char resolved[256];
    resolve(path, resolved, sizeof(resolved));
    return ensure_app_dir() && mkdir_if_needed(resolved);
}

bool storage_simply_remove(Storage* instance, const char* path) {
    assert(instance == &storage);
    char resolved[256];
    resolve(path, resolved, sizeof(resolved));
    return remove(resolved) == 0 || errno == ENOENT;
}

FS_Error storage_common_remove(Storage* instance, const char* path) {
    return storage_simply_remove(instance, path) ? FSE_OK : FSE_INTERNAL;
}

bool storage_dir_open(File* file, const char* path) {
    char resolved[256];
    resolve(path, resolved, sizeof(resolved));
    file->directory = opendir(resolved);
    return file->directory != NULL;
}

bool storage_dir_read(File* file, FileInfo* info, char* name, size_t size) {
    struct dirent* entry = readdir(file->directory);
    if(!entry) return false;
    struct stat st;
    assert(fstatat(dirfd(file->directory), entry->d_name, &st, 0) == 0);
    info->directory = S_ISDIR(st.st_mode);
    snprintf(name, size, "%s", entry->d_name);
    return true;
}

bool storage_dir_close(File* file) {
    if(!file->directory) return true;
    int result = closedir(file->directory);
    file->directory = NULL;
    return result == 0;
}

bool file_info_is_dir(const FileInfo* info) {
    return info->directory;
}

void path_extract_filename_no_ext(const char* path, FuriString* stem) {
    const char* name = strrchr(path, '/') + 1;
    const char* extension = strrchr(name, '.');
    snprintf(stem->text, sizeof(stem->text), "%.*s", (int)(extension - name), name);
}

void storage_get_next_filename(
    Storage* instance,
    const char* directory,
    const char* stem,
    const char* extension,
    FuriString* name,
    uint8_t max_len) {
    char path[256];
    snprintf(name->text, sizeof(name->text), "%s", stem);
    for(unsigned int suffix = 1;; suffix++) {
        assert(strlen(name->text) <= max_len);
        snprintf(path, sizeof(path), "%s/%s%s", directory, name->text, extension);
        if(!storage_file_exists(instance, path)) return;
        snprintf(name->text, sizeof(name->text), "%s%u", stem, suffix);
    }
}

FlipperFormat* flipper_format_file_alloc(Storage* instance) {
    return storage_file_alloc(instance);
}

void flipper_format_free(FlipperFormat* file) {
    storage_file_free(file);
}

bool flipper_format_file_open_existing(FlipperFormat* file, const char* path) {
    return storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING);
}

bool flipper_format_file_open_new(FlipperFormat* file, const char* path) {
    return storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_NEW);
}

bool flipper_format_file_open_always(FlipperFormat* file, const char* path) {
    return storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS);
}

bool flipper_format_file_close(FlipperFormat* file) {
    return storage_file_close(file);
}

bool flipper_format_rewind(FlipperFormat* file) {
    return fseek(file->stream, 0, SEEK_SET) == 0;
}

bool flipper_format_read_string(FlipperFormat* file, const char* key, FuriString* value) {
    char line[256];
    size_t key_length = strlen(key);
    while(fgets(line, sizeof(line), file->stream)) {
        if(strncmp(line, key, key_length) != 0 || strncmp(line + key_length, ": ", 2) != 0) {
            continue;
        }
        const char* start = line + key_length + 2;
        snprintf(value->text, sizeof(value->text), "%.*s", (int)strcspn(start, "\r\n"), start);
        return true;
    }
    return false;
}

bool flipper_format_read_uint32(
    FlipperFormat* file,
    const char* key,
    uint32_t* value,
    uint16_t count) {
    assert(count == 1);
    FuriString field;
    if(!flipper_format_read_string(file, key, &field)) return false;
    char* end;
    unsigned long number = strtoul(field.text, &end, 10);
    if(end == field.text || *end || number > UINT32_MAX) return false;
    *value = (uint32_t)number;
    return true;
}

bool flipper_format_read_header(FlipperFormat* file, FuriString* type, uint32_t* version) {
    return flipper_format_read_string(file, "Filetype", type) &&
           flipper_format_read_uint32(file, "Version", version, 1);
}

bool flipper_format_read_hex(FlipperFormat* file, const char* key, uint8_t* value, uint16_t count) {
    FuriString field;
    if(!flipper_format_read_string(file, key, &field)) return false;
    const char* pos = field.text;
    for(uint16_t i = 0; i < count; i++) {
        int used;
        if(sscanf(pos, "%2hhx%n", &value[i], &used) != 1) return false;
        pos += used;
    }
    return *pos == '\0';
}

bool flipper_format_write_string_cstr(FlipperFormat* file, const char* key, const char* value) {
    if(fail_next_format_write && strcmp(key, "Preset") == 0) {
        fail_next_format_write = false;
        return false;
    }
    return fprintf(file->stream, "%s: %s\n", key, value) > 0;
}

bool flipper_format_write_uint32(
    FlipperFormat* file,
    const char* key,
    const uint32_t* value,
    uint16_t count) {
    assert(count == 1);
    return fprintf(file->stream, "%s: %" PRIu32 "\n", key, *value) > 0;
}

bool flipper_format_write_header_cstr(FlipperFormat* file, const char* type, uint32_t version) {
    return flipper_format_write_string_cstr(file, "Filetype", type) &&
           flipper_format_write_uint32(file, "Version", &version, 1);
}

bool flipper_format_write_hex(
    FlipperFormat* file,
    const char* key,
    const uint8_t* value,
    uint16_t count) {
    if(fprintf(file->stream, "%s:", key) < 0) return false;
    for(uint16_t i = 0; i < count; i++) {
        if(fprintf(file->stream, " %02X", (unsigned int)value[i]) < 0) return false;
    }
    return fputc('\n', file->stream) != EOF;
}

static size_t read_file(const char* path, char* contents, size_t size) {
    FILE* file = fopen(path, "rb");
    assert(file);
    size_t length = fread(contents, 1, size - 1, file);
    assert(feof(file) && !ferror(file));
    contents[length] = '\0';
    assert(fclose(file) == 0);
    return length;
}

static void test_settings(void) {
    uint32_t band = T20_FREQUENCY_869_85_HZ;
    uint32_t repeats = 1;
    tele_radio_remote_storage_load_settings(&band, &repeats);
    assert(band == T20_FREQUENCY_869_85_HZ && repeats == 1);
    assert(tele_radio_remote_storage_save_settings(T20_FREQUENCY_433_92_HZ, 10));
    assert(access(APP_DIR "/settings.cfg", F_OK) == 0);
    tele_radio_remote_storage_load_settings(&band, &repeats);
    assert(band == T20_FREQUENCY_433_92_HZ && repeats == 10);

    FILE* file = fopen(APP_DIR "/settings.cfg", "w");
    assert(file);
    assert(
        fputs("Filetype: Flipper T20 Remote Tools Settings\nVersion: 1\nRepeats: 5\n", file) >= 0);
    assert(fclose(file) == 0);
    band = T20_FREQUENCY_869_85_HZ;
    tele_radio_remote_storage_load_settings(&band, &repeats);
    assert(band == T20_FREQUENCY_869_85_HZ && repeats == 5);
}

static void test_keys_and_exports(void) {
    uint64_t key = t20_make_key(0x5A3C91, 0x01);
    uint32_t band = T20_FREQUENCY_869_85_HZ;
    const char* key_path = APP_DIR "/keys/" KEY_NAME;
    const char* backup = APP_DIR "/keys/" KEY_NAME ".bak";
    char original[512], contents[512], first[112], second[112], resolved[256];
    assert(tele_radio_remote_storage_save_key(key, band, false) == T20SaveOk);
    assert(tele_radio_remote_storage_validate_key(key, band));
    read_file(key_path, original, sizeof(original));
    assert(strstr(original, "Preset: FuriHalSubGhzPreset2FSKDev12KAsync\n"));

    uint32_t* ids;
    assert(tele_radio_remote_storage_list_ids(4, &ids) == 1 && ids[0] == 0x5A3C91);
    free(ids);
    T20KeyEntry* entries;
    assert(tele_radio_remote_storage_list_keys(0x5A3C91, &entries) == 1);
    assert(entries[0].button == 1 && entries[0].freq_hz == band);
    free(entries);

    tele_radio_remote_storage_format_backup_location(key, band, contents, sizeof(contents));
    assert(strcmp(contents, "apps_data/\nt20_remote_tools/keys/\n" KEY_NAME ".bak") == 0);

    FILE* backup_file = fopen(backup, "wb");
    assert(backup_file);
    assert(fputs(original, backup_file) >= 0);
    assert(fclose(backup_file) == 0);
    assert(tele_radio_remote_storage_save_key(key, band, true) == T20SaveBackupExists);
    assert(tele_radio_remote_storage_remove_backup(key, band));

    fail_next_format_write = true;
    assert(tele_radio_remote_storage_save_key(key, band, true) == T20SaveFailed);
    assert(!fail_next_format_write);
    read_file(key_path, contents, sizeof(contents));
    assert(strcmp(contents, original) == 0);
    assert(access(backup, F_OK) != 0);

    fail_next_sync = true;
    assert(!tele_radio_remote_storage_export_key(key, band, first, sizeof(first)));
    assert(!fail_next_sync);
    assert(access(APP_DIR "/exports/" KEY_NAME, F_OK) != 0);
    assert(tele_radio_remote_storage_export_key(key, band, first, sizeof(first)));
    assert(tele_radio_remote_storage_export_key(key, band, second, sizeof(second)));
    assert(strcmp(first, "/data/exports/" KEY_NAME) == 0 && strcmp(first, second) != 0);
    resolve(first, resolved, sizeof(resolved));
    read_file(resolved, contents, sizeof(contents));
    assert(strcmp(contents, original) == 0);
    resolve(second, resolved, sizeof(resolved));
    read_file(resolved, contents, sizeof(contents));
    assert(strcmp(contents, original) == 0);

    assert(tele_radio_remote_storage_delete_key(key, band));
    assert(!tele_radio_remote_storage_key_exists(key, band));
    assert(!tele_radio_remote_storage_export_key(key, band, first, sizeof(first)));
}

/* Test if tele_radio_t20_sample.sub is byte-identical to what the export 
 * path produces for the same key. */
static void test_export_matches_native_fixture(const char* repo_root) {
    uint64_t key = t20_make_key(0x5A3C91, 0x04);
    uint32_t band = T20_FREQUENCY_869_85_HZ;
    char out[112], resolved[256], exported[512], fixture[512], fixture_path[512];
    assert(tele_radio_remote_storage_save_key(key, band, false) == T20SaveOk);
    assert(tele_radio_remote_storage_export_key(key, band, out, sizeof(out)));
    resolve(out, resolved, sizeof(resolved));
    size_t exported_length = read_file(resolved, exported, sizeof(exported));
    snprintf(
        fixture_path,
        sizeof(fixture_path),
        "%s/upstream/fixtures/tele_radio_t20_sample.sub",
        repo_root);
    size_t fixture_length = read_file(fixture_path, fixture, sizeof(fixture));
    assert(exported_length == fixture_length);
    assert(memcmp(exported, fixture, exported_length) == 0);
    assert(tele_radio_remote_storage_delete_key(key, band));
}

int main(int argc, char** argv) {
    assert(argc == 3 && chdir(argv[1]) == 0);
    test_settings();
    test_keys_and_exports();
    test_export_matches_native_fixture(argv[2]);
    puts("ALL STORAGE TESTS PASSED");
    return 0;
}
