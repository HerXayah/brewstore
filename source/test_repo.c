// SPDX-License-Identifier: MIT
#include "test_repo.h"

#include "github.h"
#include "paths.h"

#include <stdio.h>
#include <string.h>

static bool url_asset_name(const char* url, char* out, size_t out_size) {
    const char* slash = strrchr(url, '/');
    if (!slash || !slash[1])
        return false;
    const char* end = strchr(slash + 1, '?');
    const size_t length = end ? (size_t)(end - slash - 1) : strlen(slash + 1);
    if (!length || length >= out_size)
        return false;
    for (size_t i = 0; i < length; i++) {
        const char c = slash[1 + i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_'))
            return false;
    }
    memcpy(out, slash + 1, length);
    out[length] = '\0';
    return true;
}

bool test_repo_package(const char* url, HbPackage* package, char* err, size_t err_size) {
    if (strchr(url, '"') || strchr(url, '\\') || strchr(url, '\n') || strchr(url, '\r')) {
        snprintf(err, err_size, "URL contains unsupported characters");
        return false;
    }
    if (strncmp(url, "https://", 8) != 0) {
        snprintf(err, err_size, "URL must use https");
        return false;
    }
    if (strlen(url) >= sizeof(package->url)) {
        snprintf(err, err_size, "URL is too long");
        return false;
    }

    const bool direct = strstr(url, "/releases/download/") ||
                        strstr(url, "/archive/") ||
                        strstr(url, "/download/") ||
                        strstr(url, ".zip") ||
                        strstr(url, ".tar") ||
                        strstr(url, ".tgz") ||
                        strstr(url, ".txz") ||
                        strstr(url, ".nro");
    memset(package, 0, sizeof(*package));
    if (direct) {
        if (!url_asset_name(url, package->asset, sizeof(package->asset))) {
            snprintf(err, err_size, "cannot derive an asset name from the URL");
            return false;
        }
        const char* asset = package->asset;
        snprintf(package->name, sizeof(package->name), "%.*s",
                 (int)(strcspn(asset, ".") ? strcspn(asset, ".") : strlen(asset)), asset);
        if (!package->name[0] || strcmp(package->name, ".") == 0 ||
            strcmp(package->name, "..") == 0)
            snprintf(package->name, sizeof(package->name), "test-package");
    } else if (github_repo_name(url, package->name, sizeof(package->name)) != 0) {
        snprintf(err, err_size, "not a GitHub repository or direct asset URL");
        return false;
    }

    snprintf(package->title, sizeof(package->title), "%s", package->name);
    snprintf(package->author, sizeof(package->author), "Unknown");
    char owner[128];
    char repo[128];
    if (github_repo_parts(url, owner, sizeof(owner), repo, sizeof(repo)) == 0)
        snprintf(package->author, sizeof(package->author), "%.63s", owner);
    snprintf(package->version, sizeof(package->version), "latest");
    snprintf(package->url, sizeof(package->url), "%s", url);
    snprintf(package->release, sizeof(package->release), "%s", direct ? "" : "latest");
    snprintf(package->branch, sizeof(package->branch), "main");
    package->shortcut = true;
    package->readme_fallback = true;
    package->category = HBPKG_CAT_APP;
    return true;
}

bool test_repo_save(const char* url, char* err, size_t err_size) {
    HbPackage package;
    if (!test_repo_package(url, &package, err, err_size))
        return false;
    char temporary[640];
    snprintf(temporary, sizeof(temporary), TEST_REPO_PATH ".tmp");
    FILE* file = fopen(temporary, "wb");
    if (!file) {
        snprintf(err, err_size, "cannot create test-repo.json");
        return false;
    }
    fprintf(file, "%s\n", url);
    if (fclose(file) != 0) {
        remove(temporary);
        snprintf(err, err_size, "cannot write test-repo.json");
        return false;
    }
    char readme_cache[512];
    snprintf(readme_cache, sizeof(readme_cache), README_DIR "/%s.txt", package.name);
    remove(readme_cache);
    remove(TEST_REPO_PATH);
    if (rename(temporary, TEST_REPO_PATH) != 0) {
        remove(temporary);
        snprintf(err, err_size, "cannot replace test-repo.json");
        return false;
    }
    return true;
}

bool test_repo_load(HbPackage* package, char* err, size_t err_size) {
    FILE* file = fopen(TEST_REPO_PATH, "rb");
    if (!file) {
        snprintf(err, err_size, "no test repository");
        return false;
    }
    char url[600] = "";
    const bool read = fgets(url, sizeof(url), file) != NULL;
    fclose(file);
    url[strcspn(url, "\r\n")] = '\0';
    if (!read) {
        snprintf(err, err_size, "test-repo.json is empty");
        return false;
    }
    return test_repo_package(url, package, err, err_size);
}
