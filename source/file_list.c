// SPDX-License-Identifier: MIT
#include "file_list.h"

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#ifdef __SWITCH__
#include <switch.h>
#endif

static bool is_hex64(const char* text) {
    for (int i = 0; i < 64; i++) {
        if (!isxdigit((unsigned char)text[i]))
            return false;
    }
    return true;
}

static void sha_to_hex(const uint8_t digest[32], char out[65]) {
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
        out[i * 2] = hex[(digest[i] >> 4) & 0xF];
        out[i * 2 + 1] = hex[digest[i] & 0xF];
    }
    out[64] = '\0';
}

#ifndef __SWITCH__
/* Compact FIPS 180-4 SHA-256 for host unit tests (Switch builds use libnx). */
typedef struct {
    uint32_t state[8];
    uint64_t total_bytes;
    uint8_t block[64];
    size_t block_used;
} HostSha256;

static uint32_t rotr32(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}

static void host_sha256_compress(HostSha256* ctx, const uint8_t block[64]) {
    static const uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
    };
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) | (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        const uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];
    for (int i = 0; i < 64; i++) {
        const uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        const uint32_t ch = (e & f) ^ ((~e) & g);
        const uint32_t temp1 = h + S1 + ch + k[i] + w[i];
        const uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t temp2 = S0 + maj;
        h = g; g = f; f = e; e = d + temp1;
        d = c; c = b; b = a; a = temp1 + temp2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void host_sha256_init(HostSha256* ctx) {
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
    ctx->total_bytes = 0;
    ctx->block_used = 0;
}

static void host_sha256_update(HostSha256* ctx, const uint8_t* data, size_t len) {
    ctx->total_bytes += len;
    while (len > 0) {
        if (ctx->block_used == 0 && len >= 64) {
            host_sha256_compress(ctx, data);
            data += 64;
            len -= 64;
            continue;
        }
        const size_t space = 64 - ctx->block_used;
        const size_t take = len < space ? len : space;
        memcpy(ctx->block + ctx->block_used, data, take);
        ctx->block_used += take;
        data += take;
        len -= take;
        if (ctx->block_used == 64) {
            host_sha256_compress(ctx, ctx->block);
            ctx->block_used = 0;
        }
    }
}

static void host_sha256_final(HostSha256* ctx, uint8_t out[32]) {
    const uint64_t total_bits = ctx->total_bytes * 8u;
    ctx->block[ctx->block_used++] = 0x80u;
    if (ctx->block_used > 56) {
        memset(ctx->block + ctx->block_used, 0, 64 - ctx->block_used);
        host_sha256_compress(ctx, ctx->block);
        ctx->block_used = 0;
    }
    memset(ctx->block + ctx->block_used, 0, 56 - ctx->block_used);
    for (int i = 0; i < 8; i++)
        ctx->block[56 + i] = (uint8_t)(total_bits >> (56 - i * 8));
    host_sha256_compress(ctx, ctx->block);
    for (int i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)(ctx->state[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
        out[i * 4 + 3] = (uint8_t)ctx->state[i];
    }
}
#endif

bool file_list_parse_line(char* line, char sha256_out[65], const char** path_out) {
    line[strcspn(line, "\r\n")] = '\0';
    if (!line[0]) {
        if (sha256_out)
            sha256_out[0] = '\0';
        if (path_out)
            *path_out = "";
        return false;
    }
    if (strlen(line) > 66 && is_hex64(line) && line[64] == ' ' && line[65] == ' ' && line[66] != '\0') {
        if (sha256_out) {
            for (int i = 0; i < 64; i++)
                sha256_out[i] = (char)tolower((unsigned char)line[i]);
            sha256_out[64] = '\0';
        }
        if (path_out)
            *path_out = line + 66;
        return true;
    }
    if (sha256_out)
        sha256_out[0] = '\0';
    if (path_out)
        *path_out = line;
    return true;
}

int file_list_sha256(const char* path, char hex_out[65]) {
    FILE* file = fopen(path, "rb");
    if (!file)
        return -1;
    uint8_t* buffer = malloc(65536);
    if (!buffer) {
        fclose(file);
        errno = ENOMEM;
        return -1;
    }
#ifdef __SWITCH__
    Sha256Context sha;
    sha256ContextCreate(&sha);
#else
    HostSha256 sha;
    host_sha256_init(&sha);
#endif
    size_t read_bytes;
    while ((read_bytes = fread(buffer, 1, 65536, file)) > 0) {
#ifdef __SWITCH__
        sha256ContextUpdate(&sha, buffer, (u32)read_bytes);
#else
        host_sha256_update(&sha, buffer, read_bytes);
#endif
    }
    const int had_error = ferror(file);
    const int saved_errno = errno;
    free(buffer);
    fclose(file);
    if (had_error) {
        errno = saved_errno ? saved_errno : EIO;
        return -1;
    }
    uint8_t digest[32];
#ifdef __SWITCH__
    sha256ContextGetHash(&sha, digest);
#else
    host_sha256_final(&sha, digest);
#endif
    sha_to_hex(digest, hex_out);
    return 0;
}

int file_list_write_entry(FILE* list, const char* path) {
    if (!list || !path || !path[0])
        return -1;
    char hash[65];
    if (file_list_sha256(path, hash) == 0)
        return fprintf(list, "%s  %s\n", hash, path) > 0 ? 0 : -1;
    return fprintf(list, "%s\n", path) > 0 ? 0 : -1;
}

FileListStatus file_list_check(const char* path, const char* expected_sha256) {
    if (!expected_sha256 || !expected_sha256[0])
        return access(path, F_OK) == 0 ? FILE_LIST_UNHASHED : FILE_LIST_MISSING;
    char actual[65];
    if (file_list_sha256(path, actual) != 0)
        return errno == ENOENT ? FILE_LIST_MISSING : FILE_LIST_MODIFIED;
    return strcasecmp(actual, expected_sha256) == 0 ? FILE_LIST_MATCH : FILE_LIST_MODIFIED;
}

bool file_list_needs_migration(const char* list_path) {
    FILE* file = fopen(list_path, "rb");
    if (!file)
        return false;
    char line[1200];
    bool needs = false;
    while (fgets(line, sizeof(line), file)) {
        char sha[65];
        const char* path = NULL;
        if (file_list_parse_line(line, sha, &path) && !sha[0]) {
            needs = true;
            break;
        }
    }
    fclose(file);
    return needs;
}

int file_list_migrate(const char* list_path) {
    if (!file_list_needs_migration(list_path))
        return 0;
    FILE* in = fopen(list_path, "rb");
    if (!in)
        return -1;
    char tmp_path[1024];
    const int written = snprintf(tmp_path, sizeof(tmp_path), "%s.mig.tmp", list_path);
    if (written <= 0 || (size_t)written >= sizeof(tmp_path)) {
        fclose(in);
        return -1;
    }
    FILE* out = fopen(tmp_path, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }
    char line[1200];
    bool ok = true;
    while (ok && fgets(line, sizeof(line), in)) {
        char sha[65];
        const char* path = NULL;
        if (!file_list_parse_line(line, sha, &path))
            continue;
        if (sha[0]) {
            if (fprintf(out, "%s  %s\n", sha, path) <= 0)
                ok = false;
            continue;
        }
        char computed[65];
        if (file_list_sha256(path, computed) == 0) {
            if (fprintf(out, "%s  %s\n", computed, path) <= 0)
                ok = false;
        } else if (errno != ENOENT) {
            if (fprintf(out, "%s\n", path) <= 0)
                ok = false;
        }
    }
    if (ferror(in) || fflush(out) != 0)
        ok = false;
    fclose(in);
    if (fclose(out) != 0)
        ok = false;
    if (!ok) {
        remove(tmp_path);
        return -1;
    }
    remove(list_path);
    if (rename(tmp_path, list_path) != 0) {
        remove(tmp_path);
        return -1;
    }
    return 1;
}
