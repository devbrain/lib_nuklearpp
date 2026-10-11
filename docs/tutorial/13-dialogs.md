# 13. Dialogs

In this chapter you will:

- learn what a **modal** window is, and open one with `nkx_ui_modal`;
- build a **dialog** with OK and Cancel, where Enter and Escape do what Windows users expect;
- start a dialog with the focus in the right field (`initial_focus`), and gray OK until the input is valid;
- ask "Save changes?" with a **message box**;
- let the user pick a file with the toolkit's **file selector**.

The program for this chapter is [`examples/tutorial/13_dialogs.cc`](../../examples/tutorial/13_dialogs.cc).

## The program

The program is a bare document window: a text box, a status line, and a menu bar whose items open every kind of
dialog the toolkit has.

| Menu item | What opens |
|---|---|
| File > New, Exit, or the window's close button, with unsaved changes | A message box: "Save the changes?" |
| File > Open... | The file selector. |
| Edit > Rename... | A dialog with a field, OK and Cancel. |
| Edit > Find... | A dialog with buttons of its own, that stays open. |
| Help > About... | A plain modal window. |

![Typing made the document dirty; Ctrl+N asks before throwing it away](images/13-save-changes.png)

The program is about 260 lines; this chapter shows it in parts.

## Modal windows

A **modal** window takes the whole application's input while it is open. The windows under it see no clicks, no
wheel, no hover and no keys, until the modal closes. That is what dialogs are on the desktop: while "Save changes?"
is up, you can't type in the document behind it.

The toolkit's modals are framed windows (chapter 10) with a dialog frame: a caption, usually a close button, no
sizing border. They open centered in the work area unless you give them a `.position`, and the user can move them by
the caption. A few rules to remember:

- **Modals are built at the frame's top level, after the windows**, not inside another window. The program's
  `build` shows the order:

  ```cpp
  void build(nkx::context_ref) override {
      nkx::ui::context& ui = toolkit();
      document_window(ui);
      // Modals belong at the frame's top level, after the windows
      save_changes_box(ui);
      open_dialog(ui);
      rename_dialog(ui);
      find_dialog(ui);
      about_box(ui);
  }
  ```

  A menu item, inside the document window, only *opens* a dialog by setting a flag. The dialog itself is built
  further down, every frame while the flag is set.
- **Modals stack.** If a modal opens another one (a dialog asking a question), the newer one is on top and gets the
  input; the older one waits.
- **The click that opens a modal is not its click.** A modal ignores the mouse clicks of the frame it opened in, so
  the click on a menu item can't also press a button that happens to appear under the mouse.

## A plain modal: About

```cpp
void about_box(nkx::ui::context& ui) {
    // A plain modal, in the name form (open_modal() opened it); Escape and its close button close it
    nkx_ui_modal(ui, "About", {.size = {300, 150}, .title = "About Chapter 13"}) {
        nkx_row(ui, 60, 1) {
            nkx::label_wrap(ui, "A tutorial program: modals, dialogs, message boxes and a file selector.");
        }
        nkx_row(ui, 28, nkx::fill, nkx::px(80), nkx::fill) {
            nkx::label(ui, "");
            if (nkx::ui::button(ui, "OK")) {
                nkx::ui::close_modal(ui, "About");
            }
            nkx::label(ui, "");
        }
    }
}
```

`nkx_ui_modal(ui, name, options)` runs its body while the modal is open, as `nkx_ui_window` does for a window. The
name is the modal's identity in the whole application, and its title unless `.title` says otherwise.

Who decides whether it is open? There are two forms, and you choose one per modal:

- **The bool form**, `nkx_ui_modal(ui, "Delete", m_delete_open, options)`: open while your `bool` is true. Closing
  it (its close button, Escape, Alt+F4) sets the `bool` to false.
- **The name form**, as here: the toolkit keeps the flag. `nkx::ui::open_modal(ui, "About")` opens it, from
  anywhere; `nkx::ui::close_modal(ui, "About")` closes it; `nkx::ui::is_modal_open(ui, "About")` asks. The Help menu
  does the opening:

  ```cpp
  if (nkx::ui::menu_item(ui, "&About...")) {
      nkx::ui::open_modal(ui, "About"); // the name form: the toolkit keeps the open flag
  }
  ```

The name form suits a modal that the code opening it doesn't own; the bool form, one whose state you keep anyway.

