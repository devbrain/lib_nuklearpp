//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file macros.hh
 * @brief The machinery of the scope macros (nkx_row, nkx_group, nkx_tree, ...)
 *
 * Each macro declares a scope object in an `if` and tests it, so the object's name appears twice in one expansion.
 * The name is made once, in the outer macro, from __COUNTER__ (unique for every expansion, so any number of scope
 * macros can share a source line and nest), and the inner macro receives it already expanded. Compilers without
 * __COUNTER__ fall back to __LINE__ (then two of the same macro on one line can't nest).
 */

#define NKX_CONCAT_IMPL(a, b) a##b
#define NKX_CONCAT(a, b) NKX_CONCAT_IMPL(a, b)

#ifdef __COUNTER__
#define NKX_UNIQUE_ID __COUNTER__
#else
#define NKX_UNIQUE_ID __LINE__
#endif

/// `if (Type name(args); false) {} else`: the body always runs; the scope ends after it
#define NKX_SCOPE_ALWAYS(Type, prefix, ...) \
    NKX_SCOPE_ALWAYS_IMPL(Type, NKX_CONCAT(prefix, NKX_UNIQUE_ID), __VA_ARGS__)
#define NKX_SCOPE_ALWAYS_IMPL(Type, name, ...) \
    if (Type name(__VA_ARGS__); false) {} else

/// `if (Type name(args); !name) {} else`: the body runs only if the scope opened; an `else` after it doesn't compile
#define NKX_SCOPE_IF_OPEN(Type, prefix, ...) \
    NKX_SCOPE_IF_OPEN_IMPL(Type, NKX_CONCAT(prefix, NKX_UNIQUE_ID), __VA_ARGS__)
#define NKX_SCOPE_IF_OPEN_IMPL(Type, name, ...) \
    if (Type name(__VA_ARGS__); !name) {} else
