# 3. Layout

In this chapter you will:

- see how Nuklear places widgets: one row at a time, one cell per widget;
- size columns in pixels, as fractions, or to fill what is left;
- repeat rows with a grid, and push widgets around with empty cells;
- put scrolling panels inside a window with groups;
- place widgets at exact positions, and make a last row fill the window.

The program for this chapter is [`examples/tutorial/03_layout.cc`](../../examples/tutorial/03_layout.cc). It has two
windows: "Rows" shows every way to size a row, "Panels" shows groups, free placement and a log that fills the rest
of its window. Every button in it adds a line to that log, so you can see that each one works.

## Rows and cells

A window has no idea where its widgets should go until you tell it. You do that with **rows**: a row is a horizontal
strip of the window, divided into **cells** (columns), and each widget you add takes the next cell, from left to
right. When a row ends, the next row starts below it.

```cpp
nkx_row(ctx, 30, 3) {
    tracked_button(ctx, "One");
    tracked_button(ctx, "Two");
    tracked_button(ctx, "Three");
}
```

This row is 30 pixels tall and has three equal columns that share the window's width. (`tracked_button` is a small
helper of the program: `nkx::button` plus a line in the log when it is clicked. It takes one cell, like any widget.)

`nkx_row` is a block, like `nkx_window`: the row starts at the opening brace and ends at the closing one. The body
always runs. Three rules hold for every row:

- **Every widget needs a row.** A widget placed after a row has ended, without a new row, gets zero width and
  doesn't appear.
- **A row never wraps.** Put at most as many widgets in it as it has columns. Fewer is fine (the other cells stay
  empty); more is a mistake, which a debug build reports when the row ends. When you want wrapping, use a grid
  (below).
- **Rows don't nest.** Inside one window, rows follow each other. To put rows inside a cell, put a group in the
  cell (below).

Here is the "Rows" window. The text above each example is the call that made it.

![The Rows window: equal columns, fixed columns, column lists, widths, spacing, a grid, a minimum height](images/03-rows.png)

### Height

The first number is the row's height in pixels. **0 means automatic**: one line of text tall. There is also a form
without the height, which is automatic too:

```cpp
nkx_row(ctx, 3) {
    nkx::label(ctx, "one line");
    nkx::label(ctx, "of text");
    nkx::label(ctx, "high");
}
```

Careful with the two numbers: in `nkx_row(ctx, 30, 3)` the height comes first and the number of columns second.
The column count is always an `int` and the height a number of pixels, so `nkx_row(ctx, 30.0f)` (a height without
columns) doesn't compile.

### Equal columns of a fixed width

With a third number, every column has that width in pixels instead of sharing the row:

```cpp
nkx_row(ctx, 30, 3, 80) {
    tracked_button(ctx, "A");
    tracked_button(ctx, "B");
    tracked_button(ctx, "C");
}
```

The three buttons are 80 pixels wide whatever the window's width. This form needs an explicit height.

## Column widths

Equal columns go a long way, but forms need a narrow label column next to a wide field, and dialogs need fixed-size
buttons. For those, give the row a **column list**: one width per column, instead of a count. Widths are written
with three helpers:

| Width | Meaning |
|---|---|
| `nkx::px(w)` | `w` pixels |
| `nkx::ratio(r)` | the fraction `r` (more than 0, at most 1) of the row's usable width |
| `nkx::fill` | whatever is left; several `fill` columns share it equally |
| `nkx::fill(min)` | like `fill`, but at least `min` pixels |

The classic form row is a label of fixed width, then a field that takes the rest, then a small button:

```cpp
nkx_row(ctx, 30, nkx::px(80), nkx::fill, nkx::px(60)) {
    nkx::label(ctx, "Name:");
    tracked_button(ctx, "fills the rest");
    tracked_button(ctx, "...");
}
```

Resize the window (drag its bottom-right corner) and watch: the label and the "..." button keep their width, the
middle button grows and shrinks.

Ratios divide the row by fractions. They may add up to less than 1 (the rest stays empty), but not to more:

```cpp
nkx_row(ctx, 30, nkx::ratio(0.25f), nkx::ratio(0.75f)) {
    tracked_button(ctx, "25%");
    tracked_button(ctx, "75%");
}
```

The **usable width** a ratio is a fraction of is the row's width minus the gaps between its columns. Those gaps,
like the padding around the window's contents, come from the style (chapter 8).

