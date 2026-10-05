# The nkx toolkit: application widgets on top of the wrapper

Status: approved. Phases 0 to 4 done (§12): the context, state and theme; the popup layer, consumed input, menus,
application popups, the default painter, the Windows 3.11 playground on them; modals, dialogs, message boxes;
toolbars, tabs, splitters, list views, status bars; the keyboard.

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

Non-goals for the first version: docking, drag and drop between widgets, text layout beyond Nuklear's edit
fields.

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
- **Frame scope.** `begin_frame` runs after `nk_input_end` and before the first window; `end_frame` runs after
  the last window and before rendering. Input and building may happen in different phases of an application's
  frame (Warlords reads input in its physics update and builds in its render): only that order matters.
  `examples::app` gains a `ui` and calls both.

### 3.3 What a frame does

`begin_frame`:

1. Runs the trackers (menus, later focus) on this frame's input against **last frame's** recorded layout (titles,
   popups, items): what was on the screen. A choice made here is reported during this frame's building (§5.2).
2. **Consumes input** that belongs to the toolkit. A press that closes an open menu, or one outside a modal
   window, must reach no other widget. The toolkit clears it from `ctx->input` (a public struct: no patching).
   It swallows the **whole click**: the press, every frame until the release, and the release, with the click
   positions. Widgets that read `ctx->input` themselves (a press inside, then a release) never see half a click.
   Keys are taken by whoever uses them (§8).
3. Blocks input below the modal stack's top (same mechanism).
4. Sweeps the state of windows Nuklear has freed (§4.3).

