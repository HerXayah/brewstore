// SPDX-License-Identifier: MIT
#include "install_record.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* Files older versions kept next to the record, one per topic. */
static const char* const legacy_suffixes[] = { ".libs", ".deps", ".auto" };
#define LEGACY_COUNT (sizeof(legacy_suffixes) / sizeof(legacy_suffixes[0]))

static int join(char* out, size_t out_size, const char* dir, const char* name,
                const char* suffix) {
    const int written = snprintf(out, out_size, "%s/%s%s", dir, name, suffix);
    return written > 0 && (size_t)written < out_size ? 0 : -1;
}

/* The record is written to .<name>.tmp first; a package name never starts
 * with '.', so the temporary cannot be mistaken for a record. */
static int temporary_path(char* out, size_t out_size, const char* dir, const char* name) {
    const int written = snprintf(out, out_size, "%s/.%s.tmp", dir, name);
    return written > 0 && (size_t)written < out_size ? 0 : -1;
}

static void trim(char* line) {
    line[strcspn(line, "\r\n")] = '\0';
}

static bool copy_value(char* out, size_t out_size, const char* value) {
    if (strlen(value) >= out_size)
        return false;
    strcpy(out, value);
    return true;
}

static void add_lib(InstallRecord* record, const char* soname) {
    if (!soname[0] || record->lib_count >= RECORD_MAX_LIBS ||
        strlen(soname) >= sizeof(record->libs[0]))
        return;
    for (int i = 0; i < record->lib_count; i++) {
        if (strcmp(record->libs[i], soname) == 0)
            return;
    }
    strcpy(record->libs[record->lib_count++], soname);
}

static void add_depend(InstallRecord* record, const char* appid) {
    if (strlen(appid) != HBPKG_APPID_LEN || record->depends_count >= HBPKG_MAX_DEPENDS)
        return;
    for (int i = 0; i < record->depends_count; i++) {
        if (strcasecmp(record->depends[i], appid) == 0)
            return;
    }
    strcpy(record->depends[record->depends_count++], appid);
}

static bool parse(FILE* file, InstallRecord* record) {
    char line[640];
    if (!fgets(line, sizeof(line), file))
        return false;
    trim(line);
    if (!copy_value(record->version, sizeof(record->version), line))
        return false;
    while (fgets(line, sizeof(line), file)) {
        trim(line);
        if (strncmp(line, "sha256=", 7) == 0) {
            if (!copy_value(record->sha256, sizeof(record->sha256), line + 7))
                return false;
        } else if (strncmp(line, "file=", 5) == 0) {
            if (!copy_value(record->file, sizeof(record->file), line + 5))
                return false;
        } else if (strncmp(line, "installed=", 10) == 0) {
            record->installed_at = strtoull(line + 10, NULL, 10);
        } else if (strncmp(line, "updated=", 8) == 0) {
            record->updated_at = strtoull(line + 8, NULL, 10);
        } else if (strcmp(line, "auto=1") == 0) {
            record->automatic = true;
        } else if (strncmp(line, "lib=", 4) == 0) {
            add_lib(record, line + 4);
        } else if (strncmp(line, "dep=", 4) == 0) {
            add_depend(record, line + 4);
        }
    }
    return true;
}

bool record_read(const char* dir, const char* name, InstallRecord* record) {
    memset(record, 0, sizeof(*record));
    char path[640];
    if (join(path, sizeof(path), dir, name, "") != 0)
        return false;
    FILE* file = fopen(path, "rb");
    if (!file) {
        /* Interrupted between removing the old record and renaming the new. */
        if (temporary_path(path, sizeof(path), dir, name) != 0 || !(file = fopen(path, "rb")))
            return false;
    }
    const bool ok = parse(file, record);
    fclose(file);
    if (!ok)
        memset(record, 0, sizeof(*record));
    return ok;
}

int record_write(const char* dir, const char* name, const InstallRecord* record) {
    char path[640];
    char temporary[640];
    if (join(path, sizeof(path), dir, name, "") != 0 ||
        temporary_path(temporary, sizeof(temporary), dir, name) != 0)
        return -1;
    FILE* file = fopen(temporary, "wb");
    if (!file)
        return -1;
    /* Version first, then sha256: the layout older brewstore versions read. */
    fprintf(file, "%s\nsha256=%s\n", record->version, record->sha256);
    if (record->file[0])
        fprintf(file, "file=%s\n", record->file);
    fprintf(file, "installed=%llu\nupdated=%llu\n", record->installed_at, record->updated_at);
    if (record->automatic)
        fputs("auto=1\n", file);
    for (int i = 0; i < record->lib_count; i++)
        fprintf(file, "lib=%s\n", record->libs[i]);
    for (int i = 0; i < record->depends_count; i++)
        fprintf(file, "dep=%s\n", record->depends[i]);
    if (fclose(file) != 0) {
        remove(temporary);
        return -1;
    }
    remove(path);
    if (rename(temporary, path) != 0) {
        remove(temporary);
        return -1;
    }
    return 0;
}

