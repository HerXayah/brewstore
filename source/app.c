// SPDX-License-Identifier: MIT
// brewstore's shared app state (declared in app.h).
#include "app.h"

const char* const kProgressAssets[PROGRESS_ASSET_COUNT] = {
    "lisa-imai.gif",
    "lisa-imai-imai-lisa.gif",
    "lisa-imai-bang-dream.gif",
    "lisa-imai-bandori.gif",
    "lisa-imai-bang-dream-2.gif",
    "lisa-imai-yukina-minato.gif",
};


HbPackageList g_manifest;

RepoList g_repos;

int g_selected;

int g_filter;

int g_category;

HbPackage** g_visible;

int g_visible_count;

int g_visible_capacity;

bool g_visible_dirty = true;

char (*g_marked)[64];

int g_marked_count;

int g_marked_capacity;

int g_sort;

bool g_sort_reverse;

bool g_context_menu;

int g_context_selected;

PadState* g_pad;

bool g_return_to_repos;

bool g_batch_active;

bool g_batch_stop;

int g_batch_index;

int g_batch_total;

int g_batch_completed;

int g_scroll_page;

bool g_list_view;

bool g_repo_manager;

bool g_versions_screen;

int g_version_selected;

int g_version_scroll;

int g_version_count;

ReleaseChoice g_version_choices[RELEASE_CHOICES_MAX];

HbPackage* g_version_package;

bool g_settings_screen;

int g_setting_row;

char g_search[96];

int g_confirm_action;

int g_confirm_index;

bool g_confirm_yes;

AppSettings g_settings;

FILE* g_catalog_log;

bool g_quit;

bool g_ignore_b;

int g_repo_selected;

int g_repo_scroll;

bool g_network_ready;

bool g_hbmenu_present;

bool g_hbmenu_fork;

char g_hbmenu_version[32];

bool g_hen_present;

bool g_hen_okaihen;

char g_status[256];

char g_manifest_error[256];

bool g_cache_corrupt;

UiGif g_progress_gif;

bool g_progress_gif_loaded;

int g_progress_gif_frame;

u64 g_progress_gif_next_tick;

CachedIcon g_icons[24];

int g_icon_count;

Ui* g_ui;

u64 g_previous_keys[4];


InstalledState* g_installed;

int g_installed_capacity;


IconPrefetch g_icon_prefetch;


const ButtonTheme kButtonThemes[BUTTON_THEME_COUNT] = {
    {"Light blue", 1, {RGBA8(74, 144, 184, 255)}},
    {"Lesbian", 5, {RGBA8(213, 45, 0, 255), RGBA8(239, 118, 39, 255),
                    RGBA8(255, 154, 86, 255), RGBA8(209, 98, 164, 255),
                    RGBA8(181, 86, 144, 255)}},
    {"Trans", 5, {RGBA8(91, 206, 250, 255), RGBA8(245, 169, 184, 255),
                  RGBA8(255, 255, 255, 255), RGBA8(245, 169, 184, 255),
                  RGBA8(91, 206, 250, 255)}},
    {"Aromantic", 5, {RGBA8(61, 165, 66, 255), RGBA8(167, 211, 121, 255),
                      RGBA8(255, 255, 255, 255), RGBA8(169, 169, 169, 255),
                      RGBA8(0, 0, 0, 255)}},
    {"Gay", 6, {RGBA8(228, 3, 3, 255), RGBA8(255, 140, 0, 255),
                RGBA8(255, 237, 0, 255), RGBA8(0, 128, 38, 255),
                RGBA8(0, 77, 255, 255), RGBA8(117, 7, 135, 255)}},
    {"Bisexual", 3, {RGBA8(214, 2, 112, 255), RGBA8(155, 79, 150, 255),
                     RGBA8(0, 56, 168, 255)}},
    {"Pansexual", 3, {RGBA8(255, 33, 140, 255), RGBA8(255, 216, 0, 255),
                      RGBA8(33, 177, 255, 255)}},
    {"Nonbinary", 4, {RGBA8(255, 244, 48, 255), RGBA8(255, 255, 255, 255),
                      RGBA8(156, 89, 209, 255), RGBA8(0, 0, 0, 255)}},
    {"Asexual", 4, {RGBA8(0, 0, 0, 255), RGBA8(163, 163, 163, 255),
                    RGBA8(255, 255, 255, 255), RGBA8(128, 0, 128, 255)}},
    {"Palestine", 3, {RGBA8(0, 0, 0, 255), RGBA8(255, 255, 255, 255),
                      RGBA8(0, 122, 61, 255)},
     RGBA8(206, 17, 38, 255)},
};


/* The order Settings offers the themes in. */
const int button_theme_order[BUTTON_THEME_COUNT] = {
    BUTTON_THEME_PALESTINE, BUTTON_THEME_TRANS, BUTTON_THEME_LIGHT_BLUE,
    BUTTON_THEME_LESBIAN, BUTTON_THEME_AROMANTIC, BUTTON_THEME_GAY,
    BUTTON_THEME_BISEXUAL, BUTTON_THEME_PANSEXUAL, BUTTON_THEME_NONBINARY,
    BUTTON_THEME_ASEXUAL,
};

InstallViewState g_install_view;


const InstallEnv g_install_env = {
    .installed_dir = INSTALLED_DIR, .progress = install_env_progress, .user = NULL,
    .run = run_with_progress,
};

const InstallEnv g_uninstall_env = {
    .installed_dir = INSTALLED_DIR, .progress = install_env_progress, .user = (void*)1,
    .run = run_with_progress,
};


int g_dependency_depth;


/* Packages whose install is under way (a package and the dependencies it is
 * installing first). A dependency cycle closes on one of them: it is being
 * installed already, so it is not installed again. */
const HbPackage* g_installing[DEPENDENCY_DEPTH_MAX + 1];

int g_installing_count;


LibraryUser g_users[USERS_MAX];

int g_user_count;

int g_user_scroll;

bool g_users_screen;

const HbPackage* g_users_library;

RemovePromptState g_remove_prompt;

InstallPromptState g_install_prompt;
