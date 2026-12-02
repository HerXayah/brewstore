---
type: "Reference"
title: "Testing"
openwiki_generated: true
verified:
  - by: openwiki/0.9.0
    at: 2026-11-21T18:31:49.912Z
sources:
  - id: openwiki-source-ea70eb6c045047448e446296
    resource: repo://.gitignore
  - id: openwiki-source-aa39079db031f068b91246a2
    resource: repo://source/http.c
  - id: openwiki-source-600ac14dcb77568e132ceeee
    resource: repo://source/version.h
  - id: openwiki-source-c8515da16aea0c8e83130e1d
    resource: repo://tests/fixtures/oversize-catalog.json
  - id: openwiki-source-2074e44af8dda6c1a91131c0
    resource: repo://tests/fixtures/oversize.json
  - id: openwiki-source-49dc09c0a8dfa6afa82e0879
    resource: repo://tests/Makefile
  - id: openwiki-source-d761769f90b07350af04dd1d
    resource: repo://tests/test_catalog.c
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# Testing

There is exactly one test target and it runs on the host, not the console. It covers the pure
readers — catalogue, manifest, JSON helpers and the path predicate — which is why those modules
are free of `switch.h` and of any I/O beyond `fopen`.

## How it is built

`tests/Makefile`:

```make
CC      ?= gcc
CFLAGS  ?= -std=c11 -Wall -Wextra -Werror -g -O1 \
           -fsanitize=address,undefined -fno-omit-frame-pointer
CPPFLAGS += -I../source
SOURCES := ../source/manifest.c ../source/json_util.c ../source/path_safe.c ../source/catalog.c
```

- `-Werror` with `-Wall -Wextra` means the shared sources must stay warning-clean for a non-cross
  compiler too.
- ASan + UBSan + `-fno-omit-frame-pointer` are on by default, so an off-by-one in a token walk or
  a bad UTF-8 read fails the run rather than silently passing.
- `-O1 -g` keeps sanitizer stack traces readable.
- `CPPFLAGS` puts `../source` on the include path, so the tests compile the real
  `source/*.c` files — there is no second copy or stub of any reader.
- `make test` builds and then executes `./test_catalog`; `make clean` removes only the binary.

`tests/test_catalog` is gitignored.

## How assertions work

The harness is deliberately tiny — no framework, no fixtures library. `check(condition, name,
detail)` prints `PASS <name>` or `FAIL <name>: <detail>` to stderr, increments a counter, and
`main()` returns 1 if any check failed. Every check prints, so the output is also the coverage
report a reader can scan.

Fixtures are addressed through `-DFIXTURE_DIR` (default `fixtures`), so the binary runs from
`tests/`:

```sh
make -C tests && ./tests/test_catalog
```

## What the fixtures assert

| Fixture | Expectation |
| --- | --- |
| `legacy-packages.json` | one include, value `legacy-manifest.json` |
| `legacy-manifest.json` | one package, target normalised |
| `valid-catalog.json` | loads, `stripPrefix` normalised to `bundle/` |
| `wrong-schema.json` | rejected (`-1`) |
| `count-mismatch.json` | rejected (`-1`) — declared `count` vs array length |
| `missing-packages.json` | rejected (`-1`) |
| `missing-sha256.json` | loads with `skipped == 1` |
| `overlong-download-url.json` | loads with `skipped == 1` |
| `bad-target.json` | loads with `skipped == 1` |
| `legacy-manifest.json` via `catalog_load` | detected as legacy (`-2`) |
| `truncated.json` | non-zero |
| `empty.json` | rejected (`-1`) |
| `oversize-catalog.json` | rejected (`-1`) — 1 MiB + 1 byte |
| `duplicate-names.json` | `packages == 1 && skipped == 1` |
| `oversize.json` | manifest rejected — 256 KiB + padding |
| `truncated.json` / `empty.json` via `manifest_load` | rejected |

The two "oversize" fixtures are literal file sizes (1048577 and 266240 bytes), so the byte caps
are exercised end to end rather than by mocking a length.

Non-fixture checks in the same file:

- **Dynamic list growth**: 5000 packages pushed through `hb_list_push()`, then verified count,
  last element, and that `hb_list_free()` leaves `{NULL, 0, 0}`. This is the proof that
  `HbPackageList` outgrows the legacy 1024-entry array.
- **Path predicate**: `switch/example` accepted; `../evil`, `/absolute`, `a\b`, `a:b` rejected.

## What is not covered

Nothing else has host tests. In particular:

| Subsystem | Why untested |
| --- | --- |
| `zip.c` / `archive.c` | depend on minizip/zlib/lzma and write real directories; no harness exists |
| `http.c` | requires libnx `ssl*`/`socket*` services |
| `release.c` / `readme.c` | network + JSON over HTTP; fixture-based testing would need a transport seam |
| `repos.c` / `settings.c` | file I/O with fixed paths; only reachable through the app |
| `version.c` | pure and easy to test, but currently has no cases |
| `ui.c`, `main.c` | libnx services, framebuffer and input |

That gap is the main risk surface: the extraction and install pipeline is exactly where the
security invariants live, and it is verified only by reading the code and by running on hardware.

## Adding tests

Follow the existing shape:

1. Add a fixture under `tests/fixtures/` with a name that states the defect (`bad-target.json`),
   not a number.
2. Add the check in `tests/test_catalog.c` using `check(expression, "short description", detail)`.
3. If the module you need is not in `SOURCES`, add it — but only if it links without libnx. When
   it cannot (anything touching `switch.h`), the module needs a seam before it can be tested, and
   that seam should be a function pointer or a pure helper extracted into a header-only unit, not
   a stub copy of the source.

Prefer adding a pure helper (like `path_safe_relative`) over building a harness around a service
call. `version.c` is the obvious next candidate: `version_is_newer()` is pure, already has
documented return semantics, and its prerelease comparison is intricate enough to deserve
fixtures.

## Related reading

- [Catalogues and manifests](architecture/catalogs.md) for the semantics each fixture pins.
- [Extraction safety](architecture/extraction-safety.md) for the untested invariants.
- [Coding conventions](conventions.md) for the buffer and error patterns the tests assume.
