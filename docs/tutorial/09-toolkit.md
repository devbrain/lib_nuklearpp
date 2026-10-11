# 9. Why a toolkit

In this chapter you will:

- see what the wrapper leaves to you when you write a desktop-style application, and what the toolkit, `nkx::ui`,
  adds;
- meet the toolkit's context, `nkx::ui::context`, and its frame, `nkx_ui_frame`;
- learn how keys get from SDL to the toolkit, and what happens to Escape;
- build the same small form twice, with the wrapper's widgets and with the toolkit's, and compare them;
- learn the conventions all of the toolkit follows: argument order, results and events, kept state, painters.

The program for this chapter is [`examples/tutorial/09_toolkit.cc`](../../examples/tutorial/09_toolkit.cc).

![The same form twice: on the left with the wrapper's widgets, on the right with the toolkit's, a focus ring around a check box](images/09-forms.png)

## What the wrapper doesn't do

Part I gave you everything Nuklear can do: windows, rows, widgets, text fields, popups, drawing and style. With it
you can build tools, editors and in-game interfaces. Now picture a program that should feel like a desktop
application, the kind people have used on Windows for thirty years. Its users expect things that Nuklear doesn't
have:

- **A keyboard focus.** One control at a time has the keyboard, shown by a dotted or solid ring. **Tab** moves the
  focus to the next control and Shift+Tab back; Space presses the focused button or flips the focused check box.
  Nuklear only knows which *text field* has the keyboard.
- **Mnemonics.** The underlined letter in a menu title or a field's label (the F of "File", the N of "Name:"): Alt
  plus that letter opens the menu, presses the button or jumps to the field. Nuklear's keyboard input has no Alt, no letters and no function keys.
- **Shortcuts** such as Ctrl+S that work from anywhere, and that menus show next to their items.
- **Windows with frames**: a caption with minimize, maximize and close buttons, sizing borders, a system menu, an
  active window with a brighter caption, windows minimized to icons.
- **Menus and dialogs** that sit above every window, modal dialogs that block the windows under them, message boxes,
  a file selector.
- **Bigger controls** with state of their own: lists with columns and selection, trees, tab pages, splitters,
  toolbars, status bars, property grids.

You could build all of that on the wrapper; this is what the toolkit is. It is a separate library, `nuklearpp_ui`,
in the namespace `nkx::ui`, built entirely on the wrapper and Nuklear. It doesn't replace what you know: inside a
toolkit window you still write `nkx_row`, `nkx::label` and `nkx::slider`, and you mix wrapper widgets and toolkit
controls freely. You only reach for the toolkit's version when you want what it adds.

## The toolkit's context

The toolkit needs to remember things between frames that belong to no single widget: which control has the focus
in each window, which menu is open, which dialogs are up, where each framed window is. All of that lives in one
object, the **toolkit context**:

```cpp
nkx::ui::context toolkit(ctx);   // ctx: the nkx::context_ref of the backend's context
```

There is one toolkit context per Nuklear context, and it lives as long as it (create it after the backend's context
and destroy it before). It can't be copied or moved. Every toolkit function takes it first, as `nkx::ui::context&`.

It also **converts to `nkx::context_ref`**. So you can pass it to every wrapper function and macro too:

```cpp
nkx_row(ui, 26, 1) {                       // a wrapper macro, given the toolkit context
    nkx::label(ui, "Hello");               // a wrapper widget
    nkx::ui::checkbox(ui, "&Bold", bold);  // a toolkit control
}
```

The conversion only goes one way: a function that asks for an `nkx::ui::context&` can't be handed a plain
`context_ref` by mistake.

In the tutorial's programs, `examples::app` creates the toolkit context for you; `toolkit()` returns it. The program
takes it at the top of `build` and passes it on:

```cpp
// examples::app has already begun the toolkit's frame (nkx_ui_frame) around this call
void build(nkx::context_ref ctx) override {
    nkx::ui::context& ui = toolkit(); // the toolkit's context; it converts to an nkx::context_ref too
    wrapper_form(ctx);
    toolkit_form(ui);
}
```

The toolkit's own documentation and the rest of this tutorial name it `ui`.

## The toolkit's frame

The toolkit has work to do at the start and at the end of every frame, so the whole "build" phase of the loop goes
inside `nkx_ui_frame`:

