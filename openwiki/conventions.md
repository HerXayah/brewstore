---
type: "Reference"
title: "Coding conventions"
openwiki_generated: true
verified:
  - by: openwiki/0.9.0
    at: 2026-11-21T18:31:49.912Z
sources:
  - id: openwiki-source-b69e5849acea132a2dd149f8
    resource: repo://source/catalog.c
  - id: openwiki-source-aa39079db031f068b91246a2
    resource: repo://source/http.c
  - id: openwiki-source-5d4a11d432581512eff7d6cf
    resource: repo://source/json_util.h
  - id: openwiki-source-393dd2d93ad36c6c1e318234
    resource: repo://source/main.c
  - id: openwiki-source-1262c4d9fdc8f571dfb49fb5
    resource: repo://source/manifest.c
  - id: openwiki-source-73fea4f4719e450c56ce1427
    resource: repo://source/manifest.h
  - id: openwiki-source-6e00f66d8ed26fd8f223ac1b
    resource: repo://source/path_safe.c
  - id: openwiki-source-78dc9a6c8fdf27366e50d21a
    resource: repo://source/repos.c
  - id: openwiki-source-b02050c17d1c8cce42412a11
    resource: repo://source/settings.c
  - id: openwiki-source-da3856efde6927e894954bf6
    resource: repo://source/shortcuts.c
  - id: openwiki-source-b7568f9902e588460c09e61c
    resource: repo://source/ui.c
  - id: openwiki-source-82b0283d848e07b01bc22af6
    resource: repo://source/zip.c
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# Coding conventions

The codebase is plain C11 with no framework. Style is consistent enough that new code should
imitate its neighbours rather than introduce a second pattern. The rules below are the ones that
appear in every module and that break something real when skipped.

## File shape

Every file starts with an MIT SPDX line. A few add a one- or two-line purpose comment
(`manifest.h`, `http.c`, `ui.c`), which is where the "why" lives, not in the body.

Includes are grouped: the module's own header first, then project headers, then system headers,
then vendored headers where needed. `ui.c` is the only file that defines the stb implementation
macros:

```c
#define STB_IMAGE_IMPLEMENTATION
#define STB_TRUETYPE_IMPLEMENTATION
```

`json_util.h` defines `JSMN_STRICT` / `JSMN_STATIC` for all consumers; `settings.c`, which avoids
`json_util.h`, repeats them before including `jsmn.h`.

## Error reporting

Readers return `int` and write a human-readable message into a caller-provided `err` buffer.
Two local helpers standardise it:

```c
static int fail(char* err, size_t err_size, const char* message);       // returns -1
static void set_error(char* err, size_t err_size, const char* fmt, ...); // vsnprintf
```

Every one of them guards `if (err && err_size)` and treats `NULL` as "caller does not want text".
Exceptions are deliberate and important:

- `catalog_load()` returns `-2` to mean "not a catalogue", not merely failure — callers branch on
  it. Do not collapse it into `-1`.
- `http_download*()` returns `-2` for cancellation, distinct from `-1`.
- `repos_add()` returns `1` for "already present", not an error.

## Fixed buffers with checked `snprintf`

There is almost no dynamic string handling. Paths are `char[512]`/`[1024]`, package fields are the
fixed arrays in `HbPackage`. Every `snprintf` that builds a path is followed by a length check:

```c
const int written = snprintf(full, sizeof(full), "%s/%s", target, relative);
if (written <= 0 || (size_t)written >= sizeof(full)) { /* fail, do not truncate */ }
```

Truncation is always treated as failure for paths and URLs, because a truncated path writes to
the wrong place. For display strings the truncating helpers in `ui.h` are used instead.

`strcpy`/`strcat` are used only where the destination size has already been proven by a bounds
test in the same function (e.g. `manifest_load` after `safe_name`, `repos_add` after
`valid_url`). `memcpy` with an explicit `+1` is the idiom for copying a validated C string.

## Atomic writes

