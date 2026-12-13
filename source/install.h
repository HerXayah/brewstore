// SPDX-License-Identifier: MIT
// Writing a downloaded package to the SD card and taking it off again: the
// file work of an install, with no UI. The caller reports progress and may run
// the slow parts on a worker thread through InstallEnv.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "manifest.h"

typedef struct {
    /// Folder of the install records; <name>.files lists what an install wrote.
    const char* installed_dir;
    /// Progress of the package's install or removal: a step to show and a
    /// percentage. May be called from the worker `run` starts.
    void (*progress)(const HbPackage* package, const char* step, int percent, void* user);
    void* user;
    /// Runs slow work (extracting, copying, deleting) to completion, for
    /// example on a worker thread while the caller keeps its screen alive.
    /// NULL runs it directly.
    void (*run)(void (*work)(void* job), void* job);
} InstallEnv;

/// Writes the package's downloaded asset (`cache`, named `asset_name`; an empty
/// name means a branch archive) to its target: extracts an archive, or copies a
/// single file. Lists what was written in <installed_dir>/<name>.files and
/// deletes files the previous install wrote that this one did not (unless
/// modified since). On success returns 0 and the single file written, if
/// any, in installed_file (empty for archives). On failure returns -1 with a
/// sentence in error and the previous file list kept.
int install_files(const InstallEnv* env, const HbPackage* package, const char* cache,
                  const char* asset_name, char* installed_file, size_t installed_file_size,
                  char* error, size_t error_size);

/// Deletes the files <installed_dir>/<name>.files lists, keeping files changed
/// since the install, then the list itself. Returns 1 when done, 0 when there
/// is no list, -1 when a file could not be deleted (reason in error).
int install_remove_files(const InstallEnv* env, const HbPackage* package, int* kept_modified,
                         char* error, size_t error_size);

/// Removes the empty folders above path (which it changes), stopping at the
/// folders brewstore and kaiHEN keep.
void install_prune_empty_parents(char* path);
