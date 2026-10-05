# The nkx toolkit: application widgets on top of the wrapper

Status: design, for review. Nothing here is implemented yet.

## 1. Goal

nkx today is a wrapper: Nuklear's API made safe and typed (RAII scopes, flags, input, canvas, the sdlpp
backend). This adds a **toolkit** above it: the widgets an application needs and Nuklear doesn't have, or has only
in a limited form. Examples are menus that behave like a desktop's, dialogs and message boxes, tabs, list views,
splitters and a file selector.

Requirements:

- **R1. Layered.** The toolkit uses only nkx core and Nuklear's public API. Core doesn't depend on it, and core
  users don't pay for it (it's a separate library target).
- **R2. Behavior apart from looks.** Each toolkit widget is a state model, a layout and a painter. A look (the
  default, Nuklear-styled; Windows 3.11's; ...) changes painters and metrics only, never behavior.
- **R3. Engines carry toolkit painters.** The engines of `engines.md` gain toolkit painters: one engine
  gives the core widgets and the toolkit's their look, per window as well as per context.
- **R4. No Nuklear patches** (memory rule *no-nuklear-patching*).
- **R5. Immediate-mode feel.** Calling code reads like nkx core: widgets are calls inside scopes, results are return
  values. State the application doesn't care about is kept for it.

Non-goals for the first version: keyboard focus and navigation (its own design, §8), docking, drag and drop
between widgets, text layout beyond Nuklear's edit fields.

## 2. Layers

| Layer | What | Rules |
|---|---|---|
| **nkx core** (`nuklearpp`) | scopes, flags, widgets Nuklear has, input, canvas, styles, engines | thin and predictable: maps 1:1 onto Nuklear, no policy |
| **nkx toolkit** (`nuklearpp_ui`) | `nkx::ui::context`, menus, dialogs, message boxes, tabs, list views, ... | owns state and policy; built on core only |
| **Engines / painters** | the looks: default, Windows 3.11, ... | pixels and metrics only |

Headers go in `include/nuklearpp/ui/`, sources in `src/nuklearpp/ui/`. The toolkit's names are distinct from
core's (§2.1).

### 2.1 Names

- **Namespace `nkx::ui`.** Functions and types: `nkx::ui::menu_item`, `nkx::ui::list_view`. The context class is
  `nkx::ui::context`.
- **Macros `nkx_ui_*`.** Scopes: `nkx_ui_frame`, `nkx_ui_menubar`, `nkx_ui_menu`, `nkx_ui_context_menu`,
  `nkx_ui_modal`. Each one constructs a scope class in `nkx::ui`; core's macros (`nkx_menu`, ...) stay as they are.
- **Inside a toolkit-heavy source file**, `using namespace nkx::ui;` or `namespace tk = nkx::ui;` shortens calls;
  the macros' `nkx_ui_` prefix stays.

Why not overload core's names on the toolkit context:

1. **Silent fallback.** The context converts to `context_ref`. With overloads, a file missing the toolkit header
   would still compile `nkx::menu_item(ui, ...)` against core's version: a plain Nuklear item in a tracked menu,
   found only at run time. With distinct names it doesn't compile.
2. **Macros name a class.** `nkx_menu(...)` constructs core's `nkx::menu`. Sending the toolkit context elsewhere
   would need a toolkit constructor on a core class (breaking R1) or type-based dispatch machinery in core.
3. **Different behavior should look different.** Core's menus are Nuklear's (clipped to their window, click to
   open); the toolkit's are tracked and unclipped. Both may appear in one window, and the call site says which.

Docs point applications at `nkx_ui_menu`; core's `nkx_menu` is documented as the plain Nuklear one.

## 3. `nkx::ui::context`: the toolkit context

### 3.1 Why a context

Some toolkit state belongs to no single widget:

- one menu open at a time, wherever it is;
- the modal stack (a message box over a dialog over the main window);
- popups that must be drawn above every window and aren't clipped to one;
- (later) the keyboard focus.

Other state belongs to one widget but is a burden for the application: a list's selection and scroll position,
a tab bar's current tab, a file selector's directory. Both kinds live in the toolkit context.

### 3.2 Shape

```cpp
nkx::ui::context ui(ctx);        // as long-lived as the nk_context; one per context

// every frame, between input and rendering
nkx_ui_frame(ui) {               // ui.begin_frame() ... ui.end_frame()
    nkx_window(ui, "Editor", bounds, flags) {      // ui converts to context_ref: all of core works
        nkx_ui_menubar(ui) {
            nkx_ui_menu(ui, "&File") {
                if (nkx::ui::menu_item(ui, "&Open\tCtrl+O")) open();
                nkx::ui::menu_separator(ui);
                if (nkx::ui::menu_item(ui, "&Save", {.grayed = !dirty})) save();
            }
        }
        nkx_ui_context_menu(ui, row_bounds) {                // the toolkit's: tracked, unclipped
            if (nkx::ui::menu_item(ui, "&Rename")) rename();
        }
        nkx_context_menu(ui, other_bounds) { ... }          // core's: a plain Nuklear popup, visibly so
        auto& selection = ui.state<nkx::ui::list_state>("files"); // a widget's state, kept by ID
    }
}
```

- **Passed explicitly.** Toolkit functions take `nkx::ui::context&`; nothing hides it in Nuklear's user data, which stays
  the application's. `ui` converts to `context_ref`, so core functions and macros take it unchanged.
- **Not copyable**, not a `context_ref` subclass: a function asking for `nkx::ui::context&` can't be given a plain context by
  mistake.
- **Frame scope.** `begin_frame` runs after the backend's input and before any window; `end_frame` runs after the
  last window and before rendering. `examples::app` gains a `ui` and calls both.

### 3.3 What a frame does

`begin_frame`:

1. Runs the trackers (menus, later focus) on this frame's input against **last frame's** recorded layout (titles,
   popups, items). A choice made here is reported during this frame's building (§5.2).
2. **Consumes input** that belongs to the toolkit. A press that closes an open menu, or one outside a modal
   window, must reach no other widget. The toolkit clears it from `ctx->input` (a public struct: no patching).
3. Blocks input below the modal stack's top (same mechanism).

During the frame, widgets record what they show (bar titles, the open menu's items, requested popups) and read
results.

`end_frame`:

1. Draws the **popup layer**: each requested popup as a top-level Nuklear window of its own (`##nkx.popup.N`) at its
   bounds, focused so it stays above everything. Nuklear already gives the mouse only to the topmost window under
   it, so windows below are shielded.
2. Drops state that wasn't touched this frame and the last (§4.3).

## 4. State

### 4.1 Ownership: kept by the toolkit, or by the caller

Every stateful widget accepts its state two ways:

```cpp
nkx::ui::list_view(ui, "files", rows);             // the toolkit keeps the selection and scroll position
nkx::ui::list_view(ui, rows, my_list_state);       // the caller's: saved, shared, inspected, set
```

The first is for the common case; the second for state the application has to see or keep (an engine's own
widgets, settings saved to disk, a playground's group windows). Same widget, same code path: the first form just
looks the state up in `ui`.

### 4.2 IDs

A state's ID is its window and a name: `ui.state<T>(name)` inside a window hashes the window's name with `name`
(as Nuklear hashes widget names). `nkx::id{...}` gives an explicit one where names repeat (rows of a table).
The type is part of the key: the same name with a different `T` is a different entry (debug builds assert, since
it's almost always a mistake).

### 4.3 Lifetime

An entry untouched for a whole frame is dropped at the next `end_frame`. That keeps closed dialogs and removed
widgets from leaking, at the cost that a widget not drawn for a frame forgets its state. Where that's wrong (a
file selector that should reopen in its last directory), the caller keeps the state (§4.1), or calls
`ui.keep<T>(name)` to pin an entry until `ui.forget`.

## 5. Popups and menus

### 5.1 The popup layer

Nuklear's popups are drawn into their parent's command buffer and clipped to the parent window, and a popup can't
open another. The toolkit's popups aren't Nuklear popups: they're windows of the popup layer (§3.3). So a menu
can extend past its window, and submenus are possible.

Two kinds of content:

- **Toolkit-drawn** (menus, combo lists, tooltips): recorded during the frame, drawn by the toolkit's painter at
  `end_frame`.
- **Application content** (a popup with arbitrary widgets): it can't be built inside the window that asks for it
  (Nuklear windows don't nest), so it's given as a callback, run at `end_frame` inside the popup's window:
  `nkx::ui::popup(ui, "colors", anchor, [&](nkx::ui::context& ui) { ... });`

### 5.2 Menus: record, then replay

- `nkx_ui_menubar(ui)` and `nkx_ui_menu(ui, title)` record the bar's titles every frame (their rectangles).
- A menu's block runs only while that menu is open (as core's nkx_menu's does), recording its items: text with
  `&` mnemonic and tab-separated shortcut, separators, check and radio marks, grayed, submenus.
- `begin_frame`'s tracker works on that record. It does Windows' tracking, from the playground (`wm/menu`):
  press, drag along the titles, release on an item, click mode, and closing on outside presses.
- When an item is chosen, `nkx::menu_item` returns true for it in the next frame's building, so code stays
  `if (nkx::ui::menu_item(ui, "Open")) open();`. That is one frame later than the release, like Nuklear's own
  release-triggered buttons.

Context menus are the same tracker with no bar: `nkx_ui_context_menu(ui, trigger_rect) { items }`.

### 5.3 Modality and message boxes

`nkx_ui_modal(ui, "Delete") { ... }` puts its window on the modal stack while its scope runs each frame. Input below
is blocked (§3.3) and the window is centered on its owner when it first opens.

`nkx::ui::message_box(ui, id, text, {.title, .icon, .buttons})` returns `std::optional<nkx::ui::answer>`: empty while open,
the button once pressed. It's a modal with a painter-drawn layout (icon, wrapped text, a centered button row).

## 6. Painters and engines

### 6.1 Per widget kind

Each widget kind has a painter interface: the drawing and the metrics its layout uses. For a popup menu:

```cpp
struct menu_painter {
    virtual menu_metrics metrics(const nk_user_font&) const = 0;  // item height, separator, margins, shortcut gap
    virtual void popup(const nkx::canvas&, const popup_view&) const = 0;
    virtual void bar_title(const nkx::canvas&, const title_view&) const = 0;
    virtual ~menu_painter() = default;
};
```

The views carry what's observable: rectangles, texts, states (highlighted, grayed, checked), never tracker
internals. That is what lets the Windows 3.11 painter be pixel-exact while the tracker stays shared.

### 6.2 Default painter

It draws from the current `nk_style`: menus with `contextual_button` colors, dialogs with the window style,
message boxes with the button style. A toolkit widget in a plain nkx app looks like the rest of that app.

### 6.3 Engines

`engines.md` §3 lists an engine's parts: atlas, style and core painters. A fourth is added: **toolkit
painters**. A toolkit widget finds its painter through the engine in the current style (engines.md §4.1), so
`nkx_style_override(...)` gives a window its engine for toolkit widgets too; with no engine, the default painter
draws. `ui` holds no separate registry.

## 7. Widgets

| Widget | Priority | Needs | Source |
|---|---|---|---|
| Menu bar, menus, context menus (mnemonics, shortcuts, checks, radio marks, grayed, separators, submenus) | 1 | popup layer, tracker | playground `wm/menu` |
| Modal windows, message boxes | 1 | modal stack, input consumption | new |
| Dialogs: a window with a result, default and cancel buttons, a button row | 1 | modal | new |
| Tabs (a tab bar with pages, the current tab kept) | 2 | state | gallery's hand-rolled tabs |
| List view (rows, single and multi-select, columns, scrolling) | 2 | state | gallery `layout/list_view.cc` |
| Splitter (two panes, the split kept) | 2 | state | gallery `layout/splitter.cc` |
| Toolbar, status bar | 2 | — | new |
| Tree view with selection (over a caller's model) | 3 | state | new (core's nkx_tree stays) |
| Property grid | 3 | list view | new |
| File selector (directories, filter, name field; std::filesystem) | 3 | dialog, list view, combo | new |

All in `nkx::ui` with `nkx_ui_*` macros (§2.1). Where core has a widget of the same kind (menus, context menus,
trees), both remain: core's is Nuklear's, the toolkit's the full one.

## 8. Keyboard focus (later, its own design)

Dialogs want Tab, Enter and Esc; menus want Alt and mnemonics; list views want arrows. That needs a focus
model: which widget has the keyboard, the order in which Tab visits widgets, and how core widgets (which Nuklear
gives the keyboard by click only) take part. It's the toolkit's next big design after phase 3.

Until then:
- dialogs take Enter and Esc for their default and cancel buttons;
- menus are mouse-only.

## 9. The Windows 3.11 playground

The playground (`examples/win311`, `win311_progman.md`) becomes the toolkit's second look:

- its menu tracker moves into the toolkit (phase 1);
- its `paint_popup` and the VGA metrics become a Windows 3.11 `menu_painter`;
- Program Manager then uses the toolkit's menus (`nkx_ui_menubar`, `nkx_ui_menu`), with its group windows keeping caller-owned state.

When its pixel comparisons still pass, the split is proved.

## 10. Testing

- **Headless frames** (as `test/test_input.cc` does): the trackers, consumed input, modal blocking, state
  lifetime, the one-frame-later results.
- **Painters through draw commands:** what the default painter emits for a given view.
- **Pixel comparisons** for the Windows 3.11 painter: the playground's reference diffs.

## 11. Implementation plan

| Phase | Deliverable |
|---|---|
| 0 | `nuklearpp_ui` target; `nkx::ui::context` with frames, the state store and its lifetime; `examples::app` integration; tests |
| 1 | the popup layer and input consumption; menus (bar, popup, context, submenus) with the default painter; the playground switched to them through a Windows 3.11 painter |
| 2 | the modal stack, message boxes, dialogs (Enter / Esc) |
| 3 | tabs, list view, splitter (promoted from the gallery), toolbar, status bar |
| 4 | keyboard focus design, then focus |
| 5 | tree view, property grid, file selector |

Each phase updates the gallery with the new widgets.

## 12. Open questions

1. **One-frame-later results** (§5.2): acceptable everywhere? The alternative is building the frame twice when a
   menu choice happens.
2. **State lifetime**: one untouched frame, or a few (a widget hidden for a frame by an animation would lose its
   state)?
3. **Application content in popups** as callbacks (§5.1): fine, or should the popup layer also accept content
   built at top level after the windows (no callback, but out of the window's flow)?
4. **Engines and the default painter**: should a toolkit widget without an engine follow core's style (as
   planned), or should the toolkit have a theme of its own?
