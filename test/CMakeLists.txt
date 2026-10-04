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
)

target_link_libraries(nuklearpp_unittest
    PRIVATE
        nuklearpp
        doctest::doctest
)

if (NUKLEARPP_BUILD_SDL3_BACKEND)
    target_sources(nuklearpp_unittest PRIVATE test_sdl3_backend.cc)
    target_link_libraries(nuklearpp_unittest PRIVATE nuklearpp_sdl3)
endif ()

neutrino_target_warnings(nuklearpp_unittest)

set_target_properties(nuklearpp_unittest PROPERTIES
    FOLDER "Tests"
)

include(CTest)
add_test(NAME nuklearpp_unittest COMMAND nuklearpp_unittest)
