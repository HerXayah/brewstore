// SPDX-License-Identifier: MIT
// The Settings screen and the settings it changes.
#include "app.h"

void log_settings(void) {
    app_log("settings: installPath=%s proxy=%s theme=%d listView=%d dangerous=%d "
            "animations=%d muteKaihenWarning=%d logging=%d",
            g_settings.default_install_path, g_settings.download_proxy,
            g_settings.button_theme, g_settings.list_view, g_settings.dangerous,
            g_settings.animations, g_settings.mute_kaihen_warning, g_settings.logging);
}

void draw_settings(Ui* ui) {
    if (!ui)
        return;
    if (g_setting_row > SETTING_ROW_LAST)
        g_setting_row = SETTING_ROW_LAST;

    ui_begin(ui);
    ui_clear(ui, COLOR_BACKGROUND);
    ui_rect(ui, 0, 0, UI_WIDTH, 56, COLOR_PANEL);
    ui_text(ui, 24, 14, "Settings", 24, COLOR_TEXT);

    if (g_setting_row == 0)
        ui_rect(ui, 24, 88, UI_WIDTH - 48, 62, COLOR_CARD_HOVER);
    ui_text(ui, 40, 98, "Default install path", 17, COLOR_TEXT);
    if (strcmp(install_root(), g_settings.default_install_path) == 0) {
        ui_text_truncated(ui, 40, 124, g_settings.default_install_path, 15, COLOR_ACCENT,
                          UI_WIDTH - 80);
    } else {
        char path[320];
        snprintf(path, sizeof(path), "%.200s (sdmc:/switch with stock hbmenu)",
                 g_settings.default_install_path);
        ui_text_truncated(ui, 40, 124, path, 15, COLOR_MUTED, UI_WIDTH - 80);
    }

    if (g_setting_row == 1)
        ui_rect(ui, 24, 156, UI_WIDTH - 48, 62, COLOR_CARD_HOVER);
    ui_text(ui, 40, 166, "Download proxy", 17, COLOR_TEXT);
    ui_text_truncated(ui, 40, 192,
                      g_settings.download_proxy[0] ? g_settings.download_proxy : "(none)",
                      15, g_settings.download_proxy[0] ? COLOR_ACCENT : COLOR_MUTED,
                      UI_WIDTH - 80);

    if (g_setting_row == 2)
        ui_rect(ui, 24, 224, UI_WIDTH - 48, 62, COLOR_CARD_HOVER);
    ui_text(ui, 40, 234, "Button theme", 17, COLOR_TEXT);
    ui_text(ui, 40, 260, button_theme_name(g_settings.button_theme), 15,
            COLOR_ACCENT);

    if (g_setting_row == 3)
        ui_rect(ui, 24, 292, UI_WIDTH - 48, 62, COLOR_CARD_HOVER);
    ui_text(ui, 40, 302, "Be able to do (potentially) dangerous shite", 17, COLOR_TEXT);
    ui_text(ui, 40, 328, g_settings.dangerous
                             ? "On: ignores SHA-256 mismatches, removes libraries apps still need"
                             : "Off", 15,
            g_settings.dangerous ? COLOR_ACCENT : COLOR_MUTED);

    if (g_setting_row == 4)
        ui_rect(ui, 24, 360, UI_WIDTH - 48, 62, COLOR_CARD_HOVER);
    ui_text(ui, 40, 370, "Animations", 17, COLOR_TEXT);
    ui_text(ui, 40, 396, g_settings.animations ? "On" : "Off", 15,
            g_settings.animations ? COLOR_ACCENT : COLOR_MUTED);

    if (g_setting_row == 5)
        ui_rect(ui, 24, 428, UI_WIDTH - 48, 62, COLOR_CARD_HOVER);
    ui_text(ui, 40, 438, "Logging mode", 17, COLOR_TEXT);
    ui_text(ui, 40, 464, g_settings.logging ? "On: logs everything to " APP_LOG_PATH : "Off",
            15, g_settings.logging ? COLOR_ACCENT : COLOR_MUTED);

    if (g_setting_row == 6)
        ui_rect(ui, 24, 496, UI_WIDTH - 48, 62, COLOR_CARD_HOVER);
    ui_text(ui, 40, 506, "Clear catalog cache", 17, COLOR_TEXT);
    ui_text(ui, 40, 532, "Delete downloaded manifests and refresh", 13, COLOR_MUTED);

    /* Which hbmenu was found: the stock one, or brewstore's fork. */
    ui_text(ui, 24, 638, g_hbmenu_fork ? "clownce" : "official", 12, COLOR_MUTED);

    ui_rect(ui, 0, 660, UI_WIDTH, 60, COLOR_PANEL);
    if (g_status[0])
        ui_text_truncated(ui, 24, 670, g_status, 14, COLOR_TEXT, UI_WIDTH - 48);
    ui_text(ui, 24, 696, "ZR repositories   A edit/change   B close", 13, COLOR_MUTED);
    ui_end(ui);
}

