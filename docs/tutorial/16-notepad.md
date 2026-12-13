# 16. Putting it together: a notepad

In this chapter you will:

- build a small but complete application, a notepad, from the parts the earlier chapters introduced;
- open and save real files through the toolkit's file selector;
- ask "Do you want to save the changes?" before New, Open or Exit would lose the text, and continue the command once
  it is answered;
- give a text editor menus, a toolbar and shortcuts for undo and the clipboard;
- show the cursor's line and column, and the number of lines, in a status bar.

The program for this chapter is [`examples/tutorial/16_notepad.cc`](../../examples/tutorial/16_notepad.cc). It is
longer than the others (about 450 lines), so this chapter shows its important parts and points back to the chapter
that explained each one. Read the file alongside.

![The notepad, a line typed, the Edit menu open](images/16-notepad.png)

## What it does

It is the Windows Notepad you know, in a smaller version:

- **File**: New (Ctrl+N), Open... (Ctrl+O), Save (Ctrl+S), Save As... (Ctrl+Shift+S), Exit (Alt+F4);
- **Edit**: Undo, Redo, Cut, Copy, Paste, Delete, Select All, with the usual keys;
- **Help**: About Notepad (F1);
- a toolbar with the most used commands, grayed when they can't apply;
- the caption shows the file's name, with a `*` while the text has unsaved changes;
- a status bar with the last thing that happened, the cursor's line and column, and the number of lines;
- New, Open, Exit, the window's close button and the SDL window's own close button all ask about unsaved changes
  first.

## The shape of the program

The whole application state is a handful of members:

```cpp
std::unique_ptr<nkx::text_editor> m_editor = std::make_unique<nkx::text_editor>(welcome);
std::optional<std::filesystem::path> m_path;  // the file the text came from; none: "Untitled"
bool m_dirty = false;                          // changed since it was opened or saved
bool m_refocus = true;                         // give the text field the keyboard in the next frame
action m_pending = action::none;               // the command waiting for "save changes?"
bool m_asking = false;
bool m_opening = false;
bool m_saving_as = false;
bool m_about = false;
std::string m_error;
std::string m_status = "Ready";
nkx::ui::window_state m_frame;
```

There is nothing else: no widget objects, no signals. Each frame, `build` describes the UI from these variables, as
every program in this tutorial has done since [chapter 1](01-first-window.md):

```cpp
void build(nkx::context_ref) override {
    nkx::ui::context& ui = toolkit();
    // Application-wide shortcuts, taken at the frame's top level (chapter 11); not while a dialog is up
    if (!nkx::ui::any_modal_open(ui)) {
        shortcuts(ui);
    }
    main_window(ui);
    // The modals come after the windows (chapter 13)
    dialogs(ui);
}
```

Three parts, in the order the toolkit wants them ([chapter 9](09-toolkit.md)): keys taken at the top level, the
windows, then the modals. Each dialog is a `bool` (or a string, for the error box): set it to true and the dialog is
built from the next frame on, until it is answered.

## The main window

The notepad is one framed window ([chapter 10](10-framed-windows.md)) that fills the SDL window. It is maximized from
the start, so it fills the toolkit's work area, which `examples::app` keeps equal to the SDL window's size: resize
the SDL window and the notepad follows.

```cpp
m_frame.show = nkx::ui::show_state::maximized; // the notepad fills the SDL window
```

The caption is built every frame from the state, so it is always right:

```cpp
const std::string title = (m_path ? m_path->filename().string() : std::string("Untitled")) +
                          (m_dirty ? "*" : "") + " - Notepad";
// A framed window with a menu bar row (chapter 10), maximized to the work area: the whole SDL window
nkx_ui_window(ui, "notepad", m_frame, {.title = title, .menu_bar = true, .movable = false}) {
    menu_bar(ui);
    toolbar(ui);
    editor(ui);
    status_bar(ui);
}
// Its close button and Alt+F4 are only reported (chapter 10)
if (m_frame.closed) {
    request(action::exit);
}
```

