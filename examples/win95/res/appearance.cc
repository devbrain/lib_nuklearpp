/**
 * @file appearance.cc
 * @brief How the installation looks
 */

#include "res/appearance.hh"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>
#include <string_view>

namespace win95::res {
    namespace {
        constexpr std::string_view desktop_key = "Control Panel\\desktop\\WindowMetrics";

        // Control Panel\\Colors' value names, in sys_color order
        constexpr std::array<std::string_view, static_cast<std::size_t>(sys_color::count_)> color_names{
            "Scrollbar", "Background", "ActiveTitle", "InactiveTitle", "Menu", "Window", "WindowFrame", "MenuText",
            "WindowText", "TitleText", "ActiveBorder", "InactiveBorder", "AppWorkspace", "Hilight", "HilightText",
            "ButtonFace", "ButtonShadow", "GrayText", "ButtonText", "InactiveTitleText", "ButtonHilight",
            "ButtonDkShadow", "ButtonLight", "InfoText", "InfoWindow",
        };

        [[nodiscard]] std::optional<int> to_int(std::string_view s) {
            while (!s.empty() && s.front() == ' ') {
                s.remove_prefix(1);
            }
            int v = 0;
            const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
            if (ec != std::errc{} || end == s.data()) {
                return std::nullopt;
            }
            return v;
        }

        [[nodiscard]] const registry::value* value_named(const std::vector<registry::value>& values,
                                                         std::string_view name) {
            for (const registry::value& v : values) {
                if (wincommon::res::equal_ignoring_case(v.name, name)) {
                    return &v;
                }
            }
            return nullptr;
        }

        [[nodiscard]] int read_int16(std::span<const std::uint8_t> d, std::size_t at) {
            return static_cast<std::int16_t>(static_cast<std::uint16_t>(d[at] | (d[at + 1] << 8)));
        }

        [[nodiscard]] int read_int32(std::span<const std::uint8_t> d, std::size_t at) {
            return static_cast<std::int32_t>(static_cast<std::uint32_t>(d[at]) | (static_cast<std::uint32_t>(d[at + 1]) << 8) |
                                             (static_cast<std::uint32_t>(d[at + 2]) << 16) |
                                             (static_cast<std::uint32_t>(d[at + 3]) << 24));
        }

        /// A WindowMetrics size: negative twips (1/1440 inch), or pixels
        [[nodiscard]] int metric(const installation& inst, std::string_view name, int dpi, int fallback) {
            const auto text = inst.user().string(desktop_key, name);
            const auto v = text ? to_int(*text) : std::nullopt;
            if (!v) {
                return fallback;
            }
            const int pixels = *v < 0 ? static_cast<int>(std::lround(-*v * dpi / 1440.0)) : *v;
            return pixels > 0 ? pixels : fallback;
        }

        [[nodiscard]] logfont font_metric(const installation& inst, std::string_view name, logfont fallback) {
            const auto values = inst.user().values(desktop_key);
            const registry::value* v = value_named(values, name);
            if (v == nullptr || v->data.size() < 50) {
                return fallback;
            }
            return parse_logfont(v->data, inst.codepage());
        }
    }

