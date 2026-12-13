// SPDX-License-Identifier: MIT
// Removing packages: their files, the libraries no longer used, and the removal popup.
#include "app.h"

/* Removes an installed package's files and records. On failure the reason is
 * in the status line. */
bool uninstall_package(const HbPackage* package, int* kept_modified_out) {
    app_log("uninstall: start %s", package->name);
    if (kept_modified_out)
        *kept_modified_out = 0;
    char installed_version[64];
    char installed_hash[65];
    char installed_file[512];
    const bool has_state = read_state(package, installed_version, sizeof(installed_version),
                                      installed_hash, sizeof(installed_hash),
                                      installed_file, sizeof(installed_file),
                                      NULL, NULL);
    char error[256] = "";
    progress_gif_begin();
    const int list_result = install_remove_files(&g_uninstall_env, package, kept_modified_out,
                                                 error, sizeof(error));
    if (list_result < 0) {
        app_log("uninstall: %s", error);
        set_status("Could not remove %s; close it and retry.", package->title);
        return false;
    }
    if (list_result > 0) {
        /* All files written by the last install were listed. */
    } else if (has_state && installed_file[0]) {
        remove(installed_file);
    } else if (strcmp(package->target, "sdmc:/") == 0 && package->marker[0]) {
        char marker[512];
        snprintf(marker, sizeof(marker), "%s", package->marker);
        if (access(marker, F_OK) == 0 && remove(marker) != 0) {
            set_status("Could not remove %s.", package->title);
            return false;
        }
        install_prune_empty_parents(marker);
    } else {
        set_status("No file list for %s; remove it manually.", package->title);
        return false;
    }
    record_remove(INSTALLED_DIR, package->name);
    if (strcmp(package->marker, HBMENU_PATH) == 0)
        detect_hbmenu();
    invalidate_states();
    shortcuts_remove(SHORTCUTS_PATH, package->name);
    return true;
}

/* Removes the library packages that were installed as dependencies and that
 * no installed package uses any more, repeating for the libraries those used.
 * Their titles are appended to removed. */
void remove_unused_libraries(char* removed, size_t removed_size) {
    bool again = true;
    while (again) {
        again = false;
        for (int i = 0; i < g_manifest.count; i++) {
            const HbPackage* library = &g_manifest.items[i];
            char users[256];
            if (library->system || !is_automatic(library) ||
                !is_installed(library) || package_users(library, users, sizeof(users)))
                continue;
            if (!uninstall_package(library, NULL))
                return;
            const size_t used = strlen(removed);
            snprintf(removed + used, removed_size - used, "%s%s", used ? ", " : "",
                     library->title);
            again = true;
        }
    }
}

int removal_blocker(const HbPackage* package, char* users, size_t users_size) {
    users[0] = '\0';
    if (package->system)
        return REMOVE_KAIHEN;
    return package_users(package, users, users_size) ? REMOVE_NEEDED : REMOVE_FREE;
}

/* Removes the package and then the libraries nothing uses any more. forced:
 * removed although `users` still need it. */
void remove_now(const HbPackage* package, bool forced, const char* users) {
    int kept_modified = 0;
    if (!uninstall_package(package, &kept_modified)) {
        draw_shop(g_ui);
        return;
    }
    if (forced) {
        /* The apps that need it stay installed. */
        clamp_selection();
        set_status("Removed %s; %s may not start without it.", package->title, users);
        draw_shop(g_ui);
        return;
    }
    char removed[192] = "";
    remove_unused_libraries(removed, sizeof(removed));
    clamp_selection();
    if (removed[0] && kept_modified > 0)
        set_status("Removed %s and %s (kept %d modified file%s).", package->title, removed,
                   kept_modified, kept_modified == 1 ? "" : "s");
    else if (removed[0])
        set_status("Removed %s and the unused %s.", package->title, removed);
    else if (kept_modified > 0)
        set_status("Removed %s (kept %d modified file%s).", package->title,
                   kept_modified, kept_modified == 1 ? "" : "s");
    else
        set_status("Removed %s.", package->title);
    draw_shop(g_ui);
}

