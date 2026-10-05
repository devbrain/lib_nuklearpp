# Drawing engines: whole looks (Windows 3.11, 95, Mac OS, Amiga) for unchanged widget code

Status: design, for review. Nothing here is implemented yet.

## 1. Goal

An **engine** gives every widget a complete look, for example Windows 3.11, without new widget functions. The
application keeps calling `nkx::button(ctx, "OK")`, `nkx::checkbox(...)` and `nkx::window(...)`. Applying an engine to
the context, or to a single window, changes how those widgets are drawn.

Requirements:

- **R1. No change to calling code.** No per-engine widgets (`nk_windows_311_button`) and no extra arguments.
- **R2. Behavior is unchanged.** Clicks, triggers, repeat, disabled and read-only windows, identities and the result
  structs stay exactly as they are. An engine changes pixels only.
- **R3. No Nuklear patches**, Nuklear's demo backends included (see the memory rule *no-nuklear-patching*).
- **R4. Engines are opt-in and local.** Without an engine, everything draws as today. An engine can be applied to
  the whole context, or to one window through the existing whole-style swap.
- **R5. Backend split.** The engine description lives in the core. Turning its pixels into a texture is a backend
  job (the sdlpp backend first).

Non-goals for the first version:

- Keyboard focus visuals (dotted focus rectangles, a default button's ring). Nuklear has no keyboard focus for
  buttons.
- Tiled backgrounds (checkered scrollbar tracks, desktop patterns) inside window chrome (see §4.3).
- Fonts. The engines work with any font, but authentic looks need bitmap fonts (MS Sans Serif/System, Chicago,
  Topaz). Font support is planned separately (§11, phase 6).

## 2. How Nuklear draws, and what that allows

- Every widget is drawn from `ctx->style`, one struct per widget kind (`nk_style_button`, `nk_style_toggle`, ...).
- Each visual state (normal / hover / active, focused or unfocused window) has a **style item**: a color, an image,
  or a **nine-slice**. A nine-slice is an image whose corners keep their size while the edges and center stretch.
  A 3D bevel is exactly a nine-slice.
- **Window chrome** (title bar, its close and minimize buttons, frame, resize grip), window and group scrollbars,
  popup frames, text edits and properties are drawn inside Nuklear (`nk_begin`, `nk_end`, `nk_do_edit`, ...) with
  no hook. The only way to restyle them is the style.
- **Leaf widgets** (buttons, toggles, selectables, sliders, progress bars, combo, menu and tree headers, labels) are
  placed through the wrapper, which already observes their bounds and state (`detail::observe_widget`). The wrapper
  can draw them itself.
- **Zero alpha.** Nuklear skips fills, rectangle outlines, filled circles and triangles, and text whose color has
  alpha 0. It does **not** skip lines, circle outlines or images. Button images are drawn with a hard-coded white
  tint. This matters for §5.
- **Free slots.** These style structs have a `nk_handle userdata` that Nuklear only passes to the widget's
  `draw_begin` / `draw_end` callbacks, and only when those are set:
  - `nk_style_button`, used by `style.button`, `contextual_button` (menu items), `menu_button`, `combo.button`,
    the scrollbar and property arrow buttons, the window header buttons and the tree's tab and node buttons;
  - `nk_style_toggle` (`checkbox`, `option`), `nk_style_selectable`, `nk_style_slider`, `nk_style_knob`,
    `nk_style_progress`, `nk_style_scrollbar` (`scrollh`, `scrollv`) and `nk_style_property`.

  `nk_style_from_table` (and so `nkx::set_theme`) resets every one of them to null.
- **`ctx->userdata` belongs to the backend.** It is copied into every draw command. The sdlpp backend leaves it
  null, but other backends (Nuklear's demo ones among them) keep their own state there. The core can't use it.

## 3. What an engine is

An engine has three parts:

1. **An atlas recipe.** It is pixel art drawn by code into an RGBA buffer (`nkx::pixmap`), not loaded from files:
   bevel pieces, checkbox and radio boxes and marks, arrow boxes, title bar pieces, the resize grip. There are no
   assets to ship, the palette can be changed, and it can be drawn at an integer scale (1×, 2×) for HiDPI.
2. **A style.** A complete `nk_style` whose style items are nine-slices and images in the atlas, plus colors and
   metrics (padding, spacing, border widths, rounding 0, scrollbar size) and header layout (`header.align`,
   `close_symbol`, `minimize_symbol`). This covers everything Nuklear draws itself.
3. **Painters (optional, per widget kind).** Functions that draw a leaf widget from its observed state, for details
   style can't express: pressed text offset, embossed disabled text, exact Win3.1 button corners, tree +/- boxes.
   A missing painter means "use the style".

An engine without painters is a pure skin. Painters are added one widget kind at a time.

## 4. Storage: riding on the context's style

### 4.1 Where the engine pointer lives

The engine pointer is stored in the **`userdata` of the style struct that draws each widget kind**:

| Widget (wrapper function) | Reads the engine from |
|---|---|
| `nkx::button`, `nkx::color_button` | `style.button.userdata` |
| `nkx::menu_item` (menus, context menus, dropdown content) | `style.contextual_button.userdata` |
| `nkx_menu` header | `style.menu_button.userdata` |
| `nkx::checkbox` | `style.checkbox.userdata` |
| `nkx::radio` | `style.option.userdata` |
| `nkx::selectable` | `style.selectable.userdata` |
| `nkx::slider` | `style.slider.userdata` |
| `nkx::knob` | `style.knob.userdata` |
| `nkx::progress` | `style.progress.userdata` |
| `nkx::combo`, `nkx_dropdown` header | `style.combo.button.userdata` (the combo's own struct has no slot) |
| `nkx_tree*` header | `style.tab.node_maximize_button.userdata` (same reason) |
| `nkx::label`, `nkx::label_wrap`, `nkx::image` | `style.button.userdata` (there's no text style slot) |

Applying an engine writes the engine's style (§3.2) into `ctx->style`, with those slots pointing at the engine.

Semantics that follow:

- **Per window, for free.** `nkx_style_override(nkx::style(ctx), engine.style()) { window... }` swaps the painters
  along with the images and colors. This already works today for whole-style skins.
- **Per widget kind.** A slot left null makes that widget kind draw through the style alone. Overriding a whole
  struct in a scope (`nkx_style_override(nkx::style(ctx).button, plain_button)`) gives plain Nuklear buttons inside
  the scope, which is the natural meaning of replacing the button style.
- **Themes reset it.** `nkx::set_theme` / `nkx::set_style_colors` zero the slots, so the result is plain Nuklear.
  The docs will say so.
- **Lifetime.** The engine (and its texture) must outlive every style that points at it: the same rule as for
  textures and loaded cursors.
- **Ownership of the callbacks.** The wrapper owns `draw_begin` / `draw_end` of those structs while an engine is
  applied. An application setting its own would get the engine pointer as `userdata`. Documented. Neither Nuklear
  nor the wrapper sets them today.

### 4.2 Type safety

A `nk_handle` is a `void*` or an `int`, so the wrapper keeps the pointer behind one accessor:

```cpp
namespace nkx::detail {
    [[nodiscard]] const engine* engine_in(const nk_handle& slot) noexcept;  // null: none
    void set_engine(nk_style&, const engine*) noexcept;                     // fills the slots above
}
```

Only `set_engine` writes the slots, and only `engine` objects are stored there.

### 4.3 What stays style-only

Window chrome, scrollbars, popup frames, group borders, edit fields and properties. For those the engine's style
uses nine-slices and images. Known approximations, inherent to style-only drawing:

- A pattern can't be tiled: a nine-slice stretches its center. Checkered tracks become solid.
- The title bar has the buttons Nuklear has: close and minimize, one symbol each, left or right. Win3.11's
  system-menu box plus minimize/maximize, or the Amiga's depth gadgets, are approximated (§9.4).
- Edit fields have no pressed or disabled emboss.

## 5. Painting a leaf widget

### 5.1 Technique: Nuklear does the behavior, invisibly; the engine draws

For a widget whose slot holds an engine with a painter:

1. The wrapper makes that widget's style invisible for the call, with a `style_scope`: every style item becomes
   `nkx::item_hide`, and text, border and symbol colors get alpha 0.
2. It calls Nuklear's **text-only** variant of the widget, e.g. `nk_button_text(c, " ", 1)`, whatever the content
   is. Behavior doesn't depend on content, and the text variant never draws an image or line that alpha 0 can't
   suppress (§2).
3. It reads the state as today (`observe_widget`): bounds, hovered, active, entered, left, plus the widget's
   value (checked, selected, slider position).
4. It calls the painter with an `nkx::canvas` on the window and a **look** struct describing what to draw.

So behavior is Nuklear's own and tested once (R2), and painters are pure drawing. Results are unchanged.

### 5.2 Painter interface

```cpp
namespace nkx {
    /// What every painter gets about the widget's situation
    struct widget_look {
        struct nk_rect bounds;   ///< the widget's cell, screen coordinates
        bool hovered;
        bool pressed;            ///< the left button went down on it and is held
        bool disabled;           ///< nkx_disabled, or a read-only window (a popup open over it)
        bool window_focused;     ///< its window is the focused one
    };

    struct button_look : widget_look {
        std::string_view text;
        const nk_image* image;   ///< or null
        std::optional<symbol> sym;
        detail::icon_position icon;   ///< where the image or symbol goes
        flags<align> align;
        enum class kind { push, menu_item, menu_header, combo_arrow } role;
    };

    struct toggle_look : widget_look { std::string_view text; bool checked; bool radio; bool box_right; flags<align> align; };
    struct selectable_look : widget_look { std::string_view text; bool selected; const nk_image* image; std::optional<symbol> sym; detail::icon_position icon; flags<align> align; };
    struct slider_look : widget_look { float fraction; /* 0..1 */ };
    struct progress_look : widget_look { float fraction; bool editable; };
    struct header_look : widget_look { std::string_view text; bool open; enum class kind { combo, tree_tab, tree_node, menu } role; const nk_image* image; };
    struct text_look : widget_look { std::string_view text; flags<align> align; nk_color color; bool wrap; };

    /// An engine: style plus optional painters. Painters receive the engine, so one painter set serves several
    /// palettes (Win3.11 grey vs. a custom palette).
    struct engine {
        nk_style style;                    ///< complete, images pointing into the uploaded atlas
        engine_palette palette;            ///< colors the painters use
        engine_metrics metrics;            ///< bevel widths, text offsets, glyph sizes
        void (*paint_button)(const engine&, const canvas&, const button_look&) = nullptr;
        void (*paint_toggle)(const engine&, const canvas&, const toggle_look&) = nullptr;
        void (*paint_selectable)(const engine&, const canvas&, const selectable_look&) = nullptr;
        void (*paint_slider)(const engine&, const canvas&, const slider_look&) = nullptr;
        void (*paint_progress)(const engine&, const canvas&, const progress_look&) = nullptr;
        void (*paint_header)(const engine&, const canvas&, const header_look&) = nullptr;
        void (*paint_text)(const engine&, const canvas&, const text_look&) = nullptr;
        nk_image atlas;                    ///< for painters that blit atlas pieces
    };
}
```

Plain function pointers: the struct is copyable and has no allocation or virtual dispatch. Painters reach palette,
metrics and atlas through the engine.

### 5.3 Per-widget mapping

| Wrapper | Nuklear call for behavior | Made invisible | Look |
|---|---|---|---|
| `button`, `color_button` | `nk_button_text(" ")` | `button.{normal,hover,active}`, `border_color`, `text_*` | `button_look{push}`; `color_button` passes the color via `image=null, text=""` + a `swatch` field |
| `menu_item` | `nk_menu_item_text(" ")` | `contextual_button.*` | `button_look{menu_item}` |
| `nkx_menu` header | `nk_menu_begin_text(id, " ")` | `menu_button.*` | `header_look{menu}` |
| `checkbox` / `radio` | `nk_checkbox_text` / `nk_radio_text` with `" "` | `checkbox` / `option` items, cursors, text | `toggle_look` |
| `selectable` | `nk_selectable_text(" ")` | `selectable.*` | `selectable_look` |
| `slider` | `nk_slider_*` | `slider.*` (bar colors, cursor items) | `slider_look` |
| `progress` | `nk_progress` | `progress.*` | `progress_look` |
| `combo` / `nkx_dropdown` header | `nk_combo_begin_text(" ")` | `combo.*`, `combo.button.*` | `header_look{combo}` |
| `nkx_tree*` header | `nk_tree_*push*` with the real title (the identity hash uses the site, not the text; text alpha 0) | `tab.*`, tab and node buttons | `header_look{tree_tab/node}` |
| `label`, `label_wrap`, `image` | none: placed with `nk_widget` / `nk_spacing` | n/a | `text_look` (images: no painter in v1) |

Edge cases to keep:

- **Clipped widgets.** Nuklear returns early for widgets outside the clip. The wrapper skips the painter when the
  cell is invisible (`nk_widget` state `NK_WIDGET_INVALID`).
- **Text.** Painters draw text with the style's font through `nkx::canvas::text`. Clipping uses the canvas
  `clip()` scope.
- **Disabled.** `widget_look::disabled` is true inside `nkx_disabled` or when the window is read-only. Painters
  choose the look, e.g. Win3.11 grey text, Win95 embossed text.
- **Trees.** Their identity hash uses the source site and seed, never the title (checked in `tree.hh`), so passing
  the real title with transparent text is safe and keeps any title-based behavior.

## 6. Atlas: `nkx::pixmap`

A small core raster type, with no backend dependency:

```cpp
class pixmap {                        // RGBA8, row-major
public:
    pixmap(int width, int height, nk_color fill = {0,0,0,0});
    void set(int x, int y, nk_color c);
    void fill(rect r, nk_color c);
    void frame(rect r, nk_color c);                         // 1 px outline
    void bevel(rect r, nk_color hi, nk_color lo, int width); // hi top+left, lo bottom+right
    void pattern(rect r, nk_color a, nk_color b);           // checkerboard
    void glyph(int x, int y, std::span<const std::string_view> rows, nk_color c); // "#..#" art
    [[nodiscard]] std::span<const std::uint8_t> rgba() const;
    [[nodiscard]] int width() const, height() const;
};

struct atlas_piece { std::string_view name; rect region; nine_slice_margins margins; }; // margins 0: plain image
struct atlas { pixmap pixels; std::vector<atlas_piece> pieces; };
```

An engine recipe is a function `atlas build_atlas(const engine_palette&, int scale)` plus
`void build_style(nk_style&, const engine_palette&, const engine_metrics&, image_lookup)`. Here `image_lookup` maps
a piece name to the `nk_image` / `nk_nine_slice` of the uploaded texture.

Backend (sdlpp):

```cpp
auto win311 = nkx::sdlpp::load_engine(renderer, nkx::engines::windows311());   // expected<engine_instance, std::string>
win311->apply(ctx);                                     // the whole context
nkx_style_override(nkx::style(ctx), win311->style()) { … }  // one window
```

`engine_instance` owns the texture (nearest-neighbor scaling) and the `engine`. It can't be moved, because styles
point at it. Uploading uses `nkx::sdlpp::texture::from_pixels`.

## 7. Applying engines

- `instance.apply(ctx)`: copies the engine's style into `ctx->style` (font kept), slots set (§4.1).
- `instance.style()`: the complete style, for `nkx_style_override` around a window.
- `nkx::detail::engine_in(...)`: what widgets read. It is a pointer load and a null check per widget.
- Removing an engine: `nkx::set_theme(ctx, ...)`, or restore a saved style.

## 8. Testing

1. **No engine, no change.** The whole existing suite runs unchanged. It is the regression guard for R1/R2.
2. **Invisibility.** With an engine whose painters record calls, a frame contains no visible command from the
   Nuklear call: every emitted command has alpha 0, or none is emitted.
3. **Behavior parity.** For each painted widget, the same input script gives identical results with and without
   an engine (clicks, toggles, values, repeat, disabled, popup-blocked, press-trigger build).
4. **Look contents.** A recording engine checks each look struct: bounds, hovered/pressed transitions,
   checked/selected, fraction, text, icon position, disabled.
5. **Per window.** An engine applied in one window doesn't reach the next. A theme removes it.
6. **Pixmap.** Pixel tests for `bevel`, `frame`, `pattern`, `glyph`, and the atlas layout (no overlaps).
7. **Screenshots.** A gallery "Engines" window renders the same widgets under each engine. Offscreen screenshots
   are checked by eye, as for the other demos.

## 9. The first engine: Windows 3.11

### 9.1 Palette

`face C0C0C0`, `face_hi FFFFFF`, `face_lo 808080`, `frame 000000`, `text 000000`, `text_disabled 808080`,
`caption 000080` (active) / `FFFFFF` (inactive, black text), `highlight 000080` + white text, `field FFFFFF`,
`desktop 008080`. These are the values of Warlords' `win31_palette.hh`, and can be overridden.

### 9.2 Style-only parts

| Element | Win3.11 look | How |
|---|---|---|
| Window body | grey face, 1 px black frame + thick border | nine-slice `window` (frame + border), `border = 0` |
| Title bar | navy (focused) / white (other), centered title | header items `active` / `normal`, `header.label_*`, `align` |
| Header buttons | grey arrow boxes on the right | `close_button` / `minimize_button` items = box images; `minimize_symbol = triangle_down`, `close_symbol = x` (approximation, §9.4) |
| Scrollbars | grey track, raised arrow boxes and thumb | track color, `inc/dec_button` images, `cursor_*` nine-slice |
| Edit / property | white field, 1 px sunken bevel | nine-slices |
| Resize grip | diagonal lines | `window.scaler` image |
| Menu bar / popups | white, black frame | `contextual_border_color`, `menu_border_color`, items |
| Tooltip | light yellow, black frame | colors |
| Group border | 1 px dark grey | `group_border_color` |

### 9.3 Painters

| Painter | Win3.11 drawing |
|---|---|
| button | black 1 px outline with cut corners; 2 px raised bevel (white / dark grey); pressed: bevel inverted to 1 px, content offset 1 px down-right; disabled: grey text; image/symbol beside text per `icon` |
| toggle | checkbox: white 13 px box, black frame, `X` when checked; radio: white circle, black dot; disabled: grey box and text |
| selectable | selected: navy row, white text |
| slider | sunken 4 px track, raised 10 × 20 thumb |
| progress | sunken frame, navy fill, centered percent text |
| header (combo) | white field + raised arrow box on the right |
| header (tree) | `+` / `−` boxes, dotted lines omitted in v1 |
| header (menu) | menu bar item: navy highlight when open/hovered |
| text | `disabled`: grey (Win3.11 has no emboss) |

### 9.4 Approximations (accepted for v1)

- Close is a box with `x` on the right. Win3.11 closes through the system-menu box on the left, which Nuklear's
  header can't show alongside right-hand buttons.
- No checkered scrollbar track (§4.3).
- No focus rectangle or default-button ring.
- The font is whatever is loaded until fonts exist.

## 10. Warlords migration (after phase 5)

This covers the look. The widgets Warlords built by hand (menu bar, modal layer, message boxes, dialogs, tabs,
list rows, folder picker) move to the toolkit, and the whole order is in `toolkit.md` §10.

| Warlords today | After |
|---|---|
| `nuklear/win31_skin.cc` (`apply_win31_skin`) | `win311->apply(ctx)` |
| `nuklear/win31_palette.hh` | `nkx::engines::windows311_palette` (or pass Warlords' palette to the recipe) |
| `widgets/button.hh` (`button_label`, `disabled_button_label`) | `nkx::button` inside `nkx_disabled` |
| `widgets/vslider.hh` | `nkx::slider` (a vertical slider is a separate wrapper question) |
| `widgets/group_box.hh`, `bevel_frame.hh` | stay. They draw frames around arbitrary areas; they could become `nkx::engine` helpers later (`bevel(canvas, rect, kind)`) |
| `widgets/tab_strip.hh`, `list_row.hh` | the toolkit's tabs and list view (`toolkit.md` §10); this engine paints them |
| `widgets/caption_overlay.hh` | this engine's title bar buttons, if it paints the title bar (open question 5); else it stays |
| `widgets/marble_panel.hh` | stays. It is game-specific |

## 11. Implementation plan

Each phase ends with a full test run in both trigger builds and is committed separately.

| Phase | Deliverable | Tests |
|---|---|---|
| **1. Pixmap** | `nkx::pixmap` (core): fill, frame, bevel, pattern, glyph; `atlas` with named pieces; `nkx::sdlpp::texture::from_pixmap` | pixel tests, piece lookup |
| **2. Engine core** | `nkx::engine`, look structs, `detail::engine_in` / `set_engine`; the invisible-call helper; **button** as the first painted widget; `engine_instance` (sdlpp) with `apply` / `style` | §8 items 1–5 for button, with a recording engine |
| **3. Painted widgets** | menu item, checkbox, radio, selectable, slider, progress, combo/dropdown header, menu header, tree header, label (disabled text), one at a time | §8 items 2–4 for each |
| **4. Windows 3.11 engine** | atlas recipe, style (§9.2), painters (§9.3), palette override | atlas layout test, smoke frame with every widget |
| **5. Gallery** | "Engines" window: one widget sample, an engine combo (None / Windows 3.11), per-window application shown beside a plain window | screenshots |
| **6. Fonts** (separate design) | done: `nkx::sdlpp::font` (docs/design/sdlpp_backend.md) and `nkx::font_scope`; left: per-engine default font | own tests |
| **7. Warlords** | migration per §10 | Warlords' own screens |
| **8. More engines** | Windows 95, Mac OS (System 7 / Platinum), Amiga Workbench 3, reusing phases 1–3 | per engine: atlas + smoke + screenshots |

Rough sizes: phase 1 ~300 lines, phase 2 ~400, phase 3 ~600, phase 4 ~500 (the atlas art is most of it), phase 5
~150.

## 12. Open questions

1. Should engines also provide a **desktop background** for the SDL clear color (Win3.11 teal), or leave that to
   the app?
2. **Scale.** Integer scales only (crisp pixels), or also fractional with linear filtering?
3. **Vertical slider.** Warlords has one. Should the wrapper get `nkx::slider(ctx, {.vertical = true}, ...)` (custom
   behavior, since Nuklear has no vertical slider) as part of this work, or later?
4. Should painters be allowed for **groups** (frame around a group), via the wrapper drawing after `nk_group_end`?
   Nuklear draws the group border itself; the engine would set the border to transparent and paint its own.
5. **Header buttons.** Accept the `x`-box approximation, or have the engine draw the title bar itself? That would
   need the window's header to be invisible plus a painter after `nk_begin`; it is possible, since the wrapper
   wraps `nk_begin`.
