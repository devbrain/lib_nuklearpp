# The nuklearpp tutorial

A step-by-step introduction to nuklearpp for C++ programmers who have never used Nuklear, or any immediate-mode GUI.
Each chapter builds one small, complete program, which you can run, read and change. The programs are in
[`examples/tutorial/`](../../examples/tutorial/) and build with the other examples:

```sh
cmake -S . -B build
cmake --build build --target tutorial_01_first_window     # or any chapter's target
./build/bin/tutorial_01_first_window
```

You need a C++20 compiler and what nuklearpp itself needs (SDL 3 through lib_sdlpp, fetched by CMake). Some C++ is
assumed (classes, lambdas, references); no GUI experience is.

## Part I: the wrapper

The wrapper (`nkx`) is C++20 over Nuklear: windows, layout, widgets, popups and drawing.

1. [Immediate mode and a first window](01-first-window.md): what a frame is, the frame loop, a window with a
   button.
2. [Windows](02-windows.md): names and titles, flags, who owns the state, showing and closing windows.
3. [Layout](03-layout.md): rows, column widths, grids, groups, free placement.
4. [Widgets and values](04-widgets.md): labels, buttons, check boxes, radio buttons, sliders, properties,
   progress bars, combo boxes; what a widget returns.
5. [Text input](05-text-input.md): text fields over `std::string`, flags and filters, `text_editor`.
6. [Popups, menus and tooltips](06-popups-and-menus.md): menu bars, popups, context menus, tooltips.
7. [Drawing](07-drawing.md): the canvas, custom widgets, images and fonts.
8. [Style](08-style.md): themes, colors, temporary style changes.

## Part II: the toolkit

The toolkit (`nkx::ui`) adds what desktop applications need on top of the wrapper.

9. [Why a toolkit](09-toolkit.md): the toolkit's context, its frame, and how it works with the wrapper.
10. [Framed windows](10-framed-windows.md): windows that move, size, minimize and maximize; their state and
    events; the system menu.
11. [Menus and the keyboard](11-menus-and-keyboard.md): menu bars with mnemonics, shortcuts, focus and Tab.
12. [Dialog controls](12-dialog-controls.md): the toolkit's buttons and fields, lists, tabs, toolbars, status bars,
    splitters.
13. [Dialogs](13-dialogs.md): modals, message boxes, the file selector.
14. [Trees, property grids and icon views](14-trees-grids-icons.md).
15. [MDI](15-mdi.md): an area of child windows, like an old-school document editor.

## Part III

16. [Putting it together: a notepad](16-notepad.md): a small text editor using what the earlier chapters showed.

## Where to go from here

- The API reference: build it with `cmake -DNUKLEARPP_BUILD_DOCS=ON ...` and `cmake --build <dir> --target docs`;
  every class and function is documented there.
- The examples in [`examples/`](../../examples/): the gallery shows almost every widget, and the Windows 3.1 and
  Windows 95 playgrounds show what the toolkit's painters can do.
