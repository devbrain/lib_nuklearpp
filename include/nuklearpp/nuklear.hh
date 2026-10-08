#pragma once

/**
 * @file nuklear.hh
 * @brief Clean C++ wrapper inclusion for Nuklear C header (backend-agnostic)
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

/**
 * @def NUKLEARPP_FONT_BAKING
 * @brief Nuklear's own font baker: NK_INCLUDE_FONT_BAKING (stb_truetype, stb_rect_pack, nk_font_atlas),
 *        NK_INCLUDE_DEFAULT_FONT (the embedded ProggyClean) and NK_INCLUDE_STANDARD_IO (loading TTF files).
 *
 * Off by default: about 85 KB of code that nuklearpp doesn't need, since fonts are plain nk_user_font from the
 * backend (the sdlpp backend draws onyx_font's fonts). The CMake option `NUKLEARPP_NUKLEAR_FONT_BAKING` turns it
 * on, and so does choosing the sdlpp backend's `proggy` default font; it defines `NUKLEARPP_FONT_BAKING` for
 * nuklearpp and everything that uses it, since every translation unit must see the same Nuklear API.
 *
 * Also left out: NK_INCLUDE_STANDARD_VARARGS (nk_labelf, nk_tooltipf, nk_value_*: nuklearpp formats text itself).
 * Code calling those raw C functions turns on the CMake option `NUKLEARPP_NUKLEAR_STANDARD_VARARGS`, which defines
 * the macro for nuklearpp and everything that uses it.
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
 * @brief Adds a user-data handle/pointer to each draw command.
 *
 * Lets a renderer backend carry its own data (nk_context::userdata) with every draw command.
 * The sdlpp backend leaves it null; it is kept so other backends can rely on it.
 */
#ifndef NK_INCLUDE_COMMAND_USERDATA
#define NK_INCLUDE_COMMAND_USERDATA
#endif

/**
 * @def NK_INCLUDE_VERTEX_BUFFER_OUTPUT
 * @brief Enables vertex/index buffer output conversion via `nk_convert`.
 *
 * Mandatory requirement for hardware-accelerated backends (such as SDL_Renderer,
 * OpenGL, Vulkan, and DirectX), converting 2D drawing queues into indexed vertex arrays
 * suitable for `SDL_RenderGeometryRaw`.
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
 * @brief Nuklear's functions are nuklearpp's: exported from it as a shared library (nuklear_impl.c compiles them in
 *        it, with hidden visibility), imported by its users. The wrapper's inline functions call them directly.
 *
 * A configuration macro, not a change to Nuklear: Nuklear writes `NK_API` on its declarations and definitions alike.
 * In a static build the export macro is empty and this is Nuklear's own `extern`.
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
