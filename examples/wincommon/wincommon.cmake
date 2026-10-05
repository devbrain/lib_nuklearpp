# The Windows examples' shared readers: NE and PE resources, ANSI code pages, .INI files

if (NOT TARGET wincommon_res)
    add_library(wincommon_res STATIC
        ${CMAKE_CURRENT_LIST_DIR}/res/image.hh
        ${CMAKE_CURRENT_LIST_DIR}/res/codepage.hh
        ${CMAKE_CURRENT_LIST_DIR}/res/codepage.cc
        ${CMAKE_CURRENT_LIST_DIR}/res/ini_file.hh
        ${CMAKE_CURRENT_LIST_DIR}/res/ini_file.cc
        ${CMAKE_CURRENT_LIST_DIR}/res/exe_module.hh
        ${CMAKE_CURRENT_LIST_DIR}/res/exe_module.cc
        ${CMAKE_CURRENT_LIST_DIR}/res/registry.hh
        ${CMAKE_CURRENT_LIST_DIR}/res/registry.cc
        ${CMAKE_CURRENT_LIST_DIR}/res/shell_link.hh
        ${CMAKE_CURRENT_LIST_DIR}/res/shell_link.cc
    )
    target_include_directories(wincommon_res PUBLIC ${CMAKE_CURRENT_LIST_DIR}/..)
    target_link_libraries(wincommon_res
        PUBLIC
            nuklearpp
        PRIVATE
            neutrino::libexe
            neutrino::onyx_image
    )
    neutrino_target_warnings(wincommon_res)
endif ()
