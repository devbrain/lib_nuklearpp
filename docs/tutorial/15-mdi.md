# 15. MDI

In this chapter you will:

- put child windows inside a framed window with an **MDI area** (`nkx_ui_mdi`, `nkx_ui_child`);
- keep the list of documents in your own data and let the area follow it with `sync`;
- give the frame a Window menu: Cascade, Tile, Arrange Icons and the list of open documents;
- see a maximized child move its controls into the frame's menu bar, and its title into the frame's caption;
- use the MDI keys (Ctrl+F6, Ctrl+F4) and take your own shortcuts while a child has the keyboard.

The program for this chapter is [`examples/tutorial/15_mdi.cc`](../../examples/tutorial/15_mdi.cc).

## Windows inside a window

**MDI**, the Multiple Document Interface, is how Windows 3.1's Program Manager and File Manager, and many editors
since, show several documents in one application window. The application's main window (the **frame**) has a menu
bar and a gray **workspace**; each document is a **child window** inside the workspace. Children move, size,
minimize and maximize like ordinary windows, but they stay inside the workspace, which clips them, and one of them is
the **active child**, the one with the brighter caption.

The toolkit gives you the workspace as a scope in a window's body, `nkx_ui_mdi`, and each child as a scope inside it,
`nkx_ui_child`. A child is framed exactly like a top-level framed window ([chapter 10](10-framed-windows.md)): it
takes the same `window_options` and has a `window_state`, but its bounds are relative to the area.

![Three documents cascaded in the Documents window, the Window menu open](images/15-window-menu.png)

## The documents are yours

As always, the application keeps its data, and the GUI shows it. Here the data is a list of documents:

```cpp
// The application's documents: the MDI area shows one child window for each
struct document {
    int key;            // the child's identity in the area
    std::string title;
    std::string text;
};
```

Each document has a `key`, which becomes its child's identity (an `nkx::id`, as for the tree nodes of
[chapter 14](14-trees-grids-icons.md)). Titles may repeat or change; the key doesn't.

The area's state, `nkx::ui::mdi_state`, is a member too:

```cpp
nkx::ui::mdi_state m_area;   // the children's places, their order, the active one: the application's
```

It holds each child's window state (where it is, whether it is minimized or maximized), the **order** of the
children from back to front, and which one is active. Because it is the application's, a program can save and restore
its layout. (Without a state argument, `nkx_ui_mdi(ui, "area", options)` keeps one under the name, reached with
`nkx::ui::mdi_state_of(ui, "area")`.)

## The area and its children

The frame is a framed window with a menu bar row. Its body is the menu bar, then the area, which takes the rest of
the window:

```cpp
nkx_ui_window(ui, "documents", m_frame,
              {.title = title, .buttons = buttons, .menu_bar = true, .sizable = true}) {
    menu_bar(ui);
    area(ui, ctx);
}
```

The area builds its children inside `nkx_ui_mdi`, one `nkx_ui_child` each:

```cpp
using nkx::ui::caption_buttons;
constexpr auto buttons = caption_buttons::close | caption_buttons::minimize | caption_buttons::maximize;
nkx_ui_mdi(ui, "area", m_area, {.background = nkx::color(96, 96, 104)}) {
    // Built back to front, in the area's order
    for (const nkx::id child : m_area.order()) {
        document* d = find(child);
        if (d == nullptr) {
            continue;
        }
        nkx_ui_child(ui, child, {.title = d->title, .buttons = buttons, .system_box = true,
                                 .sizable = true, .minimize = nkx::ui::on_minimize::icon}) {
            nkx_row(ui, nkx::remaining_height(ui), 1) {
                nkx::edit(ctx, {.flags = nkx::edit_box}, d->text);
            }
        }
        // A child's close (its button, its system menu, Ctrl+F4) is only reported: the application
        // decides what it means
        if (m_area.window(child).closed) {
            close_document(child);
        }
    }
}
```

Three rules make this work:

- **Build the children in `m_area.order()`**, directly from that span. The order is back to front, so the child on
  top is built (and painted) last. Clicking a child brings it to the top, but the order never changes while the
  area is being built: whatever changes it is recorded and applied when the `nkx_ui_mdi` scope ends, and shows from
  the next frame. That's why iterating over `order()` while building is safe.
- **A child's body is its client area.** It runs while the child is shown and not minimized; here it is a text box
  over the document's text, as tall as the child ([chapter 5](05-text-input.md)).
