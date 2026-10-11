# 11. Menus and the keyboard

In this chapter you will:

- give a framed window a menu bar with menus, submenus, separators, check items and radio items;
- add a context menu that opens on a right click;
- mark **mnemonics** with `&` so that Alt+letter reaches menus and controls;
- take keyboard **shortcuts** such as Ctrl+N and F2 with `take_key`, application-wide or for one window;
- learn how the toolkit's keyboard **focus** works: Tab order, `set_focus`, `has_focus` and `has_keyboard`.

The program for this chapter is
[`examples/tutorial/11_menus_and_keyboard.cc`](../../examples/tutorial/11_menus_and_keyboard.cc).

## The program

The program edits a greeting card: a name, a message, a "signed" check box, and a preview of the card below them.
A menu bar runs along the top of the window, and a second small window, Notes, stands beside it so that you can see
the keyboard move from one window to the other.

![The File menu open, with its Recent submenu](images/11-file-menu.png)

The program is about 200 lines long, so this chapter shows it in pieces. Its parts:

- `build` takes one application-wide shortcut, then builds the two windows;
- `card_window` builds the card: the menu bar, the card's own shortcuts, the controls, the preview with its
  context menu, and two lines of status;
- `menu_bar` declares the three menus, File, Edit and View;
- `notes_window` builds the second window.

## Desktop menus

In [chapter 6](06-popups-and-menus.md) you built menus with the wrapper: `nkx_menubar`, `nkx_menu` and
`nkx::menu_item`. Those are Nuklear's menus. They work, but they behave like Nuklear widgets: a menu is a popup
clipped to its window, there is no keyboard navigation, and a shortcut shown next to an item is only text.

The toolkit's menus behave as desktop menus do:

- **Tracking.** Press a title, drag along the titles and release on an item; or click a title, then click an
  item. While one menu is open, moving the mouse to another title opens that title's menu.
- **The keyboard.** Alt alone or F10 lights the first title of the menu bar. Left and Right move along the titles,
  Down or Enter opens a menu, Up and Down move in it, Right and Left open and close submenus, Enter chooses, and
  Escape goes back one level. Alt+letter opens a title directly, and inside an open menu a plain letter chooses
  the item whose letter is underlined.
- **No clipping.** Menus belong to the toolkit's **popup layer**: they are drawn after every window, above them
  all, so a menu can hang outside the window that opened it, over its neighbors.

They are drawn by a **menu painter**. This tutorial uses the default one, flat and drawn with the colors of the
Nuklear style; the Windows 3.1 and Windows 95 examples in the repository install painters of their own.

### A menu bar in a framed window

```cpp
nkx_ui_window(ui, "card", m_card, {.title = "Greeting card", .menu_bar = true, .sizable = true}) {
    menu_bar(ui);
```

`.menu_bar = true` in the window's options (see [chapter 10](10-framed-windows.md)) reserves a **menu bar row**
under the caption: the client area starts below it. An `nkx_ui_menubar` built in the window's body goes into that
row by itself. (Without the option, the bar goes at the top of the client area, as Nuklear's menu bar does; and
`menubar_options::bounds` puts it at any rectangle you like.)

```cpp
nkx_ui_menubar(ui) {
    nkx_ui_menu(ui, "&File") {
        if (nkx::ui::menu_item(ui, "&New", {.shortcut = new_keys})) {
            new_card();
        }
```

There are three scopes here, one in another:

- `nkx_ui_menubar(ui)` is the bar. Its body always runs: it declares the titles, left to right.
- `nkx_ui_menu(ui, "&File")` is one title. Its body runs **only while the menu is open**, declaring its items.
- `nkx::ui::menu_item(ui, "&New", ...)` is one item. It returns `true` in the frame the item is chosen: by a
  click, a release after a drag, Enter, or its letter.

The last point has a consequence worth stating now: a menu's body does not run while the menu is closed. So code
inside a menu body can't watch for a shortcut key, because most of the time it doesn't run at all. You'll take
shortcuts elsewhere, as shown below.

As with every immediate-mode widget, the menu holds no data of yours: "choosing New" is simply the `if` around
`menu_item` being true for one frame.

### Item options

`menu_item` takes a `menu_item_options` as its third argument. The program uses two of its fields:

```cpp
// Grayed while there is nothing to clear
if (nkx::ui::menu_item(ui, "Clear &Message", {.disabled = m_message.empty()})) {
    m_message.clear();
    m_last = "Clear Message";
}
```

- `.disabled = true` shows the item grayed. It still highlights under the mouse, as on Windows, but it can't be
  chosen. Because the options are given every frame, the item becomes enabled again as soon as you type a
  message.
- `.shortcut = new_keys` shows the shortcut in a column at the right of the menu. The item *only shows it*;
  the next sections take the key.

