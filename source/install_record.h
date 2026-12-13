// SPDX-License-Identifier: MIT
// brewstore install record: one file per installed package, installed/<name>,
// holding what was installed and why. The list of written files stays in
// installed/<name>.files (see file_list.h).
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "manifest.h"

#define RECORD_MAX_LIBS 64

typedef struct {
    /// Installed version; empty for a record without install state (one that
    /// only carries libraries or dependencies of an app installed before
    /// brewstore recorded versions).
    char version[64];
    char sha256[65];
    /// The single file a non-archive install wrote, if any.
    char file[512];
    unsigned long long installed_at;
    unsigned long long updated_at;
    /// Installed only because another package needed it; removed with the
    /// last package that uses it.
    bool automatic;
    /// Shared libraries (sonames) the package takes from sdmc:/kaihen/lib.
    char libs[RECORD_MAX_LIBS][64];
    int lib_count;
    /// APPIDs of the packages its schema depends on.
    char depends[HBPKG_MAX_DEPENDS][HBPKG_APPID_LEN + 1];
    int depends_count;
} InstallRecord;

/// Reads installed/<name> from dir. Returns false (and an empty record) when
/// the package has no record.
bool record_read(const char* dir, const char* name, InstallRecord* record);

/// Replaces installed/<name> in dir with record. Returns 0 on success.
int record_write(const char* dir, const char* name, const InstallRecord* record);

/// Removes installed/<name> and any older per-topic files. Not .files.
void record_remove(const char* dir, const char* name);

/// Folds the files older versions kept per topic (<name>.libs, <name>.deps,
/// <name>.auto) into each package's record and deletes them. Returns the
/// number of packages migrated, or -1 when dir cannot be read.
int record_migrate(const char* dir);

/// Calls visit for every record in dir. Stops early when visit returns false.
void record_each(const char* dir,
                 bool (*visit)(const char* name, const InstallRecord* record, void* user),
                 void* user);
