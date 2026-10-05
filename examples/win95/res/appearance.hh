#pragma once

/**
 * @file appearance.hh
 * @brief How the installation looks: the screen, the colors (Control Panel\\Colors, else the appearance scheme,
 * else Windows' defaults), the window metrics and fonts, and where the taskbar is
 */

#include "res/installation.hh"

#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace win95::res {
    /// Windows' system colors, in COLOR_* order
    enum class sys_color : std::uint8_t {
        scrollbar, background, active_caption, inactive_caption, menu, window, window_frame, menu_text,
        window_text, caption_text, active_border, inactive_border, app_workspace, highlight, highlight_text,
        button_face, button_shadow, gray_text, button_text, inactive_caption_text, button_highlight,
        dark_shadow_3d, light_3d, info_text, info_background,
        count_
    };

    struct rgb {
        std::uint8_t r{0};
        std::uint8_t g{0};
        std::uint8_t b{0};

        friend constexpr bool operator==(const rgb&, const rgb&) = default;
    };

    using color_table = std::array<rgb, static_cast<std::size_t>(sys_color::count_)>;

    /// Windows 95's colors before any scheme ("Windows Standard")
    [[nodiscard]] color_table default_colors();

    /// A font as the registry describes it (a LOGFONT)
    struct logfont {
        std::string face;
        int height{0};     ///< negative: the characters' height; positive: the cell's (pixels)
        int weight{400};   ///< 700: bold
        bool italic{false};
        int charset{0};    ///< 204: Cyrillic
    };

    enum class screen_edge : std::uint8_t { left, top, right, bottom };

    struct appearance {
        int screen_width{640};
        int screen_height{480};
        int dpi{96};

        std::string scheme;    ///< Control Panel\\Appearance's current scheme ("Стандартная Windows")
        color_table colors{};

        // Window metrics, in pixels
        int border_width{1};
        int caption_height{18};
        int small_caption_height{15};
        int menu_height{18};
        int scroll_width{16};
        int icon_spacing{75};          ///< the desktop's grid
        int icon_vertical_spacing{75};

        logfont caption_font;
        logfont small_caption_font;
        logfont menu_font;
        logfont status_font;
        logfont message_font;
        logfont icon_font;

        // The taskbar: its edge and its rectangle (it reaches past the screen by its border)
        screen_edge taskbar_edge{screen_edge::bottom};
        int taskbar_x{-2};
        int taskbar_y{452};
        int taskbar_w{644};
        int taskbar_h{30};

        [[nodiscard]] rgb color(sys_color c) const noexcept { return colors[static_cast<std::size_t>(c)]; }
    };

    /// The installation's appearance
    [[nodiscard]] appearance read_appearance(const installation& inst);

    /// A LOGFONT's bytes: the 16-bit form (50 bytes, WindowMetrics and schemes) or the 32-bit one (60)
    [[nodiscard]] logfont parse_logfont(std::span<const std::uint8_t> data, code_page cp);
}
