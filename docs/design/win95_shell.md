# Windows 95 shell playground (examples/win95)

Status: done (steps 1 to 5). The work continues in `engines.md` §7.

## 1. Goal

A second whole look, after the Windows 3.11 playground (`win311_progman.md`): Windows 95's shell (the desktop, the
taskbar, the Start menu), then its windows and dialogs, read from a real installation at run time and drawn with
nkx and its toolkit. Windows 95 differs from 3.1 where the engine design is open (`engines.md`): its frames and
controls are drawn by code (3D bevels), not from the display driver's bitmaps; its caption buttons are glyphs of
the Marlett TrueType font; its windows have a close button. Doing both looks over the same toolkit shows what an
engine must carry and what stays the application's.

## 2. The installation

A Russian Windows 95 OSR2 with Internet Explorer 4 (`WIN.INI` `sLanguage=RUS`). It is only read, never written.

| What | Where | How it is read |
|---|---|---|
| Menus, dialogs, strings, icons, bitmaps | EXPLORER.EXE, SHELL32.DLL, USER32.DLL (PE); USER.EXE (NE) | `wincommon::res::exe_module`: NE or PE |
| Text | PE resources: UTF-16; NE resources, .INI files: code page 1251 | libexe gives UTF-16 as UTF-8; `ansi_to_utf8(text, code_page::windows_1251)` |
| The Start menu | the folder `Главное меню` (Start Menu): `.lnk` shortcuts, `.pif`, `.url` | a `.lnk` reader (step 2) |
| The desktop | the folder `Рабочий стол` (Desktop), and the shell's own icons (My Computer, ...) | step 2 |
| Colors, metrics, the wallpaper | the registry (`USER.DAT`, a binary format) | a read-only registry reader (step 2) |
| Fonts | `FONTS/SSERIFE.FON` (MS Sans Serif, Cyrillic), `MARLETT.TTF` (caption glyphs) | found by scanning the Fonts folder; `nkx::sdlpp::font` with the code page's table (`font_options::code_page`) |

## 3. The shared readers (`examples/wincommon`)

The readers both playgrounds need moved out of `examples/win311` into `examples/wincommon`
(`wincommon::res`, the `wincommon_res` library): pictures, `.INI` files, code pages and the resource module.
`examples/win311` keeps what is Windows 3.1's own (`.GRP` files, its installation's layout, its system settings),
and alias headers keep its names (`win311::res::ne_module` is `wincommon::res::exe_module`).

- **`exe_module`** opens an NE, else a PE. Text comes out as UTF-8: a 16-bit module's from the code page it was
  opened with (1252 by default), a 32-bit module's from UTF-16.
- **MENUEX.** Windows 95's PE menus are extended templates (version 1: DWORD type, state and ID, a WORD of flags,
  UTF-16 text padded to a DWORD, a popup's help ID before its items). libexe parses only the classic format, so
  `exe_module` parses these itself. EXPLORER.EXE's menu 204 is the Start menu's template (Программы, Избранное,
  Документы, Настройка, Найти, Справка, Выполнить..., Завершение работы...), 205 the taskbar's context menu.
- **Dialogs** read as they are: SHELL32's #1003 is Run ("Запуск программы", MS Shell Dlg 8).
- **Code page 1251** is in `ansi_to_utf8`, beside 1252.

## 4. The installation (`examples/win95/res`)

`win95::res::installation` opens the WINDOWS directory. The things it reads:
- **The code page:** from WIN.INI's language (`[intl] sLanguage`); Cyrillic languages are 1251.
- **The registry:** USER.DAT and SYSTEM.DAT (`wincommon::res::registry`, read-only).
- **Modules:** opened in that code page.
- **Shell folders:** from the registry (`Software\Microsoft\Windows\CurrentVersion\Explorer\Shell Folders`),
  with their DOS paths mapped onto the disk, ignoring case (ASCII and Cyrillic).
- **The Start Menu and the Desktop:** read as trees of entries, folders first, then items, each by name.
  `win95_dump` prints all this.

