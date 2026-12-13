// SPDX-License-Identifier: MIT
// The "Used by apps" screen of a library package.
#include "app.h"

/* Reads each installed package's NRO now, so apps installed before brewstore
 * tracked libraries are listed (and get their .libs record) too. */
void collect_library_users(const HbPackage* library) {
    g_users_library = library;
    g_user_count = 0;
    g_user_scroll = 0;
    for (int i = 0; i < g_manifest.count && g_user_count < USERS_MAX; i++) {
        const HbPackage* package = &g_manifest.items[i];
        if (package == library || !is_installed(package))
            continue;
        char version[64], hash[65], file[512] = "";
        read_state(package, version, sizeof(version), hash, sizeof(hash),
                   file, sizeof(file), NULL, NULL);
        char nro[512] = "";
        if (!package->provides_count && !nro_for_package(package, file, nro, sizeof(nro)))
            nro[0] = '\0';
        char needs[64][64];
        const int count = record_library_needs(package, nro, needs, 64);
        LibraryUser* user = &g_users[g_user_count];
        user->libraries[0] = '\0';
        for (int n = 0; n < count; n++) {
            for (int p = 0; p < library->provides_count; p++) {
                if (strcmp(needs[n], library->provides[p]) != 0)
                    continue;
                const size_t used = strlen(user->libraries);
                snprintf(user->libraries + used, sizeof(user->libraries) - used, "%s%s",
                         used ? ", " : "", needs[n]);
            }
        }
        if (user->libraries[0]) {
            snprintf(user->title, sizeof(user->title), "%s", package->title);
            g_user_count++;
        }
    }
}

void draw_users(Ui* ui) {
    if (!ui || !g_users_library)
        return;
    ui_begin(ui);
    ui_clear(ui, COLOR_BACKGROUND);
    draw_shop_content(ui);
    ui_rect(ui, 0, 0, UI_WIDTH, UI_HEIGHT, RGBA8(0, 0, 0, 170));

    const int panel_w = 760;
    const int panel_h = 600;
    const int panel_x = (UI_WIDTH - panel_w) / 2;
    const int panel_y = (UI_HEIGHT - panel_h) / 2;
    ui_rect(ui, panel_x, panel_y, panel_w, panel_h, COLOR_PANEL);
    ui_rect(ui, panel_x, panel_y, panel_w, 3, COLOR_ACCENT);
    ui_text(ui, panel_x + 24, panel_y + 20, "Used by apps", 22, COLOR_TEXT);
    char subtitle[192];
    if (g_user_count > USERS_VISIBLE_ROWS) {
        const int last = g_user_scroll + USERS_VISIBLE_ROWS;
        snprintf(subtitle, sizeof(subtitle), "%.95s   %d-%d of %d apps", g_users_library->title,
                 g_user_scroll + 1, last < g_user_count ? last : g_user_count, g_user_count);
    } else {
        snprintf(subtitle, sizeof(subtitle), "%.95s   %d app%s", g_users_library->title,
                 g_user_count, g_user_count == 1 ? "" : "s");
    }
    ui_text_truncated(ui, panel_x + 24, panel_y + 52, subtitle, 14, COLOR_MUTED, panel_w - 48);

    if (!g_user_count)
        ui_text(ui, panel_x + 24, panel_y + 110, "No installed app uses these libraries.", 17,
                COLOR_MUTED);
    for (int slot = 0; slot < USERS_VISIBLE_ROWS; slot++) {
        const int index = g_user_scroll + slot;
        if (index >= g_user_count)
            break;
        const int y = panel_y + 92 + slot * 58;
        ui_rect(ui, panel_x + 16, y - 4, panel_w - 32, 52, COLOR_CARD);
        ui_text_truncated(ui, panel_x + 28, y + 2, g_users[index].title, 17, COLOR_TEXT,
                          panel_w - 56);
        ui_text_truncated(ui, panel_x + 28, y + 26, g_users[index].libraries, 12, COLOR_MUTED,
                          panel_w - 56);
    }
    const char* footer = "Up/down scroll   B close   Lists apps installed with brewstore";
    const int footer_width = ui_text_width(ui, footer, 12);
    ui_text(ui, panel_x + (panel_w - footer_width) / 2, panel_y + panel_h - 26, footer, 12,
            COLOR_MUTED);
    ui_end(ui);
}
