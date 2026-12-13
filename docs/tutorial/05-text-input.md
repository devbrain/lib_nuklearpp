# 5. Text input

In this chapter you will:

- put text fields on the screen with `nkx::edit`, over a `std::string` or a fixed `char` buffer;
- shape a field with `nkx::edit_options`: presets, filters, a length limit, password mode and focus;
- read what happened to a field from its `nkx::edit_result`;
- edit several lines of text with `nkx::text_editor`, which keeps an undo history.

The program for this chapter is [`examples/tutorial/05_text_input.cc`](../../examples/tutorial/05_text_input.cc).

![An Account window with name, port, password and command fields, and a Notes window with a multi-line editor](images/05-fields.png)

## Text fields in immediate mode

In chapter 4 every widget took one of your variables by reference: a check box a `bool`, a slider an `int` or a
`float`. A text field is the same idea with a string. You own the text; each frame `nkx::edit` draws a field
showing it, and if the user typed something this frame, it changes your string right there:

```cpp
std::string m_name;
...
nkx::edit(ctx, m_name);
```

There is no "get text" call and no "text changed" signal to connect. After the call, `m_name` already holds what
the user typed. Labels built after the field in the same frame see the new text.

What Nuklear *does* remember for you, between frames, is the state of typing itself: which field has the
keyboard, where the cursor is, what is selected. A window has at most one field with the keyboard, the
**focused** field. Clicking a field focuses it; clicking anywhere else in the window takes the keyboard away.
Because Nuklear tells fields apart by their order in the window (the first field, the second field, ...), build
your fields in the same order every frame, as you already do with other widgets.

Typing reaches the focused field of the window that is on top. Windows lower down are read-only until you click
them (chapter 2). In this program both windows have fields, and the one built last on the first frame starts on
top; that is why `build` creates the Notes window first. (Later on, `nkx::focus_window` brings a window to the
top from code; the section on giving a field the keyboard comes back to it.)

```cpp
void build(nkx::context_ref ctx) override {
    // The window built last on the first frame starts on top, with the keyboard: the account form
    notes_window(ctx);
    account_window(ctx);
}
```

## A first field over a `std::string`

```cpp
nkx_row(ctx, 28, nkx::px(90), nkx::fill) {
    nkx::label(ctx, "Name:");
    const nkx::edit_result name = nkx::edit(ctx, {.max_length = 32, .focus = m_focus_name}, m_name);
```

A field takes one cell of the row, like any widget. Here the row has two columns: a fixed 90-pixel column for
the label and the rest of the width for the field (chapter 3 explained `nkx::px` and `nkx::fill`).

`nkx::edit` has two forms for a `std::string`:

- `nkx::edit(ctx, text)`: a single-line field with the default options;
- `nkx::edit(ctx, options, text)`: the same, with an `nkx::edit_options` before the text.

The options are a plain struct, so you write only the fields you need, by name, in the order they are declared:

| Field | Default | What it does |
|---|---|---|
| `flags` | `nkx::edit_field` | The field's behavior: one line or several, selection, clipboard, Enter (see below). |
| `filter` | `nullptr` (any character) | Which characters may be typed. |
| `max_length` | none | The most bytes the text may grow to. |
| `focus` | `false` | Give this field the keyboard in this frame. |
| `password` | `false` | Show one `*` per character. |

The string grows as the user types; nothing needs to be reserved in advance. Text is **UTF-8**, and lengths
(`max_length`, `size()`) are in bytes, not characters: "Ada" is 3 bytes, "Zoë" is 4.

## A fixed buffer and a filter

```cpp
nkx_row(ctx, 28, nkx::px(90), nkx::fill) {
    nkx::label(ctx, "Port:");
    if (nkx::edit(ctx, {.filter = nkx::filter::decimal}, m_port)) {
        m_last_event = "the port changed";
    }
}
```

`m_port` is not a string but a fixed array:

```cpp
char m_port[6] = "";      // up to 5 digits and the terminating null
```

