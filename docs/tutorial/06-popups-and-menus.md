# 6. Popups, menus and tooltips

In this chapter you will:

- give a window a menu bar with drop-down menus, using `nkx_menubar`, `nkx_menu` and `nkx::menu_item`;
- open right-click menus on any widget with `nkx_context_menu`;
- show popups (an About box, a "Clear all?" question) with `nkx_popup` and a `bool` you own;
- add tooltips, from a line of text to a whole panel of widgets;
- build a combo box with any content, with `nkx_dropdown`.

The program for this chapter is
[`examples/tutorial/06_popups_and_menus.cc`](../../examples/tutorial/06_popups_and_menus.cc). It is a small contact
list.

![The Contacts window with its File menu open](images/06-menu.png)

## What a popup is

Everything in this chapter is built on one Nuklear idea, the **popup**: a small window that belongs to the window
being built, drawn on top of it, with its own rows of widgets inside. A drop-down menu is a popup under its
header, a context menu is a popup at the mouse, a tooltip is a popup that follows the mouse, and a combo box's list
is a popup under the combo.

Three rules hold for all of them:

1. **You build a popup inside its window's block**, like any widget, and its body runs only while it is open.
   Inside the body you lay out rows exactly as in a window.
2. **A window shows one popup at a time.** While a menu is open, a tooltip of the same window doesn't show, and a
   second popup asked for in the same window isn't opened.
3. **Nuklear remembers which popup is open**, the same way it remembers where a window was dragged. For menus,
   context menus and tooltips you don't keep any state. For a plain popup (`nkx_popup`) you do: a `bool`.

The whole window is built by four functions, one per part:

```cpp
nkx_window(ctx, "Contacts", nkx::rect(20, 20, 400, 400), flags) {
    menu_bar(ctx);
    contact_list(ctx);
    tag_color(ctx);
    popups(ctx);
}
```

Splitting the UI into functions that each take `ctx` is a good habit as programs grow: they are ordinary
functions, called inside the window's block, every frame.

## The menu bar

```cpp
// The menu bar: first in the window, so it stays at the top while the rest scrolls
void menu_bar(nkx::context_ref ctx) {
    nkx_menubar(ctx) {
        nkx_row(ctx, 25, nkx::px(45), nkx::px(45), nkx::px(45)) {
            nkx_menu(ctx, {160, 0}, "File") {
                nkx_grid(ctx, 25, 1) {
                    if (nkx::menu_item(ctx, "New contact")) {
                        m_contacts.push_back({"New contact " + std::to_string(++m_added), "new@example.com"});
                    }
                    if (nkx::menu_item(ctx, "Clear all...")) {
                        m_confirm_clear = true; // the "..." means: a question follows
                    }
                    if (nkx::menu_item(ctx, "Quit")) {
                        quit();
                    }
                }
            }
```

Three layers work together here:

- **`nkx_menubar(ctx)`** marks the window's menu bar. Rows built inside it stay at the top of the window while the
  rest of the content scrolls. It must be the first thing in the window.
- **A row** holds the menu headers, one per cell: here three columns of 45 pixels for "File", "View" and "Help".
  A menu header is a widget like any other, so you choose the widths, as in any row.
- **`nkx_menu(ctx, size, title)`** places a header in the next cell. When the user clicks it, the menu opens, and
  the block runs while it is open. `size` is `{width, maximum height}` of the drop-down: the menu is as tall as its
  content, up to that height; 0 for the height means "as much room as there is down to the window's bottom".

Inside the menu, you lay out rows as in a window. A menu with several items needs a row for each, so this one
uses `nkx_grid(ctx, 25, 1)`, which repeats a 25-pixel, one-column row for as many widgets as you put in it. (A
plain `nkx_row(ctx, 25, 1)` holds exactly one widget; giving it three is a mistake that a debug build stops at.)

**`nkx::menu_item(ctx, text...)`** is the menu's button: it returns a result that tests `true` when clicked, and
clicking it also closes the menu. Its text is joined like a label's, and it can carry an icon first or last, as
`nkx::button` can. Clicking outside the menu closes it too.

The menu's title is also its **identity**: Nuklear recognizes the open menu by it. It must be unique in the window
and must not change while the menu is open. If a title should change ("Recent (3)"), give the menu a fixed id:
`nkx_menu(ctx, {.id = nkx::id{"recent"}}, {160, 0}, title)`.

"Quit" calls `quit()`, which `examples::app` inherits from lib_sdlpp's application class: the program ends after
this frame.

### Windows conventions

Two small conventions from Windows appear in this menu. An item that opens a dialog or asks a question ends with
"...", like "Clear all..." here: the user knows that clicking it doesn't act at once. And an item that acts at
once, like "New contact", has no dots.

The wrapper's menus are plain Nuklear menus: no Alt key, no underlined letters, no keyboard navigation. Escape does
close an open menu, as a click outside does; the same goes for every popup in this chapter. In the tutorial's
programs Escape also quits, but only when nothing is open: `examples::app` asks `nkx::any_popup_open(ctx)` first
(chapter 9 shows its event handler). The toolkit's menus (chapter 11) add the rest.

