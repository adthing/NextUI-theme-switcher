#ifndef THEME_STORE_H
#define THEME_STORE_H

#include <stddef.h>
#include <time.h>

#define THEME_STORE_MAX_SLOTS 128
#define THEME_STORE_NAME_MAX 64
#define THEME_STORE_DISPLAY_NAME_MAX 128

typedef struct {
    char   slot_dir_name[THEME_STORE_NAME_MAX];       /* sanitized, filesystem-safe */
    char   display_name[THEME_STORE_DISPLAY_NAME_MAX]; /* as typed by the user */
    time_t saved_at;                                   /* unix ts of most recent save */
} theme_slot_info;

/* Resolves "<shared_userdata_path>/theme-switcher/themes" into buf and
 * ensures it exists. Returns 0 on success, -1 on error. */
int theme_store_root_path(const char *shared_userdata_path, char *buf, size_t buf_size);

/* Sanitizes a user-typed display name into a filesystem-safe slot directory
 * name: keeps [A-Za-z0-9 _-], replaces everything else with '_', trims
 * leading/trailing whitespace, caps length. Returns 0 on success, -1 if the
 * sanitized result would be empty (e.g. name was blank or all-symbols). */
int theme_store_sanitize_name(const char *display_name, char *out_sanitized, size_t out_size);

/* Lists existing slots into `out` (capacity `max_out`), sorted
 * case-insensitively by slot_dir_name for a stable list UI.
 * Returns the number of slots found (>= 0), or -1 on error. */
int theme_store_list(const char *shared_userdata_path, theme_slot_info *out, int max_out);

/* True (1) if a slot whose sanitized directory name matches `slot_dir_name`
 * (case-insensitive) already exists, else 0. */
int theme_store_slot_exists(const char *shared_userdata_path, const char *slot_dir_name);

/* Deletes a slot directory and everything inside it. Returns 0 on success,
 * -1 on error. */
int theme_store_delete_slot(const char *shared_userdata_path, const char *slot_dir_name);

/* Full save flow: captures the 9 theme_settings keys from the live
 * minuisettings.txt, the global bg.png, and every per-ROM-folder background
 * found under Roms/, into a slot named "display_name". If a slot already exists whose
 * sanitized name matches (case-insensitive), it is overwritten in place
 * (same on-disk directory, refreshed saved_at) rather than creating a
 * duplicate. Returns 0 on success, -1 on error. */
int theme_store_save(const char *sdcard_root, const char *shared_userdata_path,
                      const char *display_name);

/* Full restore flow: selectively merges a slot's captured keys into the
 * live minuisettings.txt (leaving every other setting untouched), then
 * restores its global bg and per-folder bgs. Returns 0 on success, -1 on
 * error (e.g. slot_dir_name doesn't exist). */
int theme_store_restore(const char *sdcard_root, const char *shared_userdata_path,
                         const char *slot_dir_name);

#endif /* THEME_STORE_H */