During the frame, widgets record what they show (bar titles, the open menu's items, requested popups) and read
results.

`end_frame`:

1. Draws the **popup layer**: each toolkit-drawn popup (menus, combo lists, tooltips) as a top-level Nuklear
   window of its own (`##nkx.popup.N`) at its bounds, and keeps every popup window, these and the application's
   `nkx_ui_popup` blocks (§5.1), focused above everything. Nuklear already gives the mouse only to the topmost
   window under it, so windows below are shielded.
2. Drops frame-lifetime state that wasn't touched this frame (§4.3). Window-lifetime state is swept at
   `begin_frame`, once Nuklear has freed the windows not begun last frame.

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
(as Nuklear hashes widget names). `nkx::ui::id{...}` gives an explicit one where names repeat (rows of a table).
The type is part of the key: the same name with a different `T` is a different entry (debug builds assert, since
it's almost always a mistake).

### 4.3 Lifetime

State lives as long as its **window**. Counting untouched frames would be wrong: an inactive tab's page, a
collapsed section, conditional UI (`if (show_advanced)`) or a minimized window's body aren't built, for as long
as the user likes, and their state must survive that.

This is deliberately longer than Nuklear's own widget state. Nuklear keeps a window's values (tree nodes' open
state, ...) in pages of about 50, and `nk_clear` drops a page none of whose values was used that frame. So a tree
node's state survives a frame unused only when another value on its page was used. Nuklear frees the window
itself, and its pages, when the window isn't begun for a frame; the toolkit's window lifetime follows that.

| Lifetime | How | For |
|---|---|---|
| **Window** (default) | `ui.state<T>(name)` | most widget state: selections, scroll positions, the current tab, splits |
| **Frame** | `ui.state<T>(name, nkx::ui::lifetime::frame)` | transient state of generated items (per-row state in long, changing lists): dropped at the first `end_frame` it wasn't touched |
| **Pinned** | `ui.keep<T>(name)`, until `ui.forget(name)` | what outlives a window: the file selector's last directory, a dialog's last values; lives as long as the context |
| **Caller's** | the caller's own state object (§4.1) | anything saved, shared or inspected |

- **The sweep.** Each entry records the hash of the Nuklear window it was created in. `begin_frame` walks Nuklear's
  window list (`ctx->begin`, each window carrying its name's hash) and drops the entries of windows that are gone.
  Nuklear frees a window that wasn't begun for a frame, so a closed dialog's state goes with it: right for a
  transient dialog. A dialog that reopens with its last values pins them or takes the caller's state.
- **Context state.** The popup layer's and the trackers' state (the open menu, the modal stack) belongs to the
  context, not to a window.
- **Popup content.** State created in an `nkx_ui_popup` block (§5.1) is keyed on the popup's own window and lives as
  long as the popup.
- **Costs.** A long-lived window that generates IDs for changing rows keeps stale entries until it closes;
  the frame lifetime, or `ui.forget(name)`, is the remedy, and the docs
  say when to use which. A window renamed between frames is a new window, its state fresh, as in Nuklear.

## 5. Popups and menus

### 5.1 The popup layer

Nuklear's popups are drawn into their parent's command buffer and clipped to the parent window, and a popup can't
open another. The toolkit's popups aren't Nuklear popups: they're windows of the popup layer (§3.3). So a menu
can extend past its window, and submenus are possible.

Two kinds of content:

- **Toolkit-drawn** (menus, combo lists, tooltips): recorded during the frame, drawn by the toolkit's painter at
  `end_frame`.
- **Application content** (a color picker dropdown, a date picker, a rich tooltip, a popover): built by the
  application at top level, after the windows (below).

**Application content is built at top level.** It can't be built inside the window that asks for it. Nuklear
windows don't nest (`nk_begin` asserts no window is current), and a window can't be suspended and resumed: every
window's commands go into one shared buffer, chained on the assumption that they're contiguous, and Nuklear's own
popups splice theirs in with static functions. So the window only opens the popup, and its content is a block of
its own in the frame:

```cpp
nkx_ui_frame(ui) {
    nkx_window(ui, "Editor", ...) {
        if (nkx::ui::button(ui, "Color...")) {
            nkx::ui::open_popup(ui, "colors", button_rect);   // remembers its anchor
            editing = &layers[i];
        }
    }
    nkx_ui_popup(ui, "colors") {                              // runs only while open: its own window, unclipped
        nkx::color_picker(ui, editing->color);
        if (nkx::ui::button(ui, "OK")) nkx::ui::close_popup(ui);
    }
}
```

- **Plain immediate mode.** Return values, locals and the code's order work as everywhere else; state is keyed on
  the popup's own window (§4.3).
- **Placement.** `open_popup` records its anchor (a rectangle on the screen); the popup goes below it, moved to stay
  on the screen. A popup block run before the window that anchors it uses last frame's anchor.
- **Nesting.** A popup opened from a popup is another `nkx_ui_popup` block after its parent's.
- **Closing.** `close_popup`, a press outside it (consumed, as for menus), or Escape (§8).
- **Checked.** `nkx_ui_popup` inside a window is a debug assertion.
- **Reuse.** A reusable popup is a function called at top level (`color_popup(ui, editing)`); windows only open
  it.

Why not a callback given where the popup is opened, run at `end_frame`: it would run after the window's body has
ended, so references it captured to that body's locals (loop variables, temporaries, structured bindings) would
dangle. That compiles and fails only sometimes. It also couldn't return results to the code around it, and its
side effects would land after every window, not where the code reads. Callbacks can come later on top of this (a
stored body that `end_frame` runs in an `nkx_ui_popup`) if the separation turns out to hurt.

### 5.2 Menus: record, then replay

- `nkx_ui_menubar(ui)` and `nkx_ui_menu(ui, title)` record the bar's titles every frame (their rectangles).
- A menu's block runs only while that menu is open (as core's nkx_menu's does), recording its items: text with
  `&` mnemonic and tab-separated shortcut, separators, check and radio marks, grayed, submenus.
- `begin_frame`'s tracker works on that record. It does Windows' tracking, from the playground (`wm/menu`):
  press, drag along the titles, release on an item, click mode, and closing on outside presses.
- When an item is chosen, `nkx::ui::menu_item` returns true for it while the same frame is built, so code stays
  `if (nkx::ui::menu_item(ui, "Open")) open();`.

**Same-frame results.** A release in frame N is tracked at frame N's `begin_frame`, against the layout recorded in
frame N - 1: what was on the screen when the mouse came up, as Nuklear's own widgets hit-test against what they
drew. The item reports during frame N's building. Nothing is delayed, and nothing is built twice.

**The closing pass.** A choice closes the menu, yet its block has to run once more for the chosen item to return
true. In the frame of a choice the menu counts as closing: its block runs, items are neither recorded nor
drawn, and only the chosen item returns true. Calling code doesn't see the difference.

**Items are matched by identity**, not position: the label's hash, or an explicit `nkx::ui::id` for repeated labels
and generated lists. Between frame N - 1 (where the item was chosen) and frame N (where it reports), a list can
change: a recent-files entry removed, an item hidden. If the chosen item isn't in frame N, the choice is dropped
(debug builds log it). Nothing fires rather than the wrong thing.

**Commands run while the frame is built**, inside the menu's block, as a core button's action does. Most
commands don't care. One that tears down what is being built (closing the window being drawn, switching
documents) sets a flag and acts after the frame; the docs say so.

**Low-level form.** `ui.chosen()` gives the frame's chosen item's identity, for code that dispatches commands
itself (tables of commands, scripting). It needs no closing pass.

**Shortcuts are separate.** The text after the tab is only shown: Ctrl+O must work while the menu is closed,
when its block doesn't run. Shortcuts get their own call (`nkx::ui::shortcut(ui, "Ctrl+O")`, true when pressed),
part of the keyboard design (§8). An item may later be bound to one so that it reports either way. The menu API
must leave room for that.

Context menus are the same tracker with no bar: `nkx_ui_context_menu(ui, trigger_rect) { items }`.

### 5.3 Modality, dialogs and message boxes

```cpp
nkx_ui_modal(ui, open, "Delete", {.size = {320, 140}}) { ...widgets... }   // Esc or its close button: open = false

nkx_ui_dialog(ui, open, "Properties", {.size = {360, 220}}) {
    ...widgets...
    switch (nkx::ui::dialog_buttons(ui, {"OK", "Cancel"}, {.default_index = 0, .cancel_index = 1})) {
        case 0: apply(); open = false; break;
        case 1: open = false; break;
    }
}

if (asking) {
    if (auto a = nkx::ui::message_box(ui, "delete", "Delete the group \"Main\"?",
                                      {.title = "Delete", .symbol = nkx::ui::icon::warning,
                                       .choice = nkx::ui::buttons::yes_no})) {
        if (*a == nkx::ui::answer::yes) remove_main();
        asking = false;
    }
}
```

Modals, dialogs and message boxes belong at the frame's top level (debug-asserted). The modals shown in a frame
form the stack, in the order shown; the last is on top. A modal is centered in the viewport when it first opens,
then stays where it is moved, and it is focused every frame, so it stays above the windows and has the keyboard.

**Blocking is masking, not read-only flags.** Nuklear sets and clears `NK_WINDOW_ROM` itself (for windows under
others), so a second owner of that flag fights it; Warlords' `modal_layer` does, which is what freezes popups
there. The toolkit uses no read-only flags. At `begin_frame`, under a modal, the mouse may reach only the top
modal (its last rectangle) and the toolkit popups above it (menus, application popups). Anywhere else, clicks are
swallowed whole, the wheel is zeroed and the mouse position is hidden for the frame (no hover below); `end_frame`
restores it. One mechanism serves menus, popups and modals.

**Escape.** Nuklear has no Escape key. The backend or the application reports it, `ui.key_escape()`, and the
next frame closes the innermost thing open: a menu, else the last application popup, else the top modal. A
dialog takes it as its cancel button (`dialog_buttons`), and a message box as Cancel, else No, else a lone OK.
`ui.wants_escape()` tells an application that quits on Escape whether to (`examples::app` asks first). Enter is
Nuklear's `NK_KEY_ENTER`: it presses a dialog's default button, a message box's first, in the top modal only.

**Message boxes** lay out an icon on the left, the text wrapped at a maximum width (`nkx::ui::wrap_text`) beside it
and a centered row of buttons, the window sized to fit. Text and buttons are core widgets, so engines restyle
them. A `message_box_painter` gives the metrics (icon size, margins, text width, buttons) and draws the icon; the
default draws vector icons in the theme's info, warning and error colors. No dimming layer: Windows 3.1 doesn't
dim, and an application that wants it draws a window under its modal.

**An application with its own modal manager** (one that makes unknown windows read-only and forces focus every
frame) would freeze the toolkit's popups. It adopts the toolkit's modals and popups together, or keeps its manager
and opens no toolkit popups from its modals; a manager can stay as a thin adapter that renders its content in
`nkx_ui_modal` (§10).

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

### 6.2 Default painter and the toolkit theme

The default painter draws what an engine doesn't. Its look is **minimal**: flat and Nuklear-like, so a toolkit
menu next to core widgets doesn't look foreign. It adds nothing Nuklear doesn't have: no drop shadows, no rounded
highlights, no extra lines. Distinctive looks are what engines are for.

Its colors and metrics come from a **toolkit theme whose every slot is derived from the current `nk_style` unless
set**:

```cpp
namespace nkx::ui {
    struct theme {                                   // unset: derived from the nk_style in effect when painting
        std::optional<nk_color> menu_background;     // <- contextual_button.normal
        std::optional<nk_color> menu_highlight;      // <- contextual_button.hover
        std::optional<nk_color> menu_text;           // <- contextual_button.text_normal
        std::optional<nk_color> disabled_text;       // <- menu_text faded by Nuklear's disabled factor
        std::optional<nk_color> separator;           // <- window.border_color
        std::optional<nk_color> info, warning, error; // message box icons: fixed defaults (blue, amber, red)
        std::optional<float> menu_item_height;       // <- font height + contextual_button.padding.y * 2
        // ... one slot per thing the toolkit draws that nk_style can't name
    };
}
```

- **Why a mix.** `nk_style` alone has no slots for separators, shortcut text, check columns, disabled text, message
  box icons, tab bars, list headers or toolbar backgrounds, so those would be constants guessed in code. A theme
  of its own would drift from `nk_style`: change Nuklear's theme and the menus would keep their old colors.
  Deriving the defaults and allowing overrides avoids both.
- **Derived when painting**, not copied once. `nkx::set_theme` and a window's `nkx_style_override` reach toolkit
  widgets with no extra step, and the two themes can't drift apart.
- **Layered overrides.** The context holds the application's overrides (`ui.set_theme(t)`); a scope changes them
  for one window or part of it (`nkx_ui_theme_override(ui, t) { ... }`), as core's style overrides do.
- **Metrics from the font.** Item heights, margins and the check column follow the font height and Nuklear's
  paddings, so HiDPI scales and bitmap fonts need no separate settings.
- **Icons are drawn**, not loaded: the default painter draws message box icons with the canvas (a circle with
  "i", a triangle with "!", an octagon) in the `info`, `warning` and `error` colors. No assets to ship.
- **Engines above it.** An engine's toolkit painters (Windows 3.11) may ignore the theme and use their own exact
  metrics; the theme is what the default painter uses.

### 6.3 Engines

`engines.md` §3 lists an engine's parts: atlas, style and core painters. A fourth is added: **toolkit
painters**. A toolkit widget finds its painter through the engine in the current style (engines.md §4.1), so
`nkx_style_override(...)` gives a window its engine for toolkit widgets too; with no engine, the default painter
draws. `ui` holds no separate registry.

**Until engines exist** (phase 1 onwards) the context holds the menu painter: `nkx::ui::set_menu_painter(ui, p)`
(null: the default). When engines carry painters, the lookup goes through the engine, with the context's as the
fallback.

**What phase 1 added to the API, beyond §5:**
- `title_options::opens_on_press = false`: a title whose rectangle doesn't open its menu on a press, though it
  takes double clicks and closes its open menu. For icons, whose press drags; their click calls `open_menu`.
- `nkx::ui::lay_out_popup`: the popup layout every painter gets, public for painters and their tests (the
  Windows 3.11 VGA geometry is checked through it).
- `nkx::ui::any_menu_open`, `is_menu_open`, `menu_double_clicked`: for applications that draw titles themselves.
- `ui.set_viewport`: the screen area popups stay in (examples::app sets it every frame).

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

### 7.1 Containers and lists (phase 3)

Each keeps its state under a name (window lifetime, §4.3) or takes the caller's state object instead.

```cpp
nkx_ui_toolbar(ui) {                                               // buttons left to right
    if (nkx::ui::tool_button(ui, "Open", {.tooltip = "Open a file"})) open();
    nkx::ui::tool_separator(ui);
    if (nkx::ui::tool_button(ui, "Wrap", {.checked = wrap})) wrap = !wrap;   // also an nk_image; .grayed
}
const int tab = nkx::ui::tab_bar(ui, "settings", {"&General", "&Display"});  // or (ui, labels, my_int)
nkx_ui_tab_page(ui, "settings.page") { switch (tab) { ... } }      // framed; only the current page is built
nkx_ui_splitter(ui, "main", {.direction = nkx::ui::split::horizontal, .initial = 0.35f}) {
    nkx_ui_pane(ui) { ... }
    nkx_ui_pane(ui) { ... }
}
nkx_ui_list(ui, "files", rows.size(), {.columns = {{"Name", 0}, {"Size", 80}}, .multi = true}) {
    for (const int i : nkx::ui::visible_rows(ui)) {              // Nuklear's virtualized list: only these
        if (nkx::ui::list_row(ui, i, {rows[i].name, rows[i].size}).activated) open(rows[i]);
    }
}
nkx_ui_statusbar(ui) { nkx::ui::status_section(ui, "Ready"); nkx::ui::status_section(ui, "Ln 1", 80); }
```

- **Heights.** A height of 0 takes the rest of the window: `nkx::ui::remaining_height(ui)`, the panel's bounds
  under the rows so far, less its bottom padding (a panel's clip stops short of its bounds by it). The status bar
  goes to the window's bottom whatever was above it, its sections drawn when its scope ends (fixed widths, the
  others sharing the rest).
- **Lists.** A click selects one row; with `.multi`, Ctrl+click toggles and Shift+click selects from the anchor. A
  double click activates (`list_row(...).activated`, `list_state::activated`). Clicking a header sets
  `sort_column` / `sort_ascending`: the application sorts its rows. Dragging a header divider resizes the column;
  a 0-width column shares what the others leave. `list_state_of(ui, name)` reads the state outside the scope.
- **One painter interface for these, `widget_painter`,** rather than one per kind: every method (tab bar,
  splitter gap, toolbar separator, list header, list row, status bar) has the flat default, so an engine overrides
  only what it changes. The context holds it until engines do (§6.3). New theme slots, derived like the others:
  tab_active / tab_inactive / tab_text, selection / selection_text, list_text, header_background / header_text,
  divider.
- **List rows take an icon** (`list_row(ui, i, cells, {.icon = &image})`), drawn at the first column's start.
- **The examples.** The gallery's Toolkit window shows everything (a toolbar, tabs, a 200-row sortable list, a
  splitter, a status bar). The File Browser is on the toolkit (a path toolbar, a splitter, a sortable list with
  the file icons, a status bar) and the Node Editor's right-click menu is the toolkit's. The Overview, Basic Demo
  and Button Demo stay ports of Nuklear's demos (they show Nuklear's own menus, popups, image menus and pie menu),
  as do layout_demo and basic (nkx core).

