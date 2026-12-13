// SPDX-License-Identifier: MIT
// Checks a catalog.json with the same parser brewstore runs on the console:
// prints every entry the console would skip, and fails when there is one.
//
//   catalog_lint catalog.json
//
// Exit status: 0 when every entry loads, 1 when entries are skipped, 2 when
// the file is not a valid catalogue.
#include "catalog.h"

#include <stdio.h>

static void report(int index, const char* name, const char* reason, void* user) {
    (void)user;
    printf("::error title=catalog.json::packages[%d] %s skipped by brewstore: %s\n", index,
           name[0] ? name : "(unnamed)", reason);
}

int main(int argc, char** argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s catalog.json\n", argv[0]);
        return 2;
    }
    HbPackageList list = {0};
    CatalogStats stats;
    char error[256] = "";
    if (catalog_load_report(argv[1], &list, &stats, report, NULL, error, sizeof(error)) != 0) {
        printf("::error title=catalog.json::not a valid catalogue: %s\n", error);
        hb_list_free(&list);
        return 2;
    }
    hb_list_free(&list);
    printf("%d package(s) load, %d skipped\n", stats.packages, stats.skipped);
    return stats.skipped ? 1 : 0;
}
