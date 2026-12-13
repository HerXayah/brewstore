// SPDX-License-Identifier: MIT
// brewstore: a homebrew package browser for SD-card NROs and assets.
// It downloads GitHub archives, verifies optional SHA-256, and extracts them
// under sdmc:/switch or sdmc:/brewstore/apps. It never handles NSP/NAND content.
//
// This file starts the app and runs the input loop; the screens and flows
// are in the files app.h lists.
#include "app.h"

bool keyboard_edge(const HidKeyboardState* state, HidKeyboardKey key) {
    const bool now = hidKeyboardStateGetKey(state, key);
    const bool before = (g_previous_keys[key / 64] & (1ull << (key & 63))) != 0;
    return now && !before;
}

void draw_file_list_migration(void* ui) {
    draw_loading(ui, "Migrating file tracking...");
}

const char* screen_name(void) {
    if (g_confirm_action != CONFIRM_NONE) return "confirm";
    if (g_context_menu) return "context-menu";
    if (g_install_prompt.open) return "install-prompt";
    if (g_remove_prompt.open) return "remove-prompt";
    if (g_users_screen) return "users";
    if (g_versions_screen) return "versions";
    if (g_settings_screen) return "settings";
    if (g_repo_manager) return "repo-manager";
    return "shop";
}

