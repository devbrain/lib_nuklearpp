/**
 * @file nuklear_sdl3_backend.c
 * @brief Translation unit compiling Nuklear SDL3 renderer backend
 */

#include <SDL3/SDL.h>

#ifndef NK_ASSERT
#define NK_ASSERT(condition) SDL_assert(condition)
#endif
#ifndef NK_MEMSET
#define NK_MEMSET(dst, c, len) SDL_memset(dst, c, len)
#endif
#ifndef NK_MEMCPY
#define NK_MEMCPY(dst, src, len) SDL_memcpy(dst, src, len)
#endif

#include <nuklearpp/nuklear.hh>

#define NK_SDL3_RENDERER_IMPLEMENTATION
#include <nuklear_sdl3_renderer.h>
