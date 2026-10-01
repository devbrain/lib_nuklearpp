#pragma once

/**
 * @file compiler.hh
 * @brief Compiler detection and feature macros for nuklearpp
 */

#if !defined(__EMSCRIPTEN__)
    #if defined(__clang__)
        #define NUKLEARPP_COMPILER_CLANG
    #elif defined(__GNUC__) || defined(__GNUG__)
        #define NUKLEARPP_COMPILER_GCC
    #elif defined(_MSC_VER)
        #define NUKLEARPP_COMPILER_MSVC
    #endif
#else
    #define NUKLEARPP_COMPILER_WASM
#endif
