# 10. Framed windows

In this chapter you will:

- open **framed windows** with `nkx_ui_window`: windows with a caption, caption buttons, sizing borders and a
  system menu, that minimize and maximize;
- choose their behavior with `window_options`, and keep their place in a `window_state`;
- react to their events: closed, activated, shown differently, a system menu item chosen;
- show and hide a window with a `bool`, open new windows where Windows would, and bring a window to the front;
- build a taskbar from a bar (`nkx_ui_bar`) and the list of windows (`window_list`).

The program for this chapter is
[`examples/tutorial/10_framed_windows.cc`](../../examples/tutorial/10_framed_windows.cc).

![An Editor window, a Notes window, a Palette, two documents and a taskbar](images/10-windows.png)

## From Nuklear's windows to framed windows

In [chapter 2](02-windows.md) you met Nuklear's windows: a title bar you can drag, a corner to size from, a
minimize and a close button, all switched on by flags. They are fine for tools and in-game panels. A desktop
application needs more from its windows: sizing from every border and corner, maximizing to fill the screen,
minimizing to an icon or a taskbar button, a system menu with Move and Size for the keyboard, Alt+F4, an *active*
window whose caption stands out, palettes that stay on top.

A **framed window** is a Nuklear window whose frame the toolkit runs. Nuklear still keeps the window (its place in
the stacking order, its clipping, its scrolling), so the inside, the **client area**, is an ordinary window body:
rows, wrapper widgets and toolkit controls all work there as before. The toolkit takes care of the **frame**:
before the window's widgets see the mouse, it checks whether a press is on the caption, a button or a border, and
moves, sizes, minimizes or closes the window. A **window painter** lays the frame out and draws it, so the frame can
look like Windows 3.1, Windows 95 or your game (chapter 9 introduced painters).

```cpp
nkx_ui_window(ui, "editor", m_editor,
              {.title = "Editor", .buttons = all_buttons, .system_box = true, .sizable = true,
               .min_size = {220, 140}, .minimize = nkx::ui::on_minimize::icon}) {
    nkx_row(ui, 22, 1) {
        nkx::label(ui, "Drag the caption or a border.");
    }
    ...
}
```

`nkx_ui_window` works like `nkx_window`: its body builds the client area, and runs only while there is a client
area to build (not while the window is hidden, collapsed to its caption or an icon). The window ends at the closing
brace. Use it at the frame's top level, never inside another window.

Its arguments are the toolkit context, the window's **name**, its **state** (optional) and its **options**.

## The name and the title

The name, `"editor"`, is the window's identity, as for Nuklear's windows: it must be unique and must not change.
The **title** is what the caption shows, `window_options::title`. Leave the title out and the caption shows the
name: the program's documents are named "Document 1", "Document 2", and that is also their caption.

## The options

`window_options` describes what the window can do. You pass it each time the window is built, so you can change it
at any time (a document that becomes read-only loses its close button, say). It is an aggregate with defaults:
name only the fields you want, in their declared order (C++ requires that order for designated initializers). The
most useful fields, in that order:

| Field | Default | What it does |
|---|---|---|
| `title` | the name | The caption's text. |
| `kind` | `frame_kind::window` | `window`, `dialog` (a fixed frame), `tool` (a small caption, for palettes), `none` (no frame at all). |
| `buttons` | `caption_buttons::close` | Which caption buttons: `close`, `minimize`, `maximize`, combined with `\|`; `none` for no buttons. |
| `system_box` | `false` | A box at the caption's left that opens the system menu. |
| `system_menu_items` | the toolkit's | Items for the system menu, replacing the standard ones (below). |
| `menu_bar` | `false` | A menu bar row under the caption (chapter 11). |
| `movable` | `true` | The caption drags the window. |
| `sizable` | `false` | The borders and corners size the window. |
| `on_top` | `false` | Kept above the windows that aren't (palettes, "Always on Top"). |
| `min_size`, `max_size` | 80 × 40, unlimited | The limits for sizing. |
| `minimize` | `on_minimize::collapse` | What minimizing does (below). |
| `move` | `move_mode::live` | `outline`: an outline follows the mouse, and the window jumps when it is released. |
| `keep_visible` | 24 | How much of the caption must stay on the screen when the window is dragged. |
| `snap` | 0 | Snap to the screen's and other windows' edges within this distance while moving. |
| `scrollbars` | `false` | The client area scrolls. |
| `initial_focus` | none | The control that gets the keyboard focus when the window comes up (chapter 9's identities). |

The program's three kinds of windows use them like this:

```cpp
using nkx::ui::caption_buttons;
constexpr auto all_buttons = caption_buttons::close | caption_buttons::minimize | caption_buttons::maximize;
```

- **Editor**, the main window: all three buttons, a system box, sizable, a minimum size, and minimized to an icon.
- **Notes**: close and minimize, a system box with the application's own menu, sizable.
- **Palette**: a `tool` window, `on_top`, with the default close button.

The window's outer size includes the frame. When you know the size the *client area* should have,
`nkx::ui::outer_size(ui, client_size, options)` adds the current painter's frame around it.

## The state

`window_state` is plain data, the part of a window worth saving between runs of the program:

```cpp
nkx::ui::window_state m_editor{.bounds = {20, 20, 360, 280}};
```

| Field | Meaning |
|---|---|
| `bounds` | The window's outer rectangle when it is shown normally (its **restored** bounds). |
| `show` | How it is shown: `show_state::normal`, `minimized`, `maximized` or `hidden`. |
| `icon_at` | Where its icon is while it is minimized to one; empty: the first free place. |
| `restore_maximized` | Whether restoring it from minimized should maximize it (it was maximized before). |

The toolkit changes these as the user drags, sizes, minimizes and maximizes; you may change them between frames
too. Setting `show` is how a program minimizes, maximizes, hides or shows a window from code:
`m_editor.show = nkx::ui::show_state::maximized;`. Moving a window from code is writing `bounds`.

`nkx::ui::restore(state)` does what a Restore command does: a minimized or hidden window comes back normal (or
maximized, if `restore_maximized` says so); a maximized one becomes normal.

### Who owns the state

As chapter 9 explained, there are two ways. The Editor's state is the program's member, passed to `nkx_ui_window`.
The Palette passes none, so the toolkit keeps it, pinned under the window's name, and
`nkx::ui::window_state_of(ui, name)` reaches it:

```cpp
nkx::ui::window_state& state = nkx::ui::window_state_of(ui, "palette");
if (!m_palette_placed) { // the kept state starts at window_state's default place: move it once
    state.bounds = {660, 20, 120, 70};
    m_palette_placed = true;
}
nkx_ui_window(ui, "palette", {.title = "Palette", .kind = nkx::ui::frame_kind::tool, .on_top = true}) {
    nkx_row(ui, 24, 1) {
        nkx::label(ui, "Always on top");
    }
}
if (state.closed) {
    state.show = nkx::ui::show_state::hidden; // the toolkit only reports a close
}
```

A kept state starts at `window_state`'s defaults, so the program moves it once. Owning the state is usually
simpler; the kept form suits windows whose place nobody cares about.

## Events

A framed window's events are fields of its state. They are cleared when the window is built and set during that
build, so you read them right after the window's scope (or anywhere until the window is built again):

| Event | Set when |
|---|---|
| `closed` | The close button, the system menu's Close, or Alt+F4 while the window is active. |
| `activated` | The window became the active one, for whatever reason. |
| `show_changed` | The toolkit changed `show`: a caption button, the system menu, a double click, a key. |
| `minimize_requested` | Minimizing was asked for (useful with `on_minimize::report`, below). |
| `icon_clicked` | The window's icon was clicked. |
| `menu_command` | An application item of the system menu was chosen: its `id`. |

The program writes them to a small log, shown in the Editor:

```cpp
void report(const std::string& who, const nkx::ui::window_state& s) {
    constexpr std::array<const char*, 4> shows{"normal", "minimized", "maximized", "hidden"};
    if (s.activated) {
        log(who + " activated");
    }
    if (s.show_changed) {
        log(who + " is now " + shows[static_cast<std::size_t>(s.show)]);
    }
    if (s.closed) {
        log(who + " closed");
    }
    if (s.menu_command) {
        log(who + ": system menu item " + std::to_string(*s.menu_command));
    }
}
```

`show_changed` only reports what the *toolkit* changed. When your own code sets `show`, you know already.

### Closing is your decision

The toolkit never closes a window on its own. `closed` reports that the user asked; what happens is up to you. The
program shows three answers:

- **The main window** ends the program, as closing an application's main window does on Windows:

  ```cpp
  report("Editor", m_editor);
  if (m_editor.closed) {
      quit(); // closing the main window ends the program, as on Windows
  }
  ```

- **The Palette** is hidden (the code above), and the Editor's "Palette" button shows it again with
  `nkx::ui::restore(nkx::ui::window_state_of(ui, "palette"))`.
- **A document** is removed from the program's list. A window that isn't built any more is gone:

  ```cpp
  void documents(nkx::ui::context& ui) {
      for (auto it = m_documents.begin(); it != m_documents.end();) {
          nkx_ui_window(ui, it->name, it->state, {.buttons = all_buttons, .sizable = true}) {
              nkx_row(ui, 22, 1) {
                  nkx::label(ui, "This is ", it->name, ".");
              }
          }
          report(it->name, it->state);
          it = it->state.closed ? m_documents.erase(it) : std::next(it); // not built again: gone
      }
  }
  ```

  This is immediate mode again: the windows on the screen are the documents in your list, nothing more.

A real editor would ask "Save changes?" before any of these. Chapter 13 shows the message box for that.

### Shown while a `bool` is true

The most common answer, "hide it, and show it again later", has a form of its own. Pass a `bool&` before the
state:

```cpp
nkx_ui_window(ui, "notes", m_notes_open, m_notes,
              {.title = "Notes", .buttons = caption_buttons::close | caption_buttons::minimize,
               .system_box = true, .system_menu_items = notes_menu, .sizable = true}) {
    nkx_row(ui, 80, 1) {
        nkx::label_wrap(ui, m_note);
    }
}
```

While `m_notes_open` is false the window is hidden, its state kept. Its close sets `m_notes_open` to false. Set it
to true again and the window comes up as a new window does: active and on top. The Editor has a check box bound to
the same `bool`, so the check box and the window's close button stay in step by themselves:

```cpp
nkx::ui::checkbox(ui, "&Notes", m_notes_open); // shows and hides the Notes window
```

This is the same idea as the wrapper's `nkx_window(ctx, open, ...)` form from chapter 2. There is also a form with
the `bool` and no state, `nkx_ui_window(ui, name, open, options)`.

## Minimize and maximize

The maximize button (or a double click on the caption) makes the window fill the **work area**, and turns into a
"restore" button. The restored bounds are kept in `bounds`, so restoring puts the window back where it was.

![The Editor maximized over the work area, the taskbar still visible below it](images/10-maximized.png)

What the minimize button does is the window's choice, `window_options::minimize`:

| `on_minimize::` | The window... |
|---|---|
| `collapse` (the default) | shrinks to its caption; the minimize button then restores it. |
| `icon` | becomes an icon on the desktop, at the work area's bottom left. Click it for its system menu, drag it to move it, double-click it to restore it. |
| `hide` | is hidden; the program shows it again (from a taskbar, a menu). |
| `report` | doesn't change at all: only `minimize_requested` is set, and the program decides (to minimize it into its own dock, say). |

The Editor minimizes to an icon (Windows 3.1's way); Notes collapses to its caption, the default:

![The Editor as an icon at the bottom left, the Notes window collapsed to its caption](images/10-icon.png)

`nkx::ui::arrange_window_icons(ui)` lines the desktop's icons up again, as Windows 3.1's Task List did.

## The system menu

On Windows, every window has a **system menu**: Restore, Move, Size, Minimize, Maximize, Close. It opens from the
box at the left of the caption (`system_box = true`), from an icon, and it works from the keyboard. Its commands are
grayed when they don't apply: Restore while the window is normal, Size unless it is sizable, Maximize without a
maximize button.

![The Editor's system menu: Restore grayed, Move, Size, Minimize, Maximize, Close Alt+F4](images/10-editor-menu.png)

Move and Size work the Windows way: choose Move, and the arrow keys (or the mouse) move the window until Enter or a
click; Escape puts it back.

A window can have its own items instead. `system_menu_items` takes a list of `system_menu_item`s. An item with a
`command` is one of the toolkit's commands, grayed and carried out by the toolkit; an item with no command is the
application's, reported in `menu_command` with its `id`:

```cpp
/// The Notes window's system menu: the toolkit's commands, and one item of the application's
constexpr int clear_notes = 1;
constexpr std::array<nkx::ui::system_menu_item, 6> notes_menu{{
    {.text = "&Restore", .command = nkx::ui::system_command::restore},
    {.text = "&Move", .command = nkx::ui::system_command::move},
    {.text = "Mi&nimize", .command = nkx::ui::system_command::minimize},
    {.separator = true},
    {.text = "C&lear the Notes", .id = clear_notes},
    {.text = "&Close\tAlt+F4", .command = nkx::ui::system_command::close},
}};
```

The `&` marks each item's mnemonic, and the text after a `\t` is shown in a right-hand column, the place for a
shortcut. After the window, the program checks the command:

```cpp
if (m_notes.menu_command == clear_notes) {
    m_note = "(cleared)";
}
```

`menu_command` is a `std::optional<int>`: empty when nothing was chosen, so the comparison is false then.

![The Notes window's own system menu, with "Clear the Notes"](images/10-system-menu.png)

## The active window

One framed window at a time is **active**: the one the user works in. It gets the keys (Tab, mnemonics, Alt+F4),
and a painter may draw its caption brighter. A press anywhere on a window activates it and brings it to the front; a
new window comes up active; when the active window is hidden or closed, the next one takes over. Each time, the
window's `activated` event is set.

From code:

- `nkx::ui::activate_window(ui, name)` makes a window active and brings it to the front (a hidden window, or one
  not built yet, is activated when it is next shown);
- `nkx::ui::is_window_active(ui, name)` and `nkx::ui::active_window(ui)` tell which one is.

## New windows: where?

When the user opens a new document, where should its window go? Windows answers with a **cascade**: each new window
a step down and to the right of the previous one, starting over before they run off the screen.
`nkx::ui::next_cascade_position` returns the next such place, within the work area or the rectangle you give it:

```cpp
void new_document(nkx::ui::context& ui) {
    // Where Windows would put a new window: one step down and right each time, here in the lower right
    const nkx::rect work = ui.work_area();
    const nkx::point at = nkx::ui::next_cascade_position(ui, nkx::rect(work.x + 300, work.y + 200,
                                                                        work.w - 300, work.h - 200));
    m_documents.push_back({"Document " + std::to_string(++m_document_count),
                           {.bounds = {at.x, at.y, 260, 150}}});
    nkx::ui::activate_window(ui, m_documents.back().name);
}
```

The new document's state starts at that place, and `activate_window` puts it in front even though the click that
created it was in the Editor.

## Bars and a taskbar

The last piece is the strip at the bottom of the screen. A **bar**, `nkx_ui_bar`, is a window without a frame at a
rectangle you give every frame. By default it stays above the other windows and doesn't take the activation from
them: clicking the taskbar leaves the active window active, which is exactly what a taskbar needs.
(`bar_options` changes that: `on_top`, `activates`, and `input = false` for a bar that is only painted.)

### The work area

If the taskbar covers the bottom of the screen, a maximized window must stop above it, and icons must line up above
it. The **work area** is the part of the screen windows live in. The program sets it at the start of each frame,
from the viewport `examples::app` set:

```cpp
// The desktop less the taskbar: maximized windows fill it, icons line up at its bottom
const nkx::rect screen = ui.viewport();
ui.set_work_area(nkx::rect(screen.x, screen.y, screen.w, screen.h - taskbar_height));
```

Unset, the work area is the whole viewport.

### The list of windows

`nkx::ui::window_list(ui)` returns the application's main windows: the framed windows of `frame_kind::window` (not
tool windows, dialogs or bars), in the order they were first built, each with its name, title, show state, and
whether it is active. That is what a taskbar shows. The program builds the bar after all the windows, so the list is
this frame's:

```cpp
void taskbar(nkx::ui::context& ui, nkx::rect screen) {
    const std::vector<nkx::ui::window_entry> windows = nkx::ui::window_list(ui);
    const nkx::rect bounds(screen.x, screen.y + screen.h - taskbar_height, screen.w, taskbar_height);
    nkx_ui_bar(ui, "taskbar", bounds) {
        nkx_row(ui, 22, static_cast<int>(windows.size()), 130) {
            for (const nkx::ui::window_entry& w : windows) {
                // The active window's button is drawn pressed, as on Windows' taskbar
                nkx::style_scope pressed;
                pressed.set_if(w.active, nkx::style(ui).button.normal, nkx::style(ui).button.active);
                if (nkx::button(ui, w.title)) {
                    from_taskbar(ui, w);
                }
            }
        }
    }
}
```

`nkx_row(ui, 22, count, 130)` makes `count` columns of 130 pixels each, and the `style_scope` from
[chapter 8](08-style.md) draws the active window's button pressed. The Palette has no button: it is a tool window.
A window the `bool& open` form hides isn't listed either, and a document leaves the list in the frame it is closed.

A taskbar button does what it does on Windows:

```cpp
/// A taskbar button: restore a minimized window, minimize the active one, activate any other
void from_taskbar(nkx::ui::context& ui, const nkx::ui::window_entry& w) {
    nkx::ui::window_state* state = state_of(w.name);
    if (state == nullptr) {
        return;
    }
    if (w.show == nkx::ui::show_state::minimized) {
        nkx::ui::restore(*state);
        nkx::ui::activate_window(ui, w.name);
    } else if (w.active) {
        state->show = nkx::ui::show_state::minimized;
    } else {
        nkx::ui::activate_window(ui, w.name);
    }
}
```

`state_of` finds the program's own state for a name (the Editor's, the Notes', a document's). Setting `show` to
`minimized` from code minimizes the window the way its options say: the Editor becomes an icon, a document
collapses to its caption.

## Things to try

- Give the Editor `.move = nkx::ui::move_mode::outline` and drag it; then `.snap = 12` and drag it near the
  screen's edges and the other windows.
- Change the documents' `minimize` to `on_minimize::hide`. The taskbar then becomes the only way back: click a
  hidden document's button. (Which branch of `from_taskbar` restores it? Add one.)
- Save the Editor's `m_editor.bounds` and `m_editor.show` when the program ends and load them when it starts: the
  window reopens where the user left it.
- Add an "About" item to the Notes' system menu, with its own id, and log it.
- Give the documents' windows `.kind = nkx::ui::frame_kind::tool`: they leave the taskbar.

## What's next

The Editor's frame has room for a menu bar (`window_options::menu_bar`). The next chapter fills it: the toolkit's
menus, with mnemonics and shortcuts, and the keyboard in general.

Next: [11. Menus and the keyboard](11-menus-and-keyboard.md).
