// SPDX-License-Identifier: MIT
// Installing packages: download, dependencies, libraries, shortcuts and the kaiHEN warning.
#include "app.h"

bool is_plain_github_repo(const char* url) {
    char name[64];
    if (github_repo_name(url, name, sizeof(name)) != 0)
        return false;
    return !strstr(url, "/releases/") && !strstr(url, "/archive/") &&
           !strstr(url, "/download/") && !strstr(url, ".zip") &&
           !strstr(url, ".tar") && !strstr(url, ".tgz") &&
           !strstr(url, ".txz") && !strstr(url, ".nro");
}

void release_lookup_work(void* user) {
    ReleaseLookupJob* job = user;
    job->result = release_latest_asset(job->package->url, job->package->asset,
                                       CACHE_DIR "/release.json", job->url, job->url_size,
                                       job->asset_name, job->asset_name_size,
                                       job->asset_size, NULL, 0, job->error,
                                       job->error_size);
}

int release_lookup_with_progress(const HbPackage* package, char* url, size_t url_size,
                                        char* asset_name, size_t asset_name_size,
                                        unsigned long long* asset_size,
                                        char* error, size_t error_size) {
    ReleaseLookupJob job = { .package = package, .url = url, .url_size = url_size,
                             .asset_name = asset_name, .asset_name_size = asset_name_size,
                             .asset_size = asset_size, .error = error,
                             .error_size = error_size };
    install_progress_set(package->title, "Finding latest release", 0);
    run_with_progress(release_lookup_work, &job);
    return job.result;
}

void update_shortcut(const HbPackage* package, const char* installed_file) {
    if (!g_hbmenu_fork)
        return; /* stock hbmenu does not read shortcuts.txt */
    char nro[512];
    if (package->shortcut &&
        nro_for_package(package, installed_file, nro, sizeof(nro)))
        shortcuts_set(SHORTCUTS_PATH, package->name, package->title, nro);
    else
        shortcuts_remove(SHORTCUTS_PATH, package->name);
}

/* Scans a package's .files record for installed kaiHEN plugins under
 * sdmc:/kaihen/plugins/<name>.nso and appends unique plugin names to `names`. */
int collect_installed_plugins(const HbPackage* package,
                                     char names[][32], int count, int max) {
    if (!package || !names || count >= max)
        return count;
    char list_path[512];
    installed_record(package->name, ".files", list_path, sizeof(list_path));
    FILE* file = fopen(list_path, "rb");
    if (!file)
        return count;
    static const char prefix[] = "sdmc:/kaihen/plugins/";
    const size_t prefix_len = sizeof(prefix) - 1;
    char line[768];
    while (count < max && fgets(line, sizeof(line), file)) {
        char sha[65];
        const char* path = NULL;
        if (!file_list_parse_line(line, sha, &path) || !path)
            continue;
        if (strncasecmp(path, prefix, prefix_len) != 0)
            continue;
        const char* rel = path + prefix_len;
        const size_t len = strlen(rel);
        if (len <= 4 || len - 4 >= 32 || strchr(rel, '/') != NULL ||
            strcasecmp(rel + len - 4, ".nso") != 0)
            continue;
        char pname[32];
        memcpy(pname, rel, len - 4);
        pname[len - 4] = '\0';
        if (strcasecmp(pname, "layeredfs") == 0)
            continue;
        bool dup = false;
        for (int i = 0; i < count; i++) {
            if (strcasecmp(names[i], pname) == 0) {
                dup = true;
                break;
            }
        }
        if (!dup)
            snprintf(names[count++], 32, "%s", pname);
    }
    fclose(file);
    return count;
}

const HbPackage* library_provider(const char* soname) {
    for (int i = 0; i < g_manifest.count; i++) {
        const HbPackage* package = &g_manifest.items[i];
        for (int j = 0; j < package->provides_count; j++) {
            if (strcmp(package->provides[j], soname) == 0)
                return package;
        }
    }
    return NULL;
}

/* A record left behind by a package that is no longer installed (its files
 * were deleted by hand): it must not keep anything "in use". A package missing
 * from the catalogues is assumed to still be installed. */
bool record_owner_gone(const char* name) {
    for (int i = 0; i < g_manifest.count; i++) {
        if (strcmp(g_manifest.items[i].name, name) == 0)
            return !is_installed(&g_manifest.items[i]);
    }
    return false;
}

