//
// Created by igor on 04/10/2026.
//

#pragma once

/**
 * @file macros.hh
 * @brief The machinery behind the scope macros (nkx_row, nkx_group, nkx_tree, ...).
 *
 * Each scope macro declares a scope object in an `if` statement and tests it, so the object's name appears twice in
 * one expansion. The name is made once, in the outer macro, from __COUNTER__ (unique for every expansion, so any
 * number of scope macros can share a source line and nest), and the inner `_IMPL` macro receives it already
 * expanded. Compilers without __COUNTER__ fall back to __LINE__; then two scope macros with the same prefix on one
 * line can't nest.
 *
 * A library scope macro is a thin layer over NKX_SCOPE_ALWAYS or NKX_SCOPE_IF_OPEN:
 * @code
 * #define nkx_group(...) NKX_SCOPE_IF_OPEN(::nkx::group, nkx_group_, __VA_ARGS__)
 *
 * nkx_group(ctx, "Options") {
 *     ...   // runs only when the group is visible; the group ends after the braces
 * }
 * @endcode
 */

/// Pastes `a` and `b` together without expanding them first; use NKX_CONCAT.
#define NKX_CONCAT_IMPL(a, b) a##b
/// Pastes `a` and `b` together after macro-expanding both (so `NKX_CONCAT(x_, __LINE__)` gives `x_42`).
#define NKX_CONCAT(a, b) NKX_CONCAT_IMPL(a, b)

#ifdef __COUNTER__
/// A number unique to each expansion (__COUNTER__), used to name the hidden scope objects.
#define NKX_UNIQUE_ID __COUNTER__
#else
/// A number used to name the hidden scope objects: __LINE__ on compilers without __COUNTER__.
#define NKX_UNIQUE_ID __LINE__
#endif

/**
 * @brief Opens a scope object of type Type for the statement that follows; the statement always runs.
 *
 * Expands to `if (Type name(args); false) {} else`, where `name` is `prefix` followed by a unique number. The scope
 * object lives until the end of the statement (usually a braced block) and is destroyed after it.
 *
 * @param Type   The scope class.
 * @param prefix An identifier prefix for the hidden object's name.
 * @param ...    The constructor arguments.
 */
#define NKX_SCOPE_ALWAYS(Type, prefix, ...) \
    NKX_SCOPE_ALWAYS_IMPL(Type, NKX_CONCAT(prefix, NKX_UNIQUE_ID), __VA_ARGS__)
/// Implementation of NKX_SCOPE_ALWAYS, receiving the already-made object name.
#define NKX_SCOPE_ALWAYS_IMPL(Type, name, ...) \
    if (Type name(__VA_ARGS__); false) {} else

/**
 * @brief Opens a scope object of type Type; the statement that follows runs only if the object tests true.
 *
 * Expands to `if (Type name(args); !name) {} else`, where `name` is `prefix` followed by a unique number. The scope
 * object lives until the end of the statement and is destroyed after it, whether or not the statement ran. Because
 * the expansion already ends in `else`, writing an `else` branch after the statement doesn't compile.
 *
 * @param Type   The scope class; it must be testable as a bool.
 * @param prefix An identifier prefix for the hidden object's name.
 * @param ...    The constructor arguments.
 */
#define NKX_SCOPE_IF_OPEN(Type, prefix, ...) \
    NKX_SCOPE_IF_OPEN_IMPL(Type, NKX_CONCAT(prefix, NKX_UNIQUE_ID), __VA_ARGS__)
/// Implementation of NKX_SCOPE_IF_OPEN, receiving the already-made object name.
#define NKX_SCOPE_IF_OPEN_IMPL(Type, name, ...) \
    if (Type name(__VA_ARGS__); !name) {} else
