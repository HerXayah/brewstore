// SPDX-License-Identifier: MIT
// One-time moves of brewstore's own files from layouts older versions used.
#pragma once

#include <stddef.h>

#include "repos.h"

/// Moves sdmc:/switch/brewstore (before 1.x) to sdmc:/brewstore, and the
/// paths recorded for apps installed under it.
void migrate_brewstore_root(void);

/// Rewrites install file lists from the format without SHA-256s. Calls first
/// once before the first one, so the caller can say it is working.
void migrate_file_lists(void (*first)(void* user), void* user);

/// Points the old default repository (packages.json, in its URL forms) at
/// catalog.json, merging it into an existing entry. Saves repos.json when it
/// changed. Returns -1 with a reason in error when that save fails.
int migrate_default_repository(RepoList* repos, char* error, size_t error_size);
