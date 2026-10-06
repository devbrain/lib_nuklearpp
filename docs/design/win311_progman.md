# Windows 3.11 Program Manager in nkx (design)

A faithful recreation of Windows 3.11's Program Manager, written with nkx only, as a playground for the
Windows 3.11 engine (`engines.md`): its painting is worked out here, then moved into the engine. Whatever nkx
lacks gets a short design note and goes into nkx (with tests) before the playground uses it.

Status: approved; phases 0, 1 and 2 done. Menus are the toolkit's (toolkit.md), with this playground's painter.

## 1. Scope

- The desktop, Program Manager's window and its group windows, and every dialog Program Manager shows.
- Launching an item shows a "not available" message box; except Calculator, which opens our calculator in a
  Windows 3.11 window.
- Mouse first. Keyboard (Alt and mnemonic menus, Tab between dialog controls, Enter/Esc) comes after the
  mouse-only version and needs nkx's focus design.
- Not in scope: other applications, Task List, File Manager, Help (its menu items show the stub message).

## 2. Assets: the user's installation, read at run time

The path of a Windows 3.x `WINDOWS` directory is given on the command line or in `NKX_WIN311_DIR`. Nothing from
it is committed to the repository, and nothing in it is written: settings are saved to a copy (§7).

What the spike (reading `PROGMAN.EXE`, `USER.EXE`, `SHELL.DLL`, `VGA.DRV` with libexe) found:

