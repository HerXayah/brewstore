// SPDX-License-Identifier: MIT
// The repository manager screen: enable, disable, add repositories and the test repo.
#include "app.h"

int test_repo_present(void) {
    return access(TEST_REPO_PATH, F_OK) == 0;
}

int repo_entry_count(void) {
    return g_repos.count + test_repo_present();
}

void format_file_time(const char* path, char* out, size_t out_size) {
    struct stat status;
    if (stat(path, &status) != 0) {
        snprintf(out, out_size, "Updated never");
        return;
    }
    struct tm parts;
    if (!localtime_r(&status.st_mtime, &parts)) {
        snprintf(out, out_size, "Updated unknown");
        return;
    }
    char date[32];
    strftime(date, sizeof(date), "%Y-%m-%d %H:%M", &parts);
    snprintf(out, out_size, "Updated %s", date);
}

void draw_repo_manager(Ui* ui) {
    if (!ui)
        return;
    ui_begin(ui);
    ui_clear(ui, COLOR_BACKGROUND);

    ui_rect(ui, 0, 0, UI_WIDTH, 56, COLOR_PANEL);
    ui_text(ui, 24, 14, "Repositories", 24, COLOR_TEXT);

    const int entries = repo_entry_count();
    if (!entries) {
        ui_text(ui, 24, 100, "No repositories.", 20, COLOR_TEXT);
        ui_text(ui, 24, 132, "Press R on the shop screen to add one.", 15, COLOR_MUTED);
    } else {
        for (int row = 0; row < REPO_VISIBLE_ROWS; row++) {
            const int i = g_repo_scroll + row;
            if (i >= entries)
                break;
            const int y = 80 + row * 52;
            if (i == g_repo_selected)
                ui_rect(ui, 24, y - 6, UI_WIDTH - 48, 44, COLOR_CARD_HOVER);
            if (i < g_repos.count) {
                char cache[640];
                char updated[64];
                repo_cache_path(g_repos.urls[i], cache, sizeof(cache));
                format_file_time(cache, updated, sizeof(updated));
                const int date_width = ui_text_width(ui, updated, 12);
                const int date_x = UI_WIDTH - 40 - date_width;
                int right = date_x - 16;
                if (!g_repos.enabled[i]) {
                    const char* disabled = "(disabled)";
                    const int disabled_width = ui_text_width(ui, disabled, 13);
                    ui_text(ui, right - disabled_width, y, disabled, 13, COLOR_MUTED);
                    right -= disabled_width + 12;
                }
                int url_width = right - 40;
                if (url_width < 40)
                    url_width = 40;
                ui_text_truncated(ui, 40, y, g_repos.urls[i], 16,
                                  g_repos.enabled[i] ? COLOR_TEXT : COLOR_MUTED,
                                  url_width);
                ui_text(ui, date_x, y + 2, updated, 12, COLOR_MUTED);
            } else {
                char updated[64];
                format_file_time(TEST_REPO_PATH, updated, sizeof(updated));
                const int date_width = ui_text_width(ui, updated, 12);
                ui_text(ui, 40, y, "Test repository", 16, COLOR_TEXT);
                ui_text(ui, 250, y + 1, "test-repo.json", 14, COLOR_MUTED);
                ui_text(ui, UI_WIDTH - 40 - date_width, y + 2, updated, 12, COLOR_MUTED);
            }
        }
    }

    ui_rect(ui, 0, 660, UI_WIDTH, 60, COLOR_PANEL);
    if (g_status[0])
        ui_text_truncated(ui, 24, 670, g_status, 14, COLOR_TEXT, UI_WIDTH - 48);
    ui_text(ui, 24, 696, "A disable/enable   R catalog   L git repo   X delete log   B close", 13, COLOR_MUTED);
    ui_end(ui);
}

void draw_confirm(Ui* ui) {
    if (!ui)
        return;
    ui_begin(ui);
    ui_clear(ui, COLOR_BACKGROUND);
    ui_rect(ui, 0, 0, UI_WIDTH, 56, COLOR_PANEL);
    ui_text(ui, 24, 14, "Confirm", 24, COLOR_TEXT);

    const char* message = "Are you sure?";
    switch (g_confirm_action) {
        case CONFIRM_DISABLE_REPO: message = "Disable this repository?"; break;
        case CONFIRM_ENABLE_REPO: message = "Enable this repository?"; break;
        case CONFIRM_REMOVE_TEST: message = "Remove the test repository?"; break;
        case CONFIRM_DELETE_LOG: message = "Delete catalog.log?"; break;
        default: break;
    }
    ui_text(ui, 24, 120, message, 22, COLOR_TEXT);
    if (g_confirm_action == CONFIRM_DELETE_LOG)
        ui_text(ui, 24, 158, CACHE_DIR "/catalog.log", 14, COLOR_MUTED);
    else if (g_confirm_index >= 0 && g_confirm_index < g_repos.count)
        ui_text_truncated(ui, 24, 158, g_repos.urls[g_confirm_index], 14,
                          COLOR_MUTED, UI_WIDTH - 48);

    ui_rect(ui, 24, 260, 180, 46, g_confirm_yes ? COLOR_ACCENT : COLOR_CARD);
    ui_text(ui, 90, 273, "Yes", 17, g_confirm_yes ? COLOR_TEXT : COLOR_MUTED);
    ui_rect(ui, 220, 260, 180, 46, g_confirm_yes ? COLOR_CARD : COLOR_ACCENT);
    ui_text(ui, 292, 273, "No", 17, g_confirm_yes ? COLOR_MUTED : COLOR_TEXT);
    ui_text(ui, 24, 696, "Left/Right select   A confirm   B cancel", 13, COLOR_MUTED);
    ui_end(ui);
}

