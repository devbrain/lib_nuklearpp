# Windows 3.11 Program Manager, recreated with nkx (docs/design/win311_progman.md)
#
# It reads a Windows 3.x installation at run time: pass its WINDOWS directory on the command line or in
# NKX_WIN311_DIR. Nothing from it is in this repository.

# res/: reading the installation (menus, dialogs, strings, icons, bitmaps, cursors, .GRP and .INI files, fonts)
add_library(win311_res STATIC
    win311/res/image.hh
    win311/res/ini_file.hh
    win311/res/ini_file.cc
    win311/res/grp_file.hh
    win311/res/grp_file.cc
    win311/res/ne_module.hh
    win311/res/ne_module.cc
    win311/res/installation.hh
    win311/res/installation.cc
)
target_include_directories(win311_res PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/win311)
target_link_libraries(win311_res
    PUBLIC
        nuklearpp
    PRIVATE
        neutrino::libexe
        neutrino::onyx_image
        neutrino::onyx_font
)
neutrino_target_warnings(win311_res)

# win311_dump: prints what is read from an installation
add_executable(win311_dump win311/tools/dump.cc)
target_link_libraries(win311_dump PRIVATE win311_res)
neutrino_target_warnings(win311_dump)

# The readers' tests; the installation tests run when NKX_WIN311_DIR names a Windows directory
if (TARGET doctest::doctest)
    add_executable(win311_tests
        win311/test/main.cc
        win311/test/test_res.cc
    )
    target_link_libraries(win311_tests PRIVATE win311_res doctest::doctest)
    neutrino_target_warnings(win311_tests)
    add_test(NAME win311_tests COMMAND win311_tests)
endif ()
