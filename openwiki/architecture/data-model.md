---
type: "Reference"
title: "Data model and on-SD state"
openwiki_generated: true
verified:
  - by: openwiki/0.9.0
    at: 2026-11-21T18:31:49.912Z
sources:
  - id: openwiki-source-393dd2d93ad36c6c1e318234
    resource: repo://source/main.c
  - id: openwiki-source-1262c4d9fdc8f571dfb49fb5
    resource: repo://source/manifest.c
  - id: openwiki-source-73fea4f4719e450c56ce1427
    resource: repo://source/manifest.h
  - id: openwiki-source-5ba559f87048fecbfb3728e8
    resource: repo://source/repos.h
  - id: openwiki-source-d761769f90b07350af04dd1d
    resource: repo://tests/test_catalog.c
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# Data model and on-SD state

Everything brewstore persists is plain text or JSON under the SD card. There is no database,
no registry export and no NAND-backed store: `source/manifest.h` says so at the top of the
package model — *"Deliberately no installer, no NAND."*

## The package record

`HbPackage` (`source/manifest.h`) is a flat, fixed-size struct of `char[]` buffers. Both
readers fill it, and the UI, installer and state writer all read it. There are no pointers in
it, which is why an entire catalogue can be shuffled through `realloc` and copied by value
without ownership rules.

Fields group into four concerns:

| Concern | Fields |
| --- | --- |
| Presentation | `name`, `title`, `author`, `description`, `icon`, `version`, `published`, `release` |
| Source | `url`, `branch`, `release_tag`, `asset`, `download_url`, `strip_prefix` |
| Destination | `target`, `marker`, `target_explicit`, `shortcut` |
| Integrity / size | `sha256`, `size`, `size_known`, `readme_fallback` |

Two booleans carry policy rather than data:

- `target_explicit` records whether the file named a destination. When false, `main.c` may
  overwrite the target with `settings.json`'s `defaultInstallPath` at merge time; when true it
  never does.
- `shortcut` defaults to true in both readers and controls whether `sdmc:/switch/shortcuts.txt`
  is updated after an install.

## Collections

Three types exist because they have different lifetimes and size limits:

`HbManifest` — the legacy reader's output. It is a fixed 1024-package array plus 1024 include
paths of 256 bytes, so it is hundreds of kilobytes by construction. Because of that,
`main.c` heap-allocates it for include recursion instead of keeping it on the stack
(see [catalogues](../architecture/catalogs.md)).

`HbPackageList` — the catalogue reader's output and the live shopping list. It grows
geometrically from 64 entries and is bounded by `HB_PACKAGES_SANITY_MAX` (20000). `hb_list_push`
refuses to exceed that bound, `hb_list_reserve` refuses to allocate past it, and `hb_list_free`
resets to `{NULL, 0, 0}` so a freed list is still a valid empty list.

`RepoList` — at most `HBPKG_MAX_REPOS` (8) entries of a 512-byte URL plus an `enabled` flag.
The cap is a fixed array in the struct, not a heap allocation.

The duplication between the two package containers is deliberate: the legacy shape is a
compatibility format with hard limits inherited from older firmware-era builds, while the
catalogue shape has to cope with a generated file. `tests/test_catalog.c` explicitly pushes
5000 packages into an `HbPackageList` to prove the dynamic path outgrows the legacy cap.

## Where state lives

All path constants are in ``source/main.c``:

```
sdmc:/brewstore/                 BREWSTORE_ROOT
├── packages.json                MANIFEST_PATH   legacy include index / user manifest
├── repos.json                   REPOS_PATH      repository URLs + enabled flags
├── test-repo.json               TEST_REPO_PATH  optional hand-added test repository
├── settings.json                SETTINGS_PATH   AppSettings
├── cache/
│   ├── catalog.log                              per-refresh diagnostic log
│   ├── icons/                                   downloaded package icons
│   ├── assets/                                  downloaded progress GIFs
│   ├── readme/                                  cleaned README-derived descriptions
│   ├── repos/<fnv32>.json                       cached remote catalogues
│   ├── release.json                             cached GitHub/GitLab release API body
│   ├── release-asset                            downloaded asset when a release was resolved
│   └── package.zip                              downloaded asset when no name was known
├── installed/
│   ├── <name>                                   installed-state file
│   └── <name>.files                             manifest of files written by the last install
└── apps/                        default install target (settings.json)
sdmc:/switch/shortcuts.txt                       hbmenu shortcut block
```

Every directory is created unconditionally at startup with `path_mkdirs`, in this order:
root, `cache`, `cache/icons`, `installed`, `cache/repos`, `cache/readme`.

## The installed-state file

`installed/<name>` is line-oriented, not JSON, because it is written during an install and read
for every visible row:

```
<version>
sha256=<hex or empty>
file=<absolute sdmc path of the installed entry file>
installed=<unix seconds>
updated=<unix seconds>
```

Line 1 is positional (the package version); every later line is a `key=` line that
`read_state()` scans for, with `sha256=` terminating the scan. A missing or unreadable file
simply means "no recorded state".

`write_state()` rewrites the whole file each time and is called only after an install has
produced a verified on-disk result. `installed=` is preserved across reinstall; `updated=` is
always now.

## How "installed" is decided

`is_installed()` is deliberately evidence-based rather than trusting the state file alone,
because users move SD cards and delete files:

1. If a state file exists and parses: `file=` present on disk → installed; else `marker=`
   present → installed; else the target directory is non-empty (except for the ambiguous
   `sdmc:/switch` and `sdmc:/` targets) → installed.
2. Otherwise, a package `marker` that exists on disk → installed.
3. Otherwise, `<name>.files` lists at least one `sdmc:/` path that still exists → installed.

`package_state()` caches that verdict per manifest index in `g_installed`, together with
update availability. An update is flagged when either `version_is_newer(candidate, installed)`
or the catalogue `sha256` differs from the recorded install hash. When the state file has no
version/hash, it falls back to comparing `published` against the marker file's mtime. The cache
is invalidated wholesale by `invalidate_visible()`, which is called after every install, removal
and catalogue refresh.

Because `package_state()` converts a `HbPackage*` back into an index (`package - g_manifest.items`),
the manifest array must not be reallocated while a package pointer is alive. `refresh_catalogs()`
states this explicitly:

> `/* g_manifest.items may be reallocated only during this refresh. No UI/state pointer may survive across it; g_visible and package_state use indices or are rebuilt after loading. */`

## The `.files` capture

`installed/<name>.files` is the authoritative uninstall list. It is produced during extraction:
`capture_begin()` moves any existing list aside to `.old` and opens `.tmp`; `capture_add()` is
called from the extraction progress callback for every relative path written; `capture_finish()`
commits and deletes `.old`, `capture_cancel()` restores the previous list. Because the list is
written incrementally, a failed install does not destroy the record of the previously working
one.

`remove_file_list()` reads it back, ignoring any line that is not an `sdmc:/` path or that
contains `..` or is exactly `sdmc:/`, then deletes those files and prunes now-empty parent
directories up to (but never above) `sdmc:/switch` and `sdmc:/brewstore`.

## Related reading

- [Catalogues and manifests](../architecture/catalogs.md) for how these fields are validated.
- [Install and uninstall pipeline](../architecture/install.md) for the write ordering.
- [On-disk migrations](../operations/migrations.md) for how older paths are rewritten.
