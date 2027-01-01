// SPDX-License-Identifier: MIT
// Loading the catalogues: repository caches, downloads and the test repository.
#include "app.h"
#include "catalog_messages.h"

void catalog_log(const char* format, ...) {
    char line[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (g_catalog_log)
        fprintf(g_catalog_log, "%s\n", line);
    app_log("catalog: %s", line);
}

bool append_package(HbPackage package) {
    if (g_manifest.count >= HB_PACKAGES_SANITY_MAX) {
        snprintf(g_manifest_error, sizeof(g_manifest_error),
                 "catalogue exceeds %d packages", HB_PACKAGES_SANITY_MAX);
        return false;
    }
    for (int existing = 0; existing < g_manifest.count; existing++) {
        if (strcasecmp(g_manifest.items[existing].name, package.name) == 0)
            return true;
    }
    if (!package.target_explicit) {
        const char* root = install_root();
        const size_t path_length = strlen(root);
        const size_t name_length = strlen(package.name);
        if (path_length + 1 + name_length + 1 <= sizeof(package.target)) {
            memcpy(package.target, root, path_length);
            package.target[path_length] = '/';
            memcpy(package.target + path_length + 1, package.name,
                   name_length + 1);
        } else {
            snprintf(package.target, sizeof(package.target),
                     "sdmc:/switch/%.63s", package.name);
        }
    }
    if (strcmp(package.author, "Unknown") == 0) {
        char owner[128];
        char repo[128];
        if (github_repo_parts(package.url, owner, sizeof(owner),
                              repo, sizeof(repo)) == 0)
            snprintf(package.author, sizeof(package.author), "%.63s", owner);
    }
    if (hb_list_push(&g_manifest, &package) != 0) {
        snprintf(g_manifest_error, sizeof(g_manifest_error),
                 "out of memory adding %s", package.name);
        return false;
    }
    return true;
}

void repo_cache_path(const char* url, char* out, size_t out_size) {
    u32 hash = 2166136261u;
    for (const unsigned char* p = (const unsigned char*)url; *p; p++) {
        hash ^= *p;
        hash *= 16777619u;
    }
    snprintf(out, out_size, REPO_CACHE_DIR "/%08x.json", hash);
}

int validate_cache_file(const char* path, char* err, size_t err_size) {
    HbPackageList list = {0};
    CatalogStats stats;
    const int result = catalog_load(path, &list, &stats, err, err_size);
    hb_list_free(&list);
    return result == 0 ? 0 : -1;
}

int fill_cache(const char* url, const char* cache, bool fetch,
                      char* err, size_t err_size) {
    char validation_error[256] = "";
    const bool cache_exists = access(cache, F_OK) == 0;
    const bool have_old = cache_exists &&
                          validate_cache_file(cache, validation_error,
                                              sizeof(validation_error)) == 0;
    if (cache_exists && !have_old) {
        remove(cache);
        g_cache_corrupt = true;
        if (!fetch)
            snprintf(err, err_size, "catalog cache was corrupt");
    }
    if (!fetch && have_old)
        return 0;
    if (!g_network_ready)
        return have_old ? 1 : -1;

    char temporary[700];
    snprintf(temporary, sizeof(temporary), "%s.new", cache);
    char hash[65];
    if (http_download(url, temporary, hash, err, err_size) != 0) {
        remove(temporary);
        return have_old ? 1 : -1;
    }
    if (validate_cache_file(temporary, err, err_size) != 0) {
        remove(temporary);
        return have_old ? 1 : -1;
    }
    remove(cache);
    if (rename(temporary, cache) != 0) {
        remove(temporary);
        return have_old ? 1 : -1;
    }
    return 0;
}

void load_catalog_file(const char* path, int* failures, char* err, size_t err_size) {
    HbPackageList catalog_list = {0};
    CatalogStats catalog_stats;
    if (catalog_load(path, &catalog_list, &catalog_stats, err, err_size) != 0) {
        catalog_log("FAIL %s: %s", path, err);
        (*failures)++;
    } else {
        for (int i = 0; i < catalog_list.count; i++)
            append_package(catalog_list.items[i]);
        catalog_log("OK %s catalogue packages=%d skipped=%d",
                    path, catalog_stats.packages, catalog_stats.skipped);
    }
    hb_list_free(&catalog_list);
}

void load_test_repo(int* failures, char* err, size_t err_size) {
    if (access(TEST_REPO_PATH, F_OK) != 0)
        return;
    HbPackage package;
    if (!test_repo_load(&package, err, err_size)) {
        catalog_log("FAIL %s: %s", TEST_REPO_PATH, err);
        (*failures)++;
        return;
    }
    append_package(package);
}

void detect_hen(void) {
    g_hen_present = access(KAIHEN_HEN_MAIN, F_OK) == 0;
    g_hen_okaihen = g_hen_present && kaihen_is_okaihen(KAIHEN_HEN_MAIN);
}

void detect_hbmenu(void) {
    g_hbmenu_present = access(HBMENU_PATH, F_OK) == 0;
    g_hbmenu_version[0] = '\0';
    if (g_hbmenu_present)
        nro_display_version(HBMENU_PATH, g_hbmenu_version, sizeof(g_hbmenu_version));
    g_hbmenu_fork = g_hbmenu_present && strncmp(g_hbmenu_version, HBMENU_FORK_VERSION,
                                                sizeof(HBMENU_FORK_VERSION) - 1) == 0;
    if (g_hbmenu_fork)
        remove(STOCK_HBMENU_WARNED); /* warn again if the fork is replaced later */
}

/* Once, after the catalogues loaded (which sets the status line): apps that an
 * earlier install put outside sdmc:/switch are hidden by stock hbmenu. */
void warn_hidden_apps(void) {
    if (g_hbmenu_fork || strcmp(g_settings.default_install_path, "sdmc:/switch") == 0 ||
        !directory_nonempty(g_settings.default_install_path) ||
        access(STOCK_HBMENU_WARNED, F_OK) == 0)
        return;
    set_status("Stock hbmenu: apps in %.80s are hidden. Reinstall them to move them to "
               "sdmc:/switch.", g_settings.default_install_path);
    FILE* marker = fopen(STOCK_HBMENU_WARNED, "wb");
    if (marker)
        fclose(marker);
}

bool catalogs_stale(void) {
    FILE* file = fopen(CATALOG_STAMP_PATH, "rb");
    if (!file)
        return true;
    unsigned long long stamp = 0;
    const bool read = fscanf(file, "%llu", &stamp) == 1;
    fclose(file);
    const unsigned long long now = (unsigned long long)time(NULL);
    /* A clock that went backwards also makes the stamp unusable. */
    return !read || now < stamp || now - stamp >= CATALOG_MAX_AGE;
}

void stamp_catalogs(void) {
    FILE* file = fopen(CATALOG_STAMP_PATH ".tmp", "wb");
    if (!file)
        return;
    const bool written = fprintf(file, "%llu\n", (unsigned long long)time(NULL)) > 0;
    if (fclose(file) != 0 || !written) {
        remove(CATALOG_STAMP_PATH ".tmp");
        return;
    }
    remove(CATALOG_STAMP_PATH);
    rename(CATALOG_STAMP_PATH ".tmp", CATALOG_STAMP_PATH);
}

void refresh_catalogs(bool fetch) {
    /* g_manifest.items may be reallocated only during this refresh. No UI/state
     * pointer may survive across it; g_visible and package_state use indices
     * or are rebuilt after loading. */
    icon_prefetch_stop();
    char error[256] = {0};
    int failures = 0;
    int downloaded = 0;
    char download_error[256] = "";
    hb_list_free(&g_manifest);
    g_manifest_error[0] = '\0';
    g_cache_corrupt = false;
    invalidate_states();
    path_mkdirs(REPO_CACHE_DIR);
    g_catalog_log = fopen(CACHE_DIR "/catalog.log", "w");

    load_test_repo(&failures, error, sizeof(error));

    for (int i = 0; i < g_repos.count; i++) {
        if (!g_repos.enabled[i])
            continue;
        char cache[640];
        repo_cache_path(g_repos.urls[i], cache, sizeof(cache));
        const int cached = fill_cache(g_repos.urls[i], cache, fetch, error, sizeof(error));
        if (cached != 0) {
            catalog_log("FAIL repo %s: %s",
                        g_repos.urls[i], error);
            if (error[0])
                snprintf(download_error, sizeof(download_error), "%s", error);
            failures++;
            if (cached < 0)
                continue;
        } else if (fetch) {
            downloaded++;
        }
        load_catalog_file(cache, &failures, error, sizeof(error));
    }

    /* One catalogue that cannot be reached must not make every start
     * download the others again. */
    if (downloaded)
        stamp_catalogs();

    catalog_log("TOTAL packages=%d failures=%d", g_manifest.count, failures);
    if (g_catalog_log) {
        fclose(g_catalog_log);
        g_catalog_log = NULL;
    }

    if (ensure_installed_capacity(g_manifest.count) != 0)
        snprintf(g_manifest_error, sizeof(g_manifest_error), "out of memory for installed state");
    else
        ensure_visible_capacity(g_manifest.count);
    clamp_selection();

    if (!g_manifest.count) {
        char empty_status[256];
        catalog_empty_status(empty_status, sizeof(empty_status), g_manifest_error,
                             download_error, g_repos.count, g_cache_corrupt);
        set_status("%s", empty_status);
    } else {
        if (g_cache_corrupt)
            set_status("Loaded %d package%s; catalog cache was corrupt.",
                       g_manifest.count, g_manifest.count == 1 ? "" : "s");
        else
            set_status("Loaded %d package%s%s", g_manifest.count,
                       g_manifest.count == 1 ? "" : "s",
                       failures ? " (some catalogs unavailable)" : "");
    }
}
