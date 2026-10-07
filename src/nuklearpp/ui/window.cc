/**
 * @file window.cc
 * @brief Framed windows: the frame's behavior, the default window painter
 */

#include <nuklearpp/ui/window.hh>

#include <nuklearpp/ui/keyboard.hh>
#include <nuklearpp/ui/menu.hh>

#include "keyboard_state.hh"
#include "popup_layer.hh"
#include "window_frame.hh"
#include "window_tracker.hh"

#include <algorithm>
#include <cmath>
#include <string>

namespace nkx::ui {
    namespace {
        [[nodiscard]] bool inside(const struct nk_rect& r, struct nk_vec2 p) noexcept {
            return r.w > 0 && r.h > 0 && p.x >= r.x && p.x < r.x + r.w && p.y >= r.y && p.y < r.y + r.h;
        }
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

        [[nodiscard]] insets insets_of(const window_layout& l, const struct nk_rect& b) noexcept {
            return {l.client.x - b.x, l.client.y - b.y, (b.x + b.w) - (l.client.x + l.client.w),
                    (b.y + b.h) - (l.client.y + l.client.h)};
        }

        [[nodiscard]] bool viewport_known(const struct nk_rect& vp) noexcept {
            return vp.w < 1.0e5f && vp.h < 1.0e5f;
        }

