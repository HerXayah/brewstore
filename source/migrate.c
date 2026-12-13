// SPDX-License-Identifier: MIT
#include "migrate.h"

#include "file_list.h"
#include "paths.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static void replace_file_prefix(const char* path, const char* old_prefix,
                               const char* new_prefix) {
    FILE* input = fopen(path, "rb");
    if (!input)
        return;
    char temporary[768];
    snprintf(temporary, sizeof(temporary), "%.760s.tmp", path);
    FILE* output = fopen(temporary, "wb");
    if (!output) {
        fclose(input);
        return;
    }
    char line[2048];
    while (fgets(line, sizeof(line), input)) {
        char* hit = strstr(line, old_prefix);
        if (hit) {
            const size_t before = (size_t)(hit - line);
            fwrite(line, 1, before, output);
            fputs(new_prefix, output);
            fputs(hit + strlen(old_prefix), output);
        } else {
            fputs(line, output);
        }
    }
    fclose(input);
    if (fclose(output) != 0) {
        remove(temporary);
        return;
    }
    remove(path);
    if (rename(temporary, path) != 0)
        remove(temporary);
}

void migrate_file_lists(void (*first)(void* user), void* user) {
    DIR* dir = opendir(INSTALLED_DIR);
    if (!dir)
        return;
    bool shown = false;
    struct dirent* entry;
    while ((entry = readdir(dir))) {
        const size_t length = strlen(entry->d_name);
        if (length <= 6 || strcmp(entry->d_name + length - 6, ".files") != 0)
            continue;
        char path[1024];
        snprintf(path, sizeof(path), INSTALLED_DIR "/%s", entry->d_name);
        if (!file_list_needs_migration(path))
            continue;
        if (!shown && first) {
            first(user);
            shown = true;
        }
        file_list_migrate(path);
    }
    closedir(dir);
}

static void rewrite_installed_paths(void) {
    DIR* dir = opendir(INSTALLED_DIR);
    if (!dir)
        return;
    struct dirent* entry;
    while ((entry = readdir(dir))) {
        if (entry->d_name[0] == '.')
            continue;
        char path[1024];
        snprintf(path, sizeof(path), INSTALLED_DIR "/%s", entry->d_name);
        replace_file_prefix(path, "sdmc:/switch/brewstore/apps/", "sdmc:/brewstore/apps/");
    }
    closedir(dir);
}

static bool move_legacy_entry(const char* name) {
    char old_path[512];
    char new_path[512];
    snprintf(old_path, sizeof(old_path), "%s/%s", LEGACY_BREWSTORE_ROOT, name);
    snprintf(new_path, sizeof(new_path), "%s/%s", BREWSTORE_ROOT, name);
    if (access(new_path, F_OK) == 0 || access(old_path, F_OK) != 0)
        return false;
    return rename(old_path, new_path) == 0;
}

void migrate_brewstore_root(void) {
    if (access(LEGACY_BREWSTORE_ROOT, F_OK) != 0)
        return;

    bool moved = false;
    bool apps_moved = false;
    if (access(BREWSTORE_ROOT, F_OK) != 0) {
        if (rename(LEGACY_BREWSTORE_ROOT, BREWSTORE_ROOT) != 0)
            return;
        moved = true;
        apps_moved = true;
    } else {
        const char* entries[] = {
            "packages.json", "test-repo.json", "repos.json", "settings.json",
            "cache", "installed", "apps"
        };
        for (size_t i = 0; i < sizeof(entries) / sizeof(entries[0]); i++) {
            if (move_legacy_entry(entries[i])) {
                moved = true;
                if (strcmp(entries[i], "apps") == 0)
                    apps_moved = true;
            }
        }
    }
    if (!moved || !apps_moved)
        return;
    rewrite_installed_paths();
    replace_file_prefix(SHORTCUTS_PATH, "sdmc:/switch/brewstore/apps/",
                        "sdmc:/brewstore/apps/");
}

static bool is_legacy_default_repository(const char* url) {
    if (!url)
        return false;
    const char* host = url;
    if (strncmp(host, "https://", 8) == 0)
        host += 8;
    if (strncasecmp(host, "www.", 4) == 0)
        host += 4;
    size_t length = strlen(host);
    while (length && host[length - 1] == '/')
        length--;
    static const char* const forms[] = {
        "raw.githubusercontent.com/HerXayah/brewstore-repo/main/packages.json",
        "raw.githubusercontent.com/HerXayah/brewstore-repo/master/packages.json",
        "raw.githubusercontent.com/HerXayah/brewstore-repo/refs/heads/main/packages.json",
        "github.com/HerXayah/brewstore-repo/raw/main/packages.json",
        "github.com/HerXayah/brewstore-repo/raw/master/packages.json",
    };
    for (size_t i = 0; i < sizeof(forms) / sizeof(forms[0]); i++) {
        if (strlen(forms[i]) == length && strncasecmp(host, forms[i], length) == 0)
            return true;
    }
    return false;
}

int migrate_default_repository(RepoList* repos, char* error, size_t error_size) {
    int new_index = -1;
    for (int i = 0; i < repos->count; i++)
        if (strcmp(repos->urls[i], DEFAULT_REPO_URL) == 0) {
            new_index = i;
            break;
        }
    bool changed = false;
    for (int i = 0; i < repos->count; ) {
        if (!is_legacy_default_repository(repos->urls[i])) {
            i++;
            continue;
        }
        if (new_index >= 0 && new_index != i) {
            repos->enabled[new_index] = repos->enabled[new_index] || repos->enabled[i];
            repos_remove(repos, i);
            if (i < new_index)
                new_index--;
        } else {
            snprintf(repos->urls[i], sizeof(repos->urls[i]), "%s", DEFAULT_REPO_URL);
            new_index = i;
        }
        changed = true;
        i++;
    }
    if (changed && repos_save(REPOS_PATH, repos, error, error_size) != 0)
        return -1;
    return 0;
}
