# 1. Immediate mode and a first window

In this chapter you will:

- learn what an *immediate-mode* GUI is, and how it differs from the GUI libraries you may know;
- meet the three layers of nuklearpp: Nuklear, the wrapper and the toolkit;
- build and run a program that opens a window with a label and a button;
- understand the *frame loop* that every nuklearpp program runs.

The program for this chapter is [`examples/tutorial/01_first_window.cc`](../../examples/tutorial/01_first_window.cc).

## What "immediate mode" means

Most GUI libraries you may have used (Qt, GTK, Windows Forms, Swing) are *retained mode*. You create a button
object once, it lives inside the library, and the library calls you back when it is clicked:

```cpp
// Retained mode (pseudo-code): the button is an object the library keeps
auto* button = new Button("Click me");
button->on_click([&] { ++clicks; });
window->add(button);
```

An *immediate-mode* GUI has no button objects. Instead, your program describes the whole user interface again, from
scratch, many times a second. Each description is called a **frame**. Inside a frame, asking for a button both
draws it and tells you whether it was clicked:

```cpp
// Immediate mode: the button is a function call, made again every frame
if (nkx::button(ctx, "Click me")) {
    ++clicks;
}
```

There is nothing to create, connect or destroy. If you stop calling `nkx::button`, the button is gone. If `clicks`
changes, the next frame shows the new value, because the next frame reads it again. Your data stays in your
variables, and the GUI is a view of it that you rebuild each frame.

This makes small tools, editors and game interfaces very quick to write, and it keeps the UI and the data from
drifting apart. The price is that you must run the frame loop yourself, and that the library has to remember a few
things between frames on its own (which window is on top, where a window was dragged, which text field has the
keyboard). You'll see how that works as we go.

## Nuklear, the wrapper and the toolkit

nuklearpp is built in three layers:

| Layer | Namespace | What it gives you |
|---|---|---|
| **Nuklear** | `nk_*` (C) | A small immediate-mode GUI library written in C, in one header. It knows windows, layouts and widgets, and turns them into a list of drawing commands. It does not open windows on the screen or read the mouse: a *backend* does that. |
| **The wrapper** | `nkx` | C++20 over Nuklear: scopes that close themselves, widgets that take your variables (`std::string`, any number type), results you can test, typed flags. Everything Nuklear can do, with less ceremony and fewer ways to get it wrong. |
| **The toolkit** | `nkx::ui` | An optional layer for desktop-style applications: framed windows that move, size, minimize and maximize, menu bars, dialogs, keyboard focus and Tab, lists, trees, property grids, MDI. |

And next to them, the **backend** `nkx::sdlpp`, which connects Nuklear to SDL 3 through the lib_sdlpp library: it
turns SDL's mouse and keyboard events into Nuklear's input, and draws Nuklear's commands with an SDL renderer.

Part I of this tutorial (chapters 1 to 8) uses the wrapper. Part II (chapters 9 to 15) adds the toolkit. You never
need to call Nuklear's C functions directly, but you can: every wrapper function takes an `nkx::context_ref`, and
`ctx.native()` gives you the `nk_context*` underneath.

## Building the tutorial's programs

The tutorial's programs are part of the repository's examples. Configure and build as usual; each chapter has its
own target, named after its file:

```sh
cmake -S . -B build
cmake --build build --target tutorial_01_first_window
./build/bin/tutorial_01_first_window
```

In your own project, link the targets you use:

```cmake
target_link_libraries(my_app PRIVATE nuklearpp_sdlpp)                # the wrapper and the SDL backend
target_link_libraries(my_app PRIVATE nuklearpp_sdlpp nuklearpp_ui)   # ... and the toolkit (Part II)
```

## The program

Here is the whole program. Read it once from top to bottom; the sections after it go through it piece by piece.

