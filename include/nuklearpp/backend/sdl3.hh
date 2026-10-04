#pragma once

/**
 * @file sdl3.hh
 * @brief Nuklear SDL3 renderer backend C declarations and integration
 */

#include <nuklearpp/nuklear.hh>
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
#include <nuklear_sdl3_renderer.h>

#if defined(NUKLEARPP_COMPILER_MSVC)
#pragma warning( pop )
#elif defined(NUKLEARPP_COMPILER_GCC)
# pragma GCC diagnostic pop
#elif defined(NUKLEARPP_COMPILER_CLANG)
# pragma clang diagnostic pop
#endif

#include <nuklearpp/backend/sdl3_texture.hh>
#include <nuklearpp/backend/sdl3_cursor.hh>