## 8. The keyboard (phase 4)

**Keys.** Nuklear's key list has no Alt, Space, letters or function keys, so the backend or the application also
reports keys to the toolkit: `ui.key_event(key, down, modifiers, ch)` (`nkx::ui::key`: Escape, Tab, Enter, Space,
the arrows, Home, End, the page keys, F1 to F12, Shift, Ctrl, Alt, and letters and digits as `key::character`).
Nuklear keeps getting its own keys (text fields type as before). Alt pressed and released alone, and F10, become
`key::menu`. `examples::app` translates SDL's keys (its scripts gained `key KEYS`). Presses are used up by whoever
takes them; Enter falls back to Nuklear's when no keys are reported.

**Focus.** The focused widget is an identity: its window and an ID. Focusable widgets register while they are
built (`nkx::ui::focusable(ui, id, bounds, options)`), so Tab order is build order. At `begin_frame` (after the
popup layer took its keys) Tab and Shift+Tab move the focus along last frame's order, within the scope: the top
modal, else Nuklear's active window. A click focuses what it hits; each window remembers its focus; a modal takes
the focus when it opens (where it was, else its first stop). The focused widget gets a ring
(`widget_painter::focus_ring`; theme slot `focus`).

**Focusable controls.** Core widgets can't take part (they know nothing of the toolkit), so the toolkit has
versions of the dialog controls, each wrapping core's: `nkx::ui::button` (Space or Enter presses it),
`checkbox`, `radio` (Space), `edit` (Tab moves Nuklear's keyboard focus in and out: `nk_edit_focus` /
`nk_edit_unfocus`; a click into the field focuses it), and `label`, whose `&` letter focuses the next control.
`dialog_buttons` and message boxes use the focusable buttons: Enter presses the focused one, else the default.
- **List view:** Up/Down move the focus row and select; Shift extends from the anchor; Ctrl moves only; Space
  toggles (with `.multi`); Home/End and the page keys jump; Enter activates; the list scrolls the row into view.
