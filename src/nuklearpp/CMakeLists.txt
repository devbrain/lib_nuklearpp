# =============================================================================
# nuklearpp Library Targets
# =============================================================================

include(GenerateExportHeader)

# =============================================================================
# Dependencies via neutrino-cmake (FetchContent only)
# =============================================================================

# failsafe - Error handling library
include(${NEUTRINO_CMAKE_DIR}/deps/failsafe.cmake)
neutrino_fetch_failsafe()

# expected - std::expected backport
include(${NEUTRINO_CMAKE_DIR}/deps/expected.cmake)
neutrino_fetch_expected()

# =============================================================================
# Core nuklearpp Target (Completely Independent of SDL3)
# =============================================================================

neutrino_library_type(nuklearpp _lib_type)
add_library(nuklearpp ${_lib_type})

# Create neutrino:: and nuklearpp:: aliases
add_library(neutrino::nuklearpp ALIAS nuklearpp)
add_library(nuklearpp::nuklearpp ALIAS nuklearpp)

target_sources(nuklearpp
    PUBLIC
        ${PROJECT_ROOT}/include/nuklearpp/nuklearpp.hh
        ${PROJECT_ROOT}/include/nuklearpp/nuklear.hh
        ${PROJECT_ROOT}/include/nuklearpp/context.hh

        ${PROJECT_ROOT}/include/nuklearpp/allocator/generic_allocator.hh
        ${PROJECT_ROOT}/include/nuklearpp/allocator/pmr_allocator.hh
        ${PROJECT_ROOT}/include/nuklearpp/allocator/simple_allocator.hh


        ${PROJECT_ROOT}/include/nuklearpp/detail/color.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/compiler.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/expected.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/export.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/flags.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/format.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/geometry.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/pointer.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/scope_guard.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/string.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/type_utils.hh

        ${PROJECT_ROOT}/include/nuklearpp/window.hh
        ${PROJECT_ROOT}/include/nuklearpp/layout.hh
        ${PROJECT_ROOT}/include/nuklearpp/label.hh
        ${PROJECT_ROOT}/include/nuklearpp/style.hh
        ${PROJECT_ROOT}/include/nuklearpp/button.hh
        ${PROJECT_ROOT}/include/nuklearpp/widget.hh
        ${PROJECT_ROOT}/include/nuklearpp/toggle.hh
        ${PROJECT_ROOT}/include/nuklearpp/value.hh
        ${PROJECT_ROOT}/include/nuklearpp/tree.hh
        ${PROJECT_ROOT}/include/nuklearpp/menu.hh
        ${PROJECT_ROOT}/include/nuklearpp/popup.hh
        ${PROJECT_ROOT}/include/nuklearpp/combo.hh
        ${PROJECT_ROOT}/include/nuklearpp/chart.hh
        ${PROJECT_ROOT}/include/nuklearpp/color_picker.hh
        ${PROJECT_ROOT}/include/nuklearpp/rule.hh
        ${PROJECT_ROOT}/include/nuklearpp/theme.hh
        ${PROJECT_ROOT}/include/nuklearpp/image.hh
        ${PROJECT_ROOT}/include/nuklearpp/input.hh
        ${PROJECT_ROOT}/include/nuklearpp/cursor.hh
        ${PROJECT_ROOT}/include/nuklearpp/font.hh
        ${PROJECT_ROOT}/include/nuklearpp/edit.hh
        ${PROJECT_ROOT}/include/nuklearpp/canvas.hh
    PRIVATE
        nuklearpp.cc
        nuklear_impl.c

        allocator/generic_allocator.cc
        allocator/pmr_allocator.cc
        allocator/simple_allocator.cc
)

# The trigger macro changes struct nk_mouse, so users must see the same setting: PUBLIC
if (NOT NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE)
    target_compile_definitions(nuklearpp PUBLIC NUKLEARPP_BUTTON_TRIGGER_ON_PRESS)
endif ()

# Suppress warnings on third-party Nuklear C implementation
if (MSVC)
    set_source_files_properties(nuklear_impl.c PROPERTIES COMPILE_FLAGS "/W0")
else ()
    set_source_files_properties(nuklear_impl.c PROPERTIES COMPILE_FLAGS "-w")
endif ()

target_compile_features(nuklearpp PUBLIC cxx_std_20)

if (MSVC)
    target_compile_options(nuklearpp PUBLIC /Zc:preprocessor)
endif ()

generate_export_header(nuklearpp
    BASE_NAME NUKLEARPP
    EXPORT_FILE_NAME ${CMAKE_CURRENT_BINARY_DIR}/nuklearpp_export.h
)

