---
type: "Reference"
title: "Install and uninstall pipeline"
openwiki_generated: true
verified:
  - by: openwiki/0.9.0
    at: 2026-11-21T18:31:49.912Z
sources:
  - id: openwiki-source-393dd2d93ad36c6c1e318234
    resource: repo://source/main.c
  - id: openwiki-source-da3856efde6927e894954bf6
    resource: repo://source/shortcuts.c
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# Install and uninstall pipeline

`install_package()` in `source/main.c` is a single linear function, and the ordering inside it
is the design. Every stage can abort with a status line, and no state file is written until a
verifiable result exists on disk.

## Stage order

1. **Network gate.** Without `g_network_ready` the install is refused immediately
   ("Network is unavailable.").
2. **Resolve the asset URL and name.** Selection order (see
   [asset resolution](sources.md) for the resolution itself):
   - an explicit `choice` from the versions screen wins;
   - otherwise a catalogue `download_url` + `asset`;
   - otherwise a GitHub/GitLab release lookup when `release` is set or the URL is a plain
     repository;
   - otherwise `<url>` + `asset` treated as a direct asset URL;
   - otherwise the GitHub codeload archive of `url`/`branch`, named `package.zip`.
3. **Free-space pre-check** when a size is known: `has_free_space()` needs
   `size + size/20 + 16 MiB` available on `sdmc:/`. The 5 % + 16 MiB margin covers extraction
   overhead and journal slack.
4. **Download on a worker thread.** `run_download()` spawns `download_worker` (0x40000 stack,
   priority 0x2C, core −2), then pumps the UI at 12 Hz until the thread clears `running`.
   The job struct is the only shared state and its mutable fields are `volatile`. `B` or
   `Escape` sets `cancel`, which the HTTP layer polls (a cancelled download returns −2).
5. **Size guard during transfer.** `download_progress_callback` trips `size_exceeded` and
   cancels when the body exceeds the expected asset size by more than 64 KiB, so a hostile or
   misconfigured server cannot fill the card with an asset the catalogue did not promise.
6. **SHA-256 gate.** The HTTP layer returns the hash it computed *while streaming*. When the
   expected hash is non-empty and `ignoreShaMismatch` is off, a mismatch deletes the cache file
   and aborts. `ignore_sha` is the only documented escape hatch and defaults to false.
7. **Target guards.** `sdmc:/` requires a named release asset; `sdmc:/switch` accepts only a
   single non-archive asset. Both rules exist because those two targets are shared directories
   where a stray extraction would scatter files.
8. **Prepare the target** with `path_mkdirs()` (skipped for `sdmc:/`) and then either
   - extract an archive (`archive_extract`), or
   - copy a single asset (`path_copy_file`) and record it with `capture_single()`.
9. **Completion check.** `install_complete()` is satisfied when the package has no `marker`, or
   the marker path exists. An install that produced nothing fails here rather than being
   recorded.
10. **Commit the file list** (`capture_finish`) so the uninstall record now matches reality.
11. **Preserve hbmenu state.** `shortcut_target()` locates the `.nro` to launch, then
    `preserve_hbmenu_star()` renames hbmenu's `.<nro>.star` marker when an update changed the
    NRO path, so a favourited app survives a version bump.
12. **Write state and shortcut.** `write_state()` records version/hash/file/installed/updated,
    `invalidate_visible()` drops the cached installed/update flags, and `update_shortcut()`
    adds or removes the `sdmc:/switch/shortcuts.txt` block.

Download, hash, extraction and state writing are therefore strictly ordered, and the only
thing written before verification is the cache file inside `cache/`.

## Progress and cancellation

Two separate mechanisms do the same job at different granularity:

- Downloads redraw from the main loop, reading volatile counters written by the worker. When
  the server sends no `Content-Length`, the bar becomes an indeterminate blip derived from
  bytes received.
- Extraction redraws from the extraction callback itself, which also feeds `capture_add()`.
  Percentages are mapped into 45–89 % so download (0–45) and finishing (90) never overlap.
  The callback throttles redraws to `total/50`.

