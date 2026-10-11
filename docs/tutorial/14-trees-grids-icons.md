# 14. Trees, property grids and icon views

In this chapter you will:

- show a nested model in a **tree view**, built from nested node scopes, and read its selection and activation;
- give tree nodes identities of your own, so that renaming an item keeps it selected;
- edit the selected item's fields in a **property grid**, with typed rows in collapsible sections;
- show the same items in an **icon view**, and keep its selection in step with the tree's.

The program for this chapter is
[`examples/tutorial/14_trees_grids_icons.cc`](../../examples/tutorial/14_trees_grids_icons.cc).

These three widgets are the toolkit's answer to three classic desktop views: Explorer's folder tree on the left,
Visual Studio's "Properties" panel, and a folder shown as large icons. All three follow the rules you met in
[chapter 9](09-toolkit.md): your data stays in your variables, the toolkit keeps only what it has to (what is
expanded, what is selected), and what happened is reported in result fields you read after the call.

![The Explorer window with a tree and a property grid, and the Shapes window with icons](images/14-explorer.png)

## The model

The program edits a small drawing: a list of layers, each holding shapes. This is the application's own data, plain
C++ with no GUI types in it:

```cpp
enum shape_kind : int { circle, square, triangle };

struct shape {
    int key;          // stable: the tree and the icon view identify the shape by it, not by its name
    std::string name;
    int kind;
    bool visible;
    int x, y;
    float scale;
};

struct layer {
    std::string name;
    std::vector<shape> shapes;
};
```

Each shape has a `key`, a number that never changes and is unique in the drawing. Names can change (the user renames
shapes in the property grid) and can repeat (two layers may both have a "Tree"), so a name is a poor way to tell
shapes apart. You'll see the key at work in the tree and the icon view.

The shapes get small pictures: three 32 × 32 textures, a circle, a square and a triangle, drawn into RGBA pixels by
`icon_pixels` and uploaded in `setup` with `nkx::sdlpp::texture::from_pixels`, as in [chapter 7](07-drawing.md).
`teardown` releases them before the renderer goes. The helper `icon(kind)` returns the texture's `nk_image`, or none
if the texture couldn't be made.

## The window: a splitter, a status bar

The Explorer window holds a splitter (from [chapter 12](12-dialog-controls.md)) with the tree on the left and the
property grid on the right, and a status bar under them:

```cpp
nkx_ui_window(ui, "explorer", m_explorer, {.title = "Explorer", .sizable = true, .min_size = {300, 200}}) {
    const float height = nkx::remaining_height(ui) - nkx::ui::status_bar_height(ui);
    nkx_ui_splitter(ui, "split", {.height = height, .initial = 0.45f, .scrollbars = false}) {
        nkx_ui_pane(ui) {
            outline(ui);
        }
        nkx_ui_pane(ui) {
            properties(ui);
        }
    }
    nkx_ui_status_bar(ui) {
        nkx::ui::status_section(ui, m_status);
    }
}
```

The panes have no scroll bars of their own (`.scrollbars = false`) because the tree and the grid each scroll by
themselves, and each takes the rest of its pane's height.

## Trees

### Nodes are nested scopes

A tree is a scope, `nkx_ui_tree`, and each node is a scope inside it, `nkx_ui_tree_node`. A node's body holds its
children, and it runs only while the node is **expanded**. So you write the tree the way your model is nested:

```cpp
nkx_ui_tree(ui, "outline", m_tree) {
    nkx_ui_tree_node(ui, "Drawing", {.initially_expanded = true}) {
        for (const layer& l : m_layers) {
            // A layer's identity is its label under "Drawing": fine while layers keep their names
            nkx_ui_tree_node(ui, l.name, {.initially_expanded = true}) {
                for (const shape& s : l.shapes) {
                    // A shape's identity is its key, so renaming it keeps it selected
                    nkx_ui_tree_node(ui, s.name, {.icon = icon(s.kind), .leaf = true, .identity = s.key}) {}
                }
            }
        }
    }
}
```

There are no node objects to create or delete. A shape added to the model shows in the tree in the next frame,
because the next frame's loop builds it; a shape removed is simply not built any more. And since the body of a
collapsed node doesn't run, a tree of thousands of items costs only what is expanded on the screen.

The `nkx_ui_tree` scope lays out one row of the window: a bordered panel that scrolls when the nodes don't fit. Its
height is `tree_options::height`, by default 0, which means "the rest of the window" (here: of the pane). You can
pass options after the state, `nkx_ui_tree(ui, "outline", m_tree, {.height = 200})`, including a `row_height`.

