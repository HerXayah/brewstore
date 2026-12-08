// SPDX-License-Identifier: MIT
// brewstore package manifest: a small JSON file listing GitHub archives to install
// under sdmc:/switch or the configured app root. Deliberately no installer, no NAND.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "zip.h"

#define HBPKG_LEGACY_MAX_PACKAGES 1024
#define HBPKG_MAX_INCLUDES 1024
#define HB_PACKAGES_SANITY_MAX 20000
#define HBPKG_MAX_PROVIDES 8
#define HBPKG_LIBRARY_TARGET "sdmc:/kaihen/lib"
#define HBPKG_SYSTEM_TARGET "sdmc:/kaihen"
#define HBPKG_SYSTEM_BIN_TARGET "sdmc:/kaihen/bin"
#define HBPKG_MAX_EXTRACT_ONLY 8
#define HBPKG_MAX_FILES 8
#define HBPKG_MAX_DEPENDS 8
#define HBPKG_APPID_LEN 16

enum {
    HBPKG_CAT_ALL = 0,
    HBPKG_CAT_UTI,
    HBPKG_CAT_APP,
    HBPKG_CAT_GAME,
    HBPKG_CAT_SYS,
    HBPKG_CAT_COUNT
};

typedef struct {
    char name[64];
    char appid[HBPKG_APPID_LEN + 1];
    char title[96];
    char author[64];
    char description[512];
    char icon[512];
    char release[16];
    char release_tag[64];
    char asset[128];
    char download_url[1024];
    char version[32];
    char published[24];
    char url[512];
    char branch[64];
    char strip_prefix[128];
    char target[256];
    char marker[512];
    char sha256[65];
    bool target_explicit;
    bool readme_fallback;
    bool shortcut;
    bool size_known;
    unsigned long long size;
    /// Shared libraries (DT_SONAME file names) that this package installs into
    /// sdmc:/kaihen/lib. A package with any is a library package.
    char provides[HBPKG_MAX_PROVIDES][64];
    int provides_count;
    /// Archive paths (after stripPrefix) to install; everything else in the
    /// archive is skipped. A path ending in '/' takes that folder.
    char extract_only[HBPKG_MAX_EXTRACT_ONLY][128];
    int extract_only_count;
    /// Install layout from the package's schema: each archive path (after
    /// stripPrefix) goes to its own sdmc:/ destination, and everything else in
    /// the archive is skipped. A package with any has target sdmc:/.
    ZipMapping files[HBPKG_MAX_FILES];
    int files_count;
    /// APPIDs of packages (from the package's schema) whose latest version
    /// brewstore installs alongside this package.
    char depends[HBPKG_MAX_DEPENDS][HBPKG_APPID_LEN + 1];
    int depends_count;
    /// Store category: HBPKG_CAT_UTI, HBPKG_CAT_APP, HBPKG_CAT_GAME or HBPKG_CAT_SYS.
    int category;
    /// Part of kaiHEN itself (its libraries, or RO/HEN from a kaiHEN or okaiHEN
    /// release): may write the files system.json lists, must name what it
    /// extracts (extractOnly), and cannot be removed.
    bool system;
} HbPackage;

typedef struct {
    HbPackage items[HBPKG_LEGACY_MAX_PACKAGES];
    int count;
    char includes[HBPKG_MAX_INCLUDES][256];
    int include_count;
} HbManifest;

typedef struct {
    HbPackage* items;
    int count;
    int capacity;
} HbPackageList;

/// Ensures room for at least `capacity` packages. Returns 0 on success.
int hb_list_reserve(HbPackageList* list, int capacity);
/// Appends a package. Returns 0 on success, -1 on allocation failure.
int hb_list_push(HbPackageList* list, const HbPackage* package);
/// Releases the list and resets it.
void hb_list_free(HbPackageList* list);

/// Reads and validates a manifest. Returns 0 on success, -1 on failure with a
/// human-readable message in err.
int manifest_load(const char* path, HbManifest* manifest, char* err, size_t err_size);

/// Fills target with a safe default if the manifest omitted it.
int manifest_default_target(const char* name, char* target, size_t target_size);
