#pragma once

/* Saving/loading keys as standard Flipper SubGhz Key Files
 * (Protocol: TeleRadioT20, Bit: 32, Key: <8 hex bytes>) in the app's keys directory. */

#include <furi.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define T20_STORAGE_DIR        APP_DATA_PATH("keys")
#define T20_PROTOCOL_NAME      "TeleRadioT20"
#define T20_KEY_FILE_TYPE      "Flipper SubGhz Key File"
#define T20_KEY_FILE_VERSION   1
#define T20_KEY_FILE_EXTENSION ".sub"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    T20SaveOk,
    T20SaveFailed,
    T20SaveBackupExists,
} T20SaveResult;

/* One saved key file of a remote. */
typedef struct {
    uint8_t button;
    uint32_t freq_hz;
} T20KeyEntry;

/* Save key under T20_STORAGE_DIR. */
T20SaveResult t20_remote_tools_storage_save_key(uint64_t key, uint32_t freq_hz, bool replace);

/* SD card location of the replacement backup, split across display lines. */
void t20_remote_tools_storage_format_backup_location(
    uint64_t key,
    uint32_t freq_hz,
    char* buf,
    size_t size);

bool t20_remote_tools_storage_save_settings(uint32_t band, uint32_t repeats);
/* Leave defaults in place for fields that cannot be read. */
void t20_remote_tools_storage_load_settings(uint32_t* band, uint32_t* repeats);
/* Delete that backup. True if it is gone afterwards. */
bool t20_remote_tools_storage_remove_backup(uint64_t key, uint32_t freq_hz);

/* Delete the key file for this ID+button+band. True if gone. */
bool t20_remote_tools_storage_delete_key(uint64_t key, uint32_t freq_hz);

/* Copy the key file to the app's exports directory under an unused name.
 * out_path then receives the full destination path. */
bool t20_remote_tools_storage_export_key(
    uint64_t key,
    uint32_t freq_hz,
    char* out_path,
    size_t out_size);

/* True if a key file for this ID+button+band already exists. */
bool t20_remote_tools_storage_key_exists(uint64_t key, uint32_t freq_hz);

/* Check that the saved file matches the key and band. */
bool t20_remote_tools_storage_validate_key(uint64_t key, uint32_t freq_hz);

/* Return the total number of distinct IDs, with up to limit IDs sorted in ids_out. */
size_t t20_remote_tools_storage_list_ids(size_t limit, uint32_t** ids_out);
/* Key files saved for one remote ID. */
size_t t20_remote_tools_storage_list_keys(uint32_t id24, T20KeyEntry** entries_out);

#ifdef __cplusplus
}
#endif
