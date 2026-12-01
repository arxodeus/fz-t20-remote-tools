#pragma once

#include <furi.h>

#define APP_DATA_PATH(path) "/data/" path
#define RECORD_STORAGE      "storage"

typedef struct Storage Storage;
typedef struct File File;
typedef struct {
    bool directory;
} FileInfo;
typedef enum {
    FSAM_READ,
    FSAM_WRITE
} FS_AccessMode;
typedef enum {
    FSOM_OPEN_EXISTING,
    FSOM_CREATE_NEW,
    FSOM_CREATE_ALWAYS
} FS_OpenMode;
typedef enum {
    FSE_OK,
    FSE_INTERNAL
} FS_Error;

File* storage_file_alloc(Storage* storage);
void storage_file_free(File* file);
bool storage_file_open(File* file, const char* path, FS_AccessMode access, FS_OpenMode mode);
bool storage_file_close(File* file);
uint64_t storage_file_size(File* file);
FS_Error storage_file_get_error(File* file);
bool storage_file_copy_to_file(File* source, File* target, size_t size);
bool storage_file_sync(File* file);
bool storage_file_exists(Storage* storage, const char* path);
bool storage_simply_mkdir(Storage* storage, const char* path);
bool storage_simply_remove(Storage* storage, const char* path);
FS_Error storage_common_remove(Storage* storage, const char* path);
bool storage_dir_open(File* file, const char* path);
bool storage_dir_read(File* file, FileInfo* info, char* name, size_t size);
bool storage_dir_close(File* file);
bool file_info_is_dir(const FileInfo* info);
void storage_get_next_filename(
    Storage* storage,
    const char* directory,
    const char* stem,
    const char* extension,
    FuriString* name,
    uint8_t max_len);
