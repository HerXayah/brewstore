// SPDX-License-Identifier: MIT
#include "kaihen_libs.h"

#include "json_util.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define SYSTEM_JSON_MAX (64 * 1024)
#define SYSTEM_FILES_MAX 64
#define SYSTEM_PATH_MAX 160

#define NRO_HEADER_SIZE 0x40
#define MOD0_HEADER_SIZE 0x1C
#define DYN_ENTRIES_MAX 4096
#define NEEDED_MAX 64
#define DEPENDENCY_MODULES_MAX 32

#define DT_NULL 0
#define DT_NEEDED 1
#define DT_STRTAB 5
#define DT_STRSZ 10

static char g_system_files[SYSTEM_FILES_MAX][SYSTEM_PATH_MAX];
static int g_system_count;
static int g_system_hen_reload;
static char g_system_version[64] = "unknown";

static int fail(char* err, size_t err_size, const char* message) {
    if (err && err_size)
        snprintf(err, err_size, "%s", message);
    return -1;
}

static char* read_text_file(const char* path, size_t max, bool* missing) {
    *missing = false;
    FILE* file = fopen(path, "rb");
    if (!file) {
        *missing = access(path, F_OK) != 0;
        return NULL;
    }
    char* text = malloc(max + 1);
    if (!text) {
        fclose(file);
        return NULL;
    }
    const size_t length = fread(text, 1, max + 1, file);
    fclose(file);
    if (length > max) {
        free(text);
        return NULL;
    }
    text[length] = '\0';
    return text;
}

int kaihen_system_load(const char* path, char* err, size_t err_size) {
    g_system_count = 0;
    g_system_hen_reload = 0;
    snprintf(g_system_version, sizeof(g_system_version), "unknown");
    bool missing;
    char* text = read_text_file(path, SYSTEM_JSON_MAX, &missing);
    if (!text)
        return missing ? 0 : fail(err, err_size, "cannot read kaiHEN system.json");

    jsmn_parser parser;
    jsmn_init(&parser);
    const int count = jsmn_parse(&parser, text, strlen(text), NULL, 0);
    jsmntok_t* tokens = count > 0 ? malloc(sizeof(*tokens) * (size_t)count) : NULL;
    if (!tokens) {
        free(text);
        return fail(err, err_size, "invalid kaiHEN system.json");
    }
    jsmn_init(&parser);
    if (jsmn_parse(&parser, text, strlen(text), tokens, (unsigned)count) != count ||
        tokens[0].type != JSMN_OBJECT) {
        free(tokens);
        free(text);
        return fail(err, err_size, "invalid kaiHEN system.json");
    }

    char reload_str[16];
    if (json_object_get(text, tokens, count, 0, "hen_reload",
                        reload_str, sizeof(reload_str)) == 0)
        g_system_hen_reload = atoi(reload_str);
    char version_str[64];
    if (json_object_get(text, tokens, count, 0, "version",
                        version_str, sizeof(version_str)) == 0 &&
        version_str[0])
        snprintf(g_system_version, sizeof(g_system_version), "%s", version_str);

    const int components = json_array_get(text, tokens, count, 0, "components");
    int position = components >= 0 ? components + 1 : count;
    const int component_count = components >= 0 ? tokens[components].size : 0;
    for (int c = 0; c < component_count && position < count; c++) {
        const int component = position;
        position = json_token_skip(tokens, component, count);
        const int files = json_array_get(text, tokens, count, component, "files");
        if (files < 0)
            continue;
        int file = files + 1;
        for (int f = 0; f < tokens[files].size && file < count; f++) {
            char relative[SYSTEM_PATH_MAX];
            if (json_object_get(text, tokens, count, file, "path",
                                relative, sizeof(relative)) == 0 &&
                strncmp(relative, "kaihen/", 7) == 0 && !strstr(relative, "..") &&
                g_system_count < SYSTEM_FILES_MAX) {
                snprintf(g_system_files[g_system_count++], SYSTEM_PATH_MAX,
                         "sdmc:/%.*s", SYSTEM_PATH_MAX - 7, relative);
            }
            file = json_token_skip(tokens, file, count);
        }
    }
    free(tokens);
    free(text);
    return 0;
}

