#define _POSIX_C_SOURCE 200809L

#include "theme_assets.h"

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define THEME_ASSETS_MAX_DEPTH 16

int theme_assets_mkdir_p(const char *dir_path) {
    char buf[PATH_MAX];
    size_t len = strlen(dir_path);
    if (len == 0 || len >= sizeof(buf)) return -1;
    memcpy(buf, dir_path, len + 1);

    for (size_t i = 1; i < len; i++) {
        if (buf[i] != '/') continue;
        buf[i] = '\0';
        if (mkdir(buf, 0755) != 0 && errno != EEXIST) return -1;
        buf[i] = '/';
    }
    if (mkdir(buf, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

int theme_assets_copy_file(const char *src_abs, const char *dst_abs) {
    char dst_dir[PATH_MAX];
    snprintf(dst_dir, sizeof(dst_dir), "%s", dst_abs);
    char *slash = strrchr(dst_dir, '/');
    if (slash) {
        *slash = '\0';
        if (dst_dir[0] && theme_assets_mkdir_p(dst_dir) != 0) return -1;
    }

    FILE *in = fopen(src_abs, "rb");
    if (!in) return -1;
    FILE *out = fopen(dst_abs, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }

    char buf[65536];
    size_t n;
    int rc = 0;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            rc = -1;
            break;
        }
    }
    if (ferror(in)) rc = -1;

    fclose(in);
    if (fflush(out) != 0) rc = -1;
    fclose(out);

    if (rc != 0) remove(dst_abs);
    return rc;
}

static void check_and_visit_media(const char *dir_abs, const char *dir_rel,
                                   theme_asset_visit_fn visit, void *userdata) {
    static const char *names[2] = {"bg.png", "bglist.png"};
    for (int i = 0; i < 2; i++) {
        char abs_path[PATH_MAX];
        snprintf(abs_path, sizeof(abs_path), "%s/.media/%s", dir_abs, names[i]);

        struct stat st;
        if (stat(abs_path, &st) != 0 || !S_ISREG(st.st_mode)) continue;

        char rel_path[PATH_MAX];
        snprintf(rel_path, sizeof(rel_path), "%s/.media/%s", dir_rel, names[i]);
        visit(abs_path, rel_path, userdata);
    }
}

static void scan_recursive(const char *dir_abs, const char *dir_rel, int depth,
                            theme_asset_visit_fn visit, void *userdata) {
    if (depth <= 0) return;

    check_and_visit_media(dir_abs, dir_rel, visit, userdata);

    DIR *d = opendir(dir_abs);
    if (!d) return; /* unreadable directory: skip, not fatal */

    struct dirent *entry;
    while ((entry = readdir(d)) != NULL) {
        /* Skips ".", "..", ".media" (already checked above), and any other
         * hidden directory. */
        if (entry->d_name[0] == '.') continue;

        char child_abs[PATH_MAX];
        char child_rel[PATH_MAX];
        snprintf(child_abs, sizeof(child_abs), "%s/%s", dir_abs, entry->d_name);
        snprintf(child_rel, sizeof(child_rel), "%s/%s", dir_rel, entry->d_name);

        /* lstat (not stat) so symlinked directories are treated as
         * non-directories here and not descended into -- the simplest way
         * to make loops structurally impossible. */
        struct stat st;
        if (lstat(child_abs, &st) != 0 || !S_ISDIR(st.st_mode)) continue;

        scan_recursive(child_abs, child_rel, depth - 1, visit, userdata);
    }
    closedir(d);
}

int theme_assets_scan(const char *root_dir, const char *rel_root,
                       theme_asset_visit_fn visit, void *userdata) {
    struct stat st;
    if (stat(root_dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
        return 0; /* e.g. no Roms/ folder yet -- nothing to scan, not fatal */
    }
    scan_recursive(root_dir, rel_root, THEME_ASSETS_MAX_DEPTH, visit, userdata);
    return 0;
}

int theme_assets_save_global_bg(const char *sdcard_root, const char *slot_dir) {
    char src[PATH_MAX], dst[PATH_MAX];
    snprintf(src, sizeof(src), "%s/bg.png", sdcard_root);

    struct stat st;
    if (stat(src, &st) != 0) return 0; /* no global bg set -- nothing to save */

    snprintf(dst, sizeof(dst), "%s/bg.png", slot_dir);
    return theme_assets_copy_file(src, dst);
}

int theme_assets_restore_global_bg(const char *sdcard_root, const char *slot_dir) {
    char src[PATH_MAX], dst[PATH_MAX];
    snprintf(src, sizeof(src), "%s/bg.png", slot_dir);

    struct stat st;
    if (stat(src, &st) != 0) return 0; /* slot didn't capture a global bg */

    snprintf(dst, sizeof(dst), "%s/bg.png", sdcard_root);
    return theme_assets_copy_file(src, dst);
}

typedef struct {
    const char *slot_dir;
} save_ctx;

static void save_visit(const char *abs_path, const char *rel_path, void *userdata) {
    const save_ctx *ctx = (const save_ctx *)userdata;
    char dst[PATH_MAX];
    snprintf(dst, sizeof(dst), "%s/media/%s", ctx->slot_dir, rel_path);
    if (theme_assets_copy_file(abs_path, dst) != 0) {
        fprintf(stderr, "theme-switcher: failed to save %s\n", rel_path);
    }
}

int theme_assets_save_folder_bgs(const char *sdcard_root, const char *slot_dir) {
    char roms_root[PATH_MAX];
    snprintf(roms_root, sizeof(roms_root), "%s/Roms", sdcard_root);

    save_ctx ctx = {.slot_dir = slot_dir};
    return theme_assets_scan(roms_root, "Roms", save_visit, &ctx);
}

typedef struct {
    const char *sdcard_root;
} restore_ctx;

static void restore_visit(const char *abs_path, const char *rel_path, void *userdata) {
    const restore_ctx *ctx = (const restore_ctx *)userdata;
    char dst[PATH_MAX];
    snprintf(dst, sizeof(dst), "%s/%s", ctx->sdcard_root, rel_path);

    /* Only restore into ROM folders that still exist -- the library may
     * have been reorganized since this theme was saved. rel_path looks like
     * "Roms/<system>/.media/bg.png"; walk up two components (past
     * ".media/bg.png") to find "<sdcard_root>/Roms/<system>". */
    char rom_folder[PATH_MAX];
    snprintf(rom_folder, sizeof(rom_folder), "%s", dst);
    char *cut = strrchr(rom_folder, '/'); /* trims "/bg.png" or "/bglist.png" */
    if (cut) *cut = '\0';
    cut = strrchr(rom_folder, '/'); /* trims "/.media" */
    if (cut) *cut = '\0';

    struct stat st;
    if (stat(rom_folder, &st) != 0 || !S_ISDIR(st.st_mode)) {
        fprintf(stderr, "theme-switcher: skipping restore of %s (destination folder missing)\n", rel_path);
        return;
    }

    if (theme_assets_copy_file(abs_path, dst) != 0) {
        fprintf(stderr, "theme-switcher: failed to restore %s\n", rel_path);
    }
}

int theme_assets_restore_folder_bgs(const char *sdcard_root, const char *slot_dir) {
    char slot_roms_root[PATH_MAX];
    snprintf(slot_roms_root, sizeof(slot_roms_root), "%s/media/Roms", slot_dir);

    restore_ctx ctx = {.sdcard_root = sdcard_root};
    return theme_assets_scan(slot_roms_root, "Roms", restore_visit, &ctx);
}