        /// A rectangle of the minimum and maximum sizes
        [[nodiscard]] struct nk_rect limited(struct nk_rect r, const window_options& o, frame_part grip) {
            const float min_w = o.min_size.x, min_h = o.min_size.y;
            const float max_w = o.max_size.x > 0 ? o.max_size.x : 1.0e9f;
            const float max_h = o.max_size.y > 0 ? o.max_size.y : 1.0e9f;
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
        [[nodiscard]] struct nk_rect snapped(struct nk_rect r, const window_options& o, const struct nk_rect& vp,
                                             const window_tracker& tr, nk_hash self) {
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
                if (w.window != self) {
                    against(w.bounds, true);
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


        [[nodiscard]] struct nk_rect button_rect(const window_layout& l, frame_part p) noexcept {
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

    window_layout window_painter::lay_out(const window_view& v, const resolved_theme&) const {
        const struct nk_rect b = v.bounds;
        window_layout l{};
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
        auto place = [&](struct nk_rect& slot) {
            right -= bs;
            slot = nk_rect(right, l.caption.y + 2, bs, bs);
            right -= 2;
        };
        if (has(v.buttons, caption::close)) {
            place(l.close);
        }
        if (has(v.buttons, caption::maximize)) {
            place(l.maximize);
        }
        if (has(v.buttons, caption::minimize)) {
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

    void window_painter::frame(const nkx::canvas& c, const window_view& v, const window_layout& l,
                               const resolved_theme& t) const {
        if (v.kind == frame_kind::none) {
            return;
        }
        const struct nk_color bar = v.active ? t.caption_active : t.caption_inactive;
        const struct nk_color text = v.active ? t.caption_text : t.caption_text_inactive;
        if (v.sizable) {
            // The sizing band in the caption's color, then the frame's line
            c.fill_rect(v.bounds, bar);
        }
        c.stroke_rect(v.bounds, t.frame);
        c.fill_rect(l.caption, bar);
        draw_text(c, v.font, l.title, v.title, text);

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
                    c.line(nk_vec2(x0, y0), nk_vec2(x1, y1), text, 1.5f);
                    c.line(nk_vec2(x0, y1), nk_vec2(x1, y0), text, 1.5f);
                    break;
                case frame_part::minimize: c.line(nk_vec2(x0, y1), nk_vec2(x1, y1), text, 1.5f); break;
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
                    const struct nk_color fill = v.system_open ? nk_rgb_factor(bar, 0.7f) : bar;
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

    void window_painter::outline(const nkx::canvas& c, struct nk_rect bounds, const resolved_theme& t) const {
        c.stroke_rect(bounds, t.frame, {.thickness = 2, .rounding = 0});
    }

    const window_painter& default_window_painter() {
        static const window_painter painter;
        return painter;
    }

    void set_window_painter(context& ui, const window_painter* painter) {
        ui.set_window_painter(painter);
    }

    frame_part hit_test(const window_view& v, const window_layout& l, struct nk_vec2 p) {
        const struct nk_rect b = v.bounds;
        if (!inside(b, p)) {
            return frame_part::none;
        }
        if (v.system_box && inside(l.system_box, p)) {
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
        if (inside(l.client, p)) {
            return frame_part::client;
        }
        return frame_part::frame;
    }

    struct nk_vec2 outer_size(const context& ui, any_size client_arg, const window_options& options) {
        const struct nk_vec2 client = client_arg.value;
        window_view v{};
        v.bounds = nk_rect(0, 0, 1000, 1000);
        v.kind = options.kind;
        v.buttons = options.buttons;
        v.system_box = options.system_box;
        v.sizable = options.sizable;
        v.font = ui.native()->style.font;
        const window_layout l = ui.current_window_painter().lay_out(v, ui.current_theme());
        const insets in = insets_of(l, v.bounds);
        return nk_vec2(client.x + in.left + in.right, client.y + in.top + in.bottom);
    }

    // ------------------------------------------------------------------------------------- activation, cursor

    bool is_active(const context& ui, std::string_view name) {
        const std::string n(name);
        const struct nk_window* w = nk_window_find(ui.native(), n.c_str());
        if (w == nullptr) {
            return false;
        }
        const nk_hash top = ui.layer().top_modal_window();
        return top != 0 ? w->name == top : w->name == ui.windows().active();
    }

    void activate(context& ui, std::string_view name) {
        const std::string n(name);
        if (const struct nk_window* w = nk_window_find(ui.native(), n.c_str())) {
            ui.windows().set_active(w->name);
            nk_window_set_focus(ui.native(), n.c_str());
        }
    }

    bool blocked_by_modal(const context& ui, std::string_view name) {
        const std::string n(name);
        return under_modal(ui, nk_window_find(ui.native(), n.c_str()));
    }

    bool covered(const context& ui, std::string_view name, any_point p_arg) {
        const struct nk_vec2 p = p_arg.value;
        const std::string n(name);
        const struct nk_window* w = nk_window_find(ui.native(), n.c_str());
        return w != nullptr && covered_above(ui.native(), w, p);
    }

    void begin_keyboard_move(context& ui, std::string_view name, bool size) {
        const std::string n(name);
        const struct nk_window* w = nk_window_find(ui.native(), n.c_str());
        window_tracker& tr = ui.windows();
        const window_tracker::record* r = w != nullptr ? tr.find(w->name) : nullptr;
        if (r == nullptr || (size && !r->sizable)) {
            return;
        }
        const struct nk_vec2 p = ui.native()->input.mouse.pos;
        tr.dragging() = {.kind = size ? window_tracker::drag_kind::keyboard_size : window_tracker::drag_kind::keyboard_move,
                         .window = w->name, .start = r->bounds, .press = p, .current = r->bounds,
                         .outline = r->outline, .last_mouse = p};
    }

    struct nk_rect window_system_box(const context& ui, std::string_view name) {
        const std::string n(name);
        const struct nk_window* w = nk_window_find(ui.native(), n.c_str());
        const window_tracker::record* r = w != nullptr ? ui.windows().find(w->name) : nullptr;
        return r != nullptr ? r->system_box : nk_rect(0, 0, 0, 0);
    }

    cursor_shape cursor_hint(const context& ui) {
        return ui.windows().cursor();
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

    const struct nk_window* building_window(const nk_context* ctx) noexcept {
        const struct nk_window* w = ctx->current;
        while (w != nullptr && w->parent != nullptr) {
            w = w->parent;
        }
        return w;
    }

    bool hits(const nk_context* ctx, struct nk_rect r, struct nk_vec2 p) noexcept {
        const struct nk_window* win = building_window(ctx);
        if (win == nullptr || ctx->current->layout == nullptr || (win->flags & NK_WINDOW_NO_INPUT) != 0) {
            return false;
        }
        // The building window's own open popup takes its mouse: nothing outside the popup is hit while it is open
        // (a press outside closes a drop-down list and goes nowhere else, as in Windows; a blocking popup stays)
        // (§17.8)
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
        // A drag held from a press in this window keeps the mouse it captured, under a bar too (§17.1): neither the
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
        m_prev_layered.swap(m_layered);
        m_layered.clear();
        m_cursor = cursor_shape::arrow;
        m_cancelled = false;
        const auto known = [&](nk_hash w) {
            return std::ranges::any_of(m_prev_frames, [&](const record& r) { return r.window == w; });
        };
        if (m_drag.kind != drag_kind::none && !known(m_drag.window)) {
            m_drag = {};
        }
        if ((m_drag.kind == drag_kind::keyboard_move || m_drag.kind == drag_kind::keyboard_size) &&
            ui.keys().take(key::escape)) {
            m_cancelled = true;
        }
        // A press on another window (not the desktop's, not a toolkit popup, not a bar that doesn't activate) leaves
        // no framed window active
        const nk_context* ctx = ui.native();
        const struct nk_mouse_button& left = ctx->input.mouse.buttons[NK_BUTTON_LEFT];
        // The window a left press begins in keeps the mouse until the release, that frame included (§17.5): only the
        // release of a press held last frame (a press and its release in one frame capture nothing)
        if (left.down == 0) {
            if (!(m_capture_held && left.clicked == 1)) {
                m_capture = 0;
            }
        } else if (left.clicked != 0) {
            const struct nk_window* at_press = window_at(ctx, ctx->input.mouse.pos);
            m_capture = at_press != nullptr ? at_press->name : 0;
        }
        m_capture_held = left.down != 0;
        const struct nk_mouse_button& right = ctx->input.mouse.buttons[NK_BUTTON_RIGHT];
        if (m_drag.kind == drag_kind::none && ((left.clicked != 0 && left.down) || (right.clicked != 0 && right.down))) {
            const struct nk_window* top = window_at(ctx, ctx->input.mouse.pos);
            if (top != nullptr && (top->flags & (static_cast<nk_flags>(NK_WINDOW_NO_INPUT) | NK_WINDOW_BACKGROUND)) == 0 &&
                !known(top->name) && activates(top->name) && !ui.layer().popup_window(top->name) &&
                ui.layer().allowed(ctx->input.mouse.pos)) { // (not a press a modal blocks)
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
        const bool drags = m_drag.kind == drag_kind::move || m_drag.kind == drag_kind::size ||
                           m_drag.kind == drag_kind::keyboard_move || m_drag.kind == drag_kind::keyboard_size;
        if (!drags || !m_drag.outline || same(m_drag.current, m_drag.start)) {
            return;
        }
        nk_context* ctx = ui.native();
        const char* name = "##nkx.window.outline";
        nk_window_set_bounds(ctx, name, m_drag.current);
        nk_window_set_focus(ctx, name);
        nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(0, 0));
        nk_style_push_float(ctx, &ctx->style.window.border, 0.0f);
        nk_style_push_style_item(ctx, &ctx->style.window.fixed_background, nk_style_item_hide());
        if (nk_begin(ctx, name, m_drag.current, NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_NO_INPUT) != 0) {
            const nkx::canvas c(ui.ref());
            const auto clip = c.clip(m_drag.current);
            ui.current_window_painter().outline(c, m_drag.current, ui.current_theme());
        }
        nk_end(ctx);
        nk_style_pop_style_item(ctx);
        nk_style_pop_float(ctx);
        nk_style_pop_vec2(ctx);
    }

    // -------------------------------------------------------------------------------------------- the frame

    frame_begin begin_window_frame(context& ui, std::string_view name, window_state& state,
                                   const window_options& options) {
        nk_context* ctx = ui.native();
        frame_begin out{};
        DEBUG_ENFORCE(ctx->current == nullptr && "nkx_ui_window belongs at the frame's top level");
        if (ctx->current != nullptr) {
            return out;
        }
        window_tracker& tr = ui.windows();
        popup_layer& layer = ui.layer();
        state.closed = state.minimize_pressed = state.maximize_pressed = state.activated = false;

        const std::string wname(name);
        struct nk_window* win = nk_window_find(ctx, wname.c_str());
        const bool hide = state.show == show_state::hidden ||
                          (state.show == show_state::minimized && options.minimize != on_minimize::collapse);
        if (hide) {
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
        if (win != nullptr && (win->flags & NK_WINDOW_HIDDEN) != 0) {
            nk_window_show(ctx, wname.c_str(), NK_SHOWN);
        }

        const nk_hash mine = win != nullptr ? win->name : 0;
        const nk_hash top_modal = layer.top_modal_window();
        const struct nk_rect vp = ui.viewport();
        const window_painter& painter = ui.current_window_painter();
        const resolved_theme theme = ui.current_theme();

        window_view view{};
        view.title = options.title.empty() ? name : options.title;
        view.kind = options.kind;
        view.buttons = options.buttons;
        view.system_box = options.system_box;
        view.font = ctx->style.font;
        view.icon = options.icon ? &*options.icon : nullptr;
        const std::string sys_title = system_title(name);

        auto target_bounds = [&]() {
            view.maximized = state.show == show_state::maximized;
            view.collapsed = state.show == show_state::minimized;
            view.sizable = options.sizable && !view.maximized && !view.collapsed;
            struct nk_rect b = state.bounds;
            if (view.maximized) {
                b = options.maximize_area ? *options.maximize_area : viewport_known(vp) ? vp : state.bounds;
            }
            view.bounds = b;
            if (view.collapsed) {
                // The caption and the bottom border: the insets of the frame laid out whole
                view.collapsed = false;
                const window_layout full = painter.lay_out(view, theme);
                view.collapsed = true;
                const insets in = insets_of(full, b);
                view.bounds.h = in.top + in.bottom;
            }
            return painter.lay_out(view, theme);
        };
        window_layout l = target_bounds();
        const float caption_h = insets_of(l, view.bounds).top;

        auto act = [&](frame_part p) {
            switch (p) {
                case frame_part::close: state.closed = true; break;
                case frame_part::minimize:
                    state.minimize_pressed = true;
                    if (options.minimize == on_minimize::collapse) {
                        state.show = state.show == show_state::minimized ? show_state::normal : show_state::minimized;
                    } else if (options.minimize == on_minimize::hide) {
                        state.show = show_state::hidden;
                    }
                    break;
                case frame_part::maximize:
                    state.maximize_pressed = true;
                    state.show = state.show == show_state::maximized ? show_state::normal : show_state::maximized;
                    break;
                default: break;
            }
        };
        auto take_activation = [&]() {
            if (mine != 0 && (top_modal == 0 || top_modal == mine) && tr.active() != mine) {
                tr.set_active(mine);
                state.activated = true;
            }
        };

        // ---- The mouse and keys on the frame (an existing window: a new one has had no input yet)
        if (win != nullptr) {
            const struct nk_vec2 p = ctx->input.mouse.pos;
            window_tracker::drag& d = tr.dragging();
            // (nothing over it there: a window above, its own open core popup)
            const struct nk_window* own_popup = open_popup_of(win);
            const bool over = covered_above(ctx, win, p) || (own_popup != nullptr && inside(own_popup->bounds, p));
            const frame_part part = over ? frame_part::none : hit_test(view, l, p);
            const bool mine_drag = d.kind != window_tracker::drag_kind::none && d.window == mine;
            if (mine_drag) {
                const float dx = p.x - d.press.x, dy = p.y - d.press.y;
                switch (d.kind) {
                    case window_tracker::drag_kind::move:
                    case window_tracker::drag_kind::size: {
                        struct nk_rect r = d.kind == window_tracker::drag_kind::move
                                               ? nk_rect(d.start.x + dx, d.start.y + dy, d.start.w, d.start.h)
                                               : limited(sized(d.start, d.grip, dx, dy), options, d.grip);
                        if (d.kind == window_tracker::drag_kind::move) {
                            r = kept_visible(snapped(r, options, vp, tr, mine), caption_h, options, vp);
                        }
                        d.current = r;
                        const bool up = ctx->input.mouse.buttons[NK_BUTTON_LEFT].down == 0;
                        if (!d.outline || up) {
                            state.bounds = r;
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
                        const float step = 8;
                        float kx = 0, ky = 0;
                        if (take_key(ui, key::left)) kx -= step;
                        if (take_key(ui, key::right)) kx += step;
                        if (take_key(ui, key::up)) ky -= step;
                        if (take_key(ui, key::down)) ky += step;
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
                            state.bounds = r;
                        }
                        if (tr.cancelled()) {
                            state.bounds = d.start;
                            d = {};
                        } else if (take_key(ui, key::enter) || pressed(ctx, NK_BUTTON_LEFT)) {
                            state.bounds = r;
                            d = {};
                        }
                        break;
                    }
                    default: break;
                }
            } else if (d.kind == window_tracker::drag_kind::none && part != frame_part::none &&
                       (pressed(ctx, NK_BUTTON_LEFT) || pressed(ctx, NK_BUTTON_RIGHT))) {
                take_activation();
                if (pressed(ctx, NK_BUTTON_LEFT)) {
                    switch (part) {
                        case frame_part::close:
                        case frame_part::minimize:
                        case frame_part::maximize:
                            d = {.kind = window_tracker::drag_kind::button, .window = mine, .grip = part,
                                 .start = view.bounds, .press = p, .current = view.bounds, .inside = true};
                            break;
                        case frame_part::caption:
                            if (pressed(ctx, NK_BUTTON_DOUBLE) && has(options.buttons, caption::maximize)) {
                                act(frame_part::maximize);
                            } else if (pressed(ctx, NK_BUTTON_DOUBLE) && view.collapsed) {
                                state.show = show_state::normal;
                            } else if (options.movable && !view.maximized) {
                                d = {.kind = window_tracker::drag_kind::move, .window = mine, .start = view.bounds,
                                     .press = p, .current = view.bounds,
                                     .outline = options.move == move_mode::outline};
                            }
                            break;
                        case frame_part::client:
                            if (options.kind == frame_kind::none && options.drag_area && options.movable) {
                                struct nk_rect a = *options.drag_area;
                                a.x += view.bounds.x;
                                a.y += view.bounds.y;
                                if (inside(a, p)) {
                                    d = {.kind = window_tracker::drag_kind::move, .window = mine, .start = view.bounds,
                                         .press = p, .current = view.bounds,
                                         .outline = options.move == move_mode::outline};
                                }
                            }
                            break;
                        default:
                            if (is_sizing(part)) {
                                d = {.kind = window_tracker::drag_kind::size, .window = mine, .grip = part,
                                     .start = view.bounds, .press = p, .current = view.bounds,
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

            // Alt+F4 closes the active window
            const nk_hash active = top_modal != 0 ? top_modal : tr.active();
            if (options.close_keys && has(options.buttons, caption::close) && active == mine &&
                shortcut(ui, "Alt+F4")) {
                state.closed = true;
            }
        }

        // ---- Where it is now
        l = target_bounds();
        view.system_open = options.system_box && (options.own_system_menu ? options.system_menu_open
                                                                          : is_menu_open(ui, sys_title));
        const insets in = insets_of(l, view.bounds);
        const struct nk_vec2 pad = options.padding.value_or(ctx->style.window.padding);

        // Nuklear's header reserves the caption (its background hidden), the padding the side borders
        nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(in.left + pad.x, pad.y));
        const float fh = ctx->style.font != nullptr ? ctx->style.font->height : 0.0f;
        nk_style_push_vec2(ctx, &ctx->style.window.header.padding,
                           nk_vec2(ctx->style.window.header.padding.x, (in.top - fh) / 2));
        nk_style_push_vec2(ctx, &ctx->style.window.header.label_padding,
                           nk_vec2(ctx->style.window.header.label_padding.x, 0));
        nk_style_push_style_item(ctx, &ctx->style.window.header.normal, nk_style_item_hide());
        nk_style_push_style_item(ctx, &ctx->style.window.header.hover, nk_style_item_hide());
        nk_style_push_style_item(ctx, &ctx->style.window.header.active, nk_style_item_hide());
        nk_flags flags = options.scrollbar ? 0 : NK_WINDOW_NO_SCROLLBAR;
        if (in.top > 0) {
            flags |= NK_WINDOW_TITLE;
        }
        if (win != nullptr) {
            nk_window_set_bounds(ctx, wname.c_str(), view.bounds);
        }
        const bool open = nk_begin_titled(ctx, wname.c_str(), "", view.bounds, flags) != 0;
        out.begun = true;
        out.pushed = true;
        struct nk_window* w = ctx->current;
        if (win == nullptr && w != nullptr) {
            // A new window comes up active (on top, as Nuklear puts it)
            if (top_modal == 0) {
                tr.set_active(w->name);
                state.activated = true;
            }
            view.active = top_modal == 0;
        } else {
            view.active = top_modal != 0 ? mine == top_modal : mine == tr.active();
        }
        if (w != nullptr) {
            if (options.on_top) {
                tr.add_layered(w->name, true, true);
            }
            if (view.active && top_modal == 0 && tr.under_layered_only(w)) {
                // The active window takes input though bars are above it (not where they cover it)
                tr.unmark_covered(ctx, w);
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
                const auto clip = c.clip(view.bounds);
                painter.frame(c, view, l, theme);
            }
            tr.add({.window = w->name, .bounds = view.bounds, .system_box = l.system_box,
                    .outline = options.move == move_mode::outline, .sizable = view.sizable});

            // The system menu (unless the application has its own)
            if (options.system_box && !options.own_system_menu && l.system_box.w > 0) {
                const bool normal = state.show == show_state::normal;
                nkx_ui_menu_at(ui, sys_title, l.system_box,
                               {.group = {},
                                .below = nk_vec2(l.system_box.x, l.caption.y + l.caption.h),
                                .above_y = l.system_box.y,
                                .opens_on_press = true,
                                .system_box = true}) {
                    // A dialog's has only what applies to it: Move and Close
                    const bool dialog = options.kind == frame_kind::dialog;
                    if (!dialog && menu_item(ui, "&Restore", {.grayed = normal, .checked = false, .radio = false})) {
                        if (state.show == show_state::maximized) {
                            state.maximize_pressed = true;
                        }
                        state.show = show_state::normal;
                    }
                    if (menu_item(ui, "&Move", {.grayed = !options.movable || !normal, .checked = false, .radio = false})) {
                        tr.dragging() = {.kind = window_tracker::drag_kind::keyboard_move, .window = w->name,
                                         .start = view.bounds, .press = ctx->input.mouse.pos, .current = view.bounds,
                                         .outline = options.move == move_mode::outline,
                                         .last_mouse = ctx->input.mouse.pos};
                    }
                    if (!dialog && menu_item(ui, "&Size", {.grayed = !options.sizable || !normal, .checked = false, .radio = false})) {
                        tr.dragging() = {.kind = window_tracker::drag_kind::keyboard_size, .window = w->name,
                                         .start = view.bounds, .press = ctx->input.mouse.pos, .current = view.bounds,
                                         .outline = options.move == move_mode::outline,
                                         .last_mouse = ctx->input.mouse.pos};
                    }
                    if (!dialog && menu_item(ui, "Mi&nimize", {.grayed = !has(options.buttons, caption::minimize) ||
                                                              state.show == show_state::minimized,
                                                    .checked = false, .radio = false})) {
                        act(frame_part::minimize);
                    }
                    if (!dialog && menu_item(ui, "Ma&ximize", {.grayed = !has(options.buttons, caption::maximize) ||
                                                              state.show == show_state::maximized,
                                                    .checked = false, .radio = false})) {
                        act(frame_part::maximize);
                    }
                    menu_separator(ui);
                    if (menu_item(ui, "&Close\tAlt+F4", {.grayed = !has(options.buttons, caption::close),
                                                         .checked = false, .radio = false})) {
                        state.closed = true;
                    }
                }
                if (menu_double_clicked(ui, sys_title) && has(options.buttons, caption::close)) {
                    state.closed = true;
                }
            }
        }
        out.shown = open && !view.collapsed;
        out.bounds = view.bounds;
        return out;
    }

    void end_window_frame(context& ui, const frame_begin& begun) {
        nk_context* ctx = ui.native();
        if (begun.begun) {
            nk_end(ctx);
        }
        ui.windows().unmask_covered(ctx);
        if (begun.pushed) {
            nk_style_pop_style_item(ctx);
            nk_style_pop_style_item(ctx);
            nk_style_pop_style_item(ctx);
            nk_style_pop_vec2(ctx);
            nk_style_pop_vec2(ctx);
            nk_style_pop_vec2(ctx);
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

    void framed_window::begin(std::string_view name, window_state& state, const window_options& options) {
        const frame_begin b = begin_window_frame(m_ui, name, state, options);
        m_begun = b.begun;
        m_pushed = b.pushed ? 1 : 0;
        m_shown = b.shown;
    }

    framed_window::~framed_window() {
        end_window_frame(m_ui, frame_begin{.begun = m_begun, .pushed = m_pushed != 0, .shown = m_shown, .bounds = {}});
    }

    // ------------------------------------------------------------------------------------------------ bars

    bar_window::bar_window(context& ui, std::string_view name, any_rect bounds_arg, const bar_options& options)
        : m_ui(ui) {
        const struct nk_rect bounds = bounds_arg.value;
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
        window_tracker& tr = ui.windows();
        tr.add_layered(w->name, options.on_top, options.activates);
        if (options.on_top && options.input && ui.layer().top_modal_window() == 0 && tr.under_layered_only(w)) {
            // On top, it takes input though another bar is above it (not where that covers it)
            tr.unmark_covered(ctx, w);
        }
    }

    bar_window::~bar_window() {
        if (m_begun) {
            nk_end(m_ui.native());
            m_ui.windows().unmask_covered(m_ui.native());
        }
    }
}
