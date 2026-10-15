#pragma once

/**
 * @file expected.hh
 * @brief nkx::expected: unified expected type abstraction via failsafe::expected.
 *
 * Functions that can fail return `nkx::expected<T, nkx::error_type>`: either the value or a human-readable error
 * message. The aliases in this header resolve to `failsafe::expected` / `failsafe::unexpected`.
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

#include <failsafe/expected.hh>

namespace nkx {
    /// Either a value of type T or an error of type E.
    template<typename T, typename E = failsafe::error_type>
    using expected = failsafe::expected<T, E>;

    /// The error wrapper that converts to an nkx::expected holding an error.
    template<typename E>
    using unexpected = failsafe::unexpected<E>;

    using failsafe::unexpect_t;
    using failsafe::unexpect;
    using failsafe::bad_expected_access;

    using failsafe::make_unexpected;
    using failsafe::make_unexpectedf;

    using failsafe::using_std_expected;
    using failsafe::expected_implementation;

    /// The error type of nuklearpp's fallible functions: a human-readable message.
    using error_type = failsafe::error_type;
} // namespace nkx