/* Appends a title to a ", "-separated list. */
void append_title(char* list, size_t list_size, const char* title) {
    const size_t used = strlen(list);
    snprintf(list + used, list_size - used, "%s%s", used ? ", " : "", title);
}

bool find_user(const char* name, const InstallRecord* record, void* user) {
    UserSearch* search = user;
    const HbPackage* package = search->package;
    if (strcasecmp(name, package->name) == 0 || record_owner_gone(name))
        return true;
    bool uses = false;
    for (int i = 0; i < record->lib_count && !uses; i++) {
        for (int j = 0; j < package->provides_count && !uses; j++)
            uses = strcmp(record->libs[i], package->provides[j]) == 0;
    }
    for (int i = 0; i < record->depends_count && package->appid[0] && !uses; i++)
        uses = strcasecmp(record->depends[i], package->appid) == 0;
    if (uses) {
        if (search->count < USER_NAMES_SHOWN)
            snprintf(search->names[search->count], sizeof(search->names[0]), "%s", name);
        search->count++;
    }
    return true;
}

/* Counts the packages that use `package`; their titles go to users, as
 * "A, B, C and 2 more". */
int package_users(const HbPackage* package, char* users, size_t users_size) {
    users[0] = '\0';
    if (!package->provides_count && !package->appid[0])
        return 0;
    UserSearch search = { .package = package };
    record_each(INSTALLED_DIR, find_user, &search);
    const int shown = search.count < USER_NAMES_SHOWN ? search.count : USER_NAMES_SHOWN;
    for (int i = 0; i < shown; i++)
        append_title(users, users_size, package_title(search.names[i]));
    if (search.count > shown) {
        const size_t used = strlen(users);
        snprintf(users + used, users_size - used, " and %d more", search.count - shown);
    }
    return search.count;
}

bool library_present(const char* soname) {
    char path[512];
    snprintf(path, sizeof(path), KAIHEN_LIB_DIR "/%.63s", soname);
    return access(path, F_OK) == 0;
}

/* Reads which libraries an installed package takes from sdmc:/kaihen/lib (from
 * its NRO, or from a library package's own libraries) and saves that as its
 * .libs record. Returns the number of names in needs. */
int record_library_needs(const HbPackage* package, const char* nro,
                                char needs[][64], int max) {
    char modules[HBPKG_MAX_PROVIDES][512];
    const char* module_paths[HBPKG_MAX_PROVIDES];
    int module_count = 0;
    if (package->provides_count) {
        for (int i = 0; i < package->provides_count; i++)
            snprintf(modules[module_count++], sizeof(modules[0]), KAIHEN_LIB_DIR "/%.63s",
                     package->provides[i]);
    } else if (nro[0]) {
        snprintf(modules[module_count++], sizeof(modules[0]), "%s", nro);
    }
    for (int i = 0; i < module_count; i++)
        module_paths[i] = modules[i];

    int count = module_count
                    ? kaihen_library_needs(module_paths, module_count, KAIHEN_LIB_DIR, needs, max)
                    : 0;
    if (count < 0)
        count = 0;

    InstallRecord record;
    record_read(INSTALLED_DIR, package->name, &record);
    record.lib_count = 0;
    for (int i = 0; i < count && i < RECORD_MAX_LIBS; i++)
        snprintf(record.libs[record.lib_count++], sizeof(record.libs[0]), "%s", needs[i]);
    record_write(INSTALLED_DIR, package->name, &record);
    return count;
}

/* After an install: records the libraries the package takes from
 * sdmc:/kaihen/lib and installs each missing one whose library package is in
 * the catalogue. A dynamically linked app without one does not start (hbmenu
 * shows 2346-0201), so a library that stays missing is reported. */
/* Installs the library packages the package's NRO needs. Adds what it
 * installed to `added`; a library it could not provide goes in `problem`. */
void resolve_libraries(const HbPackage* package, const char* nro,
                              char* added, size_t added_size,
                              char* problem, size_t problem_size) {
    char needs[64][64];
    const int count = record_library_needs(package, nro, needs, 64);

    const char* missing = NULL;
    for (int i = 0; i < count; i++) {
        if (library_present(needs[i]))
            continue;
        const HbPackage* provider = library_provider(needs[i]);
        if (provider && !is_installed(provider) && g_dependency_depth < DEPENDENCY_DEPTH_MAX) {
            g_dependency_depth++;
            install_package(provider, g_pad, NULL);
            g_dependency_depth--;
            if (is_installed(provider)) {
                set_automatic(provider, true);
                append_title(added, added_size, provider->title);
            }
        }
        if (!missing && !library_present(needs[i]))
            missing = needs[i];
    }
    if (missing)
        snprintf(problem, problem_size,
                 library_provider(missing)
                     ? "Installed %s, but could not install %s it needs."
                     : "Installed %s, but it needs %s: update kaiHEN.",
                 package->title, missing);
}

