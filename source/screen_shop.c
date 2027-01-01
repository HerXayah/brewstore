// SPDX-License-Identifier: MIT
// Drawing the shop: cards, list rows, buttons and the details panel.
#include "app.h"
#include "catalog_messages.h"

void draw_loading(Ui* ui, const char* message) {
    app_log("loading: %s", message);
    if (!ui)
        return;
    ui_begin(ui);
    ui_clear(ui, COLOR_BACKGROUND);
    ui_rect(ui, 0, 0, UI_WIDTH, 56, COLOR_PANEL);
    ui_text(ui, 24, 14, "brewstore", 24, COLOR_TEXT);
    ui_text(ui, 24 + ui_text_width(ui, "brewstore", 24) + 10, 27,
            "Codename LisaImai", 9, COLOR_MUTED);
    ui_text(ui, 24, 300, message, 18, COLOR_MUTED);
    ui_end(ui);
}

void draw_card(Ui* ui, const HbPackage* package, int x, int y, bool selected,
                      bool marked) {
    const int width = 276;
    const int height = 248;
    if (selected) {
        ui_rect(ui, x - 2, y - 2, width + 4, height + 4, COLOR_ACCENT);
        ui_rect(ui, x, y, width, height, COLOR_CARD_HOVER);
    } else {
        ui_rect(ui, x, y, width, height, COLOR_CARD);
    }

    if (marked) {
        ui_rect(ui, x + width - 30, y + 10, 20, 20, COLOR_ACCENT);
        ui_text(ui, x + width - 25, y + 11, "*", 16, COLOR_BACKGROUND);
    }

    const int icon_size = CARD_ICON_SIZE;
    const int icon_x = x + (width - icon_size) / 2;
    const int icon_y = y + 18;
    ui_rect(ui, icon_x, icon_y, icon_size, icon_size, COLOR_PANEL);
    const CachedIcon* icon = icon_for(package);
    if (icon) {
        ui_image(ui, icon_x, icon_y, icon_size, icon_size,
                 icon->pixels, icon->width, icon->height);
    } else {
        char initial[2] = { package->title[0] ? package->title[0] : '?', '\0' };
        const int initial_width = ui_text_width(ui, initial, 44);
        ui_text(ui, icon_x + (icon_size - initial_width) / 2, icon_y + 24,
                initial, 44, COLOR_MUTED);
    }

    ui_text_truncated(ui, x + 14, y + 130, package->title, 19, COLOR_TEXT, width - 28);
    ui_text_truncated(ui, x + 14, y + 157, package->author, 13, COLOR_MUTED, width - 28);
    ui_text_truncated(ui, x + 14, y + 181, display_version(package), 12, COLOR_MUTED,
                      width - 28);

    if (package->size_known) {
        char size[32];
        snprintf(size, sizeof(size), "%.1f MB", (double)package->size / (1024.0 * 1024.0));
        ui_text(ui, x + 14, y + 216, size, 13, COLOR_MUTED);
    }

    {
        const InstalledState* state = package_state(package);
        if (state && state->installed) {
            const char* label = state->update ? "Update" : "Installed";
            const int label_width = ui_text_width(ui, label, 13);
            ui_text(ui, x + width - 14 - label_width, y + 216, label, 13,
                    state->update ? COLOR_ACCENT : COLOR_GREEN);
        }
    }
}

void draw_scrollbar(Ui* ui, int first, int visible, int total) {
    if (total <= visible)
        return;
    const int x = 912, y = 76, width = 8, height = 568;
    int thumb_height = height * visible / total;
    if (thumb_height < 24)
        thumb_height = 24;
    int max_first = total - visible;
    if (first > max_first)
        first = max_first;
    if (first < 0)
        first = 0;
    ui_rect(ui, x, y, width, height, COLOR_PANEL);
    const int thumb_y = y + (height - thumb_height) * first / max_first;
    ui_rect(ui, x, thumb_y, width, thumb_height, COLOR_ACCENT);
}

