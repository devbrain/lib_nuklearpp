//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file macros.hh
 * @brief The machinery of the scope macros (nk_row, nk_group, nk_tree, ...)
 *
 * Each macro declares a scope object in an `if` and tests it, so the object's name appears twice in one expansion.
 * The name is made once, in the outer macro, from __COUNTER__ (unique for every expansion, so any number of scope
 * macros can share a source line and nest), and the inner macro receives it already expanded. Compilers without
 * __COUNTER__ fall back to __LINE__ (then two of the same macro on one line can't nest).
 */

#define NUKLEARPP_CONCAT_IMPL(a, b) a##b
#define NUKLEARPP_CONCAT(a, b) NUKLEARPP_CONCAT_IMPL(a, b)

#ifdef __COUNTER__
#define NUKLEARPP_UNIQUE_ID __COUNTER__
#else
#define NUKLEARPP_UNIQUE_ID __LINE__
#endif

/// `if (Type name(args); false) {} else`: the body always runs; the scope ends after it
#define NUKLEARPP_SCOPE_ALWAYS(Type, prefix, ...) \
    NUKLEARPP_SCOPE_ALWAYS_IMPL(Type, NUKLEARPP_CONCAT(prefix, NUKLEARPP_UNIQUE_ID), __VA_ARGS__)
#define NUKLEARPP_SCOPE_ALWAYS_IMPL(Type, name, ...) \
    if (Type name(__VA_ARGS__); false) {} else

/// `if (Type name(args); !name) {} else`: the body runs only if the scope opened; an `else` after it doesn't compile
#define NUKLEARPP_SCOPE_IF_OPEN(Type, prefix, ...) \
    NUKLEARPP_SCOPE_IF_OPEN_IMPL(Type, NUKLEARPP_CONCAT(prefix, NUKLEARPP_UNIQUE_ID), __VA_ARGS__)
#define NUKLEARPP_SCOPE_IF_OPEN_IMPL(Type, name, ...) \
    if (Type name(__VA_ARGS__); !name) {} else
