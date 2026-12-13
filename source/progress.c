// SPDX-License-Identifier: MIT
// Progress screens: downloads, installs and removals, with the worker thread and GIF.
#include "app.h"

bool progress_gif_active(void) {
    return g_settings.animations && g_progress_gif_loaded &&
           g_progress_gif.frame_count > 0;
}

/* True when the GIF's next frame is due, so progress screens redraw at the
 * GIF's own frame rate rather than only when their progress changes. */
bool progress_gif_due(void) {
    return progress_gif_active() && g_progress_gif_next_tick &&
           svcGetSystemTick() >= g_progress_gif_next_tick;
}

void draw_progress_gif(Ui* ui) {
    if (!ui || !progress_gif_active())
        return;
    const u64 frequency = armGetSystemTickFreq();
    const u64 now = svcGetSystemTick();
    if (!g_progress_gif_next_tick || now > g_progress_gif_next_tick + frequency) {
        /* First frame, or the screen was not drawn for a while: restart the
         * timing instead of skipping through the missed frames. */
        g_progress_gif_next_tick = now;
    }
    /* Advance by elapsed time, so a late redraw does not slow the GIF down. */
    while (now >= g_progress_gif_next_tick) {
        g_progress_gif_frame = (g_progress_gif_frame + 1) % g_progress_gif.frame_count;
        int delay = g_progress_gif.delays[g_progress_gif_frame];
        if (delay < 20)
            delay = 100;
        if (delay > 1000)
            delay = 1000;
        g_progress_gif_next_tick += (u64)delay * frequency / 1000;
    }
    const int width = 480;
    const int height = 270;
    const u32* frame = g_progress_gif.pixels +
                       (size_t)g_progress_gif_frame *
                           (size_t)g_progress_gif.width *
                           (size_t)g_progress_gif.height;
    ui_image(ui, (UI_WIDTH - width) / 2, 400, width, height, frame,
             g_progress_gif.width, g_progress_gif.height);
}

int load_gif_file(const char* path, UiGif* gif) {
    struct stat status;
    if (stat(path, &status) != 0 || status.st_size <= 0 ||
        status.st_size > 16 * 1024 * 1024)
        return -1;
    FILE* file = fopen(path, "rb");
    if (!file)
        return -1;
    unsigned char* data = malloc((size_t)status.st_size);
    const size_t read = data ? fread(data, 1, (size_t)status.st_size, file) : 0;
    fclose(file);
    const int result = data && read == (size_t)status.st_size
                           ? ui_gif_load_memory(data, read, gif)
                           : -1;
    free(data);
    return result;
}

void progress_gif_begin(void) {
    ui_gif_free(&g_progress_gif);
    g_progress_gif_loaded = false;
    g_progress_gif_frame = 0;
    g_progress_gif_next_tick = 0;
    if (!g_settings.animations)
        return;
    static bool seeded;
    if (!seeded) {
        srand((unsigned)time(NULL));
        seeded = true;
    }
    const int index = rand() % PROGRESS_ASSET_COUNT;
    const char* name = kProgressAssets[index];
    char cache[512];
    snprintf(cache, sizeof(cache), "%s/%s", ASSET_CACHE_DIR, name);
    if (load_gif_file(cache, &g_progress_gif) == 0) {
        g_progress_gif_loaded = true;
        return;
    }
    remove(cache);
    if (g_network_ready) {
        char url[768];
        char temporary[520];
        char hash[65];
        char error[128];
        snprintf(url, sizeof(url), "%s%s", ASSET_URL_BASE, name);
        snprintf(temporary, sizeof(temporary), "%s.new", cache);
        path_mkdirs(ASSET_CACHE_DIR);
        UiGif downloaded = {0};
        if (http_download(url, temporary, hash, error, sizeof(error)) == 0 &&
            load_gif_file(temporary, &downloaded) == 0) {
            remove(cache);
            if (rename(temporary, cache) == 0) {
                g_progress_gif = downloaded;
                g_progress_gif_loaded = true;
                return;
            }
            ui_gif_free(&downloaded);
        }
        remove(temporary);
    }
    if (ui_gif_load_memory(lisa_imai_gif, lisa_imai_gif_size, &g_progress_gif) == 0)
        g_progress_gif_loaded = true;
}

