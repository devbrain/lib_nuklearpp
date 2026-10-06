# Drawing engines: whole looks for unchanged toolkit code

Status: done (the plan's steps 1 to 7, §7). Revised after the Windows 3.11 and Windows 95 playgrounds
(`win311_progman.md`, `win95_shell.md`), which are its input; both now run on engines (`win311::engine`,
`win95::engine`). What is postponed is in §8.

## 1. Goal

An **engine** gives the toolkit's widgets a complete look, for example Windows 3.11 or Windows 95, without new
widget functions. The application keeps calling `nkx::ui::button(ui, "OK")`, `nkx_ui_window(...)`,
`nkx_ui_menu_at(...)`. Applying an engine to the toolkit context changes how those widgets are drawn.

Requirements:

- **R1. No change to calling code.** No per-engine widgets and no extra arguments.
- **R2. Behavior is the toolkit's.** Tracking, keyboard, focus, activation and results stay the same under every
  engine. An engine changes pixels and the metrics that place them.
- **R3. No Nuklear patches** (the memory rule *no-nuklear-patching*).
- **R4. Opt-in.** Without an engine the toolkit draws its default look.

Decided after the playgrounds:

- **Toolkit widgets only.** Engines paint what the toolkit draws through its painters. Core widgets
  (`nkx::button`, `nkx::checkbox`, ...) keep plain Nuklear styling; an application wanting them to match uses the
  toolkit's widgets, as Warlords will (`toolkit.md` §10).
- **Engines live in the examples** (`examples/win311`, `examples/win95`) until a third look shows what a library
  of engines should hold.
- **Shipping looks without an installation is postponed.** Both engines read their resources from a Windows
  installation; the bitmaps and fonts there aren't ours to distribute. A look that redraws them in code comes
  later (§8).

## 2. What the first design assumed, and what the playgrounds showed

The first version of this document (before the toolkit existed) designed engines around core widgets:

| | Assumed | What both playgrounds did |
|---|---|---|
| Where a look hooks in | An engine pointer in Nuklear's style structs (`nk_style_button::userdata`, ...); core widgets drawn invisibly by Nuklear, then by a painter | The toolkit's painter objects on `nkx::ui::context`: windows, menus, controls. No core widget was painted; the style slots weren't needed |
| Where pixels come from | Pixel art drawn by code into an atlas (`nkx::pixmap`), no assets | The installation: Windows 3.1's display driver bitmaps (OBM_*), .FON fonts, the INI files' colors; Windows 95's registry (colors, metrics, fonts), Marlett, MS Sans Serif, Explorer's bitmaps |
| What a look is | Nine-slices and images in an `nk_style`, painters for a few details | Measured drawing code: bevels with cut corners, four-color 3D edges, glyphs composed from Marlett, dithers. Nine-slices couldn't express it, and the toolkit owns what Nuklear's style would have drawn (frames, menus, scroll bars) |

So the style-slot mechanism, the invisible core widgets and the atlas of the first version are dropped. What the
playgrounds converged on is below.

## 3. What an engine is

An engine is a **theme** and a **set of toolkit painters**, installed on the toolkit context.

### 3.1 The theme

Both looks needed the same kinds of data, read from their installation:

| | Windows 3.11 | Windows 95 |
|---|---|---|
| System colors (COLOR_* order) | WIN.INI `[colors]` | `Control Panel\Colors`, else the scheme's, else the defaults |
| Metrics | VGA's, SYSTEM.INI and WIN.INI (border width, icon spacing) | WindowMetrics (twips): caption, border, menu, scroll bar, icon spacing |
| UI fonts | System (captions, menus), Helv 8 bold (dialogs) | MS Sans Serif 8 and its bold, in the system's code page |
| Glyphs | The display driver's bitmaps (caption boxes, arrows, check marks) | Marlett, monochrome, sized to the control's face |
| Patterns | A screen-aligned halftone (drag outlines) | The same (outlines, scroll tracks, task buttons, Shut Down's shade) |
| Icons | Modules' icons (.GRP references) | Modules' icons at 32 and 16 (shortcuts, CLSIDs, file types) |

The theme is the look's data; its painters read it. The toolkit's `resolved_theme` is the default look's theme and
stays as it is: an engine's theme is its own type, held by its painters.

### 3.2 The painters

The toolkit has a painter interface per widget kind (`toolkit.md` §6.1). The two looks implemented three of them,
each with small additions to the toolkit:

| Painter | Windows 3.11 | Windows 95 | Toolkit additions they needed |
|---|---|---|---|
| `window_painter` | `wm::window_look`: the sizing frame with its notches, the system box, bitmaps' caption buttons, the halftone outline | `look::window_look`: 4- and 3-pixel 3D frames, the caption's icon and bold title, Marlett's buttons | `window_options::icon` |
| `menu_painter` | `look::menu_look`: flat, black frame | `shell::menu_look`: raised frame, icons, the Start menu's band | item icons, popup styles (`popup_style`, `popup_metrics`) |
| `control_painter` | `look::control_look`: black outlines with cut corners, the driver's check boxes | `look::control_look`: 3D edges, Marlett's check and radio parts, sunken fields | none |
| `widget_painter` | not used | not used | (§4) |
| `message_box_painter` | not used: message boxes are template dialogs | not used | (§4) |

The painters' code is what makes a look:

- **Edges:** Windows 3.1's black outline and 2-pixel bevel with cut corners; Windows 95's four-color edges
  (raised, pressed, window, sunken).
- **Glyphs:** bitmaps at their size vs. Marlett at the face's smaller side.
- **Frame geometry:** sizing frames, caption buttons' places, the system box vs. the icon.
- **Menus:** flat vs. raised; icons and bands.
- **Check boxes and radio buttons:** bitmaps vs. glyph composition.

### 3.3 Shared drawing primitives

Both looks wrote the same primitives, nearly line for line (`look/paint` in each):

- pixel rectangles (`irect`), fills, frames;
- text with mnemonic marks, its width;
- Windows' dotted focus rectangle (screen-aligned, the inverse color);
- halftone fills and frames from a screen-size pattern texture;
- ellipsis, icon-title wrapping.

These belong to a shared place (§5). What stays per look: edges, glyphs and anything measured.

**Done** (step 5): they are `wincommon::look` (`examples/wincommon/look/paint`), and each look's `look/paint` brings
them in with `using` declarations. Two differences stayed as parameters or per look:
- **The focus rectangle:** Windows 3.1's top and bottom rows stop short of the corners and Windows 95's don't
  (`focus_rect(..., corners)`).
- **The inverse color:** Windows 3.1's comes from the 16-color VGA palette, so it stays in win311. The shared one
  is the XOR with white.

Text is GDI's for both: widths rounded, the mnemonic underlined at ascent + 1 (a pixel wider in a synthetic bold
font). Windows 95's text used to go through the toolkit's mnemonic text. In the default scheme's MS Sans Serif 8
that draws the same pixels; with larger fonts, or a bold menu font, the underline now sits where GDI puts it.

### 3.4 Applying an engine

```cpp
auto win95 = win95::engine::load(installation, sdl_ui);   // expected<unique_ptr<engine>, string>
win95->apply(toolkit);   // sets the window, menu, control, scroll bar and widget painters
win95::engine::remove(toolkit);  // back to the defaults (before the engine goes)
```

**Done** (step 6): `win311::engine` and `win95::engine` (`engine/engine` in each playground).
- **What it owns:** its theme (fonts, textures) and its five painters. It must outlive their use, as painters
  must.
- **What it gives:** the theme and each painter, for the application's own drawing. Windows 3.11's also gives its
  frame metrics.
- **What it doesn't do:**
  - set the backend's default font: the application does, from the theme (Windows 95's main.cc does);
  - set Nuklear's window style: the playgrounds' "we paint every pixel" is theirs, not the look's.
