# The Windows examples' shared code: the readers (NE and PE resources, ANSI code pages, .INI files), the drawing
# primitives both looks share (look/), and the dialog runner (ui/)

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

if (NOT TARGET wincommon_ui)
    add_library(wincommon_ui STATIC
        ${CMAKE_CURRENT_LIST_DIR}/look/paint.hh
        ${CMAKE_CURRENT_LIST_DIR}/look/paint.cc
        ${CMAKE_CURRENT_LIST_DIR}/ui/dialog_box.hh
        ${CMAKE_CURRENT_LIST_DIR}/ui/dialog_box.cc
    )
    target_include_directories(wincommon_ui PUBLIC ${CMAKE_CURRENT_LIST_DIR}/..)
    target_link_libraries(wincommon_ui PUBLIC wincommon_res nuklearpp_sdlpp nuklearpp_ui)
    neutrino_target_warnings(wincommon_ui)
endif ()
