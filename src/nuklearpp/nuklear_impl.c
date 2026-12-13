/**
 * @file nuklear_impl.c
 * @brief Translation unit compiling Nuklear core implementation (independent of SDL3), and the library's reach into
 * its internal window tables (window_values.h)
 */

#include <nuklearpp/nuklear.hh>

#define NK_IMPLEMENTATION
#include <nuklear.h>

#include "window_values.h"

nk_uint* nkx_find_window_value(const struct nk_window* win, nk_hash name) {
    return nk_find_value(win, name);
}

nk_uint* nkx_add_window_value(struct nk_context* ctx, struct nk_window* win, nk_hash name, nk_uint value) {
    return nk_add_value(ctx, win, name, value);
}
