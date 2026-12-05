// SPDX-License-Identifier: MIT
#include "applog.h"
#include "zip.h"

#include <switch.h>

#include <stdarg.h>
#include <stdio.h>
#include <time.h>

#define APP_LOG_DIR "sdmc:/kaihen/logs"
#define APP_LOG_OLD APP_LOG_PATH ".old"
#define APP_LOG_MAX_BYTES (8L * 1024 * 1024)

static Mutex g_lock;
static FILE* g_file;

static void open_file(void) {
    path_mkdirs(APP_LOG_DIR);
    g_file = fopen(APP_LOG_PATH, "a");
}

/* Keeps one previous log so a long session cannot fill the SD card. */
static void rotate_if_full(void) {
    if (ftell(g_file) < APP_LOG_MAX_BYTES)
        return;
    fclose(g_file);
    remove(APP_LOG_OLD);
    rename(APP_LOG_PATH, APP_LOG_OLD);
    open_file();
}

static void write_line(const char* format, va_list args) {
    const time_t now = time(NULL);
    struct tm local;
    char stamp[32] = "?";
    if (localtime_r(&now, &local))
        strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
    const unsigned long long ms = armTicksToNs(armGetSystemTick()) / 1000000ULL;
    fprintf(g_file, "%s +%llums [%08x] ", stamp, ms, (unsigned)threadGetCurHandle());
    vfprintf(g_file, format, args);
    fputc('\n', g_file);
    /* Flushed per line so the log survives a freeze or crash. */
    fflush(g_file);
    rotate_if_full();
}

void app_log_enable(bool enabled) {
    mutexLock(&g_lock);
    if (enabled && !g_file) {
        open_file();
    } else if (!enabled && g_file) {
        fclose(g_file);
        g_file = NULL;
    }
    mutexUnlock(&g_lock);
}

bool app_log_enabled(void) {
    return g_file != NULL;
}

void app_log(const char* format, ...) {
    if (!g_file)
        return;
    mutexLock(&g_lock);
    if (g_file) {
        va_list args;
        va_start(args, format);
        write_line(format, args);
        va_end(args);
    }
    mutexUnlock(&g_lock);
}
