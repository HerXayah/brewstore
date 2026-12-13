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

/// Called for each entry catalog_load_report skips: its position in the
/// packages array, its name (empty when it has none) and why.
typedef void (*CatalogSkipReport)(int index, const char* name, const char* reason,
                                  void* user);

/// catalog_load, also reporting every skipped entry to report.
int catalog_load_report(const char* path, HbPackageList* out, CatalogStats* stats,
                        CatalogSkipReport report, void* user, char* err, size_t err_size);
