// SPDX-License-Identifier: MIT
#include "nro.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static bool ends_with_ci(const char* text, const char* suffix) {
    const size_t text_length = strlen(text);
    const size_t suffix_length = strlen(suffix);
    return suffix_length <= text_length &&
           strcasecmp(text + text_length - suffix_length, suffix) == 0;
}

/* The test repository is a single URL: a GitHub repository (its latest
 * release is looked up when installing) or a direct asset URL. */
static bool name_contains_ci(const char* text, const char* needle) {
    const size_t length = strlen(needle);
    if (!length)
        return true;
    for (; *text; text++) {
        size_t i = 0;
        while (i < length && text[i] &&
               tolower((unsigned char)text[i]) == tolower((unsigned char)needle[i]))
            i++;
        if (i == length)
            return true;
    }
    return false;
}

static void find_nro_in(const char* directory, const char* package,
                        char* preferred, size_t preferred_size,
                        char* fallback, size_t fallback_size, int* count, int depth) {
    if (depth > 8)
        return;
    DIR* dir = opendir(directory);
    if (!dir)
        return;
    struct dirent* entry;
    while ((entry = readdir(dir))) {
        if (entry->d_name[0] == '.')
            continue;
        char path[1024];
        const int written = snprintf(path, sizeof(path), "%s/%s", directory, entry->d_name);
        if (written <= 0 || (size_t)written >= sizeof(path))
            continue;
        struct stat status;
        if (lstat(path, &status) != 0)
            continue;
        if (S_ISDIR(status.st_mode)) {
            find_nro_in(path, package, preferred, preferred_size,
                        fallback, fallback_size, count, depth + 1);
        } else if (ends_with_ci(path, ".nro")) {
            (*count)++;
            if (!fallback[0])
                snprintf(fallback, fallback_size, "%.*s", (int)fallback_size - 1, path);
            if (!preferred[0]) {
                const char* base = strrchr(path, '/');
                base = base ? base + 1 : path;
                if (name_contains_ci(base, package))
                    snprintf(preferred, preferred_size, "%s", path);
            }
        }
    }
    closedir(dir);
}

bool nro_for_package(const HbPackage* package, const char* installed_file,
                     char* out, size_t out_size) {
    out[0] = '\0';
    if (installed_file && installed_file[0] && ends_with_ci(installed_file, ".nro") &&
        access(installed_file, F_OK) == 0) {
        snprintf(out, out_size, "%s", installed_file);
        return true;
    }
    if (package->marker[0] && ends_with_ci(package->marker, ".nro") &&
        access(package->marker, F_OK) == 0) {
        snprintf(out, out_size, "%s", package->marker);
        return true;
    }
    if (strcmp(package->target, "sdmc:/") == 0)
        return false;

    char preferred[512] = "";
    char fallback[512] = "";
    int count = 0;
    find_nro_in(package->target, package->name, preferred, sizeof(preferred),
                fallback, sizeof(fallback), &count, 0);
    if (preferred[0]) {
        snprintf(out, out_size, "%s", preferred);
        return true;
    }
    if (count == 1 && fallback[0]) {
        snprintf(out, out_size, "%s", fallback);
        return true;
    }
    return false;
}

static void hbmenu_star_path(const char* nro, char* out, size_t out_size) {
    const char* slash = strrchr(nro, '/');
    if (!slash || !slash[1]) {
        out[0] = '\0';
        return;
    }
    snprintf(out, out_size, "%.*s.%s.star", (int)(slash - nro + 1), nro, slash + 1);
}

/* hbmenu keeps a .<nro>.star marker beside the NRO. If an update changes the
 * NRO filename (or directory), carry the marker over so the star survives. */
void nro_preserve_star(const char* old_nro, const char* new_nro) {
    if (!old_nro[0] || !new_nro[0] || strcmp(old_nro, new_nro) == 0)
        return;
    char old_star[1024];
    char new_star[1024];
    hbmenu_star_path(old_nro, old_star, sizeof(old_star));
    hbmenu_star_path(new_nro, new_star, sizeof(new_star));
    if (!old_star[0] || !new_star[0] || access(old_star, F_OK) != 0 ||
        access(new_star, F_OK) == 0)
        return;
    rename(old_star, new_star);
}
