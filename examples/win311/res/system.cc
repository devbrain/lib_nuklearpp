/**
 * @file system.cc
 * @brief Resolving the system colors and metrics
 */

#include "res/system.hh"

#include <cstdlib>
#include <sstream>

namespace win311::res {
    namespace {
        constexpr std::array<const char*, sys_color_count> keys{
            "Scrollbar", "Background", "ActiveTitle", "InactiveTitle", "Menu", "Window", "WindowFrame", "MenuText",
            "WindowText", "TitleText", "ActiveBorder", "InactiveBorder", "AppWorkspace", "Hilight", "HilightText",
            "ButtonFace", "ButtonShadow", "GrayText", "ButtonText", "InactiveTitleText", "ButtonHilight",
        };

        /// "R G B" -> color; nullopt if it isn't three numbers 0-255
        [[nodiscard]] std::optional<rgb> parse_rgb(const std::string& text) {
            std::istringstream in(text);
            int r = -1, g = -1, b = -1;
            if (!(in >> r >> g >> b) || r < 0 || g < 0 || b < 0 || r > 255 || g > 255 || b > 255) {
                return std::nullopt;
            }
            return rgb{static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g), static_cast<std::uint8_t>(b)};
        }

        [[nodiscard]] int int_setting(const ini_file& ini, const char* section, const char* key, int fallback) {
            if (const auto v = ini.get(section, key)) {
                char* end = nullptr;
                const long n = std::strtol(v->c_str(), &end, 10);
                if (end != v->c_str()) {
                    return static_cast<int>(n);
                }
            }
            return fallback;
        }
    }

    const char* color_key(sys_color c) noexcept { return keys[static_cast<std::size_t>(c)]; }

    void system_settings::apply_colors(const ini_file::section& section) {
        for (const auto& [key, value] : section.entries) {
            for (std::size_t i = 0; i < sys_color_count; ++i) {
                if (equal_ignoring_case(key, keys[i])) {
                    if (const auto c = parse_rgb(value)) {
                        colors[i] = *c;
                    }
                }
            }
        }
    }

    nkx::expected<system_settings, std::string> load_system_settings(const installation& inst) {
        system_settings s;
        // USER's defaults for the two colors drivers don't supply
        s.colors[static_cast<std::size_t>(sys_color::inactive_caption_text)] = {0, 0, 0};
        s.colors[static_cast<std::size_t>(sys_color::btn_highlight)] = {255, 255, 255};

        // The display driver's configuration: 18 bytes of metrics, then 19 default colors (COLORREF: R, G, B, 0)
        const auto driver = inst.display_driver();
        if (!driver) {
            return nkx::make_unexpected(driver.error());
        }
        const auto config = driver->raw(1028, 1);
        if (!config || config->size() < 18 + 19 * 4) {
            return nkx::make_unexpected(std::string("the display driver has no configuration resource"));
        }
        for (std::size_t i = 0; i < 19; ++i) {
            const std::size_t at = 18 + i * 4;
            s.colors[i] = {(*config)[at], (*config)[at + 1], (*config)[at + 2]};
        }

        const ini_file& win = inst.win_ini();
        if (const auto* colors = win.find("colors")) {
            s.apply_colors(*colors);
        }
        s.border_width = int_setting(win, "windows", "BorderWidth", s.border_width);
        s.double_click_ms = int_setting(win, "windows", "DoubleClickSpeed", s.double_click_ms);
        s.icon_spacing = int_setting(win, "desktop", "IconSpacing", s.icon_spacing);
        s.icon_vertical_spacing = int_setting(win, "desktop", "IconVerticalSpacing", s.icon_vertical_spacing);
        s.icon_title_wrap = int_setting(win, "desktop", "IconTitleWrap", 1) != 0;
        s.icon_title_face = win.get("desktop", "IconTitleFaceName").value_or(s.icon_title_face);
        s.icon_title_size = int_setting(win, "desktop", "IconTitleSize", s.icon_title_size);

        // A pattern is 8 numbers, one row of bits each; "(None)" or a missing one means a solid desktop
        if (const auto pattern = win.get("desktop", "Pattern")) {
            std::istringstream in(*pattern);
            std::array<std::uint8_t, 8> rows{};
            std::size_t n = 0;
            for (int v = 0; n < rows.size() && in >> v; ++n) {
                rows[n] = static_cast<std::uint8_t>(v);
            }
            if (n == rows.size()) {
                s.desktop_pattern = rows;
            }
        }
        return s;
    }
}
