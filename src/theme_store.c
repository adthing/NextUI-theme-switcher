#define _POSIX_C_SOURCE 200809L

#include "theme_store.h"

#include "theme_assets.h"
#include "theme_settings.h"

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/* snprintf wrapper that treats truncation as a hard error instead of
 * silently operating on a shortened path. Also sidesteps -Wformat-truncation
 * false positives on path concatenation, since gcc's checker only analyzes
 * direct snprintf() call sites, not calls made through a va_list. */
static int path_fmt(char *dst, size_t dst_size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(dst, dst_size, fmt, ap);
    va_end(ap);
    return (n < 0 || (size_t)n >= dst_size) ? -1 : 0;
}

int theme_store_root_path(const char *shared_userdata_path, char *buf, size_t buf_size) {
    int written = snprintf(buf, buf_size, "%s/theme-switcher/themes", shared_userdata_path);
    if (written < 0 || (size_t)written >= buf_size) return -1;
    return theme_assets_mkdir_p(buf);
}

int theme_store_sanitize_name(const char *display_name, char *out_sanitized, size_t out_size) {
    while (*display_name == ' ' || *display_name == '\t') display_name++;

    size_t out_len = 0;
    size_t last_non_space = 0;
    int have_content = 0;
    size_t cap = out_size < THEME_STORE_NAME_MAX ? out_size : THEME_STORE_NAME_MAX;

    for (; *display_name != '\0' && out_len + 1 < cap; display_name++) {
        char c = *display_name;
        int ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                 (c >= '0' && c <= '9') || c == ' ' || c == '_' || c == '-';
        char put = ok ? c : '_';
        out_sanitized[out_len++] = put;
        if (put != ' ') {
            last_non_space = out_len;
            have_content = 1;
        }
    }

    if (!have_content) {
        out_sanitized[0] = '\0';
        return -1;
    }

    out_sanitized[last_non_space] = '\0';
    return 0;
}

static void read_meta(const char *slot_dir, char *display_name_out, size_t display_name_sz,
                       time_t *saved_at_out) {
    *saved_at_out = 0;
    display_name_out[0] = '\0';

    char meta_path[PATH_MAX];
    if (path_fmt(meta_path, sizeof(meta_path), "%s/meta.txt", slot_dir) != 0) return;

    FILE *f = fopen(meta_path, "r");
    if (!f) return;

    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    while ((n = getline(&line, &cap, f)) != -1) {
        (void)n;
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';

        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *key = line;
        const char *value = eq + 1;

        if (strcmp(key, "display_name") == 0) {
            snprintf(display_name_out, display_name_sz, "%s", value);
        } else if (strcmp(key, "saved_at") == 0) {
            *saved_at_out = (time_t)strtoll(value, NULL, 10);
        }
    }
    free(line);
    fclose(f);
}

static int name_cmp_ci(const void *a, const void *b) {
    return strcasecmp((const char *)a, (const char *)b);
}

int theme_store_list(const char *shared_userdata_path, theme_slot_info *out, int max_out) {
    char root[PATH_MAX];
    if (theme_store_root_path(shared_userdata_path, root, sizeof(root)) != 0) return -1;

    DIR *d = opendir(root);
    if (!d) return 0; /* no slots saved yet */

    char names[THEME_STORE_MAX_SLOTS][THEME_STORE_NAME_MAX];
    int n = 0;

    struct dirent *entry;
    while (n < THEME_STORE_MAX_SLOTS && (entry = readdir(d)) != NULL) {
        if (entry->d_name[0] == '.') continue;

        char child[PATH_MAX];
        if (path_fmt(child, sizeof(child), "%s/%s", root, entry->d_name) != 0) continue;

        struct stat st;
        if (stat(child, &st) != 0 || !S_ISDIR(st.st_mode)) continue;

        if (path_fmt(names[n], THEME_STORE_NAME_MAX, "%s", entry->d_name) != 0) continue;
        n++;
    }
    closedir(d);

    qsort(names, (size_t)n, THEME_STORE_NAME_MAX, name_cmp_ci);

    int count = 0;
    for (int i = 0; i < n && count < max_out; i++) {
        char slot_dir[PATH_MAX];
        if (path_fmt(slot_dir, sizeof(slot_dir), "%s/%s", root, names[i]) != 0) continue;

        snprintf(out[count].slot_dir_name, THEME_STORE_NAME_MAX, "%s", names[i]);

        read_meta(slot_dir, out[count].display_name, THEME_STORE_DISPLAY_NAME_MAX,
                  &out[count].saved_at);

        if (out[count].display_name[0] == '\0') {
            snprintf(out[count].display_name, THEME_STORE_DISPLAY_NAME_MAX, "%s", names[i]);
        }
        count++;
    }
    return count;
}

int theme_store_slot_exists(const char *shared_userdata_path, const char *slot_dir_name) {
    theme_slot_info slots[THEME_STORE_MAX_SLOTS];
    int n = theme_store_list(shared_userdata_path, slots, THEME_STORE_MAX_SLOTS);
    for (int i = 0; i < n; i++) {
        if (strcasecmp(slots[i].slot_dir_name, slot_dir_name) == 0) return 1;
    }
    return 0;
}

