# The sdlpp backend: our own renderer, input and fonts, on lib_sdlpp and onyx_font

Status: design, agreed. Decisions:

- The new backend **replaces** the SDL3 backend once the examples have moved.
- **Text goes through Nuklear's own path** (an atlas behind `nk_user_font`).
- lib_sdlpp gets the small additions this backend needs (§3.6).
- Both event entries exist: `sdlpp::event` and raw `SDL_Event` (§3.1).
- A built-in default font is chosen at compile time (§3.4).
- The gallery uses system fonts, onyx_font's test fonts and its BIOS fonts (§6).

## 1. Why

- **Fonts.** The wrapper has none: the examples use the backend's debug font. onyx_font (through lib_sdlpp) loads
  TTF/OTF/TTC, **Windows .FON/.FNT bitmap fonts**, BIOS dumps and BGI stroke fonts, and caches glyphs in an atlas.
  The engines (`engines.md`) get their authentic fonts from this: Windows 3.11's MS Sans Serif and System are
  `.FON` files.
- **We own the backend.** Today's backend is Nuklear's demo `nuklear_sdl3_renderer.h`, which we can't patch (rule:
  no Nuklear patches). It keeps its state in `ctx->userdata`, owns the context, and fixes its behavior (text input
  area, no DPI scaling). Ours frees `ctx->userdata`, gives an **owning context** (review gap #12), and is C++
  throughout.
- **One ecosystem.** lib_sdlpp is the neutrino-cmake SDL3 wrapper. It shares the same SDL3 fetch, so there are no
  conflicting copies.

## 2. Requirements

- **R1.** The core `nuklearpp` target stays free of SDL and lib_sdlpp, as today. The backend is a separate target,
  `nuklearpp_sdlpp` (`nuklearpp::sdlpp`).
- **R2.** Everything the SDL3 backend does today keeps working: rendering with anti-aliasing and clipping, mouse,
  keyboard, wheel, text input, clipboard, double clicks, images (`nkx::…::texture`), system cursors.
- **R3.** Text is drawn by Nuklear: `nk_convert` turns text into textured triangles from a glyph atlas behind each
  `nk_user_font`. There is no separate text drawing in the backend.
- **R4.** No Nuklear patches. Configuration only through Nuklear's documented macros.
- **R5.** It is testable headless: SDL's software renderer on a surface, as the texture tests already do.

## 3. Shape

```
nuklearpp (core, unchanged)            nuklearpp_sdlpp (new)                    lib_sdlpp → SDL3, onyx_font
  nkx:: widgets, scopes, styles   ◄──  nkx::sdlpp::context  (owns nk_context)
  nkx::font_scope / nkx_font_scope          nkx::sdlpp::font     (onyx glyph_cache + atlas texture)
                                       nkx::sdlpp::texture  (images, nine-slices)
                                       nkx::sdlpp::system_cursors
```

### 3.1 `nkx::sdlpp::context`

```cpp
auto ui = nkx::sdlpp::context::create(renderer, {.window = &window});         // expected<unique_ptr<context>, string>
auto font = nkx::sdlpp::font::load(*ui, "MS Sans Serif.fon", 13);                // expected<font, std::string>
ui->set_font(*font);                                                             // the default font

// each frame
ui->begin_input();
while (auto e = sdlpp::event::poll()) ui->handle_event(*e);   // lib_sdlpp's event loop
ui->end_input();
// or, in an app with its own SDL loop (Warlords): ui->handle_sdl_event(const SDL_Event&)
draw(ui->ref());                                              // nkx::context_ref: unchanged UI code
ui->render();                                                 // nk_convert → atlas uploads → SDL_RenderGeometryRaw
```

- It owns the `nk_context` (init and free), the convert buffers, the renderer binding, and the clipboard and
  text-input state. It can't be moved, because Nuklear keeps pointers into it; it is created behind
  `std::unique_ptr` / `expected`.
- **Two event entries:**
  - `handle_event(const sdlpp::event&)` for lib_sdlpp's event loop;
  - `handle_sdl_event(const SDL_Event&)` for apps that poll SDL themselves.

  They have different names, so an `SDL_Event` can never silently pick the sdlpp overload through an implicit
  conversion (or the other way round). Both feed one translation function, so an event is never applied twice.
- `ref()` gives the `nkx::context_ref` that all wrapper code takes. `ctx->userdata` is left alone; our state lives in
  the object.
- Text input: SDL text input is started while a Nuklear text field has the keyboard (`nkx::wants_keyboard`), with
  the field's area for IME placement. It is stopped otherwise.
- Clipboard: Nuklear's `ctx->clip` callbacks call `sdlpp::clipboard`.
- DPI: a `scale` option multiplies the render output (`SDL_SetRenderScale`) and divides the mouse input. Fonts
  load at `size × scale` so text stays crisp. This needs only the window's pixel density.

### 3.2 Rendering

- **Vertex layout:** `nk_convert` writes `SDL_Vertex` directly: position at offset 0 (`R32G32_FLOAT`), color at 8
  (`R32G32B32A32_FLOAT`, which is SDL's `SDL_FColor`), UV at 24. No per-frame copy.
- **Draw commands:** each command (texture, clip rect, index range) becomes `SDL_SetRenderClipRect` +
  `SDL_RenderGeometryRaw` on Nuklear's buffers, with **16-bit indices**, Nuklear's default `nk_draw_index`, so the
  core configuration doesn't change. The backend calls SDL itself, as it does for the clip and scale: Nuklear's
  texture handles are the `SDL_Texture*` the images carry (`nkx::sdlpp::texture::native()`), and sdlpp's
  `render_geometry` takes only sdlpp types (`sdlpp::vertex`, `const sdlpp::texture&`) since 2026-11-22.
- **Untextured shapes:** `nk_convert_config::tex_null` gets a **null texture handle**, so shapes are drawn
  untextured (`SDL_RenderGeometryRaw` with a null texture uses the vertex colors). There is no white pixel to keep
  in each atlas.
- **Anti-aliasing:** shape and line AA on, as today, configurable.

### 3.3 Fonts: onyx glyph cache behind `nk_user_font`

```cpp
class font {                                             // nkx::sdlpp::font
public:
    static expected<font, std::string> load(context&, const std::filesystem::path&, float size, font_options = {});
    static expected<font, std::string> load(context&, std::span<const std::uint8_t>, float size, font_options = {});
    const nk_user_font& native() const;                  // what Nuklear uses; nkx::font_scope takes it
    float line_height() const;
};
struct font_options { int atlas_size = 1024; std::u32string_view precache = {}; char32_t fallback = U'?'; /* style: bold, italic ... */ };
```

- The cache is an onyx_font `glyph_cache<atlas_page>`. `atlas_page` is our `atlas_surface`: an RGBA buffer (white,
  alpha = coverage) plus the **changed region** since the last upload.
- `nk_user_font.width(text)` is the sum of `cache.get(cp).advance_x` over the UTF-8 code points. It uses the same
  numbers as `query`, so measured and drawn widths always agree. onyx's `measure_text` (with kerning) is not used
  for this.
- `nk_user_font.query(cp)` returns `uv` from `glyph.rect / atlas_size`, `offset = (bearing_x, ascent − bearing_y)`,
  `width/height` from the rect, and `xadvance = advance_x`. `query` may rasterize a new glyph during `nk_convert`,
  so the render step uploads changed regions **after** `nk_convert` and **before** drawing.
- `nk_user_font.height` is the font's line height, which drives Nuklear's automatic row heights.
- **One page per font.** Nuklear allows one texture per `nk_user_font`. onyx's cache opens a second page when the
  first is full, and a glyph there would be undrawable. Such glyphs are drawn as `fallback`, with a debug warning.
  `atlas_size` (default 1024²) bounds this. Latin, Cyrillic and Greek at UI sizes use a fraction of it.
- **Bitmap fonts** (`.FON`) are rasterized 1:1, and the atlas texture uses nearest scaling for them, so they stay
  pixel-exact. Vector fonts use linear scaling.
- **Kerning:** not in v1. `query` receives the next code point, so it can be added later.

### 3.4 The built-in default font (compile-time choice)

Examples and tests need a font without loading a file. The CMake option `NUKLEARPP_SDLPP_DEFAULT_FONT` becomes
the macro `NKX_SDLPP_DEFAULT_FONT`, and the context loads that font at creation (`context::default_font()`):

| Value | Font | Source |
|---|---|---|
| `bios8x16` (default) | VGA BIOS 8×16 | compiled into onyx_font (`onyx_font::bios_font_8x16()`), no file |
| `bios8x14`, `bios8x8` | EGA / CGA BIOS | likewise |
| `proggy` | ProggyClean 13 px | Nuklear's built-in font (`NK_INCLUDE_DEFAULT_FONT`), baked by Nuklear's font atlas into one texture |
| `none` | none | the application must call `set_font` before the first frame (a debug check says so) |

The BIOS fonts go through the same onyx glyph cache as any other font. ProggyClean goes through Nuklear's baker
instead (`nk_font_atlas`), which already produces an `nk_user_font` with `query` and one texture.

### 3.5 Core additions (nuklearpp, backend-free)

- `nkx::font_scope(ctx, const nk_user_font&)` / `nkx_font_scope(ctx, font) { … }` (named after the class, per the
  `nkx_x` ↔ `nkx::x` rule): `nk_style_push_font` / `nk_style_pop_font`, restored on every path. Inside a window or
  group it also recomputes the panel's minimum row height for the font (Nuklear computes it once, at the panel's
  start) and restores it. Any backend's fonts work, since they're plain `nk_user_font`. *(Done: phase 1.)*
- `nkx::set_font(ctx, const nk_user_font&)`: the default font (`nk_style_set_font`).
- `nkx::font_height(ctx)`: the current font's height, for computing row heights.
- Documentation: Nuklear keeps a pointer to the font, so it must outlive its use. The same rule applies to
  textures and cursors.

### 3.6 lib_sdlpp additions

Made in lib_sdlpp itself (a neutrino repository), instead of calling SDL behind its back:

- `renderer::render_geometry` overloads with **16-bit indices** (wrapping `SDL_RenderGeometryRaw`). They took
  `SDL_Vertex` then; since 2026-11-22 they take `sdlpp::vertex`, and the backend draws Nuklear's buffers with
  `SDL_RenderGeometryRaw` itself (§3.2).
- Constructing an `sdlpp::event` from a raw `SDL_Event`, if it doesn't exist (for `handle_sdl_event` to share the
  translation code).
