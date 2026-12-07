// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stddef.h>

/// Recursively creates a directory and its parents. Returns 0 on success.
int path_mkdirs(const char* path);

/// Recursively removes a directory tree. Missing paths are not an error.
int path_remove_tree(const char* path);

/// Copies a regular file. The destination is replaced.
int path_copy_file(const char* source, const char* destination);

/// Reports extraction progress: files written so far, total files, and the
/// full destination path of the file just written.
typedef void (*ZipProgress)(int current, int total, const char* path, void* user);

/// One install layout rule: the archive path `from` (after stripping; one
/// ending in '/' is a folder) is written to the absolute path `to` (a folder
/// when it ends in '/').
typedef struct {
    char from[128];
    char to[256];
} ZipMapping;

/// Which archive entries an extraction writes.
typedef struct {
    /// Paths relative to the target (after stripping) that are written; one
    /// ending in '/' takes that folder. Every other entry is skipped. With none,
    /// all entries are written.
    const char* const* only;
    int only_count;
    /// Whether kaiHEN's own shared libraries (system.json) may be written:
    /// only by the package that installs them from kaiHEN's release.
    bool system_files;
    /// With any, entries go where these rules say instead of under the
    /// target, and entries no rule names are skipped.
    const ZipMapping* map;
    int map_count;
} ZipFilter;

/// True when an entry, by its relative path and its full destination path,
/// passes the filter. A NULL filter passes everything but kaiHEN's libraries.
bool zip_filter_allows(const ZipFilter* filter, const char* relative, const char* full);

/// Where an entry (its relative path, without a trailing '/') is written:
/// target/relative, or the destination its mapping rule gives. Returns 1 with
/// the path in full, 0 when no mapping rule names the entry, -1 when too long.
int zip_destination(const ZipFilter* filter, const char* target, const char* relative,
                    char* full, size_t full_size);

/// Extracts archive into target. When strip_prefix is empty, one common
/// top-level archive directory is removed automatically. Entries that escape
/// target, symlinks, and oversized entries are rejected or skipped.
int zip_extract(const char* archive, const char* target, const char* strip_prefix,
                const ZipFilter* filter,
                char* err, size_t err_size, ZipProgress progress, void* user);
