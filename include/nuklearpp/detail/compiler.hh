#pragma once

/**
 * @file compiler.hh
 * @brief Compiler detection macros used by the nuklearpp headers.
 *
 * Exactly one of NUKLEARPP_COMPILER_CLANG, NUKLEARPP_COMPILER_GCC, NUKLEARPP_COMPILER_MSVC and
 * NUKLEARPP_COMPILER_WASM is defined (none for an unrecognized compiler). The headers use them to pick the right
 * pragmas when they silence warnings in third-party code (Nuklear, tl::expected). Emscripten builds always get
 * NUKLEARPP_COMPILER_WASM, even though the compiler is Clang.
 */

#if !defined(__EMSCRIPTEN__)
    #if defined(__clang__)
        /// Defined when the compiler is Clang (outside Emscripten).
        #define NUKLEARPP_COMPILER_CLANG
    #elif defined(__GNUC__) || defined(__GNUG__)
        /// Defined when the compiler is GCC (outside Emscripten).
        #define NUKLEARPP_COMPILER_GCC
    #elif defined(_MSC_VER)
        /// Defined when the compiler is Microsoft Visual C++.
        #define NUKLEARPP_COMPILER_MSVC
    #endif
#else
    /// Defined when building with Emscripten (WebAssembly), whatever the underlying compiler.
    #define NUKLEARPP_COMPILER_WASM
#endif
