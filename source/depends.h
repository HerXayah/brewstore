// SPDX-License-Identifier: MIT
// Which packages to install before a package: the schema "depends" APPIDs,
// followed through the catalogue, deepest first.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "manifest.h"

#define DEPENDS_PLAN_MAX 32

/// Finds a catalogue package by APPID (case-insensitive), or NULL.
const HbPackage* depends_find(const HbPackageList* catalog, const char* appid);

/// Lists in out, deepest first, the packages to install before `package`:
/// every package its depends reach for which needs_install returns true.
/// A package that needs_install reports as not needing install is still
/// followed, as its own dependencies may be missing. Cycles are cut where they
/// close. Returns the number listed, or -1 when an APPID is not in the
/// catalogue (copied to missing) or the plan would exceed max.
int depends_plan(const HbPackage* package, const HbPackageList* catalog,
                 bool (*needs_install)(const HbPackage* package, void* user), void* user,
                 const HbPackage** out, int max, char* missing, size_t missing_size);
