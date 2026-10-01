# =============================================================================
# nuklearpp - Modern C++20 wrapper for Nuklear with SDL3 backend
# =============================================================================

cmake_minimum_required(VERSION 3.20)

project(nuklearpp
        VERSION 0.1.0
        DESCRIPTION "Modern C++20 wrapper for Nuklear GUI library with SDL3 backend"
        LANGUAGES C CXX
)

# =============================================================================
# Neutrino CMake Integration
# =============================================================================
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Skip FetchContent update checks")
endif ()

include(FetchContent)

if (NOT DEFINED NEUTRINO_CMAKE_DIR)
    if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../neutrino-cmake/cmake/NeutrinoInit.cmake")
        set(NEUTRINO_CMAKE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../neutrino-cmake/cmake")
    else ()
        FetchContent_Declare(
                neutrino_cmake
                GIT_REPOSITORY https://github.com/devbrain/neutrino-cmake.git
                GIT_TAG master
                GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(neutrino_cmake)
        set(NEUTRINO_CMAKE_DIR "${neutrino_cmake_SOURCE_DIR}/cmake")
    endif ()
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
else ()
    option(NEUTRINO_NUKLEARPP_BUILD_EXAMPLES "Build example applications" OFF)
endif ()

# Optional sdlpp integration
option(NUKLEARPP_WITH_SDLPP "Enable lib_sdlpp integration if available" ON)

# =============================================================================
# C++ Standard
# =============================================================================

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# C Standard for Nuklear C implementation
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Symbol visibility (hide all by default)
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
    message(STATUS "  sdlpp support:   ${NUKLEARPP_WITH_SDLPP}")
    message(STATUS "")
endif ()
