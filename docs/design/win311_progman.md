# Windows 3.11 Program Manager in nkx (design)

A faithful recreation of Windows 3.11's Program Manager, written with nkx only, as a playground for the
Windows 3.11 engine (`engines.md`): its painting is worked out here, then moved into the engine. Whatever nkx
lacks gets a short design note and goes into nkx (with tests) before the playground uses it.

Status: approved; phases 0 and 1 done.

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
  main.cc               the app: loads the installation, owns the desktop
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