int main(void) {
    /* Open RO + HEN before anything else so the session stays valid if a hot
     * reload ends hbmenu's service manager session. */
    hen_reload_init();

    Ui ui;
    char error[256] = {0};
    if (ui_init(&ui, error, sizeof(error)) != 0)
        return 1;
    g_ui = &ui;
    draw_loading(&ui, "Starting...");

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    g_pad = &pad;

    migrate_brewstore_root();
    path_mkdirs(BREWSTORE_ROOT);
    path_mkdirs(CACHE_DIR);
    path_mkdirs(ICON_DIR);
    path_mkdirs(INSTALLED_DIR);
    migrate_file_lists(draw_file_list_migration, &ui);
    record_migrate(INSTALLED_DIR);
    path_mkdirs(REPO_CACHE_DIR);
    path_mkdirs(README_DIR);

    if (settings_load(SETTINGS_PATH, &g_settings, error, sizeof(error)) != 0)
        snprintf(g_status, sizeof(g_status), "settings.json: %s", error);
    app_log_enable(g_settings.logging);
    app_log("==== brewstore started ====");
    log_settings();
    g_list_view = g_settings.list_view != 0;
    path_mkdirs(g_settings.default_install_path);

    if (repos_load(REPOS_PATH, &g_repos, error, sizeof(error)) != 0) {
        snprintf(g_status, sizeof(g_status), "repos.json: %s", error);
    } else {
        if (migrate_default_repository(&g_repos, error, sizeof(error)) != 0)
            snprintf(g_status, sizeof(g_status), "repos.json migration failed: %s", error);
        if (g_repos.count == 0) {
            repos_add(&g_repos, DEFAULT_REPO_URL);
            if (repos_save(REPOS_PATH, &g_repos, error, sizeof(error)) != 0)
                snprintf(g_status, sizeof(g_status), "repos.json: %s", error);
        }
    }

    g_network_ready = http_global_init(error, sizeof(error)) == 0;
    if (!g_network_ready)
        snprintf(g_status, sizeof(g_status), "Network init failed: %s", error);
    http_set_proxy_prefix(g_settings.download_proxy);

    if (kaihen_system_load(KAIHEN_SYSTEM_JSON, error, sizeof(error)) != 0)
        snprintf(g_status, sizeof(g_status), "%s", error);
    detect_hbmenu();
    detect_hen();

    app_log("startup: network=%d repos=%d hbmenu_fork=%d hen=%d okaihen=%d status=%s",
            g_network_ready, g_repos.count, g_hbmenu_fork, g_hen_present, g_hen_okaihen,
            g_status);
    hidInitializeKeyboard();
    draw_loading(&ui, "Updating catalogs...");
    refresh_catalogs(g_network_ready && catalogs_stale());
    if (!g_manifest.count && g_repos.count > 0) {
        draw_loading(&ui, "Updating catalogs...");
        refresh_catalogs(true);
    }
    warn_hidden_apps();
    app_log("startup: %d packages loaded", g_manifest.count);
    draw_shop(&ui);

    while (!g_quit && appletMainLoop()) {
        /* Poll input once per frame. Without this the loop spins and starves
         * the icon prefetch thread, which shares this core. */
        svcSleepThread(16 * 1000 * 1000);
        padUpdate(&pad);
        const u64 down = padGetButtonsDown(&pad);
        static u64 nav_held;
        static u64 nav_next_tick;
        const u64 nav_mask = HidNpadButton_Up | HidNpadButton_Down |
                             HidNpadButton_Left | HidNpadButton_Right;
        const u64 held_nav = padGetButtons(&pad) & nav_mask;
        const u64 now_tick = armGetSystemTick();
        u64 repeat_nav = 0;
        if (held_nav != nav_held) {
            nav_held = held_nav;
            if (held_nav)
                nav_next_tick = now_tick + armNsToTicks(400000000ULL);
        } else if (held_nav && now_tick >= nav_next_tick) {
            repeat_nav = held_nav;
            nav_next_tick = now_tick + armNsToTicks(200000000ULL);
        }
        const u64 nav = down | repeat_nav;
        if (down)
            app_log("input: buttons=0x%llx screen=%s", (unsigned long long)down,
                    screen_name());

        HidKeyboardState keyboard;
        memset(&keyboard, 0, sizeof(keyboard));
        hidGetKeyboardStates(&keyboard, 1);
        const bool key_left = keyboard_edge(&keyboard, HidKeyboardKey_LeftArrow);
        const bool key_right = keyboard_edge(&keyboard, HidKeyboardKey_RightArrow);
        const bool key_up = keyboard_edge(&keyboard, HidKeyboardKey_UpArrow);
        const bool key_down = keyboard_edge(&keyboard, HidKeyboardKey_DownArrow);
        const bool key_accept = keyboard_edge(&keyboard, HidKeyboardKey_Return) ||
                                keyboard_edge(&keyboard, HidKeyboardKey_NumPadEnter);
        const bool key_remove = keyboard_edge(&keyboard, HidKeyboardKey_Delete);
        const bool key_refresh = keyboard_edge(&keyboard, HidKeyboardKey_X);
        const bool key_context = keyboard_edge(&keyboard, HidKeyboardKey_X);
        const bool key_view = keyboard_edge(&keyboard, HidKeyboardKey_V);
        const bool key_add = keyboard_edge(&keyboard, HidKeyboardKey_R);
        const bool key_test = keyboard_edge(&keyboard, HidKeyboardKey_L);
        const bool key_manager = keyboard_edge(&keyboard, HidKeyboardKey_M);
        const bool key_settings = keyboard_edge(&keyboard, HidKeyboardKey_S);
        const bool key_exit = keyboard_edge(&keyboard, HidKeyboardKey_Escape);

        if (g_confirm_action != CONFIRM_NONE) {
            bool changed = false;
            if ((down & HidNpadButton_Left) || key_left) {
                g_confirm_yes = true;
                changed = true;
            } else if ((down & HidNpadButton_Right) || key_right) {
                g_confirm_yes = false;
                changed = true;
            } else if ((down & HidNpadButton_A) || key_accept) {
                if (g_confirm_yes)
                    perform_confirm();
                else
                    g_confirm_action = CONFIRM_NONE;
            } else if ((down & HidNpadButton_B) || key_exit) {
                g_ignore_b = true;
                g_confirm_action = CONFIRM_NONE;
            }
            memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
            if (g_confirm_action == CONFIRM_NONE)
                draw_repo_manager(&ui);
            else if (changed)
                draw_confirm(&ui);
            continue;
        }

        if (g_context_menu) {
            bool changed = false;
            if ((down & HidNpadButton_Up) || key_up) {
                if (g_context_selected > context_first_option())
                    g_context_selected--;
                changed = true;
            } else if ((down & HidNpadButton_Down) || key_down) {
                if (g_context_selected < context_option_count() - 1)
                    g_context_selected++;
                changed = true;
            } else if ((down & HidNpadButton_A) || key_accept) {
                context_action();
            } else if ((down & HidNpadButton_B) || key_exit) {
                g_ignore_b = true;
                g_context_menu = false;
                draw_shop(&ui);
            }
            memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
            if (changed)
                draw_context(&ui);
            continue;
        }

        if (g_remove_prompt.open) {
            if (g_remove_prompt.can_force &&
                ((down & (HidNpadButton_Left | HidNpadButton_Right)) || key_left || key_right)) {
                g_remove_prompt.second = !g_remove_prompt.second;
                draw_remove_prompt(&ui);
            } else if ((down & HidNpadButton_A) || key_accept) {
                close_remove_prompt(true);
            } else if ((down & HidNpadButton_B) || key_exit) {
                g_ignore_b = true;
                close_remove_prompt(false);
            }
            memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
            continue;
        }

        if (g_install_prompt.open) {
            if ((down & (HidNpadButton_Left | HidNpadButton_Right)) || key_left || key_right) {
                g_install_prompt.second = !g_install_prompt.second;
                draw_install_prompt(&ui);
            } else if ((down & HidNpadButton_Y) || key_remove) {
                g_install_prompt.second = true;
                answer_install_prompt();
            } else if ((down & HidNpadButton_A) || key_accept) {
                answer_install_prompt();
            } else if ((down & HidNpadButton_B) || key_exit) {
                g_ignore_b = true;
                cancel_install_prompt();
            }
            memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
            continue;
        }

        if (g_users_screen) {
            bool changed = false;
            if ((down & HidNpadButton_B) || key_exit) {
                g_ignore_b = true;
                g_users_screen = false;
                draw_shop(&ui);
            } else if (((nav & HidNpadButton_Up) || key_up) && g_user_scroll > 0) {
                g_user_scroll--;
                changed = true;
            } else if (((nav & HidNpadButton_Down) || key_down) &&
                       g_user_scroll + USERS_VISIBLE_ROWS < g_user_count) {
                g_user_scroll++;
                changed = true;
            }
            memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
            if (changed)
                draw_users(&ui);
            continue;
        }

        if (g_versions_screen) {
            bool changed = false;
            if ((down & HidNpadButton_B) || key_exit) {
                g_ignore_b = true;
                g_versions_screen = false;
                draw_shop(&ui);
            } else if (((nav & HidNpadButton_Up) || key_up) && g_version_selected > 0) {
                g_version_selected--;
                if (g_version_selected < g_version_scroll)
                    g_version_scroll = g_version_selected;
                changed = true;
            } else if (((nav & HidNpadButton_Down) || key_down) &&
                       g_version_selected + 1 < g_version_count) {
                g_version_selected++;
                if (g_version_selected >= g_version_scroll + VERSION_VISIBLE_ROWS)
                    g_version_scroll = g_version_selected - VERSION_VISIBLE_ROWS + 1;
                changed = true;
            } else if ((down & HidNpadButton_A) || key_accept) {
                ReleaseChoice choice = g_version_choices[g_version_selected];
                HbPackage chosen = *g_version_package;
                snprintf(chosen.version, sizeof(chosen.version), "%.31s", choice.tag);
                g_versions_screen = false;
                request_install(g_version_package, &chosen, &choice);
            }
            memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
            if (changed)
                draw_versions(&ui);
            continue;
        }

        if (g_settings_screen) {
            bool changed = false;
            if ((down & (HidNpadButton_B | HidNpadButton_ZL)) || key_exit) {
                g_ignore_b = true;
                g_settings_screen = false;
                draw_shop(&ui);
            } else if ((down & HidNpadButton_ZR) || key_manager) {
                g_settings_screen = false;
                g_repo_manager = true;
                g_repo_selected = 0;
                g_repo_scroll = 0;
                draw_repo_manager(&ui);
            } else if (((down & HidNpadButton_Up) || key_up) && g_setting_row > 0) {
                g_setting_row--;
                changed = true;
            } else if (((down & HidNpadButton_Down) || key_down) &&
                       g_setting_row < SETTING_ROW_LAST) {
                g_setting_row++;
                changed = true;
            } else if (g_setting_row == 2 &&
                       ((down & (HidNpadButton_Left | HidNpadButton_Right)) ||
                        key_left || key_right)) {
                cycle_button_theme((down & HidNpadButton_Left) || key_left ? -1 : 1);
            } else if (g_setting_row == 3 &&
                       ((down & (HidNpadButton_Left | HidNpadButton_Right)) ||
                        key_left || key_right)) {
                toggle_dangerous();
            } else if (g_setting_row == 4 &&
                       ((down & (HidNpadButton_Left | HidNpadButton_Right)) ||
                        key_left || key_right)) {
                toggle_animations();
            } else if (g_setting_row == 5 &&
                       ((down & (HidNpadButton_Left | HidNpadButton_Right)) ||
                        key_left || key_right)) {
                toggle_logging();
            } else if (g_setting_row == 6 &&
                       ((down & HidNpadButton_A) || key_accept)) {
                clear_catalog_cache();
            } else if ((down & HidNpadButton_A) || key_accept) {
                if (g_setting_row == 0)
                    edit_default_path();
                else if (g_setting_row == 1)
                    edit_proxy();
                else if (g_setting_row == 2)
                    cycle_button_theme(1);
                else if (g_setting_row == 3)
                    toggle_dangerous();
                else if (g_setting_row == 4)
                    toggle_animations();
                else
                    toggle_logging();
            }
            memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
            if (changed)
                draw_settings(&ui);
            continue;
        }

        if (g_repo_manager) {
            bool changed = false;
            if ((down & (HidNpadButton_B | HidNpadButton_ZR)) || key_exit || key_manager) {
                g_ignore_b = true;
                g_repo_manager = false;
                refresh_catalogs(false);
                g_settings_screen = true;
                g_setting_row = 0;
                draw_settings(&ui);
            } else if (((down & HidNpadButton_Up) || key_up) && g_repo_selected > 0) {
                g_repo_selected--;
                if (g_repo_selected < g_repo_scroll)
                    g_repo_scroll = g_repo_selected;
                changed = true;
            } else if (((down & HidNpadButton_Down) || key_down) &&
                       g_repo_selected + 1 < repo_entry_count()) {
                g_repo_selected++;
                if (g_repo_selected >= g_repo_scroll + REPO_VISIBLE_ROWS)
                    g_repo_scroll = g_repo_selected - REPO_VISIBLE_ROWS + 1;
                changed = true;
            } else if ((down & HidNpadButton_A) || key_accept) {
                request_repo_action();
            } else if ((down & HidNpadButton_X) || key_refresh) {
                request_log_delete();
            } else if ((down & HidNpadButton_L) || key_test) {
                g_return_to_repos = true;
                add_test_repo();
                g_return_to_repos = false;
            } else if ((down & HidNpadButton_R) || key_add) {
                g_return_to_repos = true;
                add_repository();
                g_return_to_repos = false;
            }
            memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
            if (changed)
                draw_repo_manager(&ui);
            continue;
        }

        const bool b_down = (down & HidNpadButton_B) != 0;
        const bool b_held = (padGetButtons(&pad) & HidNpadButton_B) != 0;
        bool swallow_b = false;
        if (g_ignore_b) {
            if (b_down) {
                swallow_b = true;
                g_ignore_b = false;
            } else if (!b_held) {
                g_ignore_b = false;
            }
        }
        if ((b_down && !swallow_b) || key_exit)
            break;

        if ((down & HidNpadButton_ZL) || key_settings) {
            g_settings_screen = true;
            draw_settings(&ui);
            memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
            continue;
        }

        if (down & HidNpadButton_StickL) {
            edit_search();
            memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
            continue;
        }

        bool changed = false;
        const int selection_step = g_list_view ? 1 : VISIBLE_COLUMNS;
        if (down & HidNpadButton_StickR) {
            HbPackage* package = visible_package(g_selected);
            if (package) {
                char version_error[256] = {0};
                g_version_count = release_list_assets(package->url, package->asset,
                                                      package->release_tag,
                                                      CACHE_DIR "/release.json",
                                                      g_version_choices, RELEASE_CHOICES_MAX,
                                                      version_error, sizeof(version_error));
                if (g_version_count > 0) {
                    g_version_package = package;
                    g_version_selected = first_stable_version();
                    g_version_scroll = 0;
                    g_versions_screen = true;
                    draw_versions(&ui);
                } else {
                    set_status("Versions failed: %s", version_error);
                    draw_shop(&ui);
                }
                memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
                continue;
            }
        } else if ((nav & HidNpadButton_Left) || key_left) {
            move_selection(-1);
            changed = true;
        } else if ((nav & HidNpadButton_Right) || key_right) {
            move_selection(1);
            changed = true;
        } else if ((nav & HidNpadButton_Up) || key_up) {
            move_selection(-selection_step);
            changed = true;
        } else if ((nav & HidNpadButton_Down) || key_down) {
            move_selection(selection_step);
            changed = true;
        } else if ((down & HidNpadButton_X) || key_context) {
            g_context_menu = true;
            g_context_selected = visible_count() ? 0 : 4;
            draw_context(&ui);
            memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
            continue;
        } else if ((down & HidNpadButton_Minus) || key_view) {
            g_list_view = !g_list_view;
            g_settings.list_view = g_list_view ? 1 : 0;
            g_scroll_page = visible_count() ? g_selected / view_page_size() : 0;
            char view_error[128] = {0};
            if (settings_save(SETTINGS_PATH, &g_settings, view_error, sizeof(view_error)) != 0)
                set_status("Could not save view: %s", view_error);
            changed = true;
        } else if ((down & HidNpadButton_L) || key_test) {
            HbPackage* package = visible_package(g_selected);
            if (package) {
                toggle_mark(package);
                changed = true;
            }
        } else if ((down & HidNpadButton_Y) || key_remove) {
            g_filter = (g_filter + 1) % 4;
            invalidate_visible();
            g_selected = 0;
            g_scroll_page = 0;
            clamp_selection();
            changed = true;
        } else if (visible_count() && ((down & HidNpadButton_A) || key_accept)) {
            HbPackage* package = visible_package(g_selected);
            if (package) {
                request_install(package, NULL, NULL);
                if (!g_install_prompt.open)
                    changed = true;
            }
        }

        memcpy(g_previous_keys, keyboard.keys, sizeof(g_previous_keys));
        if (changed || icon_prefetch_take_fetched())
            draw_shop(&ui);
    }

    app_log("==== brewstore exiting (quit=%d) ====", g_quit);
    icon_prefetch_stop();
    free_icons();
    http_global_exit();
    app_log_enable(false);
    ui_exit(&ui);
    hen_reload_exit();
    return 0;
}
