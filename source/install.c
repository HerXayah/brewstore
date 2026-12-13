// SPDX-License-Identifier: MIT
#include "install.h"

#include "archive.h"
#include "file_list.h"
#include "kaihen_libs.h"
#include "zip.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void progress(const InstallEnv* env, const HbPackage* package, const char* step,
                     int percent) {
    if (env->progress)
        env->progress(package, step, percent, env->user);
}

static void run(const InstallEnv* env, void (*work)(void* job), void* job) {
    if (env->run)
        env->run(work, job);
    else
        work(job);
}

void install_prune_empty_parents(char* path) {
    char* slash = strrchr(path, '/');
    while (slash) {
        *slash = '\0';
        if (strcmp(path, "sdmc:") == 0 || strcmp(path, "sdmc:/") == 0 ||
            strcmp(path, "sdmc:/switch") == 0 || strcmp(path, "sdmc:/brewstore") == 0 ||
            strcmp(path, "sdmc:/kaihen") == 0 || strcmp(path, KAIHEN_LIB_DIR) == 0 ||
            strcmp(path, "sdmc:/kaihen/plugins") == 0 || strcmp(path, "sdmc:/kaihen/modules") == 0)
            break;
        if (rmdir(path) != 0)
            break;
        slash = strrchr(path, '/');
    }
}

/* A file list entry brewstore may delete: on the SD card, not its root, and
 * not one of kaiHEN's own files. */
static bool removable(const char* path) {
    return strncmp(path, "sdmc:/", 6) == 0 && !strstr(path, "..") &&
           strcmp(path, "sdmc:/") != 0 && !kaihen_system_file(path);
}

/* --- File list of an install -------------------------------------------- */

/* The new list is written to <name>.files.tmp while installing; the previous
 * one waits as <name>.files.old until the install succeeds. */
typedef struct {
    const InstallEnv* env;
    const HbPackage* package;
    FILE* list;
    char temporary[768];
    char final[768];
} Capture;

static void capture_begin(Capture* capture, const InstallEnv* env, const HbPackage* package) {
    memset(capture, 0, sizeof(*capture));
    capture->env = env;
    capture->package = package;
    snprintf(capture->final, sizeof(capture->final), "%s/%s.files", env->installed_dir,
             package->name);
    snprintf(capture->temporary, sizeof(capture->temporary), "%.762s.tmp", capture->final);
    char old[800];
    snprintf(old, sizeof(old), "%s.old", capture->final);
    remove(old);
    rename(capture->final, old);
    capture->list = fopen(capture->temporary, "wb");
}

static void capture_add(Capture* capture, const char* path) {
    if (capture->list && path[0])
        file_list_write_entry(capture->list, path);
}

static unsigned int path_hash(const char* path) {
    unsigned int hash = 2166136261u;
    while (*path)
        hash = (hash ^ (unsigned char)*path++) * 16777619u;
    return hash;
}

/* Deletes the files old_path lists that new_path does not, unless changed
 * since they were installed. */
static void remove_stale_files(const char* old_path, const char* new_path) {
    FILE* new_file = fopen(new_path, "rb");
    if (!new_file)
        return;
    if (fseek(new_file, 0, SEEK_END) != 0) {
        fclose(new_file);
        return;
    }
    const long size = ftell(new_file);
    rewind(new_file);
    if (size <= 0) {
        fclose(new_file);
        return;
    }
    char* data = malloc((size_t)size + 1);
    if (!data) {
        fclose(new_file);
        return;
    }
    const size_t length = fread(data, 1, (size_t)size, new_file);
    fclose(new_file);
    data[length] = '\0';

    int lines = 0;
    for (size_t i = 0; i < length; i++) {
        if (data[i] == '\n')
            lines++;
    }
    size_t capacity = 16;
    while (capacity < (size_t)lines * 2 + 1)
        capacity <<= 1;
    int* slots = calloc(capacity, sizeof(int));
    if (!slots) {
        free(data);
        return;
    }

    for (char* line = data; line < data + length; ) {
        char* end = strchr(line, '\n');
        if (end)
            *end = '\0';
        const char* path = NULL;
        if (file_list_parse_line(line, NULL, &path) && path[0]) {
            unsigned int slot = path_hash(path) & (unsigned int)(capacity - 1);
            while (slots[slot])
                slot = (slot + 1) & (unsigned int)(capacity - 1);
            slots[slot] = (int)(path - data) + 1;
        }
        if (!end)
            break;
        line = end + 1;
    }
    FILE* old_file = fopen(old_path, "rb");
    if (!old_file) {
        free(slots);
        free(data);
        return;
    }
    char line[1200];
    while (fgets(line, sizeof(line), old_file)) {
        char expected_sha[65];
        const char* entry_path = NULL;
        if (!file_list_parse_line(line, expected_sha, &entry_path) || !removable(entry_path))
            continue;
        unsigned int slot = path_hash(entry_path) & (unsigned int)(capacity - 1);
        bool found = false;
        while (slots[slot]) {
            if (strcmp(data + slots[slot] - 1, entry_path) == 0) {
                found = true;
                break;
            }
            slot = (slot + 1) & (unsigned int)(capacity - 1);
        }
        if (!found) {
            const FileListStatus status = file_list_check(entry_path, expected_sha);
            if (status == FILE_LIST_MATCH || status == FILE_LIST_UNHASHED) {
                char path[1024];
                snprintf(path, sizeof(path), "%s", entry_path);
                remove(path);
                install_prune_empty_parents(path);
            }
        }
    }
    fclose(old_file);
    free(slots);
    free(data);
}