`modal_options` has:

- `.size`: the outer size when it opens; or `.client_size`, the size of the area inside its frame;
- `.title`, `.position`, `.movable`, `.system_box`;
- `.closable` (true by default): a close button, Alt+F4 and Escape close it. A modal that isn't closable ignores
  Escape, and must be closed by its own buttons;
- `.initial_focus`: see below.

![The About modal; its only button has the focus](images/13-about.png)

When a modal opens, its first Tab stop gets the focus: here the OK button, so Space or Enter presses it.

## A dialog: Rename

A **dialog** is a modal with OK-and-Cancel manners: `nkx_ui_dialog` takes the same forms and options as
`nkx_ui_modal`, and adds what Enter and Escape mean.

```cpp
void rename_dialog(nkx::ui::context& ui) {
    // A dialog shown while m_rename_open is true; it starts with the focus in the title field
    nkx_ui_dialog(ui, "Rename", m_rename_open, {.client_size = {300, 80}, .initial_focus = "title"}) {
        nkx_row(ui, 26, nkx::px(50), nkx::fill) {
            nkx::ui::label(ui, "&Title:");
            nkx::ui::edit(ui, "title", m_new_title);
        }
        nkx_row(ui, 10, 1) {} // a little room above the buttons
        // OK is grayed (and Enter does nothing) while the title is empty; Escape is Cancel
        if (const auto pressed = nkx::ui::dialog_buttons(ui, {{"OK", m_new_title.empty()}, {"Cancel"}})) {
            if (*pressed == 0) {
                m_title = m_new_title;
                m_status = "Renamed.";
            }
            m_rename_open = false; // the application closes the dialog when it has its answer
        }
    }
}
```

![The Rename dialog: the title field was focused, its text selected, and typing replaced it](images/13-rename.png)

### Editing a copy

The menu item that opens the dialog copies the title first:

```cpp
if (nkx::ui::menu_item(ui, "&Rename...")) {
    m_new_title = m_title; // the dialog edits a copy: Cancel leaves the title alone
    m_rename_open = true;
}
```

The field edits `m_new_title`, not `m_title`. OK copies it back; Cancel just closes. This is the usual shape of a
dialog in immediate mode: the dialog's controls edit *working copies*, and the answer decides what happens to them.
(Editing `m_title` directly would rename the window as you type, and Cancel couldn't undo it.)

### `dialog_buttons`

`nkx::ui::dialog_buttons(ui, labels, options)` lays out a row of buttons centered in the dialog, all the same width,
and returns the index of the button pressed this frame, if any (a `std::optional<int>`). It takes care of the keys:

- **Enter presses the default button**: the first one, unless `dialog_buttons_options::default_index` says
  otherwise. It is the dialog's Enter, wherever the focus is in it: in the title field, Enter means OK. (A focused
  button takes Enter itself first, as on Windows: Tab to Cancel and Enter presses Cancel.)
- **Escape presses the cancel button**: the last one, unless `.cancel_index` says otherwise.
- Each button is a toolkit button: Tab reaches it, Space presses it when focused, and an `&` letter works.

The labels can be a plain list, `dialog_buttons(ui, {"OK", "Cancel"})`, or a list of `dialog_button`, as here,
where the second field disables a button: `{"OK", m_new_title.empty()}` is OK, grayed while the title is empty.
A disabled default button doesn't answer Enter either, so an empty title can't be confirmed from the keyboard.

Note what `dialog_buttons` does *not* do: close the dialog. It reports the answer, and the program closes the
dialog itself with `m_rename_open = false` (or `close_modal` in the name form). That leaves room for a dialog that
checks the input and stays open when it is wrong.

### Escape and the close button

In a dialog, Escape goes to the cancel button. If nothing in the dialog answers Escape (no cancel button), a
closable dialog closes, setting its `bool` to false. The close button and Alt+F4 always just close it. Either way,
your code sees the flag become false; there is no "cancelled" event to handle separately.

This program sets `.escape_quits = false` in its `examples::app` configuration, so that Escape with no dialog open
doesn't quit the program:

```cpp
// Escape belongs to the dialogs here: it never quits the program
chapter_app()
    : app({.title = "Chapter 13: dialogs", .width = 720, .height = 480, .escape_quits = false}) {
}
```

(Escape reaches the toolkit through `context::key_escape()`, which `examples::app` calls; in your own loop, call it
on an Escape press.)

