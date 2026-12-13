// SPDX-License-Identifier: MIT
// Install state of the catalogue packages: what is installed, at which version, and the status line.
#include "app.h"

void set_status(const char* format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(g_status, sizeof(g_status), format, args);
    va_end(args);
    app_log("status: %s", g_status);
}

/* Install state lives in the package's record (install_record.h). A record
 * without a version only carries libraries or dependencies: no install state. */
bool read_state(const HbPackage* package, char* version, size_t version_size,
                       char* hash, size_t hash_size, char* installed_file,
                       size_t installed_file_size, unsigned long long* installed_at,
                       unsigned long long* updated_at) {
    InstallRecord record;
    const bool ok = record_read(INSTALLED_DIR, package->name, &record) && record.version[0];
    snprintf(version, version_size, "%s", ok ? record.version : "");
    snprintf(hash, hash_size, "%s", ok ? record.sha256 : "");
    if (installed_file && installed_file_size)
        snprintf(installed_file, installed_file_size, "%s", ok ? record.file : "");
    if (installed_at)
        *installed_at = ok ? record.installed_at : 0;
    if (updated_at)
        *updated_at = ok ? record.updated_at : 0;
    return ok;
}

void write_state(const HbPackage* package, const char* hash,
                        const char* installed_file, unsigned long long installed_at,
                        unsigned long long updated_at) {
    InstallRecord record;
    record_read(INSTALLED_DIR, package->name, &record);
    snprintf(record.version, sizeof(record.version), "%s", package->version);
    snprintf(record.sha256, sizeof(record.sha256), "%s", hash ? hash : "");
    snprintf(record.file, sizeof(record.file), "%s", installed_file ? installed_file : "");
    record.installed_at = installed_at;
    record.updated_at = updated_at;
    if (record_write(INSTALLED_DIR, package->name, &record) != 0)
        app_log("record: cannot write %s", package->name);
}

/* Marks a package as installed only for another (or clears that mark). */
void set_automatic(const HbPackage* package, bool automatic) {
    InstallRecord record;
    record_read(INSTALLED_DIR, package->name, &record);
    if (record.automatic == automatic)
        return;
    record.automatic = automatic;
    record_write(INSTALLED_DIR, package->name, &record);
}

bool is_automatic(const HbPackage* package) {
    InstallRecord record;
    return record_read(INSTALLED_DIR, package->name, &record) && record.automatic;
}

/* Where packages without a fixed target install. Stock hbmenu lists only the
 * entries directly in sdmc:/switch, and shows a folder there as an app only
 * when it holds <folder>.nro or a single NRO; anything deeper is a folder to
 * open, and anything outside sdmc:/switch is not shown. So with stock hbmenu
 * apps go to sdmc:/switch/<name>; the fork shows them anywhere through
 * shortcuts.txt. */
const char* install_root(void) {
    return g_hbmenu_fork ? g_settings.default_install_path : "sdmc:/switch";
}

bool directory_nonempty(const char* path) {
    DIR* dir = opendir(path);
    if (!dir)
        return false;
    struct dirent* entry;
    bool found = false;
    while ((entry = readdir(dir))) {
        if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0) {
            found = true;
            break;
        }
    }
    closedir(dir);
    return found;
}

bool file_list_has_existing(const HbPackage* package) {
    char list_path[512];
    snprintf(list_path, sizeof(list_path), INSTALLED_DIR "/%s.files", package->name);
    FILE* list = fopen(list_path, "rb");
    if (!list)
        return 0;
    char line[1200];
    bool found = false;
    while (fgets(line, sizeof(line), list)) {
        const char* path = NULL;
        if (!file_list_parse_line(line, NULL, &path))
            continue;
        if (strncmp(path, "sdmc:/", 6) == 0 && !strstr(path, "..") &&
            access(path, F_OK) == 0) {
            found = true;
            break;
        }
    }
    fclose(list);
    return found;
}

