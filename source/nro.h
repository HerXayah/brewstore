// SPDX-License-Identifier: MIT
// Finding the NRO an installed package starts from, and keeping hbmenu's
// favourite star with it when an update renames it.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "manifest.h"

/// The NRO hbmenu should start for an installed package: the single file it
/// installed, its marker, or the one NRO in its target folder (preferring one
/// named after the package). Returns false when there is none.
bool nro_for_package(const HbPackage* package, const char* installed_file,
                     char* out, size_t out_size);

/// hbmenu keeps a .<nro>.star marker beside a favourite NRO. Moves it when an
/// update changes the NRO's path.
void nro_preserve_star(const char* old_nro, const char* new_nro);
