# Windows 95's shell, recreated with nkx (docs/design/win95_shell.md)
#
# It reads a Windows 95 installation at run time: pass its WINDOWS directory on the command line or in
# NKX_WIN95_DIR. Nothing from it is in this repository, and nothing is written to it.

# res/: reading the installation (its code page, registry, shell folders, shortcuts), on the shared readers
add_library(win95_res STATIC
    win95/res/installation.hh
    win95/res/installation.cc
)
target_include_directories(win95_res PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/win95)
target_link_libraries(win95_res PUBLIC wincommon_res)
neutrino_target_warnings(win95_res)

# win95_dump: prints what is read from an installation
add_executable(win95_dump win95/tools/dump.cc)
target_link_libraries(win95_dump PRIVATE win95_res)
neutrino_target_warnings(win95_dump)

# The readers' tests; the installation test runs when NKX_WIN95_DIR names a Windows 95 directory
if (TARGET doctest::doctest)
    add_executable(win95_tests
        win95/test/main.cc
        win95/test/test_res.cc
    )
    target_link_libraries(win95_tests PRIVATE win95_res doctest::doctest)
    neutrino_target_warnings(win95_tests)
    add_test(NAME win95_tests COMMAND win95_tests)
endif ()