target_include_directories(nuklearpp
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_ROOT}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# Core nuklearpp links ONLY Nuklear and utility libs, ZERO SDL3
target_link_libraries(nuklearpp
    PUBLIC
        nuklear::nuklear
        failsafe
        tl::expected
)

neutrino_target_warnings(nuklearpp)

if (NEUTRINO_NUKLEARPP_BUILD_SHARED)
    set_target_properties(nuklearpp PROPERTIES
        CXX_VISIBILITY_PRESET hidden
        C_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN YES
    )
endif ()

set_target_properties(nuklearpp PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    POSITION_INDEPENDENT_CODE ON
    FOLDER "Libraries"
)

# =============================================================================
# Optional SDL3 Backend Target
# =============================================================================

if (NUKLEARPP_BUILD_SDL3_BACKEND)
    # SDL3 via neutrino-cmake (FetchContent only)
    include(${NEUTRINO_CMAKE_DIR}/deps/SDL3.cmake)
    if (NEUTRINO_NUKLEARPP_BUILD_SHARED)
        set(_nuklearpp_had_pic FALSE)
        if (DEFINED CMAKE_POSITION_INDEPENDENT_CODE)
            set(_nuklearpp_had_pic TRUE)
            set(_nuklearpp_saved_pic "${CMAKE_POSITION_INDEPENDENT_CODE}")
        endif ()
        set(CMAKE_POSITION_INDEPENDENT_CODE ON)
        neutrino_fetch_sdl3()
        if (_nuklearpp_had_pic)
            set(CMAKE_POSITION_INDEPENDENT_CODE "${_nuklearpp_saved_pic}")
            unset(_nuklearpp_saved_pic)
        else ()
            unset(CMAKE_POSITION_INDEPENDENT_CODE)
        endif ()
        unset(_nuklearpp_had_pic)
    else ()
        neutrino_fetch_sdl3()
    endif ()

    add_library(nuklearpp_sdl3 ${_lib_type})
    add_library(neutrino::nuklearpp_sdl3 ALIAS nuklearpp_sdl3)
    add_library(nuklearpp::sdl3 ALIAS nuklearpp_sdl3)

    target_sources(nuklearpp_sdl3
        PUBLIC
            ${PROJECT_ROOT}/include/nuklearpp/backend/sdl3.hh
            ${PROJECT_ROOT}/include/nuklearpp/backend/sdl3_main.hh
            ${PROJECT_ROOT}/include/nuklearpp/backend/sdl3_texture.hh
            ${PROJECT_ROOT}/include/nuklearpp/backend/sdl3_cursor.hh
        PRIVATE
            backend/nuklear_sdl3_backend.c
    )

    if (MSVC)
        set_source_files_properties(backend/nuklear_sdl3_backend.c PROPERTIES COMPILE_FLAGS "/W0")
    else ()
        set_source_files_properties(backend/nuklear_sdl3_backend.c PROPERTIES COMPILE_FLAGS "-w")
    endif ()

    target_compile_features(nuklearpp_sdl3 PUBLIC cxx_std_20)

    target_include_directories(nuklearpp_sdl3
        PUBLIC
            $<BUILD_INTERFACE:${PROJECT_ROOT}/include>
            $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
            $<INSTALL_INTERFACE:include>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
    )

    target_link_libraries(nuklearpp_sdl3
        PUBLIC
            nuklearpp
            SDL3::SDL3
    )

    target_include_directories(nuklearpp_sdl3 SYSTEM PUBLIC
        $<TARGET_PROPERTY:SDL3::SDL3,INTERFACE_INCLUDE_DIRECTORIES>
    )

    neutrino_target_warnings(nuklearpp_sdl3)

    if (NEUTRINO_NUKLEARPP_BUILD_SHARED)
        set_target_properties(nuklearpp_sdl3 PROPERTIES
            CXX_VISIBILITY_PRESET hidden
            C_VISIBILITY_PRESET hidden
            VISIBILITY_INLINES_HIDDEN YES
        )
    endif ()

    set_target_properties(nuklearpp_sdl3 PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
        POSITION_INDEPENDENT_CODE ON
        FOLDER "Libraries"
    )
endif ()

# =============================================================================
# Optional lib_sdlpp Backend Target
# =============================================================================

