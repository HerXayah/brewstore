// SPDX-License-Identifier: MIT
// brewstore's shared app state: the globals, types and functions the
// screen and flow files in this folder use from each other.
#pragma once

#include <switch.h>
#include <switch/arm/counter.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#include "archive.h"
#include "catalog.h"
#include "file_list.h"
#include "github.h"
#include "applog.h"
#include "hen_reload.h"
#include "http.h"
#include "kaihen_libs.h"
#include "manifest.h"
#include "install.h"
#include "nro.h"
#include "paths.h"
#include "test_repo.h"
#include "migrate.h"
#include "install_record.h"
#include "depends.h"
#include "release.h"
#include "readme.h"
#include "repos.h"
#include "settings.h"
#include "shortcuts.h"
#include "ui.h"
#include "version.h"
#include "zip.h"

#define PROGRESS_ASSET_COUNT 6
#define VISIBLE_COLUMNS 3
#define VISIBLE_ROWS 2
#define VISIBLE_COUNT (VISIBLE_COLUMNS * VISIBLE_ROWS)
#define LIST_VISIBLE_COUNT 8
#define REPO_VISIBLE_ROWS 10
#define VERSION_VISIBLE_ROWS 8

#define COLOR_BACKGROUND RGBA8(12, 14, 18, 255)
#define COLOR_PANEL RGBA8(21, 24, 31, 255)
#define COLOR_CARD RGBA8(28, 32, 41, 255)
#define COLOR_CARD_HOVER RGBA8(37, 43, 55, 255)
#define COLOR_ACCENT RGBA8(95, 170, 255, 255)
#define COLOR_ACCENT_DIM RGBA8(46, 86, 132, 255)
#define COLOR_TEXT RGBA8(234, 238, 245, 255)
#define COLOR_MUTED RGBA8(143, 152, 166, 255)
#define COLOR_GREEN RGBA8(128, 201, 153, 255)
#define COLOR_RED RGBA8(230, 120, 120, 255)
#define CARD_ICON_SIZE 96

#define SETTING_ROW_LAST 6

/* Shared libraries in sdmc:/kaihen/lib are kaiHEN's (system.json) or come
 * from library packages, which list them in "provides". For every installed
 * package, its record lists the libraries it takes from there and the
 * packages its schema depends on; a package installed only because another
 * needed it is marked automatic and removed with the last package that uses
 * it. */
#define DEPENDENCY_DEPTH_MAX 4

/* The installed packages other than `package` whose record uses it: one of
 * its libraries (lib=) or its APPID (dep=). */
#define USER_NAMES_SHOWN 3

/* "Used by apps": the installed packages that use a library package's files. */
#define USERS_MAX 64
#define USERS_VISIBLE_ROWS 8


typedef struct {
    char name[64];
    u32* pixels;
    int width;
    int height;
} CachedIcon;
enum { FILTER_ALL = 0, FILTER_UPDATES, FILTER_INSTALLED, FILTER_NOT_INSTALLED };
enum { SORT_NAME = 0, SORT_AUTHOR, SORT_UPDATED };
enum {
    CONFIRM_NONE = 0,
    CONFIRM_DISABLE_REPO,
    CONFIRM_ENABLE_REPO,
    CONFIRM_REMOVE_TEST,
    CONFIRM_DELETE_LOG
};

typedef struct {
    bool checked;
    bool installed;
    bool update;
    bool times_known;
    unsigned long long installed_at;
    unsigned long long updated_at;
} InstalledState;

/* Icons are downloaded only by this thread, never by the UI thread, so a slow
 * or stalled icon server cannot freeze the shop. */
typedef struct {
    Thread thread;
    bool running;
    volatile bool stop;
    volatile bool fetched; /* a new icon is on disk; the shop should redraw */
} IconPrefetch;

typedef struct {
    const char* name;
    int count;
    u32 colors[6];
    u32 hoist; /* a triangle over the stripes at the left edge, or 0 */
} ButtonTheme;

typedef struct {
    Thread thread;
    volatile bool running;
    volatile bool cancel;
    volatile int result;
    volatile unsigned long long received;
    volatile unsigned long long total;
    unsigned long long expected_total;
    unsigned long long size_limit;
    volatile bool size_exceeded;
    const char* title;
    char url[1024];
    char cache[512];
    char hash[65];
    char error[256];
} DownloadJob;

/* What the install / uninstall progress screen shows. Background work updates
 * it with progress_view_set; only the main thread draws it. */
typedef struct {
    Mutex lock;
    bool uninstall;   /* "Uninstalling", and not part of a batch install */
    char title[256];
    char step[320];
    int percent;
    volatile bool changed;
} InstallViewState;

