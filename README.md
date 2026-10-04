# Nuklear++ — a modern C++20 wrapper for Nuklear

A C++20 wrapper for the [Nuklear](https://github.com/Immediate-Mode-UI/Nuklear) immediate-mode GUI (pinned to
v4.13.3), with an optional SDL3 backend, built with [neutrino-cmake](https://github.com/devbrain/neutrino-cmake).

```cpp
#include <nuklearpp/nuklearpp.hh>

void draw(nk::context_ref ctx, App& app) {
    if (auto win = nk::window(ctx, "Settings", nk_rect(50, 50, 360, 300),
                              nk::window_flags::title | nk::window_flags::border | nk::window_flags::movable)) {
        nk_row(ctx, 25, nk::px(80), nk::fill, nk::px(50)) {           // label | slider fills | value
            nk::label(ctx, "Volume");
            nk::slider(ctx, app.volume, 0, 100, 1);
            nk::label(ctx, {.align = nk::align::right}, nk::fixed(app.volume, 0));
        }
        nk_row(ctx, 25, 2) {
            nk::checkbox(ctx, app.mute, "Mute");
            nk::combo(ctx, app.device, app.device_names);
        }
        nk_row(ctx, 30, 2) {
            if (nk::button(ctx, "Apply")) app.apply();
            if (const auto reset = nk::button(ctx, "Reset"); reset) app.reset();
            else if (reset.hovered) nk::tooltip(ctx, "Restore the defaults");
        }
    }
}
```

## Principles

- **A wrapper, not a replacement.** `nk::context_ref` wraps an `nk_context*`; `ctx.native()` gives it back, so raw
  `nk_*` calls mix freely with the wrapper.
- **Scopes are RAII.** Windows, rows, groups, trees, menus, popups and combos end themselves, on every path. Each has a
  macro form that reads like a block: `nk_row(ctx, 25, 2) { ... }`. Scopes that open conditionally (groups, trees,
  menus, popups) use an inverted `if`, so an `else` written after the block is a compile error instead of silently
  binding to the hidden `if`. The macros nest freely, even on one source line.
- **Types instead of C idioms.** Typed flags (`nk::flags<E>`), typed widths (`nk::px`, `nk::ratio`, `nk::fill`), any
  string type, any color type, any range; any rect, size or point type (or `{x, y, w, h}` in place) wherever a
  rectangle, size or position is taken; values by reference (`bool&`, `T&`, `std::string&`). Results are small
  structs: `if (nk::button(...))` tests a click, `if (nk::slider(...))` a change, and both also report hover state and
  the widget's bounds.
- **Text without per-frame allocation.** Several arguments are joined like `std::cout << a << b` (numbers, `bool`,
  `optional`, containers, wide strings as UTF-8, via [failsafe](https://github.com/devbrain/failsafe)'s formatting)
  into a reused buffer; `nk::fixed(value, digits)` fixes float precision.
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
| `context.hh` | `nk::context_ref` |
| `window.hh` | `nk::window` scope (optionally driven by your `bool`: closing hides it and keeps its state), `window_flags`, queries on the current window (`bounds()`, `content_region()`, `scroll()`, ...), `nk::find_window`, `nk::set_window_bounds` / `_position` / `_size`, `nk::focus_window`, `nk::collapse_window` |
| `layout.hh` | `nk_row` (a column count, fixed widths, or a column list such as `nk::px(80), nk::fill, nk::ratio(.25f)`, also computed at run time as a `std::span`), `nk_width` (per-widget widths), `nk_grid` (repeating rows), `nk_group` (and `nk::group_scroll` / `nk::set_group_scroll` by name), `nk::list_view` (builds only the visible rows, `for (auto i : nk::list_view(...))`), `nk_space` / `nk_at` (absolute placement), `nk::spacing`, `nk_min_row_height`, `nk::next_widget_bounds` |
| `label.hh` | `nk::label`, `nk::label_wrap`, `nk::align`; labels return their bounds and hover state |
| `button.hh` | `nk::button` (text, symbol, symbol + text; repeat; per-button trigger), `nk::color_button` |
| `toggle.hh` | `nk::checkbox` (a `bool` or one bit of `nk::flags`), `nk::radio`, `nk::selectable` (on/off or single selection, optionally with a symbol) |
| `value.hh` | `nk::slider`, `nk::knob`, `nk::property` (any number type), `nk::progress` |
| `edit.hh` | `nk::edit` for `std::string`, `char[N]`, `std::array<char, N>`, `std::span<char>` + length, and `nk::text_editor` (undo/redo); flags, filters, password fields |
| `combo.hh` | `nk::combo` (an index into any range of strings or `{"a", "b"}` written in place, or values such as an enum), `nk_dropdown` (any content) |
| `tree.hh` | `nk_tree`, `nk_tree_state` (your `bool`), `nk_tree_element` (selectable title), also declared without the macro (`if (auto t = nk::tree(ctx, kind, "Title"))`); an image may precede the title |
| `menu.hh` | `nk_menubar`, `nk_menu`, `nk::menu_item`, `nk::menu_close` |
| `popup.hh` | `nk_popup` (driven by your `bool`, scrollable from code), `nk_context_menu`, `nk::tooltip`, `nk_tooltip_panel` |
| `chart.hh` | `nk::chart` with `nk::lines` / `nk::columns` from data or a function; reports the hovered and clicked point |
| `color_picker.hh` | `nk::color_picker` for any color type with writable channels |
| `canvas.hh` | `nk::canvas` (shapes, text, images, clipping in local coordinates), `nk::custom_widget` (a cell for your own drawing, with hover, click and drag) |
| `rule.hh` | `nk::rule` (a horizontal separator) |
| `input.hh` | `nk::input(ctx)` (mouse position, delta, wheel, buttons, keys, typed text), `nk::wants_mouse` / `nk::wants_keyboard`, `nk::clicked` (right, middle and double clicks on a widget, from its result) |
| `cursor.hh` | `nk::load_cursor`, `nk::show_cursor` (Nuklear-drawn cursors), `nk::wanted_cursor` (what Nuklear asks for) |
| `image.hh` | `nk::image` (an image in a cell, optionally tinted); images (`nk_image`) are also icons of buttons, selectables, menus, menu items and dropdowns, wherever a symbol goes |
| `theme.hh` | `nk::set_theme` (Nuklear's demo themes: standard, white, red, blue, dark, dracula, four Catppuccin flavors), `nk::theme_colors`, `nk::color_table` / `nk::style_color`, `nk::set_style_colors` (custom themes) |
| `style.hh` | `nk::style(ctx)`, style items (`nk::item`), `nk_style_override` / `nk::style_scope` (temporary changes), `nk_disabled` |
| `allocator/` | Nuklear allocators: generic, `std::pmr`, simple |
| `backend/sdl3.hh` | The SDL3 renderer backend (separate target); `nk::sdl3::texture` loads BMP/PNG files or pixels into textures and makes images, sub-images and nine-slices of them; `nk::sdl3::system_cursors` shows the system cursor Nuklear asks for |

`nuklearpp.hh` includes everything except the backend.

## Identity rules worth knowing

Nuklear identifies stateful widgets in three ways; the doc comment of each wrapper says which applies:

- **By name** (unique within the window, stable between frames): windows, groups, menus, popups, properties.
- **By source line:** `nk_tree` / `nk_tree_element`; trees in a loop need `{.id = i}`.
- **By order in the window:** combos, dropdowns, context menus, text fields; call them every frame in the same order.

A window shows one popup at a time (menus, combos, context menus, tooltips and popups share it), and one text field
per window has the keyboard.

## Building

```bash
cmake -B build
cmake --build build
```

Dependencies (Nuklear, SDL3, failsafe, expected, doctest, neutrino-cmake) are fetched with CMake `FetchContent`.

| Option | Default | Meaning |
|---|---|---|
| `NUKLEARPP_BUILD_SDL3_BACKEND` | `ON` | Build the `nuklearpp_sdl3` backend target (`nuklearpp::sdl3`). The core `nuklearpp` target never depends on SDL3. |
| `NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE` | `ON` | Buttons and other clickable widgets fire on mouse release after a press over them, like most desktop toolkits. `OFF` makes them fire on press. Single buttons can still choose with `{.trigger = nk::trigger::press}`. |
| `NEUTRINO_NUKLEARPP_BUILD_EXAMPLES` | `ON` at top level | Build the examples. |
| `NEUTRINO_NUKLEARPP_BUILD_TESTS` | `ON` at top level | Build the tests. |

## Examples

- `examples/basic_sdl3` (`example_nuklear_sdl3`): a small window with labels, buttons and a slider.
- `examples/layout_demo` (`example_nuklear_layout`): every layout tool, groups, a tiny node editor in a layout space,
  and styling (a skin, temporary overrides, disabled widgets).
- `examples/gallery` (`example_nuklear_gallery`): Nuklear's official demos ported — the overview
  (`demo/common/overview.c`, section by section: every widget Nuklear has), the canvas (`canvas.c`), the calculator
  (`calculator.c`), the node editor (`node_editor.c`), the file browser (`file_browser.c`), and the image demos of
  `example/extended.c` (with the icons of the fetched Nuklear sources).

```bash
./build/bin/example_nuklear_gallery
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
src/nuklearpp/              the library and Nuklear's implementation units; backend/ for SDL3
test/                       doctest suites, widget_frames.hh (frame and input harness)
examples/                   basic_sdl3, layout_demo, gallery
cmake/                      package config templates, the Nuklear UTF-8 patch
```
