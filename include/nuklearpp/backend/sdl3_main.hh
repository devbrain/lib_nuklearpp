#pragma once

/**
 * @file sdl3_main.hh
 * @brief SDL3_main include wrapper with warning suppression for nuklearpp
 */

#include <nuklearpp/detail/compiler.hh>

#if defined(NUKLEARPP_COMPILER_MSVC)
#pragma warning( push )
#pragma warning( disable : 4820)
#elif defined(NUKLEARPP_COMPILER_GCC)
# pragma GCC diagnostic push
# pragma GCC diagnostic ignored "-Wold-style-cast"
# pragma GCC diagnostic ignored "-Wuseless-cast"
#elif defined(NUKLEARPP_COMPILER_CLANG)
# pragma clang diagnostic push
# pragma clang diagnostic ignored "-Wold-style-cast"
# pragma clang diagnostic ignored "-Wundef"
#elif defined(NUKLEARPP_COMPILER_WASM)
# pragma clang diagnostic push
# pragma clang diagnostic ignored "-Wold-style-cast"
# pragma clang diagnostic ignored "-Wundef"
#endif

#include <SDL3/SDL_main.h>

#if defined(NUKLEARPP_COMPILER_MSVC)
#pragma warning( pop )
#elif defined(NUKLEARPP_COMPILER_GCC)
# pragma GCC diagnostic pop
#elif defined(NUKLEARPP_COMPILER_CLANG)
# pragma clang diagnostic pop
#elif defined(NUKLEARPP_COMPILER_WASM)
# pragma clang diagnostic pop
#endif
