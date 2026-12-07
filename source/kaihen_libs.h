// SPDX-License-Identifier: MIT
// kaiHEN dynamic linking: a dynamically linked NRO names its shared libraries
// with DT_NEEDED, and the loader looks for each in the program's directory and
// then in sdmc:/kaihen/lib. kaiHEN lists the libraries it ships there in
// sdmc:/kaihen/system.json; those are the system's and a package must never
// install over or remove them.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define KAIHEN_SYSTEM_JSON "sdmc:/kaihen/system.json"
#define KAIHEN_LIB_DIR "sdmc:/kaihen/lib"
#define KAIHEN_HEN_MAIN "sdmc:/kaihen/bin/hen/main"
/// The version of the handover between two HENs (common/hen_reload.h).
#define KAIHEN_HEN_RELOAD_VERSION 1

/// Loads the system library list from a kaiHEN system.json, replacing any
/// list loaded before. A missing file (older kaiHEN) leaves the list empty and
/// is not an error. Returns 0 on success, -1 for an unreadable or invalid file.
int kaihen_system_load(const char* path, char* err, size_t err_size);

/// True when an sdmc:/ path is one of kaiHEN's system libraries.
bool kaihen_system_file(const char* path);

/// Returns the "hen_reload" version from system.json, or 0 if absent.
int kaihen_system_hen_reload(void);

/// Returns the "version" string from system.json, or "unknown" if absent.
const char* kaihen_system_version(void);

/// Reads the DT_NEEDED names of an NRO. Returns the number of names written
/// (at most max; 0 for a statically linked NRO), or -1 when the file is not a
/// readable NRO with a MOD0 dynamic section.
int kaihen_nro_needed(const char* nro, char names[][64], int max);

/// Lists the shared libraries that modules (a program's NRO, or a library
/// package's libraries) take from lib_dir: each DT_NEEDED name that is not in
/// the module's own directory. Libraries found in a program's own directory
/// are followed, as the loader follows them; libraries in lib_dir are not,
/// since each library package records its own. A listed name may be absent
/// from lib_dir. Returns the number of names written (at most max), or -1 when
/// the first module cannot be read.
int kaihen_library_needs(const char* const* modules, int module_count, const char* lib_dir,
                         char names[][64], int max);

/// Reads the display version from an NRO's NACP (its asset section), e.g.
/// "3.6.1". Returns 0 on success, -1 when the file has no readable NACP.
int nro_display_version(const char* nro, char* out, size_t out_size);

/// True when `hen_main_path` is a readable NSO whose .rodata belongs to okaiHEN
/// rather than stock kaiHEN.
bool kaihen_is_okaihen(const char* hen_main_path);
