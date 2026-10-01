# =============================================================================
# nuklearpp Examples
# =============================================================================

function(add_example_executable name path)
    add_executable(${name} ${path})
    target_link_libraries(${name} PRIVATE nuklearpp)
    neutrino_target_warnings(${name})
endfunction()

add_example_executable(example_nuklear_sdl3 basic_sdl3/main.cc)