Two more fields you may want: `.icon` (an image in the menu's icon column, when the popup has room for one) and
`.identity` (an identity for an item whose label repeats or changes, such as "Zoom 100 %").

Instead of `.shortcut`, a label may carry its shortcut text after a tab, as Windows resource files do:
`menu_item(ui, "E&xit\tAlt+F4")`. The text after the tab goes in the shortcut column. Use this when the "shortcut"
is not a key the application takes itself (Alt+F4 is the window's).

### Submenus and separators

```cpp
nkx_ui_submenu(ui, "&Recent") {
    if (nkx::ui::menu_item(ui, "&1 Birthday")) {
        m_message = "happy birthday!";
        m_last = "Recent: Birthday";
    }
```

A **submenu** is an item that opens another popup at its side. Like a menu, `nkx_ui_submenu`'s body runs only
while the submenu is open, and declares its items. Submenus nest as deeply as you like. `submenu_options` can
gray it (`.disabled = true`: it doesn't open).

`nkx::ui::menu_separator(ui)` adds a line between two groups of items.

### Check and radio items

```cpp
nkx_ui_menu(ui, "&View") {
    // A check item flips the bool; the check box above shows the same variable
    nkx::ui::menu_check(ui, "&Signed", m_signed);
    nkx_ui_submenu(ui, "&Case") {
        case_items(ui);
    }
    nkx::ui::menu_separator(ui);
    nkx::ui::menu_check(ui, "N&otes Window", m_notes_open);
}
```

```cpp
void case_items(nkx::ui::context& ui) {
    nkx::ui::menu_radio(ui, "&As Typed", m_case, as_typed);
    nkx::ui::menu_radio(ui, "&Upper Case", m_case, upper_case, {.shortcut = upper_keys});
    nkx::ui::menu_radio(ui, "&Lower Case", m_case, lower_case);
}
```

- `menu_check(ui, text, value)` shows a check mark while the `bool` is true; choosing the item flips it.
- `menu_radio(ui, text, selected, value)` shows a dot while `selected == value`; choosing the item sets
  `selected` to `value`. Several radio items over one `int` form a group, where exactly one is marked.

Both take your variable by reference, as the wrapper's check boxes and radio buttons do, and both also return
`true` in the frame they are chosen, if you want to react. Here `m_signed` is shown both by the View menu and by
the "Signed" check box in the window: two views of one variable, which can't disagree.

"Notes Window" is bound to `m_notes_open`, the `bool& open` of the Notes window. Uncheck it and the window goes;
close the window with its × button and the item is unchecked the next time you open the menu.

![The View menu opened from the keyboard, with the Case submenu](images/11-view-case.png)

This picture was made with the keyboard alone: Alt+V opened View, Down moved to Case, Right opened the submenu.

### Context menus

A **context menu** opens where you right-click. The program has one on the preview:

```cpp
nkx_row(ui, 60, 1) {
    const std::string text = "Dear " + m_name + ", " + m_message + (m_signed ? " -- Me" : "");
    const auto preview = nkx::label_wrap(ui, with_case(text, m_case));
    nkx_ui_context_menu(ui, "preview", preview.bounds) {
        case_items(ui);
        nkx::ui::menu_separator(ui);
        if (nkx::ui::menu_item(ui, "C&lear")) {
            new_card();
        }
    }
}
```

`nkx_ui_context_menu(ui, name, trigger)` takes a name (its identity within the window) and a **trigger**
rectangle in screen coordinates: a right click released inside it opens the menu at the mouse. Here the trigger is
the label's own bounds, which `nkx::label_wrap` returns. The body is a menu body like the others, and it reuses
`case_items`: the same three radio items, bound to the same `m_case`.

On Windows, Shift+F10 opens the context menu of whatever has the focus. The toolkit does this too: Shift+F10 opens
a context menu when the focused control lies inside its trigger. (The preview label isn't focusable, so here only
the right click works.)

![The context menu on the preview](images/11-context-menu.png)

## Keys reach the toolkit

Before shortcuts, a word on where keys come from. Nuklear's own list of keys has no Alt, no Space, no letters and
no function keys, so the toolkit keeps a keyboard of its own. The application reports every key press and release
to it, besides giving the event to Nuklear as usual. `examples::app` does this for you, in its event handler:

```cpp
if (m_toolkit) {
    (void)nkx::sdlpp::toolkit_event(*m_toolkit, e); // the toolkit's keys
}
m_ui->handle_sdl_event(e.raw()); // (in the renderer's coordinates: the backend converts)
```

(That's from `examples/common/example_app.hh`; in your own loop, call `nkx::sdlpp::toolkit_event` from
`<nuklearpp/backend/sdlpp_toolkit.hh>` next to `handle_event`.)

The toolkit queues the presses and hands them out during the next frame. Whoever **takes** a press first uses it
up: if the open menu takes Down, nothing else sees that Down. This is how a menu, a focused button and your
shortcuts share one keyboard without stepping on each other.

## Mnemonics: the `&` letter

You have seen `&` in every label so far. It marks the next letter as the **mnemonic**: the letter is drawn
underlined, and pressing it reaches the item or control. It is the Windows convention, and the toolkit reads it
the same way:

| Where | What the letter does |
|---|---|
| A menu bar title (`"&File"`) | Alt+F opens the menu. |
| A menu item (`"E&xit"`) | X chooses the item while its menu is open. |
| A button (`"&Clear"`) | Alt+C presses it. |
| A check box (`"&Signed"`) | Alt+S flips it. |
| A label (`"&Name:"`) | Alt+N focuses the next Tab stop after the label: the field. |

Write `&&` for a literal `&` ("Salt && Pepper"). Inside a modal dialog (chapter 13) a plain letter works too,
without Alt, unless a text field has the focus.

The controls in this program are the toolkit's own, from `nkx::ui`, not the wrapper's from `nkx`. Only the
toolkit's controls know about mnemonics and focus; [chapter 9](09-toolkit.md) explained why, and
[chapter 12](12-dialog-controls.md) presents them all. Here are the card's:

```cpp
nkx_row(ui, 26, nkx::px(80), nkx::fill) {
    nkx::ui::label(ui, "&Name:");
    nkx::ui::edit(ui, "name", m_name);
}
nkx_row(ui, 26, nkx::px(80), nkx::fill) {
    nkx::ui::label(ui, "&Message:");
    nkx::ui::edit(ui, "message", m_message);
}
nkx_row(ui, 28, 3) {
    nkx::ui::checkbox(ui, "&Signed", m_signed);
    if (nkx::ui::button(ui, "&Clear")) {
        new_card();
    }
    if (nkx::ui::button(ui, "&Go to Name")) {
        go_to_name(ui);
    }
}
```

A text field has no label of its own, so its mnemonic lives on the `nkx::ui::label` before it, as in a Windows
dialog. Pick letters that are unique in the window: two controls with the same letter, or a control sharing a
letter with a menu title, make one of them unreachable.

## Shortcuts with `take_key`

A **shortcut** (an "accelerator", in Windows terms) is a key combination that runs a command whether or not a menu
is open: Ctrl+N for New, F2 to jump to the name. The program declares its shortcuts once, at the top of the file:

```cpp
// Each shortcut is declared once: take_key() takes it, and the menu item shows it
constexpr nkx::ui::keys new_keys = "Ctrl+N";
constexpr nkx::ui::keys name_keys = "F2";
constexpr nkx::ui::keys upper_keys = "Ctrl+U";
```

`nkx::ui::keys` is one key with the exact modifiers held with it. A string literal is parsed **at compile time**:
`"Ctrl+Shft+N"`, `"F13"` or `"Ctrl+"` don't compile. The names are the usual ones (`Enter`, `Esc`, `Tab`, `Space`,
`Del`, `Ins`, `Backspace`, the arrows, `Home`, `End`, `PgUp`, `PgDn`, `F1` to `F12`), and any other single
character is a character key. For text known only at run time (a user's key binding), `nkx::ui::keys::parse`
returns an `std::optional`. `keys::text()` gives the combination back as a menu shows it.

Declaring the keys once and using the constant twice, in `take_key` and in the item's `.shortcut`, keeps the
menu honest: what it shows is what works.

`nkx::ui::take_key(ui, keys)` returns `true` in the frame the combination is pressed, with exactly those
modifiers, and uses the press up. A letter matches in either case; on a keyboard layout of another script
(Russian, say), Ctrl+N also matches the key where N would be. Where you call it decides who gets the key.

### Application-wide: at the frame's top level

```cpp
void build(nkx::context_ref) override {
    nkx::ui::context& ui = toolkit();
    // An application-wide shortcut: taken at the frame's top level, outside every window, it works
    // whichever window has the keyboard
    if (nkx::ui::take_key(ui, new_keys)) {
        new_card();
    }
```

Called outside every window, `take_key` takes the key **application-wide**. Ctrl+N works when the card has the
keyboard, when Notes has it, even when Notes' text field has the focus.

### One window's: guarded by `has_keyboard`

```cpp
// This window's own shortcuts: only while it has the keyboard (not while Notes is active)
if (nkx::ui::has_keyboard(ui)) {
    if (nkx::ui::take_key(ui, name_keys)) {
        go_to_name(ui);
    }
    if (nkx::ui::take_key(ui, upper_keys)) {
        m_case = upper_case; // as the View > Case > Upper Case item does
        m_last = "Upper Case (Ctrl+U)";
    }
}
```

`take_key` itself doesn't care which window is being built: it takes the key if nobody has yet. So a shortcut
that belongs to one window is guarded by `nkx::ui::has_keyboard(ui)`, which is true when the window being built
has the keyboard and no menu is open. Click Notes, and F2 stops working in the card; click the card, and it works
again. Each window shows the answer in its last line.

The other form, `has_keyboard(ui, "card")`, asks about a window by name, for a window's keys taken at the frame's
top level.

### What `take_key` leaves alone

Three rules keep shortcuts from interfering with the rest of the UI:

- **Text fields keep their keys.** While a toolkit text field has the focus, `take_key` won't take the keys the
  field edits with: typed characters, Space, Backspace, Del, the arrows, Home and End, and the Ctrl+letter
  editing shortcuts (Ctrl+A, C, V, X, Z and a few others). That is why the program uses Ctrl+U and not Ctrl+A for
  "upper case": Ctrl+A belongs to the field. Ctrl+N, F2 and Ctrl+U are not editing keys, so they work even while
  you type.
- **Modals block.** While a modal dialog is open (chapter 13), `take_key` called while building a window under it
  takes nothing.
- **First come, first served.** If two `take_key` calls ask for the same combination in one frame, the first one
  gets it. An open menu takes its keys (arrows, Enter, letters) before your code runs.

For a widget that wants all the typing, like a calculator's keypad, `take_char(ui, '+')` takes one typed
character and `next_key(ui)` hands out the frame's presses one by one.

## Focus and Tab

The **focus** is the one control that gets the keyboard: the field you type into, the button that Space presses.
The toolkit keeps it for you.

- **Tab order is build order.** Each toolkit control registers itself as it is built, so Tab goes from the name
  field to the message field, to Signed, to Clear, to Go to Name, and around again. Shift+Tab goes backwards.
  Labels are not Tab stops.
- **A click focuses** the control it hits.
- **Each window remembers its focus.** Click Notes, type, click back on the card: the card's focus is where you
  left it. Tab only moves within the window that has the keyboard.
- **A field focused from the keyboard selects its text**, so typing replaces it, as in a Windows dialog.

The focused control is drawn with a focus ring (a check box or button) or a text cursor (a field).

### Moving the focus: `set_focus`

```cpp
void go_to_name(nkx::ui::context& ui) {
    nkx::ui::set_focus(ui, "name"); // from the next frame on
    m_last = "Go to Name";
}
```

`nkx::ui::set_focus(ui, identity)` gives a control of the window being built the focus, **from the next frame
on**. The window is activated too, as if you had clicked the control. It must be called inside the window; here it
is called from the F2 shortcut, from the "Go to Name" button and from the Edit menu's item, all inside the card
window.

The identity is the control's **name**: for an `edit`, the name you gave it (`"name"`); for a button, check box or
label, its label as written, `&` included (`set_focus(ui, "&Clear")`), unless you gave it an `.identity` in its
options. A field's name must differ from its label's text, since both are focus targets.

![F2 put the focus in the name field, and "Grace" replaced the selected text](images/11-focus.png)

### Asking: `has_focus` and `has_keyboard`

```cpp
nkx_row(ui, 20, 1) {
    const char* focus = nkx::ui::has_focus(ui, "name")      ? "the name field"
                        : nkx::ui::has_focus(ui, "message") ? "the message field"
                                                            : "something else";
    nkx::label(ui, "Focus: ", focus, nkx::ui::has_keyboard(ui) ? " (keyboard here)" : "");
}
```

`has_focus(ui, identity)` is true when that control of the window being built has the focus. It takes the same
identities as `set_focus`. `has_keyboard(ui)`, as above, is about the whole window.

Two terms, then, and they nest: a window **has the keyboard** (it is the active window, and no modal or menu is
above it), and within it one control **has the focus**.

## Things to try

- Add an "Edit > &Lower Case" item with the shortcut Ctrl+L, declared once and taken once. Where must the
  `take_key` go so that it works only in the card?
- Move the `take_key(ui, name_keys)` call out of the `has_keyboard` guard. Click Notes and press F2: what happens
  to the focus, and why?
- Give the Clear button `{.disabled = m_name.empty() && m_message.empty()}` (a `button_options` field) and see it
  drop out of the Tab order while it is grayed.
- Add a second context menu on the "Last command" line, with one item that sets `m_last` back to `"(none)"`.
- Remove the `&` from `"&Message:"`. The message field can no longer be reached with Alt+M; Tab and the mouse
  still reach it.

## What's next

The card's controls were a first taste of the toolkit's focusable controls. The next chapter goes through all of
them, and the containers a dialog or a tool window is made of: lists, tabs, toolbars, status bars and splitters.

Next: [12. Dialog controls](12-dialog-controls.md).
