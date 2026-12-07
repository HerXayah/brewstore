#include "archive.h"
#include "kaihen_libs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef FIXTURE_DIR
#define FIXTURE_DIR "fixtures"
#endif

static int failures;

static void check(int condition, const char* test, const char* detail) {
    if (!condition) {
        fprintf(stderr, "FAIL %s: %s\n", test, detail ? detail : "assertion failed");
        failures++;
    } else {
        printf("PASS %s\n", test);
    }
}

static int exists(const char* root, const char* relative) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", root, relative);
    return access(path, F_OK) == 0;
}

/* Counts written files; each reported path must be a full destination. */
static void count_written(int current, int total, const char* path, void* user) {
    (void)current;
    (void)total;
    if (path[0] == '/')
        (*(int*)user)++;
}

int main(void) {
    const char* only[] = {"lib/", "system.json"};
    const ZipFilter kaihen = {.only = only, .only_count = 2, .system_files = true};

    check(zip_filter_allows(&kaihen, "lib/libounce.so.1", "x") &&
              zip_filter_allows(&kaihen, "lib", "x") && zip_filter_allows(&kaihen, "system.json", "x"),
          "extractOnly paths pass", NULL);
    check(!zip_filter_allows(&kaihen, "bin/ro/main", "x") &&
              !zip_filter_allows(&kaihen, "libextra/not-me", "x") &&
              !zip_filter_allows(&kaihen, "system.json.bak", "x"),
          "other paths skipped", NULL);

    char root[] = "/tmp/brewstore-extract-XXXXXX";
    if (!mkdtemp(root))
        return 1;
    char json[600];
    snprintf(json, sizeof(json), "%s/system.json", root);
    FILE* file = fopen(json, "wb");
    fputs("{\"components\":[{\"files\":[{\"path\":\"kaihen/lib/libounce.so.1\"}]}]}", file);
    fclose(file);
    char err[256] = "";
    kaihen_system_load(json, err, sizeof(err));
    check(!zip_filter_allows(NULL, "lib/libounce.so.1", "sdmc:/kaihen/lib/libounce.so.1") &&
              !zip_filter_allows(&(ZipFilter){0}, "lib/libounce.so.1", "sdmc:/kaihen/lib/libounce.so.1"),
          "other packages cannot write kaiHEN's libraries", NULL);
    check(zip_filter_allows(&kaihen, "lib/libounce.so.1", "sdmc:/kaihen/lib/libounce.so.1"),
          "kaiHEN's library package can", NULL);

    char target[600];
    snprintf(target, sizeof(target), "%s/kaihen", root);
    check(archive_extract(FIXTURE_DIR "/kaihen-release.zip", "kaiHEN-1.zip", target,
                          "sdcard/kaihen/", &kaihen, err, sizeof(err), NULL, NULL) == 0,
          "kaiHEN release extracts", err);
    check(exists(target, "lib/libounce.so.1") && exists(target, "lib/libvulkan.so.1") &&
              exists(target, "system.json"),
          "libraries and system.json installed", NULL);
    check(!exists(target, "bin") && !exists(target, "libextra") &&
              !exists(root, "hbmenu.nro") && !exists(root, "bootstrap.bin"),
          "everything else tossed", NULL);

    /* A schema layout: each archive path goes to its own destination. */
    ZipMapping layout[3];
    snprintf(layout[0].from, sizeof(layout[0].from), "programs/libinject-manager.nro");
    snprintf(layout[0].to, sizeof(layout[0].to), "%s/sd/switch/libinject-manager/libinject-manager.nro", root);
    snprintf(layout[1].from, sizeof(layout[1].from), "libinject/");
    snprintf(layout[1].to, sizeof(layout[1].to), "%s/sd/kaihen/libinject/", root);
    snprintf(layout[2].from, sizeof(layout[2].from), "plugins/");
    snprintf(layout[2].to, sizeof(layout[2].to), "%s/sd/kaihen/plugins/", root);
    const ZipFilter mapped = {.map = layout, .map_count = 3};
    char full[1024];
    check(zip_destination(&mapped, "unused", "plugins", full, sizeof(full)) == 1 &&
              strstr(full, "/sd/kaihen/plugins") && full[strlen(full) - 1] != '/' &&
              zip_destination(&mapped, "unused", "modules/x.nso", full, sizeof(full)) == 0 &&
              zip_destination(&mapped, "unused", "programs/other.nro", full, sizeof(full)) == 0,
          "mapping rules pick destinations", full);
    int written = 0;
    memset(err, 0, sizeof(err));
    check(archive_extract(FIXTURE_DIR "/libinject.zip", "libinject.zip", "sdmc:/", "", &mapped,
                          err, sizeof(err), count_written, &written) == 0,
          "schema package extracts", err);
    check(exists(root, "sd/switch/libinject-manager/libinject-manager.nro") &&
              exists(root, "sd/kaihen/libinject/subsdk9") &&
              exists(root, "sd/kaihen/plugins/libinject-plugin.nso") && written == 3,
          "mapped files land at their destinations", NULL);
    check(!exists(root, "sd/switch/libinject-manager/other.nro") && !exists(root, "sd/kaihen/modules") &&
              !exists(root, "sd/README.md") && !exists(root, "README.md"),
          "unmapped entries skipped", NULL);

    char command[600];
    snprintf(command, sizeof(command), "rm -rf '%s'", root);
    if (system(command) != 0)
        return 1;
    return failures ? 1 : 0;
}