void record_depends(const HbPackage* package) {
    InstallRecord record;
    record_read(INSTALLED_DIR, package->name, &record);
    record.depends_count = package->depends_count;
    memcpy(record.depends, package->depends, sizeof(record.depends));
    record_write(INSTALLED_DIR, package->name, &record);
}

bool dependency_needs_install(const HbPackage* package, void* user) {
    (void)user;
    for (int i = 0; i < g_installing_count; i++) {
        if (g_installing[i] == package)
            return false;
    }
    const InstalledState* state = package_state(package);
    return !state || !state->installed || state->update;
}

/* Before installing a package: installs or updates, deepest first, every
 * package its schema "depends" reach. Returns false with a sentence in
 * problem when one is unknown or fails to install; the package must then not
 * be installed. Titles of what was installed go to added. */
bool install_dependencies_first(const HbPackage* package, char* added,
                                       size_t added_size, char* problem, size_t problem_size) {
    if (!package->depends_count)
        return true;
    const HbPackage* plan[DEPENDS_PLAN_MAX];
    char missing[HBPKG_APPID_LEN + 1];
    const int count = depends_plan(package, &g_manifest, dependency_needs_install, NULL,
                                   plan, DEPENDS_PLAN_MAX, missing, sizeof(missing));
    if (count < 0) {
        if (missing[0])
            snprintf(problem, problem_size,
                     "%s needs a package that is in no catalogue (%s).", package->title, missing);
        else
            snprintf(problem, problem_size, "%s has too many dependencies.", package->title);
        return false;
    }
    for (int i = 0; i < count; i++) {
        const HbPackage* dependency = plan[i];
        const bool was_installed = is_installed(dependency);
        if (g_dependency_depth >= DEPENDENCY_DEPTH_MAX) {
            snprintf(problem, problem_size, "%s: dependencies nest too deep.", package->title);
            return false;
        }
        g_dependency_depth++;
        install_package(dependency, g_pad, NULL);
        g_dependency_depth--;
        if (!is_installed(dependency)) {
            snprintf(problem, problem_size,
                     "%s not installed: could not install %s, which it needs.",
                     package->title, dependency->title);
            return false;
        }
        if (!was_installed && !dependency->system)
            set_automatic(dependency, true);
        append_title(added, added_size, dependency->title);
    }
    return true;
}

/* After an install: brings in the libraries and dependencies the package
 * needs, then reports them in one status line. */
void resolve_requirements(const HbPackage* package, const char* nro,
                                 const char* dependencies_added) {
    char added[192];
    snprintf(added, sizeof(added), "%s", dependencies_added ? dependencies_added : "");
    char problem[256] = "";
    record_depends(package);
    resolve_libraries(package, nro, added, sizeof(added), problem, sizeof(problem));
    if (problem[0])
        set_status("%s", problem);
    else if (added[0])
        set_status("Installed %s with %s", package->title, added);
}

/* Installing kaiHEN's libraries brings its system.json: protect what it lists. */
void reload_system_libraries(const HbPackage* package) {
    char error[128];
    if (package->system) {
        if (kaihen_system_load(KAIHEN_SYSTEM_JSON, error, sizeof(error)) != 0)
            set_status("%s", error);
        detect_hen();
    }
    if (strcmp(package->marker, HBMENU_PATH) == 0)
        detect_hbmenu();
}

/* Finds what to download for the package (or the chosen release), checks
 * free space, downloads it and verifies its SHA-256. `index` 0 is a single
 * install; batch installs number their downloads from 1 so they can coexist.
 * On failure, error holds a sentence for the status line. */