void record_remove(const char* dir, const char* name) {
    char path[640];
    if (join(path, sizeof(path), dir, name, "") == 0)
        remove(path);
    if (temporary_path(path, sizeof(path), dir, name) == 0)
        remove(path);
    for (size_t i = 0; i < LEGACY_COUNT; i++) {
        if (join(path, sizeof(path), dir, name, legacy_suffixes[i]) == 0)
            remove(path);
    }
}

/* Returns the index of the legacy suffix `entry` ends with, or -1. The package
 * name before it goes to name. */
static int legacy_entry(const char* entry, char* name, size_t name_size) {
    const size_t length = strlen(entry);
    for (size_t i = 0; i < LEGACY_COUNT; i++) {
        const size_t suffix = strlen(legacy_suffixes[i]);
        if (length > suffix && strcmp(entry + length - suffix, legacy_suffixes[i]) == 0 &&
            length - suffix < name_size) {
            memcpy(name, entry, length - suffix);
            name[length - suffix] = '\0';
            return (int)i;
        }
    }
    return -1;
}

static void read_lines(const char* path, InstallRecord* record, bool libs) {
    FILE* file = fopen(path, "rb");
    if (!file)
        return;
    char line[128];
    while (fgets(line, sizeof(line), file)) {
        trim(line);
        if (libs)
            add_lib(record, line);
        else
            add_depend(record, line);
    }
    fclose(file);
}

int record_migrate(const char* dir) {
    DIR* listing = opendir(dir);
    if (!listing)
        return -1;
    /* Collect names first: the directory changes while migrating. */
    char (*names)[64] = NULL;
    int count = 0;
    int capacity = 0;
    struct dirent* entry;
    while ((entry = readdir(listing))) {
        char name[64];
        if (legacy_entry(entry->d_name, name, sizeof(name)) < 0)
            continue;
        bool seen = false;
        for (int i = 0; i < count && !seen; i++)
            seen = strcmp(names[i], name) == 0;
        if (seen)
            continue;
        if (count == capacity) {
            const int next = capacity ? capacity * 2 : 16;
            char (*grown)[64] = realloc(names, sizeof(*names) * (size_t)next);
            if (!grown)
                break;
            names = grown;
            capacity = next;
        }
        strcpy(names[count++], name);
    }
    closedir(listing);

    int migrated = 0;
    for (int i = 0; i < count; i++) {
        InstallRecord record;
        record_read(dir, names[i], &record);
        char path[640];
        if (join(path, sizeof(path), dir, names[i], ".libs") == 0)
            read_lines(path, &record, true);
        if (join(path, sizeof(path), dir, names[i], ".deps") == 0)
            read_lines(path, &record, false);
        if (join(path, sizeof(path), dir, names[i], ".auto") == 0 && access(path, F_OK) == 0)
            record.automatic = true;
        if (record_write(dir, names[i], &record) != 0)
            continue; /* keep the old files; try again next start */
        for (size_t j = 0; j < LEGACY_COUNT; j++) {
            if (join(path, sizeof(path), dir, names[i], legacy_suffixes[j]) == 0)
                remove(path);
        }
        migrated++;
    }
    free(names);
    return migrated;
}

/* A record file is named exactly after its package: no dot in front (the
 * temporary) and none of the suffixes of the files kept next to it. */
static bool record_entry(const char* entry) {
    if (!isalnum((unsigned char)entry[0]))
        return false;
    static const char* const others[] = { ".files", ".files.tmp", ".files.old", ".libs",
                                          ".deps", ".auto", ".tmp" };
    const size_t length = strlen(entry);
    for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
        const size_t suffix = strlen(others[i]);
        if (length > suffix && strcmp(entry + length - suffix, others[i]) == 0)
            return false;
    }
    return true;
}

void record_each(const char* dir,
                 bool (*visit)(const char* name, const InstallRecord* record, void* user),
                 void* user) {
    DIR* listing = opendir(dir);
    if (!listing)
        return;
    struct dirent* entry;
    while ((entry = readdir(listing))) {
        if (!record_entry(entry->d_name) || strlen(entry->d_name) >= 64)
            continue;
        InstallRecord record;
        if (record_read(dir, entry->d_name, &record) && !visit(entry->d_name, &record, user))
            break;
    }
    closedir(listing);
}
