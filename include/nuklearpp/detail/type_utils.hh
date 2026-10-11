#pragma once

/**
 * @file type_utils.hh
 * @brief Internal type conversion helpers.
 */

#include <nuklearpp/detail/expected.hh>
#include <limits>
#include <type_traits>
#include <utility>
#include <string>

namespace nkx::detail {
    /// Converts `from` to To with static_cast, or passes it through unchanged when it already is a To (so neither
    /// -Wconversion nor -Wuseless-cast fires in generic code).
    template<typename To, typename From>
    [[nodiscard]] constexpr To cast_to(From&& from) noexcept {
        if constexpr (std::is_same_v<std::remove_cvref_t<From>, To>) {
            return std::forward<From>(from); // Same type: NO cast expression -> NO -Wuseless-cast
        } else {
            return static_cast<To>(from);   // Different type: explicit cast -> NO -Wconversion
        }
    }

} // namespace nkx::detail
