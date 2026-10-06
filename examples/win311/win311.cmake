# Windows 3.11 Program Manager, recreated with nkx (docs/design/win311_progman.md)
#
# It reads a Windows 3.x installation at run time: pass its WINDOWS directory on the command line or in
# NKX_WIN311_DIR. Nothing from it is in this repository.

# res/: reading the installation (.GRP files, its layout, its settings), on the shared readers (wincommon)
add_library(win311_res STATIC
    win311/res/image.hh
    win311/res/ini_file.hh
    win311/res/grp_file.hh
    win311/res/grp_file.cc
    win311/res/ne_module.hh
    win311/res/installation.hh
    win311/res/installation.cc
    win311/res/system.hh
    win311/res/system.cc
)
target_include_directories(win311_res PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/win311)
target_link_libraries(win311_res
    PUBLIC
        wincommon_res
    PRIVATE
        neutrino::libexe
        neutrino::onyx_image
        neutrino::onyx_font
)
neutrino_target_warnings(win311_res)

# ui/: painting (look), the window manager (wm), Program Manager (progman) and the applications (apps), on nkx and
# the sdlpp backend
add_library(win311_ui STATIC
    win311/look/theme.hh
    win311/look/theme.cc
    win311/look/paint.hh
    win311/look/paint.cc
    win311/look/cursors.hh
    win311/look/cursors.cc
    win311/look/menu_look.hh
    win311/look/menu_look.cc
    win311/look/control_look.hh
    win311/look/control_look.cc
    win311/look/widget_look.hh
    win311/look/widget_look.cc
    win311/ui/dialog_box.hh
    win311/ui/dialog_box.cc
    win311/ui/message_box.hh
    win311/ui/message_box.cc
    win311/ui/file_open.hh
    win311/ui/file_open.cc
    win311/ui/shell_about.hh
    win311/ui/shell_about.cc
    win311/wm/frame.hh
    win311/wm/frame.cc
    win311/wm/desktop.hh
    win311/wm/desktop.cc
    win311/wm/window_look.hh
    win311/wm/window_look.cc
    win311/engine/engine.hh
    win311/engine/engine.cc
    win311/wm/window.hh
    win311/wm/scrollbar.hh
    win311/wm/scrollbar.cc
    win311/progman/group_window.hh
    win311/progman/group_window.cc
    win311/progman/program_manager.hh
    win311/progman/program_manager.cc
    win311/apps/calc_engine.hh
    win311/apps/calc_engine.cc
    win311/apps/calculator.hh
    win311/apps/calculator.cc
)
target_link_libraries(win311_ui PUBLIC win311_res wincommon_ui nuklearpp_sdlpp nuklearpp_ui)
neutrino_target_warnings(win311_ui)

# The program: Program Manager on the desktop
nuklearpp_add_example(example_win311_progman win311/main.cc)
target_link_libraries(example_win311_progman PRIVATE win311_ui)

# win311_dump: prints what is read from an installation
add_executable(win311_dump win311/tools/dump.cc)
target_link_libraries(win311_dump PRIVATE win311_res neutrino::onyx_font)
neutrino_target_warnings(win311_dump)

# The readers' tests; the installation tests run when NKX_WIN311_DIR names a Windows directory
if (TARGET doctest::doctest)
    add_executable(win311_tests
        win311/test/main.cc
        win311/test/test_res.cc
        win311/test/test_wm.cc
        win311/test/test_calc.cc
        win311/test/test_file_open.cc
        win311/test/test_engine.cc
    )
    target_link_libraries(win311_tests PRIVATE win311_ui doctest::doctest)
    neutrino_target_warnings(win311_tests)
    add_test(NAME win311_tests COMMAND win311_tests)
endif ()