**The registry** (the CREG format) is a key tree, "RGKN" at 0x20. A node is 0x1C bytes: the parent, the first child,
the next sibling (offsets from the tree's start), the key's record number and block. Then come data blocks
("RGDB"), whose records hold the key's name and values. USER.DAT's root has one key, `.Default`, and paths start
under it.

What this installation's registry says:
- **Window metrics** (`Control Panel\desktop\WindowMetrics`) are in twips, negative: the caption is −270 (18
  pixels), the border −15 (1), the scroll bars −240 (16), the icon spacing −1485 (99 pixels at 96 dpi).
- **Fonts** are LOGFONTs: MS Sans Serif 8 for menus, messages and status, bold (700) for captions, charset 204
  (Cyrillic).
- **The appearance scheme** is "Стандартная Windows" (Windows Standard). There is no `Control Panel\Colors` key,
  so the colors are Windows' defaults.
- **The wallpaper** is none: the desktop is plain.

**Shell links** (`.lnk`, `wincommon::res::load_shell_link`):
- A 0x4C-byte header holds the flags, the icon index, the show command and the hotkey.
- The item ID list is skipped. The LinkInfo gives the local base path; its offsets are at +16, and the common
  path suffix's at +24.
- The strings follow: the name, the relative path, the working directory, the arguments, the icon location. They
  are ANSI, or UTF-16 with the Unicode flag.

The Start Menu's 49 shortcuts all resolve.

## 5. The shell (`examples/win95/shell`)

`example_win95_shell` shows the installation's desktop, taskbar and Start menu at its screen size (800x600 here;
`NKX_WIN95_SCALE` scales the window).

**What it reads** (`win95::res`):
- **The appearance** (`read_appearance`): the screen and DPI from SYSTEM.DAT's display settings; the colors from
  `Control Panel\Colors` if saved, else the current scheme's (its last 25 COLORREFs), else Windows' defaults; the
  metrics (twips) and fonts (16- or 32-bit LOGFONTs) from WindowMetrics; the taskbar's edge and rectangle from
  `Explorer\StuckRects`.
- **Fonts:** raster fonts aren't in the registry: the Fonts folder's .FON files are scanned for the face, and the
  size is matched as GDI would (a negative height by points, a positive one by pixels). MS Sans Serif 8 is
  SSERIFE.FON's 13-pixel face. Its charset (204) loads as Latin-1, so the font gets Windows-1251's table
  (`wincommon::res::upper_half`, onyx_font's caller-supplied code page). Captions and the Start button use GDI's
  synthetic bold.
- **Icons** (`res/shell`): an icon is a module and an index (negative: a resource ID). Shortcuts give theirs or
  their target's; folders their `desktop.ini`'s; other files their type's (`HKCR\.ext`, its class's
  `DefaultIcon`, `%1` for the file's own). `.pif` files get PIFMGR.DLL's. `exe_module::icon(index, size)` picks
  the 32- or 16-pixel image, else scales the best one.
- **DOS paths** with 8.3 short names (`C:\PROGRA~1\MICROS~1\EXCHNG32.EXE`): the disk's own short names are gone
  from this copy, so a short name stands for the long names of its basis. The N-th in name order is tried first,
  and the rest of the path decides between them.
- **The desktop's objects:** My Computer and Network Neighborhood (named by SHELL32's strings 9216, 9217), the
  desktop's other shell objects (`Explorer\Desktop\NameSpace`, the Internet) by name, then the Desktop folder. The
  Recycle Bin is full when RECYCLED holds more than `desktop.ini` and INFO files.
- **The Start menu:** EXPLORER.EXE's template (menu 204) without Log Off, Suspend, Eject and Windows Update. The
  Start Menu folder goes under Programs, and Favorites and Recent under Favorites and Documents ("(пусто)" when
  empty). Find gets SHELL32's menu 229 and the registry's Find extensions. The button's text is EXPLORER's string
  578 ("Пуск"), the banner its bitmap 161, the flag 143.

**How it looks**, measured on ToastyTech's screenshots (at 640x480; the same at 800x600):
- **The taskbar:** a raised edge (3D light, then highlight), 28 pixels on the screen.
- **The Start button:** 2 pixels in from the edge, 22 high, raised (highlight, then 3D light; dark shadow, then
  shadow), pressed while the menu is open. The flag is at +4, and the bold text at +23 with 3 pixels after it.
