/**
 * @file window.cc
 * @brief Framed windows: the frame's behavior, the default window painter
 */

#include <nuklearpp/ui/window.hh>

#include <nuklearpp/style.hh>
#include <nuklearpp/ui/keyboard.hh>
#include <nuklearpp/ui/menu.hh>

#include "internals.hh"
#include "common.hh"
#include "keyboard_state.hh"
#include "popup_layer.hh"
#include "window_frame.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace nkx::ui {
    namespace {
        [[nodiscard]] bool same(const struct nk_rect& a, const struct nk_rect& b) noexcept {
            return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
        }
        [[nodiscard]] bool pressed(const nk_context* ctx, nk_buttons b) noexcept {
            const struct nk_mouse_button& s = ctx->input.mouse.buttons[b];
            return s.clicked != 0 && (s.down || s.clicked >= 2);
        }
        struct insets {
            float left, top, right, bottom;
        };

        [[nodiscard]] insets insets_of(const frame_layout& l, const struct nk_rect& b) noexcept {
            return {l.client.x - b.x, l.client.y - b.y, (b.x + b.w) - (l.client.x + l.client.w),
                    (b.y + b.h) - (l.client.y + l.client.h)};
        }

        /// window_options::menu_bar's row from the client's top, unless the painter laid it out
        void take_menu_bar(frame_layout& l, float height) noexcept {
            if (l.menu_bar.w > 0 && l.menu_bar.h > 0) {
                return;
            }
            const float h = std::min(height, l.client.h);
            l.menu_bar = nk_rect(l.client.x, l.client.y, l.client.w, h);
            l.client.y += h;
            l.client.h -= h;
        }

        [[nodiscard]] bool viewport_known(const struct nk_rect& vp) noexcept {
            return vp.w < 1.0e5f && vp.h < 1.0e5f;
        }

        /// A window minimized to an icon on the desktop: where it was, unless another icon is there (or they are
        /// being arranged), else the first free slot from the work area's bottom left, as a child's in its area
        void place_icon(context& ui, const icon_slot_metrics& im, window_state& state, nk_hash self) {
            const window_tracker& tr = internal::windows(ui);
            if (state.icon_at && !tr.arranging_icons() && !tr.icon_at(*state.icon_at, self)) {
                return;
            }
            const struct nk_rect vp = viewport_known(ui.work_area()) ? static_cast<struct nk_rect>(ui.work_area())
                                                                    : nk_rect(0, 0, 640, 480);
            const auto cw = static_cast<int>(im.cell.w), ch = static_cast<int>(im.cell.h);
            const int columns = std::max(1, static_cast<int>(vp.w) / std::max(1, cw));
            for (int n = 0;; ++n) {
                const nkx::point at(vp.x + static_cast<float>((n % columns) * cw + (cw - static_cast<int>(im.icon.w)) / 2),
                                    vp.y + vp.h - static_cast<float>(ch * (1 + n / columns)));
                if (!tr.icon_at(at, self) || at.y < vp.y) {
                    state.icon_at = at;
                    return;
                }
            }
        }

        /// A rectangle of the minimum and maximum sizes
        [[nodiscard]] struct nk_rect limited(struct nk_rect r, const window_options& o, frame_part grip) {
            const float min_w = o.min_size.w, min_h = o.min_size.h;
            const float max_w = o.max_size.w > 0 ? o.max_size.w : 1.0e9f;
            const float max_h = o.max_size.h > 0 ? o.max_size.h : 1.0e9f;
            const bool left = grip == frame_part::left || grip == frame_part::top_left || grip == frame_part::bottom_left;
            const bool top = grip == frame_part::top || grip == frame_part::top_left || grip == frame_part::top_right;
            const float w = std::clamp(r.w, min_w, std::max(min_w, max_w));
            const float h = std::clamp(r.h, min_h, std::max(min_h, max_h));
            if (left) {
                r.x += r.w - w;
            }
            if (top) {
                r.y += r.h - h;
            }
            r.w = w;
            r.h = h;
            return r;
        }

        /// The rectangle a size drag gives: the grabbed borders follow the mouse
        [[nodiscard]] struct nk_rect sized(const struct nk_rect& start, frame_part g, float dx, float dy) {
            struct nk_rect r = start;
            if (g == frame_part::left || g == frame_part::top_left || g == frame_part::bottom_left) {
                r.x += dx;
                r.w -= dx;
            }
            if (g == frame_part::right || g == frame_part::top_right || g == frame_part::bottom_right) {
                r.w += dx;
            }
            if (g == frame_part::top || g == frame_part::top_left || g == frame_part::top_right) {
                r.y += dy;
                r.h -= dy;
            }
            if (g == frame_part::bottom || g == frame_part::bottom_left || g == frame_part::bottom_right) {
                r.h += dy;
            }
            return r;
        }

        /// The caption keeps `keep` pixels in the viewport (and its top inside it)
        [[nodiscard]] struct nk_rect kept_visible(struct nk_rect r, float caption_h, const window_options& o,
                                                  const struct nk_rect& vp) {
            if (!viewport_known(vp) || o.keep_visible <= 0) {
                return r;
            }
            const float keep = std::min(o.keep_visible, r.w);
            r.x = std::clamp(r.x, vp.x + keep - r.w, vp.x + vp.w - keep);
            r.y = std::clamp(r.y, vp.y, std::max(vp.y, vp.y + vp.h - std::max(caption_h, 1.0f)));
            return r;
        }

        /// Snapped to the viewport's and the other framed windows' edges within `o.snap` (a move)
        [[nodiscard]] struct nk_rect snapped(struct nk_rect r, const window_options& o, const frame_space& space,
                                             const window_tracker& tr, nk_hash self) {
            const struct nk_rect& vp = space.area;
            if (o.snap <= 0) {
                return r;
            }
            float best_x = o.snap + 1, best_y = o.snap + 1;
            float dx = 0, dy = 0;
            auto consider_x = [&](float edge, float target) {
                const float d = target - edge;
                if (std::fabs(d) < std::fabs(best_x) && std::fabs(d) <= o.snap) {
                    best_x = d;
                    dx = d;
                }
            };
            auto consider_y = [&](float edge, float target) {
                const float d = target - edge;
                if (std::fabs(d) < std::fabs(best_y) && std::fabs(d) <= o.snap) {
                    best_y = d;
                    dy = d;
                }
            };
            auto against = [&](const struct nk_rect& t, bool outside) {
                // Inside the viewport: its edges; other windows: their outer edges, touching
                consider_x(r.x, outside ? t.x + t.w : t.x);
                consider_x(r.x + r.w, outside ? t.x : t.x + t.w);
                consider_y(r.y, outside ? t.y + t.h : t.y);
                consider_y(r.y + r.h, outside ? t.y : t.y + t.h);
                if (outside) { // aligned edges too
                    consider_x(r.x, t.x);
                    consider_x(r.x + r.w, t.x + t.w);
                    consider_y(r.y, t.y);
                    consider_y(r.y + r.h, t.y + t.h);
                }
            };
            if (viewport_known(vp)) {
                against(vp, false);
            }
            for (const window_tracker::record& w : tr.previous()) {
                if (w.window != self && w.owner == space.owner && !w.hidden && !w.iconic) { // (not a desktop icon)
                    const struct nk_rect b = w.bounds;
                    against(nk_rect(b.x - space.origin.x, b.y - space.origin.y, b.w, b.h), true);
                }
            }
            r.x += dx;
            r.y += dy;
            return r;
        }

        [[nodiscard]] cursor_shape cursor_for(frame_part p) noexcept {
            switch (p) {
                case frame_part::left:
                case frame_part::right: return cursor_shape::size_we;
                case frame_part::top:
                case frame_part::bottom: return cursor_shape::size_ns;
                case frame_part::top_left:
                case frame_part::bottom_right: return cursor_shape::size_nwse;
                case frame_part::top_right:
                case frame_part::bottom_left: return cursor_shape::size_nesw;
                default: return cursor_shape::arrow;
            }
        }


        [[nodiscard]] struct nk_rect button_rect(const frame_layout& l, frame_part p) noexcept {
            switch (p) {
                case frame_part::close: return l.close;
                case frame_part::minimize: return l.minimize;
                case frame_part::maximize: return l.maximize;
                default: return {};
            }
        }

        [[nodiscard]] std::string system_title(std::string_view name) {
            return "##nkx.window.system." + std::string(name);
        }

        void draw_text(const nkx::canvas& c, const struct nk_user_font* font, struct nk_rect r, std::string_view text,
                       struct nk_color color) {
            if (font == nullptr || text.empty() || r.w <= 0) {
                return;
            }
            const float y = r.y + std::floor((r.h - font->height) / 2);
            c.text({.font = font}, nk_rect(r.x, y, r.w, font->height), color, text);
        }
    }

    // ------------------------------------------------------------------------------------------- default painter

    window_painter::~window_painter() = default;

    frame_layout window_painter::lay_out(const frame_view& v, const resolved_theme&) const {
        const struct nk_rect b = v.bounds;
        frame_layout l{};
        if (v.kind == frame_kind::none) {
            l.client = b;
            return l;
        }
        const float fh = v.font != nullptr ? v.font->height : 13.0f;
        const float border = v.sizable ? 4.0f : 1.0f;
        const float ch = std::round(v.kind == frame_kind::tool ? fh + 4 : fh + 8);
        l.caption = nk_rect(b.x + border, b.y + border, b.w - 2 * border, ch);
        const float bs = ch - 4;
        float right = l.caption.x + l.caption.w - 2;
        auto place = [&](nkx::rect& slot) {
            right -= bs;
            slot = nk_rect(right, l.caption.y + 2, bs, bs);
            right -= 2;
        };
        if (has(v.buttons, caption_buttons::close)) {
            place(l.close);
        }
        if (has(v.buttons, caption_buttons::maximize)) {
            place(l.maximize);
        }
        if (has(v.buttons, caption_buttons::minimize)) {
            place(l.minimize);
        }
        float left = l.caption.x + 4;
        if (v.system_box) {
            l.system_box = nk_rect(l.caption.x + 2, l.caption.y + 2, bs, bs);
            left = l.system_box.x + bs + 4;
        }
        l.title = nk_rect(left, l.caption.y, std::max(0.0f, right - left - 2), ch);
        const float top = l.caption.y + ch;
        l.client = nk_rect(b.x + border, top, b.w - 2 * border, std::max(0.0f, b.y + b.h - border - top));
        if (v.collapsed) {
            l.client.h = 0;
        }
        l.grip = v.sizable ? border : 0;
        l.corner = v.sizable ? border + ch : 0;
        return l;
    }

    namespace {
        /// An icon's title as the default painter shows it: wrapped at spaces to the title's width, at most two lines,
        /// the second cut with "..." if the rest doesn't fit
        [[nodiscard]] std::vector<std::string> icon_title_lines(font_ref font, std::string_view title, float width) {
            std::vector<std::string> out;
            if (font == nullptr) {
                return out;
            }
            const std::vector<std::string_view> lines = nkx::wrap_text(font, title, width);
            for (std::size_t i = 0; i < lines.size() && i < 2; ++i) {
                out.emplace_back(lines[i]);
            }
            if (lines.size() > 2) {
                const std::size_t rest = static_cast<std::size_t>(lines[1].data() - title.data());
                out[1] = nkx::ellipsize(font, title.substr(rest), width);
            } else if (!out.empty()) {
                out.back() = nkx::ellipsize(font, out.back(), width); // (a word wider than the title's width)
            }
            return out;
        }
    }

    frame_layout window_painter::lay_out_icon(const frame_view& v, const resolved_theme&) const {
        // The icon, its title centered under it: as wide as a default icon slot, on as many lines as it takes (two
        // at most)
        const struct nk_rect b = v.bounds;
        const float fh = v.font != nullptr ? v.font->height : 13.0f;
        frame_layout l{};
        l.system_box = b;
        const float tw = std::max(b.w + 32, icon_slot_metrics{}.cell.w - 4);
        const auto lines = static_cast<float>(std::max<std::size_t>(1, icon_title_lines(v.font, v.title, tw).size()));
        l.title = nk_rect(b.x + b.w / 2 - tw / 2, b.y + b.h + 2, tw, lines * fh + 2);
        return l;
    }

    frame_layout window_painter::lay_out_bar_controls(const frame_view& v, const resolved_theme&) const {
        // No frame: the client fills the bounds; the system box at the bar's left, the buttons at its right
        frame_layout l{};
        l.client = v.bounds;
        if (!v.menu_bar) {
            return l;
        }
        const struct nk_rect bar = *v.menu_bar;
        const float bs = bar.h;
        l.system_box = v.system_box ? nk_rect(bar.x, bar.y, bs, bs) : nk_rect(0, 0, 0, 0);
        float right = bar.x + bar.w;
        auto place = [&](nkx::rect& slot) {
            right -= bs;
            slot = nk_rect(right, bar.y, bs, bs);
        };
        if (has(v.buttons, caption_buttons::close)) {
            place(l.close);
        }
        if (has(v.buttons, caption_buttons::maximize)) {
            place(l.maximize);
        }
        if (has(v.buttons, caption_buttons::minimize)) {
            place(l.minimize);
        }
        return l;
    }

    namespace {
        /// The default look's caption buttons and system box, where the layout put them
        void caption_controls(const nkx::canvas& c, const frame_view& v, const frame_layout& l, const resolved_theme& t) {
            const struct nk_color bar = v.active ? t.caption_active : t.caption_inactive;
            const struct nk_color text = v.active ? t.caption_text_active : t.caption_text_inactive;
            auto button = [&](const struct nk_rect& r, frame_part part) {
                if (r.w <= 0) {
                    return;
                }
                const bool down = v.pressed == part;
                if (v.hovered == part || down) {
                    c.fill_rect(r, nk_rgb_factor(bar, down ? 0.7f : 1.3f));
                }
                const float o = down ? 1.0f : 0.0f;
                const float x0 = r.x + r.w * 0.25f + o, x1 = r.x + r.w * 0.75f + o;
                const float y0 = r.y + r.h * 0.25f + o, y1 = r.y + r.h * 0.75f + o;
                switch (part) {
                    case frame_part::close:
                        c.line(nk_vec2(x0, y0), nk_vec2(x1, y1), text, {.thickness = 1.5f});
                        c.line(nk_vec2(x0, y1), nk_vec2(x1, y0), text, {.thickness = 1.5f});
                        break;
                    case frame_part::minimize: c.line(nk_vec2(x0, y1), nk_vec2(x1, y1), text, {.thickness = 1.5f}); break;
                    case frame_part::maximize:
                        if (v.maximized) {
                            c.stroke_rect(nk_rect(x0, y0 + 2, x1 - x0 - 2, y1 - y0 - 2), text);
                            c.line(nk_vec2(x0 + 2, y0), nk_vec2(x1, y0), text);
                            c.line(nk_vec2(x1, y0), nk_vec2(x1, y1 - 2), text);
                        } else {
                            c.stroke_rect(nk_rect(x0, y0, x1 - x0, y1 - y0), text);
                        }
                        break;
                    case frame_part::system_box: {
                        const struct nk_color fill = v.system_menu_open ? nk_rgb_factor(bar, 0.7f) : bar;
                        c.fill_rect(r, fill);
                        const float y = std::floor(r.y + r.h / 2);
                        c.fill_rect(nk_rect(x0, y - 1, x1 - x0, 2), text);
                        break;
                    }
                    default: break;
                }
            };
            button(l.system_box, frame_part::system_box);
            button(l.minimize, frame_part::minimize);
            button(l.maximize, frame_part::maximize);
            button(l.close, frame_part::close);
        }
    }

    void window_painter::frame(const nkx::canvas& c, const frame_view& v, const frame_layout& l,
                               const resolved_theme& t) const {
        if (v.kind == frame_kind::none) {
            return;
        }
        const struct nk_color bar = v.active ? t.caption_active : t.caption_inactive;
        const struct nk_color text = v.active ? t.caption_text_active : t.caption_text_inactive;
        if (v.sizable) {
            // The sizing band in the caption's color, then the frame's line
            c.fill_rect(v.bounds, bar);
        }
        c.stroke_rect(v.bounds, t.frame);
        c.fill_rect(l.caption, bar);
        if (l.menu_bar.w > 0 && l.menu_bar.h > 0) {
            c.fill_rect(l.menu_bar, t.menu_background); // (its row: Nuklear's hidden header leaves it unpainted)
        }
        draw_text(c, v.font, l.title, v.title, text);
        caption_controls(c, v, l, t);
    }

    void window_painter::icon(const nkx::canvas& c, const frame_view& v, const frame_layout& l,
                              const resolved_theme& t) const {
        // The icon (its image, else a small frame), its title (highlighted while active)
        const nkx::color bar = v.active ? t.caption_active : t.caption_inactive;
        const nkx::color text = v.active ? t.caption_text_active : t.caption_text_inactive;
        if (v.icon != nullptr) {
            c.image(v.bounds, *v.icon);
        } else {
            c.fill_rect(v.bounds, bar);
            c.stroke_rect(v.bounds, t.frame);
        }
        if (v.active) {
            c.fill_rect(l.title, bar);
        }
        // Its lines, each centered
        const float fh = v.font != nullptr ? v.font->height : 13.0f;
        float y = l.title.y;
        for (const std::string& line : icon_title_lines(v.font, v.title, l.title.w)) {
            const float w = nkx::text_width(v.font, line);
            const float x = std::floor(l.title.x + std::max(0.0f, (l.title.w - w) / 2));
            draw_text(c, v.font, nk_rect(x, y, l.title.x + l.title.w - x, fh + 2), line,
                      v.active ? text : t.list_text);
            y += fh;
        }
    }

    void window_painter::bar_controls(const nkx::canvas& c, const frame_view& v, const frame_layout& l,
                                      const resolved_theme& t) const {
        caption_controls(c, v, l, t);
    }

    frame_layout lay_out_frame(const window_painter& painter, const frame_view& v, const resolved_theme& t) {
        if (v.iconic) {
            return painter.lay_out_icon(v, t);
        }
        if (v.maximized && v.menu_bar) {
            return painter.lay_out_bar_controls(v, t);
        }
        return painter.lay_out(v, t);
    }

    void paint_frame(const window_painter& painter, const nkx::canvas& c, const frame_view& v, const frame_layout& l,
                     const resolved_theme& t) {
        if (v.iconic) {
            painter.icon(c, v, l, t);
        } else if (v.maximized && v.menu_bar) {
            painter.bar_controls(c, v, l, t);
        } else {
            painter.frame(c, v, l, t);
        }
    }

    void window_painter::outline(const nkx::canvas& c, nkx::rect bounds, const resolved_theme& t) const {
        c.stroke_rect(bounds, t.frame, {.thickness = 2, .rounding = 0});
    }

    icon_slot_metrics window_painter::icon_slots(const resolved_theme&) const {
        return {};
    }

    const window_painter& default_window_painter() {
        static const window_painter painter;
        return painter;
    }


    frame_part hit_test(const frame_view& v, const frame_layout& l, nkx::point p) {
        const struct nk_rect b = v.bounds;
        // (a maximized child's box and buttons are in the bar, outside its bounds; an icon is its box)
        const bool outside_parts = (v.maximized && v.menu_bar) || v.iconic;
        if (!outside_parts && !inside(b, p)) {
            return frame_part::none;
        }
        if ((v.system_box || v.iconic) && inside(l.system_box, p)) {
            return frame_part::system_box;
        }
        if (inside(l.close, p)) {
            return frame_part::close;
        }
        if (inside(l.maximize, p)) {
            return frame_part::maximize;
        }
        if (inside(l.minimize, p)) {
            return frame_part::minimize;
        }
        if (!inside(b, p) || v.iconic) {
            return frame_part::none;
        }
        if (v.sizable && !v.maximized && !v.collapsed && l.grip > 0) {
            const float x = p.x - b.x, y = p.y - b.y;
            if (x < l.grip || y < l.grip || x >= b.w - l.grip || y >= b.h - l.grip) {
                const float c = l.corner;
                const bool left = x < c, right = x >= b.w - c, top = y < c, bottom = y >= b.h - c;
                if (top && left) return frame_part::top_left;
                if (top && right) return frame_part::top_right;
                if (bottom && left) return frame_part::bottom_left;
                if (bottom && right) return frame_part::bottom_right;
                if (x < l.grip) return frame_part::left;
                if (x >= b.w - l.grip) return frame_part::right;
                if (y < l.grip) return frame_part::top;
                return frame_part::bottom;
            }
        }
        if (inside(l.caption, p)) {
            return frame_part::caption;
        }
        if (inside(l.client, p) || inside(l.menu_bar, p)) {
            return frame_part::client; // (the menu bar's titles are the body's)
        }
        // A line between the caption and what is under it (Windows 3.1's) is the caption's, as Windows' hit test has it
        const float under = l.menu_bar.h > 0 ? l.menu_bar.y : l.client.y;
        if (l.caption.h > 0 && p.x >= l.caption.x && p.x < l.caption.x + l.caption.w &&
            p.y >= l.caption.y + l.caption.h && p.y < under) {
            return frame_part::caption;
        }
        return frame_part::frame;
    }

    nkx::size outer_size(const context& ui, nkx::size client_arg, const window_options& options) {
        const struct nk_vec2 client = client_arg;
        frame_view v{};
        v.bounds = nk_rect(0, 0, 1000, 1000);
        v.kind = options.kind;
        v.buttons = options.buttons;
        v.system_box = options.system_box;
        v.sizable = options.sizable;
        v.font = ui.native()->style.font;
        frame_layout l = lay_out_frame(ui.current_window_painter(), v, ui.current_theme());
        if (options.menu_bar) {
            take_menu_bar(l, menu_bar_height(ui));
        }
        const insets in = insets_of(l, v.bounds);
        return nk_vec2(client.x + in.left + in.right, client.y + in.top + in.bottom);
    }

    nkx::size child_outer_size(const context& ui, nkx::size client, const window_options& options) {
        window_options o = options;
        if (o.kind == frame_kind::window) {
            o.kind = frame_kind::child; // (as nkx_ui_child frames it)
        }
        o.menu_bar = false;             // (a child has none)
        return outer_size(ui, client, o);
    }

    nkx::point next_cascade_position(context& ui, nkx::optional<nkx::rect> area) {
        frame_view v{};
        v.bounds = nk_rect(0, 0, 1000, 1000);
        v.buttons = caption_buttons::close;
        v.sizable = true;
        v.font = ui.native()->style.font;
        const frame_layout l = lay_out_frame(ui.current_window_painter(), v, ui.current_theme());
        const float step = insets_of(l, v.bounds).top;
        const struct nk_rect vp = ui.work_area(); // (the viewport less any taskbar)
        const struct nk_rect a = area ? static_cast<struct nk_rect>(*area) : viewport_known(vp) ? vp : nk_rect(0, 0, 640, 480);
        const int fit = step > 0 ? 1 + static_cast<int>(std::min(a.w, a.h) / 4 / step) : 1;
        const float at = static_cast<float>(internal::windows(ui).next_cascade() % fit) * step;
        return nkx::point(a.x + at, a.y + at);
    }

    void arrange_window_icons(context& ui) {
        internal::windows(ui).request_icon_arrange();
    }

    // ------------------------------------------------------------------------------------- activation, cursor

    bool is_window_active(const context& ui, std::string_view name) {
        const std::string n(name);
        const struct nk_window* w = nk_window_find(ui.native(), n.c_str());
        if (w == nullptr) {
            return false;
        }
        const nk_hash top = internal::layer(ui).top_modal_window();
        return top != 0 ? w->name == top : w->name == internal::windows(ui).active();
    }

    std::string_view active_window(const context& ui) {
        const nk_hash top = internal::layer(ui).top_modal_window();
        const nk_hash active = top != 0 ? top : internal::windows(ui).active();
        for (const struct nk_window* w = ui.native()->begin; w != nullptr && active != 0; w = w->next) {
            if (w->name == active) {
                return (w->flags & (NK_WINDOW_HIDDEN | NK_WINDOW_CLOSED)) != 0 ? std::string_view{}
                                                                               : std::string_view(w->name_string);
            }
        }
        return {};
    }

    void activate_window(context& ui, std::string_view name) {
        const std::string n(name);
        if (const struct nk_window* w = nk_window_find(ui.native(), n.c_str())) {
            if ((w->flags & NK_WINDOW_HIDDEN) != 0) {
                // (focusing a hidden window in Nuklear makes it the active one, and nk_clear cuts its list there:
                // applied when it is next shown)
                internal::windows(ui).set_pending_activation(w->name);
                return;
            }
            internal::windows(ui).set_pending_activation(0); // (a newer request: a hidden one's waiting gives way)
            internal::windows(ui).set_active(w->name);
            internal::windows(ui).set_requested_active(w->name);
            nk_window_set_focus(ui.native(), n.c_str());
        } else {
            // Not built yet: applied when it is first built shown, by Nuklear's name for it
            internal::windows(ui).set_pending_activation(nk_murmur_hash(n.c_str(), static_cast<int>(n.size()),
                                                                        NK_WINDOW_TITLE));
        }
    }

    bool blocked_by_modal(const context& ui, std::string_view name) {
        const std::string n(name);
        return under_modal(ui, nk_window_find(ui.native(), n.c_str()));
    }

    bool covered(const context& ui, std::string_view name, nkx::point p_arg) {
        const struct nk_vec2 p = p_arg;
        const std::string n(name);
        const struct nk_window* w = nk_window_find(ui.native(), n.c_str());
        return w != nullptr && covered_above(ui.native(), w, p);
    }

    namespace {
        /// Moving (or sizing) a framed window by the keyboard, as its system menu's Move (Size) does
        void begin_keyboard_frame(context& ui, std::string_view name, bool size) {
            const std::string n(name);
            const struct nk_window* w = nk_window_find(ui.native(), n.c_str());
            window_tracker& tr = internal::windows(ui);
            const window_tracker::record* r = w != nullptr ? tr.find(w->name) : nullptr;
            // (where its system menu grays Move or Size: system_command_enabled; `sizable`, only a normal frame)
            if (r == nullptr || (size ? !r->sizable : !r->movable || r->maximized)) {
                return;
            }
            const struct nk_vec2 p = ui.native()->input.mouse.pos;
            tr.dragging() = {.kind = size ? window_tracker::drag_kind::keyboard_size : window_tracker::drag_kind::keyboard_move,
                             .window = w->name, .start = r->bounds, .press = p, .current = r->bounds,
                             .outline = r->outline, .last_mouse = p};
        }
    }

    void begin_keyboard_move(context& ui, std::string_view name) {
        begin_keyboard_frame(ui, name, false);
    }

    void begin_keyboard_size(context& ui, std::string_view name) {
        begin_keyboard_frame(ui, name, true);
    }

    nkx::rect window_system_box(const context& ui, std::string_view name) {
        const std::string n(name);
        const struct nk_window* w = nk_window_find(ui.native(), n.c_str());
        const window_tracker::record* r = w != nullptr ? internal::windows(ui).find(w->name) : nullptr;
        return r != nullptr ? r->system_box : nk_rect(0, 0, 0, 0);
    }

    nkx::optional<frame_layout> window_frame_layout(const context& ui, std::string_view name) {
        // (Nuklear's key for the window: its name's hash)
        const nk_hash key = nk_murmur_hash(name.data(), static_cast<int>(name.size()), NK_WINDOW_TITLE);
        const window_tracker::record* r = internal::windows(ui).find(key);
        // (hidden this frame: last frame's record is no longer its frame)
        const std::string n(name);
        const struct nk_window* w = nk_window_find(ui.native(), n.c_str());
        if (r == nullptr || r->hidden || (w != nullptr && (w->flags & NK_WINDOW_HIDDEN) != 0)) {
            return std::nullopt;
        }
        return r->layout;
    }

    std::vector<window_entry> window_list(const context& ui) {
        const window_tracker& tr = internal::windows(ui);
        std::vector<window_entry> out;
        for (const window_tracker::listed* l : tr.listed_windows(ui.frame_number())) {
            out.push_back({.name = l->name, .title = l->title, .icon = l->icon, .show = l->show,
                           .active = l->window == tr.active() && l->show != show_state::hidden});
        }
        return out;
    }

    cursor_shape cursor_hint(const context& ui) {
        return internal::windows(ui).cursor();
    }

    // ---------------------------------------------------------------------------------------------- the tracker

    const struct nk_window* open_popup_of(const struct nk_window* w) noexcept {
        // (a minimized window shows none: Nuklear keeps a popup it no longer builds until the window opens again)
        if ((w->flags & NK_WINDOW_MINIMIZED) != 0) {
            return nullptr;
        }
        return w->popup.win != nullptr && w->popup.active != 0 ? w->popup.win : nullptr;
    }

    namespace {
        /// A shown window `w` is at `p`: its bounds (a minimized window's title bar, as tall as Nuklear makes it) or
        /// its open popup
        [[nodiscard]] bool at(const nk_context* ctx, const struct nk_window* w, struct nk_vec2 p) noexcept {
            if ((w->flags & NK_WINDOW_HIDDEN) != 0) {
                return false;
            }
            struct nk_rect r = w->bounds;
            if ((w->flags & NK_WINDOW_MINIMIZED) != 0 && ctx->style.font != nullptr) {
                const struct nk_style_window_header& h = ctx->style.window.header;
                r.h = ctx->style.font->height + 2 * h.padding.y + 2 * h.label_padding.y;
            }
            const struct nk_window* popup = open_popup_of(w);
            return inside(r, p) || (popup != nullptr && inside(popup->bounds, p));
        }
    }

    bool covered_above(const nk_context* ctx, const struct nk_window* win, struct nk_vec2 p) noexcept {
        for (const struct nk_window* w = win->next; w != nullptr; w = w->next) {
            if (at(ctx, w, p)) {
                return true;
            }
        }
        return false;
    }

    const struct nk_window* window_at(const nk_context* ctx, struct nk_vec2 p) noexcept {
        const struct nk_window* top = nullptr;
        for (const struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
            if (at(ctx, w, p)) {
                top = w;
            }
        }
        return top;
    }

    bool hits(const nk_context* ctx, struct nk_rect r, struct nk_vec2 p) noexcept {
        const struct nk_window* win = building_window(ctx);
        if (win == nullptr || ctx->current->layout == nullptr || (win->flags & NK_WINDOW_NO_INPUT) != 0) {
            return false;
        }
        // The building window's own open popup takes its mouse: nothing outside the popup is hit while it is open
        // (a press outside closes a drop-down list and goes nowhere else, as in Windows; a blocking popup stays)
        const struct nk_window* popup = open_popup_of(win);
        if (popup != nullptr && ctx->current != popup) {
            return false;
        }
        return inside(r, p) && inside(ctx->current->layout->clip, p) && !covered_above(ctx, win, p);
    }

    void raise_window(nk_context* ctx, struct nk_window* win) noexcept {
        if (win == nullptr || ctx->end == nullptr) {
            return;
        }
        // The list's real end (Nuklear can leave ctx->end short of it: it makes the first window begun without an
        // active window both the active one and the end, wherever it is)
        struct nk_window* tail = ctx->end;
        while (tail->next != nullptr) {
            tail = tail->next;
        }
        ctx->end = tail;
        if (tail == win) {
            return;
        }
        // Unlinked, then appended (it isn't the last, so it has a next)
        if (win->prev != nullptr) {
            win->prev->next = win->next;
        } else {
            ctx->begin = win->next;
        }
        win->next->prev = win->prev;
        win->prev = tail;
        win->next = nullptr;
        tail->next = win;
        ctx->end = win;
        win->flags &= ~static_cast<nk_flags>(NK_WINDOW_ROM); // as Nuklear unmarks the top window
    }

    const window_tracker::layered* window_tracker::find_layered(nk_hash window) const noexcept {
        for (const auto* list : {&m_layered, &m_prev_layered}) {
            for (const layered& l : *list) {
                if (l.window == window) {
                    return &l;
                }
            }
        }
        return nullptr;
    }

    bool window_tracker::on_top(nk_hash window) const noexcept {
        const layered* l = find_layered(window);
        return l != nullptr && l->on_top;
    }

    bool window_tracker::activates(nk_hash window) const noexcept {
        const layered* l = find_layered(window);
        return l == nullptr || l->activates;
    }

    bool window_tracker::under_layered_only(const struct nk_window* win) const noexcept {
        for (const struct nk_window* w = win->next; w != nullptr; w = w->next) {
            if ((w->flags & NK_WINDOW_HIDDEN) == 0 && !on_top(w->name) && activates(w->name)) {
                return false;
            }
        }
        return true;
    }

    void window_tracker::unmark_covered(nk_context* ctx, struct nk_window* win) {
        win->flags &= ~static_cast<nk_flags>(NK_WINDOW_ROM);
        if (win->layout != nullptr) {
            win->layout->flags &= ~static_cast<nk_flags>(NK_WINDOW_ROM);
        }
        // Far off every window: what Nuklear's widgets test the mouse against misses them
        const struct nk_vec2 away = nk_vec2(-1.0e6f, -1.0e6f);
        struct nk_mouse& m = ctx->input.mouse;
        saved_mouse s;
        s.pos = m.pos;
        s.prev = m.prev;
        // A drag held from a press in this window keeps the mouse it captured, under a bar too: neither the
        // position nor the press point (which Nuklear's scroll bars move along with the thumb) is hidden
        const bool captured = m_capture == win->name;
        if (!captured && covered_above(ctx, win, m.pos)) {
            s.pos_hidden = true;
            m.pos = m.prev = away;
        }
        for (std::size_t b = 0; b < NK_BUTTON_MAX; ++b) {
            s.clicked[b] = m.buttons[b].clicked_pos;
            if (!(captured && b == NK_BUTTON_LEFT) && covered_above(ctx, win, m.buttons[b].clicked_pos)) {
                s.clicked_hidden[b] = true;
                m.buttons[b].clicked_pos = away;
            }
        }
        m_saved_mouse = s;
    }

    void window_tracker::hide_press(nk_context* ctx) {
        const struct nk_vec2 away = nk_vec2(-1.0e6f, -1.0e6f);
        struct nk_mouse& m = ctx->input.mouse;
        if (!m_saved_mouse) {
            saved_mouse s;
            s.pos = m.pos;
            s.prev = m.prev;
            for (std::size_t b = 0; b < NK_BUTTON_MAX; ++b) {
                s.clicked[b] = m.buttons[b].clicked_pos;
            }
            m_saved_mouse = s;
        }
        // (what unmark_covered hid stays saved as it was: the real mouse comes back)
        m_saved_mouse->pos_hidden = true;
        m.pos = m.prev = away;
        for (std::size_t b = 0; b < NK_BUTTON_MAX; ++b) {
            m_saved_mouse->clicked_hidden[b] = true;
            m.buttons[b].clicked_pos = away;
        }
    }

    void window_tracker::unmask_covered(nk_context* ctx) noexcept {
        if (!m_saved_mouse) {
            return;
        }
        struct nk_mouse& m = ctx->input.mouse;
        if (m_saved_mouse->pos_hidden) {
            m.pos = m_saved_mouse->pos;
            m.prev = m_saved_mouse->prev;
        }
        for (std::size_t b = 0; b < NK_BUTTON_MAX; ++b) {
            if (m_saved_mouse->clicked_hidden[b]) {
                m.buttons[b].clicked_pos = m_saved_mouse->clicked[b];
            }
        }
        m_saved_mouse.reset();
    }

    void window_tracker::raise_on_top(nk_context* ctx) const {
        for (const layered& l : m_layered) {
            if (!l.on_top) {
                continue;
            }
            for (struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
                if (w->name == l.window) {
                    raise_window(ctx, w);
                    break;
                }
            }
        }
        if (ctx->active != nullptr && !activates(ctx->active->name)) {
            // (never to a hidden window: Nuklear drops a hidden active window from its list)
            for (struct nk_window* w = ctx->begin; w != nullptr; w = w->next) {
                if (w->name == m_active && (w->flags & NK_WINDOW_HIDDEN) == 0) {
                    ctx->active = w;
                    break;
                }
            }
        }
    }

    void window_tracker::begin_frame(context& ui) {
        m_prev_frames.swap(m_frames);
        m_frames.clear();
        prune_listed(ui.frame_number());
        m_arranging = std::exchange(m_arrange_requested, false);
        m_prev_layered.swap(m_layered);
        m_layered.clear();
        m_cursor = cursor_shape::arrow;
        m_cancelled = false;
        if (internal::layer(ui).top_modal_window() == 0) {
            m_active_before_modal = m_active;
        }
        m_pressed_parent = m_pressed_child = 0;
        if (m_active == 0) {
            m_reported_active = 0; // (none active: the next one to be is reported, the one before too)
        }
        // (top-level windows: a child's key is never the active window)
        const auto known = [&](nk_hash w) {
            return std::ranges::any_of(m_prev_frames, [&](const record& r) { return r.window == w && r.parent == 0; });
        };
        const auto drawn = [&](nk_hash w) { // (a hidden child isn't: its drag ends)
            return std::ranges::any_of(m_prev_frames, [&](const record& r) { return r.window == w && !r.hidden; });
        };
        if (m_drag.kind != drag_kind::none && !drawn(m_drag.window)) {
            m_drag = {};
        }
        // Escape ends a keyboard move, unless a modal came up over its window: the modal's then, the move is
        // cancelled when its window is built
        const nk_hash modal = internal::layer(ui).top_modal_window();
        if ((m_drag.kind == drag_kind::keyboard_move || m_drag.kind == drag_kind::keyboard_size) &&
            (modal == 0 || modal == m_drag.window) && internal::keyboard_of(ui).take(key::escape)) {
            m_cancelled = true;
        }
        // A press on another window (not the desktop's, not a toolkit popup, not a bar that doesn't activate) leaves
        // no framed window active
        const nk_context* ctx = ui.native();
        const struct nk_mouse_button& left = ctx->input.mouse.buttons[NK_BUTTON_LEFT];
        // The window a left press begins in keeps the mouse until the release, that frame included: only the
        // release of a press held last frame (a press and its release in one frame capture nothing)
        if (left.down == 0) {
            if (!(m_capture_held && left.clicked == 1)) {
                m_capture = 0;
                m_frame_press = 0;
                m_press_eaten = false;
            }
        } else if (left.clicked != 0) {
            m_frame_press = 0; // (a new press: the frame takes it again or not)
            m_press_eaten = m_drag.kind == drag_kind::keyboard_move || m_drag.kind == drag_kind::keyboard_size;
            const struct nk_window* at_press = window_at(ctx, ctx->input.mouse.pos);
            m_capture = at_press != nullptr ? at_press->name : 0;
        }
        m_capture_held = left.down != 0;
        const struct nk_mouse_button& right = ctx->input.mouse.buttons[NK_BUTTON_RIGHT];
        if (m_drag.kind == drag_kind::none && ((left.clicked != 0 && left.down) || (right.clicked != 0 && right.down))) {
            const struct nk_window* top = window_at(ctx, ctx->input.mouse.pos);
            if (top != nullptr && (top->flags & (static_cast<nk_flags>(NK_WINDOW_NO_INPUT) | NK_WINDOW_BACKGROUND)) == 0 &&
                !known(top->name) && activates(top->name) && !internal::layer(ui).popup_window(top->name) &&
                internal::layer(ui).allowed(ctx->input.mouse.pos)) { // (not a press a modal blocks)
                m_active = 0;
            }
        }
        if (m_active != 0 && !known(m_active)) {
            // The active window is gone: the topmost framed window becomes active
            m_active = 0;
            for (const struct nk_window* w = ui.native()->begin; w != nullptr; w = w->next) {
                if (known(w->name) && (w->flags & NK_WINDOW_HIDDEN) == 0) {
                    m_active = w->name;
                }
            }
        }
    }

    void window_tracker::end_frame(context& ui) {
        m_requested_active = 0;
        const bool drags = m_drag.kind == drag_kind::move || m_drag.kind == drag_kind::size ||
                           m_drag.kind == drag_kind::keyboard_move || m_drag.kind == drag_kind::keyboard_size;
        if (!drags || !m_drag.outline || same(m_drag.current, m_drag.start)) {
            return;
        }
        nk_context* ctx = ui.native();
        const char* name = "##nkx.window.outline";
        const struct nk_rect r = nk_rect(m_drag.current.x + m_drag.origin.x, m_drag.current.y + m_drag.origin.y,
                                         m_drag.current.w, m_drag.current.h);
        nk_window_set_bounds(ctx, name, r);
        nk_window_set_focus(ctx, name);
        // (the style set and restored directly, never on Nuklear's fixed-depth stacks)
        nkx::style_scope bare;
        bare.set(ctx->style.window.padding, nk_vec2(0, 0))
            .set(ctx->style.window.border, 0.0f)
            .set(ctx->style.window.fixed_background, nk_style_item_hide());
        if (nk_begin(ctx, name, r, NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_NO_INPUT) != 0) {
            const nkx::canvas c(ui.ref());
            const auto clip = c.clip(m_drag.clip ? nkx::rect(r).intersection(*m_drag.clip) : nkx::rect(r));
            ui.current_window_painter().outline(c, r, ui.current_theme());
        }
        nk_end(ctx);
    }

    // -------------------------------------------------------------------------------------------- the frame

    frame_run::frame_run(context& ui, std::string_view name, window_state& state, const window_options& options,
                         nk_hash key, const frame_space& space)
        : sys_title(system_title(name)),
          m_ui(ui),
          m_ctx(ui.native()),
          m_state(state),
          m_show_before(state.show),
          m_options(options),
          m_key(key),
          m_space(space) {
        m_theme = ui.current_theme();
        if (state.show == show_state::maximized || state.show == show_state::normal) {
            state.restore_maximized = state.show == show_state::maximized; // (as last shown: what a restore returns to)
        }
        state.closed = state.minimize_requested = state.show_changed = state.activated = state.icon_clicked = false;
        view.title = options.title.empty() ? name : options.title;
        view.kind = options.kind;
        view.buttons = options.buttons;
        view.system_box = options.system_box;
        view.font = m_ctx->style.font;
        view.icon = options.icon ? &options.icon->native() : nullptr;
        lay_out();
        caption_h = insets_of(layout, view.bounds).top - layout.menu_bar.h;
    }

    frame_run::~frame_run() {
        if (sets_show_changed) {
            m_state.show_changed = m_state.show != m_show_before;
        }
    }

    void frame_run::lay_out() {
        const window_painter& painter = m_ui.current_window_painter();
        const resolved_theme& theme = m_theme;
        view.maximized = m_state.show == show_state::maximized;
        view.iconic = m_state.show == show_state::minimized && m_options.minimize == on_minimize::icon;
        view.collapsed = m_state.show == show_state::minimized && !view.iconic;
        view.sizable = m_options.sizable && !view.maximized && m_state.show != show_state::minimized;
        view.menu_bar = view.maximized ? m_space.menu_bar : nkx::optional<nkx::rect>{};
        if (view.iconic) {
            // An icon at its place in the area
            // (shown in the area: a place read from a saved layout, or a slot of an area too small, stays as it is)
            const icon_slot_metrics im = painter.icon_slots(theme);
            const struct nk_rect a = m_space.fill ? static_cast<struct nk_rect>(*m_space.fill) : m_space.area;
            const nkx::point at = m_state.icon_at.value_or(nkx::point(0, 0));
            const float x = std::clamp(at.x, a.x, std::max(a.x, a.x + a.w - im.icon.w));
            const float y = std::clamp(at.y, a.y, std::max(a.y, a.y + a.h - im.icon.h));
            view.bounds = nk_rect(x + m_space.origin.x, y + m_space.origin.y, im.icon.w, im.icon.h);
            layout = lay_out_frame(painter, view, theme);
            return;
        }
        struct nk_rect b = m_state.bounds;
        if (view.maximized) {
            const struct nk_rect fill = m_space.fill ? static_cast<struct nk_rect>(*m_space.fill) : m_space.area;
            b = m_options.maximize_area ? *m_options.maximize_area
                : viewport_known(fill)   ? nkx::rect(fill)
                                         : m_state.bounds;
        }
        b.x += m_space.origin.x;
        b.y += m_space.origin.y;
        view.bounds = b;
        if (view.collapsed) {
            // The caption and the bottom border: the insets of the frame laid out whole
            view.collapsed = false;
            const frame_layout full = lay_out_frame(painter, view, theme);
            view.collapsed = true;
            const insets in = insets_of(full, b);
            view.bounds.h = in.top + in.bottom;
        }
        layout = lay_out_frame(painter, view, theme);
        if (m_options.menu_bar && !view.collapsed) {
            take_menu_bar(layout, menu_bar_height(m_ui));
        }
    }

    void frame_run::act(frame_part p) {
        switch (p) {
            case frame_part::close: m_state.closed = true; break;
            case frame_part::minimize: {
                // (on a frame minimized to its caption or an icon, the button restores it: no minimizing asked)
                const bool restores = m_state.show == show_state::minimized &&
                                      (m_options.minimize == on_minimize::collapse ||
                                       m_options.minimize == on_minimize::icon);
                m_state.minimize_requested = !restores;
                if (m_options.minimize == on_minimize::collapse) {
                    if (m_state.show == show_state::minimized) {
                        restore(m_state);
                    } else {
                        m_state.show = show_state::minimized;
                    }
                } else if (m_options.minimize == on_minimize::hide) {
                    m_state.show = show_state::hidden;
                } else if (m_options.minimize == on_minimize::icon) {
                    // An icon (a child's in its area, a window's on the desktop); an icon's own minimize
                    // button restores it, as a Windows 95 minimized bar's first button does
                    if (m_state.show == show_state::minimized) {
                        restore(m_state);
                    } else {
                        m_state.show = show_state::minimized;
                    }
                }
                break;
            }
            case frame_part::maximize:
                m_state.show = m_state.show == show_state::maximized ? show_state::normal : show_state::maximized;
                break;
            default: break;
        }
    }

    void frame_run::place(struct nk_rect r, bool move) noexcept {
        if (view.iconic) {
            // (an icon moves, in its area (the work area, for a desktop icon); it has no size)
            const struct nk_rect a = m_space.fill ? static_cast<struct nk_rect>(*m_space.fill) : m_space.area;
            m_state.icon_at = nkx::point(std::clamp(r.x, a.x, std::max(a.x, a.x + a.w - r.w)),
                                         std::clamp(r.y, a.y, std::max(a.y, a.y + a.h - r.h)));
            return;
        }
        if (move) {
            m_state.bounds.x = r.x;
            m_state.bounds.y = r.y;
        } else {
            m_state.bounds = r;
        }
    }

    struct nk_rect frame_run::local() const noexcept {
        const struct nk_rect b = view.bounds;
        return nk_rect(b.x - m_space.origin.x, b.y - m_space.origin.y, b.w, b.h);
    }

    void frame_run::input(bool over_above, bool blocked, const std::function<bool()>& active,
                          const std::function<void()>& activate) {
        nk_context* ctx = m_ctx;
        window_tracker& tr = internal::windows(m_ui);
        const window_options& options = m_options;
        window_state& state = m_state;
        const frame_layout& l = layout;
        const nk_hash mine = m_key;
        const struct nk_rect vp = m_space.area;
        const struct nk_vec2 p = ctx->input.mouse.pos;
        window_tracker::drag& d = tr.dragging();
        const frame_part part = over_above ? frame_part::none : hit_test(view, l, p);
        const bool mine_drag = d.kind != window_tracker::drag_kind::none && d.window == mine;
        using kind = window_tracker::drag_kind;
        const bool mouse_drag = d.kind == kind::move || d.kind == kind::size || d.kind == kind::button;
        if (mine_drag && mouse_drag && blocked) {
            // A modal came up over it: the drag is cancelled (an outline isn't applied, a live move or size goes
            // back, a held caption button isn't pressed), as a modal cancels a held press
            if (d.kind != window_tracker::drag_kind::button) {
                place(d.start, d.kind == window_tracker::drag_kind::move);
            }
            d = {};
        } else if (mine_drag) {
            d.origin = m_space.origin;
            d.clip = m_space.clip;
            const float dx = p.x - d.press.x, dy = p.y - d.press.y;
            switch (d.kind) {
                case window_tracker::drag_kind::move:
                case window_tracker::drag_kind::size: {
                    struct nk_rect r = d.kind == window_tracker::drag_kind::move
                                           ? nk_rect(d.start.x + dx, d.start.y + dy, d.start.w, d.start.h)
                                           : limited(sized(d.start, d.grip, dx, dy), options, d.grip);
                    if (view.iconic) {
                        // An icon follows the mouse; let go where it was pressed, it was a click: its system menu
                        const bool up = ctx->input.mouse.buttons[NK_BUTTON_LEFT].down == 0;
                        const bool moved = r.x != d.start.x || r.y != d.start.y;
                        d.current = r;
                        place(r, true);
                        if (up) {
                            d = {};
                            if (!moved) {
                                state.icon_clicked = true;
                                if (options.system_menu.empty()) {
                                    open_menu(m_ui, sys_title, m_menu_group);
                                } else {
                                    open_menu(m_ui, options.system_menu, options.system_menu_group); // the application's
                                }
                            }
                        }
                        break;
                    }
                    if (d.kind == window_tracker::drag_kind::move) {
                        r = kept_visible(snapped(r, options, m_space, tr, mine), caption_h, options, vp);
                    }
                    d.current = r;
                    const bool up = ctx->input.mouse.buttons[NK_BUTTON_LEFT].down == 0;
                    if (!d.outline || up) {
                        place(r, d.kind == window_tracker::drag_kind::move);
                    }
                    if (up) {
                        d = {};
                    }
                    break;
                }
                case window_tracker::drag_kind::button:
                    d.inside = inside(button_rect(l, d.grip), p);
                    if (ctx->input.mouse.buttons[NK_BUTTON_LEFT].down == 0) {
                        const frame_part b = d.inside ? d.grip : frame_part::none;
                        d = {};
                        act(b);
                    }
                    break;
                case window_tracker::drag_kind::keyboard_move:
                case window_tracker::drag_kind::keyboard_size: {
                    const bool moving = d.kind == window_tracker::drag_kind::keyboard_move;
                    if (blocked) {
                        // A modal came up over it: the keys are the modal's, the move is cancelled
                        place(d.start, moving);
                        d = {};
                        break;
                    }
                    const float step = 8;
                    float kx = 0, ky = 0;
                    if (take_own_key(m_ui, key::left)) kx -= step;
                    if (take_own_key(m_ui, key::right)) kx += step;
                    if (take_own_key(m_ui, key::up)) ky -= step;
                    if (take_own_key(m_ui, key::down)) ky += step;
                    struct nk_rect r = d.current;
                    if (d.kind == window_tracker::drag_kind::keyboard_move) {
                        kx += p.x - d.last_mouse.x;
                        ky += p.y - d.last_mouse.y;
                        r.x += kx;
                        r.y += ky;
                        r = kept_visible(r, caption_h, options, vp);
                    } else {
                        if (d.grip == frame_part::none && (kx != 0 || ky != 0)) {
                            d.grip = kx < 0 ? frame_part::left : kx > 0 ? frame_part::right
                                   : ky < 0 ? frame_part::top : frame_part::bottom;
                        }
                        r = limited(sized(r, d.grip, kx, ky), options, d.grip);
                    }
                    d.last_mouse = p;
                    d.current = r;
                    if (!d.outline) {
                        place(r, moving);
                    }
                    if (tr.cancelled()) {
                        place(d.start, moving);
                        d = {};
                    } else if (take_own_key(m_ui, key::enter) || pressed(ctx, NK_BUTTON_LEFT)) {
                        place(r, moving);
                        d = {};
                    }
                    break;
                }
                default: break;
            }
        } else if (d.kind == window_tracker::drag_kind::none && part != frame_part::none &&
                   (pressed(ctx, NK_BUTTON_LEFT) || pressed(ctx, NK_BUTTON_RIGHT))) {
            activate();
            // (on the frame, a left press is the frame's: not its body's, which a maximize may move under the mouse)
            took_press = part != frame_part::client && pressed(ctx, NK_BUTTON_LEFT);
            if (pressed(ctx, NK_BUTTON_LEFT) && view.iconic && part == frame_part::system_box) {
                // An icon: a double click restores it, a press drags it (a click opens its menu: above); its caption
                // buttons, if the painter gives it any (a Windows 95 minimized bar), are pressed as a frame's
                if (pressed(ctx, NK_BUTTON_DOUBLE)) {
                    restore(state);
                } else {
                    d = {.kind = window_tracker::drag_kind::move, .window = mine, .grip = frame_part::system_box,
                         .start = local(), .press = p, .current = local(), .origin = m_space.origin,
                         .clip = m_space.clip};
                }
            } else if (pressed(ctx, NK_BUTTON_LEFT)) {
                switch (part) {
                    case frame_part::close:
                    case frame_part::minimize:
                    case frame_part::maximize:
                        d = {.kind = window_tracker::drag_kind::button, .window = mine, .grip = part,
                             .start = local(), .press = p, .current = local(), .origin = m_space.origin,
                             .clip = m_space.clip, .inside = true};
                        break;
                    case frame_part::caption:
                        // (a double click restores a collapsed window, as on an icon; else maximizes)
                        if (pressed(ctx, NK_BUTTON_DOUBLE) && view.collapsed) {
                            restore(state);
                        } else if (pressed(ctx, NK_BUTTON_DOUBLE) && has(options.buttons, caption_buttons::maximize)) {
                            act(frame_part::maximize);
                        } else if (options.movable && !view.maximized) {
                            d = {.kind = window_tracker::drag_kind::move, .window = mine, .start = local(),
                                 .press = p, .current = local(), .origin = m_space.origin, .clip = m_space.clip,
                                 .outline = options.move == move_mode::outline};
                        }
                        break;
                    case frame_part::client:
                        if (options.kind == frame_kind::none && options.drag_area && options.movable) {
                            struct nk_rect a = *options.drag_area;
                            a.x += view.bounds.x;
                            a.y += view.bounds.y;
                            if (inside(a, p)) {
                                d = {.kind = window_tracker::drag_kind::move, .window = mine, .start = local(),
                                     .press = p, .current = local(), .origin = m_space.origin, .clip = m_space.clip,
                                     .outline = options.move == move_mode::outline};
                            }
                        }
                        break;
                    default:
                        if (is_sizing(part)) {
                            d = {.kind = window_tracker::drag_kind::size, .window = mine, .grip = part,
                                 .start = local(), .press = p, .current = local(), .origin = m_space.origin,
                                 .clip = m_space.clip,
                                 .outline = options.move == move_mode::outline};
                        }
                        break;
                }
            }
        }
        // The cursor: the drag's, else the part under the mouse
        const window_tracker::drag& now = tr.dragging();
        if (now.kind != window_tracker::drag_kind::none && now.window == mine) {
            if (now.kind == window_tracker::drag_kind::size || now.kind == window_tracker::drag_kind::keyboard_size) {
                tr.set_cursor(cursor_for(now.grip));
            }
        } else if (part != frame_part::none) {
            tr.set_cursor(cursor_for(part));
        }
        view.hovered = part;
        view.pressed = now.kind == window_tracker::drag_kind::button && now.window == mine && now.inside
                           ? now.grip
                           : frame_part::none;

        // (a click ending a keyboard move or size is the frame's too, as Windows eats it)
        took_press = took_press || (mine_drag && pressed(ctx, NK_BUTTON_LEFT));
        // Alt+F4 closes the active window (a child: Ctrl+F4)
        if (options.close_keys && has(options.buttons, caption_buttons::close) && active() &&
            take_key(m_ui, m_close_key)) {
            state.closed = true;
        }
    }

    bool frame_run::system_menu_open() const {
        // (in its group: a maximized child's is the menu bar's; an icon's opens on a click, with or without a box)
        const window_options& o = m_options;
        return (o.system_box || view.iconic) && (!o.system_menu.empty()
                                                     ? is_menu_lit(m_ui, o.system_menu, o.system_menu_group)
                                                     : is_menu_open(m_ui, sys_title, m_menu_group));
    }

    bool system_command_enabled(const window_state& state, const window_options& options, system_command command,
                                bool next) noexcept {
        const bool normal = state.show == show_state::normal;
        switch (command) {
            case system_command::restore: return !normal;
            case system_command::move: return options.movable && state.show != show_state::maximized; // (an icon too)
            case system_command::size: return options.sizable && normal;
            case system_command::minimize:
                return has(options.buttons, caption_buttons::minimize) && state.show != show_state::minimized;
            case system_command::maximize:
                return has(options.buttons, caption_buttons::maximize) && state.show != show_state::maximized;
            case system_command::close: return has(options.buttons, caption_buttons::close);
            case system_command::next: return next;
            case system_command::none: return true;
        }
        return false;
    }

    void frame_run::system_menu(nk_hash window) {
        context& ui = m_ui;
        nk_context* ctx = m_ctx;
        window_tracker& tr = internal::windows(ui);
        const window_options& options = m_options;
        window_state& state = m_state;
        const frame_layout& l = layout;
        if ((!options.system_box && !view.iconic) || !options.system_menu.empty() || l.system_box.w <= 0) {
            return;
        }
        // The items: the application's, else the toolkit's (a dialog's: only Move and Close; a child's: Next)
        const bool dialog = options.kind == frame_kind::dialog;
        const std::string close_text = "&Close\t" + std::string(m_close_label);
        std::vector<system_menu_item> own;
        std::span<const system_menu_item> items = options.system_menu_items;
        if (items.empty()) {
            using enum system_command;
            if (!dialog) {
                own.push_back({.text = "&Restore", .command = restore});
            }
            own.push_back({.text = "&Move", .command = move});
            if (!dialog) {
                own.push_back({.text = "&Size", .command = size});
                own.push_back({.text = "Mi&nimize", .command = minimize});
                own.push_back({.text = "Ma&ximize", .command = maximize});
            }
            own.push_back({.separator = true});
            own.push_back({.text = close_text, .command = system_command::close});
            if (child_menu) {
                // A child's: the next one, as USER's MDI child menu has
                own.push_back({.separator = true});
                own.push_back({.text = "Nex&t\tCtrl+F6", .command = next});
            }
            items = own;
        }
        const auto run = [&](const system_menu_item& item) {
            switch (item.command) {
                case system_command::restore: nkx::ui::restore(state); break;
                case system_command::move:
                case system_command::size:
                    tr.dragging() = {.kind = item.command == system_command::move ? window_tracker::drag_kind::keyboard_move
                                                                                  : window_tracker::drag_kind::keyboard_size,
                                     .window = window, .start = local(), .press = ctx->input.mouse.pos,
                                     .current = local(), .origin = m_space.origin, .clip = m_space.clip,
                                     .outline = options.move == move_mode::outline,
                                     .last_mouse = ctx->input.mouse.pos};
                    break;
                case system_command::minimize: act(frame_part::minimize); break;
                case system_command::maximize: act(frame_part::maximize); break;
                case system_command::close: state.closed = true; break;
                case system_command::next: next_chosen = true; break;
                case system_command::none: state.menu_command = item.id; break;
            }
        };
        // (below the caption; a maximized child's, below the box; an icon's, at its place: its left, below it or
        // above it. An icon's opens on a click: input)
        const struct nk_rect at = view.iconic ? static_cast<struct nk_rect>(view.bounds) : static_cast<struct nk_rect>(l.system_box);
        const float below = l.caption.h > 0 ? l.caption.y + l.caption.h : at.y + at.h;
        nkx_ui_menu_at(ui, sys_title, l.system_box,
                       {.group = m_menu_group,
                        .below = nk_vec2(at.x, below),
                        .above_y = at.y,
                        .opens_on_press = !view.iconic,
                        .system_box = true}) {
            for (const system_menu_item& item : items) {
                if (item.separator) {
                    menu_separator(ui);
                    continue;
                }
                const bool enabled = !item.disabled && system_command_enabled(state, options, item.command,
                                                                              child_menu && next_enabled);
                if (menu_item(ui, item.text, {.disabled = !enabled, .checked = false, .radio = false})) {
                    run(item);
                }
            }
        }
        // A double click on the box closes; on an icon (its menu opened by the first click) it restores
        if (menu_double_clicked(ui, sys_title, m_menu_group)) {
            if (view.iconic) {
                nkx::ui::restore(state);
            } else if (has(options.buttons, caption_buttons::close)) {
                state.closed = true;
            }
        }
    }

    frame_begin begin_window_frame(context& ui, std::string_view name, window_state& state,
                                   const window_options& options, open_form form) {
        nk_context* ctx = ui.native();
        frame_begin out{};
        DEBUG_ENFORCE(ctx->current == nullptr && "nkx_ui_window belongs at the frame's top level");
        if (ctx->current != nullptr) {
            return out;
        }
        window_tracker& tr = internal::windows(ui);
        popup_layer& layer = internal::layer(ui);
        state.closed = state.minimize_requested = state.show_changed = state.activated = false; // (hidden too)
        state.menu_command.reset();

        const std::string wname(name);
        struct nk_window* win = nk_window_find(ctx, wname.c_str());
        // A window of the application's (not a dialog, nor a bar) for window_list, as it is when its frame is done;
        // closed by its frame, off the list in that frame
        const auto list_me = [&] {
            if (options.kind == frame_kind::window) {
                const nk_hash key = nk_murmur_hash(name.data(), static_cast<int>(name.size()), NK_WINDOW_TITLE);
                if (state.closed || form == open_form::closed) {
                    tr.unlist(key);
                } else {
                    tr.list(key, name, options.title.empty() ? name : options.title, options.icon, state.show,
                            ui.frame_number());
                }
            }
        };
        const bool iconic = state.show == show_state::minimized && options.minimize == on_minimize::icon;
        const bool hide = state.show == show_state::hidden || (state.show == show_state::minimized &&
                                                               options.minimize != on_minimize::collapse && !iconic);
        if (hide) {
            list_me();
            if (win == nullptr) {
                return out; // nothing to keep
            }
            nk_window_show(ctx, wname.c_str(), NK_HIDDEN);
            if (ctx->active == win) {
                // nk_clear drops a hidden window that is the active one from the window list (its state is lost).
                // Another shown window becomes Nuklear's active one, the topmost: without an active window, Nuklear
                // would make the next window begun both the active one and the list's end, cutting the list short
                ctx->active = nullptr;
                for (struct nk_window* w = ctx->end; w != nullptr; w = w->prev) {
                    if (w != win && (w->flags & NK_WINDOW_HIDDEN) == 0) {
                        ctx->active = w;
                        break;
                    }
                }
            }
            (void)nk_begin(ctx, wname.c_str(), win->bounds, NK_WINDOW_NO_SCROLLBAR); // kept alive, with its state
            out.begun = true;
            return out;
        }
        const bool shown_again = win != nullptr && (win->flags & NK_WINDOW_HIDDEN) != 0;
        if (shown_again) {
            nk_window_show(ctx, wname.c_str(), NK_SHOWN);
        }
        const nk_hash nuklear_name = win != nullptr ? win->name
                                                    : nk_murmur_hash(wname.c_str(), static_cast<int>(wname.size()),
                                                                     NK_WINDOW_TITLE);
        if (tr.pending_activation() == nuklear_name) {
            // Activated while hidden, or before it was built, shown now: the active one, in front
            tr.set_pending_activation(0);
            tr.set_active(nuklear_name);
            tr.set_requested_active(nuklear_name);
            if (win != nullptr) {
                nk_window_set_focus(ctx, wname.c_str());
            }
        }

        const nk_hash mine = win != nullptr ? win->name : 0;
        const nk_hash top_modal = layer.top_modal_window();
        const window_painter& painter = ui.current_window_painter();
        const resolved_theme theme = ui.current_theme();
        if (iconic) {
            place_icon(ui, painter.icon_slots(theme), state, mine);
        }
        frame_run run(ui, name, state, options, mine, frame_space{.area = ui.viewport(), .fill = ui.work_area()});
        if (options.menu_bar && state.show != show_state::minimized) {
            // (its system menu is its menu bar's: Left and Right go between them)
            run.set_menu_group(options.menu_group.empty() ? name : options.menu_group);
        }

        // ---- The mouse and keys on the frame (an existing window: a new one has had no input yet)
        if (win != nullptr) {
            const struct nk_vec2 p = ctx->input.mouse.pos;
            // (nothing over it there: a window above, its own open core popup)
            const struct nk_window* own_popup = open_popup_of(win);
            const bool over = covered_above(ctx, win, p) || (own_popup != nullptr && inside(own_popup->bounds, p));
            // (each hook captures one pointer: std::function keeps it without allocating)
            struct hooks {
                window_tracker& tr;
                window_state& state;
                nk_hash mine, top_modal;
            } h{tr, state, mine, top_modal};
            run.input(over || (tr.press_eaten() && tr.dragging().window != mine), top_modal != 0 && top_modal != mine,
                      [hp = &h]() { return (hp->top_modal != 0 ? hp->top_modal : hp->tr.active()) == hp->mine; },
                      [hp = &h]() {
                          if (hp->mine != 0 && (hp->top_modal == 0 || hp->top_modal == hp->mine) &&
                              hp->tr.active() != hp->mine) {
                              hp->tr.set_active(hp->mine);
                              hp->state.activated = true;
                          }
                      });
        }

        // ---- Where it is now (minimized to an icon this frame: its slot now)
        if (state.show == show_state::minimized && options.minimize == on_minimize::icon) {
            place_icon(ui, painter.icon_slots(theme), state, mine);
        }
        run.lay_out();
        frame_view& view = run.view;
        const frame_layout& l = run.layout;
        view.system_menu_open = run.system_menu_open();
        const insets in = insets_of(l, view.bounds);
        const struct nk_vec2 pad = options.padding.value_or(ctx->style.window.padding);

        // Nuklear's header reserves the caption (its background hidden), the padding the side borders
        // (set directly and restored after nk_end, never on Nuklear's fixed-depth style stacks)
        tr.save_frame_style(ctx);
        const float fh = ctx->style.font != nullptr ? ctx->style.font->height : 0.0f;
        ctx->style.window.padding = nk_vec2(in.left + pad.x, pad.y);
        ctx->style.window.header.padding = nk_vec2(ctx->style.window.header.padding.x, (in.top - fh) / 2);
        ctx->style.window.header.label_padding = nk_vec2(ctx->style.window.header.label_padding.x, 0);
        ctx->style.window.header.normal = nk_style_item_hide();
        ctx->style.window.header.hover = nk_style_item_hide();
        ctx->style.window.header.active = nk_style_item_hide();
        nk_flags flags = options.scrollbars ? 0 : NK_WINDOW_NO_SCROLLBAR;
        if (in.top > 0) {
            flags |= NK_WINDOW_TITLE;
        }
        // An icon: no body, nothing of Nuklear's drawn; the window takes the icon and the parts the mouse
        // takes (its box, any caption buttons the painter gives it)
        struct nk_rect bounds = view.bounds;
        if (view.iconic) {
            flags = NK_WINDOW_NO_SCROLLBAR;
            ctx->style.window.padding = nk_vec2(0, 0);
            ctx->style.window.fixed_background = nk_style_item_hide();
            for (const nkx::rect& part : {l.system_box, l.close, l.minimize, l.maximize}) {
                if (part.w > 0 && part.h > 0) {
                    const float x0 = std::min(bounds.x, part.x), y0 = std::min(bounds.y, part.y);
                    bounds = nk_rect(x0, y0, std::max(bounds.x + bounds.w, part.x + part.w) - x0,
                                     std::max(bounds.y + bounds.h, part.y + part.h) - y0);
                }
            }
        }
        if (win != nullptr) {
            nk_window_set_bounds(ctx, wname.c_str(), bounds);
        }
        const bool open = nk_begin_titled(ctx, wname.c_str(), "", bounds, flags) != 0;
        out.begun = true;
        out.pushed = true;
        struct nk_window* w = ctx->current;
        if (win == nullptr && w != nullptr) {
            // A new window comes up active (on top, as Nuklear puts it), unless another was activated this frame
            const bool takes = top_modal == 0 && (tr.requested_active() == 0 || tr.requested_active() == w->name);
            if (takes) {
                tr.set_active(w->name);
                state.activated = true;
            } else if (top_modal == 0) {
                // (it comes up under the one activated: that one stays in front)
                for (struct nk_window* other = ctx->begin; other != nullptr; other = other->next) {
                    if (other != w && other->name == tr.requested_active() && (other->flags & NK_WINDOW_HIDDEN) == 0) {
                        raise_window(ctx, other);
                        break;
                    }
                }
            }
            view.active = takes;
        } else {
            view.active = top_modal != 0 ? mine == top_modal : mine == tr.active();
        }
        if (w != nullptr && (win == nullptr || form == open_form::reopened) && !options.initial_focus.empty()) {
            // First shown, or shown again by its open flag: that control's the keyboard's (restored from hidden or
            // minimized, the keyboard is where it was). Come up inactive (another activated this frame, a
            // modal open), it is what the window gives the focus to once it has the keyboard
            const std::uint64_t key = focus_key(ui, options.initial_focus);
            if (view.active) {
                internal::keyboard_of(ui).focus(ui, w->name, key);
            } else {
                internal::keyboard_of(ui).remember(w->name, key);
            }
        }
        if (w != nullptr && tr.active() == w->name && tr.reported_active() != w->name) {
            // It became the active one, whatever made it so (a press, activate_window, the one before going)
            state.activated = true;
            tr.set_reported_active(w->name);
        }
        if (w != nullptr) {
            if (options.on_top) {
                tr.add_layered(w->name, true, true);
            }
            if (view.active && top_modal == 0 && tr.under_layered_only(w)) {
                // The active window takes input though bars are above it (not where they cover it)
                tr.unmark_covered(ctx, w);
            }
            if (run.took_press) {
                tr.frame_took_press(w->name);
            }
            // (an eaten press: hidden from every body but the one whose move or size it ends, a child's included)
            const bool eaten_here = tr.press_eaten() && tr.native_of(tr.dragging().window) != w->name;
            if (tr.frame_holds_press(w->name) || eaten_here) {
                tr.hide_press(ctx); // the frame's press: not its body's, until it ends
            }
        }
        if (w != nullptr && w->layout != nullptr) {
            // The client area ends above the bottom border
            struct nk_panel* panel = w->layout;
            const float bottom = l.client.y + l.client.h;
            panel->bounds.h = std::max(0.0f, std::min(panel->bounds.h, bottom - panel->bounds.y));
            panel->clip.h = std::max(0.0f, std::min(panel->clip.h, bottom - panel->clip.y));
            nk_push_scissor(&w->buffer, panel->clip);

            const nkx::canvas c(ui.ref());
            {
                // (an icon's title goes below it, as wide as the painter makes it)
                const auto clip = c.clip(view.iconic ? ui.viewport() : nkx::rect(view.bounds));
                paint_frame(painter, c, view, l, theme);
            }
            internal::building(ui).frame_name.assign(name); // (a menu bar's default group)
            if (options.menu_bar && !view.collapsed && !view.iconic) {
                // The body's nkx_ui_menubar and MDI area default to the row
                building_scopes& b = internal::building(ui);
                b.frame_menu_bar = l.menu_bar;
                b.frame_menu_group.assign(options.menu_group.empty() ? name : options.menu_group);
            }
            tr.add({.window = w->name, .bounds = view.bounds, .system_box = l.system_box,
                    .outline = options.move == move_mode::outline, .sizable = view.sizable,
                    .movable = options.movable, .maximized = state.show == show_state::maximized,
                    .iconic = view.iconic, .layout = l});

            // The system menu (unless the application has its own)
            run.system_menu(w->name);
        }
        out.shown = open && !view.collapsed && !view.iconic;
        out.bounds = view.bounds;
        list_me();
        return out;
    }

    void end_window_frame(context& ui, const frame_begin& begun) {
        nk_context* ctx = ui.native();
        internal::building(ui).frame_menu_bar.reset();
        internal::building(ui).frame_name.clear();
        if (begun.begun) {
            nk_end(ctx);
        }
        internal::windows(ui).unmask_covered(ctx);
        if (begun.pushed) {
            internal::windows(ui).restore_frame_style(ctx);
        }
    }

    // --------------------------------------------------------------------------------------------- the scope

    window_state& window_state_of(context& ui, std::string_view name) {
        return ui.keep<window_state>("##nkx.window." + std::string(name));
    }

    framed_window::framed_window(context& ui, std::string_view name, window_state& state, const window_options& options)
        : m_ui(ui) {
        begin(name, state, options);
    }

    framed_window::framed_window(context& ui, std::string_view name, const window_options& options)
        : m_ui(ui) {
        begin(name, window_state_of(ui, name), options);
    }

    framed_window::framed_window(context& ui, std::string_view name, bool& open, window_state& state,
                                 const window_options& options)
        : m_ui(ui) {
        begin_open(name, open, state, options);
    }

    framed_window::framed_window(context& ui, std::string_view name, bool& open, const window_options& options)
        : m_ui(ui) {
        begin_open(name, open, window_state_of(ui, name), options);
    }

    void framed_window::begin_open(std::string_view name, bool& open, window_state& state,
                                   const window_options& options) {
        const nk_hash key = nk_murmur_hash(name.data(), static_cast<int>(name.size()), NK_WINDOW_TITLE);
        const bool reopened = internal::windows(m_ui).flag_hidden(key, !open) && open;
        if (reopened) {
            activate_window(m_ui, name); // (as a new window: active, on top)
        }
        const auto begin_as = [&](open_form form) {
            const frame_begin b = begin_window_frame(m_ui, name, state, options, form);
            m_begun = b.begun;
            m_pushed = b.pushed;
            m_shown = b.shown;
        };
        if (!open) {
            // Hidden, its state kept (its show too: shown again as it was), not a window of window_list's
            const show_state shown = state.show;
            state.show = show_state::hidden;
            begin_as(open_form::closed);
            state.show = shown;
            return;
        }
        begin_as(reopened ? open_form::reopened : open_form::none);
        if (state.closed) {
            open = false; // (its close: hidden from the next frame)
        }
    }

    void framed_window::begin(std::string_view name, window_state& state, const window_options& options) {
        const frame_begin b = begin_window_frame(m_ui, name, state, options);
        m_begun = b.begun;
        m_pushed = b.pushed;
        m_shown = b.shown;
    }

    framed_window::~framed_window() {
        end_window_frame(m_ui, frame_begin{.begun = m_begun, .pushed = m_pushed, .shown = m_shown, .bounds = {}});
    }

    // ------------------------------------------------------------------------------------------------ bars

    bar_window::bar_window(context& ui, std::string_view name, nkx::rect bounds_arg, const bar_options& options)
        : m_ui(ui) {
        const struct nk_rect bounds = bounds_arg;
        nk_context* ctx = ui.native();
        DEBUG_ENFORCE(ctx->current == nullptr && "nkx_ui_bar belongs at the frame's top level");
        if (ctx->current != nullptr) {
            return;
        }
        const std::string wname(name);
        nk_window_set_bounds(ctx, wname.c_str(), bounds);
        nk_flags flags = NK_WINDOW_NO_SCROLLBAR;
        if (!options.input) {
            flags |= NK_WINDOW_NO_INPUT;
        }
        m_begun = true;
        m_shown = nk_begin(ctx, wname.c_str(), bounds, flags) != 0;
        struct nk_window* w = ctx->current;
        if (w == nullptr) {
            return;
        }
        window_tracker& tr = internal::windows(ui);
        tr.add_layered(w->name, options.on_top, options.activates);
        if (options.on_top && options.input && internal::layer(ui).top_modal_window() == 0 && tr.under_layered_only(w)) {
            // On top, it takes input though another bar is above it (not where that covers it)
            tr.unmark_covered(ctx, w);
        }
    }

    bar_window::~bar_window() {
        if (m_begun) {
            nk_end(m_ui.native());
            internal::windows(m_ui).unmask_covered(m_ui.native());
        }
    }
}