bool prepare_package(PreparedPackage* prepared, const HbPackage* package,
                            const ReleaseChoice* choice, int index, PadState* pad) {
    memset(prepared, 0, sizeof(*prepared));
    prepared->package = package;
    char url[1024] = "";
    char error[256] = {0};
    unsigned long long asset_size = 0;
    if (choice) {
        snprintf(url, sizeof(url), "%s", choice->url);
        snprintf(prepared->asset_name, sizeof(prepared->asset_name), "%s", choice->asset);
    } else if (package->download_url[0]) {
        snprintf(url, sizeof(url), "%s", package->download_url);
        snprintf(prepared->asset_name, sizeof(prepared->asset_name), "%s", package->asset);
        if (package->size_known)
            asset_size = package->size;
    } else if (package->release[0] || is_plain_github_repo(package->url)) {
        if (release_lookup_with_progress(package, url, sizeof(url), prepared->asset_name,
                                         sizeof(prepared->asset_name), &asset_size,
                                         error, sizeof(error)) != 0) {
            snprintf(prepared->error, sizeof(prepared->error), "Release failed: %.200s", error);
            return false;
        }
    } else if (package->asset[0]) {
        snprintf(url, sizeof(url), "%s", package->url);
        snprintf(prepared->asset_name, sizeof(prepared->asset_name), "%s", package->asset);
    } else if (http_github_archive_url(package->url, package->branch, url, sizeof(url)) != 0) {
        snprintf(prepared->error, sizeof(prepared->error), "Could not resolve the package URL.");
        return false;
    } else {
        snprintf(prepared->asset_name, sizeof(prepared->asset_name), "package.zip");
    }

    if (asset_size && !has_free_space(asset_size)) {
        snprintf(prepared->error, sizeof(prepared->error), "Not enough free SD space.");
        return false;
    }

    if (index)
        snprintf(prepared->cache, sizeof(prepared->cache), CACHE_DIR "/batch-%d", index);
    else
        snprintf(prepared->cache, sizeof(prepared->cache), CACHE_DIR "/%s",
                 prepared->asset_name[0] ? "release-asset" : "package.zip");
    DownloadJob job;
    memset(&job, 0, sizeof(job));
    snprintf(job.url, sizeof(job.url), "%s", url);
    snprintf(job.cache, sizeof(job.cache), "%s", prepared->cache);
    job.expected_total = asset_size;
    job.size_limit = asset_size;
    job.title = package->title;
    const int result = run_download(&job, pad);
    if (result == -2 || job.cancel) {
        g_batch_stop = true;
        g_ignore_b = true;
        snprintf(prepared->error, sizeof(prepared->error), "%s",
                 job.size_exceeded ? "Download exceeded the expected asset size."
                                   : "Download cancelled.");
        return false;
    }
    if (result != 0) {
        snprintf(prepared->error, sizeof(prepared->error), "Download failed: %.200s",
                 job.error[0] ? job.error : "network error");
        return false;
    }
    snprintf(prepared->hash, sizeof(prepared->hash), "%s", job.hash);
    const char* expected_sha = choice ? choice->sha256 : package->sha256;
    if (!g_settings.dangerous && expected_sha[0] &&
        strcasecmp(prepared->hash, expected_sha) != 0) {
        snprintf(prepared->error, sizeof(prepared->error), "SHA-256 mismatch.");
        remove(prepared->cache);
        return false;
    }
    prepared->ok = true;
    return true;
}

/* Writes a prepared package to the SD card, records it and brings in what it
 * needs. On failure the status line says why. */
bool install_prepared(const PreparedPackage* prepared) {
    const HbPackage* package = prepared->package;
    char installed_file[512];
    char error[256];
    if (install_files(&g_install_env, package, prepared->cache, prepared->asset_name,
                      installed_file, sizeof(installed_file), error, sizeof(error)) != 0) {
        set_status("%s", error);
        return false;
    }

    draw_install_progress(g_ui, package->title, "Finishing", 90);
    char old_version[64];
    char old_hash[65];
    char old_file[512];
    unsigned long long installed_at = 0;
    unsigned long long updated_at = 0;
    read_state(package, old_version, sizeof(old_version), old_hash, sizeof(old_hash),
               old_file, sizeof(old_file), &installed_at, &updated_at);
    char new_file[512];
    if (!nro_for_package(package, installed_file, new_file, sizeof(new_file)))
        new_file[0] = '\0';
    nro_preserve_star(old_file, new_file);
    const unsigned long long now = (unsigned long long)time(NULL);
    if (!installed_at)
        installed_at = now;
    write_state(package, prepared->hash, installed_file, installed_at, now);
    invalidate_states();
    update_shortcut(package, installed_file);
    if (strcmp(package->version, "latest") == 0 ||
        strcmp(package->version, "test") == 0 ||
        strcmp(package->version, "unknown") == 0)
        set_status("Installed %s", package->title);
    else
        set_status("Installed %s %s", package->title, package->version);
    if (!g_dependency_depth)
        set_automatic(package, false); /* installed by request: not only a dependency */
    reload_system_libraries(package);
    resolve_requirements(package, new_file, prepared->dependencies_added);
    return true;
}

