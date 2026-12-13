# =============================================================================
# nuklearpp Tests
# =============================================================================

# Fetch doctest via neutrino-cmake (FetchContent only)
include(${NEUTRINO_CMAKE_DIR}/deps/doctest.cmake)
neutrino_fetch_doctest()

add_executable(nuklearpp_unittest
    main.cc
    test_core.cc
    test_conversions_geometry.cc
    test_conversions_color.cc
    test_conversions_string.cc
    test_flags.cc
    test_context.cc
    test_window.cc
    test_scope_guard.cc
    test_layout.cc
    test_label.cc
    test_style.cc
    test_button.cc
    test_toggle.cc
    test_value.cc
    test_tree.cc
    test_menu.cc
    test_popup.cc
    test_combo.cc
    test_adapters.cc
    test_chart.cc
    test_color_picker.cc
    test_edit.cc
    test_text_history.cc
    test_canvas.cc
    test_theme.cc
    test_image.cc
    test_scroll.cc
    test_input.cc
    test_cursor.cc
    test_ergonomics.cc
    test_font.cc
    test_color.cc
)

# The version the library was built with, to compare with version()
target_compile_definitions(nuklearpp_unittest PRIVATE NUKLEARPP_TEST_PROJECT_VERSION="${PROJECT_VERSION}")

target_link_libraries(nuklearpp_unittest
    PRIVATE
        nuklearpp
        doctest::doctest
)

if (NUKLEARPP_BUILD_UI)
    target_sources(nuklearpp_unittest PRIVATE test_ui_context.cc test_ui_menu.cc test_ui_dialog.cc test_ui_widgets.cc test_ui_keyboard.cc test_ui_window.cc test_ui_mdi.cc test_ui_tree.cc test_ui_property_grid.cc test_ui_file_selector.cc test_ui_scrollbar.cc test_ui_icon_view.cc test_ui_scopes.cc test_ui_string_list.cc test_ui_geometry.cc test_ui_text.cc test_ui_disabled.cc test_ui_results.cc test_ui_adapters.cc test_ui_hit.cc test_ui_identity.cc ui_frames.hh)
    target_link_libraries(nuklearpp_unittest PRIVATE nuklearpp_ui)
    # White-box tests reach the toolkit's parts (src/nuklearpp/ui/internals.hh, §29.7)
    target_include_directories(nuklearpp_unittest PRIVATE ${PROJECT_SOURCE_DIR}/src)
endif ()

if (NUKLEARPP_BUILD_SDLPP_BACKEND)
    target_sources(nuklearpp_unittest PRIVATE test_sdlpp_backend.cc)
    if (NUKLEARPP_BUILD_UI)
        target_sources(nuklearpp_unittest PRIVATE test_sdlpp_toolkit.cc)
    endif ()
    target_link_libraries(nuklearpp_unittest PRIVATE nuklearpp_sdlpp)
    # The built-in font the backend was configured with, for the tests that measure it
    target_compile_definitions(nuklearpp_unittest PRIVATE
        NUKLEARPP_TEST_DEFAULT_FONT="${NUKLEARPP_SDLPP_DEFAULT_FONT}")
    # onyx_font's test fonts (TTF, Windows FON), read where the fetch put them
    FetchContent_GetProperties(onyx_font SOURCE_DIR _nuklearpp_onyx_font_dir)
    if (_nuklearpp_onyx_font_dir)
        target_compile_definitions(nuklearpp_unittest PRIVATE
            NUKLEARPP_ONYX_FONT_TESTDATA_DIR="${_nuklearpp_onyx_font_dir}/test/testdata")
    endif ()
endif ()

neutrino_target_warnings(nuklearpp_unittest)

set_target_properties(nuklearpp_unittest PROPERTIES
    FOLDER "Tests"
)

# Misuse in a Release build (docs/design/toolkit.md §31.15): every widget built outside a window does nothing and
# returns its empty result. The core and the toolkit are built again into this test with NDEBUG (no debug traps;
# one definition of every inline function), whatever the build type
if (NUKLEARPP_BUILD_UI)
    set(_nkx_src ${PROJECT_SOURCE_DIR}/src/nuklearpp)
    set(_misuse_sources)
    foreach (_target IN ITEMS nuklearpp nuklearpp_ui)
        get_target_property(_sources ${_target} SOURCES)
        foreach (_source IN LISTS _sources)
            if (_source MATCHES "\\.(cc|c)$")
                if (NOT IS_ABSOLUTE ${_source})
                    set(_source ${_nkx_src}/${_source})
                endif ()
                list(APPEND _misuse_sources ${_source})
            endif ()
        endforeach ()
    endforeach ()
    add_executable(nuklearpp_misuse_test main.cc test_misuse.cc ${_misuse_sources})
    target_compile_definitions(nuklearpp_misuse_test PRIVATE
        NDEBUG NUKLEARPP_STATIC_DEFINE NKX_UI_STATIC_DEFINE NUKLEARPP_VERSION="${PROJECT_VERSION}"
        $<TARGET_PROPERTY:nuklearpp,INTERFACE_COMPILE_DEFINITIONS>)
    target_include_directories(nuklearpp_misuse_test PRIVATE
        ${PROJECT_SOURCE_DIR}/src ${_nkx_src}
        $<TARGET_PROPERTY:nuklearpp,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:nuklearpp_ui,INTERFACE_INCLUDE_DIRECTORIES>)
    target_link_libraries(nuklearpp_misuse_test PRIVATE nuklear::nuklear failsafe doctest::doctest)
    if (MSVC)
        set_source_files_properties(${_nkx_src}/nuklear_impl.c PROPERTIES COMPILE_FLAGS "/W0")
    else ()
        set_source_files_properties(${_nkx_src}/nuklear_impl.c PROPERTIES COMPILE_FLAGS "-w")
    endif ()
    neutrino_target_warnings(nuklearpp_misuse_test)
    set_target_properties(nuklearpp_misuse_test PROPERTIES FOLDER "Tests")
endif ()

# An allocation failing in a callback inside Nuklear (the SDL clipboard's): its own executable, as it replaces the
# global operator new
if (NUKLEARPP_BUILD_SDLPP_BACKEND)
    add_executable(nuklearpp_callback_failure_test main.cc test_callback_failure.cc widget_frames.hh)
    target_link_libraries(nuklearpp_callback_failure_test PRIVATE nuklearpp nuklearpp_sdlpp doctest::doctest)
    neutrino_target_warnings(nuklearpp_callback_failure_test)
    set_target_properties(nuklearpp_callback_failure_test PROPERTIES FOLDER "Tests")
endif ()

include(CTest)
add_test(NAME nuklearpp_unittest COMMAND nuklearpp_unittest)
if (TARGET nuklearpp_callback_failure_test)
    add_test(NAME nuklearpp_callback_failure_test COMMAND nuklearpp_callback_failure_test)
endif ()
if (TARGET nuklearpp_misuse_test)
    add_test(NAME nuklearpp_misuse_test COMMAND nuklearpp_misuse_test)
endif ()
