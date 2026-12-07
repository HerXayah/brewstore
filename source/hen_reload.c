// SPDX-License-Identifier: MIT
// Native kaiHEN hot-reload for brewstore (modeled on ouncebrew/kaihen-updater).
#include "hen_reload.h"

#include <kaihen.h>
#include <switch/arm/counter.h>

#include <stdio.h>
#include <string.h>

#include "applog.h"

/// 1 makes the exit close the whole program, not return to hbmenu.
u32 __nx_applet_exit_mode = 0;

/// How long HEN may take to begin a reload before cancelling a Waiting state.
#define BEGIN_SECONDS 15
/// After this long without finishing, give the user the HOME Button back.
#define RELOAD_SECONDS 120

#define COLOR_BG         RGBA8(12, 14, 18, 255)
#define COLOR_PANEL      RGBA8(21, 24, 31, 255)
#define COLOR_CARD       RGBA8(28, 32, 41, 255)
#define COLOR_ACCENT     RGBA8(95, 170, 255, 255)
#define COLOR_GOOD       RGBA8(82, 200, 120, 255)
#define COLOR_BAD        RGBA8(230, 88, 88, 255)
#define COLOR_TEXT       RGBA8(238, 242, 248, 255)
#define COLOR_MUTED      RGBA8(152, 162, 179, 255)

typedef struct {
    char title[64];
    char text[640];
    float fraction;
    bool locked;
    u64 reload_start;
    bool finished;
    bool good;
    bool exit_home;
} ReloadState;

static Service g_hen;
static Result g_hen_result = MAKERESULT(Module_Libnx, LibnxError_NotInitialized);
static Mutex g_lock;
static bool g_lock_init;
static ReloadState g_state;
static char g_prefix[256];

void hen_reload_init(void) {
    if (!g_lock_init) {
        mutexInit(&g_lock);
        g_lock_init = true;
    }
    Service ro = {0};
    g_hen_result = kaihenGetRoSession(&ro);
    if (R_SUCCEEDED(g_hen_result))
        g_hen_result = kaihenOpenHomebrewSession(&ro, &g_hen);
    app_log("hen_reload: init rc=0x%x", (unsigned)g_hen_result);
}

void hen_reload_exit(void) {
    if (g_hen.session) {
        svcCloseHandle(g_hen.session);
        memset(&g_hen, 0, sizeof(g_hen));
    }
}

bool hen_reload_available(void) {
    return R_SUCCEEDED(g_hen_result) && g_hen.session != INVALID_HANDLE;
}

static void show_progress(const char* title, const char* text, float fraction) {
    mutexLock(&g_lock);
    snprintf(g_state.title, sizeof(g_state.title), "%s", title);
    snprintf(g_state.text, sizeof(g_state.text), "%s", text);
    g_state.fraction = fraction;
    mutexUnlock(&g_lock);
}

static void lock_home(void) {
    mutexLock(&g_lock);
    g_state.locked = true;
    mutexUnlock(&g_lock);
}

static void finish_state(bool good, bool exit_home, const char* title, const char* text) {
    mutexLock(&g_lock);
    if (!g_state.finished) {
        snprintf(g_state.title, sizeof(g_state.title), "%s", title);
        snprintf(g_state.text, sizeof(g_state.text), "%s", text);
        g_state.good = good;
        g_state.exit_home = exit_home;
        g_state.finished = true;
    }
    mutexUnlock(&g_lock);
}

static const char* stage_text(u32 stage) {
    switch (stage) {
    case HenReloadStage_CheckRo:
    case HenReloadStage_StartProcess:
    case HenReloadStage_HandOver:
        return "Starting the new kaiHEN";
    case HenReloadStage_CheckIdle:
    case HenReloadStage_LayeredFs:
        return "Taking out LayeredFS";
    case HenReloadStage_Plugins:
        return "Closing the plugins";
    case HenReloadStage_SwitchRo:
    case HenReloadStage_Finish:
        return "Switching to the new kaiHEN";
    default:
        return "Preparing";
    }
}