### `initial_focus`

`.initial_focus = "title"` focuses the control with that identity when the dialog opens: the title field, with its
text selected so typing replaces it. Without it, a modal starts on its first Tab stop, which in this dialog is also
the field; in a dialog whose first control is a check box or a list, you will want to name the field the user
types into. The identity is the one `set_focus` takes (chapter 11). It applies each time the dialog opens.

## Buttons of your own: Find

`dialog_buttons` covers the usual row at the bottom. A dialog whose buttons stand elsewhere, like Windows' Find
dialog with its buttons on the right, lays them out itself, names its default button and asks for Escape
explicitly:

```cpp
void find_dialog(nkx::ui::context& ui) {
    // A dialog with buttons of its own: Enter finds the next match and leaves the dialog open
    nkx_ui_dialog(ui, "Find", m_find_open, {.size = {360, 110}, .initial_focus = "what"}) {
        nkx_row(ui, 26, nkx::px(80), nkx::fill, nkx::px(90)) {
            nkx::ui::label(ui, "Fi&nd what:");
            nkx::ui::edit(ui, "what", m_find_what);
            // The default button: Enter presses it, unless another button has the focus
            if (nkx::ui::button(ui, "Find &Next", {.is_default = true})) {
                find_next();
            }
        }
        nkx_row(ui, 26, nkx::px(80), nkx::fill, nkx::px(90)) {
            nkx::label(ui, "");
            nkx::label(ui, m_found);
            if (nkx::ui::button(ui, "Close") || nkx::ui::dialog_escape(ui)) {
                m_find_open = false;
            }
        }
    }
}
```

- `.is_default = true` makes "Find Next" the window's **default button** (chapter 12): Enter presses it while no
  other button has the focus and the focused control doesn't use Enter itself. It is drawn with a heavier frame
  meanwhile. `dialog_buttons` does the same for its default button.
- `nkx::ui::dialog_escape(ui)` is true when Escape reached this dialog, and uses it up, so the dialog doesn't also
  close by it.
- For a dialog where Enter should do something that isn't a button, `nkx::ui::dialog_enter(ui)` is true when Enter
  was pressed for this dialog (it is the top modal, and no focused button took the Enter), and uses the press up.

So "Find Next" is pressed by a click, by Alt+N (or plain N, when the field doesn't have the focus: in a modal, plain
letters work as mnemonics), and by Enter. Enter here *doesn't* close the dialog: you can press it again and again
to find the next match, as in the picture, where the second Enter found the second "the". Tab to Close, though, and
Enter presses Close: a focused button takes Enter itself, as on Windows.

![The Find dialog after pressing Enter twice](images/13-find.png)

## Message boxes: "Save changes?"

A **message box** is the smallest dialog: an icon, a message, and a row of standard buttons, sized to fit its text.
It is one function call, made every frame while the question is being asked:

```cpp
void save_changes_box(nkx::ui::context& ui) {
    if (m_after_asking == then_do::nothing) {
        return; // not asking: don't call it at all
    }
    // Called every frame while asking; it returns the answer in the frame a button is pressed
    if (const auto answer = nkx::ui::message_box(ui, "save changes", "Save the changes to \"" + m_title + "\"?",
                                                 {.title = "Chapter 13",
                                                  .icon = nkx::ui::message_icon::question,
                                                  .buttons = nkx::ui::message_buttons::yes_no_cancel})) {
        const then_do action = m_after_asking;
        m_after_asking = then_do::nothing;
        if (*answer == nkx::ui::message_answer::cancel) {
            m_status = "Cancelled.";
            return;
        }
        if (*answer == nkx::ui::message_answer::yes) {
            m_status = "Saved (pretend).";
        }
        m_dirty = false;
        run(action);
    }
}
```

`nkx::ui::message_box(ui, name, text, options)` shows the box as long as you keep calling it, and returns an empty
`std::optional` while it waits. In the frame a button is pressed, it returns the answer, a `message_answer`; then
you stop calling it, and it is gone. Its options:

- `.title`: the caption's text;
- `.icon`: `none`, `info`, `question`, `warning` or `error`;
- `.buttons`: `ok`, `ok_cancel`, `yes_no`, `yes_no_cancel` or `retry_cancel`.

