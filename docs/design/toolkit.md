# The nkx toolkit: application widgets on top of the wrapper

Status: approved. Phases 0 to 6 done (§12): the context, state and theme; the popup layer, consumed input, menus,
application popups, the default painter, the Windows 3.11 playground on them; modals, dialogs, message boxes;
toolbars, tabs, splitters, list views, status bars; the keyboard; framed windows (§7.2); the tree view, the
property grid and the file selector (§7.3 to §7.5).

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
- **R3. Engines are toolkit painters.** An engine (`engines.md`) is a theme and a set of toolkit painters,
  installed on the toolkit context. Core widgets keep Nuklear's styling.
- **R4. No Nuklear patches** (memory rule *no-nuklear-patching*).
- **R5. Immediate-mode feel.** Calling code reads like nkx core: widgets are calls inside scopes, results are return
  values. State the application doesn't care about is kept for it.

Non-goals for the first version: docking (framed windows only snap, §7.2), drag and drop between widgets, text layout beyond Nuklear's edit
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
                if (nkx::ui::menu_item(ui, "&Save", {.disabled = !dirty})) save();
            }
        }
        nkx_ui_context_menu(ui, row_bounds) {                // the toolkit's: tracked, unclipped
            if (nkx::ui::menu_item(ui, "&Rename")) rename();
        }
        nkx_context_menu(ui, other_bounds) { ... }          // core's: a plain Nuklear popup, visibly so
        auto& files = nkx::ui::list_state_of(ui, "files");  // a widget's state, kept under its name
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