void open_remove_prompt(void) {
    g_remove_prompt.open = true;
    g_remove_prompt.second = false;
    draw_remove_prompt(g_ui);
}

void remove_package(const HbPackage* package) {
    memset(&g_remove_prompt, 0, sizeof(g_remove_prompt));
    const int blocker = removal_blocker(package, g_remove_prompt.users,
                                        sizeof(g_remove_prompt.users));
    if (blocker == REMOVE_FREE) {
        remove_now(package, false, "");
        return;
    }
    g_remove_prompt.package = package;
    if (blocker == REMOVE_KAIHEN) {
        snprintf(g_remove_prompt.title, sizeof(g_remove_prompt.title), "Part of kaiHEN");
        snprintf(g_remove_prompt.text, sizeof(g_remove_prompt.text),
                 "%s is part of kaiHEN and cannot be removed. Install a kaiHEN or "
                 "okaiHEN release to change it.", package->title);
    } else {
        g_remove_prompt.can_force = g_settings.dangerous;
        snprintf(g_remove_prompt.title, sizeof(g_remove_prompt.title), "Still needed");
        snprintf(g_remove_prompt.text, sizeof(g_remove_prompt.text),
                 "%s is used by %s. %s", package->title, g_remove_prompt.users,
                 g_remove_prompt.can_force
                     ? "Removed, they may no longer start."
                     : "Remove those first, or allow (potentially) dangerous actions in "
                       "Settings to remove it anyway.");
    }
    open_remove_prompt();
}

/* A or B on the open removal popup. */
void close_remove_prompt(bool confirm) {
    g_remove_prompt.open = false;
    if (confirm && g_remove_prompt.can_force && g_remove_prompt.second &&
        g_remove_prompt.package) {
        remove_now(g_remove_prompt.package, true, g_remove_prompt.users);
        return;
    }
    if (g_remove_prompt.package)
        set_status("%s was not removed.", g_remove_prompt.package->title);
    draw_shop(g_ui);
}

void remove_selected_or_current(HbPackage* current) {
    if (!g_marked_count) {
        if (is_installed(current)) {
            remove_package(current);
            clamp_selection();
        } else {
            set_status("%s is not installed.", current->title);
            draw_shop(g_ui);
        }
        return;
    }
    /* Packages that cannot just be removed are skipped and listed afterwards. */
    char skipped[256] = "";
    int skipped_count = 0;
    for (int i = 0; i < g_manifest.count; i++) {
        const HbPackage* package = &g_manifest.items[i];
        if (!is_marked(package) || !is_installed(package))
            continue;
        char users[256];
        if (removal_blocker(package, users, sizeof(users)) != REMOVE_FREE) {
            if (skipped_count++ < USER_NAMES_SHOWN)
                append_title(skipped, sizeof(skipped), package->title);
            continue;
        }
        remove_now(package, false, "");
    }
    clear_marks();
    clamp_selection();
    if (skipped_count) {
        memset(&g_remove_prompt, 0, sizeof(g_remove_prompt));
        if (skipped_count > USER_NAMES_SHOWN) {
            const size_t used = strlen(skipped);
            snprintf(skipped + used, sizeof(skipped) - used, " and %d more",
                     skipped_count - USER_NAMES_SHOWN);
        }
        snprintf(g_remove_prompt.title, sizeof(g_remove_prompt.title), "Not removed");
        snprintf(g_remove_prompt.text, sizeof(g_remove_prompt.text),
                 "%s %s not removed: part of kaiHEN or still used by installed apps. "
                 "Remove %s on its own to see why.", skipped,
                 skipped_count == 1 ? "was" : "were", skipped_count == 1 ? "it" : "each");
        open_remove_prompt();
        return;
    }
    draw_shop(g_ui);
}