- **The clock:** in a 1-pixel sunken box, in WIN.INI's time format without seconds ("H:mm").
- **The Start menu** is the toolkit's menu with this playground's painter (`shell/menu_look`), on two toolkit
  additions: item icons and popup styles (`toolkit.md` §5.2).
  - The frame: the raised edge and a pixel of the menu color.
  - The banner band: 21 pixels, the bitmap at its bottom and its top-left color above.
  - The items: 32 pixels with 32-pixel icons; the submenus' 22 with 16-pixel icons, highlighted a pixel short at
    the top and bottom.
  - Icons 6 pixels from the item's left, labels 6 after them. After the widest label: 31 pixels in the Start
    menu, 25 in its submenus.
  - Separators: 9 pixels, the lines at +2.
  - The submenu arrow: 4x7, 10 pixels from the item's right, 2 below the text's top.
  - Submenus overlap their parent by 6 pixels.
- **The desktop:** the background color. The icons go in columns from the top left, IconSpacing x
  IconVerticalSpacing apart (99 x 75 here), each 2 pixels below its cell's top. Titles are 4 pixels below the
  icon, centered and wrapped to the cell's width. They are white on a dark desktop. Selected, the icon is
  dithered with the highlight color and the title highlighted, with a focus rectangle around it 3 pixels wider
  than the text. The desktop and the folder windows are toolkit icon views (`toolkit.md` §7.7), painted by
  `look::widget_look`.

**Not yet** (after step 4):
- Keyboard mnemonics with Cyrillic letters: the toolkit's mnemonics are ASCII characters, so Alt+П can't match.
  The underline is drawn whole (a fix to `draw_mnemonic_text` for UTF-8).
- Titles that don't fit two lines aren't cut off with "...".
- The volume icon in the notification area.

## 6. Windows and dialogs (step 4)