    color_table default_colors() {
        return {{
            {192, 192, 192}, {0, 128, 128}, {0, 0, 128}, {128, 128, 128}, {192, 192, 192}, {255, 255, 255},
            {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {255, 255, 255}, {192, 192, 192}, {192, 192, 192}, {128, 128, 128},
            {0, 0, 128}, {255, 255, 255}, {192, 192, 192}, {128, 128, 128}, {128, 128, 128}, {0, 0, 0},
            {192, 192, 192}, {255, 255, 255}, {0, 0, 0}, {223, 223, 223}, {0, 0, 0}, {255, 255, 225},
        }};
    }

    logfont parse_logfont(std::span<const std::uint8_t> d, code_page cp) {
        logfont f;
        // LOGFONT: height, width, escapement, orientation, weight (16- or 32-bit each), then italic, underline,
        // strike out, charset, out precision, clip precision, quality, pitch (a byte each), then the face (32 bytes)
        const bool wide = d.size() >= 60;
        const std::size_t step = wide ? 4 : 2;
        const auto field = [&](std::size_t i) { return wide ? read_int32(d, i * step) : read_int16(d, i * step); };
        if (d.size() < 50) {
            return f;
        }
        f.height = field(0);
        f.weight = field(4);
        const std::size_t bytes = 5 * step;
        f.italic = d[bytes] != 0;
        f.charset = d[bytes + 3];
        std::string face;
        for (std::size_t i = bytes + 8; i < d.size() && i < bytes + 8 + 32 && d[i] != 0; ++i) {
            face += static_cast<char>(d[i]);
        }
        f.face = wincommon::res::ansi_to_utf8(face, cp);
        return f;
    }

    appearance read_appearance(const installation& inst) {
        appearance a;
        a.colors = default_colors();

        // The display: the first hardware configuration's
        const auto configs = inst.system().subkeys("Config");
        if (!configs.empty()) {
            const std::string display = "Config\\" + configs.front() + "\\Display\\Settings";
            if (const auto res = inst.system().string(display, "Resolution")) {
                const std::size_t comma = res->find(',');
                const auto w = to_int(std::string_view(*res).substr(0, comma));
                const auto h = comma == std::string::npos ? std::nullopt : to_int(std::string_view(*res).substr(comma + 1));
                if (w && h && *w > 0 && *h > 0) {
                    a.screen_width = *w;
                    a.screen_height = *h;
                }
            }
            if (const auto dpi = inst.system().string(display, "DPILogicalY")) {
                a.dpi = std::max(1, to_int(*dpi).value_or(96));
            }
        }

        // The colors: Control Panel\\Colors if it was saved, else the current scheme's
        a.scheme = inst.user().string("Control Panel\\Appearance", "Current").value_or("");
        if (!a.scheme.empty()) {
            const auto schemes = inst.user().values("Control Panel\\Appearance\\Schemes");
            const registry::value* scheme = value_named(schemes, a.scheme);
            constexpr std::size_t table = static_cast<std::size_t>(sys_color::count_) * 4;
            if (scheme != nullptr && scheme->data.size() >= table) {
                // The scheme ends with its COLORREFs: R, G, B and a flag byte each
                const std::size_t at = scheme->data.size() - table;
                for (std::size_t i = 0; i < a.colors.size(); ++i) {
                    const std::uint8_t* p = scheme->data.data() + at + i * 4;
                    a.colors[i] = {p[0], p[1], p[2]};
                }
            }
        }
        for (std::size_t i = 0; i < color_names.size(); ++i) {
            const auto text = inst.user().string("Control Panel\\Colors", color_names[i]);
            if (!text) {
                continue;
            }
            int rgb_values[3] = {0, 0, 0};
            std::string_view rest = *text;
            bool ok = true;
            for (int& c : rgb_values) {
                const auto v = to_int(rest);
                if (!v) {
                    ok = false;
                    break;
                }
                c = *v;
                const std::size_t space = rest.find(' ', rest.find_first_not_of(' '));
                rest = space == std::string_view::npos ? std::string_view{} : rest.substr(space);
            }
            if (ok) {
                a.colors[i] = {static_cast<std::uint8_t>(rgb_values[0]), static_cast<std::uint8_t>(rgb_values[1]),
                               static_cast<std::uint8_t>(rgb_values[2])};
            }
        }

        // The window metrics
        a.border_width = metric(inst, "BorderWidth", a.dpi, a.border_width);
        a.caption_height = metric(inst, "CaptionHeight", a.dpi, a.caption_height);
        a.small_caption_height = metric(inst, "SmCaptionHeight", a.dpi, a.small_caption_height);
        a.menu_height = metric(inst, "MenuHeight", a.dpi, a.menu_height);
        a.scroll_width = metric(inst, "ScrollWidth", a.dpi, a.scroll_width);
        a.icon_spacing = metric(inst, "IconSpacing", a.dpi, a.icon_spacing);
        a.icon_vertical_spacing = metric(inst, "IconVerticalSpacing", a.dpi, a.icon_vertical_spacing);
        const logfont sans{.face = "MS Sans Serif", .height = -11, .weight = 400, .italic = false, .charset = 0};
        logfont bold = sans;
        bold.weight = 700;
        a.caption_font = font_metric(inst, "CaptionFont", bold);
        a.small_caption_font = font_metric(inst, "SmCaptionFont", bold);
        a.menu_font = font_metric(inst, "MenuFont", sans);
        a.status_font = font_metric(inst, "StatusFont", sans);
        a.message_font = font_metric(inst, "MessageFont", sans);
        a.icon_font = font_metric(inst, "IconFont", sans);

        // The taskbar: StuckRects' edge (at 12) and rectangle (at 24); by default along the bottom
        a.taskbar_h = 30;
        a.taskbar_x = -2;
        a.taskbar_w = a.screen_width + 4;
        a.taskbar_y = a.screen_height - 28;
        const auto stuck = inst.user().values("Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StuckRects");
        if (const registry::value* v = value_named(stuck, "Settings"); v != nullptr && v->data.size() >= 40) {
            const int edge = read_int32(v->data, 12);
            const int l = read_int32(v->data, 24), t = read_int32(v->data, 28);
            const int r = read_int32(v->data, 32), b = read_int32(v->data, 36);
            if (edge >= 0 && edge <= 3 && r > l && b > t) {
                a.taskbar_edge = static_cast<screen_edge>(edge);
                a.taskbar_x = l;
                a.taskbar_y = t;
                a.taskbar_w = r - l;
                a.taskbar_h = b - t;
            }
        }
        return a;
    }
}