/* Runs slow install work (network lookups, extraction, copying) on a worker
 * thread while this thread keeps the install screen and its GIF animated.
 * The work must not draw; it reports through install_progress_set. */
typedef struct {
    void (*work)(void* user);
    void* user;
    volatile bool done;
} BlockingJob;

/* Looks up the latest release asset on a worker thread. */
typedef struct {
    const HbPackage* package;
    char* url;
    size_t url_size;
    char* asset_name;
    size_t asset_name_size;
    unsigned long long* asset_size;
    char* error;
    size_t error_size;
    int result;
} ReleaseLookupJob;

typedef struct {
    const HbPackage* package;
    int count;
    char names[USER_NAMES_SHOWN][64];
} UserSearch;

typedef struct {
    char title[96];
    char libraries[256];
} LibraryUser;

/* A package downloaded and verified, ready to install. */
typedef struct {
    const HbPackage* package;
    char cache[512];
    char hash[65];
    char asset_name[128];
    char error[256];
    /// Titles of the dependencies installed for it, for the status line.
    char dependencies_added[192];
    bool ok;
} PreparedPackage;

/* Why a package cannot just be removed. */
enum { REMOVE_FREE, REMOVE_KAIHEN, REMOVE_NEEDED };

/* The popup a removal opens when it cannot just go ahead: the package is part
 * of kaiHEN, or installed apps still use it. With dangerous actions allowed
 * it offers to remove a needed package anyway. */
typedef struct {
    bool open;
    bool can_force;
    bool second;              /* "Remove anyway" is selected */
    const HbPackage* package; /* NULL: the batch summary */
    char title[64];
    char text[600];
    char users[256];
} RemovePromptState;

/* Installing kaiHEN or okaiHEN replaces kaiHEN's own files on the SD card, so
 * warn first: OK installs, "Don't remind me" installs and saves that choice, B
 * cancels. Library packages are system packages too but only add libraries, so
 * they install without it. */
typedef struct {
    bool open;
    bool second;            /* the second button is selected */
    HbPackage* current;     /* shop / context menu install */
    HbPackage chosen;       /* Versions screen install: the package at that release */
    ReleaseChoice choice;
    bool has_choice;
} InstallPromptState;

extern const char* const kProgressAssets[PROGRESS_ASSET_COUNT];
extern const u8 lisa_imai_gif[];
extern const u32 lisa_imai_gif_size;
extern HbPackageList g_manifest;
extern RepoList g_repos;
extern int g_selected;
extern int g_filter;
extern int g_category;
extern HbPackage** g_visible;
extern int g_visible_count;
extern int g_visible_capacity;
extern bool g_visible_dirty;
extern char (*g_marked)[64];
extern int g_marked_count;
extern int g_marked_capacity;
extern int g_sort;
extern bool g_sort_reverse;
extern bool g_context_menu;
extern int g_context_selected;
extern PadState* g_pad;
extern bool g_return_to_repos;
extern bool g_batch_active;
extern bool g_batch_stop;
extern int g_batch_index;
extern int g_batch_total;
extern int g_batch_completed;
extern int g_scroll_page;
extern bool g_list_view;
extern bool g_repo_manager;
extern bool g_versions_screen;
extern int g_version_selected;
extern int g_version_scroll;
extern int g_version_count;
extern ReleaseChoice g_version_choices[RELEASE_CHOICES_MAX];
extern HbPackage* g_version_package;
extern bool g_settings_screen;
extern int g_setting_row;
extern char g_search[96];
extern int g_confirm_action;
extern int g_confirm_index;
extern bool g_confirm_yes;
extern AppSettings g_settings;
extern FILE* g_catalog_log;
extern bool g_quit;
extern bool g_ignore_b;
extern int g_repo_selected;
extern int g_repo_scroll;
extern bool g_network_ready;
extern bool g_hbmenu_present;
extern bool g_hbmenu_fork;
extern char g_hbmenu_version[32];
extern bool g_hen_present;
extern bool g_hen_okaihen;
extern char g_status[256];
extern char g_manifest_error[256];
extern bool g_cache_corrupt;
extern UiGif g_progress_gif;
extern bool g_progress_gif_loaded;
extern int g_progress_gif_frame;
extern u64 g_progress_gif_next_tick;
extern CachedIcon g_icons[24];
extern int g_icon_count;
extern Ui* g_ui;
extern u64 g_previous_keys[4];
extern InstalledState* g_installed;
extern int g_installed_capacity;
extern IconPrefetch g_icon_prefetch;
extern const ButtonTheme kButtonThemes[BUTTON_THEME_COUNT];
extern const int button_theme_order[BUTTON_THEME_COUNT];
extern InstallViewState g_install_view;
extern const InstallEnv g_install_env;
extern const InstallEnv g_uninstall_env;
extern int g_dependency_depth;
extern const HbPackage* g_installing[DEPENDENCY_DEPTH_MAX + 1];
extern int g_installing_count;
extern LibraryUser g_users[USERS_MAX];
extern int g_user_count;
extern int g_user_scroll;
extern bool g_users_screen;
extern const HbPackage* g_users_library;
extern RemovePromptState g_remove_prompt;
extern InstallPromptState g_install_prompt;