- **Tab bar:** Left/Right when it has the focus; Ctrl+Tab and Ctrl+Shift+Tab anywhere in its window.

**Mnemonics.** Alt+letter presses the control whose label marks that letter (a label's focuses the field after
it). In a modal, a plain letter does too, unless the focus is in a text field.

**Shortcuts.** `nkx::ui::shortcut(ui, "Ctrl+O")` is true in the frame the keys are pressed, modifiers exact. It is
declared outside menus (a closed menu's block doesn't run, §5.2): the text after a menu item's tab only shows it.

**Menus.** Alt (alone) or F10 lights the scope window's first menu bar title that isn't a system box
(`title_options::system_box`; Alt+Space opens that). Left/Right move along the titles, Down or Enter opens.
In a menu: Up/Down move (over separators), Right opens a submenu (or the next title), Left closes it (or the
previous title), Enter chooses, Escape goes back a level, then to the lit title, then off. Letters choose by
mnemonic, Alt+letter opens a title. The mouse takes over when it moves. `nkx::ui::is_menu_lit` tells an
application that paints its titles (Program Manager) to show the keyboard's highlight.

## 9. The Windows 3.11 playground

The playground (`examples/win311`, `win311_progman.md`) becomes the toolkit's second look:

- its menu tracker moves into the toolkit (phase 1);
- its `paint_popup` and the VGA metrics become a Windows 3.11 `menu_painter`;
- Program Manager then uses the toolkit's menus (`nkx_ui_menubar`, `nkx_ui_menu`), with its group windows keeping caller-owned state.