void request_repo_action(void) {
    if (g_repo_selected >= repo_entry_count())
        return;
    g_confirm_index = g_repo_selected;
    g_confirm_yes = false;
    if (g_repo_selected >= g_repos.count)
        g_confirm_action = CONFIRM_REMOVE_TEST;
    else
        g_confirm_action = g_repos.enabled[g_repo_selected]
                               ? CONFIRM_DISABLE_REPO : CONFIRM_ENABLE_REPO;
    draw_confirm(g_ui);
}

void request_log_delete(void) {
    g_confirm_action = CONFIRM_DELETE_LOG;
    g_confirm_yes = false;
    draw_confirm(g_ui);
}

void perform_confirm(void) {
    char error[256] = {0};
    if (g_confirm_action == CONFIRM_DELETE_LOG) {
        if (remove(CACHE_DIR "/catalog.log") == 0)
            set_status("Catalog log deleted.");
        else
            set_status("No catalog log to delete.");
    } else if (g_confirm_action == CONFIRM_REMOVE_TEST) {
        if (remove(TEST_REPO_PATH) == 0)
            set_status("Test repository removed.");
        else
            set_status("Could not remove test-repo.json.");
        refresh_catalogs(false);
    } else if (g_confirm_index >= 0 && g_confirm_index < g_repos.count) {
        const bool enable = g_confirm_action == CONFIRM_ENABLE_REPO;
        g_repos.enabled[g_confirm_index] = enable;
        if (repos_save(REPOS_PATH, &g_repos, error, sizeof(error)) != 0) {
            set_status("Could not save repos.json: %s", error);
        } else {
            set_status(enable ? "Repository enabled." : "Repository disabled.");
            refresh_catalogs(false);
        }
    }
    g_confirm_action = CONFIRM_NONE;
    draw_repo_manager(g_ui);
}

bool prompt_repository(char* out, size_t out_size) {
    return prompt_text("Add repository", "URL of a packages.json catalog",
                       "https://", out, out_size);
}

bool prompt_git_repo(char* out, size_t out_size) {
    return prompt_text("Test a git repository", "GitHub repo or direct archive URL",
                       "https://github.com/", out, out_size);
}

void redraw_after_prompt(void) {
    if (g_return_to_repos)
        draw_repo_manager(g_ui);
    else
        draw_shop(g_ui);
}

void add_test_repo(void) {
    char url[512];
    if (!prompt_git_repo(url, sizeof(url))) {
        set_status("Git repository URL was cancelled or invalid.");
        redraw_after_prompt();
        return;
    }
    char error[256] = {0};
    if (!test_repo_save(url, error, sizeof(error))) {
        set_status("Test repository failed: %s", error);
        redraw_after_prompt();
        return;
    }
    g_filter = FILTER_ALL;
    refresh_catalogs(false);
    for (int i = 0; i < visible_count(); i++) {
        HbPackage* package = visible_package(i);
        if (package && strcmp(package->url, url) == 0) {
            g_selected = i;
            g_scroll_page = i / view_page_size();
            break;
        }
    }
    set_status("Added test repository. Press A to install.");
    redraw_after_prompt();
}

void add_repository(void) {
    char url[512];
    if (!prompt_repository(url, sizeof(url))) {
        set_status("Repository URL was cancelled or invalid.");
        redraw_after_prompt();
        return;
    }
    const int added = repos_add(&g_repos, url);
    if (added < 0) {
        set_status("Repository URL is invalid or the list is full.");
        redraw_after_prompt();
        return;
    }
    if (added == 1) {
        set_status("Repository is already in the list.");
        redraw_after_prompt();
        return;
    }
    char error[256] = {0};
    if (repos_save(REPOS_PATH, &g_repos, error, sizeof(error)) != 0) {
        set_status("Could not save repos.json: %s", error);
        redraw_after_prompt();
        return;
    }
    set_status("Added repository; loading catalog ...");
    redraw_after_prompt();
    refresh_catalogs(true);
    redraw_after_prompt();
}
