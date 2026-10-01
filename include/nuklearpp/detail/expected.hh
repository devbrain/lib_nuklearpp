#pragma once

/**
 * @file expected.hh
 * @brief Unified interface for std::expected / tl::expected in nuklearpp
 */

#include <nuklearpp/detail/compiler.hh>
#include <version>
#include <string>
#include <type_traits>
#include <failsafe/detail/string_utils.hh>

#if defined(__cpp_lib_expected) && __cpp_lib_expected >= 202211L
    #include <expected>
    namespace nuklearpp {
        template<typename T, typename E>
        using expected = std::expected<T, E>;

        template<typename E>
        using unexpected = std::unexpected<E>;

        template<typename E>
        constexpr auto make_unexpected(E&& e) {
            return std::unexpected(std::forward<E>(e));
        }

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

    namespace nuklearpp {
        template<typename T, typename E>
        using expected = tl::expected<T, E>;

        template<typename E>
        using unexpected = tl::unexpected<E>;

        template<typename E>
        constexpr auto make_unexpected(E&& e) {
            return tl::unexpected<std::decay_t<E>>(std::forward<E>(e));
        }

        inline constexpr bool using_std_expected = false;
    }
#endif

namespace nuklearpp {
    using error_type = std::string;
    using result = expected<void, error_type>;

    template<typename... Args>
    constexpr auto make_unexpectedf(Args&&... args) {
        return make_unexpected(
            failsafe::detail::build_message(std::forward<Args>(args)...));
    }

    inline constexpr const char* expected_implementation() noexcept {
        return using_std_expected ? "std::expected" : "tl::expected";
    }
} // namespace nuklearpp