`nkx::edit` also works over fixed buffers, which never allocate: a `char[N]` or a `std::array<char, N>`, which
hold up to N - 1 bytes and stay null-terminated, or a `std::span<char>` with a separate `std::size_t` length,
for buffers that are not null-terminated (`nkx::edit(ctx, options, buffer, length)`). Use them when the text has a
natural maximum, or when it lives in a struct you write to a file. When the buffer is full, typing simply stops.

A **filter** decides, character by character, what may be typed. The wrapper names Nuklear's filters in
`nkx::filter`:

| Filter | Accepts |
|---|---|
| `nkx::filter::any` | everything (the same as no filter) |
| `nkx::filter::ascii` | ASCII characters only |
| `nkx::filter::decimal` | digits and `-` |
| `nkx::filter::floating` | digits, `.` and `-` |
| `nkx::filter::hex` | hexadecimal digits |
| `nkx::filter::oct` | octal digits |
| `nkx::filter::binary` | `0` and `1` |

In the picture at the top, the script that made it typed `80x80` into the Port field; the `x` was refused and the
field shows `8080`. A filter checks each character on its own, so `-` is accepted anywhere, and `--5` gets
through. Validate the whole text yourself when it matters (for a port, convert it with `std::from_chars` and check
the range). You can also write your own filter: any function, or lambda without captures, of the form
`[](const nk_text_edit*, nk_rune c) noexcept -> nk_bool { return c != ' '; }`. It must not throw: Nuklear's C code
calls it, and an exception can't pass through that. A filter sees what is typed, and in a multi-line field Tab's
spaces and Enter's line break (the number filters refuse both); a paste (Ctrl+V) goes in unfiltered, one more reason
to check the whole text.

## Password fields

```cpp
nkx::edit(ctx, {.max_length = 64, .password = true}, m_password);
```

With `.password = true` the field shows one star per character, while your string holds the real text. Typing,
deleting, pasting and replacing a selection all work. Copying from a password field copies the stars, as in
Windows. Password fields are single-line only.

## The result: `nkx::edit_result`

Every form of `nkx::edit` returns an `nkx::edit_result`: what happened to the field this frame.

