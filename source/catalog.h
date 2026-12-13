// SPDX-License-Identifier: MIT
#pragma once

#include "manifest.h"

#include <stddef.h>

typedef struct {
    int packages;
    int skipped;
} CatalogStats;

/// Loads catalog.json, appending its packages to `out`. Returns 0 on success
/// and -1 with a message in err when the file is not a valid catalogue.
int catalog_load(const char* path, HbPackageList* out, CatalogStats* stats,
                 char* err, size_t err_size);
