#include "install_record.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;

static void check(int condition, const char* test) {
    if (!condition) {
        fprintf(stderr, "FAIL %s\n", test);
        failures++;
    } else {
        printf("PASS %s\n", test);
    }
}

static void write_file(const char* dir, const char* name, const char* text) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE* file = fopen(path, "wb");
    if (file) {
        fputs(text, file);
        fclose(file);
    }
}

static int exists(const char* dir, const char* name) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return access(path, F_OK) == 0;
}

typedef struct {
    int count;
    int saw_files;
} Visit;

static bool visit(const char* name, const InstallRecord* record, void* user) {
    (void)record;
    Visit* seen = user;
    seen->count++;
    if (strstr(name, ".files") || name[0] == '.')
        seen->saw_files = 1;
    return true;
}

int main(void) {
    char dir[] = "/tmp/brewstore-record-XXXXXX";
    if (!mkdtemp(dir)) {
        perror("mkdtemp");
        return 1;
    }

    InstallRecord record;
    memset(&record, 0, sizeof(record));
    strcpy(record.version, "1.2.0");
    strcpy(record.sha256, "abc");
    strcpy(record.file, "sdmc:/switch/app/app.nro");
    record.installed_at = 100;
    record.updated_at = 200;
    record.automatic = true;
    strcpy(record.libs[record.lib_count++], "libfoo.so");
    strcpy(record.depends[record.depends_count++], "0123456789abcdef");
    check(record_write(dir, "app", &record) == 0, "record written");

    InstallRecord read;
    check(record_read(dir, "app", &read), "record read");
    check(strcmp(read.version, "1.2.0") == 0 && strcmp(read.sha256, "abc") == 0,
          "version and sha256 round-trip");
    /* Older brewstore stopped reading at sha256=, losing these. */
    check(strcmp(read.file, "sdmc:/switch/app/app.nro") == 0 && read.installed_at == 100 &&
              read.updated_at == 200,
          "file and times after sha256 are read");
    check(read.automatic && read.lib_count == 1 && strcmp(read.libs[0], "libfoo.so") == 0 &&
              read.depends_count == 1 && strcmp(read.depends[0], "0123456789abcdef") == 0,
          "auto, libs and depends round-trip");

    /* A record from before this format: state file plus per-topic files. */
    write_file(dir, "old", "0.9\nsha256=ff\nfile=sdmc:/switch/old/old.nro\n"
                           "installed=5\nupdated=6\n");
    write_file(dir, "old.libs", "libbar.so\nlibbaz.so\n");
    write_file(dir, "old.deps", "fedcba9876543210\n");
    write_file(dir, "old.auto", "");
    /* Per-topic files without a state file (an app from before versions). */
    write_file(dir, "bare.libs", "libqux.so\n");
    write_file(dir, "old.files", "sdmc:/switch/old/old.nro\n");

    check(record_migrate(dir) == 2, "two packages migrated");
    check(!exists(dir, "old.libs") && !exists(dir, "old.deps") && !exists(dir, "old.auto") &&
              !exists(dir, "bare.libs"),
          "per-topic files removed");
    check(exists(dir, "old.files"), "file list kept");
    check(record_read(dir, "old", &read) && strcmp(read.version, "0.9") == 0 &&
              read.installed_at == 5 && read.automatic && read.lib_count == 2 &&
              read.depends_count == 1,
          "migrated record merges state and topics");
    check(record_read(dir, "bare", &read) && read.version[0] == '\0' && read.lib_count == 1,
          "record without state keeps libraries, no version");
    check(record_migrate(dir) == 0, "second migration is a no-op");

    Visit seen = {0};
    record_each(dir, visit, &seen);
    check(seen.count == 3 && !seen.saw_files, "record_each visits only records");

    /* Interrupted write: only the temporary is left. */
    char from[512], to[512];
    snprintf(from, sizeof(from), "%s/app", dir);
    snprintf(to, sizeof(to), "%s/.app.tmp", dir);
    check(rename(from, to) == 0 && record_read(dir, "app", &read) &&
              strcmp(read.version, "1.2.0") == 0,
          "temporary record is read when the record is missing");

    record_remove(dir, "app");
    record_remove(dir, "old");
    record_remove(dir, "bare");
    check(!record_read(dir, "app", &read) && !exists(dir, ".app.tmp") &&
              !record_read(dir, "old", &read),
          "records removed");

    remove(to);
    char path[512];
    snprintf(path, sizeof(path), "%s/old.files", dir);
    remove(path);
    rmdir(dir);

    if (failures)
        fprintf(stderr, "%d test(s) failed\n", failures);
    else
        printf("all tests passed\n");
    return failures ? 1 : 0;
}