void draw_list_row(Ui* ui, const HbPackage* package, int x, int y, int width,
                          bool selected, bool marked) {
    const int height = 64;
    if (selected) {
        ui_rect(ui, x - 2, y - 2, width + 4, height + 4, COLOR_ACCENT);
        ui_rect(ui, x, y, width, height, COLOR_CARD_HOVER);
    } else {
        ui_rect(ui, x, y, width, height, COLOR_CARD);
    }

    const int icon_size = 44;
    const int icon_x = x + 10;
    const int icon_y = y + 10;
    ui_rect(ui, icon_x, icon_y, icon_size, icon_size, COLOR_PANEL);
    const CachedIcon* icon = icon_for(package);
    if (icon) {
        ui_image(ui, icon_x, icon_y, icon_size, icon_size,
                 icon->pixels, icon->width, icon->height);
    } else {
        char initial[2] = { package->title[0] ? package->title[0] : '?', '\0' };
        const int initial_width = ui_text_width(ui, initial, 20);
        ui_text(ui, icon_x + (icon_size - initial_width) / 2, icon_y + 12,
                initial, 20, COLOR_MUTED);
    }

    const int text_x = x + 66;
    const int text_width = width - 78;
    ui_text_truncated(ui, text_x, y + 8, package->title, 16, COLOR_TEXT, text_width - 100);
    char meta[96];
    if (package->size_known)
        snprintf(meta, sizeof(meta), "%.1f MB   %s",
                 (double)package->size / (1024.0 * 1024.0), display_version(package));
    else
        snprintf(meta, sizeof(meta), "%s", display_version(package));
    const int meta_width = ui_text_width(ui, meta, 11);
    const int author_room = meta_width + 16 > 100 ? meta_width + 16 : 100;
    ui_text_truncated(ui, text_x, y + 31, package->author, 11, COLOR_MUTED,
                      text_width - author_room);
    ui_text(ui, x + width - 12 - meta_width, y + 42, meta, 11, COLOR_MUTED);

    const InstalledState* state = package_state(package);
    if (state && state->installed) {
        const char* label = state->update ? "Update" : "Installed";
        const int label_width = ui_text_width(ui, label, 12);
        ui_text(ui, x + width - 12 - label_width, y + 10, label, 12,
                state->update ? COLOR_ACCENT : COLOR_GREEN);
    }
    if (marked)
        ui_text(ui, x + width - 14, y + 28, "*", 14, COLOR_ACCENT);
}

const ButtonTheme* current_button_theme(void) {
    int theme = g_settings.button_theme;
    if (theme < 0 || theme >= BUTTON_THEME_COUNT)
        theme = DEFAULT_BUTTON_THEME;
    return &kButtonThemes[theme];
}

/* Horizontal stripes, then the hoist triangle: its base is the left edge and
 * its tip reaches two thirds of the height in, as on a 1:2 flag. */
void fill_button_theme(Ui* ui, const ButtonTheme* style, int x, int y,
                              int width, int height) {
    for (int i = 0; i < style->count; i++) {
        const int top = y + height * i / style->count;
        const int bottom = y + height * (i + 1) / style->count;
        ui_rect(ui, x, top, width, bottom - top, style->colors[i]);
    }
    if (!style->hoist || height <= 0)
        return;
    const int tip = height * 2 / 3 < width ? height * 2 / 3 : width;
    for (int row = 0; row < height; row++) {
        const int from_middle = 2 * row + 1 - height; /* in half rows */
        const int distance = from_middle < 0 ? -from_middle : from_middle;
        const int length = tip * (height - distance) / height;
        if (length > 0)
            ui_rect(ui, x, y + row, length, 1, style->hoist);
    }
}

const char* button_theme_name(int theme) {
    if (theme < 0 || theme >= BUTTON_THEME_COUNT)
        theme = DEFAULT_BUTTON_THEME;
    return kButtonThemes[theme].name;
}

void draw_primary_button(Ui* ui, int x, int y, int width, int height,
                               const char* label) {
    const ButtonTheme* style = current_button_theme();
    fill_button_theme(ui, style, x, y, width, height);
    const int text_width = ui_text_width(ui, label, 15);
    const int text_x = x + (width - text_width) / 2;
    const int text_y = y + 13;
    unsigned brightest = 0;
    for (int i = 0; i < style->count; i++) {
        const u32 c = style->colors[i];
        const unsigned r = c & 0xff, g = (c >> 8) & 0xff, b = (c >> 16) & 0xff;
        const unsigned luma = 299 * r + 587 * g + 114 * b;
        if (luma > brightest)
            brightest = luma;
    }
    const u32 text_color = brightest > 170000
                               ? RGBA8(12, 14, 18, 255)
                               : RGBA8(255, 255, 255, 255);
    ui_text(ui, text_x, text_y, label, 15, text_color);
}

