---
type: "Reference"
title: "Repositories and asset resolution"
openwiki_generated: true
verified:
  - by: openwiki/0.9.0
    at: 2026-11-21T18:31:49.912Z
sources:
  - id: openwiki-source-3dd8b20ddf07f1c44bd9dc48
    resource: repo://source/github.c
  - id: openwiki-source-393dd2d93ad36c6c1e318234
    resource: repo://source/main.c
  - id: openwiki-source-d9f77e6bb807abead0846b04
    resource: repo://source/readme.c
  - id: openwiki-source-ed991791f16896045269f45c
    resource: repo://source/release.c
  - id: openwiki-source-78dc9a6c8fdf27366e50d21a
    resource: repo://source/repos.c
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# Repositories and asset resolution

Between "a catalogue entry exists" and "a file is on the SD card" there are three separate
concerns: which catalogues to read (`repos.json`), where their bodies are cached, and which
URL a given package should actually download.

## `repos.json`

`source/repos.c` reads and writes the repository list. The file is a single object with a
`repositories` array; each element is either a bare URL string or an object
`{"url": "...", "enabled": true|false}`. Both forms load, and saving always writes the object
form.

```json
{
  "repositories": [
    {"url": "https://raw.githubusercontent.com/HerXayah/brewstore-repo/main/catalog.json", "enabled": true}
  ]
}
```

Rules:

- `valid_url()` accepts only `https://`, non-empty, `<512` bytes, and rejects `"`, `\`, `\n`,
  `\r` and any `..`. A file containing an invalid URL fails to load rather than silently
  dropping the entry.
- The list holds at most `HBPKG_MAX_REPOS` (8) entries; the loader stops at the cap and
  `repos_add()` returns `-1` when full.
- `repos_load()` creates the file with an empty list when it does not exist (`ENOENT`), so the
  caller can decide on a default. `main.c` then adds `DEFAULT_REPO_URL`
  (the `brewstore-repo` `catalog.json`) when the list is empty, which is also what the README
  documents as first-launch behaviour.
- `repos_save()` writes `repos.json.tmp`, closes it, removes the old file and renames — the
  remove-before-rename exists because FAT does not reliably replace an existing file atomically.
- `repos_add()` is idempotent: it returns `1` for "already present" instead of duplicating, and
  `repos_remove()` shifts the remaining entries down keeping `urls` and `enabled` in step.

`test-repo.json` is a separate, optional file that is *not* a repository: it is parsed with the
legacy reader and merged with special treatment — `target_explicit` is cleared, `readme_fallback`
is set, a version of `test` becomes `latest`, and an author of `Git` (or the project's own name)
is replaced with the repository owner parsed from the URL.

## Catalogue cache

Remote catalogues are cached per URL under `cache/repos/`, keyed by a 32-bit FNV-1a hash of the
URL:

```c
u32 hash = 2166136261u;
for (const unsigned char* p = (const unsigned char*)url; *p; p++) { hash ^= *p; hash *= 16777619u; }
snprintf(out, out_size, REPO_CACHE_DIR "/%08x.json", hash);
```

The hash is intentionally not cryptographic — it only has to spread eight URLs across files, and
the cache is always revalidated on read.

`fill_cache(url, cache, fetch, ...)` implements validate-before-replace:

1. Validate an existing cache file by trying `catalog_load()`, then `manifest_load()`. An
   existing-but-invalid file is deleted and `g_cache_corrupt` is set.
2. If `fetch` is false and the cache validated, use it — startup is offline-first: `main()` calls
   `refresh_catalogs(false)` and only calls `refresh_catalogs(true)` when nothing loaded.
3. Without a network, return success if a valid cache exists, failure otherwise.
4. Download to `<cache>.new`, validate that too, and only then `remove(cache)` + `rename`. A bad
   upstream body therefore never destroys a good cache.
5. On any download or validation failure, the `.new` file is removed and the old cache (if any)
   is still used.

Startup can report exactly this state: `g_cache_corrupt` produces "catalog cache was corrupt;
reconnect to refresh" on the status line, and each failure is appended to `cache/catalog.log`
together with a `TOTAL packages=N failures=M` footer.

## Load order and conflict resolution

`refresh_catalogs()` resets the merged list and then appends from, in order:

1. `sdmc:/brewstore/packages.json` — the local user manifest, never re-fetched (it *is* the
   file).
2. `test-repo.json`, if present.
3. Every enabled repository in `repos.json`, in list order.

`append_package()` drops an entry whose name matches an already-merged name
case-insensitively, so the earliest source wins. It also applies the two context-dependent
defaults:

- **Target**: when `target_explicit` is false, the target becomes
  `<settings.defaultInstallPath>/<name>`, falling back to `sdmc:/switch/<name>` if that would
  overflow. This is why the legacy reader leaves the target implicit.
- **Author**: `Unknown` is replaced with the GitHub owner parsed from `url`.

## Choosing a download URL

`install_package()` resolves in this order; the first applicable branch wins.

| Condition | URL / asset | Hash source |
| --- | --- | --- |
| user picked a version | `ReleaseChoice.url` / `.asset` | `ReleaseChoice.sha256` |
| entry has `download_url` | `download_url` / `asset` | entry `sha256`, size from `size` |
| `release` set, or URL is a "plain" GitHub repo | GitHub/GitLab release lookup | API `digest` if exactly 64 hex |
| `asset` set (no `download_url`) | `url` used verbatim as the asset URL | entry `sha256` |
| plain GitHub URL, no asset | `codeload.github.com/.../zip/refs/heads/<branch>` | none |

`is_plain_github_repo()` is the gate for the release path: the URL must parse as
`https://github.com/<owner>/<repo>` and must not contain `/releases/`, `/archive/`,
`/download/` or a `.zip`/`.tar`/`.tgz`/`.txz`/`.nro` suffix.

