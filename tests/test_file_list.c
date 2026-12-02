// SPDX-License-Identifier: MIT
#define _POSIX_C_SOURCE 200809L
#include "file_list.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;

static void check(int ok, const char* name) {
    if (ok) {
        printf("PASS %s\n", name);
    } else {
        fprintf(stderr, "FAIL %s\n", name);
        failures++;
    }
}

static void write_text(const char* path, const char* text) {
    FILE* file = fopen(path, "wb");
    if (!file) {
        perror(path);
        exit(1);
    }
    fwrite(text, 1, strlen(text), file);
    fclose(file);
}

int main(void) {
    char dir[] = "/tmp/brewstore-filelist-XXXXXX";
    if (!mkdtemp(dir)) {
        perror("mkdtemp");
        return 1;
    }

    char empty_file[256];
    char abc_file[256];
    char config_file[256];
    char missing_file[256];
    char list_file[256];
    snprintf(empty_file, sizeof(empty_file), "%s/empty", dir);
    snprintf(abc_file, sizeof(abc_file), "%s/abc", dir);
    snprintf(config_file, sizeof(config_file), "%s/config.ini", dir);
    snprintf(missing_file, sizeof(missing_file), "%s/gone", dir);
    snprintf(list_file, sizeof(list_file), "%s/pkg.files", dir);

    write_text(empty_file, "");
    write_text(abc_file, "abc");
    write_text(config_file, "volume=50\n");

    char hash[65];
    check(file_list_sha256(empty_file, hash) == 0 &&
              strcmp(hash, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0,
          "sha256 of empty file");
    check(file_list_sha256(abc_file, hash) == 0 &&
              strcmp(hash, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0,
          "sha256 of abc");

    char line_hashed[512];
    snprintf(line_hashed, sizeof(line_hashed),
             "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD  %s\n", abc_file);
    const char* parsed_path = NULL;
    check(file_list_parse_line(line_hashed, hash, &parsed_path) &&
              strcmp(hash, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0 &&
              strcmp(parsed_path, abc_file) == 0,
          "parse hashed line normalizes hex");

    char line_legacy[512];
    snprintf(line_legacy, sizeof(line_legacy), "%s\r\n", config_file);
    check(file_list_parse_line(line_legacy, hash, &parsed_path) &&
              hash[0] == '\0' && strcmp(parsed_path, config_file) == 0,
          "parse legacy unhashed line");

    char line_empty[] = "\n";
    check(!file_list_parse_line(line_empty, hash, &parsed_path), "empty line ignored");

    /* Write entry, verify match -> modified -> missing */
    FILE* out = fopen(list_file, "wb");
    check(out && file_list_write_entry(out, config_file) == 0, "write hashed entry");
    if (out)
        fclose(out);

    FILE* in = fopen(list_file, "rb");
    char buf[512] = "";
    check(in && fgets(buf, sizeof(buf), in) != NULL, "read written entry");
    if (in)
        fclose(in);
    check(file_list_parse_line(buf, hash, &parsed_path) && hash[0] != '\0' &&
              strcmp(parsed_path, config_file) == 0,
          "written entry has sha256 and path");
    check(file_list_check(config_file, hash) == FILE_LIST_MATCH, "unmodified file matches");
    check(file_list_check(config_file, "") == FILE_LIST_UNHASHED, "legacy empty hash reports unhashed");

    write_text(config_file, "volume=99\n");
    check(file_list_check(config_file, hash) == FILE_LIST_MODIFIED, "edited file detected as modified");

    remove(config_file);
    check(file_list_check(config_file, hash) == FILE_LIST_MISSING, "deleted file detected as missing");

    /* Migration from legacy format */
    write_text(config_file, "volume=50\n");
    out = fopen(list_file, "wb");
    fprintf(out, "%s\n%s\n%s\n", abc_file, missing_file, config_file);
    fclose(out);

    check(file_list_needs_migration(list_file), "legacy file list needs migration");
    check(file_list_migrate(list_file) == 1, "legacy file list migrates");
    check(!file_list_needs_migration(list_file), "migrated file list no longer needs migration");
    check(file_list_migrate(list_file) == 0, "second migration is a no-op");

    in = fopen(list_file, "rb");
    int count = 0;
    int all_hashed = 1;
    while (in && fgets(buf, sizeof(buf), in)) {
        if (!file_list_parse_line(buf, hash, &parsed_path))
            continue;
        count++;
        if (!hash[0] || file_list_check(parsed_path, hash) != FILE_LIST_MATCH)
            all_hashed = 0;
    }
    if (in)
        fclose(in);
    check(count == 2 && all_hashed, "migrated list keeps existing hashed entries and drops missing");

    remove(empty_file);
    remove(abc_file);
    remove(config_file);
    remove(list_file);
    rmdir(dir);

    if (failures)
        fprintf(stderr, "%d test(s) failed\n", failures);
    else
        printf("all tests passed\n");
    return failures ? 1 : 0;
}
