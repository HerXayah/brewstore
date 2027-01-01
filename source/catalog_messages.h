// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stddef.h>

/// Selects the useful error for an empty shop instead of hiding download
/// failures behind a generic "No packages loaded" message.
void catalog_empty_status(char* out, size_t out_size, const char* manifest_error,
                          const char* download_error, int repository_count,
                          bool cache_corrupt);

/// The shop has no R/ZR action; the real refresh path is the X context menu.
const char* catalog_empty_instructions(void);