- They are on lib_sdlpp's `master` (a1b7178), which neutrino-cmake fetches; `-DFETCHCONTENT_SOURCE_DIR_SDLPP=<path>`
  still builds a local checkout instead.

### 3.7 What moves from the SDL3 backend

| SDL3 backend today | sdlpp backend |
|---|---|
| `nk_sdl_init` / `nk_sdl_shutdown`, owned by Nuklear's demo code | `nkx::sdlpp::context` (ours) |
| `nk_sdl_handle_event` | `context::handle_event(const sdlpp::event&)` and `(const SDL_Event&)` |
| `nk_sdl_render` | `context::render()` |
| `nk_sdl_style_set_debug_font` | the compile-time default font (§3.4), or `nkx::sdlpp::font::load(...)` |
| `nkx::sdl3::texture` | `nkx::sdlpp::texture` (same API: `image()`, `sub_image()`, `nine_slice()`, `sub_nine_slice()`), on `sdlpp::texture` |
| `nkx::sdl3::system_cursors` | `nkx::sdlpp::system_cursors` on `sdlpp::cursor` |
| `sdl3_main.hh` (SDL main callbacks) | lib_sdlpp's `app/entry_point.hh` |

## 4. Build

- `neutrino_fetch_sdlpp()` from neutrino-cmake is called only when `NUKLEARPP_BUILD_SDLPP_BACKEND` is on (default
  ON; the SDL3 backend option stays until the switch).
