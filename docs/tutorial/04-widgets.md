# 4. Widgets and values

In this chapter you will:

- dress up labels: alignment, color, wrapping, numbers joined into text;
- meet the widgets that choose (check boxes, radio buttons, selectable rows, combo boxes) and the ones that edit
  numbers (sliders, knobs, properties, progress bars), plus a color picker;
- see the one rule they all follow: **a widget edits your variable in place**;
- read what a widget returns, and use it for side effects;
- pick up a few habits that make immediate-mode code pleasant.

The program for this chapter is [`examples/tutorial/04_widgets.cc`](../../examples/tutorial/04_widgets.cc). Its
left window holds the text and the choices, its right window the values.

![The left window: labels, buttons, check boxes, radio buttons and selectable rows](images/04-choices.png)

## The one rule

Chapter 1's button counted clicks into an `int` of the program's. Every widget in this chapter works the same way,
one step further: you pass it **a reference to your variable**, it shows the variable's value, and when the user
changes it, it writes the new value into your variable, right there, during the call.

```cpp
nkx::checkbox(ctx, m_sound, "Sound");
```

`m_sound` is a `bool` member of the program.

There is no widget object holding a copy of `m_sound`, nothing to read back later, nothing to keep in sync. If your
code changes `m_sound`, the box shows the change in the next frame; if the user clicks the box, `m_sound` has
changed by the time `nkx::checkbox` returns.

All the values the program edits are plain members, gathered at the end of the class:

```cpp
// Every value the widgets show and change lives here, in the program
float m_volume = 40.0f;
int m_count = 1;
bool m_sound = true;
nkx::flags<window_flags> m_values_flags = window_flags::border | window_flags::movable;
size m_size = size::medium;
std::size_t m_fruit = 0;
...
```

Keep that picture in mind; the rest of the chapter is a tour of the widgets.

## Labels

You've been using `nkx::label` since chapter 1. It has a few more tricks.

```cpp
nkx_row(ctx, 22, 3) {
    nkx::label(ctx, "Left");
    nkx::label(ctx, nkx::align::center, "Center");
    nkx::label(ctx, nkx::align::right, "Right");
}
nkx_row(ctx, 22, 1) {
    nkx::label(ctx, nkx::color{255, 190, 80}, "A label in a color of its own");
}
```

- **Alignment.** An `nkx::align` before the text places it in its cell: `left` (the default), `center`, `right`,
  and vertically `top`, `middle` (the default), `bottom`. Combine one of each with `|`:
  `nkx::align::right | nkx::align::bottom`.
- **Color.** A color before the text draws it in that color instead of the style's. `nkx::color{r, g, b}` takes
  bytes from 0 to 255; `nkx::color::hex(0xFFBE50)` is the same color. Any color type works, Nuklear's `nk_color`
  included.
- **Both.** For alignment and color together, pass the options as a struct:
  `nkx::label(ctx, {.align = nkx::align::right, .color = nkx::color{255, 0, 0}}, "Error")`.

### Joined text and numbers

A label joins all its text arguments, with no separators, and formats numbers for you:

```cpp
nkx::label(ctx, "Volume: ", nkx::fixed(m_volume, 1), "%, copies: ", m_count);
```

`m_count` is an `int` and prints as one. `m_volume` is a `float`; on its own it would print with up to six
significant digits ("40" or "33.3333"). **`nkx::fixed(value, digits)`** prints it with a fixed number of digits after
the point: here always one, "40.0". The joining happens in a buffer the library reuses, so a label with numbers
doesn't allocate memory every frame.

### Wrapped text

`nkx::label` draws one line and cuts off what doesn't fit in the cell. For a paragraph, use `nkx::label_wrap`, which
breaks the text into lines at spaces:

```cpp
nkx_row(ctx, 40, 1) {
    nkx::label_wrap(ctx, "A wrapped label breaks its text into lines at spaces, as many as fit "
                         "in the height of its row.");
}
```

The row doesn't grow to fit the text: give it a height for the number of lines you need (about 16 pixels a line
with the default font, here two lines). Lines that don't fit are dropped. Wrapped text takes a color but no
alignment.

