/**
 * @file window_look.cc
 * @brief Windows 95's frames
 */

#include "look/window_look.hh"

#include "look/paint.hh"

#include <algorithm>

namespace win95::look {
    using res::sys_color;

    namespace {
        constexpr int button_w = 16;
        constexpr int button_h = 14;
        constexpr int icon_size = 16;
    }

    int window_look::frame_width(const nkx::ui::window_view& v) noexcept {
        return v.kind == nkx::ui::frame_kind::none ? 0 : v.sizable ? 4 : 3;
    }

    nkx::ui::window_layout window_look::lay_out(const nkx::ui::window_view& v, const nkx::ui::resolved_theme& t) const {
        (void)t;
        nkx::ui::window_layout l;
        const irect b = irect::of(v.bounds);
        const int f = frame_width(v);
        if (v.kind == nkx::ui::frame_kind::none) {
            l.client = v.bounds;
            return l;
        }
        const int ch = v.kind == nkx::ui::frame_kind::tool ? m_theme->appearance().small_caption_height
                                                           : m_theme->appearance().caption_height;
        const irect caption{b.x + f, b.y + f, b.w - 2 * f, ch};
        l.caption = caption.nk();
        int right = caption.right() - 2;
        const int by = caption.y + 2;
        if (has(v.buttons, nkx::ui::caption::close)) {
            l.close = nk_rect(static_cast<float>(right - button_w), static_cast<float>(by), button_w, button_h);
            right -= button_w + 2;
        }
        if (has(v.buttons, nkx::ui::caption::maximize)) {
            l.maximize = nk_rect(static_cast<float>(right - button_w), static_cast<float>(by), button_w, button_h);
            right -= button_w;
        }
        if (has(v.buttons, nkx::ui::caption::minimize)) {
            l.minimize = nk_rect(static_cast<float>(right - button_w), static_cast<float>(by), button_w, button_h);
            right -= button_w;
        }
        int title_x = caption.x + 2;
        if (v.system_box) {
            l.system_box = nk_rect(static_cast<float>(caption.x + 2), static_cast<float>(caption.y + 1), icon_size,
                                   icon_size);
            title_x += icon_size + 2;
        }
        l.title = nk_rect(static_cast<float>(title_x), static_cast<float>(caption.y),
                          static_cast<float>(std::max(0, right - 2 - title_x)), static_cast<float>(ch));
        if (v.collapsed) {
            l.client = nk_rect(static_cast<float>(b.x + f), static_cast<float>(caption.bottom()), static_cast<float>(b.w - 2 * f), 0);
        } else {
            l.client = nk_rect(static_cast<float>(b.x + f), static_cast<float>(caption.bottom()), static_cast<float>(b.w - 2 * f),
                               static_cast<float>(std::max(0, b.bottom() - f - caption.bottom())));
        }
        l.grip = v.sizable ? static_cast<float>(f) : 0;
        l.corner = v.sizable ? static_cast<float>(ch + f) : 0;
        return l;
    }

    void window_look::frame(const nkx::canvas& c, const nkx::ui::window_view& v, const nkx::ui::window_layout& l,
                            const nkx::ui::resolved_theme& t) const {
        (void)t;
        if (v.kind == nkx::ui::frame_kind::none) {
            return;
        }
        const theme& th = *m_theme;
        const irect b = irect::of(v.bounds);
        // The frame: the border color, inside the raised edge
        fill(c, b, th.color(v.active ? sys_color::active_border : sys_color::inactive_border));
        draw_edge(c, th, b, edge::window);
        const int f = frame_width(v);
        if (f == 3) {
            look::frame(c, b.inset(2), th.color(sys_color::button_face), th.color(sys_color::button_face));
        }

        // The caption
        const irect caption = irect::of(l.caption);
        fill(c, caption, th.color(v.active ? sys_color::active_caption : sys_color::inactive_caption));
        if (v.system_box && v.icon != nullptr) {
            c.image(l.system_box, *v.icon);
        }
        const nkx::sdlpp::font& bold = th.bold_font();
        const irect title = irect::of(l.title);
        const int fh = static_cast<int>(bold.native().height);
        const std::string text = ellipsized(bold, v.title, title.w);
        c.text({.font = &bold.native()},
               nk_rect(static_cast<float>(title.x), static_cast<float>(caption.y + (caption.h - fh) / 2),
                       static_cast<float>(title.w + 1), static_cast<float>(fh)),
               th.color(v.active ? sys_color::caption_text : sys_color::inactive_caption_text), text);

        const auto button = [&](struct nk_rect r, nkx::ui::frame_part part, char g) {
            if (r.w > 0) {
                caption_button(c, th, irect::of(r), g, v.pressed == part);
            }
        };
        button(l.minimize, nkx::ui::frame_part::minimize, '0');
        button(l.maximize, nkx::ui::frame_part::maximize, v.maximized ? '2' : '1');
        button(l.close, nkx::ui::frame_part::close, 'r');

        // The client area's background
        if (l.client.h > 0) {
            fill(c, irect::of(l.client), th.color(sys_color::button_face));
        }
    }

    void window_look::outline(const nkx::canvas& c, struct nk_rect bounds, const nkx::ui::resolved_theme& t) const {
        (void)t;
        // DrawDragRect: a halftone frame, 3 pixels wide (the dots screen-aligned)
        const irect r = irect::of(bounds);
        const struct nk_color ink = nk_rgb(0, 0, 0);
        const auto dots = [&](irect band) {
            for (int y = band.y; y < band.bottom(); ++y) {
                for (int x = band.x + ((band.x + y) & 1); x < band.right(); x += 2) {
                    c.fill_rect(nk_rect(static_cast<float>(x), static_cast<float>(y), 1, 1), ink);
                }
            }
        };
        constexpr int w = 3;
        dots({r.x, r.y, r.w, w});
        dots({r.x, r.bottom() - w, r.w, w});
        dots({r.x, r.y + w, w, r.h - 2 * w});
        dots({r.right() - w, r.y + w, w, r.h - 2 * w});
    }
}
