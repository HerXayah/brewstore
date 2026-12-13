// SPDX-License-Identifier: MIT
// Package icons: download, scale, cache and background prefetch.
#include "app.h"

void free_icons(void) {
    for (int i = 0; i < g_icon_count; i++)
        free(g_icons[i].pixels);
    g_icon_count = 0;
}

u32* scale_icon(const u32* pixels, int width, int height) {
    if (!pixels || width <= 0 || height <= 0)
        return NULL;
    u32* scaled = calloc((size_t)CARD_ICON_SIZE * CARD_ICON_SIZE, sizeof(u32));
    if (!scaled)
        return NULL;
    int draw_width;
    int draw_height;
    if (width >= height) {
        draw_width = CARD_ICON_SIZE;
        draw_height = height * CARD_ICON_SIZE / width;
    } else {
        draw_height = CARD_ICON_SIZE;
        draw_width = width * CARD_ICON_SIZE / height;
    }
    if (draw_width < 1)
        draw_width = 1;
    if (draw_height < 1)
        draw_height = 1;
    const int offset_x = (CARD_ICON_SIZE - draw_width) / 2;
    const int offset_y = (CARD_ICON_SIZE - draw_height) / 2;
    for (int row = 0; row < draw_height; row++) {
        const int source_y = row * height / draw_height;
        for (int column = 0; column < draw_width; column++) {
            const int source_x = column * width / draw_width;
            scaled[(offset_y + row) * CARD_ICON_SIZE + offset_x + column] =
                pixels[source_y * width + source_x];
        }
    }
    return scaled;
}

const CachedIcon* cache_icon(const HbPackage* package, u32* pixels,
                                    int width, int height) {
    if (g_icon_count >= (int)(sizeof(g_icons) / sizeof(g_icons[0]))) {
        free(g_icons[0].pixels);
        memmove(&g_icons[0], &g_icons[1], sizeof(g_icons[0]) * (g_icon_count - 1));
        g_icon_count--;
    }
    u32* scaled = scale_icon(pixels, width, height);
    if (scaled) {
        free(pixels);
        pixels = scaled;
        width = CARD_ICON_SIZE;
        height = CARD_ICON_SIZE;
    }
    CachedIcon* slot = &g_icons[g_icon_count++];
    snprintf(slot->name, sizeof(slot->name), "%s", package->name);
    slot->pixels = pixels;
    slot->width = width;
    slot->height = height;
    return slot;
}

bool icon_prefetch_cancelled(void* user) {
    (void)user;
    return g_icon_prefetch.stop;
}

void icon_prefetch_worker(void* user) {
    (void)user;
    for (int i = 0; i < g_manifest.count && !g_icon_prefetch.stop;) {
        const HbPackage* package = &g_manifest.items[i];
        char path[512];
        snprintf(path, sizeof(path), ICON_DIR "/%s.img", package->name);
        if (!package->icon[0] || access(path, F_OK) == 0) {
            i++;
            continue;
        }
        char error[128];
        const int result = http_download_background(package->icon, path, error,
                                                    sizeof(error),
                                                    icon_prefetch_cancelled, NULL);
        if (result == -2) {
            /* A user download needs the network: let it run, then retry. */
            svcSleepThread(250 * 1000 * 1000);
            continue;
        }
        if (result == 0)
            g_icon_prefetch.fetched = true;
        i++;
    }
}

/* True at most twice a second after the prefetch saved a new icon. */
bool icon_prefetch_take_fetched(void) {
    static u64 last;
    const u64 now = armGetSystemTick();
    if (!g_icon_prefetch.fetched || now - last < armGetSystemTickFreq() / 2)
        return false;
    g_icon_prefetch.fetched = false;
    last = now;
    return true;
}

void icon_prefetch_stop(void) {
    if (!g_icon_prefetch.running)
        return;
    app_log("icons: stopping prefetch");
    g_icon_prefetch.stop = true;
    threadWaitForExit(&g_icon_prefetch.thread);
    threadClose(&g_icon_prefetch.thread);
    g_icon_prefetch.running = false;
}

void icon_prefetch_ensure(void) {
    if (g_icon_prefetch.running)
        return;
    if (!g_network_ready || !g_manifest.count)
        return;
    g_icon_prefetch.stop = false;
    if (R_FAILED(threadCreate(&g_icon_prefetch.thread, icon_prefetch_worker, NULL,
                              NULL, 0x40000, 0x2D, -2)))
        return;
    if (R_FAILED(threadStart(&g_icon_prefetch.thread))) {
        threadClose(&g_icon_prefetch.thread);
        return;
    }
    g_icon_prefetch.running = true;
    app_log("icons: prefetch started for %d packages", g_manifest.count);
}

const CachedIcon* icon_for(const HbPackage* package) {
    for (int i = 0; i < g_icon_count; i++) {
        if (strcmp(g_icons[i].name, package->name) == 0)
            return g_icons[i].pixels ? &g_icons[i] : NULL;
    }

    if (!package->icon[0]) {
        cache_icon(package, NULL, 0, 0);
        return NULL;
    }

    char path[512];
    snprintf(path, sizeof(path), ICON_DIR "/%s.img", package->name);
    if (access(path, F_OK) != 0)
        return NULL; /* not downloaded yet; the prefetch thread fetches it */

    u32* pixels = NULL;
    int width = 0;
    int height = 0;
    if (ui_load_image(path, &pixels, &width, &height) != 0) {
        cache_icon(package, NULL, 0, 0);
        return NULL;
    }
    return cache_icon(package, pixels, width, height);
}
