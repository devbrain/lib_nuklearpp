#pragma once

/**
 * @file common.hh
 * @brief Helpers several parts of the overview use
 */

#include <nuklearpp/nuklearpp.hh>

#include <cmath>
#include <cstddef>
#include <string>

namespace gallery::overview {
    /// `value` in decimal, padded with zeros to `width` digits
    [[nodiscard]] inline std::string zero_padded(int value, std::size_t width) {
        std::string text = std::to_string(value);
        if (text.size() < width) {
            text.insert(0, width - text.size(), '0');
        }
        return text;
    }

    /// overview.c's six "#FFxx" buttons, filling groups
    inline void six_buttons(nkx::context_ref ctx) {
        for (const char* name : {"#FFAA", "#FFBB", "#FFCC", "#FFDD", "#FFEE", "#FFFF"}) {
            (void)nkx::button(ctx, name);
        }
    }

    // overview.c's chart data: 32 points of a sine or cosine over a full turn
    constexpr float chart_step = 2.0f * 3.141592654f / 32.0f;

    [[nodiscard]] inline float sine_at(std::size_t i) { return std::sin(static_cast<float>(i) * chart_step); }
    [[nodiscard]] inline float cosine_at(std::size_t i) { return std::cos(static_cast<float>(i) * chart_step); }
    [[nodiscard]] inline float abs_sine_at(std::size_t i) { return std::abs(sine_at(i)); }
    [[nodiscard]] inline float abs_cosine_at(std::size_t i) { return std::abs(cosine_at(i)); }
}
