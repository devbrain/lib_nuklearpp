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
        constexpr int minimized_w = 160; // SM_CXMINIMIZED
        constexpr int minimized_h = 24;  // SM_CYMINIMIZED: the caption in a fixed frame

        /// The caption buttons from `right` leftwards, `by` from the top, close 2 apart from the others; where the
        /// title may end (the leftmost button, or 2 left of close alone)
        int place_buttons(nkx::ui::frame_layout& l, nkx::ui::caption_buttons buttons, int right, int by) {
            if (has(buttons, nkx::ui::caption_buttons::close)) {
                l.close = nkx::rect(right - button_w, by, button_w, button_h);
                right -= button_w + 2;
            }
            if (has(buttons, nkx::ui::caption_buttons::maximize)) {
                l.maximize = nkx::rect(right - button_w, by, button_w, button_h);
                right -= button_w;
            }
            if (has(buttons, nkx::ui::caption_buttons::minimize)) {
                l.minimize = nkx::rect(right - button_w, by, button_w, button_h);
                right -= button_w;
            }
            return right;
        }
    }

    int window_look::frame_width(const nkx::ui::frame_view& v) noexcept {
        return v.kind == nkx::ui::frame_kind::none ? 0 : v.sizable ? 4 : 3;
    }

    nkx::ui::frame_layout window_look::lay_out(const nkx::ui::frame_view& v, const nkx::ui::resolved_theme& t) const {
        (void)t;
        nkx::ui::frame_layout l;
        const irect b = v.bounds.to<irect>();
        const int f = frame_width(v);
        if (v.kind == nkx::ui::frame_kind::none) {
            l.client = v.bounds;
            return l;
        }
        const int ch = v.kind == nkx::ui::frame_kind::tool ? m_theme->appearance().small_caption_height
                                                           : m_theme->appearance().caption_height;
        const irect caption{b.x + f, b.y + f, b.w - 2 * f, ch};
        l.caption = caption;
        const int right = place_buttons(l, v.buttons, caption.right() - 2, caption.y + 2);
        int title_x = caption.x + 2;
        if (v.system_box) {
            l.system_box = nkx::rect(static_cast<float>(caption.x + 2), static_cast<float>(caption.y + 1), icon_size,
                                   icon_size);
            title_x += icon_size + 2;
        }
        l.title = nkx::rect(title_x, caption.y,
                          std::max(0, right - 2 - title_x), ch);
        if (v.collapsed) {
            l.client = nkx::rect(static_cast<float>(b.x + f), static_cast<float>(caption.bottom()), static_cast<float>(b.w - 2 * f), 0);
        } else {
            l.client = nkx::rect(static_cast<float>(b.x + f), static_cast<float>(caption.bottom()), static_cast<float>(b.w - 2 * f),
                               static_cast<float>(std::max(0, b.bottom() - f - caption.bottom())));
        }
        l.grip = v.sizable ? static_cast<float>(f) : 0;
        l.corner = v.sizable ? static_cast<float>(ch + f) : 0;
        return l;
    }

    void window_look::frame(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                            const nkx::ui::resolved_theme& t) const {
        (void)t;
        if (v.kind == nkx::ui::frame_kind::none) {
            return;
        }
        const theme& th = *m_theme;
        const auto button = [&](struct nk_rect r, nkx::ui::frame_part part, char g) {
            if (r.w > 0) {
                caption_button(c, th, nkx::rect(r).to<irect>(), g, v.pressed == part);
            }
        };
        const irect b = v.bounds.to<irect>();
        // The frame: the border color, inside the raised edge
        fill(c, b, th.color(v.active ? sys_color::active_border : sys_color::inactive_border));
        draw_edge(c, th, b, edge::window);
        const int f = frame_width(v);
        if (f == 3) {
            look::frame(c, b.inset(2), th.color(sys_color::button_face), th.color(sys_color::button_face));
        }

        // The caption
        const irect caption = l.caption.to<irect>();
        fill(c, caption, th.color(v.active ? sys_color::active_caption : sys_color::inactive_caption));
        if (v.iconic && v.icon != nullptr) {
            c.image(nkx::rect(caption.x + 2, caption.y + 1, icon_size, icon_size), *v.icon);
        } else if (v.system_box && v.icon != nullptr) {
            c.image(l.system_box, *v.icon);
        }
        const nkx::sdlpp::font& bold = th.bold_font();
        const irect title = l.title.to<irect>();
        const int fh = static_cast<int>(bold.height());
        const std::string text = nkx::ellipsize(bold, v.title, static_cast<float>(title.w));
        c.text({.font = bold},
               nkx::rect(title.x, caption.y + (caption.h - fh) / 2,
                       title.w + 1, fh),
               th.color(v.active ? sys_color::caption_text : sys_color::inactive_caption_text), text);

        button(l.minimize, nkx::ui::frame_part::minimize, v.iconic ? '2' : '0'); // minimized: restore
        button(l.maximize, nkx::ui::frame_part::maximize, v.maximized ? '2' : '1');
        button(l.close, nkx::ui::frame_part::close, 'r');

        // The client area's background
        if (l.client.h > 0) {
            fill(c, l.client.to<irect>(), th.color(sys_color::button_face));
        }
    }

    nkx::ui::icon_slot_metrics window_look::icon_slots(const nkx::ui::resolved_theme&) const {
        return {.cell = nkx::size(minimized_w, minimized_h), .icon = nkx::size(minimized_w, minimized_h)};
    }

    nkx::ui::frame_layout window_look::lay_out_icon(const nkx::ui::frame_view& v, const nkx::ui::resolved_theme&) const {
        nkx::ui::frame_layout l;
        const irect b = v.bounds.to<irect>();
        const int f = frame_width(v);
        // A minimized child's bar: the mouse takes it all but its buttons (a click: the system menu, a drag
        // moves it)
        const int ch = minimized_h - 2 * f;
        const irect caption{b.x + f, b.y + f, b.w - 2 * f, ch};
        l.caption = caption;
        const int right = place_buttons(l, v.buttons, caption.right() - 2, caption.y + 2);
        const int left = l.minimize.w > 0 ? static_cast<int>(l.minimize.x)
                         : l.maximize.w > 0 ? static_cast<int>(l.maximize.x)
                         : l.close.w > 0    ? static_cast<int>(l.close.x)
                                            : b.right();
        l.system_box = nkx::rect(b.x, b.y, std::max(0, left - b.x), b.h);
        const int title_x = caption.x + 2 + icon_size + 2;
        l.title = nkx::rect(title_x, caption.y, std::max(0, right - 2 - title_x), ch);
        return l;
    }

    void window_look::icon(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                           const nkx::ui::resolved_theme& t) const {
        frame(c, v, l, t); // a minimized bar: a small frame (its first button restores)
    }

    nkx::ui::frame_layout window_look::lay_out_bar_controls(const nkx::ui::frame_view& v,
                                                            const nkx::ui::resolved_theme&) const {
        // A maximized child: no frame; its icon at the menu bar's left, its buttons at its right
        nkx::ui::frame_layout l;
        l.client = v.bounds;
        if (!v.menu_bar) {
            return l;
        }
        const irect bar = v.menu_bar->to<irect>();
        if (v.system_box) {
            l.system_box = nkx::rect(bar.x + 2, bar.y + (bar.h - icon_size) / 2, icon_size, icon_size);
        }
        (void)place_buttons(l, v.buttons, bar.right() - 2, bar.y + (bar.h - button_h) / 2);
        return l;
    }

    void window_look::bar_controls(const nkx::canvas& c, const nkx::ui::frame_view& v, const nkx::ui::frame_layout& l,
                                   const nkx::ui::resolved_theme&) const {
        // In the menu bar: the icon, minimize, restore, close
        const theme& th = *m_theme;
        const auto button = [&](struct nk_rect r, nkx::ui::frame_part part, char g) {
            if (r.w > 0) {
                caption_button(c, th, nkx::rect(r).to<irect>(), g, v.pressed == part);
            }
        };
        if (l.system_box.w > 0 && v.icon != nullptr) {
            c.image(l.system_box, *v.icon);
        }
        button(l.minimize, nkx::ui::frame_part::minimize, '0');
        button(l.maximize, nkx::ui::frame_part::maximize, '2');
        button(l.close, nkx::ui::frame_part::close, 'r');
    }

    void window_look::outline(const nkx::canvas& c, nkx::rect bounds, const nkx::ui::resolved_theme& t) const {
        (void)t;
        // DrawDragRect: a halftone frame, 3 pixels wide (the dots screen-aligned)
        const irect r = nkx::rect(bounds).to<irect>();
        const struct nk_color ink = nkx::color(0, 0, 0);
        const auto dots = [&](irect band) {
            for (int y = band.y; y < band.bottom(); ++y) {
                for (int x = band.x + ((band.x + y) & 1); x < band.right(); x += 2) {
                    c.fill_rect(nkx::rect(static_cast<float>(x), static_cast<float>(y), 1, 1), ink);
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