## Any widget in a menu, and `nkx::close_menu`

A menu's body is an ordinary panel, so it can hold check boxes, sliders, even text fields. The View menu holds a
check box:

```cpp
nkx_menu(ctx, {160, 0}, "View") {
    nkx_row(ctx, 25, 1) {
        // Any widget works in a menu; a check box doesn't close it by itself
        if (nkx::checkbox(ctx, m_show_email, "Show e-mail")) {
            nkx::close_menu(ctx);
        }
    }
}
```

Only `nkx::menu_item` closes a menu when clicked. Other widgets leave it open, which is right for a slider you
drag several times, but not for a check box that is a menu command. `nkx::close_menu(ctx)` closes the menu (or
other popup) being built; it disappears in the next frame.

## Context menus

A **context menu** is the menu that opens on a right-click. In Nuklear, it is tied to a rectangle on the screen,
the **trigger**: a right-click inside it opens the menu at the mouse. The rectangle is usually a widget's
`bounds`, which every widget result carries. Each contact in the list gets its own:

```cpp
for (std::size_t i = 0; i < m_contacts.size(); ++i) {
    const contact& c = m_contacts[i];
    nkx::rect row_bounds;
    nkx_row(ctx, 24, 1) {
        const auto row = m_show_email ? nkx::selectable(ctx, m_selected, i, c.name, " <", c.email, ">")
                                      : nkx::selectable(ctx, m_selected, i, c.name);
        row_bounds = row.bounds;
        if (row.hovered) {
            nkx::tooltip(ctx, c.email);
        }
    }
    nkx_context_menu(ctx, {150, 120}, row_bounds) {
        nkx_grid(ctx, 25, 1) {
            if (nkx::menu_item(ctx, "Duplicate")) {
                to_copy = i;
            }
            if (nkx::menu_item(ctx, "Delete")) {
                to_delete = i;
            }
        }
    }
}
```

`nkx_context_menu(ctx, size, trigger)` takes the menu's `{width, maximum height}` (both must be positive here) and
the trigger rectangle. Inside, `nkx::menu_item` works as in a drop-down menu.

![The context menu of "Grace Hopper", opened with a right-click](images/06-context-menu.png)

Context menus have no title, so Nuklear tells them apart by their **order** in the window: the first context menu
built, the second, and so on. Build them every frame in the same order, as you do with text fields.

### Don't change a list while you walk it

The menu items don't delete or duplicate the contact on the spot. They only remember which one:

```cpp
// The list isn't changed inside the loop that walks it: the menus remember what to do, done after it
std::optional<std::size_t> to_copy;
std::optional<std::size_t> to_delete;
```

and the change is made after the loop:

```cpp
if (to_copy) {
    m_contacts.push_back(m_contacts[*to_copy]);
}
if (to_delete) {
    m_contacts.erase(m_contacts.begin() + static_cast<std::ptrdiff_t>(*to_delete));
}
```

Erasing an element in the middle of the loop would invalidate `c` and shift the remaining contacts under the
widgets being built. This "remember now, act after" pattern is common in immediate-mode code: the frame is busy
describing the UI, and changes to the data that the UI walks wait until it is done.

## Popups you open: `nkx_popup`

Menus open themselves when clicked. An About box or a question opens when *your* code decides, so you keep its
state in a `bool`:

```cpp
bool m_show_about = false;
```

The Help menu sets it:

```cpp
if (nkx::menu_item(ctx, "About...")) {
    m_show_about = true;
}
```

and the popup is built every frame, showing itself while the `bool` is true:

```cpp
nkx_popup(ctx, {.flags = nkx::popup_flags::title | nkx::popup_flags::closable}, m_show_about, "About",
          {40, 60, 300, 120}) {
    nkx_row(ctx, 20, 1) {
        nkx::label(ctx, "Contacts 1.0");
    }
    nkx_row(ctx, 20, 1) {
        nkx::label(ctx, "A nuklearpp tutorial program.");
    }
}
```

![The About popup over the contact list](images/06-about.png)

The arguments, in order:

- **options**, optional: `nkx::popup_options` with `flags` (`title` for a header, `closable` for a close button
  in it, `no_scrollbar`, `scroll_auto_hide`) and `fit_height`;
- **`open`**, the `bool&` that shows the popup. The popup keeps a reference to it: its close button, and Escape,
  set it to false for you;
- **the title**, which is also the popup's identity in the window (unique, and unchanging);
- **the bounds**, relative to the window's content area (not to the screen).

To close the popup from code, set the `bool` to false, inside the popup or anywhere else. The question popup does
that with its buttons:

```cpp
nkx_popup(ctx, {.flags = nkx::popup_flags::title, .fit_height = true}, m_confirm_clear, "Clear all",
          {40, 60, 300, 200}) {
    nkx_row(ctx, 25, 1) {
        nkx::label(ctx, "Remove all ", m_contacts.size(), " contacts?");
    }
    nkx_row(ctx, 28, 2) {
        if (nkx::button(ctx, "Yes")) {
            m_contacts.clear();
            m_confirm_clear = false; // closes the popup
        }
        if (nkx::button(ctx, "No")) {
            m_confirm_clear = false;
        }
    }
}
```

With `.fit_height = true`, the popup is only as tall as its content, and the bounds' height is its maximum.

While a popup is open, its window takes no input: the user can't click the list behind the question. That makes
`nkx_popup` a **modal** popup for its window, much like a message box in Windows. Other windows still work,
though; the toolkit's modals and message boxes (chapter 13) block the whole application.

Remember rule 2: one popup per window at a time. If `m_show_about` became true while a menu of the same window was
open, the About popup couldn't open; Nuklear would refuse it and the wrapper would set `m_show_about` back to
false. Opening a popup from a menu item is fine, because clicking the item closes the menu in the same frame.

## Tooltips

A **tooltip** is the little box that appears while the mouse rests on something. In immediate mode it needs no
state at all: in the frame the mouse is over a widget, call `nkx::tooltip`, and the tooltip shows at the mouse for
that frame.

```cpp
if (row.hovered) {
    nkx::tooltip(ctx, c.email);
}
```

`hovered` is in the result of every widget, labels included. `nkx::tooltip` joins its arguments like a label, so
`nkx::tooltip(ctx, "Removes ", count, " entries")` works.

For more than a line of text, `nkx_tooltip_panel(ctx, width)` opens a tooltip in which you lay out rows of any
widgets:

```cpp
// A tooltip with rows of widgets in it, left of the mouse (its top-right corner at the mouse)
if (nkx::label(ctx, nkx::align::right, "(?)").hovered) {
    nkx_tooltip_panel(ctx, {.anchor = nkx::tooltip_anchor::top_right}, 300) {
        nkx_row(ctx, 20, 1) {
            nkx::label(ctx, "Right-click a contact for its menu.");
        }
        nkx_row(ctx, 20, 1) {
            nkx::label(ctx, m_tag_color, "Contacts: ", m_contacts.size());
        }
    }
}
```

![A tooltip panel left of the "(?)" label, with two lines, the second in the tag color](images/06-tooltip-panel.png)

Both forms take an optional `nkx::tooltip_options` first: `anchor` says which point of the tooltip sits at the
mouse (`top_left`, `top_center`, ... `bottom_right`), and `offset` moves it by some pixels. The "(?)" label is at
the right edge of the window, so its tooltip is anchored by its top-right corner, to open to the left of the mouse
instead of off the edge of the screen.

A tooltip doesn't show while a menu of its window is open (rule 2 again).

## Combo boxes with any content: `nkx_dropdown`

Chapter 4 showed `nkx::combo`, which picks one item from a list. Its list is a popup too, and `nkx_dropdown` gives
you that popup to fill as you like:

```cpp
nkx_dropdown(ctx, {200, 220}, m_tag_color) {
    nkx_row(ctx, 150, 1) {
        nkx::color_picker(ctx, m_tag_color);
    }
    nkx_row(ctx, 25, 1) {
        (void)nkx::menu_item(ctx, "Done"); // a menu item closes a dropdown, as it closes a menu
    }
}
```

The arguments are the popup's `{width, maximum height}` (a width of 0 takes the header's width) and then the
**header**, what the closed combo shows:

- text pieces, joined like a label: `nkx_dropdown(ctx, {200, 200}, "Volume: ", volume)`;
- a single color, shown as a swatch, as here;
- an `nkx::symbol` or an image, optionally followed by text.

![The dropdown open, with a color picker and a Done item](images/06-dropdown.png)

The color picker changes `m_tag_color` directly, so the header's swatch follows it as you drag. "Done" is an
`nkx::menu_item` only for the way it closes the popup; it does nothing else, so its result is discarded with
`(void)` (menu items are `[[nodiscard]]`). Clicking outside the dropdown, or Escape, closes it too.

Like context menus, dropdowns and combos are told apart by their order in the window: build them in the same
order every frame.

## Things to try

- Add an Edit menu with a "Rename" item that is greyed out unless a contact is selected. (Chapter 8 shows
  `nkx_disabled`; until then, show the item only when there is a selection.)
- Give the About popup an OK button that closes it, and remove the `closable` flag.
- Add a context menu to the empty part of the window: take `nkx::content_region(ctx)` as the trigger, and build it
  *after* the contacts' menus. Which one opens when you right-click a contact?
- Use `{.anchor = nkx::tooltip_anchor::bottom_center, .offset = {0, -15}}` for the contacts' tooltips, so they
  appear above the mouse.
- Put an `nkx::slider` in the View menu, for the height of the list's rows.

## What's next

So far, every pixel on the screen came from a ready-made widget. The next chapter draws your own: shapes, text and
images on a canvas, custom widgets that react to the mouse, and fonts.

Next: [7. Drawing](07-drawing.md).
