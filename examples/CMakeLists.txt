# =============================================================================
# nuklearpp Examples
# =============================================================================

if (NUKLEARPP_BUILD_SDL3_BACKEND)
    add_executable(example_nuklear_sdl3 basic_sdl3/main.cc)
    target_link_libraries(example_nuklear_sdl3 PRIVATE nuklearpp_sdl3)
    neutrino_target_warnings(example_nuklear_sdl3)

    add_executable(example_nuklear_layout layout_demo/main.cc)
    target_link_libraries(example_nuklear_layout PRIVATE nuklearpp_sdl3)
    neutrino_target_warnings(example_nuklear_layout)

    add_executable(example_nuklear_gallery gallery/main.cc)
    target_link_libraries(example_nuklear_gallery PRIVATE nuklearpp_sdl3)
    neutrino_target_warnings(example_nuklear_gallery)
    # The icons and images of Nuklear's own examples (example/icon, example/images), loaded at run time
    target_compile_definitions(example_nuklear_gallery PRIVATE
        NUKLEARPP_NUKLEAR_EXAMPLE_DIR="${nuklear_SOURCE_DIR}/example")
endif ()