The node's options (`tree_node_options`) are:

| Field | Meaning |
|---|---|
| `icon` | A picture drawn before the label. |
| `leaf` | The node has no children: no expander, never expanded. |
| `initially_expanded` | Expand it the first time the tree sees it; after that, the user's choice holds. |
| `identity` | The node's identity, given by you (see below). |

A leaf still needs a body, even an empty one: note the `{}` after the shape's node. The macro opens a scope, and a
scope needs its braces.

### What the tree keeps

The toolkit remembers, between frames, which nodes are expanded and which one is selected. That is a
`nkx::ui::tree_state`:

- `expanded`: the set of expanded nodes (use `is_expanded(node)` and `expand(node, open)` rather than the set);
- `selected`: the selected node's identity, empty when none is;
- `activated`: the node activated in this frame (double-clicked, or Enter pressed on it), empty otherwise.

Here the state is the application's (`m_tree`, a member), passed to the tree after its name. That lets the program
read and change it anywhere, before or after the tree, and even set it up in the constructor:

```cpp
m_tree.selected = 2; // the tree's state is the application's: it starts on the Sun
```

Without a state argument, `nkx_ui_tree(ui, "outline")`, the toolkit keeps one for you under the tree's name in the
window, and `nkx::ui::tree_state_of(ui, "outline")` reaches it (from inside the same window).

### Identities

The tree must recognize a node from one frame to the next, to know that the "Sun" built now is the "Sun" that was
selected a frame ago. By default a node's identity is made from its parent's identity and its own label:
`nkx::ui::tree_node_id(parent, label)`. "Background" under "Drawing" is

```cpp
nkx::ui::tree_node_id(nkx::ui::tree_node_id({}, "Drawing"), "Background")
```

(the `{}` is the empty identity: no parent, a node at the top). That works well for labels that are fixed and
unique among their siblings, like the layers here.

For the shapes it doesn't: rename "Tree" to "Oak tree" and its identity would change, so it would lose its
selection (and, if it had children, its expanded state). So each shape node gets its key as its identity,
`.identity = s.key`. `nkx::id` takes any integer (0 included) or a name. The tree's `selected` and `activated` then
hold that key as given, which makes finding the shape easy:

```cpp
[[nodiscard]] shape* find(nkx::id node) {
    if (node.empty()) {
        return nullptr;
    }
    for (layer& l : m_layers) {
        for (shape& s : l.shapes) {
            if (node == nkx::id(s.key)) {
                return &s;
            }
        }
    }
    return nullptr;
}
```

Test for "nothing selected" with `selected.empty()`, never by comparing with 0: 0 is a valid key.

### Events

`activated` is reset when the tree's scope opens and set while it is built, so read it after the scope ends:

```cpp
// Read the events after the tree's scope: a double click or Enter on a shape shows or hides it
if (shape* s = find(m_tree.activated)) {
    s->visible = !s->visible;
    m_status = s->name + (s->visible ? " shown" : " hidden");
}
```

`find` returns null for the empty identity and for the layers' identities, so activating a layer does nothing here.

### Mouse and keyboard

The tree behaves as Windows' tree views do:

- a click on a row selects it; a click on its expander (the small triangle) expands or collapses it and leaves the
  selection alone; a double click selects, activates, and expands or collapses;
- the tree is a Tab stop. With the focus, Up, Down, Home and End move the selection; Right (or `+`) expands the
  selected node, or goes to its first child if it is already expanded; Left (or `-`) collapses it, or goes to its
  parent; Enter activates it. A selection moved by the keys is scrolled into view.

## Property grids

### Rows over your variables

A property grid shows name and value pairs, one per row, the value in an editor that fits its type. It is a scope,
`nkx_ui_property_grid`, with optional sections, `nkx_ui_property_section`, and rows, `nkx::ui::property_row`, that
edit your variables in place:

```cpp
nkx_ui_property_grid(ui, "properties", {.name_ratio = 0.4f}) {
    nkx_ui_property_section(ui, "Shape") {
        if (nkx::ui::property_row(ui, "Name", s->name)) {
            m_status = "Renamed to " + s->name;
        }
        nkx::ui::property_row(ui, "Kind", s->kind, {"Circle", "Square", "Triangle"});
        nkx::ui::property_row(ui, "Visible", s->visible);
    }
    nkx_ui_property_section(ui, "Placement") {
        nkx::ui::property_row(ui, "X", s->x, {0, 640, 1});
        nkx::ui::property_row(ui, "Y", s->y, {0, 480, 1});
        nkx::ui::property_row(ui, "Scale", s->scale, {0.1f, 4.0f, 0.1f});
    }
    nkx_ui_property_section(ui, "About") {
        (void)nkx::ui::property_text(ui, "Layer", layer_of(s->key));
        (void)nkx::ui::property_text(ui, "Key", std::to_string(s->key));
    }
}
```