When its pixel comparisons still pass, the split is proved.

## 10. Warlords

Warlords (`../warlords`) is the toolkit's first real application. Today it uses raw Nuklear (about 500 calls in
44 files under `src/bane/`) through an RAII layer of its own (`bane::ui::nk`), and it has built much of the
toolkit by hand, some of it on Nuklear's internals.

| Warlords today | Becomes | Notes |
|---|---|---|
| `strategic_menu_bar.hh`: Nuklear's menubar plus writes to `ctx->current->popup.*` for hover-follow and one-click switching | `nkx_ui_menubar` / `nkx_ui_menu` | the tracker does this properly; the Windows 3.11 painter comes from the playground |
| `modal_layer`: render lambdas on a stack, a dimming window, read-only flags, forced focus | the modal stack (§5.3), with `modal_layer` as a thin adapter at first: its lambdas render inside `nkx_ui_modal`, its read-only flags and focus forcing go | the toolkit blocks by masking input, not by read-only flags |
| `confirm`, `error` dialogs, message geometry | `nkx::ui::message_box` | |
| `dialog_frame()`, `footer_buttons.hh` | dialogs and their button row | `wizard_buttons.hh` stays, a small helper on top |
| `tab_strip.hh` (caller-owned `tab_strip_state`) | tabs | the caller-owned form (§4.1) keeps its state as is |
| `list_row.hh`, the selector dialog | list view | |
| folder picker (`std::filesystem`, a drive combo) | file selector | |
| `win31_skin`, `win31_palette`, `button.hh`, `caption_overlay.hh`, `group_box`, `bevel_frame`, `separator` | the Windows 3.11 engine (`engines.md`): its style and painters | the playground is the pixel reference |
| `strategic_map`, `marble_panel`, `sidebar`, `city_panel`, `vslider`, `signpost_popup` | stay | game-specific |