`nkx::fill(min)` protects a column from getting too narrow: while there is room, fill columns share the rest
equally; when the equal share would be less than the minimum, the `fill(min)` columns keep their minimum and the
plain `fill` columns share what is left, possibly nothing.

A column list can be built at run time too: pass a `std::span<const nkx::column_width>` instead of the widths, for
example from a `std::vector<nkx::column_width>` of widths your program computes.

### Changing one widget's width: `nkx_width`

In a row made with a column count, `nkx_width` changes the width of the widgets inside its block:

```cpp
nkx_row(ctx, 30, 2) {
    nkx_width(ctx, nkx::px(60)) {
        tracked_button(ctx, "60 px");
    }
    nkx_width(ctx, nkx::fill) {
        tracked_button(ctx, "the rest");
    }
}
```

It takes `nkx::px`, `nkx::ratio` or plain `nkx::fill` (the rest of the row). It doesn't work in a row with a column
list, which already sets every width; a debug build says so. A pixel width wider than what is left of the row gets
what is left. Like the other blocks, `nkx_width` also works with a single statement instead of braces:
`nkx_width(ctx, nkx::px(60)) tracked_button(ctx, "60 px");`.

## Empty cells: `nkx::spacing`

`nkx::spacing(ctx)` is an invisible widget: it takes a cell and draws nothing. It is how you push widgets to the
right. Windows puts a dialog's OK and Cancel buttons at the bottom right, and so can you:

```cpp
nkx_row(ctx, 30, nkx::fill, nkx::px(80), nkx::px(80)) {
    nkx::spacing(ctx); // an empty cell takes the fill column
    tracked_button(ctx, "OK");
    tracked_button(ctx, "Cancel");
}
```

The empty `fill` column swallows the free space, and the two 80-pixel buttons end up against the right edge at
any window width. `nkx::spacing(ctx, n)` skips `n` cells.

## Grids: rows that repeat

A grid is a row that wraps: when its columns are full, it starts a new line with the same columns and height.

```cpp
nkx_grid(ctx, 30, 4) {
    for (int i = 1; i <= 10; ++i) {
        tracked_button(ctx, std::to_string(i));
    }
}
```

Ten buttons, four a line: two full lines and a third with two buttons. `nkx_grid` takes the same forms as `nkx_row`:
a column count with or without a height, a fixed column width, or a column list. A grid of
`nkx::px(120), nkx::fill` with label/value pairs makes a neat table of settings. Grids are the right tool whenever
the number of widgets comes from your data.

## A minimum height for automatic rows

`nkx_min_row_height` makes every automatic-height row inside its block at least that tall:

```cpp
nkx_min_row_height(ctx, 40) {
    nkx_row(ctx, 2) { // automatic height: at least 40 here
        tracked_button(ctx, "Tall");
        tracked_button(ctx, "Taller");
    }
}
```

Rows with an explicit height ignore it, and the previous minimum comes back at the end of the block. It is handy
for touch-friendly sections, or a group of big buttons, without repeating a height in every row.

## Groups: panels inside a window

A **group** is a panel inside a cell: it has its own rows, its own scrollbar, and it clips what doesn't fit. It is
the only way to nest layouts, and the way to make part of a window scroll on its own. The "Panels" window starts
with two groups side by side:

```cpp
nkx_row(ctx, 170, nkx::px(120), nkx::fill) {
    // A list of pages on the left
    nkx_group(ctx, "pages", group_flags::border) {
        for (std::size_t i = 0; i < pages.size(); ++i) {
            nkx_row(ctx, 25, 1) {
                if (nkx::button(ctx, pages[i])) {
                    m_page = i;
                }
            }
        }
    }
    // The page on the right: a stable name ("page"), a title that follows the selection
    nkx_group(ctx, "page", pages[m_page], group_flags::border | group_flags::title) {
        for (int line = 1; line <= 10; ++line) {
            nkx_row(ctx, 18, 1) {
                nkx::label(ctx, pages[m_page], " setting ", line);
            }
        }
    }
}
```

(The program says `using nkx::group_flags;` at the top.) Read it from the outside in:

- The row has two columns, 120 pixels and the rest, and it is **170 pixels tall. A group is as tall as its row**, so
  always give a group's row an explicit height; in an automatic-height row a group is one line of text tall.
- Each group takes one cell, as a widget would. Inside, it starts its own rows, exactly as a window does.
- The right group has ten lines, more than fit in 170 pixels, so it gets a scrollbar. The window itself doesn't
  scroll: only the group does. Try the mouse wheel over it.