- at the **start**, it reads this frame's input against last frame's layout: Tab moves the focus, a press outside
  an open menu closes it, presses outside a modal dialog are taken away from the windows under it;
- at the **end**, it raises what must be on top (windows kept on top, then modal dialogs, then popups) and draws
  its menus and drop-down lists above everything.

`examples::app` does this around your `build`. If you write the loop yourself, as in
[chapter 1](01-first-window.md), it looks like this:

```cpp
#include <nuklearpp/backend/sdlpp_toolkit.hh>  // toolkit_event: SDL keys for the toolkit
#include <nuklearpp/ui/ui.hh>                  // the whole toolkit; link nuklearpp_ui

auto ui = nkx::sdlpp::context::create(*renderer, {.window = &*window});
nkx::ui::context toolkit((*ui)->ref());   // after the backend's context, so it is destroyed first

while (running) {
    (*ui)->begin_input();
    while (auto event = sdlpp::event_queue::poll()) {
        // ... the quit event, as before
        nkx::sdlpp::toolkit_event(toolkit, *event); // keys, for the toolkit
        (*ui)->handle_event(*event);                // every event, for Nuklear, as before
    }
    (*ui)->end_input();

    int w = 0, h = 0;
    SDL_GetRenderOutputSize(renderer->get(), &w, &h);
    toolkit.set_viewport(nkx::rect(0, 0, static_cast<float>(w), static_cast<float>(h)));
    nkx_ui_frame(toolkit) {
        // every window of the frame
    }

    // draw, as before
}
```

Two new things appear here: the keys, and the viewport.

### Keys from SDL

Nuklear's input knows a few editing keys (arrows, Backspace, Enter, Ctrl+C...), enough for text fields. The toolkit
needs more: Alt, Space, every letter, F1 to F12, Escape. So keys are reported to it separately:
`nkx::sdlpp::toolkit_event` turns SDL's key events into `toolkit.key_event(...)` calls. It doesn't consume
anything: every event still goes to the backend's context too, because Nuklear's text fields need the same keys.

The toolkit queues the presses and hands them out during the next frame: Tab to the focus, Alt+letter to the
mnemonics, Ctrl+S to whoever asks for it. A press is used up by the first taker, so one key never does two things.

### Escape

Escape is special. In a desktop application it closes the innermost thing that is open: a menu, a popup, a dialog.
Only when nothing is open is it an ordinary key. The toolkit knows what is open, so ask it: `wants_escape()` is true
when Escape would close something. The wrapper's popups of chapter 6 close themselves on Escape, and
`nkx::any_popup_open(ctx)` tells whether one is open. `examples::app` quits on Escape (handy for the tutorial's
programs), but asks both first:

```cpp
// Escape closes the toolkit's menu, popup or modal, else the wrapper's open popup (Nuklear gets the
// key: the popup closes itself); with none open it quits, or (escape_quits off) it is a key like
// any other, for the toolkit and Nuklear
if (m_toolkit && m_toolkit->wants_escape()) {
    m_toolkit->key_escape();
} else if (nkx::any_popup_open(m_ui->ref())) {
    m_ui->handle_sdl_event(e.raw());
} else if (m_config.escape_quits) {
    quit();
} else {
    if (m_toolkit) {
        m_toolkit->key_escape();
    }
    m_ui->handle_sdl_event(e.raw());
}
```

