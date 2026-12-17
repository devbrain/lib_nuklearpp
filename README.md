# Nuklear++ — a modern C++20 wrapper for Nuklear

A C++20 wrapper for the [Nuklear](https://github.com/Immediate-Mode-UI/Nuklear) immediate-mode GUI (pinned to
v4.13.3), with an optional [lib_sdlpp](https://github.com/devbrain/lib_sdlpp) backend, built with [neutrino-cmake](https://github.com/devbrain/neutrino-cmake).

New to Nuklear or to immediate-mode GUIs? Start with [the tutorial](docs/tutorial/README.md): sixteen short
chapters, each a small program you can run, from a first window to a complete notepad.

```cpp
#include <nuklearpp/nuklearpp.hh>

void draw(nkx::context_ref ctx, App& app) {
    nkx_window(ctx, "Settings", {50, 50, 360, 300},
               nkx::window_flags::title | nkx::window_flags::border | nkx::window_flags::movable) {
        nkx_row(ctx, 25, nkx::px(80), nkx::fill, nkx::px(50)) {           // label | slider fills | value
            nkx::label(ctx, "Volume");
            nkx::slider(ctx, app.volume, 0, 100, 1);
            nkx::label(ctx, {.align = nkx::align::right}, nkx::fixed(app.volume, 0));
        }
        nkx_row(ctx, 25, 2) {
            nkx::checkbox(ctx, app.mute, "Mute");
            nkx::combo(ctx, app.device, app.device_names);
        }
        nkx_row(ctx, 30, 2) {
            if (nkx::button(ctx, "Apply")) app.apply();
            if (const auto reset = nkx::button(ctx, "Reset"); reset) app.reset();
            else if (reset.hovered) nkx::tooltip(ctx, "Restore the defaults");
        }
    }
}
```

## Principles

- **Two prefixes, two layers.** `nk_` (functions, `struct nk_rect`, `nk_color`, ...) is Nuklear's C API, used as it is.
  `nkx::` is the wrapper, and `nkx_` its block macros: every scope is a class `nkx::x`, and `nkx_x(...) { }` is its
  block form, e.g. `nkx_row(ctx, 25, 2) { ... }` for `nkx::row`. Name the object only to call its methods
  (`if (auto win = nkx::window(...)) win.content_region();`), or ask from inside the block:
  `nkx::current_window(ctx)`, `nkx::current_space(ctx)`. The one exception is `nkx::list_view`, a loop over rows:
  `for (auto i : nkx::list_view(...))`.
- **A wrapper, not a replacement.** `nkx::context_ref` wraps an `nk_context*`; `ctx.native()` gives it back, so raw
  `nk_*` calls mix freely with the wrapper.
- **Scopes are RAII.** Windows, rows, groups, trees, menus, popups and combos end themselves, on every path. Scopes
  that open conditionally (windows, groups, trees, menus, popups) use an inverted `if` in their block form, so an `else` written after the block is a compile error instead of silently
  binding to the hidden `if`. The macros nest freely, even on one source line.
- **Types instead of C idioms.** Typed flags (`nkx::flags<E>`), typed widths (`nkx::px`, `nkx::ratio`, `nkx::fill`), any
  string type, any color type, any range; any rect, size or point type (or `{x, y, w, h}` in place) wherever a
  rectangle, size or position is taken; values by reference (`bool&`, `T&`, `std::string&`). Results are small
  structs: `if (nkx::button(...))` tests a click, `if (nkx::slider(...))` a change, and both also report hover state and
  the widget's bounds.
- **Three kinds of results.** A function whose result is its event (a button's click, a menu item's choice, a message
  box's answer) is `[[nodiscard]]`: ignoring it is a mistake. One that writes to your state (`checkbox`, `slider`,
  `edit`, `combo_box`, a list row) reports the change as well, but may be called for its effect alone, without a
  `(void)`. A display's (a label's, a chart's, a progress bar's) is information: its bounds, the point under the mouse.