static bool follow_old_hen(const char* prefix) {
    char text[640];
    const u64 deadline = armGetSystemTick() + armNsToTicks(BEGIN_SECONDS * 1000000000ull);
    HenReloadStatus status = {0};
    while (R_SUCCEEDED(henGetReloadStatus(&g_hen, &status))) {
        const bool busy = status.phase == HenReloadPhase_Waiting &&
            armGetSystemTick() > deadline && R_SUCCEEDED(henCancelReload(&g_hen));
        if (busy || status.phase == HenReloadPhase_Failed) {
            if (busy) {
                snprintf(text, sizeof(text),
                         "%skaiHEN is busy. Nothing was reloaded. Try again.", prefix);
            } else {
                snprintf(text, sizeof(text),
                         "%sThe old kaiHEN is still running (step %u, 0x%x). "
                         "/kaihen/hen-reload.txt says more.",
                         prefix, status.stage, status.result);
            }
            finish_state(false, false, "The reload failed", text);
            return false;
        }
        show_progress("Reloading kaiHEN", stage_text(status.stage),
                      0.05f + 0.07f * (float)status.stage);
        svcSleepThread(50000000);
    }
    return true;
}

static void reload_worker(void* arg) {
    (void)arg;
    const char* prefix = g_prefix;
    char text[640];

    if (R_FAILED(g_hen_result) || !g_hen.session) {
        snprintf(text, sizeof(text),
                 "%sCould not connect to kaiHEN (0x%x). Restart the console.",
                 prefix, (unsigned)g_hen_result);
        finish_state(false, false, "The reload failed", text);
        return;
    }

    lock_home();
    show_progress("Reloading kaiHEN", "Preparing", 0.0f);
    Service next = {0};
    Result rc = henReloadFromApplication(&g_hen, &next);
    if (rc == KAIHEN_RESULT_UNKNOWN_COMMAND) {
        snprintf(text, sizeof(text),
                 "%sThe running kaiHEN cannot reload itself. Restart the console once.",
                 prefix);
        finish_state(false, false, "Restart needed", text);
        return;
    }
    if (R_FAILED(rc)) {
        snprintf(text, sizeof(text),
                 "%skaiHEN cannot reload now (0x%x). Try again; if it stays so, "
                 "restart the console.", prefix, (unsigned)rc);
        finish_state(false, false, "The reload failed", text);
        return;
    }

    mutexLock(&g_lock);
    g_state.reload_start = armGetSystemTick();
    mutexUnlock(&g_lock);

    if (!follow_old_hen(prefix)) {
        svcCloseHandle(next.session);
        return;
    }

    // Old HEN has exited; only the new HEN answers from here on.
    HenReloadStatus status = {0};
    while (R_SUCCEEDED(rc = henGetReloadStatus(&next, &status)) &&
           status.phase != HenReloadPhase_Finished &&
           status.phase != HenReloadPhase_Failed) {
        const char* msg = status.stage == HenReloadStage_ReplaceRo
            ? "Reloading RO"
            : status.phase == HenReloadPhase_Plugins
                  ? "Setting up LayeredFS and starting the plugins"
                  : "Waiting for the new kaiHEN";
        show_progress("Reloading kaiHEN", msg,
                      status.phase == HenReloadPhase_Plugins ? 0.8f : 0.7f);
        svcSleepThread(50000000);
    }

    if (R_SUCCEEDED(rc) && status.phase == HenReloadPhase_Failed) {
        svcCloseHandle(next.session);
        snprintf(text, sizeof(text),
                 "%sThe new RO does not answer (0x%x). Restart the console.",
                 prefix, (unsigned)status.result);
        finish_state(false, true, "The reload failed", text);
        return;
    }

    HenLayeredFsStatus layeredfs = {0};
    if (R_SUCCEEDED(rc))
        rc = henGetLayeredFsStatus(&next, &layeredfs);
    svcCloseHandle(next.session);
    if (R_FAILED(rc)) {
        snprintf(text, sizeof(text),
                 "%sThe new kaiHEN does not answer (0x%x). Restart the console.",
                 prefix, (unsigned)rc);
        finish_state(false, true, "The reload failed", text);
        return;
    }

    const bool mods_lost = layeredfs.phase != HenLayeredFsPhase_Ready &&
        !(layeredfs.phase == HenLayeredFsPhase_Disabled &&
          layeredfs.disabled_reason == HenLayeredFsDisabledReason_UserSwitch);
    char failed[48] = "";
    if (status.plugins_failed)
        snprintf(failed, sizeof(failed), ", %u failed", status.plugins_failed);
    char ro_kept[80] = "";
    if (status.stage == HenReloadStage_ReplaceRo) {
        snprintf(ro_kept, sizeof(ro_kept),
                 "\nRO was not reloaded (0x%x): restart the console.",
                 (unsigned)status.result);
    }
    snprintf(text, sizeof(text), "%sPlugins: %u started%s.%s%s", prefix,
             status.plugins_started, failed,
             mods_lost ? "\nMods are off until the console restarts." : "", ro_kept);
    finish_state(!ro_kept[0], true, "kaiHEN reload complete", text);
}

