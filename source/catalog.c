// SPDX-License-Identifier: MIT
#include "catalog.h"

#include "json_util.h"
#include "path_safe.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define CATALOG_MAX_BYTES (1024 * 1024)
#define CATALOG_NAME_MAX 63
#define CATALOG_TITLE_MAX 95
#define CATALOG_AUTHOR_MAX 63
#define CATALOG_DESC_MAX 511
#define CATALOG_ICON_MAX 511
#define CATALOG_URL_MAX 511
#define CATALOG_VERSION_MAX 31
#define CATALOG_RELEASE_TAG_MAX 63
#define CATALOG_ASSET_MAX 127
#define CATALOG_DL_MAX 1023
#define CATALOG_TARGET_MAX 255
#define CATALOG_MARKER_MAX 511
#define CATALOG_STRIP_MAX 127

static int fail(char* err, size_t err_size, const char* message) {
    if (err && err_size)
        snprintf(err, err_size, "%s", message);
    return -1;
}

#define get_strict json_object_get_strict

static int get_optional(const char* json, const jsmntok_t* tokens, int count,
                        int object, const char* key, char* out, size_t out_size) {
    out[0] = '\0';
    if (!json_object_has(json, tokens, count, object, key))
        return 0;
    return get_strict(json, tokens, count, object, key, out, out_size);
}

static int safe_name(const char* name) {
    if (!name[0] || strlen(name) > CATALOG_NAME_MAX)
        return 0;
    if (!isalnum((unsigned char)name[0]))
        return 0;
    for (const char* p = name; *p; p++)
        if (!(isalnum((unsigned char)*p) || *p == '-' || *p == '_' || *p == '.'))
            return 0;
    return 1;
}

static int safe_relative(const char* path) {
    return path_safe_relative(path) ? 1 : 0;
}

static int valid_target(const char* target) {
    static const char prefix[] = "sdmc:/switch/";
    if (strcmp(target, "sdmc:/") == 0 || strcmp(target, "sdmc:/switch") == 0 ||
        strcmp(target, HBPKG_LIBRARY_TARGET) == 0 || strcmp(target, HBPKG_SYSTEM_TARGET) == 0 ||
        strcmp(target, HBPKG_SYSTEM_BIN_TARGET) == 0)
        return 1;
    if (strncmp(target, prefix, sizeof(prefix) - 1) != 0 || strlen(target) > CATALOG_TARGET_MAX)
        return 0;
    if (strstr(target, "..") || strchr(target, '\\'))
        return 0;
    return safe_relative(target + sizeof(prefix) - 1);
}