Never write a persisted file in place. The pattern, repeated in `repos_save`, `settings_save`,
`shortcuts_set`, `capture_finish`, `fill_cache` and `download_once`, is:

```
write <path>.tmp  →  fclose and check  →  remove(<path>)  →  rename(.tmp, <path>)
```

The explicit `remove` before `rename` is required because FAT cannot replace an existing file
atomically. On any failure the `.tmp` file is removed so a partial write never survives.

## Bounds before allocation

Every parser has a stated maximum before it allocates:

| Input | Max size | Max tokens |
| --- | --- | --- |
| `catalog.json` | 1 MiB | exact, counted by a first jsmn pass |
| `packages.json` | 256 KiB | 4096 |
| `repos.json` | 64 KiB | 512 |
| `settings.json` | 8 KiB | 256 (stack array) |
| release JSON | 1 MiB | 8192 |
| README | 16 KiB | — |
| one extracted entry | 1 GiB / 8 GiB total | — |
| one HTTP body | 1 GiB | — |

Compile-time constants live at the top of the file that enforces them, not in a shared config
header.

## Security posture as a convention

- **HTTPS only.** `https://` is required and checked in `catalog.c`, `manifest.c`, `repos.c`,
  `settings.c`, `http.c` (TLS verification cannot be disabled), `release.c` (asset URLs) and
  `github.c` (codeload). Adding an `http://` path is a bug, not a feature.
- **One path predicate.** Any new code that writes a file derived from an archive or a catalogue
  must call `path_safe_relative()`; do not write a second validator.
- **No NAND, no NSP, no installer.** The SD card is the only storage target. Catalogue and
  manifest targets are restricted to `sdmc:/`, `sdmc:/switch` and safe subpaths of
  `sdmc:/switch/`; the configurable install root must be under `sdmc:/switch` or
  `sdmc:/brewstore`. `manifest.h` states the intent directly. Native-install or NAND code would
  contradict the project's premise.
- **Never trust a length.** `size`, `published`, `count`, `Content-Length` and archive entry sizes
  are all parsed with an explicit range check and a rejection path.

## Naming and structure

- `snake_case` functions and locals, `Hb`-prefixed public types, `HB*` / `RELEASE_*` / `ZIP_*`
  constants, `g_` for file-scope mutable globals in `main.c` only.
- Static functions for everything internal; headers expose only the documented API.
- Headers carry the contract in doc comments (`///` in `*.h`), including return-value meaning.
- Screen functions are `draw_*`; actions are imperative (`install_package`, `remove_package`,
  `refresh_catalogs`, `migrate_*`).
- Struct-of-fixed-buffers over pointer graphs: pass by value, never own memory.

## Comments

Comments explain intent or a non-obvious requirement, never restate the code. The important ones
in this codebase are the ones warning about a subtle invariant:

- `refresh_catalogs()`: no pointer may survive a reallocation of `g_manifest.items`.
- `zip.c`: `/* Symlinks are never materialised. */`
- `preserve_hbmenu_star()`: why the `.star` marker must move with a renamed NRO.
- `load_catalog_file()`: why `HbManifest` is heap-allocated.

When changing code, keep or update the comment that states the invariant; deleting it removes the
only record of why the ordering exists.

## What to avoid

- New dependencies. The build links only devkitPro/libnx plus zlib, minizip and lzma. Vendored
  single-header code is the accepted extension mechanism.
- New global state in modules other than `main.c`; the read-only helpers are intentionally free of
  mutable module state (the glyph and icon caches in `ui.c`/`main.c` are the deliberate
  exceptions, both bounded FIFOs).
- Silent failure. If an operation can fail, it returns non-zero and the caller sets a status line;
  swallowing an error is how a stale state file would be born.
- `printf`-style logging. Diagnostics go to `cache/catalog.log` via `g_catalog_log` or to the
  status line.

## Related reading

- [Module map](architecture/modules.md)
- [Testing](testing.md)