## Buttons

`nkx::button` takes text, and also one **symbol**, a small shape Nuklear draws, either before the text (left of it)
or after it (right of it):

```cpp
nkx_row(ctx, 30, 3) {
    if (nkx::button(ctx, "Plain")) {
        m_count = 1;
    }
    if (nkx::button(ctx, nkx::symbol::plus, "Add")) {
        ++m_count;
    }
    if (nkx::button(ctx, "Next ", nkx::symbol::triangle_right)) {
        m_fruit = (m_fruit + 1) % fruits.size();
    }
}
```

The symbols are values of `nkx::symbol`: `plus`, `minus`, `x`, `triangle_up`, `triangle_down`, `triangle_left`,
`triangle_right` (and `_outline` versions), `circle_solid`, `circle_outline`, `rect_solid`, `rect_outline`,
`underscore`. A button can be a symbol alone, too. Like labels, buttons join their text arguments, numbers included:
`nkx::button(ctx, "Delete ", n, " files")`.

### When a button fires

A button fires when the mouse button is **released** over it, after being pressed over it. That is the desktop
convention: if you press a button by mistake, you can slide off it before letting go, and nothing happens. Options
before the label change that:

```cpp
nkx_row(ctx, 30, nkx::px(30), nkx::fill, nkx::px(30)) {
    // repeat: fires every frame while held down
    if (nkx::button(ctx, {.repeat = true}, nkx::symbol::minus) && m_count > 0) {
        --m_count;
    }
    nkx::label(ctx, nkx::align::center, "Copies: ", m_count);
    if (nkx::button(ctx, {.repeat = true}, nkx::symbol::plus)) {
        ++m_count;
    }
}
```

`{.repeat = true}` makes a button fire in every frame while it is held, like the arrows of a scroll bar: hold "+"
and the count runs up, about sixty a second. `nkx::trigger::press` (`nkx::button(ctx, nkx::trigger::press, "Fire")`) fires
the moment the button goes down, which suits games and toolbars. `nkx::align::left` before the text aligns a
text button's label.

### What a button returns

`nkx::button` returns an `nkx::button_result`. It tests `true` in the frame the button fires, which is all the
`if` above needs, but it says more:

| Field | Meaning |
|---|---|
| `clicked` | the button fired this frame (the value the `if` tests) |
| `hovered` | the mouse is over the button |
| `active` | the left mouse button went down over the button and is still held |
| `entered`, `exited` | the mouse moved onto, or off, the button this frame |
| `bounds` | the button's rectangle on the screen |

```cpp
nkx_row(ctx, 30, 2) {
    const nkx::button_result hover = nkx::button(ctx, "Hover me");
    nkx::label(ctx, hover.active ? "pressed" : hover.hovered ? "the mouse is over it" : "");
}
```

The label in the next cell reads the result of the button just before it, in the same frame. The compiler warns when
you ignore a button's result, because a button you ignore is almost always a bug. When you really mean it, say so
with `(void)nkx::button(...)`.

## Check boxes

A check box edits a `bool`:

```cpp
nkx_row(ctx, 22, 1) {
    nkx::checkbox(ctx, m_sound, "Sound");
}
```

It can also edit one flag in a set of flags, which is handy because the library uses flag sets everywhere. The
program keeps the right window's flags in a member, `m_values_flags`, and lets you switch four of them:

```cpp
// One bit each of the other window's flags
nkx_grid(ctx, 22, 2) {
    nkx::checkbox(ctx, m_values_flags, window_flags::movable, "Values: movable");
    nkx::checkbox(ctx, m_values_flags, window_flags::scalable, "Values: scalable");
    nkx::checkbox(ctx, m_values_flags, window_flags::minimizable, "Values: minimizable");
    nkx::checkbox(ctx, m_values_flags, window_flags::border, "Values: border");
}
```

and the right window is built with `m_values_flags | window_flags::title`. Tick "Values: scalable" and the right
window gets a resize corner; tick "Values: minimizable" and it gets a fold button. Flags are just data, so the GUI
can edit its own flags. (Move the right window, then untick "Values: movable" while "Values: scalable" is off: the
window jumps back to its starting rectangle. Chapter 2 explained why.)