static void set_home_blocked(bool block) {
    static bool blocked = false;
    if (block == blocked)
        return;
    blocked = block;
    if (block)
        appletBeginBlockingHomeButtonShortAndLongPressed(0);
    else
        appletEndBlockingHomeButtonShortAndLongPressed();
}

static void draw_reload_progress(Ui* ui, const ReloadState* st) {
    if (!ui)
        return;
    ui_begin(ui);
    ui_clear(ui, COLOR_BG);

    const int panel_w = 720;
    const int panel_h = 280;
    const int panel_x = (UI_WIDTH - panel_w) / 2;
    const int panel_y = (UI_HEIGHT - panel_h) / 2;
    ui_rect(ui, panel_x, panel_y, panel_w, panel_h, COLOR_PANEL);
    ui_rect(ui, panel_x, panel_y, panel_w, 3, COLOR_ACCENT);

    ui_text(ui, panel_x + 28, panel_y + 26, st->title, 24, COLOR_TEXT);
    ui_text_wrap(ui, panel_x + 28, panel_y + 72, st->text, 16, COLOR_MUTED,
                 panel_w - 56, 4, 24);

    const int bar_x = panel_x + 28;
    const int bar_y = panel_y + panel_h - 86;
    const int bar_w = panel_w - 56;
    const int bar_h = 18;
    ui_rect(ui, bar_x, bar_y, bar_w, bar_h, COLOR_CARD);
    if (st->fraction >= 0.0f) {
        float f = st->fraction;
        if (f > 1.0f)
            f = 1.0f;
        const int fill = (int)((float)bar_w * f);
        if (fill > 0)
            ui_rect(ui, bar_x, bar_y, fill, bar_h, COLOR_ACCENT);
    }

    if (st->locked) {
        const char* note = "Do not turn off the console. HOME button is locked during reload.";
        const int note_w = ui_text_width(ui, note, 13);
        ui_text(ui, panel_x + (panel_w - note_w) / 2, panel_y + panel_h - 36,
                note, 13, COLOR_MUTED);
    }
    ui_end(ui);
}

static void draw_reload_result(Ui* ui, const ReloadState* st) {
    if (!ui)
        return;
    ui_begin(ui);
    ui_clear(ui, COLOR_BG);

    const int panel_w = 760;
    const int panel_h = 340;
    const int panel_x = (UI_WIDTH - panel_w) / 2;
    const int panel_y = (UI_HEIGHT - panel_h) / 2;
    ui_rect(ui, panel_x, panel_y, panel_w, panel_h, COLOR_PANEL);
    ui_rect(ui, panel_x, panel_y, panel_w, 3, st->good ? COLOR_GOOD : COLOR_BAD);

    ui_text(ui, panel_x + 28, panel_y + 24, st->title, 24, COLOR_TEXT);
    ui_text_wrap(ui, panel_x + 28, panel_y + 70, st->text, 16, COLOR_MUTED,
                 panel_w - 56, 7, 24);

    const char* label = st->exit_home ? "Close to HOME Menu" : "OK";
    const int btn_w = 320;
    const int btn_x = panel_x + (panel_w - btn_w) / 2;
    const int btn_y = panel_y + panel_h - 88;
    ui_rect(ui, btn_x, btn_y, btn_w, 46, COLOR_ACCENT);
    const int lw = ui_text_width(ui, label, 17);
    ui_text(ui, btn_x + (btn_w - lw) / 2, btn_y + 13, label, 17, COLOR_TEXT);

    const char* footer = st->exit_home ? "A close" : "A / B continue";
    const int fw = ui_text_width(ui, footer, 12);
    ui_text(ui, panel_x + (panel_w - fw) / 2, panel_y + panel_h - 24, footer, 12, COLOR_MUTED);
    ui_end(ui);
}