if (NUKLEARPP_BUILD_SDLPP_BACKEND)
    # lib_sdlpp via neutrino-cmake. The backend needs lib_sdlpp's 16-bit-index render_geometry: until that is
    # released upstream, a sibling checkout (../lib_sdlpp) is used when present, unless the standard FetchContent
    # override FETCHCONTENT_SOURCE_DIR_SDLPP is already set.
    if (NOT DEFINED FETCHCONTENT_SOURCE_DIR_SDLPP AND EXISTS "${PROJECT_ROOT}/../lib_sdlpp/CMakeLists.txt")
        get_filename_component(_nuklearpp_local_sdlpp "${PROJECT_ROOT}/../lib_sdlpp" ABSOLUTE)
        set(FETCHCONTENT_SOURCE_DIR_SDLPP "${_nuklearpp_local_sdlpp}")
        message(STATUS "[nuklearpp] Using the local lib_sdlpp checkout: ${_nuklearpp_local_sdlpp}")
    endif ()
    include(${NEUTRINO_CMAKE_DIR}/deps/sdlpp.cmake)
    if (NEUTRINO_NUKLEARPP_BUILD_SHARED)
        set(_nuklearpp_had_pic FALSE)
        if (DEFINED CMAKE_POSITION_INDEPENDENT_CODE)
            set(_nuklearpp_had_pic TRUE)
            set(_nuklearpp_saved_pic "${CMAKE_POSITION_INDEPENDENT_CODE}")
        endif ()
        set(CMAKE_POSITION_INDEPENDENT_CODE ON)
        neutrino_fetch_sdlpp()
        if (_nuklearpp_had_pic)
            set(CMAKE_POSITION_INDEPENDENT_CODE "${_nuklearpp_saved_pic}")
            unset(_nuklearpp_saved_pic)
        else ()
            unset(CMAKE_POSITION_INDEPENDENT_CODE)
        endif ()
        unset(_nuklearpp_had_pic)
    else ()
        neutrino_fetch_sdlpp()
    endif ()

    add_library(nuklearpp_sdlpp ${_lib_type})
    add_library(neutrino::nuklearpp_sdlpp ALIAS nuklearpp_sdlpp)
    add_library(nuklearpp::sdlpp ALIAS nuklearpp_sdlpp)

    target_sources(nuklearpp_sdlpp
        PUBLIC
            ${PROJECT_ROOT}/include/nuklearpp/backend/sdlpp.hh
            ${PROJECT_ROOT}/include/nuklearpp/backend/sdlpp_context.hh
            ${PROJECT_ROOT}/include/nuklearpp/backend/sdlpp_font.hh
            ${PROJECT_ROOT}/include/nuklearpp/backend/sdlpp_texture.hh
            ${PROJECT_ROOT}/include/nuklearpp/backend/sdlpp_cursor.hh
        PRIVATE
            backend/sdlpp_context.cc
            backend/sdlpp_font.cc
    )

    generate_export_header(nuklearpp_sdlpp
        BASE_NAME NKX_SDLPP
        EXPORT_FILE_NAME ${CMAKE_CURRENT_BINARY_DIR}/nuklearpp_sdlpp_export.h
    )

    target_compile_features(nuklearpp_sdlpp PUBLIC cxx_std_20)

    target_include_directories(nuklearpp_sdlpp
        PUBLIC
            $<BUILD_INTERFACE:${PROJECT_ROOT}/include>
            $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
            $<INSTALL_INTERFACE:include>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
    )

    target_link_libraries(nuklearpp_sdlpp
        PUBLIC
            nuklearpp
            neutrino::sdlpp
    )

    # The built-in default font (see docs/design/sdlpp_backend.md)
    string(TOUPPER "${NUKLEARPP_SDLPP_DEFAULT_FONT}" _nuklearpp_default_font)
    if (NOT _nuklearpp_default_font MATCHES "^(BIOS8X16|BIOS8X14|BIOS8X8|PROGGY|NONE)$")
        message(FATAL_ERROR "NUKLEARPP_SDLPP_DEFAULT_FONT: unknown font '${NUKLEARPP_SDLPP_DEFAULT_FONT}'")
    endif ()
    target_compile_definitions(nuklearpp_sdlpp
        PRIVATE NKX_SDLPP_DEFAULT_FONT=NKX_SDLPP_FONT_${_nuklearpp_default_font})
    unset(_nuklearpp_default_font)

    neutrino_target_warnings(nuklearpp_sdlpp)

    if (NEUTRINO_NUKLEARPP_BUILD_SHARED)
        set_target_properties(nuklearpp_sdlpp PROPERTIES
            CXX_VISIBILITY_PRESET hidden
            C_VISIBILITY_PRESET hidden
            VISIBILITY_INLINES_HIDDEN YES
        )
    endif ()

    set_target_properties(nuklearpp_sdlpp PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
        POSITION_INDEPENDENT_CODE ON
        FOLDER "Libraries"
    )
endif ()