static void capture_finish(Capture* capture) {
    if (!capture->final[0])
        return;
    char old[800];
    snprintf(old, sizeof(old), "%s.old", capture->final);
    if (!capture->list) {
        remove(capture->final);
        rename(old, capture->final);
        return;
    }
    fclose(capture->list);
    capture->list = NULL;
    remove(capture->final);
    if (rename(capture->temporary, capture->final) != 0) {
        remove(capture->temporary);
        rename(old, capture->final);
        return;
    }
    remove_stale_files(old, capture->final);
    remove(old);
}

static void capture_cancel(Capture* capture) {
    if (!capture->final[0])
        return;
    if (capture->list) {
        fclose(capture->list);
        capture->list = NULL;
    }
    remove(capture->temporary);
    char old[800];
    snprintf(old, sizeof(old), "%s.old", capture->final);
    remove(capture->final);
    rename(old, capture->final);
}

/* --- Writing the files -------------------------------------------------- */

static void extraction_progress(int current, int total, const char* name, void* user) {
    Capture* capture = user;
    capture_add(capture, name);
    const char* base = strrchr(name, '/');
    base = base ? base + 1 : name;
    char step[320];
    snprintf(step, sizeof(step), "%d / %d  %s", current, total, base);
    int percent = total > 0 ? 45 + current * 45 / total : 45;
    if (percent > 89)
        percent = 89;
    progress(capture->env, capture->package, step, percent);
}

/* Unpacks an archive, or copies a single asset when installed_file is set. */
typedef struct {
    const HbPackage* package;
    const char* cache;
    const char* asset_name;
    const ZipFilter* filter;
    Capture* capture;
    const char* installed_file;
    char* error;
    size_t error_size;
    int result;
} FilesJob;

static void files_work(void* user) {
    FilesJob* job = user;
    if (job->installed_file) {
        job->result = path_copy_file(job->cache, job->installed_file);
        return;
    }
    job->result = archive_extract(job->cache, job->asset_name, job->package->target,
                                  job->package->strip_prefix, job->filter, job->error,
                                  job->error_size, extraction_progress, job->capture);
}

/* Where a single (non-archive) asset goes: its schema rule, or the target. */
static int single_asset_destination(const HbPackage* package, const ZipFilter* filter,
                                    const char* asset_name, char* out, size_t out_size) {
    if (package->files_count) {
        if (zip_destination(filter, package->target, asset_name, out, out_size) != 0)
            return -1;
        char dir[512];
        snprintf(dir, sizeof(dir), "%s", out);
        char* slash = strrchr(dir, '/');
        if (slash && slash > dir) {
            *slash = '\0';
            if (path_mkdirs(dir) != 0)
                return -1;
        }
        return 0;
    }
    snprintf(out, out_size,
             package->target[strlen(package->target) - 1] == '/' ? "%.255s%.127s" : "%.255s/%.127s",
             package->target, asset_name);
    return 0;
}