static void draw_reload_confirm(Ui* ui, const char* title, const char* text,
                                const char* yes_label, bool second) {
    if (!ui)
        return;
    ui_begin(ui);
    ui_clear(ui, COLOR_BG);

    const int panel_w = 740;
    const int panel_h = 330;
    const int panel_x = (UI_WIDTH - panel_w) / 2;
    const int panel_y = (UI_HEIGHT - panel_h) / 2;
    ui_rect(ui, panel_x, panel_y, panel_w, panel_h, COLOR_PANEL);
    ui_rect(ui, panel_x, panel_y, panel_w, 3, COLOR_ACCENT);

    ui_text(ui, panel_x + 28, panel_y + 24, title, 22, COLOR_TEXT);
    ui_text_wrap(ui, panel_x + 28, panel_y + 68, text, 15, COLOR_MUTED,
                 panel_w - 56, 6, 22);

    const char* labels[2] = {yes_label ? yes_label : "Reload kaiHEN", "Later"};
    const int button_w = 300;
    const int button_y = panel_y + panel_h - 92;
    for (int i = 0; i < 2; i++) {
        const bool selected = (i == 1) == second;
        const int x = panel_x + 28 + i * (button_w + 84);
        ui_rect(ui, x, button_y, button_w, 46, selected ? COLOR_ACCENT : COLOR_CARD);
        const int w = ui_text_width(ui, labels[i], 17);
        ui_text(ui, x + (button_w - w) / 2, button_y + 13, labels[i], 17,
                selected ? COLOR_TEXT : COLOR_MUTED);
    }
    const char* footer = "Left/Right choose   A confirm   B cancel";
    const int fw = ui_text_width(ui, footer, 12);
    ui_text(ui, panel_x + (panel_w - fw) / 2, panel_y + panel_h - 24, footer, 12, COLOR_MUTED);
    ui_end(ui);
}

bool hen_reload_confirm_and_run(Ui* ui, PadState* pad, const char* prompt_title,
                                const char* prompt_text, const char* result_prefix) {
    const char* title = prompt_title && prompt_title[0] ? prompt_title : "Reload kaiHEN";
    const char* text = prompt_text && prompt_text[0]
        ? prompt_text
        : "Reload kaiHEN without restarting the console?\n"
          "Any running plugin process will be restarted, and brewstore will "
          "close to the HOME Menu when the reload finishes.";

    bool second = false;
    draw_reload_confirm(ui, title, text, "Reload kaiHEN", second);

    while (appletMainLoop()) {
        svcSleepThread(16 * 1000 * 1000);
        padUpdate(pad);
        const u64 down = padGetButtonsDown(pad);
        if (down & HidNpadButton_AnyLeft) {
            if (second) {
                second = false;
                draw_reload_confirm(ui, title, text, "Reload kaiHEN", second);
            }
        } else if (down & HidNpadButton_AnyRight) {
            if (!second) {
                second = true;
                draw_reload_confirm(ui, title, text, "Reload kaiHEN", second);
            }
        } else if (down & HidNpadButton_B) {
            return false;
        } else if (down & HidNpadButton_A) {
            if (second)
                return false;
            return hen_reload_run(ui, pad, result_prefix);
        }
    }
    return false;
}

