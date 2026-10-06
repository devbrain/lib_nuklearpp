# Windows 95's shell, recreated with nkx (docs/design/win95_shell.md)
#
# It reads a Windows 95 installation at run time: pass its WINDOWS directory on the command line or in
# NKX_WIN95_DIR. Nothing from it is in this repository, and nothing is written to it.

# res/: reading the installation (its code page, registry, shell folders, shortcuts, appearance, icons), on the
# shared readers
add_library(win95_res STATIC
    win95/res/installation.hh
    win95/res/installation.cc
    win95/res/appearance.hh
    win95/res/appearance.cc
    win95/res/shell.hh
    win95/res/shell.cc
)
target_include_directories(win95_res PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/win95)
target_link_libraries(win95_res PUBLIC wincommon_res PRIVATE neutrino::onyx_font)
neutrino_target_warnings(win95_res)

# ui/: painting (look) and the shell (the desktop, the taskbar, the Start menu), on nkx and the sdlpp backend
add_library(win95_ui STATIC
    win95/look/theme.hh
    win95/look/theme.cc
    win95/look/paint.hh
    win95/look/paint.cc
    win95/look/window_look.hh
    win95/look/window_look.cc
    win95/look/control_look.hh
    win95/look/control_look.cc
    win95/look/scrollbar.hh
    win95/look/scrollbar.cc
    win95/look/widget_look.hh
    win95/look/widget_look.cc
    win95/ui/dialog_box.hh
    win95/ui/dialog_box.cc
    win95/shell/menu_look.hh
    win95/shell/menu_look.cc
    win95/shell/start_menu.hh
    win95/shell/start_menu.cc
    win95/shell/taskbar.hh
    win95/shell/taskbar.cc
    win95/shell/desktop.hh
    win95/shell/desktop.cc
    win95/shell/dialogs.hh
    win95/shell/dialogs.cc
    win95/shell/folder_window.hh
    win95/shell/folder_window.cc
    win95/engine/engine.hh
    win95/engine/engine.cc
)
target_link_libraries(win95_ui PUBLIC win95_res wincommon_ui nuklearpp_sdlpp nuklearpp_ui)
neutrino_target_warnings(win95_ui)

# The program: the shell
nuklearpp_add_example(example_win95_shell win95/main.cc)
target_link_libraries(example_win95_shell PRIVATE win95_ui)

# win95_dump: prints what is read from an installation
add_executable(win95_dump win95/tools/dump.cc)
target_link_libraries(win95_dump PRIVATE win95_res)
neutrino_target_warnings(win95_dump)

# The readers' and the shell's tests; the installation test runs when NKX_WIN95_DIR names a Windows 95 directory
if (TARGET doctest::doctest)
    add_executable(win95_tests
        win95/test/main.cc
        win95/test/test_res.cc
        win95/test/test_shell.cc
        win95/test/test_engine.cc
    )
    target_link_libraries(win95_tests PRIVATE win95_ui doctest::doctest)
    neutrino_target_warnings(win95_tests)
    add_test(NAME win95_tests COMMAND win95_tests)
endif ()