void install_package_steps(const HbPackage* package, PadState* pad,
                                  const ReleaseChoice* choice) {
    app_log("install: start %s version=%s url=%s choice=%s", package->name,
            package->version, package->download_url, choice ? choice->url : "(none)");
    if (!g_network_ready) {
        set_status("Network is unavailable.");
        install_redraw();
        return;
    }
    char added[192] = "";
    char problem[256] = "";
    if (!install_dependencies_first(package, added, sizeof(added), problem, sizeof(problem))) {
        set_status("%s", problem);
        install_redraw();
        return;
    }
    set_status("Downloading %s ...", package->title);
    install_redraw();
    PreparedPackage prepared;
    if (!prepare_package(&prepared, package, choice, 0, pad)) {
        set_status("%s", prepared.error);
        install_redraw();
        return;
    }
    snprintf(prepared.dependencies_added, sizeof(prepared.dependencies_added), "%s", added);
    if (!install_prepared(&prepared)) {
        install_redraw();
        return;
    }
    if (package->system && !package->provides_count && !g_dependency_depth) {
        detect_hen();
        const bool can_reload =
            (strcasecmp(package->name, "okaihen") == 0 ||
             kaihen_system_hen_reload() == KAIHEN_HEN_RELOAD_VERSION) &&
            hen_reload_available();
        if (can_reload) {
            char prompt[320];
            char prefix[160];
            snprintf(prompt, sizeof(prompt),
                     "%s was installed.\n"
                     "Reload kaiHEN now without restarting the console?\n"
                     "Any running plugin process will be restarted, and brewstore "
                     "will close to the HOME Menu when the reload finishes.",
                     package->title);
            snprintf(prefix, sizeof(prefix), "%s was installed.\n", package->title);
            if (hen_reload_confirm_and_run(g_ui, g_pad, "Reload kaiHEN now?", prompt, prefix)) {
                g_quit = true;
                return;
            }
        } else {
            set_status("Installed %s — restart the console to apply.", package->title);
        }
    } else if (!g_dependency_depth) {
        char plugins[16][32];
        const int plugin_count = collect_installed_plugins(package, plugins, 0, 16);
        if (plugin_count > 0)
            hen_plugin_confirm_and_reload(g_ui, g_pad, plugins, plugin_count);
    }
    install_redraw();
}

void install_package(const HbPackage* package, PadState* pad,
                            const ReleaseChoice* choice) {
    if (g_installing_count >= (int)(sizeof(g_installing) / sizeof(g_installing[0]))) {
        set_status("Dependencies nest too deep to install %s.", package->title);
        return;
    }
    g_installing[g_installing_count++] = package;
    install_package_steps(package, pad, choice);
    g_installing_count--;
}

/* Batch install: a downloaded package's dependencies go in before it. */
bool batch_dependencies_first(PreparedPackage* prepared) {
    if (g_installing_count >= (int)(sizeof(g_installing) / sizeof(g_installing[0])))
        return false;
    g_installing[g_installing_count++] = prepared->package;
    char problem[256] = "";
    const bool ok = install_dependencies_first(prepared->package, prepared->dependencies_added,
                                               sizeof(prepared->dependencies_added),
                                               problem, sizeof(problem));
    g_installing_count--;
    if (!ok)
        set_status("%s", problem);
    return ok;
}

bool replaces_kaihen(const HbPackage* package) {
    return package && package->system && !package->provides_count;
}

bool install_needs_warning(void) {
    if (g_settings.mute_kaihen_warning)
        return false;
    if (g_install_prompt.has_choice || !g_marked_count)
        return replaces_kaihen(g_install_prompt.has_choice ? &g_install_prompt.chosen
                                                           : g_install_prompt.current);
    for (int i = 0; i < g_manifest.count; i++) {
        if (is_marked(&g_manifest.items[i]) && replaces_kaihen(&g_manifest.items[i]))
            return true;
    }
    return false;
}

void run_pending_install(void) {
    g_install_prompt.open = false;
    if (g_install_prompt.has_choice)
        install_package(&g_install_prompt.chosen, g_pad, &g_install_prompt.choice);
    else
        install_selected_or_current(g_install_prompt.current, g_pad);
}

