#pragma once

/**
 * @file expected.hh
 * @brief nkx::expected: std::expected when the standard library has it, tl::expected otherwise.
 *
 * Functions that can fail return `nkx::expected<T, nkx::error_type>`: either the value or a human-readable error
 * message. The aliases in this header resolve to `std::expected` / `std::unexpected` when the library provides
 * them (`__cpp_lib_expected >= 202211L`) and to `tl::expected` / `tl::unexpected` otherwise; nkx::using_std_expected
 * tells which one was picked. Write code against the `nkx::` names and it works with both.
 *
 * @code
 * nkx::expected<int, nkx::error_type> parse_size(std::string_view s) {
 *     if (s.empty()) {
 *         return nkx::make_unexpectedf("empty size string");
 *     }
 *     ...
 * }
 * @endcode
 */

#include <nuklearpp/detail/compiler.hh>
#include <version>
#include <string>
#include <type_traits>
#include <failsafe/detail/string_utils.hh>

#if defined(__cpp_lib_expected) && __cpp_lib_expected >= 202211L
    #include <expected>
    namespace nkx {
        /// Either a value of type T or an error of type E (here std::expected).
        template<typename T, typename E>
        using expected = std::expected<T, E>;

        /// The error wrapper that converts to an nkx::expected holding an error (here std::unexpected).
        template<typename E>
        using unexpected = std::unexpected<E>;

        /**
         * @brief Wraps `e` as an error, ready to be returned from a function returning nkx::expected.
         * @param e The error value; forwarded into the result.
         * @return An nkx::unexpected holding `e`.
         */
        template<typename E>
        constexpr auto make_unexpected(E&& e) {
            return std::unexpected(std::forward<E>(e));
        }

        /// True when nkx::expected is std::expected, false when it is tl::expected.
        inline constexpr bool using_std_expected = true;
    }
#else
    #if defined(NUKLEARPP_COMPILER_MSVC)
        #pragma warning( push )
    #elif defined(NUKLEARPP_COMPILER_GCC)
        #pragma GCC diagnostic push
        #pragma GCC diagnostic ignored "-Wundef"
    #elif defined(NUKLEARPP_COMPILER_CLANG)
        #pragma clang diagnostic push
    #elif defined(NUKLEARPP_COMPILER_WASM)
        #pragma clang diagnostic push
    #endif

    #include <tl/expected.hpp>

    #if defined(NUKLEARPP_COMPILER_MSVC)
        #pragma warning( pop )
    #elif defined(NUKLEARPP_COMPILER_GCC)
        #pragma GCC diagnostic pop
    #elif defined(NUKLEARPP_COMPILER_CLANG)
        #pragma clang diagnostic pop
    #elif defined(NUKLEARPP_COMPILER_WASM)
        #pragma clang diagnostic pop
    #endif

    namespace nkx {
        /// Either a value of type T or an error of type E (here tl::expected).
        template<typename T, typename E>
        using expected = tl::expected<T, E>;

        /// The error wrapper that converts to an nkx::expected holding an error (here tl::unexpected).
        template<typename E>
        using unexpected = tl::unexpected<E>;

        /**
         * @brief Wraps `e` as an error, ready to be returned from a function returning nkx::expected.
         * @param e The error value; forwarded (decayed) into the result.
         * @return An nkx::unexpected holding `e`.
         */
        template<typename E>
        constexpr auto make_unexpected(E&& e) {
            return tl::unexpected<std::decay_t<E>>(std::forward<E>(e));
        }

        /// True when nkx::expected is std::expected, false when it is tl::expected.
        inline constexpr bool using_std_expected = false;
    }
#endif

namespace nkx {
    /// The error type of nuklearpp's fallible functions: a human-readable message.
    using error_type = std::string;

    /**
     * @brief Builds an error message from `args` and wraps it as an nkx::unexpected.
     *
     * The arguments are stringified by failsafe's message builder (numbers, strings, bool, optionals, containers
     * and the like) and joined with a single space between consecutive arguments.
     *
     * @param args The pieces of the message.
     * @return An nkx::unexpected holding the message as an nkx::error_type.
     *
     * @code
     * return nkx::make_unexpectedf("cannot load font", path, "at size", size);  // "cannot load font a.ttf at size 13"
     * @endcode
     */
    template<typename... Args>
    constexpr auto make_unexpectedf(Args&&... args) {
        return make_unexpected(
            failsafe::detail::build_message(std::forward<Args>(args)...));
    }
} // namespace nkx