- `NUKLEARPP_SDLPP_DEFAULT_FONT` (`bios8x16` / `bios8x14` / `bios8x8` / `proggy` / `none`) becomes the compile
  definition `NKX_SDLPP_DEFAULT_FONT` on the backend target.
- SDL3: both libraries use neutrino-cmake's guarded `SDL3.cmake`; whichever runs first creates `SDL3::SDL3`. Our
  shared build forces PIC around the fetch, so this must be checked in a `BUILD_SHARED_LIBS=ON` configuration.
- New transitive dependencies (backend only): onyx_font, onyx_image, euler, datascript (static). failsafe and
  expected are already ours.

## 5. Testing

1. **Fonts, pure:** the `width` sum equals the sum of `query` advances; UVs lie inside the atlas; the fallback is
   used for a glyph past a full page; changed regions are collected and cleared after upload.
2. **Rendering:** a frame on SDL's software renderer (`SDL_CreateSoftwareRenderer` on a surface) with a filled
   rect, a clipped label and an image. Read pixels: the rect color is where expected, text pixels appear inside
   the label's cell and not outside its clip.
3. **Input:** synthetic `SDL_Event`s (motion, button, double click, wheel, key, text) drive `nk_input_*`. The
   wrapper's own tests already cover what Nuklear does with them.