`key_escape()` reports an Escape press, as `toolkit_event` does for the Escape key. In the second branch the key
goes to Nuklear as any other event, and the open popup sees it. A program that uses Escape itself (a game, an
editor's command mode) turns `escape_quits` off and gets it in the last branch.

### The viewport

`set_viewport` tells the toolkit how big the screen is, in UI units. Menus and popups are moved to stay inside
it, and framed windows can't be dragged so far that their caption is lost. Set it every frame, as the window can
be resized. (Unset, the toolkit treats the screen as unlimited.) `examples::app` sets it to the whole SDL window.

## The same form, twice

The program builds a small form twice, side by side: a name, a check box, two radio buttons, OK and Cancel. Both
forms show the same variables:

```cpp
// The application's data, shown by both forms
std::string m_name{"Ada"};
bool m_news{true};
int m_plan{0};
std::string m_last{"Nothing pressed yet"};
```

so typing in one field changes the other in the next frame. This is immediate mode at work: there is no
synchronization to write, both windows simply read the same `std::string`.

### With the wrapper

```cpp
nkx_row(ctx, 26, nkx::px(60), nkx::fill) {
    nkx::label(ctx, "Name:");
    nkx::edit(ctx, m_name);
}
nkx_row(ctx, 26, 1) {
    nkx::checkbox(ctx, m_news, "Send me news"); // the value first, then the label
}
nkx_row(ctx, 26, 2) {
    nkx::radio(ctx, m_plan, 0, "Free");
    nkx::radio(ctx, m_plan, 1, "Pro");
}
nkx_row(ctx, 30, 2) {
    if (nkx::button(ctx, "OK")) {
        m_last = "OK, from the wrapper's button";
    }
    ...
}
```

Nothing new: this is Part I. It works with the mouse. With the keyboard, you can type into the name once you
click it, and that is all.

### With the toolkit

```cpp
nkx_ui_window(ui, "toolkit", m_frame, {.title = "Toolkit"}) {
    nkx_row(ui, 26, nkx::px(60), nkx::fill) {
        nkx::ui::label(ui, "&Name:");         // Alt+N focuses the field after the label
        nkx::ui::edit(ui, "name", m_name);    // its name identifies it for the focus
    }
    nkx_row(ui, 26, 1) {
        nkx::ui::checkbox(ui, "Send me ne&ws", m_news); // the label first, then the value
    }
    nkx_row(ui, 26, 2) {
        nkx::ui::radio(ui, "&Free", m_plan, 0);
        nkx::ui::radio(ui, "&Pro", m_plan, 1);
    }
    nkx_row(ui, 30, 2) {
        // Pressed by a click, by Alt+O, or by Space while it has the focus
        if (nkx::ui::button(ui, "&OK")) {
            m_last = "OK, from the toolkit's button";
        }
        if (nkx::ui::button(ui, "&Cancel")) {
            m_last = "Cancel, from the toolkit's button";
        }
    }
}
```

The window is a toolkit **framed window**, `nkx_ui_window`; for now, read it as "a window with a toolkit frame"
(note the close button drawn by the toolkit). [Chapter 10](10-framed-windows.md) is all about it. The rows are the
wrapper's. The controls are the toolkit's **focusable controls**: `nkx::ui::label`, `edit`, `checkbox`, `radio`
and `button`. They look the same, because Nuklear still draws them with the same style, but they behave like
desktop controls:

- **Tab** and **Shift+Tab** move a focus ring through them, in the order they are built (the **Tab order**). The
  first picture shows the ring on the check box after pressing Tab twice. A click focuses the control it hits.
- **Space** presses the focused button, flips the focused check box, chooses the focused radio button.
- The **`&`** in a label marks its **mnemonic**: the next letter is underlined, and **Alt** plus that letter acts
  on the control. A button is pressed, a check box flipped, a radio button chosen. A label's letter focuses the next
  Tab stop after it, which is how "&Name:" leads to its text field. Write `&&` for a literal `&`.
- A text field focused from the keyboard has its text selected, so typing replaces it, as in a Windows dialog.

Here is the form after pressing Alt+N, typing "Grace", Alt+P and Alt+O, without touching the mouse:

![The form after Alt+N, typing, Alt+P and Alt+O: the name is Grace, Pro is chosen, OK was pressed](images/09-keys.png)

The OK button has the focus ring: a mnemonic focuses its control as well as pressing it. Both windows show "Grace"
and the "Pro" plan, and the wrapper's window shows which button was pressed.

Each window remembers its own focus: click the wrapper's window, then the toolkit's, and the ring is where you
left it. Tab moves the focus only in the window that has the keyboard.

### Identities

The focus has to recognize a control from one frame to the next, just as Nuklear recognizes a window by its name.
A control's **identity** is, by default, its label as written, `&` included: the button above is `"&OK"`. A text
field has no label of its own, so it takes a name: `nkx::ui::edit(ui, "name", m_name)`. Labels that repeat in one
window, or change while the control has the focus, need an explicit identity (an `identity` option, which chapter
12 shows). Two controls with the same identity in a window are a mistake that debug builds catch.

## The toolkit's conventions

A few rules hold throughout the toolkit. Knowing them makes every later chapter easier.

### Argument order: the label first

The wrapper follows Nuklear: the value comes first and the label's parts after it, because a wrapper label is
joined from any number of parts (`nkx::checkbox(ctx, m_news, "Send ", count, " news")`). The toolkit's controls put
the label first and the value after it, as dialog templates and most C++ GUI libraries do:

```cpp
nkx::checkbox(ctx, m_news, "Send me news");          // wrapper: value, then label
nkx::ui::checkbox(ui, "Send me ne&ws", m_news);      // toolkit: label, then value
```

The compiler catches a mix-up: one takes `nkx::context_ref`, the other `nkx::ui::context&`, and the argument types
differ. Options, when there are any, come after the label and the value:
`nkx::ui::button(ui, "&OK", {.disabled = true})`.

### Results and events

Calls that keep no state return their result, as the wrapper's widgets do: `nkx::ui::button` returns the wrapper's
`button_result`, which tests `true` in the frame the button is pressed; `checkbox` and `radio` return a
`widget_result` whose `changed` says the value changed; `edit` returns an `edit_result`.

Widgets with **state** of their own (a framed window, a list, a tree) report their events in that state instead.
The toolkit window's state is the program's `m_frame`, an `nkx::ui::window_state`:

```cpp
// The toolkit window's state: where it is, how it is shown, and its events
nkx::ui::window_state m_frame{.bounds = {370, 20, 320, 220}};
```

Its event fields (`closed`, `activated`, ...) are reset when the window is built and set during that build when the
event happens. So you read them after the window's scope:

```cpp
// A stateful widget reports its events in its state: here, the close button
if (m_frame.closed) {
    m_frame.show = nkx::ui::show_state::hidden; // the toolkit only reports it; hiding is our decision
}
```

The toolkit doesn't hide the window by itself when its close button is clicked: maybe the application wants to
ask "Save changes?" first. It reports, and you decide. The wrapper's window then offers a button to show it again:

```cpp
if (m_frame.show == nkx::ui::show_state::hidden) {
    nkx_row(ctx, 30, 1) {
        if (nkx::button(ctx, "Show the toolkit's window")) {
            m_frame.show = nkx::ui::show_state::normal;
        }
    }
}
```

![After the close button: the toolkit's window is gone, and the wrapper's window offers to show it again](images/09-closed.png)

### State: yours or kept

Every stateful widget gives you a choice. You can own the state, as the program owns `m_frame`, so you can save it,
share it or look into it. Or you leave it out, and the toolkit keeps it for you under the widget's name:
`nkx_ui_window(ui, "toolkit", {.title = "Toolkit"})` would work just as well, and `window_state_of(ui, "toolkit")`
would reach the kept state. You'll see the same two forms for lists, trees, splitters and tab bars.

### Painters

The toolkit draws its own parts (window frames, menus, lists, the focus ring) through **painters**: objects with
one virtual function per thing to draw. The default painters take their colors from Nuklear's style, so the themes
of [chapter 8](08-style.md) restyle the toolkit too, with no extra step. Install other painters and the same
program looks like Windows 3.1 or Windows 95: the repository's `examples/win311` and `examples/win95` do exactly
that. For the focusable controls, the default painter lets Nuklear draw the control as usual and only adds the
underline and the focus ring; that is why the two forms look alike.

### Toolkit or wrapper?

Use the toolkit's control when it has one and you want the keyboard to work: in a dialog, a form, a settings page.
Use the wrapper's widgets for everything the toolkit doesn't redo (sliders, properties, progress bars, the canvas,
colors) and where focus doesn't matter. A toolkit window is a fine place for both.

## Things to try

- Press Tab repeatedly in the toolkit's window and watch the ring go round. Then swap the two radio buttons'
  lines and see the Tab order change.
- Remove the `&` from "&Name:". Alt+N does nothing any more, and the label is no longer a focus target.
- Give two buttons the same label, "&OK", in the toolkit's window, and run a debug build: the toolkit stops you.
  Then add `{.identity = "ok2"}` to the second.
- Delete the `if (m_frame.closed)` block. The close button now does nothing visible: only your code hides a
  window.
- Change the wrapper's "Name:" to `nkx::ui::label(ui, "&Name:")` and its field to `nkx::ui::edit(...)` (you'll
  need `toolkit()` in `wrapper_form`): the wrapper's window gets a focus and mnemonics too.

## What's next

The toolkit window you used here was taken on trust. The next chapter opens it up: framed windows that move, size,
minimize and maximize, their state and their events, the system menu, and a taskbar.

Next: [10. Framed windows](10-framed-windows.md).