- **Ownership:** Program Manager used to own Windows 3.11's painters and lend them to `main.cc`. It now takes
  the engine. Each `main.cc` loads the engine, applies it, and resets it last in `teardown`.

## 4. Toolkit gaps the playgrounds worked around

What both looks built outside the toolkit is what the toolkit should do, with a painter:

1. **Scroll bars** (done: `toolkit.md` §7.6). `win311::wm::scrollbar` and `win95::look::scrollbar` (about 155
   lines each) had the same behavior: arrows that repeat, a track that pages, a dragged thumb. Only the drawing
   differed, and the thumb's size (fixed vs. proportional). The toolkit has a scroll bar widget and a
   `scrollbar_painter`, the thumb's size a metric; the playgrounds keep only their painters.
2. **Menu bars in framed windows** (done: `toolkit.md` §5.2). Program Manager, Calculator and the folder windows drew their titles
   themselves over `nkx_ui_menu_at`: `nkx_ui_menubar` laid its titles out with the toolkit's metrics, which couldn't
   say Windows 3.1's (average-character units) or Windows 95's (text plus 6 pixels a side), nor draw the bar's own
   line. The menu painter now gives the bar's layout (its height, a title's width, its line, how far menus overlap
   it), and a bar can be placed at a rectangle and share a group with system menu boxes.
3. **Icon views** (done: `toolkit.md` §7.7). The desktop (in both), Program Manager's group windows and Windows
   95's folder windows drew an icon grid with wrapped titles, selection (a dithered icon, a highlighted title), the
   focus rectangle and scrolling. The toolkit has an icon view (its own widget rather than a list view mode: a 2-D
   layout, items at their own places, dragging), painted by `widget_painter` (an icon and its title).