Its keys are Windows': Enter presses the first button (Yes), Escape presses Cancel (or No when there is no Cancel,
or OK when OK is alone), and Y and N choose directly, as Yes and No have mnemonics.

### Asking before an action

The question interrupts something the user asked for: New, Open or Exit. The program remembers that something in
`m_after_asking`, and carries it out once the answer is in:

```cpp
/// Runs `action` now, or after asking about unsaved changes
void ask_then(then_do action) {
    if (m_dirty) {
        m_after_asking = action;
    } else {
        run(action);
    }
}
```

Yes saves, then runs the action; No runs the action without saving; Cancel forgets it. (Saving here only clears the
"modified" flag; chapter 16 writes files for real.)

The window's close button goes through the same path. A framed window's close is only *reported*, in
`window_state::closed` (chapter 10), so the program can ask first:

```cpp
// The close button asks first, as Exit does
if (m_document.closed) {
    ask_then(then_do::quit);
}
```

This pattern, "remember the action, ask, then act", is how an immediate-mode program asks questions. There is no
blocking call that waits for the answer: the frame loop must keep running to draw the box.

## The file selector

```cpp
void open_dialog(nkx::ui::context& ui) {
    // A whole dialog: a directory list, a name field, file types, OK and Cancel. It reopens where it was.
    if (const auto path = nkx::ui::file_selector(ui, "open", m_open_shown,
                                                 {.title = "Open",
                                                  .filters = {{"Text files", "*.txt;*.md"},
                                                              {"All files", "*"}}})) {
        std::ifstream in(*path, std::ios::binary);
        m_text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        m_title = path->filename().string();
        m_dirty = false;
        m_status = "Opened " + path->string();
    }
}
```

`nkx::ui::file_selector(ui, name, open, options)` is a complete Open dialog built from the toolkit's parts: a path
bar with an Up button, a sortable list of the directory (directories first, in brackets), a name field, a file type
drop-down, OK and Cancel. Double-click a directory (or press Enter on it) to enter it; double-click a file, or name
one and press OK, to choose it.

![The file selector](images/13-open.png)

Like a message box, you call it every frame; it shows while `open` is true. In the frame a file is chosen, it
returns the path (a `std::filesystem::path`) and sets `open` to false. Cancel, Escape and the close button set
`open` to false and return nothing.

`file_selector_options`:

- `.title`: "Open" by default; "Save As" for saving.
- `.filters`: file types for the drop-down, each a label and patterns separated by `;` (`"*.txt;*.md"`). Typing a
  pattern such as `*.cc` into the name field and pressing OK filters the list by it.
- `.must_exist = false`: a name that doesn't exist can be chosen, for Save As.
- `.directories_only`: choose a directory instead of a file.
- `.start`, `.root`: where it opens the first time, and a directory it can't go above.
- `.size`: its size when it opens.

It remembers its directory under its name, so it reopens where the user left it. It only reads directories; it never
writes, renames or deletes anything.

## Keys while a modal is open

The document window takes its shortcuts inside the window, guarded by `has_keyboard`:

```cpp
// The window's shortcuts; while a dialog is open, this window takes no keys at all
if (nkx::ui::has_keyboard(ui)) {
    if (nkx::ui::take_key(ui, new_keys)) {
        ask_then(then_do::new_document);
    }
```

While a modal is open, a window under it has no keyboard, and `take_key` called while building it takes nothing
anyway. So Ctrl+O can't open a second file selector over the Find dialog. Keys taken at the frame's top level, on
the other hand, are application-wide (chapter 11): if you take a shortcut there, check `nkx::ui::any_modal_open(ui)`
first when it shouldn't work over a dialog.

## Things to try

- Turn Rename's `dialog_buttons` into `{"&OK", "&Cancel"}` and try Alt+O, then O alone while the focus is on a
  button.
- Make Rename refuse a title longer than 20 characters: keep the dialog open, and show a message in a label.
- Add File > Save As..., a second file selector with `.title = "Save As"` and `.must_exist = false`, that sets the
  window's title to the file's name.
- Give the About modal `.closable = false` and check that Escape no longer closes it.
- Ask "Delete all the text?" with a `yes_no` message box and the `warning` icon, from an Edit menu item.

## What's next

With menus, controls and dialogs you can build most desktop tools. The next chapter adds the bigger widgets that
such tools show their data in: trees, property grids and icon views.

Next: [14. Trees, property grids and icon views](14-trees-grids-icons.md).
