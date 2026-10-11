# 8. Style

In this chapter you will:

- learn where Nuklear keeps the look of every widget: one **style** per context;
- switch between ready-made **themes**, and build a theme of your own from a color table;
- write colors with `nkx::color`;
- change the style for one widget or one window, and have it change back by itself;
- disable a group of widgets with `nkx_disabled`.

The program for this chapter is [`examples/tutorial/08_style.cc`](../../examples/tutorial/08_style.cc).

![Three windows: one with themed and restyled buttons, one with an orange border, one plain](images/08-style.png)

## One style for the whole context

So far every window and widget looked the same: dark gray, with light gray text. That look isn't stored in the
widgets (there are no widget objects to store it in, as [chapter 1](01-first-window.md) explained). It is stored in
one place, the context's **style**: a big C struct, Nuklear's `nk_style`, with a member for each kind of widget.

```cpp
struct nk_style& style = nkx::style(ctx);   // a reference into the context
```

`nkx::style(ctx)` returns that struct, for reading and writing. Some of its members:

| Member | What it styles | A few of its fields |
|---|---|---|
| `text` | labels | `color` |
| `button` | `nkx::button` | `normal`, `hover`, `active` (backgrounds), `text_normal`, `text_hover`, `text_active`, `border_color`, `border`, `rounding`, `padding` |
| `checkbox`, `option` | check boxes, radio buttons | `normal`, `hover`, `cursor_normal`, `text_normal` |
| `slider`, `progress`, `property`, `edit`, `combo` | the widgets of the same names | backgrounds, colors, `rounding`, `padding` |
| `window` | windows | `fixed_background`, `border_color`, `border`, `rounding`, `padding`, `spacing`, `header` (the title bar) |

The full list is Nuklear's `nk_style` in `nuklear.h`; every field has a self-explanatory name.

When a widget is drawn, it reads the style *at that moment*. This is the key to everything in this chapter: if you
change a field and then call `nkx::button`, the button uses the new value; change it back, and the next button uses
the old one again. A field you write and never change back stays changed for the rest of the program.

Two kinds of values appear in the style:

- **colors** (`struct nk_color`), for text and lines;
- **style items** (`struct nk_style_item`), for backgrounds. A style item is a color, an image, a nine-slice image
  (corners kept, middle stretched) or nothing. `nkx::item(color)`, `nkx::item(image)` and `nkx::item(slice)` make
  one, and `nkx::item_hide` is "no background".

## Colors

nuklearpp's color type is `nkx::color`, four bytes for red, green, blue and alpha (opacity, 255 = opaque):

```cpp
const nkx::color orange{255, 128, 0};                // red, green, blue (alpha 255)
const nkx::color same = nkx::color::hex(0xFF8000);   // as written in HTML and CSS
const nkx::color glass = orange.with_alpha(128);     // half transparent
```