int install_files(const InstallEnv* env, const HbPackage* package, const char* cache,
                  const char* asset_name, char* installed_file, size_t installed_file_size,
                  char* error, size_t error_size) {
    installed_file[0] = '\0';
    if (strcmp(package->target, "sdmc:/") == 0 && !asset_name[0]) {
        snprintf(error, error_size, "The SD card root target needs a release asset.");
        return -1;
    }
    if (strcmp(package->target, "sdmc:/switch") == 0 &&
        (!asset_name[0] || archive_is_archive(asset_name))) {
        snprintf(error, error_size, "sdmc:/switch only accepts a single non-archive asset.");
        return -1;
    }

    progress(env, package, "Preparing install", 10);
    if (strcmp(package->target, "sdmc:/") != 0 && path_mkdirs(package->target) != 0) {
        snprintf(error, error_size, "Could not prepare the install target for %s.",
                 package->title);
        return -1;
    }

    /* What to extract and where: the extractOnly paths or the schema's
     * layout, and kaiHEN's own files only for the package that installs them. */
    const char* only[HBPKG_MAX_EXTRACT_ONLY];
    for (int i = 0; i < package->extract_only_count; i++)
        only[i] = package->extract_only[i];
    const ZipFilter filter = {.only = only, .only_count = package->extract_only_count,
                              .system_files = package->system,
                              .map = package->files, .map_count = package->files_count};

    Capture capture;
    capture_begin(&capture, env, package);
    if (asset_name[0] && !archive_is_archive(asset_name)) {
        if (single_asset_destination(package, &filter, asset_name, installed_file,
                                     installed_file_size) != 0) {
            capture_cancel(&capture);
            snprintf(error, error_size, "Schema has no rule for %s.", asset_name);
            return -1;
        }
        if (!package->system && kaihen_system_file(installed_file)) {
            capture_cancel(&capture);
            snprintf(error, error_size, "%s comes with kaiHEN; update kaiHEN instead.",
                     asset_name);
            installed_file[0] = '\0';
            return -1;
        }
        FilesJob job = { .package = package, .cache = cache, .installed_file = installed_file };
        progress(env, package, "Writing application", 45);
        run(env, files_work, &job);
        if (job.result != 0) {
            capture_cancel(&capture);
            snprintf(error, error_size, "Could not write the release asset for %s.",
                     package->title);
            installed_file[0] = '\0';
            return -1;
        }
        capture_add(&capture, installed_file);
    } else {
        char extract_error[256] = "";
        FilesJob job = { .package = package, .cache = cache, .asset_name = asset_name,
                         .filter = &filter, .capture = &capture, .error = extract_error,
                         .error_size = sizeof(extract_error) };
        progress(env, package, "Extracting files", 45);
        run(env, files_work, &job);
        if (job.result != 0) {
            capture_cancel(&capture);
            snprintf(error, error_size, "Extract failed: %s", extract_error);
            return -1;
        }
    }
    if (package->marker[0] && access(package->marker, F_OK) != 0) {
        capture_cancel(&capture);
        snprintf(error, error_size, "Install incomplete: expected file was not written.");
        installed_file[0] = '\0';
        return -1;
    }
    capture_finish(&capture);
    return 0;
}

/* --- Removing the files ------------------------------------------------- */

typedef struct {
    const InstallEnv* env;
    const HbPackage* package;
    FILE* list;
    int total;
    int kept_modified;
    char failed[512];
    int result;
} RemoveJob;

static void removal_progress(const RemoveJob* job, int done, const char* path) {
    char step[320];
    const char* base = path ? strrchr(path, '/') : NULL;
    base = base ? base + 1 : path;
    if (base && base[0])
        snprintf(step, sizeof(step), "%d / %d  %s", done, job->total, base);
    else
        snprintf(step, sizeof(step), "%d / %d", done, job->total);
    int percent = job->total > 0 ? done * 100 / job->total : 0;
    if (percent > 100)
        percent = 100;
    progress(job->env, job->package, step, percent);
}

static void remove_work(void* user) {
    RemoveJob* job = user;
    char line[1200];
    int done = 0;
    job->result = 0;
    while (fgets(line, sizeof(line), job->list)) {
        char expected_sha[65];
        const char* entry_path = NULL;
        if (!file_list_parse_line(line, expected_sha, &entry_path) || !removable(entry_path))
            continue;
        const FileListStatus status = file_list_check(entry_path, expected_sha);
        if (status == FILE_LIST_MODIFIED) {
            job->kept_modified++;
        } else if (status == FILE_LIST_MATCH || status == FILE_LIST_UNHASHED) {
            char path[1024];
            snprintf(path, sizeof(path), "%s", entry_path);
            if (remove(path) != 0 && errno != ENOENT) {
                snprintf(job->failed, sizeof(job->failed), "cannot remove %.400s (errno %d)",
                         path, errno);
                job->result = -1;
                return;
            }
            install_prune_empty_parents(path);
        }
        done++;
        removal_progress(job, done, entry_path);
    }
}

int install_remove_files(const InstallEnv* env, const HbPackage* package, int* kept_modified,
                         char* error, size_t error_size) {
    if (kept_modified)
        *kept_modified = 0;
    char list_path[640];
    snprintf(list_path, sizeof(list_path), "%s/%s.files", env->installed_dir, package->name);
    FILE* list = fopen(list_path, "rb");
    if (!list)
        return 0;

    RemoveJob job = { .env = env, .package = package, .list = list };
    char line[1200];
    while (fgets(line, sizeof(line), list)) {
        const char* entry_path = NULL;
        if (file_list_parse_line(line, NULL, &entry_path) && removable(entry_path))
            job.total++;
    }
    rewind(list);
    removal_progress(&job, 0, NULL);
    run(env, remove_work, &job);
    fclose(list);
    if (job.result < 0) {
        snprintf(error, error_size, "%s", job.failed);
        return -1;
    }
    remove(list_path);
    if (kept_modified)
        *kept_modified = job.kept_modified;
    return 1;
}