- **Closing is reported, not done.** The close button, the system menu's Close and Ctrl+F4 set the child's
  `window_state::closed`, which you read through `m_area.window(child)`. The application decides: here it removes the
  document. (A real editor would first ask about unsaved changes: [chapter 16](16-notepad.md) does.)

`mdi_options` are given each time the area is built: `background` (the workspace's color; by default the window's
shows), `height` or `bounds` (by default the area takes the rest of the window), `menu_bar` (where a maximized
child's controls go; by default the frame's menu bar row) and `ctrl_tab` (let Ctrl+Tab cycle the children too).

## sync: the area follows your list

Who opens a child when the user chooses File > New? You could call `m_area.open(id)`, and `m_area.forget(id)` when a
document goes away. But the application already has the list of documents, so it is simpler to hand the whole list to
the area every frame:

```cpp
// The area follows the application's list: new documents are opened, removed ones forgotten
std::vector<nkx::id> ids;
for (const document& d : m_documents) {
    ids.emplace_back(d.key);
}
m_area.sync(ids);
```

`sync` opens the children it doesn't know yet (on top, active, at the next cascade position) and forgets the ones
your list no longer has. So New only adds a document, and Close only removes one:

```cpp
void new_document() {
    const int key = m_next++;
    m_documents.push_back({key, "Untitled " + std::to_string(key), "Document " + std::to_string(key) + "\n"});
}

/// Removes the document: the area stops building its child, and the next sync() forgets it
void close_document(nkx::id child) {
    std::erase_if(m_documents, [&](const document& d) { return nkx::id(d.key) == child; });
}
```