int view_page_size(void);
void set_status(const char* format, ...);
void catalog_log(const char* format, ...) __attribute__((format(printf, 1, 2)));
bool read_state(const HbPackage* package, char* version, size_t version_size,
                       char* hash, size_t hash_size, char* installed_file,
                       size_t installed_file_size, unsigned long long* installed_at,
                       unsigned long long* updated_at);
void write_state(const HbPackage* package, const char* hash,
                        const char* installed_file, unsigned long long installed_at,
                        unsigned long long updated_at);
void set_automatic(const HbPackage* package, bool automatic);
bool is_automatic(const HbPackage* package);
const char* install_root(void);
bool directory_nonempty(const char* path);
bool file_list_has_existing(const HbPackage* package);
bool is_installed(const HbPackage* package);
void format_installed_time(unsigned long long timestamp, char* out, size_t out_size);
void invalidate_visible(void);
void invalidate_states(void);
unsigned long long package_published_timestamp(const HbPackage* package);
const InstalledState* package_state(const HbPackage* package);
bool package_matches_search(const HbPackage* package);
int ensure_visible_capacity(int needed);
int ensure_installed_capacity(int needed);
int ensure_marked_capacity(int needed);
void rebuild_visible(void);
const char* filter_name(void);
const char* category_name(void);
bool is_marked(const HbPackage* package);
void toggle_mark(const HbPackage* package);
void clear_marks(void);
int visible_count(void);
unsigned long long package_timestamp(const HbPackage* package, bool installed);
int compare_packages(const void* left, const void* right);
HbPackage* visible_package(int index);
const char* sort_name(void);
void clamp_selection(void);
void free_icons(void);
u32* scale_icon(const u32* pixels, int width, int height);
const CachedIcon* cache_icon(const HbPackage* package, u32* pixels,
                                    int width, int height);
bool icon_prefetch_cancelled(void* user);
void icon_prefetch_worker(void* user);
bool icon_prefetch_take_fetched(void);
void icon_prefetch_stop(void);
void icon_prefetch_ensure(void);
const CachedIcon* icon_for(const HbPackage* package);
const char* display_version(const HbPackage* package);
void draw_loading(Ui* ui, const char* message);
void draw_card(Ui* ui, const HbPackage* package, int x, int y, bool selected,
                      bool marked);
void draw_scrollbar(Ui* ui, int first, int visible, int total);
void draw_list_row(Ui* ui, const HbPackage* package, int x, int y, int width,
                          bool selected, bool marked);
const ButtonTheme* current_button_theme(void);
void fill_button_theme(Ui* ui, const ButtonTheme* style, int x, int y,
                              int width, int height);
const char* button_theme_name(int theme);
void draw_primary_button(Ui* ui, int x, int y, int width, int height,
                               const char* label);
bool readme_for(HbPackage* package);
void draw_shop(Ui* ui);
void draw_shop_content(Ui* ui);
int test_repo_present(void);
int repo_entry_count(void);
void format_file_time(const char* path, char* out, size_t out_size);
void draw_repo_manager(Ui* ui);
void draw_confirm(Ui* ui);
void request_repo_action(void);
void request_log_delete(void);
void perform_confirm(void);
void format_age(unsigned long long published, char* out, size_t out_size);
int first_stable_version(void);
void draw_versions(Ui* ui);
void log_settings(void);
void draw_settings(Ui* ui);
void cycle_button_theme(int delta);
void clear_catalog_cache(void);
void toggle_animations(void);
void toggle_logging(void);
void toggle_dangerous(void);
void edit_default_path(void);
void edit_proxy(void);
void draw_theme_bar(Ui* ui, int x, int y, int width, int height);
bool progress_gif_active(void);
bool progress_gif_due(void);
void draw_progress_gif(Ui* ui);
int load_gif_file(const char* path, UiGif* gif);
void progress_gif_begin(void);
void draw_download_progress(Ui* ui, const char* title,
                                   unsigned long long received,
                                   unsigned long long total);
void download_progress_callback(unsigned long long received,
                                       unsigned long long total, void* user);
bool has_free_space(unsigned long long bytes);
bool download_cancel_callback(void* user);
void download_worker(void* user);
int run_download(DownloadJob* job, PadState* pad);
bool is_plain_github_repo(const char* url);
void progress_view_set(bool uninstall, const char* title, const char* step,
                              int percent);
