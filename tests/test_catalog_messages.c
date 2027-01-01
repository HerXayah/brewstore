#include "catalog_messages.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void expect(const char* name, const char* manifest, const char* download,
                   int repos, bool corrupt, const char* wanted) {
    char status[256];
    catalog_empty_status(status, sizeof(status), manifest, download, repos, corrupt);
    if (strcmp(status, wanted) != 0) {
        fprintf(stderr, "FAIL %s:\n  got: %s\n want: %s\n", name, status, wanted);
        failures++;
    } else {
        printf("PASS %s\n", name);
    }
}

int main(void) {
    expect("TLS error reaches shop status", "",
           "Check console date/time if incorrect (2024-12-27 15:44 UTC). Certificate verification failed; TLS 0x19e7b; cert 0x25e7b",
           1, false,
           "No packages: Check console date/time if incorrect (2024-12-27 15:44 UTC). Certificate verification failed; TLS 0x19e7b; cert 0x25e7b");
    expect("manifest error takes precedence", "catalogue exceeds limit", "TLS failed", 1, false,
           "No packages: catalogue exceeds limit");
    expect("empty repository configuration keeps guidance", "", "", 0, false,
           "No repositories. Add one through the repo actions.");
    expect("network failure retains useful error", "", "Network not initialized", 1, false,
           "No packages: Network not initialized");
    expect("corrupt cache without another error", "", "", 1, true,
           "No packages: catalog cache was corrupt; reconnect to refresh.");
    expect("fallback still explains the empty catalog", "", "", 1, false,
           "No packages loaded. Try X -> Refresh catalogs.");

    const char* instructions = catalog_empty_instructions();
    if (strstr(instructions, "Press R") || strstr(instructions, "ZR") ||
        !strstr(instructions, "Press X") || !strstr(instructions, "Refresh catalogs")) {
        fprintf(stderr, "FAIL empty instructions use working controls: %s\n", instructions);
        failures++;
    } else {
        printf("PASS empty instructions use working controls\n");
    }
    return failures ? 1 : 0;
}