bool readme_for(HbPackage* package) {
    if (!package->readme_fallback)
        return package->description[0] != '\0';
    const bool placeholder = strstr(package->description, "added for testing.") != NULL;
    if (package->description[0] && !placeholder)
        return true;
    char cache[512];
    snprintf(cache, sizeof(cache), README_DIR "/%s.txt", package->name);
    struct stat cached_status;
    if (stat(cache, &cached_status) == 0) {
        if (placeholder) {
            remove(cache);
        } else if (cached_status.st_size <= 1) {
            return false;
        }
    }
    char description[sizeof(package->description)];
    char error[128];
    if (readme_description(package->url, package->branch, cache, description,
                           sizeof(description), error, sizeof(error)) == 0) {
        snprintf(package->description, sizeof(package->description), "%s", description);
        return true;
    }
    if (placeholder)
        snprintf(package->description, sizeof(package->description), "No README description.");
    return false;
}

void draw_shop(Ui* ui) {
    if (!ui)
        return;
    ui_begin(ui);
    ui_clear(ui, COLOR_BACKGROUND);
    draw_shop_content(ui);
    ui_end(ui);
    icon_prefetch_ensure();
}

void draw_shop_content(Ui* ui) {
    const int visible = visible_count();
    HbPackage* selected = visible ? visible_package(g_selected) : NULL;
    static char logged_selection[sizeof(selected->name)];
    if (selected && strcmp(selected->name, logged_selection) != 0) {
        snprintf(logged_selection, sizeof(logged_selection), "%s", selected->name);
        app_log("shop: selected %s (%d of %d, page %d)", selected->name, g_selected + 1,
                visible, g_scroll_page + 1);
    }
    if (selected)
        readme_for(selected);
    const int page_size = view_page_size();
    const int first = g_scroll_page * page_size;
    if (visible) {
        for (int slot = 0; slot < page_size; slot++) {
            const int index = first + slot;
            HbPackage* package = index < visible ? visible_package(index) : NULL;
            if (package)
                icon_for(package);
        }
    }
    ui_rect(ui, 0, 0, UI_WIDTH, 56, COLOR_PANEL);
    ui_text(ui, 24, 14, "brewstore", 24, COLOR_TEXT);
    ui_text(ui, 24 + ui_text_width(ui, "brewstore", 24) + 10, 27,
            "Codename LisaImai", 9, COLOR_MUTED);
    char filter_label[192];
    if (g_category == HBPKG_CAT_ALL)
        snprintf(filter_label, sizeof(filter_label), "%s · %s", filter_name(), sort_name());
    else
        snprintf(filter_label, sizeof(filter_label), "%s · %s · %s",
                 filter_name(), category_name(), sort_name());
    const int filter_width = ui_text_width(ui, filter_label, 13);
    int filter_x = UI_WIDTH - 32 - filter_width;
    if (filter_x < 360)
        filter_x = 360;
    ui_text_truncated(ui, filter_x, 25, filter_label, 13, COLOR_ACCENT,
                      UI_WIDTH - 24 - filter_x);
    if (g_search[0]) {
        char search_label[192];
        snprintf(search_label, sizeof(search_label), "Search: %s", g_search);
        const int min_search_x = 300;
        const int available = filter_x - 16 - min_search_x;
        if (available >= 40) {
            int search_width = ui_text_width(ui, search_label, 13);
            if (search_width > available)
                search_width = available;
            ui_text_truncated(ui, filter_x - 16 - search_width, 25, search_label,
                              13, COLOR_TEXT, search_width);
        }
    }

    if (!g_manifest.count) {
        ui_text(ui, 24, 104, "Nothing here yet", 26, COLOR_TEXT);
        ui_text(ui, 24, 146, catalog_empty_instructions(), 16, COLOR_MUTED);
        ui_text(ui, 24, 174, REPOS_PATH, 13, COLOR_ACCENT);
    } else if (!selected) {
        ui_text(ui, 24, 104, "Nothing matches this filter", 26, COLOR_TEXT);
        ui_text(ui, 24, 146, "Press Y to change filter.", 16, COLOR_MUTED);
    } else {
        if (g_list_view) {
            for (int slot = 0; slot < LIST_VISIBLE_COUNT; slot++) {
                const int index = first + slot;
                if (index >= visible)
                    break;
                HbPackage* package = visible_package(index);
                if (!package)
                    break;
                draw_list_row(ui, package, 24, 76 + slot * 64, 872,
                              index == g_selected, is_marked(package));
            }
        } else {
            for (int slot = 0; slot < VISIBLE_COUNT; slot++) {
                const int index = first + slot;
                if (index >= visible)
                    break;
                HbPackage* package = visible_package(index);
                if (!package)
                    break;
                const int column = slot % VISIBLE_COLUMNS;
                const int row = slot / VISIBLE_COLUMNS;
                draw_card(ui, package, 32 + column * 292,
                          76 + row * 264, index == g_selected, is_marked(package));
            }
        }
        draw_scrollbar(ui, first, page_size, visible);

        ui_rect(ui, 936, 76, 312, 568, COLOR_PANEL);

        ui_text_truncated(ui, 958, 100, selected->title, 25, COLOR_TEXT, 268);
        ui_text_truncated(ui, 958, 136, selected->author, 14, COLOR_MUTED, 268);
        {
            const InstalledState* selected_state = package_state(selected);
            if (selected_state && selected_state->installed) {
                ui_text(ui, 958, 164, selected_state->update ? "Update available" : "Installed",
                        14, selected_state->update ? COLOR_ACCENT : COLOR_GREEN);
            }
        }
        {
            const InstalledState* selected_state = package_state(selected);
            const bool installed = selected_state && selected_state->installed;
            char version[64] = "";
            char hash[65];
            char file[512];
            unsigned long long installed_at = 0;
            unsigned long long updated_at = 0;
            const bool have_state = installed &&
                read_state(selected, version, sizeof(version), hash, sizeof(hash),
                           file, sizeof(file), &installed_at, &updated_at);

            char line[128];
            snprintf(line, sizeof(line), "Available  %s", display_version(selected));
            ui_text_truncated(ui, 958, 188, line, 14, COLOR_MUTED, 268);

            int description_y = 236;
            if (installed) {
                snprintf(line, sizeof(line), "Installed  %s",
                         have_state && version[0] ? version : "(external)");
                ui_text_truncated(ui, 958, 210, line, 14, COLOR_MUTED, 268);

                const unsigned long long when = updated_at ? updated_at : installed_at;
                if (when) {
                    char date[64];
                    format_installed_time(when, date, sizeof(date));
                    snprintf(line, sizeof(line), "Updated    %s", date);
                    ui_text_truncated(ui, 958, 232, line, 12, COLOR_MUTED, 268);
                }
                description_y = 260;
            }

            ui_markdown_wrap(ui, 958, description_y, selected->description, 15, COLOR_TEXT,
                             268, 7, 21);
        }

        ui_text_truncated(ui, 958, 522, selected->target, 12, COLOR_MUTED, 268);
        const int button_y = 556;
        const InstalledState* selected_state = package_state(selected);
        const bool selected_installed = selected_state && selected_state->installed;
        const bool selected_update = selected_state && selected_state->update;
        const char* primary_label = selected_installed
                                       ? (selected_update ? "A  Update" : "A  Reinstall")
                                       : "A  Install";
        draw_primary_button(ui, 958, button_y, 268, 42, primary_label);
    }

    ui_rect(ui, 0, 660, UI_WIDTH, 60, COLOR_PANEL);
    if (g_status[0]) {
        ui_text_truncated(ui, 24, 670, g_status, 14, COLOR_TEXT, UI_WIDTH - 48);
        ui_text_truncated(ui, 24, 696,
                          "A install   L select   X menu   - view   Y filter   L3 search   RS versions   ZL settings   B exit",
                          12, COLOR_MUTED, UI_WIDTH - 48);
    } else {
        ui_text_truncated(ui, 24, 682,
                          "A install   L select   X menu   - view   Y filter   L3 search   RS versions   ZL settings   B exit",
                          13, COLOR_MUTED, UI_WIDTH - 48);
    }

}

void draw_theme_bar(Ui* ui, int x, int y, int width, int height) {
    if (width <= 0)
        return;
    fill_button_theme(ui, current_button_theme(), x, y, width, height);
}
