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
// implementation compilation unit (backend/nuklear_sdl3_backend.c).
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
 * @def NK_INCLUDE_STANDARD_IO
 * @brief Includes `<stdio.h>` to provide file-loading and formatted I/O functions.
 *
 * Enables font file loading and string formatting helper utilities.
 */
#ifndef NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_IO
#endif

/**
 * @def NK_INCLUDE_STANDARD_VARARGS
 * @brief Includes `<stdarg.h>` to provide variadic argument text formatting functions.
 *
 * Enables printf-style formatting widgets such as `nk_labelf` and `nk_valuef`.
 */
#ifndef NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_STANDARD_VARARGS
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
 * @def NK_INCLUDE_FONT_BAKING
 * @brief Includes `stb_truetype` and `stb_rect_pack` for font baking and atlas generation.
 *
 * Allows loading and rasterizing TrueType (.ttf) fonts directly into a texture atlas
 * for rendering text with hardware backends.
 */
#ifndef NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_FONT_BAKING
#endif

/**
 * @def NK_INCLUDE_DEFAULT_FONT
 * @brief Embeds the ProggyClean bitmap font as a fallback font.
 *
 * Allows Nuklear to render readable text out of the box without requiring external
 * TTF font files to be loaded or bundled with the application.
 */
#ifndef NK_INCLUDE_DEFAULT_FONT
#define NK_INCLUDE_DEFAULT_FONT
#endif

/**
 * @def NK_INCLUDE_COMMAND_USERDATA
 * @brief Adds a user-data handle/pointer to each draw command.
 *
 * Mandatory requirement for the SDL3 renderer backend (`nuklear_sdl3_renderer.h`),
 * allowing custom texture handles and user data to accompany drawing commands.
 */
#ifndef NK_INCLUDE_COMMAND_USERDATA
#define NK_INCLUDE_COMMAND_USERDATA
#endif

/**
 * @def NK_INCLUDE_VERTEX_BUFFER_OUTPUT
 * @brief Enables vertex/index buffer output conversion via `nk_convert`.
 *
 * Mandatory requirement for hardware-accelerated backends (such as SDL3 SDL_Renderer,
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

#include <nuklear.h>

#if defined(NUKLEARPP_COMPILER_MSVC)
#pragma warning( pop )
#elif defined(NUKLEARPP_COMPILER_GCC)
# pragma GCC diagnostic pop
#elif defined(NUKLEARPP_COMPILER_CLANG)
# pragma clang diagnostic pop
#endif
