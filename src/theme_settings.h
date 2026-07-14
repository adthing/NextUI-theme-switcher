#ifndef THEME_SETTINGS_H
#define THEME_SETTINGS_H

#include <stddef.h>

/* The only minuisettings.txt keys this pak ever reads or writes.
 * Restoring a theme must never touch any other line in the live file. */
#define THEME_KEY_COUNT 9
extern const char *THEME_KEYS[THEME_KEY_COUNT];

#define THEME_VALUE_MAX 128

typedef struct {
    char values[THEME_KEY_COUNT][THEME_VALUE_MAX];
    int  present[THEME_KEY_COUNT];
} theme_keyset;

/* Resolve the live minuisettings.txt path into buf.
 * Device: $SHARED_USERDATA_PATH/minuisettings.txt.
 * Falls back to "/mnt/SDCARD/.userdata/shared/minuisettings.txt" if the env
 * var is unset. Returns buf on success, NULL if buf_size was too small. */
const char *theme_settings_resolve_path(char *buf, size_t buf_size);

/* Extract only THEME_KEYS from the file at `path` into `out`.
 * Keys not found are left with present[i] = 0. Returns 0 on success (even if
 * the file doesn't exist yet -- out is just left empty), -1 on I/O error. */
int theme_settings_read(const char *path, theme_keyset *out);

/* Load a slot's settings.txt (flat file containing only the 9 keys) into a
 * keyset. Returns 0 on success, -1 on error. */
int theme_settings_load_slot_keys(const char *slot_settings_path, theme_keyset *out);

/* Dump only the present keys of `ks` as "key=value\n" lines into
 * slot_settings_path (overwriting it). Returns 0 on success, -1 on error. */
int theme_settings_save_slot_keys(const char *slot_settings_path, const theme_keyset *ks);

/* Selective line-level merge of `ks` into the live file at `live_path`:
 *   - lines whose key is one of THEME_KEYS and ks marks present are rewritten
 *     with the new value
 *   - lines whose key is one of THEME_KEYS but ks marks NOT present are left
 *     untouched
 *   - every other line is copied through byte-for-byte, unmodified
 *   - any present key never found in the file is appended at EOF
 * Written atomically (temp file + rename). Returns 0 on success, -1 on error. */
int theme_settings_merge_apply(const char *live_path, const theme_keyset *ks);

#endif /* THEME_SETTINGS_H */
