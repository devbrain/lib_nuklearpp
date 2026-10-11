# =============================================================================
# nuklearpp - Modern C++20 wrapper for Nuklear
# =============================================================================

cmake_minimum_required(VERSION 3.20)

project(nuklearpp
        VERSION 0.1.0
        DESCRIPTION "Modern C++20 wrapper for Nuklear GUI library"
        LANGUAGES C CXX
)

# =============================================================================
# Neutrino CMake Integration (FetchContent only)
# =============================================================================
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Skip FetchContent update checks")
endif ()

include(FetchContent)

if (NOT DEFINED NEUTRINO_CMAKE_DIR)
    FetchContent_Declare(
            neutrino_cmake
            GIT_REPOSITORY https://github.com/devbrain/neutrino-cmake.git
            GIT_TAG master
            GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(neutrino_cmake)
    set(NEUTRINO_CMAKE_DIR "${neutrino_cmake_SOURCE_DIR}/cmake")
endif ()

list(APPEND CMAKE_MODULE_PATH "${NEUTRINO_CMAKE_DIR}")
include(NeutrinoInit)

# =============================================================================
# Options
# =============================================================================

neutrino_define_library_options(nuklearpp)

neutrino_is_top_level(_nuklearpp_is_top_level)
if (_nuklearpp_is_top_level)
    option(NEUTRINO_NUKLEARPP_BUILD_EXAMPLES "Build example applications" ON)
    option(NEUTRINO_NUKLEARPP_BUILD_TESTS "Build tests" ON)
else ()
    option(NEUTRINO_NUKLEARPP_BUILD_EXAMPLES "Build example applications" OFF)
    option(NEUTRINO_NUKLEARPP_BUILD_TESTS "Build tests" OFF)
endif ()

# The lib_sdlpp backend (renderer, input, fonts through onyx_font)
option(NUKLEARPP_BUILD_SDLPP_BACKEND "Build the lib_sdlpp backend" ON)
set(NUKLEARPP_SDLPP_DEFAULT_FONT "bios8x16" CACHE STRING
    "Built-in font of the sdlpp backend: bios8x16, bios8x14, bios8x8, proggy or none")
set_property(CACHE NUKLEARPP_SDLPP_DEFAULT_FONT PROPERTY STRINGS bios8x16 bios8x14 bios8x8 proggy none)

# Nuklear's own font baker (nk_font_atlas, the embedded ProggyClean, TTF loading): not needed with the sdlpp
# backend's fonts, so off unless asked for; the sdlpp backend's `proggy` default font turns it on
option(NUKLEARPP_NUKLEAR_FONT_BAKING "Compile Nuklear's font baker and default font (nk_font_atlas)" OFF)
set(NUKLEARPP_FONT_BAKING_ENABLED ${NUKLEARPP_NUKLEAR_FONT_BAKING})
if (NUKLEARPP_BUILD_SDLPP_BACKEND AND NUKLEARPP_SDLPP_DEFAULT_FONT STREQUAL "proggy")
    set(NUKLEARPP_FONT_BAKING_ENABLED ON)
endif ()

# Buttons fire on release (after a press that started over them); OFF makes them fire on press
option(NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE "Buttons fire on mouse release instead of press" ON)

# Nuklear's printf-style functions (nk_labelf, nk_tooltipf, nk_value_*): nuklearpp formats text itself, so off;
# for applications that call them
option(NUKLEARPP_NUKLEAR_STANDARD_VARARGS "Compile Nuklear's printf-style functions (NK_INCLUDE_STANDARD_VARARGS)" OFF)

# The toolkit: application widgets (windows, menus, dialogs, lists, MDI) on top of the wrapper, in nuklearpp_ui
option(NUKLEARPP_BUILD_UI "Build the toolkit (nuklearpp_ui)" ON)

# =============================================================================
# C++ Standard
# =============================================================================

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# C Standard for Nuklear C implementation
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Symbol visibility
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN YES)

# =============================================================================
# Output directories
# =============================================================================
if (_nuklearpp_is_top_level)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
endif ()

# =============================================================================
# Fetch Nuklear (FetchContent only - no local prefetched/installed libs)
# =============================================================================

FetchContent_Declare(
    nuklear
    GIT_REPOSITORY https://github.com/Immediate-Mode-UI/Nuklear.git
    GIT_TAG v4.13.3
    GIT_SHALLOW TRUE
    PATCH_COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch_nuklear_utf.cmake
)
FetchContent_MakeAvailable(nuklear)

if (NOT TARGET nuklear)
    add_library(nuklear INTERFACE)
    target_include_directories(nuklear SYSTEM INTERFACE
        $<BUILD_INTERFACE:${nuklear_SOURCE_DIR}>
        $<BUILD_INTERFACE:${nuklear_SOURCE_DIR}/demo>
        $<INSTALL_INTERFACE:include>
    )
    add_library(nuklear::nuklear ALIAS nuklear)
endif ()

# =============================================================================
# Main Library Target
# =============================================================================

set(PROJECT_ROOT ${CMAKE_CURRENT_SOURCE_DIR})

add_subdirectory(src/nuklearpp)

# =============================================================================
# Unit Tests
# =============================================================================

if (NEUTRINO_NUKLEARPP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(test)
endif ()

# =============================================================================
# Examples
# =============================================================================

if (NEUTRINO_NUKLEARPP_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif ()

# =============================================================================
# API documentation (Doxygen): `cmake --build <dir> --target docs`
# =============================================================================

option(NUKLEARPP_BUILD_DOCS "Add the `docs` target: the public API's Doxygen documentation" OFF)
if (NUKLEARPP_BUILD_DOCS)
    find_package(Doxygen REQUIRED)
    set(NUKLEARPP_DOCS_OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/docs)
    configure_file(docs/Doxyfile.in ${NUKLEARPP_DOCS_OUTPUT}/Doxyfile @ONLY)
    add_custom_target(docs
            COMMAND Doxygen::doxygen ${NUKLEARPP_DOCS_OUTPUT}/Doxyfile
            WORKING_DIRECTORY ${NUKLEARPP_DOCS_OUTPUT}
            COMMENT "Generating the API documentation in ${NUKLEARPP_DOCS_OUTPUT}/html"
            VERBATIM)
endif ()

# =============================================================================
# Summary
# =============================================================================

if (_nuklearpp_is_top_level)
    neutrino_print_options(nuklearpp)
    message(STATUS "")
    message(STATUS "nuklearpp ${PROJECT_VERSION} Configuration:")
    message(STATUS "  C++ Standard:    20")
    if (NEUTRINO_NUKLEARPP_BUILD_SHARED)
        message(STATUS "  Library type:    SHARED")
    else ()
        message(STATUS "  Library type:    STATIC")
    endif ()
    message(STATUS "  Build tests:     ${NEUTRINO_NUKLEARPP_BUILD_TESTS}")
    message(STATUS "  Build examples:  ${NEUTRINO_NUKLEARPP_BUILD_EXAMPLES}")
    message(STATUS "  Build docs:      ${NEUTRINO_NUKLEARPP_BUILD_DOCS}")
    message(STATUS "  Font baking:     ${NUKLEARPP_FONT_BAKING_ENABLED}")
    message(STATUS "  sdlpp backend:   ${NUKLEARPP_BUILD_SDLPP_BACKEND}")
    if (NUKLEARPP_BUILD_SDLPP_BACKEND)
        message(STATUS "  Default font:    ${NUKLEARPP_SDLPP_DEFAULT_FONT}")
    endif ()
    message(STATUS "")
endif ()
