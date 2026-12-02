// SPDX-License-Identifier: MIT
// Per-file SHA-256 tracking for installed packages (.files records).
// Line format: "<64 lowercase hex>  <path>\n" (standard sha256sum format).
// Legacy lines without a hash ("<path>\n") are still parsed and can be migrated.
#pragma once

#include <stdbool.h>
#include <stdio.h>

typedef enum {
    FILE_LIST_MATCH = 0,
    FILE_LIST_MODIFIED = 1,
    FILE_LIST_MISSING = 2,
    FILE_LIST_UNHASHED = 3,
} FileListStatus;

/// Parses one line from a .files record (trailing CR/LF ignored).
/// Sets `sha256_out` to 64 lowercase hex chars if present, or "" for legacy lines.
/// Sets `*path_out` to point into `line` at the start of the path.
/// Returns false for empty lines.
bool file_list_parse_line(char* line, char sha256_out[65], const char** path_out);

/// Computes the lowercase SHA-256 hex digest of a file on disk.
/// Returns 0 on success, -1 on I/O failure (with errno preserved).
int file_list_sha256(const char* path, char hex_out[65]);

/// Appends "<sha256>  <path>\n" to `list` (falling back to "<path>\n" if the
/// file cannot be read). Returns 0 on success, -1 on write error.
int file_list_write_entry(FILE* list, const char* path);

/// Checks whether `path` on disk still matches `expected_sha256`.
FileListStatus file_list_check(const char* path, const char* expected_sha256);

/// Returns true if `list_path` contains any legacy (unhashed) entries.
bool file_list_needs_migration(const char* list_path);

/// Migrates a legacy .files record to "<sha256>  <path>" format by hashing
/// existing files on disk (entries whose files no longer exist are dropped).
/// Returns 1 if migrated, 0 if already hashed, or -1 on I/O error.
int file_list_migrate(const char* list_path);
