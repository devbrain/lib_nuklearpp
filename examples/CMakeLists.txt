# =============================================================================
# nuklearpp Examples (on the lib_sdlpp backend)
# =============================================================================
#
# Every example derives from examples::app (common/example_app.hh, header-only): the window, the backend context
# and the frame loop are written once there.

if (NUKLEARPP_BUILD_SDLPP_BACKEND)
    function(nuklearpp_add_example target)
        add_executable(${target} ${ARGN})
        target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common)
        target_link_libraries(${target} PRIVATE nuklearpp_sdlpp)
        neutrino_target_warnings(${target})
    endfunction()

    nuklearpp_add_example(example_nuklear_basic basic/main.cc)

    nuklearpp_add_example(example_nuklear_layout
        layout_demo/main.cc
        layout_demo/windows.hh
        layout_demo/rows.cc
        layout_demo/groups.cc
        layout_demo/space.cc
        layout_demo/style.cc
    )

    include(gallery/gallery.cmake)
endif ()