![The Panels window: two groups, a layout space and a log that fills the rest](images/03-panels.png)

### Group names and titles

Like windows, groups have names, and for the same reason: the name keys the group's scroll position, which Nuklear
remembers in the window from frame to frame. So a group's **name must be unique within its window** (nested groups
included) and must not change. The forms mirror `nkx_window`:

- `nkx_group(ctx, name, [flags])`: the name is also the title, shown with `group_flags::title`;
- `nkx_group(ctx, name, title, [flags])`: a fixed name and a title that may change, as the "page" group does with
  `pages[m_page]`. Switch pages after scrolling, and the scroll position stays: it belongs to "page", not to
  "General" or "Display".

The group flags are a subset of the window flags: `border`, `title`, `no_scrollbar`, `scroll_auto_hide` and
`no_input`. A group can't be moved, sized or closed: its place and size come from its cell.

Like a window's body, a group's body runs only when the group is visible. If it is scrolled out of view, the body
is skipped, but the group still takes its cell, so the layout around it doesn't move.

To read or set a group's scroll position from code, use `nkx::group_scroll(ctx, name)` and
`nkx::set_group_scroll(ctx, name, offset)`. If you'd rather keep the scroll position yourself (say, to scroll a
log to its end), there is a form that takes an `nk_scroll&` of yours instead of a name: `nkx_group(ctx, m_scroll,
title, flags)`. The variable must outlive the frame, so make it a member; Nuklear reads it when the group begins and
writes it back as the user scrolls.

## Free placement: `nkx_space`

Sometimes rows are the wrong tool: a diagram, a node editor, a dial with buttons around it. A **layout space** is an
area as wide as the window (or group) and as tall as you say, where you place each widget at a rectangle of your
choice:

```cpp
nkx_space(ctx, 110) {
    nkx_at(ctx, nkx::rect(10, 10, 100, 30)) tracked_button(ctx, "Here");
    nkx_at(ctx, nkx::rect(170, 40, 100, 30)) tracked_button(ctx, "There");
    nkx_at(ctx, nkx::rect(300, 70, 100, 30)) tracked_button(ctx, "Anywhere");
}
```

Coordinates inside are relative to the space's top-left corner. Each `nkx_at` places **exactly one widget**; to
put several widgets in one rectangle, place a group there and lay the widgets out in the group's rows. Widgets in a
space may overlap; later ones are drawn on top. The height only decides where the window's next row starts:
widgets placed lower than that overlap the rows below.

If you need the space's position on the screen (to convert the mouse position, for example), declare it as an
object in a block of its own, `{ nkx::space area(ctx, 110); ... }`, and use `area.bounds()`, `area.to_local(point)` and `area.to_screen(point)`.

## Filling the rest of the window: `nkx::remaining_height`

The log at the bottom of "Panels" always reaches the bottom of the window, however the window is sized. The trick is
to ask how much height is left before starting the last row:

```cpp
nkx_row(ctx, nkx::remaining_height(ctx), 1) {
    nkx_group(ctx, "log", "Clicks", group_flags::border | group_flags::title) {
        for (const std::string& line : m_log) {
            nkx_row(ctx, 18, 1) {
                nkx::label(ctx, line);
            }
        }
    }
}
```

`nkx::remaining_height(ctx)` returns the pixels left in the current window or group below the rows so far, in
whole pixels: exactly the height that makes one more row end at the bottom edge, without a scrollbar. Make the
window taller and the log grows. This is the usual layout of a desktop tool: fixed controls at the top, and a list,
a log or an editor that takes everything else.

## Things to try

- Add a fourth button to the `nkx_row(ctx, 30, 3)` row and run a debug build: the row reports that it overflowed.
  Change it to `nkx_grid` and the fourth button moves to a new line.
- Turn the OK/Cancel row into a three-button row "Help | ... | OK | Cancel", with Help on the left, the gap in the
  middle and OK and Cancel on the right. (Hint: four columns, one of them `nkx::fill`.)
- Change `nkx::px(120)` in the groups' row to `nkx::ratio(0.3f)`, and resize the window.
- Put the "Clicks" log group inside `nkx_row(ctx, 1)` (automatic height) instead, and see how tall it is.
- Make the "Name:" row `nkx::px(80), nkx::fill(150), nkx::fill`, add a button for the new column, and shrink the
  window: the plain `fill` column gives way first.

## What's next

You can now put widgets anywhere. Next: [4. Widgets and values](04-widgets.md), where they get more interesting
than labels and buttons, and you learn what every widget tells you back.