- **Text without per-frame allocation.** Several arguments are joined like `std::cout << a << b` (numbers, `bool`,
  `optional`, containers, wide strings as UTF-8, via [failsafe](https://github.com/devbrain/failsafe)'s formatting)
  into a reused buffer; `nkx::fixed(value, digits)` fixes float precision.
- **Nuklear's traps handled.** E.g. groups ended twice after a close, a slider reporting "hovered" while dragged,
  `nk_layout_ratio_from_pixel` dividing by the window's position, popups reappearing after `nk_popup_close`, hidden windows dropped from the window list, text fields that report hover only while focused, column
  charts that only work from a zero baseline. Where Nuklear can't be fixed from outside, the doc comments say so.
- **Debug checks.** Misuse (a row overflowing, a widget outside any window, invalid ranges, ...) trips a
  `DEBUG_ENFORCE` with a message in debug builds; the checks compile away in release builds.
- **Nuklear is not patched** (apart from one upstream UTF-8 validation fix); behavior is chosen through Nuklear's
  documented configuration macros.

## What's wrapped

| Header | Contents |
|---|---|
| `context.hh` | `nkx::context_ref` |
| `id.hh` | `nkx::id`: an identity, an application's key (an integer or an enumerator), a name, or a handle of your own with a `to_nk_id()`; the same type in core and the toolkit |
| `color.hh` | `nkx::color`: r, g, b, a bytes, from and to Nuklear's colors and any color type of your own |
| `geometry.hh` | `nkx::align` (text and widget alignment); `nkx::rect`, `nkx::point`, `nkx::size`: what parameters, option fields, results and painter views hold; built from braces of any numbers (`{10, 20, 100, 30}`) or any rectangle, point or size type of your own (`nkx::disable_geometry<T>` opts out a type with those members that is no UI coordinate, such as a game world's position), and converting to Nuklear's (`right()`, `bottom()`, `contains`, `inset`, `moved`, `intersection`, `center`, `rect::around`; points add, subtract and scale; `to<T>()` into a type of your own); `nkx::optional<T>` for optional fields that take braces and whatever converts to `T` |
| `window.hh` | `nkx_window` / `nkx::window` (optionally driven by your `bool`: closing hides it and keeps its state), `window_flags`, queries on the window being built (`bounds()`, `content_region()`, `scroll()`, ... on the scope or `nkx::current_window(ctx)`; `nkx::content_region(ctx)` alone), `nkx::find_window`, `nkx::set_window_bounds` / `_position` / `_size`, `nkx::focus_window`, `nkx::set_window_collapsed` |
| `layout.hh` | `nkx_row` (a column count, fixed widths, or a column list such as `nkx::px(80), nkx::fill, nkx::ratio(.25f)`, also computed at run time as a `std::span`), `nkx_width` (per-widget widths), `nkx_grid` (repeating rows), `nkx_group` (named or keyed, and `nkx::group_scroll` / `nkx::set_group_scroll` by that identity), `nkx::list_view` (builds only the visible rows, `for (auto i : nkx::list_view(...))`), `nkx_space` / `nkx_at` (absolute placement; `nkx::current_space(ctx)` inside; `nkx::place` without a scope), `nkx::spacing`, `nkx_min_row_height`, `nkx::next_widget_bounds`; for drawing of your own, `nkx::cell` (the next cell, its bounds, visible, disabled) and `nkx::reserve` (a row of one cell), `nkx::remaining_height`, `nkx::is_disabled`, `nkx::group_header_height` |
| `label.hh` | `nkx::label`, `nkx::label_wrap`; labels return their bounds and hover state |
| `button.hh` | `nkx::button` (text, symbol, symbol + text; repeat; per-button trigger), `nkx::color_button` |
| `toggle.hh` | `nkx::checkbox` (a `bool` or one bit of `nkx::flags`), `nkx::radio`, `nkx::selectable` (on/off or single selection, optionally with a symbol) |
| `value.hh` | `nkx::slider`, `nkx::knob`, `nkx::property` (any number type), `nkx::progress` |
| `edit.hh` | `nkx::edit` for `std::string`, `char[N]`, `std::array<char, N>`, `std::span<char>` + length, and `nkx::text_editor` (undo/redo); flags, filters, password fields |
| `combo.hh` | `nkx::combo` (an index into any range of strings or `{"a", "b"}` written in place, or values such as an enum, or an enum that declares its choices once with `nkx::choices_for`), `nkx_dropdown` (any content) |
| `tree.hh` | `nkx_tree`, `nkx_bool_tree` (your `bool`), `nkx_tree_element` (selectable title), also declared without the macro (`if (auto t = nkx::tree(ctx, kind, "Title"))`); an image may precede the title |
| `menu.hh` | `nkx_menubar`, `nkx_menu`, `nkx::menu_item`, `nkx::close_menu` |
| `popup.hh` | `nkx_popup` (driven by your `bool`, scrollable from code), `nkx_context_menu`, `nkx::tooltip`, `nkx_tooltip_panel` |
| `chart.hh` | `nkx::chart` with `nkx::lines` / `nkx::columns` from data or a function; reports the hovered and clicked point |
| `color_picker.hh` | `nkx::color_picker` for any color type with writable channels |
| `canvas.hh` | `nkx::canvas` (shapes, text, images, clipping in local coordinates), `nkx::custom_widget` (a cell for your own drawing, with hover, click and drag) |
| `rule.hh` | `nkx::rule` (a horizontal separator) |
| `input.hh` | `nkx::input(ctx)` (mouse position, delta, wheel, buttons, keys, typed text), `nkx::wants_mouse` / `nkx::wants_keyboard`, `nkx::clicked` (right, middle and double clicks on a widget, from its result) |
| `cursor.hh` | `nkx::load_cursor` (images from `nkx::cursor_image`), `nkx::set_cursor_visible` (Nuklear-drawn cursors), `nkx::wanted_cursor` (what Nuklear asks for) |
| `font.hh` | `nkx_font_scope` / `nkx::font_scope` (draw with a font; automatic rows follow its height), `nkx::set_font`, `nkx::font_height`, `nkx::text_width(font, text)` (or `(ctx, text)`: the current font); fonts are plain `nk_user_font` from any backend, passed as `nkx::font_ref` (a reference, a pointer, a backend's font, or a renderer's font handle with a `to_nk_font()`; a handle that owns its font deletes `to_nk_font` for a temporary, and then a temporary one doesn't compile) |
| `image_ref.hh` | `nkx::image_ref`: what every image parameter and option field takes, an `nk_image` or a type of your own with a `to_nk_image()`; `nkx::nine_slice_image` |
| `image.hh` | `nkx::image` (an image in a cell, optionally tinted); images are also icons of buttons, selectables, menus, menu items and dropdowns, wherever a symbol goes |
| `theme.hh` | `nkx::set_theme` (Nuklear's demo themes: standard, white, red, blue, dark, dracula, four Catppuccin flavors), `nkx::theme_colors`, `nkx::color_table` / `nkx::style_color`, `nkx::set_style_colors` (custom themes) |
| `style.hh` | `nkx::style(ctx)`, style items (`nkx::item`), `nkx_style_override` / `nkx::style_scope` (temporary changes), `nkx_disabled` |
| `allocator/` | Nuklear allocators: generic, `std::pmr`, simple |
| `backend/sdlpp.hh` | The lib_sdlpp backend (separate target): `nkx::sdlpp::context` (Nuklear context, input from `sdlpp::event` or a raw `SDL_Event`, rendering through `sdlpp::renderer`); `nkx::sdlpp::font` (TTF/OTF, Windows FON/FNT, BGI and the BIOS fonts through [onyx_font](https://github.com/devbrain/onyx_font), drawn by Nuklear's own text path); `nkx::sdlpp::texture` (images, sub-images and nine-slices of loaded files or pixels); `nkx::sdlpp::system_cursors` (the system cursor Nuklear asks for) |

`nuklearpp.hh` includes the core: everything in the table above except the backend. The backend
(`nuklearpp/backend/sdlpp.hh`, target `nuklearpp_sdlpp`) and the toolkit (`nuklearpp/ui/ui.hh`, target
`nuklearpp_ui`, below) are separate headers and targets.

## The toolkit (`nkx::ui`)

An optional layer over the wrapper (target `nuklearpp_ui`, option `NUKLEARPP_BUILD_UI`, header
`nuklearpp/ui/ui.hh`) for desktop-style programs:
- menus, popups, modals and dialogs;
- framed windows with captions, moving and sizing, icons, bars and MDI areas;
- the keyboard: focus, Tab, mnemonics and shortcuts;
- dialog controls, lists, trees, tabs, property grids, icon views;
- painters that give it any look.

```cpp
#include <nuklearpp/backend/sdlpp.hh>
#include <nuklearpp/backend/sdlpp_toolkit.hh> // SDL keys for the toolkit
#include <nuklearpp/ui/ui.hh>

// The backend's Nuklear context. It starts and stops SDL's text input on the window it is given: without the window,
// text fields get no typing
auto ui = nkx::sdlpp::context::create(renderer, {.window = &window}).value();
nkx::ui::context toolkit(ui->ref()); // the toolkit's, on the same Nuklear context

// For each SDL event as SDL gave it, between the backend's begin_input() and end_input() (the backend converts the
// mouse to the renderer's coordinates itself: don't convert it first):
nkx::sdlpp::toolkit_event(toolkit, event); // the toolkit's keys: Alt, letters, F-keys (Nuklear's list lacks them)
ui->handle_sdl_event(event);               // every event, keys included: Nuklear's mouse, text and keys

// Each frame, after end_input() and before render():
toolkit.set_viewport({0, 0, width, height}); // where menus, popups and dialogs are kept
nkx_ui_frame(toolkit) {
    nkx_ui_window(toolkit, "Editor", {.title = "Editor", .sizable = true}) {
        nkx_ui_menubar(toolkit) {
            nkx_ui_menu(toolkit, "&File") {
                if (nkx::ui::menu_item(toolkit, "&Open\tCtrl+O")) open();
            }
        }
        nkx_row(toolkit, 28, 2) {
            nkx::ui::label(toolkit, "&Name:");
            nkx::ui::edit(toolkit, "name", name);
        }
    }
}
```

**Using it:**
- **Linking:** `nuklearpp_ui` and, for the SDL helper, `nuklearpp_sdlpp`.
- **Context:** one `nkx::ui::context` per Nuklear context. It converts to `nkx::context_ref`, so core widgets and
  layout blocks take it too.
- **Frames:** `nkx_ui_frame` once a frame, around everything built, after input. Menus and the windows' order are
  settled at its end.
- **Viewport:** `set_viewport` gives the screen rectangle that menus, popups and maximized windows use.
- **Keys:** pass every SDL event through `nkx::sdlpp::toolkit_event`, and on to the backend's context as well:
  the toolkit consumes nothing. Nuklear has no Escape key: the SDL helper passes it to the toolkit, and a backend of
  your own calls `toolkit.key_escape()`. The next frame closes the innermost thing open, a menu, else the last popup,
  else the top modal. A program quitting on Escape asks `toolkit.wants_escape()` first.
- **Input methods:** `toolkit.text_focus()` is the toolkit field with the keyboard: its caret, the place for an
  input method's candidate window, and its flags, which say what keys it takes (a core field reports its caret in
  `nkx::edit_result::caret`). The caret is in the context's coordinates: map it as you map the context to the window
  (its scale, a logical presentation) before giving it as the text-input area. Read-only fields, disabled fields and
  number property rows take no composed text and report none.
- **Which layer:** core's widgets (`nkx::button`, `nkx::checkbox`, ...) work in any program, inside toolkit windows
  too; the toolkit's (`nkx::ui::button`, `nkx::ui::checkbox`, ...) take the keyboard's focus, Tab, mnemonics and the
  painters' look. In a toolkit program, use the toolkit's where it has one: a core button in a dialog gets no Tab
  stop.
- **Argument order:** core takes the context and the options first, and its text last (it joins any number of text
  arguments: `nkx::checkbox(ctx, value, "Show ", count, " items")`; a property's name, which is its identity, comes
  before its value); the toolkit takes the context, the name, the state, the values, then the options
  (`nkx::ui::checkbox(ui, "&Bold", bold, {.disabled = locked})`).
- **Results:** the toolkit's follow the three kinds of the principles above: its buttons, menu items and answers are
  `[[nodiscard]]`; `edit`, `checkbox`, `radio`, `combo_box`, `property_row` and `list_row` write your state.
  Stateful views keep their events on their state until they are next built: a list's `activated`, a tree's, an
  icon view's (`pressed`, `clicked`, `activated`, `moved`, ...), a window's and a child's; stateless calls return
  theirs.
- **Drawing your own:** `press_area` (a drawn push button), `press_in` (a press in a region, a row's arithmetic
  yours), `step_selection` (a list's keys), `scrollbar_state::update(ui, ...)` and `wheel`,
  `icon_view_state::update(ui, ...)`: the toolkit's rules (windows above, modals, disabled scopes) without its look.
  `has_keyboard(ui)` guards a window's own keys; `status_bar_height(ui)` is the room a status bar takes;
  `parse_mnemonics` and `escape_mnemonics` take `&` marks apart and protect a text from them.
- **Windows, bars and MDI:** built at the frame's top level. `nkx_ui_window(ui, name, state, options)` is a framed
  window: its `window_state` is plain data (bounds, shown normal, minimized or maximized, an icon's place) with
  events the toolkit sets (`closed`, `activated`, `show_changed`, ...). `menu_bar = true` gives the frame a menu bar
  row; `minimize = on_minimize::icon` minimizes it to an icon on the desktop. `nkx_ui_bar(ui, name, bounds)` is an
  unframed strip kept above the windows (a taskbar). `nkx_ui_mdi(ui, name, mdi)` is an area of child windows,
  `nkx_ui_child(ui, id, options)` each of them; `mdi_state` arranges them (`cascade`, `tile`, `arrange_icons`) and
  saves a layout (`insert` loads one); `sync(ids)` opens the children an application keeps and forgets the rest, and
  `mdi_window_list(ui, mdi)` adds them to a Window menu. A maximized child's controls go in the window's menu bar
  row.

  ```cpp
  nkx_ui_window(ui, "Documents", m_open, m_window, {.title = nkx::ui::mdi_title(m_mdi, "Documents"),
                                                    .system_box = true, .menu_bar = true, .sizable = true}) {
      nkx_ui_menubar(ui, nkx::ui::mdi_menubar(m_mdi, {})) {
          nkx_ui_menu(ui, "&Window") {
              if (nkx::ui::menu_item(ui, "&Cascade")) m_mdi.cascade();
              nkx::ui::mdi_window_list(ui, m_mdi);
          }
      }
      m_mdi.sync(document_ids());
      nkx_ui_mdi(ui, "documents", m_mdi) {
          for (const nkx::id child : m_mdi.order()) { // (it stays as it is while the area is built)
              nkx_ui_child(ui, child, {.title = title_of(child), .sizable = true}) { ... }
          }
      }
  }
  ```

  With a `bool& open` (as above), the window shows while it is true and its close clears it. `system_menu_items`
  replaces the system menu's items (a `system_command` each, or an application id reported in
  `state.menu_command`); `initial_focus` names the control the keyboard starts on. `window_frame_layout(ui, name)` is
  a window's frame as laid out (its client area, its menu bar row); `window_list(ui)` lists the framed windows for a
  taskbar; `ui.set_work_area(rect)` is the part of the screen windows maximize into and modals center in.
  `restore(state)` brings back a minimized or hidden window as it was; `active_window(ui)` names the active one;
  `next_cascade_position(ui)` places a new one.
- **Popups and modals:** built at the frame's top level, after the windows; they open and close this way:

  | What | Built with | Opened by | Closed by |
  |---|---|---|---|
  | Menu (a bar's, a title anywhere) | `nkx_ui_menu(ui, title)`, `nkx_ui_menu_at(ui, title, hot)` | a press on its title, Alt or F10 and its mnemonic, `open_menu(ui, title, group)` | choosing an item, Escape, a press outside |
  | Context menu | `nkx_ui_context_menu(ui, name, trigger)` | a right click in the trigger, `open_context_menu(ui, name, at)` | choosing an item, Escape, a press outside |
  | Application popup | `nkx_ui_popup(ui, name, size)` | `open_popup(ui, name, anchor)` | `close_popup`, Escape, a press outside |
  | Modal | `nkx_ui_modal(ui, name, options)` | `open_modal(ui, name)` | `close_modal`; when `closable` (the default), Escape, its close button, Alt+F4 |
  | Dialog | `nkx_ui_dialog(ui, name, options)` | `open_modal(ui, name)` | `close_modal` (on `dialog_buttons`' answer: Escape is its cancel button), its close button, Alt+F4 |
  | Modal or dialog, your flag | `nkx_ui_modal(ui, name, open, options)`, `nkx_ui_dialog(...)` | `open = true` | `open = false`; as above, the toolkit clears it |
  | Message box | `message_box(ui, name, text, options)` | building it | not building it (once it answers) |
  | File selector | `file_selector(ui, name, open, options)` | `open = true` | `open = false`; it clears it on OK, Cancel (Escape), its close button, Alt+F4 |

  `is_popup_open` and `is_modal_open` tell whether one is open. A modal opened by name stays open until it is closed,
  built or not; the name form and your-flag form are separate, so build one name one way.
- **A look:** the context's `set_menu_painter`, `set_window_painter`, `set_control_painter` and the others. The
  Windows 3.11 and 95 playgrounds (`examples/win311`, `examples/win95`) bundle theirs as engines.

## Identity rules worth knowing

Nuklear identifies stateful widgets in three ways; the doc comment of each wrapper says which applies:

- **By name** (unique within the window, stable between frames): windows, groups, menus, popups, properties.
- **By where they are written** (file, line and column): `nkx_tree` / `nkx_tree_element`; trees in a loop need
  `{.id = i}`.
- **By order in the window:** combos, dropdowns, context menus, text fields; call them every frame in the same order.

The toolkit's menus are known by their title within their group: a menu bar's group is its `group`, else its
window's name (`open_menu(ui, "&File", "Editor")`); in an MDI child it is the child's own, unnamed (give one to reach
it from code).

A window shows one popup at a time (menus, combos, context menus, tooltips and popups share it), and one text field
per window has the keyboard.

## Building

```bash
cmake -B build
cmake --build build
```

Dependencies (Nuklear, failsafe, expected, doctest, neutrino-cmake; lib_sdlpp, SDL3 and onyx_font for the backend) are
fetched with CMake `FetchContent`; `-DFETCHCONTENT_SOURCE_DIR_SDLPP=<path>` builds a local lib_sdlpp checkout instead.

| Option | Default | Meaning |
|---|---|---|
| `NUKLEARPP_BUILD_SDLPP_BACKEND` | `ON` | Build the `nuklearpp_sdlpp` backend target (`nuklearpp::sdlpp`). The core `nuklearpp` target never depends on SDL. |
| `NUKLEARPP_BUILD_UI` | `ON` | Build the toolkit target `nuklearpp_ui` (`nuklearpp::ui`): menus, framed windows, the keyboard, dialog controls and painters (see "The toolkit"). |
| `NUKLEARPP_SDLPP_DEFAULT_FONT` | `bios8x16` | The backend's built-in font: `bios8x16`, `bios8x14`, `bios8x8`, `proggy` (Nuklear's ProggyClean, which turns on `NUKLEARPP_NUKLEAR_FONT_BAKING`) or `none` (set one with `context::set_font` before the first frame). |
| `NUKLEARPP_NUKLEAR_FONT_BAKING` | `OFF` | Compile Nuklear's own font baker (`nk_font_atlas`, the embedded ProggyClean, TTF loading), about 85 KB of code. Not needed with the sdlpp backend's fonts. |
| `NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE` | `ON` | Buttons and other clickable widgets fire on mouse release after a press over them, like most desktop toolkits. `OFF` makes them fire on press. Single buttons can still choose with `{.trigger = nkx::trigger::press}`. |
| `NEUTRINO_NUKLEARPP_BUILD_EXAMPLES` | `ON` at top level | Build the examples. |
| `NEUTRINO_NUKLEARPP_BUILD_TESTS` | `ON` at top level | Build the tests. |

Nuklear's code is compiled one section per function. Link your program with `-Wl,--gc-sections`
(`-Wl,-dead_strip` on Apple; MSVC's `/OPT:REF` does it in Release builds) to keep only the Nuklear code it calls:
Nuklear is a single object file, otherwise linked whole. The examples do this.

## Examples

The tutorial's programs (`examples/tutorial`, targets `tutorial_01_first_window` to `tutorial_16_notepad`) go
with [the tutorial](docs/tutorial/README.md), one per chapter.

Every example derives from `examples::app` (`examples/common/example_app.hh`), which owns the window, the backend
context and the frame loop, so an example holds only its UI. The bigger ones keep one window per file, each with its
own state.

- `examples/basic` (`example_nuklear_basic`): a small window with labels, buttons and a slider.
- `examples/layout_demo` (`example_nuklear_layout`): every layout tool, groups, a tiny node editor in a layout space,
  and styling (a skin, temporary overrides, disabled widgets); one file per window.
- `examples/gallery` (`example_nuklear_gallery`): Nuklear's official demos ported — the overview
  (`demo/common/overview.c`, section by section: every widget Nuklear has), the canvas (`canvas.c`), the calculator
  (`calculator.c`), the node editor (`node_editor.c`), the file browser (`file_browser.c`), and the image demos of
  `example/extended.c` (with the icons of the fetched Nuklear sources), and a Fonts window (the BIOS fonts, onyx_font's
  test fonts and the system fonts, for one sample or the whole UI). One file per window; the overview has a
  directory, with one file per tab and one per section of its Widgets and Layout tabs.

- `examples/win311` (`example_win311_progman`): Windows 3.11's Program Manager, recreated from a real installation
  read at run time (set `NKX_WIN311_DIR` to its `WINDOWS` directory): its windows, menus, dialogs, icons and
  Calculator, drawn by its own engine of painters.
- `examples/win95` (`example_win95_shell`): Windows 95's shell (the desktop, the task bar and Start menu, folder
  windows), from an installation (`NKX_WIN95_DIR`; `NKX_WIN95_SCALE` scales the screen).
- `examples/wincommon`: what the two share (resource readers, the dialog-template runner, painting helpers).

```bash
./build/bin/example_nuklear_gallery
# save a screenshot after a few frames and quit (NKX_EXAMPLE_SCREENSHOT_FRAME picks the frame, 5 by default)
NKX_EXAMPLE_SCREENSHOT=gallery.bmp ./build/bin/example_nuklear_gallery
```

## Tests

```bash
ctest --test-dir build --output-on-failure
./build/bin/nuklearpp_unittest            # or run the doctest binary directly
```

Most widget tests run real Nuklear frames with simulated mouse and keyboard input and check the draw commands, so they
cover behavior (clicks, drags, typing, popups opening and closing), not just compilation.

## Layout of the repository

```
include/nuklearpp/          public headers (the table above), detail/ helpers, allocator/, backend/
src/nuklearpp/              the library and Nuklear's implementation unit; backend/ for lib_sdlpp
test/                       doctest suites, widget_frames.hh (frame and input harness)
examples/                   common/ (the shared app class), basic, layout_demo, gallery, win311, win95, wincommon
cmake/                      package config templates, the Nuklear UTF-8 patch
```
