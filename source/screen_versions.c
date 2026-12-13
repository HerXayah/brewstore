// SPDX-License-Identifier: MIT
// The Versions screen: a package's releases to choose from.
#include "app.h"

void format_age(unsigned long long published, char* out, size_t out_size) {
    if (!published) {
        snprintf(out, out_size, "released unknown");
        return;
    }
    const unsigned long long now = (unsigned long long)time(NULL);
    const unsigned long long age = now > published ? now - published : 0;
    if (age < 3600) {
        snprintf(out, out_size, "released %llu min ago", age / 60);
    } else if (age < 86400) {
        snprintf(out, out_size, "released %llu h ago", age / 3600);
    } else {
        snprintf(out, out_size, "released %llu days ago", age / 86400);
    }
}

int first_stable_version(void) {
    for (int i = 0; i < g_version_count; i++)
        if (!g_version_choices[i].prerelease)
            return i;
    return 0;
}

void draw_versions(Ui* ui) {
    if (!ui)
        return;
    ui_begin(ui);
    ui_clear(ui, COLOR_BACKGROUND);
    ui_rect(ui, 0, 0, UI_WIDTH, 56, COLOR_PANEL);
    ui_text(ui, 24, 14, "Versions", 24, COLOR_TEXT);
    if (g_version_package)
        ui_text_truncated(ui, 24, 70, g_version_package->title, 17, COLOR_MUTED,
                          UI_WIDTH - 48);
    for (int slot = 0; slot < VERSION_VISIBLE_ROWS; slot++) {
        const int index = g_version_scroll + slot;
        if (index >= g_version_count)
            break;
        const int y = 104 + slot * 64;
        const bool selected = index == g_version_selected;
        if (selected)
            ui_rect(ui, 20, y - 4, UI_WIDTH - 40, 60, COLOR_CARD_HOVER);
        if (g_version_choices[index].prerelease)
            ui_text(ui, 34, y, g_version_choices[index].tag, 18, COLOR_ACCENT);
        else
            ui_text_truncated(ui, 34, y, g_version_choices[index].tag, 18, COLOR_TEXT,
                              UI_WIDTH - 240);
        char age[64];
        format_age(g_version_choices[index].published, age, sizeof(age));
        char meta[192];
        if (g_version_choices[index].prerelease)
            snprintf(meta, sizeof(meta), "pre-release   %s", age);
        else
            snprintf(meta, sizeof(meta), "%s", age);
        ui_text_truncated(ui, 34, y + 24, meta, 12, COLOR_MUTED, UI_WIDTH - 240);
        ui_text_truncated(ui, 34, y + 42, g_version_choices[index].asset, 11, COLOR_MUTED,
                          UI_WIDTH - 240);
        if (selected) {
            const int action_width = 200;
            const int action_x = UI_WIDTH - action_width;
            const int install_width = ui_text_width(ui, "A install", 13);
            ui_text(ui, action_x + (action_width - install_width) / 2, y + 20,
                    "A install", 13, COLOR_ACCENT);
        }
    }
    ui_rect(ui, 0, 660, UI_WIDTH, 60, COLOR_PANEL);
    ui_text(ui, 24, 682, "Up/down select   A install   B back", 13, COLOR_MUTED);
    ui_end(ui);
}
