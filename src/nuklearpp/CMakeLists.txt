# =============================================================================
# nuklearpp Library Target
# =============================================================================

include(GenerateExportHeader)

# =============================================================================
# Dependencies via neutrino-cmake
# =============================================================================

# SDL3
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

# failsafe - Error handling library
include(${NEUTRINO_CMAKE_DIR}/deps/failsafe.cmake)
neutrino_fetch_failsafe()

# expected - std::expected backport
include(${NEUTRINO_CMAKE_DIR}/deps/expected.cmake)
neutrino_fetch_expected()

# Nuklear dependency (local workspace or FetchContent)
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../../Nuklear/nuklear.h")
    set(NUKLEAR_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../Nuklear")
else ()
    include(FetchContent)
    FetchContent_Declare(
        nuklear
        GIT_REPOSITORY https://github.com/Immediate-Mode-UI/Nuklear.git
        GIT_TAG master
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(nuklear)
    set(NUKLEAR_DIR "${nuklear_SOURCE_DIR}")
endif ()

# =============================================================================
# Library Target
# =============================================================================

neutrino_library_type(nuklearpp _lib_type)
add_library(nuklearpp ${_lib_type})

# Create neutrino:: and nuklearpp:: aliases
add_library(neutrino::nuklearpp ALIAS nuklearpp)
add_library(nuklearpp::nuklearpp ALIAS nuklearpp)

target_sources(nuklearpp PRIVATE
    nuklearpp.cc
    backend/nuklear_sdl3_backend.c
)

# Suppress warnings on third-party Nuklear C implementation
if (MSVC)
    set_source_files_properties(backend/nuklear_sdl3_backend.c PROPERTIES COMPILE_FLAGS "/W0")
else ()
    set_source_files_properties(backend/nuklear_sdl3_backend.c PROPERTIES COMPILE_FLAGS "-w")
endif ()

target_compile_features(nuklearpp PUBLIC cxx_std_20)

# MSVC conformant preprocessor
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
        $<BUILD_INTERFACE:${NUKLEAR_DIR}>
        $<BUILD_INTERFACE:${NUKLEAR_DIR}/demo/sdl3_renderer>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${NUKLEAR_DIR}
        ${NUKLEAR_DIR}/demo/sdl3_renderer
)

target_link_libraries(nuklearpp
    PUBLIC
        SDL3::SDL3
        failsafe
        tl::expected
)

# Apply standard warning flags to our code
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