What the move needs:

- **One Nuklear.** Warlords fetches Nuklear's unpinned `master` with its own configuration
  (`NK_BUTTON_TRIGGER_ON_RELEASE`, `NK_INCLUDE_STANDARD_VARARGS`, `NK_INCLUDE_COMMAND_USERDATA`, fixed types,
  standard IO). A program has one Nuklear implementation, so Warlords drops its fetch and uses nuklearpp's pinned
  one (v4.13.3). nuklearpp covers that configuration: trigger on release is an option (on by default), fixed types
  and command user data are always on, varargs are the option `NUKLEARPP_NUKLEAR_STANDARD_VARARGS` (phase 0).
  Standard IO matters only to Nuklear's font baker (loading TTF files): without it the macro changes nothing.
  What's left is checking Warlords' Nuklear calls against v4.13.3.
- **Its frame split works.** `begin_frame` goes at the top of its `render_ui()`, after the physics update's
  `nk_input_end` (§3.2).
- **Its own input readers keep working.** Consumption swallows whole clicks (§3.3).
- **Its RAII layer can stay.** `bane::ui::nk` and nkx core both wrap a raw `nk_context`, so they coexist; nkx core
  can replace it file by file, or never. The toolkit only needs the `nk_context`.
- **One scale.** Its `dp` unit and the toolkit's font-derived metrics (§6.2) must come from one setting: the
  font Warlords loads at its UI scale.