bool hen_reload_run(Ui* ui, PadState* pad, const char* result_prefix) {
    if (!g_lock_init) {
        mutexInit(&g_lock);
        g_lock_init = true;
    }

    memset(&g_state, 0, sizeof(g_state));
    g_state.fraction = -1.0f;
    snprintf(g_state.title, sizeof(g_state.title), "Reloading kaiHEN");
    snprintf(g_state.text, sizeof(g_state.text), "Preparing");
    snprintf(g_prefix, sizeof(g_prefix), "%s", result_prefix ? result_prefix : "");

    Thread thread = {0};
    if (R_FAILED(threadCreate(&thread, reload_worker, NULL, NULL, 0x20000, 0x2c, -2))) {
        snprintf(g_state.title, sizeof(g_state.title), "The reload failed");
        snprintf(g_state.text, sizeof(g_state.text), "Could not start the reload worker thread.");
        g_state.finished = true;
        g_state.good = false;
        g_state.exit_home = false;
        draw_reload_result(ui, &g_state);
        while (appletMainLoop()) {
            svcSleepThread(16 * 1000 * 1000);
            padUpdate(pad);
            if (padGetButtonsDown(pad) & (HidNpadButton_A | HidNpadButton_B))
                break;
        }
        return false;
    }
    if (R_FAILED(threadStart(&thread))) {
        threadClose(&thread);
        return false;
    }

    appletSetAutoSleepDisabled(true);
    ReloadState snap;
    bool joined = false;

    while (appletMainLoop()) {
        svcSleepThread(16 * 1000 * 1000);
        padUpdate(pad);

        mutexLock(&g_lock);
        const u64 start = g_state.reload_start;
        if (!g_state.finished && start &&
            armGetSystemTick() - start > armNsToTicks(RELOAD_SECONDS * 1000000000ull)) {
            snprintf(g_state.title, sizeof(g_state.title), "The reload is stuck");
            snprintf(g_state.text, sizeof(g_state.text),
                     "kaiHEN did not finish. Restart the console.");
            g_state.exit_home = true;
            g_state.finished = true;
            g_state.good = false;
            snap = g_state;
            // Worker still waits on HEN: leave it detached.
        } else {
            snap = g_state;
            if (snap.finished && !joined) {
                mutexUnlock(&g_lock);
                threadWaitForExit(&thread);
                threadClose(&thread);
                joined = true;
                mutexLock(&g_lock);
            }
        }
        mutexUnlock(&g_lock);

        set_home_blocked(snap.locked && !snap.finished);
        if (snap.finished)
            break;
        draw_reload_progress(ui, &snap);
    }

    set_home_blocked(false);
    appletSetAutoSleepDisabled(false);

    draw_reload_result(ui, &snap);
    while (appletMainLoop()) {
        svcSleepThread(16 * 1000 * 1000);
        padUpdate(pad);
        const u64 down = padGetButtonsDown(pad);
        if (down & HidNpadButton_A)
            break;
        if (!snap.exit_home && (down & HidNpadButton_B))
            break;
    }

    if (snap.exit_home) {
        // hbmenu's sessions from the old HEN are gone: exit straight to HOME.
        __nx_applet_exit_mode = 1;
        return true;
    }
    return false;
}

//-----------------------------------------------------------------------------
// Live plugin load / reload (HEN commands 100-103)
//-----------------------------------------------------------------------------

#define PLUGIN_BATCH_MAX 16

typedef struct {
    char names[PLUGIN_BATCH_MAX][32];
    HenPluginAction actions[PLUGIN_BATCH_MAX];
    int count;
} PluginJob;

static PluginJob g_plugin_job;

static const char* plugin_stage_verb(u32 stage) {
    switch (stage) {
    case HenPluginStage_OpenProcessManager:
    case HenPluginStage_Package:
        return "Preparing";
    case HenPluginStage_Stop:
        return "Stopping";
    case HenPluginStage_Launch:
    case HenPluginStage_Restore:
    case HenPluginStage_Start:
        return "Starting";
    case HenPluginStage_Handoff:
    case HenPluginStage_Ready:
        return "Waiting for";
    default:
        return "Working on";
    }
}

