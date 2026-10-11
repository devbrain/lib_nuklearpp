# 2. Windows

In this chapter you will:

- learn the difference between a window's **name** and its **title**, and why it matters;
- choose a window's look and behavior with flags;
- see which state is yours and which state Nuklear keeps for you;
- show, hide and close windows, the right way and the way that loses their position;
- ask questions about windows, and move, raise and fold them from code.

The program for this chapter is [`examples/tutorial/02_windows.cc`](../../examples/tutorial/02_windows.cc). It opens
five windows: a control panel, a tool palette that can be closed, a counter whose title changes, a notes window that
comes and goes, and a status strip at the bottom.

![The chapter's program: a control panel, a tool palette, a counter and a status strip](images/02-windows.png)

## The program's shape

From this chapter on, every program derives from `examples::app` and writes only the "build" phase of the frame
loop. This one splits its `build` into one function per window, which is a good habit as soon as you have more than
one:

```cpp
void build(nkx::context_ref ctx) override {
    build_status(ctx);   // the order of these calls doesn't decide which window is on top
    build_control(ctx);
    build_tools(ctx);
    build_counter(ctx);
    if (m_show_notes) {  // built only while wanted: Nuklear forgets it when it is not
        build_notes(ctx);
    }
}
```

Remember that `build` runs every frame. Each `build_*` function describes its window as it is *now*. There is no
"create the window" step anywhere: the first time Nuklear sees a window's name, it makes the window; every later
frame, the same name finds the same window again.

## The four forms of `nkx_window`

Chapter 1 used the simplest form, `nkx_window(ctx, title, bounds, flags)`. There are four, and they differ in two
independent choices: does the window have a separate name, and does a `bool` of yours show and hide it?

| Form | Use it when |
|---|---|
| `nkx_window(ctx, title, bounds, [flags])` | the title never changes: it is also the window's identity |
| `nkx_window(ctx, name, title, bounds, [flags])` | the title changes (a document name, a count): `name` stays fixed |
| `nkx_window(ctx, open, title, bounds, [flags])` | the window can be closed or hidden: `open` is your `bool&` |
| `nkx_window(ctx, open, name, title, bounds, [flags])` | both |

Every form takes the context first and the flags last; the flags can be left out. The body in braces runs only
while the window is shown and not folded, and the window always ends at the closing brace.

## Names and titles

A window's **name** is how Nuklear recognizes it from one frame to the next. Its **title** is the text drawn in its
title bar. In the short form they are the same string, and that is fine as long as the text never changes.

But suppose you want the title to show a count, "Clicks: 3". If you passed that as the only string, then every
click would give Nuklear a name it has never seen: it would make a new window at the starting position (forgetting
where the user dragged the old one), and throw the old one away a frame later. So the counter window uses the
form with a separate name:

```cpp
void build_counter(nkx::context_ref ctx) {
    const std::string title = "Clicks: " + std::to_string(m_clicks);
    nkx_window(ctx, counter_name, title, nkx::rect(340, 260, 200, 90), movable_window) {
        nkx_row(ctx, 30, 1) {
            if (nkx::button(ctx, "Click me")) {
                ++m_clicks;
            }
        }
    }
}
```

`counter_name` is the constant `"counter"`. The name is never shown; the title follows `m_clicks` every frame, and
the window stays where the user put it. (Names and titles can be any string type: string literals,
`std::string`, `std::string_view`.)

Two rules about names:

- **A name must be unique.** Two windows begun with the same name in one frame are the same window begun twice,
  and Nuklear stops on an assertion.
- **A name must be stable.** It identifies the window's remembered state: its position, size, scroll offset and
  whether it is folded.

## Flags

The last argument says what the window looks like and what the user may do with it. Flags are values of the enum
`nkx::window_flags`, combined with `|`:

```cpp
// The flags of an ordinary movable window, reused below
constexpr auto movable_window = window_flags::title | window_flags::border | window_flags::movable;
```

(The program says `using nkx::window_flags;` once at the top, so it can write `window_flags::title`.) Combining
flags gives an `nkx::flags<window_flags>`, a small type-safe set that you can store in a constant, as here, and
extend: `movable_window | window_flags::scalable`.

| Flag | Effect |
|---|---|
| `title` | A title bar with the title in it. |
| `border` | A border around the window. |
| `movable` | The user can drag the window by its title bar. |
| `scalable` | The user can resize the window by dragging its bottom-right corner. |
| `scale_left` | With `scalable`: the resize corner is the bottom-left one. |
| `closable` | A close button (×) in the title bar. Needs the `bool& open` forms; see below. |
| `minimizable` | A button that folds the window up to its title bar, and unfolds it again. |
| `no_scrollbar` | No scrollbar, even when the contents are taller than the window. |
| `scroll_auto_hide` | The scrollbar hides itself after a while without scrolling. |
| `background` | The window always stays behind the other windows. |
| `no_input` | The window ignores the mouse and the keyboard. |

With no flags at all you get a plain rectangle: no title bar, no border, fixed in place. That is what the status
strip at the bottom of the screen is, plus two flags:

```cpp
nkx_window(ctx, "Status", nkx::rect(0, 570, 800, 30),
           window_flags::background | window_flags::no_scrollbar) {
    nkx_row(ctx, 20, 1) {
        nkx::label(ctx, "Focused: ", focused_name(ctx));
    }
}
```

`background` keeps it under every other window, even when it is clicked, so a dragged window passes over it, as
over a taskbar or a status bar. `no_scrollbar` stops Nuklear from reserving room for a scrollbar in such a thin
window.

If you know Windows, `minimizable` may surprise you: Nuklear's "minimize" folds the window to its title bar where it
is, like the "roll up" of some Linux window managers; there is no taskbar to minimize to. (Part II's toolkit has
windows that minimize to icons and maximize, as Windows does.)

### The bounds are a starting point

The rectangle `nkx::rect(x, y, width, height)` is where the window *starts*. For a window that is `movable` or
`scalable`, Nuklear uses it only on the first frame; afterwards it keeps the position and size the user gave the
window, and ignores the rectangle you pass. A window that is neither (like the status strip) is put at the
rectangle you pass every frame, so you can move it from code just by passing a different one.

## Who owns the state

In an immediate-mode GUI, it is worth being clear about who remembers what between frames:

| You keep | Nuklear keeps (by the window's name) |
|---|---|
| everything the window shows: `m_clicks`, `m_tool` | the window's position and size |
| whether the window should be shown: `m_show_tools` | its scroll offset |
| | whether it is folded |
| | which window is on top, and which has the focus |

Nuklear keeps its part only for windows that are begun every frame. **A window that is not begun in a frame is
thrown away**, with everything Nuklear knew about it. The next time you begin it, it is a new window, back at its
starting rectangle.

That gives two ways to show and hide a window, and the program uses both.

### Showing and hiding with `bool& open`

The Tools window is shown while `m_show_tools` is true:

```cpp
void build_tools(nkx::context_ref ctx) {
    nkx_window(ctx, m_show_tools, tools_name, nkx::rect(340, 60, 200, 160),
               movable_window | window_flags::closable | window_flags::minimizable) {
        nkx_row(ctx, 30, 2) {
            if (nkx::button(ctx, "Pen")) {
                m_tool = "Pen";
            }
            if (nkx::button(ctx, "Brush")) {
                m_tool = "Brush";
            }
        }
        nkx_row(ctx, 20, 1) {
            nkx::label(ctx, "Tool: ", m_tool);
        }
    }
}
```

`build_tools` is called every frame, whatever `m_show_tools` holds. When it is `false`, the window is still begun,
but hidden: nothing is drawn, the body doesn't run, and Nuklear keeps the window's position, size and scroll. When
it becomes `true` again, the window reappears where it was, on top of the others and with the focus.

The variable works both ways. The Control window's "Hide Tools" button sets it, and the window's own close button
(the × that `closable` adds) clears it: in the frame the user clicks ×, the wrapper sets `m_show_tools` to
`false`. Your program sees the window closed simply by reading its own `bool`:

```cpp
nkx_row(ctx, 30, 1) {
    if (nkx::button(ctx, m_show_tools ? "Hide Tools" : "Show Tools")) {
        m_show_tools = !m_show_tools;
    }
}
```

Here the user has closed Tools with its × and the button now offers to show it again:

![Tools closed by its close button; the Notes window shown and dragged](images/02-closed.png)

This is also why `closable` requires the `bool& open` forms. Without a variable to clear, a closed window would stay
hidden with no way for your program to bring it back. A debug build stops with a message if you try.

### Showing and hiding by not building

The other way is plain C++: don't call the window's code.

```cpp
if (m_show_notes) {  // built only while wanted: Nuklear forgets it when it is not
    build_notes(ctx);
}
```

This works, and it's tempting, but the Notes window doesn't survive being hidden. Show it, drag it somewhere,
hide it and show it again: it is back at its starting rectangle, because in between Nuklear threw it away.
Use this way for things that should start fresh each time, and the `open` form for windows the user arranges.

## Several windows

Nuklear draws the windows in its own order, not in the order your code begins them. The most recently clicked
window is on top and has the **focus**: it gets the keyboard, and it is the one whose resize corner shows. Clicking
a window brings it to the front, and the click still goes on to the widget under the mouse, so the user never has
to click twice. Where a window is covered by another, its widgets don't react to the mouse.

So the order of your `build_*` calls doesn't matter for what is on top; only the `background` flag changes the
stacking, and only to keep a window at the bottom.

## Asking about the window being built

Inside a window's body, `nkx::current_window(ctx)` answers questions about that window:

```cpp
// Questions about the window being built
const nkx::window_view self = nkx::current_window(ctx);
const nkx::rect bounds = self.bounds();
nkx_row(ctx, 20, 1) {
    nkx::label(ctx, "At ", bounds.x, ", ", bounds.y, ", size ", bounds.w, " x ", bounds.h);
}
nkx_row(ctx, 20, 1) {
    nkx::label(ctx, self.focused() ? "I have the focus" : "Another window has the focus");
}
```

An `nkx::window_view` has these queries:

| Query | Answer |
|---|---|
| `bounds()` | the whole window, title bar included, in screen coordinates |
| `content_region()` | the area left for widgets: inside the title bar, border and padding |
| `focused()` | true if the window is on top and gets the keyboard |
| `hovered()` | true if the mouse is over the window (and not over a window above it) |
| `scroll()`, `set_scroll(offset)` | the scroll offset of the contents, in pixels, and a way to change it |

All of them need a window that is being built: call them inside its body, or in a function called from there.
**Screen coordinates** are pixels from the top-left corner of the SDL window, the same coordinates as the
rectangles you pass to `nkx_window`.

### The window as an object

`nkx_window` is a macro around a class, `nkx::window`. You can use the class directly; then you have a name for
the window and can call the same queries on it:

```cpp
void build_notes(nkx::context_ref ctx) {
    if (auto win = nkx::window(ctx, "Notes", nkx::rect(560, 20, 220, 200),
                               movable_window | window_flags::scalable)) {
        const nkx::rect area = win.content_region();
        nkx_row(ctx, 20, 1) {
            nkx::label(ctx, "Room inside: ", area.w, " x ", area.h);
        }
        ...
    }
}
```

`nkx::window` takes the same four sets of arguments as the macro. The object tests `true` when the window is
shown and not folded, and it ends the window when it goes out of scope, at the closing brace of the `if`. Always
give it a name (`auto win = ...`): `if (nkx::window(...))` would end the window before the body runs, so the
library doesn't let it compile.

Notes says "Room inside: 198 x 154": the window is 220 × 200, and the title bar, border and padding take the rest.
Resize the window and the numbers follow.

One rule for both forms: **windows don't nest.** Begin each window after the previous one has ended, never inside
another's body. For panels inside a window, use groups (chapter 3).

## Asking about other windows

`nkx::find_window(ctx, name)` looks up any window by its name, from anywhere in `build`, inside a window or not. It
returns a `std::optional<nkx::window_info>`: empty if no window has that name (never begun, or thrown away), and
otherwise:

| Field | Meaning |
|---|---|
| `bounds` | the window's rectangle as it was last begun |
| `collapsed` | folded to its title bar |
| `hidden` | hidden: closed by its × or its `open` variable is `false` |
| `focused` | on top and getting the keyboard |

The Control window uses it to report on Tools and Notes:

```cpp
nkx_row(ctx, 20, 1) {
    if (const auto tools = nkx::find_window(ctx, tools_name)) {
        nkx::label(ctx, "Tools: ", tools->hidden ? "hidden" : "shown",
                   tools->collapsed ? ", folded" : "");
    } else {
        nkx::label(ctx, "Tools: doesn't exist");
    }
}
nkx_row(ctx, 20, 1) {
    nkx::label(ctx, "Notes: ", nkx::find_window(ctx, "Notes") ? "exists" : "doesn't exist");
}
```

Tools always exists (it is begun every frame, hidden or not); Notes exists only while it is shown. The status strip
asks each window in turn which one has the focus:

```cpp
static const char* focused_name(nkx::context_ref ctx) {
    for (const char* name : {"Control", tools_name, counter_name, "Notes"}) {
        if (const auto info = nkx::find_window(ctx, name); info && info->focused) {
            return name;
        }
    }
    return "none";
}
```

## Changing other windows

Five functions change a window by its name:

| Function | Does |
|---|---|
| `nkx::set_window_bounds(ctx, name, rect)` | moves and resizes it |
| `nkx::set_window_position(ctx, name, point)` | moves its top-left corner |
| `nkx::set_window_size(ctx, name, size)` | resizes it |
| `nkx::focus_window(ctx, name)` | brings it to the front and gives it the keyboard |
| `nkx::set_window_collapsed(ctx, name, bool)` | folds it (`true`) or unfolds it (`false`) |

Each returns `false`, doing nothing, if no window has that name yet. For the very first placement, pass the
rectangle to `nkx_window` instead. The Control window's buttons call them on Tools:

```cpp
nkx_row(ctx, 30, 2) {
    if (nkx::button(ctx, "Move Tools")) {
        (void)nkx::set_window_position(ctx, tools_name, nkx::point(340, 20));
    }
    if (nkx::button(ctx, "Raise Tools")) {
        (void)nkx::focus_window(ctx, tools_name);
    }
}
```

(The `(void)` says "I know this returns something and I don't need it"; here Tools always exists.) The change
applies the next time the window is begun, which here is later in the same frame. The new bounds stick only for
windows that are `movable` or `scalable`: a fixed window is put back at the rectangle you pass it every frame.

Here the Control window has been dragged over Tools, and "Raise Tools" brought Tools back on top:

![Tools raised over the Control window from code](images/02-raise.png)

## Things to try

- Change the counter window to the short form, `nkx_window(ctx, title, nkx::rect(...), movable_window)`. Drag it
  away and click its button: it jumps back to its start with every click, because every title is a new window.
- Remove `window_flags::closable` from Tools and add it to the Notes window, which uses a form without `open`.
  Build a debug build and run it: the library stops and tells you why.
- Add `window_flags::scalable | window_flags::scale_left` to the Tools window and resize it from the left.
- Give the Notes window its own `bool m_notes_open` with the `bool& open` form, call `build_notes` every frame, and
  check that it now keeps its place while hidden.
- Add a "Center Tools" button that uses `nkx::find_window` to read the Tools window's size and
  `nkx::set_window_position` to center it in the 800 × 600 screen.

## What's next

So far every window has held a column of rows with equal cells. Next: [3. Layout](03-layout.md), where rows get
columns of different widths, grids, scrolling panels and free placement.
