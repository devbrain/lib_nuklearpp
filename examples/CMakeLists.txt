# =============================================================================
# nuklearpp Examples (on the lib_sdlpp backend)
# =============================================================================

if (NUKLEARPP_BUILD_SDLPP_BACKEND)
    add_executable(example_nuklear_basic basic/main.cc)
    target_link_libraries(example_nuklear_basic PRIVATE nuklearpp_sdlpp)
    neutrino_target_warnings(example_nuklear_basic)

    add_executable(example_nuklear_layout layout_demo/main.cc)
    target_link_libraries(example_nuklear_layout PRIVATE nuklearpp_sdlpp)
    neutrino_target_warnings(example_nuklear_layout)

    add_executable(example_nuklear_gallery gallery/main.cc)
    target_link_libraries(example_nuklear_gallery PRIVATE nuklearpp_sdlpp)
    neutrino_target_warnings(example_nuklear_gallery)
    # The icons and images of Nuklear's own examples (example/icon, example/images), loaded at run time
    target_compile_definitions(example_nuklear_gallery PRIVATE
        NUKLEARPP_NUKLEAR_EXAMPLE_DIR="${nuklear_SOURCE_DIR}/example")
    # onyx_font's test fonts (TTF, Windows FON/FNT) for the Fonts window, read where the fetch put them
    FetchContent_GetProperties(onyx_font SOURCE_DIR _nuklearpp_onyx_font_dir)
    if (_nuklearpp_onyx_font_dir)
        target_compile_definitions(example_nuklear_gallery PRIVATE
            NUKLEARPP_ONYX_FONT_TESTDATA_DIR="${_nuklearpp_onyx_font_dir}/test/testdata")
    endif ()
endif ()
