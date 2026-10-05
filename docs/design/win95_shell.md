# Windows 95 shell playground (examples/win95)

Status: in progress. Step 1 (the shared readers) is done.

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

## 4. Plan

| Step | What |
|---|---|
| 1 (done) | The shared readers; PE resources, MENUEX, code page 1251 |
| 2 | Shortcuts (`.lnk`), the registry (`USER.DAT`): colors, metrics, the wallpaper; the installation's layout (Start Menu, Desktop) |
| 3 | The shell: the desktop and its icons; the taskbar (the Start button, task buttons, the clock); the Start menu, cascading from the folder tree, with the "Windows 95" banner |
| 4 | Windows and dialogs: Windows 95 frames and captions (a toolkit window painter, Marlett glyphs); a folder window on the list view; Run, Shut Down, About from their templates |
| 5 | What came out shared and what look-specific: the input to `engines.md` |

Geometry is checked against ToastyTech's (English) Windows 95 screenshots where they show the same thing: colors and
metrics are the same in every language.