```cpp
#include <nuklearpp/nuklearpp.hh>          // the wrapper: windows, rows, widgets
#include <nuklearpp/backend/sdlpp.hh>      // the backend: SDL events in, triangles out

#include <sdlpp/core/core.hh>
#include <sdlpp/core/sdl_main.hh>
#include <sdlpp/events/events.hh>
#include <sdlpp/video/renderer.hh>
#include <sdlpp/video/window.hh>

#include <cstdlib>

int main(int, char**) {
    // 1. SDL: a window and a renderer to draw into it
    const sdlpp::init sdl(sdlpp::init_flags::video);
    auto window = sdlpp::window::create("Chapter 1: a first window", 640, 480, sdlpp::window_flags::resizable);
    if (!window) {
        SDL_Log("%s", window.error().c_str());
        return EXIT_FAILURE;
    }
    auto renderer = sdlpp::renderer::create(*window);
    if (!renderer) {
        SDL_Log("%s", renderer.error().c_str());
        return EXIT_FAILURE;
    }

    // 2. The UI context: Nuklear's state, fed by SDL events and drawn with the renderer
    auto ui = nkx::sdlpp::context::create(*renderer, {.window = &*window});
    if (!ui) {
        SDL_Log("%s", ui.error().c_str());
        return EXIT_FAILURE;
    }

    // 3. The application's own state: Nuklear doesn't keep it for us
    int clicks = 0;
    bool running = true;

    // 4. The frame loop: input, build, draw, again and again
    while (running) {
        // Input: every event since the last frame
        (*ui)->begin_input();
        while (auto event = sdlpp::event_queue::poll()) {
            if (event->type() == sdlpp::event_type::quit) { // the window's close button
                running = false;
            }
            (*ui)->handle_event(*event);
        }
        (*ui)->end_input();

        // Build: describe the whole UI, as it is now
        const nkx::context_ref ctx = (*ui)->ref();
        nkx_window(ctx, "Hello", nkx::rect(40, 40, 260, 160),
                   nkx::window_flags::title | nkx::window_flags::border | nkx::window_flags::movable) {
            nkx_row(ctx, 30, 1) {
                nkx::label(ctx, "You clicked ", clicks, " times");
            }
            nkx_row(ctx, 30, 1) {
                if (nkx::button(ctx, "Click me")) {
                    ++clicks;
                }
            }
        }

        // Draw: clear the screen, let the context draw what was built, show it
        (void)renderer->set_draw_color(sdlpp::color{30, 40, 50, 255});
        (void)renderer->clear();
        if (auto drawn = (*ui)->render(); !drawn) {
            SDL_Log("%s", drawn.error().c_str());
        }
        (void)renderer->present();
        SDL_Delay(16); // about 60 frames a second
    }
    // `ui` is destroyed before `renderer` and `window` (reverse order of creation), as it must be
    return EXIT_SUCCESS;
}
```

Run it and you get this. Click the button and the count goes up; drag the window by its title and it moves.

![A window titled Hello with a label and a button](images/01-first-window.png)

(The file in the repository also has a few lines, under `#ifdef NKX_TUTORIAL_SCREENSHOTS`, that save the picture
above for this tutorial. They are not part of the lesson.)

## Step by step

### 1. A window and a renderer

The first block is plain SDL, through lib_sdlpp's C++ classes: initialize SDL's video, open a 640 × 480 window, and
make a renderer that can draw into it. The functions that can fail return an `expected`: either the object, or an
error message. `if (!window)` checks for the error; `*window` is the window itself.

### 2. The UI context

```cpp
auto ui = nkx::sdlpp::context::create(*renderer, {.window = &*window});
```

`nkx::sdlpp::context` owns Nuklear's state, the `nk_context`. Everything Nuklear remembers between frames lives
there: which windows exist, where they are, which one is on top. It also knows how to read SDL events and how to
draw with the renderer. It comes with a built-in font, so text works right away.

`create` returns an `expected<std::unique_ptr<context>, std::string>`, so `*ui` is the `unique_ptr` and `(*ui)->`
reaches the context. The context must be destroyed before the renderer; declaring it after the renderer, as here,
does that automatically.

### 3. Your state