| From | What | Status |
|---|---|---|
| `PROGMAN.EXE` | menu (File / Options / Window / Help, with mnemonics, shortcut text, separators) | parses |
| `PROGMAN.EXE` | 7 dialogs: New Program Object, Program Item Properties, Program Group Properties, Change Icon, Move (and Copy) Program Item, Run, Exit Windows; font "Helv" 8 pt, layouts in dialog units | parse |
| `PROGMAN.EXE` | 81 strings (titles, messages, the Copy dialog's texts) | parse |
| `PROGMAN.EXE`, `*.EXE`, `MORICONS.DLL` | icons: 32x32, 1 and 4 bpp; PROGMAN.EXE offers 46 (37 share one ID: Windows picks icons by position) | parse (after the libexe fix, §8); decoded by onyx_image |
| `SHELL.DLL` | "About %s" (About Program Manager), "Program Not Found" | parse |
| `VGA.DRV` | 34 system bitmaps (scroll arrows, min/max/restore buttons, system menu box, checkboxes), 11 cursors | read; decoded by onyx_image (after its BMP fix, §8) |
| `USER.EXE` | "Select Window", the message box's icons | to read |
| `SYSTEM/VGASYS.FON`, `SSERIFE.FON` | the system font (captions, menus) and "Helv" / MS Sans Serif 8 pt (dialogs) | onyx_font loads them |
| `PROGMAN.INI`, `*.GRP` | window position, group order, groups (`PMCC` format: items, command lines, icon positions, embedded icons) | our parser |
| `WIN.INI` | `[colors]` (absent here: the defaults apply), `[Desktop]` pattern and wallpaper | our parser |

Message boxes (the delete confirmation, "not available", errors) aren't resources: USER lays them out in code.
We reproduce that layout (icon, wrapped text, centered buttons) from the system metrics.

## 3. Structure

`examples/win311/` (`example_win311_progman`), on `examples::app`, one module per concern:

```
win311/
  main.cc               the app: loads the installation and the engine, owns the desktop
  engine/               the Windows 3.11 engine: the theme and the toolkit painters, applied to the toolkit
  res/                  reading the installation (no UI): ne_resources (menus, dialogs, strings, icons,
                        bitmaps, cursors via libexe), grp_file, ini_file, system (fonts, metrics, colors)
  look/                 painting with nkx::canvas: bevels, frames and captions, buttons, check boxes,
                        scroll bars, the dotted focus rectangle, the drag outline (the future engine's painters)
  wm/                   the window manager: desktop, top-level windows, MDI children, minimized icons,
                        z-order, activation, modality
  ui/                   menus from templates, dialogs from templates (dialog units -> pixels), message boxes
  progman/              Program Manager: group windows and their icons, the dialogs' behavior, settings
```

`res/` links libexe (already fetched for onyx_font: target `neutrino::libexe`).

## 4. Window manager on nkx

- **Group windows' items** are positioned in the window's scrolled coordinates (Accessories saves items at y = -72:
  the window was scrolled down when it was saved), so the client area starts at the items' bounding box.
- **The desktop** is one Nuklear window covering the SDL window, without chrome, always at the back; it draws
  the background color or pattern.
- **Top-level windows** (Program Manager, Calculator, dialogs) are Nuklear windows without Nuklear's title or
  border: the frame, caption and its buttons are painted (look/) and driven by nkx::custom_widget handles
  (caption drag, sizing edges and corners, system menu, minimize / maximize). Position and size are set with
  nkx::set_window_bounds.
- **MDI children** (group windows) live inside Program Manager's client area: an nkx::space with one group per
  child, drawn in z-order, dragged by a painted caption, as the gallery's node editor does. The space clips them
  to the client area for free. Minimized children become icons at the bottom of the client area.
- **Dragging and sizing** show Windows 3.1's outline (a gray, dotted XOR-like frame) on an overlay, and the
  window moves on release.
- **Modality**: while a dialog is open, the other windows get no input.
- **Pixels**: anti-aliasing off (context_options), integer coordinates, the system bitmaps drawn 1:1 with
  nearest scaling.

## 5. What nkx lacks (first estimate), and where each fix goes

| Gap | Fix |
|---|---|
| Child windows in a space: z-order, activation, hit testing the topmost, caption drag | nkx core: a reusable helper extracted from the node editor and this playground |
| Menu items: separators, right-aligned shortcut text, check marks, grayed items | nkx core: menu_item options |
| Mnemonics: `&File` drawn with the F underlined (menus, buttons, labels) | nkx core: an option that parses `&` (and `&&`) |
| Dotted lines (focus rectangle, drag outline) | nkx::canvas: a dash pattern for strokes |
| Modal input blocking across windows | nkx core: small (window `no_input` while a modal is open) |
| An overlay above every window (drag outline) | nkx core or playground: a top, input-transparent window |
| Group box (a frame with a caption), Windows-style list box and drop-down list | composition first; nkx core if reusable |
| Keyboard focus and navigation | nkx core, its own design (after the mouse-only version) |

Each one gets a short design note when we reach it.

## 6. Dialogs from templates

A dialog template becomes a Nuklear window sized from dialog units: the base units come from the dialog font
(x: average character width / 4, y: height / 8). Each control maps to an nkx widget painted the Windows 3.1 way:

| Template class / style | Widget |
|---|---|
| BUTTON push / default push | button (the default one with the thick border) |
| BUTTON check box / radio / group box | checkbox / radio / group box |
| EDIT | edit field |
| STATIC text / icon | label / image |
| LISTBOX, COMBOBOX | list box, drop-down list |
| `pmhotkey` (Program Manager's own) | an edit field showing the shortcut key |

Behavior is code keyed by control IDs (`IDOK`, `IDCANCEL`, the template's own IDs).

## 7. Settings

Program Manager's settings (window position, group order, item positions, new groups and items) are written to
a copy of `PROGMAN.INI` and the `.GRP` files in a state directory (`$XDG_STATE_HOME/nkx-win311`, else
`~/.local/state/nkx-win311`), read back on the next start; the original installation is never written.

## 8. Upstream fixes

- **libexe (mz-explode)** `e98d839`: icon group directories are packed (6-byte header, 14-byte entries); the
  parser read two padding words that aren't there. Icons are type 1 and cursors 2 (`is_icon`, `is_cursor` and
  `to_ico_file` had them swapped).
- **onyx_image** `1c5968c`: `bmp_decoder` ignored `color_output` (paletted bitmaps stayed indexed when RGBA was
  asked for).

## 9. Phases

Each phase is a working program, compared with screenshots of the real Windows 3.11, and committed separately.

| Phase | Deliverable |
|---|---|
| **0. Resources** (done) | res/: the readers and their tests; the libexe and onyx_image fixes upstream; win311_dump |
| **1. Desktop and windows** (done) | the desktop, Program Manager's frame, group windows (MDI) with their icons, minimize / maximize / restore, Cascade / Tile / Arrange Icons |
| **2. Menus** | the menubar and menus from the template, with the nkx menu additions |
| **3. Dialogs** | the template dialogs, message boxes, About (SHELL.DLL), launching (stub message, Calculator) |
| **4. Program Manager behavior** | dragging icons between groups (Ctrl copies), Auto Arrange, Minimize on Use, Save Settings on Exit |
| **5. Keyboard** | after the focus design in nkx |

## 10. Phase 1 notes

**Checked against Windows 3.1.** A 640x480 screenshot of Program Manager (English Wikipedia's fair-use
"Windows 3.11 workspace.png", kept out of the repository) is reproduced pixel for pixel: same window position,
groups and color scheme (256-color mode's), only its extra "Applications" group and the mouse pointer masked.
What that took, beyond the frame metrics in wm/frame.hh:

- **Colors.** Without WIN.INI [colors], USER takes the display driver's defaults (VGA.DRV's OEMBIN #1, type 1028:
  navy captions, white workspace, silver desktop); the screenshot's light blue scheme comes from Control Panel.
- **The VGA driver's 16 colors** in .GRP icons: Windows' palette order with 7 and 8 swapped (7 dark gray, 8 light
  gray).
- **Menu bar items** are their text width rounded to the system font's average character width (8, USER's
  52-letter average, as for dialog units), plus one such width on each side; the text sits on the bar's top row.
- **Item icons** are 2 pixels in from their .GRP position; their titles start 1 pixel under the icon, the highlight
  starting with the text. Minimized windows' icons are also 2 pixels in, their titles (USER's) 2 pixels under the
  icon, centered on column 15. A wrapped line keeps its trailing space when it is centered.
