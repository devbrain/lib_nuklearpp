/**
 * @file taskbar.cc
 * @brief The taskbar
 */

#include "shell/taskbar.hh"

#include <chrono>
#include <ctime>

namespace win95::shell {
    using look::irect;
    using res::sys_color;

    namespace {
        constexpr int edge = 2;         // the bar's raised edge
        constexpr int margin = 2;       // between the edge and the buttons
        constexpr int button_h = 22;
        constexpr int flag_left = 4;    // the Start button's flag, from the button's left
        constexpr int text_left = 23;   // its text
        constexpr int text_right = 3;   // after the text
        constexpr int clock_pad = 8;    // the clock's text inside the notification area, each side
    }

    std::string clock_format(int i_time, int i_tlzero, std::string_view separator, std::string_view am,
                             std::string_view pm) {
        std::string f = i_time != 0 ? (i_tlzero != 0 ? "HH" : "H") : (i_tlzero != 0 ? "hh" : "h");
        f += separator;
        f += "mm";
        if (i_time == 0 && (!am.empty() || !pm.empty())) {
            f += " tt";
        }
        return f;
    }

    std::string format_time(std::string_view format, int hours, int minutes, std::string_view am, std::string_view pm) {
        std::string out;
        const auto two = [&](int v) {
            out += static_cast<char>('0' + v / 10);
            out += static_cast<char>('0' + v % 10);
        };
        for (std::size_t i = 0; i < format.size(); ++i) {
            const char c = format[i];
            const bool doubled = i + 1 < format.size() && format[i + 1] == c;
            if (c == 'H' || c == 'h') {
                int h = hours;
                if (c == 'h') {
                    h = hours % 12 == 0 ? 12 : hours % 12;
                }
                if (doubled) {
                    two(h);
                    ++i;
                } else {
                    out += std::to_string(h);
                }
            } else if (c == 'm') {
                two(minutes);
                if (doubled) {
                    ++i;
                }
            } else if (c == 't') {
                out += hours < 12 ? am : pm;
                if (doubled) {
                    ++i;
                }
            } else {
                out += c;
            }
        }
        return out;
    }

    taskbar::taskbar(const look::theme& t, std::string start_text, std::string time_format, std::string am,
                     std::string pm)
        : m_theme(&t),
          m_start_text(std::move(start_text)),
          m_time_format(std::move(time_format)),
          m_am(std::move(am)),
          m_pm(std::move(pm)) {
    }

    irect taskbar::bounds() const noexcept {
        const res::appearance& a = m_theme->appearance();
        return {a.taskbar_x, a.taskbar_y, a.taskbar_w, a.taskbar_h};
    }

    irect taskbar::work_area() const noexcept {
        const irect b = bounds();
        const int sw = m_theme->screen_width(), sh = m_theme->screen_height();
        switch (m_theme->appearance().taskbar_edge) {
            case res::screen_edge::top: return {0, b.bottom(), sw, sh - b.bottom()};
            case res::screen_edge::left: return {b.right(), 0, sw - b.right(), sh};
            case res::screen_edge::right: return {0, 0, b.x, sh};
            case res::screen_edge::bottom: break;
        }
        return {0, 0, sw, b.y};
    }

    irect taskbar::start_button() const noexcept {
        const irect b = bounds();
        const int w = text_left + look::text_width(m_theme->bold_font(), m_start_text) + text_right;
        return {b.x + edge + margin, b.y + edge + margin, w, button_h};
    }

    irect taskbar::tray() const noexcept {
        const irect b = bounds();
        const int w = 2 * clock_pad + look::text_width(m_theme->font(), format_time(m_time_format, 22, 22, m_am, m_pm)) + 2;
        return {b.right() - edge - margin - w, b.y + edge + margin, w, button_h};
    }

    std::string taskbar::clock_text() const {
        const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm tm{};
        localtime_r(&now, &tm);
        return format_time(m_time_format, tm.tm_hour, tm.tm_min, m_am, m_pm);
    }

    void taskbar::paint(nkx::context_ref ctx, bool start_open) const {
        const look::theme& t = *m_theme;
        const nkx::canvas c(ctx);
        const irect b = bounds();
        look::fill(c, b, t.color(sys_color::button_face));
        look::draw_edge(c, t, b, look::edge::window);

        // The Start button: the flag and the bold text, pressed while the menu is open
        const irect s = start_button();
        look::draw_edge(c, t, s, start_open ? look::edge::button_pressed : look::edge::button);
        const int shift = start_open ? 1 : 0;
        const auto& flag = t.start_flag();
        const int fy = s.y + (s.h - flag.height()) / 2;
        c.image(nk_rect(static_cast<float>(s.x + flag_left + shift), static_cast<float>(fy + shift),
                        static_cast<float>(flag.width()), static_cast<float>(flag.height())),
                flag.image());
        const int fh = static_cast<int>(t.bold_font().native().height);
        look::text(c, t.bold_font(), m_start_text, s.x + text_left + shift, s.y + (s.h - fh + 1) / 2 + shift,
                   t.color(sys_color::button_text));

        // The notification area: the clock
        const irect tr = tray();
        look::thin_sunken(c, t, tr);
        const std::string time = clock_text();
        const int tw = look::text_width(t.font(), time);
        const int th = static_cast<int>(t.font().native().height);
        look::text(c, t.font(), time, tr.x + (tr.w - tw) / 2, tr.y + (tr.h - th) / 2, t.color(sys_color::button_text));
    }
}
