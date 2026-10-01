#pragma once

/**
 * @file nuklear.hh
 * @brief Clean C++ wrapper inclusion for Nuklear C header and SDL3 renderer backend
 */

#include <nuklearpp/detail/compiler.hh>

#if defined(NUKLEARPP_COMPILER_MSVC)
#pragma warning( push )
#pragma warning( disable : 4820 4255 4668 5045)
#elif defined(NUKLEARPP_COMPILER_GCC)
# pragma GCC diagnostic push
# pragma GCC diagnostic ignored "-Wold-style-cast"
# pragma GCC diagnostic ignored "-Wuseless-cast"
# pragma GCC diagnostic ignored "-Wunused-parameter"
# pragma GCC diagnostic ignored "-Wunused-function"
# pragma GCC diagnostic ignored "-Wsign-conversion"
# pragma GCC diagnostic ignored "-Wconversion"
# pragma GCC diagnostic ignored "-Wpedantic"
# pragma GCC diagnostic ignored "-Wshadow"
#elif defined(NUKLEARPP_COMPILER_CLANG)
# pragma clang diagnostic push
# pragma clang diagnostic ignored "-Wold-style-cast"
# pragma clang diagnostic ignored "-Wunused-parameter"
# pragma clang diagnostic ignored "-Wunused-function"
# pragma clang diagnostic ignored "-Wsign-conversion"
# pragma clang diagnostic ignored "-Wconversion"
# pragma clang diagnostic ignored "-Wpedantic"
# pragma clang diagnostic ignored "-Wshadow"
#endif

#include <SDL3/SDL.h>

#ifndef NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_FIXED_TYPES
#endif
#ifndef NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_IO
#endif
#ifndef NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_STANDARD_VARARGS
#endif
#ifndef NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#endif
#ifndef NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_FONT_BAKING
#endif
#ifndef NK_INCLUDE_DEFAULT_FONT
#define NK_INCLUDE_DEFAULT_FONT
#endif
#ifndef NK_INCLUDE_COMMAND_USERDATA
#define NK_INCLUDE_COMMAND_USERDATA
#endif
#ifndef NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#endif

#include <nuklear.h>
#include <nuklear_sdl3_renderer.h>

#if defined(NUKLEARPP_COMPILER_MSVC)
#pragma warning( pop )
#elif defined(NUKLEARPP_COMPILER_GCC)
# pragma GCC diagnostic pop
#elif defined(NUKLEARPP_COMPILER_CLANG)
# pragma clang diagnostic pop
#endif
