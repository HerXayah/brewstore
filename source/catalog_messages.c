// SPDX-License-Identifier: MIT
#include "catalog_messages.h"

#include <stdio.h>

void catalog_empty_status(char* out, size_t out_size, const char* manifest_error,
                          const char* download_error, int repository_count,
                          bool cache_corrupt) {
    if (!out || !out_size)
        return;
    if (manifest_error && manifest_error[0]) {
        snprintf(out, out_size, "No packages: %s", manifest_error);
    } else if (cache_corrupt && (!download_error || !download_error[0])) {
        snprintf(out, out_size, "No packages: catalog cache was corrupt; reconnect to refresh.");
    } else if (download_error && download_error[0]) {
        /* Do not replace a specific network/TLS error with generic guidance. */
        snprintf(out, out_size, "No packages: %s", download_error);
    } else if (!repository_count) {
        snprintf(out, out_size, "No repositories. Add one through the repo actions.");
    } else {
        snprintf(out, out_size, "No packages loaded. Try X -> Refresh catalogs.");
    }
}

const char* catalog_empty_instructions(void) {
    return "Press X, then choose Refresh catalogs. ZL opens Settings and repo actions.";
}