In the first picture of this chapter, "Sound", "movable" and "border" are checked: a checked box shows a mark in
the text's color, and a chosen radio button a dot of that color. Chapter 8 shows how to change the style.

`{.box_right = true}` before the variable puts the box after the text, and an `nkx::align` there aligns the text.

## Radio buttons

A group of radio buttons chooses one value among several. Each button stands for a value, and they all share one
variable, here an `enum`:

```cpp
enum class size { small, medium, large };
...
nkx_row(ctx, 22, 3) {
    nkx::radio(ctx, m_size, size::small, "Small");
    nkx::radio(ctx, m_size, size::medium, "Medium");
    nkx::radio(ctx, m_size, size::large, "Large");
}
```

A radio button shows as selected when `m_size` equals its value, and sets `m_size` to its value when clicked. There
is no "group" object: the shared variable *is* the group. The variable can be of any type you can compare and
copy: an `enum`, an `int`, a `std::string`.

## Selectable rows

A **selectable** is a row of text that is highlighted when selected, the building block of lists. Like a radio
button, it can stand for one value of a shared selection:

```cpp
for (std::size_t i = 0; i < fruits.size(); ++i) {
    nkx_row(ctx, 22, 1) {
        nkx::selectable(ctx, m_fruit, i, fruits[i]);
    }
}
```

Clicking "Cherry" sets `m_fruit` to 2, and the row stays highlighted while `m_fruit` is 2. With a `bool` instead,
`nkx::selectable(ctx, m_marked, "text")`, each row is selected on its own and a click flips it, for lists where
several items can be selected. Like buttons, selectables can show a symbol first or last.

## Sliders

Now the right window, which edits numbers.

![The right window: a slider being dragged, a knob, properties, progress bars, combo boxes and a color picker](images/04-values.png)

A slider edits a number between a minimum and a maximum, in steps:

```cpp
nkx::widget_result volume;
nkx_row(ctx, 25, nkx::px(70), nkx::fill, nkx::px(50)) {
    nkx::label(ctx, "Volume");
    volume = nkx::slider(ctx, m_volume, 0.0f, 100.0f, 0.5f);
    nkx::label(ctx, nkx::align::right, nkx::fixed(m_volume, 1));
}
```

The arguments are the variable, the minimum, the maximum and the step. The variable can be any number type
(`int`, `float`, `double`, `std::uint8_t`...), and the range takes its type from it, so
`nkx::slider(ctx, m_volume, 0, 100, 1)` works for a `float` too. (Underneath, Nuklear slides an `int` or a
`float`, so a `double` moves with `float` precision.)

### What a value widget returns

The value widgets return an `nkx::widget_result`. It tests `true` when the user **changed** the value this frame,
and has the same mouse fields as a button's result:

| Field | Meaning |
|---|---|
| `changed` | the user changed the value this frame (the value the result tests) |
| `hovered` | the mouse is over the widget |
| `active` | the widget is held: the left mouse button went down on it and is still down |
| `entered`, `exited` | the mouse moved onto, or off, the widget this frame |
| `bounds` | the widget's rectangle on the screen |

The program keeps the slider's result to show its state and count the frames in which it changed:

```cpp
if (volume.changed) {
    ++m_volume_changes; // a side effect: once per change, not once per frame
}
nkx_row(ctx, 22, 1) {
    nkx::label(ctx, volume.active ? "Dragging" : volume.hovered ? "Hovered" : "Idle",
               ", changed in ", m_volume_changes, " frames");
}
```

You don't need the result to get the new value: it is already in `m_volume`. You need it when a change should
*do* something once: save a setting, send a command, recompute something expensive. Code that only shows the value
(like the label in the left window, which shows `m_volume` too) just reads the variable every frame.

## Knobs

A knob is a round slider. Press on it and move the mouse around its center; the value follows the mouse's angle:

```cpp
nkx_row(ctx, 60, nkx::px(60), nkx::fill) {
    nkx::knob(ctx, m_angle, 0, 360, 5);
    nkx::label(ctx, "Angle: ", m_angle, " degrees");
}
```

The arguments are the same as a slider's. The knob is as big as its cell, so give it a square one: a 60-pixel row
and a 60-pixel column. Options before the variable turn the dial: `{.zero = nkx::heading::down}` puts the minimum
at the bottom (it is at the top by default), and `.dead_zone = 60.0f` leaves a 60-degree gap around it that the
knob doesn't cover, as on a volume knob.

## Properties

A **property** is a compact number field with a label: drag it left and right to change the value, click its
arrows to step it, or click its middle to type a number.

```cpp
nkx_row(ctx, 25, 2) {
    nkx::property(ctx, "#Width:", m_width, 1, 4096, 1);
    nkx::property(ctx, "#Zoom:", m_zoom, 0.1, 10.0, 0.1);
}
```

The arguments are the label, the variable, the minimum, the maximum and the step (one arrow click, and by default
the change per pixel dragged). `m_width` is an `int`, `m_zoom` a `double`.

The label is unusual: it is also the property's **identity** while you type into it, so it must be unique in the
window and must not change between frames, the same rule as a window's name. The leading `#` is a Nuklear
convention: it is not shown, and it lets the same label appear in several properties (they are then told apart by
their order). Use a `#` label unless you know you need otherwise. Two `#`s, `"##Width"`, show no label at all.

## Progress bars

A progress bar shows a value out of a maximum:

```cpp
nkx_row(ctx, 25, nkx::px(80), nkx::fill) {
    if (nkx::button(ctx, m_running ? "Stop" : m_done == job_steps ? "Again" : "Start")) {
        if (m_done == job_steps) {
            m_done = 0;
        }
        m_running = !m_running;
    }
    nkx::progress(ctx, m_done, job_steps);
}
```

Where does `m_done` advance? At the top of `build`, once a frame:

```cpp
// The frame loop is also a clock: while running, the job advances one step a frame
if (m_running && m_done < job_steps) {
    ++m_done;
}
```

That's an immediate-mode habit worth noticing: since `build` runs every frame anyway, simple animation and
"background" work can just advance a little each frame. (300 steps at 60 frames a second is five seconds.)

With `{.editable = true}`, the user can drag the bar to set the value, which makes it a plain-looking slider:

```cpp
nkx_row(ctx, 25, nkx::fill, nkx::px(60)) {
    nkx::progress(ctx, {.editable = true}, m_level, 100);
    nkx::label(ctx, nkx::align::right, m_level, "%");
}
```

Without the option, the value can be any expression (`nkx::progress(ctx, files_done * 100 / files_total, 100)`).
An integer value is shown exactly; a floating-point one in ten thousand steps. A maximum of 0 draws an empty bar.

## Combo boxes

A **combo box** shows the current choice; click it and a list drops down to choose another.

```cpp
nkx_row(ctx, 25, 2) {
    nkx::combo(ctx, m_fruit, fruits);
    nkx::combo(ctx, m_size, {{size::small, "Small"}, {size::medium, "Medium"},
                             {size::large, "Large"}});
}
```

![The size combo box, open](images/04-combo.png)

It comes in two kinds:

- **By index.** `nkx::combo(ctx, m_fruit, fruits)`: the items are any random-access range of strings (an array, a
  `std::vector<std::string>`...), or a list in braces, `{"Low", "High"}`; the variable is the index of the chosen
  item, of any integer type.
- **By value.** `nkx::combo(ctx, m_size, {{size::small, "Small"}, ...})`: a list of value/text pairs
  (`nkx::combo_choice`), and the variable holds the chosen value. Perfect for an `enum`.
- **By an enum's own choices.** An enum that every combo shows the same way declares its choices once, with a
  function `choices` taking the tag `nkx::choices_for<E>`, in the enum's namespace:

  ```cpp
  enum class size { small, medium, large };
  constexpr std::array<nkx::combo_choice<size>, 3> choices(nkx::choices_for<size>) {
      return {{{size::small, "Small"}, {size::medium, "Medium"}, {size::large, "Large"}}};
  }
  ```

  Then `nkx::combo(ctx, m_size)` takes the variable alone, and so do the toolkit's `combo_box` and property rows.

