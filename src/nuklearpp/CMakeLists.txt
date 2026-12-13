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

# =============================================================================
# Core nuklearpp Target (independent of any renderer)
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
        ${PROJECT_ROOT}/include/nuklearpp/color.hh
        ${PROJECT_ROOT}/include/nuklearpp/id.hh

        ${PROJECT_ROOT}/include/nuklearpp/allocator/generic_allocator.hh
        ${PROJECT_ROOT}/include/nuklearpp/allocator/pmr_allocator.hh
        ${PROJECT_ROOT}/include/nuklearpp/allocator/simple_allocator.hh


        ${PROJECT_ROOT}/include/nuklearpp/detail/callback_failure.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/color.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/compiler.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/edit_focus.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/expected.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/export.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/flags.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/format.hh
        ${PROJECT_ROOT}/include/nuklearpp/detail/geometry.hh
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
        ${PROJECT_ROOT}/include/nuklearpp/image_ref.hh
        ${PROJECT_ROOT}/include/nuklearpp/input.hh
        ${PROJECT_ROOT}/include/nuklearpp/cursor.hh
        ${PROJECT_ROOT}/include/nuklearpp/font.hh
        ${PROJECT_ROOT}/include/nuklearpp/edit.hh
        ${PROJECT_ROOT}/include/nuklearpp/canvas.hh
    PRIVATE
        nuklearpp.cc
        font.cc
        callback_failure.cc
        edit_focus.cc
        nuklear_impl.c
        window_values.h

        allocator/generic_allocator.cc
        allocator/pmr_allocator.cc
        allocator/simple_allocator.cc
)

# version() says the project's version, as CMake has it
target_compile_definitions(nuklearpp PRIVATE NUKLEARPP_VERSION="${PROJECT_VERSION}")

# The trigger macro changes struct nk_mouse, so users must see the same setting: PUBLIC
if (NOT NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE)
    target_compile_definitions(nuklearpp PUBLIC NUKLEARPP_BUTTON_TRIGGER_ON_PRESS)
endif ()

# The font baker changes Nuklear's API (nk_font_atlas and friends), so users must see the same setting: PUBLIC
if (NUKLEARPP_FONT_BAKING_ENABLED)
    target_compile_definitions(nuklearpp PUBLIC NUKLEARPP_FONT_BAKING)
endif ()

# Varargs add functions to Nuklear's API, so users must see the same setting: PUBLIC
if (NUKLEARPP_NUKLEAR_STANDARD_VARARGS)
    target_compile_definitions(nuklearpp PUBLIC NK_INCLUDE_STANDARD_VARARGS)
endif ()

# Nuklear's implementation: no warnings (third-party code), and one section per function and object, so a
# program linked with --gc-sections (-dead_strip on Apple, /OPT:REF with MSVC) keeps only the Nuklear code it
# calls; Nuklear is a single object, linked whole otherwise
if (MSVC)
    set_source_files_properties(nuklear_impl.c PROPERTIES COMPILE_FLAGS "/W0 /Gy")
else ()
    set_source_files_properties(nuklear_impl.c PROPERTIES COMPILE_FLAGS "-w -ffunction-sections -fdata-sections")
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

# Core nuklearpp links ONLY Nuklear and utility libs, no renderer
target_link_libraries(nuklearpp
    PUBLIC
        nuklear::nuklear
        failsafe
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
# Optional toolkit Target (nuklearpp_ui: framed windows, menus, dialogs, MDI, keyboard focus)
# =============================================================================

if (NUKLEARPP_BUILD_UI)
    add_library(nuklearpp_ui ${_lib_type})
    add_library(neutrino::nuklearpp_ui ALIAS nuklearpp_ui)
    add_library(nuklearpp::ui ALIAS nuklearpp_ui)

    target_sources(nuklearpp_ui
        PUBLIC
            ${PROJECT_ROOT}/include/nuklearpp/ui/ui.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/context.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/theme.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/menu.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/popup.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/dialog.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/widgets.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/keyboard.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/window.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/tree.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/property_grid.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/file_selector.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/scrollbar.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/icon_view.hh
            ${PROJECT_ROOT}/include/nuklearpp/ui/mdi.hh
        PRIVATE
            ui/keyboard.cc
            ui/controls.cc
            ui/text.cc
            ui/keyboard_state.hh
            ui/dialog.cc
            ui/widgets.cc
            ui/context.cc
            ui/theme.cc
            ui/menu.cc
            ui/popup_layer.hh
            ui/popup_layer.cc
            ui/window_tracker.hh
            ui/window_frame.hh
            ui/window.cc
            ui/mdi.cc
            ui/tree.cc
            ui/property_grid.cc
            ui/file_selector.cc
            ui/scrollbar.cc
            ui/icon_view.cc
    )

    generate_export_header(nuklearpp_ui
        BASE_NAME NKX_UI
        EXPORT_FILE_NAME ${CMAKE_CURRENT_BINARY_DIR}/nuklearpp_ui_export.h
    )

    target_compile_features(nuklearpp_ui PUBLIC cxx_std_20)

    target_include_directories(nuklearpp_ui
        PUBLIC
            $<BUILD_INTERFACE:${PROJECT_ROOT}/include>
            $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
            $<INSTALL_INTERFACE:include>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
    )

    # The toolkit is built on nkx core only, never on a backend
    target_link_libraries(nuklearpp_ui PUBLIC nuklearpp)

    neutrino_target_warnings(nuklearpp_ui)

    if (NEUTRINO_NUKLEARPP_BUILD_SHARED)
        set_target_properties(nuklearpp_ui PROPERTIES
            CXX_VISIBILITY_PRESET hidden
            C_VISIBILITY_PRESET hidden
            VISIBILITY_INLINES_HIDDEN YES
        )
    endif ()

    set_target_properties(nuklearpp_ui PROPERTIES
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
    # lib_sdlpp via neutrino-cmake (FetchContent; FETCHCONTENT_SOURCE_DIR_SDLPP builds a local checkout instead)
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
            ${PROJECT_ROOT}/include/nuklearpp/backend/sdlpp_input.hh
        PRIVATE
            backend/sdlpp_context.cc
            backend/sdlpp_font.cc
    )
    if (TARGET nuklearpp_ui)
        # Header-only; using it requires nuklearpp_ui too
        target_sources(nuklearpp_sdlpp PUBLIC ${PROJECT_ROOT}/include/nuklearpp/backend/sdlpp_toolkit.hh)
    endif ()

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

    # The built-in default font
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