A release-derived download is cached at `cache/release-asset`; anything else at
`cache/package.zip`. That is why the extractor selects format by *asset name* rather than by the
cache file's name (see [extraction safety](extraction-safety.md)).

## Release discovery

`source/release.c` supports GitHub and GitLab, with two GitHub routes.

**GitHub REST** (`https://api.github.com/repos/<o>/<r>/releases?per_page=10` for the latest
asset, `per_page=20` for the version list). For each release the code scans `assets`, skipping
names that fail `safe_asset_name()` (no `/`, `\`, `:` or `..`) and URLs that are not `https://`.
Asset preference:

- with an `asset_hint`: the first asset whose name ends with the hint, case-insensitively;
- without a hint: the first `.nro`; failing that, the first archive (`archive_is_archive`) whose
  name does not contain `debug`, `symbols` or `source`.

A `digest` field is accepted only when it is `sha256:<64 hex>` or exactly 64 hex characters.
Failing everything, the call fails with "release has no .nro or archive asset".

The latest-asset path takes the first release the API returns (GitHub orders newest first) and
does **not** filter prereleases — `prerelease` is recorded on `ReleaseChoice` but not used as a
gate. The version list marks a choice as prerelease when the API flag is set *or* the tag
contains `-rc`, `-beta`, `-alpha` or `preview` (case-insensitive), and parses `published_at` into
epoch seconds for sorting/display.

**GitHub Atom fallback**: if the REST call yields nothing, `github_release_list_atom()` reads
`https://github.com/<o>/<r>/releases.atom` and extracts tags from `releases/tag/…` links, then
resolves the asset name per tag. Atom entries carry no digest, so `sha256` is empty and the
install proceeds without a hash gate.

**GitLab** is detected by the `https://gitlab.com/` prefix. `gitlab_project_path()` takes
everything before `/-/`, strips a trailing `.git`, and percent-encodes `/` as `%2F` for the API
path. `release_latest_asset()` and `release_list_assets()` then use the GitLab releases API
instead of GitHub's.

**Codeload archives** (`source/github.c`) are the last resort for a GitHub repo with no asset:
`https://codeload.github.com/<owner>/<repo>/zip/refs/heads/<branch>`. The branch defaults to
`main`; a `/tree/<branch>` suffix in the input URL overrides it (query string stripped). URLs
that already point at `/archive/`, `/releases/` or `codeload.` are passed through unchanged, so
pasting a direct archive URL works.

`github_repo_name()` produces a filesystem-safe name from a repo URL by replacing every
character outside `[A-Za-z0-9._-]` with `-`, rejecting `.`/`..`.

## README-derived descriptions

`source/readme.c` fills the description for entries whose catalogue text is empty (the
`readme_fallback` flag set for `test-repo.json` entries). The flow is cache-first:

1. Read `cache/readme/…`; if the cached text yields a description after `clean_markdown()`, use
   it and return without touching the network.
2. Otherwise split the repo URL into owner/repo, then try, in order: the entry's `branch` (unless
   it is `main`), `main`, `master`.
3. For each branch, try `README.md` then `readme.md` at
   `https://raw.githubusercontent.com/<owner>/<repo>/<branch>/<name>`.
4. On success, overwrite the cache file with the *cleaned* text, so subsequent loads skip both
   the network and the cleaning pass.
5. On total failure, write a single space to the cache file. That is a negative cache: the next
   run reads it, produces an empty description, and returns to the network only after the file is
   deleted.

`clean_markdown()` is a small line-oriented stripper: fenced code blocks are dropped, leading
`#`/`>`/`-`/`*`/spaces are trimmed, images are removed, `[text](url)` collapses to `text`,
`*`, `` ` ``, `_` and `|` are dropped, and newlines/tabs become single spaces. It is not a
Markdown parser and makes no attempt to be one.

## Related reading

- [Catalogues and manifests](catalogs.md) for the formats the cache validates against.
- [HTTPS client](networking.md) for transport, redirects and hashing.
- [Install and uninstall pipeline](install.md) for how the resolved URL is consumed.