4. **Clipboard and text input:** start and stop follow `wants_keyboard`; copy and paste go through the clipboard
   (headless where SDL allows).
5. **Examples:** gallery, layout demo and basic run on the new backend; offscreen screenshots compared with the
   SDL3-backend shots.

## 6. Gallery fonts

A "Fonts" window with a font picker. Nothing is copied into this repository:

- **onyx_font's BIOS fonts** (8×8, 8×14, 8×16), compiled in.
- **onyx_font's test fonts**, loaded at run time from the fetched onyx_font sources through a compile-time path
  (`NUKLEARPP_ONYX_FONT_TESTDATA_DIR`, as the gallery already does for Nuklear's icons): `ARIAL.TTF`, `marlett.ttf`,
  `HELVA.FON`, `VGAOEM.FON`, `ROMANP.FNT`. They are Microsoft's fonts, kept in onyx_font's test data, so they are
  loaded where they are and never redistributed.
- **System fonts by path:** well-known locations per platform (`/usr/share/fonts`, `C:\Windows\Fonts`,
  `/System/Library/Fonts`). Each is listed if present; missing ones are skipped.

## 7. Implementation plan

Each phase ends with the full test suite in both trigger builds, and is committed separately.

| Phase | Deliverable |
|---|---|
| **1. Core fonts** (done) | `nkx::font_scope` / `nkx_font_scope`, `nkx::set_font`, `nkx::font_height`, with tests using a fake `nk_user_font` |
| **1b. lib_sdlpp** (done) | 16-bit-index raw geometry overloads and `SDL_Event` → `sdlpp::event` (§3.6), with tests in lib_sdlpp |
| **2. Target and context** (done) | `nuklearpp_sdlpp` target, `neutrino_fetch_sdlpp`; `nkx::sdlpp::context` (owning `nk_context`, input, clipboard, text input, render via `nk_convert` with null-texture shapes); tests on the software renderer, still using a debug or test font |
| **3. Fonts** (done) | `atlas_page` surface, `nkx::sdlpp::font` (load from path or bytes, `width` / `query`, uploads, fallback); pure tests plus a rendering test |
| **4. Textures and cursors** (done) | `nkx::sdlpp::texture`, `nkx::sdlpp::system_cursors`, ported with their tests |
| **5. Examples** (done) | basic, layout demo and gallery on the new backend; the gallery's Fonts window (§6); screenshots |
| **6. Switch** (done) | remove `nuklearpp_sdl3` and Nuklear's demo backend sources from the build; README; `NUKLEARPP_BUILD_SDL3_BACKEND` removed |

After phase 6 the engines plan (`engines.md`) continues, with real fonts for each look.
