// SPDX-License-Identifier: MIT
#pragma once

#include <stddef.h>

enum {
    BUTTON_THEME_LIGHT_BLUE = 0,
    BUTTON_THEME_LESBIAN,
    BUTTON_THEME_TRANS,
    BUTTON_THEME_AROMANTIC,
    BUTTON_THEME_GAY,
    BUTTON_THEME_BISEXUAL,
    BUTTON_THEME_PANSEXUAL,
    BUTTON_THEME_NONBINARY,
    BUTTON_THEME_ASEXUAL,
    /* settings.json stores the number: new themes go last, and the order
     * they are offered in is button_theme_order in main.c. */
    BUTTON_THEME_PALESTINE,
    BUTTON_THEME_COUNT
};

#define DEFAULT_BUTTON_THEME BUTTON_THEME_PALESTINE

typedef struct {
    char default_install_path[256];
    char download_proxy[256];
    int button_theme;
    int list_view;
    bool animations;
    /// Allow (potentially) dangerous actions: install despite a SHA-256
    /// mismatch, and remove a library package that installed apps still need.
    bool dangerous;
    /// Do not warn before installing kaiHEN or okaiHEN onto the SD card.
    bool mute_kaihen_warning;
    /// Logging mode: write everything brewstore does to the kaihen log folder.
    bool logging;
} AppSettings;

/// Loads settings.json, creating the default file when absent.
int settings_load(const char* path, AppSettings* settings, char* err, size_t err_size);
int settings_save(const char* path, const AppSettings* settings, char* err, size_t err_size);
int settings_valid_path(const char* path);
int settings_valid_proxy(const char* proxy);