**Marlett.** Windows 95 draws its frame controls' glyphs with the Marlett TrueType font, sized to the control's
face (DrawFrameControl: the face's smaller side). It draws them monochrome, hinted for 1-bit pixels. onyx_font
learned that: it selects a symbol font's charmap (Marlett's codes are U+F0xx; 'r' finds U+F072), and it has a
monochrome mode whose glyphs report their hinted bitmaps' metrics. nkx passes it as `font_options::monochrome`. At
10 pixels Marlett's caption glyphs are Windows' own, pixel for pixel: the close cross 8x7 at +4, +3 in its 16x14
button, minimize 6x2 at +4, +9, maximize 9x9 at +3, +2. The theme loads Marlett at 10 (caption buttons), 12
(scroll and combo box arrows: 7x4) and 13 pixels (check marks, the radio button's five parts). Every glyph's cell
is centered as an em, with the baseline at the em's bottom.

**The engine** (`engine/engine`, `engines.md` §3.4) owns the theme and the painters below and the menu look,
and applies them to the toolkit. `main.cc` loads it, and sets the backend's default font from its theme.

**Frames** (`look::window_look`, a toolkit window painter), measured on the screenshots:
- **Frame:** a sizable window's is 4 pixels (the raised edge, then 2 of the border color), a dialog's 3.
- **Caption:** CaptionHeight (18) high, in the active or inactive caption color. The window's small icon is at
  2, 1 (`window_options::icon`, a toolkit addition); the bold title 2 pixels after it, cut with "..." to fit.
- **Buttons:** 16x14, 2 pixels from the caption's top, minimize and maximize side by side, close 2 pixels apart
  and 2 from the right. Raised; pressed, the glyph moves a pixel down and right.
- **Moving and sizing** drag a 3-pixel halftone outline (DragFullWindows is 0).

**Controls** (`look::control_look`, a toolkit control painter):
- **Push buttons:** raised (highlight and 3D light; dark shadow and shadow). The default one is inside a black
  frame, the focus is dotted 4 pixels in, and the text sits (h - 13 - 1) / 2 down.
- **Check boxes:** a 13-pixel sunken white box with Marlett's check, the label 18 pixels right.
- **Radio buttons:** Marlett's circle: its fill, its four arcs, its dot.
- **Text fields and combo boxes:** sunken and white. A combo box's button is raised, with Marlett's arrow.
- **Group boxes and etched lines:** shadow, then highlight a pixel in.
- **Scroll bars** (`look::scrollbar_look`, the toolkit's scroll bar painter): raised arrow buttons, a track of the face dithered with white, a raised
  thumb as long as the page is of the whole.

**Dialogs** (`ui::dialog_box`) are their templates, in MS Sans Serif 8's base units. They use the runner
win311's dialogs use (`wincommon::ui::dialog_box`), with this look's `ui::dialog_look`: this playground's painters,
no system box, etched lines and group boxes. The shared runner skips hidden controls and those at negative
positions, as win311's did; SHELL32's Run, Shut Down and About templates have none. An editable combo box
(CBS_DROPDOWN) is a text field and a drop button in one sunken box; its list is a toolkit menu (the toolkit's
combo box only chooses). From SHELL32's templates:
- **Run (1003):** at the work area's bottom left. RunMRU is its history; a folder typed opens a folder window.
- **Shut Down (1064):** without the laptops' power states (the other choices move up), over the screen shaded
  with a black halftone. Shutting down or restarting ends the program.
- **About Windows (ShellAbout's 14352):** the version and the registered owner from the registry. The memory is
  this machine's, in SHELL32's "%s КБ", with WIN.INI's separator (a no-break space). The resources are a typical
  idle value: the playground has no 16-bit heaps. The logo is USER.EXE's first icon.

**Folder windows** (`shell/folder_window`) are framed windows (sizable, the three buttons, minimizing to the
taskbar). They hold:
- **The menu bar:** SHDOCVW.DLL's folder frame menu (263: Файл, Правка, Вид, Переход, Избранное, Сервис,
  Справка; Internet Explorer 4's shell is installed). Its titles have 6 pixels of space either side of the text
  and are highlighted when open. Справка > О программе opens About, Файл > Закрыть closes the window.
- **The objects:** large icons on white in a sunken box, in rows IconSpacing x IconVerticalSpacing apart, with a
  scroll bar when they don't fit. A click selects; a double click on a directory opens it.
- **The status bar:** "Объектов: N" (SHELL32's 6467) in a sunken pane.

My Computer holds the floppy drive, (C:), Control Panel and Printers, named by SHELL32's strings. A directory
holds its folders, then its files, hiding the extensions of registered types (HideFileExt). The view is drawn by
the playground, not the toolkit's list view, which has no icon mode.

**Task buttons:** one per window, after the Start button, at most 160 pixels wide. The icon is at +4, +3 and the
text at +22. The active window's button is pressed, filled with the white checker, its text bold. A click on it
minimizes the window; a click on another's restores and activates that window. The taskbar is a toolkit bar
(`nkx_ui_bar`, `toolkit.md` §7.2): kept above the windows, and pressing it doesn't take the activation from the
active window. Shut Down's shade is a bar too, shown after it, so it covers the taskbar.

**Not yet:** a window's system menu
(its icon only shows); the Browse button of Run; Control Panel and Printers as folders; the toolbars of Internet
Explorer's folder windows; check boxes in a measured dialog (none of these three has one).

## 7. Plan

| Step | What |
|---|---|
| 1 (done) | The shared readers; PE resources, MENUEX, code page 1251 |
| 2 (done) | Shortcuts (`.lnk`), the registry (`USER.DAT`): colors, metrics, the wallpaper; the installation's layout (Start Menu, Desktop) |
| 3 (done) | The shell: the desktop and its icons; the taskbar (the Start button, the clock); the Start menu, cascading from the folder tree, with the "Windows 95" banner |
| 4 (done) | Windows and dialogs: Windows 95 frames and captions (a toolkit window painter, Marlett glyphs); task buttons; a folder window; Run, Shut Down, About from their templates |
| 5 (done) | What came out shared and what look-specific: `engines.md`, revised (its plan continues the work) |

Geometry is checked against ToastyTech's (English) Windows 95 screenshots where they show the same thing: colors and
metrics are the same in every language.
