---
type: "Reference"
title: "On-disk migrations"
openwiki_generated: true
verified:
  - by: openwiki/0.9.0
    at: 2026-11-21T18:31:49.912Z
sources:
  - id: openwiki-source-393dd2d93ad36c6c1e318234
    resource: repo://source/main.c
  - id: openwiki-source-78dc9a6c8fdf27366e50d21a
    resource: repo://source/repos.c
  - id: openwiki-source-b02050c17d1c8cce42412a11
    resource: repo://source/settings.c
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# On-disk migrations

Brewstore has had three breaking path changes, and each one is repaired silently at startup. All
migration code lives in `source/main.c` and runs before the first catalogue refresh, so the rest
of the program only ever sees the current layout.

## 1. `sdmc:/switch/brewstore` → `sdmc:/brewstore`

`migrate_brewstore_root()` runs first thing in `main()`.

- If `sdmc:/brewstore` does not exist, the whole legacy directory is renamed in one operation.
- If both exist, the seven known children are moved individually, and only when the destination
  name is free and the source exists:
  `packages.json`, `test-repo.json`, `repos.json`, `settings.json`, `cache`, `installed`, `apps`.
  A name collision is left in place rather than overwritten — user data is never clobbered.
- The rewrite of dependent paths happens **only** if the `apps` directory itself moved
  (`moved && apps_moved`). If nothing moved, nothing is rewritten.

That guard matters: installed file paths, shortcut entries and the state files all contain the
absolute install root, so rewriting them when the payload is still in the old place would break
every existing install.

When `apps` did move, two rewrites follow:

- `rewrite_installed_paths()` walks `installed/` and calls `replace_file_prefix()` on every entry,
  replacing `sdmc:/switch/brewstore/apps/` with `sdmc:/brewstore/apps/`. Because the state file
  and the `.files` list are both line-oriented text, one substring rewrite fixes both.
- `replace_file_prefix(SHORTCUTS_PATH, …)` applies the same substitution to
  `sdmc:/switch/shortcuts.txt`, so hbmenu shortcuts keep pointing at the moved NROs.

`replace_file_prefix()` is a line-oriented, all-occurrences-at-the-first-hit rewrite: it copies
lines, and for a line containing the old prefix writes `before + new_prefix + after`. It is
atomic (`.tmp` + remove + rename) and silently does nothing when the file cannot be opened, so a
missing state file is not an error.

## 2. Legacy default repository → `catalog.json`

`migrate_default_repository()` runs after `repos_load()` succeeds.

The first-launch default used to be the repository's `packages.json` include index. Five
spellings of that legacy URL are recognised by `is_legacy_default_repository()` (with or without
`www.`, `main` or `master`, `refs/heads/…`, and the `github.com/…/raw/…` mirror), compared
case-insensitively after stripping a trailing `/`.

Migration is in-place and duplicate-aware:

- If `repos.json` already contains the new `catalog.json` URL, each legacy entry is merged into it
  (enabled flags OR-ed) and removed; the index bookkeeping is adjusted when the removal happened
  before the survivor.
- Otherwise the legacy entry's URL is rewritten to the new default and its enabled state kept.
- `repos_save()` is called once at the end, only if something changed, and a save failure is
  reported on the status line as `repos.json migration failed: …`.

Third-party repositories that still serve `packages.json` are untouched: only the exact known
default URLs are rewritten.

## 3. Legacy install paths in settings

`settings_load()` normalises two legacy defaults as it parses:

- `sdmc:/switch` (`LEGACY_INSTALL_PATH`)
- `sdmc:/switch/brewstore/apps` (`LEGACY_BREWSTORE_PATH`)

Both are replaced with `sdmc:/brewstore/apps` (`DEFAULT_INSTALL_PATH`) and *not* saved back
immediately — the new value is written the next time the user changes a setting. `settings_save()`
writes the current in-memory value, so the rewrite becomes durable on the first save.

Validation is also applied at load time rather than trusted: `defaultInstallPath` must be under
`sdmc:/switch` or `sdmc:/brewstore` (no `..`, no backslash, no colon after position 5), and
`downloadProxy` must be an `https://` URL without quotes, backslashes, spaces or newlines. A file
that fails these checks fails to load, which surfaces as `settings.json: <reason>` in the status
line and leaves the compiled defaults in force.

## Format compatibility that is not a migration

Two compatibility behaviours look like migrations but are permanent:

- **Legacy catalogues are still legal.** `load_catalog_file()` parses `packages.json` and its
  `include` chain on every refresh, so a repository does not have to migrate. See
  [catalogues](../architecture/catalogs.md).
- **Old `repos.json` entries as bare strings** load as enabled repositories, so a hand-edited list
  from before the object form still works.

## Ordering constraint

The startup sequence is fixed by dependency:

```
migrate_brewstore_root()   →  directories exist at the new root
path_mkdirs(...)           →  cache/installed/repos/readme exist
settings_load()            →  legacy install paths normalised
repos_load()               →  legacy default repository rewritten
http_global_init()         →  network (failure is non-fatal)
refresh_catalogs(false)    →  offline load, fetch only if empty
```

Nothing may reorder `migrate_brewstore_root()` after any of the `path_mkdirs()` calls: creating
`sdmc:/brewstore` first would turn the single rename into the seven-entry merge path.

## Related reading

- [Data model and on-SD state](../architecture/data-model.md) for the file layout these migrations
  rewrite.
- [Repositories and asset resolution](../architecture/sources.md) for the default repository URL.