void draw_download_progress(Ui* ui, const char* title,
                                   unsigned long long received,
                                   unsigned long long total) {
    if (!ui)
        return;
    ui_begin(ui);
    ui_clear(ui, COLOR_BACKGROUND);
    ui_text(ui, 28, 96, "Downloading", 26, COLOR_TEXT);
    if (g_batch_active) {
        char batch[32];
        snprintf(batch, sizeof(batch), "%d / %d", g_batch_index, g_batch_total);
        const int width = ui_text_width(ui, batch, 15);
        ui_text(ui, UI_WIDTH - 28 - width, 104, batch, 15, COLOR_ACCENT);
    }
    ui_text_truncated(ui, 28, 136, title, 17, COLOR_MUTED, UI_WIDTH - 56);

    const int bar_x = 28;
    const int bar_y = 260;
    const int bar_width = UI_WIDTH - 56;
    const int bar_height = 18;
    ui_rect(ui, bar_x, bar_y, bar_width, bar_height, COLOR_CARD);
    if (total) {
        unsigned long long percent = received * 100 / total;
        if (percent > 100)
            percent = 100;
        const int filled = (int)((unsigned long long)bar_width * percent / 100);
        draw_theme_bar(ui, bar_x, bar_y, filled, bar_height);
        char line[128];
        snprintf(line, sizeof(line), "%llu%%   %.1f / %.1f MB", percent,
                 (double)received / (1024.0 * 1024.0),
                 (double)total / (1024.0 * 1024.0));
        ui_text(ui, bar_x, bar_y + 32, line, 15, COLOR_MUTED);
    } else {
        const int filled = bar_width / 4;
        const int travel = bar_width - filled;
        const int offset = (int)((received / 32768) % (unsigned long long)(travel + 1));
        draw_theme_bar(ui, bar_x + offset, bar_y, filled, bar_height);
        char line[96];
        snprintf(line, sizeof(line), "%.1f MB", (double)received / (1024.0 * 1024.0));
        ui_text(ui, bar_x, bar_y + 32, line, 15, COLOR_MUTED);
    }
    ui_text(ui, 28, 680, "B cancel", 13, COLOR_MUTED);
    draw_progress_gif(ui);
    ui_end(ui);
}

void download_progress_callback(unsigned long long received,
                                       unsigned long long total, void* user) {
    DownloadJob* job = user;
    job->received = received;
    job->total = total ? total : job->expected_total;
    if (job->size_limit && received > job->size_limit + 65536) {
        job->size_exceeded = true;
        job->cancel = true;
    }
}

bool has_free_space(unsigned long long bytes) {
    if (!bytes)
        return true;
    struct statvfs fs;
    if (statvfs("sdmc:/", &fs) != 0)
        return true;
    const unsigned long long available =
        (unsigned long long)fs.f_bavail * (unsigned long long)fs.f_frsize;
    const unsigned long long needed = bytes + bytes / 20 + 16 * 1024 * 1024;
    return available >= needed;
}

bool download_cancel_callback(void* user) {
    return ((DownloadJob*)user)->cancel;
}

void download_worker(void* user) {
    DownloadJob* job = user;
    job->result = http_download_cancel(job->url, job->cache, job->hash,
                                       job->error, sizeof(job->error),
                                       download_progress_callback, job,
                                       download_cancel_callback, job);
    job->running = false;
}

int run_download(DownloadJob* job, PadState* pad) {
    app_log("download: start %s -> %s expected=%llu limit=%llu", job->url, job->cache,
            job->expected_total, job->size_limit);
    progress_gif_begin();
    job->result = -1;
    job->running = true;
    job->cancel = false;
    job->received = 0;
    job->total = job->expected_total;
    job->hash[0] = '\0';
    job->error[0] = '\0';

    /* Above the UI thread (0x2C) so redraws never delay socket reads. */
    if (R_FAILED(threadCreate(&job->thread, download_worker, job, NULL,
                              0x40000, 0x2B, -2)))
        return -1;
    if (R_FAILED(threadStart(&job->thread))) {
        threadClose(&job->thread);
        return -1;
    }

    const u64 frequency = armGetSystemTickFreq();
    u64 last_draw = 0;
    while (job->running) {
        if (!appletMainLoop()) {
            job->cancel = true;
            break;
        }
        padUpdate(pad);
        const u64 down = padGetButtonsDown(pad);
        HidKeyboardState keyboard;
        memset(&keyboard, 0, sizeof(keyboard));
        hidGetKeyboardStates(&keyboard, 1);
        if ((down & HidNpadButton_B) ||
            hidKeyboardStateGetKey(&keyboard, HidKeyboardKey_Escape)) {
            job->cancel = true;
            if (hidKeyboardStateGetKey(&keyboard, HidKeyboardKey_Escape))
                g_quit = true;
        }
        const u64 now = svcGetSystemTick();
        if (!last_draw || now - last_draw >= frequency / 12 || progress_gif_due()) {
            draw_download_progress(g_ui, job->title, job->received, job->total);
            last_draw = now;
        }
        svcSleepThread(16 * 1000 * 1000);
    }

    threadWaitForExit(&job->thread);
    threadClose(&job->thread);
    app_log("download: end result=%d received=%llu total=%llu cancel=%d oversize=%d "
            "sha256=%s error=%s", job->result, job->received, job->total, job->cancel,
            job->size_exceeded, job->hash, job->error);
    return job->result;
}

