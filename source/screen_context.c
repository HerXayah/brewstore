// SPDX-License-Identifier: MIT
// The X (actions) menu.
#include "app.h"

/* With no package in the list only the list actions (refresh, sort,
 * category) are offered. */
int context_first_option(void) {
    return visible_package(g_selected) ? 0 : 2;
}

/* Library packages have an extra action: the apps that use them. */
int context_option_count(void) {
    const HbPackage* package = visible_package(g_selected);
    return package && package->provides_count ? 6 : 5;
}

void draw_context(Ui* ui) {
    if (!ui)
        return;
    char sort_option[64];
    char category_option[64];
    snprintf(sort_option, sizeof(sort_option), "Sort order: %s", sort_name());
    snprintf(category_option, sizeof(category_option), "Category: %s", category_name());
    const char* options[] = {
        "Install / Update", "Remove", "Refresh catalogs", sort_option, category_option,
        "Used by apps"
    };
    const int first_option = context_first_option();
    const int option_count = context_option_count();
    ui_begin(ui);
    ui_clear(ui, COLOR_BACKGROUND);
    draw_shop_content(ui);
    ui_rect(ui, 0, 0, UI_WIDTH, UI_HEIGHT, RGBA8(0, 0, 0, 170));

    const int panel_w = 480;
    const int panel_h = 300 + (option_count - first_option - 4) * 48;
    const int panel_x = (UI_WIDTH - panel_w) / 2;
    const int panel_y = (UI_HEIGHT - panel_h) / 2;
    ui_rect(ui, panel_x, panel_y, panel_w, panel_h, COLOR_PANEL);
    ui_rect(ui, panel_x, panel_y, panel_w, 3, COLOR_ACCENT);
    const int title_width = ui_text_width(ui, "Actions", 22);
    ui_text(ui, panel_x + (panel_w - title_width) / 2, panel_y + 22,
            "Actions", 22, COLOR_TEXT);
    for (int i = first_option; i < option_count; i++) {
        const int y = panel_y + 72 + (i - first_option) * 48;
        if (i == g_context_selected)
            ui_rect(ui, panel_x + 12, y - 8, panel_w - 24, 40, COLOR_CARD_HOVER);
        const int option_width = ui_text_width(ui, options[i], 17);
        ui_text(ui, panel_x + (panel_w - option_width) / 2, y + 4, options[i], 17,
                i == g_context_selected ? COLOR_TEXT : COLOR_MUTED);
    }
    const char* footer = "A select   B close";
    const int footer_width = ui_text_width(ui, footer, 12);
    ui_text(ui, panel_x + (panel_w - footer_width) / 2, panel_y + panel_h - 24,
            footer, 12, COLOR_MUTED);
    ui_end(ui);
}

void context_action(void) {
    HbPackage* package = visible_package(g_selected);
    switch (g_context_selected) {
        case 0:
            if (!package)
                return;
            g_context_menu = false;
            request_install(package, NULL, NULL);
            return;
        case 1:
            if (!package)
                return;
            g_context_menu = false;
            remove_selected_or_current(package);
            return;
        case 2:
            g_context_menu = false;
            refresh_catalogs(true);
            draw_shop(g_ui);
            return;
        case 3:
            if (g_sort_reverse) {
                g_sort_reverse = false;
                g_sort = (g_sort + 1) % 3;
            } else {
                g_sort_reverse = true;
            }
            invalidate_visible();
            g_selected = 0;
            g_scroll_page = 0;
            clamp_selection();
            draw_context(g_ui);
            return;
        case 4:
            g_category = (g_category + 1) % HBPKG_CAT_COUNT;
            invalidate_visible();
            g_selected = 0;
            g_scroll_page = 0;
            clamp_selection();
            draw_context(g_ui);
            return;
        case 5:
            if (!package)
                return;
            g_context_menu = false;
            draw_loading(g_ui, "Reading installed apps...");
            collect_library_users(package);
            g_users_screen = true;
            draw_users(g_ui);
            return;
        default:
            return;
    }
}
