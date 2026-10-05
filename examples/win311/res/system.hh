#pragma once

/**
 * @file system.hh
 * @brief The system settings the look depends on: the 21 system colors and WIN.INI's metrics, resolved the way
 * USER does
 *
 * Colors come from WIN.INI [colors] ("ActiveTitle=0 0 128"); a color it doesn't name comes from the display
 * driver's configuration resource (OEMBIN #1, its 19 default colors), and the last two (inactive title text,
 * button highlight) from USER's own defaults.
 */

#include "res/installation.hh"

#include <nuklearpp/detail/expected.hh>

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace win311::res {
    /// Windows' COLOR_* indices
    enum class sys_color : std::uint8_t {
        scrollbar, background, active_caption, inactive_caption, menu, window, window_frame, menu_text,
        window_text, caption_text, active_border, inactive_border, app_workspace, highlight, highlight_text,
        btn_face, btn_shadow, gray_text, btn_text, inactive_caption_text, btn_highlight,
    };

    inline constexpr std::size_t sys_color_count = 21;

    struct rgb {
        std::uint8_t r{0};
        std::uint8_t g{0};
        std::uint8_t b{0};

        friend bool operator==(const rgb&, const rgb&) = default;
    };

    struct system_settings {
        std::array<rgb, sys_color_count> colors{};
        int border_width{3};              ///< WIN.INI [windows] BorderWidth: the sizing frame's inner width
        int icon_spacing{75};             ///< [desktop] IconSpacing: horizontal grid of icons
        int icon_vertical_spacing{72};    ///< [desktop] IconVerticalSpacing
        bool icon_title_wrap{true};       ///< [desktop] IconTitleWrap
        std::string icon_title_face{"MS Sans Serif"}; ///< [desktop] IconTitleFaceName
        int icon_title_size{8};           ///< [desktop] IconTitleSize, in points
        int double_click_ms{452};         ///< [windows] DoubleClickSpeed
        std::optional<std::array<std::uint8_t, 8>> desktop_pattern; ///< [desktop] Pattern: 8 rows of bits, or none

        [[nodiscard]] const rgb& color(sys_color c) const noexcept { return colors[static_cast<std::size_t>(c)]; }

        /// Replaces colors from `[colors]`-style entries ("ActiveTitle", "160 160 164")
        void apply_colors(const ini_file::section& section);
    };

    /// WIN.INI's key for a color ("ActiveTitle", "ButtonHilight", ...)
    [[nodiscard]] const char* color_key(sys_color c) noexcept;

    [[nodiscard]] nkx::expected<system_settings, std::string> load_system_settings(const installation& inst);
}
