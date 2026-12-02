---
type: "Reference"
title: "UI layer"
openwiki_generated: true
verified:
  - by: openwiki/0.9.0
    at: 2026-11-21T18:31:49.912Z
sources:
  - id: openwiki-source-393dd2d93ad36c6c1e318234
    resource: repo://source/main.c
  - id: openwiki-source-b7568f9902e588460c09e61c
    resource: repo://source/ui.c
  - id: openwiki-source-e711c5451f18b09605eb860d
    resource: repo://source/ui.h
generated: { by: "pi", at: "2026-11-21T18:31:49.912Z" }
---

# UI layer

The interface is a 1280×720 RGBA framebuffer drawn immediately each frame — there is no widget
tree, no layout engine and no retained scene graph. `main.c` owns every screen; `source/ui.c` owns
primitives.

## Rendering primitives

`ui.h` declares a 1280×720 surface and two functional groups: text/shapes, and image decoding.

```c
int  ui_init(Ui* ui, char* err, size_t err_size);   // plInitialize + shared font + framebuffer
void ui_begin(Ui* ui);                              // framebufferBegin
void ui_end(Ui* ui);                                // framebufferEnd
void ui_clear / ui_rect / ui_text / ui_text_wrap / ui_markdown_wrap / ui_text_truncated / ui_image
```

`ui_init()` takes the platform pieces the rest of the code never touches directly:

- `plInitialize(PlServiceType_User)` and `plGetSharedFontByType(PlSharedFontType_Standard)` —
  text uses the console's own font, so no font file ships in the binary and every system
  language's glyphs are available through the standard font.
- `stbtt_InitFont()` parses that shared font once into a heap `stbtt_fontinfo`.
- `framebufferCreate(…, UI_WIDTH, UI_HEIGHT, PIXEL_FORMAT_RGBA_8888, 2)` plus
  `framebufferMakeLinear()` — a double-buffered linear surface on `nwindowGetDefault()`.

Each screen wraps its drawing in `ui_begin()`/`ui_end()`. Because `ui_begin()` stores
`pixels = framebufferBegin(...)` and sets `active = pixels != NULL`, every drawing primitive
early-returns when the surface could not be acquired; a failed frame degrades to a blank frame
rather than a crash.

## Glyphs and text

`ui.c` keeps a global 256-entry glyph cache keyed by `(codepoint, pixel_height)`. A miss
rasterises with `stbtt_GetCodepointBitmap()` at the scale for that pixel height; when the cache
is full the oldest entry is evicted FIFO and its bitmap freed with `stbtt_FreeBitmap()`. There is
no per-size atlas and no subpixel positioning — text is blitted as alpha coverage over the
destination colour by `put_pixel()`, which clips to the 1280×720 bounds.

`utf8_next()` decodes UTF-8 inline and returns `'?'` for a malformed sequence, advancing one
byte. Text therefore never fails to render, and a broken catalogue string cannot desynchronise
the renderer.

Three wrapping helpers exist because different screens need different truncation policy:
`ui_text_wrap()` word-wraps up to `max_lines`, `ui_text_truncated()` ellipsises at a pixel width,
and `ui_markdown_wrap()` is used for README-derived descriptions (it understands the small
subset that `readme.c`'s cleaner leaves behind).

## Images and GIFs

- `ui_load_image(path, &pixels, &width, &height)` uses `stbi_info()` then `stbi_load(...4)` to
  force RGBA8 regardless of the source PNG/JPEG colour type. The caller owns the buffer.
- `ui_gif_load_memory(data, size, UiGif*)` uses `stbi_load_gif_from_memory()` to decode every
  frame plus per-frame delays into a single RGBA buffer; `ui_gif_free()` releases it.
- `main.c` wraps both: icons are downloaded to `cache/icons/<name>.img`, decoded and downscaled
  to `CARD_ICON_SIZE` (96×96) by `scale_icon()`, and cached in a 24-entry FIFO `g_icons` array
  keyed by package name.

Progress animations are fetched with the same mechanism, in `cache/assets/<gif>`, and fall back to
the binary-embedded `lisa_imai_gif` when the download fails. `progress_gif_begin()` chooses a
random one of the six per progress screen.

## Animated progress GIFs

The GIF is advanced from the draw calls rather than a timer thread: `draw_progress_gif()` compares
`svcGetSystemTick()` against `g_progress_gif_next_tick`, advances the frame and schedules the next
one from that frame's delay. `draw_loading()` and both progress screens call it, so the animation
only moves while a frame is being drawn.

## Screens

All screens are `draw_*` functions that read `g_*` globals and mutate nothing except animation
state. Screen selection is a set of boolean flags in `main.c`.

| Screen | Function | Content |
| --- | --- | --- |
| shop grid | `draw_shop_content()` | 3×2 cards (`VISIBLE_COLUMNS × VISIBLE_ROWS`) with icon, title, version, installed/update badges |
| shop list | `draw_shop_content()` | 8 rows (`LIST_VISIBLE_COUNT`) when list view is on |
| context menu | `draw_context()` | 4 items over the current card |
| versions | `draw_versions()` | 8 visible `ReleaseChoice` rows with age and prerelease marking |
| repository manager | `draw_repo_manager()` | 10 visible rows plus the log/test-repo entries |
| settings | `draw_settings()` | 6 rows: install path, proxy, button theme, ignore SHA, animations, clear cache |
| confirm | `draw_confirm()` | yes/no prompt for enable/disable/remove/delete-log |
| download / install / uninstall progress | `draw_download_progress()`, `draw_install_progress()`, `draw_uninstall_progress()` | title, step, themed bar, GIF |

Filtering and ordering live outside the drawing code: `rebuild_visible()` materialises
`g_visible` (an array of `HbPackage*`) from the filter (`all`, `updates`, `installed`,
`not-installed`), the search string, and the sort key (`name`, `author`, `updated`) with
`g_sort_reverse`. Grid and list share the same index space, which is why the selection step is
`VISIBLE_COLUMNS` in grid mode and `1` in list mode.

## Input

One loop reads both the pad and a USB keyboard (`hidInitializeKeyboard()` +
`hidGetKeyboardStates()`), then dispatches per screen. Pad directions and arrow keys are unified;
the loop adds key-repeat for held directions (400 ms initial delay, then 200 ms) and applies it to
navigation only, never to buttons.

Shop controls:

| Pad | Keyboard | Action |
| --- | --- | --- |
| A | Return / NumPadEnter | install selection, or the whole marked set |
| B | Escape | back / quit |
| X | X | context menu |
| Y | Delete | cycle filter |
| L | L | toggle mark |
| Minus | V | toggle grid/list view (persisted) |
| ZL | S | settings screen |
| StickL | — | search prompt (`SwkbdConfig`) |
| StickR | — | versions screen (release list) |

Within the repository manager the same physical buttons mean different things: A activates a
row, X deletes the catalogue log, L adds a test repository, R opens the add-repository prompt,
and B/ZR returns to settings — returning intentionally triggers `refresh_catalogs(false)` so the
shop reflects enable/disable changes.

`g_ignore_b` is the "swallow the next B" latch: it is set when a B press was consumed to close a
sub-screen or cancel a download, so the same press does not also exit the shop.

## Redraw policy

The loop only redraws when something changed (`changed` flag) or a screen was entered. Progress
screens redraw themselves from their own pumps (12 Hz for downloads, callback-driven for
extraction). `animations` in settings gates the GIF only; it does not change the redraw cadence.

## Related reading

- [Install and uninstall pipeline](install.md) for the progress screens' contract.
- [Overview](../overview.md) for the startup sequence that builds the first frame.
