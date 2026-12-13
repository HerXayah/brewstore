#include "file_list.h"
#include "install.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;

static void check(int condition, const char* test, const char* detail) {
    if (!condition) {
        fprintf(stderr, "FAIL %s%s%s\n", test, detail ? ": " : "", detail ? detail : "");
        failures++;
    } else {
        printf("PASS %s\n", test);
    }
}

static int exists(const char* path) {
    return access(path, F_OK) == 0;
}

static int list_has(const char* list_path, const char* path) {
    FILE* list = fopen(list_path, "rb");
    if (!list)
        return 0;
    char line[1200];
    int found = 0;
    while (!found && fgets(line, sizeof(line), list)) {
        const char* entry = NULL;
        found = file_list_parse_line(line, NULL, &entry) && strcmp(entry, path) == 0;
    }
    fclose(list);
    return found;
}

static void write_text(const char* path, const char* text) {
    FILE* file = fopen(path, "wb");
    if (file) {
        fputs(text, file);
        fclose(file);
    }
}

static int progress_calls;

static void progress(const HbPackage* package, const char* step, int percent, void* user) {
    (void)package;
    (void)step;
    (void)user;
    if (percent >= 0 && percent <= 100)
        progress_calls++;
}

static HbPackage package_at(const char* name, const char* target, const char* marker) {
    HbPackage package;
    memset(&package, 0, sizeof(package));
    snprintf(package.name, sizeof(package.name), "%s", name);
    snprintf(package.title, sizeof(package.title), "%s", name);
    snprintf(package.target, sizeof(package.target), "%s", target);
    snprintf(package.marker, sizeof(package.marker), "%s", marker);
    return package;
}

int main(void) {
    char fixtures[PATH_MAX];
    if (!getcwd(fixtures, sizeof(fixtures)))
        return 1;
    strncat(fixtures, "/fixtures", sizeof(fixtures) - strlen(fixtures) - 1);
    char zip[PATH_MAX + 32];
    snprintf(zip, sizeof(zip), "%s/libinject.zip", fixtures);

    /* sdmc:/ paths resolve inside a temporary folder. */
    char root[] = "/tmp/brewstore-install-XXXXXX";
    if (!mkdtemp(root) || chdir(root) != 0)
        return 1;
    mkdir("sdmc:", 0755);
    mkdir("installed", 0755);
    const InstallEnv env = { .installed_dir = "installed", .progress = progress };
    char file[512];
    char error[256];

    /* Archive install. */
    HbPackage demo = package_at("demo", "sdmc:/switch/demo",
                                "sdmc:/switch/demo/programs/libinject-manager.nro");
    error[0] = '\0';
    check(install_files(&env, &demo, zip, "libinject.zip", file, sizeof(file), error,
                        sizeof(error)) == 0 && file[0] == '\0',
          "archive installs", error);
    check(exists("sdmc:/switch/demo/programs/libinject-manager.nro") &&
              exists("sdmc:/switch/demo/plugins/libinject-plugin.nso"),
          "archive files written", NULL);
    check(list_has("installed/demo.files", "sdmc:/switch/demo/programs/libinject-manager.nro") &&
              !exists("installed/demo.files.tmp") && !exists("installed/demo.files.old"),
          "written files listed", NULL);
    check(progress_calls > 0, "progress reported", NULL);

    /* A file the previous install wrote and this one does not is deleted. */
    mkdir("sdmc:/switch/demo/gone", 0755);
    write_text("sdmc:/switch/demo/gone/old.txt", "old");
    FILE* list = fopen("installed/demo.files", "ab");
    file_list_write_entry(list, "sdmc:/switch/demo/gone/old.txt");
    fclose(list);
    check(install_files(&env, &demo, zip, "libinject.zip", file, sizeof(file), error,
                        sizeof(error)) == 0 &&
              !exists("sdmc:/switch/demo/gone/old.txt") && !exists("sdmc:/switch/demo/gone"),
          "stale file and its folder removed on update", error);

    /* A failed install keeps the previous file list. */
    HbPackage broken = package_at("demo", "sdmc:/switch/demo", "sdmc:/switch/demo/missing.nro");
    check(install_files(&env, &broken, zip, "libinject.zip", file, sizeof(file), error,
                        sizeof(error)) != 0 && strstr(error, "Install incomplete") &&
              list_has("installed/demo.files", "sdmc:/switch/demo/README.md") &&
              !exists("installed/demo.files.old"),
          "failed install keeps the old list", error);

    /* Single (non-archive) asset. */
    write_text("asset.bin", "nro");
    HbPackage tool = package_at("tool", "sdmc:/switch/tool", "");
    check(install_files(&env, &tool, "asset.bin", "tool.nro", file, sizeof(file), error,
                        sizeof(error)) == 0 &&
              strcmp(file, "sdmc:/switch/tool/tool.nro") == 0 && exists(file) &&
              list_has("installed/tool.files", "sdmc:/switch/tool/tool.nro"),
          "single asset copied and listed", error);

    /* Targets that cannot take the asset. */
    HbPackage in_switch = package_at("bad", "sdmc:/switch", "");
    check(install_files(&env, &in_switch, zip, "libinject.zip", file, sizeof(file), error,
                        sizeof(error)) != 0 && !exists("installed/bad.files"),
          "archive into sdmc:/switch rejected", NULL);
    HbPackage root_branch = package_at("bad", "sdmc:/", "");
    check(install_files(&env, &root_branch, zip, "", file, sizeof(file), error,
                        sizeof(error)) != 0,
          "branch archive into SD root rejected", NULL);

    /* Removal keeps a modified file and deletes the rest. */
    write_text("sdmc:/switch/demo/README.md", "changed by the user");
    int kept = 0;
    check(install_remove_files(&env, &demo, &kept, error, sizeof(error)) == 1 && kept == 1,
          "removal reports the modified file", error);
    check(exists("sdmc:/switch/demo/README.md") &&
              !exists("sdmc:/switch/demo/programs/libinject-manager.nro") &&
              !exists("sdmc:/switch/demo/programs") && !exists("installed/demo.files"),
          "removal deletes listed files, folders and the list", NULL);
    check(install_remove_files(&env, &demo, &kept, error, sizeof(error)) == 0,
          "no list, nothing removed", NULL);
    check(install_remove_files(&env, &tool, &kept, error, sizeof(error)) == 1 &&
              !exists("sdmc:/switch/tool") && exists("sdmc:/switch"),
          "pruning stops at sdmc:/switch", NULL);

    char command[128];
    snprintf(command, sizeof(command), "rm -rf '%s'", root);
    if (chdir("/") != 0 || system(command) != 0)
        return 1;
    if (failures)
        fprintf(stderr, "%d test(s) failed\n", failures);
    else
        printf("all tests passed\n");
    return failures ? 1 : 0;
}
