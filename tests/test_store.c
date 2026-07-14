/* Native integration test for theme_store.c, exercising the full
 * save/list/restore/overwrite/delete flow end to end (settings merge +
 * asset copy + slot management together) without any SDL/Apostrophe
 * dependency, using scratch directories under /tmp in place of a real SD
 * card. Build/run via `make test` (see root Makefile) or directly:
 *   cc -std=c11 -Isrc -o /tmp/test_store tests/test_store.c \
 *      src/theme_store.c src/theme_settings.c src/theme_assets.c && /tmp/test_store
 */
#define _POSIX_C_SOURCE 200809L

#include "../src/theme_assets.h"
#include "../src/theme_settings.h"
#include "../src/theme_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int failures = 0;

#define CHECK(cond, msg)                                                     \
    do {                                                                     \
        if (cond) {                                                          \
            printf("PASS: %s\n", msg);                                       \
        } else {                                                             \
            printf("FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__);           \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)size + 1);
    size_t n = fread(buf, 1, (size_t)size, f);
    buf[n] = '\0';
    fclose(f);
    return buf;
}

int main(void) {
    const char *sdcard_root = "/tmp/theme_switcher_test_store/sdcard";
    char shared_userdata_path[512];
    snprintf(shared_userdata_path, sizeof(shared_userdata_path), "%s/.userdata/shared", sdcard_root);

    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "rm -rf %s", "/tmp/theme_switcher_test_store");
    system(cmd);

    theme_assets_mkdir_p(shared_userdata_path);
    char live_settings[600];
    snprintf(live_settings, sizeof(live_settings), "%s/minuisettings.txt", shared_userdata_path);

    /* Seed a live settings file from the fixture, plus a global bg and a
     * per-folder bg, exactly like a real device with a customized theme. */
    {
        char *fixture = read_file("tests/fixtures/minuisettings.sample.txt");
        FILE *f = fopen(live_settings, "wb");
        fwrite(fixture, 1, strlen(fixture), f);
        fclose(f);
        free(fixture);
    }

    setenv("SHARED_USERDATA_PATH", shared_userdata_path, 1);

    char gb_media_dir[600];
    snprintf(gb_media_dir, sizeof(gb_media_dir), "%s/Roms/GB/.media", sdcard_root);
    theme_assets_mkdir_p(gb_media_dir);

    char gb_bg[700], global_bg[600];
    snprintf(gb_bg, sizeof(gb_bg), "%s/bg.png", gb_media_dir);
    snprintf(global_bg, sizeof(global_bg), "%s/bg.png", sdcard_root);
    {
        FILE *f = fopen(gb_bg, "wb");
        fputs("gb-folder-bg-v1", f);
        fclose(f);
        f = fopen(global_bg, "wb");
        fputs("global-bg-v1", f);
        fclose(f);
    }

    /* --- sanitize_name edge cases --- */
    char sanitized[THEME_STORE_NAME_MAX];
    CHECK(theme_store_sanitize_name("My Theme", sanitized, sizeof(sanitized)) == 0 &&
              strcmp(sanitized, "My Theme") == 0,
          "sanitize keeps letters/spaces as-is");
    CHECK(theme_store_sanitize_name("  Retro/Cool!  ", sanitized, sizeof(sanitized)) == 0 &&
              strcmp(sanitized, "Retro_Cool_") == 0,
          "sanitize trims whitespace and replaces disallowed chars");
    CHECK(theme_store_sanitize_name("   ", sanitized, sizeof(sanitized)) == -1,
          "sanitize rejects a blank name");

    /* --- save --- */
    int rc = theme_store_save(sdcard_root, shared_userdata_path, "My Theme");
    CHECK(rc == 0, "theme_store_save succeeds");

    theme_slot_info slots[THEME_STORE_MAX_SLOTS];
    int n = theme_store_list(shared_userdata_path, slots, THEME_STORE_MAX_SLOTS);
    CHECK(n == 1, "exactly one slot exists after the first save");
    CHECK(n >= 1 && strcmp(slots[0].display_name, "My Theme") == 0,
          "saved slot remembers the typed display name");

    char slot_dir_name[THEME_STORE_NAME_MAX];
    snprintf(slot_dir_name, sizeof(slot_dir_name), "%s", n >= 1 ? slots[0].slot_dir_name : "");

    /* the slot captured the live theme keys + backgrounds */
    char slot_settings_path[700];
    snprintf(slot_settings_path, sizeof(slot_settings_path),
             "%s/theme-switcher/themes/%s/settings.txt", shared_userdata_path, slot_dir_name);
    theme_keyset slot_ks;
    CHECK(theme_settings_load_slot_keys(slot_settings_path, &slot_ks) == 0 &&
              strcmp(slot_ks.values[2] /* color1 */, "0xFFFFFFFF") == 0,
          "slot's settings.txt captured the live color1 value");

    /* --- mutate the live theme (simulate the user picking a new theme),
     * then restore the saved slot and confirm it comes back --- */
    {
        FILE *f = fopen(live_settings, "a");
        fprintf(f, "\n"); /* no-op, file already has trailing newline */
        fclose(f);
    }
    theme_keyset override;
    memset(&override, 0, sizeof(override));
    snprintf(override.values[2], THEME_VALUE_MAX, "0x000000FF");
    override.present[2] = 1;
    theme_settings_merge_apply(live_settings, &override);
    {
        FILE *f = fopen(gb_bg, "wb");
        fputs("gb-folder-bg-CHANGED", f);
        fclose(f);
        f = fopen(global_bg, "wb");
        fputs("global-bg-CHANGED", f);
        fclose(f);
    }

    theme_keyset live_after_change;
    theme_settings_read(live_settings, &live_after_change);
    CHECK(strcmp(live_after_change.values[2], "0x000000FF") == 0,
          "sanity: live color1 really changed before restoring");

    rc = theme_store_restore(sdcard_root, shared_userdata_path, slot_dir_name);
    CHECK(rc == 0, "theme_store_restore succeeds");

    theme_keyset live_after_restore;
    theme_settings_read(live_settings, &live_after_restore);
    CHECK(strcmp(live_after_restore.values[2], "0xFFFFFFFF") == 0,
          "restore brings color1 back to the saved value");
    CHECK(strcmp(live_after_restore.values[0] /* font */, "font1.ttf") == 0,
          "restore leaves font correct too");

    /* non-theme lines still untouched after a full save+restore cycle */
    char *live_content = read_file(live_settings);
    CHECK(live_content && strstr(live_content, "wifiSSID=MyHomeNetwork\n") != NULL,
          "non-theme settings survive a full save+restore cycle");
    free(live_content);

    char *restored_gb = read_file(gb_bg);
    CHECK(restored_gb && strcmp(restored_gb, "gb-folder-bg-v1") == 0,
          "restore brings the per-folder bg back to the saved bytes");
    free(restored_gb);

    char *restored_global = read_file(global_bg);
    CHECK(restored_global && strcmp(restored_global, "global-bg-v1") == 0,
          "restore brings the global bg back to the saved bytes");
    free(restored_global);

    /* --- saving again under a different-case name overwrites in place --- */
    rc = theme_store_save(sdcard_root, shared_userdata_path, "my theme");
    CHECK(rc == 0, "re-saving with different casing succeeds");
    n = theme_store_list(shared_userdata_path, slots, THEME_STORE_MAX_SLOTS);
    CHECK(n == 1, "re-saving under a case-insensitive match overwrites, not duplicates");
    CHECK(n >= 1 && strcmp(slots[0].display_name, "my theme") == 0,
          "overwritten slot's display name reflects the latest save");

    /* --- a second, distinctly-named slot really is distinct --- */
    rc = theme_store_save(sdcard_root, shared_userdata_path, "Second Theme");
    CHECK(rc == 0, "saving a second, differently-named theme succeeds");
    n = theme_store_list(shared_userdata_path, slots, THEME_STORE_MAX_SLOTS);
    CHECK(n == 2, "two distinctly-named slots coexist");

    /* --- delete --- */
    rc = theme_store_delete_slot(shared_userdata_path, slot_dir_name);
    CHECK(rc == 0, "theme_store_delete_slot succeeds");
    n = theme_store_list(shared_userdata_path, slots, THEME_STORE_MAX_SLOTS);
    CHECK(n == 1, "deleted slot no longer appears in the list");

    snprintf(cmd, sizeof(cmd), "rm -rf %s", "/tmp/theme_switcher_test_store");
    system(cmd);

    printf("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