The overload you call picks the editor:

| Your variable | The row's editor |
|---|---|
| `std::string&` | a text field |
| `bool&` | a check box (no label: the row's name is its label) |
| `int&`, `float&` or `double&` with a `{min, max, step}` range | a number field: drag it, click its arrows, or click and type |
| `int&` with a list of strings | a drop-down list; the int is the index of the choice |
| any other integer or floating-point type, with a range | a number field too (through the int or double row) |
| (no variable) `property_text(ui, name, text)` | read-only text |

Each row returns a `nkx::widget_result` that tests true in the frame the user changed the value, as the wrapper's
widgets do ([chapter 4](04-widgets.md)). The Name row uses it to update the status bar. The read-only row has its own
function name, `property_text`, so that passing a `const std::string` to `property_row` by mistake doesn't compile
into a row that silently can't be edited.

Every editor is one of the toolkit's controls, so the grid takes part in the keyboard: Tab goes from row to row, and a
focused number field steps its value with the arrow keys. The second picture was made that way: a click on "Tree"
in the tree, Tab to move to the Name row (a text field focused from the keyboard has its text selected, so typing
replaces it), and "Oak tree" typed. The tree and the icon view show the new name in the same frame, because they read
the same `std::string`; and because the shape's tree identity is its key, it stays selected.

![The Tree shape renamed Oak tree, the Placement section closed](images/14-rename.png)

### Sections

A section is a header row that the user clicks to open or close it; its body runs only while it is open, like a tree
node's. In the picture the "Placement" section is closed. Sections may be nested; the rows inside are indented one
step per section.

What a grid remembers is only which sections are closed, a `nkx::ui::property_grid_state`. As with trees, you can
pass your own after the name, or let the toolkit keep it under the name (`property_grid_state_of(ui, name)`).

### Rows have identities too

A row's identity combines the grid's name, its section's title and the row's name. So two sections may both have an
"X" row, but two rows named "X" in one section would be the same row. Notice that the grid shows whichever shape is
selected, with the same row names for all of them: that is fine, since each frame the rows simply edit the variables
you pass in that frame.

The grid's options (`property_grid_options`) are its `height` (0: the rest of the window, or pane), `name_ratio`
(the share of the width the names take) and `row_height`.

### Nothing to show

Not every selection is a shape: the user can select a layer, or nothing. A grid is only one way to fill a pane, and
the program shows a hint instead:

```cpp
shape* s = find(m_tree.selected);
if (s == nullptr) {
    nkx_row(ui, 20, 1) {
        nkx::label(ui, "Select a shape in the tree.");
    }
    return;
}
```

## Icon views

### Items and the call

An icon view shows items as pictures with a title under each, on a grid (like a folder in "Large icons" view) or at
positions of their own (like a desktop). Its items are `nkx::ui::icon_item` values, which you make every frame from
your model:

```cpp
std::vector<nkx::ui::icon_item> items;
std::vector<int> keys;
for (const layer& l : m_layers) {
    for (const shape& s : l.shapes) {
        items.push_back({.title = s.name, .icon = icon(s.kind)});
        keys.push_back(s.key);
    }
}
```

An item's `title` is a `std::string_view`, and the view copies it when it lays the items out, so the strings only
need to live through the call. Besides `icon`, an item can have a `selected_icon` (drawn while it is selected), an
`overlay` (drawn over the icon, as a shortcut's arrow) and a `position` (for the positioned arrangement).

The view itself is one function call:

```cpp
nkx::ui::icon_view(ui, "icons", m_view, items, {.cell = {80, 70}});
```

`"icons"` is its identity in the window (for the keyboard's focus), `m_view` its state, a `nkx::ui::icon_view_state`
kept by the application. This form takes the next row of the window, as tall as `options.height` (0: the rest of
the window). Another form takes a rectangle on the screen instead, `icon_view(ui, name, state, items, bounds,
options)`, and two more let the toolkit keep the state under the name (`icon_view_state_of(ui, name)`).

The most useful `icon_view_options` are:

| Field | Meaning |
|---|---|
| `arrangement` | `icon_arrangement::rows` (the default: filled row by row, scrolls vertically), `columns` (column by column, scrolls horizontally) or `positioned` (each item at its `position`). |
| `cell` | A grid cell's size, in pixels. |
| `icon_size` | The icon's side (icons are square), 32 by default. |
| `wrap` | Titles wrap at spaces onto several lines (on by default). |
| `movable` | Items can be dragged; the move is reported when the item is let go. |
| `bare_clears` | A press on no item clears the selection (on by default, as in Windows 95). |

When the items don't fit, the view shows scroll bars, and the mouse wheel scrolls it.

### The state and its events

`icon_view_state` holds the selection, `selected` (an index into the items, -1 for none), and the view's scroll
position. It also carries what happened in the last call, as fields: `pressed` (the item pressed), `clicked` (pressed
and released without moving), `activated` (double-clicked, or Enter), `bare` (a press on no item), `moved` (a dragged
item let go: its index and how far it moved) and `scrolled`. They are set by the call and last until the next one:

```cpp
// Its events are fields of its state, until the next frame's call
if (m_view.activated) {
    shape* s = find(keys[static_cast<std::size_t>(*m_view.activated)]);
    s->visible = !s->visible;
    m_status = s->name + (s->visible ? " shown" : " hidden");
}
```

Item indices are positions in the `items` you passed, which is why the program keeps the parallel `keys` vector: it
turns an index back into a shape.

The view is a Tab stop too. With the focus, the arrow keys move the selection (on a grid, to the next cell that
way), Home and End go to the first and the last item, and Enter activates the selected one.

### Two views of one selection

The tree and the icon view show the same shapes, and the program keeps them pointing at the same one. The tree's
selection is the one that counts; the icon view's is set from it before the call, and copied back if the call changed
it:

```cpp
// The tree's selection shows here too
int selected = -1;
for (std::size_t i = 0; i < keys.size(); ++i) {
    if (m_tree.selected == nkx::id(keys[i])) {
        selected = static_cast<int>(i);
    }
}
m_view.selected = selected;
nkx::ui::icon_view(ui, "icons", m_view, items, {.cell = {80, 70}});
// ...and the view's goes back to the tree: a press, the arrow keys, a press on no icon
if (m_view.selected != selected) {
    m_tree.selected = m_view.selected >= 0 ? nkx::id(keys[static_cast<std::size_t>(m_view.selected)])
                                           : nkx::id();
}
```

Comparing before and after catches every way the selection can change (a press, the keys, a press on the background)
without listing them. This is the usual immediate-mode way to link two views: one source of truth in your data, and
each view reading from it and writing back what the user did. A selection that is a key also survives the items
being reordered, which an index wouldn't.

### Desktops: the view in parts

For a desktop (icons drawn under every window, where the application routes the mouse itself) the icon view also
comes in parts: `icon_view_state::lay_out`, `update` and `paint`, called in that order each frame. The Windows 3.1
and Windows 95 playgrounds in `examples/` use them; for icons in a window, the one-call form above is all you need.

## Things to try

- Add a second shape named "Pond" (with a new key, 7) to the Foreground layer in `m_layers`. Both ponds show in the
  tree and each can be selected on its own, because their identities are their keys, not their names.
- Show `m_tree.selected.value` in the status bar. Select a layer, then a shape: a layer's identity is a large
  number (a hash of the labels), a shape's is its key. Then remove `.identity = s.key` and select a shape again:
  the grid now says "Select a shape", because the selection is a hash that `find` doesn't know.
- Make the icon view positioned: `.arrangement = nkx::ui::icon_arrangement::positioned, .movable = true`, give each
  item `.position = {static_cast<float>(s.x) / 2, static_cast<float>(s.y) / 2}`, and when `m_view.moved` is set, add
  the distance it reports (times 2) to the shape's `x` and `y`. Now dragging an icon edits the property grid's X and
  Y.
- Add a "Layer" section to the grid when a layer is selected (`find` returns null then: look the layer up by
  `nkx::ui::tree_node_id(nkx::ui::tree_node_id({}, "Drawing"), l.name)`), with a row to rename it. What happens to
  the expanded state of a layer you rename, and why?
- Add a toolbar button "Collapse all" that clears `m_tree.expanded`.

## What's next

The toolkit's windows so far have all lived side by side on the screen. The next chapter puts windows inside a
window: [15. MDI](15-mdi.md).
