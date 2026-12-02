---
type: "Reference"
title: "Extraction safety"
openwiki_generated: true
verified:
  - by: openwiki/0.9.0
    at: 2026-11-21T18:31:49.912Z
sources:
  - id: openwiki-source-5c9a0b5a22c7ff77ec3d4f0c
    resource: repo://source/archive.c
  - id: openwiki-source-393dd2d93ad36c6c1e318234
    resource: repo://source/main.c
  - id: openwiki-source-73fea4f4719e450c56ce1427
    resource: repo://source/manifest.h
  - id: openwiki-source-6e00f66d8ed26fd8f223ac1b
    resource: repo://source/path_safe.c
  - id: openwiki-source-82b0283d848e07b01bc22af6
    resource: repo://source/zip.c
  - id: openwiki-source-d761769f90b07350af04dd1d
    resource: repo://tests/test_catalog.c
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# Extraction safety

Archives come from third parties over the network, so extraction is the highest-risk code in
brewstore. It is defended in three layers: one shared path predicate, per-format structural
rules (strip prefix / common root), and per-entry limits that abort the whole extraction
instead of skipping the offending entry.

## One shared predicate: `path_safe_relative()`

`source/path_safe.c` is the single definition of "a path brewstore may write to", used by
`zip.c`, `archive.c`, `manifest.c` and `catalog.c`. It rejects, in order:

- `NULL`, empty strings, and any path starting with `/` (absolute);
- any backslash (Windows separators, and the FAT escape hatch on the console) and any colon
  (drive/device prefixes such as `sdmc:`), so an extracted path can never become an absolute
  device path;
- invalid UTF-8, verified structurally byte by byte — overlong 2-byte forms, surrogate
  `0xED…`, `0xF5`+ lead bytes and truncated sequences all fail;
- any empty component, any component longer than 255 bytes (FAT limit), and the component `..`;
- any byte below `0x20`, `0x7f`, or one of `* ? " < > |` (FAT-invalid characters).

Note a consequence worth remembering: a single `.` component is *not* rejected by this
predicate. Callers that could receive such entries normalise them first (the tar walker strips
leading `./` in `normalize_name()`), and the check exists to bound traversal and device paths,
not to canonicalise.

`tests/test_catalog.c` pins the four cases that matter most: a normal relative path is
accepted, while `../evil`, `/absolute`, `a\b` and `a:b` are rejected.

## Format selection

`archive_extract()` chooses by *asset name*, not by file contents or the cache file's name,
because downloaded cache files are written as `cache/release-asset` or `cache/package.zip`
without a meaningful suffix:

| Name suffix (case-insensitive) | Path |
| --- | --- |
| `.zip` | `zip_extract()` (minizip) |
| `.tar` | `tar_extract_file()` directly |
| `.tar.gz`, `.tgz` | gunzip to `<path>.tar`, then `tar_extract_file()`, then remove the temp |
| `.tar.xz`, `.txz` | lzma decode to `<path>.tar`, then `tar_extract_file()`, then remove the temp |

Anything else is "unsupported archive format". `archive_is_archive()` exposes the same
accept-list so the installer can distinguish "extract this" from "copy this single asset".

## Strip-prefix and common-root rules

Both formats implement the same rule, documented in `zip.h` and `archive.h`:

1. An explicit `stripPrefix` always wins. It is normalised to end with exactly one `/`.
2. Otherwise, if the target is not `sdmc:/`, brewstore detects whether every entry lives under
   one common top-level directory, and if so strips it.
3. If a prefix was chosen but no entry matches it, extraction **fails**
   (`"stripPrefix matched no archive entries"`). An empty result is never reported as success.
4. `__MACOSX/` entries are ignored.

Root detection is conservative — it only strips when it is provably safe:

- ZIP: `detect_root()` returns `1` only if every entry shares the same first component and
  every entry has a `/`; a bare file at the archive root, or `.`/`..` as the first component,
  disables stripping.
- TAR: `root_entry()` runs as a first full pass over the archive and sets `valid = false` on
  the first entry that is unsafe, has no `/`, or has a different first component; the archive is
  then rewound and walked twice more (count, then extract). A tar is therefore read three
  times — that is the price of not buffering a potentially 8 GiB tree.

`target == "sdmc:/"` disables root detection entirely, because stripping a directory when
installing to the card root would silently relocate the payload.

## What is never materialised

- **Symlinks.** ZIP: entries whose `external_fa` type is `S_IFLNK` are counted as
  non-extractable and skipped (`/* Symlinks are never materialised. */`). TAR: `relative_entry()`
  returns 0 for types `'1'` (hardlink) and `'2'` (symlink), and `extract_entry()` additionally
  writes only `'0'`, `'\0'` and `'7'` (regular files) and `'5'`/trailing-slash (directories).
  Device/FIFO types (`3`, `4`, `6`) are walked but never written.
- **Names longer than the destination limit.** An entry whose relative path does not fit the
  1024-byte `full` buffer aborts with "archive path is too long" rather than truncating.

## Size limits

Decompression bombs are bounded per entry and per archive, and exceeding either aborts the
whole extraction:

| Limit | Value | Enforced in |
| --- | --- | --- |
| `ZIP_MAX_FILE` | 1 GiB per entry | `zip.c` (declared `uncompressed_size`) |
| `ZIP_MAX_TOTAL` | 8 GiB extracted total | `zip.c` (running total) |
| `ARCHIVE_MAX_FILE` | 1 GiB per entry | `archive.c` `extract_entry()` |
| `ARCHIVE_MAX_TOTAL` | 8 GiB extracted total | `archive.c` (`TarExtract.bytes`) |

The declared size is checked *before* writing, and the running total is checked alongside it, so
a bomb cannot fill the card before being detected. Entry contents are streamed through a
128 KiB static buffer; no member is ever fully buffered in memory.

## Directory creation and failure mode

Parents are created with `path_mkdirs()` immediately before each write, and directory entries
create their target eagerly. On any failure the extraction returns non-zero, the installer
cancels the file-list capture (restoring the previous list) and reports "Extract failed: …".
Partially written files from that attempt are not rolled back by the extractor itself — the
`.files` capture only records paths that were successfully written, so a subsequent install of
the same package overwrites them and `remove_stale_files()` reconciles the old list.

## Related reading

- [Install and uninstall pipeline](../architecture/install.md) for how extraction is bracketed
  by the file-list capture and state write.
- [Testing](../testing.md) for what is and is not covered on the host.
