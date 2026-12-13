/* Host tests for brewstore's own-file modules: test repository, NRO lookup and
 * startup migrations. sdmc:/ paths resolve inside a temporary folder. */
#include "migrate.h"
#include "nro.h"
#include "paths.h"
#include "test_repo.h"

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

static void write_text(const char* path, const char* text) {
    FILE* file = fopen(path, "wb");
    if (file) {
        fputs(text, file);
        fclose(file);
    }
}

static int exists(const char* path) {
    return access(path, F_OK) == 0;
}

static int file_contains(const char* path, const char* text) {
    FILE* file = fopen(path, "rb");
    if (!file)
        return 0;
    char data[4096];
    const size_t length = fread(data, 1, sizeof(data) - 1, file);
    fclose(file);
    data[length] = '\0';
    return strstr(data, text) != NULL;
}

static int migration_notices;

static void notice(void* user) {
    (void)user;
    migration_notices++;
}

int main(void) {
    char root[] = "/tmp/brewstore-app-files-XXXXXX";
    if (!mkdtemp(root) || chdir(root) != 0)
        return 1;
    mkdir("sdmc:", 0755);
    char error[256] = "";
    HbPackage package;

    /* Test repository. */
    check(test_repo_package("https://github.com/owner/tool", &package, error, sizeof(error)) &&
              strcmp(package.name, "tool") == 0 && strcmp(package.author, "owner") == 0 &&
              strcmp(package.release, "latest") == 0 && !package.sha256[0],
          "GitHub repository URL", error);
    check(test_repo_package("https://example.com/files/thing.nro?x=1", &package, error,
                            sizeof(error)) &&
              strcmp(package.asset, "thing.nro") == 0 && strcmp(package.name, "thing") == 0 &&
              !package.release[0],
          "direct asset URL", error);
    check(!test_repo_package("http://github.com/owner/tool", &package, error, sizeof(error)) &&
              !test_repo_package("https://github.com/owner/\"x", &package, error, sizeof(error)) &&
              !test_repo_package("https://example.com/page", &package, error, sizeof(error)),
          "unusable URLs rejected", NULL);
    mkdir("sdmc:/brewstore", 0755);
    check(test_repo_save("https://github.com/owner/tool", error, sizeof(error)) &&
              test_repo_load(&package, error, sizeof(error)) &&
              strcmp(package.url, "https://github.com/owner/tool") == 0,
          "saved URL loads back", error);
    write_text(TEST_REPO_PATH, "{\n  \"packages\": []\n}\n");
    check(!test_repo_load(&package, error, sizeof(error)), "old JSON test repo rejected", NULL);

    /* NRO lookup. */
    mkdir("sdmc:/switch", 0755);
    mkdir("sdmc:/switch/app", 0755);
    mkdir("sdmc:/switch/app/sub", 0755);
    write_text("sdmc:/switch/app/sub/other.nro", "x");
    memset(&package, 0, sizeof(package));
    strcpy(package.name, "app");
    strcpy(package.target, "sdmc:/switch/app");
    char nro[512];
    check(nro_for_package(&package, "", nro, sizeof(nro)) &&
              strcmp(nro, "sdmc:/switch/app/sub/other.nro") == 0,
          "only NRO in the target", nro);
    write_text("sdmc:/switch/app/second.nro", "x");
    check(!nro_for_package(&package, "", nro, sizeof(nro)), "two NROs, none named: none", NULL);
    write_text("sdmc:/switch/app/App-Launcher.nro", "x");
    check(nro_for_package(&package, "", nro, sizeof(nro)) &&
              strcmp(nro, "sdmc:/switch/app/App-Launcher.nro") == 0,
          "NRO named after the package preferred", nro);
    check(nro_for_package(&package, "sdmc:/switch/app/second.nro", nro, sizeof(nro)) &&
              strcmp(nro, "sdmc:/switch/app/second.nro") == 0,
          "installed file wins", nro);
    write_text("sdmc:/switch/app/.second.nro.star", "");
    nro_preserve_star("sdmc:/switch/app/second.nro", "sdmc:/switch/app/sub/other.nro");
    check(exists("sdmc:/switch/app/sub/.other.nro.star") &&
              !exists("sdmc:/switch/app/.second.nro.star"),
          "hbmenu star follows a renamed NRO", NULL);

    /* Old brewstore folder moves to sdmc:/brewstore with its app paths. */
    if (system("rm -rf 'sdmc:/brewstore'") != 0)
        return 1;
    mkdir("sdmc:/switch/brewstore", 0755);
    mkdir("sdmc:/switch/brewstore/installed", 0755);
    write_text("sdmc:/switch/brewstore/installed/tool",
               "1.0\nsha256=\nfile=sdmc:/switch/brewstore/apps/tool/tool.nro\n");
    write_text(SHORTCUTS_PATH, "tool=sdmc:/switch/brewstore/apps/tool/tool.nro\n");
    migrate_brewstore_root();
    check(!exists("sdmc:/switch/brewstore") &&
              file_contains("sdmc:/brewstore/installed/tool",
                            "file=sdmc:/brewstore/apps/tool/tool.nro") &&
              file_contains(SHORTCUTS_PATH, "sdmc:/brewstore/apps/tool/tool.nro"),
          "brewstore folder and app paths moved", NULL);

    /* File lists: notice only when one needs rewriting. */
    write_text(INSTALLED_DIR "/tool.files", "sdmc:/brewstore/apps/tool/tool.nro\n");
    migrate_file_lists(notice, NULL);
    migrate_file_lists(notice, NULL);
    check(migration_notices == 1, "file list migration announced once", NULL);

    /* Default repository moves from packages.json to catalog.json. */
    RepoList repos;
    memset(&repos, 0, sizeof(repos));
    repos_add(&repos, "https://github.com/HerXayah/brewstore-repo/raw/main/packages.json");
    repos_add(&repos, "https://example.com/catalog.json");
    repos.enabled[0] = true;
    check(migrate_default_repository(&repos, error, sizeof(error)) == 0 && repos.count == 2 &&
              strcmp(repos.urls[0], DEFAULT_REPO_URL) == 0 && exists(REPOS_PATH),
          "old default repository replaced", error);
    repos_add(&repos, "https://raw.githubusercontent.com/HerXayah/brewstore-repo/main/packages.json/");
    check(migrate_default_repository(&repos, error, sizeof(error)) == 0 && repos.count == 2,
          "old default merged into the new one", NULL);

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