- **Half pixels.** Without anti-aliasing Nuklear grows filled rectangles by half a pixel up and left; at scale 2
  that moves thin lines by a pixel. nkx's sdlpp backend gained `context_options::snap_to_pixels` (vertices rounded
  to whole UI pixels), on for the playground.

**Not yet checked** (no reference): scroll bars (the arrows are the driver's bitmaps; the track, the thumb as a
blank raised button and the bars' overlap with the frame lines follow Windows' usual layout), maximized groups,
Program Manager's desktop icon.

**Testing.** `examples::app` plays scripted input (`NKX_EXAMPLE_INPUT`: move, down, up, click, dclick, wait, shot):
moving and sizing with the halftone outline, minimize / maximize / restore, a maximized group's menu bar buttons,
scrolling, double-clicks on icons, were checked that way. The window manager's geometry has unit tests.

**Checked later.** A scroll bar crop (Commons, "VirtualBox Windows 3.1 ... Bildlaufleiste senkrecht") shows the
thumb as the arrows' button without the arrow: its bottom-left pixel stays highlight (the shadow's upper row
starts 2 pixels in), and it overlaps the arrows' black edges (offsets 16 to length - 33). Our thumb was a pixel
off in both; fixed, and now matches the crop. In the same series a disabled bar's track is white; ours isn't
checked (Program Manager's bars are only shown when there is something to scroll).

## 11. Phase 2: menus (design)

### References

- **VGA:** ToastyTech's `win31windowing.png` (640x480, a minimized Notepad's system menu: grayed items, a
  separator, shortcuts, the highlight). Measurements below are from it.
- **Structure only:** a Commons crop (German, a large-font driver) of a group window's system menu: Close grayed
  in groups, "Next Ctrl+F6", and a grayed item under the highlight drawn halftoned.

### What a Windows 3.1 popup menu looks like (VGA)

- A 1-pixel black (WindowFrame) border around Menu-colored items. The highlight fills an item's full inner
  width in Hilight, with HilightText text.
