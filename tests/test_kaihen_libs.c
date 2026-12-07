#define _DEFAULT_SOURCE
#include "kaihen_libs.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;

static void check(int condition, const char* test, const char* detail) {
    if (!condition) {
        fprintf(stderr, "FAIL %s: %s\n", test, detail ? detail : "assertion failed");
        failures++;
    } else {
        printf("PASS %s\n", test);
    }
}

static void put32(unsigned char* p, uint32_t v) {
    for (int i = 0; i < 4; i++)
        p[i] = (unsigned char)(v >> (8 * i));
}

static void put64(unsigned char* p, uint64_t v) {
    put32(p, (uint32_t)v);
    put32(p + 4, (uint32_t)(v >> 32));
}

/* A minimal NRO image: NroStart, NroHeader, MOD0 at 0x80, the dynamic section
 * at 0x100 and the string table at 0x200, like elf2nro's flat layout. */
static void write_nro(const char* path, const char* const* needed, int count) {
    unsigned char image[0x400];
    memset(image, 0, sizeof(image));
    put32(image + 4, 0x80);
    memcpy(image + 0x10, "NRO0", 4);
    put32(image + 0x18, sizeof(image));
    memcpy(image + 0x80, "MOD0", 4);
    put32(image + 0x84, 0x100 - 0x80);

    size_t strings = 1; /* offset 0 is the empty string */
    unsigned char* dyn = image + 0x100;
    for (int i = 0; i < count; i++) {
        put64(dyn, 1);
        put64(dyn + 8, strings);
        dyn += 16;
        memcpy(image + 0x200 + strings, needed[i], strlen(needed[i]) + 1);
        strings += strlen(needed[i]) + 1;
    }
    put64(dyn, 5);
    put64(dyn + 8, 0x200);
    put64(dyn + 16, 10);
    put64(dyn + 24, strings);
    put64(dyn + 32, 0);

    FILE* file = fopen(path, "wb");
    fwrite(image, 1, sizeof(image), file);
    fclose(file);
}

/* An NRO with an asset section whose NACP has a display version. */
static void write_nro_with_version(const char* path, const char* version) {
    write_nro(path, NULL, 0);
    unsigned char assets[0x38];
    memset(assets, 0, sizeof(assets));
    memcpy(assets, "ASET", 4);
    put64(assets + 0x18, sizeof(assets)); /* NACP right after the header */
    put64(assets + 0x20, 0x4000);
    static unsigned char nacp[0x4000];
    memset(nacp, 0, sizeof(nacp));
    memcpy(nacp + 0x3060, version, strlen(version));
    FILE* file = fopen(path, "ab");
    fwrite(assets, 1, sizeof(assets), file);
    fwrite(nacp, 1, sizeof(nacp), file);
    fclose(file);
}

static void write_text(const char* path, const char* text) {
    FILE* file = fopen(path, "wb");
    fputs(text, file);
    fclose(file);
}

