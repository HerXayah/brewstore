// SPDX-License-Identifier: MIT
// Logging mode: when on, brewstore writes what it does to
// sdmc:/kaihen/logs/brewstore.log. When off, app_log does nothing.
#pragma once

#include <stdbool.h>

#define APP_LOG_PATH "sdmc:/kaihen/logs/brewstore.log"

/// Opens (appending) or closes the log file.
void app_log_enable(bool enabled);
bool app_log_enabled(void);

/// Writes one timestamped line. Safe to call from any thread.
void app_log(const char* format, ...) __attribute__((format(printf, 1, 2)));
