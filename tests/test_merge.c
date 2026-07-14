/* Native unit test for theme_settings.c -- no SDL/Apostrophe dependency.
 * Build/run via `make test` (see root Makefile) or directly:
 *   cc -std=c11 -Isrc -o /tmp/test_merge tests/test_merge.c src/theme_settings.c && /tmp/test_merge
 */
#define _POSIX_C_SOURCE 200809L

#include "../src/theme_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t n = fread(buf, 1, (size_t)size, f);
    buf[n] = '\0';
    fclose(f);
    return buf;
}

static void write_file(const char *path, const char *content) {
    FILE *f = fopen(path, "wb");
    fwrite(content, 1, strlen(content), f);
    fclose(f);
}

static void copy_file_simple(const char *src, const char *dst) {
    char *content = read_file(src);
    write_file(dst, content);
    free(content);
}

static int count_char(const char *s, char c) {
    int n = 0;
    for (; *s; s++) {
        if (*s == c) n++;
    }
    return n;
}

int main(void) {
    const char *fixture = "tests/fixtures/minuisettings.sample.txt";
    const char *scratch = "/tmp/theme_switcher_test_merge.txt";

    char *fixture_content = read_file(fixture);
    if (!fixture_content) {
        fprintf(stderr, "cannot read fixture %s (run from repo root)\n", fixture);
        return 1;
    }
    int fixture_line_count = count_char(fixture_content, '\n');
    free(fixture_content);

    /* --- theme_settings_read extracts exactly the 9 keys from the fixture --- */
    theme_keyset read_ks;
    int rc = theme_settings_read(fixture, &read_ks);
    CHECK(rc == 0, "theme_settings_read succeeds on the fixture");
    for (int i = 0; i < THEME_KEY_COUNT; i++) {
        char label[128];
        snprintf(label, sizeof(label), "fixture has key '%s' present", THEME_KEYS[i]);
        CHECK(read_ks.present[i], label);
    }
    CHECK(strcmp(read_ks.values[0], "font1.ttf") == 0, "font value read correctly");
    CHECK(strcmp(read_ks.values[2], "0xFFFFFFFF") == 0, "color1 value read correctly (opaque string)");

    /* --- Test 1: full round trip changes only the 9 theme keys, nothing else --- */
    copy_file_simple(fixture, scratch);

    theme_keyset ks;
    memset(&ks, 0, sizeof(ks));
    for (int i = 0; i < THEME_KEY_COUNT; i++) {
        snprintf(ks.values[i], THEME_VALUE_MAX, "TESTVAL_%d", i);
        ks.present[i] = 1;
    }

    rc = theme_settings_merge_apply(scratch, &ks);
    CHECK(rc == 0, "merge_apply returns 0 on a well-formed live file");

    char *after = read_file(scratch);
    CHECK(after != NULL, "merged file is readable");

    CHECK(strstr(after, "\nwifi=1\n") != NULL || strncmp(after, "wifi=1\n", 7) == 0,
          "non-theme key 'wifi' untouched");
    CHECK(strstr(after, "wifiSSID=MyHomeNetwork\n") != NULL, "non-theme key 'wifiSSID' untouched");
    CHECK(strstr(after, "raEnabled=0\n") != NULL, "non-theme key 'raEnabled' untouched");
    CHECK(strstr(after, "saveFormat=0\n") != NULL, "non-theme key 'saveFormat' untouched");

    for (int i = 0; i < THEME_KEY_COUNT; i++) {
        char expected[256];
        snprintf(expected, sizeof(expected), "%s=TESTVAL_%d\n", THEME_KEYS[i], i);
        char label[256];
        snprintf(label, sizeof(label), "theme key '%s' updated to new value", THEME_KEYS[i]);
        CHECK(strstr(after, expected) != NULL, label);
    }

    CHECK(count_char(after, '\n') == fixture_line_count,
          "no lines were added or removed (all 9 keys already existed)");
    free(after);

    /* --- Test 2: keys marked absent in the keyset are left completely untouched --- */
    copy_file_simple(fixture, scratch);

    theme_keyset partial;
    memset(&partial, 0, sizeof(partial));
    snprintf(partial.values[2], THEME_VALUE_MAX, "0xAABBCCDD"); /* color1 */
    partial.present[2] = 1;

    rc = theme_settings_merge_apply(scratch, &partial);
    CHECK(rc == 0, "merge_apply with a partial keyset returns 0");

    after = read_file(scratch);
    CHECK(strstr(after, "color1=0xAABBCCDD\n") != NULL, "captured key 'color1' updated");
    CHECK(strstr(after, "font=font1.ttf\n") != NULL, "uncaptured key 'font' left untouched");
    CHECK(strstr(after, "color2=0x9B4DCAFF\n") != NULL, "uncaptured key 'color2' left untouched");
    CHECK(strstr(after, "fontStyle=0\n") != NULL, "uncaptured key 'fontStyle' left untouched");
    free(after);

    /* --- Test 3: a captured key missing from the live file gets appended --- */
    copy_file_simple(fixture, scratch);
    {
        char *content = read_file(scratch);
        FILE *f = fopen(scratch, "w");
        char *line = strtok(content, "\n");
        while (line) {
            if (strncmp(line, "color5=", 7) != 0) {
                fprintf(f, "%s\n", line);
            }
            line = strtok(NULL, "\n");
        }
        fclose(f);
        free(content);
    }

    theme_keyset only_color5;
    memset(&only_color5, 0, sizeof(only_color5));
    snprintf(only_color5.values[6], THEME_VALUE_MAX, "0x112233FF"); /* color5 */
    only_color5.present[6] = 1;

    rc = theme_settings_merge_apply(scratch, &only_color5);
    CHECK(rc == 0, "merge_apply on a file missing a captured key returns 0");

    after = read_file(scratch);
    CHECK(strstr(after, "color5=0x112233FF\n") != NULL, "missing captured key was appended");
    free(after);

    /* --- Test 4: merge_apply on a nonexistent live file just appends everything --- */
    remove("/tmp/theme_switcher_test_merge_missing.txt");
    theme_keyset full_ks;
    memset(&full_ks, 0, sizeof(full_ks));
    for (int i = 0; i < THEME_KEY_COUNT; i++) {
        snprintf(full_ks.values[i], THEME_VALUE_MAX, "V%d", i);
        full_ks.present[i] = 1;
    }
    rc = theme_settings_merge_apply("/tmp/theme_switcher_test_merge_missing.txt", &full_ks);
    CHECK(rc == 0, "merge_apply succeeds against a missing live file");
    after = read_file("/tmp/theme_switcher_test_merge_missing.txt");
    CHECK(after != NULL && strstr(after, "font=V0\n") != NULL,
          "missing live file ends up with all captured keys");
    free(after);
    remove("/tmp/theme_switcher_test_merge_missing.txt");

    remove(scratch);

    printf("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