| Field | Meaning |
|---|---|
| `changed` | The user changed the text this frame. |
| `focused` | The field has the keyboard. |
| `focus_gained` | The field got the keyboard this frame from a click (not from `.focus`, which you asked for, nor from the toolkit's Tab or `set_focus`). |
| `focus_lost` | The field lost the keyboard: to a click elsewhere, to a request (another field's `.focus`, the toolkit's Tab, `nkx::unfocus_edit`), or scrolled out of view. Told in the frame of the loss, or in the next frame when the field came before the loss in its frame (a request made after the field). |
| `committed` | Enter was pressed this frame (only with `edit_flags::commit_on_enter`). |
| `hovered`, `entered`, `exited` | The mouse is over the field, moved onto it, moved off it. |
| `bounds` | The field's cell on the screen. |
| `caret` | While the field has the keyboard, the insertion point: Nuklear's line caret (inside the text Nuklear highlights the next glyph instead; with a selection it draws none), as much of it as the field shows, in the context's coordinates. Empty otherwise, and while it is scrolled or clipped out of view. An input method's candidate window goes there: map it as you map the context to the window (its scale, a logical presentation) before giving it as SDL's text-input area. Fields in several windows can each have their window's keyboard: typing reaches the active window's, and a background window's (`window_flags::background`) unless Nuklear has made that window read-only. It does when the mouse rests on the background window while another window overlaps it: that one becomes active. The field there still reports its caret, as Nuklear still draws it. |

The result tests as `changed`, so `if (nkx::edit(ctx, m_port))` reads "if the port changed". The name field keeps
the whole result to look at two of its fields:

```cpp
    const nkx::edit_result name = nkx::edit(ctx, {.max_length = 32, .focus = m_focus_name}, m_name);
    m_focus_name = false; // a focus request is for one frame only
    if (name) {
        m_last_event = "the name changed";
    }
    if (name.focus_lost) {
        m_last_event = "done editing the name";
    }
}
```

`changed` is true in every frame the user types a character, which is right for live updates (a search box that
filters a list as you type). `focus_lost` is the moment to *validate* or *save* a value: the user clicked away or
tabbed away, done with the field. Most dialogs in Windows check a field this way, when it loses the focus, rather than at every
keystroke.

`changed` reports changes by the user only. When your code assigns to `m_name`, the field simply shows the new
text in the next frame, and `changed` stays false.

## Giving a field the keyboard

`.focus = true` gives the field the keyboard in that frame. It is a *request*, not a state: pass `true` once and
the field keeps the keyboard until the user clicks elsewhere. If you passed `true` every frame, the user could
never leave the field. The program keeps a flag that is true for one frame:

```cpp
bool m_focus_name = true; // the name field starts with the keyboard
```

It starts true, so the name field has the keyboard when the program starts, and the button sets it again:

```cpp
if (nkx::button(ctx, "Focus the name field")) {
    m_focus_name = true; // the field takes the keyboard next frame
}
```

The button comes after the field in the window, so the request is seen by the field in the next frame. That is a
sixtieth of a second later, which nobody notices.

The request gives the field its window's keyboard, but typing still reaches only the window on top. Here the
button is in the same window as the field, and clicking it has already brought that window to the top. To focus a
field in a window that may be under another, call `nkx::focus_window(ctx, name)` too (chapter 2), before that
window begins in the frame. It does nothing for a window that doesn't exist yet, so on the very first frame the
order in which windows are built still decides.

To take the keyboard away from the window's focused field from code, call `nkx::unfocus_edit(ctx)` inside the
window.

The wrapper has no Tab key navigation between fields: Nuklear doesn't have it. The toolkit adds it, together with
real keyboard focus for every control, in chapter 11.

## Flags and presets

`edit_options::flags` holds `nkx::edit_flags`, which you rarely write one by one. Start from one of the presets:

| Preset | What it is |
|---|---|
| `nkx::edit_field` | The default: one line, with selection and the clipboard. |
| `nkx::edit_simple` | One line, no selection and no clipboard. |
| `nkx::edit_box` | Several lines with a vertical scrollbar; Tab inserts a tab. Selection and the clipboard. |

and add or remove single flags with `|` and `~`:

| Flag | Effect |
|---|---|
| `commit_on_enter` | Enter sets `committed` instead of inserting a newline. |
| `shift_enter_newline` | With `commit_on_enter`, Shift+Enter still inserts a newline. |
| `read_only` | The text can be selected and copied but not changed. |
| `auto_select` | All the text is selected when the field gets the keyboard. |
| `goto_end_on_activate` | The cursor goes to the end when the field gets the keyboard. |
| `allow_tab` | Tab inserts a tab character. |
| `no_horizontal_scroll` | A single-line field doesn't scroll sideways to follow the cursor. |

The command line combines a preset and a flag:

```cpp
nkx_row(ctx, 28, nkx::fill, nkx::px(70)) {
    const auto command = nkx::edit(ctx, {.flags = nkx::edit_field | nkx::edit_flags::commit_on_enter},
                                   m_command);
    const bool run = nkx::button(ctx, "Run").clicked;
    if ((run || command.committed) && !m_command.empty()) {
        m_history.push_back(m_command);
        m_command.clear();
        m_last_event = "a command ran";
    }
}
```

Pressing Enter in the field, or clicking Run, takes the command, keeps it in the history and empties the field.
Both the field and the button are always built, and the decision is made afterwards; don't write
`if (command.committed || nkx::button(...))`, because `||` would skip building the button in the frame Enter is
pressed, and the button would flicker. The field keeps the keyboard after Enter, so the user can type the next
command at once.

`m_command.clear()` is an ordinary change to your own string, made from code; in the next frame the field shows it
empty.

## Several lines: `nkx::text_editor`

For a paragraph or a whole document, a `std::string` works with `edit_box` too. But a longer text usually wants
an undo history, and that is what `nkx::text_editor` adds. It owns its text and Nuklear's editing state:

```cpp
nkx::text_editor m_notes{"Shopping:\n- milk\n- bread\n\nCall Bob about the trip."};
```

and `nkx::edit` takes it as it takes a string:

```cpp
// edit_box: several lines, with a scrollbar, always inserting
nkx_row(ctx, 220, 1) {
    nkx::edit(ctx, {.flags = nkx::edit_box}, m_notes);
}
```

Give a multi-line field a tall row: the field fills its cell and scrolls inside it.

The editor's methods change the text from code:

| Method | What it does |
|---|---|
| `text()` | The text, as a `std::string_view` into the editor (valid until the next change). |
| `set_text(t)`, `clear()` | Replace or remove the text (recorded in the undo history, see below). |
| `undo()`, `redo()` | Undo or redo the last step. |
| `select_all()`, `cut()`, `paste(t)` | Select everything; delete the selection; insert text at the cursor. |

The Notes window wires three of them to buttons:

```cpp
nkx_row(ctx, 28, 3) {
    if (nkx::button(ctx, "Undo")) {
        m_notes.undo();
    }
    if (nkx::button(ctx, "Redo")) {
        m_notes.redo();
    }
    if (nkx::button(ctx, "Clear")) {
        m_notes.clear();
    }
}
```

and a label below the field reads the text, to show its length:

```cpp
nkx::label(ctx, m_notes.text().size(), " bytes");
```

![The Notes window after typing ", eggs" at the end of the third line](images/05-notes.png)

A few things to know about `text_editor`:

- It can't be copied or moved, because Nuklear's state inside it points to its own memory. Keep it as a member,
  as here, or behind a `std::unique_ptr`.
- The text it starts with is not in the undo history: Undo can't remove it.
- `max_length` and `password` don't apply to it (a debug build stops on them).
- The editor keeps its own undo history (Nuklear's isn't used). Undo takes back one step per click. A step is a
  run of typing, which a space, a Tab or a line break ends, as do moving the caret and any other change; a run of
  Backspaces, or of Deletes; a cut, a paste, or typing over a selection; a `set_text` or `clear()`. Undo puts the
  text back with the caret and the selection it had before; Redo puts the caret after the text it brings back, and
  either way the field scrolls to show the caret. Ctrl+Z, and Ctrl+Y or Ctrl+R (redo), do the same from the keyboard
  inside the field.
- The history keeps the last 100 steps and 1 MiB of text by default, dropping the oldest steps past either limit
  (never the newest, however long). Give the constructor an `nkx::history_limits` for other limits; `can_undo()` and
  `can_redo()` tell whether Undo and Redo would do something, to gray their buttons, and `clear_history()` empties it.
- A `std::string` field keeps no history: Ctrl+Z and Ctrl+Y do nothing in it.
- The history belongs to the editor, not to the field's focus: click elsewhere, come back, and Undo still takes
  back what you typed before.

## The keyboard inside a field

The SDL backend maps the usual keys for you: arrows, Home and End, Backspace and Delete, Ctrl+Left and Ctrl+Right
to move by words, Shift with any of them to select, Ctrl+A to select everything, and Ctrl+C, Ctrl+X and Ctrl+V for
the system clipboard (with `edit_flags::clipboard`, which every preset except `edit_simple` has). Typed text comes
from SDL's text input, so accented letters, other scripts and input methods work, and the backend turns text input
on only while a field has the keyboard.

If memory runs out while the clipboard copies or pastes, the field's `nkx::edit` call throws `std::bad_alloc` once
Nuklear has returned, and that frame changes nothing in the field: a cut whose copy failed keeps its text.

## Things to try

- Give the name field `nkx::edit_field | nkx::edit_flags::auto_select` and the text `"Your name"`. Click into it:
  the whole text is selected, ready to be typed over.
- Check the port when it loses the focus: convert `m_port` with `std::atoi` and, if it is above 65535, put
  `"65535"` back into the buffer with `std::strcpy`.
- Make the Notes field read-only while a check box "Locked" is checked: `{.flags = locked ? nkx::edit_box |
  nkx::edit_flags::read_only : nkx::edit_box}`.
- Replace `char m_port[6]` with `std::array<char, 6>`. Nothing else needs to change.
- Add a search field above the notes that shows, live, how many times its text occurs in `m_notes.text()`.

## What's next

Text fields, like every widget so far, live inside a window's rows. The next chapter shows widgets that float
above the window: drop-down menus, popups, right-click menus and tooltips.

Next: [6. Popups, menus and tooltips](06-popups-and-menus.md).