It converts to and from Nuklear's `nk_color` and `nk_colorf` by itself, and so does any color type with `r`, `g`,
`b` members (an SDL color, your engine's own), so you can assign an `nkx::color` to a style field directly:
`style.button.text_normal = nkx::color{255, 255, 255};`. There are also `color::from_hsva` and `to_hsva` for hue,
saturation and value.

Before you reach for the style, check the widget's own options: many widgets take a color for one call. A label,
for example:

```cpp
nkx::label(ctx, {.color = nkx::color::hex(0xE08000)}, "An orange label (label_options::color)");
```

## Themes

Writing dozens of fields by hand to get a new look is tedious. Nuklear can instead build the *whole* style from a
table of 32 colors: text, window, header, border, button, button hover, and so on. nuklearpp names the table's
entries with `nkx::style_color` and holds a table in `nkx::color_table`. It also ships the ten tables of Nuklear's
demo as **themes**, `nkx::theme_preset`: `standard` (the default you've seen so far), `white`, `red`, `blue`, `dark`,
`dracula` and four Catppuccin palettes.

Applying a theme is one call:

```cpp
nkx::set_theme(ctx, nkx::theme_preset::dracula);
```

Or take a theme's table, change some entries and apply that. This is what the program's `apply_look` does:

```cpp
void apply_look(nkx::context_ref ctx) const {
    nkx::color_table colors = nkx::theme_colors(m_theme);
    if (m_green_buttons) {
        colors[nkx::style_color::button] = nkx::color{40, 110, 60};
        colors[nkx::style_color::button_hover] = nkx::color{50, 130, 70};
        colors[nkx::style_color::button_active] = nkx::color{30, 90, 50};
    }
    nkx::set_style_colors(ctx, colors); // resets every field, so the changes below come after it

    auto& style = nkx::style(ctx);
    if (m_green_buttons) {
        // The table has one text color for everything; white reads better on green in every theme
        style.button.text_normal = nkx::color{255, 255, 255};
        style.button.text_hover = nkx::color{255, 255, 255};
        style.button.text_active = nkx::color{255, 255, 255};
    }
    if (m_round) {
        style.button.rounding = 8.0f;
        style.combo.rounding = 8.0f;
    }
}
```

Watch out for one thing: `set_style_colors` (and `set_theme`, which calls it) **rebuilds the whole style**, not only
the colors. Rounding, padding, borders, everything except the font goes back to Nuklear's defaults. So the order is
always:

1. apply the theme or the table;
2. then write your individual fields on top of it.

If you write `button.rounding` first and apply a theme after it, your rounding is gone.

The comment in the middle shows the other limit of a color table: it has one text color for all widgets. When you
change a background, check that the text on it is still readable, and set the widget's own text fields if not.

### When to apply a theme

A theme is a **permanent** change: you write it once and it lasts. So you don't apply it every frame, only when the
choice changes. The program keeps a flag:

```cpp
void build(nkx::context_ref ctx) override {
    // A theme rebuilds the whole style, so it is applied first, before any window and any temporary change
    if (m_look_changed) {
        apply_look(ctx);
        m_look_changed = false;
    }
    ...
```

`m_look_changed` starts as `true`, so the first frame applies the look. The combo box and the check boxes (you met
them in [chapter 4](04-widgets.md)) only set the flag:

```cpp
if (nkx::combo(ctx, {.size = {220, 300}}, m_theme, {
        {theme_preset::standard, "Standard"}, {theme_preset::white, "White"},
        ...
    })) {
    m_look_changed = true; // applied at the start of the next frame
}
```

Why not call `apply_look` right there? Because of the temporary changes you'll see in the next section: a temporary
change puts the old value back when it ends. If a theme were applied while one is active, the end of the temporary
change would write its old value over the new theme. Applying the look at the top of `build`, before any window,
guarantees that nothing temporary is active. The user doesn't notice the one frame of delay.

![The theme combo box open over the window](images/08-theme-list.png)

Here is the same window with "Catppuccin Latte" chosen, green buttons, round corners, and saving allowed:

![The window in a light theme, with green rounded buttons](images/08-latte.png)

## Temporary changes

Often you want a different look for *one* widget: a red "Delete" button, a button without a background. You could
write the field, draw the widget and write the old value back. nuklearpp does the "write back" for you, with a
scope, like the window and row scopes you already know.

### One field: `nkx_style_override`

```cpp
nkx_row(ctx, 30, 3) {
    nkx_style_override(nkx::style(ctx).button.rounding, 14.0f) {
        (void)nkx::button(ctx, "Pill");
    }
    nkx_style_override(nkx::style(ctx).button.normal, nkx::item_hide) {
        (void)nkx::button(ctx, "Flat");
    }
    (void)nkx::button(ctx, "Normal");
}
```

`nkx_style_override(field, value)` sets `field` to `value` for its block and restores the old value at the closing
brace, however the block is left. Note that it takes no `ctx`: the field already says which style it belongs to.
(The `(void)` throws away the button's result: buttons are `[[nodiscard]]`, so the compiler reminds you when you
forget to check one.)

The value is checked against the field's type when the program compiles: a number for a `float` field such as
`rounding`, a color for a color field, and, conveniently, a color for a background field too: it is turned into a
style item for you. A value that makes no sense for the field (a number for a color) doesn't compile.

The macro is a block around an `nkx::style_override` object. You can use the object directly when a block doesn't fit:

```cpp
nkx::style_override border(nkx::style(ctx).window.border, 3.0f); // until the end of the enclosing scope
```

### Several fields: `nkx::style_scope`

A red button needs five fields: three backgrounds and two text colors. An `nkx::style_scope` collects several
changes and restores them all, in reverse order, when it is destroyed:

```cpp
nkx_row(ctx, 30, 2) {
    {
        auto& button = nkx::style(ctx).button;
        nkx::style_scope danger;
        danger.set(button.normal, nkx::color{170, 40, 40})
              .set(button.hover, nkx::color{200, 50, 50})
              .set(button.active, nkx::color{130, 30, 30})
              .set(button.text_normal, nkx::color{255, 255, 255})
              .set(button.text_hover, nkx::color{255, 255, 255});
        if (nkx::button(ctx, "Delete")) {
            ++m_deleted;
        }
    }
    (void)nkx::button(ctx, "Cancel"); // the style is back to normal here
}
```

The inner braces are what limits the change: `danger` is destroyed at the first `}`, so "Cancel" is drawn with the
normal style. `set` returns the scope, so the calls chain; `set_if(condition, field, value)` makes a change only
when `condition` is true. A scope holds up to 16 changes of small fields; for a whole sub-struct (say, all of
`style.button` at once) use `nkx::style_override`.

Temporary changes combine with the permanent look. Look at the "Flat" button in the light theme above: its
background is hidden, but its text is still the white that `apply_look` gave the green buttons, so it almost
disappears. A temporary change replaces only the fields it names.

### A window's style

Window fields are a special case. Nuklear reads a window's background, header and padding when the window begins,
and draws its border and scroll bars when it ends. A change made *inside* the window's block comes too late for the first and is
undone before the second. So you make the change around the window's scope instead:

```cpp
{
    nkx::style_override border_color(nkx::style(ctx).window.border_color, nkx::color{255, 176, 0});
    nkx::style_override border(nkx::style(ctx).window.border, 3.0f);
    nkx_window(ctx, "Notice", nkx::rect(420, 20, 300, 140), flags) {
        nkx_row(ctx, 60, 1) {
            nkx::label_wrap(ctx, "This window has a thick orange border; the other windows don't.");
        }
    }
}
```

The two overrides are declared before `nkx_window` and destroyed after it (C++ destroys objects in reverse order of
declaration, at the closing brace), so the window begins and ends with the orange border. The "Plain" window after
the block is drawn with the normal style.

## Disabled widgets

Desktop applications gray out what can't be used right now: a "Save" button with nothing to save. `nkx_disabled`
does that for a block of widgets:

```cpp
nkx_row(ctx, 25, 1) {
    nkx::checkbox(ctx, m_can_save, "Allow saving");
}
nkx_disabled(ctx, !m_can_save) {
    nkx_row(ctx, 30, 2) {
        if (nkx::button(ctx, "Save")) {
            ++m_saved;
        }
        nkx::slider(ctx, m_quality, 0, 100, 1);
    }
}
```

While the condition is true, the widgets inside are drawn dimmed and ignore the mouse: the button never reports a
click, the slider can't be dragged. While it is false, the block does nothing special. The body always runs, so
the layout doesn't jump when the widgets are disabled. Blocks can be nested, and `nkx_disabled(ctx)` without a
condition always disables. Compare the first picture of this chapter (saving not allowed) with the third (allowed).

`nkx_disabled` must be used inside a window; it applies to the widgets of that window, groups included.

## Things to try

- Add the remaining presets (`catppuccin_frappe`, `catppuccin_macchiato`) to the combo box.
- In `apply_look`, set `style.window.spacing` to `{8, 8}` and watch every row spread out. Then move the line
  *before* `set_style_colors` and see it lost.
- Make a "Flat" button that stays readable: add a second override for `button.text_normal` (that is a job for an
  `nkx::style_scope`).
- Put the "Allow saving" check box inside the `nkx_disabled` block. Once you clear it, you can never check it again:
  a disabled widget ignores the mouse.
- Move the two `style_override` lines of the "Notice" window inside the `nkx_window` block. The border goes back
  to normal: by the time the window ends and draws it, the overrides are gone.

## What's next

This chapter ends Part I. You now know the whole wrapper: windows, layout, widgets, text, popups and menus,
drawing, and style. That is enough to build tools, editors and game interfaces.

Part II adds the toolkit, `nkx::ui`, for applications that should feel like desktop programs: windows with frames
that minimize and maximize, a keyboard focus that Tab moves, menus with Alt shortcuts, dialogs. The next chapter
explains what it adds and why.

Next: [9. Why a toolkit](09-toolkit.md).