int main(void) {
    char root[] = "/tmp/brewstore-kaihen-XXXXXX";
    if (!mkdtemp(root))
        return 1;
    char app[256], lib[256], path[512], other[512];
    snprintf(app, sizeof(app), "%s/app", root);
    snprintf(lib, sizeof(lib), "%s/lib", root);
    mkdir(app, 0755);
    mkdir(lib, 0755);

    char names[8][64];
    snprintf(path, sizeof(path), "%s/static.nro", app);
    write_nro(path, NULL, 0);
    check(kaihen_nro_needed(path, names, 8) == 0, "static NRO needs nothing", NULL);

    const char* needed[] = {"libounce.so.1", "libgame.so.2"};
    snprintf(path, sizeof(path), "%s/game.nro", app);
    write_nro(path, needed, 2);
    check(kaihen_nro_needed(path, names, 8) == 2 &&
              strcmp(names[0], "libounce.so.1") == 0 && strcmp(names[1], "libgame.so.2") == 0,
          "DT_NEEDED names read", names[0]);

    const char* program[] = {path};
    check(kaihen_library_needs(program, 1, lib, names, 8) == 2 &&
              strcmp(names[0], "libounce.so.1") == 0 && strcmp(names[1], "libgame.so.2") == 0,
          "needs from the library folder listed", names[0]);

    /* libgame.so.2 lives beside the app: it is followed, not listed, and its
     * own needs are listed once. */
    const char* game_needs[] = {"libounce.so.1", "libextra.so.3"};
    snprintf(other, sizeof(other), "%s/libgame.so.2", app);
    write_nro(other, game_needs, 2);
    check(kaihen_library_needs(program, 1, lib, names, 8) == 2 &&
              strcmp(names[0], "libounce.so.1") == 0 && strcmp(names[1], "libextra.so.3") == 0,
          "bundled library followed", names[1]);

    /* A library in the library folder lists its siblings instead of following them. */
    const char* extra_needs[] = {"libounce.so.1"};
    snprintf(other, sizeof(other), "%s/libextra.so.3", lib);
    write_nro(other, extra_needs, 1);
    snprintf(other, sizeof(other), "%s/libounce.so.1", lib);
    write_nro(other, NULL, 0);
    char extra[512];
    snprintf(extra, sizeof(extra), "%s/libextra.so.3", lib);
    const char* library[] = {extra};
    check(kaihen_library_needs(library, 1, lib, names, 8) == 1 &&
              strcmp(names[0], "libounce.so.1") == 0,
          "library package needs listed", names[0]);

    const char* nothing[] = {"/nonexistent/app.nro"};
    check(kaihen_library_needs(nothing, 1, lib, names, 8) == -1, "unreadable module rejected", NULL);

    snprintf(other, sizeof(other), "%s/not-an-nro.nro", app);
    write_text(other, "hello");
    check(kaihen_nro_needed(other, names, 8) == -1, "non-NRO rejected", NULL);

    char version[32] = "";
    snprintf(other, sizeof(other), "%s/hbmenu.nro", app);
    write_nro_with_version(other, "1337.69420.l33t");
    check(nro_display_version(other, version, sizeof(version)) == 0 &&
              strcmp(version, "1337.69420.l33t") == 0,
          "NACP display version read", version);
    check(nro_display_version(path, version, sizeof(version)) == -1,
          "NRO without assets has no version", NULL);

    char err[128] = "";
    snprintf(other, sizeof(other), "%s/missing.json", root);
    check(kaihen_system_load(other, err, sizeof(err)) == 0 &&
              !kaihen_system_file("sdmc:/kaihen/lib/libounce.so.1"),
          "absent system.json protects nothing", err);

    snprintf(other, sizeof(other), "%s/system.json", root);
    write_text(other,
               "{\"version\":\"20261130\",\"components\":["
               "{\"name\":\"libounce\",\"version\":\"1\",\"files\":["
               "{\"path\":\"kaihen/lib/libounce.so.1\",\"sha256\":\"00\",\"size\":1},"
               "{\"path\":\"kaihen/lib/libstdc++.so.6\",\"sha256\":\"00\",\"size\":1}]},"
               "{\"name\":\"ouncevk\",\"version\":\"unknown\",\"files\":["
               "{\"path\":\"kaihen/lib/libvulkan.so.1\",\"sha256\":\"00\",\"size\":1},"
               "{\"path\":\"../escape\",\"sha256\":\"00\",\"size\":1}]}]}\n");
    check(kaihen_system_load(other, err, sizeof(err)) == 0, "system.json loads", err);
    check(kaihen_system_hen_reload() == 0 &&
              strcmp(kaihen_system_version(), "20261130") == 0,
          "system.json without hen_reload reports 0 and version", kaihen_system_version());
    check(kaihen_system_file("sdmc:/kaihen/lib/libounce.so.1") &&
              kaihen_system_file("sdmc:/kaihen/lib/libstdc++.so.6") &&
              kaihen_system_file("sdmc:/kaihen/lib/LIBVULKAN.so.1"),
          "system libraries protected", NULL);
    check(!kaihen_system_file("sdmc:/kaihen/lib/libgame.so.2") &&
              !kaihen_system_file("sdmc:/../escape"),
          "other paths not protected", NULL);

    write_text(other, "{\"version\":\"20261207\",\"hen_reload\":1,\"components\":[]}\n");
    check(kaihen_system_load(other, err, sizeof(err)) == 0 &&
              kaihen_system_hen_reload() == KAIHEN_HEN_RELOAD_VERSION &&
              strcmp(kaihen_system_version(), "20261207") == 0,
          "system.json hen_reload=1 and version parsed", kaihen_system_version());

    write_text(other, "{\"components\": [");
    check(kaihen_system_load(other, err, sizeof(err)) == -1 &&
              !kaihen_system_file("sdmc:/kaihen/lib/libounce.so.1"),
          "invalid system.json rejected", err);

    /* NSO0 okaiHEN vs stock kaiHEN detection */
    char nso_path[512];
    snprintf(nso_path, sizeof(nso_path), "%s/hen_main", root);
    {
        /* Uncompressed .rodata containing okaiHEN's LayeredFS path */
        const char* payload = "prefix sdmc:/kaihen/contents/%016lx/ suffix";
        const uint32_t plen = (uint32_t)strlen(payload);
        uint8_t header[0x100];
        memset(header, 0, sizeof(header));
        memcpy(header, "NSO0", 4);
        put32(header + 0x20, 0x100);
        put32(header + 0x28, plen);
        FILE* f = fopen(nso_path, "wb");
        fwrite(header, 1, sizeof(header), f);
        fwrite(payload, 1, plen, f);
        fclose(f);
        check(kaihen_is_okaihen(nso_path), "uncompressed okaiHEN NSO detected", NULL);

        /* LZ4-compressed .rodata (literal block: token 0xF0 + extra len + payload) */
        put32(header + 0x0C, 2u); /* rodata compressed */
        uint8_t lz4_buf[128];
        lz4_buf[0] = 0xF0;
        lz4_buf[1] = (uint8_t)(plen - 15);
        memcpy(lz4_buf + 2, payload, plen);
        const uint32_t clen = 2 + plen;
        put32(header + 0x64, clen);
        f = fopen(nso_path, "wb");
        fwrite(header, 1, sizeof(header), f);
        fwrite(lz4_buf, 1, clen, f);
        fclose(f);
        check(kaihen_is_okaihen(nso_path), "LZ4-compressed okaiHEN NSO detected", NULL);

        /* Stock kaiHEN NSO without okaiHEN marker */
        const char* stock = "stock kaihen binary without layeredfs mods path";
        const uint32_t slen = (uint32_t)strlen(stock);
        put32(header + 0x0C, 0u);
        put32(header + 0x28, slen);
        put32(header + 0x64, 0u);
        f = fopen(nso_path, "wb");
        fwrite(header, 1, sizeof(header), f);
        fwrite(stock, 1, slen, f);
        fclose(f);
        check(!kaihen_is_okaihen(nso_path), "stock kaiHEN NSO not flagged as okaiHEN", NULL);
        remove(nso_path);
        check(!kaihen_is_okaihen(nso_path), "missing NSO returns false", NULL);
    }

    char command[600];
    snprintf(command, sizeof(command), "rm -rf '%s'", root);
    if (system(command) != 0)
        return 1;
    return failures ? 1 : 0;
}