```cpp
int clicks = 0;
```

This is the important idea of immediate mode: the number of clicks is *your* variable. Nuklear never stores it.
Each frame, the label reads it and the button may change it.

### 4. The frame loop

Every immediate-mode program has the same loop, with three phases:

1. **Input.** Between `begin_input()` and `end_input()`, hand every SDL event to the context with
   `handle_event`. Nuklear collects them: where the mouse is, which buttons went down, what was typed. Events
   for the program itself (here: the window's close button, `event_type::quit`) you handle as well, alongside.
2. **Build.** Describe the UI. This is where all your GUI code goes. Nothing is drawn yet: Nuklear records what you
   asked for and answers your questions ("was this button clicked?") from the input it collected.
3. **Draw.** `render()` turns what was built into triangles and draws them with the renderer; `present()` shows
   the result.

Then the loop starts over. A frame is usually a sixtieth of a second, so a click is noticed within one frame.

### The window

```cpp
nkx_window(ctx, "Hello", nkx::rect(40, 40, 260, 160),
           nkx::window_flags::title | nkx::window_flags::border | nkx::window_flags::movable) {
    ...
}
```

`nkx_window` opens a Nuklear window (a panel *inside* your SDL window, not a second operating-system window) and
runs the block between the braces only while the window is open and not collapsed. When the block ends, the window ends too: you
never call an "end" function yourself, even if you `return` or `break` out of the block.

- `"Hello"` is the window's **name**. Nuklear uses it to recognize the window from one frame to the next, so it
  must be unique and must not change. Here it is also the title shown at the top.
- `nkx::rect(40, 40, 260, 160)` is where the window starts: x, y, width and height in pixels. Because this window
  is movable, only the first frame uses it; after that, Nuklear remembers where the user dragged it. (A window
  that can't be moved or sized is placed at the given rectangle every frame.)
- The flags ask for a title bar, a border, and a window that can be moved by its title.

`ctx` is an `nkx::context_ref`, a small handle to the context that every wrapper function takes first.

### Rows

```cpp
nkx_row(ctx, 30, 1) {
    nkx::label(ctx, "You clicked ", clicks, " times");
}
```

Inside a window, widgets are placed in **rows**, from top to bottom. `nkx_row(ctx, 30, 1)` starts a row 30 pixels
tall with one column, so the label gets the full width. A widget always needs a row; chapter 3 covers rows in
detail.

`nkx::label` joins all its text arguments, numbers included, so there is no string formatting to do yourself.

### The button

```cpp
if (nkx::button(ctx, "Click me")) {
    ++clicks;
}
```

`nkx::button` draws the button and returns a result that tests `true` in the frame it is clicked. There is no
callback and no event to connect: the `if` runs right where the button is described. The label one row above
shows the old count during that frame and the new count from the next frame on, a sixtieth of a second later.

## Things to try

- Add a second button, "Reset", that sets `clicks` back to 0. Put both buttons in one row with
  `nkx_row(ctx, 30, 2)`.
- Remove `nkx::window_flags::movable` and try to drag the window.
- Wrap the button in `if (clicks < 10) { ... }`. At ten clicks the button disappears, because nothing describes
  it any more. That is immediate mode.

## What's next

Writing the loop by hand is worth doing once, so you know what happens in it. From the next chapter on, the
programs derive from `examples::app` (in `examples/common/example_app.hh`). It is the same loop, packaged, plus
the screenshot helpers this tutorial uses. You only write a `build` function:

```cpp
#include "example_app.hh"
#include <sdlpp/app/entry_point.hh>

class my_app : public examples::app {
    public:
        my_app() : app({.title = "My app", .width = 800, .height = 600}) {}

    protected:
        void build(nkx::context_ref ctx) override {
            // the "Build" phase of the loop: your whole UI, every frame
        }
};

SDLPP_MAIN(my_app)
```

`examples::app` also creates the toolkit's context, which Part II uses; until then you can ignore it.

Next: [2. Windows](02-windows.md).
