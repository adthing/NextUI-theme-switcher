/* Native unit test for theme_assets.c -- no SDL/Apostrophe dependency.
 * Build/run via `make test` (see root Makefile) or directly:
 *   cc -std=c11 -Isrc -o /tmp/test_assets tests/test_assets.c src/theme_assets.c && /tmp/test_assets
 */
#define _POSIX_C_SOURCE 200809L

#include "../src/theme_assets.h"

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

#define MAX_HITS 32
static char hit_paths[MAX_HITS][512];
static int hit_count;

static void collect_visit(const char *abs_path, const char *rel_path, void *userdata) {
    (void)abs_path;
    (void)userdata;
    if (hit_count < MAX_HITS) {
        snprintf(hit_paths[hit_count], sizeof(hit_paths[hit_count]), "%s", rel_path);
        hit_count++;
    }
}

static int has_hit(const char *rel_path) {
    for (int i = 0; i < hit_count; i++) {
        if (strcmp(hit_paths[i], rel_path) == 0) return 1;
    }
    return 0;
}

static void write_dummy_png(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "failed to create test fixture file: %s\n", path);
        exit(1);
    }
    const char content[] = "not a real png, just test bytes 0123456789";
    fwrite(content, 1, sizeof(content), f);
    fclose(f);
}

static int files_equal(const char *a, const char *b) {
    FILE *fa = fopen(a, "rb");
    FILE *fb = fopen(b, "rb");
    if (!fa || !fb) {
        if (fa) fclose(fa);
        if (fb) fclose(fb);
        return 0;
    }
    int ca, cb;
    int equal = 1;
    do {
        ca = fgetc(fa);
        cb = fgetc(fb);
        if (ca != cb) {
            equal = 0;
            break;
        }
    } while (ca != EOF);
    fclose(fa);
    fclose(fb);
    return equal;
}

int main(void) {
    const char *root = "/tmp/theme_switcher_test_assets";
    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "rm -rf %s", root);
    system(cmd);

    /* Build a synthetic SD card tree:
     *   root/Roms/GB/.media/bg.png              (depth 1)
     *   root/Roms/GB/.media/bglist.png          (depth 1)
     *   root/Roms/Collections/Favs/.media/bg.png (depth 2, nested)
     *   root/Roms/NoMedia/somefile.txt           (decoy: no .media dir at all)
     *   root/bg.png                              (global bg)
     */
    char path[1024];

    snprintf(path, sizeof(path), "%s/Roms/GB/.media", root);
    theme_assets_mkdir_p(path);
    snprintf(path, sizeof(path), "%s/Roms/GB/.media/bg.png", root);
    write_dummy_png(path);
    snprintf(path, sizeof(path), "%s/Roms/GB/.media/bglist.png", root);
    write_dummy_png(path);

    snprintf(path, sizeof(path), "%s/Roms/Collections/Favs/.media", root);
    theme_assets_mkdir_p(path);
    snprintf(path, sizeof(path), "%s/Roms/Collections/Favs/.media/bg.png", root);
    write_dummy_png(path);

    snprintf(path, sizeof(path), "%s/Roms/NoMedia", root);
    theme_assets_mkdir_p(path);
    snprintf(path, sizeof(path), "%s/Roms/NoMedia/somefile.txt", root);
    write_dummy_png(path);

    snprintf(path, sizeof(path), "%s/bg.png", root);
    write_dummy_png(path);

    /* --- theme_assets_scan finds exactly the expected relative paths --- */
    char roms_root[1024];
    snprintf(roms_root, sizeof(roms_root), "%s/Roms", root);

    hit_count = 0;
    int rc = theme_assets_scan(roms_root, "Roms", collect_visit, NULL);
    CHECK(rc == 0, "theme_assets_scan returns 0");
    CHECK(hit_count == 3, "scan finds exactly 3 media files");
    CHECK(has_hit("Roms/GB/.media/bg.png"), "found depth-1 bg.png");
    CHECK(has_hit("Roms/GB/.media/bglist.png"), "found depth-1 bglist.png");
    CHECK(has_hit("Roms/Collections/Favs/.media/bg.png"), "found nested depth-2 bg.png");

    /* --- global bg save/restore round trip --- */
    char slot_dir[1024];
    snprintf(slot_dir, sizeof(slot_dir), "%s/slot", root);
    theme_assets_mkdir_p(slot_dir);

    rc = theme_assets_save_global_bg(root, slot_dir);
    CHECK(rc == 0, "save_global_bg succeeds");

    char saved_bg[1024], src_bg[1024];
    snprintf(saved_bg, sizeof(saved_bg), "%s/bg.png", slot_dir);
    snprintf(src_bg, sizeof(src_bg), "%s/bg.png", root);
    CHECK(files_equal(saved_bg, src_bg), "saved global bg is byte-identical to source");

    /* corrupt the live global bg, then restore from the slot */
    write_dummy_png(src_bg);
    {
        FILE *f = fopen(src_bg, "ab");
        fputs("CORRUPTED", f);
        fclose(f);
    }
    CHECK(!files_equal(saved_bg, src_bg), "sanity: corrupted live bg differs from saved copy");

    rc = theme_assets_restore_global_bg(root, slot_dir);
    CHECK(rc == 0, "restore_global_bg succeeds");
    CHECK(files_equal(saved_bg, src_bg), "restored global bg matches the saved copy again");

    /* --- per-folder bg save/restore round trip --- */
    rc = theme_assets_save_folder_bgs(root, slot_dir);
    CHECK(rc == 0, "save_folder_bgs succeeds");

    char saved_gb_bg[1024];
    snprintf(saved_gb_bg, sizeof(saved_gb_bg), "%s/media/Roms/GB/.media/bg.png", slot_dir);
    char live_gb_bg[1024];
    snprintf(live_gb_bg, sizeof(live_gb_bg), "%s/Roms/GB/.media/bg.png", root);
    CHECK(files_equal(saved_gb_bg, live_gb_bg), "saved per-folder bg is byte-identical to source");

    /* corrupt the live per-folder bg, then restore */
    {
        FILE *f = fopen(live_gb_bg, "ab");
        fputs("CORRUPTED", f);
        fclose(f);
    }
    rc = theme_assets_restore_folder_bgs(root, slot_dir);
    CHECK(rc == 0, "restore_folder_bgs succeeds");
    CHECK(files_equal(saved_gb_bg, live_gb_bg), "restored per-folder bg matches the saved copy again");

    /* --- restore skips a folder whose destination no longer exists --- */
    snprintf(cmd, sizeof(cmd), "rm -rf %s/Roms/GB", root);
    system(cmd);
    rc = theme_assets_restore_folder_bgs(root, slot_dir);
    CHECK(rc == 0, "restore_folder_bgs still returns 0 when a destination folder is gone");
    struct stat st;
    CHECK(stat(live_gb_bg, &st) != 0, "restore did not resurrect a deleted ROM folder");

    snprintf(cmd, sizeof(cmd), "rm -rf %s", root);
    system(cmd);

    printf("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
