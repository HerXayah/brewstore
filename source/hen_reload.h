// SPDX-License-Identifier: MIT
#pragma once

#include <switch.h>

#include <stdbool.h>

#include "ui.h"

/// Opens RO and HEN homebrew sessions at startup so they remain valid even
/// after a hot reload ends hbmenu's service manager session.
void hen_reload_init(void);

/// Closes the HEN homebrew session on normal exit.
void hen_reload_exit(void);

/// True when brewstore holds a live HEN homebrew session.
bool hen_reload_available(void);

/// Prompts the user to confirm hot-reloading kaiHEN, and if confirmed runs
/// hen_reload_run(). Returns true when the app must exit to the HOME Menu
/// (old HEN sessions are gone and __nx_applet_exit_mode has been set to 1).
bool hen_reload_confirm_and_run(Ui* ui, PadState* pad, const char* prompt_title,
                                const char* prompt_text, const char* result_prefix);

/// Hot-reloads kaiHEN in a worker thread with progress UI, HOME button
/// blocking, auto-sleep disabled, and a result dialog. Returns true when
/// brewstore must exit to the HOME Menu.
bool hen_reload_run(Ui* ui, PadState* pad, const char* result_prefix);

/// Prompts to load or reload one or more kaiHEN plugins (by SD filename
/// without .nso) via HEN commands 100-103. Stays inside brewstore afterwards.
void hen_plugin_confirm_and_reload(Ui* ui, PadState* pad,
                                   const char (*names)[32], int count);