/* Starts an install from the shop or the context menu (choice NULL), or from
 * the Versions screen. */
void request_install(HbPackage* current, const HbPackage* chosen,
                            const ReleaseChoice* choice) {
    memset(&g_install_prompt, 0, sizeof(g_install_prompt));
    g_install_prompt.current = current;
    g_install_prompt.has_choice = choice != NULL;
    if (choice) {
        g_install_prompt.chosen = *chosen;
        g_install_prompt.choice = *choice;
    }
    if (install_needs_warning()) {
        g_install_prompt.open = true;
        draw_install_prompt(g_ui);
        return;
    }
    run_pending_install();
}

/* A on the open popup: the first or second button. */
void answer_install_prompt(void) {
    if (g_install_prompt.second) {
        g_settings.mute_kaihen_warning = true;
        char error[128] = {0};
        if (settings_save(SETTINGS_PATH, &g_settings, error, sizeof(error)) != 0)
            set_status("Could not save settings: %s", error);
    }
    run_pending_install();
}

void cancel_install_prompt(void) {
    g_install_prompt.open = false;
    set_status("Install cancelled.");
    draw_shop(g_ui);
}

void install_selected_or_current(HbPackage* current, PadState* pad) {
    (void)pad;
    if (!g_marked_count) {
        install_package(current, g_pad, NULL);
        return;
    }
    int total = 0;
    for (int i = 0; i < g_manifest.count; i++) {
        if (is_marked(&g_manifest.items[i]))
            total++;
    }
    if (!total)
        return;
    PreparedPackage* prepared = calloc((size_t)total, sizeof(*prepared));
    if (!prepared) {
        set_status("Out of memory preparing batch install.");
        return;
    }

    g_batch_active = true;
    g_batch_stop = false;
    g_batch_total = total;
    g_batch_completed = 0;
    int number = 0;
    for (int i = 0; i < g_manifest.count && !g_batch_stop; i++) {
        if (!is_marked(&g_manifest.items[i]))
            continue;
        g_batch_index = ++number;
        if (!prepare_package(&prepared[number - 1], &g_manifest.items[i], NULL, number,
                             g_pad))
            set_status("%s: %s", g_manifest.items[i].title, prepared[number - 1].error);
    }

    bool replaced_kaihen = false;
    bool replaced_okaihen = false;
    char batch_plugins[16][32];
    int batch_plugin_count = 0;
    number = 0;
    for (int i = 0; i < total && !g_batch_stop; i++) {
        g_batch_index = ++number;
        g_batch_completed = number - 1;
        if (prepared[i].ok && batch_dependencies_first(&prepared[i]) &&
            install_prepared(&prepared[i])) {
            if (replaces_kaihen(prepared[i].package)) {
                replaced_kaihen = true;
                if (strcasecmp(prepared[i].package->name, "okaihen") == 0)
                    replaced_okaihen = true;
            } else {
                batch_plugin_count = collect_installed_plugins(
                    prepared[i].package, batch_plugins, batch_plugin_count, 16);
            }
        }
        g_batch_completed = number;
    }
    if (!g_batch_stop && total) {
        g_batch_completed = total;
        draw_install_progress(g_ui, "All packages", "Finishing", 100);
    }

    g_batch_active = false;
    g_batch_stop = false;
    g_batch_index = 0;
    g_batch_total = 0;
    g_batch_completed = 0;
    clear_marks();
    free(prepared);
    clamp_selection();
    if (replaced_kaihen) {
        detect_hen();
        if ((replaced_okaihen || kaihen_system_hen_reload() == KAIHEN_HEN_RELOAD_VERSION) &&
            hen_reload_available()) {
            if (hen_reload_confirm_and_run(
                    g_ui, g_pad, "Reload kaiHEN now?",
                    "kaiHEN was updated.\n"
                    "Reload kaiHEN now without restarting the console?\n"
                    "Any running plugin process will be restarted, and brewstore "
                    "will close to the HOME Menu when the reload finishes.",
                    "kaiHEN was updated.\n")) {
                g_quit = true;
                return;
            }
        } else {
            set_status("kaiHEN updated — restart the console to apply.");
        }
    } else if (batch_plugin_count > 0) {
        hen_plugin_confirm_and_reload(g_ui, g_pad, batch_plugins, batch_plugin_count);
    }
    draw_shop(g_ui);
}