**Menu bars laid out by the painter** (engines step 2; both Windows playgrounds' bars):
- The menu painter gives the bar's layout: `title_width(m, text)` (default: the text and `title_padding` a side;
  Windows 3.1's rounds the text to average characters), and in `menu_metrics` the titles' height (`bar_height`), a
  line under them (`bar_line`), the first title's inset (`bar_inset`), and how far a menu overlaps the bar
  (`bar_overlap`: Windows 3.1's border covers the line). Its `bar(canvas, bounds, ...)` draws the bar under the
  titles (default: nothing).
- `menubar_options`: `bounds` places the bar at a rectangle in the window being built, for windows that lay out
  their own frame (Program Manager draws its frame in its client area); `group` shares Alt's and the mouse's
  switching with `nkx_ui_menu_at` titles of the same group (system menu boxes); `indent` leaves room before the
  first title (a maximized child's system box).

```cpp
nkx_ui_menubar(ui, {.bounds = bar, .group = "progman", .indent = box_w}) {
    nkx_ui_menu(ui, "&File") { ... }
}
```

**Icons and popup styles** (from the Windows 95 playground's Start menu, `win95_shell.md`):
- An item may have an icon: `menu_item_options::icon`, an `nk_image` valid until the frame ends. It is recorded with
  the item and passed to the painter in `menu_item_view::icon`.
- A popup may differ from its look's usual ones: `popup_style` gives its items' height, the size of the icons it
  has room for, and a band inside its left border that the painter fills (the Start menu's banner). A title's popup
  takes `title_options::popup`; a submenu's takes its item's `menu_item_options::popup`.
- The painter turns a style into the popup's metrics: `menu_painter::popup_metrics(base, style)`. By default the
  items are as tall as the style says (else tall enough for the icons) and the labels start after the icons;
  `menu_metrics::band` and `icon_size` tell the layout and the painter. `lay_out_popup` puts the band before the
  items.

```cpp
nkx_ui_menu_at(ui, "start", button, {.above_y = button.y, .popup = {.item_height = 32, .icon_size = 32, .band = 21}}) {
    nkx_ui_submenu(ui, "&Programs", {.icon = programs_icon, .popup = {.item_height = 22, .icon_size = 16}}) { ... }
    if (nkx::ui::menu_item(ui, "&Run...", {.icon = run_icon})) run();
}
```

### 5.3 Modality, dialogs and message boxes

```cpp
nkx_ui_modal(ui, "Delete", open, {.size = {320, 140}}) { ...widgets... }   // Esc or its close button: open = false

nkx_ui_dialog(ui, "Properties", open, {.size = {360, 220}}) {
    ...widgets...
    // (Enter: the first, the default; Escape: the last, the cancel button: §31.8)
    if (const std::optional<int> b = nkx::ui::dialog_buttons(ui, {"OK", "Cancel"})) {
        if (*b == 0) apply();
        open = false;
    }
}

if (asking) {
    if (auto a = nkx::ui::message_box(ui, "delete", "Delete the group \"Main\"?",
                                      {.title = "Delete", .icon = nkx::ui::message_icon::warning,
                                       .buttons = nkx::ui::message_buttons::yes_no})) {
        if (*a == nkx::ui::message_answer::yes) remove_main();
        asking = false;
    }
}
```

Modals, dialogs and message boxes belong at the frame's top level (debug-asserted). A modal opened in a frame
doesn't get that frame's clicks: the click that opened it would otherwise press a button of its own under the
mouse (a child dialog built after its parent, in the same frame). The modals shown in a frame
form the stack, in the order shown; the last is on top. A modal is centered in the viewport when it first opens,
then stays where it is moved. The modals come forward at `end_frame`, in their stacking order, so they stay above
the windows and the last one shown is on top. Coming forward any earlier (as each is built) would put a parent
above its child while the child's caption is hit-tested, and a drag on the child would move the parent.

**Blocking is masking, not read-only flags.** Nuklear sets and clears `NK_WINDOW_ROM` itself (for windows under
others), so a second owner of that flag fights it; Warlords' `modal_layer` does, which is what freezes popups
there. The toolkit uses no read-only flags. At `begin_frame`, under a modal, the mouse may reach only the top
modal (its last rectangle) and the toolkit popups above it (menus, application popups). Anywhere else, clicks are
swallowed whole, the wheel is zeroed and the mouse position is hidden for the frame (no hover below); `end_frame`
restores it. One mechanism serves menus, popups and modals.

**Escape.** Nuklear has no Escape key. The backend or the application reports it, `ui.key_escape()`, and the
next frame closes the innermost thing open: a menu, else the last application popup, else the top modal. A
dialog takes it as its cancel button (`dialog_buttons`), and a message box as Cancel, else No, else a lone OK.
`ui.wants_escape()` tells an application that quits on Escape whether to (`examples::app` asks first). With
nothing open, Escape stays an ordinary key (`take_key(ui, key::escape)`): an application's own. Enter is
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
struct menu_painter {  // each method has the default look (§21.6)
    virtual menu_metrics metrics(const resolved_theme&, const nk_user_font*) const;  // item height, separator, margins
    virtual menu_metrics popup_metrics(const menu_metrics&, const popup_style&) const;  // a styled popup's (§5.2)
    virtual void popup(const nkx::canvas&, const menu_popup_view&, const menu_metrics&, const resolved_theme&) const;
    virtual void bar_title(const nkx::canvas&, const menu_title_view&, const menu_metrics&, const resolved_theme&) const;
    virtual ~menu_painter();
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

An engine (`engines.md` §3) is a theme and a set of toolkit painters. The context holds the painters, one per
widget kind: `ui.set_menu_painter(p)`, `set_window_painter`, `set_control_painter`, `set_widget_painter`,
`set_scrollbar_painter`, `set_message_box_painter` (null: the default). An engine object sets them all (`apply`) and clears them
(`remove`); it is the whole context's look, not a window's.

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
| Framed windows: a painted frame, caption buttons, moving, sizing, minimize and maximize policies (§7.2) | 2 | state, popup layer (system menu), window painter | playground `wm/frame`, `wm/window` |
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
    if (nkx::ui::tool_button(ui, "Wrap", {.checked = wrap})) wrap = !wrap;   // also an nk_image; .disabled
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
nkx_ui_status_bar(ui) { nkx::ui::status_section(ui, "Ready"); nkx::ui::status_section(ui, "Ln 1", 80); }
```

- **Heights.** A height of 0 takes the rest of the window: `nkx::remaining_height(ui)`, the panel's bounds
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

### 7.2 Framed windows (phase 5)

Games are full of floating windows: an inventory, a character sheet, a chat log, a minimap, an editor's tool
palettes, a debug console. Desktop-style applications have the same thing as top-level windows. Each has a
styled frame, a caption that drags it, a few caption buttons, and maybe sizing borders. Nuklear has windows with a
title bar, but no way to give them a frame of their own:

| | Nuklear | What applications need |
|---|---|---|
| Frame and caption | drawn from `nk_style.window.header`: a colored bar, a title, two symbol buttons | any look: bevels, textures, a system menu box, inactive colors |
| Caption buttons | close and minimize; act on the press | close, minimize, maximize, application buttons (help, pin); pressed while held, act on release over them |
| Moving | live, by the header | live, or by an outline (moves on release); the caption kept reachable on screen |
| Sizing | the bottom-right scaler only | any edge or corner, within a minimum and maximum size, with the matching cursor |
| Minimize | collapses to the header | the application's choice: collapse, hide, a dock, a desktop icon |
| Maximize | none | fill the viewport (or an area the application gives), restore to the last bounds |
| Activation | the clicked window comes to the front | that too, and the painter is told which window is active |

So applications paint over Nuklear's header (and race its button handling) or hide it and redo dragging by
hand. The toolkit's framed window does it once: Nuklear keeps the window (its stacking order, clipping and
scrolling), the toolkit does the frame's behavior, and a painter draws all of the frame.

```cpp
nkx::ui::window_state inventory{.bounds = {40, 40, 300, 400}};       // caller's: saved with the game's layout

nkx_ui_window(ui, "Inventory", inventory, {.title = "Inventory",
                                           .buttons = nkx::ui::caption_buttons::close | nkx::ui::caption_buttons::minimize,
                                           .sizable = true, .min_size = {200, 150}}) {
    ...widgets, in the client area...
}
if (inventory.closed) { ... }                                         // the close button, Alt+F4, the system menu

nkx_ui_window(ui, "Console", {.title = "Console", .kind = nkx::ui::frame_kind::tool}) { ... }  // state kept by name
```

- **State.** `window_state` is plain data: `bounds` (the restored rectangle), `show` (normal, minimized,
  maximized, hidden), and this frame's events (`closed`, `minimize_pressed`, `maximize_pressed`, `activated`).
  The caller's form is for layouts a game saves and restores. The named form keeps it pinned (§4.3), not per window,
  since the window is what it describes.
- **Frame kinds.** `window` (a sizable border if `.sizable`), `dialog` (a fixed frame; what modals use), `tool`
  (a small caption: palettes, HUD panels) and `none` (no frame; `.drag_area` makes part of the content drag it).
  A kind is a hint to the painter, which sets the metrics.
- **Icon.** `window_options::icon` (an `nk_image` valid until the frame ends) reaches the painter as
  `window_view::icon`, for looks that show it (Windows 95 draws it small in the system box).
- **Minimize is the application's.** `.on_minimize`: `collapse` (to the caption, as Nuklear does), `hide`, or
  `report` (the toolkit only sets `minimize_pressed`; the application shows a dock entry, a desktop icon, ...).
  Close only reports, too: the window is built while the application builds it.
- **Moving.** `.move = live` (the default) or `outline`: an outline follows the mouse and the window moves on
  release (the painter draws the outline at the frame's top level). The caption always keeps `.keep_visible`
  pixels inside the viewport. `.snap` (0 by default) snaps the frame to the viewport's edges and to other framed
  windows within that many pixels.
- **Sizing** from any edge or corner when `.sizable`, within `.min_size` and `.max_size`. The toolkit doesn't own
  the mouse cursor: `nkx::ui::cursor_hint(ui)` says which shape the frame under the mouse (or the drag) wants, and
  the application sets it.
- **Caption buttons** are pressed while the mouse is held over them and act on release over them. A double click on
  the caption maximizes and restores (when `.buttons` has maximize). `.system_box` puts a box at the caption's left
  that opens a menu through the popup layer (§5.1): Restore, Move, Size, Minimize, Maximize, Close as allowed;
  an application with its own menu sets `.own_system_menu` and declares it at `window_system_box()`
  (§28.16). Move and Size from that menu work by the arrow keys.
- **Activation.** A press anywhere in the window brings it to the front and makes it active. The painter gets
  `active` (inactive captions are usually dimmed); `window_state::activated` tells a window it became active (a
  query by name comes in §30); `nkx::ui::activate_window(ui, name)` brings one forward. Keys go to the active window
  (§8): Alt+F4 closes it when it is closable (`.close_keys = false`: it doesn't).
- **A menu bar** in a framed window is `nkx_ui_menubar` at the top of its content, as now. The painter draws the
  frame and caption only.
- **Scale.** The frame's metrics come from the painter (from the font, for the default one), so a game's UI scale
  reaches them as it reaches the rest.

**The window painter.** Like `control_painter` (§8), the painter draws everything and Nuklear does no drawing of
its own for the frame:

```cpp
class window_painter {
    public:
        // caption, buttons, system box, client area, sizing grip and corner
        virtual window_layout lay_out(const window_view&, const resolved_theme&) const;
        virtual void frame(const nkx::canvas&, const window_view&, const window_layout&, const resolved_theme&) const;
        virtual void outline(const nkx::canvas&, struct nk_rect bounds, const resolved_theme&) const;
};
```

`nkx::ui::outer_size(ui, client, options)` gives the outer size for a client size: the painter's insets.

`window_view` carries what's observable: bounds, title, kind, active, maximized, which button is hovered or held,
whether the system menu is open. Hit testing follows from `lay_out`: the toolkit asks where the caption, buttons and
borders are, so a painter with a different layout (buttons on the left, a caption at the bottom) needs no
behavior of its own. The default painter is minimal and derived from `nk_style` (§6.2): new theme slots
`caption_active` (← `window.header.active`), `caption_inactive` (← `header.normal`), `caption_text`
(← `header.label_active`), `frame` (← `window.border_color`), with the border width from `window.border`. The
context holds the painter until engines do (§6.3): `ui.set_window_painter(p)`.

**Modals and dialogs use it.** `nkx_ui_modal` and `nkx_ui_dialog` become framed windows of kind `dialog`,
centered, closable when the modal is. The `chrome = false` option goes away: today it gives a bare window (no
padding, border or background) at a given `position` that the application frames itself, which is how the
playground paints Windows 3.1 dialogs.

**Not in the toolkit.** Desktop icons, task switching and docking. They are window managers built on framed
windows. The Windows 3.11 playground has one (§9). (MDI, windows clipped inside another window's client area, came
later: §27.)

**How it is built** (`window.hh`, `window.cc`).
- **The Nuklear window.** A framed window is a Nuklear window whose bounds are the frame's outer rectangle, with
  no scrollbar (unless `.scrollbar`), border or scaler flags.
- **Reserving the frame.** Nuklear's own header reserves the caption: the window has a title flag and an empty
  title, the header's backgrounds are hidden, and its padding makes it as tall as the painter's top inset. The
  window padding reserves the side borders. The panel's bounds and clip are cut at the bottom border.
- **So the content needs nothing special.** Its rows start in the client area, Nuklear's scrolling and clipping
  apply, and `nkx_ui_menubar` still works as the first thing in it.
- **The frame's behavior.** It runs as the window begins, before its widgets: hit testing against the painter's
  layout, drags, the caption buttons and keys. A window above the point (`win->next`) covers it.
- **Changing it.** Bounds change through `nk_window_set_bounds`; the frame is painted after `nk_begin`.
- **The outline** of a move or size is a window of its own at `end_frame`, without input, on top.
- **Hidden windows** (hidden, or minimized under `report` or `hide`) are still begun hidden, so they and their
  state stay. Nuklear's `nk_clear` drops a hidden window from its list when it is the active one, so a window
  being hidden stops being Nuklear's active window first.
- **Activation.** A press on any other window, ordinary or framed, deactivates the framed window that was active.
  Presses on background windows (a desktop) and on input-less windows (the toolkit's popups) don't. When the
  active window goes, the topmost framed window becomes active.
- **Under a modal** the popup layer hides the mouse from the windows below. While a frame drag is going on
  (the modal's own) it leaves the mouse alone.

**Layers and bars** (engines step 4). The stacking order, bottom to top:
1. background windows (a desktop);
2. the other windows;
3. windows kept on top (`window_options::on_top`, and bars with `.on_top`, the default), in the order shown;
4. modals;
5. the application's popups;
6. menus, drop-down lists and the move outline.

A bar is an unframed window: `nkx_ui_bar(ui, name, bounds, {.on_top, .activates, .input})`. By default it is kept
on top, and a press on it leaves the active window active (a taskbar, a tool strip). Without `.input` it is only
painted (a screen shade).

How it is built:
- **Raising.** At the end of the frame the toolkit moves the on-top windows to the end of Nuklear's window list,
  then the modals (focusing them, as before), then the application's popups. It moves on-top windows and popups
  by editing the list itself, so Nuklear's input focus doesn't follow them.
- **Read-only windows.** Nuklear marks every window under the last one read-only. The toolkit unmarks the active
  framed window when only bars and on-top windows are above it, and an on-top bar under other bars. The toolkit's
  activation decides, not Nuklear's order.
- **Covered parts.** An unmarked window's widgets would take a click on the bar above them. While such a window
  is built, the toolkit moves the mouse off screen where a window above covers it (the pointer, and a held
  button's press point). Its keyboard input is unaffected.
- **Activation.** If a bar that doesn't activate takes Nuklear's focus, the focus goes back to the active window,
  unless that window is hidden. The tracker's "a press on another window deactivates" skips such bars.
- **Hiding the active window.** Nuklear drops a hidden window that is its active one, and with no active window
  it makes the next window begun both the active one and the end of its list, wherever that window is. A framed
  window being hidden therefore hands Nuklear's focus to the topmost other shown window. Raising also finds the
  list's real end rather than trusting Nuklear's.

**An application's own system menu.** `.own_system_menu` leaves the box's menu to the application: the toolkit
lays the box out (`nkx::ui::window_system_box`) and paints it (open while `.system_menu_open`), and ignores
presses on it. `nkx::ui::begin_keyboard_move(ui, name, size)` starts the toolkit's Move or Size by the keyboard.
Program Manager uses both: USER.EXE's system menu, with Switch To, is in its menu bar's title group, so the
mouse and the arrow keys move between them.

**Done** (phase 5):
- framed windows, the default painter and the theme slots;
- modals and dialogs as framed windows;
- 14 unit tests;
- in the playground, `wm::window_look` paints Windows 3.1 frames, and three things run on framed windows:
  - `dialog_box`, on `nkx_ui_dialog`;
  - Calculator (`win311_progman.md` §13);
  - Program Manager's own window. The toolkit moves it by an outline, sizes it, minimizes it (reported: its icon
    is Program Manager's), maximizes it over the screen with its frame off screen, and runs Alt+F4. Program
    Manager keeps its menu bar, its group windows and its system menu.

- `wm::desktop`: the icons of minimized programs, in one place for every program (`win311_progman.md` §14).

- 7 more unit tests for layers and bars (engines step 4); Windows 95's taskbar and Shut Down's shade are bars.

Not done: application items added to the toolkit's own system menu. An application that needs them has its own
system menu instead.

### 7.3 Tree view (phase 6)

```cpp
nkx_ui_tree(ui, "assets") {                                         // or (ui, my_tree_state, "assets", {.height = 200})
    nkx_ui_tree_node(ui, "Textures", {.initially_expanded = true}) { // the body (the children) runs while expanded
        for (const auto& t : textures) {
            nkx_ui_tree_node(ui, t.name, {.icon = &t.icon, .leaf = true}) {}
        }
    }
}
if (state.activated == nkx::ui::tree_node_id(textures_id, "stone.png")) { ... }
```

- **Over the caller's model.** The application builds the nodes it has every frame, nested as its model is.
  Only expanded nodes build their children, so the tree is as cheap as what shows.
- **IDs.** A node's ID is its parent's ID mixed with its label (`tree_node_id`), or an explicit
  `nkx::ui::id` for labels that repeat or change.
- **State.** `tree_state` is the expanded nodes, the selection and this frame's activation. It is kept by name in
  the window (`tree_state_of`), or the caller passes its own.
- **The mouse:** a press on the expander toggles; elsewhere on the row it selects. A double click toggles and
  activates.
- **The keys,** with the focus: Up, Down, Home, End move; Right expands, then goes to the first child; Left
  collapses, then goes to the parent; + and − expand and collapse; Enter activates. The keys work on last
  frame's rows and the selection scrolls into view.
- **The painter.** `widget_painter::tree_row` draws a row: the expander, the icon, the label, the selection.
- **Core's `nkx_tree` stays:** it is Nuklear's tree, for collapsible sections.

### 7.4 Property grid (phase 6)

```cpp
nkx_ui_property_grid(ui, "props") {                 // or (ui, "props", my_grid_state, {.name_ratio = 0.35f})
    nkx_ui_property_section(ui, "Window") {          // a collapsible header; its body runs while open
        if (nkx::ui::property_row(ui, "Title", title)) retitle();   // std::string: a text field
        nkx::ui::property_row(ui, "Visible", visible);              // bool: a check box
        nkx::ui::property_row(ui, "Width", width, {0, 4096, 1});    // int, float, double (other numbers through
                                                                    // them): Nuklear's number field
        nkx::ui::property_row(ui, "Kind", kind, kinds);             // a choice: a drop-down list (combo_box)
        nkx::ui::property_row(ui, "Version", std::string_view("1.0")); // read-only text
    }
}
```

- **Rows.** A row is two columns: the name (`name_ratio` of the width) and the value's editor. Every editor is a
  toolkit control, so Tab and the keys reach it. A row's function tells when the value changed.
- **Names.** The rows are `property_row`, not `property`: core has `nkx::property` (§2.1, distinct names).
- **Identities.** A row's identity in the window is the grid's, the section's and the row's names, so names need
  only be unique in their section. A check box with no label takes an `identity` (`button_options::identity`) for
  this.
- **State.** `property_grid_state` holds the sections closed. It is kept by name in the window, or the caller
  passes its own.
- **The painter.** `widget_painter::property_name` draws a name cell and `property_section` a section's header.
- **Found on the way:** `nk_layout_row` keeps a pointer to its ratios while the row is laid out, so the grid owns
  them. Nuklear's default style leaves `combo.symbol_normal` transparent, so the default combo box draws its arrow
  in the label color.

### 7.5 File selector (phase 6)

```cpp
if (const auto path = nkx::ui::file_selector(ui, "open", opening,
                                             {.title = "Open",
                                              .filters = {{"Images", "*.png;*.jpg"}, {"All files", "*"}},
                                              .root = assets_dir})) {
    load(*path);                                     // OK; Cancel and Escape set `opening` to false
}
```

- **A modal dialog** built from the toolkit's parts: a path bar with Up, a sortable list view of the directory
  (Name, Size, Modified; directories first, as "[name]"), a name field, a file type drop-down, OK and Cancel.
- **Moving around:** double-clicking a directory enters it and a file chooses it. OK takes the name: a pattern
  ("*.txt") filters until another type is chosen, a directory enters it, a file is the result.
- **Variants:** `directories_only` makes it a folder picker (OK chooses the directory shown). `must_exist = false`
  is for Save. `root` keeps it inside a directory, for the directories shown and the names typed alike. It reads
  directories only, never writes.
- **State.** Its state is pinned under its name (`file_selector_state_of`), so it reopens where it was.
- **Focus.** It opens with the focus in the name field, as Windows' do. Up is not a Tab stop (a toolbar's
  button), so Enter is OK.
- **On the way:** a tool button's tooltip no longer shows through a window above it, such as the dialog it
  opened.

### 7.6 Scroll bars (engines step 1)

Both Windows playgrounds wrote the same scroll bar (`engines.md` §4): the toolkit has it, with a painter.

```cpp
nkx::ui::scrollbar_state bar{nkx::ui::scroll_axis::vertical};          // the caller's
bar.set_range(0, content_h - view_h, view_h, line_h);                    // minimum, maximum, page, line
if (nkx::ui::scrollbar(ui, bar, nk_rect(x, y, 16, view_h))) { ... }      // in a window: the mouse, then painted
scroll_y = bar.position();
```

- **Behavior** (`scrollbar_state`): the arrows scroll a line and the track a page, both repeating while held over
  them (12 frames, then every 3); the thumb drags, the position following it live or on its release
  (`scrollbar_options::live_thumb`, the application's choice: Program Manager's moves on release, list views
  track it). `scroll_lines` is the wheel's.
- **Layout** from the painter's `scrollbar_metrics`: the thickness (and the arrows' length), the thumb's length
  (fixed, or 0 for proportional with a `min_thumb`), and how far it overlaps the arrows' ends (Windows 3.1's
  thumb covers their 1-pixel edges). A bar shorter than two arrows halves them and has no thumb.
- **Painting** (`scrollbar_painter`): told the bar's parts (`scrollbar_view`: the arrows, the thumb, the part held,
  whether there is anything to scroll). The default is flat; Windows 3.1's draws the driver's arrow bitmaps,
  Windows 95's Marlett's arrows and a dithered track.
- **Two forms.** The widget takes the mouse when its window does (not read-only under a popup or modal, inside the
  window's visible part) and paints. An application that handles the mouse and paints at different times (a
  window manager: Program Manager's group windows) calls `state.update(bounds, metrics, mouse, pressed, down)`
  and `paint_scrollbar`.

### 7.7 Icon views (engines step 3)

Four views in the Windows playgrounds showed icons with titles (`engines.md` §4): both desktops, Program
Manager's group windows, Windows 95's folder windows. The toolkit has the view; a look paints it.

```cpp
nkx::ui::icon_view_state view;                                           // the caller's
std::vector<nkx::ui::icon_item> items{{.title = "Notepad", .icon = &notepad}, ...};
const auto ev = nkx::ui::icon_view(ui, "files", view, items, bounds, {.arrangement = nkx::ui::icon_arrangement::rows,
                                                                       .cell = {75, 75}});
if (ev.activated >= 0) open(ev.activated);                                // a double click, or Enter
```

- **Geometry, the view's** (`icon_view_options`): items at their own positions (`positioned`) or on a grid filled
  by rows or by columns; the cell; where the icon sits (`icon_offset`), the title's gap under it, its center and
  the width it wraps to; whether items can be dragged (`movable`), whether it scrolls, the scroll bars' overlap
  with the view's edges. These differ between views of one look (Windows 3.1's desktop centers titles on the
  icon's column 15, Program Manager on 16).
- **The look, the widget painter's**: `icon_view(theme, font)` (the titles' font and the padding of their boxes),
  `icon_title_lines` (how a title wraps: USER keeps the space where it breaks), `icon_item` (an item: its picture,
  an overlay, its title, selected, in an active view, focused).
- **Behavior** (`icon_view_state`): a press selects (and on no item clears), a release unmoved is a click, a double
  click or Enter activates, a movable item drags and its move is reported on release (drawn at the mouse
  meanwhile); the arrows step along the grid (positioned: to the nearest icon that way), Home and End; the
  selection scrolls into view. The content's extent (a grid's cells, or the items and the origin) brings the
  toolkit's scroll bars (§7.6), with a corner between them.
- **Two forms**, as scroll bars: the widget in a window, or `lay_out` / `update` / `paint` for applications that route
  the mouse (Program Manager's MDI, desktops under every window). An item's pictures are copied when laid out.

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

**As Windows dialogs do:**
- a text field focused by the keyboard (Tab, a mnemonic, a dialog opening) has its text selected, so typing
  replaces it;
- a window Nuklear has freed (a closed dialog) loses its remembered focus, so a dialog opened again starts at
  its first stop;
- buttons, check boxes and radio buttons take `.tab_stop = false` (a template's control without WS_TABSTOP):
  Tab passes them by, a click or their mnemonic still focuses them.

**Combo boxes** (`nkx::ui::combo_box`, a drop-down list that only chooses). The box shows the chosen item.
- **The list** drops down below the box, as wide (above it when it doesn't fit), on a click, Alt+Down or F4. It
  is the popup layer's, like a menu's: tracked at `begin_frame`, drawn above every window at `end_frame`, and it
  closes when its box isn't built.
- **In the list:** the mouse highlights a row, a click chooses it, the wheel scrolls; Up, Down and the page keys
  move the highlight; Enter, Alt+Up or F4 choose; Escape takes the list up.
- **Focused with the list up,** Up, Down, Home and End choose in the box.
- **The control painter** draws the box and the list (`combo_box`, `drop_list`) and gives their heights. The
  default uses Nuklear's combo and menu colors.
- The gallery's Rename dialog has one.

**Editable combo boxes** (`nkx::ui::edit_combo`, engines step 7: Windows' CBS_DROPDOWN). A text field with a
button dropping a list down; the list is the same popup-layer list as a combo box's.
- **Choosing** an item puts it in the text, all of it selected; the field keeps the focus.
- **The button,** Alt+Down or F4 drop the list down, the item the text matches highlighted. With the list
  closed, Up and Down step through the items into the text, all of it selected. An arrow it takes doesn't reach
  Nuklear's field that frame (the backend reports keys to both), or Nuklear would move the cursor and undo the
  selection.
- **Built** as a group in the caller's cell holding the text field where the painter puts it, so it works in any
  layout. The text field is a toolkit `edit`: mnemonics and the dialog's Enter work as for any field, and it is a
  Tab stop unless `.tab_stop` is false.
- **The control painter** says where the field goes (`edit_combo_field`) and draws the box and the button over it
  (`edit_combo`). The default draws a frame and the arrow, as for a combo box.

**Focusable controls.** Core widgets can't take part (they know nothing of the toolkit), so the toolkit has
versions of the dialog controls, each wrapping core's: `nkx::ui::button` (Space or Enter presses it),
`checkbox`, `radio` (Space), `edit` (Tab moves Nuklear's keyboard focus in and out: `nk_edit_focus` /
`nk_edit_unfocus`; a click into the field focuses it), and `label`, whose `&` letter focuses the next control.

A core widget can still take Nuklear's keyboard in a toolkit window: a click on a core text field or property, the
application's `edit_options::focus`. The toolkit knows its own Nuklear fields and properties: the text field with
the keys and a property grid's typed row tell it so, and it keeps them while Nuklear's state holds them (a field whose
number another took over is still its own, as it takes the keys back). A field or a property it didn't place is a
core widget's, and the keyboard settles it once a frame, after Tab and mnemonics:

- A window whose keys a core widget has keeps the focus on no control. A control restored to it (the window
  activated again, a modal or a popup over it closed, the window shown again) would take the keys back, so the focus
  goes to no control instead. The window still remembers that control: once no core widget has its keys (an MDI
  child's core field ends as another child is activated), it comes back.
- A request since the last frame (a click on a control, Tab, a mnemonic, `focus`/`set_focus`) focuses a control,
  which takes the keys back from the core widget. A property typed into ends with its text committed, as Nuklear
  hands one over. A request made while another window has the keyboard (a modal or a popup open, or opening in the
  same frame) counts once this one has it, unless a core widget took the window's keys since: the later one wins.
- Whether a core widget has the keys is read from Nuklear's state where it is asked: the application's keys and a
  modal's plain-letter mnemonics leave its typed keys alone even before the focus settles. A plain letter typed as
  a click goes on is no mnemonic either: the click may give the keys to a core widget later in that frame (a core
  property takes them as it is let go).
- A core multi-line field with the keys uses Enter for a new line, as the toolkit's own does: Enter presses no
  default button and answers no dialog (`take_enter` leaves it). `nkx::edit` and `text_editor` fields tell it: one
  with the keys notes in its window's Nuklear table whether it takes Enter (multi-line, not `commit_on_enter`, the
  toolkit's own rule), and the toolkit reads the note of the core field that has the keys. A note counts in its frame
  and the next (a field built after the default button told it the frame before), so a field that takes over another's
  number doesn't inherit it. A field placed with Nuklear's own calls tells nothing: Enter in it presses the default
  button too.

A text field newly focused, or still focused after a click on nothing let it go, takes the keys once the click
ends. What the click lands on takes them first: a core field as it is pressed, a core property as it is let go.

A field Nuklear focuses takes its selection and cursor from its window's edit state. The field focused before
left its own there, and Nuklear asserts on a selection past the new field's text. So `edit` sets that state before
Nuklear's field is built: the whole text selected when focused by the keyboard, kept within the text when the
application passes `.focus`.
`dialog_buttons` and message boxes use the focusable buttons: Enter presses the focused one, else the default.
A dialog built from its own controls asks the same with `nkx::ui::dialog_enter(ui)` and `dialog_escape(ui)`.

**The control painter.** By default Nuklear draws the focusable controls with its style and the toolkit adds the
focus ring. A `control_painter` whose `draws_controls()` is true takes over: Nuklear then does only the behavior,
invisibly (its styles hidden for the call: every style item hidden, every color transparent), and the painter
draws the button, check box, radio
button, label and the text field's frame, focus included (the text field's text, cursor and selection stay
Nuklear's, in the look `edit_field` gives, §32.1). The context holds it: `ui.set_control_painter(p)`.
- **List view:** Up/Down move the focus row and select; Shift extends from the anchor; Ctrl moves only; Space
  toggles (with `.multi`); Home/End and the page keys jump; Enter activates; the list scrolls the row into view.
- **Tab bar:** Left/Right when it has the focus; Ctrl+Tab and Ctrl+Shift+Tab anywhere in its window.

**Mnemonics.** Alt+letter presses the control whose label marks that letter (a label's focuses the field after
it). In a modal, a plain letter does too, unless the focus is in a text field.

**Letters of any script** (engines step 7). Keys and mnemonics are code points (`char32_t`):
- `mnemonic_of("&Программы")` is `U'П'`;
- letters compare upper-cased by `nkx::ui::upper_case`: Latin (Basic, Latin-1, Extended-A), Greek and Cyrillic,
  without a locale.

A key press carries the layout's character (`ch`) and, on a layout of another script, the same key's Latin letter
(`latin`). Mnemonics match the layout's character only, as Windows' do. Shortcuts and `take_key` match either, so
Ctrl+O works on a Russian layout, as Windows accelerators do.

`examples::app` reports a key as SDL's key event gives it (Latin letters, digits, symbols as on a US layout).
When the layout's own character for the key is a letter of another script and the key isn't a digit (Cyrillic
letters, including those on punctuation keys), that letter is `ch` and what SDL gave is `latin`. The layout's
character comes from `SDL_GetKeyFromScancode` without SDL's Latin-letters option. Its input scripts take any
single character (`key Alt+П`).

**Typing.** `nkx::ui::take_char(ui, '+')` takes a typed character (letters in either case, any script; digits;
symbols; Shift as it takes). `nkx::ui::next_key(ui)` takes the frame's presses one by one in the order typed, for
widgets that take all typing (a calculator's keypad). `examples::app` reports symbol and keypad keys as characters
(US layout).

**Shortcuts.** `nkx::ui::shortcut(ui, "Ctrl+O")` is true in the frame the keys are pressed, modifiers exact (the
letter may be any script's: "Ctrl+Ж"). It is declared outside menus (a closed menu's block doesn't run, §5.2): the
text after a menu item's tab only shows it.

**Menus and modals.** A title declared outside any window counts in every window's keys, but not under a modal:
a dialog's Alt+letter is its own mnemonic, not the application's menu.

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
- Program Manager then uses the toolkit's menus (`nkx_ui_menubar`, `nkx_ui_menu`), with its group windows keeping caller-owned state;
- its frames become a Windows 3.11 `window_painter` (`paint_frame`, `paint_dialog_frame`), and its top-level windows
  framed windows (§7.2) with outline moves and `on_minimize = report`. A small window manager in the playground,
  `wm::desktop`, adds what Windows 3.1 has and games don't: icons on the desktop, activation between applications,
  Switch To. Program Manager's group windows (MDI) stay its own. Calculator is its second application.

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
| `dialog_frame()` (Nuklear's movable, closable, minimizable window), `caption_overlay.hh` (caption buttons painted over Nuklear's header) | framed windows (§7.2) with the Windows 3.11 window painter | the toolkit's buttons act on release; no painting over Nuklear's header |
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
| 5 | its dialogs and panels as framed windows with the Windows 3.11 window painter | phase 5 |
| 6 | the file selector | phase 6 |
| 7 | the Windows 3.11 engine replaces `win31_skin` and its widgets' painting | `engines.md` |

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
| 5 (done) | framed windows and the window painter (§7.2); modals and dialogs on them; the playground's frames as a Windows 3.11 window painter, its top-level windows on `wm::desktop`, Calculator |
| 6 (done) | tree view (§7.3), property grid (§7.4), file selector (§7.5) |
| (Windows 95 playground) | menu item icons and popup styles (§5.2), for the Start menu |

Each phase updates the gallery with the new widgets.

## 13. Open questions

None at the moment. Settled in review: distinct names (§2.1), the default look (§6.2), same-frame menu results
(§5.2), window-based state lifetime (§4.3), application popups built at top level (§5.1). An outside review's API
findings are §14.

## 14. API revision (after an outside review)

An outside review compared the toolkit's API with core nkx's and found the toolkit behind core's C++20 idioms
in eight places. All eight were checked against the code, and this note was itself reviewed before
implementation. This section records what changes and how. Each item is implemented and reviewed on its own, in
this order.

**Compatibility.**
- Renamed things kept their old names as `[[deprecated]]` aliases at first; §18 removed them all (the project has no
  users to migrate). Compatibility is at the source level: a shared library's old symbols are gone.
- The repository's own uses move to the new names in the same change.
- Otherwise, nothing that compiles today stops compiling, except:
  - the misuse §14.1 turns into an error;
  - code relying on `nkx::rule` returning `void` (§14.6), such as a `void` function pointer to it or
    `return nkx::rule(...)` in a `void` function.

### 14.1 Scopes reject testing a temporary (review item 1; done)

Core's scope guards delete `operator bool` for rvalues, so `if (nkx::window(...))`, which would end the scope
before its body runs, doesn't compile.

Each toolkit scope class that can be tested gets `explicit operator bool() const &` and
`explicit operator bool() const && = delete`. The `const &&` form catches const and non-const temporaries both.
These classes are `framed_window`, `bar_window`, `modal`, `popup`, `menu`, `tree_view`, `tree_node`,
`property_grid`, `property_section`, `pane`, `tab_page` and `list`. `menubar`, `status_bar` (§14.4), `toolbar`,
`splitter`, `frame_scope` and `theme_override` are always open and have no `operator bool`.

The macros are unaffected, because they name the object. A test checks both rules at compile time with
`std::is_constructible_v<bool, T>`.

`nkx::custom_widget` becomes `[[nodiscard]]`: ignoring its result leaves an allocated cell undrawn (from review
item 8). `nkx::ui::icon_view` stays without it: the toolkit's widgets return events that may be ignored, as
`checkbox` and `combo_box` do, and a display-only icon view is legitimate.

### 14.2 One parameter type for lists of strings (item 5; done)

**The problem.**
- `combo_box`, `edit_combo` and `property_row` take `std::span<const std::string>`, so a list of literals must
  become a `vector<string>`.
- `tab_bar`, `list_row` and `dialog_buttons` take `std::initializer_list<std::string_view>`, so a vector can't be
  passed.
- `std::span<const std::string_view>` would only move the problem: a `vector<string>` would then need a copy.

**The type.** `nkx::ui::string_list` is a non-owning, non-allocating view of a list of strings, valid while the
strings are, as a `string_view` is. It holds a pointer to where it reads, the count, and a function reading
element *i* as a `string_view`. It offers `size()`, `empty()`, `operator[]` and random-access iteration. Its
iterators don't refer to the list object (it is a borrowed range).

It is constructible from:
- **A braced list,** `{"OK", "Cancel"}`: an `initializer_list<string_view>`. It stores the list's array
  (`begin()`) and size, not the list object, which ends with the constructor.
- **A contiguous range** (`vector<string>`, `span<const string_view>`, `array<const char*, N>`, a C array). It is
  read through its elements (`data()`), so a list made from a temporary span of a vector stays valid while the
  vector does. A span (any borrowed contiguous range) has a constructor of its own without Clang's `lifetimebound`
  attribute, which stays on the other ranges, whose strings may die with them.
- **Another random-access, sized range** (a deque, a view), read through the range object, which must outlive the
  list.

**Element types.** Elements must be lvalues convertible to `string_view`, or prvalues of type `string_view` or
`const char*`. A range yielding `std::string` by value is rejected (the view would point into a destroyed
temporary), and so are `vector<bool>` and non-random-access ranges. A string literal is a range of `char`, which
doesn't convert to `string_view`, so one string never converts to a list.

**Where it is used.** The six functions take it. Painter views (`drop_list_view::items`) keep
`span<const std::string>`: they show the popup layer's own copy, made each frame.

**Known limits.**
- **A braced list lives until the end of the full expression.** Pass it to a call; `string_list l = {"a", "b"};`
  dangles, as a `string_view` of a temporary would. With Clang, a `lifetimebound` attribute warns.
- **No `string_view` overload in the same position.** In C++20, `string_view sv = {"a", "b"}` compiles through the
  iterator-pair constructor, so `string_list` and `string_view` must not be overloaded in the same argument
  position. `tab_bar(ui, name, labels)` and `tab_bar(ui, labels, current)` are the one exception, kept apart by
  their third argument. `tab_bar(ui, {"a", "b"}, {"c"})` would be undefined behaviour, and nothing should write it.
- **`property_row(ui, name, value, {0})` and `{0, 0}` are ambiguous** between `number_range<int>` and a list,
  because a literal `0` converts to `const char*`. `number_range::step` defaults to 1, so `{0, 100}` names a
  range, and a test covers it.
- **A null `const char*` element is undefined behaviour,** as for a `string_view`.

### 14.3 Rectangles, sizes and points as core takes them (item 3; done)

Core's geometry parameters (`any_rect`, `any_size`, `any_point`) accept `{x, y, w, h}` in place or any rect-,
size- or vector-like type. They become public as `nkx::any_rect`, `nkx::any_size` and `nkx::any_point`. These are
using-declarations of the `nkx::detail` types, which core's signatures already name. (§22.4 replaced them with the
value types `nkx::rect`, `nkx::size` and `nkx::point`, which option fields, results and views hold too.)

**Their braced constructors** take any numbers (the `coordinate` concept), converted to `float`: integral and
floating-point types, and unscoped enum constants (`enum { W = 640, H = 480 }`). `bool`, character types and
scoped enums are rejected. They used to take `float`, so `{x, y, w, h}` with `int` variables was a narrowing
error; `{220, 250}` with literals always worked.

This applies to core's windows, popups and menus too. The conversion is silent, as `static_cast` is: an
`int64_t`, a `size_t` or an unsigned value that wrapped converts with whatever precision `float` has, where
narrowing used to stop it.

**Where they are used.** Toolkit functions and constructors that take one rectangle, size or point take these
types:
- `set_viewport`, `open_popup`, `popup`, `bar_window`;
- the `scrollbar` widget and `paint_scrollbar`, `icon_view`, `focusable`;
- `menu_at` (its hot rectangle), `context_menu` (its trigger);
- `outer_size` (a size), `covered` (a point).

Every toolkit scope macro forwards its arguments after the first ones, so braces pass through
(`nkx_ui_context_menu(ui, "row", {x, y, w, h})`). `hit_test`, a helper for painters' tests, keeps its `nk_vec2`.

**Not covered:** option structs and painter views keep `nk_rect` and `nk_vec2` fields. Their designated
initializers have the same narrowing with `int` variables (`.size = nk_vec2(...)` casts in dialog code). Changing
field types would change every aggregate that callers fill, which is left for a later revision.

### 14.4 Scope types without tags, and one rename (items 2 and 7; done)

**No tags in non-macro code.**
- `nkx::ui::dialog` derives from `modal`: `dialog(ui, open, name, options)` (`nkx_ui_dialog`).
- `menu` keeps its four tagged constructors internally. Four derived types name the forms:

  | Type | Constructor | Macro |
  |---|---|---|
  | `bar_menu` | `(ui, title)` | `nkx_ui_menu` |
  | `menu_at` | `(ui, title, hot, options)` | `nkx_ui_menu_at` |
  | `submenu` | `(ui, label, options)` | `nkx_ui_submenu` |
  | `context_menu` | `(ui, name, trigger)` | `nkx_ui_context_menu` |

- The macros expand to the new types, and §14.1's test covers them.

**Names.**
- `statusbar`, `statusbar_options` and `nkx_ui_statusbar` become `status_bar`, `status_bar_options` and
  `nkx_ui_status_bar`, like `tree_view` and `icon_view`. The painter's method is already `status_bar`. The old
  names are gone (§18). The forward declaration in `context.hh` moves to the new name.
- `menubar` stays: it is Nuklear's and core's name (`nk_menubar`, `nkx::menubar`), and the toolkit's menu bar
  mirrors core's. `toolbar` is one word in common use.

**Names that differ between a class and its macro stay so.** `nkx_ui_window` builds a `framed_window`,
`nkx_ui_tree` a `tree_view`, `nkx_ui_list` a `list`. The class names are the more precise, and an alias would
only add a second name.

Each macro and the type it builds. The types can be used without the macros: those that can be tested as
`if (auto m = nkx::ui::menu_at(...))`, the always-open ones (`menubar`, `status_bar`, `toolbar`, `splitter`,
`frame_scope`, `theme_override`) as a named local.

| Macro | Type | | Macro | Type |
|---|---|---|---|---|
| `nkx_ui_window` | `framed_window` | | `nkx_ui_menu` | `bar_menu` |
| `nkx_ui_bar` | `bar_window` | | `nkx_ui_menu_at` | `menu_at` |
| `nkx_ui_modal` | `modal` | | `nkx_ui_submenu` | `submenu` |
| `nkx_ui_dialog` | `dialog` | | `nkx_ui_context_menu` | `context_menu` |
| `nkx_ui_popup` | `popup` | | `nkx_ui_menubar` | `menubar` |
| `nkx_ui_tree` | `tree_view` | | `nkx_ui_status_bar` | `status_bar` |
| `nkx_ui_tree_node` | `tree_node` | | `nkx_ui_toolbar` | `toolbar` |
| `nkx_ui_property_grid` | `property_grid` | | `nkx_ui_splitter` | `splitter` |
| `nkx_ui_property_section` | `property_section` | | `nkx_ui_pane` | `pane` |
| `nkx_ui_list` | `list` | | `nkx_ui_tab_page` | `tab_page` |
| `nkx_ui_frame` | `frame_scope` | | `nkx_ui_theme_override` | `theme_override` |

### 14.5 Formatted text (item 4; done)

`label` and `button` get variadic forms like core's, each with an options-first form as core has:
- `nkx::ui::label(ui, "Volume: ", nkx::fixed(v, 1), " dB")`
- `nkx::ui::button(ui, "Entity #", id)`
- `nkx::ui::button(ui, {.identity = "counter"}, "Clicked ", n, " times")`
- `nkx::ui::label(ui, {.wrap = true}, "Path: ", path)`

**Parts.** Each part is text (core's `text_like`), a number (integral or floating point; not `bool`, not a wide
character type, which core can't print), or `nkx::fixed(...)`. This is the `text_part` concept. An options struct
is none of these, so `label(ui, text, options)` and `button(ui, text, options)` keep choosing the one-text
overloads, whether the options are braced or a named variable. Wide strings aren't accepted.

**Mnemonics.** A string literal's `&` marks the mnemonic: `button(ui, "&Open ", name)` is Alt+O. Any other part's
`&` is doubled, so it shows as itself: a file named "R&D.txt" doesn't make Alt+D press the button. That is the
difference from core's text, which has no mnemonics.

**The buffer.** The parts are joined into a per-thread buffer, valid until the next formatted label or button. A
painter given a `control_view` uses its `text` before formatting text of its own.

**Not covered:**
- `status_section(ui, text, width)` gets no variadic form: its second argument is a number, which a variadic form
  would print.
- `message_box`'s text sits between other parameters.

**Focus identity.** A button's focus identity is its label. A formatted label that changes (a counter) would
change the identity and drop the focus. The options-first form takes `button_options::identity`, which a test
checks with a counter.

### 14.6 What isn't renamed, and `rule` (items 6 and 8; done)

**`nkx::window_view` stays.** It isn't a handle on one window: its queries read whatever window is being built
(inside a popup, the popup), as `input_view` reads the input. It is one of core's views, and `nkx::window::view()`
returns it.
`nkx::ui::window_view` is a painter's view, like `control_view` and `tab_view`, in another namespace. The two
collide only under both using-directives, which the toolkit's own names (`ui::menu`, `ui::popup`, `ui::label`,
and since §14.4 `ui::context_menu` beside core's `nkx::context_menu`) already make unwise. Inside a painter class,
the method `widget_painter::status_bar` hides the class `status_bar`, as the methods `icon_view` and
`property_section` already hide the toolkit's `icon_view` function and `property_section` class.

**`nkx::rule` returns a `display_result`,** as `label` and `image` do, so a tooltip or popup can anchor to it.
`display_result` isn't `[[nodiscard]]`, so existing `nkx::rule(ctx);` calls stay quiet.

## 15. Second revision: correctness and conventions (after a second outside review)

A second outside review compared the core wrapper with the toolkit again. It reported four reproducible bugs and
three convention problems; each was checked against the code. One bug, §15.2, came from §14.5. This section
records the fixes. Each subsection is implemented and reviewed on its own, in this order.

**Compatibility.** As in §14, a new form replaces an old one outright (the deprecated forms first kept here were
removed by §18). Also §15.6:
code that converts a toolkit control's result to `bool` implicitly (`bool b = nkx::ui::button(...)`, or
`return nkx::ui::button(...)` from a `bool` function) must convert it explicitly, as core's results already
require.

### 15.1 Core combos reject ranges of temporary strings (bug 1; done)

**The bug.** `nkx::combo` takes any random-access range whose values are text (`detail::text_range`, checked on
`range_value_t`). A `views::transform` returning `std::string` qualifies. Its text is read as
`to_nk_text(first[i]).view()`, a view of a string destroyed at the end of that expression: a use after free that
AddressSanitizer reports.

**The fix.** The element rule moves to core as `nkx::detail::in_place_text_range`: random access and sized, with
elements that are lvalues of a text type, or prvalues of `std::string_view` or `const char*`. Core's `combo` uses it.
The toolkit's `string_list` (§14.2) builds on it and also requires elements convertible to `string_view`, so a
range of custom `data()`/`size()` texts is core's only. Tests check that a range of temporary strings is rejected
(the old rule accepted it) and that a vector of strings is accepted.

**The same bug in the value combo.** Core's combo over `combo_choice` read each choice by reference. A range
making its choices on the fly then gave a reference to a temporary, which GCC reports. It reads them through
the range's own reference type now: a reference into a vector, a value from such a range. A test instantiates the
body for one. A choice whose `text` views a string made on the fly still dangles: `text` is a `string_view`, which
no rule can check.

### 15.2 Where the options go doesn't change the text (bug 4; done)

**The bug.** `label(ui, text, options)` reads `&` marks in `text`. Since §14.5, `label(ui, options, text)`, given a
`std::string`, doubles its `&` (it isn't a string literal), so the same text shows `&Name:` literally and has no
mnemonic. Buttons behave the same.

**The rule.** One part is the text as given, with its `&` marks, in both forms. Escaping applies only when several
parts are joined: then string literals keep their marks, and other parts' `&` show as themselves. So
`label(ui, options, name)` equals `label(ui, name, options)`, and `button(ui, "&Open ", file)` still can't be pressed
through the file name. A single part is deliberately trusted: as in the one-text form, its `&` makes a
mnemonic.

### 15.3 Disabled means disabled everywhere (bug 2; done)

**The bugs.**
- `nkx::ui::button` with `.disabled = true` calls `nk_widget_disable_end` after itself. That re-enables the rest of an
  enclosing `nkx_disabled` scope, because Nuklear's flag doesn't nest.
- Inside a disabled scope, a toolkit button still fires on its mnemonic, Space or Enter. Only `options.disabled` is
  checked, not the window's state.
- `checkbox` and `radio` take `button_options` but ignore `.disabled`.

**The rule.** A control is *effectively disabled* when its options say so or the enclosing window's widgets are
disabled (`nkx_disabled`, which nests: core's `nkx::disabled` scope only begins and ends the outermost).

**Scope.** Groups are part of their window (Nuklear keeps `ctx->current` the window), so a disabled scope covers
the groups in it. Nuklear popups, the toolkit's popup-layer windows and dialogs are windows of their own: a
disabled scope doesn't reach into them.

**How each part follows it.**
- **Options.** A control disabled by its options opens a core `nkx::disabled` scope around its whole body, never
  Nuklear's raw begin and end. So it can't end an enclosing scope, and everything below sees the window's flag.
- **Keyboard registration.** `focusable` reports an effectively disabled widget as not focused, with no mnemonic,
  no focus by click, no Tab stop, and not a push button. Masking `focused` and `mnemonic` also covers a mnemonic
  resolved from last frame's order onto a widget disabled this frame.
- **Focus already on it.** Focus left on a widget that becomes disabled stays recorded but isn't reported, so the
  widget takes no keys, and a modal restores its focus only to a widget that is still a Tab stop. The dialog's
  default button is drawn as default again. Tab moves on to the next stop after it (Shift+Tab, before it). Tab and
  mnemonics resolve against last frame's order, so a widget disabled this frame can take the focus once, unreported;
  the next Tab moves on.
- **Controls reading focus or the mouse themselves.** Many test the mouse with `nkx::input` and read
  `keyboard::focused` directly, which neither Nuklear's flag nor `focusable` reaches:
  - `combo_box` and `edit_combo`'s drop button (an open list closes, a pending choice is dropped);
  - `tab_bar`, list rows, tree rows and the splitter;
  - `edit`'s own focus logic.

  Each takes the effective state from one helper (`effectively_disabled(ctx)`, internal) and ignores its mouse and
  keys while disabled. `icon_view` and the scroll bar check it too, and let a held press go (§16.2).
- **Painting.** Painters get `control_view::disabled` set from the effective state.

Controls: `button`, `checkbox`, `radio`, `edit`, `combo_box`, `edit_combo`, `tab_bar` (Ctrl+Tab too), list
(rows, keys, column dividers), `tree_view`, `splitter`, toolbar buttons (`.grayed` opens core's scope as well),
property section headers. Property rows are made of these, except number rows, which are Nuklear's and follow its
flag. A drag under way (a splitter, a column divider) ends when its control becomes disabled.

**Dialogs.**
- `dialog_buttons_options::disabled_mask` (§24.6) disables single buttons, a bit each: `.disabled_mask = 1u << 0` disables OK until
  the input is valid, leaving Cancel and Escape. Enter and Escape don't answer for a disabled button. Inside a
  disabled scope, all of them are disabled, Escape included.
- The template dialog runner (`wincommon::ui::dialog_box`) runs each control with `WS_DISABLED` in a disabled
  scope, whatever its kind, and Enter doesn't press a disabled default button (as Windows: with no default
  button, Enter is IDOK). Windows 3.1's own list boxes and icon list take no clicks then either.

**Not covered.**
- Menus: a menu bar title inside a disabled scope still opens. Menus are commands; their items have `.grayed`.
- Scrolling: a disabled list's or tree's scroll bar and the wheel still scroll (Nuklear's group scroll bar).
- Colour factors: core's scope resets Nuklear's colour factors to 1.0 at its end (style.hh), now also after a
  `.disabled` check box or radio button.

Tests cover:
- a disabled button inside an enabled scope, and a disabled scope around a button with `.disabled`;
- the mnemonic, Space and Tab inside a disabled scope;
- check boxes, radio buttons, a combo box, a tab bar and a list, by mouse and by keys;
- focus on a widget that becomes disabled.

### 15.4 Tab bars with a name and the caller's state (bug 3; done)

**The bug.** `tab_bar(ui, labels, current)` keeps the caller's current tab, but its focus identity is made from its
labels. Two bars with the same labels share the focus, and changing a label changes the identity.

**The fix.** `int tab_bar(ui, name, labels, current)`: a name for identity, the caller's state, as lists and trees
take both. Like the other forms, it returns the current tab. The other two forms stay: `tab_bar(ui, name, labels)`
keeps its state in the toolkit, and `tab_bar(ui, labels, current)` is documented as identified by its labels.

### 15.5 A supported toolkit setup (proposal 7; done)

**The gap.** The mapping from SDL key events to the toolkit's keys (`examples/common/example_app.hh`) is example
code, so an application has to copy it to get the toolkit's keyboard. The README doesn't mention the toolkit, and
it says `nuklearpp.hh` includes everything except the backend (the toolkit is a separate header and target).

**The fix.**
- `nkx::sdlpp::toolkit_key(nkx::ui::context&, const SDL_KeyboardEvent&)` is a header-only helper in
  `nuklearpp/backend/sdlpp_toolkit.hh`, so neither library depends on the other. It reports a key to the toolkit
  with modifiers, the layout's character and the Latin letter (§8), and `examples::app` uses it.
  - **Escape** is reported as the toolkit's Escape (`key_escape`).
  - **Shifted digits and symbols** are the US layout's, as documented.
  - **Requirements:** the header is listed with the `nuklearpp_sdlpp` target's headers, and using it requires
    linking `nuklearpp_ui` (the toolkit is optional: `NUKLEARPP_BUILD_UI`).
- The README gets a toolkit section: the target (`nuklearpp_ui`) and its header (`nuklearpp/ui/ui.hh`), the context
  and its frame (`nkx_ui_frame`), the viewport, feeding keys, and painters. The umbrella header's description is
  corrected.

### 15.6 Toolkit controls return core's results (proposal 5; done)

Core's controls return results that test as `bool` and carry bounds and hover state. The toolkit's returned `bool`
or nothing, so moving to a toolkit control lost what tooltips, context menus and popups anchor to. The toolkit
returns core's types, with the same meaning of `bool`:

| Function | Now returns | It tests true when |
|---|---|---|
| `button` | `nkx::button_result` | pressed (by the mouse, Space/Enter or its mnemonic) |
| `checkbox`, `radio` | `nkx::widget_result` | the value changed |
| `combo_box`, `edit_combo` | `nkx::widget_result` | the value changed |
| `label` | `nkx::display_result` | (nothing to test) |

`edit` already returns `nkx::edit_result`. The results are `[[nodiscard]]` where the function was (`button`). Their
`operator bool` is explicit, as core's.

**Details.**
- **Combo boxes** have no core widget to observe: `combo_box` and `edit_combo` compute hover, entered and left
  themselves (from this frame's and last frame's mouse).
- **Disabled controls** report no hover, as core's do. A label reports hover even when disabled, as core's labels
  do: a tooltip explaining why something is disabled anchors to it.
- **Hover** is the mouse over the control in the window's visible part, with no window above it (a menu, a
  drop-down list, another window), as core's. `active` is a press that began on the control and is still held.
- **The repository's own uses** that need an explicit conversion change with it: `property_grid.cc` returns
  `checkbox(...)` from a `bool` function, and §14.5's variadic forms return `button(...)` and call `label(...)`.
- **Binary compatibility.** With GCC and Clang, return types aren't part of the mangled names, so a binary built
  against the old headers links against a new shared library without error. It then calls these functions without
  the hidden pointer a struct result is returned through: undefined behaviour, in practice memory corruption or a
  crash. MSVC's decorated names include the return type, so there an old binary fails to load instead. Clients
  rebuild. A release with this
  change should bump the major version, which is the shared library's SOVERSION.

### 15.7 Conventions and typed adapters (proposal 6; done)

**Argument order.** Existing signatures aren't reordered: that would break every caller. The toolkit's convention
is written down instead: the context, then the identity (a name or label), then the caller's state, then the
values, then options. Three places that break it get a conforming form, which replaces the old one (§18):
- `edit_combo(ui, name, items, text, options)`, like `combo_box(ui, name, items, selected, options)` (§21.1 later puts
  the state before the list: `combo_box(ui, name, selected, items)`, `edit_combo(ui, name, text, items)`);
- `list(ui, name, state, rows, options)` and `tree_view(ui, name, state, options)`, like
  `framed_window(ui, name, state, options)`.

Core and the toolkit differ (`nkx::checkbox(ctx, value, text)`, `nkx::ui::checkbox(ui, label, value)`). That stays: the
toolkit's label is also its identity, which comes first.

The repository's own uses of the old forms move with them: the dialog runner and tests for `edit_combo`, and
`file_selector.cc`, the gallery and tests for the state-first `list` and `tree_view`.

**Typed adapters.**
- **Alignment:** `nkx::ui::label_options::align` takes `nkx::align` flags as well as `NK_TEXT_*` values, and still
  converts to `nk_flags`: painters test its bits (`options.align & NK_TEXT_ALIGN_RIGHT`). `nkx::align` values get a
  missing axis filled in (left, middle); `NK_TEXT_*` values are kept as given.
- **Radio buttons:** `radio` over any enum or integral type, not only `int`:
  `radio(ui, "&Easy", app.difficulty, difficulty::easy)`. The value parameter isn't deduced
  (`std::type_identity_t<T>`), so `radio(ui, "x", a_short, 3)` works.
- **Property rows:** `property_row` for any integral or floating-point type (not `bool` or character types),
  through the `int` and `float` rows. A `double` is edited at `float` precision, with a step kept positive. A
  value outside `int`'s range shows clamped, and an edit writes the clamped value back.

**Not covered:** the default control painter draws a label left-aligned whatever its alignment (as before); painters
that draw controls (`draws_controls()`) get the alignment.

## 16. Third revision: hidden and covered controls (after a third outside review)

A third outside review found five behaviour problems and two gaps in §15's conventions. All seven were checked
against the code. This section records the fixes. Each subsection is implemented and reviewed on its own, in this
order.

### 16.1 One hit test, and the keyboard follows the window clicked (issues 1, 2; done)

**The bugs.**
- `focusable` gave a widget the focus on a press inside its rectangle, without checking the window's clip or the
  windows above it. A click on a core button in a window above, over a toolkit button below, focused the one below,
  and Space then pressed it.
- `combo_box` ignored `nk_widget`'s visibility, and its press test didn't check the clip. A combo box scrolled out of
  sight still opened its list when its hidden rectangle was clicked.

**One hit test.** The mouse is a control's when the point is:
- inside its rectangle and inside the window's visible part (the panel's clip);
- in a window that takes input, with nothing above covering the point: no window above (a minimized one by its
  title bar), no Nuklear popup of a window above, and no open Nuklear popup of the control's own window (a core
  combo's list, a contextual menu) unless the control is in that popup. It works from the window pointer, as §15.6's
  hover does.

The press that focuses a widget (`focusable`), a combo box's and an editable combo box's press, and `observed`
hover all use it. A control whose cell `nk_widget` reports invalid (scrolled out) takes no press.

**The window with the keyboard.** Tab, mnemonics, Ctrl+Tab and the menu bar's keys go to one window:
1. an open application popup (`nkx_ui_popup`, the innermost) opened over the top modal, or with no modal up, as
   Windows gives a drop-down panel the keyboard;
2. else the top modal, if any;
3. else the window last pressed or activated;
4. else, before any press or activation, Nuklear's active window.

A popup opened before a modal doesn't take the keyboard from the modal. When a popup takes the keyboard, a focus
left in its owner is parked, and the owner gets it back when the popup closes. While a popup has the keyboard, the
owner's menu bar (Alt, F10, Alt+letter) waits: Escape closes the popup first.

"Pressed" means a left or right press, as in Windows, where a right click activates a window too. It counts when the
topmost window under the mouse takes it. A press on any of these changes nothing, rather than counting for the
window below:
- a window without input (a shade, the popup layer's menus and lists);
- a bar that doesn't activate (`bar_options::activates` false, a taskbar);
- an application popup (its owner keeps the keyboard and gets it back when the popup closes);
- the desktop, a background window. The framed-window tracker keeps the active window active on a desktop press,
  so it keeps the keyboard too.

"Activated" means the toolkit made a framed window active without a press:
- a new window;
- `activate`, the taskbar's choice;
- the tracker's next window when the active one goes.

When the window with the keyboard is closed or hidden and nothing is activated, the keyboard goes once to a stable
replacement: the active framed window, else the topmost window a press would count in. Until it is picked, keys go
to the active framed window or nowhere. Nuklear's own active window
doesn't decide, because Nuklear makes a window active on mere hover.

**Parking and restoring.**
- **Parking.** When the window with the keyboard changes, a focus in another window is parked: no longer reported
  focused, and remembered by its window. Each window always remembers its last focused widget.
- **Restoring.** When nothing has the focus, the window with the keyboard gets back the widget it remembers, if
  that widget is still a Tab stop (§15.3). This is tried on a change, not every frame:
  - the focus was parked or lost (its window closed or hidden);
  - the window with the keyboard changed: a press back in it, activation from the taskbar, a modal or an
    application popup closed.

  A widget enabled again later doesn't take the focus by itself. A left press on a Tab stop skips the restore,
  since the stop takes the focus itself. The test uses the stop's last bounds. A press on a part of the stop that
  doesn't take it (scrolled out, under the window's own core popup, disabled since) leaves no focus until the next
  change. Windows returns the focus to the control that had it the same way.
- **Hidden windows.** A window that is hidden keeps no focus. Shown again and activated, it gets its widget back.

The right button parks and restores like the left one, but only the left button focuses the widget clicked.
Opening a modal still takes the focus as before (§8).

The press rule and the framed-window tracker agree:
- a press on a menu, a list, an application popup, a bar that doesn't activate or the desktop leaves the active
  framed window active, and the keyboard with it. So does a press a modal blocks;
- a press on another window takes both.

Icon views use the same hit test.

### 16.2 A disabled icon view cancels its drag (issue 3; done)

`icon_view` stopped new presses while disabled, but kept passing the held button to `update`, so a drag begun
before and released after the view became disabled still reported a move. `icon_view_state::cancel()` drops a held
press (no click, no move) and a scroll bar drag. The bar's drag goes through `scrollbar_state::cancel()`. A thumb
dragged with `live_thumb` off keeps the position it had. The widget calls `cancel()` whenever it is disabled (its
window's widgets, an `nkx_disabled` scope), before `update`. Releasing then reports nothing. The standalone
`scrollbar` widget does the same with its state.

- With `live_thumb` on, the scrolling done before the cancel stays.
- Enabled again while the button is still down, the view ignores the button until the next press.
- A press held while a modal opens on top is cancelled, as Windows cancels a capture when a modal comes up (§17.6).

Not covered: a disabled icon view still paints as enabled. `icon_item_view` has no disabled state yet.

### 16.3 The default painter aligns labels (issue 4; done)

The default control painter's labels went through `nkx::label` without their alignment, so right and centred
labels drew at the left (§15.7, Not covered). `text_align::as_align()` converts to core's `nkx::align` flags, and
the default path passes them (`nkx::label(ui, {.align = ...}, text)`). Wrapped labels stay left: core's `label_wrap`,
like Nuklear's, has no alignment.

The mnemonic underline goes where Nuklear's `nk_widget_text` draws the text. Its arithmetic counts the text style's
padding `pad` twice into the text's width, and twice more for a centred or right text. For a cell at `x`, `w` wide,
and a text `t` wide, the text starts at:
- left: `x + pad`;
- centred: `x + pad + (w - t - 6·pad) / 2`;
- right: `x + w - t - 4·pad`;
- never left of `x + pad`.

Vertically, the underline follows the alignment: the middle, the top (`y + pad.y`) or the bottom. Positions are
truncated to the whole pixel, as Nuklear draws text. With two horizontal bits, left wins, as in Nuklear.

A wrapped label's underline goes on the line Nuklear draws the marked letter on. Lines break as `nk_text_clamp`
breaks them (after a space; a long word is cut). They are `font height + 2·pad.y` apart, starting at `y + 2·pad.y`,
and a line past the cell is not drawn, so its letter isn't underlined.

### 16.4 The quickstart's window (issue 5; done)

The backend starts and stops SDL text input only when it knows the window (`context_options::window`). The README's
quickstart creates the context without it, so its text field gets no typing in a new application. It becomes
`nkx::sdlpp::context::create(renderer, {.window = &window})`, with a sentence saying why.

### 16.5 The name before the state, finished (gap 1; done)

`splitter(ui, state, name, options)` and `property_grid(ui, state, name, options)` still took the state first.
They get the conforming forms, `splitter(ui, name, state, options)` and `property_grid(ui, name, state, options)`;
the old forms are gone (§18), and the repository's own uses move.

### 16.6 Property rows keep a double's precision (gap 2; done)

Core's `nkx::property` edits `double` natively (`nk_property_double`), but §15.7's adapter sent other number types
through the `int` and `float` rows. A `double` row joins the `int` and `float` ones. The adapter for the remaining
types picks the row of the same kind and width: integral types through `int` (clamped as before), floating-point
types through `double`. A `float` property moved into a grid behaves as it did, and a `double` keeps its precision.
A `long double` goes through `double` and keeps only a `double`'s precision. Nuklear has no wider property.

The precision holds for the value as the program sets it and for the arrows. Two limits are Nuklear's, and fixed
there (`NK_MAX_FLOAT_PRECISION` has no override):
- the field shows two decimals, and text typed into it is read at two decimals, so editing the field as text rounds
  the value;
- a drag moves by the step as a `float`.

A NaN isn't reported changed on every frame: Nuklear compares the value with itself, and NaN differs. Number rows
report a change only when the value is no longer NaN, or wasn't.

## 17. Fourth revision: one hit test everywhere, focus without Tab (after a fourth outside review)

A fourth outside review found four problems, all reproduced and checked against the code. Each subsection is
implemented and reviewed on its own, in this order.

### 17.1 Every press goes through the hit test (issue 1; done)

§16.1 routed the focus, combo presses and hover through `hits()`. The controls that read the mouse themselves still
tested their own rectangle only:
- tabs;
- tree rows;
- list rows and column dividers;
- the splitter's gap;
- property section headers;
- the standalone scroll bar, which tested the clip but not what covers it.

They were safe only in the active framed window when nothing but on-top bars covered it, the one case where the
tracker hides covered input from Nuklear. Under any other window (a core one, another framed window), or under their
own window's open core popup, a click changed a tab or a selection underneath.

Menus had the same gap, in the popup layer, which matches presses before any window is built. A menu bar title, a
`menu_at` hot spot or a context menu's trigger opened under a window above. Each now records its window, and a press
counts only where that window is the topmost at the point, and not on the window's own open core popup (unless it
was declared in that popup). A menu bar title past the window's edge, or a trigger scrolled out of its panel, takes no
press: its press area is clipped to the part that shows. A title declared outside any window isn't tested: the win95
playground's Start menu is now declared in the taskbar's bar, so a shade over the taskbar covers it.

**The rule.** A toolkit control's own mouse input asks `hits(ctx, r, p)` whether a press, a hover or a drag start at
`p` is its own: tabs, list rows and header, tree rows, splitter gaps, property section headers, the scroll bar, combo
and edit combo hover, a tool button's tooltip. A disabled control still takes nothing (§15.3).

**Captured drags.** A drag that has already started keeps the mouse it captured, as Windows controls do. The tracker
hid the mouse from the active framed window wherever an on-top bar covered it, even mid-drag, so a scroll bar's thumb
or an icon dragged under the taskbar jumped. The tracker now notes the window a left press begins in (the topmost
there), and until the release that window sees the real position and press point. The press point is kept too
because Nuklear's own scroll bars move it along with the thumb.

**The window frame.** A press on the window's own open core popup, where it overhangs the border or a caption
button, no longer sizes the window or presses the button.

The standalone scroll bar keeps its read-only test as well. Nuklear already makes a window read-only under a window
above or its own open popup (the flag carries over from the last frame), so there the hit test only guards against a
change in that rule. Tabs, rows and headers don't read that flag, so for them the hit test is the guard.

### 17.2 `set_focus` gives its window the keyboard (issue 2; done)

`set_focus` moved the focus to a widget but left the keyboard with the window last clicked, so Tab went back there.
Focusing a widget from code now makes its window the one with the keyboard, as a click on the widget does (§16.1).
A focus left in another window is parked, as on a press. The same goes for a control that focuses itself (a text field
Nuklear activated, a combo box opened).

- **Activation.** The window is activated, as a click would: it becomes the active framed window when it is one, and
  Nuklear's top window, which takes typing.
- **Modals and popups.** While a modal or an application popup has the keyboard, focusing another window's widget only
  records it as the widget that window returns to; the modal keeps its focus. A modal or a popup doesn't become the
  window with the keyboard this way: it has the keyboard while open, and its owner keeps the place to return to.
- **Bars.** A bar that doesn't activate doesn't take the keyboard this way either: a text field focused in a taskbar
  takes typing, but Tab and the menu bar's keys stay with the active window.
- **Outside windows.** `set_focus` belongs inside a window; outside one it does nothing.

### 17.3 A click focuses a control that isn't a Tab stop (issue 3; done)

`tab_stop = false` kept a control out of the Tab order but also stopped a click from focusing it, contrary to its
documentation. A click then pressed the button, and Space went on pressing the control focused before. One switch
can't serve both purposes: labels register with `tab_stop = false` too, and a click on a label must not focus it.

- `focus_options` gets `click` (default true): a click focuses the control. Labels pass false. A custom widget
  that registered with `tab_stop = false` as a decoration now takes click focus unless it passes `click = false`.
- `button_options::focus_on_click` (default true) maps to it for push buttons, check boxes and radio buttons. The file
  selector's Up button passes false, as a Windows toolbar's: a click leaves the focus, and the default button, where
  they were.
- `tab_stop = false` only leaves the control out of Tab and Shift+Tab.
- A disabled control registers neither.
- Parking and restoring (§16.1) and a modal's remembered focus ask whether the remembered widget can still hold the
  focus: it was registered last frame, not disabled, and is a Tab stop or takes click focus. A button that is not a
  Tab stop comes back after a press elsewhere, as it would in Windows.

### 17.4 A single-selection list stays single (issue 4; done)

With `list_options::multi` false, the keyboard kept one row selected, but Ctrl+click and Shift+click selected
several. A click with any modifier now selects the clicked row only. A selection of several rows made elsewhere (a
state shared with a multi-selection list, or set by the application) is cut to one when the list opens: the focus
row's, else the first.

### 17.5 Three follow-ups (after a fifth outside review)

- **A drop under a bar.** §17.1's capture ended on the frame the button was already up: the release frame. The drop
  point was then hidden, and an icon dropped over the taskbar reported a move to (-1e6, -1e6). The capture now lasts
  through the release of a press held the frame before, and ends after it. A press and its release in one frame (a
  tap) capture nothing, so a tap on a bar after a drag doesn't reach the window under it.
- **Focusing a window covered since.** `set_focus` activated its window only when the window with the keyboard
  changed. After a core window opened above it, focusing a widget of the same window again left the other window
  active in Nuklear, and typing went nowhere. It now also activates when a window that came up above the target
  overlaps it and would take a press. Left alone: a window Nuklear made active on mere hover (it never overlaps the
  windows above), the popup layer's menus and lists, bars kept on top. So a `set_focus` called every frame (the win95
  folder window's) doesn't fight them by raising its window every frame.
- **Menu titles in a core popup.** `menu_at` hot spots and menu bar titles were registered as not declared in a
  popup, so their own core popup counted as covering them and they never opened. They record it as context triggers
  do. A title or trigger declared in a popup answers only on it, while it is open: a hot spot reaching past the
  popup, or left from a popup closed last frame, opens nothing on the window.

### 17.6 Modals, core popups and read-only panels (after a sixth outside review)

- **A modal opened during a drag.** §16.2 claimed a held drag survives a modal opening on top. It doesn't: the popup
  layer hides the mouse from the windows a modal blocks (the position far off, the button up), so an icon view took
  that for the drop and reported a move to (-1e6, -1e6). As Windows cancels a capture when a modal comes up, the icon
  view and the standalone scroll bar now `cancel()` while a modal is open and their window is neither that modal nor
  an application popup above it. No move or click is reported; the scroll bar keeps the position it had. The cancel
  matters most where the layer doesn't hide the mouse: over the modal itself, the button still down. Applications
  that hold a press in a state they update themselves ask `blocked_by_modal(ui, name)` and cancel; the win311
  playground's desktop and Program Manager's group scroll bars do.
- **Keys behind a core popup.** The hit test kept the mouse off a window's controls under its own open Nuklear popup
  (a core combo's list, `nkx_popup`), but the keyboard went on: a focused owner button fired on Space behind the popup.
  While the window with the keyboard has its Nuklear popup open, its controls take no keys. (First done by using up
  the frame's key presses; §17.8 replaced that with holding the window.) The popup's own widgets take Nuklear's keys,
  which are untouched. The focus stays where it was, caret and all, and the keys reach it again when the popup
  closes.
  - Toolkit controls built inside such a popup get no toolkit keys either; a click still works.
  - The full rule is §17.8's.
  - Nuklear leaves a popup closed by a press outside it, or one the application stops building, marked open through
    that frame, so the keys of the frame carrying the closing press (or of the first frame without the popup) are
    used up too. A click from such a window into another uses up that frame's keys as well.
- **Read-only after refocusing.** §17.5's re-activation raised the window but left the panel being built read-only
  (Nuklear marks it so in `nk_begin` when the window isn't on top, and `nk_end` copies the panel's flags back), so
  typing still failed. When `set_focus` raises the window being built, the read-only mark comes off the window and its
  panels too, unless its own Nuklear popup is open (then it is Nuklear's, on purpose). Widgets built after the call
  take that frame's mouse, even where another window covered them when the frame began; this needs a press on the
  overlap in the very frame of a `set_focus`, and is left so.

### 17.7 The core popup's keys, before the menus (after a seventh outside review)

- **The owner's menus.** §17.6 used up the keys in `keyboard::navigate`, after the popup layer had taken the menus'
  keys, so Alt+F and Enter still ran an owner's menu command behind an open core popup. The hold now runs before the
  popup layer (`keyboard::hold`, called by `context::begin_frame` after the window tracker): the menus' keys (Alt,
  F10, Alt+letter, a menu's items) and the controls' are used up together. Escape keeps its own way.
- **Nuklear's Enter.** Without toolkit key events, Enter falls back to Nuklear's `NK_KEY_ENTER`, which using up the
  toolkit's presses couldn't block. `take_enter` now refuses it for a control under its window's open Nuklear popup.

**The rule** of this section (presses used up, with exceptions for Ctrl and for menus on top) let keys through to the
owner's controls by those exceptions; §17.8 replaces it.

A minimized window shows no popup: Nuklear keeps a popup it no longer builds until the window opens again, so
`open_popup_of` ignores a minimized window's.

Program Manager (win311 playground) cancels any drag of its own when a modal comes up: a held caption button isn't
pressed, a move or size outline isn't applied. The win95 desktop cancels its icon view's press the same way.

**Not covered: a focus scope for core popups.** Toolkit controls built inside a Nuklear popup (`nkx_popup`, a core
combo's list) work by mouse only: the hold uses up the toolkit's keys for the whole window, the popup's controls
included. A popup's own focus scope, as application popups have (§16.1), would keep them keyboard-operable while
blocking the owner's controls. The toolkit identifies a control's window by its top-level window, and Nuklear's popups
are not in Nuklear's window list, so parking, restoring, Tab order and mnemonics would need a third kind of owner. It
is left for a design step of its own. For keyboard-operable panels, use `nkx_ui_popup`, which has that scope.

**This frame's modals.** The hold ran before the popup layer took last frame's modals as the open ones, so on the first
frame after a modal came up it asked about the window that had had the keyboard: a core popup inside the new modal
didn't hold the keys (Space pressed the modal's button behind it), and one in the window underneath did (Space was
lost to the modal's button). The layer's modals are now refreshed first in the frame (`popup_layer::refresh_modals`,
before the window tracker), so the tracker's blocked presses and the hold see this frame's, as the menus already did.
An Escape given by `context::key_escape()` (the example applications' way) is a key press like any other, so the hold
takes it too.

### 17.8 Holding the window, not the keys (after an eighth outside review)

§17.6 and §17.7 kept the owner's controls from the keys by using up the frame's presses, with exceptions: Ctrl for
the application's shortcuts, everything while a menu was open on top. The exceptions reached the controls too: with
File opened by the mouse over the core popup, Space pressed the owner's focused button; Ctrl+End moved the owner's
focused list.

**The window is held, the keys aren't used up.** `keyboard::hold` (still first, after the modals are refreshed and the
window tracker) records the held window: the window with the keyboard, while its own Nuklear popup is open. Then:
- **Its controls:** `keyboard::focused` and `focusable` report nothing focused in it, so lists, trees, combo boxes, tab
  bars, icon views and buttons, which act only when focused, take no keys. The focus stays where it is.
- **Its text fields:** a held field leaves Nuklear's edit state as it is (it isn't unfocused), so its caret and
  selection are there when the popup closes.
- **Its window-wide keys:** Tab and mnemonics skip it; `take_enter` refuses Enter (a dialog's default button, and
  Nuklear's Enter when keys aren't fed) for a control under the window's open Nuklear popup; a tab bar's Ctrl+Tab
  skips it.
- **Its menu bar:** isn't opened from the keyboard (Alt, F10, Alt+letter); a bar lit by the keyboard before the popup
  opened goes out. A menu already open (by the mouse) takes its keys as always.
- **Escape:** closes only what is open on top, a menu or a drop-down list. It cancels neither a held modal nor a held
  application popup, nor one beneath. As Nuklear's popups have no Escape of their own, Escape then does nothing.
  Alt+F4 still closes a held framed window or dialog, as in Windows.
- **Its mouse:** while a window's own Nuklear popup is open, nothing of the window outside the popup is hit (§16.1's
  hit test). A blocking popup (`nkx_popup`) keeps the window's controls from the mouse until it closes; a press
  outside a drop-down list closes it and goes nowhere else, as in Windows.
- **The application's keys:** `shortcut`, `take_key` and `next_key` see every key, with any modifier: nothing is used
  up. What is held is the owner's controls, not the keys.

The frames around a popup's opening and closing are as §17.6 says. The hold is settled again in `keyboard::navigate`,
once a press or an activation of the frame has moved the keyboard, so a window activated with its popup open is held
from that frame. When the popup closes, the focused widget reports focused again without `gained` (the focus never
moved), and a held text field's painter shows it unfocused meanwhile. Toolkit controls inside a core popup still work by
mouse only (§17.7, Not covered).

Nuklear closes a popup from inside it (`nk_popup_close`); a popup the application simply stops building leaves its
window read-only until Nuklear's next activation of it, so a text field there takes no typing meanwhile. That is
Nuklear's; the test closes the popup Nuklear's way.

## 18. No deprecated forms

The project has no users yet, so it keeps no compatibility shims. The `[[deprecated]]` forms the revisions above
kept are removed:
- `statusbar`, `statusbar_options` and `nkx_ui_statusbar` (§14.4): use `status_bar`, `status_bar_options`,
  `nkx_ui_status_bar`;
- the state-first `list`, `tree_view`, `splitter` and `property_grid` constructors (§15.7, §16.5): the name comes
  before the state;
- `edit_combo(ui, name, text, items, options)` (§15.7): the items come before the text. (§21.1 brings this order back:
  the state before the list.)

From here on, a renamed or reordered API changes outright, and the repository's own uses move in the same change.

## 19. Defects found by an API review (step 1 of the review's plan)

An API review (core, toolkit, examples) and an implementation review were merged into one ranked plan. Its first step
is four defects; the implementation review's identity-module extraction comes with them, since two fixes need it.
Each subsection is implemented and reviewed on its own, in this order.

### 19.1 Style changes without Nuklear's style stack (done)

The framed window pushed six style values with `nk_style_push_*` and ignored failures, then popped six. Nuklear's style
stacks have a fixed depth; when the caller had nearly filled one, a push failed (an assertion in debug builds, nothing
in release) and the unconditional pops took the caller's own entries off: a probe saw the caller's padding go from 20
to 19. The popup layer's menus, the toolbar's pressed buttons, the editable combo's group and the move outline had the
same pattern.

The toolkit no longer uses Nuklear's style stacks. It sets the fields and restores them with core's `style_scope`
(saved inline, no stack, no depth limit, no failure), whose destructor restores in reverse order. A window's overrides
must last through `nk_end()` (Nuklear reads the window's padding there), so they are kept by the
window tracker: the frame saves the fields before `nk_begin` and restores them after `nk_end`. Frames are top-level
only, so one is saved at a time (a debug check catches a frame left unended). Pixels don't change: the same values are
in effect over the same stretch.

### 19.2 One identity module (done)

The same FNV-1a hash was written twice (`context::hash`, `popup_layer::hash`), and trees and property grids included
the popup layer only to hash. An internal header `identity.hh` holds `hash(text)` (FNV-1a), `scramble(n)` (splitmix64's
finalizer, for `ui::id`s) and `mix(a, b)`; the context, the popup layer, menus, dialogs, trees, property grids and the
keyboard use it. No behaviour changes: the values are the same, and compile-time checks pin FNV-1a's published
vectors.

### 19.3 Each widget kind keeps its state apart (done)

Lists, trees, splitters, property grids and tab bars kept their state under the bare name in the window. A list and a
tree both named `"files"` were one entry: a debug build asserted, a release build replaced the entry every frame and
both lost their state. An application's own `ui.state<int>("tabs")` was the tab bar `"tabs"`'s current tab.

Each kind keys its state by an identity mixing a private kind tag (`##nkx.list`, `##nkx.tree`, `##nkx.splitter`,
`##nkx.grid`, `##nkx.tabs`) with the name: `ui.state<T>(id{kept(kind, name)})`, no string built. The `*_state_of`
accessors use the same keys. Windows, modals and file selectors keep their pinned state under prefixed names, as
before. A name's kept state may then be reused across kinds, and an application's `ui.state` names are its own.

- **Focus stays per name.** A control's focus identity is still `focus_id(ui, name)`, so `set_focus(ui,
  focus_id(ui, "files"))` reaches a list named `"files"`; a list and a tree with the same name in one window share
  the focus. An identity scope (§19.4) keeps them apart.
- **A named tab bar's tab** is no longer the application's `ui.state<int>(name)`; to read or set it from outside,
  pass the current tab (`tab_bar(ui, name, labels, current)`; since §21.1, `tab_bar(ui, name, current, labels)`, or
  `tab_state_of`, §21.2).

### 19.4 An identity scope (done)

Focus identity was a hash of the control's label (or name) per window, with no way to tell two equal labels apart:
two group boxes each with a `"&Bold"` check box shared one focus, and both toggled. Named state had the same limit:
two lists `"files"` in one window were one list.

`nkx_ui_id_scope(ui, part)` (a scope, `part` a string or an `id`) mixes `part` into every identity made inside it:
focus identities and the names of kept state. Scopes nest. Outside any scope identities are as before.

- `focus_id(name)` becomes `focus_id(ui, name)`: an identity depends on the scope it is made in. The toolkit's controls
  make theirs that way; an application's custom widget passes `ui` too. (Changed outright: §18.)
- `ui.state<T>(name)` and the `*_state_of` accessors mix the scope in. `ui.keep(name)` (pinned, context-wide) doesn't.
- The Nuklear groups behind lists, trees, property grids, splitter panes, tab pages and editable combos are named from
  the kind's key within the scope (`identity::nuklear_name`), not from the bare name: Nuklear keeps a group's scroll
  position under its name, so two scoped lists `"files"`, or a list and a tree `"files"`, no longer scroll together.
- **Identities are made where they are used.** `focus_id(ui, name)`, `*_state_of(ui, name)` and `ui.state<T>(...)`
  give the scoped control's identity only inside the same scope: a toolbar outside it reading
  `list_state_of(ui, "files")` gets another, empty state.
- Not covered, identified context-wide or per window as before: windows (`nkx_window`, framed windows), menu titles,
  menu items, popups, modals, pinned state (`ui.keep`), and tree nodes' ids (within their tree, which is scoped).

### 19.5 Misuse fails loudly, runtime data degrades (done)

- **Shortcuts.** `shortcut(ui, "Crtl+O")` parsed to nothing and never fired, silently. `shortcut` takes
  `nkx::ui::keys`, built from a string literal at compile time (`consteval`): a misspelt key or modifier is a compile
  error. A string known only at run time goes through `keys::parse(text)`, which returns `std::optional<keys>`.
  - The parser is strict where the old one dropped words silently ("Ctrl+Foo+O" was Ctrl+O, "F1x" was F1): a word
    that isn't a modifier or a key, a modifier twice or after the key, a second key, F0 or past F12, a trailing '+'.
  - A character key is one well-formed UTF-8 character (no overlong form, surrogate or control character); "Space"
    or " " is the space bar. A `u8"Ctrl+Ж"` literal works whatever the compiler's execution character set.
  - `keys::ch` holds ASCII letters upper case and other letters as written; matching is case-blind in any script.
- **Out-of-range data in core.** Debug checks guard programming errors; data that can change at run time must not be
  undefined behaviour in a release build:
  - `nkx::combo` with `selected` past the items (the list shrank) shows an empty header and selects nothing, instead
    of reading past the end;
  - `nkx::row` / `nkx::grid` with zero columns lays out one column instead of dividing by zero;
  - `nkx::progress` counts a negative value as zero, and an empty range (a maximum of zero or less) draws an empty bar
    that can't change: Nuklear divides by the maximum, so it is never handed a zero;
  - `nkx::edit` over a span with no room shows a field that holds nothing, instead of writing past it;
  - `nkx::list_view` and the toolkit's list hand Nuklear a total height (rows times the row height plus the window's
    vertical spacing, which Nuklear adds) of at most 2^24 pixels, and at least one column; one shared
    `detail::list_view_rows`. Nuklear keeps the height in an int but passes it through floats (the panel's layout and
    offsets): below int's limit it could still round past it, and 2^24 is the range where a float holds every integer,
    so rows land on their exact pixels. A longer list shows its first rows only (about 700,000 at 20 pixels with
    4 of spacing); page a longer one. The toolkit's list counts those rows everywhere: its keys (End, Page Down),
    the selection's bounds, Space and Enter, and the drawing, so the keyboard never reaches a row it can't show. Its
    state is brought within those rows each frame before the mouse or the keys use it: the focus row and the anchor
    at the last row, selected rows past it dropped. That holds when the limit falls (a taller row) and when the list
    shrinks: a list box's selection past its new end goes, as in Windows. A sanitizer probe (float-cast-overflow) checks it, which the unit tests can't;
  - `nkx::row` / `nkx::grid` over an empty column span lay out one fill column; more than Nuklear's 16 are cut before
    the widths are worked out, so ratio columns get the width their 16 leave.
- **Ordering rules** (a splitter's two panes, a status bar last, modals at the frame's top level) stay debug checks;
  in a release build a misuse draws nothing for the misplaced part, which is defined behaviour.

## 20. Internal consolidation (step 2 of the review's plan)

The implementation review found behaviour written more than once in the toolkit's sources. This step gathers it, with
no change to the public API, to behaviour or to pixels: a later fix then lands once. Each subsection is implemented
and reviewed on its own, in this order; the pixel scenes and the tests must stay as they are.

### 20.1 Shared internal helpers (done)

Copies of the same small functions were spread over the sources:
- the walk up to a window's top-level window: 8 copies, though `building_window()` existed;
- a point in a rectangle (`inside`): 7 copies;
- a text's width in a font (`width_of`): 5 copies, and 3 inline calls;
- a UTF-8 sequence's length and a character's decoding: 2 and 1.

An internal header `common.hh` holds one of each: `root_window(ctx)` (its name) next to `building_window(ctx)` (the
window), `inside(rect, point)`, `text_width(font, text)`, `utf8_length(lead)` and `decode_utf8(text)`. The sources use
them and lose their copies, and `top_level(window)` serves the walks that start from another window (Nuklear's
active one). Boundaries stay as they were: `inside` takes the rectangle half-open (left and top in, right and bottom
out). The one copy that also rejected empty rectangles needed no check of its own: a half-open test holds no point of
an empty or negative rectangle. Empty text measures 0 without calling the font (every font here returns 0 for it
anyway).

### 20.2 One mnemonic scanner (done)

A label's `&` marks were scanned four ways: `strip_marks` in the menus, and `mark_of`, `mnemonic_of` and
`without_mnemonic` in the controls. A push button scanned its label three times (its text without marks, its marked
letter, the letter's place for the underline). The rules were the same everywhere and are kept: `&&` is a literal
`&`; `&X` marks X, the first one only; a trailing `&` stays as it is.

An internal header `mnemonic.hh` scans once:
- `parse_mnemonic(text)` gives the text without marks, the marked letter's byte in it (or none) and the letter
  (upper case);
- `mnemonic_letter(text)` gives only the letter, without allocating (the keyboard asks it every frame);
- the underline's place and width come from the parsed text.

The public `mnemonic_of`, `without_mnemonic`, `mnemonic_text_width` and `draw_mnemonic_text` keep their behaviour
over it.

### 20.3 One drop-down behaviour for both combo boxes (done)

`combo_box` and `edit_combo` each handled their drop-down list: moving its highlight (arrows, Page Up/Down),
accepting (Enter, a click), opening (Alt+Down, F4, the button), closing when disabled, and declaring the list to the
popup layer. An internal helper, `dropdown` (start, the keys while down or up, a press, declare), now does it, called
by each control in its own order (`combo_box` takes the press before the keys, `edit_combo` after its field);
`edit_combo` keeps its own text, caret and selection handling, and `combo_box` its header. A keyboard fix then
applies to both. One difference, in a frame holding both Enter and Alt+Up while the list is down: `combo_box` took
Enter and left Alt+Up for whatever came after; both now take the two, as `edit_combo` did (either chooses the row).

### 20.4 `keyboard.cc` split (done)

`keyboard.cc` held focus routing, Tab and mnemonics, shortcut keys, Unicode helpers, the control painter and every
focusable control (1,300 lines). It is split, after 20.1–20.3:
- `keyboard.cc`: presses, the focus, navigation, holding, `focusable`, `set_focus`, `take_enter`,
  shortcuts and keys (`take_key`, `next_key`, `take_char`, `take_own_key`, `take_own_char`);
- `text.cc`: `upper_case` and the public mnemonic functions (the scanner is `mnemonic.hh`, UTF-8 `common.hh`);
- `controls.cc`: button, check box, radio button, label, text field, combo box and editable combo box, and the
  default control painter.

An input policy change is then reviewed apart from the controls' drawing.

## 21. Toolkit API consistency (step 3 of the review's plan)

The API review found the toolkit's conventions (§15.7: the context, the identity, the caller's state, the values,
the options) applied unevenly, and similar controls taking, keeping and reporting things differently. The changes are
made outright (§18): the repository's own uses move with them. Each subsection is implemented and reviewed on its own,
in this order.

### 21.1 Argument order (done)

The forms that still broke the convention take it:
- `modal(ui, name, open, options)` and `dialog(ui, name, open, options)`, as `file_selector(ui, name, open, options)`
  already did (`nkx_ui_modal(ui, "Find", open, {...})`);
- `icon_view(ui, name, state, items, bounds, options)`;
- `tab_bar(ui, name, current, labels)`, `combo_box(ui, name, selected, items, options)` and
  `edit_combo(ui, name, text, items, options)`: the state before the values, even when the values are a list, as
  `radio(ui, label, selected, value)` and `property_row(ui, name, value, choices)` have it. The unnamed tab bar,
  whose identity is its labels, stays `tab_bar(ui, labels, current)`.
- Core differs, as §15.7 says: `nkx::window(ctx, open, name, ...)` and `nkx_popup(ctx, open, name, ...)` keep the
  caller's `bool` first.

The stand-alone `scrollbar(ui, state, bounds)` has no identity, so its state comes first. The documentation of
`nkx_ui_tree` and `nkx_ui_list` shows the name-first forms.

### 21.2 Kept state for every stateful widget (done)

A widget the toolkit can keep state for offers both forms (§4.1), and its kept state can be reached from outside:
- `splitter_state_of(ui, name)` and `tab_state_of(ui, name)` (a named tab bar's current tab) join `list_state_of`,
  `tree_state_of`, `property_grid_state_of`, `window_state_of` and `file_selector_state_of`;
- `icon_view(ui, name, items, bounds, options)` keeps its state by name, with `icon_view_state_of(ui, name)`;
- `modal_state_of(ui, name)` gives the `window_state` of a modal or dialog by the name given to `nkx_ui_modal` or
  `nkx_ui_dialog`: where it is while open (to save it, or to move it while open). It opens at its options' position,
  else centered, every time, as file selectors and message boxes do.

The accessors of state kept in a window (lists, trees, property grids, splitters, tab bars, icon views) belong inside
that window, within the same identity scope (§19.4): a debug check catches one called outside any window, which used
to return a fresh state silently (a release build still does). An application that drives another window from a
widget's state (a list's selection enabling a toolbar's Delete) keeps the state itself and passes it
(`nkx_ui_list(ui, "files", my_state, n)`). State kept for the whole program can be asked anywhere: `window_state_of`,
`file_selector_state_of`, `modal_state_of`.

### 21.3 One spelling for the same option (done)

- **Disabled** is `disabled` everywhere: `tool_button_options::grayed`, `menu_item_options::grayed` and the submenus'
  become `disabled` (painters' views keep the look's word, `grayed`).
- **Toggles** take `toggle_options` (`disabled`, `tab_stop`, `identity`, `focus_on_click`: the push button's
  options, in their order, without `is_default`).
- **Combo boxes** (`combo_options`) gain `disabled`, as push buttons have. (Not `identity`: a combo box's name is
  its identity. Not `focus_on_click`: an editable combo box's field is a text field, which a click focuses.)
- **Text fields**: `nkx::ui::edit(ui, name, text, options)` takes the toolkit's `edit_options`: core's text field
  options, flat (`flags`, `filter`, `max_length`, `focus`, `password`), then `disabled` and `tab_stop`, so
  `{.password = true, .disabled = locked}` is written as one list. A core `nkx::edit_options` variable no longer
  passes to `nkx::ui::edit`; a comment on core's struct says the toolkit's copy follows it.

### 21.4 One result for the same thing (done)

- `tool_button` returns `nkx::button_result` (its bounds anchor a drop-down menu under it), as `button` does.
- `property_row` returns `nkx::widget_result` (it tests as changed, as before), as check boxes do; its mouse and
  bounds are the value's cell, not the name's.
- Disabled, by its option or an enclosing scope, a tool button reports no mouse, as the toolkit's controls; `active`
  is a press that began on it, still held (the controls' rule, which they now share).
- `menu_item` stays `bool`: menus are drawn by the popup layer after the frame, so there are no bounds to report.

### 21.5 A blocked window's shortcuts (done)

`shortcut`, `take_key`, `next_key` and `take_char` are first come, first served across the frame, so a main window's
`shortcut(ui, "Ctrl+S")`, built before the dialog over it, fired while the dialog was up. Called while building a
window a modal blocks (`blocked_by_modal`), they take nothing. Called at the frame's top level, outside every window,
they stay global, for application-wide keys. An application popup opened over the modal gets keys; one opened before
it is under it (the mouse still reaches every popup). A keyboard move or size (the system menu's) in progress when a
modal comes up over its window is cancelled, and Escape is the modal's from its first frame.

### 21.6 Painters and names (done)

- **Setting a painter** is the context's: `ui.set_control_painter(p)` and the like. The free `set_*_painter(ui, p)`
  functions, which only forwarded, go.
- **Default implementations**: `menu_painter` and `message_box_painter` had pure virtual methods and unexported
  defaults, so changing one method meant writing them all. Their methods get the default look, as the other painters'
  have.
- **View structs**: `widget_painter::list_row` takes a `list_row_view` (its ten parameters), as `tree_row` and
  `icon_item` take theirs.
- **Names that clash**: the message box's `icon`, `buttons` and `answer` become `message_icon`, `message_buttons` and
  `message_answer` (`window_options::icon` and `buttons` are fields of other types); `nkx_ui_frame`'s scope type
  `frame` becomes `frame_scope` (frames are also window frames: `frame_kind`, `frame_part`).

### 21.7 Opening modals by name (done)

Application popups open by name (`open_popup`, `close_popup`, `is_popup_open`); modals took only the caller's
`bool&`. Modals get the name form too: `open_modal(ui, name)`, `close_modal(ui, name)`, `is_modal_open(ui, name)`, and
`nkx_ui_modal(ui, name, options)` / `nkx_ui_dialog(ui, name, options)` without a `bool&`. A message box stays open
while the application asks it (§11), and a file selector keeps its `bool&` form; both are documented with the others
in one table in the toolkit's README section.

A modal opened by name stays open until it is closed, whether or not it is built (as the `bool&` form, whose flag the
application sees). Closing one that went unbuilt would close modals the application builds only in some states. The
two forms are separate: a name is built one way.

## 22. Building blocks (step 4 of the review's plan)

The playgrounds drop to raw Nuklear, or rebuild a piece by hand, where the wrapper has no building block: a layout
cell (`(void)nk_widget(&b, ctx)`, 9 times), the disabled query (`ctx->current->widgets_disabled`), a text's width (the
font's callback, 5 times), the content area (`nk_window_get_content_region`), a scroll bar or icon view fed the mouse
by hand with the modal and covering rules copied, a press tracked over a drawn region, and a rectangle type of their
own, converted with `.nk()` (39 times) and `static_cast<float>` (122 times). Each piece below is added where it
belongs (core when it needs no toolkit), the toolkit's internals use it, and the playgrounds move to it. In this order:

### 22.1 Cells and placement (done)

- `nkx::cell(ctx)` takes the next cell of the row, as a widget would, and returns `cell_result{bounds, visible,
  disabled}`: no input is read (`nkx::custom_widget` reads it, for a widget of its own). `visible`: not clipped away;
  `disabled`: as `is_disabled` (§22.2).
- `nkx::place(ctx, rect)`: in a layout space (`nkx_space`), the widgets that follow at `rect` (space coordinates),
  until the next `place`. It is `nkx_at` without a scope or its one-widget check, for a helper the caller's space
  places (`look.control(ctx, ...)` placing its own widget); `nkx_at` uses it.
- `nkx::reserve(ctx, height)`: a row `height` tall of one cell, taken: `cell(ctx)` in a row of its own (a window's
  height claimed for drawing, as the Windows 95 folder window opens an empty space for).
- `nkx::remaining_height(ctx)`: the height left in the window or group below the rows so far, in the core; the
  toolkit's `nkx::ui::remaining_height(ui)` goes (a toolkit context converts).
- `nkx::is_disabled(ctx)` (§22.2) comes with them, as `cell` reports it.

The playgrounds' dialogs take their cells, place their controls and claim their height with them. The toolkit's own
widgets keep Nuklear's `nk_widget` where they need its three states (shown, clipped, read-only).

### 22.2 Queries (done)

- `nkx::is_disabled(ctx)`: widgets built now are disabled: inside a disabled scope (`nkx_disabled`). A read-only
  window isn't: Nuklear makes every window under the top one read-only. (Added with §22.1.)
- `nkx::text_width(font, text)`: a text's width in a font (a reference, or a pointer that may be null: 0), in
  `font.hh`; the SDL backend's font has it as `font.width(text)`. The toolkit's internal one and the playgrounds'
  copies of the font's callback go.
- `nkx::content_region(ctx)`: the area the current window (or group, or popup) lays out in, on the screen, as far as
  it shows (a group partly scrolled out of its parent: the part that shows). It was a method of
  `current_window(ctx)`, which nobody found; `nkx_ui_window`'s doc names it.

### 22.3 Input the toolkit applies (done)

The toolkit's widgets read the mouse through its rules: the hit test (§16.1: the window's visible part, no window
above), a modal cancelling a held press (§17.6), a disabled scope. A scroll bar or an icon view the application lays out
itself (its own metrics, a desktop) was fed `(mouse, pressed, down)` and repeated those rules by hand. They get the
toolkit's form:
- `scrollbar_state::update(ui, bounds, options)` and `update(ui, bounds, metrics, options)`: the input part of
  `nkx::ui::scrollbar` (which is it, then the paint). As that widget always did, a read-only window's bar takes no
  press (the icon view and the press area, which activate their window, take one);
- `icon_view_state::update(ui)`: the mouse part of `nkx::ui::icon_view`, with the wheel; and
  `update(ui, window)` for a view updated outside its window (a desktop, before its window is built): there is no
  panel being built, so its rules are the window's name's (`covered`, `blocked_by_modal`), without the visible part
  or a disabled scope. `{.right_press = true}` makes a right press select as a left one, held while the right button
  is (its click on the right button's release); the scroll bars stay the left button's;
- `press_area(ui, state, bounds)`, with a `press_state` the caller keeps: a press on a drawn region, held, and let go
  over it. It returns `nkx::button_result`, as push buttons and tool buttons do (§21.4): `active` while held with the
  mouse over it (drawn down), `clicked` on the release over it, `hovered`, `entered`, `left`. The calculator's keys
  use it. Built every frame while held, or cancelled: a held press seen again after unbuilt frames is let go where the
  mouse is. (A task bar's buttons act on the press, not the release: they keep their own test.)

A modal cancels a held press even when it comes up over the mouse, where the windows under it still see the button
down: released there, a press area clicks nothing, a thumb dragged with `live_thumb` off keeps its position, a dragged
icon reports no move. The win311 dialog's list rows still read the mouse themselves (only their bars moved).

### 22.4 Geometry types (done)

Core takes any rectangle, point or size type (`rect_like`, `vector2_like`, `size_like`) and braces written in place
(`any_rect`, `any_point`, `any_size`), but only where a function takes one: option structs, painter views and results
hold Nuklear's `nk_rect` and `nk_vec2`, so a program with its own types converts at each field.

`nkx::rect`, `nkx::point` and `nkx::size` become the value types, replacing `any_rect`, `any_point` and `any_size`:
- floats, with their fields (`x`, `y`, `w`, `h`; `x`, `y`; `w`, `h`), default constructible, built implicitly from
  braces of any numbers and from any type of the concept, and converting implicitly to Nuklear's;
- what the playgrounds' rectangle type has: `right()`, `bottom()`, `contains(p)`, `inset(d)`, `moved(dx, dy)`,
  `intersection(r)`, `center()`;
- the parameters that took `any_*` take them; the toolkit's option fields, results and painter views hold them.

A program's own types (an integer rectangle for pixel art) then go anywhere without `.nk()` or casts.

They live in `nuklearpp/geometry.hh`. What moved to them: every parameter that took `any_*`; the toolkit's public
methods that took Nuklear's (`icon_view_state::lay_out`, `update`, `item_at`, `on_scrollbar`, `icon_rect`,
`title_rect`, `view`; `scrollbar_state::update` and `view`; `hit_test`); option fields (`modal_options::size` and
`position`, `window_options::min_size`, `max_size`, `maximize_area`, `padding`, `drag_area`, `icon_view_options::cell`,
`title_options::below`, ...), results (`button_result::bounds` and the other results' bounds, `custom_widget_result`),
states (`window_state::bounds`) and painter views. The painters' virtual methods keep Nuklear's types in their
parameters: changing them would break every painter's overrides for no gain (a painter receives a rectangle; it
doesn't build one for the toolkit). The playgrounds lost their 39 `.nk()` calls, their rectangle type's `nk()`, and
the casts that built Nuklear's rectangles and points from integers (122 casts to 72: the rest are arithmetic).

After the review: the getters give them too (`viewport()`, `bounds()`, `content_region()`, `next_widget_bounds`, a
space's `bounds()`, `outer_size`, `window_system_box`, a toolbar's `next`), so a getter and a field mix in a
conditional; `nkx::at` takes braces, as `place` does; `tooltip_options::offset`, `popup_geometry::items`,
`list_row_view::cells`, `lay_out_popup` and `draw_mnemonic_text` hold or take them; `moved` and `inset` take any
numbers, and `inset` past the middle leaves an empty rectangle at the middle. An `nkx::point` is a position, not a
size: it doesn't convert to `nkx::size` (a foreign `{x, y}` type and Nuklear's vec2 still do), which caught the
playgrounds passing points as sizes.

## 23. Core cleanups (step 5 of the review's plan)

The last group of the review's findings: core's conventions applied unevenly, compatibility names the "no deprecated
forms" commit missed, names that read wrong, and the README's gaps. Each subsection is implemented and reviewed on its
own, in this order.

### 23.1 Braces wherever core takes geometry (done)

Core's templates over geometry types (the canvas's drawing methods and its origin, `custom_widget_result::moved_by`,
`nkx::input`'s `hovering` and `was_hovering`, `nkx::clicked`, a space's `to_screen` and `to_local`) can't deduce from
braces: the canvas doc's own `c.fill_rect({15, 15, 210, 210}, ...)` doesn't compile. Their geometry parameters take
`nkx::rect` and `nkx::point` (§22.4), which take braces and any type of the concept; colors stay templates. A space's
conversions keep their rule (a rectangle to a rectangle, a point to a point) with one overload for each, returning
`nkx::rect` and `nkx::point`.

A point parameter took a rectangle too (its top-left corner); `nkx::point` doesn't convert from one, so that no longer
compiles (a polyline's points included). The canvas origin keeps it, as a constructor of its own: coordinates
relative to a cell's or a space's corner.

### 23.2 Compatibility leftovers (done)

`nkx::label_result` (an alias of `display_result`), the `slider_value` and `property_value` concepts (both
`number_value`) and `nkx::result` (an alias nothing uses) go; their uses take the names they alias.

### 23.3 Results: `exited`, not `left` (done)

Every result's "the mouse moved off it this frame" is `left`, which reads as a direction next to `bounds` (and
`frame_part::left`). It becomes `exited`, the pair of `entered`, in all of them (`button_result`, `widget_result`,
`display_result`, `edit_result`, `custom_widget_result`).

### 23.4 Names (done)

- Verb first, as `focus_window`, `set_window_bounds` and `close_popup` are: `menu_close` becomes `close_menu`,
  `edit_unfocus` becomes `unfocus_edit`.
- The menu painter's views and kinds say they are the menu's (their names are generic next to `icon_item_view`, the
  application popups and the window's title): `menu_popup_view`, `menu_item_view`, `menu_title_view`,
  `menu_item_kind`.
- `enum class caption` (the caption's buttons) is named as a field of the same name isn't: `window_layout::caption` is
  the caption bar's rectangle. It becomes `caption_buttons` (`.buttons = caption_buttons::close`).

### 23.5 `[[nodiscard]]` and `(void)` (done)

The rule, stated in the README: a function whose result is its event (a button's click, a menu item's choice, a
message box's answer) is `[[nodiscard]]`; one that writes its result to the caller's state (`edit`, `checkbox`,
`radio`, `combo_box`, `edit_combo`, `property_row`) reports it as well but may be called for its effect alone. The
`(void)` written before the second kind (the README's own snippet among them) goes.

### 23.6 README (done)

What a newcomer misses: which layer to use (core's widgets in any program, the toolkit's where it runs: its
controls take the keyboard's focus, core's don't), the two layers' argument orders (core: options first, its
text last, as it joins any number of text arguments; the toolkit: the name, the state, the values, the options),
`key_escape()`, and the Windows 3.11, Windows 95 and common playgrounds.

The rule of §23.5 made `nkx::ui::icon_view` `[[nodiscard]]` too: its result is events (an activation, a click) the
caller's state doesn't keep. (`list_row` was made so too, wrongly: §24.5.)

### 23.7 Left as they are

Four of the review's findings are matters of taste, left out on purpose:
- `nkx_row(ctx, 30)` is 30 columns of an automatic height (Nuklear's own reading); a height is the second argument
  of every other form, and changing the one-argument form would break the rows that rely on it silently.
- The short names `fill`, `ratio`, `item` and `columns` live in `nkx`, written qualified (`nkx::fill`); they
  collide with `std` only under two using-directives.
- Fonts go as Nuklear's `nk_user_font` (a reference, or a pointer that may be null, as the style holds one); the SDL
  backend's font converts to the reference. A font type of the wrapper's own would be one more conversion.
- Option fields are ordered as their struct reads (the common ones first where it was cheap); designated
  initializers name only what they set, and the build's warning about missing initializers is the project's own
  choice.

## 24. Defects from the second API review

A second review of the wrapper's consistency and ergonomics (core, toolkit, and the examples as users) found these
defects; the consistency changes and the missing building blocks follow in §25 and §26. Each subsection is implemented
and reviewed on its own.

### 24.1 Context menus are their window's (done)

A context menu's identity was its name alone: two windows each with `nkx_ui_context_menu(ui, "row", ...)` opened one
popup with both windows' items, and an identity scope (§19.4) didn't keep them apart. Its identity takes the window
being built and the identity scopes, as a list's or a focus identity does. Nothing asks for a context menu by name
from elsewhere, so nothing else changes.

Menu titles (a bar's, `nkx_ui_menu_at`'s) stay application-wide, as windows', popups' and modals' names are: an
application opens a menu by its title from anywhere (`open_menu` on an icon's click, from the frame's top level), and
the title with its group is the identity. The identity scope's doc and the menu forms' say so; titles of one name in
two windows need a group each (or two names).

### 24.2 A modal that can't be closed ignores Escape (done)

`modal_options::closable` took the close button and Alt+F4 away, but Escape still closed the modal. Escape closes a
modal only when it is closable; a dialog still takes Escape as its cancel button (§11), closable or not. A modal that
isn't closable still swallows Escape (`wants_escape()` is true under it): an application quitting on Escape doesn't
quit under a "Working..." box.

### 24.3 A property grid's number rows take the keyboard (done)

The int, float and double rows were core's number fields, which have no focus: Tab passed over them. They register
with the focus as the other rows do (Tab, a click), show the focus ring, and while focused the arrow keys step the
value (Up and Right by the range's step, Down and Left back), within the range (stepped in a wider type: the end
stops it, it doesn't wrap). While its text is typed (a click into the field), the arrows are the text cursor's; the
focus leaving it then (Tab) commits the typed text, as Nuklear does when another field takes over, instead of leaving
Nuklear's field holding the keys.

### 24.4 A tree node's identity is the caller's (done)

A node built with an identity (`nkx_ui_tree_node(ui, nkx::ui::id{key}, label)`) was stored under a mix of it, which
nothing public computed: an application couldn't tell which node `tree_state::selected` or `activated` was. The node's
identity is now the caller's own value, so `state.activated == key` answers it. (Nodes named by their labels keep
`tree_node_id(parent, label)`.)

### 24.5 `list_row` writes the caller's state (done)

§23.5 made `list_row` `[[nodiscard]]`, but a list row writes its result to the list's state (the selection,
`list_state::activated`): by the README's rule it is the second kind, and the header's own example ignores it. It isn't
`[[nodiscard]]`; the `(void)` before it goes. `icon_view` keeps the attribute: its state keeps no activation.

### 24.6 `dialog_buttons`' mask is `disabled_mask` (done)

`dialog_buttons_options::disabled` was a bit mask under the name every other options struct gives a `bool`:
`{.disabled = busy}` compiled and disabled the first button only. It is `disabled_mask`.

### 24.7 `custom_widget`'s `entered` and `exited` (done)

`custom_widget` tested the mouse against the panel's visible part this frame but not the last one, so a cell partly
scrolled out reported an `exited` without its `entered` (or none). Both frames are tested the same way, as labels do.

### 24.8 Canvas tints of any color type (done)

`canvas::image` and `nine_slice` took their tint as Nuklear's color only; every other canvas color is any color type.
Theirs are too (white by default).

### 24.9 Docs (done)

The doc comments the review found stale or wrong are fixed: a widget's own state goes after its name, not instead of
it; a tab bar's kept tab is reachable (`tab_state_of`); `press_area`'s doc sits on it; the popup example builds;
`widget.hh` says `exited`; `custom_widget_result`'s doc is on it; `theme.hh`'s missing word; `window.hh`'s compatibility
include goes; `message_box`'s parameter is `name` (it shadowed the type `nkx::ui::id`).

## 25. Consistency (step 2 of the second review)

The second review's consistency findings. Each subsection is implemented on its own; the step is reviewed as a whole.

### 25.1 Getters give the geometry types (done)

`nkx::input`'s `mouse_position()`, `mouse_delta()` and `wheel()`, and the canvas's `origin()`, `screen()` and
`screen_point()`, still returned Nuklear's types, which mix badly with `nkx::point` in a conditional (§22.4). They
return `nkx::point` and `nkx::rect`.

### 25.2 Optional geometry takes braces (done)

A `std::optional<nkx::point>` field takes no braces: `{.offset = {0, -15}}` doesn't compile (its converting
constructor is a template). `nkx::optional<T>` is `std::optional<T>` with a constructor from `T` itself, which takes
braces; the optional geometry fields hold it (`tooltip_options::offset`, `window_options::maximize_area`, `padding` and
`drag_area`, `modal_options::position`, `title_options::below`, `menubar_options::bounds`).

### 25.3 Shared option fields in one order (done)

Designated initializers follow the declaration order, so the same initializer compiled for a button and not for a
combo box (`tab_stop` before `disabled`), or for a menu item and not for a tool button (`checked` before `disabled`).
The shared fields come first, in one order, in every struct that has them: `disabled`, `tab_stop`, `identity`,
`focus_on_click`; `disabled` before `checked`.

### 25.4 `context_ref` from Nuklear's context (done)

The README promises raw Nuklear and the wrapper mix freely, but `nkx::button(raw_ctx, "OK")` didn't compile:
`context_ref`'s constructors from `nk_context*` and `nk_context&` were explicit. They are implicit.

### 25.5 One way to give a stroke's thickness (done)

Rectangles took `shape_options{.rounding, .thickness}`, every other stroke a positional `float thickness`. Every stroke
takes its options last: rectangles `shape_options`, the others `stroke_options{.thickness}`.

### 25.6 Results and `[[nodiscard]]` (done)

`list_row_result` tests as its click, as the other results test as their event; `chart_result` has `hovered`. The rule
moves to the README's principles and names its three kinds: a result that is the event (a button's click, a menu
item's choice, an answer) is `[[nodiscard]]`; a widget that writes the caller's state reports the change but may be
called for its effect; a display's (a label's, a chart's, a progress bar's) is information.

### 25.7 One identity type (done)

Controls took their identity as a string (`.identity = "ok"`), menu items and tree nodes as an `nkx::ui::id` (an
integer), which the examples built from strings by hashing them by hand. `nkx::ui::id` is built from either a string or
an integer, and every identity is one: `.identity = "row" + std::to_string(i)` or `.identity = i` alike. An integer
is a key as it is, 0 included (an identity records that it was given); a character or `nullptr` isn't one. The
functions that take an identity before a label (a menu item, a tree node) take an `nkx::ui::id` written as one, so a
label never becomes an identity by a conversion (`menu_item(ui, "Open", "Ctrl+O")` is an error, as it was).

### 25.8 Painters (done)

`control_painter`'s methods are named as the controls are (`checkbox`, `radio`), and get the resolved theme as the
other painters' do (a look of its own still sees `nkx_ui_theme_override`). `widget_painter::icon_view` returns metrics
and is named `icon_metrics` (not `icon_view_metrics`, the struct's own name, which a painter would then have to
qualify). `tab_bar`, `list_header`, `status_bar`, `property_name` and `property_section` take a
view struct, as `list_row` and `tree_row` do.

### 25.9 Names (done)

- `collapse_window(ctx, name, false)` expanded a window and `show_cursor(ctx, false)` hid the cursor: they are
  `set_window_collapsed` and `set_cursor_visible`.
- `is_active` and `activate` are a framed window's: `is_window_active`, `activate_window`.
- The toolkit's `ui.set_theme(...)` sets overrides, as `theme_overrides()` reads them: `set_theme_overrides`, apart
  from core's `nkx::set_theme` (a preset).
- "Has scroll bars" is `scrollbars` everywhere (`window_options::scrollbar`, `tab_page_options::scrollbar`,
  `splitter_options::pane_scrollbars`, `icon_view_options::scrollable`).
- `focus_options::click` is `focus_on_click`, as the controls' options say.
- `popup_scroll` and `set_popup_scroll` go: `current_window(ctx).scroll()` is the popup's inside a popup.

### 25.10 Siblings' gaps (done)

- `checkbox`, `radio` and `selectable` take an alignment shorthand, as `button`, `label` and `menu_item` do.
- `nkx::progress` takes any number type, as sliders do.
- A text menu with an identity apart from its title isn't possible from outside Nuklear: its menus hash the title's
  own text (up to its terminator), so the identity always contains what is shown. Left as it is (a title that counts,
  "Inbox (3)", keeps its count elsewhere).
- `nkx_tree` takes its options right after the context, as every other widget does.
- An argument that isn't text where text is expected (an icon, a scoped enum) fails with one line naming it.
- `text_width(ctx, text)` measures in the current font.
- `open_context_menu(ui, name, at)` opens a context menu from the keyboard (an application's Shift+F10 shortcut on a
  focused list), in the window and the identity scopes that build it; the README's table has the menus' rows.

## 26. Building blocks (step 3 of the second review)

What the examples still wrote by hand. Each subsection is implemented on its own; the step is reviewed as a whole.

### 26.1 Geometry helpers (done)

- `nkx::point` adds and subtracts (`from + nkx::point(60, 0)`), and scales by a number.
- `nkx::rect::around(center, size)`: a rectangle centered on a point (a circle's bounds, a handle).
- `r.to<irect>()` (and a point's, a size's): the value in a program's own type, whole numbers truncated, as the
  playgrounds' three private `pixels()` functions did.

### 26.2 A font reference (done)

`nkx::font_ref` is a font as the wrapper takes one: a reference, a pointer that may be null, or anything that converts to
Nuklear's font (the SDL backend's font). It converts to Nuklear's pointer. The places a program passes a font take it (the canvas's text options, `wrap_text`,
`icon_view_state::lay_out`, a control painter's heights, the menu and icon view metrics a look returns), so
`&font.native()` goes. The painters' views keep Nuklear's pointer (a painter receives the font in effect, it doesn't
pass one in). A `font_ref` refers to a font that lives on: a temporary doesn't compile. A renderer's handle with a
`to_nk_font` may be a temporary, since its renderer keeps the font; a handle that owns its font refuses temporaries
when its library also deletes `to_nk_font(const T&&)` (2026-12-17: neutrino's `font`, unregistered when it goes).

### 26.3 Lists the application draws (done)

- `step_selection(ui, selected, count, page)`: Up, Down, Page Up, Page Down, Home and End move a selection within
  `count` rows; true if it moved. The playgrounds' list box uses it (the toolkit's own list keeps its keys: Shift and
  Ctrl extend a multiple selection there).
- `press_in(ui, area)`: a press (or a double click) in a region the application draws, by the toolkit's rules (the
  hit test, a modal, a disabled scope), and where: the row it falls on is the application's arithmetic.
- `scrollbar_state::wheel(ui, area, lines)`: the wheel over `area` scrolls the bar, by the same rules.

### 26.4 Keys (done)

- `context::key_event(const keys&)`: a key combination pressed and let go (`ui.key_event("Ctrl+S")`), for scripted input
  and tests; the example harness's own parser goes.
- `has_keyboard(ui)`: the window being built has the keyboard (the keys go to it, not to a modal or an application
  popup above it, and no menu is open; its own drop-down list doesn't count, §17.8): the guard the calculator wrote
  by hand. ("Alt" alone stays no shortcut: the keyboard makes it the menu bar's key; the example harness sends it as
  such.)

### 26.5 Smaller blocks (done)

- `icon_item`'s images are values (`nkx::optional<nk_image>`): a caller no longer keeps a parallel vector of images
  for the items to point into.
- `status_bar_height(ui)`: what a status bar takes, for `remaining_height(ui) - status_bar_height(ui)`.
- `group_header_height(ctx)`: a titled group's header, for the rest of its height.
- `escape_mnemonics(text)` and `parse_mnemonics(text)`: a text shown as it is where `&` marks a mnemonic, and a
  label's text without its marks with its marked letter's place (a look drawing GDI's own underline).

## 27. Child windows: an MDI area (step 4 of the second review)

Windows 3.11's Program Manager keeps its group windows inside its client area: a window manager of its own of about
600 lines (frames, hit tests, move and size drags, caption buttons, icons, the maximized child in the menu bar, the
modal and covering rules copied by hand). This is the toolkit's form of it: an MDI area with persistent state, inside
which child windows are framed panels. Implemented in four steps (§27.12).

### 27.1 The area and its state

`nkx_ui_mdi(ui, name, state, options) { ... }` is a scope in a window's body (a toolkit window's, or a core one's): the
area is the rest of the window (or `options.height`), drawn with the workspace's color. `mdi_state` is the caller's
(or kept by name, with `mdi_state_of`), and holds, for each child, by a stable identity (`nkx::ui::id`):

- its `window_state` (the same as a top-level window's): bounds *relative to the area*, show state, the restored
  bounds while maximized or minimized, and an icon position;
- the sibling order (back to front), the active child, and the maximized one, if any.

Children are built in the area's scope, back to front, from the order the state gives:

```cpp
nkx_ui_mdi(ui, "groups", m_mdi) {
    for (const nkx::ui::id child : m_mdi.order()) {               // stable while the area is built (§27.2)
        nkx_ui_child(ui, child, {.title = name_of(child), .sizable = true}) { ...the group's icons... }
    }
}
```

A child's client area is a Nuklear group at its client rectangle (Nuklear keeps its scroll position); the frame is
painted on the parent window around it. `options.padding` sets the group padding for the child's body (nested
groups in it see the same). `mdi_options::background` fills the area (the workspace color).

`window_options` serves the children as it serves windows (title, caption buttons, system box, sizable, minimum and
maximum size, the move mode); a field that has no meaning inside an area (`maximize_area`, `on_top`) is asserted
unset. The window painter draws a child's frame (a `frame_kind::child`, its own metrics), so a look draws both.

### 27.2 Timing

The order doesn't change while the area is built. What changes it (a press activating a child, a close, a new child,
a command) is recorded and applied when the area ends, so it shows from the next frame, in this order: the children
not built this frame leave it; a press activates the child the user saw under it; the children first built come on
top, the last one active; then the commands, as given. Outside the area's scope a command applies at once (an
application opening its children before the first frame). Each step is settled before the next (the active child a
shown one, one maximized child, the active one): two `maximize` calls leave the second maximized, two `next()` go two
children on. A child first built this frame is appended at the top; it is drawn this frame but takes no input and
covers no sibling until the next, as a new top-level window has had no input yet. Covering uses the siblings'
rectangles as last laid out, as the window tracker does for windows.

### 27.3 Input isolation

Nuklear gives every panel the input in its bounds: two overlapping children would both see a click. While a child's
frame and body are built, the area hides the mouse from it (as the popup layer hides it from windows under a modal:
position away, buttons up, no wheel) where a sibling above it covers the mouse; it gives it back after the child.
That covers raw Nuklear widgets in a child's body as well as the toolkit's, whose hit test also asks the area.

A press in a child (its frame or its body) captures the mouse for that child until the button is let go: while held,
the other children see no mouse at all, and the captured child sees it anywhere (a slider dragged out of its child, a
frame dragged beyond the area), as the window tracker's capture does for windows (§17.5).

### 27.4 A child's identity

`root_window()` gives a group, and so a child's panel, its top-level window's identity, which is right for Nuklear (a
window's lookup, its order) but not for the keyboard. A *logical window* is added beside it: the innermost child being
built, else the top-level window. The keyboard's focus and its memory, the Tab order, `has_keyboard`, shortcuts,
mnemonics, the ownership of an application popup opened from a child, and the capture key on it. Every place that
asks `root_window()` for one of those asks the logical window instead (one helper, so they can't disagree).

### 27.5 Activation and the keyboard

Top-level activation (the window tracker's) and the active child (the area's) are separate: the parent window is
active when any of its children is pressed, and its active child is the one pressed. The keyboard goes to the active
child of the active window; each child remembers its focus, Tab cycles within it, and closing a menu or a dialog
gives it back, as a top-level window's is given back today.

Keys, by the MDI convention: Ctrl+F6 the next child (Shift+Ctrl+F6 the previous), Ctrl+F4 closes the active one (when
closable), Alt+- opens its system menu. Ctrl+Tab does Ctrl+F6's work only with `mdi_options::ctrl_tab`: a tab bar
already takes Ctrl+Tab in its window (§8).

How (step 3): the window tracker keeps, per Nuklear window, its active child (the area reports it when it ends) and
finds the child at a point (last frame's child records, a maximized child's controls in the bar and an icon
included). The keyboard's scope is its top-level window as before, then that window's active child: focus, Tab,
mnemonics and `has_keyboard` ask the logical window; whether a window is alive, shown or held asks its native one. A
press on a child makes it the keyboard's at once (navigate runs before the area, which applies the activation when it
ends); the focus left in the child that was active is parked, and the new one gets its own back. `set_focus` on a
widget of an inactive child activates the child. The parent's own controls outside the area (a toolbar) don't get
the keyboard while it has an active child, as an MDI frame's don't: a click doesn't focus them, `set_focus` only makes
them what the window returns to. (Narrowed by §31.5: a press on one of them gives the window the keyboard.) With two areas in one window, the keyboard's child is the last one used (pressed, or
whose active child changed). An application's own system menu for a child (`own_system_menu`) is declared in a
`child_scope(ui, state, id)`, so that it is the child's (reached on it, opened by Alt+-), and its Move/Size call
`begin_keyboard_move(ui, state, id, size)`. Menu titles and context-menu triggers record the
logical window too: one declared in a child is reached only where that child is the one at the point, Alt+- opens the
active child's system menu, Alt+Space and Alt still the frame's. A child's `window_state::activated` is set when it
becomes active (when the area ends). The frame engine takes its close key and label (Alt+F4 for a window, Ctrl+F4 for
a child).

### 27.6 Maximize and minimize

- **Maximized:** the child fills the area, without a frame. Its system box and restore button go into the parent's
  menu bar: `mdi_options::menu_bar` says where the bar is (and `bar_group` its titles' group, which the child's system
  menu title joins), the window painter lays them out and draws them there (`window_view::bar`: a maximized child's
  view has no frame, its caption buttons and system box in the bar), and the frame engine runs them as it runs any
  caption button. `mdi_menubar(state, options)` gives the application's menubar options the indent the system box
  takes; the parent's title composes as `mdi_title(state, "Program Manager")` ("Program Manager - [Accessories]").
  Both are helpers the application calls, so its presentation stays its own.
- **Activating another child while one is maximized maximizes it** and restores the other (Windows MDI transfers
  maximization); closing the maximized child does the same for the next.
- **Minimized:** with `on_minimize::icon` (a child's; a top-level window treats it as `report`), the child becomes an
  icon at the area's bottom: `window_state::icon_at` (relative to the area) is its place, the first free slot when
  it has none. The window painter lays it out and draws it from a view with `iconic` set (`bounds` at `icon_at`, the
  icon's size): `system_box` is the icon (what the mouse takes), `title` its title. `window_painter::icons()`
  gives the slot cell and the icon's size. A press on the icon drags it; let go without moving, it opens the system
  menu; a double click restores it. With the default `collapse`, a child shrinks to its caption as a window does.
- **Restoring** gives the child its restored bounds back, from either state.

### 27.7 Commands

On `mdi_state`: `activate(id)`, `close(id)`, `next()` / `previous()`, `cascade()`, `tile(tile_mode)`,
`arrange_icons()`. They act on the area as last laid out and are applied when the area next ends (§27.2); outside its
scope those that need no layout apply at once, the layout ones wait for the area (it has its size then).

- `next()`: the active child goes to the back, the one under it becomes active (MDI's Ctrl+F6); `previous()` brings
  the bottom one up. Maximization moves along.
- `cascade()`: the shown children (not icons), back to front, from the area's top left, each a caption's height (the
  painter's top inset of a child frame) further, three quarters of the area's size; maximized ones are restored.
- `tile(tile_mode::grid)`: a grid of ceil(sqrt(n)) columns, the active child first; `horizontal` / `vertical`: rows
  or columns. `arrange_icons()`: every icon to its slot, from the bottom left.

### 27.8 The frame code, shared

`begin_window_frame()` assumes a top-level window (`nk_begin`), and the frame's style is saved once, for one frame at
a time (`window_tracker::save_frame_style`). The frame's layout, painting and interaction (hit test, caption
buttons, move and size drags, outline, the system box) move into one frame engine; two adapters drive it: the
top-level one (`nk_begin`/`nk_end`, the style saved and restored) and the child one (a panel in the area, placed at its
bounds, which changes no window style). Nothing is copied between them.

### 27.9 Walkthroughs

- **Overlapping text inputs.** Children A (below) and B (above) each have a text field at one screen point; the user
  clicks there. A is built with the mouse hidden (B covers it): its field sees no press. B's does: B becomes the active
  child (already on top), its field takes the toolkit's focus, keyed by B's logical window. Nuklear has one active text
  field per window and A and B share one: B's taking it ends A's, which the toolkit already handles for two fields of
  one window (`unfocus_edit`). Typing goes to B. Activating A again (Ctrl+F6) gives A's remembered focus back to its
  field.
- **Closing the active child.** Its close button, Close, or Ctrl+F4 sets its `closed`; the application stops building
  it. When the area ends it leaves the order, and the next child down becomes active (maximized, if it was), with its
  remembered focus. Its window state stays in `mdi_state` (opened again, it is where it was) until `forget(id)`. A popup
  it owned closes with it.
- **Dragging beyond the host.** A move or size drag began on a child's frame captures the mouse (§27.3): it goes on
  with the mouse outside the area, and outside the parent window (whose capture holds the mouse for it, §17.5). The
  outline is clipped to the area; on release the bounds keep the caption reachable inside the area (`keep_visible`).
- **A modal during a drag.** As for a top-level window (§17.6, §22.3): the parent window is blocked, so the drag is
  cancelled on the next frame: an outline isn't applied, a live move goes back to where it started, a held caption
  button isn't pressed, the child capture ends and the area's mouse hiding with it. (The frame engine does this for
  both adapters: a top-level frame's mouse drag kept going under a modal before step 2.)

### 27.10 What Program Manager keeps

Its group windows' contents (the icon views, built in `nkx_ui_child`), its menus (the bar is declared with
`mdi_menubar`), its title (`mdi_title`), its commands (Cascade, Tile, Arrange Icons call the state's), its .INI
placement (read into and written from `mdi_state`). The mouse handling of `program_manager.cc` and `wm::drag` go;
`wm/frame.*` stays as the window look's geometry and painting, `wm/window.hh` as the .INI's placement.

### 27.11 Not in this version

Scrolling the area when children extend past it (Windows' MDI client scroll bars): children are kept with their
captions reachable instead. Children of children. Moving a child between areas.

### 27.12 Order of work

1. The logical window (§27.4) and the frame engine with its top-level adapter (§27.8), behaviour unchanged. (Done:
   `frame_run` in `window_frame.hh` holds a frame's layout, caption buttons, drags, keyboard
   moves, cursor, Alt+F4 and system menu, parameterized by its key, its space, what covers it, whether a modal blocks
   it and whether it is active; `begin_window_frame` is the top-level adapter. `logical_window()` is the keyboard's
   window, `building().child_window` when a child is being built: focus, Tab, `has_keyboard`, a context menu's
   identity ask it.)
2. The area, its state, children as panels with the child adapter, the order and timing, input isolation and capture.
   (Done: `mdi.hh`: `mdi_state` (order, active, window states, open/close/activate), `nkx_ui_mdi`, `nkx_ui_child`.
   The frame engine takes a `frame_space` (the area in the state's coordinates, its origin on the screen, the owner
   whose frames it snaps to, the outline's clip); drags are kept in the state's coordinates; a move keeps the size (a
   collapsed frame's bounds were its caption's); a modal cancels a mouse drag. The window tracker's records carry
   their owner and a child's parent; `find` sees top-level windows only (a child's key is never the active window),
   `native_of` maps a child's key to its parent. Each child is an identity scope, so two children's kept states and
   toolkit names are two. The area hides the mouse from a child a sibling above covers, from all but the captured
   one while a press it got is held (one in the window outside the area captures for none), and from a child not
   laid out last frame; it narrows the window's clip to itself and keeps its content width. The keyboard's scope is
   still the top-level window: step 3.)
3. Activation, the keyboard and its keys; maximize, minimize, icons, the menu bar and title helpers; the commands.
   Known limits: Nuklear's trees and groups in children, raw or the core wrapper's (`nkx_tree`, a named
   `nkx_group`), keep their state in the window's table, by their source line or their name, so two children's are
   one unless made the child's with `raw_seed(ui)` (nk_tree_push_id's seed, `nkx_tree`'s `.id`) and `raw_name(ui,
   name)` (a group's name: §28.20); `mdi_menubar` and `mdi_title` are called before the area, so on
   the frame a child is maximized or restored they show the frame before's layout (one frame); a child numbers at
   most 4096 raw fields and properties, and Nuklear's collector doesn't see a raw field removed inside a child;
   tile's grid leaves a hole (3 children: 2 x 2), as Program Manager's does. A hidden child the application still
   builds keeps what the keyboard remembers of it (the area tells the tracker of it, hidden: nothing at a point,
   nothing snaps to it, its drag ends, the keyboard is the window's while it is the active one); shown and active
   again, its widget gets the focus back once it is there (one that comes back disabled doesn't, when enabled
   later). The default child system menu has Nex&t (Ctrl+F6), as USER's, disabled with one child shown.
   `raw_seed`/`raw_name` give the child being built's (in `child_scope` too); a loop of trees on one line passes a
   seed per iteration (`raw_seed(ui, i)`). The state's `minimize`, `maximize`, `restore` keep the rules (one
   maximized child, the active one; an icon stays active).
   (Done, as §27.5-27.7 describe. Also: Nuklear numbers a window's text fields and properties in build order and
   keeps the active one by its number, so each child numbers its own from a base derived from its key (restored
   after it): its siblings' order changing doesn't move a field's focus to another child; when another child becomes
   active, a raw Nuklear field left active in the one before (by its number) ends. The numbering bases are given by the
   window tracker, one 4096-number range per child within its Nuklear window, so no two children (of one area or of
   two) share numbers. An activation made between frames (a command called outside the area) moves the keyboard at
   the frame's start, before Tab, mnemonics and typing are dispatched, whichever area of the window had it: each
   built `mdi_state` is linked to the toolkit (a link the state drops when it is destroyed, moved or copied). A child's
   `activated` is set when
   the area ends and cleared when it next begins; `icon_clicked` is the frame engine's event for an icon's click.)
4. Program Manager moves to it.
   (Done: its groups are children of an area at its client area (`mdi_options::bounds`: the window lays out its own
   frame, the area goes under its menu bar), framed by `wm::window_look` (a child's small system box; a maximized
   group's box and restore button in the menu bar; a group's icon and its wrapped title); its USER menus are declared
   in each group's `child_scope`; its commands are the state's; its placements are synced with the state after each
   frame (the .INI's). Its own drag, hit-test and cursor code is gone. The 37 pixel scenes are identical; scenes made
   for the migration (maximize, restore from the bar, cascade, tile, arrange, icons clicked, dragged and restored,
   a group's border sized, the Window menu) match the build before it, but for Ctrl+F6, which Program Manager didn't
   have. Rules the migration brought into the toolkit: a press the frame takes (caption, buttons, borders, the box)
   isn't its body's until it ends, for windows and children alike (a double click that maximizes would otherwise
   reach what the body has under the mouse); a press a child's own menu title takes (its system box) activates the
   child; a modal over the window that was active leaves its active child's caption active, the window's own showing
   the modal's activation (Windows makes the child inactive with its frame; the playground's pixels keep it active);
   a left press during a keyboard move or size ends it and is eaten (no body, frame or activation sees it). A frame
   with `drag_area` takes the presses in it: content drawn there gets none.)

Each is reviewed on its own; the playgrounds' pixel scenes stay identical through 1-3 and are the judge of 4.

## 28. Defects from the third API review

A third review of the wrapper's consistency and ergonomics (core, toolkit, windows and the MDI area, and the
playgrounds as users) found these defects; the consistency changes and the missing building blocks follow in §29 and
§30. Each subsection is implemented on its own; the step is reviewed as a whole.

### 28.1 Activating a hidden window

`activate_window` focused the window in Nuklear even when it was hidden: Nuklear then made the hidden window its
active one, and `nk_clear` cut its window list there at the frame's end (the win95 playground waited a frame, "once it
is shown again"). Now a hidden window's activation is recorded by the window tracker and applied when the window is
next built shown: it becomes the active one and comes to the front then.

### 28.2 A window's `activated`

It was set on a press and when a window was created only, not on `activate_window` nor when the tracker fell back to
the topmost window after the active one went. The tracker now remembers the window it last reported active; a window
whose frame finds itself the active one and not yet reported sets `activated`, whatever made it so.

### 28.3 Moving by the keyboard what can't move

`begin_keyboard_move` checked neither `movable` nor the show state: on a maximized window the move wrote the
maximized position into the restored bounds, and a window that doesn't move moved. The tracker's record keeps both;
the call does nothing where the system menu's Move (Size) is grayed: not movable (not sizable), not normal. The MDI
overload checks `movable` too.

### 28.4 Closing, opening and activating a child

`mdi_state::close(id)` was undone the next frame when the application still built the child (it came back as a new
child, on top and active). A closed child stays closed: `nkx_ui_child` builds nothing for it (and it doesn't come
back) until `open(id)`. `forget(id)` drops its state as before: built again, it is a new child. `open(id)` of a hidden
child shows it (an application opening a document child expects to see it); `restore(id)` does from minimized and
hidden alike, and says so.

### 28.5 Core: an empty text

`text_editor::clear()`, `set_text("")`, `paste("")` and a `text_editor` made from no text passed a null pointer to
Nuklear, which asserts on it. An empty text is a valid pointer to no characters (paste of nothing does nothing).

### 28.6 Core: fonts that dangle

`set_font` and `font_scope` took any `nk_user_font` reference, a temporary too, which Nuklear then kept a pointer to.
They take `font_ref` (§26.2), which refuses temporaries and null; `text_width(font_ref, text)` replaces its two
overloads; the SDL backend's `default_font()` returns a `font_ref` and its `set_font` member goes (core's does that).

### 28.7 Core: a fractional row height

`nkx_row(ctx, 25.5)` and `nkx_row(ctx, h)` with a float `h` became 25 columns (an integer is a column count, §23.7):
`row` and `grid` refuse floating-point arguments where a count goes, so a height must be said as one.

### 28.8 Core: scrolling a list view to a row

`scroll_list_view_to(ctx, name, index, options)` scrolled to `index * spacing` when given options without the row
height. It takes the row height itself, and checks it as `list_view` does.

### 28.9 Core: the SDL backend's event coordinates

The backend divided the mouse by its scale but didn't convert to the renderer's logical presentation; the examples'
harness did that by hand, so a program following the header's loop got wrong positions. `handle_sdl_event` converts
(it has the renderer); `render()` is `[[nodiscard]]` (it returns an `expected`).

### 28.10 Shortcuts and a focused text field

`shortcut`, `take_key`, `take_char` and `next_key` returned keys a focused text field also edits: `shortcut(ui,
"Del")` deleted a character and the selected item. While a control that takes text has the keyboard's focus in the
window that has it, they don't return the keys a field edits: characters without Ctrl or Alt, Backspace, Del, the
arrows, Home and End.

### 28.11 Tab bar mnemonics

A tab's `&` letter was underlined but did nothing. Alt+letter (a plain letter in a modal, as for other controls)
selects that tab and focuses the bar.

### 28.12 The default dialog button

`dialog_buttons` pressed the default button on Enter but never drew it as the default. It is drawn so.

### 28.13 A tree node keyed 0

`tree_state::selected` and `activated` used 0 for "none", though a node's key may be 0 (§25.7). They are
`nkx::ui::id`s (empty: none), and the tree's node identity is an `id` (`tree_node_id(parent, label)`, an empty
parent for a node at the top; `node_id()`; `expand`/`is_expanded` take one). Code that compared them with 0 for
"none" still compiles (an integer is a key) and now asks for the node keyed 0: it says `.empty()`.

### 28.14 Focusing a control by its identity

`focus_id` took only a name, so a control given an integer `.identity` (a row's key) couldn't be focused from code;
`focusable` and `set_focus` took a raw number, so an unscoped one compiled. They take an `id` and scope it:
`set_focus(ui, "files")`, `set_focus(ui, row)`. A control's default identity is its label as written, mnemonic marks
included ("&OK"), and the docs say so.

### 28.15 The Windows 95 look and child windows

Its window look ignored `window_view::iconic` and `bar`: a child minimized to an icon got a whole frame squeezed into
the icon, a maximized child drew its buttons in its own frame while the hit test looked for them in the menu bar. It
lays out and draws both, as Windows 95 does: minimized, a 160 x 24 bar along the area's bottom (`icons()` gives its
size) with the child's icon, its title, and restore, maximize and close buttons; maximized, the icon at the menu
bar's left, minimize, restore and close at its right.

An icon's caption buttons needed the toolkit too. A press on an icon was taken as a press on its box wherever it
fell, and the area took the mouse only over the box: it takes it over the icon's bounds and box, and a press on a
button is a button's. The minimize button of a child minimized to an icon restores it, as the bar's first button
does (the system menu's Minimize stays disabled there).

### 28.16 Docs and small signatures

- canvas.hh's line example passed the thickness positionally (§25.5): `{.thickness = 2}`.
- `texture::sub_image` and `sub_nine_slice` were templates that refused braces (§22.4): they take `nkx::rect`; the
  texture gains `size()`.
- §7.2 promised `nkx_ui_window_menu(ui)` and `active_window(ui)`, which don't exist (`active_window` comes in §30);
  "not in the toolkit: MDI" is out of date; `window_options::close_keys` said it chose the keys (it is a bool);
  `window_state` said its events are this frame's, which a child's `activated` isn't (set when its area ends).

### 28.17 Kept states' members for shared-library users

`tree_state::expand()`, `list_state::select_only()` and `list_state::selected()` were defined in the library but their
types weren't exported: a program linking the shared toolkit couldn't call them. The kept-state types whose members
are defined out of line are exported.

### 28.18 A child minimized from code

With `on_minimize::hide`, `mdi_state::minimize(id)` left the child minimized and invisible, but the state counted it
shown: Ctrl+F6 cycled to it and took the keyboard from the visible child. The state learns each child's minimize
policy when it is built, and counts a child minimized to `hide` or `report` as not shown, as the minimize button
leaves it; commands and caption actions have one definition of shown. `open` shows such a child again, as it does a
hidden one; one minimized to an icon or a caption stays shown and active, as before.

### 28.19 `child_scope` is the child's whole scope

It made declarations the child's logical window's but didn't push the child's identity scope, so
`tab_state_of(ui, "tabs")` and `set_focus(ui, "search")` named other things in it than in the child's body. It pushes
that scope too. The scope is whole, not nested in the scopes open where it is pushed (`context::push_whole_id_scope`):
it is made from the area's identity, which has its window and the scopes the area was built in, so the body and a
`child_scope` anywhere in the window agree.

### 28.20 Core trees and groups in children

`nkx_tree` and a named `nkx_group` keep their state in the shared Nuklear window as raw ones do (§27.12): one helper
drawn in two children opens in both. `raw_seed` and `raw_name` are documented for them too (`{.id =
nkx::ui::raw_seed(ui)}`, a group named `nkx::ui::raw_name(ui, "list")`), in mdi.hh and §27.

### 28.21 A child named by a string is titled by it

`window_options::title` defaults to a window's name; a child's identity is an `id`, so `nkx_ui_child(ui, "Document")`
had no title. A child given a name (a string) is titled by it unless `title` says otherwise.

### 28.22 From the review of §28

- **A control taking text reads its own keys.** The text-field rule (28.10) held Program Manager's shortcut-key
  field's Backspace back from the field itself: a focusable with `.takes_text` read its keys with `take_key`. The
  toolkit's own way past the rule is public: `take_own_key` and `take_own_char` are a focused control's own reads.
- **The rule's keys.** The backend's Ctrl+letter text shortcuts are a field's too (select all, the clipboard, undo
  and redo, line start and end: `shortcut(ui, "Ctrl+X")` cut twice, Ctrl+B moved the caret and fired the
  application's shortcut), with Shift too (Ctrl+Shift+B selects to the line's start); one table,
  `nkx::text_shortcut`, serves the backend and the rule. Space typed in a field is the field's. Keys with Alt aren't,
  and the backend gives a field none with Alt either (`nkx::text_edit_mods`: Alt+Left had moved the caret and fired
  the application's Alt+Left; AltGr, Ctrl+Alt, is no editing shortcut). A disabled field edits nothing and holds
  nothing back. A multiline field's Enter, Tab and Page keys and core edits stay outside the rule (documented).
- **A tree's top isn't parent 0.** With key 0 a node (28.13), `tree_node_id({}, "a")` equalled
  `tree_node_id(id{0}, "a")`: a top-level node from a tag. `tree_node_id`, `expand` and `is_expanded` refuse a string
  (a label converted to a name's identity matched no label-built node); a name as an identity is `id{"name"}`.
- **A child first built keeps its show state.** Its implicit opening shows nothing: a layout restored with a hidden
  child keeps it hidden until `open()`.
- **Icons only take icon slots.** Arrange Icons and the first free slot count children minimized to an icon, not
  those minimized out of sight (28.18).
- **A widget focused in a child_scope activates its child**, as one in its body does (§27.5): the scope tells the
  keyboard its state and child (`child_scope` takes the state mutable).
- **A newer activation supersedes a waiting one.** `activate_window` on a hidden window waits until it is shown
  (28.1); activating another window meanwhile drops that wait, so the latest request wins.
- **A withheld key sends nothing.** The backend withheld a press (Alt held; a letter without Ctrl) by sending it as
  released, and its release as released again: Nuklear counts every call, and two in one frame read as a press
  (Alt+Backspace erased a character; a quick "a" was Ctrl+A). It keeps which keys it pressed: a withheld press sends
  nothing, a release goes only to a key held (Left and Right let go of the word move too, if Ctrl changed).
- **The README** told callers to convert SDL's coordinates before handing events over, which the backend now does
  (28.9): converted twice, x = 100 at 2x became 25. Events go in as SDL gives them.

(Also from this review, for §29: `tile_mode::horizontal`/`vertical` mean the opposite of `split::horizontal`: they
become `rows`/`columns`; `mdi_options::height` takes 0 as the rest of the window, as the containers do.)

## 29. Consistency from the third API review

The third review's consistency findings (§28 has its defects). They rename and reshape public API outright, with no
aliases left behind; callers in the examples, tests and docs move with each change, and pixels don't. Implemented in
the order 29.2, 29.1, 29.3, 29.7, 29.4, 29.5, 29.6, 29.8 (the identity change touches the most call sites, so it goes
first), each built and tested on its own; the step is reviewed as a whole.

### 29.1 One meaning per name

The same names meant different things in core and the toolkit, and inside `namespace nkx::ui` (where looks and
painters are written) the unqualified name switched meaning:

| Was | Becomes | Why |
|---|---|---|
| core `nkx::theme` (the demo's presets) | `nkx::theme_preset` | the toolkit's `theme` is the overrides struct |
| core `nkx::key` (Nuklear's keys) | `nkx::input_key` | the toolkit's `key` is its own key list |
| core `nkx::tree_state`, `nkx_tree_state` (a section bound to a bool) | `nkx::bool_tree`, `nkx_bool_tree` | the toolkit's `tree_state` is a tree view's kept state |
| toolkit `window_view`, `window_layout` (the frame painter's) | `frame_view`, `frame_layout` | core's `window_view` queries the window being built |
| `icon_metrics`, `window_painter::icons()` (an MDI area's icon slots) | `icon_slot_metrics`, `window_painter::icon_slots()` | `widget_painter::icon_metrics()` is the icon view's |
| `frame_view::bar` (a maximized child's menu bar) | `frame_view::menu_bar` | a bar is `nkx_ui_bar` |
| `mdi_options::bar_group` | `mdi_options::menu_group` | as above; `menubar_options::group` is the same thing |
| `frame_view::system_open` | `frame_view::system_menu_open` | `window_options::system_menu_open` is the same flag |

Options structs that share a name across the layers (`button_options`, `edit_options`, `label_options`,
`tree_options`, ...) are each layer's options for its own widget and keep their names. Alignment is one type:
`flags<nkx::align>`; the toolkit's `text_align`, which also took raw `NK_TEXT_*`, goes.

### 29.2 One identity type

Core had `menu_id` (a string) and `tree_id` (an integer); the toolkit had `nkx::id` (either, §25.7) but took only
strings for most names, so the examples built identity strings (`m_name + ".edit." + std::to_string(ctl.id)`).

- **`nkx::id` moves to core** (`nuklearpp/id.hh`) and replaces `menu_id` and `tree_id`: `nkx_tree(ctx, {.id = i},
  ...)`, `nkx_menu(ctx, {120, 200}, nkx::id{"tools"}, nkx::symbol::plus)`. Nuklear's menus are identified by a
  string; an id (a name's too: it keeps only its hash) passes as `"##"` and its hex digits. The toolkit uses `nkx::id`; `nkx::id`
  goes.
- **Widget names take an `id`:** `edit`, `combo_box`, `edit_combo`, `tab_bar`, `tab_page`, `list`, `tree_view`,
  `property_grid`, `splitter`, `icon_view`, `nkx_ui_mdi`, `context_menu` and `open_context_menu`, their
  `*_state_of`, and `ui.keep`/`ui.forget`, as `ui.state<T>(id)` already does: a dialog's controls are `edit(ui,
  ctl.id, text)`. A name written as a string is the same identity as before (a named id's value is the name's hash).
  A property grid's fields are named from its id's hex digits, not its name (`"##<hex>/Section/Row"`): the composed
  name was never documented, and nothing focused it.
  Names that are application-wide and shown or given to Nuklear stay strings: windows', popups', modals' (the file
  selector's too) and menus'.
- **An item's identity is an option**, as a control's is (`.identity`, after the flags): `menu_item_options::identity`,
  `submenu_options::identity` (29.8's options, made here) and `tree_node_options::identity` (empty: the label). The leading-identity overloads of
  `menu_item` and `nkx_ui_tree_node` go; a designated field can't turn a label into an identity by accident (§25.7's
  worry), and an optional identity needs no ternary between two calls. A submenu whose label changes ("Recent (3)")
  keeps its identity.

### 29.3 One key API

`shortcut(ui, keys)` and `take_key(ui, key, mods, ch)` did the same thing. One `take_key(context&, const keys&)`
stays; `keys` gets a public `constexpr keys(key k, modifiers mods = {}, char32_t ch = 0)`, so `take_key(ui,
"Ctrl+S")`, `take_key(ui, key::enter)` and `take_key(ui, {key::tab, {.ctrl = true}})` are the forms. `take_own_key`
takes `keys` the same way. `key_press::matches(const keys&)` compares a press from `next_key` with a parsed shortcut.

### 29.4 Uniform values

- **Images** are `nkx::optional<nk_image>` in every options struct (`list_row_options::icon`,
  `tree_node_options::icon`, `menu_item_options::icon`, `tool_button`'s, `window_options::icon`), as `icon_item`'s are
  (§26.5): `{.icon = icon}`, never a pointer to a local. Painter views keep pointers.
- **"Which item" results** are `std::optional<int>`: `icon_view_events::{pressed, clicked, activated}`,
  `list_state::activated`, `dialog_buttons`. The caller-state `tab_bar` returns `nkx::widget_result`, as `combo_box`
  does: changed, the bar's bounds and the mouse on it; the kept-state form returns the current tab. (The bar's
  rectangle had the panel's top, not its row's, from Nuklear's space bounds: a bar below the first row was drawn
  and focused there by a wrong rectangle; it is the tabs' row now.)
- **Scroll offsets** are `nkx::point`: core `window_view::scroll`/`set_scroll`, `popup::scroll`/`set_scroll`,
  `group_scroll`/`set_group_scroll`, `icon_view_state::scroll`. Only a scrolled group's caller-owned `nk_scroll&`
  stays Nuklear's.
- **Style overrides take geometry and braces:** a float field takes any coordinate, an `nk_vec2` field `nkx::point` or
  `nkx::size` (`{0, 0}` too), an `nk_rect` field `nkx::rect`; a number into a color is still refused.
- **Input names pair up:** `input_view`'s mouse queries are `mouse_down`, `mouse_pressed`, `mouse_released` (as
  `mouse_position`), the keys' `key_down`, `key_pressed`, `key_released`.
- **A popup's size comes first,** by core's rule (options and geometry first, text last): `nkx_menu(ctx, {120, 200},
  "File")`, `nkx_context_menu(ctx, {100, 80}, trigger)`, as `dropdown` already is.
- **The examples use the geometry types** (§22.4, §23.1, §25.2, §26.1 weren't carried through): `nkx::point` and
  `nkx::rect` for `nk_vec2`/`nk_rect` in the gallery, `r.to<irect>()` for `irect::of(r)` in the playgrounds,
  `nkx::item(...)` for `nk_style_item_color`; the header docs' `nk_rect(...)` examples become braces.

### 29.5 Window events and options

- **Show-state events say what happened.** `minimize_pressed` and `maximize_pressed` were also set by the system
  menu, a caption double click and keys, `maximize_pressed` meant restore too, and restores from an icon or a caption
  set none. They become `minimize_requested` (the application's cue under `report` or `hide`) and `show_changed`
  (the toolkit changed `show`, for any reason). A window's is set by its frame; an MDI child's when its area ends, as
  its `activated` is, so the area's rules (maximization moving to the child activated) and commands count too.
- **No boolean trap:** `begin_keyboard_move(ui, name)` and `begin_keyboard_size(ui, name)`, and the same pair for a
  child (`ui, state, child`).
- **An MDI area's coordinates are known.** `mdi_state::bounds()` is the area on the screen as last laid out (a child's
  `bounds` and `icon_at` are relative to it, `system_box` is on the screen); `window_options::drag_area`'s doc says
  "relative to the window's top-left".
- **`mdi_state::window(id)` doesn't make children** (moved to §30, with `insert`): it would assert the child is known,
  but setting a child's state before it is built (a saved layout: Program Manager's `sync_in`, and the tests' bounds
  set before `open`) has no other way until `insert` exists.
- **`mdi_options`:** `height` and `bounds` are exclusive (asserted; `bounds` won silently); `height` 0 is the rest of
  the window, as the containers' is; `tile_mode::horizontal`/`vertical` become `rows`/`columns` (they meant the
  opposite of `split::horizontal`).
- **`modal_options::client_size`:** a dialog sized by its client, the painter's frame added (`outer_size`).
  `closable` stays (a dialog has no other caption buttons). The playgrounds keep their own frame sizes:
  wincommon's dialogs place themselves (centered on their screen, or at the template's position from the owner)
  before they open, without a toolkit context, and the calculator is a window sized when it is made.

### 29.6 Painters

- **A frame painter's modes are its own virtuals.** One `lay_out` and one `frame` took four modes, and every look had
  to branch on `iconic`, `menu_bar`, `collapsed` and `maximized` or break silently (28.15). An icon and a maximized
  child's menu-bar controls get theirs, with the default look: `lay_out_icon`/`icon` and
  `lay_out_bar_controls`/`bar_controls`. `lay_out` and `frame` see framed states only (normal, maximized,
  collapsed).
- **View arguments have one shape:** `control_view` gains `align` and `wrap` (no `label_options` beside it) and a
  `const nk_style* style` (no extra parameter to `combo_box`, `drop_list`, `edit_combo`);
  `widget_painter::splitter_gap` takes a `splitter_gap_view{bounds, direction, active}`; `drop_list_view::items` is a
  `string_list`; fonts come last (`icon_title_lines(..., font)`).
- **Theme slots match their use:** `scrollbar_track`, `scrollbar_thumb`, `scrollbar_arrow` (derived from what the
  default scroll bar painted with, so pixels stay); `focus` becomes `focus_ring`; `info`/`warning`/`error` become
  `message_info`/`message_warning`/`message_error`; `caption_text` becomes `caption_text_active`, beside
  `caption_text_inactive`.
- **A scroll bar's and an icon view's parts take one shape:** `scrollbar_state::paint(ui, c, bounds)` and a painter
  form `paint(painter, theme, c, bounds, metrics)` (win311 called the painter itself with an empty theme);
  `icon_view_state::paint(ui, c, options)` instead of two positional bools; `icon_view_options::bars` is a
  `scrollbar_options`; `scrollbar_metrics_of` becomes `current_scrollbar_metrics` (`_of` is a widget's kept state).

### 29.7 Internals leave the public surface

`context::building()`, `keys()`, `windows()` and `layer()`, the tree view's `parents`/`built`, the property grid's and
the list's parts, and the kept states' working members (`tree_state::rows`, `building`, `seen`,
`scroll_to_selected`; `list_state::dragging_divider`; `file_selector_state::entries`, `stale`, `sorted_*`) move
behind an access the toolkit's sources use (`src/nuklearpp/ui/internals.hh`: `internal::building(ui)`,
`internal::keyboard_of(ui)`, `internal::windows(ui)`, `internal::layer(ui)`, and `internal_access` for the containers'
and kept states' parts; white-box tests include it). A member `keys()` no longer hides the type `keys`. The list's and
the tree view's unused `toolkit()` go.

### 29.8 Leftovers

- One form each: popups take options first (the flags-last overload goes; a plain popup keeps the short form
  without options); core trees take options first, `kind` after (§25.10's other order is private now: the forms
  reach it, a caller doesn't, and the docs show one form).
- `property_row(ui, name, std::string_view)` silently made any const string read-only: it becomes
  `property_text(ui, name, text)`, returning `nkx::widget_result`.
- `step_selection` writes the caller's selection, so it isn't `[[nodiscard]]` (§25.6); `dialog_escape` consumes
  Escape, as `dialog_enter` consumes Enter.
- Initial focus is one way: `set_focus(ui, id)`; `edit_options::focus` goes.
- Submenus take `submenu_options{disabled, icon, popup, identity}`; `menu_item_options::popup` goes (`checked` and
  `radio` meant nothing on a submenu). (Done with 29.2.)
- `message_box_options::symbol`/`choice` become `icon`/`buttons`.
- The backend: `sdlpp::context` converts to `context_ref`, as `ui::context` does; `system_cursors::apply()` uses the
  context it was made with.
- Dead code goes: `detail`'s duplicate converter aliases (`to_nk_color_i`, `to_nk_color_f`, a color's `to_nk_i`,
  `to_nk_vec2_i`, `to_nk_rect_i`, `to_nk_size_i`: `to_nk_i` and `to_nk_f` stay), `nkx::pointer` and
  `nuklear_deleter`, `safe_numeric_cast`, `size_to_int`, `int_to_size`, `expected_implementation`; `version()` comes
  from CMake. The playgrounds' unused helpers go (win311's `desktop::arrange`, `is_border`).

## 30. Building blocks from the third API review

The third review's missing building blocks: what the playgrounds and the gallery write by hand that the toolkit or
core should give. Implemented in the order 30.5, 30.7, 30.6, 30.2, 30.1, 30.4, 30.3, 30.8, each tested on its own, and
each moves the playground code it replaces; the step is reviewed as a whole.

### 30.1 A menu bar in the frame

Program Manager, the calculator and the win95 folder window place their menu bars by hand, and an MDI area needs that
bar's screen rectangle (`mdi_options::menu_bar`). `window_options::menu_bar` (a bool) gives the frame a menu bar row
under its caption: `frame_layout::menu_bar`. A painter may lay it out; else the toolkit takes it from the top of the
painter's client, `menu_bar_height(ui)` high (the menu painter's titles and the line under them), so no window painter
changes. The client starts below it, and `outer_size` counts it; the row is the client's to `hit_test` (the titles are
the body's), and the caption a move keeps reachable doesn't include it.

- `nkx_ui_menubar(ui)` in the window's own body (not a child's, nor a group's) defaults its bounds to the row, and
  draws there under its own scissor (Nuklear's header holds the row, above the body's clip).
- `window_options::menu_group` names the bar's group (default: the window's name), so the window's `nkx_ui_menu_at`
  titles (system boxes) can join it.
- A top-level window's: an MDI child with `menu_bar` asserts (its body's bar is the child's own, Nuklear's).
- An MDI area in the window defaults `mdi_options::menu_bar` and `menu_group` to the row's, so a maximized child's
  box goes in the bar and its system menu joins the bar's titles. `mdi_menubar` stays: it adds that box's indent.
- The calculator, the folder window and Program Manager use the row; Program Manager gives its group ("progman", which its
  `nkx_ui_menu_at` system boxes use too) in its window's options instead of to the bar and the area. A Program Manager scene with a maximized group (plain, its system menu, File, a click on its box)
  is pixel-identical to the bar placed by hand.

### 30.2 Menus

- **A system menu title the toolkit knows.** `own_system_menu` and `system_menu_open` go; `window_options::system_menu`
  names the application's menu for the system box (declared with `nkx_ui_menu_at` at `window_system_box()`, or for
  a child at `mdi_state::system_box()`), and `system_menu_group` its group (a menu bar's, for a maximized child's
  box in the bar). The toolkit asks whether it is lit (the box drawn pressed) and opens it on an icon's click;
  Program Manager's `icon_clicked → open_menu` and its `system_menu_open` bookkeeping go. What a double click on
  the box or an icon does stays the application's (`menu_double_clicked`): Program Manager closes on its box's and
  restores on its own desktop icon's.
- **Check and radio items.** `menu_check(ui, text, bool& value, options)` flips `value` when chosen;
  `menu_radio(ui, text, int& selected, int value, options)` sets it: as `checkbox` and `radio` do.
- **A shortcut declared once.** `menu_item_options::shortcut` (a `keys`): the item shows its text in the shortcut
  column (`keys::text()`: "Ctrl+N", "Del", "F5"), so the keys are written once, as a constant the application also
  takes them with: `constexpr keys new_keys = "Ctrl+N";` in `.shortcut = new_keys` and `take_key(ui, new_keys)`.
  The item doesn't take the keys itself: a menu's body runs only while it is open. A `\t` in the label stays for a
  column written by hand.

### 30.3 Icons for top-level windows

`on_minimize::icon` for a window minimizes it to an icon on the desktop (the viewport), as a child's goes to its
area (§27.6), with the same parts: the painter's `icon_slots`, `lay_out_icon` and `icon`; a click opens its system
menu (the toolkit's, or `window_options::system_menu`) and sets `icon_clicked`; a drag moves it; a double click
restores it (§30.4's `restore`); an icon's own minimize button, if the painter gives it one, restores it too.

- **Where.** `window_state::icon_at`, in viewport coordinates: kept while no other icon is there, else the first
  free slot from the viewport's bottom left, the MDI area's rule (`icon_slots`' cells, rows upward). An icon counts
  as there this frame, or last frame if its window isn't built yet (it keeps its place).
  `arrange_window_icons(ui)` makes every icon take its slot afresh as it is next built, in build order.
- **Its Nuklear window.** It takes the icon and the parts the mouse takes (its box, any caption buttons), so it
  covers what is under them; Nuklear draws nothing there (the window's background is hidden while it begins), the
  painter draws the icon and its title below it (clipped to the viewport), and the body doesn't run. It takes its
  slot in the frame it is minimized. It has no keys of its own: `has_keyboard(ui, name)` is false for it (Alt+F4 and
  its system menu's keys are the toolkit's), and other windows don't snap to it.
- **The playgrounds.** win311's `wm::desktop` goes: Program Manager and the calculator minimize to toolkit icons;
  the desktop is a background window that only paints. Program Manager's icon menu is still its own (USER's items)
  at `window_system_box`; the calculator's hand-made icon menu and its restore/close events go (the toolkit's
  system menu has the same items).
- **One pixel rule for both kinds of icon.** win311's painter draws an icon 2 pixels in from its slot (the MDI icons,
  checked against Windows 3.1's own screen); `wm::desktop` drew desktop icons at the slot itself. Windows places
  both with one rule, so the desktop icons now move 2 pixels right and down, with their titles and menus. The
  scenes of a minimized Program Manager differ by exactly that translation and are rebaselined. Its icon's title is
  now its caption: "Program Manager - [Accessories]" with a maximized group, as Windows titles an icon with its
  window's text.

### 30.4 Windows

- **Restoring to maximized.** `window_state::restore_maximized`, as Windows' WPF_RESTORETOMAXIMIZED: the toolkit keeps
  it as it builds a window (or child) shown normal or maximized, so it says how the window was last shown while it
  is minimized or hidden. `restore(window_state&)` honours it (a minimized or hidden window comes back maximized if
  it was; a maximized one goes normal), and so do the toolkit's restores: a collapsed or iconic window's minimize
  button, a double click on its caption or icon, the system menu's Restore, `mdi_state::restore()` and `open()` of a
  hidden child; Program Manager's own icon menu's Restore too. The area's layouts (cascade, tile) show children
  normal. win95's folder window's `m_shown_as` goes.
- **The active window.** `active_window(ui)`: the active framed window's name (under a modal, the top modal's;
  empty for none or a hidden one), as Nuklear keeps it (its first `NK_WINDOW_MAX_NAME - 1` bytes), so it compares
  with the application's names. `is_window_active(ui, name)` stays; the taskbar's loop goes.
- **Default placement.** A child without a state (opened, or first built, once the area has been laid out) takes the
  next cascade position, as CW_USEDEFAULT does: three quarters of the area, a frame's top inset down and right for
  each child shown normal (those first built in the same frame included), from the top left again where it would
  leave the area. `insert` gives a state, so a loaded layout keeps its own. `next_cascade_position(ui, area)` gives a top-level window's: each call the next step
  from `area`'s top left (default: the viewport), a sizable frame's top inset apart, wrapping past a quarter of the
  area. win95's hand-made cascade goes; it passes its work area from (40, 30), so its first windows open where they
  did (the cascade now starts again after a quarter of the work area, five steps, where it wrapped after eight).

### 30.5 MDI layouts

- `mdi_state::insert(id child, const window_state& state)`: a child of a saved layout, on top with its state, with no
  maximization moved and no activation event (opening children one after another moved a maximized one's along:
  Program Manager opened them all and wrote their states after). The active one is the last shown, unless a shown
  maximized child is: it stays active and on top, as the area keeps it (else the area's next end would activate it,
  with an event); a child inserted after it goes under it.
- `mdi_state::window(id)` asserts the child is known (§29.5): `open`, a build and `insert` make entries; a wrong id
  made a ghost entry. `find(id)` stays for a child that may not be known.
- Program Manager's group client reads the mouse through `icon_view_state::update(ui)` (§22.3), as the win95 folder
  does: its hand-written wheel, press, double click, held bar and modal cancel go, and so do `group_window`'s
  `scroll`, `wheel`, `on_scrollbar`, `cancel_scroll`. Two things it did that the view didn't: Shift turns the
  wheel's turns along the horizontal bar (the view does it now), and a press on no item keeps the selection
  (`icon_view_options::bare_clears = false`; Windows 95's views clear it, the default).

### 30.6 Core

- **A color type**, as §22.4 gave geometry: `nkx::color` (r, g, b, a bytes) with `rgb`, `rgba`, `hex(0xRRGGBB)`,
  `with_alpha`, `inverted`, `to_hsva`/`from_hsva`; it converts to `nk_color`/`nk_colorf` and from any color type.
  Option fields that hold a color (`detail::text_color`, a rule's, an image's tint) hold `nkx::optional<nkx::color>`.
  wincommon's `inverse_of` is `inverted()`. (The gallery's color picker keeps Nuklear's float HSV: a byte color would
  round the value dragged every frame.)
- **Text:** `nkx::ellipsize(font_ref, text, max_width)` (win95's caption and taskbar), `nkx::wrap_text` moves to
  core (it needs no toolkit), `font_ref` compares; `canvas_text_options::align` (`flags<align>`) places text in
  its rectangle (text wider or taller than it starts at its left or top, cut at its right, never drawn outside). (The calculator's and win311's frames center with their own GDI-like text, in whole pixels as
  Windows does: they keep it.) `nkx::align` moves to geometry.hh, for rect::aligned.
- **Rectangles:** `rect::aligned(size, flags<align>)`, `rect::centered(size)`, `rect::with_width(w)`,
  `rect::with_height(h)`, `rect::clamped_into(area)`, `rect::moved(point)`, `rect::empty()`, unary minus on `point`.
- **Frame time:** `nkx::delta_time(context_ref)`.

### 30.7 Smaller blocks

- `list_state::sort_changed`: true in the frame a header click changes the sort (the gallery's copy of the sort
  settings goes). The file selector sorts on it, and keeps the order it last applied (private) so that an
  application setting `list.sort_column` or `sort_ascending` itself sorts it too.
- `has_keyboard(ui, name)` at the frame's top level (the window `name` has the keyboard and no menu is open), and
  `any_modal_open(ui)`: Program Manager's window keys taken at the top level and its `any_dialog_open` go.
- `has_focus(ui, id)`: the control `id` of the window being built has the focus; `nkx_ui_context_menu` opens on
  Shift+F10 when the focused control is in its trigger, under that control (§25.10's promise). (The Menu key isn't
  one the toolkit's keys know: not done.)
- `scrollbar_state::scroll_into_view(int position)`: the position shown, scrolled by the least (win311's dialog
  lists' `show` lambdas go).
- `step_selection(ui, selected, count, page, {.horizontal = true})`: Left, Right, Home, End (an icon list's).
- `next_key(ui, accept)`: the next press `accept` takes, the others left; `next_own_key(ui, accept)` for the focused
  control itself, as take_own_key (the hotkey field's 86 `take_own_key` calls go).

### 30.8 Docs and leftovers

The README shows windows, bars and MDI (`nkx_ui_window`, `nkx_ui_bar`, `nkx_ui_mdi`, `nkx_ui_child`). The gallery's
Toolkit window has a "Windows" page that opens a framed window with a menu bar row ("Notes"), a window with an MDI
area ("Documents": children cascaded as they come, Cascade, Tile, Arrange Icons, minimized to icons) and a bar. Both
windows minimize to desktop icons; the page shows the active window, arranges the icons and adds documents.

win311's `wm::hit_test` and `wm::part` go. `frame_paint::pressed` is a `frame_part`, and its hit-test cases (checked
against a Windows 3.1 screenshot) now test the toolkit's `hit_test` on `window_look::frame_layout_of`, a static form
of the painter's layout. One rule moves into the toolkit for them: a line between the caption and the client (or the
menu bar row) is the caption's, as Windows' hit test has it; painters without such a line see no change.

## 31. Defects from the fourth API review

A fourth review (core, the toolkit, and the playgrounds and the gallery as users) found these defects; consistency
follows in §32, and the window and MDI building blocks in §33. Two things it raised as consistency are defects here:
`mdi_state::order()` changing while the children are built from it, and Enter reaching a control under an open combo
in some containers. Stacking popups and modals by the order they open, and the containers' scroll bars through the
scroll bar painter, are left for steps of their own: here a modal blocks what is under it as they are stacked now.
Each subsection is implemented on its own, with its test; the step is reviewed as a whole.

### 31.1 A popup opened before a modal

An application popup open when a modal comes up stays above it: it keeps the mouse, Escape closes it rather than
answering the modal, and the modal's first click lands outside every popup, so it is masked. A modal now blocks
every popup opened before it: such popups close when the modal opens (as Windows closes menus and popups when a
dialog comes up); a popup opened from inside the modal stays its own. Escape, the press masks and the raise order
see only the popups above the top modal.

### 31.2 Building children from `order()`

`nkx_ui_child` can change `mdi_state::order()` while the application builds the children from it (a press brings a
child up), so the documented loop iterated a vector that changed under it; the playgrounds copied it first. The
order is frozen while the area is built: what would change it (a press, a command, `open`) is applied when the area
ends, as the layout commands already are. `order()` stays a span; the doc's loop is right as written.

### 31.3 Enter under an open combo

A list takes Enter through `take_enter`, which steps aside while the window's Nuklear popup is open (§17.8); a tree,
an icon view and `combo_box` took it with `take_own_key`, so Enter in an open core combo also activated the row or
icon under it. Every control that acts on Enter takes it through `take_enter`: an open combo has the key first,
whatever container is under it. (Implemented, the behavior proved right already: a window held under its core popup
has no focused control, §17.8, so no control's Enter ran. The change makes the rule one call; a test pins it.)

### 31.4 Menu bars in MDI children

A menu bar's default group was the Nuklear window's: two children each with `nkx_ui_menubar(ui)` shared titles, so
opening File in one lit File in both, ran both bodies into one popup and fired a chosen item in both. The default
group mixes in the logical window (the child being built), as context menus do. A default group can't be named
(`open_menu`, `is_menu_open` can't reach it): the window's name is the default group's name (§30.1's
`menu_group` already is for a frame's row), so a bar without a group is reachable by its window's name (a framed
window's whole name). Where that name is taken (a child's bar, a second bar beside the frame's row) the default is
a group of its own, unnamed.

### 31.5 Icon views in MDI children

An icon view decided whether it was active from the top-level Nuklear window, so every child's view drew its
selection as active; and a press focused it directly, around §27.5's rule (a press in the parent's controls while a
child is shown leaves the child the keyboard). It takes its activity from the logical window and its focus through
`register_focusable`, as the other controls. §27.5's rule is narrowed while here: a press on a focusable control of
the parent window outside the area gives the parent the keyboard (a pane beside the area could never take it).

### 31.6 The click that activates a window

Nuklear makes every window but the front one read-only; the toolkit lifts that only for the active framed window. So
the press that activates a window reached some controls and not others: tabs, list rows, tree nodes, icon views,
`press_area` and `press_in` acted on it; scroll bars, Nuklear's buttons and edits needed a second press. One rule,
Windows' default (WM_MOUSEACTIVATE answering MA_ACTIVATE): the activating press activates the window and acts on what
it lands on. The window it activates is writable in that frame; the widgets that checked activity themselves use the
same test. (Implemented: the press already acts in framed and plain windows and in children, Nuklear's buttons,
edits, options and progress bars included, whichever window is built first; no change was needed, and a test pins it.
What the review saw is the containers' scroll bars, which are left for their own step.)

### 31.7 Windows minimized and restored

- A double click on a collapsed window's caption maximized it (the maximize test came first); it restores it
  (§30.4's `restore`).
- A child minimized again kept the icon place it had, though another child's icon had taken it since; a child's
  icon is placed as a desktop icon is (§30.3): kept while free, else the first free slot. A child that becomes an
  icon between frames is placed when it is built; one minimized in a build (its button, its menu, a key, a command)
  when the area ends.
- A maximized child's system box wasn't drawn pressed while its menu was open: the box asked without the bar's
  group. And an icon's menu, opened by a click, never showed as open (the check needed `system_box`).
- `mdi_state::insert` decided visibility before the area knew the child's minimize policy, so a child inserted
  minimized with `on_minimize::hide` counted as shown, and the area's first end moved activation, with an event.
  `insert` takes the policy (`insert(child, state, minimize)`), and the area's first end after an insert settles
  without events.
- `activate_window` did nothing for a window not built yet; it is recorded and applied when the window is first
  built shown, as a hidden window's is (§28.1). win95's deferred `m_activate` goes.

### 31.8 Dialogs and message boxes

- `nkx_ui_dialog` with `dialog_buttons` swallowed Escape: `cancel_index` defaulted to none, the dialog took Escape and
  nothing answered. The last button is the cancel button by default, as the README says: `cancel_index` defaults to
  `nkx::ui::last_button`, and `nkx::ui::no_button` (for it and `default_index`) replaces the bare -1. A dialog with
  no cancel button leaves Escape to its close button, when it is closable.
- `message_box` presses its first button on Enter but didn't draw it as the default; it does (§28.12's rule).

### 31.9 The file selector

- The name field followed a mouse click only: after arrowing to another file, OK opened the one clicked before. It
  follows the list's focused row.
- A sort reordered the entries under the selection, leaving another file selected; the selection is kept by name.
- `localtime_r` isn't portable: the modified time is formatted with `std::chrono`.

### 31.10 Keys and property grids

- F10 was queued both as F10 and as the menu key, so `take_key(ui, "F10")` fired on the press that lit the menu bar.
  F10 is the menu key only: the popup layer takes it when the window with the keyboard has a menu bar to light (or
  one lit to put out); a window without a bar leaves it to the application's `take_key`.
- `property_text` dropped the hover state of the row it builds.
- Property sections and rows were keyed by joined strings ("A/B" and "C" was "A" and "B/C"): the keys are mixed
  identities.

### 31.11 Core: display widgets' hover

Labels, images and rules reported `hovered`, `entered` and `exited` by geometry only, through the window covering
them (Nuklear's read-only back windows) and in a disabled scope. They take the input test the other widgets take;
only results change.

### 31.12 Core: `edit` and its limit

`nkx::edit` cut text longer than `max_length` every frame and reported no change, so an application never learnt its
text had been cut. The limit only stops the text growing: a longer text stays as it is until the user edits it (then
the edit can't make it longer).

### 31.13 Core: what keeps a pointer

- A backend font destroyed while it was the context's font (or on the font stack) left it dangling: the font
  puts the default font back when it is the style's, and asserts it isn't on the stack.
- `load_cursor` (Nuklear keeps the cursor's address) accepted a temporary: its rvalue overload is deleted.
  `lines`/`columns` kept a pointer to a temporary range: a temporary is moved into the series, which keeps it, so
  `nkx::chart(ctx, nkx::lines(std::array{...}))` works and a series kept past its expression stays valid; a named
  range is still pointed to.

### 31.14 Core: trees on one line

`nkx_tree` keyed a tree by its file and line, so two on one line shared their state, against the README's "the
macros nest freely, even on one source line". The macros key it by where it is written, file, line and column, as
`nkx::tree` without the macro already did (`std::source_location`); `__COUNTER__` would give an inline function in a
header a different identity in each translation unit.

### 31.15 Core: misuse in Release builds

A widget built outside a window traps in a debug build; in Release it did different things: `cell`, `reserve` and
the span `edit` returned empty results, rows, labels, `clicked`, `disabled`, `custom_widget` and others read a null
panel and crashed. The contract is chosen once and applied everywhere:

- **Debug:** a precondition (inside a window or group, a valid alignment, a size, ...) traps, as now.
- **Release:** a call whose precondition fails does nothing and returns its empty result (not hovered, not clicked,
  no bounds, a scope that doesn't open), as Nuklear does for a widget outside a window. Nothing else falls back
  silently: a value the call can't use is a debug trap, never a guess.
- It is enforced in the shared paths (the scope begins, `observe_widget`, `place_label`, the layout scopes), and a
  test builds each public widget outside a window in a Release-configured check (`NDEBUG` in one test target) and
  checks the empty result.
- What "nothing" is: outside a window, nothing at all (no cell, no drawing; a conditional scope doesn't open, an
  always-run scope's body runs and what it holds does nothing). Inside one, a widget given what it can't use takes
  its cell and leaves it empty, so the layout doesn't shift; a row or grid lays out empty cells (zero wide: what is
  in it draws and takes nothing); `nkx::at` outside a space places nothing. The earlier Release fallbacks (one column
  for none, columns cut to Nuklear's limit, a combo with an empty header, a negative progress counted as zero, a
  span field without room editing a spare buffer) go.
- The test target `nuklearpp_misuse_test` builds the core and the toolkit again with `NDEBUG` into one executable
  (one definition of every inline function), whatever the build type.

### 31.16 Core: smaller defects

- `handle_event` returned true for every event kind it knew: it is documented as "an event Nuklear takes" (not "the
  UI used it"), and `wants_mouse` / `wants_keyboard` are what an application asks.
- `ellipsize` returned "..." wider than the width when nothing fitted, and built a string per step: it measures
  "..." once, cuts by measured widths, and returns a cut "..." (or nothing) when even that doesn't fit.

### 31.17 Docs that contradict the code

§5.3's dialog example (`dialog_buttons` returns an optional; `.symbol`/`.choice` are gone); the icon docs that still
say child-only (`icon_clicked`, `frame_view::iconic`, `lay_out_icon`, `icon_slots`); `theme.hh`'s `tab_active` source;
`combo.hh`'s size order; `edit.hh`'s note on `nkx::ui::edit_options`; README's "What's wrapped" (`nkx::align` in
geometry.hh, `color.hh`, `id.hh`) and its identity rules (menus).

## 32. Consistency from the fourth API review

The fourth review's consistency findings, minus the two that were defects (§31.2, §31.3). The rule for each is chosen
here, then applied across its family; a family keeps its own mechanism where the families differ (events below).
Each subsection is implemented on its own, with its test; the step is reviewed as a whole.

### 32.1 Our own types on the public surface

Views, options and theme slots mostly hold `nkx::rect`, `nkx::color` and `font_ref` (§30.6); some still hold
Nuklear's. The rule: what an application or a painter writes or reads is ours; Nuklear's types stay inside, and where
the call is Nuklear's own (raw `nk_*` calls, `nkx::style(ctx)`). So:

- The painters' virtual functions take `nkx::rect`, `nkx::color` and `font_ref` (`tool_separator`, `focus_ring`,
  scroll bar `corner`, the menu `bar` and `metrics`, the message box `metrics` and `icon`, the window `outline`,
  `edit_combo_field`, ...), and the views' `font` fields are `font_ref`.
- `theme` and `resolved_theme` hold `nkx::color`; so do `mdi_options::background`, `icon_view_options::text`, the
  icon item view's text and `draw_mnemonic_text`. Core's `color_table` holds `nkx::color`.
- `control_painter::edit_style(nk_style_edit&)` becomes `edit_look edit_field(const resolved_theme&)`: the field's
  background, text, cursor and selection colors, its padding and cursor width, each optional (unset: the style's).
- The examples' calls into our API pass braces or our types, not `nk_rect`, `nk_vec2`, `nk_rgb` (raw Nuklear calls
  keep Nuklear's).

`nkx::color` and `font_ref` convert both ways, so a painter's own code changes only in its signatures.

### 32.2 Identities

- Core's groups, list views and their scroll functions take `nkx::id` (a name or a key), as the toolkit does.
- A core menu's identity was its title, so "Recent (3)" became another menu as its count changed: `menu_options::id`
  gives one apart from the title (the forms with an icon take the options too).
- The toolkit's `label` registered its `&` letter under its text, so two labels with one text were one focus target:
  `label_options::identity`. A label without an `&` letter is no focus target at all (it has nothing to focus). A
  debug check traps two controls registering one focus target in one window in a frame: a window's focus targets are
  one namespace, whatever their kinds (a list and a tab bar named alike are one target; their kept states stay
  apart, §19.3).

### 32.3 Argument order

Options come right after the context, as every widget's: `list_view(ctx, options, name, count)`. The toolkit's
`tab_bar(ui, labels, current)` becomes `tab_bar(ui, current, labels)`, as its named form `tab_bar(ui, name, current,
labels)`.

### 32.4 A popup's size

Core's combo, dropdown and menu each read a zero size differently (the combo fits its items, the dropdown traps on a
zero height, the menu on either). One rule: a zero width is the header's width; the height is the most the popup
gets, as tall as its content up to it (Nuklear's popups grow to their content), and a zero height is as much as is
known to be needed: a combo's items, else the room from the header down to its window's bottom. (Not unlimited:
Nuklear takes a popup's whole height as its window's, so an outsized one would take the mouse below its content.) A
negative size is a misuse (§31.15).

### 32.5 Events, by family

Stateful controls (list views, trees, icon views, windows and MDI children) keep their events as fields of their state,
set when they are built and lasting until the next build; stateless calls (buttons, fields, combo boxes, scroll bars,
tab bars, dialogs, message boxes, the file selector) return them. The icon view returned its events from a stateful
call: they become `icon_view_state` fields (`pressed`, `clicked`, `activated`, `bare`, `moved`, `scrolled`), set by
`icon_view` and `icon_view_state::update`, which return nothing.

`any_modal_open` answered from the frame before (a modal opened this frame read as closed): it answers as the frame
goes, the modals shown so far this frame or, before they are built, the last frame's; between frames, the last
frame's.

### 32.6 Smaller ones

- `dialog_buttons` takes buttons with their own `disabled` (`{{"OK", !valid}, {"Cancel"}}`); `disabled_mask` goes.
- A message box's Yes, No and Retry have mnemonics (&Yes, &No, &Retry), as Windows' have; OK and Cancel have none.
- `child_outer_size(ui, client, options)`: a child's outer size for a client size (its frame is a child's whatever
  `options.kind` says, as `nkx_ui_child` makes it).
- `icon_view` has a row form, as lists, trees and property grids have: `options.height` (0: the rest of the window)
  in the next row, no rectangle.
- The backend: `nkx::sdlpp::toolkit_event` takes an `sdlpp::event` too, and returns whether it was a key the toolkit
  reads, as `handle_event` returns whether Nuklear took the event (§31.16).

## 33. Building blocks from the fourth API review: windows and MDI

The fourth review's building blocks, narrowed to windows and MDI; the cursor and look bundle, owner-drawn list glue,
menus from data, a backend host and the small core additions are later steps, each on its own. Each block ships with
the playground code it replaces: Program Manager's system menus, frame geometry and Window menu, the win95 shell's
taskbar list and work area, the gallery's windows and documents. Each subsection is implemented on its own, with its
test; the step is reviewed as a whole.

### 33.1 System menus the application supplies

Program Manager draws USER.EXE's system menus (its texts, `Alt+F4` and all): it declares each menu itself, at the
system box, an icon or a maximized group's box in the bar, by show state, grays the items by state, and runs the
commands, about 120 lines. The toolkit's own system menu does all of that with its own texts. So the application
gives the items and the toolkit does the rest:

- `window_options::system_menu_items`, a span of `system_menu_item{text, command, id, disabled, separator}`;
  `command` is a `system_command` (restore, move, size, minimize, maximize, close, next, or none: the
  application's).
- Given, they replace the toolkit's items wherever its system menu goes (the box, an icon, a maximized child's box in
  the bar, in the bar's group), in their order. The standard commands are grayed by the frame's state and options as
  the toolkit's own are (`system_command_enabled(state, options, command)`, public, the same rule) and run as they
  are; an application item is reported as `window_state::menu_command` (its `id`), an event that lasts until the
  window is next built.
- `window_options::system_menu` (a menu of the application's own, declared by it) stays for a menu the toolkit
  doesn't know at all; set, it is the box's, and `system_menu_items` isn't used.
- A top-level window with a menu bar row has its system menu in the bar's group (`menu_group`, else its name), as a
  maximized child's is: Left from the first title reaches it, and a drag goes between them (Program Manager declared
  its box menu in the "progman" group for this). A group's keyboard order puts the system boxes first, as Windows
  orders a menu bar: the window's, a maximized child's, then the titles. Program Manager declared its menus in that
  order; the toolkit's boxes are declared where their frames are built (the child's after the bar, in the area), so
  the order is the group's, not the declarations'.
- `begin_keyboard_move` and `begin_keyboard_size` (and the children's) follow the same rule as the menu: an icon
  moves by the keyboard.
- Program Manager's measured icon menu shows two things the toolkit's own got wrong: an icon's system menu has Move
  (Windows moves an icon by the keyboard; it is grayed only maximized), and the menu opens at the icon's place (its
  left, below or above it), not at the icon's picture inset in it. The toolkit's menus follow, for every icon.

### 33.2 The frame as laid out

`window_frame_layout(ui, name)`: framed window `name`'s frame_layout as last laid out (this frame once it is built,
else the last), on the screen; none when it isn't shown. Program Manager re-derives its frame (`wm::layout_frame`)
for its client area and its boxes; it reads the toolkit's instead, and its MDI area takes the window's body.

### 33.3 MDI

- `mdi_state::sync(children)`: the children an application keeps (its documents, in its order): those the state
  doesn't know are opened, those it knows and the list lacks are forgotten. Between frames or in the area's scope
  (applied when it ends), as the commands are; in the scope the list is copied and compared when it is applied, with
  the state the commands before it left (two syncs in a frame: the second one's list is what stays).
- `mdi_window_list(ui, state)`: in a menu being built (a Window menu), a separator and the children as MDI lists
  them: numbered in the order they were made, at most nine, the active one checked; choosing one activates it (an
  icon is restored). The titles are the children's as last built, `&` escaped.
- `window_list(ui)`: the framed windows the toolkit knows (built this frame or the last, hidden ones too), in the
  order they were first built: each one's name, title, icon, show state and whether it is the active one, for a
  taskbar; their strings are the entries' own. Tool windows, dialogs and bars aren't listed. A window its frame
  closes (its close button, Alt+F4, the system menu's Close) leaves the list in that frame, so a taskbar built after
  it shows no button for it; one the `bool& open` form hides isn't listed (closed, it isn't a minimized window).

### 33.4 Windows

- `nkx_ui_window(ui, name, open, state, options)`: shown while the caller's `open` is true; its close sets it false
  (and `closed`, as now); while false the window is hidden, its state kept. Gallery windows track it by hand today.
  Shown again by the flag, it comes up as a new window does: active, on top.
- `window_options::initial_focus` (and `modal_options::initial_focus`): the control focused when the window is first
  shown, and when the open form shows it again (the file selector's name field, a dialog's first field). Restored
  from hidden or minimized, the keyboard is where it was, as Windows keeps a window's focus. A window that comes up
  inactive (another activated in that frame, a modal open) doesn't take the keyboard: the control is what it gives
  the focus to once it has it. A top-level window's and a modal's; an MDI child doesn't take it.
- `context::set_work_area(rect)`: the part of the viewport windows live in (the desktop less a taskbar); default the
  viewport. Maximizing (without `maximize_area`), `next_cascade_position`, desktop icons (their slots, and where one
  can be moved) and centering a modal use it.