static int valid_sha(const char* sha) {
    if (strlen(sha) != 64)
        return 0;
    for (const char* p = sha; *p; p++)
        if (!((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f')))
            return 0;
    return 1;
}

static int plain_asset(const char* name) {
    if (!name[0] || strlen(name) > CATALOG_ASSET_MAX)
        return 0;
    if (strchr(name, '/') || strchr(name, '\\') || strchr(name, ':') || strstr(name, ".."))
        return 0;
    return 1;
}

/* A shared library's file name as kaiHEN's loader looks it up: libNAME.so[.N]. */
static int valid_soname(const char* name) {
    return strncmp(name, "lib", 3) == 0 && strstr(name, ".so") && plain_asset(name) &&
           strlen(name) < sizeof(((HbPackage*)0)->provides[0]);
}

static int parse_provides(const char* json, const jsmntok_t* tokens, int count, int object,
                          HbPackage* pkg) {
    if (!json_object_has(json, tokens, count, object, "provides"))
        return 0;
    const int array = json_array_get(json, tokens, count, object, "provides");
    if (array < 0 || tokens[array].size > HBPKG_MAX_PROVIDES)
        return -1;
    for (int i = 0; i < tokens[array].size; i++) {
        const int item = array + 1 + i;
        if (item >= count || tokens[item].type != JSMN_STRING ||
            json_token_string_strict(json, &tokens[item], pkg->provides[i],
                                     sizeof(pkg->provides[i])) != 0 ||
            !valid_soname(pkg->provides[i]))
            return -1;
        pkg->provides_count++;
    }
    return 0;
}

static int parse_extract_only(const char* json, const jsmntok_t* tokens, int count,
                              int object, HbPackage* pkg) {
    if (!json_object_has(json, tokens, count, object, "extractOnly"))
        return 0;
    const int array = json_array_get(json, tokens, count, object, "extractOnly");
    if (array < 0 || !tokens[array].size || tokens[array].size > HBPKG_MAX_EXTRACT_ONLY)
        return -1;
    for (int i = 0; i < tokens[array].size; i++) {
        const int item = array + 1 + i;
        char* path = pkg->extract_only[i];
        if (item >= count || tokens[item].type != JSMN_STRING ||
            json_token_string_strict(json, &tokens[item], path, sizeof(pkg->extract_only[i])) != 0)
            return -1;
        char trimmed[sizeof(pkg->extract_only[i])];
        snprintf(trimmed, sizeof(trimmed), "%s", path);
        const size_t length = strlen(trimmed);
        if (length && trimmed[length - 1] == '/')
            trimmed[length - 1] = '\0';
        if (!safe_relative(trimmed))
            return -1;
        pkg->extract_only_count++;
    }
    return 0;
}

/* Where a schema may put files: anywhere under sdmc:/switch/, kaiHEN's plugin
 * and module folders, a program's LayeredFS folder
 * sdmc:/kaihen/contents/<16-hex program id>/, and the package's own folder
 * sdmc:/kaihen/<name>/ (not one of kaiHEN's). A folder (ending in '/') may be
 * the plugin, module, program or own folder itself; a file needs a name inside
 * it. */
static int valid_destination(const char* to, const char* name) {
    static const char* const reserved[] = {
        "bin", "lib", "config", "logs", "plugins", "modules", "programs", "contents"
    };
    const size_t length = strlen(to);
    const bool folder = length && to[length - 1] == '/';
    if (strncmp(to, "sdmc:/", 6) != 0 || strstr(to, "..") || strchr(to, '\\'))
        return 0;
    char path[sizeof(((ZipMapping*)0)->to)];
    snprintf(path, sizeof(path), "%s", to + 6);
    if (folder && path[0])
        path[strlen(path) - 1] = '\0';
    if (!safe_relative(path))
        return 0;
    if (strncmp(path, "switch/", 7) == 0)
        return path[7] != '\0';
    if (strncmp(path, "kaihen/", 7) != 0)
        return 0;
    const char* rest = path + 7;
    const char* slash = strchr(rest, '/');
    const size_t first = slash ? (size_t)(slash - rest) : strlen(rest);
    if (!slash && !folder)
        return 0; /* a file directly in sdmc:/kaihen */
    if ((first == 7 && strncmp(rest, "plugins", 7) == 0) ||
        (first == 7 && strncmp(rest, "modules", 7) == 0) ||
        (first == 8 && strncmp(rest, "programs", 8) == 0))
        return 1;
    if (first == 8 && strncmp(rest, "contents", 8) == 0) {
        if (!slash)
            return 0;
        const char* program = slash + 1;
        for (int i = 0; i < 16; i++)
            if (!isxdigit((unsigned char)program[i]))
                return 0;
        return program[16] == '/' || (program[16] == '\0' && folder);
    }
    if (first != strlen(name) || strncasecmp(rest, name, first) != 0)
        return 0;
    for (size_t i = 0; i < sizeof(reserved) / sizeof(reserved[0]); i++)
        if (strcasecmp(name, reserved[i]) == 0)
            return 0;
    return 1;
}

static int parse_files(const char* json, const jsmntok_t* tokens, int count, int object,
                       HbPackage* pkg) {
    if (!json_object_has(json, tokens, count, object, "files"))
        return 0;
    const int array = json_array_get(json, tokens, count, object, "files");
    if (array < 0 || !tokens[array].size || tokens[array].size > HBPKG_MAX_FILES)
        return -1;
    int item = array + 1;
    for (int i = 0; i < tokens[array].size; i++) {
        if (item >= count || tokens[item].type != JSMN_OBJECT)
            return -1;
        ZipMapping* rule = &pkg->files[i];
        if (get_strict(json, tokens, count, item, "from", rule->from, sizeof(rule->from)) != 0 ||
            get_strict(json, tokens, count, item, "to", rule->to, sizeof(rule->to)) != 0)
            return -1;
        const size_t from_length = strlen(rule->from);
        const size_t to_length = strlen(rule->to);
        if (!from_length || !to_length ||
            (rule->from[from_length - 1] == '/') != (rule->to[to_length - 1] == '/'))
            return -1;
        char trimmed[sizeof(rule->from)];
        memcpy(trimmed, rule->from, sizeof(trimmed));
        if (trimmed[from_length - 1] == '/')
            trimmed[from_length - 1] = '\0';
        if (!safe_relative(trimmed) || !valid_destination(rule->to, pkg->name))
            return -1;
        pkg->files_count++;
        item = json_token_skip(tokens, item, count);
    }
    return 0;
}

static int valid_appid(const char* appid) {
    if (strlen(appid) != HBPKG_APPID_LEN)
        return 0;
    for (const char* p = appid; *p; p++) {
        if (!((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f')))
            return 0;
    }
    return 1;
}

static int parse_category_name(const char* name) {
    if (strcasecmp(name, "uti") == 0)
        return HBPKG_CAT_UTI;
    if (strcasecmp(name, "app") == 0)
        return HBPKG_CAT_APP;
    if (strcasecmp(name, "game") == 0)
        return HBPKG_CAT_GAME;
    if (strcasecmp(name, "sys") == 0)
        return HBPKG_CAT_SYS;
    return 0;
}

static int parse_depends(const char* json, const jsmntok_t* tokens, int count, int object,
                         HbPackage* pkg) {
    if (!json_object_has(json, tokens, count, object, "depends"))
        return 0;
    const int array = json_array_get(json, tokens, count, object, "depends");
    if (array < 0 || !tokens[array].size || tokens[array].size > HBPKG_MAX_DEPENDS)
        return -1;
    int item = array + 1;
    for (int i = 0; i < tokens[array].size; i++) {
        if (item >= count || tokens[item].type != JSMN_STRING)
            return -1;
        char dep[HBPKG_APPID_LEN + 1];
        if (json_token_string_strict(json, &tokens[item], dep, sizeof(dep)) != 0 ||
            !valid_appid(dep))
            return -1;
        if (pkg->appid[0] && strcmp(pkg->appid, dep) == 0)
            return -1;
        for (int j = 0; j < pkg->depends_count; j++) {
            if (strcmp(pkg->depends[j], dep) == 0)
                return -1;
        }
        memcpy(pkg->depends[pkg->depends_count++], dep, sizeof(dep));
        item = json_token_skip(tokens, item, count);
    }
    return 0;
}

/* True when path is one of the files a schema installs. */
static int schema_installs(const HbPackage* pkg, const char* path) {
    for (int i = 0; i < pkg->files_count; i++) {
        const char* to = pkg->files[i].to;
        const size_t length = strlen(to);
        if (to[length - 1] == '/' ? strncmp(path, to, length) == 0 && path[length]
                                  : strcmp(path, to) == 0)
            return 1;
    }
    return 0;
}

static int parse_entry(const char* json, const jsmntok_t* tokens, int count, int object,
                       HbPackage* pkg, char* err, size_t err_size) {
    memset(pkg, 0, sizeof(*pkg));
    pkg->shortcut = true;
    strcpy(pkg->branch, "main");
    if (get_strict(json, tokens, count, object, "name", pkg->name, sizeof(pkg->name)) != 0 ||
        !safe_name(pkg->name))
        return fail(err, err_size, "invalid name");
    if (json_object_has(json, tokens, count, object, "appid")) {
        if (get_strict(json, tokens, count, object, "appid", pkg->appid, sizeof(pkg->appid)) != 0 ||
            !valid_appid(pkg->appid))
            return fail(err, err_size, "invalid appid");
    }
    if (get_optional(json, tokens, count, object, "title", pkg->title, sizeof(pkg->title)) != 0)
        strcpy(pkg->title, pkg->name);
    if (get_optional(json, tokens, count, object, "author", pkg->author, sizeof(pkg->author)) != 0)
        strcpy(pkg->author, "Unknown");
    if (get_optional(json, tokens, count, object, "description", pkg->description, sizeof(pkg->description)) != 0 ||
        get_optional(json, tokens, count, object, "icon", pkg->icon, sizeof(pkg->icon)) != 0 ||
        get_optional(json, tokens, count, object, "version", pkg->version, sizeof(pkg->version)) != 0 ||
        get_optional(json, tokens, count, object, "stripPrefix", pkg->strip_prefix, sizeof(pkg->strip_prefix)) != 0 ||
        get_optional(json, tokens, count, object, "marker", pkg->marker, sizeof(pkg->marker)) != 0)
        return fail(err, err_size, "field is too long");
    if (get_strict(json, tokens, count, object, "url", pkg->url, sizeof(pkg->url)) != 0 ||
        get_strict(json, tokens, count, object, "release_tag", pkg->release_tag, sizeof(pkg->release_tag)) != 0 ||
        get_strict(json, tokens, count, object, "asset", pkg->asset, sizeof(pkg->asset)) != 0 ||
        get_strict(json, tokens, count, object, "download_url", pkg->download_url, sizeof(pkg->download_url)) != 0 ||
        get_strict(json, tokens, count, object, "sha256", pkg->sha256, sizeof(pkg->sha256)) != 0)
        return fail(err, err_size, "required field is missing or too long");
    char target[CATALOG_TARGET_MAX + 1];
    const int has_target = json_object_has(json, tokens, count, object, "target");
    if (has_target) {
        if (get_strict(json, tokens, count, object, "target", target, sizeof(target)) != 0)
            return fail(err, err_size, "target is too long");
        snprintf(pkg->target, sizeof(pkg->target), "%s", target);
        pkg->target_explicit = true;
    }
    if (!pkg->name[0] || !pkg->url[0] || !pkg->asset[0] || !pkg->download_url[0] ||
        !pkg->release_tag[0] || !valid_sha(pkg->sha256))
        return fail(err, err_size, "missing required field");
    if (strncmp(pkg->url, "https://", 8) != 0 ||
        strncmp(pkg->download_url, "https://", 8) != 0)
        return fail(err, err_size, "URL is not https");
    if (pkg->icon[0] && strncmp(pkg->icon, "https://", 8) != 0)
        return fail(err, err_size, "icon is not https");
    if (!plain_asset(pkg->asset))
        return fail(err, err_size, "invalid asset");
    if (has_target && !valid_target(pkg->target))
        return fail(err, err_size, "invalid target");
    if (pkg->marker[0] &&
        (strncmp(pkg->marker, "sdmc:/", 6) != 0 || pkg->marker[6] == '\0' ||
         strstr(pkg->marker, "..") || strchr(pkg->marker, '\\')))
        return fail(err, err_size, "invalid marker");
    if (pkg->strip_prefix[0]) {
        char* start = pkg->strip_prefix;
        while (*start == '/')
            start++;
        memmove(pkg->strip_prefix, start, strlen(start) + 1);
        size_t length = strlen(pkg->strip_prefix);
        while (length && pkg->strip_prefix[length - 1] == '/')
            pkg->strip_prefix[--length] = '\0';
        if (!safe_relative(pkg->strip_prefix))
            return fail(err, err_size, "invalid stripPrefix");
        if (length + 1 >= sizeof(pkg->strip_prefix))
            return fail(err, err_size, "invalid stripPrefix");
        pkg->strip_prefix[length] = '/';
        pkg->strip_prefix[length + 1] = '\0';
    }
    if (strlen(pkg->title) > CATALOG_TITLE_MAX || strlen(pkg->author) > CATALOG_AUTHOR_MAX ||
        strlen(pkg->description) > CATALOG_DESC_MAX || strlen(pkg->icon) > CATALOG_ICON_MAX ||
        strlen(pkg->url) > CATALOG_URL_MAX || strlen(pkg->version) > CATALOG_VERSION_MAX ||
        strlen(pkg->release_tag) > CATALOG_RELEASE_TAG_MAX ||
        strlen(pkg->download_url) > CATALOG_DL_MAX || strlen(pkg->target) > CATALOG_TARGET_MAX ||
        strlen(pkg->marker) > CATALOG_MARKER_MAX || strlen(pkg->strip_prefix) > CATALOG_STRIP_MAX)
        return fail(err, err_size, "field too long");

    char text[32] = "";
    if (json_object_has(json, tokens, count, object, "size")) {
        if (get_strict(json, tokens, count, object, "size", text, sizeof(text)) != 0)
            return fail(err, err_size, "invalid size");
        char* end = NULL;
        errno = 0;
        const unsigned long long size = strtoull(text, &end, 10);
        if (!text[0] || text[0] == '-' || !end || *end || errno == ERANGE)
            return fail(err, err_size, "invalid size");
        pkg->size = size;
        pkg->size_known = true;
    }
    text[0] = '\0';
    if (json_object_has(json, tokens, count, object, "published")) {
        if (get_strict(json, tokens, count, object, "published", text, sizeof(text)) != 0 ||
            strlen(text) > 23 || text[0] == '-' ||
            strspn(text, "0123456789") != strlen(text))
            return fail(err, err_size, "invalid published value");
        snprintf(pkg->published, sizeof(pkg->published), "%.23s", text);
    }
    bool shortcut = true;
    if (json_object_get_bool(json, tokens, count, object, "shortcut", &shortcut) == 0)
        pkg->shortcut = shortcut;
    if (parse_provides(json, tokens, count, object, pkg) != 0)
        return fail(err, err_size, "invalid provides");
    if (parse_extract_only(json, tokens, count, object, pkg) != 0)
        return fail(err, err_size, "invalid extractOnly");
    if (parse_files(json, tokens, count, object, pkg) != 0)
        return fail(err, err_size, "invalid files");
    if (parse_depends(json, tokens, count, object, pkg) != 0)
        return fail(err, err_size, "invalid depends");
    bool system = false;
    if (json_object_get_bool(json, tokens, count, object, "system", &system) == 0)
        pkg->system = system;
    char category[16] = "";
    if (json_object_has(json, tokens, count, object, "category")) {
        if (get_strict(json, tokens, count, object, "category", category, sizeof(category)) != 0)
            return fail(err, err_size, "invalid category");
        pkg->category = parse_category_name(category);
    }
    if (!pkg->category)
        pkg->category = (pkg->system || pkg->provides_count) ? HBPKG_CAT_SYS : HBPKG_CAT_APP;
    /* A schema package names every destination itself, so the catalogue
     * gives it no target (brewstore before schemas then unpacks it into the
     * app's own folder and stops, as the marker is missing). Its marker is
     * one of its files, so brewstore can tell it is installed. */
    if (pkg->files_count) {
        if (pkg->target_explicit || pkg->system || pkg->provides_count ||
            pkg->extract_only_count || !schema_installs(pkg, pkg->marker))
            return fail(err, err_size, "a package with files needs a marker it installs, "
                                       "and no target, system, provides or extractOnly");
        strcpy(pkg->target, "sdmc:/");
        pkg->target_explicit = true;
    }
    /* Library packages install their libraries and nothing else. System
     * packages install parts of kaiHEN from its releases, so they must name
     * exactly what they extract; only they may write into sdmc:/kaihen. */
    const bool kaihen_target = strcmp(pkg->target, HBPKG_SYSTEM_TARGET) == 0 ||
                               strcmp(pkg->target, HBPKG_SYSTEM_BIN_TARGET) == 0;
    if (pkg->system) {
        if ((!kaihen_target && strcmp(pkg->target, "sdmc:/") != 0) || !pkg->extract_only_count)
            return fail(err, err_size, "a system package needs target sdmc:/, " HBPKG_SYSTEM_TARGET
                                       " or " HBPKG_SYSTEM_BIN_TARGET ", and extractOnly");
    } else if (kaihen_target) {
        return fail(err, err_size, "target sdmc:/kaihen is only for kaiHEN's own packages");
    } else if (pkg->provides_count) {
        if (strcmp(pkg->target, HBPKG_LIBRARY_TARGET) != 0)
            return fail(err, err_size, "a library package needs target " HBPKG_LIBRARY_TARGET);
    } else if (strcmp(pkg->target, HBPKG_LIBRARY_TARGET) == 0) {
        return fail(err, err_size, "target " HBPKG_LIBRARY_TARGET " needs provides");
    }
    if (pkg->provides_count)
        pkg->shortcut = false;
    return 0;
}

/* Package names compare case-insensitively; this hashes them the same way. */
static unsigned name_hash(const char* name) {
    unsigned hash = 2166136261u;
    for (const char* p = name; *p; p++)
        hash = (hash ^ (unsigned char)tolower((unsigned char)*p)) * 16777619u;
    return hash;
}

/* Open-addressing set of indices into list->items (stored as index + 1).
 * Returns the slot holding a package named `name`, or the empty slot for it. */
static int* name_slot(int* slots, size_t mask, const HbPackageList* list, const char* name) {
    size_t slot = name_hash(name) & mask;
    while (slots[slot] && strcasecmp(list->items[slots[slot] - 1].name, name) != 0)
        slot = (slot + 1) & mask;
    return &slots[slot];
}

int catalog_load(const char* path, HbPackageList* out, CatalogStats* stats,
                 char* err, size_t err_size) {
    return catalog_load_report(path, out, stats, NULL, NULL, err, err_size);
}

int catalog_load_report(const char* path, HbPackageList* out, CatalogStats* stats,
                        CatalogSkipReport report, void* user, char* err, size_t err_size) {
    if (stats)
        memset(stats, 0, sizeof(*stats));
    FILE* file = fopen(path, "rb");
    if (!file)
        return fail(err, err_size, "cannot open catalogue");
    char* text = malloc(CATALOG_MAX_BYTES + 1);
    if (!text) {
        fclose(file);
        return fail(err, err_size, "out of memory");
    }
    const size_t length = fread(text, 1, CATALOG_MAX_BYTES + 1, file);
    fclose(file);
    if (length == 0 || length > CATALOG_MAX_BYTES) {
        free(text);
        return fail(err, err_size, "catalogue is empty or too large");
    }
    text[length] = '\0';

    jsmn_parser parser;
    jsmn_init(&parser);
    const int needed = jsmn_parse(&parser, text, length, NULL, 0);
    if (needed <= 0) {
        free(text);
        return fail(err, err_size, "invalid catalogue JSON");
    }
    jsmntok_t* tokens = malloc(sizeof(*tokens) * (size_t)needed);
    if (!tokens) {
        free(text);
        return fail(err, err_size, "out of memory");
    }
    jsmn_init(&parser);
    const int count = jsmn_parse(&parser, text, length, tokens, (unsigned)needed);
    if (count != needed || tokens[0].type != JSMN_OBJECT) {
        free(tokens);
        free(text);
        return fail(err, err_size, "invalid catalogue JSON");
    }
    char schema[16];
    if (get_strict(text, tokens, count, 0, "schema_version", schema, sizeof(schema)) != 0) {
        free(tokens);
        free(text);
        return fail(err, err_size, "not a catalogue: missing schema_version");
    }
    if (strcmp(schema, "1") != 0) {
        free(tokens);
        free(text);
        return fail(err, err_size, "unsupported catalogue schema");
    }
    const int packages = json_array_get(text, tokens, count, 0, "packages");
    if (packages < 0) {
        free(tokens);
        free(text);
        return fail(err, err_size, "missing packages array");
    }
    char count_text[32];
    if (json_object_has(text, tokens, count, 0, "count")) {
        if (get_strict(text, tokens, count, 0, "count", count_text, sizeof(count_text)) != 0)
            { free(tokens); free(text); return fail(err, err_size, "invalid count"); }
        char* end = NULL;
        errno = 0;
        const long declared = strtol(count_text, &end, 10);
        if (!count_text[0] || !end || *end || errno == ERANGE ||
            declared != tokens[packages].size) {
            free(tokens);
            free(text);
            return fail(err, err_size, "catalogue count mismatch");
        }
    }

    size_t slot_count = 64;
    while (slot_count < 2 * ((size_t)out->count + (size_t)tokens[packages].size))
        slot_count *= 2;
    int* slots = calloc(slot_count, sizeof(*slots));
    if (!slots) {
        free(tokens);
        free(text);
        return fail(err, err_size, "out of memory");
    }
    const size_t mask = slot_count - 1;
    for (int i = 0; i < out->count; i++) {
        int* slot = name_slot(slots, mask, out, out->items[i].name);
        if (!*slot)
            *slot = i + 1;
    }

    int pos = packages + 1;
    for (int index = 0; index < tokens[packages].size; index++) {
        const int object = pos;
        pos = json_token_skip(tokens, object, count);
        if (object >= count || tokens[object].type != JSMN_OBJECT) {
            if (stats) stats->skipped++;
            if (report) report(index, "", "entry is not an object", user);
            continue;
        }
        HbPackage pkg;
        char entry_error[128] = "";
        if (parse_entry(text, tokens, count, object, &pkg, entry_error,
                        sizeof(entry_error)) != 0) {
            if (stats) stats->skipped++;
            if (report) {
                char name[64] = "";
                json_object_get(text, tokens, count, object, "name", name, sizeof(name));
                report(index, name, entry_error, user);
            }
            continue;
        }
        int* slot = name_slot(slots, mask, out, pkg.name);
        if (*slot || hb_list_push(out, &pkg) != 0) {
            if (stats) stats->skipped++;
            if (report)
                report(index, pkg.name, *slot ? "duplicate name" : "out of memory", user);
            continue;
        }
        *slot = out->count;
        if (stats) stats->packages++;
    }
    free(slots);
    free(tokens);
    free(text);
    return 0;
}
