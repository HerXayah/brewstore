// SPDX-License-Identifier: MIT
// The shop list: filter, category, search, sort, selection and marks.
#include "app.h"

int view_page_size(void) {
    return g_list_view ? LIST_VISIBLE_COUNT : VISIBLE_COUNT;
}

bool package_matches_search(const HbPackage* package) {
    if (!g_search[0])
        return true;
    return strcasestr(package->name, g_search) || strcasestr(package->title, g_search);
}

int ensure_visible_capacity(int needed) {
    if (needed <= g_visible_capacity)
        return 0;
    HbPackage** items = realloc(g_visible, sizeof(*items) * (size_t)needed);
    if (!items)
        return -1;
    g_visible = items;
    g_visible_capacity = needed;
    return 0;
}

int ensure_installed_capacity(int needed) {
    if (needed <= g_installed_capacity)
        return 0;
    InstalledState* items = realloc(g_installed, sizeof(*items) * (size_t)needed);
    if (!items)
        return -1;
    memset(items + g_installed_capacity, 0,
           sizeof(*items) * (size_t)(needed - g_installed_capacity));
    g_installed = items;
    g_installed_capacity = needed;
    return 0;
}

int ensure_marked_capacity(int needed) {
    if (needed <= g_marked_capacity)
        return 0;
    char (*items)[64] = realloc(g_marked, sizeof(*items) * (size_t)needed);
    if (!items)
        return -1;
    g_marked = items;
    g_marked_capacity = needed;
    return 0;
}

void rebuild_visible(void) {
    if (!g_visible_dirty)
        return;
    g_visible_count = 0;
    if (ensure_visible_capacity(g_manifest.count) != 0) {
        g_visible_dirty = false;
        return;
    }
    for (int i = 0; i < g_manifest.count; i++) {
        const InstalledState* state = package_state(&g_manifest.items[i]);
        bool match = true;
        switch (g_filter) {
            case FILTER_UPDATES: match = state->update; break;
            case FILTER_INSTALLED: match = state->installed; break;
            case FILTER_NOT_INSTALLED: match = !state->installed; break;
            default: break;
        }
        if (match && g_category != HBPKG_CAT_ALL && g_manifest.items[i].category != g_category)
            match = false;
        if (match && package_matches_search(&g_manifest.items[i]))
            g_visible[g_visible_count++] = &g_manifest.items[i];
    }
    qsort(g_visible, (size_t)g_visible_count, sizeof(g_visible[0]), compare_packages);
    g_visible_dirty = false;
}

const char* filter_name(void) {
    switch (g_filter) {
        case FILTER_UPDATES: return "Updates";
        case FILTER_INSTALLED: return "Installed";
        case FILTER_NOT_INSTALLED: return "Not installed";
        default: return "All";
    }
}

const char* category_name(void) {
    switch (g_category) {
        case HBPKG_CAT_UTI: return "Utilities";
        case HBPKG_CAT_APP: return "Applications";
        case HBPKG_CAT_GAME: return "Games";
        case HBPKG_CAT_SYS: return "System";
        default: return "All";
    }
}

bool is_marked(const HbPackage* package) {
    for (int i = 0; i < g_marked_count; i++) {
        if (strcmp(g_marked[i], package->name) == 0)
            return true;
    }
    return false;
}

void toggle_mark(const HbPackage* package) {
    for (int i = 0; i < g_marked_count; i++) {
        if (strcmp(g_marked[i], package->name) == 0) {
            memmove(&g_marked[i], &g_marked[i + 1],
                    sizeof(g_marked[0]) * (size_t)(g_marked_count - i - 1));
            g_marked_count--;
            return;
        }
    }
    if (ensure_marked_capacity(g_marked_count + 1) == 0)
        snprintf(g_marked[g_marked_count++], sizeof(g_marked[0]), "%s", package->name);
}

void clear_marks(void) {
    g_marked_count = 0;
}

int visible_count(void) {
    rebuild_visible();
    return g_visible_count;
}

unsigned long long package_timestamp(const HbPackage* package, bool installed) {
    if (!installed) {
        const unsigned long long published = package_published_timestamp(package);
        if (published)
            return published;
    }
    const InstalledState* state = package_state(package);
    if (state && state->times_known)
        return installed ? state->installed_at : state->updated_at;
    char version[64];
    char hash[65];
    char file[512];
    unsigned long long installed_at = 0;
    unsigned long long updated_at = 0;
    if (!read_state(package, version, sizeof(version), hash, sizeof(hash),
                    file, sizeof(file), &installed_at, &updated_at))
        return 0;
    return installed ? installed_at : updated_at;
}

int compare_packages(const void* left, const void* right) {
    const HbPackage* a = *(const HbPackage* const*)left;
    const HbPackage* b = *(const HbPackage* const*)right;
    int result = 0;
    if (g_sort == SORT_NAME) {
        result = strcasecmp(a->title, b->title);
    } else if (g_sort == SORT_AUTHOR) {
        result = strcasecmp(a->author, b->author);
    } else {
        const unsigned long long a_time = package_timestamp(a, false);
        const unsigned long long b_time = package_timestamp(b, false);
        if (a_time != b_time)
            result = a_time > b_time ? 1 : -1;
    }
    if (result == 0)
        result = strcasecmp(a->title, b->title);
    return g_sort_reverse ? -result : result;
}

HbPackage* visible_package(int index) {
    rebuild_visible();
    return index >= 0 && index < g_visible_count ? g_visible[index] : NULL;
}

const char* sort_name(void) {
    if (g_sort == SORT_NAME)
        return g_sort_reverse ? "Name Z-A" : "Name A-Z";
    if (g_sort == SORT_AUTHOR)
        return g_sort_reverse ? "Author Z-A" : "Author A-Z";
    return g_sort_reverse ? "Updated newest" : "Updated oldest";
}

void clamp_selection(void) {
    const int count = visible_count();
    if (g_selected >= count)
        g_selected = count ? count - 1 : 0;
    if (g_selected < 0)
        g_selected = 0;
    g_scroll_page = count ? g_selected / view_page_size() : 0;
}

void move_selection(int delta) {
    const int count = visible_count();
    if (!count)
        return;
    int next = g_selected + delta;
    if (next < 0)
        next = 0;
    if (next >= count)
        next = count - 1;
    g_selected = next;
    g_scroll_page = g_selected / view_page_size();
}