Order, each step leaving the game working:

| Step | Warlords | Needs |
|---|---|---|
| 1 | nuklearpp's pinned Nuklear with matching options; no UI change | Warlords' calls checked against v4.13.3 |
| 2 | `nkx::ui::context` in `nuklear_scene`; the menu bar on `nkx_ui_menubar` with the Windows 3.11 painter | toolkit phases 0, 1 |
| 3 | `modal_layer` an adapter over the modal stack; message boxes; dialogs | phase 2 |
| 4 | tabs, list view | phase 3 |
| 5 | the file selector | phase 5 |
| 6 | the Windows 3.11 engine replaces `win31_skin` and its widgets' painting | `engines.md` |

## 11. Testing

- **Headless frames** (as `test/test_input.cc` does): the trackers, consumed input, modal blocking, state
  lifetime, same-frame results with the closing pass, a choice dropped when its item is gone.
- **Painters through draw commands:** what the default painter emits for a given view.
- **Pixel comparisons** for the Windows 3.11 painter: the playground's reference diffs.

## 12. Implementation plan

| Phase | Deliverable |
|---|---|
| 0 (done) | core: `NUKLEARPP_NUKLEAR_STANDARD_VARARGS`, so applications with their own configuration (Warlords, §10) can share nuklearpp's Nuklear; `nuklearpp_ui` target; `nkx::ui::context` with frames, the state store and its lifetime; the toolkit theme and its derivation; `examples::app` integration; tests |
| 1 (done) | the popup layer and input consumption; menus (bar, popup, context, submenus) with the default painter; application popups; the playground switched to them through a Windows 3.11 painter; the gallery's Toolkit window |
| 2 (done) | the modal stack, message boxes, dialogs (Enter / Esc); the gallery's Toolkit window shows them |
| 3 (done) | tabs, list view, splitter, toolbar, status bar (§7.1) |
| 4 (done) | the keyboard (§8): keys, focus and Tab order, focusable controls, list and tab keys, mnemonics, shortcuts, menus by keyboard |
| 5 | tree view, property grid, file selector |

Each phase updates the gallery with the new widgets.

## 13. Open questions

None at the moment. Settled in review: distinct names (§2.1), the default look (§6.2), same-frame menu results
(§5.2), window-based state lifetime (§4.3), application popups built at top level (§5.1).
