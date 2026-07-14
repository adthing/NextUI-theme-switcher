#ifndef THEME_ASSETS_H
#define THEME_ASSETS_H

/* Ensures dir_path (and all missing parent directories) exist.
 * Returns 0 on success (including "already exists"), -1 on error. */
int theme_assets_mkdir_p(const char *dir_path);

/* Copies a single regular file from src_abs to dst_abs, creating dst_abs's
 * parent directories as needed. Returns 0 on success, -1 on error (and
 * removes any partially-written dst_abs). */
int theme_assets_copy_file(const char *src_abs, const char *dst_abs);

/* Called for every ".media/bg.png" or ".media/bglist.png" found while
 * scanning. `rel_path` is rooted at whatever `rel_root` was passed to
 * theme_assets_scan (e.g. "Roms/Game Boy (GB)/.media/bg.png"). */
typedef void (*theme_asset_visit_fn)(const char *abs_path, const char *rel_path, void *userdata);

/* Recursively walks `root_dir` looking for ".media/bg.png" and
 * ".media/bglist.png" at any depth (checked at root_dir itself and every
 * subdirectory found), calling `visit` for each one found. `rel_root` is
 * the relative-path prefix to report to `visit` (pass e.g. "Roms" when
 * root_dir is "<sdcard_root>/Roms"). Symlinked directories are not
 * descended into (avoids loops); depth is also capped as defense in depth.
 * A missing root_dir, or an unreadable subdirectory, is skipped silently
 * rather than treated as fatal. Returns 0 unless passed invalid arguments. */
int theme_assets_scan(const char *root_dir, const char *rel_root,
                       theme_asset_visit_fn visit, void *userdata);

/* Copies the global background (<sdcard_root>/bg.png) into
 * <slot_dir>/bg.png. A missing source is not an error (no-op, returns 0). */
int theme_assets_save_global_bg(const char *sdcard_root, const char *slot_dir);

/* Reverse of the above. A slot that never captured a global bg is a no-op. */
int theme_assets_restore_global_bg(const char *sdcard_root, const char *slot_dir);

/* Save direction: scans <sdcard_root>/Roms and copies every discovered
 * .media/bg.png|bglist.png into <slot_dir>/media/Roms/... (same relative
 * layout, just rooted under the slot's media/ folder). */
int theme_assets_save_folder_bgs(const char *sdcard_root, const char *slot_dir);

/* Restore direction: scans <slot_dir>/media/Roms and copies every file back
 * to the matching path under <sdcard_root>. If a destination ROM folder no
 * longer exists (library reorganized since save), that file is skipped with
 * a warning on stderr rather than failing the whole restore. */
int theme_assets_restore_folder_bgs(const char *sdcard_root, const char *slot_dir);

#endif /* THEME_ASSETS_H */
