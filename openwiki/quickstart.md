---
type: "Reference"
title: "Quickstart"
openwiki_generated: true
verified:
  - by: openwiki/0.9.0
    at: 2026-11-21T18:31:49.912Z
sources:
  - id: openwiki-source-012f2c78e3b1446dfc35803f
    resource: repo://Makefile
  - id: openwiki-source-5c9a0b5a22c7ff77ec3d4f0c
    resource: repo://source/archive.c
  - id: openwiki-source-b69e5849acea132a2dd149f8
    resource: repo://source/catalog.c
  - id: openwiki-source-393dd2d93ad36c6c1e318234
    resource: repo://source/main.c
  - id: openwiki-source-1262c4d9fdc8f571dfb49fb5
    resource: repo://source/manifest.c
  - id: openwiki-source-73fea4f4719e450c56ce1427
    resource: repo://source/manifest.h
  - id: openwiki-source-6e00f66d8ed26fd8f223ac1b
    resource: repo://source/path_safe.c
  - id: openwiki-source-b02050c17d1c8cce42412a11
    resource: repo://source/settings.c
  - id: openwiki-source-82b0283d848e07b01bc22af6
    resource: repo://source/zip.c
  - id: openwiki-source-49dc09c0a8dfa6afa82e0879
    resource: repo://tests/Makefile
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# Quickstart

Brewstore is a Switch 2 homebrew shop: one `.nro`, plain-C, SD-card only. This page is the routing
map — find the subsystem you need, then follow the link.

## First facts

| Question | Answer |
| --- | --- |
| What is it? | A catalogue browser + downloader + extractor for homebrew on `sdmc:` |
| What does it never do? | Touch NAND, NSP/NCA content, or install titles — see [Overview](overview.md) |
| Language / build | C11, devkitPro + libnx + libounce, `make -j4` → `brewstore.nro` |
| Tests | `make -C tests && ./tests/test_catalog` (host gcc, ASan/UBSan) |
| Biggest file | `source/main.c` (~3800 lines: screens, install, state) |

## Task routing

**Build or toolchain** — [Overview](overview.md) (build section) and `Makefile`.
Build needs `DEVKITPRO` exported; links `-lminizip -lz -llzma -lnx -lm`.

**"Why doesn't my package show up / why is an entry skipped?"** — [Catalogues and manifests](architecture/catalogs.md).
Catalogue entries are validated individually and *skipped* (counted in `stats->skipped`); legacy
manifests fail as a whole file. Duplicate names are dropped case-insensitively, first source wins.

**Writing or debugging a `catalog.json`** — [Catalogues and manifests](architecture/catalogs.md)
for required fields (`name`, `url`, `release_tag`, `asset`, `download_url`, `sha256`) and
[Repositories and asset resolution](architecture/sources.md) for how the download URL is chosen.

**"Where is state stored / how does it know something is installed?"** — [Data model and on-SD
state](architecture/data-model.md). `installed/<name>` holds version/hash/file, `<name>.files`
holds the uninstall list.

**Install or uninstall behaviour** — [Install and uninstall pipeline](architecture/install.md).
The stage order (resolve → free space → download → SHA → guards → extract → verify → state →
shortcut) is the design; don't reorder it casually.

**Archive extraction, path traversal, symlinks, size limits** — [Extraction safety](architecture/extraction-safety.md).
One predicate, `path_safe_relative()`, and hard caps of 1 GiB/entry and 8 GiB/archive.

**Network, TLS, redirects, hashing** — [HTTPS client](architecture/networking.md). Console SSL
service, verification mandatory, 1 GiB body cap, SHA-256 computed while streaming.

**GitHub/GitLab release lookup or codeload URLs** — [Repositories and asset resolution](architecture/sources.md)
and `source/release.c`, `source/github.c`.

**UI, screens, input, drawing** — [UI layer](architecture/ui.md). Immediate-mode framebuffer,
shared system font, `draw_*` functions plus flags in `main.c`.

**Which module should own my change?** — [Module map](architecture/modules.md) lists each unit's
responsibility and where new code belongs.

**Style, error handling, atomic file writes, https-only** — [Coding conventions](conventions.md).

**Old paths / upgrade compatibility** — [On-disk migrations](operations/migrations.md).

**Adding a test** — [Testing](testing.md).

## Reading order for a newcomer

1. [Overview](overview.md) — what it is, build, startup sequence.
2. [Module map](architecture/modules.md) — who owns what.
3. [Data model and on-SD state](architecture/data-model.md) — the structs and the file tree.
4. [Catalogues and manifests](architecture/catalogs.md) → [Repositories and asset resolution](architecture/sources.md)
   → [Install and uninstall pipeline](architecture/install.md) → [Extraction safety](architecture/extraction-safety.md)
   — the end-to-end flow in four pages.
5. [Coding conventions](conventions.md) before writing code; [Testing](testing.md) before claiming
   it works.

## Three invariants to remember

1. **SD only.** No NAND, no NSP, no installer. Targets are restricted to `sdmc:/`,
   `sdmc:/switch/…` and the configurable root under `sdmc:/switch` or `sdmc:/brewstore`.
2. **One path validator.** Any file written from an archive or catalogue path goes through
   `path_safe_relative()`.
3. **Nothing recorded until it is on disk.** The `.files` capture and the state file are committed
   only after extraction and the completion check succeed.

## Where things live

```
source/     one .c/.h pair per subsystem; jsmn/stb_* vendored here
source/main.c   application: screens, input, install, uninstall, migrations
tests/      host test binary + JSON fixtures
assets/     progress GIFs compiled into the binary
openwiki/   this documentation
```