- **Item height** 18, the menu bar's (without its line); text placed as on the menu bar.
- **Separator** 7 high, a 1-pixel black line across the inner width at its 4th row.
- **Horizontally:** the label at 15 from the border's inner edge (the check mark's 14 + 1); the shortcut text
  (after the tab) **left-aligned** in a column at label + widest label + 8 (the average character width); then a
  14 margin (the check mark's width). Popup width = 2 + 15 + widest label + 8 + widest shortcut + 14: 167 for
  Notepad's system menu, as in the screenshot.
- **Check marks:** OBM_CHECK (14x14) in the left margin.
- **Grayed:** GrayText; grayed and highlighted: halftoned HilightText (USER's GrayString).
- **Shadow?** The screenshot shows a 1-pixel light gray column right of the menu, starting 1 pixel down (over the
  desktop below, a bottom one can't be seen). Open: I'll look for a second reference before painting it.
- **Placement:** a menu bar's menu opens under its title, left-aligned with it; a system menu opens under the
  box, or above a minimized icon; menus move left or up to stay on the screen.

### Menus and their items

- Program Manager's menu from PROGMAN.EXE. System menus from USER.EXE: the top-level one (Restore, Move, Size,
  Minimize, Maximize, Close Alt+F4, Switch To... Ctrl+Esc) and the MDI child's (... Close Ctrl+F4, Next Ctrl+F6).
- Enabled by state as Windows does: Restore only when minimized or maximized, Size and Maximize grayed when
  minimized, and so on. Groups' Close is grayed (the reference shows it: groups aren't closed, they're minimized).
- The Window menu gets the groups appended at run time (`&1 Main`, ..., the active one checked), as MDI does.
- Options' items are check marks (Auto Arrange, Minimize on Use, Save Settings on Exit).

### Behavior (mouse)

- Pressing a title (or a system menu box) opens its menu and tracks the mouse. Dragging along the bar switches
  menus; releasing over an item chooses it; releasing over the title keeps the menu open.
- When it stays open, a click on an item chooses it, on another title switches, elsewhere closes it (the click
  goes nowhere else).
- Grayed items highlight but don't choose. A double click on a system menu box is Close (Program Manager: Exit
  Windows, in phase 3).

### Commands in phase 2

- Minimize, Maximize, Restore, Next; Cascade, Tile, Arrange Icons; choosing a group in the Window menu.
- Options' check marks toggle (their behavior is phase 4).
- Move and Size from the menu need the keyboard (phase 5); File's and Help's items open dialogs (phase 3).
  Until then they do nothing.

### Where it lives: playground or nkx::menu

**(A, recommended) The playground owns menus**, as it owns the window manager:
- wm/menu has the model (from res::ne_module::menu), the layout above and the tracking state machine;
- look/ paints them;
- an open menu is its own Nuklear window, focused every frame so it stays on top, at the menu's bounds.

This is the code the engine takes.

**(B) Extend nkx::menu.** Three things stand against it:
- Nuklear's menus are popups, drawn in their parent's command buffer and clipped to the parent window. A group's
  system menu near Program Manager's bottom edge would be cut off. Nothing outside Nuklear's sources fixes this
  (and we don't patch them).
- Nuklear opens menus by click only, without press-drag-release or switching along the bar.
- Its style can't draw this look (tab columns, halftoned text).

B would end up as A wrapped in nkx::menu's name.

### Implemented

**Decided:** menus are the toolkit's (`toolkit.md`). The tracker and the popup layout moved there; this
playground keeps the look. The painter is `look::menu_look` (VGA metrics, the popup painting above).

Program Manager declares its menus each frame (`program_manager::declare_menus`), in its framed window after its
client area is painted (a minimized Program Manager's icon menu at the frame's top level):
- one group ("progman") for its system menu box, a maximized group's box and the menu bar titles; the bar is the
  toolkit's (`nkx_ui_menubar` at the frame's bar rectangle, indented by a maximized group's box), laid out by
  `look::menu_look`: titles the text rounded to average characters plus one a side, menus dropping over the bar's
  line (one black line, as Program Manager's always did; Calculator's used to drop below it, unmeasured either way);
- the active group's box;
- icons' menus, opened by a click (`open_menu`), not a press, which drags (`opens_on_press = false`).

Commands chosen are collected and carried out after the declarations. An inactive group's box activates the group
and opens its menu. A double click on Program Manager's box is Close; on an icon, Restore. The toolkit keeps the
mouse from Program Manager while a menu is open, so its own mouse handling needs no menu case.

An open system menu inverts its box: the display driver's bitmap with its 16-color palette indexes inverted
(theme::inverted).

**Checked against the VGA screenshot.** The minimized Program Manager's system menu matches it pixel for pixel
(the shapes of the highlight row's text too; that scheme's HilightText is white, ours black). The only other
differences are where the screenshot's mouse pointer is.

Unit tests cover the layout (its numbers, through `nkx::ui::lay_out_popup` with the VGA metrics); the toolkit's
tests cover the tracking. After the move to the toolkit the comparison with the VGA screenshot is unchanged.

**Also fixed on the way.**
- nkx::input_view::pressed / released see a press and release within one frame (a touchpad tap), which
  Nuklear's own checks miss.
- The group windows scroll with the mouse wheel: 3 lines a notch, Shift or a sideways wheel for the horizontal
  bar. Windows 3.1 had no wheel. (Their items are a toolkit icon view now, `toolkit.md` §7.7.)
- examples::app's scripts gained `tap X Y` and `wheel DX DY`.

**Backported to nkx either way** (from §5's table):
- *Mnemonics*: a `&`-parsing text helper. look::text already does it; nkx gets the parsing, the underline and a
  test, for every nkx app's buttons and menus.
- *Menu item options* (check mark, grayed, shortcut text) for ordinary nkx menus: useful, but the playground
  wouldn't use them. Later, unless wanted now.

## 12. Dialogs

`ui::dialog_box` builds a dialog from its template (§6). It is the runner both Windows looks share
(`wincommon::ui::dialog_box`, `engines.md` §4) with this look's `ui::dialog_look`. It is the toolkit's
`nkx_ui_dialog`: a framed window of kind dialog (`toolkit.md` §7.2) painted by `wm::window_look`. The toolkit runs
the frame:
- the caption drags a halftone outline;
- the system menu has Move and Close;
- Alt+F4 closes it.

**Measured at VGA** (ToastyTech's `win31exit.png`; Exit Windows matches it except the 95 pixels of the mouse
pointer):
- **Font.** Dialogs are in bold Helv 8. GDI emboldens the bitmap font: each glyph is drawn twice, one pixel apart,
  and is one pixel wider (`font_options::synthetic_bold`). The base units are therefore 7 × 13. Dialog units
  become pixels by MulDiv rounding.
- **Frame** around a client area C:
  - the outer rectangle is {C.x − 5, C.y − 24, C.w + 10, C.h + 29};
  - a black outline, then a band in the caption's color (4 pixels, 3 at the top);
  - a white line round the caption, and the caption {C.x + 1, C.y − 19, C.w − 2, 18};
  - the window's system menu box with a line after it, and a black line under the caption;
  - the client area is white (COLOR_WINDOW).
- **Push buttons.**
  - Shape: a black border with its corners cut (2 pixels for the default button), then 2-pixel highlight and
    shadow, staggered.
  - Text: x = r.x + (r.w − 3 − text width) / 2, vertically centered.
  - Focus rectangle: {tx − 2, ty − 1, tw + 5, font height + 2}, dotted where x + y is even, corners never drawn,
    in the VGA inverse of the background.
  - The focused push button is the default; with none focused, the template's default is.
- **Check boxes and radio buttons** come from OBM_CHECKBOXES: a 4 × 3 grid of 14 × 13 cells. The rows are check,
  radio and three-state; the columns off, on, pressed off, pressed on. The box is centered vertically and the
  label starts at x + 18.
- **Text fields**: a 1-pixel black border, white inside, the text 3 pixels in.
- **Elsewhere:**
  - The system icons (OIC_* 32512 to 32516) are in the display driver (VGA.DRV), not USER.EXE.
  - Resource text is CP1252.

**Message boxes** (`ui::make_message_box`) are laid out in code, in the system font. There is no VGA reference
for them, so the layout is unverified:
- 12-pixel margins, an icon at (12, 12), the text wrapped at 400 pixels;
- buttons at least 70 pixels wide and a line plus 10 tall, 12 apart and centered.

**Placement.** A template at 0, 0 is centered, and so is one with DS_CENTER, one laid out in pixels, or one without
an owner; Program Manager centers Exit Windows itself. Others go where their template says, in dialog units from
the owner's client area (CreateDialog), kept on the screen.

**Since the shared runner** (engines step 5), three things follow the template where they used to be ignored. None
is in a template the playground shows:
- a disabled check box or radio button (WS_DISABLED) is grayed;
- an etched static (Windows 95's SS_ETCHED*) draws nothing;
- an owner-drawn button (BS_OWNERDRAW) draws nothing, where it used to be drawn as a group box.

**Measured on Program Item Properties** (ToastyTech's `win31progman3.png`). It matches except 48 pixels:
the text cursor, which our field draws and the screenshot's blinking caret doesn't show, and some edges of the
Notepad icon. The playground has no Notepad item, so the script creates one first (File > New), as a user
would. What the comparison settled:
- **Mnemonic underlines** are GDI's: a row under the baseline (ascent + 1). They are as wide as the letter's
  cell, plus one pixel for the overhang of a synthetic bold font.
- **Check box and radio button labels** are centered vertically, rounding down the line.
- **Text fields.** The border is a 1-pixel black rectangle, drawn by the control painter: Nuklear's own stroke
  falls outside the field on its right and bottom at whole pixels. The text is 3 pixels in.
- **The shortcut key field** (`pmhotkey`) has its text 2 pixels in and 2 down.
- **Tab stops** are the template's `WS_TABSTOP`, so New Program Object starts at OK, not on a radio button.
- **Group boxes** show their title over the frame's top line, starting one dialog base unit in. That title
  position is not measured.

**In Program Manager:**
- About (SHELL.DLL #100, through `ui::shell_about`) and Exit Windows (PROGMAN #4).
- **File > New** (#3) chooses a Program Group or a Program Item; Program Item is preselected when a group window
  is open.
- **Properties** (Alt+Enter): Program Item Properties (#7) for the selected item, Program Group Properties (#5)
  for a minimized group.
- **What OK does there:**
  - A new item goes in the first free cell of the active group's icon grid, with its program's first icon, else
    Program Manager's icon #1 (not verified).
  - An item without a description is named after its program's file.
  - A new group is cascaded and gets the next number. A renamed group keeps its file.
  - A replaced icon's texture lives to the next frame.
- **Run** (#9) starts what the playground has. Anything else gets PROGMAN's string 63 ("Cannot find file ...").
- **Enter** opens the selected item, or restores a minimized group.
- **Change Icon** (dialog #6, from Program Item Properties): the icons of the item's icon file. Program
  Manager's own are shown when the file has none.
  - **The strip.** The Current Icon list box (LBS_MULTICOLUMN, owner-drawn) is a strip of icons, one row, with
    the horizontal scroll bar. Its 42-pixel columns are not measured. A click chooses, a double click is OK, the
    arrow keys and Home and End move.
  - **OK.** With another File Name typed, OK loads that file's icons first, or shows PROGMAN's string 51
    ("Cannot find any icons in this file."). Otherwise OK sets the item's icon, applied by Properties' OK.
  - **Order.** It is built after Properties, so it's on top: a child dialog runs after its parent.
- **Browse...** (from Program Item Properties, Run and Change Icon) is COMMDLG's File Open (`ui::file_open`),
  captioned and filtered from PROGMAN's strings 127, 129 and 130. It chooses the file for the field it came from.

**File Open** (`ui::file_open`, COMMDLG.DLL's template #1536) browses the installation only. Drive C: holds just
the WINDOWS directory, which is the installation, and nothing is ever written.
- **OK on File Name:** a pattern filters, a directory changes to it, `..` goes up, a file is the result
  ("C:\WINDOWS\CALC.EXE"). Anything else gets COMMDLG's strings 391 or 392.
- **Double-clicks and Enter:** on a directory, change to it; on a file, choose it.
- **The lists:** choosing a file puts it in File Name; another file type lists its files.
- **Read Only** is hidden, as Program Manager asks (OFN_HIDEREADONLY).
- **Not done:** the Drives combo has no drive bitmap; the reference shows one.

**Measured on COMMDLG's lists** (ToastyTech's `win31comdlg.png`, 0 pixels differ where the contents match):
- **Files list:** rows as tall as the font, the text 5 pixels in from the outline.
- **Directories list:** rows 16 pixels tall. COMMDLG's bitmap #576 is a strip of 16-pixel glyphs, blue for
  transparent: open, current and closed folders, then the drives. A folder starts 4 pixels in, 4 more per tree
  level; the text 20 pixels after it.
- **Scroll bar:** always there (LBS_DISABLENOSCROLL), over the right border.
- **Height:** without LBS_NOINTEGRALHEIGHT, Windows shrinks a list box to whole rows (111 pixels to 106).
- **Selection:** the files list shows its selection always. The directories list shows it only while it has the
  focus.
- **OBM_COMBO is monochrome:** its white is the button's face, so it is drawn as a mask in the button text color.
  The List Files of Type combo box then matches, outline and button.

List boxes are this look's own controls (`ui::dialog_look::control`), not the toolkit's: the toolkit's list view
(§7.1 of `toolkit.md`) is a different control, with columns and headers.
- **Move** (F7) and **Copy** (F8), dialog #8, take the selected item to the group chosen in a drop-down list.
  The template sorts it (CBS_SORT), so the groups are in alphabetical order. A moved item takes its texture with
  it; a copy gets a new one.

**Combo boxes** are the toolkit's, drawn by `look::control_look` as measured on COMMDLG's List Files of Type
(ToastyTech's `win31comdlg.png`):
- **The box:** the font's height plus 7 pixels (20 in Helv 8), a black outline.
- **The button:** behind a black line 17 pixels from the right edge. It is 15 pixels wide inside, white on its
  top and left, with a staggered 2-pixel shadow on its right and bottom, and OBM_COMBO (7 × 9) 4 pixels in,
  centered vertically.
- **The list's rows** are the font's height. A template's combo box height counts its list, so the rows are what
  fits below the box.
- **Not measured:** how the focused box is highlighted, and how the open list looks.
- Launching an item says it isn't available, unless the playground has the program (Calculator, §13).
- File > Delete and Del confirm with PROGMAN's strings 40 to 42.

## 13. Calculator

CALC.EXE's standard view, in a toolkit framed window (`apps::calculator`, the engine `apps::calc_engine` with
unit tests). Double-clicking Calculator in Accessories starts it. Program Manager draws its caption inactive
while Calculator is active.

**From CALC.EXE:**
- the menu, a resource named "SM": Edit (Copy, Paste), View, Help;
- the icon;
- the error texts, strings 67 to 70 ("Cannot divide by zero.", ...).

Its dialogs, "SC" (scientific) and "SB" (statistics), aren't used yet. `win311_dump --dialog CALC.EXE SC` and
`--menu CALC.EXE SM` print them.

**Measured at VGA** (ToastyTech's `win31acc.png`):
- **Window.** The outer rectangle is 261 × 269: a fixed 1-pixel frame, the caption with its system menu box and
  Minimize, then the menu bar and its line.
- **Body** (the client area under the menu bar), 259 × 229:
  - the display {44, 8, 200, 26}, its text right-aligned 8 pixels in and 4 down;
  - C, CE and Back at {6 / 60 / 114, 40, 50, 28}, and the memory box {192, 42, 40, 26};
  - a grid of 6 × 4 keys, 38 × 28, from (6, 72), every 42 × 36.
- **Keys.** Each is a 1-pixel outline with rounded corners: going down from the top row, the side lines are
  inset 4, 3, 2, 1, 1 and 1 pixels, the same at the bottom.
- **Key colors:**

  | Keys | Outline | Label |
  |---|---|---|
  | Memory keys | magenta | magenta |
  | Digits, +/- and the point | blue | blue |
  | C, CE, Back | red | red |
  | Operators | red | black |
  | sqrt, %, 1/x | gray | black |

**Checked against the screenshot.** Everything matches except the menu bar: 228 of 70,000 pixels differ there,
and the pointer's area is left out. The lit Edit title matches. View and Help are one pixel to the right.
Program Manager's titles, with the same rule (each title is its text width rounded to average characters plus
one on each side, the text one character in), match ToastyTech's Program Manager exactly. Calculator's would
match only if its bar started one pixel left, on the border. Unresolved.

**Not measured:** how a key looks held down. The label moves one pixel down and right here.

**Keys of the keyboard:**
- digits, `.` and `,`, `+ - * / =`, Enter (=), Escape (C), Del (CE), Backspace (Back), `%`, `@` (sqrt), R (1/x),
  F9 (+/-);
- Ctrl+L / R / M / P for MC, MR, MS and M+;
- Ctrl+C and Ctrl+V.

A frame's keys are taken in the order typed (`nkx::ui::next_key`).

Minimized, it is an icon on the desktop (§14).

## 14. The desktop

Program Manager and Calculator are toolkit framed windows (`toolkit.md` §7.2). Their minimize is reported, and
`wm::desktop` shows the icons of the minimized ones: a toolkit icon view (`toolkit.md` §7.7) of movable items at
their places, painted by `look::widget_look`, as Program Manager's group windows are (their items at the .GRP's
places, both scroll bars overlapping the frame lines).

**Each frame:**
1. The minimized programs add their icons, Program Manager's first.
2. The desktop handles the mouse.
3. The programs act on what it reports: a click opens the program's system menu, as a toolkit menu that opens on
   a click; a double click restores.
4. The desktop's window paints the icons.

**Placement.** An icon goes where it was last, else to the first free slot. The slots form a grid along the
screen's bottom, IconSpacing by IconVerticalSpacing apart, filling rows upward. A slot is free when no icon of
this frame or the last one is there, so programs minimized in the same frame don't take each other's places.
A drag moves an icon: the icon follows the mouse.

**Selection.** The icon pressed last, or the one just minimized, is selected: its title is drawn highlighted. A
press on a window deselects it.

**Not done:** Arrange Icons for the desktop (`desktop::arrange` exists; Windows 3.1 has it in the Task List).