void progress_view_set(bool uninstall, const char* title, const char* step,
                              int percent) {
    mutexLock(&g_install_view.lock);
    const bool same = g_install_view.uninstall == uninstall &&
                      strcmp(g_install_view.title, title) == 0 &&
                      strcmp(g_install_view.step, step) == 0;
    g_install_view.uninstall = uninstall;
    snprintf(g_install_view.title, sizeof(g_install_view.title), "%s", title);
    snprintf(g_install_view.step, sizeof(g_install_view.step), "%s", step);
    g_install_view.percent = percent;
    g_install_view.changed = true;
    mutexUnlock(&g_install_view.lock);
    if (!same)
        app_log("%s: %s: %s (%d%%)", uninstall ? "uninstall" : "install", title, step,
                percent);
}

void install_progress_set(const char* title, const char* step, int percent) {
    progress_view_set(false, title, step, percent);
}

void install_progress_render(Ui* ui) {
    if (!ui)
        return;
    char title[sizeof(g_install_view.title)];
    char step[sizeof(g_install_view.step)];
    mutexLock(&g_install_view.lock);
    memcpy(title, g_install_view.title, sizeof(title));
    memcpy(step, g_install_view.step, sizeof(step));
    int percent = g_install_view.percent;
    const bool uninstall = g_install_view.uninstall;
    const bool batch = g_batch_active && !uninstall;
    g_install_view.changed = false;
    mutexUnlock(&g_install_view.lock);

    ui_begin(ui);
    ui_clear(ui, COLOR_BACKGROUND);
    ui_rect(ui, 0, 0, UI_WIDTH, 56, COLOR_PANEL);
    ui_text(ui, 24, 14, uninstall ? "Uninstalling" : "Installing", 24, COLOR_TEXT);
    if (batch) {
        char batch[32];
        snprintf(batch, sizeof(batch), "%d / %d", g_batch_index, g_batch_total);
        const int width = ui_text_width(ui, batch, 15);
        ui_text(ui, UI_WIDTH - 28 - width, 22, batch, 15, COLOR_ACCENT);
    }
    ui_text_truncated(ui, 28, 96, title, 20, COLOR_TEXT, UI_WIDTH - 56);
    ui_text_truncated(ui, 28, 132, step, 16, COLOR_MUTED, UI_WIDTH - 56);

    const int bar_x = 28;
    const int bar_y = 260;
    const int bar_width = UI_WIDTH - 56;
    const int bar_height = 18;
    ui_rect(ui, bar_x, bar_y, bar_width, bar_height, COLOR_CARD);
    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;
    if (batch && g_batch_total > 0)
        percent = (g_batch_completed * 100 + percent) / g_batch_total;
    if (percent > 100)
        percent = 100;
    const int filled = bar_width * percent / 100;
    draw_theme_bar(ui, bar_x, bar_y, filled, bar_height);
    char line[64];
    snprintf(line, sizeof(line), "%d%%", percent);
    ui_text(ui, bar_x, bar_y + 32, line, 15, COLOR_MUTED);
    draw_progress_gif(ui);
    ui_end(ui);
}

void draw_install_progress(Ui* ui, const char* title, const char* step,
                                  int percent) {
    install_progress_set(title, step, percent);
    install_progress_render(ui);
}

void blocking_worker(void* user) {
    BlockingJob* job = user;
    job->work(job->user);
    job->done = true;
}

void run_with_progress(void (*work)(void* user), void* user) {
    install_progress_render(g_ui);
    BlockingJob job = { .work = work, .user = user };
    Thread thread;
    if (R_FAILED(threadCreate(&thread, blocking_worker, &job, NULL, 0x80000, 0x2C, -2))) {
        work(user);
        return;
    }
    if (R_FAILED(threadStart(&thread))) {
        threadClose(&thread);
        work(user);
        return;
    }
    while (!job.done) {
        /* The work cannot be interrupted; an exit request waits for it. */
        if (!g_quit && !appletMainLoop())
            g_quit = true;
        if (g_install_view.changed || progress_gif_due())
            install_progress_render(g_ui);
        svcSleepThread(16 * 1000 * 1000);
    }
    threadWaitForExit(&thread);
    threadClose(&thread);
    install_progress_render(g_ui);
}

/* install.c reports progress here; user is non-NULL for a removal. */
void install_env_progress(const HbPackage* package, const char* step, int percent,
                                 void* user) {
    progress_view_set(user != NULL, package->title, step, percent);
}

void install_redraw(void) {
    if (!g_batch_active)
        draw_shop(g_ui);
}