The body reads like the window looks, top to bottom: menu bar, toolbar, text, status bar. Remember from chapter 10
that a framed window's close button (and Alt+F4) only *reports* the close in `window_state::closed`; the program
decides what it means. Here it means "exit, after asking", the same as File > Exit.

## Menus and shortcuts

The menu bar uses the toolkit's menus with mnemonics, shortcut texts and grayed items
([chapter 11](11-menus-and-keyboard.md)). Each shortcut is declared once, at the top of the file:

```cpp
constexpr nkx::ui::keys new_keys = "Ctrl+N";
constexpr nkx::ui::keys open_keys = "Ctrl+O";
constexpr nkx::ui::keys save_keys = "Ctrl+S";
constexpr nkx::ui::keys save_as_keys = "Ctrl+Shift+S";
constexpr nkx::ui::keys help_keys = "F1";
```

The menu items show them with `.shortcut`, and `shortcuts()` takes them at the frame's top level, so they work
wherever the keyboard is:

```cpp
if (nkx::ui::take_key(ui, new_keys)) {
    request(action::new_file);
}
```

and, in the File menu:

```cpp
if (nkx::ui::menu_item(ui, "&New", {.shortcut = new_keys})) {
    request(action::new_file);
}
```

`build` skips `shortcuts()` while a modal is open (`nkx::ui::any_modal_open`): Ctrl+O in the middle of the "save
changes?" question shouldn't open a second dialog.

The Edit menu is different. Its keys (Ctrl+Z, Ctrl+X, Ctrl+C, Ctrl+V, Ctrl+A, Del) are the text field's own: the SDL
backend hands them straight to the focused text field, which undoes, cuts, copies and pastes by itself. So the Edit
items only *show* the keys, with a tab in the label, and do the same work when chosen with the mouse:

```cpp
// The text field takes Ctrl+Z, Ctrl+X... itself: these items show the keys and do the same
const bool selection = has_selection();
if (nkx::ui::menu_item(ui, "&Undo\tCtrl+Z")) {
    edited([&] { m_editor->undo(); });
}
```

(Redo is Ctrl+Y, as on Windows; Ctrl+R works too.) Cut, Copy and Delete are grayed while nothing is selected, and
Paste while the clipboard is empty.

## The text

### A text editor with an undo history

The text is an `nkx::text_editor` edited by a multi-line field ([chapter 5](05-text-input.md)). Unlike a field over a
`std::string`, a `text_editor` owns its text and keeps an undo history, which is what a notepad needs:

```cpp
const float height = nkx::remaining_height(ui) - nkx::ui::status_bar_height(ui);
nkx_row(ui, height, 1) {
    // (`focus` gives it the keyboard back after a command from the menus or the toolbar)
    const nkx::edit_result r =
        nkx::edit(ui, {.flags = nkx::edit_box, .focus = std::exchange(m_refocus, false)}, *m_editor);
    if (r.changed) {
        m_dirty = true;
    }
}
```

The row takes all the height between the toolbar and the status bar. `r.changed` is true in a frame the user changed
the text, and sets `m_dirty`. `.focus` gives the field the keyboard: once at the start (`m_refocus` starts true) and
after each command from the menus or the toolbar, so the user can go on typing.

The history records the user's changes, typing in the middle of the text included (tutorial 5 lists its steps and
its limits), and it survives the field losing the keyboard: click a menu or outside the text, come back, and Ctrl+Z
still undoes what you typed before.

### A new text, a new editor

New and Open don't replace the text in the editor, which would make the new file's text undoable back into the old one
(unless `clear_history()` emptied the history too). They make a new editor, which starts with no history, the caret
at the end of its text and the view at the top. A `text_editor` can't be copied or moved, hence the
`std::unique_ptr`:

```cpp
/// A new editor for a new text: its undo history starts empty (the editor isn't copyable, hence the pointer)
void reset(std::string_view text, std::optional<std::filesystem::path> path) {
    m_editor = std::make_unique<nkx::text_editor>(text);
    m_path = std::move(path);
    m_dirty = false;
    m_refocus = true;
}
```

### Changes from the menus