void cycle_button_theme(int delta) {
    const int previous = g_settings.button_theme;
    int position = 0;
    for (int i = 0; i < BUTTON_THEME_COUNT; i++) {
        if (button_theme_order[i] == previous)
            position = i;
    }
    position = (position + (delta < 0 ? BUTTON_THEME_COUNT - 1 : 1)) % BUTTON_THEME_COUNT;
    const int next = button_theme_order[position];
    g_settings.button_theme = next;
    char error[128] = {0};
    if (settings_save(SETTINGS_PATH, &g_settings, error, sizeof(error)) != 0) {
        g_settings.button_theme = previous;
        set_status("Could not save settings: %s", error);
    } else {
        set_status("Button theme: %s.", button_theme_name(next));
    }
    draw_settings(g_ui);
}

void clear_catalog_cache(void) {
    path_remove_tree(REPO_CACHE_DIR);
    path_mkdirs(REPO_CACHE_DIR);
    refresh_catalogs(true);
    set_status("Catalog cache cleared.");
    draw_settings(g_ui);
}

void toggle_animations(void) {
    const bool previous = g_settings.animations;
    g_settings.animations = !previous;
    char error[128] = {0};
    if (settings_save(SETTINGS_PATH, &g_settings, error, sizeof(error)) != 0) {
        g_settings.animations = previous;
        set_status("Could not save settings: %s", error);
    } else {
        set_status("Animations: %s.", g_settings.animations ? "On" : "Off");
    }
    draw_settings(g_ui);
}

void toggle_logging(void) {
    const bool previous = g_settings.logging;
    g_settings.logging = !previous;
    char error[128] = {0};
    if (settings_save(SETTINGS_PATH, &g_settings, error, sizeof(error)) != 0) {
        g_settings.logging = previous;
        set_status("Could not save settings: %s", error);
    } else {
        if (g_settings.logging) {
            app_log_enable(true);
            app_log("==== logging mode turned on ====");
            log_settings();
        } else {
            app_log("==== logging mode turned off ====");
            app_log_enable(false);
        }
        set_status("Logging mode: %s.", g_settings.logging ? "On" : "Off");
    }
    draw_settings(g_ui);
}

void toggle_dangerous(void) {
    const bool previous = g_settings.dangerous;
    g_settings.dangerous = !previous;
    char error[128] = {0};
    if (settings_save(SETTINGS_PATH, &g_settings, error, sizeof(error)) != 0) {
        g_settings.dangerous = previous;
        set_status("Could not save settings: %s", error);
    } else {
        set_status("(Potentially) dangerous shite: %s.", g_settings.dangerous ? "On" : "Off");
    }
    draw_settings(g_ui);
}

void edit_default_path(void) {
    char path[256];
    if (!prompt_text("Default install path", "Folder under sdmc:/switch or sdmc:/brewstore",
                     g_settings.default_install_path, path, sizeof(path))) {
        set_status("Path edit cancelled.");
        draw_settings(g_ui);
        return;
    }
    size_t path_length = strlen(path);
    while (path_length > 12 && path[path_length - 1] == '/')
        path[--path_length] = '\0';
    if (!settings_valid_path(path)) {
        set_status("Path must be under sdmc:/switch or sdmc:/brewstore.");
        draw_settings(g_ui);
        return;
    }
    char error[128] = {0};
    snprintf(g_settings.default_install_path, sizeof(g_settings.default_install_path),
             "%s", path);
    if (settings_save(SETTINGS_PATH, &g_settings, error, sizeof(error)) != 0) {
        set_status("Could not save settings: %s", error);
        draw_settings(g_ui);
        return;
    }
    path_mkdirs(g_settings.default_install_path);
    refresh_catalogs(false);
    set_status("Default install path saved.");
    draw_settings(g_ui);
}

void edit_proxy(void) {
    char proxy[256];
    if (!prompt_text("Download proxy", "URL prefix, or empty to disable",
                     g_settings.download_proxy, proxy, sizeof(proxy))) {
        set_status("Proxy edit cancelled.");
        draw_settings(g_ui);
        return;
    }
    if (!settings_valid_proxy(proxy)) {
        set_status("Proxy must be an https URL or empty.");
        draw_settings(g_ui);
        return;
    }
    char error[128] = {0};
    snprintf(g_settings.download_proxy, sizeof(g_settings.download_proxy), "%s", proxy);
    if (settings_save(SETTINGS_PATH, &g_settings, error, sizeof(error)) != 0) {
        set_status("Could not save settings: %s", error);
        draw_settings(g_ui);
        return;
    }
    http_set_proxy_prefix(g_settings.download_proxy);
    set_status(g_settings.download_proxy[0] ? "Download proxy saved." : "Download proxy disabled.");
    draw_settings(g_ui);
}
