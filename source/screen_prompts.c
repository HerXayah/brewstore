// SPDX-License-Identifier: MIT
// Popups and the on-screen keyboard prompts.
#include "app.h"

void draw_remove_prompt(Ui* ui) {
    if (!ui)
        return;
    draw_prompt_panel(ui, g_remove_prompt.title, g_remove_prompt.text,
                      g_remove_prompt.can_force ? "Keep it" : "OK",
                      g_remove_prompt.can_force ? "Remove anyway" : NULL,
                      g_remove_prompt.second,
                      g_remove_prompt.can_force ? "Left/Right select   A confirm   B keep"
                                                : "A / B close");
}

/* A popup over the shop with one or two buttons (second NULL: one). */
void draw_prompt_panel(Ui* ui, const char* title, const char* text,
                              const char* first, const char* second, bool second_selected,
                              const char* footer) {
    ui_begin(ui);
    ui_clear(ui, COLOR_BACKGROUND);
    draw_shop_content(ui);
    ui_rect(ui, 0, 0, UI_WIDTH, UI_HEIGHT, RGBA8(0, 0, 0, 170));

    const int panel_w = 720;
    const int panel_h = 330;
    const int panel_x = (UI_WIDTH - panel_w) / 2;
    const int panel_y = (UI_HEIGHT - panel_h) / 2;
    ui_rect(ui, panel_x, panel_y, panel_w, panel_h, COLOR_PANEL);
    ui_rect(ui, panel_x, panel_y, panel_w, 3, COLOR_ACCENT);
    ui_text(ui, panel_x + 28, panel_y + 22, title, 22, COLOR_TEXT);
    ui_text_wrap(ui, panel_x + 28, panel_y + 66, text, 15, COLOR_MUTED, panel_w - 56, 6, 22);

    const char* labels[] = {first, second};
    const int button_w = 300;
    const int button_y = panel_y + panel_h - 92;
    for (int i = 0; i < (second ? 2 : 1); i++) {
        const bool selected = (i == 1) == second_selected;
        const int x = panel_x + 28 + i * (button_w + 64);
        ui_rect(ui, x, button_y, button_w, 46, selected ? COLOR_ACCENT : COLOR_CARD);
        const int width = ui_text_width(ui, labels[i], 17);
        ui_text(ui, x + (button_w - width) / 2, button_y + 13, labels[i], 17,
                selected ? COLOR_TEXT : COLOR_MUTED);
    }
    const int footer_width = ui_text_width(ui, footer, 12);
    ui_text(ui, panel_x + (panel_w - footer_width) / 2, panel_y + panel_h - 26, footer, 12,
            COLOR_MUTED);
    ui_end(ui);
}

void draw_install_prompt(Ui* ui) {
    if (!ui)
        return;
    draw_prompt_panel(ui, "This may be dangerous",
                      "This replaces kaiHEN's own files on the SD card: RO, HEN, the game "
                      "loader and the shared libraries. A broken or mismatched build can stop "
                      "kaiHEN or homebrew from starting until the PC launcher copies its "
                      "kaiHEN again. Install only if you know what you are doing.",
                      "OK", "Don't remind me", g_install_prompt.second,
                      "A install   Y don't remind me   B cancel");
}

bool prompt_text(const char* header, const char* guide, const char* initial,
                        char* out, size_t out_size) {
    SwkbdConfig config;
    if (R_FAILED(swkbdCreate(&config, 0)))
        return false;
    swkbdConfigMakePresetDefault(&config);
    swkbdConfigSetHeaderText(&config, header);
    swkbdConfigSetGuideText(&config, guide);
    swkbdConfigSetInitialText(&config, initial);
    swkbdConfigSetStringLenMax(&config, 511);

    char text[512] = {0};
    const Result rc = swkbdShow(&config, text, sizeof(text));
    swkbdClose(&config);
    if (R_FAILED(rc))
        return false;

    HidKeyboardState keyboard;
    memset(&keyboard, 0, sizeof(keyboard));
    hidGetKeyboardStates(&keyboard, 1);
    memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));

    char* start = text;
    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n')
        start++;
    char* end = start + strlen(start);
    while (end > start && (end[-1] == ' ' || end[-1] == '\t' ||
                          end[-1] == '\r' || end[-1] == '\n'))
        end--;
    *end = '\0';
    if (strlen(start) >= out_size)
        return false;
    strcpy(out, start);
    return true;
}

void edit_search(void) {
    char query[sizeof(g_search)];
    if (!prompt_text("Search apps", "App name or title; empty clears",
                     g_search, query, sizeof(query))) {
        set_status("Search cancelled.");
        draw_shop(g_ui);
        return;
    }
    snprintf(g_search, sizeof(g_search), "%s", query);
    invalidate_visible();
    g_selected = 0;
    g_scroll_page = 0;
    clamp_selection();
    if (g_search[0])
        set_status("Search: %s", g_search);
    else
        set_status("Search cleared.");
    draw_shop(g_ui);
}