A command from the Edit menu or the toolbar changes the text through the editor's functions (`undo`, `redo`, `cut`,
`paste`). The field's `changed` doesn't see those (it reports the user's typing), so the program compares the text
before and after:

```cpp
/// A change made from a menu or the toolbar: the text is changed, and the field gets the keyboard back
template<typename Change>
void edited(Change&& change) {
    const std::string before(m_editor->text());
    std::forward<Change>(change)();
    if (m_editor->text() != before) {
        m_dirty = true;
    }
    m_refocus = true;
}
```

### The clipboard

The field's own Ctrl+C, Ctrl+X and Ctrl+V go through SDL's clipboard (the backend connects them). The menu
commands use the same clipboard with SDL's functions. `text_editor::cut()` only deletes the selection, so Cut copies
first:

```cpp
// The clipboard is SDL's (the text field's Ctrl+C, Ctrl+X and Ctrl+V use it too)
void copy() {
    (void)SDL_SetClipboardText(selected_text().c_str());
    m_refocus = true;
}

void cut() {
    copy();
    edited([&] { m_editor->cut(); });
}
```

The selection is in Nuklear's state, which `m_editor->native()` gives for what the wrapper doesn't cover (here, and
for the cursor in the status bar): `select_start` and `select_end`, counted in characters (UTF-8 glyphs), not
bytes; `selected_text()` converts them to byte offsets with a small helper, `byte_offset`, before taking the
substring.

## Toolbar and status bar

The toolbar ([chapter 12](12-dialog-controls.md)) repeats the most used commands. Its buttons don't take the
keyboard's focus, which matters here: clicking Undo leaves the text field with the keyboard.

```cpp
if (nkx::ui::tool_button(ui, "Save", {.disabled = !m_dirty, .tooltip = "Save (Ctrl+S)"})) {
    (void)save();
}
```

The status bar is the window's last row, with three sections: the message (taking what is left), the cursor's
position and the line count:

```cpp
// The window's last row (chapter 12): what happened, where the cursor is, how long the text is
const position p = where(m_editor->text(), m_editor->native().cursor);
nkx_ui_status_bar(ui) {
    nkx::ui::status_section(ui, m_status);
    nkx::ui::status_section(ui, "Ln " + std::to_string(p.line) + ", Col " + std::to_string(p.column), 120);
    nkx::ui::status_section(ui, std::to_string(p.lines) + (p.lines == 1 ? " line" : " lines"), 90);
}
```

`where` walks the text once each frame, counting newlines before the cursor. That is the immediate-mode habit at
work again: rather than keep a line counter up to date through every kind of edit, compute what you show from the
data, every frame. For a notepad's text that costs next to nothing.

## "Do you want to save the changes?"

This is the one part of the program with a little logic of its own. New, Open and Exit all throw the current text
away, so each goes through `request`, which asks first if there is something to lose:

```cpp
/// Runs a command that would drop the text, after asking if the text has changes
void request(action a) {
    if (m_dirty) {
        m_pending = a;
        m_asking = true;
    } else {
        run(a);
    }
}
```

In an immediate-mode GUI a question can't block and return its answer: the message box is built frame after frame,
until a button is pressed. So the command is **parked** in `m_pending` while the question is up, and run when the
answer comes. The question is a message box ([chapter 13](13-dialogs.md)), built while `m_asking` is true:

```cpp
if (const auto answer = nkx::ui::message_box(ui, "save changes", text,
                                             {.title = "Notepad",
                                              .icon = nkx::ui::message_icon::warning,
                                              .buttons = nkx::ui::message_buttons::yes_no_cancel})) {
    m_asking = false;
    switch (*answer) {
        case nkx::ui::message_answer::yes:
            if (save()) {
                run(std::exchange(m_pending, action::none));
            } // (else Save As is up: the command runs once it saves)
            break;
        case nkx::ui::message_answer::no:
            run(std::exchange(m_pending, action::none));
            break;
        default:
            m_pending = action::none; // Cancel: nothing happens
            break;
    }
}
```

![The save changes question, Yes, No and Cancel](images/16-save-changes.png)

- **No** runs the parked command at once.
- **Cancel** (or Escape) drops it.
- **Yes** saves first. If the text has a file, `save` writes it and the command runs. If it is still "Untitled",
  `save` opens Save As and returns false, and the command stays parked: it runs when Save As has written the file,
  and is dropped if Save As is cancelled.

That last case is the reason for parking: two dialogs in a row (the question, then Save As), and the command after
both. `std::exchange(m_pending, action::none)` reads the parked command and clears it in one go, so it can't run twice.

### Saving and Save As

```cpp
/// Saves to the file the text came from; without one, opens Save As and returns false
bool save() {
    if (!m_path) {
        m_saving_as = true;
        return false;
    }
    return write(*m_path);
}
```

Open and Save As are the toolkit's file selector ([chapter 13](13-dialogs.md)), one call each, every frame, shown
while its `bool` is true. Save As differs from Open by `.must_exist = false`, so a new name can be typed:

```cpp
if (m_saving_as) {
    if (const auto path = nkx::ui::file_selector(ui, "save as", m_saving_as,
                                                 {.title = "Save As", .filters = filters,
                                                  .must_exist = false})) {
        if (write(*path)) {
            run(std::exchange(m_pending, action::none));
        }
    } else if (!m_saving_as) {
        m_pending = action::none; // cancelled: so is the command that waited for it
    }
}
```

The selector returns the chosen path in the frame OK is pressed (and sets `m_saving_as` to false). If instead
`m_saving_as` turned false without a path, the user cancelled. Each selector remembers its own directory, so Open and
Save As each reopen where they were last.

![Save As, with a name typed](images/16-save-as.png)

`write` and `load` are plain `std::ofstream` and `std::ifstream`. When one fails it sets `m_error`, and the error
message box shows it until OK is pressed: the same pattern again, a variable that says "show this".

### Every way out asks

Exit is reachable four ways, and they all go through `request(action::exit)`: File > Exit, the window's close button,
Alt+F4 (both reported in `m_frame.closed`), and the SDL window's own close button. That last one is not the toolkit's:
SDL reports it to the application object, and `examples::app` would quit at once. The notepad overrides that:

```cpp
/// The SDL window's close button: ask first, as File > Exit does (examples::app would quit at once)
void on_quit_requested() override {
    request(action::exit);
}
```

Only `run(action::exit)` finally calls `quit()`. The constructor also turns off `examples::app`'s "Escape quits"
(`.escape_quits = false`), which suits a demo but not an editor.

## The chapters it came from

| Part of the notepad | Chapter |
|---|---|
| The frame loop, state in your own variables | [1](01-first-window.md) |
| Rows, `remaining_height` | [3](03-layout.md) |
| The multi-line field over a `text_editor` | [5](05-text-input.md) |
| The toolkit's context, the order of a frame | [9](09-toolkit.md) |
| The framed, maximized window, its menu bar row, `closed` | [10](10-framed-windows.md) |
| Menus, mnemonics, shortcuts, `take_key` | [11](11-menus-and-keyboard.md) |
| Toolbar, status bar | [12](12-dialog-controls.md) |
| Message boxes, the file selector | [13](13-dialogs.md) |

## Things to try

- Ask before overwriting: in Save As, when the chosen file exists (`std::filesystem::exists`), park the path and ask
  "Replace it?" with a Yes/No message box before writing.
- Add a "Recent files" submenu to File (`nkx_ui_submenu`, chapter 11) that keeps the last four paths opened or saved.
- Add Format > Font... with a dialog (`nkx_ui_dialog`) that picks the text's size from a combo box, and apply it
  with a font from chapter 7 around the text field.
- Turn the notepad into an MDI editor with chapter 15: one child per document, each with its own `text_editor`,
  path and dirty flag, and the "save changes?" question asked for each child that is closed.
- Show the selection's length in the status bar while there is one.

## What's next

That's the end of the tutorial. You have seen the wrapper, which makes Nuklear pleasant from C++, and the toolkit,
which adds what desktop applications need. From here, the [API reference and the examples](README.md)
cover everything this tutorial left out: the gallery shows almost every widget, and the Windows 3.1 and Windows 95
playgrounds show how far the toolkit's painters can take its look.