static Result run_one_plugin_action(const char* name, HenPluginAction action,
                                    int index, int total, HenPluginActionStatus* out) {
    HenPluginName pname;
    memset(&pname, 0, sizeof(pname));
    snprintf(pname.name, sizeof(pname.name), "%s", name);

    Result rc = henRunPluginAction(&g_hen, &pname, action);
    if (R_FAILED(rc))
        return rc;

    HenPluginActionStatus st = {0};
    const u64 deadline = armGetSystemTick() + armNsToTicks(30000000000ull);
    while (armGetSystemTick() < deadline) {
        rc = henGetPluginActionStatus(&g_hen, &st);
        if (R_FAILED(rc))
            return rc;
        char msg[128];
        snprintf(msg, sizeof(msg), "%s %s (%d/%d)",
                 plugin_stage_verb(st.stage), name, index + 1, total);
        float base = (float)index / (float)total;
        float step = ((float)st.stage / 9.0f) / (float)total;
        show_progress("Updating plugins", msg, base + step);
        if (st.phase == HenPluginActionPhase_Finished) {
            *out = st;
            return st.result;
        }
        svcSleepThread(50000000);
    }
    return KERNELRESULT(TimedOut);
}

static void plugin_worker(void* arg) {
    (void)arg;
    int succeeded = 0;
    int failed = 0;
    char summary[640] = "";
    size_t pos = 0;

    for (int i = 0; i < g_plugin_job.count; i++) {
        const char* name = g_plugin_job.names[i];
        HenPluginAction action = g_plugin_job.actions[i];
        HenPluginActionStatus st = {0};
        Result rc = run_one_plugin_action(name, action, i, g_plugin_job.count, &st);
        if (rc == KAIHEN_RESULT_UNKNOWN_COMMAND) {
            finish_state(false, false, "Restart needed",
                         "The running kaiHEN cannot load or reload plugins live.\n"
                         "Restart the console once to apply.");
            return;
        }
        if (rc == KAIHEN_RESULT_PLUGIN_STILL_RUNNING && action == HenPluginAction_Restart) {
            rc = run_one_plugin_action(name, HenPluginAction_ForceRestart,
                                       i, g_plugin_job.count, &st);
        }
        if (R_SUCCEEDED(rc)) {
            succeeded++;
            const char* verb = (action == HenPluginAction_Start) ? "loaded" : "reloaded";
            pos += (size_t)snprintf(summary + pos, sizeof(summary) - pos,
                                    "%s%s: %s", pos ? "\n" : "", name, verb);
        } else {
            failed++;
            const char* detail = (rc == KAIHEN_RESULT_PLUGIN_UNKNOWN)
                ? "restart console needed"
                : (rc == KAIHEN_RESULT_PLUGIN_BUSY)
                      ? "kaiHEN busy"
                      : "failed";
            pos += (size_t)snprintf(summary + pos, sizeof(summary) - pos,
                                    "%s%s: %s (0x%x)", pos ? "\n" : "", name, detail,
                                    (unsigned)rc);
        }
    }

    const char* title = failed == 0
        ? (g_plugin_job.count == 1 ? "Plugin ready" : "Plugins ready")
        : (succeeded > 0 ? "Some plugins failed" : "Plugin reload failed");
    finish_state(failed == 0, false, title, summary);
}

