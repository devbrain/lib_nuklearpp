#pragma once

/**
 * @file nuklear.hh
 * @brief Includes Nuklear's C header with nuklearpp's configuration and without its compiler warnings
 * (independent of any backend).
 *
 * Nuklear is configured by macros that must be the same in every translation unit, including the one that compiles
 * Nuklear itself (nuklear_impl.c): some of them change the layout of Nuklear's structures. Include Nuklear only
 * through this header (or the headers that include it), never `<nuklear.h>` directly.
 *
 * Always defined: NK_INCLUDE_FIXED_TYPES, NK_INCLUDE_DEFAULT_ALLOCATOR, NK_INCLUDE_COMMAND_USERDATA,
 * NK_INCLUDE_VERTEX_BUFFER_OUTPUT and NK_API. NK_BUTTON_TRIGGER_ON_RELEASE is defined unless the build turns it off.
 *
 * Optional, through CMake options that define the macros for nuklearpp and everything that links to it:
 * - `NUKLEARPP_NUKLEAR_FONT_BAKING` defines `NUKLEARPP_FONT_BAKING`, which turns on Nuklear's own font baker:
 *   NK_INCLUDE_FONT_BAKING (stb_truetype, stb_rect_pack, nk_font_atlas), NK_INCLUDE_DEFAULT_FONT (the embedded
 *   ProggyClean) and NK_INCLUDE_STANDARD_IO (loading TTF files). It is off by default: about 85 KB of code that
 *   nuklearpp doesn't need, since its fonts are plain nk_user_font supplied by the backend (the sdlpp backend draws
 *   onyx_font's fonts). Choosing the sdlpp backend's `proggy` default font turns it on too.
 * - `NUKLEARPP_NUKLEAR_STANDARD_VARARGS` defines NK_INCLUDE_STANDARD_VARARGS, for code that calls Nuklear's
 *   printf-style functions (nk_labelf, nk_tooltipf, nk_value_*). It is off by default: nuklearpp formats text itself.
 * - `NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE=OFF` defines `NUKLEARPP_BUTTON_TRIGGER_ON_PRESS`, which leaves
 *   NK_BUTTON_TRIGGER_ON_RELEASE undefined.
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

// =============================================================================
// Nuklear Configuration Defines
// Note: In Nuklear, configuration defines must match between the header and the
// implementation compilation unit (nuklear_impl.c).
// =============================================================================

/**
 * @def NK_INCLUDE_FIXED_TYPES
 * @brief Includes `<stdint.h>` for fixed-size integer types (int8_t, uint32_t, etc.).
 *
 * Avoids compiler-dependent integer sizing and ensures portable, well-defined
 * bit-width types across all supported platforms.
 */
#ifndef NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_FIXED_TYPES
#endif

/**
 * @def NK_INCLUDE_DEFAULT_ALLOCATOR
 * @brief Includes `<stdlib.h>` and provides default memory allocator implementations.
 *
 * Uses `malloc` and `free` by default so Nuklear can manage memory pools without
 * requiring the application to explicitly supply custom allocator callbacks.
 */
#ifndef NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#endif

/*
 * NUKLEARPP_FONT_BAKING (defined by the CMake option NUKLEARPP_NUKLEAR_FONT_BAKING, or by choosing the sdlpp
 * backend's `proggy` default font) turns on Nuklear's own font baker: NK_INCLUDE_FONT_BAKING, NK_INCLUDE_DEFAULT_FONT
 * and NK_INCLUDE_STANDARD_IO. Off by default; see the file's description.
 */
#ifdef NUKLEARPP_FONT_BAKING
#ifndef NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_FONT_BAKING
#endif
#ifndef NK_INCLUDE_DEFAULT_FONT
#define NK_INCLUDE_DEFAULT_FONT
#endif
#ifndef NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_IO
#endif
#endif

/**
 * @def NK_INCLUDE_COMMAND_USERDATA
 * @brief Adds a user-data handle to each draw command.
 *
 * Lets a renderer backend carry its own data (nk_context::userdata, copied into every draw command).
 * The sdlpp backend leaves it null; it is defined so other backends can rely on it.
 */
#ifndef NK_INCLUDE_COMMAND_USERDATA
#define NK_INCLUDE_COMMAND_USERDATA
#endif

/**
 * @def NK_INCLUDE_VERTEX_BUFFER_OUTPUT
 * @brief Enables conversion of the draw commands into vertex and index buffers with `nk_convert`.
 *
 * Required by hardware-accelerated backends (SDL_Renderer, OpenGL, Vulkan, DirectX): the sdlpp backend converts the
 * 2D drawing queue into indexed vertex arrays for `SDL_RenderGeometryRaw`.
 */
#ifndef NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#endif

/**
 * @def NK_BUTTON_TRIGGER_ON_RELEASE
 * @brief Buttons fire when the mouse button is released over them after a press that started over them,
 *        so moving off before releasing cancels the click (the usual desktop behavior).
 *
 * It also makes Nuklear record where a press started, which lets nkx::button offer press-triggered buttons
 * per call. Turn it off with the CMake option `NUKLEARPP_BUTTON_TRIGGER_ON_RELEASE=OFF`, which defines
 * `NUKLEARPP_BUTTON_TRIGGER_ON_PRESS` for nuklearpp and everything that uses it: the macro changes the layout
 * of `struct nk_mouse`, so every translation unit must agree on it.
 */
#if !defined(NUKLEARPP_BUTTON_TRIGGER_ON_PRESS) && !defined(NK_BUTTON_TRIGGER_ON_RELEASE)
#define NK_BUTTON_TRIGGER_ON_RELEASE
#endif

/**
 * @def NK_API
 * @brief Makes Nuklear's functions part of nuklearpp's interface: exported from nuklearpp as a shared library and
 *        imported by its users, so the wrapper's inline functions can call them directly.
 *
 * nuklear_impl.c compiles Nuklear into nuklearpp, whose symbols are hidden by default; this macro exports Nuklear's
 * functions explicitly. It is a configuration macro, not a change to Nuklear: Nuklear writes `NK_API` on its
 * declarations and definitions alike. In a static build the export macro is empty and this is Nuklear's own
 * `extern`.
 */
#include <nuklearpp_export.h>
#ifndef NK_API
#define NK_API extern NUKLEARPP_EXPORT
#endif

#include <nuklear.h>

#if defined(NUKLEARPP_COMPILER_MSVC)
#pragma warning( pop )
#elif defined(NUKLEARPP_COMPILER_GCC)
# pragma GCC diagnostic pop
#elif defined(NUKLEARPP_COMPILER_CLANG)
# pragma clang diagnostic pop
#endif