static int remove_recursive(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return -1;

    if (!S_ISDIR(st.st_mode)) {
        return (remove(path) == 0) ? 0 : -1;
    }

    DIR *d = opendir(path);
    if (!d) return -1;

    int rc = 0;
    struct dirent *entry;
    while ((entry = readdir(d)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;

        char child[PATH_MAX];
        if (path_fmt(child, sizeof(child), "%s/%s", path, entry->d_name) != 0) {
            rc = -1;
            continue;
        }
        if (remove_recursive(child) != 0) rc = -1;
    }
    closedir(d);

    if (rmdir(path) != 0) rc = -1;
    return rc;
}

int theme_store_delete_slot(const char *shared_userdata_path, const char *slot_dir_name) {
    char root[PATH_MAX];
    if (theme_store_root_path(shared_userdata_path, root, sizeof(root)) != 0) return -1;

    char slot_dir[PATH_MAX];
    if (path_fmt(slot_dir, sizeof(slot_dir), "%s/%s", root, slot_dir_name) != 0) return -1;

    return remove_recursive(slot_dir);
}

int theme_store_save(const char *sdcard_root, const char *shared_userdata_path,
                      const char *display_name) {
    char sanitized[THEME_STORE_NAME_MAX];
    if (theme_store_sanitize_name(display_name, sanitized, sizeof(sanitized)) != 0) return -1;

    /* If a slot already matches case-insensitively, reuse its exact on-disk
     * name so saving "retro" over an existing "Retro" overwrites in place
     * instead of creating a sibling directory. */
    char target_dir_name[THEME_STORE_NAME_MAX];
    snprintf(target_dir_name, sizeof(target_dir_name), "%s", sanitized);

    theme_slot_info existing[THEME_STORE_MAX_SLOTS];
    int n = theme_store_list(shared_userdata_path, existing, THEME_STORE_MAX_SLOTS);
    for (int i = 0; i < n; i++) {
        if (strcasecmp(existing[i].slot_dir_name, sanitized) == 0) {
            snprintf(target_dir_name, sizeof(target_dir_name), "%s", existing[i].slot_dir_name);
            break;
        }
    }

    char root[PATH_MAX];
    if (theme_store_root_path(shared_userdata_path, root, sizeof(root)) != 0) return -1;

    char slot_dir[PATH_MAX];
    if (path_fmt(slot_dir, sizeof(slot_dir), "%s/%s", root, target_dir_name) != 0) return -1;
    if (theme_assets_mkdir_p(slot_dir) != 0) return -1;

    char live_settings_path[PATH_MAX];
    if (!theme_settings_resolve_path(live_settings_path, sizeof(live_settings_path))) return -1;

    theme_keyset ks;
    if (theme_settings_read(live_settings_path, &ks) != 0) return -1;

    char slot_settings_path[PATH_MAX];
    if (path_fmt(slot_settings_path, sizeof(slot_settings_path), "%s/settings.txt", slot_dir) != 0)
        return -1;
    if (theme_settings_save_slot_keys(slot_settings_path, &ks) != 0) return -1;

    /* Best-effort: individual file failures are logged by theme_assets.c
     * and don't abort the whole save. */
    theme_assets_save_global_bg(sdcard_root, slot_dir);
    theme_assets_save_folder_bgs(sdcard_root, slot_dir);

    char meta_path[PATH_MAX];
    if (path_fmt(meta_path, sizeof(meta_path), "%s/meta.txt", slot_dir) != 0) return -1;
    FILE *f = fopen(meta_path, "w");
    if (!f) return -1;
    fprintf(f, "display_name=%s\n", display_name);
    fprintf(f, "saved_at=%ld\n", (long)time(NULL));
    fclose(f);

    return 0;
}

int theme_store_restore(const char *sdcard_root, const char *shared_userdata_path,
                         const char *slot_dir_name) {
    char root[PATH_MAX];
    if (theme_store_root_path(shared_userdata_path, root, sizeof(root)) != 0) return -1;

    char slot_dir[PATH_MAX];
    if (path_fmt(slot_dir, sizeof(slot_dir), "%s/%s", root, slot_dir_name) != 0) return -1;

    struct stat st;
    if (stat(slot_dir, &st) != 0 || !S_ISDIR(st.st_mode)) return -1;

    char slot_settings_path[PATH_MAX];
    if (path_fmt(slot_settings_path, sizeof(slot_settings_path), "%s/settings.txt", slot_dir) != 0)
        return -1;

    theme_keyset ks;
    if (theme_settings_load_slot_keys(slot_settings_path, &ks) != 0) return -1;

    char live_settings_path[PATH_MAX];
    if (!theme_settings_resolve_path(live_settings_path, sizeof(live_settings_path))) return -1;

    if (theme_settings_merge_apply(live_settings_path, &ks) != 0) return -1;

    theme_assets_restore_global_bg(sdcard_root, slot_dir);
    theme_assets_restore_folder_bgs(sdcard_root, slot_dir);

    return 0;
}