void install_progress_set(const char* title, const char* step, int percent);
void install_progress_render(Ui* ui);
void draw_install_progress(Ui* ui, const char* title, const char* step,
                                  int percent);
void blocking_worker(void* user);
void run_with_progress(void (*work)(void* user), void* user);
void install_env_progress(const HbPackage* package, const char* step, int percent,
                                 void* user);
void release_lookup_work(void* user);
int release_lookup_with_progress(const HbPackage* package, char* url, size_t url_size,
                                        char* asset_name, size_t asset_name_size,
                                        unsigned long long* asset_size,
                                        char* error, size_t error_size);
void update_shortcut(const HbPackage* package, const char* installed_file);
void installed_record(const char* name, const char* suffix, char* out, size_t out_size);
int collect_installed_plugins(const HbPackage* package,
                                     char names[][32], int count, int max);
const HbPackage* library_provider(const char* soname);
const char* package_title(const char* name);
bool record_owner_gone(const char* name);
void append_title(char* list, size_t list_size, const char* title);
bool find_user(const char* name, const InstallRecord* record, void* user);
int package_users(const HbPackage* package, char* users, size_t users_size);
bool library_present(const char* soname);
int record_library_needs(const HbPackage* package, const char* nro,
                                char needs[][64], int max);
void resolve_libraries(const HbPackage* package, const char* nro,
                              char* added, size_t added_size,
                              char* problem, size_t problem_size);
void record_depends(const HbPackage* package);
bool dependency_needs_install(const HbPackage* package, void* user);
bool install_dependencies_first(const HbPackage* package, char* added,
                                       size_t added_size, char* problem, size_t problem_size);
void resolve_requirements(const HbPackage* package, const char* nro,
                                 const char* dependencies_added);
void reload_system_libraries(const HbPackage* package);
void collect_library_users(const HbPackage* library);
void draw_users(Ui* ui);
void install_redraw(void);
bool prepare_package(PreparedPackage* prepared, const HbPackage* package,
                            const ReleaseChoice* choice, int index, PadState* pad);
bool install_prepared(const PreparedPackage* prepared);
void install_package_steps(const HbPackage* package, PadState* pad,
                                  const ReleaseChoice* choice);
void install_package(const HbPackage* package, PadState* pad,
                            const ReleaseChoice* choice);
bool batch_dependencies_first(PreparedPackage* prepared);
bool uninstall_package(const HbPackage* package, int* kept_modified_out);
void remove_unused_libraries(char* removed, size_t removed_size);
int removal_blocker(const HbPackage* package, char* users, size_t users_size);
void remove_now(const HbPackage* package, bool forced, const char* users);
void draw_remove_prompt(Ui* ui);
void open_remove_prompt(void);
void remove_package(const HbPackage* package);
void close_remove_prompt(bool confirm);
bool replaces_kaihen(const HbPackage* package);
bool install_needs_warning(void);
void draw_prompt_panel(Ui* ui, const char* title, const char* text,
                              const char* first, const char* second, bool second_selected,
                              const char* footer);
void draw_install_prompt(Ui* ui);
void run_pending_install(void);
void request_install(HbPackage* current, const HbPackage* chosen,
                            const ReleaseChoice* choice);
void answer_install_prompt(void);
void cancel_install_prompt(void);
void install_selected_or_current(HbPackage* current, PadState* pad);
void remove_selected_or_current(HbPackage* current);
int context_first_option(void);
int context_option_count(void);
void draw_context(Ui* ui);
void context_action(void);
bool append_package(HbPackage package);
void repo_cache_path(const char* url, char* out, size_t out_size);
int validate_cache_file(const char* path, char* err, size_t err_size);
int fill_cache(const char* url, const char* cache, bool fetch,
                      char* err, size_t err_size);
void load_catalog_file(const char* path, int* failures, char* err, size_t err_size);
void load_test_repo(int* failures, char* err, size_t err_size);
void detect_hen(void);
void detect_hbmenu(void);
void warn_hidden_apps(void);
bool catalogs_stale(void);
void stamp_catalogs(void);
void refresh_catalogs(bool fetch);
bool prompt_text(const char* header, const char* guide, const char* initial,
                        char* out, size_t out_size);
void edit_search(void);
bool prompt_repository(char* out, size_t out_size);
bool prompt_git_repo(char* out, size_t out_size);
void redraw_after_prompt(void);
void add_test_repo(void);
void add_repository(void);
bool keyboard_edge(const HidKeyboardState* state, HidKeyboardKey key);
void move_selection(int delta);
void draw_file_list_migration(void* ui);
const char* screen_name(void);
