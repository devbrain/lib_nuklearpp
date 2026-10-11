# 12. Dialog controls

In this chapter you will:

- meet the toolkit's focusable controls: labels, buttons, check boxes, radio buttons, text fields, drop-down lists
  and editable combo boxes;
- give a control a fixed **identity** when its label changes;
- show data in a list view with columns, sorting and selection;
- organize a window with tabs, a toolbar, a status bar and a splitter;
- disable controls, one at a time or a whole group.

The program for this chapter is
[`examples/tutorial/12_dialog_controls.cc`](../../examples/tutorial/12_dialog_controls.cc).

## The program

The program is a small address book in one framed window. A toolbar at the top has New, Delete and Lock. Under it,
two tabs: Contacts, a list on the left and the selected contact's details on the right, with a gap between them that
you can drag; and Settings, a little form. A status bar along the bottom tells what is selected.

![The Contacts tab: a list, and the City combo box dropped down](images/12-contacts.png)

The program is a little over 200 lines, so this chapter shows it in parts. Its data is plain C++:

```cpp
enum class channel { email, phone };

struct contact {
    std::string name{};
    std::string city{};
    int group = 0; // an index into the Group combo box's items
    channel prefers = channel::email;
    bool favorite = false;
};
```

and the window holds a `std::vector<contact> m_contacts`, a few settings, and the list's state (more on that
below).

## Toolkit controls and wrapper widgets

[Chapter 4](04-widgets.md) introduced the wrapper's widgets: `nkx::button`, `nkx::checkbox`, `nkx::edit` and so on.
The toolkit has its own versions of the controls a dialog is made of, in `nkx::ui`. They draw with the same
Nuklear style and take a row cell the same way, but they also take part in the keyboard
([chapter 11](11-menus-and-keyboard.md)): they are **Tab stops**, they show a focus ring, they react to Space or
Enter when focused, and their `&` letter is a **mnemonic**.

| Toolkit control | Wrapper widget | What the toolkit adds |
|---|---|---|
| `nkx::ui::label(ui, "&Name:")` | `nkx::label` | Its `&` letter focuses the next Tab stop. |
| `nkx::ui::button(ui, "&Apply")` | `nkx::button` | Focus, Space and Enter, mnemonic. |
| `nkx::ui::checkbox(ui, "&Favorite", value)` | `nkx::checkbox` | Focus, Space, mnemonic. |
| `nkx::ui::radio(ui, "&Email", selected, value)` | `nkx::radio` | Focus, Space, mnemonic; any enum. |
| `nkx::ui::edit(ui, "name", text)` | `nkx::edit` | Focus by Tab, click, label or `set_focus`; selects all when tabbed to. |
| `nkx::ui::combo_box(ui, "group", index, items)` | `nkx::combo` | A real drop-down list above every window, driven by the keyboard. |
| `nkx::ui::edit_combo(ui, "city", text, items)` | (none) | A text field with a drop-down list of suggestions. |

Notice the argument order. The wrapper's widgets put the value first and the label last
(`nkx::checkbox(ctx, value, "Label")`), because their label is joined from several parts. The toolkit's controls
put the label first, as a Windows dialog template does, and options last. A text field and a combo box have no
label of their own, so their first argument after the context is their **name**: their identity as a focus
target (`set_focus(ui, "name")` in chapter 11).

You can mix both kinds in one window, as this program does: plain `nkx::label` for text that needs no mnemonic,
toolkit controls for everything the user tabs through.

## Labels and text fields

```cpp
nkx_row(ui, 26, nkx::px(70), nkx::fill) {
    nkx::ui::label(ui, "&Name:");
    nkx::ui::edit(ui, "name", c->name);
}
```

The label-and-field pair is the basic line of a form. Alt+N focuses the field, because the label's mnemonic goes to
the next Tab stop. The field edits a `std::string` directly. It returns the wrapper's `edit_result`, so
`if (nkx::ui::edit(...).changed)` tells you the text changed this frame.

`nkx::ui::edit_options` has the toolkit's fields first and the wrapper's after them:

```cpp
nkx::ui::edit(ui, "password", m_password, {.password = true}); // shown as stars
```

- `.disabled`: grayed and read-only; it takes no focus.
- `.tab_stop = false`: Tab passes it by (a click still focuses it).
- `.flags`, `.filter`, `.max_length`, `.password`: as in [chapter 5](05-text-input.md).

A field focused from the keyboard (Tab, its label's letter, `set_focus`) selects its whole text, so typing replaces
it. In the picture below, Alt+W went to the password field, typing `abc` replaced the old password, and Enter
pressed Apply (the next section tells why).

## Buttons

```cpp
if (nkx::ui::button(ui, "Cl&ear")) {
    m_user.clear();
    m_password.clear();
    m_applied.clear();
}
```

A toolkit button is pressed by a click, by Space or Enter while it has the focus, or by its mnemonic (Alt+E). It
returns the wrapper's `button_result`, which tests `true` in the frame the button is pressed.

Its options, `nkx::ui::button_options`, are shared in spirit by every toolkit control:

- `.disabled`: grayed; it takes no click, key, mnemonic or focus.
- `.tab_stop = false`: Tab skips it (its mnemonic and a click still work).
- `.focus_on_click = false`: a click presses it without taking the focus, as a toolbar button behaves.
- `.identity`: see the next section.
- `.is_default`: makes it the window's **default button**, the one Enter presses, as in a Windows dialog. Enter
  presses it while no push button has the focus (a focused button takes Enter itself) and the focused control
  doesn't use Enter itself (a multi-line text field keeps Enter for its new line). Meanwhile the default look draws
  it with a heavier frame. Chapter 13's dialogs choose their default button for you.

### Identity: when a label changes

By default a control's identity, for the focus, is its label as written: `"Cl&ear"`. That is convenient, and it is
also a trap when the label changes while the program runs. Look at the Apply button:

```cpp
// The label changes with each press ("Apply 1", "Apply 2"...): a fixed identity keeps the focus on it.
// The default button: Enter in the fields above presses it
const nkx::ui::button_options apply{.is_default = true, .disabled = m_user.empty(),
                                   .identity = "apply"};
if (nkx::ui::button(ui, apply, "&Apply ", m_applies + 1)) {
    ++m_applies;
    m_applied = "Applied for " + m_user;
}
```

Three things are new here. First, the **formatted form**: the options come first, then any number of parts that are
joined into the label, as `nkx::label` joins its parts. A string literal's `&` marks the mnemonic; an `&` in other
parts (a user's name, say) is shown as a plain `&`, so data never creates a mnemonic by accident.

Second, `.identity = "apply"`. Without it, pressing the button would change its label from "Apply 1" to "Apply 2",
which is a different identity: as far as the toolkit could tell, the focused button vanished and a new one appeared,
and the focus would be lost. With a fixed identity, the button keeps the focus however its label changes. Press it
with Space a few times and the focus ring stays. (To focus it from code, use the identity: `set_focus(ui,
"apply")`.)

Third, `.is_default = true`: Apply is the Settings page's default button. Type in the user name or the password
field and press Enter, and Apply is pressed, as OK is in a Windows dialog. Tab to Clear, and Enter presses Clear
instead: a focused button takes Enter itself.

Check boxes, radio buttons and labels have an `.identity` too, for the same reason, and for two controls whose
labels are the same in one window (an identity must be unique among a window's focus targets).

## Check boxes and radio buttons

```cpp
nkx_row(ui, 24, nkx::px(70), nkx::fill, nkx::fill) {
    nkx::label(ui, "Prefers:");
    // A radio group over an enum: each button sets c->prefers to its value
    nkx::ui::radio(ui, "&Email", c->prefers, channel::email);
    nkx::ui::radio(ui, "&Phone", c->prefers, channel::phone);
}
nkx_row(ui, 24, nkx::px(70), nkx::fill) {
    nkx::label(ui, "");
    nkx::ui::checkbox(ui, "&Favorite", c->favorite);
}
```

`checkbox(ui, label, value)` flips a `bool`: by a click, by Space while focused, or by its mnemonic.
`radio(ui, label, selected, value)` sets `selected` to `value`. The basic form takes an `int`; a template form
takes any enum (or another integer type), as here with `channel`. Both return the wrapper's `widget_result`, whose
`changed` is set in the frame the value changed.

(The empty `nkx::label` just fills the first column, so the check box lines up with the fields above.)

A checked box shows a square mark, and the selected radio button a dot, both in the text's color. A theme
([chapter 8](08-style.md)) or a control painter can change their looks.

## Drop-down lists and editable combo boxes

```cpp
nkx_row(ui, 26, nkx::px(70), nkx::fill) {
    nkx::ui::label(ui, "C&ity:");
    // Type a city, or drop the list down and choose one
    nkx::ui::edit_combo(ui, "city", c->city, {"Berlin", "Lisbon", "Paris", "Rome", "Tokyo"});
}
nkx_row(ui, 26, nkx::px(70), nkx::fill) {
    nkx::ui::label(ui, "&Group:");
    // Only chooses: the items are fixed
    nkx::ui::combo_box(ui, "group", c->group, {"Family", "Friends", "Work"});
}
```

Windows has two kinds of combo box, and so does the toolkit:

- **`combo_box`** is a **drop-down list**: it only chooses among its items. It edits an `int`, the chosen item's
  index. A click, Alt+Down or F4 drops the list; Up and Down move in it, Enter chooses, Escape closes. With the list
  closed and the box focused, Up, Down, Home and End choose directly.
- **`edit_combo`** is an **editable combo box**: a text field with a button. It edits a `std::string`. You can type
  anything; the list offers suggestions, and choosing one puts it into the text. "London" isn't in the list, and
  that's fine.

The dropped list belongs to the toolkit's popup layer, like a menu: it is drawn above every window and isn't
clipped by the window or the pane it comes from. `combo_options` sets `.disabled`, `.tab_stop` and
`.visible_rows` (the list's height in rows).

### `string_list`: lists of strings without copies

The items are an `nkx::ui::string_list`. It is a view, like `std::string_view`, and accepts a braced list of
literals (as here), a `std::vector<std::string>`, an array or a span, without copying anything. Like a
`string_view`, it must not outlive what it views: pass it straight to the call, and don't store a `string_list`
made from a braced list.

## The list view

```cpp
nkx_ui_list(ui, "list", m_list, static_cast<int>(m_contacts.size()),
            {.columns = {{"Name", 0}, {"City", 90}, {"Fav", 30}}}) {
    for (const int i : nkx::ui::visible_rows(ui)) { // only the rows that show
        const contact& c = m_contacts[static_cast<std::size_t>(i)];
        if (nkx::ui::list_row(ui, i, {c.name, c.city, c.favorite ? "*" : ""}).activated) {
            nkx::ui::set_focus(ui, "name"); // a double click or Enter: edit it
        }
    }
}
```

`nkx_ui_list(ui, name, state, row_count, options)` is a **list view** with a header: a table of rows like the
right side of Windows Explorer. Its body builds the rows, and only the rows that are visible:
`nkx::ui::visible_rows(ui)` gives their indices. A list of a hundred thousand rows costs a screenful per frame.

- `list_options::columns` gives each column a title and a width in pixels (0: a share of what the fixed columns
  leave; here Name takes what City and Fav leave, and grows with the pane). Without columns, the list has one
  column and no header. `.height` is the list's height (0: the rest of the space), `.row_height` a row's.
- `list_row(ui, row, cells)` draws one row, a text per column. It reports `clicked`, `activated` (a double click,
  or Enter on the focused row), `selected`, `hovered` and `bounds`.

The list is focusable as a whole. Click it or Tab to it, and Up, Down, Home, End and the page keys move the
selection; Enter activates the row.

### The list's state

```cpp
nkx::ui::list_state m_list; // the list's selection and sorting, kept by us
```

A list remembers things between frames: the selection, the row the keyboard is on, column widths dragged in the
header, the sort column. That is its `list_state`. You can let the toolkit keep it (leave out the state argument:
`nkx_ui_list(ui, "list", count, options)`, and read it with `nkx::ui::list_state_of(ui, "list")`), or keep it
yourself, as this program does, so the rest of the program can read it easily:

```cpp
/// The selected contact, or null
contact* selected() {
    if (m_list.selection.empty() ||
        m_list.selection.front() >= static_cast<int>(m_contacts.size())) {
        return nullptr;
    }
    return &m_contacts[static_cast<std::size_t>(m_list.selection.front())];
}
```

`selection` is a sorted vector of row indices. This list selects one row at a time; with
`list_options::multi = true`, Ctrl+click and Shift+click select several, as in Explorer. `select_only(row)` selects
a row from code, as New does.

### Sorting

```cpp
// The list sorts nothing itself: a header click sets sort_changed, and the application sorts
if (m_list.sort_changed) {
    const bool by_city = m_list.sort_column == 1;
    std::ranges::stable_sort(m_contacts, [&](const contact& a, const contact& b) {
        const std::string& x = by_city ? a.city : a.name;
        const std::string& y = by_city ? b.city : b.name;
        return m_list.sort_ascending ? x < y : y < x;
    });
    m_list.selection.clear();
}
```

The list doesn't own your data, so it can't sort it. A click on a header sets `sort_column`, flips
`sort_ascending` on a second click, draws an arrow, and sets `sort_changed`. The program sorts its vector when it
sees `sort_changed`, before building the list. (It clears the selection, which pointed at row numbers that now
hold other contacts.)

## Tabs

```cpp
// The tab bar keeps its current tab under its name; the page below shows that tab's content
const int tab = nkx::ui::tab_bar(ui, "tabs", {"&Contacts", "&Settings"});
// The page takes what is left above the status bar
const float page_height = nkx::remaining_height(ui) - nkx::ui::status_bar_height(ui);
nkx_ui_tab_page(ui, "page", {.height = page_height}) {
    if (tab == 0) {
        contacts_page(ui);
    } else {
        settings_page(ui);
    }
}
```

A tab control is two pieces:

- `nkx::ui::tab_bar(ui, name, labels)` draws the tabs and returns the current one. The toolkit keeps the current
  tab under the bar's name; `nkx::ui::tab_state_of(ui, "tabs")` reads or sets it (New uses it to switch back to
  Contacts). Another form, `tab_bar(ui, name, current, labels)`, uses your own `int` instead.
- `nkx_ui_tab_page(ui, name, options)` is the framed page under the bar. Its body is whatever you build for the
  current tab: here, a plain `if`.

The tabs' `&` letters select them (Alt+S shows Settings), Ctrl+Tab and Ctrl+Shift+Tab step through them, and the
bar itself is a Tab stop where Left and Right step.

The page's height deserves a look. A status bar sits at the window's bottom, so the page must leave room for it:
`nkx::remaining_height(ui)` is the room left in the window, and `nkx::ui::status_bar_height(ui)` is what the status
bar will take.

## The toolbar

```cpp
nkx_ui_toolbar(ui) {
    if (nkx::ui::tool_button(ui, "New", {.tooltip = "Add a contact"})) {
        m_contacts.push_back({.name = "New contact"});
        m_list.select_only(static_cast<int>(m_contacts.size()) - 1);
        nkx::ui::tab_state_of(ui, "tabs") = 0; // show the Contacts tab
        nkx::ui::set_focus(ui, "name");
    }
    if (nkx::ui::tool_button(ui, "Delete", {.disabled = selected() == nullptr || m_locked})) {
        m_contacts.erase(m_contacts.begin() + m_list.selection.front());
        m_list.selection.clear();
    }
    nkx::ui::tool_separator(ui);
    // A toggle: drawn pressed while it is on
    if (nkx::ui::tool_button(ui, "Lock", {.checked = m_locked, .tooltip = "Lock the details"})) {
        m_locked = !m_locked;
    }
}
```

`nkx_ui_toolbar` lays its buttons out left to right in a strip (28 pixels tall by default; `{.height = 32}`
changes it). `tool_button` takes a text or an image (`struct nk_image`) and these options:

- `.disabled`: grayed; it can't be clicked. Delete is grayed while nothing is selected.
- `.checked`: drawn pressed, for a toggle such as Lock.
- `.tooltip`: text shown while the mouse rests on it.
- `.width`: its width; by default, the text's width plus padding, or square for an image.

`tool_separator` adds a divider between groups.

Toolbar buttons are **not** focusable: clicking New doesn't take the focus from the field you were typing in, as on
the desktop. That is why the New button can put the focus where it wants with `set_focus`: it moves the focus to
the new contact's name, with "New contact" selected, ready to be typed over.

## The status bar

```cpp
// The status bar is the window's last widget: it sits at the bottom
nkx_ui_status_bar(ui) {
    const contact* c = selected();
    nkx::ui::status_section(ui, c != nullptr ? "Selected: " + c->name : std::string("No selection"));
    nkx::ui::status_section(ui, std::to_string(m_contacts.size()) + " contacts", 110);
    nkx::ui::status_section(ui, m_locked ? "Locked" : "Editable", 80);
}
```

`nkx_ui_status_bar` puts a bar along the window's bottom, so it must be the window's last widget. Each
`status_section(ui, text, width)` adds a section, left to right. A width of 0 (the default) shares what the fixed
sections leave: the first section here takes all the room the other two don't.

## The splitter

```cpp
// Two panes side by side; drag the gap between them
nkx_ui_splitter(ui, "split", {.initial = 0.45f, .scrollbars = false}) {
    nkx_ui_pane(ui) {
        contact_list(ui);
    }
    nkx_ui_pane(ui) {
        contact_details(ui);
    }
}
```

A **splitter** divides its space into two **panes** with a gap between them that the mouse drags. The body declares
exactly two `nkx_ui_pane`s, the first and the second; each is a scrolling area of its own where you build rows as in
a window.

`splitter_options` has the `.direction` (`split::horizontal`, side by side, the default, or `split::vertical`,
one above the other), the `.height` (0: the rest of the window), the first pane's `.initial` share (0.45 here),
`.min_pane`, the `.gap`'s thickness, and `.scrollbars`. Here the left pane holds a list that scrolls by itself, so the
panes need no scroll bars of their own.

The toolkit keeps the dragged share under the splitter's name; `nkx::ui::splitter_state_of(ui, "split")` reads or
sets it, to save it with the rest of the window's layout.

## Disabling controls

![The details locked: every control grayed](images/12-locked.png)

There are two ways to disable a control. One at a time, by its options:

```cpp
// Disabled by its own option: grayed, read-only, skipped by Tab
nkx::ui::edit(ui, "folder", m_folder, {.disabled = !m_remember});
```

Or a whole group at once, with the wrapper's `nkx_disabled` scope ([chapter 8](08-style.md)):

```cpp
// Every control inside is grayed and takes no input while the toolbar's Lock is on
nkx_disabled(ui, m_locked) {
```

The toolkit's controls respect both. A disabled control is grayed, ignores the mouse, and also drops out of the
keyboard: Tab skips it, its mnemonic does nothing, and it never shows the focus. A disabled drop-down list doesn't
open.

![Settings: Remember me turned off grays the folder; the password shows stars; Enter pressed the default button, Apply](images/12-settings.png)

## Things to try

- Make the list select several rows with `.multi = true` in its options, and make Delete remove all of them (erase
  from the back, so the indices stay right).
- Give the City column a width of 0 too, and see Name and City share what Fav leaves.
- Add a third tab, "&About", with a wrapped label. Which key selects it?
- Make the splitter vertical, the list above the details.
- Count how many contacts are favorites, and show it in a fourth status section.

## What's next

These controls are what dialogs are made of. The next chapter puts them in **modal** windows, with OK and Cancel
buttons, Enter and Escape, message boxes, and a ready-made file selector.

Next: [13. Dialogs](13-dialogs.md).