The result's `changed` is `true` in the frame the user picks a different item. Options before the variable set the
size of the drop-down list and the height of its items: `nkx::combo(ctx, {.size = {200, 150}}, m_fruit, fruits)`.

Two rules come from how Nuklear tells combo boxes apart: by their **order in the window**. So build them every
frame in the same order (don't skip one in some frames and not others), and remember that a window shows one
drop-down at a time. Chapter 6 shows `nkx_dropdown`, a combo box whose drop-down can hold any widgets.

## The color picker

```cpp
nkx_row(ctx, 120, 1) {
    nkx::color_picker(ctx, m_color);
}
nkx_row(ctx, 25, nkx::px(60), nkx::fill) {
    if (nkx::color_button(ctx, m_color)) {
        m_color = nk_colorf{0.9f, 0.5f, 0.1f, 1.0f};
    }
    nkx::label(ctx, "Red ", nkx::fixed(m_color.r, 2), ", green ", nkx::fixed(m_color.g, 2),
               ", blue ", nkx::fixed(m_color.b, 2));
}
```

The picker fills its cell with a square for saturation and brightness, a bar for the hue and, when the color has
an alpha channel, a bar for the opacity. Give its row a real height; around 120 pixels works. The variable can be
any color type with writable `r`, `g`, `b` (and maybe `a`) members: Nuklear's `nk_colorf` (floats from 0 to 1) as
here, `nk_color` (bytes), or a struct of your own. Prefer float channels for smooth dragging.

`nkx::color_button` is a button filled with a color, a swatch. Here clicking it resets the color.

## The same variable, many widgets

Now try this in the running program: click "Next" in the left window, then pick a fruit in the right window's combo
box, then click a selectable row. All three change `m_fruit`, and all three always agree, because none of them keeps
a copy. The radio buttons and the second combo box share `m_size` the same way, and the left window's "Volume" label
follows the slider in the right one.

In a retained-mode library you would connect signals to keep those widgets in sync. Here there is nothing to
connect: each widget reads the variable when it is built, every frame.

## Habits for immediate-mode code

A few things that the chapters so far have been quietly doing:

- **Keep state in your own variables**, as members of a class or a struct of settings, and pass them to the
  widgets by reference. Don't store widget results to remember values; store the values.
- **Use the result for actions, the variable for display.** `if (nkx::slider(...))` runs once per change;
  anything that just shows a value reads the variable.
- **Compute derived things right where you show them.** The window titles, button labels like "Start/Stop/Again",
  and every number on the screen are computed every frame from the state. That's cheap, and it can never be stale.
- **Build the same widgets in the same order.** Properties, combo boxes and groups are told apart by their names or
  their order; widgets that appear and disappear are fine, but don't rename them or reorder them from frame to frame.
- **A change shows everywhere from the next frame.** A widget changes your variable during its call; widgets built
  before it in this frame already showed the old value. One frame later (a sixtieth of a second) everything agrees.
  If that ever matters, build the widget that changes the value before the ones that show it.

## Things to try

- Give the "Hover me" button `nkx::trigger::press` and compare how it feels against the default.
- Add a `std::uint8_t m_alpha` and a slider for it from 0 to 255; show it in a label. (Numbers of one byte are
  printed as numbers, not as characters.)
- Replace the two property widgets with sliders, and decide which you prefer for each value.
- Add a "Log" checkbox, and when it is on, print `m_volume` with `SDL_Log` whenever the slider's result says it
  changed. Watch how often it prints while you drag, and that it stays quiet while you don't.
- Make the knob go from 0 to 100 with a 90-degree dead zone at the bottom:
  `nkx::knob(ctx, {.zero = nkx::heading::down, .dead_zone = 90.0f}, m_level, 0, 100, 1)`.

## What's next

Next: [5. Text input](05-text-input.md), where the user types: text fields over `std::string`, filters, and a
multi-line editor with undo.
