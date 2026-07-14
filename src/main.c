#define AP_IMPLEMENTATION
#include "apostrophe.h"
#define AP_WIDGETS_IMPLEMENTATION
#include "apostrophe_widgets.h"
#define PAKKIT_UI_IMPLEMENTATION
#include "pakkit_ui.h"

#include "theme_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define APP_VERSION "v0.1.0"

enum { MENU_SAVE, MENU_RESTORE, MENU_MANAGE, MENU_ABOUT, MENU_COUNT };

static const char *env_or(const char *name, const char *fallback) {
    const char *v = getenv(name);
    return (v && v[0]) ? v : fallback;
}

/* NextUI sets these on every pak launch; the fallbacks only matter for ad
 * hoc manual testing off-device. */
static const char *sdcard_root(void) {
    return env_or("SDCARD_PATH", "/mnt/SDCARD");
}

static const char *shared_userdata(void) {
    return env_or("SHARED_USERDATA_PATH", "/mnt/SDCARD/.userdata/shared");
}

static void format_timestamp(time_t t, char *out, size_t out_size) {
    if (t <= 0) {
        snprintf(out, out_size, "unknown date");
        return;
    }
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(out, out_size, "%Y-%m-%d %H:%M", &tmv);
}

static void run_save_flow(void) {
    pakkit_keyboard_opts kopts = {0};
    kopts.prompt = "Name this theme";

    pakkit_keyboard_result kres;
    if (pakkit_keyboard("", &kopts, &kres) != AP_OK) return; /* cancelled */

    char sanitized[THEME_STORE_NAME_MAX];
    if (theme_store_sanitize_name(kres.text, sanitized, sizeof(sanitized)) != 0) {
        pakkit_message("Please enter a name using letters, numbers, spaces, - or _.", "OK");
        return;
    }

    if (theme_store_slot_exists(shared_userdata(), sanitized)) {
        char msg[256];
        snprintf(msg, sizeof(msg), "A theme named \"%s\" already exists. Overwrite it?", sanitized);
        if (!pakkit_confirm(msg, "Overwrite", "Cancel")) return;
    }

    pakkit_loading("Saving theme...");
    int rc = theme_store_save(sdcard_root(), shared_userdata(), kres.text);

    pakkit_message(rc == 0 ? "Theme saved." : "Could not save the theme. Check the log for details.",
                   "OK");
}

static void run_restore_flow(void) {
    theme_slot_info slots[THEME_STORE_MAX_SLOTS];
    int n = theme_store_list(shared_userdata(), slots, THEME_STORE_MAX_SLOTS);
    if (n <= 0) {
        pakkit_message("No saved themes yet. Use \"Save current theme\" first.", "OK");
        return;
    }

    pakkit_list_item items[THEME_STORE_MAX_SLOTS];
    for (int i = 0; i < n; i++) {
        items[i].label = slots[i].display_name;
    }

    pakkit_hint hints[] = {
        {.button = "B", .label = "Back"},
        {.button = "A", .label = "Restore"},
    };

    pakkit_list_opts opts = {0};
    opts.title = "Restore a theme";
    opts.hints = hints;
    opts.hint_count = 2;

    pakkit_list_result result;
    int rc = pakkit_list(&opts, items, n, &result);
    if (rc != AP_OK || result.selected_index < 0) return;

    char msg[256];
    snprintf(msg, sizeof(msg), "Restore \"%s\"? This will change your font, colors, and backgrounds.",
             slots[result.selected_index].display_name);
    if (!pakkit_confirm(msg, "Restore", "Cancel")) return;

    pakkit_loading("Restoring theme...");
    rc = theme_store_restore(sdcard_root(), shared_userdata(),
                              slots[result.selected_index].slot_dir_name);

    pakkit_message(rc == 0 ? "Theme restored."
                            : "Could not restore the theme. Check the log for details.",
                   "OK");
}

static void run_manage_flow(void) {
    for (;;) {
        theme_slot_info slots[THEME_STORE_MAX_SLOTS];
        int n = theme_store_list(shared_userdata(), slots, THEME_STORE_MAX_SLOTS);
        if (n <= 0) {
            pakkit_message("No saved themes yet.", "OK");
            return;
        }

        pakkit_list_item items[THEME_STORE_MAX_SLOTS];
        char labels[THEME_STORE_MAX_SLOTS][192];
        for (int i = 0; i < n; i++) {
            char when[64];
            format_timestamp(slots[i].saved_at, when, sizeof(when));
            snprintf(labels[i], sizeof(labels[i]), "%s  (%s)", slots[i].display_name, when);
            items[i].label = labels[i];
        }

        pakkit_hint hints[] = {
            {.button = "B", .label = "Back"},
            {.button = "A", .label = "Delete"},
        };

        pakkit_list_opts opts = {0};
        opts.title = "Manage themes";
        opts.hints = hints;
        opts.hint_count = 2;

        pakkit_list_result result;
        int rc = pakkit_list(&opts, items, n, &result);
        if (rc != AP_OK || result.selected_index < 0) return;

        char msg[256];
        snprintf(msg, sizeof(msg), "Delete theme \"%s\"? This cannot be undone.",
                 slots[result.selected_index].display_name);
        if (!pakkit_confirm(msg, "Delete", "Cancel")) continue;

        theme_store_delete_slot(shared_userdata(), slots[result.selected_index].slot_dir_name);
    }
}

static void run_about_screen(void) {
    pakkit_info_pair info[] = {
        {.key = "Version", .value = APP_VERSION},
        {.key = "Captures", .value = "Font, colors, backgrounds"},
        {.key = "Storage", .value = ".userdata/shared/theme-switcher"},
    };
    const char *credits[] = {
        "Theme Switcher for NextUI",
        "Built with Apostrophe + PakKit",
    };

    pakkit_detail_opts opts = {0};
    opts.title = "About";
    opts.subtitle = "Theme Switcher";
    opts.info = info;
    opts.info_count = 3;
    opts.credits = credits;
    opts.credit_count = 2;

    pakkit_detail_screen(&opts);
}

int main(void) {
    ap_config cfg = {0};
    cfg.window_title = "Theme Switcher";
    cfg.font_path = AP_PLATFORM_IS_DEVICE ? NULL : "third_party/apostrophe/res/font.ttf";
    cfg.log_path = ap_resolve_log_path("theme-switcher");
    cfg.is_nextui = AP_PLATFORM_IS_DEVICE;

    if (ap_init(&cfg) != AP_OK) {
        fprintf(stderr, "theme-switcher: failed to initialize Apostrophe\n");
        return 1;
    }

    for (;;) {
        pakkit_menu_item items[MENU_COUNT] = {
            {.label = "Save current theme"},
            {.label = "Restore a theme"},
            {.label = "Manage themes"},
            {.label = "About"},
        };

        pakkit_menu_result result;
        int rc = pakkit_menu("Theme Switcher", items, MENU_COUNT, &result);
        if (rc != AP_OK || result.selected_index < 0) break; /* B on the main menu exits the pak */

        switch (result.selected_index) {
            case MENU_SAVE:    run_save_flow();    break;
            case MENU_RESTORE: run_restore_flow(); break;
            case MENU_MANAGE:  run_manage_flow();  break;
            case MENU_ABOUT:   run_about_screen(); break;
        }
    }

    ap_quit();
    return 0;
}