`close_document` may run in the middle of the loop over `order()` (when a child's close is read): that's fine, since
`find` looks each child up again and skips the ones whose document is gone.

## Commands

`mdi_state` has **commands** that change the area: `open`, `close` (hide a child but keep its state, until `open`),
`forget`, `activate`, `next` and `previous` (cycle the active child), `minimize`, `maximize`, `restore`, and the
layout commands `cascade`, `tile` and `arrange_icons`. Called outside the area's scope, most act at once; inside
it, they are recorded and applied when the scope ends. The layout commands need the area's size, so they always
wait for the area's next end. That's why the constructor can already ask for a layout, before there is any area on the
screen. The program starts with its three documents cascaded, as Windows does:

```cpp
m_area.cascade(); // a layout command: applied when the area next ends (it needs the area's size)
```

| Command | What it does |
|---|---|
| `cascade()` | Stacks the shown children from the top left, each a caption lower and to the right, three quarters of the area's size. |
| `tile(mode)` | Fills the area with the shown children: `tile_mode::grid` (the default), `rows` or `columns`. |
| `arrange_icons()` | Moves the minimized children's icons to their slots along the area's bottom. |

The Window menu is a list of these commands, and the shortcuts of Windows 3.1's File Manager (Shift+F5, Shift+F4):

```cpp
nkx_ui_menu(ui, "&Window") {
    if (nkx::ui::menu_item(ui, "&Cascade", {.shortcut = cascade_keys})) {
        m_area.cascade();
    }
    if (nkx::ui::menu_item(ui, "&Tile", {.shortcut = tile_keys})) {
        m_area.tile();
    }
    if (nkx::ui::menu_item(ui, "Tile &Side by Side")) {
        m_area.tile(nkx::ui::tile_mode::columns);
    }
    if (nkx::ui::menu_item(ui, "&Arrange Icons")) {
        m_area.arrange_icons();
    }
    // A separator and the children, numbered, the active one checked
    nkx::ui::mdi_window_list(ui, m_area);
}
```

`nkx::ui::mdi_window_list` adds what every MDI Window menu ends with: a separator and the children, numbered `&1`
to `&9`, the active one checked. Choosing one activates it (and restores it if it was minimized). You can see it in
the picture at the top of the chapter.

The children were made with `.minimize = nkx::ui::on_minimize::icon`: minimized, a child becomes an icon at the
bottom of the area, which a double click restores and a click opens its system menu. "Arrange Icons" lines the icons
up again after the user has dragged them around.

![Untitled 1 minimized to an icon at the bottom of the area, the other two cascaded again with Shift+F5](images/15-icon.png)

The icon's title wraps under it, on up to two lines, as Windows 3.1's icon titles do. Cascade and Tile arrange only
the children that are shown; the icon keeps its place.

## A maximized child

Click a child's maximize button: it fills the area, and, as in every MDI application, its system box and its caption
buttons move into the frame's menu bar, and its title joins the frame's.

![Untitled 2 maximized: its title in the caption, its buttons in the menu bar](images/15-maximized.png)

Two small calls make this happen. The frame's title comes from `mdi_title`, which returns "Documents - [Untitled 2]"
while a child is maximized and "Documents" otherwise:

```cpp
// The frame's title shows the maximized child's: "Documents - [Untitled 2]"
const std::string title = nkx::ui::mdi_title(m_area, "Documents");
```

And the menu bar gets its options from `mdi_menubar`, which leaves room at the bar's left for the child's system box
while one is maximized:

```cpp
// mdi_menubar leaves room at the bar's left for a maximized child's system box
nkx_ui_menubar(ui, nkx::ui::mdi_menubar(m_area, {})) {
```

The area knows where the bar is because the frame was made with `.menu_bar = true`; the controls go into that row
(or into `mdi_options::menu_bar`, if you give one). Maximization follows the active child: with one child maximized,
activating another (Ctrl+F6, or the Window menu) maximizes that one instead, as Windows does.

## The keyboard

The area brings the MDI keys with it, in the active window:

| Keys | What they do |
|---|---|
| Ctrl+F6, Shift+Ctrl+F6 | Activate the next / previous child. |
| Ctrl+F4 | Close the active child (sets its `closed`). |
| Alt+- (Alt and minus) | Open the active child's system menu. |

So the File menu's Close only shows "Ctrl+F4" in its label, after a tab; the key itself is already the area's. The
menu item does the same as the key, through the application's own `close_document`:

```cpp
// Ctrl+F4 is the area's own key: the item only shows it
if (nkx::ui::menu_item(ui, "&Close\tCtrl+F4", {.disabled = m_area.active().empty()})) {
    close_document(m_area.active());
}
```

`m_area.active()` is the active child, empty when there is none: then Close is grayed.

The program's own shortcuts (Ctrl+N, Shift+F5, Shift+F4) need care. When you type in a document, the keyboard is in
that child, not in the frame. So instead of asking "does the window being built have the keyboard?" inside the frame,
as [chapter 11](11-menus-and-keyboard.md) did, the program asks at the frame's top level, before the window, with the
window's name:

```cpp
// The window's shortcuts, taken at the frame's top level: the keyboard may be in one of its children,
// and has_keyboard(ui, name) counts those as the window's
if (nkx::ui::has_keyboard(ui, "documents")) {
    shortcuts(ui);
}
```

`has_keyboard(ui, name)` is true when the window `name` or one of its MDI children has the keyboard, the window isn't
minimized to an icon, and no menu is open. The form without a name, called inside the frame's body, would answer for
the frame's own controls only (a field in a toolbar, say), not for its children: that is why the program asks by name.

## Each child is its own

Each child keeps its own state for the toolkit's widgets: a list, a tab bar or a splitter built in two children under
the same name is two widgets, one per child, and the text fields of different children are told apart, so the
keyboard's focus stays in the field you clicked. If you use Nuklear's own trees or groups
(`nkx_tree`, `nkx_group`) inside children, give them `nkx::ui::raw_seed(ui)` or `nkx::ui::raw_name(ui, name)`, since
Nuklear keys their state by the window, which the children share.

To declare something for a child outside its body (an application's own system menu for it, say), open a
`nkx::ui::child_scope(ui, m_area, child)` after the area: inside it, names mean what they mean in that child's body.

## Things to try

- Start with the children tiled instead of cascaded. Then add a "Tile &Horizontally" item with
  `tile(nkx::ui::tile_mode::rows)`.
- Save the layout: on Exit, print each child's `m_area.window(child).bounds` and `show`. To restore one at start-up,
  call `m_area.insert(child, state)` for each child, bottom first, before the first frame.
- Show the number of open documents and the active child's title (`m_area.title(m_area.active())`) in a status bar
  under the area. (Give the area a `height` so the status bar has room:
  `nkx::remaining_height(ui) - nkx::ui::status_bar_height(ui)`.)
- Add a File menu item that opens a "Clipboard" child that has no close button, a fixed size (`.sizable = false`)
  and minimizes by collapsing to its caption (`on_minimize::collapse`).

## What's next

You have now seen every part of the toolkit this tutorial covers. The last chapter puts them together in one small,
complete application: [16. Putting it together: a notepad](16-notepad.md).