bool is_installed(const HbPackage* package) {
    if (strcasecmp(package->name, "kaihen") == 0)
        return g_hen_present && !g_hen_okaihen;
    if (strcasecmp(package->name, "okaihen") == 0)
        return g_hen_present && g_hen_okaihen;
    if (strcasecmp(package->name, "hbmenu") == 0)
        return g_hbmenu_present && g_hbmenu_fork;
    if (strcasecmp(package->name, "hbmenu-official") == 0)
        return g_hbmenu_present && !g_hbmenu_fork;
    {
        char version[64];
        char hash[65];
        char file[512];
        if (read_state(package, version, sizeof(version), hash, sizeof(hash),
                       file, sizeof(file), NULL, NULL)) {
            if (file[0] && access(file, F_OK) == 0)
                return true;
            if (package->marker[0] && access(package->marker, F_OK) == 0)
                return true;
            if (strcmp(package->target, "sdmc:/switch") != 0 &&
                strcmp(package->target, "sdmc:/") != 0 &&
                directory_nonempty(package->target))
                return true;
        }
    }
    if (package->marker[0] && access(package->marker, F_OK) == 0)
        return true;
    return file_list_has_existing(package);
}

void format_installed_time(unsigned long long timestamp, char* out, size_t out_size) {
    out[0] = '\0';
    if (!timestamp)
        return;
    const time_t value = (time_t)timestamp;
    struct tm parts;
    if (localtime_r(&value, &parts))
        strftime(out, out_size, "%Y-%m-%d %H:%M", &parts);
}

/* The list needs rebuilding (filter, sort, category or search changed). */
void invalidate_visible(void) {
    g_visible_dirty = true;
}

/* What is installed changed: re-read install state from the SD card too. */
void invalidate_states(void) {
    invalidate_visible();
    if (g_installed && g_installed_capacity > 0)
        memset(g_installed, 0, sizeof(*g_installed) * (size_t)g_installed_capacity);
}

unsigned long long package_published_timestamp(const HbPackage* package) {
    if (!package->published[0])
        return 0;
    char* end = NULL;
    const unsigned long long published = strtoull(package->published, &end, 10);
    return published && end && *end == '\0' ? published : 0;
}

const InstalledState* package_state(const HbPackage* package) {
    const int index = (int)(package - g_manifest.items);
    if (index < 0 || index >= g_manifest.count)
        return NULL;
    if (!g_installed[index].checked) {
        InstalledState* state = &g_installed[index];
        state->installed = is_installed(package);
        if (state->installed) {
            char installed_version[64];
            char installed_hash[65];
            if (read_state(package, installed_version, sizeof(installed_version),
                           installed_hash, sizeof(installed_hash), NULL, 0,
                           &state->installed_at, &state->updated_at)) {
                state->times_known = true;
                if (version_is_newer(package->version, installed_version) ||
                    (package->sha256[0] && installed_hash[0] &&
                     strcasecmp(package->sha256, installed_hash) != 0))
                    state->update = true;
            } else {
                const unsigned long long published = package_published_timestamp(package);
                struct stat installed_status;
                if (published && package->marker[0] &&
                    stat(package->marker, &installed_status) == 0 &&
                    installed_status.st_mtime > 0 &&
                    (unsigned long long)installed_status.st_mtime < published)
                    state->update = true;
            }
        } else {
            state->times_known = true;
        }
        state->checked = true;
    }
    return &g_installed[index];
}

const char* display_version(const HbPackage* package) {
    if (strcmp(package->version, "latest") == 0 ||
        strcmp(package->version, "test") == 0 ||
        strcmp(package->version, "unknown") == 0)
        return "Latest release";
    return package->version;
}

void installed_record(const char* name, const char* suffix, char* out, size_t out_size) {
    snprintf(out, out_size, INSTALLED_DIR "/%s%s", name, suffix);
}

const char* package_title(const char* name) {
    for (int i = 0; i < g_manifest.count; i++) {
        if (strcmp(g_manifest.items[i].name, name) == 0)
            return g_manifest.items[i].title;
    }
    return name;
}
