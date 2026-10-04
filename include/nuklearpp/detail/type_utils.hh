#pragma once

/**
 * @file type_utils.hh
 * @brief Type conversion utilities for nuklearpp
 */

#include <nuklearpp/detail/expected.hh>
#include <limits>
#include <type_traits>
#include <utility>
#include <string>

namespace nkx::detail {
    /**
     * @brief Safely convert between numeric types with bounds checking
     */
    template<typename To, typename From>
    [[nodiscard]] constexpr expected<To, std::string> safe_numeric_cast(From value) {
        if constexpr (std::is_signed_v<From> && !std::is_signed_v<To>) {
            if (value < 0) {
                return make_unexpectedf("Cannot convert negative value to unsigned type");
            }
        }

        if constexpr (std::is_integral_v<From> && std::is_integral_v<To>) {
            if constexpr (sizeof(From) > sizeof(To) ||
                         (sizeof(From) == sizeof(To) && std::is_signed_v<To> && !std::is_signed_v<From>)) {
                if (value > static_cast<From>(std::numeric_limits<To>::max())) {
                    return make_unexpectedf("Value", std::to_string(value), "too large for target type");
                }
            }
        }

        return static_cast<To>(value);
    }

    [[nodiscard]] inline expected<int, std::string> size_to_int(size_t value) {
        return safe_numeric_cast<int>(value);
    }

    [[nodiscard]] inline expected<size_t, std::string> int_to_size(int value) {
        if (value < 0) {
            return make_unexpectedf("Cannot convert negative value", std::to_string(value), "to size_t");
        }
        return static_cast<size_t>(value);
    }

     template<typename To, typename From>
    [[nodiscard]] constexpr To cast_to(From&& from) noexcept {
        if constexpr (std::is_same_v<std::remove_cvref_t<From>, To>) {
            return std::forward<From>(from); // Same type: NO cast expression -> NO -Wuseless-cast
        } else {
            return static_cast<To>(from);   // Different type: explicit cast -> NO -Wconversion
        }
    }

} // namespace nkx::detail
