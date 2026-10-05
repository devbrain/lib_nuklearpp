# Windows 95 shell playground (examples/win95)

Status: in progress. Steps 1 (the shared readers) and 2 (the installation) are done.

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
| Fonts | `FONTS/SSERIFE.FON` (MS Sans Serif, Cyrillic), `MARLETT.TTF` (caption glyphs) | `nkx::sdlpp::font` |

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

## 5. Plan

| Step | What |
|---|---|
| 1 (done) | The shared readers; PE resources, MENUEX, code page 1251 |
| 2 (done) | Shortcuts (`.lnk`), the registry (`USER.DAT`): colors, metrics, the wallpaper; the installation's layout (Start Menu, Desktop) |
| 3 | The shell: the desktop and its icons; the taskbar (the Start button, task buttons, the clock); the Start menu, cascading from the folder tree, with the "Windows 95" banner |
| 4 | Windows and dialogs: Windows 95 frames and captions (a toolkit window painter, Marlett glyphs); a folder window on the list view; Run, Shut Down, About from their templates |
| 5 | What came out shared and what look-specific: the input to `engines.md` |

Geometry is checked against ToastyTech's (English) Windows 95 screenshots where they show the same thing: colors and
metrics are the same in every language.
