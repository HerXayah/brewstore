---
type: "Reference"
title: "Module map"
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
  - id: openwiki-source-3dd8b20ddf07f1c44bd9dc48
    resource: repo://source/github.c
  - id: openwiki-source-aa39079db031f068b91246a2
    resource: repo://source/http.c
  - id: openwiki-source-05817a070f3dc79575eb99b6
    resource: repo://source/json_util.c
  - id: openwiki-source-5d4a11d432581512eff7d6cf
    resource: repo://source/json_util.h
  - id: openwiki-source-393dd2d93ad36c6c1e318234
    resource: repo://source/main.c
  - id: openwiki-source-1262c4d9fdc8f571dfb49fb5
    resource: repo://source/manifest.c
  - id: openwiki-source-d9f77e6bb807abead0846b04
    resource: repo://source/readme.c
  - id: openwiki-source-ed991791f16896045269f45c
    resource: repo://source/release.c
  - id: openwiki-source-b02050c17d1c8cce42412a11
    resource: repo://source/settings.c
  - id: openwiki-source-b7568f9902e588460c09e61c
    resource: repo://source/ui.c
  - id: openwiki-source-e711c5451f18b09605eb860d
    resource: repo://source/ui.h
  - id: openwiki-source-82b0283d848e07b01bc22af6
    resource: repo://source/zip.c
  - id: openwiki-source-b43083511e2089c91be58199
    resource: repo://source/zip.h
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# Module map

The program is one binary built from sixteen translation units plus two vendored single-header
libraries. `main.c` is by far the largest (≈3800 lines) and owns the application: UI screens,
input, catalogue orchestration, install/uninstall and the global state. Every other module is a
narrow, testable helper with an explicit header contract.

```
                       ┌──────────────┐
                       │    main.c    │  screens, input, install, uninstall, state
                       └──────┬───────┘
        ┌───────────┬─────────┼─────────┬───────────┬──────────┬──────────┐
     catalog     manifest   release   readme      repos     shortcuts  settings
        │           │         │         │           │
        │        json_util ───┴─────────┘           │
        │           │                                │
     path_safe      │                                │
        │           │                                │
    zip / archive   │                                │
                    │                                │
                 github ────────── http ─────────────┘  (proxy prefix only)
                                     │
                                   ui, version  (leaf helpers)
```

Arrows mean "includes". There is no dependency cycle: `json_util` and `path_safe` sit at the
bottom, `http`/`github` above them, format-specific readers above that, and `main.c` on top.

## Responsibilities

| Unit | Owns | Notes |
| --- | --- | --- |
| `main.c` | application state machine, catalogue merge, install/uninstall, state files, migrations | ~40 screen draw functions + one `main()` loop |
| `catalog.c` | current `catalog.json` schema 1 reader | returns `0 / -1 / -2`; skips bad entries |
| `manifest.c` | legacy `packages.json` + `include` reader | fails whole file; derives defaults |
| `json_util.c` | jsmn helpers: object/array lookup, strict vs truncating string decode | the only place `\uXXXX` is decoded |
| `jsmn.h` | vendored JSON tokeniser | consumed only through `json_util.h` |
| `path_safe.c` | the single "may we write this path" predicate | used by zip, archive, manifest, catalog |
| `zip.c` | zip extraction plus generic path helpers (`path_mkdirs`, `path_remove_tree`, `path_copy_file`) | header doubles as the file-utilities header |
| `archive.c` | tar, tar.gz, tar.xz extraction and format dispatch | three-pass tar walker |
| `http.c` | HTTPS GET over the console SSL service, streaming SHA-256, proxy prefix | no HTTP library; one connection per GET |
| `github.c` | GitHub URL parsing: repo owner/repo, codeload archive URL, safe repo name | pure string logic, no I/O |
| `release.c` | release asset discovery for GitHub and GitLab | GitHub REST, then Atom fallback; GitLab API |
| `readme.c` | README-derived description with cache | fetches `README.md`/`readme.md` on main, master, branch |
| `repos.c` | `repos.json` load/save/add/remove | at most 8 https catalog URLs |
| `settings.c` | `settings.json` typed reader/writer and validators | parses by hand with jsmn, no `json_util` |
| `shortcuts.c` | `sdmc:/switch/shortcuts.txt` block add/remove | preserves manual lines |
| `version.c` | semver-ish comparison `version_is_newer` | prerelease-aware, returns 0 on unparseable |
| `ui.c` | framebuffer, shared-font text rendering, PNG/JPEG/GIF loading | immediate mode; no widget layer |

## Dependency rules worth keeping

- **Format readers never touch the network.** `catalog.c` and `manifest.c` only read files.
  Fetching is `main.c`'s job (`fill_cache`), which is what makes the readers testable on a host
  and keeps cache validation independent of transport.
- **Extractors never decide policy.** `zip.c` and `archive.c` receive `target` and
  `strip_prefix`; the install-target guards (`sdmc:/`, `sdmc:/switch`) live in `main.c`.
- **`http.c` is the only unit that opens sockets.** `readme.c` and `release.c` build a URL and
  call `http_download`. Adding a network feature means composing `http_download`, not writing a
  second client.
- **`json_util.c` is the only JSON string decoder.** Two decoders exist on purpose:
  `json_token_string()` truncates silently for fields where a too-long value should degrade,
  and `json_token_string_strict()` fails so a catalogue can reject the entry instead of
  shipping a clipped URL.
- **`settings.c` deliberately bypasses `json_util.c`.** It includes `jsmn.h` directly and walks
  tokens by hand, because the settings file is tiny, fixed-shape and must never fail the app
  over an unknown key.
- **`github.c` has no I/O**, so URL-shape bugs are pure-function bugs. `http.c` re-exports
  `http_github_archive_url()` as a thin wrapper, which exists only so callers that already use
  the HTTP module do not have to include `github.h`.
- **`ui.h` is the only place `switch.h` types (Framebuffer, PlFontData) appear** in a header.
  Everything else keeps platform types out of its interface except `http.c`/`ui.c`
  implementations.

## Vendored code

`source/jsmn.h`, `source/stb_image.h` and `source/stb_truetype.h` are third-party single-header
libraries, included by exactly one unit each (`json_util.c`, `ui.c`, `ui.c`). `jsmn.h` is
configured with `JSMN_STRICT` and `JSMN_STATIC` in `json_util.h`, and `settings.c` repeats
those defines before its own include. Do not edit vendored headers; wrap them instead.

`assets/*.gif` are the six progress animations, compiled into the binary as `lisa_imai_*_gif`
symbols by the Makefile's binary-data rules and used as the offline fallback when the same-named
GIFs cannot be fetched into `cache/assets`.

## Where to add code

- New catalogue field → `HbPackage` in `manifest.h`, both readers, then the consumer in
  `main.c`.
- New archive format → `archive_is_archive()` + one branch in `archive_extract()`, reusing
  `tar_walk`/`zip_extract` structure.
- New screen → a `draw_*` function plus a branch in the `main()` loop; state lives in the
  `g_*` globals at the top of `main.c`.
- New persisted setting → `AppSettings`, `settings_load`/`settings_save`, and a row in
  `draw_settings()`.

## Related reading

- [Data model and on-SD state](data-model.md)
- [Coding conventions](../conventions.md)
