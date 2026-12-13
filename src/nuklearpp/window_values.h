#pragma once

/**
 * @file window_values.h
 * @brief Nuklear's per-window value tables (where it keeps a group's scroll offset), for the library's own code.
 *
 * Nuklear's table functions are internal to its implementation (NK_LIB: static in its single-file build), so
 * nuklear_impl.c, the one translation unit that sees them, defines these to reach them. Not installed.
 */

#include <nuklearpp/nuklear.hh>

#ifdef __cplusplus
extern "C" {
#endif

/// Nuklear's nk_find_value: the value `name` keeps in `win`'s tables, or null.
nk_uint* nkx_find_window_value(const struct nk_window* win, nk_hash name);

/// Nuklear's nk_add_value: a new value `name` in `win`'s tables, or null when the context's pool is full.
nk_uint* nkx_add_window_value(struct nk_context* ctx, struct nk_window* win, nk_hash name, nk_uint value);

#ifdef __cplusplus
}
#endif