void hen_plugin_confirm_and_reload(Ui* ui, PadState* pad,
                                   const char (*names)[32], int count) {
    if (!ui || !pad || !names || count <= 0 || !hen_reload_available())
        return;

    memset(&g_plugin_job, 0, sizeof(g_plugin_job));
    if (count > PLUGIN_BATCH_MAX)
        count = PLUGIN_BATCH_MAX;
    g_plugin_job.count = count;

    for (int i = 0; i < count; i++) {
        snprintf(g_plugin_job.names[i], sizeof(g_plugin_job.names[i]), "%s", names[i]);
        HenPluginName pname;
        memset(&pname, 0, sizeof(pname));
        snprintf(pname.name, sizeof(pname.name), "%s", names[i]);
        HenPluginProcess proc = {0};
        Result rc = henGetPluginProcess(&g_hen, &pname, &proc);
        if (rc == KAIHEN_RESULT_UNKNOWN_COMMAND)
            return; /* Running HEN does not support live plugin actions. */
        g_plugin_job.actions[i] =
            (R_SUCCEEDED(rc) && proc.state == HenPluginState_Stopped)
                ? HenPluginAction_Start
                : HenPluginAction_Restart;
    }

    char title[64];
    char prompt[512];
    const char* yes_label = "Reload";
    if (count == 1) {
        const bool is_load = g_plugin_job.actions[0] == HenPluginAction_Start;
        yes_label = is_load ? "Load" : "Reload";
        snprintf(title, sizeof(title), "%s %s?", yes_label, g_plugin_job.names[0]);
        snprintf(prompt, sizeof(prompt),
                 "%s.nso was installed.\n"
                 "%s it now without restarting the console?",
                 g_plugin_job.names[0], yes_label);
    } else {
        yes_label = "Load / Reload";
        snprintf(title, sizeof(title), "Load / reload %d plugins?", count);
        size_t pos = (size_t)snprintf(prompt, sizeof(prompt), "Installed plugins: ");
        for (int i = 0; i < count && pos + 40 < sizeof(prompt); i++) {
            pos += (size_t)snprintf(prompt + pos, sizeof(prompt) - pos,
                                    "%s%s", i ? ", " : "", g_plugin_job.names[i]);
        }
        snprintf(prompt + pos, sizeof(prompt) - pos,
                 ".\nLoad or reload them now without restarting the console?");
    }

    bool second = false;
    draw_reload_confirm(ui, title, prompt, yes_label, second);
    bool confirmed = false;
    while (appletMainLoop()) {
        svcSleepThread(16 * 1000 * 1000);
        padUpdate(pad);
        const u64 down = padGetButtonsDown(pad);
        if (down & HidNpadButton_AnyLeft) {
            if (second) {
                second = false;
                draw_reload_confirm(ui, title, prompt, yes_label, second);
            }
        } else if (down & HidNpadButton_AnyRight) {
            if (!second) {
                second = true;
                draw_reload_confirm(ui, title, prompt, yes_label, second);
            }
        } else if (down & HidNpadButton_B) {
            return;
        } else if (down & HidNpadButton_A) {
            if (second)
                return;
            confirmed = true;
            break;
        }
    }
    if (!confirmed)
        return;

    if (!g_lock_init) {
        mutexInit(&g_lock);
        g_lock_init = true;
    }
    memset(&g_state, 0, sizeof(g_state));
    g_state.fraction = 0.0f;
    snprintf(g_state.title, sizeof(g_state.title), "Updating plugins");
    snprintf(g_state.text, sizeof(g_state.text), "Preparing...");

    Thread thread = {0};
    if (R_FAILED(threadCreate(&thread, plugin_worker, NULL, NULL, 0x20000, 0x2c, -2)))
        return;
    if (R_FAILED(threadStart(&thread))) {
        threadClose(&thread);
        return;
    }

    ReloadState snap;
    bool joined = false;
    while (appletMainLoop()) {
        svcSleepThread(16 * 1000 * 1000);
        padUpdate(pad);
        mutexLock(&g_lock);
        snap = g_state;
        if (snap.finished && !joined) {
            mutexUnlock(&g_lock);
            threadWaitForExit(&thread);
            threadClose(&thread);
            joined = true;
            mutexLock(&g_lock);
        }
        mutexUnlock(&g_lock);
        if (snap.finished)
            break;
        draw_reload_progress(ui, &snap);
    }

    draw_reload_result(ui, &snap);
    while (appletMainLoop()) {
        svcSleepThread(16 * 1000 * 1000);
        padUpdate(pad);
        if (padGetButtonsDown(pad) & (HidNpadButton_A | HidNpadButton_B))
            break;
    }
}