4. **Window layering** (done: `toolkit.md` §7.2, layers and bars). Windows 95's taskbar must stay above framed
   windows. It was a Nuklear window without input so that pressing it didn't take activation, and a dragged
   window covered it. The toolkit keeps windows on top (bars, `window_options::on_top`) under modals and menus,
   and a bar can leave the active window active when pressed.
5. **An editable combo box** (done: `nkx::ui::edit_combo`, `toolkit.md` §8). Windows 95's Run needed one, and the
   toolkit's combo box only chose, so the playground built one from a text field, a drop button and a menu. The
   shared dialog runner now builds CBS_DROPDOWN combo boxes with the toolkit's, and Run's history drops down as a
   list, as in Windows 95.
6. **Unicode mnemonics** (done: `toolkit.md` §8). Mnemonics were `char`, so Alt+П couldn't match a Cyrillic mark.
   Keys and mnemonics are now code points; a key press carries the layout's letter and its Latin one.

Not toolkit work, but shared by the two looks:

7. **Dialogs from templates** (done: `wincommon::ui::dialog_box`). `win311::ui::dialog_box` and
   `win95::ui::dialog_box` (535 and 342 lines) did the same dialog-unit arithmetic and control dispatch; only their
   drawing calls differed. One runner now serves both, with a `dialog_look` for what the toolkit's painters don't
   say:
   - the font and the frame's size;
   - the static rectangles' colors, etched lines, group boxes and placeholders;
   - the look's own controls: Windows 3.1's list boxes, icon list and shortcut key field, and Windows 95's
     editable combo box.

   Each playground's `ui::dialog_box` is a thin subclass, so its callers didn't change.

The two unused painters (`widget_painter` beyond icon views, `message_box_painter`) stay untested against a real
look until a playground uses tabs, lists, a status bar or toolkit message boxes. The folder windows' status bar is
a candidate.

## 5. Where shared code goes

- **Toolkit** (`nkx::ui`): §4 items 1-6.
- **`examples/wincommon`**: what the Windows looks share, look-independent: the readers (`wincommon::res`, done),
  the drawing primitives of §3.3 (`wincommon::look`, done), and the template dialog runner (`wincommon::ui`,
  done), which draws through the toolkit's painters and asks its `dialog_look` for the rest.
- **Each playground**: its theme, its painters, and its shell (Program Manager; the desktop, taskbar and Start
  menu).

## 6. Testing

- **The toolkit's additions** get the toolkit's tests: behavior under the default painter, and a recording painter
  checking the views it receives (as the menu and window tests do).
- **Engines** keep the playgrounds' checks: pixel comparisons with reference screenshots (`refdiff`, `exitdiff`,
  `propsdiff`, `calcdiff` for Windows 3.11), measurements against ToastyTech's screenshots (Windows 95).
- **Shared code moved to `wincommon`** is moved with its tests; both playgrounds' pixel checks must not change.

## 7. Plan

| Step | What | Checked by |
|---|---|---|
| 1 (done) | Toolkit scroll bar and `scrollbar_painter` (`toolkit.md` §7.6); both playgrounds on it | toolkit tests; win311's pixel checks, win95's screenshots unchanged |
| 2 (done) | Menu bar layout from the menu painter (`toolkit.md` §5.2); Program Manager, Calculator and folder windows on `nkx_ui_menubar` | the same |
| 3 (done) | Icon views (`toolkit.md` §7.7), painted by `widget_painter`; the desktops, group windows and folder windows on them | the same |
| 4 (done) | Always-on-top windows, non-activating bars; Windows 95's taskbar on them | toolkit tests; the taskbar stays above a dragged window |
| 5 (done) | `wincommon::look` (primitives) and `wincommon::ui::dialog_box`; both playgrounds on them | pixel checks unchanged |
| 6 (done) | Engine objects (`win311::engine`, `win95::engine`): theme and painters behind `apply` / `remove` | the playgrounds' `main.cc` reduced to `apply` |
| 7 (done) | Editable combo box; Unicode mnemonics | toolkit tests; Run's field, Alt+П in the Start menu |

Each step is reviewed and committed separately.

## 8. Postponed

- **Looks without an installation** (Warlords shipping a Windows 3.11 look): a resource provider beside the
  installation readers, drawing the glyphs, bevels and patterns in code. The first version's `nkx::pixmap` and
  atlas design fits there.
- **Engines as a library** (`nkx::engines`): after a third look.
- **Painting core widgets**: not planned; core widgets stay Nuklear-styled.
- **Other looks** (Mac OS System 7, Amiga Workbench): each would test what §3 claims is common.