Batch mode folds the per-package percentage into a global one:
`percent = (g_batch_completed * 100 + percent) / g_batch_total`.

`g_ignore_b` exists because the `B` press that cancelled a download must not immediately also
close the shop screen; the next loop iteration swallows it.

## Single asset vs archive

The choice is by asset name, matching [extraction safety](extraction-safety.md):

- If `asset` looks like an archive (`.zip`, `.tar`, `.tar.gz`, `.tgz`, `.tar.xz`, `.txz`),
  the payload is extracted into `target`.
- Otherwise the file is copied verbatim to `target/<asset>` and that exact path is recorded.
- If no asset name is known at all, the download is assumed to be an archive.

The `installed_file` string is usually empty for archives — the launcher target is then
discovered by `shortcut_target()` instead (see below).

## Finding the file to launch

`shortcut_target()` resolves, in order:

1. `installed_file` itself if it exists and ends in `.nro`;
2. the package `marker` if it exists and ends in `.nro`;
3. a recursive search of `target` (depth ≤ 8) preferring an `.nro` whose basename contains the
   package name case-insensitively;
4. the sole `.nro` found, if exactly one was found.

Anything else (`sdmc:/` target, zero or multiple ambiguous matches) yields no shortcut, and
`update_shortcut()` then removes any existing block for that package instead of leaving a stale
one pointing at a deleted file.

## Shortcut block format

`source/shortcuts.c` owns `sdmc:/switch/shortcuts.txt`. A brewstore entry is two lines:

```
# brewstore:<package>
<Title>=<sdmc:/…/file.nro>
```

The marker line makes the block findable and removable; `shortcuts_set()` rewrites the whole
file through `shortcuts.txt.tmp` + `rename`, preserving every manual line, and
`shortcuts_remove()` does the same without appending. Titles are sanitised (`\r`, `\n`, `=` →
space) and the NRO path must be an `sdmc:/…` `.nro` with no `..`, no control bytes and fewer
than 512 bytes. An empty `nro` argument degrades to `shortcuts_remove()`.

## Batch install

Multi-select install is a two-phase pipeline so a slow network cannot block the UI decision
logic:

1. `batch_prepare()` resolves the URL and downloads each marked package into
   `cache/<name>` (or the shared release cache), recording hash, asset name and error in a
   `PreparedPackage`. Failures are remembered, not fatal.
2. `batch_install()` then reuses the extraction/verify/state half of `install_package()` for
   each prepared entry.

Cancellation sets `g_batch_stop`, which stops both loops. Only after a fully successful run
does the code draw "All packages / Finishing"; marks are cleared and the selection is clamped
regardless.

`batch_install()` duplicates the target guards and the extract/copy/verify sequence rather than
sharing a helper with `install_package()`. The two differ only in where the payload came from,
so keep them in sync when changing either.

## Uninstall

`remove_package()` prefers evidence over assumptions:

1. `remove_file_list()` reads `installed/<name>.files` and deletes every `sdmc:/` path listed,
   pruning empty parents. It returns `1` (all files accounted for), `0` (no list) or `-1`
   (a delete failed).
2. If there was no list, the recorded `installed_file` from the state file is removed.
3. If neither exists and the target is `sdmc:/`, the package `marker` is removed instead.
4. Otherwise the user is told to remove it manually — brewstore will not guess at a directory.

On success the state file is deleted, the shortcut block removed, and the visible list
invalidated. A failure at step 1 leaves both the state file and the shortcut intact so the
operation can be retried.

## Related reading

- [Asset resolution](sources.md) for how stage 2 chooses a URL.
- [Data model and on-SD state](data-model.md) for the file-list and state formats.
<!-- openwiki: broken internal link [migrations.md] file "migrations.md" does not exist. Fix the href or restore the target, then delete this comment. -->
- [On-disk migrations](migrations.md) for how installed paths are rewritten between releases.
