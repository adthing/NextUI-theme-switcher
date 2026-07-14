#define _POSIX_C_SOURCE 200809L

#include "theme_settings.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

const char *THEME_KEYS[THEME_KEY_COUNT] = {
    "font", "fontStyle",
    "color1", "color2", "color3", "color4", "color5", "color6", "color7",
};

/* ---- small helpers ------------------------------------------------- */

static void strip_eol(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
        s[--len] = '\0';
    }
}

/* Splits "key=value" into key_out (bounded copy of the part before the
 * first '='). Returns 0 on success, -1 if there's no '=' or the key is
 * empty/too long. */
static int parse_line_key(const char *line, char *key_out, size_t key_out_sz) {
    const char *eq = strchr(line, '=');
    if (!eq) return -1;
    size_t klen = (size_t)(eq - line);
    if (klen == 0 || klen >= key_out_sz) return -1;
    memcpy(key_out, line, klen);
    key_out[klen] = '\0';
    return 0;
}

static int theme_key_index(const char *key) {
    for (int i = 0; i < THEME_KEY_COUNT; i++) {
        if (strcmp(key, THEME_KEYS[i]) == 0) return i;
    }
    return -1;
}

static int parse_keys_from_file(const char *path, theme_keyset *out) {
    memset(out, 0, sizeof(*out));

    FILE *f = fopen(path, "r");
    if (!f) {
        /* A missing file just means "nothing captured yet" -- not an error. */
        return (errno == ENOENT) ? 0 : -1;
    }

    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    while ((n = getline(&line, &cap, f)) != -1) {
        (void)n;
        strip_eol(line);

        char key[64];
        if (parse_line_key(line, key, sizeof(key)) != 0) continue;

        int idx = theme_key_index(key);
        if (idx < 0) continue;

        const char *value = line + strlen(key) + 1;
        snprintf(out->values[idx], THEME_VALUE_MAX, "%s", value);
        out->present[idx] = 1;
    }

    free(line);
    fclose(f);
    return 0;
}

/* ---- line-list used only by the merge/apply path -------------------- */

typedef struct {
    char **items;
    size_t count;
    size_t capacity;
} line_list;

static int line_list_push(line_list *ll, const char *s) {
    if (ll->count == ll->capacity) {
        size_t new_cap = ll->capacity ? ll->capacity * 2 : 64;
        char **tmp = realloc(ll->items, new_cap * sizeof(char *));
        if (!tmp) return -1;
        ll->items = tmp;
        ll->capacity = new_cap;
    }
    char *dup = strdup(s);
    if (!dup) return -1;
    ll->items[ll->count++] = dup;
    return 0;
}

static void line_list_free(line_list *ll) {
    for (size_t i = 0; i < ll->count; i++) free(ll->items[i]);
    free(ll->items);
    ll->items = NULL;
    ll->count = 0;
    ll->capacity = 0;
}

static int read_all_lines(const char *path, line_list *ll) {
    memset(ll, 0, sizeof(*ll));

    FILE *f = fopen(path, "r");
    if (!f) {
        return (errno == ENOENT) ? 0 : -1;
    }

    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    int rc = 0;
    while ((n = getline(&line, &cap, f)) != -1) {
        (void)n;
        strip_eol(line);
        if (line_list_push(ll, line) != 0) {
            rc = -1;
            break;
        }
    }
    free(line);
    fclose(f);
    return rc;
}

/* ---- public API ------------------------------------------------------ */

const char *theme_settings_resolve_path(char *buf, size_t buf_size) {
    const char *shared = getenv("SHARED_USERDATA_PATH");
    int written;
    if (shared && shared[0]) {
        written = snprintf(buf, buf_size, "%s/minuisettings.txt", shared);
    } else {
        written = snprintf(buf, buf_size, "/mnt/SDCARD/.userdata/shared/minuisettings.txt");
    }
    if (written < 0 || (size_t)written >= buf_size) return NULL;
    return buf;
}

int theme_settings_read(const char *path, theme_keyset *out) {
    return parse_keys_from_file(path, out);
}

int theme_settings_load_slot_keys(const char *slot_settings_path, theme_keyset *out) {
    return parse_keys_from_file(slot_settings_path, out);
}

int theme_settings_save_slot_keys(const char *slot_settings_path, const theme_keyset *ks) {
    FILE *f = fopen(slot_settings_path, "w");
    if (!f) return -1;

    for (int i = 0; i < THEME_KEY_COUNT; i++) {
        if (ks->present[i]) {
            fprintf(f, "%s=%s\n", THEME_KEYS[i], ks->values[i]);
        }
    }

    int rc = (ferror(f) == 0) ? 0 : -1;
    fclose(f);
    return rc;
}

int theme_settings_merge_apply(const char *live_path, const theme_keyset *ks) {
    line_list ll;
    if (read_all_lines(live_path, &ll) != 0) return -1;

    int applied[THEME_KEY_COUNT] = {0};

    /* Rewrite only the lines whose key is captured in `ks`; every other
     * line -- including THEME_KEYS entries the slot didn't capture -- is
     * left exactly as read. */
    for (size_t i = 0; i < ll.count; i++) {
        char key[64];
        if (parse_line_key(ll.items[i], key, sizeof(key)) != 0) continue;

        int idx = theme_key_index(key);
        if (idx < 0 || !ks->present[idx]) continue;

        char newline[THEME_VALUE_MAX + 64];
        snprintf(newline, sizeof(newline), "%s=%s", THEME_KEYS[idx], ks->values[idx]);

        char *dup = strdup(newline);
        if (!dup) {
            line_list_free(&ll);
            return -1;
        }
        free(ll.items[i]);
        ll.items[i] = dup;
        applied[idx] = 1;
    }

    /* Any captured key that wasn't already a line in the live file gets
     * appended. */
    for (int idx = 0; idx < THEME_KEY_COUNT; idx++) {
        if (!ks->present[idx] || applied[idx]) continue;

        char newline[THEME_VALUE_MAX + 64];
        snprintf(newline, sizeof(newline), "%s=%s", THEME_KEYS[idx], ks->values[idx]);
        if (line_list_push(&ll, newline) != 0) {
            line_list_free(&ll);
            return -1;
        }
    }

    char tmp_path[PATH_MAX];
    int written = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", live_path);
    if (written < 0 || (size_t)written >= sizeof(tmp_path)) {
        line_list_free(&ll);
        return -1;
    }

    FILE *out = fopen(tmp_path, "w");
    if (!out) {
        line_list_free(&ll);
        return -1;
    }

    int io_err = 0;
    for (size_t i = 0; i < ll.count; i++) {
        if (fprintf(out, "%s\n", ll.items[i]) < 0) {
            io_err = 1;
            break;
        }
    }
    if (!io_err && fflush(out) != 0) io_err = 1;
    if (!io_err) {
        int fd = fileno(out);
        if (fd >= 0) fsync(fd);
    }
    fclose(out);
    line_list_free(&ll);

    if (io_err) {
        remove(tmp_path);
        return -1;
    }

    /* Atomic replace -- avoids a truncated minuisettings.txt on power loss. */
    if (rename(tmp_path, live_path) != 0) {
        remove(tmp_path);
        return -1;
    }
    return 0;
}