bool kaihen_system_file(const char* path) {
    for (int i = 0; i < g_system_count; i++) {
        if (strcasecmp(path, g_system_files[i]) == 0)
            return true;
    }
    return false;
}

int kaihen_system_hen_reload(void) {
    return g_system_hen_reload;
}

const char* kaihen_system_version(void) {
    return g_system_version;
}

static uint32_t le32(const unsigned char* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t le64(const unsigned char* p) {
    return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32;
}

static bool read_at(FILE* file, uint64_t offset, void* out, size_t size) {
    return offset <= (uint64_t)LONG_MAX &&
           fseek(file, (long)offset, SEEK_SET) == 0 &&
           fread(out, 1, size, file) == size;
}

/* An NRO's file is its image (text, rodata, data at their image offsets), so
 * MOD0 and the dynamic section's DT_STRTAB address are file offsets. Every
 * read is bounded by the image size from the NRO header. */
int kaihen_nro_needed(const char* nro, char names[][64], int max) {
    FILE* file = fopen(nro, "rb");
    if (!file)
        return -1;
    int result = -1;
    unsigned char header[NRO_HEADER_SIZE];
    unsigned char mod0[MOD0_HEADER_SIZE];
    if (!read_at(file, 0, header, sizeof(header)) || memcmp(header + 0x10, "NRO0", 4) != 0)
        goto done;
    const uint64_t image_size = le32(header + 0x18);
    const uint64_t mod0_offset = le32(header + 4);
    if (mod0_offset + MOD0_HEADER_SIZE > image_size ||
        !read_at(file, mod0_offset, mod0, sizeof(mod0)) || memcmp(mod0, "MOD0", 4) != 0)
        goto done;
    const int64_t dynamic = (int64_t)mod0_offset + (int32_t)le32(mod0 + 4);
    if (dynamic < 0 || (uint64_t)dynamic >= image_size)
        goto done;

    uint64_t needed[NEEDED_MAX];
    int needed_count = 0;
    uint64_t strtab = 0;
    uint64_t strsz = 0;
    bool terminated = false;
    for (int i = 0; i < DYN_ENTRIES_MAX; i++) {
        const uint64_t offset = (uint64_t)dynamic + (uint64_t)i * 16;
        unsigned char entry[16];
        if (offset + sizeof(entry) > image_size || !read_at(file, offset, entry, sizeof(entry)))
            goto done;
        const uint64_t tag = le64(entry);
        const uint64_t value = le64(entry + 8);
        if (tag == DT_NULL) {
            terminated = true;
            break;
        }
        if (tag == DT_NEEDED && needed_count < NEEDED_MAX)
            needed[needed_count++] = value;
        else if (tag == DT_STRTAB)
            strtab = value;
        else if (tag == DT_STRSZ)
            strsz = value;
    }
    if (!terminated)
        goto done;
    if (needed_count &&
        (!strtab || strtab >= image_size || strsz > image_size - strtab))
        goto done;

    int written = 0;
    for (int i = 0; i < needed_count && written < max; i++) {
        if (needed[i] >= strsz)
            goto done;
        char name[64];
        uint64_t length = strsz - needed[i];
        if (length > sizeof(name) - 1)
            length = sizeof(name) - 1;
        if (!read_at(file, strtab + needed[i], name, (size_t)length))
            goto done;
        name[length] = '\0';
        if (!memchr(name, '\0', (size_t)length))
            goto done; /* unterminated, or longer than a library name can be */
        if (!name[0] || strchr(name, '/') || strchr(name, '\\') || strstr(name, ".."))
            goto done;
        snprintf(names[written++], 64, "%s", name);
    }
    result = written;
done:
    fclose(file);
    return result;
}

/* The asset section follows the NRO image: "ASET", a version word, then the
 * icon, NACP and RomFS as (offset, size) pairs relative to the section. */
#define ASSET_HEADER_SIZE 0x38
#define NACP_SIZE 0x4000
#define NACP_DISPLAY_VERSION 0x3060
#define NACP_DISPLAY_VERSION_SIZE 0x10

int nro_display_version(const char* nro, char* out, size_t out_size) {
    FILE* file = fopen(nro, "rb");
    if (!file)
        return -1;
    int result = -1;
    unsigned char header[NRO_HEADER_SIZE];
    unsigned char assets[ASSET_HEADER_SIZE];
    char version[NACP_DISPLAY_VERSION_SIZE + 1];
    if (!read_at(file, 0, header, sizeof(header)) || memcmp(header + 0x10, "NRO0", 4) != 0)
        goto done;
    const uint64_t asset_offset = le32(header + 0x18);
    if (!read_at(file, asset_offset, assets, sizeof(assets)) || memcmp(assets, "ASET", 4) != 0)
        goto done;
    const uint64_t nacp_offset = le64(assets + 0x18);
    const uint64_t nacp_size = le64(assets + 0x20);
    if (nacp_size < NACP_SIZE ||
        !read_at(file, asset_offset + nacp_offset + NACP_DISPLAY_VERSION, version,
                 NACP_DISPLAY_VERSION_SIZE))
        goto done;
    version[NACP_DISPLAY_VERSION_SIZE] = '\0';
    snprintf(out, out_size, "%s", version);
    result = 0;
done:
    fclose(file);
    return result;
}

static bool file_in(const char* directory, const char* name, char* out, size_t out_size) {
    const int written = snprintf(out, out_size, "%s/%s", directory, name);
    return written > 0 && (size_t)written < out_size && access(out, F_OK) == 0;
}

static void directory_of(const char* path, char* out, size_t out_size) {
    snprintf(out, out_size, "%.*s", (int)out_size - 1, path);
    char* slash = strrchr(out, '/');
    if (slash)
        *slash = '\0';
}

int kaihen_library_needs(const char* const* modules, int module_count, const char* lib_dir,
                         char names[][64], int max) {
    /* Breadth-first, as the loader resolves them: a name is looked up in the
     * module's own directory first, then in lib_dir. */
    char queue[DEPENDENCY_MODULES_MAX][512];
    char seen[DEPENDENCY_MODULES_MAX][64];
    int queued = 0;
    int seen_count = 0;
    int written = 0;
    for (int i = 0; i < module_count && queued < DEPENDENCY_MODULES_MAX; i++)
        snprintf(queue[queued++], sizeof(queue[0]), "%s", modules[i]);
    for (int m = 0; m < queued; m++) {
        char needed[NEEDED_MAX][64];
        const int count = kaihen_nro_needed(queue[m], needed, NEEDED_MAX);
        if (count < 0) {
            if (m == 0)
                return -1;
            continue; /* the loader reports an unusable library itself */
        }
        char directory[512];
        directory_of(queue[m], directory, sizeof(directory));
        const bool in_lib_dir = strcmp(directory, lib_dir) == 0;
        for (int i = 0; i < count; i++) {
            bool known = false;
            for (int s = 0; s < seen_count && !known; s++)
                known = strcmp(seen[s], needed[i]) == 0;
            if (known)
                continue;
            if (seen_count < DEPENDENCY_MODULES_MAX)
                memcpy(seen[seen_count++], needed[i], sizeof(seen[0]));
            char path[512];
            if (!in_lib_dir && file_in(directory, needed[i], path, sizeof(path))) {
                if (queued < DEPENDENCY_MODULES_MAX)
                    snprintf(queue[queued++], sizeof(queue[0]), "%s", path);
            } else if (written < max) {
                memcpy(names[written++], needed[i], 64);
            }
        }
    }
    return written;
}

#define NSO_HEADER_SIZE 0x100
#define NSO_RODATA_MAX (4 * 1024 * 1024)

static size_t lz4_decompress_block(const uint8_t* src, size_t src_len,
                                   uint8_t* dst, size_t dst_cap) {
    size_t si = 0;
    size_t di = 0;
    while (si < src_len) {
        const uint8_t token = src[si++];
        size_t lit = (size_t)(token >> 4);
        if (lit == 15) {
            uint8_t extra;
            do {
                if (si >= src_len)
                    return 0;
                extra = src[si++];
                lit += extra;
            } while (extra == 255);
        }
        if (lit > src_len - si || lit > dst_cap - di)
            return 0;
        memcpy(dst + di, src + si, lit);
        si += lit;
        di += lit;
        if (si >= src_len)
            break;
        if (src_len - si < 2)
            return 0;
        const size_t offset = (size_t)src[si] | ((size_t)src[si + 1] << 8);
        si += 2;
        if (offset == 0 || offset > di)
            return 0;
        size_t match = (size_t)(token & 0x0F) + 4;
        if ((token & 0x0F) == 15) {
            uint8_t extra;
            do {
                if (si >= src_len)
                    return 0;
                extra = src[si++];
                match += extra;
            } while (extra == 255);
        }
        if (match > dst_cap - di)
            return 0;
        for (size_t k = 0; k < match; k++) {
            dst[di] = dst[di - offset];
            di++;
        }
    }
    return di;
}

static bool bytes_contain(const uint8_t* haystack, size_t haystack_len, const char* needle) {
    const size_t needle_len = strlen(needle);
    if (!needle_len || haystack_len < needle_len)
        return false;
    for (size_t i = 0; i <= haystack_len - needle_len; i++) {
        if (haystack[i] == (uint8_t)needle[0] &&
            memcmp(haystack + i, needle, needle_len) == 0)
            return true;
    }
    return false;
}

bool kaihen_is_okaihen(const char* hen_main_path) {
    FILE* file = fopen(hen_main_path, "rb");
    if (!file)
        return false;
    uint8_t header[NSO_HEADER_SIZE];
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        memcmp(header, "NSO0", 4) != 0) {
        fclose(file);
        return false;
    }
    const uint32_t flags = le32(header + 0x0C);
    const uint32_t ro_file_off = le32(header + 0x20);
    const uint32_t ro_decomp_sz = le32(header + 0x28);
    const uint32_t ro_comp_sz = le32(header + 0x64);
    const bool compressed = (flags & 2u) != 0;
    const uint32_t read_sz = compressed ? ro_comp_sz : ro_decomp_sz;
    if (ro_decomp_sz == 0 || ro_decomp_sz > NSO_RODATA_MAX ||
        read_sz == 0 || read_sz > NSO_RODATA_MAX) {
        fclose(file);
        return false;
    }
    uint8_t* raw = malloc(read_sz);
    if (!raw) {
        fclose(file);
        return false;
    }
    if (fseek(file, (long)ro_file_off, SEEK_SET) != 0 ||
        fread(raw, 1, read_sz, file) != read_sz) {
        free(raw);
        fclose(file);
        return false;
    }
    fclose(file);

    bool found = false;
    if (compressed) {
        uint8_t* ro = malloc(ro_decomp_sz);
        if (ro) {
            const size_t out_len = lz4_decompress_block(raw, read_sz, ro, ro_decomp_sz);
            if (out_len > 0)
                found = bytes_contain(ro, out_len, "sdmc:/kaihen/contents/");
            free(ro);
        }
    } else {
        found = bytes_contain(raw, read_sz, "sdmc:/kaihen/contents/");
    }
    free(raw);
    return found;
}
