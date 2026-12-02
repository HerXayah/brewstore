---
type: "Reference"
title: "Overview"
openwiki_generated: true
verified:
  - by: openwiki/0.9.0
    at: 2026-11-21T18:31:49.912Z
sources:
  - id: openwiki-source-ea70eb6c045047448e446296
    resource: repo://.gitignore
  - id: openwiki-source-20c5afb4040de8a9abbf4663
    resource: repo://compile_commands.json
  - id: openwiki-source-012f2c78e3b1446dfc35803f
    resource: repo://Makefile
  - id: openwiki-source-23775c3de52f3ab95a13cb8b
    resource: repo://README.md
  - id: openwiki-source-393dd2d93ad36c6c1e318234
    resource: repo://source/main.c
  - id: openwiki-source-73fea4f4719e450c56ce1427
    resource: repo://source/manifest.h
  - id: openwiki-source-49dc09c0a8dfa6afa82e0879
    resource: repo://tests/Makefile
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# Overview

Brewstore is a homebrew shop for the Nintendo Switch 2: a single `.nro` that reads JSON
catalogues, downloads homebrew archives over HTTPS, and unpacks them onto the SD card under
`sdmc:/switch` or `sdmc:/brewstore`.

It is a *browser and unpacker*, not a system installer. `source/main.c` states the boundary at
the top of the file:

> `// It downloads GitHub archives, verifies optional SHA-256, and extracts them under sdmc:/switch or sdmc:/brewstore. It never handles NSP/NAND content.`

`source/manifest.h` repeats it for the data model: *"Deliberately no installer, no NAND."* There
is no code path that mounts, formats or writes a NAND-backed filesystem, no NSP/NCA handling, and
no title installation — only files under `sdmc:`.

## What it does

- Reads one or more repository catalogues (`catalog.json` schema 1, or the legacy
  `packages.json` + `include` form) and merges them into one package list.
- Shows the merged list as a card grid or a list, with search, filters (all / updates / installed
  / not installed), sorting, multi-select marks and a version picker.
- Resolves each package to a concrete download: a resolved `download_url`, a GitHub/GitLab release
  asset, or a GitHub codeload archive.
- Downloads with progress and cancellation, verifies SHA-256 when a hash is known, and unpacks
  zip / tar / tar.gz / tar.xz with traversal, symlink and size protections.
- Records what it wrote (`installed/<name>.files`) so uninstall removes exactly those files, and
  maintains an hbmenu block in `sdmc:/switch/shortcuts.txt`.
- Caches catalogues, icons, README descriptions and progress art under `sdmc:/brewstore/cache`,
  so the shop still opens offline.

## Build

The toolchain is devkitPro with libnx plus the `libounce` Switch 2 rules; there is no CMake and no
package manager.

```sh
export DEVKITPRO=/opt/devkitpro
make -j4          # produces brewstore.nro
```

From `Makefile`:

- includes `$(DEVKITPRO)/libounce/switch2_rules`, source dir `source`, data dir `assets`,
  target `brewstore`, app version `1.3.1`;
- compiles with `$(SWITCH2_CPU) -mtp=soft -fPIE`, `-O2 -ffunction-sections -D_GNU_SOURCE
  -D__SWITCH__`, links with `$(PREFIX)g++` and `switch.specs`, maps with `-Wl,-Map`;
- links `-lminizip -lz -llzma -lnx -lm` — zlib, minizip and xz are the only third-party runtime
  dependencies;
- every file in `assets/` is converted into a C symbol by the rules' binary-data rule, which is how
  the six progress GIFs become `lisa_imai_*_gif` arrays.

The result is `brewstore.nro`, to be copied to `sdmc:/switch/brewstore.nro` (or dropped into the
modified hbmenu's `programs` directory as the README describes). `.elf`, `.nro`, `.nacp`,
`build/` and `tests/test_catalog` are gitignored; `compile_commands.json` is checked in for
editor tooling.

## Host tests

`tests/` is a separate, host-compiled binary (gcc, `-Werror`, ASan+UBSan) covering the pure
readers and the path predicate. It does not need devkitPro:

```sh
make -C tests && ./tests/test_catalog    # prints PASS lines, exits non-zero on failure
```

See [Testing](testing.md).

## Runtime layout

Everything persistent lives under `sdmc:/brewstore` (catalogues, `repos.json`, `settings.json`,
`cache/`, `installed/`) with shortcuts in `sdmc:/switch/shortcuts.txt`. The full tree, file
formats and the "is this installed?" rules are in
[Data model and on-SD state](architecture/data-model.md).

The program has one source of truth for that layout: the `#define` block at the top of
`source/main.c`.

## Startup sequence

`main()` is deliberately linear, and the order is load-bearing:

1. `ui_init()` — shared font + framebuffer; a failure exits with status 1 before anything is
   touched on disk.
2. `migrate_brewstore_root()` — old `sdmc:/switch/brewstore` content is moved first, before any
   directory is created at the new root.
3. `path_mkdirs()` for the root, `cache`, `cache/icons`, `installed`, `cache/repos`,
   `cache/readme`.
4. `settings_load()` — creates defaults on first run, normalises legacy install paths, validates.
5. `repos_load()` + `migrate_default_repository()` — creates `repos.json` with the default
   `catalog.json` URL when empty.
6. `http_global_init()` — failure is non-fatal: `g_network_ready = false` and the app continues
   with cached data.
7. `refresh_catalogs(false)` — offline load of local manifest, test repo and cached catalogues;
   `refresh_catalogs(true)` only runs when that produced nothing.
8. The input loop, which dispatches to the shop, context menu, versions, repository manager,
   settings and confirm screens.

Migrations are covered separately in [On-disk migrations](operations/migrations.md).

## Reading paths

- Architecture and modules: [Module map](architecture/modules.md)
- What a package is and where state is stored: [Data model](architecture/data-model.md)
- Catalogue formats: [Catalogues and manifests](architecture/catalogs.md)
- Network and asset selection: [Repositories and asset resolution](architecture/sources.md),
  [HTTPS client](architecture/networking.md)
- Installing: [Install and uninstall pipeline](architecture/install.md),
  [Extraction safety](architecture/extraction-safety.md)
- Interface: [UI layer](architecture/ui.md)
- House rules: [Coding conventions](conventions.md)
