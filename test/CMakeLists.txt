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
    test_chart.cc
    test_color_picker.cc
    test_edit.cc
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

include(CTest)
add_test(NAME nuklearpp_unittest COMMAND nuklearpp_unittest)
